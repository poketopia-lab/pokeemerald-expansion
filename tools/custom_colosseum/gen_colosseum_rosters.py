#!/usr/bin/env python3
"""Validate Colosseum NPC roster TSVs and generate ROM const C header.

Single-source pipeline for the 3-layer Colosseum NPC roster architecture:
  1. Facility- & format-separated base pools (3 archetypes x must-include + candidates)
  2. Pre-validated 6-Pokemon validCombos[] bitmasks (O(1) runtime draw, zero clauses violations)
  3. Deterministic conditional overlays (Gimmick, Champions, Balance bits 24..27, Bonus, Passive)

Inputs:
  - tools/custom_colosseum/rosters_pools.tsv
  - tools/custom_colosseum/rosters_sets.tsv
  - tools/custom_colosseum/rosters_members.tsv
  - tools/custom_colosseum/rosters_overlays.tsv
  - tools/custom_balance/bonus_moves.tsv
  - tools/custom_balance/species_overrides.tsv
  - include/constants/{species,moves,pokemon,trainers}.h
  - src/data/items.h
  - src/data/pokemon/species_info/*.h

Output:
  - src/data/custom/generated_colosseum_rosters.h (gitignored, ROM const)
"""

from __future__ import annotations

import argparse
from dataclasses import dataclass, replace
import itertools
import os
import pathlib
import re
import sys
import tempfile

PARTY_SIZE = 6
MAX_POOL_MEMBERS = 12
MAX_MEMBER_SET_REFS = 16
MAX_SET_WEIGHT = 255
MAX_STAT_POINTS = 32
MAX_TOTAL_POINTS = 66

POOLS_HEADER: tuple[str, ...] = (
    "pool_id",
    "pool_group",
    "format",
    "trainer_id",
    "round_band",
    "archetype_idx",
    "ai_style",
    "unlock_cond",
    "name_utf8",
    "archetype_utf8",
    "gba_name",
    "trainer_class",
    "trainer_pic",
    "is_leader",
    "notes",
)

SETS_HEADER: tuple[str, ...] = (
    "set_id",
    "species",
    "format",
    "pool_scope",
    "compat_tag",
    "weight",
    "diff_kind",
    "item",
    "ability_slot",
    "nature",
    "tera_type",
    "iv_speed_zero",
    "dmax_level",
    "gmax_factor",
    "is_shiny",
    "points",
    "moves",
    "ev_rationale",
)

SETS_HEADER_V2: tuple[str, ...] = SETS_HEADER + ("cond_expr", "base_set_id")

MEMBERS_HEADER: tuple[str, ...] = (
    "pool_id",
    "slot_id",
    "must_include",
    "role_tag",
    "requires_tag",
    "battle_core",
    "decoy_flag",
    "species",
    "set_ids",
    "notes",
)

VALID_DIFF_KINDS: frozenset[str] = frozenset({
    "BASE",
    "ITEM_MOVE",
    "SPREAD",
    "PHYS_SPEC",
    "DEF_BIAS",
    "TERA",
    "GIMMICK",
    "MODE",
})

OVERLAYS_HEADER: tuple[str, ...] = (
    "pool_id",
    "slot_id",
    "priority",
    "cond_expr",
    "species",
    "item",
    "ability_slot",
    "nature",
    "tera_type",
    "iv_speed_zero",
    "dmax_level",
    "gmax_factor",
    "is_shiny",
    "points",
    "moves",
    "battle_core",
    "decoy_flag",
    "rationale",
)

POOL_GROUP_MAP: dict[str, tuple[str, int]] = {
    "GATE_STD": ("COLOSSEUM_POOL_GROUP_GATE_STD", 0),
    "SUNSET_NO_GIMMICK": ("COLOSSEUM_POOL_GROUP_SUNSET_NO_GIMMICK", 1),
    "REVERSE_INVERSE": ("COLOSSEUM_POOL_GROUP_REVERSE_INVERSE", 2),
    "CASTLE_GS": ("COLOSSEUM_POOL_GROUP_CASTLE_GS", 3),
    "STARVIEW_ALL": ("COLOSSEUM_POOL_GROUP_STARVIEW_ALL", 4),
    "SURVIVAL_ENDURANCE": ("COLOSSEUM_POOL_GROUP_SURVIVAL_ENDURANCE", 5),
    "NEON_TRADE": ("COLOSSEUM_POOL_GROUP_NEON_TRADE", 6),
    "FACTORY_LEADER": ("COLOSSEUM_POOL_GROUP_FACTORY_LEADER", 7),
    "GIMMICK_OPEN": ("COLOSSEUM_POOL_GROUP_GIMMICK_OPEN", 8),
}

DYNAMAX_LEGAL_POOL_GROUPS: frozenset[str] = frozenset({"GIMMICK_OPEN", "STARVIEW_ALL"})

# Map Japanese item keywords in ev_rationale to their canonical ITEM_* ID to catch
# stale copy-paste descriptions after Item Clause deduplication edits.
EV_RATIONALE_ITEM_KEYWORDS: tuple[tuple[str, str], ...] = (
    ("タスキ", "ITEM_FOCUS_SASH"),
    ("襷", "ITEM_FOCUS_SASH"),
    ("チョッキ", "ITEM_ASSAULT_VEST"),
    ("スカーフ", "ITEM_CHOICE_SCARF"),
    ("ハチマキ", "ITEM_CHOICE_BAND"),
    ("鉢巻", "ITEM_CHOICE_BAND"),
    ("メガネ", "ITEM_CHOICE_SPECS"),
    ("眼鏡", "ITEM_CHOICE_SPECS"),
    ("いのちのたま", "ITEM_LIFE_ORB"),
    ("命の珠", "ITEM_LIFE_ORB"),
    ("珠", "ITEM_LIFE_ORB"),
    ("たべのこし", "ITEM_LEFTOVERS"),
    ("残飯", "ITEM_LEFTOVERS"),
    ("オボン", "ITEM_SITRUS_BERRY"),
    ("ゴツメ", "ITEM_ROCKY_HELMET"),
    ("おんみつマント", "ITEM_COVERT_CLOAK"),
    ("隠密マント", "ITEM_COVERT_CLOAK"),
    ("クリアチャーム", "ITEM_CLEAR_AMULET"),
    ("ブーストエナジー", "ITEM_BOOSTER_ENERGY"),
    ("ブースト", "ITEM_BOOSTER_ENERGY"),
    ("いかさまダイス", "ITEM_LOADED_DICE"),
    ("弱点保険", "ITEM_WEAKNESS_POLICY"),
    ("メンタルハーブ", "ITEM_MENTAL_HERB"),
    ("しろいハーブ", "ITEM_WHITE_HERB"),
    ("白いハーブ", "ITEM_WHITE_HERB"),
    ("パワフルハーブ", "ITEM_POWER_HERB"),
    ("しんかのきせき", "ITEM_EVIOLITE"),
    ("輝石", "ITEM_EVIOLITE"),
    ("あつぞこブーツ", "ITEM_HEAVY_DUTY_BOOTS"),
    ("厚底ブーツ", "ITEM_HEAVY_DUTY_BOOTS"),
    ("だっしゅつパック", "ITEM_EJECT_PACK"),
    ("脱出パック", "ITEM_EJECT_PACK"),
    ("だっしゅつボタン", "ITEM_EJECT_BUTTON"),
    ("脱出ボタン", "ITEM_EJECT_BUTTON"),
    ("レッドカード", "ITEM_RED_CARD"),
    ("かえんだま", "ITEM_FLAME_ORB"),
    ("火炎玉", "ITEM_FLAME_ORB"),
    ("どくどくだま", "ITEM_TOXIC_ORB"),
    ("防塵ゴーグル", "ITEM_SAFETY_GOGGLES"),
    ("ぼうじんゴーグル", "ITEM_SAFETY_GOGGLES"),
    ("ひかりのねんど", "ITEM_LIGHT_CLAY"),
    ("光の粘土", "ITEM_LIGHT_CLAY"),
    ("サイコシード", "ITEM_PSYCHIC_SEED"),
    ("エレキシード", "ITEM_ELECTRIC_SEED"),
    ("グラスシード", "ITEM_GRASSY_SEED"),
    ("ミストシード", "ITEM_MISTY_SEED"),
    ("ルームサービス", "ITEM_ROOM_SERVICE"),
    ("パンチグローブ", "ITEM_PUNCHING_GLOVE"),
    ("パングロ", "ITEM_PUNCHING_GLOVE"),
    ("とくせいガード", "ITEM_ABILITY_SHIELD"),
    ("ふうせん", "ITEM_AIR_BALLOON"),
    ("風船", "ITEM_AIR_BALLOON"),
    ("のどスプレー", "ITEM_THROAT_SPRAY"),
)

FORMAT_MAP: dict[str, tuple[str, int]] = {
    "SINGLES": ("CUSTOM_COLOSSEUM_FORMAT_SINGLES", 0),
    "DOUBLES": ("CUSTOM_COLOSSEUM_FORMAT_DOUBLES", 1),
}

ROUND_BAND_MAP: dict[str, tuple[str, int]] = {
    "WARMUP": ("COLOSSEUM_ROSTER_BAND_WARMUP", 0),
    "EARLY": ("COLOSSEUM_ROSTER_BAND_EARLY", 1),
    "MID_LATE": ("COLOSSEUM_ROSTER_BAND_MID_LATE", 2),
    "MASTER": ("COLOSSEUM_ROSTER_BAND_MASTER", 3),
    "LEADER_STD": ("COLOSSEUM_ROSTER_BAND_LEADER_STD", 4),
    "LEADER_MST": ("COLOSSEUM_ROSTER_BAND_LEADER_MST", 5),
}

AI_STYLE_MAP: dict[str, str] = {
    "BALANCED": "CUSTOM_COLOSSEUM_AI_BALANCED",
    "HYPER_OFFENSE": "CUSTOM_COLOSSEUM_AI_HYPER_OFFENSE",
    "TRICK_ROOM": "CUSTOM_COLOSSEUM_AI_TRICK_ROOM",
    "WEATHER_TERRAIN": "CUSTOM_COLOSSEUM_AI_WEATHER_TERRAIN",
    "BULKY_CYCLE": "CUSTOM_COLOSSEUM_AI_BULKY_CYCLE",
    "SETUP_SWEEP": "CUSTOM_COLOSSEUM_AI_SETUP_SWEEP",
}

# Condition bit constants mirrored in include/custom/colosseum.h.
COND_FLAG_BITS: dict[str, tuple[str, int]] = {
    "GIMMICK_NONE": ("COLOSSEUM_ROSTER_COND_GIMMICK_NONE", 1 << 0),
    "GIMMICK_TERA": ("COLOSSEUM_ROSTER_COND_GIMMICK_TERA", 1 << 1),
    "GIMMICK_ALL": ("COLOSSEUM_ROSTER_COND_GIMMICK_ALL", 1 << 2),
    "CHAMPIONS": ("COLOSSEUM_ROSTER_COND_CHAMPIONS", 1 << 3),
    "BAL_STATS": ("COLOSSEUM_ROSTER_COND_BAL_STATS", 1 << 4),
    "BAL_ABILITY": ("COLOSSEUM_ROSTER_COND_BAL_ABILITY", 1 << 5),
    "BAL_ITEM": ("COLOSSEUM_ROSTER_COND_BAL_ITEM", 1 << 6),
    "BAL_MOVE": ("COLOSSEUM_ROSTER_COND_BAL_MOVE", 1 << 7),
    "BONUS": ("COLOSSEUM_ROSTER_COND_BONUS", 1 << 8),
    "PASSIVE": ("COLOSSEUM_ROSTER_COND_PASSIVE", 1 << 9),
    "PASSIVE_SLOT_ACTIVE": ("COLOSSEUM_ROSTER_COND_PASSIVE_SLOT_ACTIVE", 1 << 10),
}

# Overlay field bitmasks mirrored in include/custom/colosseum.h.
OVL_FIELD_SPECIES = 1 << 0
OVL_FIELD_ITEM = 1 << 1
OVL_FIELD_ABILITY_SLOT = 1 << 2
OVL_FIELD_NATURE = 1 << 3
OVL_FIELD_TERA_TYPE = 1 << 4
OVL_FIELD_IV_SPEED_ZERO = 1 << 5
OVL_FIELD_DMAX_LEVEL = 1 << 6
OVL_FIELD_GMAX_FACTOR = 1 << 7
OVL_FIELD_IS_SHINY = 1 << 8
OVL_FIELD_POINTS = 1 << 9
OVL_FIELD_MOVES = 1 << 10
OVL_FIELD_BATTLE_CORE = 1 << 11
OVL_FIELD_DECOY_FLAG = 1 << 12

VALID_ROLE_TAGS: frozenset[str] = frozenset({
    "CORE",
    "SWITCH",
    "TECH",
    "DECOY",
    "WEATHER_SETTER",
    "WEATHER_ABUSER",
    "TR_SETTER",
    "TR_SWEEPER",
    "TERRAIN_SETTER",
    "TERRAIN_ABUSER",
    "TAILWIND",
    "REDIRECTOR",
    "LEAD",
    "WALL",
    "PIVOT",
    "BREAKER",
    "SWEEPER",
    "ACE",
    "DONDOZO",
    "TATSUGIRI",
    "DONDOZO_COMMANDER",
})

OFFENSIVE_SURVIVAL_TAGS: frozenset[str] = frozenset({"CORE", "BREAKER", "SWEEPER", "ACE"})
DOUBLES_ONLY_TAGS: frozenset[str] = frozenset({"DONDOZO_COMMANDER", "TATSUGIRI"})

GIMMICK_HOLD_EFFECTS: frozenset[str] = frozenset({
    "HOLD_EFFECT_MEGA_STONE",
    "HOLD_EFFECT_PRIMAL_ORB",
    "HOLD_EFFECT_Z_CRYSTAL",
})

UNALLOWED_ITEM_POCKETS: frozenset[str] = frozenset({
    "POCKET_KEY_ITEMS",
    "POCKET_TM_HM",
    "POCKET_POKE_BALLS",
})

VALID_CAULDRON_MIN = 0
VALID_CAULDRON_MAX = 4


@dataclass(frozen=True)
class ItemMeta:
    """Minimal item metadata parsed from src/data/items.h."""

    name: str
    pocket: str
    hold_effect: str
    is_mail: bool


@dataclass(frozen=True)
class SpeciesMeta:
    """Minimal species metadata parsed from src/data/pokemon/species_info/*.h."""

    canonical: str
    nat_dex: str
    abilities: tuple[str, str, str]
    is_restricted: bool
    is_mythical: bool
    has_evolution: bool = False


@dataclass(frozen=True)
class RosterCond:
    """Encoded condition predicate (reqFlags, forbidFlags, minCauldron)."""

    req_flags: int
    forbid_flags: int
    min_cauldron: int
    raw_expr: str


@dataclass(frozen=True)
class PoolRow:
    """Validated metadata row from rosters_pools.tsv."""

    pool_id: str
    pool_group: str
    format: str
    trainer_id: str
    round_band: str
    archetype_idx: int
    ai_style: str
    unlock_cond: RosterCond
    name_utf8: str
    archetype_utf8: str
    gba_name: str
    trainer_class: str
    trainer_pic: str
    is_leader: bool
    notes: str


@dataclass(frozen=True)
class SetRow:
    """Validated deduplicated competitive build from rosters_sets.tsv."""

    set_id: str
    species: str
    format: str
    pool_scope: tuple[str, ...]
    compat_tag: str
    weight: int
    diff_kind: str
    item: str
    ability_slot: int
    nature: str
    tera_type: str
    iv_speed_zero: bool
    dmax_level: int
    gmax_factor: bool
    is_shiny: bool
    points: tuple[int, int, int, int, int, int]
    moves: tuple[str, str, str, str]
    ev_rationale: str
    req_flags: int = 0
    cond_expr: str = "ALWAYS"
    base_set_id: str = ""


@dataclass(frozen=True)
class MemberRow:
    """Validated pool member slot from rosters_members.tsv referencing 1..8 set_ids."""

    pool_id: str
    slot_id: int
    must_include: bool
    role_tags: tuple[str, ...]
    requires_tags: tuple[str, ...]
    battle_core: bool
    decoy_flag: bool
    species: str
    set_ids: tuple[str, ...]
    notes: str


@dataclass(frozen=True)
class ResolvedSlotSpec:
    """Concrete slot specification after binding one SetRow and optional overlays."""

    slot_id: int
    role_tags: tuple[str, ...]
    requires_tags: tuple[str, ...]
    battle_core: bool
    decoy_flag: bool
    species: str
    item: str
    ability_slot: int
    nature: str
    tera_type: str
    iv_speed_zero: bool
    dmax_level: int
    gmax_factor: bool
    is_shiny: bool
    points: tuple[int, int, int, int, int, int]
    moves: tuple[str, str, str, str]


@dataclass(frozen=True)
class OverlayRow:
    """Validated conditional overlay row from rosters_overlays.tsv."""

    pool_id: str
    slot_id: int
    priority: int
    cond: RosterCond
    field_mask: int
    species: str
    item: str
    ability_slot: int
    nature: str
    tera_type: str
    iv_speed_zero: bool
    dmax_level: int
    gmax_factor: bool
    is_shiny: bool
    points: tuple[int, int, int, int, int, int]
    moves: tuple[str, str, str, str]
    battle_core: bool
    decoy_flag: bool
    rationale: str


@dataclass(frozen=True)
class ValidatedPool:
    """Fully validated pool ready for C header emission."""

    pool: PoolRow
    trainer_index: int
    members: tuple[MemberRow, ...]
    valid_combos: tuple[int, ...]
    overlays: tuple[OverlayRow, ...]


def _extract_brace_block(text: str, open_brace_idx: int) -> tuple[str, int]:
    """Extract balanced {...} inner substring starting at open_brace_idx.

    Args:
      text: Source C text.
      open_brace_idx: Index of the opening '{' character.
    Returns:
      Tuple (inner_body, index_after_closing_brace).
    Raises:
      ValueError: If braces are unbalanced.
    """
    depth = 1
    i = open_brace_idx + 1
    in_str = False
    escape = False
    while i < len(text) and depth > 0:
        ch = text[i]
        if in_str:
            if escape:
                escape = False
            elif ch == "\\":
                escape = True
            elif ch == '"':
                in_str = False
        else:
            if ch == '"':
                in_str = True
            elif ch == "{":
                depth += 1
            elif ch == "}":
                depth -= 1
        i += 1
    if depth != 0:
        raise ValueError(f"Unbalanced braces starting at offset {open_brace_idx}")
    return text[open_brace_idx + 1 : i - 1], i


def _parse_items_header(items_h_path: pathlib.Path) -> dict[str, ItemMeta]:
    """Parse src/data/items.h entries into ItemMeta dictionary.

    Args:
      items_h_path: Path to src/data/items.h.
    Returns:
      Mapping from ITEM_* symbol to ItemMeta (excluding ITEM_NONE).
    Raises:
      FileNotFoundError: If items.h is missing.
      ValueError: If no items could be parsed.
    """
    if not items_h_path.is_file():
        raise FileNotFoundError(f"items.h not found: {items_h_path}")

    text = items_h_path.read_text(encoding="utf-8")
    pat = re.compile(r"\[(ITEM_[A-Z0-9_]+)\]\s*=\s*\{(.*?)\n\s*\},", re.DOTALL)
    items: dict[str, ItemMeta] = {}

    for m in pat.finditer(text):
        sym, body = m.group(1), m.group(2)
        if sym == "ITEM_NONE":
            continue
        pkt_m = re.search(r"\.pocket\s*=\s*(POCKET_[A-Z0-9_]+)", body)
        he_m = re.search(r"\.holdEffect\s*=\s*(HOLD_EFFECT_[A-Z0-9_]+)", body)
        type_m = re.search(r"\.type\s*=\s*(ITEM_USE_[A-Z0-9_]+)", body)
        items[sym] = ItemMeta(
            name=sym,
            pocket=pkt_m.group(1) if pkt_m else "POCKET_NONE",
            hold_effect=he_m.group(1) if he_m else "HOLD_EFFECT_NONE",
            is_mail=(type_m is not None and type_m.group(1) == "ITEM_USE_MAIL"),
        )

    if not items:
        raise ValueError(f"No [ITEM_*] entries parsed from {items_h_path}")
    return items


def _parse_constants(repo_root: pathlib.Path) -> tuple[set[str], set[str], set[str], set[str], set[str]]:
    """Parse valid MOVE_*, NATURE_*, TYPE_*, TRAINER_CLASS_*, and TRAINER_PIC_* symbols.

    Args:
      repo_root: Repository root directory.
    Returns:
      Tuple (moves, natures, types, trainer_classes, trainer_pics).
    Raises:
      ValueError: If any constant set is empty.
    """
    moves_h = repo_root / "include" / "constants" / "moves.h"
    pokemon_h = repo_root / "include" / "constants" / "pokemon.h"
    trainers_h = repo_root / "include" / "constants" / "trainers.h"

    moves = set(re.findall(r"\b(MOVE_[A-Z0-9_]+)\b", moves_h.read_text(encoding="utf-8")))
    moves.discard("MOVE_NONE")

    poke_text = pokemon_h.read_text(encoding="utf-8")
    natures = set(re.findall(r"#define\s+(NATURE_[A-Z0-9_]+)\s+\d+", poke_text))
    types = set(re.findall(r"\b(TYPE_[A-Z0-9_]+)\s*=\s*\d+", poke_text))
    types.discard("TYPE_NONE")
    types.discard("TYPE_MYSTERY")

    tr_text = trainers_h.read_text(encoding="utf-8")
    tr_classes = set(re.findall(r"\b(TRAINER_CLASS_[A-Z0-9_]+)\b", tr_text))
    tr_pics = set(re.findall(r"\b(TRAINER_PIC_[A-Z0-9_]+)\b", tr_text))

    if not all([moves, natures, types, tr_classes, tr_pics]):
        raise ValueError("Failed to parse core ROM constants")
    return moves, natures, types, tr_classes, tr_pics


def _extract_abilities_from_body(body: str, ab_macros: dict[str, tuple[str, str, str]] | None = None) -> tuple[str, str, str]:
    """Extract a 3-slot ability tuple from a species_info initializer body."""
    ab_m = re.search(r"\.abilities\s*=\s*\{([^}]+)\}", body)
    if ab_m:
        raw = [a.strip() for a in ab_m.group(1).split(",") if a.strip()]
        if len(raw) >= 3:
            return (raw[0], raw[1], raw[2])
        if len(raw) == 2:
            return (raw[0], raw[1], "ABILITY_NONE")
        if len(raw) == 1:
            return (raw[0], "ABILITY_NONE", "ABILITY_NONE")

    if ab_macros:
        mac_m = re.search(r"\.abilities\s*=\s*([A-Z0-9_]+_ABILITIES)\b", body)
        if mac_m and mac_m.group(1) in ab_macros:
            return ab_macros[mac_m.group(1)]

    cond_m = re.search(r"\.abilities\s*=(.*?)\n\s*\.", body, re.DOTALL)
    if cond_m:
        found = re.findall(r"\b(ABILITY_[A-Z0-9_]+)\b", cond_m.group(1))
        if found:
            s0 = found[0]
            s1 = found[1] if len(found) > 1 else "ABILITY_NONE"
            s2 = found[2] if len(found) > 2 else "ABILITY_NONE"
            return (s0, s1, s2)

    return ("ABILITY_NONE", "ABILITY_NONE", "ABILITY_NONE")


def _parse_species_catalog(repo_root: pathlib.Path) -> dict[str, SpeciesMeta]:
    """Parse species.h aliases and species_info/*.h metadata.

    Args:
      repo_root: Repository root directory.
    Returns:
      Mapping from SPECIES_* symbol (including aliases) to SpeciesMeta.
    Raises:
      ValueError: If fewer than 1000 entries were parsed.
    """
    sp_h = (repo_root / "include" / "constants" / "species.h").read_text(encoding="utf-8")
    valid_syms = set(re.findall(r"\b(SPECIES_[A-Z0-9_]+)\b", sp_h))
    valid_syms.discard("SPECIES_NONE")

    aliases: dict[str, str] = {}
    for m in re.finditer(r"\b(SPECIES_[A-Z0-9_]+)\s*=\s*(SPECIES_[A-Z0-9_]+)", sp_h):
        aliases[m.group(1)] = m.group(2)

    sp_dir = repo_root / "src" / "data" / "pokemon" / "species_info"
    # Collect *_ABILITIES macros across species_info headers (e.g. GENGAR_ABILITIES).
    ab_macros: dict[str, tuple[str, str, str]] = {}
    for hfile in [repo_root / "src" / "data" / "pokemon" / "species_info.h", *sorted(sp_dir.glob("*.h"))]:
        if not hfile.is_file():
            continue
        txt = hfile.read_text(encoding="utf-8")
        for am in re.finditer(r"^\s*#define\s+([A-Z0-9_]+_ABILITIES)\s+\{([^}]+)\}", txt, re.MULTILINE):
            raw = [a.strip() for a in am.group(2).split(",") if a.strip()]
            s0 = raw[0] if len(raw) > 0 else "ABILITY_NONE"
            s1 = raw[1] if len(raw) > 1 else "ABILITY_NONE"
            s2 = raw[2] if len(raw) > 2 else "ABILITY_NONE"
            ab_macros.setdefault(am.group(1), (s0, s1, s2))

    raw_info: dict[str, SpeciesMeta] = {}

    for hfile in sorted(sp_dir.glob("*.h")):
        txt = hfile.read_text(encoding="utf-8")
        macros: dict[str, tuple[str, tuple[str, str, str], bool, bool, bool]] = {}
        helper_info_macros: dict[str, tuple[str | None, tuple[str, str, str], bool, bool, bool]] = {}
        file_lines = txt.splitlines()
        idx = 0
        while idx < len(file_lines):
            line = file_lines[idx]
            hm = re.match(r"^\s*#define\s+([A-Z0-9_]+_(?:MISC|BASE|NORMAL)_INFO)\b", line)
            if hm:
                hname = hm.group(1)
                hchunks = [line]
                while hchunks[-1].rstrip().endswith("\\") and idx + 1 < len(file_lines):
                    idx += 1
                    hchunks.append(file_lines[idx])
                hbody = "\n".join(hchunks)
                hnat_m = re.search(r"\.natDexNum\s*=\s*(NATIONAL_DEX_[A-Z0-9_]+)", hbody)
                hnat = hnat_m.group(1) if hnat_m else None
                habs = _extract_abilities_from_body(hbody, ab_macros)
                his_r = bool(re.search(r"\.isRestrictedLegendary\s*=\s*TRUE", hbody))
                his_m = bool(re.search(r"\.isMythical\s*=\s*TRUE", hbody))
                hhas_evo = bool(re.search(r"\.evolutions\s*=\s*EVOLUTION\s*\(", hbody))
                # Inherit from earlier helper macro when nested (e.g. FLOETTE_NORMAL_INFO -> FLOETTE_MISC_INFO)
                for prev_h, (pnat, pabs, pis_r, pis_m, phas_evo) in helper_info_macros.items():
                    if re.search(rf"\b{re.escape(prev_h)}\b", hbody):
                        if hnat is None:
                            hnat = pnat
                        if habs[0] == "ABILITY_NONE":
                            habs = pabs
                        his_r = his_r or pis_r
                        his_m = his_m or pis_m
                        hhas_evo = hhas_evo or phas_evo
                helper_info_macros[hname] = (hnat, habs, his_r, his_m, hhas_evo)
                idx += 1
                continue
            dm = re.match(r"^\s*#define\s+([A-Z0-9_]+_SPECIES_INFO)\b", line)
            if not dm:
                idx += 1
                continue
            macro_name = dm.group(1)
            chunks = [line]
            while chunks[-1].rstrip().endswith("\\") and idx + 1 < len(file_lines):
                idx += 1
                chunks.append(file_lines[idx])
            macro_body = "\n".join(chunks)
            nat_m = re.search(r"\.natDexNum\s*=\s*(NATIONAL_DEX_[A-Z0-9_]+)", macro_body)
            nat_val = nat_m.group(1) if nat_m else None
            is_r = bool(re.search(r"\.isRestrictedLegendary\s*=\s*TRUE", macro_body))
            is_m = bool(re.search(r"\.isMythical\s*=\s*TRUE", macro_body))
            has_evo = bool(re.search(r"\.evolutions\s*=\s*EVOLUTION\s*\(", macro_body))
            abs_tuple = _extract_abilities_from_body(macro_body, ab_macros)
            for hname, (hnat, habs, his_r, his_m, hhas_evo) in helper_info_macros.items():
                if re.search(rf"\b{re.escape(hname)}\b", macro_body):
                    if nat_val is None:
                        nat_val = hnat
                    if abs_tuple[0] == "ABILITY_NONE":
                        abs_tuple = habs
                    is_r = is_r or his_r
                    is_m = is_m or his_m
                    has_evo = has_evo or hhas_evo
            if nat_val:
                macros[macro_name] = (nat_val, abs_tuple, is_r, is_m, has_evo)
            idx += 1

        for m in re.finditer(r"\[(SPECIES_[A-Z0-9_]+)\]\s*=\s*\{", txt):
            sym = m.group(1)
            body, _ = _extract_brace_block(txt, m.end() - 1)
            nat_m = re.search(r"\.natDexNum\s*=\s*(NATIONAL_DEX_[A-Z0-9_]+)", body)
            nat_val = nat_m.group(1) if nat_m else None
            abs_tuple = _extract_abilities_from_body(body, ab_macros)
            is_r = bool(re.search(r"\.isRestrictedLegendary\s*=\s*TRUE", body))
            is_m = bool(re.search(r"\.isMythical\s*=\s*TRUE", body))
            has_evo = bool(re.search(r"\.evolutions\s*=\s*EVOLUTION\s*\(", body))
            for hname, (hnat, habs, his_r, his_m, hhas_evo) in helper_info_macros.items():
                if re.search(rf"\b{re.escape(hname)}\b", body):
                    if nat_val is None:
                        nat_val = hnat
                    if abs_tuple[0] == "ABILITY_NONE":
                        abs_tuple = habs
                    is_r = is_r or his_r
                    is_m = is_m or his_m
                    has_evo = has_evo or hhas_evo
            if not nat_val:
                continue
            raw_info[sym] = SpeciesMeta(
                canonical=sym,
                nat_dex=nat_val,
                abilities=abs_tuple,
                is_restricted=is_r,
                is_mythical=is_m,
                has_evolution=has_evo,
            )

        for m in re.finditer(r"\[(SPECIES_[A-Z0-9_]+)\]\s*=\s*([A-Z0-9_]+_(?:SPECIES|MISC|BASE|NORMAL)_INFO)\s*(?:\(([^)]*)\))?", txt):
            sym, macro_name, arg_str = m.group(1), m.group(2), m.group(3) or ""
            if sym in raw_info:
                continue
            if macro_name in macros:
                nat_dex, abs_tuple, is_r, is_m, has_evo = macros[macro_name]
            elif macro_name in helper_info_macros and helper_info_macros[macro_name][0]:
                nat_dex, abs_tuple, is_r, is_m, has_evo = helper_info_macros[macro_name]
            else:
                continue
            if not abs_tuple[0].startswith("ABILITY_") or abs_tuple[0] == "ABILITY_NONE":
                ab_arg = re.search(r"\b(ABILITY_[A-Z0-9_]+)\b", arg_str)
                if ab_arg:
                    abs_tuple = (ab_arg.group(1), "ABILITY_NONE", "ABILITY_NONE")
            raw_info[sym] = SpeciesMeta(
                canonical=sym,
                nat_dex=nat_dex,
                abilities=abs_tuple,
                is_restricted=is_r,
                is_mythical=is_m,
                has_evolution=has_evo,
            )

    catalog: dict[str, SpeciesMeta] = dict(raw_info)
    for sym in valid_syms:
        if sym in catalog:
            continue
        cur = sym
        visited: set[str] = set()
        while cur not in raw_info and cur in aliases and cur not in visited:
            visited.add(cur)
            cur = aliases[cur]
        if cur in raw_info:
            catalog[sym] = raw_info[cur]

    if len(catalog) < 1000:
        raise ValueError(f"Expected >= 1000 species metadata entries, parsed only {len(catalog)}")
    return catalog


def _parse_balance_tables(
    repo_root: pathlib.Path,
    species_catalog: dict[str, SpeciesMeta],
) -> tuple[dict[str, set[str]], dict[str, tuple[str, str, str]]]:
    """Parse bonus_moves.tsv and species_overrides.tsv ability overrides.

    Args:
      repo_root: Repository root directory.
      species_catalog: Parsed vanilla species metadata map.
    Returns:
      Tuple (bonus_moves_by_canonical_species, balance_abilities_by_canonical_species).
    """
    bonus_by_sp: dict[str, set[str]] = {}
    bonus_path = repo_root / "tools" / "custom_balance" / "bonus_moves.tsv"
    if bonus_path.is_file():
        header_seen = False
        for raw in bonus_path.read_text(encoding="utf-8").splitlines():
            line = raw.strip()
            if not line or line.startswith("#"):
                continue
            cols = line.split("\t")
            if not header_seen:
                header_seen = True
                continue
            sp = cols[0].strip()
            canon = species_catalog[sp].canonical if sp in species_catalog else sp
            mset = bonus_by_sp.setdefault(canon, set())
            for mv in cols[1:5]:
                mv = mv.strip()
                if mv and mv != "MOVE_NONE":
                    mset.add(mv)

    bal_abilities: dict[str, tuple[str, str, str]] = {}
    ov_path = repo_root / "tools" / "custom_balance" / "species_overrides.tsv"
    if ov_path.is_file():
        header_seen = False
        for raw in ov_path.read_text(encoding="utf-8").splitlines():
            line = raw.strip()
            if not line or line.startswith("#"):
                continue
            cols = raw.split("\t")
            if not header_seen:
                header_seen = True
                continue
            sp = cols[0].strip()
            if sp not in species_catalog:
                continue
            base_ab = species_catalog[sp].abilities
            ab0 = cols[9].strip() if len(cols) > 9 and cols[9].strip() else base_ab[0]
            ab1 = cols[10].strip() if len(cols) > 10 and cols[10].strip() else base_ab[1]
            ab2 = cols[11].strip() if len(cols) > 11 and cols[11].strip() else base_ab[2]
            bal_abilities[species_catalog[sp].canonical] = (ab0, ab1, ab2)

    return bonus_by_sp, bal_abilities


def _parse_cond_expr(expr: str, *, allow_slot_passive: bool, loc: str) -> RosterCond:
    """Parse condition expression such as 'ALWAYS' or 'PASSIVE&CAULDRON>=3'.

    Args:
      expr: Condition expression string from TSV.
      allow_slot_passive: Whether PASSIVE_SLOT_ACTIVE is permitted in this context.
      loc: Human-readable TSV location for error reporting.
    Returns:
      Encoded RosterCond object.
    Raises:
      ValueError: On unknown tokens, conflicting flags, or invalid Cauldron bounds.
    """
    cleaned = expr.strip()
    if not cleaned or cleaned == "ALWAYS":
        return RosterCond(req_flags=0, forbid_flags=0, min_cauldron=0, raw_expr="ALWAYS")

    req_flags = 0
    forbid_flags = 0
    min_cauldron = 0

    for raw_tok in cleaned.split("&"):
        tok = raw_tok.strip()
        if not tok:
            raise ValueError(f"{loc}: empty token in condition '{expr}'")

        cm = re.match(r"^CAULDRON>=(\d+)$", tok)
        if cm:
            val = int(cm.group(1))
            if not (VALID_CAULDRON_MIN <= val <= VALID_CAULDRON_MAX):
                raise ValueError(f"{loc}: CAULDRON threshold {val} out of range [0..4]")
            if val > min_cauldron:
                min_cauldron = val
            continue

        negated = tok.startswith("!")
        key = tok[1:].strip() if negated else tok
        if key not in COND_FLAG_BITS:
            raise ValueError(f"{loc}: unknown condition flag '{tok}' in '{expr}'")
        if key == "PASSIVE_SLOT_ACTIVE" and not allow_slot_passive:
            raise ValueError(f"{loc}: PASSIVE_SLOT_ACTIVE is only allowed in overlays, not pool unlock_cond")

        bit = COND_FLAG_BITS[key][1]
        if negated:
            forbid_flags |= bit
        else:
            req_flags |= bit

    if (req_flags & forbid_flags) != 0:
        raise ValueError(f"{loc}: contradictory condition '{expr}'")

    return RosterCond(req_flags=req_flags, forbid_flags=forbid_flags, min_cauldron=min_cauldron, raw_expr=cleaned)


def _parse_bool01(raw: str, col_name: str, loc: str) -> bool:
    """Parse strict '0' or '1' boolean column."""
    val = raw.strip()
    if val == "0":
        return False
    if val == "1":
        return True
    raise ValueError(f"{loc}: column '{col_name}' must be '0' or '1', got '{raw}'")


def _parse_points(raw: str, loc: str) -> tuple[int, int, int, int, int, int]:
    """Parse 6 comma-separated Champions ability points (each 0..32, sum <= 66)."""
    parts = [p.strip() for p in raw.split(",")]
    if len(parts) != 6:
        raise ValueError(f"{loc}: points must have 6 comma-separated integers, got '{raw}'")
    vals = tuple(int(p) for p in parts)
    for v in vals:
        if not (0 <= v <= MAX_STAT_POINTS):
            raise ValueError(f"{loc}: stat point {v} out of range [0..{MAX_STAT_POINTS}]")
    if sum(vals) > MAX_TOTAL_POINTS:
        raise ValueError(f"{loc}: stat point total {sum(vals)} exceeds {MAX_TOTAL_POINTS}")
    return vals  # type: ignore[return-value]


def _parse_moves(raw: str, valid_moves: set[str], loc: str) -> tuple[str, str, str, str]:
    """Parse 4 MOVE_* slots (trailing MOVE_NONE padding allowed for limited-movepool species)."""
    parts = [p.strip() for p in raw.split(",")]
    if len(parts) != 4:
        raise ValueError(f"{loc}: moves must have 4 comma-separated MOVE_* names, got '{raw}'")
    seen: set[str] = set()
    saw_none = False
    for idx, mv in enumerate(parts):
        if mv == "MOVE_NONE":
            if idx == 0:
                raise ValueError(f"{loc}: first move slot cannot be MOVE_NONE")
            saw_none = True
            continue
        if saw_none:
            raise ValueError(f"{loc}: non-empty move '{mv}' cannot follow MOVE_NONE padding")
        if mv not in valid_moves:
            raise ValueError(f"{loc}: unknown move '{mv}'")
        if mv in seen:
            raise ValueError(f"{loc}: duplicate move '{mv}'")
        seen.add(mv)
    return (parts[0], parts[1], parts[2], parts[3])


def _read_pools_tsv(
    path: pathlib.Path,
    tr_classes: set[str],
    tr_pics: set[str],
) -> list[PoolRow]:
    """Read and validate structural fields of rosters_pools.tsv."""
    if not path.is_file():
        raise FileNotFoundError(f"rosters_pools.tsv not found: {path}")

    header_seen = False
    pools: list[PoolRow] = []
    seen_ids: set[str] = set()

    for lineno, raw in enumerate(path.read_text(encoding="utf-8").splitlines(), start=1):
        stripped = raw.strip()
        if not stripped or stripped.startswith("#"):
            continue
        cols = raw.split("\t")
        if not header_seen:
            if tuple(c.strip() for c in cols) != POOLS_HEADER:
                raise ValueError(f"{path}:{lineno}: header mismatch: expected {POOLS_HEADER}, got {tuple(cols)}")
            header_seen = True
            continue
        if len(cols) != len(POOLS_HEADER):
            raise ValueError(f"{path}:{lineno}: expected {len(POOLS_HEADER)} columns, got {len(cols)}")

        loc = f"{path.name}:{lineno}"
        row = dict(zip(POOLS_HEADER, [c.strip() for c in cols]))
        pid = row["pool_id"]
        if not re.match(r"^[a-z0-9_]+$", pid):
            raise ValueError(f"{loc}: invalid pool_id '{pid}'")
        if pid in seen_ids:
            raise ValueError(f"{loc}: duplicate pool_id '{pid}'")
        seen_ids.add(pid)

        if row["pool_group"] not in POOL_GROUP_MAP:
            raise ValueError(f"{loc}: unknown pool_group '{row['pool_group']}'")
        if row["format"] not in FORMAT_MAP:
            raise ValueError(f"{loc}: unknown format '{row['format']}'")
        if row["round_band"] not in ROUND_BAND_MAP:
            raise ValueError(f"{loc}: unknown round_band '{row['round_band']}'")
        if row["ai_style"] not in AI_STYLE_MAP:
            raise ValueError(f"{loc}: unknown ai_style '{row['ai_style']}'")

        arch_idx = int(row["archetype_idx"])
        if not (0 <= arch_idx <= 5):
            raise ValueError(f"{loc}: archetype_idx {arch_idx} out of [0..5]")
        is_leader = _parse_bool01(row["is_leader"], "is_leader", loc)
        if is_leader and arch_idx != 0:
            raise ValueError(f"{loc}: leader pool must use archetype_idx=0 (fixed boss policy)")

        if not row["name_utf8"] or not row["archetype_utf8"]:
            raise ValueError(f"{loc}: name_utf8 and archetype_utf8 must be non-empty")
        if not re.match(r"^[A-Z0-9 .'-]{1,12}$", row["gba_name"]):
            raise ValueError(f"{loc}: gba_name '{row['gba_name']}' must be uppercase ASCII (1..12 chars)")
        if row["trainer_class"] not in tr_classes:
            raise ValueError(f"{loc}: unknown trainer_class '{row['trainer_class']}'")
        if row["trainer_pic"] not in tr_pics:
            raise ValueError(f"{loc}: unknown trainer_pic '{row['trainer_pic']}'")

        unlock_cond = _parse_cond_expr(row["unlock_cond"], allow_slot_passive=False, loc=loc)
        pools.append(
            PoolRow(
                pool_id=pid,
                pool_group=row["pool_group"],
                format=row["format"],
                trainer_id=row["trainer_id"],
                round_band=row["round_band"],
                archetype_idx=arch_idx,
                ai_style=row["ai_style"],
                unlock_cond=unlock_cond,
                name_utf8=row["name_utf8"],
                archetype_utf8=row["archetype_utf8"],
                gba_name=row["gba_name"],
                trainer_class=row["trainer_class"],
                trainer_pic=row["trainer_pic"],
                is_leader=is_leader,
                notes=row["notes"],
            )
        )

    if not header_seen:
        raise ValueError(f"{path}: missing header row")
    return pools


def _check_ev_rationale_item_consistency(
    set_id: str,
    item: str,
    ev_rationale: str,
    loc: str,
) -> None:
    """Ensure ev_rationale does not reference a different held item than the set's item column.

    Args:
      set_id: Set identifier for diagnostic messages.
      item: Canonical ITEM_* symbol on the set row.
      ev_rationale: Japanese EV/build rationale string.
      loc: Human-readable TSV location prefix.
    Raises:
      ValueError: If ev_rationale names a conflicting held item keyword.
    """
    for kw, expected in EV_RATIONALE_ITEM_KEYWORDS:
        if kw not in ev_rationale or item == expected:
            continue
        if kw == "珠" and any(x in ev_rationale for x in ("真珠", "宝珠", "こんごうだま", "しらたま", "はっきんだま")):
            continue
        if kw == "眼鏡" and any(x in ev_rationale for x in ("黒い眼鏡", "色眼鏡")):
            continue
        if kw == "スカーフ" and "シルクのスカーフ" in ev_rationale:
            continue
        if kw == "ハチマキ" and any(x in ev_rationale for x in ("力のハチマキ", "きあいのハチマキ")):
            continue
        if kw == "ブースト" and any(
            x in ev_rationale
            for x in ("ビーストブースト", "エボルブースト", "サイコブースト", "クォーク", "ブーストなし", "ブースト無し")
        ):
            continue
        if kw == "ゴツメ" and any(x in ev_rationale for x in ("ゴツメ回避", "ゴツメ対策", "ゴツメ無効")):
            continue
        raise ValueError(
            f"{loc}: set '{set_id}' item={item} conflicts with ev_rationale keyword '{kw}' "
            f"(expected {expected}): {ev_rationale}"
        )


def _read_sets_tsv(
    path: pathlib.Path,
    species_catalog: dict[str, SpeciesMeta],
    items_meta: dict[str, ItemMeta],
    valid_moves: set[str],
    valid_natures: set[str],
    valid_types: set[str],
) -> tuple[list[SetRow], dict[str, SetRow]]:
    """Read and validate the deduplicated competitive set dictionary (rosters_sets.tsv).

    Returns:
      Tuple (ordered SetRow list, lookup dict keyed by set_id).
    Raises:
      FileNotFoundError: When rosters_sets.tsv does not exist.
      ValueError: On any malformed column, unknown symbol, duplicate set_id, or zero weight.
    """
    if not path.is_file():
        raise FileNotFoundError(f"rosters_sets.tsv not found: {path}")

    header_seen = False
    is_v2_header = False
    raw_rows: list[tuple[int, dict[str, str]]] = []
    seen_ids: set[str] = set()

    for lineno, raw in enumerate(path.read_text(encoding="utf-8").splitlines(), start=1):
        stripped = raw.strip()
        if not stripped or stripped.startswith("#"):
            continue
        cols = raw.split("\t")
        if not header_seen:
            hdr = tuple(c.strip() for c in cols)
            if hdr == SETS_HEADER:
                is_v2_header = False
            elif hdr == SETS_HEADER_V2:
                is_v2_header = True
            else:
                raise ValueError(
                    f"{path}:{lineno}: header mismatch: expected {SETS_HEADER} or {SETS_HEADER_V2}, got {hdr}"
                )
            header_seen = True
            continue
        if is_v2_header:
            if not (len(SETS_HEADER) <= len(cols) <= len(SETS_HEADER_V2)):
                raise ValueError(
                    f"{path}:{lineno}: expected {len(SETS_HEADER)}..{len(SETS_HEADER_V2)} columns, got {len(cols)}"
                )
            padded = [c.strip() for c in cols] + [""] * (len(SETS_HEADER_V2) - len(cols))
            row = dict(zip(SETS_HEADER_V2, padded))
        else:
            if len(cols) != len(SETS_HEADER):
                raise ValueError(f"{path}:{lineno}: expected {len(SETS_HEADER)} columns, got {len(cols)}")
            row = dict(zip(SETS_HEADER, [c.strip() for c in cols]))
            row["cond_expr"] = ""
            row["base_set_id"] = ""

        loc = f"{path.name}:{lineno}"
        set_id = row["set_id"]
        if not re.match(r"^[a-z0-9_]+$", set_id):
            raise ValueError(f"{loc}: invalid set_id '{set_id}'")
        if set_id in seen_ids:
            raise ValueError(f"{loc}: duplicate set_id '{set_id}'")
        seen_ids.add(set_id)
        raw_rows.append((lineno, row))

    raw_by_id: dict[str, dict[str, str]] = {r["set_id"]: r for _, r in raw_rows}
    ordered: list[SetRow] = []
    by_id: dict[str, SetRow] = {}
    inherit_fields = (
        "item",
        "ability_slot",
        "nature",
        "tera_type",
        "iv_speed_zero",
        "dmax_level",
        "gmax_factor",
        "is_shiny",
        "points",
        "moves",
    )

    for lineno, row in raw_rows:
        loc = f"{path.name}:{lineno}"
        set_id = row["set_id"]
        base_set_id = row.get("base_set_id", "").strip()
        eff_row = dict(row)
        if base_set_id:
            if base_set_id == set_id:
                raise ValueError(f"{loc}: set '{set_id}' cannot inherit from itself")
            parent_raw = raw_by_id.get(base_set_id)
            if parent_raw is None:
                raise ValueError(f"{loc}: set '{set_id}' references unknown base_set_id '{base_set_id}'")
            if parent_raw.get("base_set_id", "").strip():
                raise ValueError(
                    f"{loc}: set '{set_id}' chains inheritance through '{base_set_id}' (max depth 1)"
                )
            if eff_row["species"] and eff_row["species"] != parent_raw["species"]:
                raise ValueError(
                    f"{loc}: set '{set_id}' species '{eff_row['species']}' != base '{base_set_id}' species '{parent_raw['species']}'"
                )
            if not eff_row["species"]:
                eff_row["species"] = parent_raw["species"]
            if eff_row["format"] and eff_row["format"] != parent_raw["format"]:
                raise ValueError(
                    f"{loc}: set '{set_id}' format '{eff_row['format']}' != base '{base_set_id}' format '{parent_raw['format']}'"
                )
            if not eff_row["format"]:
                eff_row["format"] = parent_raw["format"]
            for field in inherit_fields:
                if not eff_row[field]:
                    eff_row[field] = parent_raw[field]

        sp = eff_row["species"]
        if sp not in species_catalog:
            raise ValueError(f"{loc}: unknown species '{sp}'")

        fmt = eff_row["format"]
        if fmt not in FORMAT_MAP:
            raise ValueError(f"{loc}: unknown format '{fmt}'")

        raw_scope = [tok.strip() for tok in eff_row["pool_scope"].split(",") if tok.strip()]
        if not raw_scope:
            raise ValueError(f"{loc}: pool_scope must be non-empty")
        if "ALL" in raw_scope:
            if len(raw_scope) != 1:
                raise ValueError(f"{loc}: pool_scope 'ALL' cannot be combined with specific groups")
            pool_scope = ("ALL",)
        elif "RANK_POOL" in raw_scope:
            if len(raw_scope) != 1:
                raise ValueError(f"{loc}: pool_scope 'RANK_POOL' cannot be combined with specific groups")
            pool_scope = ("RANK_POOL",)
        else:
            for g in raw_scope:
                if g not in POOL_GROUP_MAP:
                    raise ValueError(f"{loc}: unknown pool_scope group '{g}'")
            pool_scope = tuple(sorted(set(raw_scope)))

        compat_tag = eff_row["compat_tag"]
        if not re.match(r"^[A-Z0-9_]+$", compat_tag):
            raise ValueError(f"{loc}: invalid compat_tag '{compat_tag}'")

        weight = int(eff_row["weight"])
        if not (1 <= weight <= MAX_SET_WEIGHT):
            raise ValueError(f"{loc}: weight {weight} out of [1..{MAX_SET_WEIGHT}]")

        diff_kind = eff_row["diff_kind"]
        if diff_kind not in VALID_DIFF_KINDS:
            raise ValueError(f"{loc}: unknown diff_kind '{diff_kind}'")

        item = eff_row["item"]
        if item != "ITEM_NONE":
            if item not in items_meta:
                raise ValueError(f"{loc}: unknown item '{item}'")
            im = items_meta[item]
            if im.is_mail or im.pocket in UNALLOWED_ITEM_POCKETS:
                raise ValueError(f"{loc}: disallowed held item '{item}' (pocket={im.pocket})")

        ability_slot = int(eff_row["ability_slot"])
        if ability_slot not in (0, 1, 2):
            raise ValueError(f"{loc}: ability_slot {ability_slot} out of [0..2]")

        nature = eff_row["nature"]
        if nature not in valid_natures:
            raise ValueError(f"{loc}: unknown nature '{nature}'")

        tera_type = eff_row["tera_type"]
        if tera_type not in valid_types:
            raise ValueError(f"{loc}: unknown tera_type '{tera_type}'")

        iv_speed_zero = _parse_bool01(eff_row["iv_speed_zero"], "iv_speed_zero", loc)
        dmax_level = int(eff_row["dmax_level"])
        if dmax_level not in (0, 10):
            raise ValueError(f"{loc}: dmax_level must be 0 or 10, got {dmax_level}")
        gmax_factor = _parse_bool01(eff_row["gmax_factor"], "gmax_factor", loc)
        is_shiny = _parse_bool01(eff_row["is_shiny"], "is_shiny", loc)
        points = _parse_points(eff_row["points"], loc)
        moves = _parse_moves(eff_row["moves"], valid_moves, loc)

        ev_rationale = eff_row["ev_rationale"]
        if not ev_rationale:
            raise ValueError(f"{loc}: ev_rationale must be non-empty")

        raw_cond = eff_row.get("cond_expr", "").strip() or "ALWAYS"
        parsed_cond = _parse_cond_expr(raw_cond, allow_slot_passive=True, loc=loc)
        if parsed_cond.forbid_flags != 0 or parsed_cond.min_cauldron != 0:
            raise ValueError(
                f"{loc}: set '{set_id}' cond_expr '{raw_cond}' only supports positive reqFlags (no '!' or CAULDRON>=N)"
            )

        # Require dmax_level=10 on Dynamax-exclusive scoped sets (GIMMICK_OPEN / STARVIEW_ALL)
        # so all 6 party slots remain situationally Dynamax-eligible.
        if set(pool_scope).issubset(DYNAMAX_LEGAL_POOL_GROUPS) and dmax_level != 10:
            raise ValueError(
                f"{loc}: set '{set_id}' scoped to {pool_scope} must set dmax_level=10, got {dmax_level}"
            )

        # Prevent stale item mentions in ev_rationale after Item Clause edits.
        _check_ev_rationale_item_consistency(set_id, item, ev_rationale, loc)

        srow = SetRow(
            set_id=set_id,
            species=sp,
            format=fmt,
            pool_scope=pool_scope,
            compat_tag=compat_tag,
            weight=weight,
            diff_kind=diff_kind,
            item=item,
            ability_slot=ability_slot,
            nature=nature,
            tera_type=tera_type,
            iv_speed_zero=iv_speed_zero,
            dmax_level=dmax_level,
            gmax_factor=gmax_factor,
            is_shiny=is_shiny,
            points=points,
            moves=moves,
            ev_rationale=ev_rationale,
            req_flags=parsed_cond.req_flags,
            cond_expr=parsed_cond.raw_expr,
            base_set_id=base_set_id,
        )
        ordered.append(srow)
        by_id[set_id] = srow

    if not header_seen:
        raise ValueError(f"{path}: missing header row")
    return ordered, by_id


def _read_members_tsv(
    path: pathlib.Path,
    pools_by_id: dict[str, PoolRow],
    sets_by_id: dict[str, SetRow],
    species_catalog: dict[str, SpeciesMeta],
) -> dict[str, list[MemberRow]]:
    """Read and structurally parse rosters_members.tsv grouped by pool_id."""
    if not path.is_file():
        raise FileNotFoundError(f"rosters_members.tsv not found: {path}")

    header_seen = False
    by_pool: dict[str, list[MemberRow]] = {pid: [] for pid in pools_by_id}

    for lineno, raw in enumerate(path.read_text(encoding="utf-8").splitlines(), start=1):
        stripped = raw.strip()
        if not stripped or stripped.startswith("#"):
            continue
        cols = raw.split("\t")
        if not header_seen:
            if tuple(c.strip() for c in cols) != MEMBERS_HEADER:
                raise ValueError(f"{path}:{lineno}: header mismatch: expected {MEMBERS_HEADER}, got {tuple(cols)}")
            header_seen = True
            continue
        if len(cols) != len(MEMBERS_HEADER):
            raise ValueError(f"{path}:{lineno}: expected {len(MEMBERS_HEADER)} columns, got {len(cols)}")

        loc = f"{path.name}:{lineno}"
        row = dict(zip(MEMBERS_HEADER, [c.strip() for c in cols]))
        pid = row["pool_id"]
        if pid not in pools_by_id:
            raise ValueError(f"{loc}: unknown pool_id '{pid}'")
        pool = pools_by_id[pid]

        slot_id = int(row["slot_id"])
        if not (0 <= slot_id < MAX_POOL_MEMBERS):
            raise ValueError(f"{loc}: slot_id {slot_id} out of [0..{MAX_POOL_MEMBERS - 1}]")

        must_include = _parse_bool01(row["must_include"], "must_include", loc)
        battle_core = _parse_bool01(row["battle_core"], "battle_core", loc)
        decoy_flag = _parse_bool01(row["decoy_flag"], "decoy_flag", loc)
        if battle_core and decoy_flag:
            raise ValueError(f"{loc}: battle_core=1 and decoy_flag=1 cannot both be set")

        role_tags = tuple(t.strip() for t in row["role_tag"].split(",") if t.strip())
        if not role_tags:
            raise ValueError(f"{loc}: role_tag must be non-empty")
        for rt in role_tags:
            if rt not in VALID_ROLE_TAGS:
                raise ValueError(f"{loc}: unknown role_tag '{rt}'")

        requires_tags = tuple(t.strip() for t in row["requires_tag"].split(",") if t.strip())
        for reqt in requires_tags:
            if reqt not in VALID_ROLE_TAGS:
                raise ValueError(f"{loc}: unknown requires_tag '{reqt}'")

        sp = row["species"]
        if sp not in species_catalog:
            raise ValueError(f"{loc}: unknown species '{sp}'")

        set_ids = tuple(s.strip() for s in row["set_ids"].split(",") if s.strip())
        if not (1 <= len(set_ids) <= MAX_MEMBER_SET_REFS):
            raise ValueError(f"{loc}: set_ids count {len(set_ids)} out of [1..{MAX_MEMBER_SET_REFS}]")
        if len(set(set_ids)) != len(set_ids):
            raise ValueError(f"{loc}: duplicate set_id in '{row['set_ids']}'")

        for sid in set_ids:
            if sid not in sets_by_id:
                raise ValueError(f"{loc}: unknown set_id '{sid}'")
            srow = sets_by_id[sid]
            if srow.species != sp:
                raise ValueError(
                    f"{loc}: set_id '{sid}' species '{srow.species}' does not match slot species '{sp}'"
                )
            if srow.format != pool.format:
                raise ValueError(
                    f"{loc}: set_id '{sid}' format '{srow.format}' does not match pool format '{pool.format}'"
                )
            if srow.pool_scope != ("ALL",) and pool.pool_group not in srow.pool_scope:
                raise ValueError(
                    f"{loc}: set_id '{sid}' pool_scope {srow.pool_scope} excludes pool_group '{pool.pool_group}'"
                )

        by_pool[pid].append(
            MemberRow(
                pool_id=pid,
                slot_id=slot_id,
                must_include=must_include,
                role_tags=role_tags,
                requires_tags=requires_tags,
                battle_core=battle_core,
                decoy_flag=decoy_flag,
                species=sp,
                set_ids=set_ids,
                notes=row["notes"],
            )
        )

    if not header_seen:
        raise ValueError(f"{path}: missing header row")
    return by_pool


def _read_overlays_tsv(
    path: pathlib.Path,
    pool_ids: set[str],
    species_catalog: dict[str, SpeciesMeta],
    items_meta: dict[str, ItemMeta],
    valid_moves: set[str],
    valid_natures: set[str],
    valid_types: set[str],
) -> dict[str, list[OverlayRow]]:
    """Read and structurally parse rosters_overlays.tsv grouped by pool_id."""
    if not path.is_file():
        raise FileNotFoundError(f"rosters_overlays.tsv not found: {path}")

    header_seen = False
    by_pool: dict[str, list[OverlayRow]] = {pid: [] for pid in pool_ids}

    for lineno, raw in enumerate(path.read_text(encoding="utf-8").splitlines(), start=1):
        stripped = raw.strip()
        if not stripped or stripped.startswith("#"):
            continue
        cols = raw.split("\t")
        if not header_seen:
            if tuple(c.strip() for c in cols) != OVERLAYS_HEADER:
                raise ValueError(f"{path}:{lineno}: header mismatch: expected {OVERLAYS_HEADER}, got {tuple(cols)}")
            header_seen = True
            continue
        if len(cols) != len(OVERLAYS_HEADER):
            raise ValueError(f"{path}:{lineno}: expected {len(OVERLAYS_HEADER)} columns, got {len(cols)}")

        loc = f"{path.name}:{lineno}"
        row = dict(zip(OVERLAYS_HEADER, [c.strip() for c in cols]))
        pid = row["pool_id"]
        if pid not in pool_ids:
            raise ValueError(f"{loc}: unknown pool_id '{pid}'")

        slot_id = int(row["slot_id"])
        if not (0 <= slot_id < MAX_POOL_MEMBERS):
            raise ValueError(f"{loc}: slot_id {slot_id} out of [0..{MAX_POOL_MEMBERS - 1}]")

        priority = int(row["priority"])
        if not (0 <= priority <= 255):
            raise ValueError(f"{loc}: priority {priority} out of [0..255]")

        cond = _parse_cond_expr(row["cond_expr"], allow_slot_passive=True, loc=loc)
        fmask = 0

        species = "SPECIES_NONE"
        if row["species"]:
            if row["species"] not in species_catalog:
                raise ValueError(f"{loc}: unknown overlay species '{row['species']}'")
            species = row["species"]
            fmask |= OVL_FIELD_SPECIES

        item = "ITEM_NONE"
        if row["item"]:
            if row["item"] != "ITEM_NONE":
                if row["item"] not in items_meta:
                    raise ValueError(f"{loc}: unknown overlay item '{row['item']}'")
                im = items_meta[row["item"]]
                if im.is_mail or im.pocket in UNALLOWED_ITEM_POCKETS:
                    raise ValueError(f"{loc}: disallowed overlay item '{row['item']}'")
            item = row["item"]
            fmask |= OVL_FIELD_ITEM

        ability_slot = 0
        if row["ability_slot"]:
            ability_slot = int(row["ability_slot"])
            if ability_slot not in (0, 1, 2):
                raise ValueError(f"{loc}: overlay ability_slot {ability_slot} out of [0..2]")
            fmask |= OVL_FIELD_ABILITY_SLOT

        nature = "NATURE_HARDY"
        if row["nature"]:
            if row["nature"] not in valid_natures:
                raise ValueError(f"{loc}: unknown overlay nature '{row['nature']}'")
            nature = row["nature"]
            fmask |= OVL_FIELD_NATURE

        tera_type = "TYPE_NORMAL"
        if row["tera_type"]:
            if row["tera_type"] not in valid_types:
                raise ValueError(f"{loc}: unknown overlay tera_type '{row['tera_type']}'")
            tera_type = row["tera_type"]
            fmask |= OVL_FIELD_TERA_TYPE

        iv_speed_zero = False
        if row["iv_speed_zero"]:
            iv_speed_zero = _parse_bool01(row["iv_speed_zero"], "iv_speed_zero", loc)
            fmask |= OVL_FIELD_IV_SPEED_ZERO

        dmax_level = 0
        if row["dmax_level"]:
            dmax_level = int(row["dmax_level"])
            if dmax_level not in (0, 10):
                raise ValueError(f"{loc}: overlay dmax_level must be 0 or 10")
            fmask |= OVL_FIELD_DMAX_LEVEL

        gmax_factor = False
        if row["gmax_factor"]:
            gmax_factor = _parse_bool01(row["gmax_factor"], "gmax_factor", loc)
            fmask |= OVL_FIELD_GMAX_FACTOR

        is_shiny = False
        if row["is_shiny"]:
            is_shiny = _parse_bool01(row["is_shiny"], "is_shiny", loc)
            fmask |= OVL_FIELD_IS_SHINY

        points = (0, 0, 0, 0, 0, 0)
        if row["points"]:
            points = _parse_points(row["points"], loc)
            fmask |= OVL_FIELD_POINTS

        moves = ("MOVE_NONE", "MOVE_NONE", "MOVE_NONE", "MOVE_NONE")
        if row["moves"]:
            moves = _parse_moves(row["moves"], valid_moves, loc)
            fmask |= OVL_FIELD_MOVES

        battle_core = False
        if row["battle_core"]:
            battle_core = _parse_bool01(row["battle_core"], "battle_core", loc)
            fmask |= OVL_FIELD_BATTLE_CORE

        decoy_flag = False
        if row["decoy_flag"]:
            decoy_flag = _parse_bool01(row["decoy_flag"], "decoy_flag", loc)
            fmask |= OVL_FIELD_DECOY_FLAG

        if fmask == 0:
            raise ValueError(f"{loc}: overlay modifies no fields")

        by_pool[pid].append(
            OverlayRow(
                pool_id=pid,
                slot_id=slot_id,
                priority=priority,
                cond=cond,
                field_mask=fmask,
                species=species,
                item=item,
                ability_slot=ability_slot,
                nature=nature,
                tera_type=tera_type,
                iv_speed_zero=iv_speed_zero,
                dmax_level=dmax_level,
                gmax_factor=gmax_factor,
                is_shiny=is_shiny,
                points=points,
                moves=moves,
                battle_core=battle_core,
                decoy_flag=decoy_flag,
                rationale=row["rationale"],
            )
        )

    if not header_seen:
        raise ValueError(f"{path}: missing header row")
    return by_pool


def _cond_matches(cond: RosterCond, active_flags: int, cauldron: int) -> bool:
    """Evaluate RosterCond against a concrete runtime condition state."""
    if cauldron < cond.min_cauldron:
        return False
    if (active_flags & cond.req_flags) != cond.req_flags:
        return False
    if (active_flags & cond.forbid_flags) != 0:
        return False
    return True


def _bind_member_set(member: MemberRow, srow: SetRow) -> ResolvedSlotSpec:
    """Materialize a MemberRow bound to one SetRow before applying overlays."""
    return ResolvedSlotSpec(
        slot_id=member.slot_id,
        role_tags=member.role_tags,
        requires_tags=member.requires_tags,
        battle_core=member.battle_core,
        decoy_flag=member.decoy_flag,
        species=srow.species,
        item=srow.item,
        ability_slot=srow.ability_slot,
        nature=srow.nature,
        tera_type=srow.tera_type,
        iv_speed_zero=srow.iv_speed_zero,
        dmax_level=srow.dmax_level,
        gmax_factor=srow.gmax_factor,
        is_shiny=srow.is_shiny,
        points=srow.points,
        moves=srow.moves,
    )


def _apply_overlay(spec: ResolvedSlotSpec, ovl: OverlayRow) -> ResolvedSlotSpec:
    """Apply a single OverlayRow onto a ResolvedSlotSpec, returning a new ResolvedSlotSpec."""
    m = ovl.field_mask
    return replace(
        spec,
        species=ovl.species if (m & OVL_FIELD_SPECIES) else spec.species,
        item=ovl.item if (m & OVL_FIELD_ITEM) else spec.item,
        ability_slot=ovl.ability_slot if (m & OVL_FIELD_ABILITY_SLOT) else spec.ability_slot,
        nature=ovl.nature if (m & OVL_FIELD_NATURE) else spec.nature,
        tera_type=ovl.tera_type if (m & OVL_FIELD_TERA_TYPE) else spec.tera_type,
        iv_speed_zero=ovl.iv_speed_zero if (m & OVL_FIELD_IV_SPEED_ZERO) else spec.iv_speed_zero,
        dmax_level=ovl.dmax_level if (m & OVL_FIELD_DMAX_LEVEL) else spec.dmax_level,
        gmax_factor=ovl.gmax_factor if (m & OVL_FIELD_GMAX_FACTOR) else spec.gmax_factor,
        is_shiny=ovl.is_shiny if (m & OVL_FIELD_IS_SHINY) else spec.is_shiny,
        points=ovl.points if (m & OVL_FIELD_POINTS) else spec.points,
        moves=ovl.moves if (m & OVL_FIELD_MOVES) else spec.moves,
        battle_core=ovl.battle_core if (m & OVL_FIELD_BATTLE_CORE) else spec.battle_core,
        decoy_flag=ovl.decoy_flag if (m & OVL_FIELD_DECOY_FLAG) else spec.decoy_flag,
    )


def _check_single_slot_spec(
    pool: PoolRow,
    m: ResolvedSlotSpec,
    active_flags: int,
    species_catalog: dict[str, SpeciesMeta],
    items_meta: dict[str, ItemMeta],
    bonus_by_sp: dict[str, set[str]],
    bal_abilities: dict[str, tuple[str, str, str]],
    context_label: str,
) -> list[str]:
    """Validate per-slot legality invariants independent of teammates."""
    errors: list[str] = []
    sm = species_catalog[m.species]
    bal_ab_on = (active_flags & COND_FLAG_BITS["BAL_ABILITY"][1]) != 0
    bonus_on = (active_flags & COND_FLAG_BITS["BONUS"][1]) != 0
    gimmick_none = (active_flags & COND_FLAG_BITS["GIMMICK_NONE"][1]) != 0

    if m.item != "ITEM_NONE":
        if gimmick_none and items_meta[m.item].hold_effect in GIMMICK_HOLD_EFFECTS:
            errors.append(f"{context_label}: gimmick item {m.item} disallowed when GIMMICK_NONE")

    if m.battle_core and m.decoy_flag:
        errors.append(f"{context_label}: slot {m.slot_id} sets both battle_core and decoy_flag")

    eff_ab = bal_abilities.get(sm.canonical, sm.abilities) if bal_ab_on else sm.abilities
    if eff_ab[m.ability_slot] == "ABILITY_NONE":
        errors.append(
            f"{context_label}: slot {m.slot_id} ({m.species}) ability_slot={m.ability_slot} resolves to ABILITY_NONE"
        )

    non_none_moves = [mv for mv in m.moves if mv != "MOVE_NONE"]
    if not non_none_moves or len(set(non_none_moves)) != len(non_none_moves):
        errors.append(f"{context_label}: slot {m.slot_id} ({m.species}) has duplicate or empty moves")

    if not bonus_on:
        sp_bonus = bonus_by_sp.get(sm.canonical, set())
        for mv in m.moves:
            if mv in sp_bonus:
                errors.append(
                    f"{context_label}: slot {m.slot_id} ({m.species}) uses bonus move {mv} when BONUS is OFF"
                )

    if pool.format == "SINGLES":
        for t in m.role_tags + m.requires_tags:
            if t in DOUBLES_ONLY_TAGS:
                errors.append(f"{context_label}: Singles slot {m.slot_id} uses Doubles-only tag '{t}'")

    return errors


def _check_combo_team_constraints(
    pool: PoolRow,
    six_primary: tuple[ResolvedSlotSpec, ...],
    species_catalog: dict[str, SpeciesMeta],
    context_label: str,
) -> list[str]:
    """Check Species Clause, requires_tag, Restricted/Mythical limits, and Survival offense."""
    errors: list[str] = []
    seen_natdex: set[str] = set()
    all_role_tags: set[str] = set()
    restricted_count = 0
    mythical_count = 0
    survival_offense_count = 0

    for m in six_primary:
        sm = species_catalog[m.species]
        if sm.nat_dex in seen_natdex:
            errors.append(f"{context_label}: Species Clause duplicate {sm.nat_dex} ({m.species})")
        seen_natdex.add(sm.nat_dex)

        if sm.is_restricted:
            restricted_count += 1
        if sm.is_mythical:
            mythical_count += 1

        all_role_tags.update(m.role_tags)
        if any(t in OFFENSIVE_SURVIVAL_TAGS for t in m.role_tags):
            survival_offense_count += 1

    for m in six_primary:
        for req_tag in m.requires_tags:
            if req_tag not in all_role_tags:
                errors.append(f"{context_label}: slot {m.slot_id} ({m.species}) missing required tag '{req_tag}'")

    if pool.pool_group in (
        "GATE_STD",
        "SUNSET_NO_GIMMICK",
        "REVERSE_INVERSE",
        "SURVIVAL_ENDURANCE",
        "FACTORY_LEADER",
        "GIMMICK_OPEN",
    ):
        if restricted_count > 0 or mythical_count > 0:
            errors.append(
                f"{context_label}: {pool.pool_group} forbids Restricted ({restricted_count}) and Mythical ({mythical_count})"
            )
    elif pool.pool_group == "CASTLE_GS":
        if restricted_count > 2 or mythical_count > 0:
            errors.append(
                f"{context_label}: CASTLE_GS requires restricted<=2 ({restricted_count}) and mythical==0 ({mythical_count})"
            )

    if pool.pool_group == "SURVIVAL_ENDURANCE" and survival_offense_count < 2:
        errors.append(
            f"{context_label}: SURVIVAL_ENDURANCE requires >=2 offensive role slots, got {survival_offense_count}"
        )

    return errors


def _check_greedy_item_clause(
    ordered_slots: list[MemberRow],
    slot_item_pairs: dict[int, list[tuple[str, str, str]]],
    context_label: str,
    reachable_sets: set[tuple[int, str]] | None = None,
) -> str | None:
    """Adversarially verify fewest-first greedy set selection never hits an Item Clause dead end.

    Args:
      ordered_slots: The 6 combo members sorted by (len(set_ids), slot_id), matching runtime C.
      slot_item_pairs: Maps slot_id -> list of (set_id, pass1_item, pass2_item).
      context_label: Human-readable diagnostic prefix.
      reachable_sets: Optional output set collecting (slot_id, set_id) pairs reachable without collision.
    Returns:
      Error string if any valid runtime pick sequence hits a dead end or Pass-2 item duplicate,
      otherwise None.
    """
    memo: set[tuple[int, frozenset[str], frozenset[str]]] = set()

    def dfs(depth: int, used_p1: frozenset[str], used_final: frozenset[str]) -> str | None:
        if depth == len(ordered_slots):
            return None
        state_key = (depth, used_p1, used_final)
        if state_key in memo:
            return None

        slot = ordered_slots[depth]
        candidates = slot_item_pairs[slot.slot_id]
        available = [
            (sid, p1, p2)
            for (sid, p1, p2) in candidates
            if p1 == "ITEM_NONE" or p1 not in used_p1
        ]
        if not available:
            items_desc = ", ".join(f"{sid}:{p1}" for sid, p1, _ in candidates)
            return (
                f"{context_label}: Item Clause dead-end on slot {slot.slot_id} ({slot.species}); "
                f"candidates [{items_desc}] all collide with earlier used items {sorted(used_p1)}"
            )

        # Deduplicate recursive branches by (p1_item, p2_item) while tracking reachability for all sets.
        seen_pair: set[tuple[str, str]] = set()
        for sid, p1, p2 in available:
            if p2 != "ITEM_NONE" and p2 in used_final:
                return (
                    f"{context_label}: Item Clause duplicate {p2} after Pass-2 overlay on slot "
                    f"{slot.slot_id} ({slot.species}, set={sid})"
                )
            if reachable_sets is not None:
                reachable_sets.add((slot.slot_id, sid))
            if (p1, p2) in seen_pair:
                continue
            seen_pair.add((p1, p2))
            next_p1 = used_p1 if p1 == "ITEM_NONE" else (used_p1 | {p1})
            next_final = used_final if p2 == "ITEM_NONE" else (used_final | {p2})
            err = dfs(depth + 1, next_p1, next_final)
            if err is not None:
                return err

        memo.add(state_key)
        return None

    return dfs(0, frozenset(), frozenset())


def _default_gimmick_flag_for_group(pool_group: str) -> int:
    """Return canonical gimmick condition bit for a facility pool_group."""
    if pool_group == "SUNSET_NO_GIMMICK":
        return COND_FLAG_BITS["GIMMICK_NONE"][1]
    if pool_group in DYNAMAX_LEGAL_POOL_GROUPS:
        return COND_FLAG_BITS["GIMMICK_ALL"][1]
    return COND_FLAG_BITS["GIMMICK_TERA"][1]


def validate_and_compile_rosters(
    pools: list[PoolRow],
    sets_by_id: dict[str, SetRow],
    members_by_pool: dict[str, list[MemberRow]],
    overlays_by_pool: dict[str, list[OverlayRow]],
    species_catalog: dict[str, SpeciesMeta],
    items_meta: dict[str, ItemMeta],
    bonus_by_sp: dict[str, set[str]],
    bal_abilities: dict[str, tuple[str, str, str]],
    *,
    check_unused_sets: bool = True,
) -> list[ValidatedPool]:
    """Validate every pool, set reference, validCombos[], and exhaustive overlays.

    Args:
      pools: Parsed PoolRow list.
      sets_by_id: Deduplicated competitive build dictionary keyed by set_id.
      members_by_pool: Parsed MemberRow lists keyed by pool_id.
      overlays_by_pool: Parsed OverlayRow lists keyed by pool_id.
      species_catalog: Parsed vanilla species metadata.
      items_meta: Parsed item metadata.
      bonus_by_sp: Bonus move sets keyed by canonical species name.
      bal_abilities: Balance Mode ability overrides keyed by canonical species name.
      check_unused_sets: When True, reject orphan set_ids not referenced by any pool slot.
    Returns:
      List of ValidatedPool objects ready for C header emission.
    Raises:
      ValueError: On any structural, combo, reachability, dead-end Item Clause, or overlay lint error.
    """
    trainer_ids_by_bucket: dict[tuple[str, str, str], dict[str, int]] = {}
    validated: list[ValidatedPool] = []
    referenced_set_ids: set[str] = set()
    pas_slot_bit = COND_FLAG_BITS["PASSIVE_SLOT_ACTIVE"][1]

    for pool in pools:
        raw_members = sorted(members_by_pool.get(pool.pool_id, []), key=lambda m: m.slot_id)
        if len(raw_members) < PARTY_SIZE or len(raw_members) > MAX_POOL_MEMBERS:
            raise ValueError(
                f"pool '{pool.pool_id}': member count {len(raw_members)} must be in [{PARTY_SIZE}..{MAX_POOL_MEMBERS}]"
            )
        expected_slots = list(range(len(raw_members)))
        actual_slots = [m.slot_id for m in raw_members]
        if actual_slots != expected_slots:
            raise ValueError(f"pool '{pool.pool_id}': slot_id must be contiguous 0..{len(raw_members)-1}, got {actual_slots}")

        must_slots = [m.slot_id for m in raw_members if m.must_include]
        cand_slots = [m.slot_id for m in raw_members if not m.must_include]
        is_fixed_pool = pool.is_leader or pool.round_band in ("WARMUP", "LEADER_STD", "LEADER_MST")

        if is_fixed_pool:
            if len(must_slots) != PARTY_SIZE or len(raw_members) != PARTY_SIZE:
                raise ValueError(
                    f"pool '{pool.pool_id}': fixed/leader/warmup pool must have exactly 6 must_include members"
                )
            for mem in raw_members:
                if len(mem.set_ids) != 1:
                    raise ValueError(
                        f"pool '{pool.pool_id}' slot {mem.slot_id}: fixed/leader/warmup pool must reference "
                        f"exactly 1 set_id, got {len(mem.set_ids)}"
                    )
        else:
            if not (2 <= len(must_slots) <= 3):
                raise ValueError(
                    f"pool '{pool.pool_id}': regular pool must have 2..3 must_include members, got {len(must_slots)}"
                )
            if len(cand_slots) < (PARTY_SIZE - len(must_slots)):
                raise ValueError(f"pool '{pool.pool_id}': insufficient candidate members to fill 6 slots")

        # Validate every member's set_id compatibility (catches synthetic test fixtures too).
        for mem in raw_members:
            if not (1 <= len(mem.set_ids) <= MAX_MEMBER_SET_REFS):
                raise ValueError(f"pool '{pool.pool_id}' slot {mem.slot_id}: set_ids count out of range")
            if len(set(mem.set_ids)) != len(mem.set_ids):
                raise ValueError(f"pool '{pool.pool_id}' slot {mem.slot_id}: duplicate set_id")
            for sid in mem.set_ids:
                if sid not in sets_by_id:
                    raise ValueError(f"pool '{pool.pool_id}' slot {mem.slot_id}: unknown set_id '{sid}'")
                srow = sets_by_id[sid]
                if srow.species != mem.species:
                    raise ValueError(
                        f"pool '{pool.pool_id}' slot {mem.slot_id}: set_id '{sid}' species '{srow.species}' "
                        f"!= slot species '{mem.species}'"
                    )
                if srow.format != pool.format:
                    raise ValueError(
                        f"pool '{pool.pool_id}' slot {mem.slot_id}: set_id '{sid}' format '{srow.format}' "
                        f"!= pool format '{pool.format}'"
                    )
                if srow.pool_scope != ("ALL",) and pool.pool_group not in srow.pool_scope:
                    raise ValueError(
                        f"pool '{pool.pool_id}' slot {mem.slot_id}: set_id '{sid}' pool_scope {srow.pool_scope} "
                        f"excludes '{pool.pool_group}'"
                    )
                if not (1 <= srow.weight <= MAX_SET_WEIGHT):
                    raise ValueError(f"set '{sid}': weight {srow.weight} out of [1..{MAX_SET_WEIGHT}]")
                referenced_set_ids.add(sid)

        raw_overlays = sorted(overlays_by_pool.get(pool.pool_id, []), key=lambda o: (o.priority, o.slot_id))
        overlays_by_slot: dict[int, list[OverlayRow]] = {m.slot_id: [] for m in raw_members}
        for ovl in raw_overlays:
            if ovl.slot_id >= len(raw_members):
                raise ValueError(
                    f"pool '{pool.pool_id}': overlay slot_id={ovl.slot_id} out of range [0..{len(raw_members)-1}]"
                )
            overlays_by_slot[ovl.slot_id].append(ovl)

        # Build baseline flags honoring pool.unlock_cond so base combos respect pool requirements.
        gimmick_bit = _default_gimmick_flag_for_group(pool.pool_group)
        base_flags = gimmick_bit | COND_FLAG_BITS["CHAMPIONS"][1] | pool.unlock_cond.req_flags
        base_flags &= ~pool.unlock_cond.forbid_flags
        base_cauldron = pool.unlock_cond.min_cauldron

        # Helper to resolve all sets of each slot under a concrete (flags, cauldron) state.
        def resolve_slot_items_and_primary(
            flags: int, cauldron: int
        ) -> tuple[dict[int, list[tuple[str, str, str]]], dict[int, ResolvedSlotSpec], list[str]]:
            item_pairs: dict[int, list[tuple[str, str, str]]] = {}
            primaries: dict[int, ResolvedSlotSpec] = {}
            slot_errs: list[str] = []
            p1_flags = flags & ~pas_slot_bit

            for mem in raw_members:
                pairs: list[tuple[str, str, str]] = []
                ovls = overlays_by_slot[mem.slot_id]
                eligible_sids = [sid for sid in mem.set_ids if (sets_by_id[sid].req_flags & ~flags) == 0]
                if not eligible_sids:
                    slot_errs.append(
                        f"pool '{pool.pool_id}' slot {mem.slot_id} ({mem.species}): no eligible set_id under flags=0x{flags:03X}"
                    )
                    continue
                for idx_s, sid in enumerate(eligible_sids):
                    base_spec = _bind_member_set(mem, sets_by_id[sid])
                    cur_p1 = base_spec
                    for ovl in ovls:
                        if (ovl.cond.req_flags & pas_slot_bit) == 0 and _cond_matches(ovl.cond, p1_flags, cauldron):
                            cur_p1 = _apply_overlay(cur_p1, ovl)
                    cur_p2 = cur_p1
                    if (flags & pas_slot_bit) != 0:
                        for ovl in ovls:
                            if (ovl.cond.req_flags & pas_slot_bit) != 0 and _cond_matches(ovl.cond, flags, cauldron):
                                cur_p2 = _apply_overlay(cur_p2, ovl)
                    pairs.append((sid, cur_p1.item, cur_p2.item))
                    if idx_s == 0:
                        primaries[mem.slot_id] = cur_p2
                    errs = _check_single_slot_spec(
                        pool,
                        cur_p2,
                        flags,
                        species_catalog,
                        items_meta,
                        bonus_by_sp,
                        bal_abilities,
                        f"pool '{pool.pool_id}' slot {mem.slot_id} set '{sid}' flags=0x{flags:03X}",
                    )
                    if errs:
                        slot_errs.extend(errs)
                item_pairs[mem.slot_id] = pairs
            return item_pairs, primaries, slot_errs

        # Validate every referenced set strictly against its own exact req_flags so
        # partial-mode toggles (e.g. BAL_ABILITY ON without BONUS) can never leak illegal moves/abilities.
        for mem in raw_members:
            for sid in mem.set_ids:
                srow = sets_by_id[sid]
                exact_flags = gimmick_bit | pool.unlock_cond.req_flags | srow.req_flags
                errs = _check_single_slot_spec(
                    pool,
                    _bind_member_set(mem, srow),
                    exact_flags,
                    species_catalog,
                    items_meta,
                    bonus_by_sp,
                    bal_abilities,
                    f"pool '{pool.pool_id}' slot {mem.slot_id} set '{sid}' exact req_flags=0x{exact_flags:03X}",
                )
                if errs:
                    raise ValueError(errs[0])

        # Check all individual slot specs in base state first.
        base_item_pairs, base_primaries, base_slot_errs = resolve_slot_items_and_primary(base_flags, base_cauldron)
        if base_slot_errs:
            raise ValueError(base_slot_errs[0])

        # Exhaustively enumerate candidate combinations and retain strictly legal 6-mon masks.
        need_cands = PARTY_SIZE - len(must_slots)
        valid_combos: list[int] = []
        first_rejection: str | None = None
        reachable_base_sets: set[tuple[int, str]] = set()
        reachable_all_sets: set[tuple[int, str]] = set()
        slots_in_any_combo: set[int] = set()

        for picked_cands in itertools.combinations(cand_slots, need_cands):
            chosen_ids = sorted(must_slots + list(picked_cands))
            six_primary = tuple(base_primaries[sid] for sid in chosen_ids)
            errs = _check_combo_team_constraints(
                pool,
                six_primary,
                species_catalog,
                f"pool '{pool.pool_id}' combo {chosen_ids}",
            )
            if errs:
                if first_rejection is None:
                    first_rejection = errs[0]
                continue

            ordered_slots = sorted(
                [raw_members[sid] for sid in chosen_ids],
                key=lambda m: (len(base_item_pairs[m.slot_id]), m.slot_id),
            )
            combo_reach: set[tuple[int, str]] = set()
            item_err = _check_greedy_item_clause(
                ordered_slots,
                base_item_pairs,
                f"pool '{pool.pool_id}' combo {chosen_ids}",
                reachable_sets=combo_reach,
            )
            if item_err is None:
                mask = 0
                for sid in chosen_ids:
                    mask |= (1 << sid)
                valid_combos.append(mask)
                reachable_base_sets.update(combo_reach)
                reachable_all_sets.update(combo_reach)
                slots_in_any_combo.update(chosen_ids)
            elif first_rejection is None:
                first_rejection = item_err

        if not valid_combos:
            raise ValueError(
                f"pool '{pool.pool_id}': 0 valid 6-Pokemon combinations found (sample error: {first_rejection})"
            )

        # Ensure every base-eligible set_id on combo-participating slots is reachable in base state.
        for sid_slot in sorted(slots_in_any_combo):
            mem = raw_members[sid_slot]
            for set_id in mem.set_ids:
                if (sets_by_id[set_id].req_flags & ~base_flags) == 0:
                    if (sid_slot, set_id) not in reachable_base_sets:
                        raise ValueError(
                            f"pool '{pool.pool_id}' slot {sid_slot} ({mem.species}): set_id '{set_id}' "
                            f"is unreachable (blocked by Item Clause in every valid combo)"
                        )

        # Verify every valid combo across representative runtime mode combinations (overlays and conditional sets must never break clauses).
        bal_all = (
            COND_FLAG_BITS["BAL_STATS"][1]
            | COND_FLAG_BITS["BAL_ABILITY"][1]
            | COND_FLAG_BITS["BAL_ITEM"][1]
            | COND_FLAG_BITS["BAL_MOVE"][1]
        )
        champ_bit = COND_FLAG_BITS["CHAMPIONS"][1]
        bonus_bit = COND_FLAG_BITS["BONUS"][1]
        pas_bit = COND_FLAG_BITS["PASSIVE"][1]

        test_states: list[tuple[int, int]] = []
        for champ_on in (True, False):
            for bal_on in (False, True):
                for bonus_on in (False, True):
                    for pas_mode in (0, 1, 2):  # 0=off, 1=passive on (slot inactive), 2=passive on (slot active)
                        f = gimmick_bit
                        if champ_on:
                            f |= champ_bit
                        if bal_on:
                            f |= bal_all
                        if bonus_on:
                            f |= bonus_bit
                        if pas_mode >= 1:
                            f |= pas_bit
                        if pas_mode == 2:
                            f |= pas_slot_bit
                        cauldron = max(pool.unlock_cond.min_cauldron, 4 if pas_mode == 2 else 0)
                        if not _cond_matches(pool.unlock_cond, f, cauldron):
                            continue
                        test_states.append((f, cauldron))

        # Precompute per-state slot resolutions once per pool; skip redundant combo checks
        # whenever a state produces the exact same resolved primaries/items as base_state.
        seen_combo_item_states: set[tuple[tuple[int, tuple[tuple[str, str, str], ...]], ...]] = {
            tuple((k, tuple(v)) for k, v in sorted(base_item_pairs.items()))
        }
        seen_combo_species_states: set[tuple[tuple[int, str, bool, bool], ...]] = {
            tuple((k, v.species, v.battle_core, v.decoy_flag) for k, v in sorted(base_primaries.items()))
        }
        for f, cauldron in test_states:
            st_item_pairs, st_primaries, st_slot_errs = resolve_slot_items_and_primary(f, cauldron)
            if st_slot_errs:
                raise ValueError(st_slot_errs[0])
            sp_sig = tuple((k, v.species, v.battle_core, v.decoy_flag) for k, v in sorted(st_primaries.items()))
            it_sig = tuple((k, tuple(v)) for k, v in sorted(st_item_pairs.items()))
            check_sp = sp_sig not in seen_combo_species_states
            check_it = it_sig not in seen_combo_item_states
            if not check_sp and not check_it:
                continue
            for combo_mask in valid_combos:
                chosen_ids = [i for i in range(len(raw_members)) if (combo_mask & (1 << i)) != 0]
                ctx = f"pool '{pool.pool_id}' combo {chosen_ids} flags=0x{f:03X} cauldron={cauldron}"
                if check_sp:
                    six_primary = tuple(st_primaries[sid] for sid in chosen_ids)
                    errs = _check_combo_team_constraints(pool, six_primary, species_catalog, ctx)
                    if errs:
                        raise ValueError(errs[0])
                if check_it:
                    ordered_slots = sorted(
                        [raw_members[sid] for sid in chosen_ids],
                        key=lambda m: (len(base_item_pairs[m.slot_id]), m.slot_id),
                    )
                    st_reach: set[tuple[int, str]] = set()
                    item_err = _check_greedy_item_clause(ordered_slots, st_item_pairs, ctx, reachable_sets=st_reach)
                    if item_err is not None:
                        raise ValueError(item_err)
                    reachable_all_sets.update(st_reach)
            seen_combo_species_states.add(sp_sig)
            seen_combo_item_states.add(it_sig)

        # Ensure every conditional set_id on combo-participating slots is reachable in at least one valid mode state.
        for sid_slot in sorted(slots_in_any_combo):
            mem = raw_members[sid_slot]
            for set_id in mem.set_ids:
                if (sid_slot, set_id) not in reachable_all_sets:
                    raise ValueError(
                        f"pool '{pool.pool_id}' slot {sid_slot} ({mem.species}): conditional set_id '{set_id}' "
                        f"is unreachable across all mode states (blocked by Item Clause or unsatisfiable req_flags)"
                    )

        bucket_key = (pool.pool_group, pool.format, pool.round_band)
        tmap = trainer_ids_by_bucket.setdefault(bucket_key, {})
        if pool.trainer_id not in tmap:
            tmap[pool.trainer_id] = len(tmap)
        t_idx = tmap[pool.trainer_id]

        validated.append(
            ValidatedPool(
                pool=pool,
                trainer_index=t_idx,
                members=tuple(raw_members),
                valid_combos=tuple(valid_combos),
                overlays=tuple(raw_overlays),
            )
        )

    # Validate standalone RANK_POOL sets used directly by runtime intensity rank-window synthesis.
    bal_ab_bit = COND_FLAG_BITS["BAL_ABILITY"][1]
    bonus_bit = COND_FLAG_BITS["BONUS"][1]
    for sid, srow in sets_by_id.items():
        if srow.pool_scope != ("RANK_POOL",):
            continue
        sm = species_catalog[srow.species]
        eff_ab = bal_abilities.get(sm.canonical, sm.abilities) if (srow.req_flags & bal_ab_bit) != 0 else sm.abilities
        if eff_ab[srow.ability_slot] == "ABILITY_NONE":
            raise ValueError(
                f"RANK_POOL set '{sid}' ({srow.species}) ability_slot={srow.ability_slot} resolves to ABILITY_NONE under req_flags=0x{srow.req_flags:03X}"
            )
        if (srow.req_flags & bonus_bit) == 0:
            sp_bonus = bonus_by_sp.get(sm.canonical, set())
            for mv in srow.moves:
                if mv != "MOVE_NONE" and mv in sp_bonus:
                    raise ValueError(f"RANK_POOL set '{sid}' ({srow.species}) uses bonus move {mv} without BONUS in cond_expr")

    if check_unused_sets:
        unused = sorted(
            sid for sid in (set(sets_by_id.keys()) - referenced_set_ids)
            if sets_by_id[sid].pool_scope != ("RANK_POOL",)
        )
        if unused:
            raise ValueError(f"rosters_sets.tsv contains {len(unused)} unreferenced set_id(s): {unused[:8]}")

    return validated


def _c_escape(text: str) -> str:
    """Escape a UTF-8 string for a C string literal."""
    return text.replace("\\", "\\\\").replace('"', '\\"')


def _fmt_cond_c(cond: RosterCond) -> str:
    """Format a RosterCond as a C struct initializer."""
    return f"{{ 0x{cond.req_flags:04X}u, 0x{cond.forbid_flags:04X}u, {cond.min_cauldron}u, 0u }}"


def _fmt_mon_spec_c(
    species: str,
    item: str,
    ability_slot: int,
    nature: str,
    tera_type: str,
    iv_speed_zero: bool,
    dmax_level: int,
    gmax_factor: bool,
    is_shiny: bool,
    points: tuple[int, int, int, int, int, int],
    moves: tuple[str, str, str, str],
) -> str:
    """Format one struct CustomColosseumMonSpec C initializer."""
    pts = ", ".join(str(p) for p in points)
    mvs = ", ".join(moves)
    return (
        f"{{ {species}, {item}, {ability_slot}u, {nature}, {tera_type}, "
        f"{'TRUE' if iv_speed_zero else 'FALSE'}, {dmax_level}u, "
        f"{'TRUE' if gmax_factor else 'FALSE'}, {'TRUE' if is_shiny else 'FALSE'}, "
        f"{{ {pts} }}, {{ {mvs} }} }}"
    )


def render_header(
    validated: list[ValidatedPool],
    ordered_sets: list[SetRow],
    sets_by_id: dict[str, SetRow],
    species_catalog: dict[str, SpeciesMeta],
    items_meta: dict[str, ItemMeta],
) -> str:
    """Render ROM const C header src/data/custom/generated_colosseum_rosters.h.

    Deduplicates both competitive build specs (sGeneratedRosterSets[]) and
    identical weighted set-reference lists (sGeneratedRosterSetRefs[]) so
    adding multi-set variants shrinks overall ROM footprint compared to inline
    per-member duplication. Also emits sGeneratedRosterSetMeta[] for dynamic
    intensity rank-window synthesis across all 1,025 National Dex species.
    """
    # Collect referenced sets plus standalone RANK_POOL sets in stable TSV order.
    used_set_ids: set[str] = set()
    for vp in validated:
        for m in vp.members:
            used_set_ids.update(m.set_ids)

    emitted_sets: list[SetRow] = [
        s for s in ordered_sets
        if (s.set_id in used_set_ids) or (s.pool_scope == ("RANK_POOL",))
    ]
    set_id_to_idx: dict[str, int] = {s.set_id: idx for idx, s in enumerate(emitted_sets)}

    # Deduplicate identical (setIdx, weight) reference slices across all pool slots.
    all_set_refs: list[tuple[int, int]] = []
    ref_slice_to_offset: dict[tuple[tuple[int, int], ...], int] = {}
    all_members: list[tuple[int, int, int]] = []  # (setRefOffset, setRefCount, flags)
    all_combos: list[int] = []
    all_overlays: list[OverlayRow] = []
    pool_entries: list[tuple[ValidatedPool, int, int, int]] = []

    for vp in validated:
        mem_off = len(all_members)
        combo_off = len(all_combos)
        ovl_off = len(all_overlays)
        for m in vp.members:
            ref_tuple = tuple((set_id_to_idx[sid], sets_by_id[sid].weight) for sid in m.set_ids)
            if ref_tuple not in ref_slice_to_offset:
                ref_slice_to_offset[ref_tuple] = len(all_set_refs)
                all_set_refs.extend(ref_tuple)
            ref_off = ref_slice_to_offset[ref_tuple]
            flags = (1 if m.battle_core else 0) | (2 if m.decoy_flag else 0)
            all_members.append((ref_off, len(ref_tuple), flags))
        all_combos.extend(vp.valid_combos)
        all_overlays.extend(vp.overlays)
        pool_entries.append((vp, mem_off, combo_off, ovl_off))

    if len(emitted_sets) >= 0xFFFF:
        raise ValueError(f"sGeneratedRosterSets count {len(emitted_sets)} exceeds u16 sentinel limit")
    if len(all_set_refs) >= 0x10000:
        raise ValueError(f"sGeneratedRosterSetRefs count {len(all_set_refs)} exceeds u16 offset limit")

    lines: list[str] = [
        "/*",
        " * AUTO-GENERATED FILE — DO NOT EDIT DIRECTLY.",
        " * Generated by tools/custom_colosseum/gen_colosseum_rosters.py from",
        " * tools/custom_colosseum/rosters_{pools,sets,members,overlays}.tsv.",
        " */",
        "#ifndef GUARD_CUSTOM_GENERATED_COLOSSEUM_ROSTERS_H",
        "#define GUARD_CUSTOM_GENERATED_COLOSSEUM_ROSTERS_H",
        "",
        f"#define CUSTOM_COLOSSEUM_GENERATED_SET_COUNT {len(emitted_sets)}u",
        f"#define CUSTOM_COLOSSEUM_GENERATED_SET_REF_COUNT {len(all_set_refs)}u",
        f"#define CUSTOM_COLOSSEUM_GENERATED_POOL_COUNT {len(validated)}u",
        "",
    ]

    # Emit GBA trainer name constants safely outside designated compound literals.
    for idx, (vp, _, _, _) in enumerate(pool_entries):
        lines.append(f'static const u8 sGenRosterGbaName_{idx}[] = _("{_c_escape(vp.pool.gba_name)}");')
    lines.append("")

    # Emit deduplicated competitive build dictionary.
    if emitted_sets:
        lines.append(f"static const struct CustomColosseumMonSpec sGeneratedRosterSets[{len(emitted_sets)}] =")
        lines.append("{")
        for s in emitted_sets:
            spec_c = _fmt_mon_spec_c(
                s.species, s.item, s.ability_slot, s.nature, s.tera_type,
                s.iv_speed_zero, s.dmax_level, s.gmax_factor, s.is_shiny,
                s.points, s.moves,
            )
            lines.append(f"    {spec_c}, /* {s.set_id} */")
        lines.append("};")
    else:
        lines.append("static const struct CustomColosseumMonSpec sGeneratedRosterSets[1] = {0};")
    lines.append("")

    # Emit compact per-set metadata for runtime intensity rank-window and mode-gated filtering.
    if emitted_sets:
        meta_entries: list[tuple[int, int, int]] = []
        for s in emitted_sets:
            sm = species_catalog[s.species]
            im = items_meta.get(s.item)
            mflags = 0
            if s.format == "SINGLES":
                mflags |= (1 << 0)
            elif s.format == "DOUBLES":
                mflags |= (1 << 1)
            if s.pool_scope == ("REVERSE_INVERSE",):
                mflags |= (1 << 2)
            if im is not None and im.hold_effect in ("HOLD_EFFECT_MEGA_STONE", "HOLD_EFFECT_PRIMAL_ORB"):
                mflags |= (1 << 3)
            if im is not None and im.hold_effect == "HOLD_EFFECT_Z_CRYSTAL":
                mflags |= (1 << 4)
            if s.gmax_factor or (s.dmax_level > 0 and set(s.pool_scope).issubset(DYNAMAX_LEGAL_POOL_GROUPS)):
                mflags |= (1 << 5)
            if sm.has_evolution:
                mflags |= (1 << 6)
            if sm.is_restricted or sm.is_mythical:
                mflags |= (1 << 7)
            meta_entries.append((mflags, s.weight, s.req_flags))
        lines.append(f"static const struct CustomColosseumRosterSetMeta sGeneratedRosterSetMeta[{len(meta_entries)}] =")
        lines.append("{")
        for i in range(0, len(meta_entries), 6):
            chunk = ", ".join(f"{{ 0x{fl:02X}u, {wt}u, 0x{rq:04X}u }}" for fl, wt, rq in meta_entries[i : i + 6])
            lines.append(f"    {chunk},")
        lines.append("};")
    else:
        lines.append("static const struct CustomColosseumRosterSetMeta sGeneratedRosterSetMeta[1] = {0};")
    lines.append("")

    # Emit deduplicated weighted set-reference slices.
    if all_set_refs:
        lines.append(f"static const struct CustomColosseumRosterSetRef sGeneratedRosterSetRefs[{len(all_set_refs)}] =")
        lines.append("{")
        for i in range(0, len(all_set_refs), 6):
            chunk = ", ".join(f"{{ {sid}u, {wt}u, 0u }}" for sid, wt in all_set_refs[i : i + 6])
            lines.append(f"    {chunk},")
        lines.append("};")
    else:
        lines.append("static const struct CustomColosseumRosterSetRef sGeneratedRosterSetRefs[1] = {0};")
    lines.append("")

    # Emit compact 4-byte member slot descriptors.
    if all_members:
        lines.append(f"static const struct CustomColosseumRosterMember sGeneratedRosterMembers[{len(all_members)}] =")
        lines.append("{")
        for i in range(0, len(all_members), 6):
            chunk = ", ".join(f"{{ {off}u, {cnt}u, {fl}u }}" for off, cnt, fl in all_members[i : i + 6])
            lines.append(f"    {chunk},")
        lines.append("};")
    else:
        lines.append("static const struct CustomColosseumRosterMember sGeneratedRosterMembers[1] = {0};")
    lines.append("")

    # Emit pre-validated 6-mon combo masks.
    if all_combos:
        lines.append(f"static const u16 sGeneratedRosterCombos[{len(all_combos)}] =")
        lines.append("{")
        for i in range(0, len(all_combos), 12):
            chunk = ", ".join(f"0x{c:04X}u" for c in all_combos[i : i + 12])
            lines.append(f"    {chunk},")
        lines.append("};")
    else:
        lines.append("static const u16 sGeneratedRosterCombos[1] = {0};")
    lines.append("")

    # Emit conditional overlay rules.
    if all_overlays:
        lines.append(f"static const struct CustomColosseumRosterOverlay sGeneratedRosterOverlays[{len(all_overlays)}] =")
        lines.append("{")
        for ovl in all_overlays:
            spec_c = _fmt_mon_spec_c(
                ovl.species, ovl.item, ovl.ability_slot, ovl.nature, ovl.tera_type,
                ovl.iv_speed_zero, ovl.dmax_level, ovl.gmax_factor, ovl.is_shiny,
                ovl.points, ovl.moves,
            )
            lines.append(
                f"    {{ {ovl.slot_id}u, {ovl.priority}u, 0x{ovl.field_mask:04X}u, "
                f"{_fmt_cond_c(ovl.cond)}, {1 if ovl.battle_core else 0}u, {1 if ovl.decoy_flag else 0}u, {spec_c} }},"
            )
        lines.append("};")
    else:
        lines.append("static const struct CustomColosseumRosterOverlay sGeneratedRosterOverlays[1] = {0};")
    lines.append("")

    # Emit pool directory table.
    if pool_entries:
        lines.append(f"static const struct CustomColosseumRosterPool sGeneratedRosterPools[{len(pool_entries)}] =")
        lines.append("{")
        for idx, (vp, mem_off, combo_off, ovl_off) in enumerate(pool_entries):
            p = vp.pool
            pg_macro = POOL_GROUP_MAP[p.pool_group][0]
            fmt_macro = FORMAT_MAP[p.format][0]
            band_macro = ROUND_BAND_MAP[p.round_band][0]
            ai_macro = AI_STYLE_MAP[p.ai_style]
            lines.append("    {")
            lines.append(f"        .poolGroup = {pg_macro},")
            lines.append(f"        .format = {fmt_macro},")
            lines.append(f"        .roundBand = {band_macro},")
            lines.append(f"        .trainerIndex = {vp.trainer_index}u,")
            lines.append(f"        .archetypeIdx = {p.archetype_idx}u,")
            lines.append(f"        .isLeader = {'TRUE' if p.is_leader else 'FALSE'},")
            lines.append(f"        .aiStyle = {ai_macro},")
            lines.append(f"        .memberCount = {len(vp.members)}u,")
            lines.append(f"        .memberOffset = {mem_off}u,")
            lines.append(f"        .comboOffset = {combo_off}u,")
            lines.append(f"        .comboCount = {len(vp.valid_combos)}u,")
            lines.append(f"        .overlayOffset = {ovl_off}u,")
            lines.append(f"        .overlayCount = {len(vp.overlays)}u,")
            lines.append(f"        .unlockCond = {_fmt_cond_c(p.unlock_cond)},")
            lines.append(f'        .nameUtf8 = "{_c_escape(p.name_utf8)}",')
            lines.append(f'        .archetypeUtf8 = "{_c_escape(p.archetype_utf8)}",')
            lines.append(f"        .gbaName = sGenRosterGbaName_{idx},")
            lines.append(f"        .trainerClass = {p.trainer_class},")
            lines.append(f"        .trainerPic = {p.trainer_pic},")
            lines.append("    },")
        lines.append("};")
    else:
        lines.append("static const struct CustomColosseumRosterPool sGeneratedRosterPools[1] = {0};")

    lines.append("")
    lines.append("#endif // GUARD_CUSTOM_GENERATED_COLOSSEUM_ROSTERS_H")
    lines.append("")
    return "\n".join(lines)


def _atomic_write_if_changed(output_path: pathlib.Path, content: str) -> None:
    """Write output_path atomically only when contents changed to preserve make mtimes."""
    output_path.parent.mkdir(parents=True, exist_ok=True)
    if output_path.is_file() and output_path.read_text(encoding="utf-8") == content:
        return
    fd, tmp_name = tempfile.mkstemp(dir=str(output_path.parent), prefix=".tmp_colosseum_rosters_")
    try:
        with os.fdopen(fd, "w", encoding="utf-8", newline="\n") as fp:
            fp.write(content)
        os.replace(tmp_name, output_path)
    except Exception:
        if os.path.exists(tmp_name):
            os.unlink(tmp_name)
        raise


def _make_sample_set(
    set_id: str,
    species: str,
    item: str,
    moves: tuple[str, str, str, str],
    *,
    fmt: str = "DOUBLES",
    pool_scope: tuple[str, ...] = ("ALL",),
    weight: int = 100,
    ability_slot: int = 0,
) -> SetRow:
    """Construct synthetic SetRow fixture for --self-test."""
    return SetRow(
        set_id=set_id,
        species=species,
        format=fmt,
        pool_scope=pool_scope,
        compat_tag="STANDARD",
        weight=weight,
        diff_kind="BASE",
        item=item,
        ability_slot=ability_slot,
        nature="NATURE_ADAMANT",
        tera_type="TYPE_WATER",
        iv_speed_zero=False,
        dmax_level=0,
        gmax_factor=False,
        is_shiny=False,
        points=(2, 32, 0, 0, 0, 32),
        moves=moves,
        ev_rationale="self-test",
    )


def _make_sample_member(
    pool_id: str,
    slot_id: int,
    must: bool,
    species: str,
    set_ids: tuple[str, ...],
    role_tags: tuple[str, ...] = ("CORE",),
    requires_tags: tuple[str, ...] = (),
    battle_core: bool = False,
    decoy_flag: bool = False,
) -> MemberRow:
    """Construct synthetic MemberRow fixture for --self-test."""
    return MemberRow(
        pool_id=pool_id,
        slot_id=slot_id,
        must_include=must,
        role_tags=role_tags,
        requires_tags=requires_tags,
        battle_core=battle_core,
        decoy_flag=decoy_flag,
        species=species,
        set_ids=set_ids,
        notes="self-test",
    )


def _run_self_test(repo_root: pathlib.Path) -> None:
    """Run positive + negative fixture self-tests for all lint invariants."""
    items_meta = _parse_items_header(repo_root / "src" / "data" / "items.h")
    valid_moves, valid_natures, valid_types, tr_classes, tr_pics = _parse_constants(repo_root)
    species_catalog = _parse_species_catalog(repo_root)
    bonus_by_sp, bal_abilities = _parse_balance_tables(repo_root, species_catalog)

    # Validate production TSVs when present.
    tdir = repo_root / "tools" / "custom_colosseum"
    prod_pools_path = tdir / "rosters_pools.tsv"
    prod_sets_path = tdir / "rosters_sets.tsv"
    prod_members_path = tdir / "rosters_members.tsv"
    prod_overlays_path = tdir / "rosters_overlays.tsv"
    prod_summary = "prod=none"
    if (
        prod_pools_path.is_file()
        and prod_sets_path.is_file()
        and prod_members_path.is_file()
        and prod_overlays_path.is_file()
    ):
        p_rows = _read_pools_tsv(prod_pools_path, tr_classes, tr_pics)
        p_by_id = {p.pool_id: p for p in p_rows}
        s_list, s_by_id = _read_sets_tsv(
            prod_sets_path, species_catalog, items_meta, valid_moves, valid_natures, valid_types
        )
        m_map = _read_members_tsv(prod_members_path, p_by_id, s_by_id, species_catalog)
        o_map = _read_overlays_tsv(
            prod_overlays_path, set(p_by_id.keys()), species_catalog, items_meta, valid_moves, valid_natures, valid_types
        )
        v_prod = validate_and_compile_rosters(
            p_rows, s_by_id, m_map, o_map, species_catalog, items_meta, bonus_by_sp, bal_abilities
        )
        total_combos = sum(len(vp.valid_combos) for vp in v_prod)
        total_ovls = sum(len(vp.overlays) for vp in v_prod)
        # Scale 2 production coverage invariants (92/92 Mega Stones, 35/35 Z-Crystals,
        # 34/34 G-Max forms, and zero Inverse Dynamax).
        all_megas = {k for k, v in items_meta.items() if v.hold_effect == "HOLD_EFFECT_MEGA_STONE"}
        all_zcrys = {k for k, v in items_meta.items() if v.hold_effect == "HOLD_EFFECT_Z_CRYSTAL"}
        used_megas = {s.item for s in s_list if s.item in all_megas}
        used_zcrys = {s.item for s in s_list if s.item in all_zcrys}
        gmax_forms = {s.species for s in s_list if s.gmax_factor}
        inv_dmax_sets = [
            s.set_id for s in s_list
            if s.pool_scope == ("REVERSE_INVERSE",) and s.dmax_level > 0
        ]
        assert used_megas == all_megas, f"Missing Mega Stones: {sorted(all_megas - used_megas)}"
        assert used_zcrys == all_zcrys, f"Missing Z-Crystals: {sorted(all_zcrys - used_zcrys)}"
        assert len(gmax_forms) >= 34, f"Expected >=34 G-Max forms, got {len(gmax_forms)}"
        assert not inv_dmax_sets, f"REVERSE_INVERSE must not have dmax_level>0: {inv_dmax_sets[:5]}"

        # Phase 4B production coverage invariants:
        # 1) 100% of Scout-eligible species appear in both SINGLES and DOUBLES sets.
        # 2) Zero EX..B curated-pool blind spots.
        # 3) Minimum species diversity in previously narrow facility pool groups.
        # 4) Multi-set RANK_POOL build diversity with balanced per-(species,format) total weight == 80.
        rank_tool_dir = str(repo_root / "tools" / "custom_species_rank")
        if rank_tool_dir not in sys.path:
            sys.path.insert(0, rank_tool_dir)
        import gen_species_rank as gsr

        rank_results, _, _ = gsr.generate_ranks(repo_root)
        scout_elig = [r for r in rank_results if r.flags & gsr.FLAG_SCOUT_ELIGIBLE]
        by_sp_fmt: dict[tuple[str, str], list[SetRow]] = {}
        for s in s_list:
            by_sp_fmt.setdefault((s.species, s.format), []).append(s)

        miss_s = sorted(r.symbol for r in scout_elig if not by_sp_fmt.get((r.symbol, "SINGLES")))
        miss_d = sorted(r.symbol for r in scout_elig if not by_sp_fmt.get((r.symbol, "DOUBLES")))
        assert not miss_s, f"Phase 4B: {len(miss_s)} Scout species lack SINGLES sets: {miss_s[:10]}"
        assert not miss_d, f"Phase 4B: {len(miss_d)} Scout species lack DOUBLES sets: {miss_d[:10]}"

        curated_species = {m.species for ml in m_map.values() for m in ml}
        high_missing = sorted(
            r.symbol
            for r in scout_elig
            if gsr.tier_to_macro(r.tier) in ("EX", "SS", "S", "A", "B")
            and r.symbol not in curated_species
        )
        assert not high_missing, f"Phase 4B: {len(high_missing)} EX..B species missing from curated pools: {high_missing[:10]}"

        group_species: dict[str, set[str]] = {}
        for p in p_rows:
            gset = group_species.setdefault(p.pool_group, set())
            for m in m_map.get(p.pool_id, ()):
                gset.add(m.species)
        for pg, min_sp in (
            ("SURVIVAL_ENDURANCE", 140),
            ("NEON_TRADE", 155),
            ("STARVIEW_ALL", 155),
            ("REVERSE_INVERSE", 160),
            ("CASTLE_GS", 160),
        ):
            got_sp = len(group_species.get(pg, set()))
            assert got_sp >= min_sp, f"Phase 4B: {pg} unique species {got_sp} < {min_sp}"

        rk_by_sp_fmt: dict[tuple[str, str], list[SetRow]] = {}
        for s in s_list:
            if s.pool_scope == ("RANK_POOL",) and s.req_flags == 0:
                rk_by_sp_fmt.setdefault((s.species, s.format), []).append(s)
        rk_multi_pairs = {k: v for k, v in rk_by_sp_fmt.items() if len(v) >= 2}
        rk_multi_species = {sp for sp, _ in rk_multi_pairs}
        assert len(rk_multi_species) >= 180, (
            f"Phase 4B: expected >=180 multi-set RANK_POOL species, got {len(rk_multi_species)}"
        )
        assert len(rk_multi_pairs) >= 350, (
            f"Phase 4B: expected >=350 multi-set RANK_POOL (species,format) pairs, got {len(rk_multi_pairs)}"
        )
        for (sp, fmt), grp in rk_multi_pairs.items():
            w_sum = sum(s.weight for s in grp)
            assert w_sum == 80, (
                f"Phase 4B: RANK_POOL multi-set weight sum for ({sp}, {fmt}) must be 80 for balanced draw, got {w_sum}"
            )

        prod_species = len({s.species for s in s_list})
        prod_summary = (
            f"prod_pools={len(v_prod)}, prod_sets={len(s_list)}, prod_species={prod_species}, "
            f"prod_combos={total_combos}, prod_overlays={total_ovls}, "
            f"megas={len(used_megas)}/{len(all_megas)}, z={len(used_zcrys)}/{len(all_zcrys)}, "
            f"gmax={len(gmax_forms)}"
        )

    # Synthetic positive fixture: 2 must + 5 candidates (7 total -> 1 combo after NatDex dup filter).
    # Slot 4 (Amoonguss) has 2 weighted sets (Sitrus + Mental Herb) to verify multi-set path.
    base_pool = PoolRow(
        pool_id="test_pool",
        pool_group="GATE_STD",
        format="DOUBLES",
        trainer_id="misty",
        round_band="EARLY",
        archetype_idx=0,
        ai_style="WEATHER_TERRAIN",
        unlock_cond=RosterCond(0, 0, 0, "ALWAYS"),
        name_utf8="カスミ",
        archetype_utf8="雨テスト",
        gba_name="MISTY",
        trainer_class="TRAINER_CLASS_LEADER_FRLG",
        trainer_pic="TRAINER_PIC_LEADER_MISTY_FRLG",
        is_leader=False,
        notes="fixture",
    )
    good_sets = {
        s.set_id: s
        for s in (
            _make_sample_set("set_peli", "SPECIES_PELIPPER", "ITEM_FOCUS_SASH", ("MOVE_HURRICANE", "MOVE_WEATHER_BALL", "MOVE_TAILWIND", "MOVE_PROTECT"), ability_slot=1),
            _make_sample_set("set_basc_r", "SPECIES_BASCULIN_RED_STRIPED", "ITEM_CHOICE_BAND", ("MOVE_WAVE_CRASH", "MOVE_AQUA_JET", "MOVE_CRUNCH", "MOVE_FLIP_TURN"), ability_slot=1),
            _make_sample_set("set_alomo", "SPECIES_ALOMOMOLA", "ITEM_ROCKY_HELMET", ("MOVE_SCALD", "MOVE_FLIP_TURN", "MOVE_WISH", "MOVE_PROTECT"), ability_slot=2),
            _make_sample_set("set_raticate", "SPECIES_RATICATE", "ITEM_FLAME_ORB", ("MOVE_FACADE", "MOVE_CRUNCH", "MOVE_SUCKER_PUNCH", "MOVE_PROTECT"), ability_slot=1),
            _make_sample_set("set_amoong_a", "SPECIES_AMOONGUSS", "ITEM_SITRUS_BERRY", ("MOVE_SPORE", "MOVE_RAGE_POWDER", "MOVE_POLLEN_PUFF", "MOVE_PROTECT"), weight=100, ability_slot=2),
            _make_sample_set("set_amoong_b", "SPECIES_AMOONGUSS", "ITEM_MENTAL_HERB", ("MOVE_SPORE", "MOVE_RAGE_POWDER", "MOVE_POLLEN_PUFF", "MOVE_CLEAR_SMOG"), weight=60, ability_slot=2),
            _make_sample_set("set_talon", "SPECIES_TALONFLAME", "ITEM_COVERT_CLOAK", ("MOVE_BRAVE_BIRD", "MOVE_FLARE_BLITZ", "MOVE_TAILWIND", "MOVE_PROTECT"), ability_slot=2),
            _make_sample_set("set_basc_b", "SPECIES_BASCULIN_BLUE_STRIPED", "ITEM_LIFE_ORB", ("MOVE_WAVE_CRASH", "MOVE_AQUA_JET", "MOVE_CRUNCH", "MOVE_PROTECT"), ability_slot=1),
        )
    }
    good_members = [
        _make_sample_member("test_pool", 0, True, "SPECIES_PELIPPER", ("set_peli",), ("CORE", "WEATHER_SETTER"), battle_core=True),
        _make_sample_member("test_pool", 1, True, "SPECIES_BASCULIN_RED_STRIPED", ("set_basc_r",), ("CORE", "WEATHER_ABUSER"), ("WEATHER_SETTER",)),
        _make_sample_member("test_pool", 2, False, "SPECIES_ALOMOMOLA", ("set_alomo",), ("SWITCH",)),
        _make_sample_member("test_pool", 3, False, "SPECIES_RATICATE", ("set_raticate",), ("SWITCH",)),
        _make_sample_member("test_pool", 4, False, "SPECIES_AMOONGUSS", ("set_amoong_a", "set_amoong_b"), ("TECH",)),
        _make_sample_member("test_pool", 5, False, "SPECIES_TALONFLAME", ("set_talon",), ("DECOY",), decoy_flag=True),
        _make_sample_member("test_pool", 6, False, "SPECIES_BASCULIN_BLUE_STRIPED", ("set_basc_b",), ("SWITCH",)),
    ]
    good_overlays = [
        OverlayRow(
            pool_id="test_pool",
            slot_id=3,
            priority=10,
            cond=_parse_cond_expr("BONUS", allow_slot_passive=True, loc="self-test"),
            field_mask=OVL_FIELD_MOVES,
            species="SPECIES_NONE",
            item="ITEM_NONE",
            ability_slot=0,
            nature="NATURE_HARDY",
            tera_type="TYPE_NORMAL",
            iv_speed_zero=False,
            dmax_level=0,
            gmax_factor=False,
            is_shiny=False,
            points=(0, 0, 0, 0, 0, 0),
            moves=("MOVE_EXTREME_SPEED", "MOVE_CLOSE_COMBAT", "MOVE_PSYCHIC_FANGS", "MOVE_PROTECT"),
            battle_core=False,
            decoy_flag=False,
            rationale="bonus moves when BONUS ON",
        )
    ]
    res = validate_and_compile_rosters(
        [base_pool], good_sets, {"test_pool": good_members}, {"test_pool": good_overlays},
        species_catalog, items_meta, bonus_by_sp, bal_abilities,
    )
    assert len(res[0].valid_combos) == 1, f"Expected 1 combo (Blue filtered by NatDex), got {len(res[0].valid_combos)}"

    # Negative 1: Bonus move leaked into base set (when BONUS is OFF) must fail.
    bad1_sets = dict(good_sets)
    bad1_sets["set_raticate"] = replace(good_sets["set_raticate"], moves=("MOVE_EXTREME_SPEED", "MOVE_CRUNCH", "MOVE_SUCKER_PUNCH", "MOVE_PROTECT"))
    try:
        validate_and_compile_rosters([base_pool], bad1_sets, {"test_pool": good_members}, {"test_pool": []}, species_catalog, items_meta, bonus_by_sp, bal_abilities)
        raise AssertionError("Expected bonus move leak to fail")
    except ValueError as exc:
        assert "bonus move" in str(exc)

    # Negative 2: Item Clause duplicate across must_include slots yields 0 combos -> must fail.
    bad2_sets = dict(good_sets)
    bad2_sets["set_basc_r"] = replace(good_sets["set_basc_r"], item="ITEM_FOCUS_SASH")
    try:
        validate_and_compile_rosters([base_pool], bad2_sets, {"test_pool": good_members}, {"test_pool": []}, species_catalog, items_meta, bonus_by_sp, bal_abilities)
        raise AssertionError("Expected Item Clause duplicate to fail")
    except ValueError as exc:
        assert "Item Clause" in str(exc)

    # Negative 3: Missing required tag (TR_SWEEPER without TR_SETTER) yields 0 combos -> must fail.
    bad3_mem = list(good_members)
    bad3_mem[1] = replace(bad3_mem[1], requires_tags=("TR_SETTER",))
    try:
        validate_and_compile_rosters([base_pool], good_sets, {"test_pool": bad3_mem}, {"test_pool": []}, species_catalog, items_meta, bonus_by_sp, bal_abilities)
        raise AssertionError("Expected missing requires_tag to fail")
    except ValueError as exc:
        assert "TR_SETTER" in str(exc)

    # Negative 4: Gimmick item under SUNSET_NO_GIMMICK must fail.
    sunset_pool = replace(base_pool, pool_group="SUNSET_NO_GIMMICK")
    bad4_sets = dict(good_sets)
    bad4_sets["set_alomo"] = replace(good_sets["set_alomo"], item="ITEM_CHARIZARDITE_Y")
    try:
        validate_and_compile_rosters([sunset_pool], bad4_sets, {"test_pool": good_members}, {"test_pool": []}, species_catalog, items_meta, bonus_by_sp, bal_abilities)
        raise AssertionError("Expected Mega Stone under SUNSET_NO_GIMMICK to fail")
    except ValueError as exc:
        assert "GIMMICK_NONE" in str(exc)

    # Negative 5: Overlay creating Item Clause duplicate must fail.
    bad5_ovl = [
        replace(
            good_overlays[0],
            cond=_parse_cond_expr("CHAMPIONS", allow_slot_passive=True, loc="self-test"),
            field_mask=OVL_FIELD_ITEM,
            item="ITEM_FOCUS_SASH",
        )
    ]
    try:
        validate_and_compile_rosters([base_pool], good_sets, {"test_pool": good_members}, {"test_pool": bad5_ovl}, species_catalog, items_meta, bonus_by_sp, bal_abilities)
        raise AssertionError("Expected overlay Item Clause duplicate to fail")
    except ValueError as exc:
        assert "Item Clause" in str(exc)

    # Negative 6: CASTLE_GS with 3 Restricted Legendaries must fail.
    gs_pool = replace(base_pool, pool_group="CASTLE_GS")
    bad6_sets = dict(good_sets)
    bad6_sets["set_peli"] = replace(good_sets["set_peli"], species="SPECIES_KYOGRE", ability_slot=0)
    bad6_sets["set_basc_r"] = replace(good_sets["set_basc_r"], species="SPECIES_MIRAIDON", ability_slot=0)
    bad6_sets["set_alomo"] = replace(good_sets["set_alomo"], species="SPECIES_KORAIDON", ability_slot=0)
    bad6_mem = list(good_members)
    bad6_mem[0] = replace(bad6_mem[0], species="SPECIES_KYOGRE", requires_tags=())
    bad6_mem[1] = replace(bad6_mem[1], species="SPECIES_MIRAIDON", requires_tags=())
    bad6_mem[2] = replace(bad6_mem[2], species="SPECIES_KORAIDON", must_include=True)
    try:
        validate_and_compile_rosters([gs_pool], bad6_sets, {"test_pool": bad6_mem}, {"test_pool": []}, species_catalog, items_meta, bonus_by_sp, bal_abilities)
        raise AssertionError("Expected 3 Restricted in CASTLE_GS to fail")
    except ValueError as exc:
        assert "CASTLE_GS" in str(exc)

    # Negative 7: SINGLES with Doubles-only Commander tag must fail.
    singles_pool = replace(base_pool, format="SINGLES")
    bad7_sets = {k: replace(v, format="SINGLES") for k, v in good_sets.items()}
    bad7_mem = list(good_members)
    bad7_mem[1] = replace(bad7_mem[1], role_tags=("CORE", "DONDOZO_COMMANDER"), requires_tags=())
    try:
        validate_and_compile_rosters([singles_pool], bad7_sets, {"test_pool": bad7_mem}, {"test_pool": []}, species_catalog, items_meta, bonus_by_sp, bal_abilities)
        raise AssertionError("Expected Doubles-only tag in SINGLES to fail")
    except ValueError as exc:
        assert "Doubles-only" in str(exc)

    # Negative 8: SURVIVAL_ENDURANCE with < 2 offensive slots must fail.
    surv_pool = replace(base_pool, pool_group="SURVIVAL_ENDURANCE")
    bad8_mem = [replace(m, role_tags=("WALL",), requires_tags=()) for m in good_members]
    try:
        validate_and_compile_rosters([surv_pool], good_sets, {"test_pool": bad8_mem}, {"test_pool": []}, species_catalog, items_meta, bonus_by_sp, bal_abilities)
        raise AssertionError("Expected stall-only SURVIVAL_ENDURANCE to fail")
    except ValueError as exc:
        assert "SURVIVAL_ENDURANCE" in str(exc)

    # Negative 9: Overlay toggling battle_core=1 on a decoy slot must fail.
    bad9_ovl = [
        replace(
            good_overlays[0],
            slot_id=5,
            cond=_parse_cond_expr("CHAMPIONS", allow_slot_passive=True, loc="self-test"),
            field_mask=OVL_FIELD_BATTLE_CORE,
            battle_core=True,
        )
    ]
    try:
        validate_and_compile_rosters([base_pool], good_sets, {"test_pool": good_members}, {"test_pool": bad9_ovl}, species_catalog, items_meta, bonus_by_sp, bal_abilities)
        raise AssertionError("Expected battle_core+decoy collision via overlay to fail")
    except ValueError as exc:
        assert "battle_core and decoy_flag" in str(exc)

    # Negative 10: Member slot referencing a set_id with mismatched species must fail.
    bad10_mem = list(good_members)
    bad10_mem[2] = replace(bad10_mem[2], set_ids=("set_raticate",))
    try:
        validate_and_compile_rosters([base_pool], good_sets, {"test_pool": bad10_mem}, {"test_pool": []}, species_catalog, items_meta, bonus_by_sp, bal_abilities, check_unused_sets=False)
        raise AssertionError("Expected species mismatch between slot and set_id to fail")
    except ValueError as exc:
        assert "species" in str(exc)

    # Negative 11: pool_scope mismatch (REVERSE_INVERSE set referenced in GATE_STD pool) must fail.
    bad11_sets = dict(good_sets)
    bad11_sets["set_amoong_b"] = replace(good_sets["set_amoong_b"], pool_scope=("REVERSE_INVERSE",))
    try:
        validate_and_compile_rosters([base_pool], bad11_sets, {"test_pool": good_members}, {"test_pool": []}, species_catalog, items_meta, bonus_by_sp, bal_abilities)
        raise AssertionError("Expected pool_scope mismatch to fail")
    except ValueError as exc:
        assert "pool_scope" in str(exc)

    # Negative 12: Leader / Warmup fixed pool referencing >1 set_id must fail.
    leader_pool = replace(base_pool, is_leader=True, round_band="LEADER_STD")
    bad12_mem = [replace(m, must_include=True) for m in good_members[:6]]
    try:
        validate_and_compile_rosters([leader_pool], good_sets, {"test_pool": bad12_mem}, {"test_pool": []}, species_catalog, items_meta, bonus_by_sp, bal_abilities, check_unused_sets=False)
        raise AssertionError("Expected multi-set Leader slot to fail")
    except ValueError as exc:
        assert "exactly 1 set_id" in str(exc)

    # Negative 13: Adversarial greedy Item Clause dead-end across two 2-set slots sharing the same 2 items.
    bad13_sets = dict(good_sets)
    bad13_sets["set_alomo_a"] = replace(good_sets["set_alomo"], set_id="set_alomo_a", item="ITEM_SITRUS_BERRY")
    bad13_sets["set_alomo_b"] = replace(good_sets["set_alomo"], set_id="set_alomo_b", item="ITEM_MENTAL_HERB")
    bad13_sets["set_talon"] = replace(good_sets["set_talon"], item="ITEM_SITRUS_BERRY")
    bad13_mem = list(good_members)
    bad13_mem[2] = replace(bad13_mem[2], set_ids=("set_alomo_a", "set_alomo_b"))
    try:
        validate_and_compile_rosters([base_pool], bad13_sets, {"test_pool": bad13_mem}, {"test_pool": []}, species_catalog, items_meta, bonus_by_sp, bal_abilities, check_unused_sets=False)
        raise AssertionError("Expected greedy Item Clause dead-end to fail")
    except ValueError as exc:
        assert "Item Clause" in str(exc)

    # Negative 14: Unreachable variant set_id (always collides with fixed must_include Focus Sash).
    bad14_sets = dict(good_sets)
    bad14_sets["set_amoong_b"] = replace(good_sets["set_amoong_b"], item="ITEM_FOCUS_SASH")
    try:
        validate_and_compile_rosters([base_pool], bad14_sets, {"test_pool": good_members}, {"test_pool": []}, species_catalog, items_meta, bonus_by_sp, bal_abilities)
        raise AssertionError("Expected unreachable item-blocked set_id to fail")
    except ValueError as exc:
        assert "unreachable" in str(exc)

    # Negative 15: Unreferenced orphan set in rosters_sets.tsv must fail.
    bad15_sets = dict(good_sets)
    bad15_sets["set_orphan"] = replace(good_sets["set_alomo"], set_id="set_orphan")
    try:
        validate_and_compile_rosters([base_pool], bad15_sets, {"test_pool": good_members}, {"test_pool": []}, species_catalog, items_meta, bonus_by_sp, bal_abilities)
        raise AssertionError("Expected orphan set_id to fail")
    except ValueError as exc:
        assert "unreferenced" in str(exc)

    # Negative 16: Stale ev_rationale item keyword mismatch must fail.
    try:
        _check_ev_rationale_item_consistency(
            "bad_item_rat", "ITEM_LIFE_ORB", "威嚇チョッキ総合耐久", "self-test"
        )
        raise AssertionError("Expected ev_rationale item mismatch to fail")
    except ValueError as exc:
        assert "ITEM_ASSAULT_VEST" in str(exc)

    # Negative 17: GIMMICK_OPEN pool forbids Restricted Legendaries.
    prism_pool = replace(base_pool, pool_group="GIMMICK_OPEN")
    bad17_sets = dict(good_sets)
    bad17_sets["set_peli"] = replace(good_sets["set_peli"], species="SPECIES_KYOGRE", ability_slot=0, dmax_level=10)
    bad17_mem = list(good_members)
    bad17_mem[0] = replace(bad17_mem[0], species="SPECIES_KYOGRE", requires_tags=())
    try:
        validate_and_compile_rosters([prism_pool], bad17_sets, {"test_pool": bad17_mem}, {"test_pool": []}, species_catalog, items_meta, bonus_by_sp, bal_abilities)
        raise AssertionError("Expected Restricted Legendary in GIMMICK_OPEN to fail")
    except ValueError as exc:
        assert "GIMMICK_OPEN" in str(exc)

    # Positive + Negative 18..21: conditional sets (req_flags), base_set_id sparse inheritance,
    # partial-flag leak rejection, missing-baseline rejection, and RANK_POOL conditional legality.
    import tempfile

    bal_ab_bit = COND_FLAG_BITS["BAL_ABILITY"][1]
    bonus_bit = COND_FLAG_BITS["BONUS"][1]
    cond_sets = dict(good_sets)
    cond_sets["set_magmortar_base"] = _make_sample_set(
        "set_magmortar_base", "SPECIES_MAGMORTAR", "ITEM_SITRUS_BERRY",
        ("MOVE_OVERHEAT", "MOVE_THUNDERBOLT", "MOVE_PROTECT", "MOVE_WILL_O_WISP"),
        ability_slot=0, weight=100,
    )
    cond_sets["set_magmortar_mega_launcher"] = _make_sample_set(
        "set_magmortar_mega_launcher", "SPECIES_MAGMORTAR", "ITEM_LIFE_ORB",
        ("MOVE_OVERHEAT", "MOVE_AURA_SPHERE", "MOVE_DARK_PULSE", "MOVE_PROTECT"),
        ability_slot=1, weight=200,
    )
    cond_sets["set_magmortar_mega_launcher"] = replace(
        cond_sets["set_magmortar_mega_launcher"],
        diff_kind="MODE",
        req_flags=bal_ab_bit | bonus_bit,
        cond_expr="BAL_ABILITY&BONUS",
    )
    cond_members = list(good_members)
    cond_members[4] = MemberRow(
        pool_id="test_pool", slot_id=4, must_include=False, role_tags=("BREAKER",),
        requires_tags=(), battle_core=False, decoy_flag=False, species="SPECIES_MAGMORTAR",
        set_ids=("set_magmortar_base", "set_magmortar_mega_launcher"), notes="cond variant test",
    )
    res_cond = validate_and_compile_rosters(
        [base_pool], cond_sets, {"test_pool": cond_members}, {"test_pool": []},
        species_catalog, items_meta, bonus_by_sp, bal_abilities,
        check_unused_sets=False,
    )
    assert len(res_cond[0].valid_combos) == 1

    # Negative 18: conditional set claiming BAL_ABILITY only (without BONUS) must fail on bonus move.
    bad18_sets = dict(cond_sets)
    bad18_sets["set_magmortar_mega_launcher"] = replace(
        cond_sets["set_magmortar_mega_launcher"], req_flags=bal_ab_bit, cond_expr="BAL_ABILITY"
    )
    try:
        validate_and_compile_rosters(
            [base_pool], bad18_sets, {"test_pool": cond_members}, {"test_pool": []},
            species_catalog, items_meta, bonus_by_sp, bal_abilities, check_unused_sets=False,
        )
        raise AssertionError("Expected bonus move under BAL_ABILITY-only set to fail")
    except ValueError as exc:
        assert "bonus move" in str(exc)

    # Negative 19: slot with only conditional set (no baseline req_flags==0 set) must fail.
    bad19_members = list(cond_members)
    bad19_members[4] = replace(cond_members[4], set_ids=("set_magmortar_mega_launcher",))
    try:
        validate_and_compile_rosters(
            [base_pool], cond_sets, {"test_pool": bad19_members}, {"test_pool": []},
            species_catalog, items_meta, bonus_by_sp, bal_abilities, check_unused_sets=False,
        )
        raise AssertionError("Expected slot with no baseline set to fail")
    except ValueError as exc:
        assert "no eligible set_id" in str(exc)

    # Positive + Negative 20: RANK_POOL conditional set allows BAL_ABILITY&BONUS, rejects missing BONUS.
    rk_ok = replace(cond_sets["set_magmortar_mega_launcher"], set_id="rk_mag_ml", pool_scope=("RANK_POOL",))
    rk_sets = dict(good_sets)
    rk_sets["rk_mag_ml"] = rk_ok
    validate_and_compile_rosters(
        [base_pool], rk_sets, {"test_pool": good_members}, {"test_pool": []},
        species_catalog, items_meta, bonus_by_sp, bal_abilities, check_unused_sets=False,
    )
    rk_bad = replace(rk_ok, req_flags=bal_ab_bit, cond_expr="BAL_ABILITY")
    rk_bad_sets = dict(good_sets)
    rk_bad_sets["rk_mag_ml"] = rk_bad
    try:
        validate_and_compile_rosters(
            [base_pool], rk_bad_sets, {"test_pool": good_members}, {"test_pool": []},
            species_catalog, items_meta, bonus_by_sp, bal_abilities, check_unused_sets=False,
        )
        raise AssertionError("Expected RANK_POOL bonus move without BONUS flag to fail")
    except ValueError as exc:
        assert "without BONUS" in str(exc)

    # Positive + Negative 21: V2 TSV sparse base_set_id inheritance inherits points/nature verbatim.
    with tempfile.TemporaryDirectory() as td:
        p = pathlib.Path(td) / "sets_v2.tsv"
        p.write_text(
            "\t".join(SETS_HEADER_V2) + "\n"
            + "\t".join([
                "s_mag_base", "SPECIES_MAGMORTAR", "SINGLES", "RANK_POOL", "STANDARD", "40", "BASE",
                "ITEM_SITRUS_BERRY", "0", "NATURE_TIMID", "TYPE_FIRE", "0", "0", "0", "0",
                "2,0,0,32,0,32", "MOVE_OVERHEAT,MOVE_THUNDERBOLT,MOVE_FOCUS_BLAST,MOVE_WILL_O_WISP",
                "CS極振り特殊",
            ]) + "\n"
            + "\t".join([
                "s_mag_ml", "", "", "RANK_POOL", "STANDARD", "160", "MODE",
                "ITEM_LIFE_ORB", "1", "", "TYPE_FIGHTING", "", "", "", "",
                "", "MOVE_OVERHEAT,MOVE_AURA_SPHERE,MOVE_DARK_PULSE,MOVE_EARTH_POWER",
                "メガランチャー波動珠型", "BAL_ABILITY&BONUS", "s_mag_base",
            ]) + "\n",
            encoding="utf-8",
        )
        ord_v2, map_v2 = _read_sets_tsv(p, species_catalog, items_meta, valid_moves, valid_natures, valid_types)
        assert len(ord_v2) == 2
        assert map_v2["s_mag_ml"].species == "SPECIES_MAGMORTAR"
        assert map_v2["s_mag_ml"].nature == "NATURE_TIMID"
        assert map_v2["s_mag_ml"].points == (2, 0, 0, 32, 0, 32)
        assert map_v2["s_mag_ml"].ability_slot == 1
        assert map_v2["s_mag_ml"].req_flags == (bal_ab_bit | bonus_bit)

    print(f"gen_colosseum_rosters.py --self-test PASS (21 checks OK; {prod_summary})")


def main(argv: list[str] | None = None) -> int:
    """CLI entrypoint for Colosseum NPC roster validation and C header generation."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo-root", type=pathlib.Path, default=pathlib.Path("."))
    parser.add_argument("--output", type=pathlib.Path, default=None)
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args(argv)

    repo_root = args.repo_root.resolve()
    if args.self_test:
        _run_self_test(repo_root)
        return 0

    tdir = repo_root / "tools" / "custom_colosseum"
    output_path = (
        args.output or (repo_root / "src" / "data" / "custom" / "generated_colosseum_rosters.h")
    ).resolve()

    items_meta = _parse_items_header(repo_root / "src" / "data" / "items.h")
    valid_moves, valid_natures, valid_types, tr_classes, tr_pics = _parse_constants(repo_root)
    species_catalog = _parse_species_catalog(repo_root)
    bonus_by_sp, bal_abilities = _parse_balance_tables(repo_root, species_catalog)

    pools = _read_pools_tsv(tdir / "rosters_pools.tsv", tr_classes, tr_pics)
    pools_by_id = {p.pool_id: p for p in pools}
    ordered_sets, sets_by_id = _read_sets_tsv(
        tdir / "rosters_sets.tsv", species_catalog, items_meta, valid_moves, valid_natures, valid_types
    )
    members_by_pool = _read_members_tsv(tdir / "rosters_members.tsv", pools_by_id, sets_by_id, species_catalog)
    overlays_by_pool = _read_overlays_tsv(
        tdir / "rosters_overlays.tsv",
        set(pools_by_id.keys()),
        species_catalog,
        items_meta,
        valid_moves,
        valid_natures,
        valid_types,
    )
    validated = validate_and_compile_rosters(
        pools, sets_by_id, members_by_pool, overlays_by_pool, species_catalog, items_meta, bonus_by_sp, bal_abilities
    )
    header = render_header(validated, ordered_sets, sets_by_id, species_catalog, items_meta)
    _atomic_write_if_changed(output_path, header)
    return 0


if __name__ == "__main__":
    sys.exit(main())

#!/usr/bin/env python3
"""Validate Colosseum NPC roster TSVs and generate ROM const C header.

Single-source pipeline for the 3-layer Colosseum NPC roster architecture:
  1. Facility- & format-separated base pools (3 archetypes x must-include + candidates)
  2. Pre-validated 6-Pokemon validCombos[] bitmasks (O(1) runtime draw, zero clauses violations)
  3. Deterministic conditional overlays (Gimmick, Champions, Balance bits 24..27, Bonus, Passive)

Inputs:
  - tools/custom_colosseum/rosters_pools.tsv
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

MEMBERS_HEADER: tuple[str, ...] = (
    "pool_id",
    "slot_id",
    "must_include",
    "role_tag",
    "requires_tag",
    "battle_core",
    "decoy_flag",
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
    "ev_rationale",
)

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
}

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
class MemberRow:
    """Validated member specification row from rosters_members.tsv."""

    pool_id: str
    slot_id: int
    must_include: bool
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
    ev_rationale: str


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
        macros: dict[str, tuple[str, tuple[str, str, str], bool, bool]] = {}
        file_lines = txt.splitlines()
        idx = 0
        while idx < len(file_lines):
            line = file_lines[idx]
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
            is_r = bool(re.search(r"\.isRestrictedLegendary\s*=\s*TRUE", macro_body))
            is_m = bool(re.search(r"\.isMythical\s*=\s*TRUE", macro_body))
            abs_tuple = _extract_abilities_from_body(macro_body, ab_macros)
            if nat_m:
                macros[macro_name] = (nat_m.group(1), abs_tuple, is_r, is_m)
            idx += 1

        for m in re.finditer(r"\[(SPECIES_[A-Z0-9_]+)\]\s*=\s*\{", txt):
            sym = m.group(1)
            body, _ = _extract_brace_block(txt, m.end() - 1)
            nat_m = re.search(r"\.natDexNum\s*=\s*(NATIONAL_DEX_[A-Z0-9_]+)", body)
            if not nat_m:
                continue
            raw_info[sym] = SpeciesMeta(
                canonical=sym,
                nat_dex=nat_m.group(1),
                abilities=_extract_abilities_from_body(body, ab_macros),
                is_restricted=bool(re.search(r"\.isRestrictedLegendary\s*=\s*TRUE", body)),
                is_mythical=bool(re.search(r"\.isMythical\s*=\s*TRUE", body)),
            )

        for m in re.finditer(r"\[(SPECIES_[A-Z0-9_]+)\]\s*=\s*([A-Z0-9_]+_SPECIES_INFO)\s*\(([^)]*)\)", txt):
            sym, macro_name, arg_str = m.group(1), m.group(2), m.group(3)
            if macro_name not in macros:
                continue
            nat_dex, abs_tuple, is_r, is_m = macros[macro_name]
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
    """Parse 4 distinct valid MOVE_* symbols."""
    parts = [p.strip() for p in raw.split(",")]
    if len(parts) != 4:
        raise ValueError(f"{loc}: moves must have 4 comma-separated MOVE_* names, got '{raw}'")
    seen: set[str] = set()
    for mv in parts:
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
        if not (0 <= arch_idx <= 2):
            raise ValueError(f"{loc}: archetype_idx {arch_idx} out of [0..2]")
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


def _read_members_tsv(
    path: pathlib.Path,
    pool_ids: set[str],
    species_catalog: dict[str, SpeciesMeta],
    items_meta: dict[str, ItemMeta],
    valid_moves: set[str],
    valid_natures: set[str],
    valid_types: set[str],
) -> dict[str, list[MemberRow]]:
    """Read and structurally parse rosters_members.tsv grouped by pool_id."""
    if not path.is_file():
        raise FileNotFoundError(f"rosters_members.tsv not found: {path}")

    header_seen = False
    by_pool: dict[str, list[MemberRow]] = {pid: [] for pid in pool_ids}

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
        if pid not in pool_ids:
            raise ValueError(f"{loc}: unknown pool_id '{pid}'")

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

        item = row["item"]
        if item != "ITEM_NONE":
            if item not in items_meta:
                raise ValueError(f"{loc}: unknown item '{item}'")
            im = items_meta[item]
            if im.is_mail or im.pocket in UNALLOWED_ITEM_POCKETS:
                raise ValueError(f"{loc}: disallowed held item '{item}' (pocket={im.pocket})")

        ability_slot = int(row["ability_slot"])
        if ability_slot not in (0, 1, 2):
            raise ValueError(f"{loc}: ability_slot {ability_slot} out of [0..2]")

        nature = row["nature"]
        if nature not in valid_natures:
            raise ValueError(f"{loc}: unknown nature '{nature}'")

        tera_type = row["tera_type"]
        if tera_type not in valid_types:
            raise ValueError(f"{loc}: unknown tera_type '{tera_type}'")

        iv_speed_zero = _parse_bool01(row["iv_speed_zero"], "iv_speed_zero", loc)
        dmax_level = int(row["dmax_level"])
        if dmax_level not in (0, 10):
            raise ValueError(f"{loc}: dmax_level must be 0 or 10, got {dmax_level}")
        gmax_factor = _parse_bool01(row["gmax_factor"], "gmax_factor", loc)
        is_shiny = _parse_bool01(row["is_shiny"], "is_shiny", loc)
        points = _parse_points(row["points"], loc)
        moves = _parse_moves(row["moves"], valid_moves, loc)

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
                ev_rationale=row["ev_rationale"],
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


def _apply_overlay(member: MemberRow, ovl: OverlayRow) -> MemberRow:
    """Apply a single OverlayRow onto a MemberRow, returning a new MemberRow."""
    m = ovl.field_mask
    return replace(
        member,
        species=ovl.species if (m & OVL_FIELD_SPECIES) else member.species,
        item=ovl.item if (m & OVL_FIELD_ITEM) else member.item,
        ability_slot=ovl.ability_slot if (m & OVL_FIELD_ABILITY_SLOT) else member.ability_slot,
        nature=ovl.nature if (m & OVL_FIELD_NATURE) else member.nature,
        tera_type=ovl.tera_type if (m & OVL_FIELD_TERA_TYPE) else member.tera_type,
        iv_speed_zero=ovl.iv_speed_zero if (m & OVL_FIELD_IV_SPEED_ZERO) else member.iv_speed_zero,
        dmax_level=ovl.dmax_level if (m & OVL_FIELD_DMAX_LEVEL) else member.dmax_level,
        gmax_factor=ovl.gmax_factor if (m & OVL_FIELD_GMAX_FACTOR) else member.gmax_factor,
        is_shiny=ovl.is_shiny if (m & OVL_FIELD_IS_SHINY) else member.is_shiny,
        points=ovl.points if (m & OVL_FIELD_POINTS) else member.points,
        moves=ovl.moves if (m & OVL_FIELD_MOVES) else member.moves,
        battle_core=ovl.battle_core if (m & OVL_FIELD_BATTLE_CORE) else member.battle_core,
        decoy_flag=ovl.decoy_flag if (m & OVL_FIELD_DECOY_FLAG) else member.decoy_flag,
    )


def _check_six_mon_constraints(
    pool: PoolRow,
    six: tuple[MemberRow, ...],
    active_flags: int,
    species_catalog: dict[str, SpeciesMeta],
    items_meta: dict[str, ItemMeta],
    bonus_by_sp: dict[str, set[str]],
    bal_abilities: dict[str, tuple[str, str, str]],
    context_label: str,
) -> list[str]:
    """Check all competitive, facility, and mode-consistency rules for 6 resolved mons.

    Returns:
      List of violation messages (empty list means completely valid).
    """
    errors: list[str] = []
    seen_natdex: set[str] = set()
    seen_items: set[str] = set()
    all_role_tags: set[str] = set()
    restricted_count = 0
    mythical_count = 0
    survival_offense_count = 0

    bal_ab_on = (active_flags & COND_FLAG_BITS["BAL_ABILITY"][1]) != 0
    bonus_on = (active_flags & COND_FLAG_BITS["BONUS"][1]) != 0
    gimmick_none = (active_flags & COND_FLAG_BITS["GIMMICK_NONE"][1]) != 0

    for m in six:
        sm = species_catalog[m.species]
        if sm.nat_dex in seen_natdex:
            errors.append(f"{context_label}: Species Clause duplicate {sm.nat_dex} ({m.species})")
        seen_natdex.add(sm.nat_dex)

        if m.item != "ITEM_NONE":
            if m.item in seen_items:
                errors.append(f"{context_label}: Item Clause duplicate {m.item}")
            seen_items.add(m.item)
            if gimmick_none and items_meta[m.item].hold_effect in GIMMICK_HOLD_EFFECTS:
                errors.append(f"{context_label}: gimmick item {m.item} disallowed when GIMMICK_NONE")

        if m.battle_core and m.decoy_flag:
            errors.append(f"{context_label}: slot {m.slot_id} sets both battle_core and decoy_flag")

        eff_ab = bal_abilities.get(sm.canonical, sm.abilities) if bal_ab_on else sm.abilities
        if eff_ab[m.ability_slot] == "ABILITY_NONE":
            errors.append(
                f"{context_label}: slot {m.slot_id} ({m.species}) ability_slot={m.ability_slot} resolves to ABILITY_NONE"
            )

        if len(set(m.moves)) != 4:
            errors.append(f"{context_label}: slot {m.slot_id} ({m.species}) has duplicate moves")

        if not bonus_on:
            sp_bonus = bonus_by_sp.get(sm.canonical, set())
            for mv in m.moves:
                if mv in sp_bonus:
                    errors.append(
                        f"{context_label}: slot {m.slot_id} ({m.species}) uses bonus move {mv} when BONUS is OFF"
                    )

        if sm.is_restricted:
            restricted_count += 1
        if sm.is_mythical:
            mythical_count += 1

        all_role_tags.update(m.role_tags)
        if any(t in OFFENSIVE_SURVIVAL_TAGS for t in m.role_tags):
            survival_offense_count += 1

        if pool.format == "SINGLES":
            for t in m.role_tags + m.requires_tags:
                if t in DOUBLES_ONLY_TAGS:
                    errors.append(f"{context_label}: Singles slot {m.slot_id} uses Doubles-only tag '{t}'")

    for m in six:
        for req_tag in m.requires_tags:
            if req_tag not in all_role_tags:
                errors.append(f"{context_label}: slot {m.slot_id} ({m.species}) missing required tag '{req_tag}'")

    if pool.pool_group in ("GATE_STD", "SUNSET_NO_GIMMICK", "REVERSE_INVERSE", "SURVIVAL_ENDURANCE", "FACTORY_LEADER"):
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


def _default_gimmick_flag_for_group(pool_group: str) -> int:
    """Return canonical gimmick condition bit for a facility pool_group."""
    if pool_group == "SUNSET_NO_GIMMICK":
        return COND_FLAG_BITS["GIMMICK_NONE"][1]
    if pool_group == "STARVIEW_ALL":
        return COND_FLAG_BITS["GIMMICK_ALL"][1]
    return COND_FLAG_BITS["GIMMICK_TERA"][1]


def validate_and_compile_rosters(
    pools: list[PoolRow],
    members_by_pool: dict[str, list[MemberRow]],
    overlays_by_pool: dict[str, list[OverlayRow]],
    species_catalog: dict[str, SpeciesMeta],
    items_meta: dict[str, ItemMeta],
    bonus_by_sp: dict[str, set[str]],
    bal_abilities: dict[str, tuple[str, str, str]],
) -> list[ValidatedPool]:
    """Validate every pool, precompute validCombos[], and exhaustively lint overlays.

    Args:
      pools: Parsed PoolRow list.
      members_by_pool: Parsed MemberRow lists keyed by pool_id.
      overlays_by_pool: Parsed OverlayRow lists keyed by pool_id.
      species_catalog: Parsed vanilla species metadata.
      items_meta: Parsed item metadata.
      bonus_by_sp: Bonus move sets keyed by canonical species name.
      bal_abilities: Balance Mode ability overrides keyed by canonical species name.
    Returns:
      List of ValidatedPool objects ready for C header emission.
    Raises:
      ValueError: On any structural, combo, or overlay lint violation.
    """
    trainer_ids_by_bucket: dict[tuple[str, str, str], dict[str, int]] = {}
    validated: list[ValidatedPool] = []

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

        if pool.is_leader or pool.round_band in ("WARMUP", "LEADER_STD", "LEADER_MST"):
            if len(must_slots) != PARTY_SIZE or len(raw_members) != PARTY_SIZE:
                raise ValueError(
                    f"pool '{pool.pool_id}': fixed/leader/warmup pool must have exactly 6 must_include members"
                )
        else:
            if not (2 <= len(must_slots) <= 3):
                raise ValueError(
                    f"pool '{pool.pool_id}': regular pool must have 2..3 must_include members, got {len(must_slots)}"
                )
            if len(cand_slots) < (PARTY_SIZE - len(must_slots)):
                raise ValueError(f"pool '{pool.pool_id}': insufficient candidate members to fill 6 slots")

        raw_overlays = sorted(overlays_by_pool.get(pool.pool_id, []), key=lambda o: (o.priority, o.slot_id))
        for ovl in raw_overlays:
            if ovl.slot_id >= len(raw_members):
                raise ValueError(
                    f"pool '{pool.pool_id}': overlay slot_id={ovl.slot_id} out of range [0..{len(raw_members)-1}]"
                )

        # Build baseline flags honoring pool.unlock_cond so base combos respect pool requirements.
        gimmick_bit = _default_gimmick_flag_for_group(pool.pool_group)
        base_flags = gimmick_bit | COND_FLAG_BITS["CHAMPIONS"][1] | pool.unlock_cond.req_flags
        base_flags &= ~pool.unlock_cond.forbid_flags

        # Exhaustively enumerate candidate combinations and retain strictly legal 6-mon masks.
        need_cands = PARTY_SIZE - len(must_slots)
        valid_combos: list[int] = []
        first_rejection: str | None = None

        for picked_cands in itertools.combinations(cand_slots, need_cands):
            chosen_ids = sorted(must_slots + list(picked_cands))
            six = tuple(raw_members[i] for i in chosen_ids)
            # Apply base-condition overlays (non-slot-passive) if unlock_cond already implies flags.
            resolved_six = list(six)
            for idx_pos, mem in enumerate(resolved_six):
                cur = mem
                for ovl in raw_overlays:
                    if ovl.slot_id == mem.slot_id and _cond_matches(ovl.cond, base_flags, pool.unlock_cond.min_cauldron):
                        cur = _apply_overlay(cur, ovl)
                resolved_six[idx_pos] = cur

            errs = _check_six_mon_constraints(
                pool,
                tuple(resolved_six),
                base_flags,
                species_catalog,
                items_meta,
                bonus_by_sp,
                bal_abilities,
                f"pool '{pool.pool_id}' combo {chosen_ids}",
            )
            if not errs:
                mask = 0
                for sid in chosen_ids:
                    mask |= (1 << sid)
                valid_combos.append(mask)
            elif first_rejection is None:
                first_rejection = errs[0]

        if not valid_combos:
            raise ValueError(
                f"pool '{pool.pool_id}': 0 valid 6-Pokemon combinations found (sample error: {first_rejection})"
            )

        # Verify every valid combo across representative runtime mode combinations (overlays must never break clauses).
        bal_all = (
            COND_FLAG_BITS["BAL_STATS"][1]
            | COND_FLAG_BITS["BAL_ABILITY"][1]
            | COND_FLAG_BITS["BAL_ITEM"][1]
            | COND_FLAG_BITS["BAL_MOVE"][1]
        )
        champ_bit = COND_FLAG_BITS["CHAMPIONS"][1]
        bonus_bit = COND_FLAG_BITS["BONUS"][1]
        pas_bit = COND_FLAG_BITS["PASSIVE"][1]
        pas_slot_bit = COND_FLAG_BITS["PASSIVE_SLOT_ACTIVE"][1]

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

        for combo_mask in valid_combos:
            chosen_ids = [i for i in range(len(raw_members)) if (combo_mask & (1 << i)) != 0]
            for f, cauldron in test_states:
                resolved_six = []
                for sid in chosen_ids:
                    cur = raw_members[sid]
                    for ovl in raw_overlays:
                        if ovl.slot_id == sid and _cond_matches(ovl.cond, f, cauldron):
                            cur = _apply_overlay(cur, ovl)
                    resolved_six.append(cur)
                errs = _check_six_mon_constraints(
                    pool,
                    tuple(resolved_six),
                    f,
                    species_catalog,
                    items_meta,
                    bonus_by_sp,
                    bal_abilities,
                    f"pool '{pool.pool_id}' combo {chosen_ids} flags=0x{f:03X} cauldron={cauldron}",
                )
                if errs:
                    raise ValueError(errs[0])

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


def render_header(validated: list[ValidatedPool]) -> str:
    """Render ROM const C header src/data/custom/generated_colosseum_rosters.h."""
    lines: list[str] = [
        "/*",
        " * AUTO-GENERATED FILE — DO NOT EDIT DIRECTLY.",
        " * Generated by tools/custom_colosseum/gen_colosseum_rosters.py from",
        " * tools/custom_colosseum/rosters_{pools,members,overlays}.tsv.",
        " */",
        "#ifndef GUARD_CUSTOM_GENERATED_COLOSSEUM_ROSTERS_H",
        "#define GUARD_CUSTOM_GENERATED_COLOSSEUM_ROSTERS_H",
        "",
        f"#define CUSTOM_COLOSSEUM_GENERATED_POOL_COUNT {len(validated)}u",
        "",
    ]

    all_members: list[MemberRow] = []
    all_combos: list[int] = []
    all_overlays: list[OverlayRow] = []
    pool_entries: list[tuple[ValidatedPool, int, int, int]] = []

    for vp in validated:
        mem_off = len(all_members)
        combo_off = len(all_combos)
        ovl_off = len(all_overlays)
        all_members.extend(vp.members)
        all_combos.extend(vp.valid_combos)
        all_overlays.extend(vp.overlays)
        pool_entries.append((vp, mem_off, combo_off, ovl_off))

    # Emit GBA trainer name constants safely outside designated compound literals.
    for idx, (vp, _, _, _) in enumerate(pool_entries):
        lines.append(f'static const u8 sGenRosterGbaName_{idx}[] = _("{_c_escape(vp.pool.gba_name)}");')
    lines.append("")

    # Emit members table (guard zero-size C array).
    if all_members:
        lines.append(f"static const struct CustomColosseumRosterMember sGeneratedRosterMembers[{len(all_members)}] =")
        lines.append("{")
        for m in all_members:
            spec_c = _fmt_mon_spec_c(
                m.species, m.item, m.ability_slot, m.nature, m.tera_type,
                m.iv_speed_zero, m.dmax_level, m.gmax_factor, m.is_shiny,
                m.points, m.moves,
            )
            lines.append(f"    {{ {1 if m.battle_core else 0}u, {1 if m.decoy_flag else 0}u, {spec_c} }},")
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


def _make_sample_member(
    pool_id: str,
    slot_id: int,
    must: bool,
    species: str,
    item: str,
    moves: tuple[str, str, str, str],
    role_tags: tuple[str, ...] = ("CORE",),
    requires_tags: tuple[str, ...] = (),
    ability_slot: int = 0,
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


def _run_self_test(repo_root: pathlib.Path) -> None:
    """Run positive + negative fixture self-tests for all lint invariants."""
    items_meta = _parse_items_header(repo_root / "src" / "data" / "items.h")
    valid_moves, valid_natures, valid_types, tr_classes, tr_pics = _parse_constants(repo_root)
    species_catalog = _parse_species_catalog(repo_root)
    bonus_by_sp, bal_abilities = _parse_balance_tables(repo_root, species_catalog)

    # Validate production TSVs when present.
    tdir = repo_root / "tools" / "custom_colosseum"
    prod_pools_path = tdir / "rosters_pools.tsv"
    prod_members_path = tdir / "rosters_members.tsv"
    prod_overlays_path = tdir / "rosters_overlays.tsv"
    prod_summary = "prod=none"
    if prod_pools_path.is_file() and prod_members_path.is_file() and prod_overlays_path.is_file():
        p_rows = _read_pools_tsv(prod_pools_path, tr_classes, tr_pics)
        p_ids = {p.pool_id for p in p_rows}
        m_map = _read_members_tsv(prod_members_path, p_ids, species_catalog, items_meta, valid_moves, valid_natures, valid_types)
        o_map = _read_overlays_tsv(prod_overlays_path, p_ids, species_catalog, items_meta, valid_moves, valid_natures, valid_types)
        v_prod = validate_and_compile_rosters(p_rows, m_map, o_map, species_catalog, items_meta, bonus_by_sp, bal_abilities)
        total_combos = sum(len(vp.valid_combos) for vp in v_prod)
        total_ovls = sum(len(vp.overlays) for vp in v_prod)
        prod_summary = f"prod_pools={len(v_prod)}, prod_combos={total_combos}, prod_overlays={total_ovls}"

    # Synthetic positive fixture: 2 must + 5 candidates (7 total -> 5 combos; 1 combo filtered by NatDex dup -> 4 combos).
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
    good_members = [
        _make_sample_member("test_pool", 0, True, "SPECIES_PELIPPER", "ITEM_FOCUS_SASH", ("MOVE_HURRICANE", "MOVE_WEATHER_BALL", "MOVE_TAILWIND", "MOVE_PROTECT"), ("CORE", "WEATHER_SETTER"), ability_slot=1, battle_core=True),
        _make_sample_member("test_pool", 1, True, "SPECIES_BASCULIN_RED_STRIPED", "ITEM_CHOICE_BAND", ("MOVE_WAVE_CRASH", "MOVE_AQUA_JET", "MOVE_CRUNCH", "MOVE_FLIP_TURN"), ("CORE", "WEATHER_ABUSER"), ("WEATHER_SETTER",), ability_slot=1),
        _make_sample_member("test_pool", 2, False, "SPECIES_ALOMOMOLA", "ITEM_ROCKY_HELMET", ("MOVE_SCALD", "MOVE_FLIP_TURN", "MOVE_WISH", "MOVE_PROTECT"), ("SWITCH",), ability_slot=2),
        _make_sample_member("test_pool", 3, False, "SPECIES_RATICATE", "ITEM_FLAME_ORB", ("MOVE_FACADE", "MOVE_CRUNCH", "MOVE_SUCKER_PUNCH", "MOVE_PROTECT"), ("SWITCH",), ability_slot=1),
        _make_sample_member("test_pool", 4, False, "SPECIES_AMOONGUSS", "ITEM_SITRUS_BERRY", ("MOVE_SPORE", "MOVE_RAGE_POWDER", "MOVE_POLLEN_PUFF", "MOVE_PROTECT"), ("TECH",), ability_slot=2),
        _make_sample_member("test_pool", 5, False, "SPECIES_TALONFLAME", "ITEM_COVERT_CLOAK", ("MOVE_BRAVE_BIRD", "MOVE_FLARE_BLITZ", "MOVE_TAILWIND", "MOVE_PROTECT"), ("DECOY",), ability_slot=2, decoy_flag=True),
        _make_sample_member("test_pool", 6, False, "SPECIES_BASCULIN_BLUE_STRIPED", "ITEM_LIFE_ORB", ("MOVE_WAVE_CRASH", "MOVE_AQUA_JET", "MOVE_CRUNCH", "MOVE_PROTECT"), ("SWITCH",), ability_slot=1),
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
    res = validate_and_compile_rosters([base_pool], {"test_pool": good_members}, {"test_pool": good_overlays}, species_catalog, items_meta, bonus_by_sp, bal_abilities)
    # Candidate 6 (Basculin Blue) shares NatDex with must-slot 1 (Basculin Red), so only combo {0,1,2,3,4,5} survives!
    assert len(res[0].valid_combos) == 1, f"Expected 1 combo (Blue filtered by NatDex), got {len(res[0].valid_combos)}"

    # Negative 1: Bonus move leaked into base roster (when BONUS is OFF) must fail.
    bad1 = list(good_members)
    bad1[3] = replace(bad1[3], moves=("MOVE_EXTREME_SPEED", "MOVE_CRUNCH", "MOVE_SUCKER_PUNCH", "MOVE_PROTECT"))
    try:
        validate_and_compile_rosters([base_pool], {"test_pool": bad1}, {"test_pool": []}, species_catalog, items_meta, bonus_by_sp, bal_abilities)
        raise AssertionError("Expected bonus move leak to fail")
    except ValueError as exc:
        assert "bonus move" in str(exc)

    # Negative 2: Item Clause duplicate across must_include slots yields 0 combos -> must fail.
    bad2 = list(good_members)
    bad2[1] = replace(bad2[1], item="ITEM_FOCUS_SASH")
    try:
        validate_and_compile_rosters([base_pool], {"test_pool": bad2}, {"test_pool": []}, species_catalog, items_meta, bonus_by_sp, bal_abilities)
        raise AssertionError("Expected Item Clause duplicate to fail")
    except ValueError as exc:
        assert "Item Clause" in str(exc)

    # Negative 3: Missing required tag (TR_SWEEPER without TR_SETTER) yields 0 combos -> must fail.
    bad3 = list(good_members)
    bad3[1] = replace(bad3[1], requires_tags=("TR_SETTER",))
    try:
        validate_and_compile_rosters([base_pool], {"test_pool": bad3}, {"test_pool": []}, species_catalog, items_meta, bonus_by_sp, bal_abilities)
        raise AssertionError("Expected missing requires_tag to fail")
    except ValueError as exc:
        assert "TR_SETTER" in str(exc)

    # Negative 4: Gimmick item under SUNSET_NO_GIMMICK must fail.
    sunset_pool = replace(base_pool, pool_group="SUNSET_NO_GIMMICK")
    bad4 = list(good_members)
    bad4[2] = replace(bad4[2], item="ITEM_CHARIZARDITE_Y")
    try:
        validate_and_compile_rosters([sunset_pool], {"test_pool": bad4}, {"test_pool": []}, species_catalog, items_meta, bonus_by_sp, bal_abilities)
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
        validate_and_compile_rosters([base_pool], {"test_pool": good_members}, {"test_pool": bad5_ovl}, species_catalog, items_meta, bonus_by_sp, bal_abilities)
        raise AssertionError("Expected overlay Item Clause duplicate to fail")
    except ValueError as exc:
        assert "Item Clause" in str(exc)

    # Negative 6: CASTLE_GS with 3 Restricted Legendaries must fail.
    gs_pool = replace(base_pool, pool_group="CASTLE_GS")
    bad6 = list(good_members)
    bad6[0] = replace(bad6[0], species="SPECIES_KYOGRE", ability_slot=0, requires_tags=())
    bad6[1] = replace(bad6[1], species="SPECIES_MIRAIDON", ability_slot=0, requires_tags=())
    bad6[2] = replace(bad6[2], species="SPECIES_KORAIDON", ability_slot=0, must_include=True)
    try:
        validate_and_compile_rosters([gs_pool], {"test_pool": bad6}, {"test_pool": []}, species_catalog, items_meta, bonus_by_sp, bal_abilities)
        raise AssertionError("Expected 3 Restricted in CASTLE_GS to fail")
    except ValueError as exc:
        assert "CASTLE_GS" in str(exc)

    # Negative 7: SINGLES with Doubles-only Commander tag must fail.
    singles_pool = replace(base_pool, format="SINGLES")
    bad7 = list(good_members)
    bad7[1] = replace(bad7[1], role_tags=("CORE", "DONDOZO_COMMANDER"), requires_tags=())
    try:
        validate_and_compile_rosters([singles_pool], {"test_pool": bad7}, {"test_pool": []}, species_catalog, items_meta, bonus_by_sp, bal_abilities)
        raise AssertionError("Expected Doubles-only tag in SINGLES to fail")
    except ValueError as exc:
        assert "Doubles-only" in str(exc)

    # Negative 8: SURVIVAL_ENDURANCE with < 2 offensive slots must fail.
    surv_pool = replace(base_pool, pool_group="SURVIVAL_ENDURANCE")
    bad8 = [replace(m, role_tags=("WALL",), requires_tags=()) for m in good_members]
    try:
        validate_and_compile_rosters([surv_pool], {"test_pool": bad8}, {"test_pool": []}, species_catalog, items_meta, bonus_by_sp, bal_abilities)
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
        validate_and_compile_rosters([base_pool], {"test_pool": good_members}, {"test_pool": bad9_ovl}, species_catalog, items_meta, bonus_by_sp, bal_abilities)
        raise AssertionError("Expected battle_core+decoy collision via overlay to fail")
    except ValueError as exc:
        assert "battle_core and decoy_flag" in str(exc)

    print(f"gen_colosseum_rosters.py --self-test PASS (9 negative checks OK; {prod_summary})")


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
    pool_ids = {p.pool_id for p in pools}
    members_by_pool = _read_members_tsv(
        tdir / "rosters_members.tsv", pool_ids, species_catalog, items_meta, valid_moves, valid_natures, valid_types
    )
    overlays_by_pool = _read_overlays_tsv(
        tdir / "rosters_overlays.tsv", pool_ids, species_catalog, items_meta, valid_moves, valid_natures, valid_types
    )
    validated = validate_and_compile_rosters(
        pools, members_by_pool, overlays_by_pool, species_catalog, items_meta, bonus_by_sp, bal_abilities
    )
    header = render_header(validated)
    _atomic_write_if_changed(output_path, header)
    return 0


if __name__ == "__main__":
    sys.exit(main())

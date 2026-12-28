#!/usr/bin/env python3
"""Validate Colosseum opponent roster variants TSV and generate ROM const C header.

Inputs:
  - tools/custom_colosseum/opponent_variants.tsv
  - src/custom_colosseum.c (base Pattern A opponents for metadata & overlap checks)
  - include/constants/{species,moves,pokemon}.h
  - src/data/items.h
  - src/data/pokemon/species_info/*.h

Output:
  - src/data/custom/generated_opponent_variants.h (gitignored, ROM const)
"""

from __future__ import annotations

import argparse
from dataclasses import dataclass
import os
import pathlib
import re
import sys
import tempfile

TSV_HEADER: tuple[str, ...] = (
    "opponent_id",
    "variant",
    "archetype_utf8",
    "ai_style",
    "doubles_core",
    "slot",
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
)

AI_STYLE_MAP: dict[str, str] = {
    "BALANCED": "CUSTOM_COLOSSEUM_AI_BALANCED",
    "HYPER_OFFENSE": "CUSTOM_COLOSSEUM_AI_HYPER_OFFENSE",
    "TRICK_ROOM": "CUSTOM_COLOSSEUM_AI_TRICK_ROOM",
    "WEATHER_TERRAIN": "CUSTOM_COLOSSEUM_AI_WEATHER_TERRAIN",
    "BULKY_CYCLE": "CUSTOM_COLOSSEUM_AI_BULKY_CYCLE",
    "SETUP_SWEEP": "CUSTOM_COLOSSEUM_AI_SETUP_SWEEP",
}

EXCEPTION_LEADER_ORDER: tuple[tuple[str, str, str, int], ...] = (
    ("LEADER_STD_FACTORY", "COLOSSEUM_VAR_LEADER_STD_FACTORY", "CUSTOM_COLOSSEUM_FACTORY", 0),
    ("LEADER_MST_FACTORY", "COLOSSEUM_VAR_LEADER_MST_FACTORY", "CUSTOM_COLOSSEUM_FACTORY", 0),
    ("LEADER_STD_STARVIEW", "COLOSSEUM_VAR_LEADER_STD_STARVIEW", "CUSTOM_COLOSSEUM_STARVIEW", 2),
    ("LEADER_MST_STARVIEW", "COLOSSEUM_VAR_LEADER_MST_STARVIEW", "CUSTOM_COLOSSEUM_STARVIEW", 2),
)

PRIMAL_ORB_ITEMS: frozenset[str] = frozenset({"ITEM_RED_ORB", "ITEM_BLUE_ORB"})
MAX_ARCHETYPE_UTF8_BYTES = 60
MAX_SPECIES_OVERLAP = 1
MIN_TEAM_POINTS_SUM = 60
MAX_TEAM_POINTS_SUM = 66
MAX_SINGLE_STAT_POINTS = 32
PARTY_SIZE = 6


@dataclass(frozen=True)
class ItemMeta:
    """Minimal item classification parsed from src/data/items.h."""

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
class BaseOpponentMeta:
    """Base Pattern A opponent identity and roster parsed from src/custom_colosseum.c."""

    opponent_id: str
    tier_rule: int  # 0=Standard, 1=GS, 2=Unrestricted
    name_utf8: str
    archetype_utf8: str
    gba_name: str
    trainer_class: str
    trainer_pic: str
    is_leader: bool
    base_species: tuple[str, ...]


@dataclass(frozen=True)
class MonSpecRow:
    """Single validated Pokemon member row from opponent_variants.tsv."""

    slot: int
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
class VariantTeam:
    """Validated 6-Pokemon roster variant (B=1 or C=2) for one opponent."""

    opponent_id: str
    variant: int
    archetype_utf8: str
    ai_style: str
    doubles_core: int
    members: tuple[MonSpecRow, ...]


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
    """Parse src/data/items.h entries into ItemMeta dictionary."""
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


def _parse_moves_and_pokemon_constants(repo_root: pathlib.Path) -> tuple[set[str], set[str], set[str]]:
    """Parse valid MOVE_*, NATURE_*, and TYPE_* symbols from constants headers."""
    moves_h = repo_root / "include" / "constants" / "moves.h"
    pokemon_h = repo_root / "include" / "constants" / "pokemon.h"

    moves = set(re.findall(r"\b(MOVE_[A-Z0-9_]+)\b", moves_h.read_text(encoding="utf-8")))
    moves.discard("MOVE_NONE")

    poke_text = pokemon_h.read_text(encoding="utf-8")
    natures = set(re.findall(r"#define\s+(NATURE_[A-Z0-9_]+)\s+\d+", poke_text))
    types = set(re.findall(r"\b(TYPE_[A-Z0-9_]+)\s*=\s*\d+", poke_text))
    types.discard("TYPE_NONE")
    types.discard("TYPE_MYSTERY")

    if not moves or not natures or not types:
        raise ValueError("Failed to parse moves/natures/types constants")
    return moves, natures, types


def _extract_abilities_from_body(body: str) -> tuple[str, str, str]:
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

    # Handle conditional #if blocks inside .abilities (e.g., Gengar Levitate/Cursed Body).
    cond_m = re.search(r"\.abilities\s*=(.*?)\n\s*\.", body, re.DOTALL)
    if cond_m:
        found = re.findall(r"\b(ABILITY_[A-Z0-9_]+)\b", cond_m.group(1))
        if found:
            s0 = found[0]
            s1 = found[1] if len(found) > 1 else "ABILITY_NONE"
            s2 = found[2] if len(found) > 2 else "ABILITY_NONE"
            return (s0, s1, s2)

    return ("ABILITY_NONE", "ABILITY_NONE", "ABILITY_NONE")


def _parse_species_catalog(repo_root: pathlib.Path) -> tuple[set[str], dict[str, SpeciesMeta]]:
    """Parse species.h symbols/aliases and species_info/*.h metadata."""
    sp_h = (repo_root / "include" / "constants" / "species.h").read_text(encoding="utf-8")
    valid_syms = set(re.findall(r"\b(SPECIES_[A-Z0-9_]+)\b", sp_h))
    valid_syms.discard("SPECIES_NONE")

    aliases: dict[str, str] = {}
    for m in re.finditer(r"\b(SPECIES_[A-Z0-9_]+)\s*=\s*(SPECIES_[A-Z0-9_]+)", sp_h):
        aliases[m.group(1)] = m.group(2)

    sp_dir = repo_root / "src" / "data" / "pokemon" / "species_info"
    raw_info: dict[str, SpeciesMeta] = {}

    for hfile in sorted(sp_dir.glob("*.h")):
        txt = hfile.read_text(encoding="utf-8")

        # Parse macro-based species definitions (e.g., ARCEUS_SPECIES_INFO, OGERPON_SPECIES_INFO).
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
            abs_tuple = _extract_abilities_from_body(macro_body)
            if nat_m:
                macros[macro_name] = (nat_m.group(1), abs_tuple, is_r, is_m)
            idx += 1

        # Match direct designated initializers: [SPECIES_FOO] = { ... }
        for m in re.finditer(r"\[(SPECIES_[A-Z0-9_]+)\]\s*=\s*\{", txt):
            sym = m.group(1)
            body, _ = _extract_brace_block(txt, m.end() - 1)
            nat_m = re.search(r"\.natDexNum\s*=\s*(NATIONAL_DEX_[A-Z0-9_]+)", body)
            if not nat_m:
                continue
            abs_tuple = _extract_abilities_from_body(body)
            is_r = bool(re.search(r"\.isRestrictedLegendary\s*=\s*TRUE", body))
            is_m = bool(re.search(r"\.isMythical\s*=\s*TRUE", body))
            raw_info[sym] = SpeciesMeta(
                canonical=sym,
                nat_dex=nat_m.group(1),
                abilities=abs_tuple,
                is_restricted=is_r,
                is_mythical=is_m,
            )

        # Match macro invocations: [SPECIES_FOO] = MACRO_SPECIES_INFO(...)
        for m in re.finditer(r"\[(SPECIES_[A-Z0-9_]+)\]\s*=\s*([A-Z0-9_]+_SPECIES_INFO)\s*\(([^)]*)\)", txt):
            sym, macro_name, arg_str = m.group(1), m.group(2), m.group(3)
            if macro_name not in macros:
                continue
            nat_dex, abs_tuple, is_r, is_m = macros[macro_name]
            # OGERPON_SPECIES_INFO passes ability as a macro arg; resolve any ABILITY_* arg.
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

    # Resolve species.h aliases (e.g., SPECIES_TERAPAGOS -> SPECIES_TERAPAGOS_NORMAL).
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
    return valid_syms, catalog


def _parse_single_opponent_def(block: str, opponent_id: str, tier_rule: int) -> BaseOpponentMeta:
    """Parse one struct CustomColosseumOpponentDef initializer block from C source."""
    name_m = re.search(r'\.nameUtf8\s*=\s*"([^"]+)"', block)
    arch_m = re.search(r'\.archetypeUtf8\s*=\s*"([^"]+)"', block)
    gba_m = re.search(r"\.gbaName\s*=\s*([A-Za-z0-9_]+)", block)
    cls_m = re.search(r"\.trainerClass\s*=\s*(TRAINER_CLASS_[A-Z0-9_]+)", block)
    pic_m = re.search(r"\.trainerPic\s*=\s*(TRAINER_PIC_[A-Z0-9_]+)", block)
    ldr_m = re.search(r"\.isLeader\s*=\s*(TRUE|FALSE)", block)
    species_list = re.findall(r"\b(SPECIES_[A-Z0-9_]+)\b", block)

    if not all([name_m, arch_m, gba_m, cls_m, pic_m, ldr_m]) or len(species_list) != PARTY_SIZE:
        raise ValueError(
            f"Failed to parse base opponent '{opponent_id}' from src/custom_colosseum.c "
            f"(species_count={len(species_list)})"
        )

    return BaseOpponentMeta(
        opponent_id=opponent_id,
        tier_rule=tier_rule,
        name_utf8=name_m.group(1),
        archetype_utf8=arch_m.group(1),
        gba_name=gba_m.group(1),
        trainer_class=cls_m.group(1),
        trainer_pic=pic_m.group(1),
        is_leader=(ldr_m.group(1) == "TRUE"),
        base_species=tuple(species_list),
    )


def _iter_top_level_brace_blocks(body: str) -> list[str]:
    """Iterate top-level {...} blocks inside a C array initializer body."""
    blocks: list[str] = []
    i = 0
    in_str = False
    escape = False
    while i < len(body):
        ch = body[i]
        if in_str:
            if escape:
                escape = False
            elif ch == "\\":
                escape = True
            elif ch == '"':
                in_str = False
            i += 1
            continue
        if ch == '"':
            in_str = True
            i += 1
        elif ch == "{":
            inner, nxt = _extract_brace_block(body, i)
            blocks.append(inner)
            i = nxt
        else:
            i += 1
    return blocks


def _parse_base_opponents(colosseum_c_path: pathlib.Path) -> dict[str, BaseOpponentMeta]:
    """Parse all 34 variant-enabled base Pattern A opponents from src/custom_colosseum.c."""
    if not colosseum_c_path.is_file():
        raise FileNotFoundError(f"custom_colosseum.c not found: {colosseum_c_path}")
    text = colosseum_c_path.read_text(encoding="utf-8")
    result: dict[str, BaseOpponentMeta] = {}

    # 1. Parse sRegularOpponents[3][10].
    reg_m = re.search(r"static const struct CustomColosseumOpponentDef sRegularOpponents\[[^\]]+\]\[[^\]]+\]\s*=\s*\{", text)
    if not reg_m:
        raise ValueError("Could not locate sRegularOpponents in src/custom_colosseum.c")
    reg_body, _ = _extract_brace_block(text, reg_m.end() - 1)

    tier_tags = (
        ("COLOSSEUM_TIER_STANDARD", 0),
        ("COLOSSEUM_TIER_GS", 1),
        ("COLOSSEUM_TIER_UNRESTRICTED", 2),
    )
    for tier_sym, tier_idx in tier_tags:
        tm = re.search(rf"\[{tier_sym}\]\s*=\s*\{{", reg_body)
        if not tm:
            raise ValueError(f"Could not locate [{tier_sym}] in sRegularOpponents")
        tier_body, _ = _extract_brace_block(reg_body, tm.end() - 1)
        opp_blocks = _iter_top_level_brace_blocks(tier_body)
        if len(opp_blocks) != 10:
            raise ValueError(f"Expected 10 opponents in [{tier_sym}], found {len(opp_blocks)}")
        for pool_idx, opp_blk in enumerate(opp_blocks):
            oid = f"REG_{tier_idx}_{pool_idx}"
            result[oid] = _parse_single_opponent_def(opp_blk, oid, tier_idx)

    # 2. Parse exception Leaders from sLeaderOpponents and sMasterLeaderOpponents.
    std_m = re.search(r"static const struct CustomColosseumOpponentDef sLeaderOpponents\[[^\]]+\]\s*=\s*\{", text)
    mst_m = re.search(r"static const struct CustomColosseumOpponentDef sMasterLeaderOpponents\[[^\]]+\]\s*=\s*\{", text)
    if not std_m or not mst_m:
        raise ValueError("Could not locate leader tables in src/custom_colosseum.c")
    std_body, _ = _extract_brace_block(text, std_m.end() - 1)
    mst_body, _ = _extract_brace_block(text, mst_m.end() - 1)

    for oid, _macro_sym, cup_sym, tier_rule in EXCEPTION_LEADER_ORDER:
        src_body = std_body if oid.startswith("LEADER_STD_") else mst_body
        cm = re.search(rf"\[{cup_sym}\]\s*=\s*\{{", src_body)
        if not cm:
            raise ValueError(f"Could not locate [{cup_sym}] for {oid}")
        leader_blk, _ = _extract_brace_block(src_body, cm.end() - 1)
        result[oid] = _parse_single_opponent_def(leader_blk, oid, tier_rule)

    return result


def _expected_opponent_ids() -> list[str]:
    """Return canonical ordered list of all 34 variant-enabled opponent IDs."""
    ids = [f"REG_{t}_{i}" for t in range(3) for i in range(10)]
    ids.extend(entry[0] for entry in EXCEPTION_LEADER_ORDER)
    return ids


def _read_variants_tsv(path: pathlib.Path, expected_ids: set[str]) -> dict[tuple[str, int], VariantTeam]:
    """Read and structurally parse opponent_variants.tsv."""
    if not path.is_file():
        raise FileNotFoundError(f"opponent_variants.tsv not found: {path}")

    header_seen = False
    grouped_meta: dict[tuple[str, int], tuple[str, str, int]] = {}
    grouped_rows: dict[tuple[str, int], dict[int, MonSpecRow]] = {}

    for line_no, raw_line in enumerate(path.read_text(encoding="utf-8").splitlines(), start=1):
        stripped = raw_line.strip()
        if not stripped or stripped.startswith("#"):
            continue
        cells = raw_line.split("\t")
        if not header_seen:
            actual = tuple(c.strip() for c in cells)
            if actual != TSV_HEADER:
                raise ValueError(f"{path}:{line_no}: header mismatch, expected {TSV_HEADER}, got {actual}")
            header_seen = True
            continue
        if len(cells) != len(TSV_HEADER):
            raise ValueError(f"{path}:{line_no}: expected {len(TSV_HEADER)} columns, got {len(cells)}")

        (
            oid,
            var_s,
            arch_utf8,
            ai_style,
            dcore_s,
            slot_s,
            species,
            item,
            ab_s,
            nature,
            tera,
            iv0_s,
            dmax_s,
            gmax_s,
            shiny_s,
            pts_s,
            mvs_s,
        ) = (c.strip() for c in cells)

        if oid not in expected_ids:
            raise ValueError(f"{path}:{line_no}: unknown opponent_id '{oid}'")
        if var_s not in ("1", "2"):
            raise ValueError(f"{path}:{line_no}: variant must be 1 or 2, got '{var_s}'")
        variant = int(var_s)

        if not arch_utf8:
            raise ValueError(f"{path}:{line_no}: empty archetype_utf8")
        if len(arch_utf8.encode("utf-8")) > MAX_ARCHETYPE_UTF8_BYTES:
            raise ValueError(f"{path}:{line_no}: archetype_utf8 exceeds {MAX_ARCHETYPE_UTF8_BYTES} bytes: '{arch_utf8}'")
        if ai_style not in AI_STYLE_MAP:
            raise ValueError(f"{path}:{line_no}: invalid ai_style '{ai_style}'")
        if dcore_s not in ("1", "2"):
            raise ValueError(f"{path}:{line_no}: doubles_core must be 1 or 2, got '{dcore_s}'")
        doubles_core = int(dcore_s)

        if slot_s not in ("0", "1", "2", "3", "4", "5"):
            raise ValueError(f"{path}:{line_no}: slot must be 0..5, got '{slot_s}'")
        slot = int(slot_s)

        if ab_s not in ("0", "1", "2"):
            raise ValueError(f"{path}:{line_no}: ability_slot must be 0..2, got '{ab_s}'")
        ability_slot = int(ab_s)

        if iv0_s not in ("0", "1") or gmax_s not in ("0", "1") or shiny_s not in ("0", "1"):
            raise ValueError(f"{path}:{line_no}: boolean flags must be 0 or 1")
        if dmax_s not in ("0", "10"):
            raise ValueError(f"{path}:{line_no}: dmax_level must be 0 or 10, got '{dmax_s}'")

        pts_raw = [p.strip() for p in pts_s.split(",")]
        if len(pts_raw) != 6:
            raise ValueError(f"{path}:{line_no}: points must have 6 comma-separated integers, got '{pts_s}'")
        pts = tuple(int(p) for p in pts_raw)
        if any(p < 0 or p > MAX_SINGLE_STAT_POINTS for p in pts):
            raise ValueError(f"{path}:{line_no}: point out of [0..{MAX_SINGLE_STAT_POINTS}]: {pts}")
        pts_sum = sum(pts)
        if pts_sum < MIN_TEAM_POINTS_SUM or pts_sum > MAX_TEAM_POINTS_SUM:
            raise ValueError(f"{path}:{line_no}: points sum {pts_sum} outside [{MIN_TEAM_POINTS_SUM}..{MAX_TEAM_POINTS_SUM}]")

        mvs_raw = tuple(m.strip() for m in mvs_s.split(","))
        if len(mvs_raw) != 4:
            raise ValueError(f"{path}:{line_no}: moves must have 4 comma-separated symbols, got '{mvs_s}'")

        key = (oid, variant)
        meta = (arch_utf8, ai_style, doubles_core)
        if key in grouped_meta and grouped_meta[key] != meta:
            raise ValueError(f"{path}:{line_no}: metadata mismatch across slots for {key}: {meta} != {grouped_meta[key]}")
        grouped_meta[key] = meta

        slot_map = grouped_rows.setdefault(key, {})
        if slot in slot_map:
            raise ValueError(f"{path}:{line_no}: duplicate slot {slot} for {key}")
        slot_map[slot] = MonSpecRow(
            slot=slot,
            species=species,
            item=item,
            ability_slot=ability_slot,
            nature=nature,
            tera_type=tera,
            iv_speed_zero=(iv0_s == "1"),
            dmax_level=int(dmax_s),
            gmax_factor=(gmax_s == "1"),
            is_shiny=(shiny_s == "1"),
            points=pts,  # type: ignore[arg-type]
            moves=mvs_raw,  # type: ignore[arg-type]
        )

    if not header_seen:
        raise ValueError(f"{path}: missing required header {TSV_HEADER}")

    teams: dict[tuple[str, int], VariantTeam] = {}
    for oid in _expected_opponent_ids():
        for variant in (1, 2):
            key = (oid, variant)
            if key not in grouped_rows:
                raise ValueError(f"{path}: missing variant {variant} for opponent '{oid}'")
            slot_map = grouped_rows[key]
            if sorted(slot_map.keys()) != list(range(PARTY_SIZE)):
                raise ValueError(f"{path}: incomplete slots for {key}: {sorted(slot_map.keys())}")
            arch_utf8, ai_style, doubles_core = grouped_meta[key]
            teams[key] = VariantTeam(
                opponent_id=oid,
                variant=variant,
                archetype_utf8=arch_utf8,
                ai_style=ai_style,
                doubles_core=doubles_core,
                members=tuple(slot_map[i] for i in range(PARTY_SIZE)),
            )

    return teams


def validate_variants(
    teams: dict[tuple[str, int], VariantTeam],
    base_opponents: dict[str, BaseOpponentMeta],
    species_catalog: dict[str, SpeciesMeta],
    items_meta: dict[str, ItemMeta],
    valid_moves: set[str],
    valid_natures: set[str],
    valid_types: set[str],
) -> tuple[int, int]:
    """Validate legality, clauses, abilities, tier caps, and aggressive distinctness.

    Returns:
      Tuple (variant_team_count, max_observed_overlap).
    Raises:
      ValueError: On any legality, symbol, clause, or overlap violation.
    """
    max_overlap = 0

    for oid in _expected_opponent_ids():
        base = base_opponents[oid]
        var_b = teams[(oid, 1)]
        var_c = teams[(oid, 2)]

        # Enforce distinct archetype labels across Pattern A / B / C.
        if len({base.archetype_utf8, var_b.archetype_utf8, var_c.archetype_utf8}) != 3:
            raise ValueError(
                f"{oid}: archetype_utf8 must be distinct across A/B/C: "
                f"{(base.archetype_utf8, var_b.archetype_utf8, var_c.archetype_utf8)}"
            )

        base_natdex = {species_catalog[s].nat_dex for s in base.base_species}
        variant_natdex: dict[int, set[str]] = {}

        for team in (var_b, var_c):
            seen_natdex: set[str] = set()
            seen_items: set[str] = set()
            restricted_count = 0
            mythical_count = 0

            for mon in team.members:
                sp_meta = species_catalog.get(mon.species)
                if sp_meta is None:
                    raise ValueError(f"{oid} v{team.variant} slot {mon.slot}: unknown species '{mon.species}'")
                if sp_meta.nat_dex in seen_natdex:
                    raise ValueError(
                        f"{oid} v{team.variant} slot {mon.slot}: Species Clause duplicate '{sp_meta.nat_dex}' ({mon.species})"
                    )
                seen_natdex.add(sp_meta.nat_dex)

                if sp_meta.abilities[mon.ability_slot] == "ABILITY_NONE":
                    raise ValueError(
                        f"{oid} v{team.variant} slot {mon.slot}: {mon.species} ability_slot {mon.ability_slot} "
                        f"is ABILITY_NONE (abilities={sp_meta.abilities})"
                    )

                if sp_meta.is_restricted:
                    restricted_count += 1
                if sp_meta.is_mythical:
                    mythical_count += 1

                it_meta = items_meta.get(mon.item)
                if it_meta is None:
                    raise ValueError(f"{oid} v{team.variant} slot {mon.slot}: unknown item '{mon.item}'")
                if it_meta.pocket == "POCKET_KEY_ITEMS" or it_meta.is_mail:
                    raise ValueError(f"{oid} v{team.variant} slot {mon.slot}: ineligible Key/Mail item '{mon.item}'")
                if mon.item in seen_items:
                    raise ValueError(f"{oid} v{team.variant} slot {mon.slot}: Item Clause duplicate '{mon.item}'")
                seen_items.add(mon.item)

                if mon.nature not in valid_natures:
                    raise ValueError(f"{oid} v{team.variant} slot {mon.slot}: unknown nature '{mon.nature}'")
                if mon.tera_type not in valid_types:
                    raise ValueError(f"{oid} v{team.variant} slot {mon.slot}: invalid tera_type '{mon.tera_type}'")

                if len(set(mon.moves)) != 4:
                    raise ValueError(f"{oid} v{team.variant} slot {mon.slot}: duplicate move in {mon.moves}")
                for mv in mon.moves:
                    if mv not in valid_moves:
                        raise ValueError(f"{oid} v{team.variant} slot {mon.slot}: unknown move '{mv}'")

                # Enforce tier gimmick and Dynamax boundaries.
                is_mega_or_z = (
                    it_meta.hold_effect in ("HOLD_EFFECT_MEGA_STONE", "HOLD_EFFECT_Z_CRYSTAL")
                    or mon.item in PRIMAL_ORB_ITEMS
                )
                if base.tier_rule in (0, 1):
                    if is_mega_or_z:
                        raise ValueError(
                            f"{oid} v{team.variant} slot {mon.slot}: Mega/Z/Primal item '{mon.item}' forbidden in tier {base.tier_rule}"
                        )
                    if mon.dmax_level != 0 or mon.gmax_factor:
                        raise ValueError(
                            f"{oid} v{team.variant} slot {mon.slot}: Dynamax/G-Max forbidden in tier {base.tier_rule}"
                        )
                else:
                    if mon.gmax_factor and mon.dmax_level == 0:
                        raise ValueError(
                            f"{oid} v{team.variant} slot {mon.slot}: gmax_factor=1 requires dmax_level=10"
                        )

            # Enforce tier Restricted / Mythical limits.
            if base.tier_rule == 0:
                if restricted_count != 0 or mythical_count != 0:
                    raise ValueError(
                        f"{oid} v{team.variant}: Tier 0 requires 0 restricted & 0 mythical, got R={restricted_count}, M={mythical_count}"
                    )
            elif base.tier_rule == 1:
                if restricted_count < 1 or restricted_count > 2 or mythical_count != 0:
                    raise ValueError(
                        f"{oid} v{team.variant}: Tier 1 GS requires 1..2 restricted & 0 mythical, got R={restricted_count}, M={mythical_count}"
                    )

            variant_natdex[team.variant] = seen_natdex

        # Enforce aggressive-option distinctness: <= 1 overlapping National Dex species across A/B, A/C, B/C.
        pairs = (
            ("A-B", base_natdex, variant_natdex[1]),
            ("A-C", base_natdex, variant_natdex[2]),
            ("B-C", variant_natdex[1], variant_natdex[2]),
        )
        for label, set_x, set_y in pairs:
            overlap = sorted(set_x & set_y)
            if len(overlap) > MAX_SPECIES_OVERLAP:
                raise ValueError(
                    f"{oid} ({label}): overlap {len(overlap)} exceeds max {MAX_SPECIES_OVERLAP}: {overlap}"
                )
            if len(overlap) > max_overlap:
                max_overlap = len(overlap)

    return len(teams), max_overlap


def _c_escape(s: str) -> str:
    """Escape a UTF-8 string for a C string literal."""
    return s.replace("\\", "\\\\").replace('"', '\\"')


def _format_opponent_entry(base: BaseOpponentMeta, team: VariantTeam, indent: str) -> list[str]:
    """Render one struct CustomColosseumOpponentDef C initializer."""
    policy = "CUSTOM_COLOSSEUM_ROSTER_VARIANT_POOL" if base.is_leader else "CUSTOM_COLOSSEUM_ROSTER_AUTO"
    is_leader_c = "TRUE" if base.is_leader else "FALSE"
    lines = [
        f"{indent}{{",
        f'{indent}    .nameUtf8 = "{_c_escape(base.name_utf8)}", .archetypeUtf8 = "{_c_escape(team.archetype_utf8)}", .gbaName = {base.gba_name},',
        f"{indent}    .trainerClass = {base.trainer_class}, .trainerPic = {base.trainer_pic}, .isLeader = {is_leader_c},",
        f"{indent}    .rosterPolicy = {policy}, .aiStyle = {AI_STYLE_MAP[team.ai_style]}, .doublesCoreCount = {team.doubles_core},",
        f"{indent}    .members = {{",
    ]
    for mon in team.members:
        iv0 = "TRUE" if mon.iv_speed_zero else "FALSE"
        gmax = "TRUE" if mon.gmax_factor else "FALSE"
        shiny = "TRUE" if mon.is_shiny else "FALSE"
        pts = ", ".join(str(p) for p in mon.points)
        mvs = ", ".join(mon.moves)
        lines.append(
            f"{indent}        {{ {mon.species}, {mon.item}, {mon.ability_slot}, {mon.nature}, {mon.tera_type}, "
            f"{iv0}, {mon.dmax_level}, {gmax}, {shiny}, {{ {pts} }}, {{ {mvs} }} }},"
        )
    lines.append(f"{indent}    }},")
    lines.append(f"{indent}}},")
    return lines


def render_header(
    teams: dict[tuple[str, int], VariantTeam],
    base_opponents: dict[str, BaseOpponentMeta],
) -> str:
    """Emit deterministic ROM const C tables for Colosseum opponent roster variants."""
    lines: list[str] = [
        "/* AUTO-GENERATED FILE — DO NOT EDIT DIRECTLY.",
        " * Generated by tools/custom_colosseum/gen_opponent_variants.py from",
        " * tools/custom_colosseum/opponent_variants.tsv and src/custom_colosseum.c.",
        " */",
        "#ifndef GUARD_DATA_CUSTOM_GENERATED_OPPONENT_VARIANTS_H",
        "#define GUARD_DATA_CUSTOM_GENERATED_OPPONENT_VARIANTS_H",
        "",
        "#define CUSTOM_COLOSSEUM_ROSTER_VARIANT_EXTRA_COUNT      2u",
        f"#define CUSTOM_COLOSSEUM_EXCEPTION_LEADER_VARIANT_COUNT  {len(EXCEPTION_LEADER_ORDER)}u",
        "",
    ]

    for idx, (_oid, macro_sym, _cup, _tier) in enumerate(EXCEPTION_LEADER_ORDER):
        lines.append(f"#define {macro_sym:<34} {idx}u")

    lines.extend([
        "",
        "static const struct CustomColosseumOpponentDef sRegularOpponentVariants"
        "[COLOSSEUM_TIER_COUNT][CUSTOM_COLOSSEUM_REGULAR_POOL_PER_TIER]"
        "[CUSTOM_COLOSSEUM_ROSTER_VARIANT_EXTRA_COUNT] =",
        "{",
    ])

    tier_macros = (
        (0, "COLOSSEUM_TIER_STANDARD"),
        (1, "COLOSSEUM_TIER_GS"),
        (2, "COLOSSEUM_TIER_UNRESTRICTED"),
    )
    for tier_idx, tier_sym in tier_macros:
        lines.append(f"    [{tier_sym}] = {{")
        for pool_idx in range(10):
            oid = f"REG_{tier_idx}_{pool_idx}"
            base = base_opponents[oid]
            lines.append(f"        /* {oid}: {base.name_utf8} */")
            lines.append("        {")
            for variant in (1, 2):
                lines.extend(_format_opponent_entry(base, teams[(oid, variant)], "            "))
            lines.append("        },")
        lines.append("    },")

    lines.extend([
        "};",
        "",
        "static const struct CustomColosseumOpponentDef sExceptionLeaderVariants"
        "[CUSTOM_COLOSSEUM_EXCEPTION_LEADER_VARIANT_COUNT]"
        "[CUSTOM_COLOSSEUM_ROSTER_VARIANT_EXTRA_COUNT] =",
        "{",
    ])

    for oid, macro_sym, _cup, _tier in EXCEPTION_LEADER_ORDER:
        base = base_opponents[oid]
        lines.append(f"    [{macro_sym}] = {{")
        for variant in (1, 2):
            lines.extend(_format_opponent_entry(base, teams[(oid, variant)], "        "))
        lines.append("    },")

    lines.extend([
        "};",
        "",
        "STATIC_ASSERT(ARRAY_COUNT(sRegularOpponentVariants) == COLOSSEUM_TIER_COUNT,",
        "              CustomColosseumRegularVariantsTierCountMismatch);",
        "STATIC_ASSERT(ARRAY_COUNT(sExceptionLeaderVariants) == CUSTOM_COLOSSEUM_EXCEPTION_LEADER_VARIANT_COUNT,",
        "              CustomColosseumExceptionLeaderVariantsCountMismatch);",
        "",
        "#endif // GUARD_DATA_CUSTOM_GENERATED_OPPONENT_VARIANTS_H",
        "",
    ])
    return "\n".join(lines)


def _atomic_write_if_changed(path: pathlib.Path, content: str) -> bool:
    """Atomically write content only when changed so Make timestamps stay stable."""
    if path.is_file() and path.read_text(encoding="utf-8") == content:
        return False
    path.parent.mkdir(parents=True, exist_ok=True)
    fd, tmp_name = tempfile.mkstemp(prefix=".gen_opponent_variants_", dir=str(path.parent))
    try:
        with os.fdopen(fd, "w", encoding="utf-8", newline="\n") as f:
            f.write(content)
        os.replace(tmp_name, path)
    except BaseException:
        if os.path.exists(tmp_name):
            os.unlink(tmp_name)
        raise
    return True


def _replace_member(team: VariantTeam, slot: int, **kwargs: object) -> VariantTeam:
    """Return a copy of VariantTeam with selected MonSpecRow fields replaced."""
    members = list(team.members)
    old = members[slot]
    data = {f: getattr(old, f) for f in old.__dataclass_fields__}
    data.update(kwargs)
    members[slot] = MonSpecRow(**data)
    return VariantTeam(
        opponent_id=team.opponent_id,
        variant=team.variant,
        archetype_utf8=team.archetype_utf8,
        ai_style=team.ai_style,
        doubles_core=team.doubles_core,
        members=tuple(members),
    )


def _run_self_test(repo_root: pathlib.Path, tsv_path: pathlib.Path) -> None:
    """Verify positive generation and negative error-detection guards."""
    items_meta = _parse_items_header(repo_root / "src" / "data" / "items.h")
    valid_moves, valid_natures, valid_types = _parse_moves_and_pokemon_constants(repo_root)
    _, species_catalog = _parse_species_catalog(repo_root)
    base_opponents = _parse_base_opponents(repo_root / "src" / "custom_colosseum.c")
    teams = _read_variants_tsv(tsv_path, set(_expected_opponent_ids()))
    count, max_overlap = validate_variants(
        teams, base_opponents, species_catalog, items_meta, valid_moves, valid_natures, valid_types
    )
    assert count == 68, f"Expected 68 variant teams, got {count}"
    assert max_overlap <= MAX_SPECIES_OVERLAP, f"Overlap exceeded: {max_overlap}"

    # Negative 1: Tier 0 restricted legendary must fail.
    broken = dict(teams)
    broken[("REG_0_0", 1)] = _replace_member(broken[("REG_0_0", 1)], 0, species="SPECIES_KYOGRE", ability_slot=0)
    try:
        validate_variants(broken, base_opponents, species_catalog, items_meta, valid_moves, valid_natures, valid_types)
        raise AssertionError("Expected Tier 0 restricted legendary to raise ValueError")
    except ValueError as exc:
        assert "Tier 0" in str(exc)

    # Negative 2: Tier 1 Mega Stone must fail.
    broken = dict(teams)
    broken[("REG_1_0", 1)] = _replace_member(broken[("REG_1_0", 1)], 5, item="ITEM_SALAMENCITE")
    try:
        validate_variants(broken, base_opponents, species_catalog, items_meta, valid_moves, valid_natures, valid_types)
        raise AssertionError("Expected Tier 1 Mega Stone to raise ValueError")
    except ValueError as exc:
        assert "forbidden in tier 1" in str(exc)

    # Negative 3: Duplicate item in same team must fail.
    broken = dict(teams)
    dup_item = broken[("REG_0_0", 1)].members[0].item
    broken[("REG_0_0", 1)] = _replace_member(broken[("REG_0_0", 1)], 1, item=dup_item)
    try:
        validate_variants(broken, base_opponents, species_catalog, items_meta, valid_moves, valid_natures, valid_types)
        raise AssertionError("Expected duplicate item to raise ValueError")
    except ValueError as exc:
        assert "Item Clause" in str(exc)

    # Negative 4: National Dex duplicate (different forms of same species) must fail.
    broken = dict(teams)
    broken[("REG_0_1", 1)] = _replace_member(broken[("REG_0_1", 1)], 0, species="SPECIES_URSHIFU_SINGLE_STRIKE", ability_slot=0)
    broken[("REG_0_1", 1)] = _replace_member(broken[("REG_0_1", 1)], 1, species="SPECIES_URSHIFU_RAPID_STRIKE", ability_slot=0)
    try:
        validate_variants(broken, base_opponents, species_catalog, items_meta, valid_moves, valid_natures, valid_types)
        raise AssertionError("Expected National Dex duplicate to raise ValueError")
    except ValueError as exc:
        assert "Species Clause" in str(exc)

    # Negative 5: Ability slot pointing to ABILITY_NONE must fail.
    broken = dict(teams)
    broken[("REG_0_1", 1)] = _replace_member(broken[("REG_0_1", 1)], 2, species="SPECIES_WALKING_WAKE", ability_slot=1)
    try:
        validate_variants(broken, base_opponents, species_catalog, items_meta, valid_moves, valid_natures, valid_types)
        raise AssertionError("Expected ABILITY_NONE slot to raise ValueError")
    except ValueError as exc:
        assert "ABILITY_NONE" in str(exc)

    # Negative 6: Species overlap > 1 with base Pattern A must fail.
    broken = dict(teams)
    base_a_sp = base_opponents["REG_0_0"].base_species
    broken[("REG_0_0", 1)] = _replace_member(broken[("REG_0_0", 1)], 0, species=base_a_sp[0], ability_slot=1)
    broken[("REG_0_0", 1)] = _replace_member(broken[("REG_0_0", 1)], 1, species=base_a_sp[1], ability_slot=0)
    try:
        validate_variants(broken, base_opponents, species_catalog, items_meta, valid_moves, valid_natures, valid_types)
        raise AssertionError("Expected species overlap > 1 to raise ValueError")
    except ValueError as exc:
        assert "overlap" in str(exc)

    print(f"gen_opponent_variants.py --self-test PASS (variants={count}, max_overlap={max_overlap})")


def main(argv: list[str] | None = None) -> int:
    """CLI entrypoint for Colosseum opponent variant validation and header generation."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo-root", type=pathlib.Path, default=pathlib.Path("."))
    parser.add_argument("--input", type=pathlib.Path, default=None)
    parser.add_argument("--output", type=pathlib.Path, default=None)
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args(argv)

    repo_root = args.repo_root.resolve()
    tsv_path = (args.input or (repo_root / "tools" / "custom_colosseum" / "opponent_variants.tsv")).resolve()

    if args.self_test:
        _run_self_test(repo_root, tsv_path)
        return 0

    output_path = (
        args.output or (repo_root / "src" / "data" / "custom" / "generated_opponent_variants.h")
    ).resolve()
    items_meta = _parse_items_header(repo_root / "src" / "data" / "items.h")
    valid_moves, valid_natures, valid_types = _parse_moves_and_pokemon_constants(repo_root)
    _, species_catalog = _parse_species_catalog(repo_root)
    base_opponents = _parse_base_opponents(repo_root / "src" / "custom_colosseum.c")
    teams = _read_variants_tsv(tsv_path, set(_expected_opponent_ids()))
    validate_variants(teams, base_opponents, species_catalog, items_meta, valid_moves, valid_natures, valid_types)
    header = render_header(teams, base_opponents)
    _atomic_write_if_changed(output_path, header)
    return 0


if __name__ == "__main__":
    sys.exit(main())

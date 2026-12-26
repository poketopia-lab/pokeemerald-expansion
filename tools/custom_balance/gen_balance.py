#!/usr/bin/env python3
"""Validate balance/bonus-move TSV sources and generate ROM const C lookup tables.

Inputs (under --data-dir, default tools/custom_balance):
  - species_overrides.tsv  (base stat, typing, and ability overrides)
  - item_overrides.tsv     (holdEffect and holdEffectParam overrides)
  - move_overrides.tsv     (power, accuracy, pp, type, and priority overrides)
  - bonus_moves.tsv        (up to 4 curated non-vanilla bonus moves per species)

Repository headers and learnset sources (under --repo-root, default .):
  - include/constants/{species,pokemon,abilities,items,hold_effects,moves}.h
  - src/data/pokemon/form_species_tables.h (sUnownFormSpeciesIdTable for 28 Unown forms)
  - src/data/pokemon/species_info.h (evolutions, form tables, learnset symbols)
  - src/data/moves_info.h (move PP and effect checks for bonus moves)
  - src/data/custom/generated_learnables.h (when present)
  - src/data/pokemon/level_up_learnsets/*.h
  - src/data/pokemon/teachable_learnsets.h (when present)
  - src/data/pokemon/egg_moves.h
  - src/custom_move_editor.c (sCustomFormSpecialMoves, when present)

Outputs:
  - src/data/custom/generated_balance.h (or --output path), gitignored and ROM-const.
  - Optional normalized host TSV directory (--out-tsv-dir) emitting:
      balance_species.tsv, balance_items.tsv, balance_moves.tsv, bonus_moves.tsv
"""

from __future__ import annotations

import argparse
from dataclasses import dataclass
import os
import pathlib
import re
import sys
import tempfile

SCRIPT_DIR = pathlib.Path(__file__).resolve().parent
TOOLS_DIR = SCRIPT_DIR.parent
sys.path.insert(0, str(TOOLS_DIR / "custom_species_rank"))

import gen_species_rank as gsr

CUSTOM_BALANCE_ABILITY_KEEP = 0xFFFF
CUSTOM_BALANCE_ITEM_FLAG_EFFECT = 1 << 0
CUSTOM_BALANCE_ITEM_FLAG_PARAM = 1 << 1
CUSTOM_BALANCE_MOVE_FLAG_POWER = 1 << 0
CUSTOM_BALANCE_MOVE_FLAG_ACCURACY = 1 << 1
CUSTOM_BALANCE_MOVE_FLAG_PP = 1 << 2
CUSTOM_BALANCE_MOVE_FLAG_TYPE = 1 << 3
CUSTOM_BALANCE_MOVE_FLAG_PRIORITY = 1 << 4

MAX_PRE_EVO_HOPS = 4
UNOWN_BASE_SYMBOL = "SPECIES_UNOWN"
EXPECTED_UNOWN_FORM_COUNT = 28

# Upstream test/battle/ uses Wobbuffet and Wynaut as move-agnostic dummies.
FORBIDDEN_BONUS_SPECIES: frozenset[str] = frozenset({
    "SPECIES_WOBBUFFET",
    "SPECIES_WYNAUT",
})

SPECIES_TSV_HEADER: tuple[str, ...] = (
    "species", "hp", "atk", "def", "spa", "spd", "spe",
    "type1", "type2", "ability0", "ability1", "ability2", "note",
)
ITEM_TSV_HEADER: tuple[str, ...] = (
    "item", "holdEffect", "holdEffectParam", "note",
)
MOVE_TSV_HEADER: tuple[str, ...] = (
    "move", "power", "accuracy", "pp", "type", "priority", "note",
)
BONUS_TSV_HEADER: tuple[str, ...] = (
    "species", "move1", "move2", "move3", "move4", "note",
)

STR_DEFS: list[str] = [
    "-D_(x)=__STR__(x)",
    "-DCOMPOUND_STRING(x)=__STR__(x)",
    "-DITEM_NAME(x)=__STR__(x)",
]


@dataclass(frozen=True)
class RepoMetadata:
    """Preprocessed repository constants, move metadata, and learnset lookups."""

    species_ids: dict[str, int]
    species_aliases: dict[str, str]
    species_canonical_by_id: dict[int, str]
    type_ids: dict[str, int]
    ability_ids: dict[str, int]
    item_ids: dict[str, int]
    item_canonical_by_id: dict[int, str]
    hold_effect_ids: dict[str, int]
    move_ids: dict[str, int]
    move_canonical_by_id: dict[int, str]
    moves_count_gen9: int
    move_pp: dict[str, int]
    move_effect: dict[str, str]
    unown_forms: tuple[str, ...]
    learnable_pools: dict[str, frozenset[str]]


@dataclass(frozen=True)
class SpeciesOverride:
    """Validated species override row ready for header emission and TSV export."""

    species_id: int
    species: str
    hp: int
    atk: int
    defense: int
    spa: int
    spd: int
    spe: int
    type1: str
    type2: str
    abilities: tuple[str, str, str]


@dataclass(frozen=True)
class ItemOverride:
    """Validated item override row ready for header emission and TSV export."""

    item_id: int
    item: str
    hold_effect: str
    hold_effect_param: int
    flags: int


@dataclass(frozen=True)
class MoveOverride:
    """Validated move override row ready for header emission and TSV export."""

    move_id: int
    move: str
    power: int
    accuracy: int
    pp: int
    move_type: str
    priority: int
    flags: int


@dataclass(frozen=True)
class BonusMoveEntry:
    """Validated bonus-move row for one species (unused slots hold MOVE_NONE)."""

    species_id: int
    species: str
    moves: tuple[str, str, str, str]
    count: int


@dataclass(frozen=True)
class BalanceData:
    """All validated, Unown-propagated, strictly ID-sorted balance tables."""

    species_overrides: list[SpeciesOverride]
    item_overrides: list[ItemOverride]
    move_overrides: list[MoveOverride]
    bonus_moves: list[BonusMoveEntry]


def _parse_optional_int(raw: str, low: int, high: int, field: str, ctx: str) -> int | None:
    """Parse an optional decimal integer cell and enforce inclusive [low, high] bounds.

    Args:
      raw: Trimmed or untrimmed cell text.
      low: Minimum permitted integer value.
      high: Maximum permitted integer value.
      field: Column name for diagnostic messages.
      ctx: File and line number context string.
    Returns:
      Parsed integer, or None when raw is empty after stripping.
    Raises:
      ValueError: If raw is non-integer or outside [low, high].
    """
    token = raw.strip()
    if not token:
        return None
    # Reject floats, hex strings, or garbage tokens explicitly.
    if not re.fullmatch(r"-?\d+", token):
        raise ValueError(f"{ctx}: {field} must be an integer, got '{raw}'")
    val = int(token, 10)
    if val < low or val > high:
        raise ValueError(f"{ctx}: {field}={val} out of range [{low}..{high}]")
    return val


def _read_tsv_rows(path: pathlib.Path, expected_header: tuple[str, ...]) -> list[tuple[int, list[str]]]:
    """Read a TSV file, ignoring blank lines and '#' comments, validating header and width.

    Args:
      path: Path to the TSV file.
      expected_header: Exact expected column header tuple.
    Returns:
      List of (1-based line_number, cell_list) pairs for data rows.
    Raises:
      FileNotFoundError: If path does not exist.
      ValueError: If the header is missing/mismatched or any row has the wrong column count.
    """
    if not path.is_file():
        raise FileNotFoundError(f"TSV file not found: {path}")

    rows: list[tuple[int, list[str]]] = []
    header_seen = False
    for line_no, raw_line in enumerate(path.read_text(encoding="utf-8").splitlines(), start=1):
        stripped = raw_line.strip()
        if not stripped or stripped.startswith("#"):
            continue
        cells = raw_line.split("\t")
        if not header_seen:
            actual_header = tuple(c.strip() for c in cells)
            if actual_header != expected_header:
                raise ValueError(
                    f"{path}:{line_no}: header mismatch, expected {expected_header}, got {actual_header}"
                )
            header_seen = True
            continue
        if len(cells) != len(expected_header):
            raise ValueError(
                f"{path}:{line_no}: expected {len(expected_header)} tab-separated columns, got {len(cells)}"
            )
        rows.append((line_no, cells))

    if not header_seen:
        raise ValueError(f"{path}: missing required header row {expected_header}")
    return rows


def _canonical_symbol_by_id(enum_map: dict[str, int], header_path: pathlib.Path, prefix: str) -> dict[int, str]:
    """Choose one deterministic canonical symbol name per numeric enum ID.

    Prefers the primary declaration line over alias assignments (`A = B`) so emitted
    C initializers always use canonical names from include/constants/*.h.

    Args:
      enum_map: Map of symbol -> numeric ID parsed from preprocessed constants.
      header_path: Raw header path used to prefer non-alias declarations.
      prefix: Constant prefix (e.g. 'ITEM_', 'MOVE_', 'SPECIES_').
    Returns:
      Map of numeric ID -> canonical symbol name.
    """
    alias_sources: set[str] = set()
    if header_path.is_file():
        text = header_path.read_text(encoding="utf-8")
        alias_pat = re.compile(
            rf"(?:#define\s+({re.escape(prefix)}[A-Z0-9_]+)\s+{re.escape(prefix)}[A-Z0-9_]+"
            rf"|\b({re.escape(prefix)}[A-Z0-9_]+)\s*=\s*{re.escape(prefix)}[A-Z0-9_]+)"
        )
        for m in alias_pat.finditer(text):
            alias_sources.add(m.group(1) or m.group(2))

    canonical: dict[int, str] = {}
    for sym, val in enum_map.items():
        if sym in alias_sources:
            continue
        if val not in canonical:
            canonical[val] = sym
    for sym, val in enum_map.items():
        if val not in canonical:
            canonical[val] = sym
    return canonical


def _parse_unown_forms(repo_root: pathlib.Path, species_ids: dict[str, int]) -> tuple[str, ...]:
    """Extract all 28 cosmetic Unown form symbols from sUnownFormSpeciesIdTable.

    Args:
      repo_root: Repository root path.
      species_ids: Validated SPECIES_* -> numeric ID lookup.
    Returns:
      Ordered tuple of 28 Unown SPECIES_* symbols starting with SPECIES_UNOWN.
    Raises:
      ValueError: If the table is missing, malformed, or does not contain 28 valid forms.
    """
    table_path = repo_root / "src" / "data" / "pokemon" / "form_species_tables.h"
    if not table_path.is_file():
        raise ValueError(f"form_species_tables.h not found: {table_path}")

    text = table_path.read_text(encoding="utf-8")
    m = re.search(r"sUnownFormSpeciesIdTable\s*\[\]\s*=\s*\{(.*?)\};", text, re.DOTALL)
    if not m:
        raise ValueError("sUnownFormSpeciesIdTable not found in form_species_tables.h")

    forms: list[str] = []
    for sym in re.findall(r"\b(SPECIES_[A-Z0-9_]+)\b", m.group(1)):
        if sym not in species_ids:
            raise ValueError(f"Unknown Unown form symbol in sUnownFormSpeciesIdTable: {sym}")
        if sym not in forms:
            forms.append(sym)

    if len(forms) != EXPECTED_UNOWN_FORM_COUNT or forms[0] != UNOWN_BASE_SYMBOL:
        raise ValueError(
            f"Expected {EXPECTED_UNOWN_FORM_COUNT} Unown forms starting with {UNOWN_BASE_SYMBOL}, got {len(forms)}"
        )
    return tuple(forms)


def _parse_moves_pp_and_effect(
    cpp: str,
    repo_root: pathlib.Path,
    type_ids: dict[str, int],
) -> tuple[dict[str, int], dict[str, str]]:
    """Preprocess src/data/moves_info.h and extract PP and effect per MOVE_*.

    Args:
      cpp: C preprocessor binary path.
      repo_root: Repository root path.
      type_ids: TYPE_* symbol -> integer map passed to eval_c_expr.
    Returns:
      Tuple (move_pp, move_effect) keyed by MOVE_* symbol.
    """
    moves_pp = gsr.run_cpp(
        cpp,
        repo_root,
        """
        #include "config/general.h"
        #include "config/battle.h"
        #include "config/pokemon.h"
        #include "constants/global.h"
        #include "constants/abilities.h"
        #include "constants/battle.h"
        #include "constants/battle_move_effects.h"
        #include "constants/battle_script_commands.h"
        #include "constants/battle_set_effect.h"
        #include "constants/battle_string_ids.h"
        #include "constants/hold_effects.h"
        #include "constants/moves.h"
        #include "constants/contest.h"
        #include "constants/pokemon.h"
        #include "data/moves_info.h"
        """,
        extra_defs=STR_DEFS,
    )

    pp_map: dict[str, int] = {}
    effect_map: dict[str, str] = {}
    for sym, block in gsr.extract_designated_entries(moves_pp, "MOVE_"):
        pm = re.search(r"\.pp\s*=\s*([^,\n}]+)", block)
        em = re.search(r"\.effect\s*=\s*(EFFECT_[A-Z0-9_]+)", block)
        if pm:
            try:
                pp_map[sym] = int(gsr.eval_c_expr(pm.group(1), type_ids))
            except Exception:
                pp_map[sym] = 0
        else:
            pp_map[sym] = 0
        effect_map[sym] = em.group(1) if em else "EFFECT_HIT"

    return pp_map, effect_map


def _parse_generated_learnables(repo_root: pathlib.Path) -> dict[str, set[str]]:
    """Parse src/data/custom/generated_learnables.h into species -> set of MOVE_* symbols.

    Args:
      repo_root: Repository root path.
    Returns:
      Mapping from SPECIES_* symbol -> set of historical learnable MOVE_* symbols.
    """
    path = repo_root / "src" / "data" / "custom" / "generated_learnables.h"
    if not path.is_file():
        return {}

    text = path.read_text(encoding="utf-8")
    pool = re.findall(r"CUSTOM_LEARNABLE_PACK\(\s*(MOVE_[A-Z0-9_]+)\s*,", text)
    result: dict[str, set[str]] = {}
    span_pat = re.compile(
        r"\[\s*(SPECIES_[A-Z0-9_]+)\s*\]\s*=\s*\{\s*\.offset\s*=\s*(\d+)u\s*,\s*\.count\s*=\s*(\d+)u\s*\}"
    )
    for m in span_pat.finditer(text):
        sp = m.group(1)
        offset = int(m.group(2), 10)
        count = int(m.group(3), 10)
        result[sp] = set(pool[offset : offset + count])
    return result


def _parse_level_up_learnsets(repo_root: pathlib.Path) -> dict[str, set[str]]:
    """Parse all src/data/pokemon/level_up_learnsets/*.h files into array -> MOVE_* set.

    Args:
      repo_root: Repository root path.
    Returns:
      Mapping from C array symbol (e.g. 'sPikachuLevelUpLearnset') -> union of MOVE_* across gens.
    """
    lu_dir = repo_root / "src" / "data" / "pokemon" / "level_up_learnsets"
    result: dict[str, set[str]] = {}
    if not lu_dir.is_dir():
        return result

    arr_pat = re.compile(
        r"static const struct LevelUpMove\s+(s[A-Za-z0-9_]+LevelUpLearnset)\s*\[\]\s*=\s*\{(.*?)\};",
        re.DOTALL,
    )
    for h_path in sorted(lu_dir.glob("*.h")):
        text = h_path.read_text(encoding="utf-8", errors="replace")
        for m in arr_pat.finditer(text):
            moves = re.findall(r"LEVEL_UP_MOVE\([^,]+,\s*(MOVE_[A-Z0-9_]+)\)", m.group(2))
            result.setdefault(m.group(1), set()).update(moves)
    return result


def _parse_u16_move_arrays(path: pathlib.Path, suffix: str) -> dict[str, set[str]]:
    """Parse static const u16 s*<suffix>[] move arrays (teachable or egg learnsets).

    Args:
      path: Header file path.
      suffix: Array name suffix (e.g. 'TeachableLearnset' or 'EggMoveLearnset').
    Returns:
      Mapping from C array symbol -> set of MOVE_* constants (excluding MOVE_UNAVAILABLE).
    """
    if not path.is_file():
        return {}

    text = path.read_text(encoding="utf-8", errors="replace")
    arr_pat = re.compile(
        rf"static const u16\s+(s[A-Za-z0-9_]+{re.escape(suffix)})\s*\[\]\s*=\s*\{{(.*?)\}};",
        re.DOTALL,
    )
    result: dict[str, set[str]] = {}
    for m in arr_pat.finditer(text):
        moves = {mv for mv in re.findall(r"\b(MOVE_[A-Z0-9_]+)\b", m.group(2)) if mv != "MOVE_UNAVAILABLE"}
        result[m.group(1)] = moves
    return result


def _parse_form_special_moves(repo_root: pathlib.Path) -> dict[str, set[str]]:
    """Parse sCustomFormSpecialMoves[] from src/custom_move_editor.c when present.

    Args:
      repo_root: Repository root path.
    Returns:
      Mapping from SPECIES_* symbol -> set of form-special MOVE_* symbols.
    """
    path = repo_root / "src" / "custom_move_editor.c"
    if not path.is_file():
        return {}

    text = path.read_text(encoding="utf-8", errors="replace")
    m = re.search(r"sCustomFormSpecialMoves\[\]\s*=\s*\{(.*?)\};", text, re.DOTALL)
    if not m:
        return {}

    result: dict[str, set[str]] = {}
    for sp, mv in re.findall(r"\{\s*(SPECIES_[A-Z0-9_]+)\s*,\s*(MOVE_[A-Z0-9_]+)\s*\}", m.group(1)):
        result.setdefault(sp, set()).add(mv)
    return result


def _parse_form_table_bases(repo_root: pathlib.Path, species_aliases: dict[str, str]) -> dict[str, str]:
    """Parse form_species_tables.h into form table C symbol -> canonical base SPECIES_*.

    Args:
      repo_root: Repository root path.
      species_aliases: Alias -> canonical species symbol lookup.
    Returns:
      Mapping from C form table symbol (e.g. 'sCherrimFormSpeciesIdTable') -> base SPECIES_*.
    """
    path = repo_root / "src" / "data" / "pokemon" / "form_species_tables.h"
    if not path.is_file():
        return {}

    text = path.read_text(encoding="utf-8", errors="replace")
    pat = re.compile(r"static const u16\s+(s[A-Za-z0-9_]+FormSpeciesIdTable)\s*\[\]\s*=\s*\{(.*?)\};", re.DOTALL)
    bases: dict[str, str] = {}
    for m in pat.finditer(text):
        first = re.search(r"\b(SPECIES_[A-Z0-9_]+)\b", m.group(2))
        if first:
            sym = first.group(1)
            bases[m.group(1)] = species_aliases.get(sym, sym)
    return bases


def _collect_learnable_pools(
    cpp: str,
    repo_root: pathlib.Path,
    species_ids: dict[str, int],
    species_aliases: dict[str, str],
) -> dict[str, frozenset[str]]:
    """Build complete vanilla learnable move pools per canonical SPECIES_*.

    Combines generated_learnables.h (when present), all level_up_learnsets/*.h,
    teachable_learnsets.h (when present), egg_moves.h, and sCustomFormSpecialMoves,
    including base form (formSpeciesIdTable[0]) and full pre-evolution ancestry.

    Args:
      cpp: C preprocessor binary path.
      repo_root: Repository root path.
      species_ids: SPECIES_* -> numeric ID lookup.
      species_aliases: Alias -> canonical species symbol lookup.
    Returns:
      Mapping from canonical SPECIES_* symbol -> frozenset of vanilla MOVE_* symbols.
    """
    gen_learnables = _parse_generated_learnables(repo_root)
    lu_arrays = _parse_level_up_learnsets(repo_root)
    teach_arrays = _parse_u16_move_arrays(
        repo_root / "src" / "data" / "pokemon" / "teachable_learnsets.h",
        "TeachableLearnset",
    )
    egg_arrays = _parse_u16_move_arrays(
        repo_root / "src" / "data" / "pokemon" / "egg_moves.h",
        "EggMoveLearnset",
    )
    form_special = _parse_form_special_moves(repo_root)
    form_table_bases = _parse_form_table_bases(repo_root, species_aliases)

    species_pp = gsr.run_cpp(
        cpp,
        repo_root,
        """
        #include "config/general.h"
        #include "config/pokemon.h"
        #include "config/battle.h"
        #include "config/overworld.h"
        #include "constants/global.h"
        #include "constants/pokemon.h"
        #include "constants/species.h"
        #include "constants/pokedex.h"
        #include "constants/items.h"
        #include "constants/moves.h"
        #include "constants/abilities.h"
        #include "constants/cries.h"
        #include "data/pokemon/species_info.h"
        """,
        extra_defs=STR_DEFS,
    )

    lu_sym_by_sp: dict[str, str] = {}
    teach_sym_by_sp: dict[str, str] = {}
    egg_sym_by_sp: dict[str, str] = {}
    base_form_by_sp: dict[str, str] = {}
    pre_evos_by_sp: dict[str, set[str]] = {}

    for raw_sp, block in gsr.extract_designated_entries(species_pp, "SPECIES_"):
        sp = species_aliases.get(raw_sp, raw_sp)
        if sp not in species_ids:
            continue

        m_lu = re.search(r"\.levelUpLearnset\s*=\s*([A-Za-z0-9_]+)", block)
        if m_lu:
            lu_sym_by_sp[sp] = m_lu.group(1)

        m_teach = re.search(r"\.teachableLearnset\s*=\s*([A-Za-z0-9_]+)", block)
        if m_teach:
            teach_sym_by_sp[sp] = m_teach.group(1)

        m_egg = re.search(r"\.eggMoveLearnset\s*=\s*([A-Za-z0-9_]+)", block)
        if m_egg:
            egg_sym_by_sp[sp] = m_egg.group(1)

        m_ft = re.search(r"\.formSpeciesIdTable\s*=\s*([A-Za-z0-9_]+)", block)
        if m_ft and m_ft.group(1) in form_table_bases:
            base_form_by_sp[sp] = form_table_bases[m_ft.group(1)]

        m_evo = re.search(r"\.evolutions\s*=\s*(.*?)(?=,\s*\.[a-zA-Z]|\Z)", block, re.DOTALL)
        if m_evo:
            for target_raw in re.findall(r"\b(SPECIES_[A-Z0-9_]+)\b", m_evo.group(1)):
                target = species_aliases.get(target_raw, target_raw)
                if target in species_ids and target != sp:
                    pre_evos_by_sp.setdefault(target, set()).add(sp)

    def direct_pool(sp: str) -> set[str]:
        moves: set[str] = set()
        # Include both direct species entries and base form fallback.
        candidates = [sp]
        base = base_form_by_sp.get(sp)
        if base and base != sp:
            candidates.append(base)
        for cand in candidates:
            moves.update(gen_learnables.get(cand, ()))
            if cand in lu_sym_by_sp:
                moves.update(lu_arrays.get(lu_sym_by_sp[cand], ()))
            if cand in teach_sym_by_sp:
                moves.update(teach_arrays.get(teach_sym_by_sp[cand], ()))
            if cand in egg_sym_by_sp:
                moves.update(egg_arrays.get(egg_sym_by_sp[cand], ()))
            moves.update(form_special.get(cand, ()))
        return moves

    all_pools: dict[str, frozenset[str]] = {}
    all_species = set(lu_sym_by_sp) | set(teach_sym_by_sp) | set(egg_sym_by_sp) | set(gen_learnables) | set(base_form_by_sp)
    for sp in all_species:
        combined: set[str] = set()
        frontier = {sp}
        visited: set[str] = set()
        for _ in range(MAX_PRE_EVO_HOPS + 1):
            next_frontier: set[str] = set()
            for cur in frontier:
                if cur in visited:
                    continue
                visited.add(cur)
                combined.update(direct_pool(cur))
                # Traverse pre-evolutions of both cur and cur's base form.
                next_frontier.update(pre_evos_by_sp.get(cur, ()))
                cur_base = base_form_by_sp.get(cur)
                if cur_base:
                    next_frontier.update(pre_evos_by_sp.get(cur_base, ()))
            frontier = next_frontier
            if not frontier:
                break
        all_pools[sp] = frozenset(combined)
    return all_pools


def load_repo_metadata(repo_root: pathlib.Path) -> RepoMetadata:
    """Load and preprocess all repository constants, move info, and learnable pools.

    Args:
      repo_root: Path to the emerald-poketopia repository root.
    Returns:
      Populated RepoMetadata instance.
    Raises:
      RuntimeError: If no C preprocessor is found or preprocessing fails.
      ValueError: If required constants (e.g. MOVES_COUNT_GEN9) or Unown forms are missing.
    """
    cpp = gsr.find_cpp()
    const_pp = gsr.run_cpp(
        cpp,
        repo_root,
        """
        #include "config/general.h"
        #include "config/pokemon.h"
        #include "config/battle.h"
        #include "config/overworld.h"
        #include "constants/global.h"
        #include "constants/pokemon.h"
        #include "constants/species.h"
        #include "constants/pokedex.h"
        #include "constants/items.h"
        #include "constants/hold_effects.h"
        #include "constants/moves.h"
        #include "constants/abilities.h"
        """,
        extra_defs=STR_DEFS,
    )

    species_ids = gsr.parse_enum_values(const_pp, "SPECIES_")
    _, species_aliases = gsr.parse_species_aliases(repo_root / "include" / "constants" / "species.h")
    species_canonical = _canonical_symbol_by_id(
        species_ids, repo_root / "include" / "constants" / "species.h", "SPECIES_"
    )
    type_ids = gsr.parse_enum_values(const_pp, "TYPE_")
    ability_ids = gsr.parse_enum_values(const_pp, "ABILITY_")
    item_ids = gsr.parse_enum_values(const_pp, "ITEM_")
    item_canonical = _canonical_symbol_by_id(
        item_ids, repo_root / "include" / "constants" / "items.h", "ITEM_"
    )
    hold_effect_ids = gsr.parse_enum_values(const_pp, "HOLD_EFFECT_")
    move_ids = gsr.parse_enum_values(const_pp, "MOVE_")
    move_canonical = _canonical_symbol_by_id(
        move_ids, repo_root / "include" / "constants" / "moves.h", "MOVE_"
    )
    move_counts = gsr.parse_enum_values(const_pp, "MOVES_COUNT_")
    if "MOVES_COUNT_GEN9" not in move_counts:
        raise ValueError("MOVES_COUNT_GEN9 not found in include/constants/moves.h")
    moves_count_gen9 = move_counts["MOVES_COUNT_GEN9"]

    move_pp, move_effect = _parse_moves_pp_and_effect(cpp, repo_root, type_ids)
    unown_forms = _parse_unown_forms(repo_root, species_ids)
    learnable_pools = _collect_learnable_pools(cpp, repo_root, species_ids, species_aliases)

    return RepoMetadata(
        species_ids=species_ids,
        species_aliases=species_aliases,
        species_canonical_by_id=species_canonical,
        type_ids=type_ids,
        ability_ids=ability_ids,
        item_ids=item_ids,
        item_canonical_by_id=item_canonical,
        hold_effect_ids=hold_effect_ids,
        move_ids=move_ids,
        move_canonical_by_id=move_canonical,
        moves_count_gen9=moves_count_gen9,
        move_pp=move_pp,
        move_effect=move_effect,
        unown_forms=unown_forms,
        learnable_pools=learnable_pools,
    )


def _resolve_species(raw: str, meta: RepoMetadata, ctx: str) -> tuple[int, str]:
    """Validate and resolve a species TSV key to (numeric_id, canonical_symbol)."""
    sym = raw.strip()
    if sym not in meta.species_ids:
        raise ValueError(f"{ctx}: unknown species symbol '{sym}'")
    canon = meta.species_aliases.get(sym, sym)
    sid = meta.species_ids[canon]
    if sid <= 0 or canon in ("SPECIES_NONE", "SPECIES_EGG"):
        raise ValueError(f"{ctx}: invalid target species '{sym}'")
    return sid, meta.species_canonical_by_id[sid]


def load_species_overrides(path: pathlib.Path, meta: RepoMetadata) -> list[SpeciesOverride]:
    """Parse, validate, Unown-propagate, and ID-sort species_overrides.tsv."""
    rows = _read_tsv_rows(path, SPECIES_TSV_HEADER)
    seen_ids: set[int] = set()
    entries: list[SpeciesOverride] = []

    for line_no, cells in rows:
        ctx = f"{path}:{line_no}"
        sid, species_sym = _resolve_species(cells[0], meta, ctx)

        stats = [
            _parse_optional_int(cells[1], 1, 255, "hp", ctx),
            _parse_optional_int(cells[2], 1, 255, "atk", ctx),
            _parse_optional_int(cells[3], 1, 255, "def", ctx),
            _parse_optional_int(cells[4], 1, 255, "spa", ctx),
            _parse_optional_int(cells[5], 1, 255, "spd", ctx),
            _parse_optional_int(cells[6], 1, 255, "spe", ctx),
        ]

        types: list[str | None] = []
        for idx, col_name in ((7, "type1"), (8, "type2")):
            tok = cells[idx].strip()
            if not tok:
                types.append(None)
                continue
            if tok not in meta.type_ids or tok == "TYPE_NONE":
                raise ValueError(f"{ctx}: invalid {col_name} symbol '{tok}'")
            types.append(tok)

        abilities: list[str | None] = []
        for idx, col_name in ((9, "ability0"), (10, "ability1"), (11, "ability2")):
            tok = cells[idx].strip()
            if not tok:
                abilities.append(None)
                continue
            if tok not in meta.ability_ids:
                raise ValueError(f"{ctx}: unknown {col_name} symbol '{tok}'")
            abilities.append(tok)

        # Reject empty override rows that leave every field at vanilla.
        if all(v is None for v in stats) and all(v is None for v in types) and all(v is None for v in abilities):
            raise ValueError(f"{ctx}: empty species override row for {species_sym}")

        targets = meta.unown_forms if species_sym == UNOWN_BASE_SYMBOL else (species_sym,)
        for target_sym in targets:
            target_id = meta.species_ids[target_sym]
            if target_id in seen_ids:
                raise ValueError(f"{ctx}: duplicate species override for {target_sym} (id={target_id})")
            seen_ids.add(target_id)
            entries.append(
                SpeciesOverride(
                    species_id=target_id,
                    species=target_sym,
                    hp=stats[0] or 0,
                    atk=stats[1] or 0,
                    defense=stats[2] or 0,
                    spa=stats[3] or 0,
                    spd=stats[4] or 0,
                    spe=stats[5] or 0,
                    type1=types[0] or "TYPE_NONE",
                    type2=types[1] or "TYPE_NONE",
                    abilities=(
                        abilities[0] if abilities[0] is not None else "CUSTOM_BALANCE_ABILITY_KEEP",
                        abilities[1] if abilities[1] is not None else "CUSTOM_BALANCE_ABILITY_KEEP",
                        abilities[2] if abilities[2] is not None else "CUSTOM_BALANCE_ABILITY_KEEP",
                    ),
                )
            )

    entries.sort(key=lambda e: e.species_id)
    _assert_strictly_ascending([e.species_id for e in entries], "species_overrides")
    return entries


def load_item_overrides(path: pathlib.Path, meta: RepoMetadata) -> list[ItemOverride]:
    """Parse, validate, and ID-sort item_overrides.tsv."""
    rows = _read_tsv_rows(path, ITEM_TSV_HEADER)
    seen_ids: set[int] = set()
    entries: list[ItemOverride] = []

    for line_no, cells in rows:
        ctx = f"{path}:{line_no}"
        item_tok = cells[0].strip()
        if item_tok not in meta.item_ids:
            raise ValueError(f"{ctx}: unknown item symbol '{item_tok}'")
        item_id = meta.item_ids[item_tok]
        if item_id <= 0 or item_tok == "ITEM_NONE":
            raise ValueError(f"{ctx}: invalid target item '{item_tok}'")
        item_sym = meta.item_canonical_by_id[item_id]
        if item_id in seen_ids:
            raise ValueError(f"{ctx}: duplicate item override for {item_sym} (id={item_id})")
        seen_ids.add(item_id)

        flags = 0
        hold_effect = "HOLD_EFFECT_NONE"
        he_tok = cells[1].strip()
        if he_tok:
            if he_tok not in meta.hold_effect_ids:
                raise ValueError(f"{ctx}: unknown holdEffect symbol '{he_tok}'")
            hold_effect = he_tok
            flags |= CUSTOM_BALANCE_ITEM_FLAG_EFFECT

        param_val = _parse_optional_int(cells[2], 0, 255, "holdEffectParam", ctx)
        hold_param = 0
        if param_val is not None:
            hold_param = param_val
            flags |= CUSTOM_BALANCE_ITEM_FLAG_PARAM

        if flags == 0:
            raise ValueError(f"{ctx}: empty item override row for {item_sym}")

        entries.append(
            ItemOverride(
                item_id=item_id,
                item=item_sym,
                hold_effect=hold_effect,
                hold_effect_param=hold_param,
                flags=flags,
            )
        )

    entries.sort(key=lambda e: e.item_id)
    _assert_strictly_ascending([e.item_id for e in entries], "item_overrides")
    return entries


def load_move_overrides(path: pathlib.Path, meta: RepoMetadata) -> list[MoveOverride]:
    """Parse, validate, and ID-sort move_overrides.tsv."""
    rows = _read_tsv_rows(path, MOVE_TSV_HEADER)
    seen_ids: set[int] = set()
    entries: list[MoveOverride] = []

    for line_no, cells in rows:
        ctx = f"{path}:{line_no}"
        move_tok = cells[0].strip()
        if move_tok not in meta.move_ids:
            raise ValueError(f"{ctx}: unknown move symbol '{move_tok}'")
        move_id = meta.move_ids[move_tok]
        if move_id <= 0 or move_id >= meta.moves_count_gen9:
            raise ValueError(f"{ctx}: move '{move_tok}' (id={move_id}) outside [1..{meta.moves_count_gen9 - 1}]")
        move_sym = meta.move_canonical_by_id[move_id]
        if move_id in seen_ids:
            raise ValueError(f"{ctx}: duplicate move override for {move_sym} (id={move_id})")
        seen_ids.add(move_id)

        flags = 0
        power_val = _parse_optional_int(cells[1], 0, 255, "power", ctx)
        if power_val is not None:
            flags |= CUSTOM_BALANCE_MOVE_FLAG_POWER
        acc_val = _parse_optional_int(cells[2], 0, 100, "accuracy", ctx)
        if acc_val is not None:
            flags |= CUSTOM_BALANCE_MOVE_FLAG_ACCURACY
        pp_val = _parse_optional_int(cells[3], 1, 40, "pp", ctx)
        if pp_val is not None:
            flags |= CUSTOM_BALANCE_MOVE_FLAG_PP

        type_tok = cells[4].strip()
        move_type = "TYPE_NONE"
        if type_tok:
            if type_tok not in meta.type_ids or type_tok == "TYPE_NONE":
                raise ValueError(f"{ctx}: invalid move type symbol '{type_tok}'")
            move_type = type_tok
            flags |= CUSTOM_BALANCE_MOVE_FLAG_TYPE

        prio_val = _parse_optional_int(cells[5], -7, 5, "priority", ctx)
        if prio_val is not None:
            flags |= CUSTOM_BALANCE_MOVE_FLAG_PRIORITY

        if flags == 0:
            raise ValueError(f"{ctx}: empty move override row for {move_sym}")

        entries.append(
            MoveOverride(
                move_id=move_id,
                move=move_sym,
                power=power_val if power_val is not None else 0,
                accuracy=acc_val if acc_val is not None else 0,
                pp=pp_val if pp_val is not None else 0,
                move_type=move_type,
                priority=prio_val if prio_val is not None else 0,
                flags=flags,
            )
        )

    entries.sort(key=lambda e: e.move_id)
    _assert_strictly_ascending([e.move_id for e in entries], "move_overrides")
    return entries


def load_bonus_moves(path: pathlib.Path, meta: RepoMetadata) -> list[BonusMoveEntry]:
    """Parse, validate against vanilla learnable pools, Unown-propagate, and ID-sort bonus_moves.tsv."""
    rows = _read_tsv_rows(path, BONUS_TSV_HEADER)
    seen_ids: set[int] = set()
    entries: list[BonusMoveEntry] = []

    for line_no, cells in rows:
        ctx = f"{path}:{line_no}"
        sid, species_sym = _resolve_species(cells[0], meta, ctx)

        if species_sym in FORBIDDEN_BONUS_SPECIES:
            raise ValueError(f"{ctx}: {species_sym} is forbidden in bonus_moves.tsv (test/battle dummy)")

        raw_moves = [cells[i].strip() for i in range(1, 5) if cells[i].strip()]
        if not raw_moves or len(raw_moves) > 4:
            raise ValueError(f"{ctx}: {species_sym} must specify between 1 and 4 bonus moves, got {len(raw_moves)}")

        resolved_moves: list[str] = []
        seen_row_move_ids: set[int] = set()
        targets = meta.unown_forms if species_sym == UNOWN_BASE_SYMBOL else (species_sym,)
        vanilla_union: set[str] = set()
        for t in targets:
            vanilla_union.update(meta.learnable_pools.get(t, ()))

        for mv_tok in raw_moves:
            if mv_tok not in meta.move_ids:
                raise ValueError(f"{ctx}: unknown bonus move symbol '{mv_tok}'")
            mv_id = meta.move_ids[mv_tok]
            if mv_id <= 0 or mv_id >= meta.moves_count_gen9:
                raise ValueError(
                    f"{ctx}: bonus move '{mv_tok}' (id={mv_id}) outside [1..{meta.moves_count_gen9 - 1}]"
                )
            mv_canon = meta.move_canonical_by_id[mv_id]
            if mv_id in seen_row_move_ids:
                raise ValueError(f"{ctx}: duplicate bonus move '{mv_canon}' in row for {species_sym}")
            seen_row_move_ids.add(mv_id)

            # Ensure the move is usable in standard battles.
            if meta.move_pp.get(mv_canon, 0) <= 0:
                raise ValueError(f"{ctx}: bonus move '{mv_canon}' has PP <= 0")
            if meta.move_effect.get(mv_canon) == "EFFECT_PLACEHOLDER":
                raise ValueError(f"{ctx}: bonus move '{mv_canon}' has EFFECT_PLACEHOLDER")

            # Reject moves already learnable in vanilla (any gen, level/TM/egg/form/pre-evo).
            if mv_canon in vanilla_union:
                raise ValueError(f"{ctx}: bonus move '{mv_canon}' is already vanilla-learnable by {species_sym}")
            resolved_moves.append(mv_canon)

        padded = tuple(resolved_moves + ["MOVE_NONE"] * (4 - len(resolved_moves)))
        for target_sym in targets:
            target_id = meta.species_ids[target_sym]
            if target_id in seen_ids:
                raise ValueError(f"{ctx}: duplicate bonus_moves entry for {target_sym} (id={target_id})")
            seen_ids.add(target_id)
            entries.append(
                BonusMoveEntry(
                    species_id=target_id,
                    species=target_sym,
                    moves=(padded[0], padded[1], padded[2], padded[3]),
                    count=len(resolved_moves),
                )
            )

    entries.sort(key=lambda e: e.species_id)
    _assert_strictly_ascending([e.species_id for e in entries], "bonus_moves")
    return entries


def _assert_strictly_ascending(ids: list[int], table_name: str) -> None:
    """Assert that numeric table keys are strictly increasing for C binary search."""
    for idx in range(1, len(ids)):
        if ids[idx] <= ids[idx - 1]:
            raise ValueError(
                f"{table_name} IDs are not strictly ascending at index {idx}: {ids[idx - 1]} >= {ids[idx]}"
            )


def load_balance_data(data_dir: pathlib.Path, meta: RepoMetadata) -> BalanceData:
    """Load and validate all four balance TSV tables from data_dir."""
    return BalanceData(
        species_overrides=load_species_overrides(data_dir / "species_overrides.tsv", meta),
        item_overrides=load_item_overrides(data_dir / "item_overrides.tsv", meta),
        move_overrides=load_move_overrides(data_dir / "move_overrides.tsv", meta),
        bonus_moves=load_bonus_moves(data_dir / "bonus_moves.tsv", meta),
    )


def _format_item_flags(flags: int) -> str:
    """Format item override bitmask flags symbolically."""
    parts: list[str] = []
    if flags & CUSTOM_BALANCE_ITEM_FLAG_EFFECT:
        parts.append("CUSTOM_BALANCE_ITEM_FLAG_EFFECT")
    if flags & CUSTOM_BALANCE_ITEM_FLAG_PARAM:
        parts.append("CUSTOM_BALANCE_ITEM_FLAG_PARAM")
    return " | ".join(parts) if parts else "0"


def _format_move_flags(flags: int) -> str:
    """Format move override bitmask flags symbolically."""
    parts: list[str] = []
    if flags & CUSTOM_BALANCE_MOVE_FLAG_POWER:
        parts.append("CUSTOM_BALANCE_MOVE_FLAG_POWER")
    if flags & CUSTOM_BALANCE_MOVE_FLAG_ACCURACY:
        parts.append("CUSTOM_BALANCE_MOVE_FLAG_ACCURACY")
    if flags & CUSTOM_BALANCE_MOVE_FLAG_PP:
        parts.append("CUSTOM_BALANCE_MOVE_FLAG_PP")
    if flags & CUSTOM_BALANCE_MOVE_FLAG_TYPE:
        parts.append("CUSTOM_BALANCE_MOVE_FLAG_TYPE")
    if flags & CUSTOM_BALANCE_MOVE_FLAG_PRIORITY:
        parts.append("CUSTOM_BALANCE_MOVE_FLAG_PRIORITY")
    return " | ".join(parts) if parts else "0"


def render_header(data: BalanceData) -> str:
    """Render src/data/custom/generated_balance.h with ROM-const sorted arrays."""
    lines = [
        "/* AUTO-GENERATED FILE — DO NOT EDIT DIRECTLY.",
        " * Generated by tools/custom_balance/gen_balance.py from",
        " * tools/custom_balance/{species_overrides,item_overrides,move_overrides,bonus_moves}.tsv.",
        " */",
        "#ifndef GUARD_DATA_CUSTOM_GENERATED_BALANCE_H",
        "#define GUARD_DATA_CUSTOM_GENERATED_BALANCE_H",
        "",
        "#include \"global.h\"",
        "#include \"constants/abilities.h\"",
        "#include \"constants/hold_effects.h\"",
        "#include \"constants/items.h\"",
        "#include \"constants/moves.h\"",
        "#include \"constants/pokemon.h\"",
        "#include \"constants/species.h\"",
        "",
        "#define CUSTOM_BALANCE_ABILITY_KEEP        0xFFFFu",
        "",
        "#define CUSTOM_BALANCE_ITEM_FLAG_EFFECT    (1u << 0)",
        "#define CUSTOM_BALANCE_ITEM_FLAG_PARAM     (1u << 1)",
        "",
        "#define CUSTOM_BALANCE_MOVE_FLAG_POWER     (1u << 0)",
        "#define CUSTOM_BALANCE_MOVE_FLAG_ACCURACY  (1u << 1)",
        "#define CUSTOM_BALANCE_MOVE_FLAG_PP        (1u << 2)",
        "#define CUSTOM_BALANCE_MOVE_FLAG_TYPE      (1u << 3)",
        "#define CUSTOM_BALANCE_MOVE_FLAG_PRIORITY  (1u << 4)",
        "",
        "struct CustomBalanceSpeciesOverride",
        "{",
        "    u16 species;",
        "    u8 baseHP;        /* 0 = keep vanilla */",
        "    u8 baseAttack;    /* 0 = keep vanilla */",
        "    u8 baseDefense;   /* 0 = keep vanilla */",
        "    u8 baseSpAttack;  /* 0 = keep vanilla */",
        "    u8 baseSpDefense; /* 0 = keep vanilla */",
        "    u8 baseSpeed;     /* 0 = keep vanilla */",
        "    u8 type1;         /* TYPE_NONE (0) = keep vanilla */",
        "    u8 type2;         /* TYPE_NONE (0) = keep vanilla */",
        "    u16 abilities[3]; /* CUSTOM_BALANCE_ABILITY_KEEP (0xFFFF) = keep vanilla; ABILITY_NONE (0) clears */",
        "};",
        "",
        "struct CustomBalanceItemOverride",
        "{",
        "    u16 item;",
        "    u8 holdEffect;",
        "    u8 holdEffectParam;",
        "    u8 flags;         /* bit0 = override holdEffect, bit1 = override holdEffectParam */",
        "};",
        "",
        "struct CustomBalanceMoveOverride",
        "{",
        "    u16 move;",
        "    u16 power;",
        "    u8 accuracy;",
        "    u8 pp;",
        "    u8 type;",
        "    s8 priority;",
        "    u8 flags;         /* bits 0..4 = CUSTOM_BALANCE_MOVE_FLAG_* */",
        "};",
        "",
        "struct CustomBalanceBonusMoveEntry",
        "{",
        "    u16 species;",
        "    u16 moves[4];",
        "    u8 count;",
        "};",
        "",
        f"#define CUSTOM_BALANCE_SPECIES_OVERRIDE_COUNT {len(data.species_overrides)}u",
        "static const struct CustomBalanceSpeciesOverride sCustomBalanceSpeciesOverrides[] =",
        "{",
    ]
    for e in data.species_overrides:
        lines.append(
            f"    {{ .species = {e.species}, "
            f".baseHP = {e.hp}, .baseAttack = {e.atk}, .baseDefense = {e.defense}, "
            f".baseSpAttack = {e.spa}, .baseSpDefense = {e.spd}, .baseSpeed = {e.spe}, "
            f".type1 = {e.type1}, .type2 = {e.type2}, "
            f".abilities = {{ {e.abilities[0]}, {e.abilities[1]}, {e.abilities[2]} }} }},"
        )
    lines.extend([
        "};",
        "",
        f"#define CUSTOM_BALANCE_ITEM_OVERRIDE_COUNT {len(data.item_overrides)}u",
        "static const struct CustomBalanceItemOverride sCustomBalanceItemOverrides[] =",
        "{",
    ])
    for e in data.item_overrides:
        lines.append(
            f"    {{ .item = {e.item}, .holdEffect = {e.hold_effect}, "
            f".holdEffectParam = {e.hold_effect_param}, .flags = {_format_item_flags(e.flags)} }},"
        )
    lines.extend([
        "};",
        "",
        f"#define CUSTOM_BALANCE_MOVE_OVERRIDE_COUNT {len(data.move_overrides)}u",
        "static const struct CustomBalanceMoveOverride sCustomBalanceMoveOverrides[] =",
        "{",
    ])
    for e in data.move_overrides:
        lines.append(
            f"    {{ .move = {e.move}, .power = {e.power}, .accuracy = {e.accuracy}, "
            f".pp = {e.pp}, .type = {e.move_type}, .priority = {e.priority}, "
            f".flags = {_format_move_flags(e.flags)} }},"
        )
    lines.extend([
        "};",
        "",
        f"#define CUSTOM_BALANCE_BONUS_MOVE_COUNT {len(data.bonus_moves)}u",
        "static const struct CustomBalanceBonusMoveEntry sCustomBalanceBonusMoves[] =",
        "{",
    ])
    for e in data.bonus_moves:
        moves_str = ", ".join(e.moves)
        lines.append(
            f"    {{ .species = {e.species}, .moves = {{ {moves_str} }}, .count = {e.count} }},"
        )
    lines.extend([
        "};",
        "",
        "#endif /* GUARD_DATA_CUSTOM_GENERATED_BALANCE_H */",
        "",
    ])
    return "\n".join(lines)


def write_host_tsvs(out_dir: pathlib.Path, data: BalanceData) -> None:
    """Write normalized, ID-sorted host sync TSVs for downstream consumers.

    Args:
      out_dir: Destination directory (created if missing).
      data: Validated BalanceData tables.
    """
    out_dir.mkdir(parents=True, exist_ok=True)

    sp_lines = [
        "species_id\tspecies\thp\tatk\tdef\tspa\tspd\tspe\ttype1\ttype2\tability0\tability1\tability2"
    ]
    for e in data.species_overrides:
        sp_lines.append(
            f"{e.species_id}\t{e.species}\t{e.hp}\t{e.atk}\t{e.defense}\t{e.spa}\t{e.spd}\t{e.spe}"
            f"\t{e.type1}\t{e.type2}\t{e.abilities[0]}\t{e.abilities[1]}\t{e.abilities[2]}"
        )
    (out_dir / "balance_species.tsv").write_text("\n".join(sp_lines) + "\n", encoding="utf-8")

    it_lines = ["item_id\titem\tholdEffect\tholdEffectParam\tflags"]
    for e in data.item_overrides:
        it_lines.append(f"{e.item_id}\t{e.item}\t{e.hold_effect}\t{e.hold_effect_param}\t{e.flags}")
    (out_dir / "balance_items.tsv").write_text("\n".join(it_lines) + "\n", encoding="utf-8")

    mv_lines = ["move_id\tmove\tpower\taccuracy\tpp\ttype\tpriority\tflags"]
    for e in data.move_overrides:
        mv_lines.append(
            f"{e.move_id}\t{e.move}\t{e.power}\t{e.accuracy}\t{e.pp}\t{e.move_type}\t{e.priority}\t{e.flags}"
        )
    (out_dir / "balance_moves.tsv").write_text("\n".join(mv_lines) + "\n", encoding="utf-8")

    bm_lines = ["species_id\tspecies\tcount\tmove1\tmove2\tmove3\tmove4"]
    for e in data.bonus_moves:
        bm_lines.append(
            f"{e.species_id}\t{e.species}\t{e.count}\t{e.moves[0]}\t{e.moves[1]}\t{e.moves[2]}\t{e.moves[3]}"
        )
    (out_dir / "bonus_moves.tsv").write_text("\n".join(bm_lines) + "\n", encoding="utf-8")


def find_test_battle_collisions(repo_root: pathlib.Path, bonus_moves: list[BonusMoveEntry]) -> list[str]:
    """Scan test/battle/*.c for any bonus (species, move) assigned via Moves(...).

    Args:
      repo_root: Repository root path.
      bonus_moves: Validated bonus-move entries.
    Returns:
      List of human-readable collision descriptions (empty when clean).
    """
    test_dir = repo_root / "test" / "battle"
    if not test_dir.is_dir():
        return []

    bonus_by_sp: dict[str, set[str]] = {
        e.species: {m for m in e.moves if m != "MOVE_NONE"} for e in bonus_moves
    }
    block_pat = re.compile(r"[A-Z0-9_]+\s*\(\s*(SPECIES_[A-Z0-9_]+)\s*\)\s*\{([^}]*)\}", re.DOTALL)
    collisions: list[str] = []
    for c_path in sorted(test_dir.rglob("*.c")):
        text = c_path.read_text(encoding="utf-8", errors="replace")
        for m in block_pat.finditer(text):
            sp = m.group(1)
            if sp not in bonus_by_sp:
                continue
            mm = re.search(r"Moves\s*\(([^)]+)\)", m.group(2))
            if not mm:
                continue
            for mv in re.findall(r"\b(MOVE_[A-Z0-9_]+)\b", mm.group(1)):
                if mv in bonus_by_sp[sp]:
                    collisions.append(f"{c_path.relative_to(repo_root)}: {sp} uses {mv}")
    return collisions


def _expect_value_error(label: str, fn) -> None:
    """Assert that callable fn raises ValueError; fail with AssertionError otherwise."""
    try:
        fn()
    except ValueError:
        return
    raise AssertionError(f"Expected ValueError for negative fixture: {label}")


def run_self_test(repo_root: pathlib.Path, data_dir: pathlib.Path) -> int:
    """Run synthetic negative validation tests, real-TSV checks, and TSV export smoke test."""
    meta = load_repo_metadata(repo_root)

    with tempfile.TemporaryDirectory() as tmp:
        tmp_dir = pathlib.Path(tmp)

        def write_tmp(name: str, header: tuple[str, ...], body: str) -> pathlib.Path:
            p = tmp_dir / name
            p.write_text("\t".join(header) + "\n" + body + "\n", encoding="utf-8")
            return p

        # Negative cases: species_overrides.tsv
        _expect_value_error(
            "unknown species",
            lambda: load_species_overrides(
                write_tmp("sp_bad.tsv", SPECIES_TSV_HEADER, "SPECIES_NO_SUCH\t80\t\t\t\t\t\t\t\t\t\t\tnote"),
                meta,
            ),
        )
        _expect_value_error(
            "SPECIES_UNOWN_A not in species.h",
            lambda: load_species_overrides(
                write_tmp("sp_unown_a.tsv", SPECIES_TSV_HEADER, "SPECIES_UNOWN_A\t72\t\t\t\t\t\t\t\t\t\t\tnote"),
                meta,
            ),
        )
        _expect_value_error(
            "stat out of range",
            lambda: load_species_overrides(
                write_tmp("sp_stat.tsv", SPECIES_TSV_HEADER, "SPECIES_LEDIAN\t256\t\t\t\t\t\t\t\t\t\t\tnote"),
                meta,
            ),
        )
        _expect_value_error(
            "empty species override row",
            lambda: load_species_overrides(
                write_tmp("sp_empty.tsv", SPECIES_TSV_HEADER, "SPECIES_LEDIAN\t\t\t\t\t\t\t\t\t\t\t\tnote"),
                meta,
            ),
        )
        _expect_value_error(
            "duplicate species after Unown propagation",
            lambda: load_species_overrides(
                write_tmp(
                    "sp_dup_unown.tsv",
                    SPECIES_TSV_HEADER,
                    "SPECIES_UNOWN\t72\t\t\t\t\t\t\t\t\t\t\ta\nSPECIES_UNOWN_B\t72\t\t\t\t\t\t\t\t\t\t\tb",
                ),
                meta,
            ),
        )
        _expect_value_error(
            "unknown ability",
            lambda: load_species_overrides(
                write_tmp("sp_abil.tsv", SPECIES_TSV_HEADER, "SPECIES_LEDIAN\t\t\t\t\t\t\t\t\tABILITY_FAKE\t\t\tnote"),
                meta,
            ),
        )
        _expect_value_error(
            "TYPE_NONE explicit type",
            lambda: load_species_overrides(
                write_tmp("sp_type.tsv", SPECIES_TSV_HEADER, "SPECIES_LEDIAN\t\t\t\t\t\t\tTYPE_NONE\t\t\t\t\tnote"),
                meta,
            ),
        )

        # Negative cases: item_overrides.tsv
        _expect_value_error(
            "unknown item",
            lambda: load_item_overrides(
                write_tmp("it_bad.tsv", ITEM_TSV_HEADER, "ITEM_NO_SUCH\t\t15\tnote"),
                meta,
            ),
        )
        _expect_value_error(
            "item param out of range",
            lambda: load_item_overrides(
                write_tmp("it_param.tsv", ITEM_TSV_HEADER, "ITEM_MUSCLE_BAND\t\t256\tnote"),
                meta,
            ),
        )
        _expect_value_error(
            "unknown holdEffect",
            lambda: load_item_overrides(
                write_tmp("it_he.tsv", ITEM_TSV_HEADER, "ITEM_LUCK_INCENSE\tHOLD_EFFECT_FAKE\t0\tnote"),
                meta,
            ),
        )
        _expect_value_error(
            "empty item override row",
            lambda: load_item_overrides(
                write_tmp("it_empty.tsv", ITEM_TSV_HEADER, "ITEM_MUSCLE_BAND\t\t\tnote"),
                meta,
            ),
        )
        _expect_value_error(
            "duplicate item alias",
            lambda: load_item_overrides(
                write_tmp(
                    "it_dup.tsv",
                    ITEM_TSV_HEADER,
                    "ITEM_SILVER_POWDER\t\t25\ta\nITEM_SILVERPOWDER\t\t25\tb",
                ),
                meta,
            ),
        )

        # Negative cases: move_overrides.tsv
        _expect_value_error(
            "move power out of range",
            lambda: load_move_overrides(
                write_tmp("mv_pow.tsv", MOVE_TSV_HEADER, "MOVE_CUT\t300\t\t\t\t\tnote"),
                meta,
            ),
        )
        _expect_value_error(
            "move accuracy out of range",
            lambda: load_move_overrides(
                write_tmp("mv_acc.tsv", MOVE_TSV_HEADER, "MOVE_CUT\t\t101\t\t\t\tnote"),
                meta,
            ),
        )
        _expect_value_error(
            "move pp out of range",
            lambda: load_move_overrides(
                write_tmp("mv_pp.tsv", MOVE_TSV_HEADER, "MOVE_CUT\t\t\t41\t\t\tnote"),
                meta,
            ),
        )
        _expect_value_error(
            "move priority out of range",
            lambda: load_move_overrides(
                write_tmp("mv_prio.tsv", MOVE_TSV_HEADER, "MOVE_CUT\t\t\t\t\t6\tnote"),
                meta,
            ),
        )
        _expect_value_error(
            "empty move override row",
            lambda: load_move_overrides(
                write_tmp("mv_empty.tsv", MOVE_TSV_HEADER, "MOVE_CUT\t\t\t\t\t\tnote"),
                meta,
            ),
        )

        # Negative cases: bonus_moves.tsv
        _expect_value_error(
            "Wobbuffet forbidden",
            lambda: load_bonus_moves(
                write_tmp("bm_wobb.tsv", BONUS_TSV_HEADER, "SPECIES_WOBBUFFET\tMOVE_FLAMETHROWER\t\t\t\tnote"),
                meta,
            ),
        )
        _expect_value_error(
            "Wynaut forbidden",
            lambda: load_bonus_moves(
                write_tmp("bm_wyn.tsv", BONUS_TSV_HEADER, "SPECIES_WYNAUT\tMOVE_FLAMETHROWER\t\t\t\tnote"),
                meta,
            ),
        )
        _expect_value_error(
            "zero bonus moves",
            lambda: load_bonus_moves(
                write_tmp("bm_zero.tsv", BONUS_TSV_HEADER, "SPECIES_UNOWN\t\t\t\t\tnote"),
                meta,
            ),
        )
        _expect_value_error(
            "duplicate move in row",
            lambda: load_bonus_moves(
                write_tmp("bm_dup_mv.tsv", BONUS_TSV_HEADER, "SPECIES_UNOWN\tMOVE_PSYSHOCK\tMOVE_PSYSHOCK\t\t\tnote"),
                meta,
            ),
        )
        _expect_value_error(
            "vanilla learnable move rejected",
            lambda: load_bonus_moves(
                write_tmp("bm_vanilla.tsv", BONUS_TSV_HEADER, "SPECIES_PIKACHU\tMOVE_THUNDERBOLT\t\t\t\tnote"),
                meta,
            ),
        )
        _expect_value_error(
            "pre-evo learnable move rejected",
            lambda: load_bonus_moves(
                write_tmp("bm_preevo.tsv", BONUS_TSV_HEADER, "SPECIES_RAICHU\tMOVE_SWEET_KISS\t\t\t\tnote"),
                meta,
            ),
        )
        _expect_value_error(
            "MOVE_NONE rejected",
            lambda: load_bonus_moves(
                write_tmp("bm_none.tsv", BONUS_TSV_HEADER, "SPECIES_UNOWN\tMOVE_NONE\t\t\t\tnote"),
                meta,
            ),
        )

        # Validate real TSVs and check sort order, Unown propagation, and test/battle collisions.
        data = load_balance_data(data_dir, meta)
        assert len(data.species_overrides) >= 73, f"Unexpected species override count: {len(data.species_overrides)}"
        assert len(data.item_overrides) == 14, f"Unexpected item override count: {len(data.item_overrides)}"
        assert len(data.move_overrides) == 21, f"Unexpected move override count: {len(data.move_overrides)}"
        # 32+ curated base species with Unown expanded to 28 forms => at least 59 entries.
        assert len(data.bonus_moves) >= 59, f"Unexpected bonus move entry count: {len(data.bonus_moves)}"

        sp_override_syms = {e.species for e in data.species_overrides}
        bm_syms = {e.species for e in data.bonus_moves}
        for u_sym in meta.unown_forms:
            assert u_sym in sp_override_syms, f"Missing Unown species override: {u_sym}"
            assert u_sym in bm_syms, f"Missing Unown bonus moves: {u_sym}"

        collisions = find_test_battle_collisions(repo_root, data.bonus_moves)
        assert not collisions, f"test/battle collisions found:\n" + "\n".join(collisions)

        # Verify --out-tsv-dir export emits all 4 normalized files with matching row counts.
        tsv_out = tmp_dir / "host_tsv"
        write_host_tsvs(tsv_out, data)
        expected_counts = {
            "balance_species.tsv": len(data.species_overrides),
            "balance_items.tsv": len(data.item_overrides),
            "balance_moves.tsv": len(data.move_overrides),
            "bonus_moves.tsv": len(data.bonus_moves),
        }
        for fname, exp_rows in expected_counts.items():
            fpath = tsv_out / fname
            assert fpath.is_file(), f"Missing exported TSV: {fpath}"
            actual_rows = len(fpath.read_text(encoding="utf-8").splitlines()) - 1
            assert actual_rows == exp_rows, f"{fname}: expected {exp_rows} rows, got {actual_rows}"

        header_text = render_header(data)
        assert "GUARD_DATA_CUSTOM_GENERATED_BALANCE_H" in header_text
        assert "sCustomBalanceSpeciesOverrides" in header_text
        assert "sCustomBalanceItemOverrides" in header_text
        assert "sCustomBalanceMoveOverrides" in header_text
        assert "sCustomBalanceBonusMoves" in header_text

    print(
        "gen_balance --self-test PASSED: "
        f"species={len(data.species_overrides)}, "
        f"items={len(data.item_overrides)}, "
        f"moves={len(data.move_overrides)}, "
        f"bonus={len(data.bonus_moves)}, "
        "negative_fixtures=24, test_battle_collisions=0"
    )
    return 0


def main() -> int:
    """CLI entry point for validation, header generation, TSV export, and self-tests."""
    parser = argparse.ArgumentParser(description="Generate ROM-const balance override and bonus move tables.")
    parser.add_argument("--repo-root", type=pathlib.Path, default=pathlib.Path("."))
    parser.add_argument("--data-dir", type=pathlib.Path, default=None)
    parser.add_argument("--output", type=pathlib.Path, default=pathlib.Path("src/data/custom/generated_balance.h"))
    parser.add_argument("--out-tsv-dir", type=pathlib.Path, default=None)
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()

    repo_root = args.repo_root.resolve()
    data_dir = args.data_dir.resolve() if args.data_dir else (repo_root / "tools" / "custom_balance")

    if args.self_test:
        return run_self_test(repo_root, data_dir)

    meta = load_repo_metadata(repo_root)
    data = load_balance_data(data_dir, meta)
    header_text = render_header(data)
    gsr.write_atomic_if_changed(args.output, header_text)
    if args.out_tsv_dir is not None:
        write_host_tsvs(args.out_tsv_dir, data)
    return 0


if __name__ == "__main__":
    sys.exit(main())

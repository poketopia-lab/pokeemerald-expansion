#!/usr/bin/env python3
"""Validate balance/bonus-move TSV sources and generate ROM const C lookup tables.

Inputs (under --data-dir, default tools/custom_balance):
  - species_overrides.tsv  (base stat, typing, and ability overrides)
  - item_overrides.tsv     (holdEffect and holdEffectParam overrides)
  - move_overrides.tsv     (Balance Mode power, accuracy, pp, type, and priority overrides)
  - champions_moves.tsv    (Champions Mode power, accuracy, pp exception, type, priority overrides)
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

# Fixed Champions 4-tier PP values plus 1-PP special moves (Struggle/Sketch/Revival Blessing).
ALLOWED_MOVE_OVERRIDE_PPS: frozenset[int] = frozenset({1, 8, 12, 16, 20})

# Ordered moves whose AdditionalEffect entries are overridden by Champions Mode in src/custom_balance.c.
# 1-based indices (1..6) map directly to gCustomBalanceChampionsEffects[0..5].
CHAMPIONS_ADD_EFFECT_BY_ID_MOVES: tuple[str, ...] = (
    "MOVE_ROCK_SLIDE",
    "MOVE_IRON_HEAD",
    "MOVE_MOONBLAST",
    "MOVE_DIRE_CLAW",
    "MOVE_TOXIC_THREAD",
    "MOVE_MAKE_IT_RAIN",
)

MAX_PRE_EVO_HOPS = 4
UNOWN_BASE_SYMBOL = "SPECIES_UNOWN"
EXPECTED_UNOWN_FORM_COUNT = 28

# Species whose vanilla baseHP == 1 is a core mechanical invariant (Wonder Guard).
# Balance Mode must never alter their HP away from 1; offense/speed edits remain legal.
HP_LOCKED_SPECIES: frozenset[str] = frozenset({"SPECIES_SHEDINJA"})

# Cosmetic and battle-only form groups that mirror a base row in species_overrides.tsv
# (and optionally bonus_moves.tsv for cosmetic forms).
FORM_GROUP_SPECS: tuple[tuple[str, str, int, bool, str, str | tuple[str, ...]], ...] = (
    # (base_symbol, C table name in form_species_tables.h, expected_count, propagate_bonus_moves, include_prefix, exclude_suffix)
    (UNOWN_BASE_SYMBOL, "sUnownFormSpeciesIdTable", EXPECTED_UNOWN_FORM_COUNT, True, "", ""),
    ("SPECIES_MOTHIM_PLANT", "sMothimFormSpeciesIdTable", 3, True, "", ""),
    ("SPECIES_VIVILLON_ICY_SNOW", "sVivillonFormSpeciesIdTable", 20, True, "", ""),
    ("SPECIES_MORPEKO_FULL_BELLY", "sMorpekoFormSpeciesIdTable", 2, False, "", ""),
    ("SPECIES_CRAMORANT", "sCramorantFormSpeciesIdTable", 3, False, "", ""),
    ("SPECIES_ORICORIO_BAILE", "sOricorioFormSpeciesIdTable", 4, True, "", ""),
    ("SPECIES_SQUAWKABILLY_GREEN", "sSquawkabillyFormSpeciesIdTable", 4, True, "", ""),
    ("SPECIES_SAWSBUCK_SPRING", "sSawsbuckFormSpeciesIdTable", 4, True, "", ""),
    ("SPECIES_FURFROU_NATURAL", "sFurfrouFormSpeciesIdTable", 10, True, "", ""),
    ("SPECIES_ALCREMIE_STRAWBERRY_VANILLA_CREAM", "sAlcremieFormSpeciesIdTable", 63, True, "SPECIES_ALCREMIE_", "_GMAX"),
    ("SPECIES_MINIOR_METEOR_RED", "sMiniorFormSpeciesIdTable", 7, True, "SPECIES_MINIOR_METEOR_", ""),
    ("SPECIES_MINIOR_CORE_RED", "sMiniorFormSpeciesIdTable", 7, True, "SPECIES_MINIOR_CORE_", ""),
    ("SPECIES_GASTRODON_WEST", "sGastrodonFormSpeciesIdTable", 2, True, "", ""),
    ("SPECIES_DUDUNSPARCE_TWO_SEGMENT", "sDudunsparceFormSpeciesIdTable", 2, True, "", ""),
    ("SPECIES_FLORGES_RED", "sFlorgesFormSpeciesIdTable", 5, True, "", ""),
    ("SPECIES_SILVALLY_NORMAL", "sSilvallyFormSpeciesIdTable", 18, True, "", ""),
    ("SPECIES_POLTEAGEIST_PHONY", "sPolteageistFormSpeciesIdTable", 2, True, "", ""),
    ("SPECIES_SINISTCHA_UNREMARKABLE", "sSinistchaFormSpeciesIdTable", 2, True, "", ""),
    ("SPECIES_TATSUGIRI_CURLY", "sTatsugiriFormSpeciesIdTable", 3, True, "", "_MEGA"),
    ("SPECIES_MAUSHOLD_THREE", "sMausholdFormSpeciesIdTable", 2, True, "", ""),
    ("SPECIES_ZARUDE", "sZarudeFormSpeciesIdTable", 2, True, "", ""),
    ("SPECIES_KELDEO_ORDINARY", "sKeldeoFormSpeciesIdTable", 2, True, "", ""),
    ("SPECIES_GENESECT", "sGenesectFormSpeciesIdTable", 5, True, "", ""),
    ("SPECIES_MAGEARNA", "sMagearnaFormSpeciesIdTable", 2, True, "", "_MEGA"),
    ("SPECIES_PIKACHU", "sPikachuFormSpeciesIdTable", 7, True, "", (
        "_GMAX", "_STARTER",
        "_ORIGINAL", "_HOENN", "_SINNOH", "_UNOVA", "_KALOS", "_ALOLA", "_PARTNER", "_WORLD",
    )),
    ("SPECIES_PIKACHU_ORIGINAL", "sPikachuFormSpeciesIdTable", 8, True, "", (
        "SPECIES_PIKACHU", "_COSPLAY", "_ROCK_STAR", "_BELLE", "_POP_STAR", "_PHD", "_LIBRE",
        "_GMAX", "_STARTER",
    )),
    ("SPECIES_PICHU", "sPichuFormSpeciesIdTable", 2, True, "", ""),
    ("SPECIES_BURMY_PLANT", "sBurmyFormSpeciesIdTable", 3, True, "", ""),
    ("SPECIES_SHELLOS_WEST", "sShellosFormSpeciesIdTable", 2, True, "", ""),
    ("SPECIES_DEERLING_SPRING", "sDeerlingFormSpeciesIdTable", 4, True, "", ""),
    ("SPECIES_SCATTERBUG_ICY_SNOW", "sScatterbugFormSpeciesIdTable", 20, True, "", ""),
    ("SPECIES_SPEWPA_ICY_SNOW", "sSpewpaFormSpeciesIdTable", 20, True, "", ""),
    ("SPECIES_FLABEBE_RED", "sFlabebeFormSpeciesIdTable", 5, True, "", ""),
    ("SPECIES_FLOETTE_RED", "sFloetteFormSpeciesIdTable", 5, True, "", ("_ETERNAL", "_MEGA")),
    ("SPECIES_SINISTEA_PHONY", "sSinisteaFormSpeciesIdTable", 2, True, "", ""),
    ("SPECIES_POLTCHAGEIST_COUNTERFEIT", "sPoltchageistFormSpeciesIdTable", 2, True, "", ""),
)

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
    num_species: int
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
    species_form_groups: dict[str, tuple[str, ...]]
    bonus_form_groups: dict[str, tuple[str, ...]]
    learnable_pools: dict[str, frozenset[str]]
    pre_evos_by_sp: dict[str, frozenset[str]]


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
class InheritedBonusMoveEntry:
    """Non-vanilla pre-evolution bonus moves inherited by one evolved species."""

    species_id: int
    species: str
    moves: tuple[str, ...]


@dataclass(frozen=True)
class BalanceData:
    """All validated, Unown-propagated, strictly ID-sorted balance tables."""

    species_overrides: list[SpeciesOverride]
    item_overrides: list[ItemOverride]
    move_overrides: list[MoveOverride]
    champions_move_overrides: list[MoveOverride]
    bonus_moves: list[BonusMoveEntry]
    inherited_bonus_moves: list[InheritedBonusMoveEntry]


def _parse_optional_int(raw: str, low: int, high: int, field: str, ctx: str) -> int | None:
    """Parse an optional decimal integer cell and enforce inclusive [low, high] bounds.

    Args:
      raw: Raw TSV cell text (whitespace around digits is permitted).
      low: Minimum permitted integer value (inclusive).
      high: Maximum permitted integer value (inclusive).
      field: Column name used in ValueError messages.
      ctx: File and line number context string.
    Returns:
      Parsed integer value, or None when raw is empty after stripping.
    Preconditions:
      low <= high.
    Postconditions:
      Non-None return values satisfy low <= val <= high.
    Edge cases:
      Rejects floats, hex literals, signs with spaces, and empty-looking non-whitespace junk.
      Raises ValueError on non-integer tokens or out-of-range values.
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
      path: Path to the UTF-8 TSV file.
      expected_header: Exact expected column header tuple.
    Returns:
      List of (1-based line_number, cell_list) pairs for data rows.
    Preconditions:
      expected_header is non-empty.
    Postconditions:
      Every returned cell list has len(cells) == len(expected_header).
    Edge cases:
      Leading comments and blank lines before the header are skipped.
      Raises FileNotFoundError if path is absent, or ValueError on missing/mismatched
      header or ragged row widths.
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
    Preconditions:
      enum_map entries share the given prefix.
    Postconditions:
      Every numeric ID present in enum_map appears exactly once as a key in the result.
    Edge cases:
      If header_path is missing or all symbols for an ID are aliases, falls back to the
      first symbol encountered for that ID so no valid enum value is dropped.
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


def _parse_form_group(
    table_text: str,
    table_name: str,
    expected_count: int,
    base_symbol: str,
    species_ids: dict[str, int],
    include_prefix: str = "",
    exclude_suffix: str | tuple[str, ...] = "",
) -> tuple[str, ...]:
    """Extract ordered SPECIES_* symbols from a single form_species_tables.h array.

    Args:
      table_text: Full contents of src/data/pokemon/form_species_tables.h.
      table_name: C symbol name of the form array (e.g. sUnownFormSpeciesIdTable).
      expected_count: Expected number of unique species entries in the table.
      base_symbol: Required first symbol of the group.
      species_ids: Validated SPECIES_* -> numeric ID lookup.
      include_prefix: Optional symbol prefix filter (e.g. SPECIES_MINIOR_CORE_).
      exclude_suffix: Optional symbol suffix exclusion (e.g. _GMAX).
    Returns:
      Ordered tuple of unique SPECIES_* symbols starting with base_symbol.
    Preconditions:
      species_ids contains enum values parsed from include/constants/species.h.
    Postconditions:
      len(result) == expected_count and result[0] == base_symbol.
    Edge cases:
      Raises ValueError if table_name is missing, contains unknown symbols, or
      diverges from expected_count / base_symbol.
    """
    m = re.search(rf"{re.escape(table_name)}\s*\[\]\s*=\s*\{{(.*?)\}};", table_text, re.DOTALL)
    if not m:
        raise ValueError(f"{table_name} not found in form_species_tables.h")

    forms: list[str] = []
    for sym in re.findall(r"\b(SPECIES_[A-Z0-9_]+)\b", m.group(1)):
        if sym not in species_ids:
            raise ValueError(f"Unknown form symbol in {table_name}: {sym}")
        if include_prefix and not sym.startswith(include_prefix):
            continue
        if exclude_suffix and sym.endswith(exclude_suffix):
            continue
        if sym not in forms:
            forms.append(sym)

    if len(forms) != expected_count or forms[0] != base_symbol:
        raise ValueError(
            f"Expected {expected_count} forms in {table_name} starting with {base_symbol}, got {len(forms)} ({forms[:3]})"
        )
    return tuple(forms)


def _parse_form_groups(
    repo_root: pathlib.Path, species_ids: dict[str, int]
) -> tuple[tuple[str, ...], dict[str, tuple[str, ...]], dict[str, tuple[str, ...]]]:
    """Extract all configured cosmetic and battle form groups from form_species_tables.h.

    Args:
      repo_root: Repository root path.
      species_ids: Validated SPECIES_* -> numeric ID lookup.
    Returns:
      Tuple of (unown_forms, species_form_groups, bonus_form_groups).
    Preconditions:
      src/data/pokemon/form_species_tables.h exists in repo_root.
    Postconditions:
      unown_forms matches FORM_GROUP_SPECS entry for SPECIES_UNOWN.
    Edge cases:
      Raises ValueError if form_species_tables.h is missing or any group fails validation.
    """
    table_path = repo_root / "src" / "data" / "pokemon" / "form_species_tables.h"
    if not table_path.is_file():
        raise ValueError(f"form_species_tables.h not found: {table_path}")

    table_text = table_path.read_text(encoding="utf-8")
    species_groups: dict[str, tuple[str, ...]] = {}
    bonus_groups: dict[str, tuple[str, ...]] = {}
    for base_sym, table_name, expected_count, prop_bonus, inc_pre, exc_suf in FORM_GROUP_SPECS:
        forms = _parse_form_group(
            table_text,
            table_name,
            expected_count,
            base_sym,
            species_ids,
            include_prefix=inc_pre,
            exclude_suffix=exc_suf,
        )
        species_groups[base_sym] = forms
        if prop_bonus:
            bonus_groups[base_sym] = forms

    return species_groups[UNOWN_BASE_SYMBOL], species_groups, bonus_groups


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
    Preconditions:
      cpp points to an executable C preprocessor and repo_root contains moves_info.h.
    Postconditions:
      Both returned dicts cover every designated MOVE_* entry extracted from moves_info.h.
    Edge cases:
      Unparseable or missing .pp expressions default to 0 (causing bonus-move validation
      to reject the move conservatively); missing .effect defaults to 'EFFECT_HIT'.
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
    Preconditions:
      If present, generated_learnables.h follows the CUSTOM_LEARNABLE_PACK / span layout.
    Postconditions:
      Each species key maps to the exact MOVE_* slice [offset : offset + count] of the pool.
    Edge cases:
      Returns an empty dict when generated_learnables.h has not been built yet so standalone
      invocation still validates against the remaining vanilla learnset headers.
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
    Preconditions:
      Level-up arrays follow `static const struct LevelUpMove s*LevelUpLearnset[] = { ... };`.
    Postconditions:
      Repeated array names across gen_1.h..gen_9.h are merged by set union.
    Edge cases:
      Returns an empty dict if level_up_learnsets/ does not exist; decodes files with
      errors='replace' to tolerate non-UTF-8 comments.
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
    Preconditions:
      suffix contains the exact C identifier suffix without regex escaping.
    Postconditions:
      MOVE_UNAVAILABLE sentinels are excluded from every returned move set.
    Edge cases:
      Returns an empty dict when path does not exist (e.g. unbuilt teachable_learnsets.h).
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
    Preconditions:
      Entries in sCustomFormSpecialMoves[] use `{ SPECIES_*, MOVE_* }` initializer pairs.
    Postconditions:
      Each species key maps to the set of all special moves declared for that form.
    Edge cases:
      Returns an empty dict if src/custom_move_editor.c or sCustomFormSpecialMoves is absent.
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
    Preconditions:
      formSpeciesIdTable arrays list the primary base form first.
    Postconditions:
      Every mapped base form symbol has species_aliases applied once.
    Edge cases:
      Returns an empty dict if form_species_tables.h is absent; skips tables containing no
      SPECIES_* entries.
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


def _parse_evolution_targets(evo_expr: str) -> list[str]:
    """Extract strictly targetSpecies tokens (field index 2) from a preprocessed .evolutions array.

    Ignores SPECIES_* tokens inside evolution conditions (e.g. IF_SPECIES_IN_PARTY
    SPECIES_REMORAID on Mantyke or IF_TRADE_PARTNER_SPECIES on Karrablast/Shelmet).

    Args:
      evo_expr: Preprocessed C initializer expression following `.evolutions =`.
    Returns:
      Ordered list of raw SPECIES_* target symbols found in tuple field index 2.
    Preconditions:
      evo_expr uses the preprocessed `(const struct Evolution[]) { {method, param, target, ...}, ... }` form.
    Postconditions:
      Sentinel `{ 0xFFFF }` entries and condition parameter species are excluded.
    Edge cases:
      Returns [] when no outer brace block or valid evolution tuples exist.
    """
    brace_idx = evo_expr.find("{")
    if brace_idx < 0:
        return []
    parsed = gsr.extract_c_brace_body(evo_expr, brace_idx)
    if parsed is None:
        return []
    outer, _ = parsed
    targets: list[str] = []
    i = 0
    while i < len(outer):
        if outer[i] == "{":
            inner_parsed = gsr.extract_c_brace_body(outer, i)
            if inner_parsed is None:
                break
            inner, end_idx = inner_parsed
            i = end_idx
            parts: list[str] = []
            depth = 0
            p0 = 0
            for j, ch in enumerate(inner):
                if ch in "({":
                    depth += 1
                elif ch in ")}":
                    depth -= 1
                elif ch == "," and depth == 0:
                    parts.append(inner[p0:j].strip())
                    p0 = j + 1
            parts.append(inner[p0:].strip())
            if len(parts) >= 3:
                m_sp = re.fullmatch(r"(SPECIES_[A-Z0-9_]+)", parts[2])
                if m_sp:
                    targets.append(m_sp.group(1))
        else:
            i += 1
    return targets


def _parse_form_change_table_names(repo_root: pathlib.Path) -> frozenset[str]:
    """Collect defined formChangeTable C symbol names from form_change_tables.h."""
    fc_path = repo_root / "src" / "data" / "pokemon" / "form_change_tables.h"
    if not fc_path.is_file():
        return frozenset()
    text = _strip_c_comments(fc_path.read_text(encoding="utf-8", errors="ignore"))
    return frozenset(re.findall(r"\b(s[A-Za-z0-9_]+FormChangeTable)\s*\[\s*\]\s*=", text))


def _collect_learnable_pools(
    cpp: str,
    repo_root: pathlib.Path,
    species_ids: dict[str, int],
    species_aliases: dict[str, str],
) -> tuple[dict[str, frozenset[str]], dict[str, frozenset[str]]]:
    """Build complete vanilla learnable move pools and strict pre-evolution ancestry per SPECIES_*.

    Combines generated_learnables.h (when present), all level_up_learnsets/*.h,
    teachable_learnsets.h (when present), egg_moves.h, and sCustomFormSpecialMoves,
    including base form (formSpeciesIdTable[0]) and full pre-evolution ancestry.

    Args:
      cpp: C preprocessor binary path.
      repo_root: Repository root path.
      species_ids: SPECIES_* -> numeric ID lookup.
      species_aliases: Alias -> canonical species symbol lookup.
    Returns:
      Tuple (learnable_pools, pre_evos_by_sp), where pre_evos_by_sp maps each canonical
      evolved SPECIES_* (plus non-Mega/non-GMax battle/item formChangeTable peers) to its
      direct canonical pre-evolution species.
    Preconditions:
      cpp can preprocess src/data/pokemon/species_info.h against repo_root headers.
    Postconditions:
      Pre-evolution chains are traversed up to MAX_PRE_EVO_HOPS with cycle protection.
      Evolution condition species (IF_SPECIES_IN_PARTY / IF_TRADE_PARTNER_SPECIES) never
      pollute pre_evos_by_sp.
    Edge cases:
      Forms sharing a formSpeciesIdTable inherit the base form's learnsets and pre-evolutions.
      Self-edges and alias targets in .evolutions are ignored or canonicalized safely.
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
    form_change_tables = _parse_form_change_table_names(repo_root)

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
    fc_peers_by_tbl: dict[str, set[str]] = {}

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

        # Track non-Mega, non-Gigantamax battle/item form-change peers (Silvally, Aegislash,
        # Cherrim, Darmanitan/Galar Zen, Palafin, etc.) without crossing regional lines.
        is_mega_or_gmax = bool(
            re.search(r"\.(?:isMegaEvolution|isGigantamax)\s*=\s*(?:1|TRUE)\b", block)
        )
        m_fc = re.search(r"\.formChangeTable\s*=\s*([A-Za-z0-9_]+)", block)
        if not is_mega_or_gmax and m_fc and m_fc.group(1) in form_change_tables:
            fc_peers_by_tbl.setdefault(m_fc.group(1), set()).add(sp)

        m_evo = re.search(r"\.evolutions\s*=\s*(.*?)(?=,\s*\.[a-zA-Z]|\Z)", block, re.DOTALL)
        if m_evo:
            for target_raw in _parse_evolution_targets(m_evo.group(1)):
                target = species_aliases.get(target_raw, target_raw)
                if target in species_ids and target != sp:
                    pre_evos_by_sp.setdefault(target, set()).add(sp)

    # Propagate direct pre-evolutions across non-Mega/non-GMax formChangeTable peers
    # whenever all evolved peers in the table agree on their pre-evolution set.
    for peers in fc_peers_by_tbl.values():
        evolved_peers = [p for p in peers if p in pre_evos_by_sp]
        if not evolved_peers:
            continue
        unique_pre_sets = {frozenset(pre_evos_by_sp[p]) for p in evolved_peers}
        if len(unique_pre_sets) != 1:
            continue
        shared_pres = next(iter(unique_pre_sets))
        for p in peers:
            if p not in pre_evos_by_sp:
                pre_evos_by_sp[p] = set(shared_pres)

    def direct_pool(sp: str) -> set[str]:
        """Collect vanilla learnable moves directly attached to sp and its base form.

        Args:
          sp: Canonical SPECIES_* symbol to inspect.
        Returns:
          Set of MOVE_* symbols from generated, level-up, teachable, egg, and special sources.
        Preconditions:
          Outer learnset dicts are populated for repo_root.
        Postconditions:
          Does not mutate any outer mapping; returns a fresh set.
        Edge cases:
          If sp has no base form entry or its base equals sp, avoids scanning sp twice.
        """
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
    frozen_pre_evos = {sp: frozenset(pres) for sp, pres in pre_evos_by_sp.items() if pres}
    return all_pools, frozen_pre_evos


def load_repo_metadata(repo_root: pathlib.Path) -> RepoMetadata:
    """Load and preprocess all repository constants, move info, and learnable pools.

    Args:
      repo_root: Path to the emerald-poketopia repository root.
    Returns:
      Populated RepoMetadata instance.
    Preconditions:
      repo_root contains include/constants/* and src/data/* headers; arm-none-eabi-gcc or gcc
      is available on PATH or at devkitARM's default path.
    Postconditions:
      species_canonical_by_id, item_canonical_by_id, and move_canonical_by_id cover every
      parsed enum ID; unown_forms has length 28 starting at SPECIES_UNOWN.
    Edge cases:
      Raises RuntimeError if no C preprocessor is found or preprocessing fails; raises
      ValueError if MOVES_COUNT_GEN9 or sUnownFormSpeciesIdTable validation fails.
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
    num_counts = gsr.parse_enum_values(const_pp, "NUM_")
    if "NUM_SPECIES" not in num_counts:
        raise ValueError("NUM_SPECIES not found in include/constants/species.h")
    num_species = num_counts["NUM_SPECIES"]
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
    unown_forms, species_form_groups, bonus_form_groups = _parse_form_groups(repo_root, species_ids)
    learnable_pools, pre_evos_by_sp = _collect_learnable_pools(cpp, repo_root, species_ids, species_aliases)

    return RepoMetadata(
        species_ids=species_ids,
        num_species=num_species,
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
        species_form_groups=species_form_groups,
        bonus_form_groups=bonus_form_groups,
        learnable_pools=learnable_pools,
        pre_evos_by_sp=pre_evos_by_sp,
    )


def _resolve_species(raw: str, meta: RepoMetadata, ctx: str) -> tuple[int, str]:
    """Validate and resolve a species TSV key to (numeric_id, canonical_symbol).

    Args:
      raw: Raw TSV species cell text.
      meta: Preprocessed repository metadata.
      ctx: File and line number context string for error reporting.
    Returns:
      Tuple (species_id, canonical_species_symbol).
    Preconditions:
      meta.species_ids and meta.species_canonical_by_id are populated from species.h.
    Postconditions:
      Returned species_id > 0 and symbol is neither SPECIES_NONE nor SPECIES_EGG.
    Edge cases:
      Aliases (e.g. SPECIES_CASTFORM) resolve to their canonical symbol; unknown names such
      as SPECIES_UNOWN_A, SPECIES_NONE, or SPECIES_EGG raise ValueError.
    """
    sym = raw.strip()
    if sym not in meta.species_ids:
        raise ValueError(f"{ctx}: unknown species symbol '{sym}'")
    canon = meta.species_aliases.get(sym, sym)
    sid = meta.species_ids[canon]
    if sid <= 0 or canon in ("SPECIES_NONE", "SPECIES_EGG"):
        raise ValueError(f"{ctx}: invalid target species '{sym}'")
    return sid, meta.species_canonical_by_id[sid]


def load_species_overrides(path: pathlib.Path, meta: RepoMetadata) -> list[SpeciesOverride]:
    """Parse, validate, Unown-propagate, and ID-sort species_overrides.tsv.

    Args:
      path: Path to species_overrides.tsv.
      meta: Preprocessed repository metadata.
    Returns:
      Strictly ascending species_id-sorted list of SpeciesOverride rows.
    Preconditions:
      path follows SPECIES_TSV_HEADER; meta.unown_forms lists all 28 Unown forms.
    Postconditions:
      Kept stats are 0, kept types are TYPE_NONE, kept abilities are CUSTOM_BALANCE_ABILITY_KEEP,
      and returned species_id values are strictly increasing with zero duplicates.
    Edge cases:
      SPECIES_UNOWN expands to all 28 cosmetic Unown forms (colliding individual Unown rows
      raise ValueError). ABILITY_NONE is accepted to clear a slot; TYPE_NONE, empty override
      rows, unknown symbols, and stats outside [1..255] raise ValueError.
    """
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

        # Preserve core mechanical HP=1 invariant for Shedinja (only offense/speed edits allowed).
        if species_sym in HP_LOCKED_SPECIES and stats[0] is not None and stats[0] != 1:
            raise ValueError(
                f"{ctx}: {species_sym} must keep baseHP == 1 (got hp={stats[0]})"
            )

        # Reject empty override rows that leave every field at vanilla.
        if all(v is None for v in stats) and all(v is None for v in types) and all(v is None for v in abilities):
            raise ValueError(f"{ctx}: empty species override row for {species_sym}")

        targets = meta.species_form_groups.get(species_sym, (species_sym,))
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
    """Parse, validate, and ID-sort item_overrides.tsv.

    Args:
      path: Path to item_overrides.tsv.
      meta: Preprocessed repository metadata.
    Returns:
      Strictly ascending item_id-sorted list of ItemOverride rows.
    Preconditions:
      path follows ITEM_TSV_HEADER; meta.item_ids and meta.hold_effect_ids are populated.
    Postconditions:
      Every row has flags != 0, canonical ITEM_* symbol, and strictly increasing item_id.
    Edge cases:
      Alias item names canonicalize to the same ID so duplicate aliases raise ValueError.
      ITEM_NONE, unknown symbols, params outside [0..255], and empty rows raise ValueError.
    """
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


def load_move_overrides(
    path: pathlib.Path,
    meta: RepoMetadata,
    table_name: str = "move_overrides",
) -> list[MoveOverride]:
    """Parse, validate, and ID-sort a move override TSV (Balance Mode or Champions Mode).

    Args:
      path: Path to move_overrides.tsv or champions_moves.tsv.
      meta: Preprocessed repository metadata.
      table_name: Label used in sort-order validation diagnostics.
    Returns:
      Strictly ascending move_id-sorted list of MoveOverride rows.
    Preconditions:
      path follows MOVE_TSV_HEADER; meta.moves_count_gen9 defines the standard move upper bound.
    Postconditions:
      Every row has flags != 0, canonical MOVE_* symbol, strictly increasing move_id,
      and any non-empty PP belongs to ALLOWED_MOVE_OVERRIDE_PPS ({1, 8, 12, 16, 20}).
    Edge cases:
      Rejects MOVE_NONE, IDs >= MOVES_COUNT_GEN9, duplicate aliases, explicit TYPE_NONE,
      empty override rows, non-4-tier PP values, and out-of-range power/accuracy/priority values.
    """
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
            if pp_val not in ALLOWED_MOVE_OVERRIDE_PPS:
                allowed = ", ".join(str(v) for v in sorted(ALLOWED_MOVE_OVERRIDE_PPS))
                raise ValueError(f"{ctx}: pp={pp_val} must be one of {{{allowed}}} for {move_sym}")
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
    _assert_strictly_ascending([e.move_id for e in entries], table_name)
    return entries


def load_bonus_moves(path: pathlib.Path, meta: RepoMetadata) -> list[BonusMoveEntry]:
    """Parse, validate against vanilla learnable pools, Unown-propagate, and ID-sort bonus_moves.tsv.

    Args:
      path: Path to bonus_moves.tsv.
      meta: Preprocessed repository metadata including learnable_pools and move PP/effect maps.
    Returns:
      Strictly ascending species_id-sorted list of BonusMoveEntry rows.
    Preconditions:
      path follows BONUS_TSV_HEADER; meta.learnable_pools covers base forms and pre-evolutions.
    Postconditions:
      Each entry has 1 <= count <= 4, unused slots padded with MOVE_NONE, no duplicate move IDs
      in a row, and strictly increasing species_id values across the list.
    Edge cases:
      SPECIES_UNOWN expands to all 28 Unown forms and validates against the union of their pools.
      SPECIES_WOBBUFFET/SPECIES_WYNAUT, empty/duplicate moves, IDs >= MOVES_COUNT_GEN9, PP <= 0,
      EFFECT_PLACEHOLDER, and any vanilla-learnable move raise ValueError.
    """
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
        targets = meta.bonus_form_groups.get(species_sym, (species_sym,))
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
    """Assert that numeric table keys are strictly increasing for C binary search.

    Args:
      ids: Sequence of numeric primary-key IDs in emitted order.
      table_name: Human-readable table name used in ValueError messages.
    Returns:
      None.
    Preconditions:
      ids contains integers representing C array lookup keys.
    Postconditions:
      For all 1 <= i < len(ids), ids[i] > ids[i - 1].
    Edge cases:
      Empty and single-element lists pass trivially; equal or decreasing adjacent IDs raise
      ValueError.
    """
    for idx in range(1, len(ids)):
        if ids[idx] <= ids[idx - 1]:
            raise ValueError(
                f"{table_name} IDs are not strictly ascending at index {idx}: {ids[idx - 1]} >= {ids[idx]}"
            )


def compute_inherited_bonus_moves(
    bonus_moves: list[BonusMoveEntry], meta: RepoMetadata
) -> list[InheritedBonusMoveEntry]:
    """Derive non-vanilla bonus moves inherited by evolved species from pre-evolutions.

    Walks meta.pre_evos_by_sp up to MAX_PRE_EVO_HOPS (supporting multi-stage chains,
    branching/regional evolutions, multi-pre-evo species such as Gholdengo, and
    non-Mega/non-GMax battle/item form-change peers). Excludes moves already in the
    evolved species' own bonus row or vanilla learnable pool.

    Args:
      bonus_moves: Validated own bonus-move entries.
      meta: Preprocessed repository metadata containing pre_evos_by_sp and learnable_pools.
    Returns:
      Strictly ascending species_id-sorted list of InheritedBonusMoveEntry rows.
    Preconditions:
      bonus_moves entries use canonical species and move symbols present in meta.
    Postconditions:
      Every emitted entry has >= 1 move, strictly ascending move IDs, zero overlap with
      own bonus moves or meta.learnable_pools[species], and strictly increasing species_id.
    Edge cases:
      Species in FORBIDDEN_BONUS_SPECIES (Wobbuffet/Wynaut) are skipped defensively.
    """
    own_by_sp: dict[str, set[str]] = {
        e.species: {m for m in e.moves[: e.count] if m != "MOVE_NONE"} for e in bonus_moves
    }
    entries: list[InheritedBonusMoveEntry] = []

    for sp in sorted(meta.pre_evos_by_sp.keys(), key=lambda s: meta.species_ids[s]):
        if sp in FORBIDDEN_BONUS_SPECIES:
            continue

        # Breadth-first ancestor traversal up to MAX_PRE_EVO_HOPS with cycle guard.
        ancestors: list[str] = []
        visited: set[str] = {sp}
        frontier = sorted(meta.pre_evos_by_sp.get(sp, ()), key=lambda s: meta.species_ids[s])
        for _ in range(MAX_PRE_EVO_HOPS):
            next_frontier: list[str] = []
            for anc in frontier:
                if anc in visited:
                    continue
                visited.add(anc)
                ancestors.append(anc)
                for pre in sorted(meta.pre_evos_by_sp.get(anc, ()), key=lambda s: meta.species_ids[s]):
                    if pre not in visited:
                        next_frontier.append(pre)
            frontier = next_frontier
            if not frontier:
                break

        own_moves = own_by_sp.get(sp, set())
        vanilla_moves = meta.learnable_pools.get(sp, frozenset())
        inherited_set: set[str] = set()
        for anc in ancestors:
            for mv in own_by_sp.get(anc, ()):
                if mv not in own_moves and mv not in vanilla_moves:
                    inherited_set.add(mv)

        if inherited_set:
            ordered_moves = tuple(sorted(inherited_set, key=lambda m: meta.move_ids[m]))
            entries.append(
                InheritedBonusMoveEntry(
                    species_id=meta.species_ids[sp],
                    species=sp,
                    moves=ordered_moves,
                )
            )

    _assert_strictly_ascending([e.species_id for e in entries], "inherited_bonus_moves")
    return entries


def load_balance_data(data_dir: pathlib.Path, meta: RepoMetadata) -> BalanceData:
    """Load and validate all five balance/Champions TSV tables from data_dir.

    Args:
      data_dir: Directory containing species_overrides.tsv, item_overrides.tsv,
        move_overrides.tsv, champions_moves.tsv, and bonus_moves.tsv.
      meta: Preprocessed repository metadata.
    Returns:
      Populated BalanceData bundle with all tables validated, propagated, and sorted.
    Preconditions:
      All five TSV files exist in data_dir.
    Postconditions:
      Every list in the returned BalanceData is strictly ascending by numeric ID.
    Edge cases:
      Propagates FileNotFoundError or ValueError immediately from any individual loader.
    """
    bonus_moves = load_bonus_moves(data_dir / "bonus_moves.tsv", meta)
    return BalanceData(
        species_overrides=load_species_overrides(data_dir / "species_overrides.tsv", meta),
        item_overrides=load_item_overrides(data_dir / "item_overrides.tsv", meta),
        move_overrides=load_move_overrides(data_dir / "move_overrides.tsv", meta, "move_overrides"),
        champions_move_overrides=load_move_overrides(
            data_dir / "champions_moves.tsv", meta, "champions_move_overrides"
        ),
        bonus_moves=bonus_moves,
        inherited_bonus_moves=compute_inherited_bonus_moves(bonus_moves, meta),
    )


def _format_item_flags(flags: int) -> str:
    """Format item override bitmask flags symbolically for C initializers.

    Args:
      flags: Bitmask combining CUSTOM_BALANCE_ITEM_FLAG_EFFECT and _PARAM.
    Returns:
      Pipe-joined C macro expression, or '0' when no bits are set.
    Preconditions:
      flags contains only CUSTOM_BALANCE_ITEM_FLAG_* bits.
    Postconditions:
      Returned string is a valid C constant expression using header flag macros.
    Edge cases:
      flags == 0 returns '0' rather than an empty string.
    """
    parts: list[str] = []
    if flags & CUSTOM_BALANCE_ITEM_FLAG_EFFECT:
        parts.append("CUSTOM_BALANCE_ITEM_FLAG_EFFECT")
    if flags & CUSTOM_BALANCE_ITEM_FLAG_PARAM:
        parts.append("CUSTOM_BALANCE_ITEM_FLAG_PARAM")
    return " | ".join(parts) if parts else "0"


def _format_move_flags(flags: int) -> str:
    """Format move override bitmask flags symbolically for C initializers.

    Args:
      flags: Bitmask combining CUSTOM_BALANCE_MOVE_FLAG_* bits.
    Returns:
      Pipe-joined C macro expression, or '0' when no bits are set.
    Preconditions:
      flags contains only CUSTOM_BALANCE_MOVE_FLAG_* bits.
    Postconditions:
      Returned string is a valid C constant expression using header flag macros.
    Edge cases:
      flags == 0 returns '0' rather than an empty string.
    """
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


def _build_bonus_species_bitset(bonus_moves: list[BonusMoveEntry], num_species: int) -> list[int]:
    """Build a little-endian species presence bitset matching ((NUM_SPECIES + 7) // 8) bytes.

    Args:
      bonus_moves: Validated bonus-move entries keyed by canonical species_id.
      num_species: Value of NUM_SPECIES from include/constants/species.h.
    Returns:
      List of byte values (0..255) where bit (species_id & 7) of byte (species_id >> 3)
      is set iff species_id has a bonus-move entry.
    Preconditions:
      num_species > 0 and every entry satisfies 0 < e.species_id < num_species.
    Postconditions:
      len(result) == (num_species + 7) // 8 and bit count equals len(bonus_moves)
      assuming unique species_ids.
    Edge cases:
      Raises ValueError if num_species <= 0 or any bonus entry species_id is out of range.
    """
    if num_species <= 0:
        raise ValueError(f"num_species must be positive, got {num_species}")
    bitset_bytes = (num_species + 7) // 8
    bitset = [0] * bitset_bytes
    for e in bonus_moves:
        if e.species_id <= 0 or e.species_id >= num_species:
            raise ValueError(
                f"bonus move species_id {e.species_id} ({e.species}) out of range [1..{num_species - 1}]"
            )
        bitset[e.species_id >> 3] |= 1 << (e.species_id & 7)
    return bitset


def _build_move_override_bitsets(
    data: BalanceData, meta: RepoMetadata
) -> dict[str, list[int]]:
    """Build ROM-const O(1) move-override bitsets indexed by move_id < MOVES_COUNT_GEN9.

    Args:
      data: Validated BalanceData tables.
      meta: Preprocessed repository metadata (moves_count_gen9 and move_ids).
    Returns:
      Dict mapping C symbol names to byte lists of length (MOVES_COUNT_GEN9 + 7) // 8.
    Preconditions:
      meta.moves_count_gen9 > 0 and every overridden move ID is < meta.moves_count_gen9.
    Postconditions:
      Each bitset marks the exact union of Champions and Balance moves overriding that field.
    Edge cases:
      Raises ValueError if any move ID is out of range or any CHAMPIONS_ADD_EFFECT_MOVES symbol
      is missing from meta.move_ids.
    """
    n_moves = meta.moves_count_gen9
    if n_moves <= 0:
        raise ValueError(f"moves_count_gen9 must be positive, got {n_moves}")
    n_bytes = (n_moves + 7) // 8
    bitsets: dict[str, list[int]] = {
        "gCustomBalanceMovePowerBits": [0] * n_bytes,
        "gCustomBalanceMoveAccuracyBits": [0] * n_bytes,
        "gCustomBalanceMovePpOverrideBits": [0] * n_bytes,
        "gCustomBalanceMoveTypeBits": [0] * n_bytes,
        "gCustomBalanceMovePriorityBits": [0] * n_bytes,
    }
    flag_to_name = (
        (CUSTOM_BALANCE_MOVE_FLAG_POWER, "gCustomBalanceMovePowerBits"),
        (CUSTOM_BALANCE_MOVE_FLAG_ACCURACY, "gCustomBalanceMoveAccuracyBits"),
        (CUSTOM_BALANCE_MOVE_FLAG_PP, "gCustomBalanceMovePpOverrideBits"),
        (CUSTOM_BALANCE_MOVE_FLAG_TYPE, "gCustomBalanceMoveTypeBits"),
        (CUSTOM_BALANCE_MOVE_FLAG_PRIORITY, "gCustomBalanceMovePriorityBits"),
    )
    for table in (data.champions_move_overrides, data.move_overrides):
        for e in table:
            if e.move_id <= 0 or e.move_id >= n_moves:
                raise ValueError(
                    f"move override id {e.move_id} ({e.move}) out of range [1..{n_moves - 1}]"
                )
            for flag_bit, sym_name in flag_to_name:
                if e.flags & flag_bit:
                    bitsets[sym_name][e.move_id >> 3] |= 1 << (e.move_id & 7)
    return bitsets


def _build_bonus_move_bitset(
    bonus_moves: list[BonusMoveEntry], meta: RepoMetadata
) -> list[int]:
    """Build ROM-const O(1) move bitset marking moves present in any bonus_moves.tsv row.

    Args:
      bonus_moves: Validated bonus move entries.
      meta: Preprocessed repository metadata (moves_count_gen9 and move_ids).
    Returns:
      Byte list of length (MOVES_COUNT_GEN9 + 7) // 8.
    Preconditions:
      meta.moves_count_gen9 > 0 and every bonus move ID is in [1..moves_count_gen9 - 1].
    Postconditions:
      Bit mv_id is set iff mv_id appears in at least one entry of bonus_moves.
    Edge cases:
      Raises ValueError if moves_count_gen9 <= 0 or any move ID is out of range.
    """
    n_moves = meta.moves_count_gen9
    if n_moves <= 0:
        raise ValueError(f"moves_count_gen9 must be positive, got {n_moves}")
    n_bytes = (n_moves + 7) // 8
    bitset = [0] * n_bytes
    for e in bonus_moves:
        for mv_sym in e.moves[: e.count]:
            if mv_sym == "MOVE_NONE":
                continue
            mid = meta.move_ids[mv_sym]
            if mid <= 0 or mid >= n_moves:
                raise ValueError(
                    f"bonus move id {mid} ({mv_sym}) out of range [1..{n_moves - 1}]"
                )
            bitset[mid >> 3] |= 1 << (mid & 7)
    return bitset


def _build_species_index_table(
    entries: list[SpeciesOverride] | list[BonusMoveEntry], num_species: int
) -> list[int]:
    """Build ROM-const O(1) species_id -> table-index lookup array (0xFFFF = absent).

    Args:
      entries: Sorted list of entries exposing a `species_id` attribute.
      num_species: Total NUM_SPECIES bound.
    Returns:
      List of length num_species with 0xFFFF for absent species or 0-based index into entries.
    Preconditions:
      num_species > 0 and len(entries) < 0xFFFF.
    Postconditions:
      For every entry at index idx, result[entry.species_id] == idx.
    Edge cases:
      Raises ValueError if num_species <= 0, entry count overflows u16 sentinel, or species_id out of range.
    """
    if num_species <= 0:
        raise ValueError(f"num_species must be positive, got {num_species}")
    if len(entries) >= 0xFFFF:
        raise ValueError(f"entry count {len(entries)} exceeds u16 index sentinel 0xFFFF")
    table = [0xFFFF] * num_species
    for idx, e in enumerate(entries):
        if e.species_id <= 0 or e.species_id >= num_species:
            raise ValueError(
                f"species_id {e.species_id} ({e.species}) out of range [1..{num_species - 1}]"
            )
        table[e.species_id] = idx
    return table


def _build_champions_add_effect_idx(meta: RepoMetadata) -> list[int]:
    """Build ROM-const O(1) 1-based lookup table mapping move_id -> gCustomBalanceChampionsEffects[idx - 1]."""
    n_moves = meta.moves_count_gen9
    if n_moves <= 0:
        raise ValueError(f"moves_count_gen9 must be positive, got {n_moves}")
    table = [0] * n_moves
    for idx, mv_sym in enumerate(CHAMPIONS_ADD_EFFECT_BY_ID_MOVES, start=1):
        if mv_sym not in meta.move_ids:
            raise ValueError(f"unknown Champions additional-effect move symbol '{mv_sym}'")
        mid = meta.move_ids[mv_sym]
        if mid <= 0 or mid >= n_moves:
            raise ValueError(f"Champions additional-effect move id {mid} ({mv_sym}) out of range")
        table[mid] = idx
    return table


def _build_effective_bonus_species_bitset(
    bonus_moves: list[BonusMoveEntry],
    inherited_bonus_moves: list[InheritedBonusMoveEntry],
    num_species: int,
) -> list[int]:
    """Build ROM-const O(1) species bitset marking own OR pre-evolution inherited bonus moves.

    Args:
      bonus_moves: Validated own bonus-move entries.
      inherited_bonus_moves: Validated inherited pre-evolution bonus-move entries.
      num_species: Value of NUM_SPECIES from include/constants/species.h.
    Returns:
      List of byte values (0..255) of length (num_species + 7) // 8.
    Preconditions:
      num_species > 0 and every entry satisfies 0 < species_id < num_species.
    Postconditions:
      Bit sp is set iff sp appears in bonus_moves or inherited_bonus_moves.
    Edge cases:
      Raises ValueError if num_species <= 0 or any species_id is out of range.
    """
    bitset = _build_bonus_species_bitset(bonus_moves, num_species)
    for e in inherited_bonus_moves:
        if e.species_id <= 0 or e.species_id >= num_species:
            raise ValueError(
                f"inherited bonus species_id {e.species_id} ({e.species}) out of range [1..{num_species - 1}]"
            )
        bitset[e.species_id >> 3] |= 1 << (e.species_id & 7)
    return bitset


def _build_inherited_bonus_tables(
    inherited_bonus_moves: list[InheritedBonusMoveEntry], num_species: int
) -> tuple[list[str], list[tuple[int, int]], list[int], int]:
    """Pack inherited pre-evolution bonus moves into flat pool, span table, and O(1) species index.

    Args:
      inherited_bonus_moves: Strictly ascending species_id-sorted inherited entries.
      num_species: Total NUM_SPECIES bound.
    Returns:
      Tuple (move_pool, spans, species_index, max_per_species).
    Preconditions:
      num_species > 0; len(inherited_bonus_moves) < 0xFFFF; total pool fits u16 offset.
    Postconditions:
      For each entry at index idx, species_index[entry.species_id] == idx and
      move_pool[offset : offset + count] == list(entry.moves).
    Edge cases:
      Empty inherited_bonus_moves returns ([], [], [0xFFFF] * num_species, 0).
    """
    species_index = _build_species_index_table(inherited_bonus_moves, num_species)
    move_pool: list[str] = []
    spans: list[tuple[int, int]] = []
    max_per_species = 0
    for e in inherited_bonus_moves:
        offset = len(move_pool)
        count = len(e.moves)
        if count <= 0 or count > 0xFF:
            raise ValueError(f"inherited bonus count {count} out of range for {e.species}")
        if offset + count > 0xFFFF:
            raise ValueError(f"inherited bonus move pool overflow ({offset + count} > 65535)")
        move_pool.extend(e.moves)
        spans.append((offset, count))
        if count > max_per_species:
            max_per_species = count
    return move_pool, spans, species_index, max_per_species


def render_header(data: BalanceData, meta: RepoMetadata) -> str:
    """Render src/data/custom/generated_balance.h with ROM-const sorted arrays and O(1) bitsets.

    Args:
      data: Validated, Unown-propagated, strictly ID-sorted BalanceData tables.
      meta: Preprocessed repository metadata (num_species, moves_count_gen9, move_ids).
    Returns:
      Complete C header source text ending in a single newline.
    Preconditions:
      Every list in data uses canonical enum symbols and is strictly ascending by numeric ID.
      meta.num_species > 0 and meta.moves_count_gen9 > 0.
    Postconditions:
      Output defines GUARD_DATA_CUSTOM_GENERATED_BALANCE_H, all flag/sentinel macros,
      the five structs, count macros, `static const` ROM tables (including pre-evolution
      inherited bonus spans/pool), exported ROM-const species bitsets (`gCustomBalanceBonusSpeciesBits`
      and `gCustomBalanceEffectiveBonusSpeciesBits`), and six O(1) move-override bitsets (0 B EWRAM).
    Edge cases:
      Empty table lists still emit valid C count macros (0u) and non-empty sentinel initializers.
      Raises ValueError if species/move counts are invalid or IDs fall outside bitset bounds.
    """
    bitset = _build_bonus_species_bitset(data.bonus_moves, meta.num_species)
    effective_bitset = _build_effective_bonus_species_bitset(
        data.bonus_moves, data.inherited_bonus_moves, meta.num_species
    )
    bonus_move_bitset = _build_bonus_move_bitset(data.bonus_moves, meta)
    species_index = _build_species_index_table(data.species_overrides, meta.num_species)
    bonus_index = _build_species_index_table(data.bonus_moves, meta.num_species)
    inh_pool, inh_spans, inh_index, inh_max_per_species = _build_inherited_bonus_tables(
        data.inherited_bonus_moves, meta.num_species
    )
    # Invariant: every inherited bonus move comes from an ancestor row in bonus_moves, so its
    # bit must already be set in gCustomBalanceBonusMoveBits for the inline fast guard to work.
    for mv_sym in inh_pool:
        mid = meta.move_ids[mv_sym]
        if (bonus_move_bitset[mid >> 3] & (1 << (mid & 7))) == 0:
            raise ValueError(f"inherited bonus move {mv_sym} (id={mid}) missing from bonus move bitset")
    move_bitsets = _build_move_override_bitsets(data, meta)
    move_bitsets["gCustomBalanceBonusMoveBits"] = bonus_move_bitset
    move_bitset_len = (meta.moves_count_gen9 + 7) // 8
    champions_add_effect_idx = _build_champions_add_effect_idx(meta)
    lines = [
        "/* AUTO-GENERATED FILE — DO NOT EDIT DIRECTLY.",
        " * Generated by tools/custom_balance/gen_balance.py from",
        " * tools/custom_balance/{species_overrides,item_overrides,move_overrides,champions_moves,bonus_moves}.tsv.",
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
        "struct CustomBalanceInheritedBonusSpan",
        "{",
        "    u16 offset;",
        "    u8 count;",
        "};",
        "",
        f"#define CUSTOM_BALANCE_SPECIES_OVERRIDE_COUNT {len(data.species_overrides)}u",
        "static const struct CustomBalanceSpeciesOverride sCustomBalanceSpeciesOverrides[] =",
        "{",
    ]
    for e in data.species_overrides:
        row_str = (
            f"    {{ .species = {e.species}, "
            f".baseHP = {e.hp}, .baseAttack = {e.atk}, .baseDefense = {e.defense}, "
            f".baseSpAttack = {e.spa}, .baseSpDefense = {e.spd}, .baseSpeed = {e.spe}, "
            f".type1 = {e.type1}, .type2 = {e.type2}, "
            f".abilities = {{ {e.abilities[0]}, {e.abilities[1]}, {e.abilities[2]} }} }},"
        )
        if any(ab.startswith("ABILITY_CUSTOM_") for ab in e.abilities):
            fb = tuple(
                "CUSTOM_BALANCE_ABILITY_KEEP" if ab.startswith("ABILITY_CUSTOM_") else ab
                for ab in e.abilities
            )
            fb_str = (
                f"    {{ .species = {e.species}, "
                f".baseHP = {e.hp}, .baseAttack = {e.atk}, .baseDefense = {e.defense}, "
                f".baseSpAttack = {e.spa}, .baseSpDefense = {e.spd}, .baseSpeed = {e.spe}, "
                f".type1 = {e.type1}, .type2 = {e.type2}, "
                f".abilities = {{ {fb[0]}, {fb[1]}, {fb[2]} }} }},"
            )
            lines.extend(["#if CUSTOM_ABILITIES", row_str, "#else", fb_str, "#endif"])
        else:
            lines.append(row_str)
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
        f"#define CUSTOM_BALANCE_CHAMPIONS_MOVE_OVERRIDE_COUNT {len(data.champions_move_overrides)}u",
        "static const struct CustomBalanceMoveOverride sCustomBalanceChampionsMoveOverrides[] =",
        "{",
    ])
    for e in data.champions_move_overrides:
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
        f"#define CUSTOM_BALANCE_INHERITED_BONUS_SPECIES_COUNT {len(inh_spans)}u",
        f"#define CUSTOM_BALANCE_INHERITED_BONUS_MOVE_POOL_COUNT {len(inh_pool)}u",
        f"#define CUSTOM_BALANCE_INHERITED_BONUS_MAX_PER_SPECIES {inh_max_per_species}u",
        "static const u16 sCustomBalanceInheritedBonusMoves[] =",
        "{",
    ])
    if inh_pool:
        for offset in range(0, len(inh_pool), 8):
            chunk = ", ".join(inh_pool[offset : offset + 8])
            lines.append(f"    {chunk},")
    else:
        lines.append("    MOVE_NONE,")
    lines.extend([
        "};",
        "",
        "static const struct CustomBalanceInheritedBonusSpan sCustomBalanceInheritedBonusSpans[] =",
        "{",
    ])
    if inh_spans:
        for offset, count in inh_spans:
            lines.append(f"    {{ .offset = {offset}u, .count = {count}u }},")
    else:
        lines.append("    { .offset = 0u, .count = 0u },")
    lines.extend([
        "};",
        "",
        f"STATIC_ASSERT(NUM_SPECIES == {len(species_index)}u,",
        "              CustomBalanceSpeciesIndexSizeMismatch);",
        "static const u16 sCustomBalanceSpeciesIndex[NUM_SPECIES] =",
        "{",
    ])
    for offset in range(0, len(species_index), 16):
        chunk = ", ".join(f"{v}u" if v != 0xFFFF else "0xFFFFu" for v in species_index[offset : offset + 16])
        lines.append(f"    {chunk},")
    lines.extend([
        "};",
        "",
        f"STATIC_ASSERT(NUM_SPECIES == {len(bonus_index)}u,",
        "              CustomBalanceBonusIndexSizeMismatch);",
        "static const u16 sCustomBalanceBonusIndex[NUM_SPECIES] =",
        "{",
    ])
    for offset in range(0, len(bonus_index), 16):
        chunk = ", ".join(f"{v}u" if v != 0xFFFF else "0xFFFFu" for v in bonus_index[offset : offset + 16])
        lines.append(f"    {chunk},")
    lines.extend([
        "};",
        "",
        f"STATIC_ASSERT(NUM_SPECIES == {len(inh_index)}u,",
        "              CustomBalanceInheritedBonusIndexSizeMismatch);",
        "static const u16 sCustomBalanceInheritedBonusIndex[NUM_SPECIES] =",
        "{",
    ])
    for offset in range(0, len(inh_index), 16):
        chunk = ", ".join(f"{v}u" if v != 0xFFFF else "0xFFFFu" for v in inh_index[offset : offset + 16])
        lines.append(f"    {chunk},")
    lines.extend([
        "};",
        "",
        "#ifndef CUSTOM_BALANCE_BONUS_SPECIES_BITSET_BYTES",
        "#define CUSTOM_BALANCE_BONUS_SPECIES_BITSET_BYTES ((NUM_SPECIES + 7u) / 8u)",
        "#endif",
        f"STATIC_ASSERT(CUSTOM_BALANCE_BONUS_SPECIES_BITSET_BYTES == {len(bitset)}u,",
        "              CustomBalanceBonusSpeciesBitsetSizeMismatch);",
        "const u8 gCustomBalanceBonusSpeciesBits[CUSTOM_BALANCE_BONUS_SPECIES_BITSET_BYTES] =",
        "{",
    ])
    for offset in range(0, len(bitset), 16):
        chunk = ", ".join(f"0x{b:02X}u" for b in bitset[offset : offset + 16])
        lines.append(f"    {chunk},")
    lines.extend([
        "};",
        "",
        f"STATIC_ASSERT(CUSTOM_BALANCE_BONUS_SPECIES_BITSET_BYTES == {len(effective_bitset)}u,",
        "              CustomBalanceEffectiveBonusSpeciesBitsetSizeMismatch);",
        "const u8 gCustomBalanceEffectiveBonusSpeciesBits[CUSTOM_BALANCE_BONUS_SPECIES_BITSET_BYTES] =",
        "{",
    ])
    for offset in range(0, len(effective_bitset), 16):
        chunk = ", ".join(f"0x{b:02X}u" for b in effective_bitset[offset : offset + 16])
        lines.append(f"    {chunk},")
    lines.extend([
        "};",
        "",
        "#ifndef CUSTOM_BALANCE_MOVE_BITSET_BYTES",
        "#define CUSTOM_BALANCE_MOVE_BITSET_BYTES ((MOVES_COUNT_GEN9 + 7u) / 8u)",
        "#endif",
        f"STATIC_ASSERT(CUSTOM_BALANCE_MOVE_BITSET_BYTES == {move_bitset_len}u,",
        "              CustomBalanceMoveBitsetSizeMismatch);",
    ])
    for sym_name, bits in move_bitsets.items():
        lines.extend([
            f"const u8 {sym_name}[CUSTOM_BALANCE_MOVE_BITSET_BYTES] =",
            "{",
        ])
        for offset in range(0, len(bits), 16):
            chunk = ", ".join(f"0x{b:02X}u" for b in bits[offset : offset + 16])
            lines.append(f"    {chunk},")
        lines.extend([
            "};",
            "",
        ])
    lines.extend([
        f"STATIC_ASSERT(MOVES_COUNT_GEN9 == {len(champions_add_effect_idx)}u,",
        "              CustomBalanceChampionsEffectIdxSizeMismatch);",
        "const u8 gCustomBalanceChampionsEffectIdx[MOVES_COUNT_GEN9] =",
        "{",
    ])
    for offset in range(0, len(champions_add_effect_idx), 16):
        chunk = ", ".join(f"{b}u" for b in champions_add_effect_idx[offset : offset + 16])
        lines.append(f"    {chunk},")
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
    Returns:
      None.
    Preconditions:
      data lists are validated and strictly ascending by numeric ID.
    Postconditions:
      Writes UTF-8 LF-terminated balance_species.tsv, balance_items.tsv, balance_moves.tsv,
      and bonus_moves.tsv inside out_dir with row counts matching data.
    Edge cases:
      Overwrites existing files in out_dir deterministically and creates missing parent dirs.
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

    ch_lines = ["move_id\tmove\tpower\taccuracy\tpp\ttype\tpriority\tflags"]
    for e in data.champions_move_overrides:
        ch_lines.append(
            f"{e.move_id}\t{e.move}\t{e.power}\t{e.accuracy}\t{e.pp}\t{e.move_type}\t{e.priority}\t{e.flags}"
        )
    (out_dir / "champions_moves.tsv").write_text("\n".join(ch_lines) + "\n", encoding="utf-8")

    bm_lines = ["species_id\tspecies\tcount\tmove1\tmove2\tmove3\tmove4"]
    for e in data.bonus_moves:
        bm_lines.append(
            f"{e.species_id}\t{e.species}\t{e.count}\t{e.moves[0]}\t{e.moves[1]}\t{e.moves[2]}\t{e.moves[3]}"
        )
    (out_dir / "bonus_moves.tsv").write_text("\n".join(bm_lines) + "\n", encoding="utf-8")


def _strip_c_comments(source: str) -> str:
    """Strip C line and block comments while preserving string literals and newlines.

    Args:
      source: Raw C source file text.
    Returns:
      C source text with `//...` and `/*...*/` comments replaced by spaces/newlines.
    Preconditions:
      source is valid or near-valid C text.
    Postconditions:
      Braces and `Moves(...)` tokens inside comments are removed; string literals and line
      structure remain intact for brace-balanced scanning.
    Edge cases:
      Handles escaped quotes inside string literals and unterminated block comments cleanly.
    """
    out: list[str] = []
    idx = 0
    length = len(source)
    in_str = False
    in_char = False
    escaped = False

    while idx < length:
        ch = source[idx]
        nxt = source[idx + 1] if idx + 1 < length else ""
        if in_str:
            out.append(ch)
            if escaped:
                escaped = False
            elif ch == "\\":
                escaped = True
            elif ch == '"':
                in_str = False
            idx += 1
        elif in_char:
            out.append(ch)
            if escaped:
                escaped = False
            elif ch == "\\":
                escaped = True
            elif ch == "'":
                in_char = False
            idx += 1
        elif ch == "/" and nxt == "/":
            idx += 2
            while idx < length and source[idx] != "\n":
                idx += 1
        elif ch == "/" and nxt == "*":
            idx += 2
            while idx < length and not (source[idx] == "*" and idx + 1 < length and source[idx + 1] == "/"):
                if source[idx] == "\n":
                    out.append("\n")
                idx += 1
            idx += 2
        else:
            out.append(ch)
            if ch == '"':
                in_str = True
            elif ch == "'":
                in_char = True
            idx += 1

    return "".join(out)


def _extract_c_paren_body(text: str, open_paren_idx: int) -> tuple[str, int] | None:
    """Extract the balanced body inside `(...)` starting at open_paren_idx.

    Args:
      text: Comment-stripped C source text.
      open_paren_idx: Index of the opening '(' character in text.
    Returns:
      Tuple (inner_text, index_after_closing_paren), or None if unbalanced.
    Preconditions:
      text[open_paren_idx] == '('.
    Postconditions:
      Returned inner_text excludes the outer parentheses; string and char literals
      are skipped cleanly so embedded parens do not alter nesting depth.
    Edge cases:
      Returns None if the opening paren is invalid or reaches EOF without matching ')'.
    """
    if open_paren_idx < 0 or open_paren_idx >= len(text) or text[open_paren_idx] != "(":
        return None
    depth = 0
    idx = open_paren_idx
    length = len(text)
    in_str = False
    in_char = False
    escaped = False

    while idx < length:
        ch = text[idx]
        if in_str:
            if escaped:
                escaped = False
            elif ch == "\\":
                escaped = True
            elif ch == '"':
                in_str = False
        elif in_char:
            if escaped:
                escaped = False
            elif ch == "\\":
                escaped = True
            elif ch == "'":
                in_char = False
        elif ch == '"':
            in_str = True
        elif ch == "'":
            in_char = True
        elif ch == "(":
            depth += 1
        elif ch == ")":
            depth -= 1
            if depth == 0:
                return text[open_paren_idx + 1 : idx], idx + 1
        idx += 1
    return None


def _canonicalize_species_token(tok: str, meta: RepoMetadata) -> str | None:
    """Resolve a SPECIES_* token (including aliases) to its canonical symbol.

    Args:
      tok: Raw SPECIES_* identifier token.
      meta: Preprocessed repository metadata.
    Returns:
      Canonical SPECIES_* symbol name, or None if tok is unknown in meta.
    Preconditions:
      meta.species_aliases, meta.species_ids, and meta.species_canonical_by_id are populated.
    Postconditions:
      Returned symbols match the canonical keys used in BonusMoveEntry.species.
    Edge cases:
      Handles aliases such as SPECIES_CASTFORM -> SPECIES_CASTFORM_NORMAL cleanly.
    """
    resolved = meta.species_aliases.get(tok, tok)
    sp_id = meta.species_ids.get(resolved)
    if sp_id is None:
        return None
    return meta.species_canonical_by_id.get(sp_id, resolved)


def _canonicalize_move_token(tok: str, meta: RepoMetadata) -> str | None:
    """Resolve a MOVE_* token (including aliases) to its canonical symbol.

    Args:
      tok: Raw MOVE_* identifier token.
      meta: Preprocessed repository metadata.
    Returns:
      Canonical MOVE_* symbol name, or None if tok is unknown in meta.
    Preconditions:
      meta.move_ids and meta.move_canonical_by_id are populated.
    Postconditions:
      Returned symbols match the canonical names used in BonusMoveEntry.moves.
    Edge cases:
      Handles aliases such as MOVE_ANCIENTPOWER -> MOVE_ANCIENT_POWER cleanly.
    """
    mv_id = meta.move_ids.get(tok)
    if mv_id is None:
        return None
    return meta.move_canonical_by_id.get(mv_id, tok)


def find_test_battle_collisions(
    repo_root: pathlib.Path,
    bonus_moves: list[BonusMoveEntry],
    meta: RepoMetadata,
    inherited_bonus_moves: list[InheritedBonusMoveEntry] | tuple[InheritedBonusMoveEntry, ...] = (),
) -> list[str]:
    """Scan test/battle/**/*.c for own or inherited bonus (species, move) collisions.

    Performs two complementary passes over comment-stripped source files:
      1. Brace-balanced `MACRO(SPECIES_...) { ... }` blocks for explicit `Moves(...)` calls.
      2. Brace-balanced `*_TEST(...) { ... }` bodies mapping `PLAYER`/`PLAYER_LEFT`/
         `PLAYER_RIGHT`/`OPPONENT`/`OPPONENT_LEFT`/`OPPONENT_RIGHT` species declarations
         to `player`/`playerLeft`/`playerRight`/`opponent`/`opponentLeft`/`opponentRight`
         actors inside every `TURN { ... }` block's `MOVE(actor, MOVE_...)` calls.

    Args:
      repo_root: Repository root path.
      bonus_moves: Validated own bonus-move entries.
      meta: Preprocessed repository metadata for species/move alias canonicalization.
      inherited_bonus_moves: Optional pre-evolution inherited bonus-move entries.
    Returns:
      List of human-readable collision descriptions (empty when clean).
    Preconditions:
      bonus_moves and inherited_bonus_moves use canonical species/move symbols present in meta.
    Postconditions:
      Every non-comment `Moves(...)` and `TURN { MOVE(actor, MOVE_...) }` collision across
      test/battle/**/*.c is reported using canonical species and move names.
    Edge cases:
      Returns [] when test/battle/ does not exist. Ignores commented-out calls, variable
      species/move arguments, unknown tokens, and unbalanced trailing blocks safely.
    """
    test_dir = repo_root / "test" / "battle"
    if not test_dir.is_dir():
        return []

    bonus_by_sp: dict[str, set[str]] = {}
    for e in bonus_moves:
        bonus_by_sp.setdefault(e.species, set()).update(m for m in e.moves if m != "MOVE_NONE")
    for ie in inherited_bonus_moves:
        bonus_by_sp.setdefault(ie.species, set()).update(ie.moves)
    block_start_pat = re.compile(r"\b[A-Z0-9_]+\s*\(\s*(SPECIES_[A-Z0-9_]+)\s*\)\s*\{")
    moves_pat = re.compile(r"\bMoves\s*\(([^)]+)\)")
    test_start_pat = re.compile(r"\b(?:[A-Z0-9_]+_TEST|TEST)\s*\(")
    mon_decl_pat = re.compile(
        r"\b(PLAYER_LEFT|PLAYER_RIGHT|OPPONENT_LEFT|OPPONENT_RIGHT|PLAYER|OPPONENT)"
        r"\s*\(\s*([A-Za-z_][A-Za-z0-9_]*)\s*\)"
    )
    species_var_pat = re.compile(r"\b([A-Za-z_][A-Za-z0-9_]*)\s*=\s*(SPECIES_[A-Z0-9_]+)\b")
    move_var_pat = re.compile(r"\b([A-Za-z_][A-Za-z0-9_]*)\s*=\s*(MOVE_[A-Z0-9_]+)\b")
    turn_start_pat = re.compile(r"\bTURN\s*\{")
    turn_move_pat = re.compile(
        r"\bMOVE\s*\(\s*(playerLeft|playerRight|player|opponentLeft|opponentRight|opponent)"
        r"\s*,\s*([A-Za-z_][A-Za-z0-9_]*)\b"
    )
    collisions: list[str] = []
    seen_collisions: set[str] = set()

    def _record_collision(msg: str) -> None:
        if msg not in seen_collisions:
            seen_collisions.add(msg)
            collisions.append(msg)

    for c_path in sorted(test_dir.rglob("*.c")):
        rel_path = c_path.relative_to(repo_root)
        text = _strip_c_comments(c_path.read_text(encoding="utf-8", errors="replace"))

        # Pass 1: explicit Moves(...) inside brace-balanced MACRO(SPECIES_...) { ... } blocks.
        pos = 0
        while True:
            m = block_start_pat.search(text, pos)
            if not m:
                break
            parsed = gsr.extract_c_brace_body(text, m.end() - 1)
            if parsed is None:
                break
            body, pos = parsed

            sp_canon = _canonicalize_species_token(m.group(1), meta)
            if sp_canon is None or sp_canon not in bonus_by_sp:
                continue

            for mm in moves_pat.finditer(body):
                for mv_tok in re.findall(r"\b(MOVE_[A-Z0-9_]+)\b", mm.group(1)):
                    mv_canon = _canonicalize_move_token(mv_tok, meta)
                    if mv_canon is not None and mv_canon in bonus_by_sp[sp_canon]:
                        _record_collision(f"{rel_path}: {sp_canon} uses {mv_canon}")

        # Pass 2: TURN { MOVE(actor, MOVE_... | var) } and parameterized Moves(var) within each *_TEST(...) { ... } body.
        tpos = 0
        while True:
            tm = test_start_pat.search(text, tpos)
            if not tm:
                break
            paren_parsed = _extract_c_paren_body(text, tm.end() - 1)
            if paren_parsed is None:
                break
            _, after_args = paren_parsed
            brace_idx = after_args
            while brace_idx < len(text) and text[brace_idx].isspace():
                brace_idx += 1
            if brace_idx >= len(text) or text[brace_idx] != "{":
                tpos = after_args
                continue
            body_parsed = gsr.extract_c_brace_body(text, brace_idx)
            if body_parsed is None:
                break
            test_body, tpos = body_parsed

            species_vars: dict[str, set[str]] = {}
            for sm in species_var_pat.finditer(test_body):
                sp_canon = _canonicalize_species_token(sm.group(2), meta)
                if sp_canon is not None:
                    species_vars.setdefault(sm.group(1), set()).add(sp_canon)

            move_vars: dict[str, set[str]] = {}
            for vm in move_var_pat.finditer(test_body):
                mv_canon = _canonicalize_move_token(vm.group(2), meta)
                if mv_canon is not None:
                    move_vars.setdefault(vm.group(1), set()).add(mv_canon)

            player_list: list[set[str]] = []
            opponent_list: list[set[str]] = []
            actor_species: dict[str, set[str]] = {
                "player": set(),
                "playerLeft": set(),
                "playerRight": set(),
                "opponent": set(),
                "opponentLeft": set(),
                "opponentRight": set(),
            }
            for dm in mon_decl_pat.finditer(test_body):
                macro, sp_tok = dm.group(1), dm.group(2)
                resolved_species: set[str] = set()
                if sp_tok.startswith("SPECIES_"):
                    sp_canon = _canonicalize_species_token(sp_tok, meta)
                    if sp_canon is not None:
                        resolved_species.add(sp_canon)
                elif sp_tok in species_vars:
                    resolved_species.update(species_vars[sp_tok])
                if not resolved_species:
                    continue

                if macro == "PLAYER":
                    player_list.append(resolved_species)
                    if len(player_list) == 1:
                        actor_species["player"].update(resolved_species)
                        actor_species["playerLeft"].update(resolved_species)
                    elif len(player_list) == 2:
                        actor_species["playerRight"].update(resolved_species)
                elif macro == "PLAYER_LEFT":
                    actor_species["playerLeft"].update(resolved_species)
                    actor_species["player"].update(resolved_species)
                elif macro == "PLAYER_RIGHT":
                    actor_species["playerRight"].update(resolved_species)
                elif macro == "OPPONENT":
                    opponent_list.append(resolved_species)
                    if len(opponent_list) == 1:
                        actor_species["opponent"].update(resolved_species)
                        actor_species["opponentLeft"].update(resolved_species)
                    elif len(opponent_list) == 2:
                        actor_species["opponentRight"].update(resolved_species)
                elif macro == "OPPONENT_LEFT":
                    actor_species["opponentLeft"].update(resolved_species)
                    actor_species["opponent"].update(resolved_species)
                elif macro == "OPPONENT_RIGHT":
                    actor_species["opponentRight"].update(resolved_species)

                # Also check Moves(...) inside this mon's optional brace block for parameterized species/move vars.
                after_decl = dm.end()
                while after_decl < len(test_body) and test_body[after_decl].isspace():
                    after_decl += 1
                if after_decl < len(test_body) and test_body[after_decl] == "{":
                    mon_parsed = gsr.extract_c_brace_body(test_body, after_decl)
                    if mon_parsed is not None:
                        mon_body, _ = mon_parsed
                        for mm in moves_pat.finditer(mon_body):
                            for tok in re.findall(r"\b([A-Za-z_][A-Za-z0-9_]*)\b", mm.group(1)):
                                resolved_moves: set[str] = set()
                                if tok.startswith("MOVE_"):
                                    mv_canon = _canonicalize_move_token(tok, meta)
                                    if mv_canon is not None:
                                        resolved_moves.add(mv_canon)
                                elif tok in move_vars:
                                    resolved_moves.update(move_vars[tok])
                                for sp_canon in resolved_species:
                                    if sp_canon not in bonus_by_sp:
                                        continue
                                    for mv_canon in resolved_moves:
                                        if mv_canon in bonus_by_sp[sp_canon]:
                                            _record_collision(f"{rel_path}: {sp_canon} uses {mv_canon}")

            turn_pos = 0
            while True:
                trm = turn_start_pat.search(test_body, turn_pos)
                if not trm:
                    break
                turn_parsed = gsr.extract_c_brace_body(test_body, trm.end() - 1)
                if turn_parsed is None:
                    break
                turn_body, turn_pos = turn_parsed

                for mvm in turn_move_pat.finditer(turn_body):
                    actor, mv_tok = mvm.group(1), mvm.group(2)
                    resolved_moves: set[str] = set()
                    if mv_tok.startswith("MOVE_"):
                        mv_canon = _canonicalize_move_token(mv_tok, meta)
                        if mv_canon is not None:
                            resolved_moves.add(mv_canon)
                    elif mv_tok in move_vars:
                        resolved_moves.update(move_vars[mv_tok])
                    if not resolved_moves:
                        continue
                    for sp_canon in actor_species[actor]:
                        if sp_canon not in bonus_by_sp:
                            continue
                        for mv_canon in resolved_moves:
                            if mv_canon in bonus_by_sp[sp_canon]:
                                _record_collision(
                                    f"{rel_path}: {sp_canon} uses {mv_canon} ({actor} in TURN)"
                                )
    return collisions


def find_colosseum_roster_collisions(
    repo_root: pathlib.Path,
    bonus_moves: list[BonusMoveEntry],
    meta: RepoMetadata,
    inherited_bonus_moves: list[InheritedBonusMoveEntry] | tuple[InheritedBonusMoveEntry, ...] = (),
) -> list[str]:
    """Scan Colosseum static/variant rosters for moves that would be rejected when Bonus Moves is OFF.

    Args:
      repo_root: Repository root path.
      bonus_moves: Validated own bonus-move entries.
      meta: Preprocessed repository metadata for species/move alias canonicalization.
      inherited_bonus_moves: Optional pre-evolution inherited bonus-move entries.
    Returns:
      List of human-readable collision descriptions (empty when clean).
    Preconditions:
      bonus_moves and inherited_bonus_moves use canonical species/move symbols present in meta.
    Postconditions:
      Any (species, move) pair present in tools/custom_colosseum/opponent_variants.tsv is flagged.
    Edge cases:
      Returns [] when opponent_variants.tsv does not exist.
    """
    tsv_path = repo_root / "tools" / "custom_colosseum" / "opponent_variants.tsv"
    if not tsv_path.is_file():
        return []
    bonus_by_sp: dict[str, set[str]] = {}
    for e in bonus_moves:
        bonus_by_sp.setdefault(e.species, set()).update(m for m in e.moves if m != "MOVE_NONE")
    for ie in inherited_bonus_moves:
        bonus_by_sp.setdefault(ie.species, set()).update(ie.moves)
    collisions: list[str] = []
    seen: set[str] = set()
    for lineno, raw in enumerate(tsv_path.read_text(encoding="utf-8").splitlines(), start=1):
        line = raw.strip()
        if not line or line.startswith("#") or line.startswith("trainer_key"):
            continue
        cols = line.split("\t")
        if len(cols) < 17:
            continue
        sp_canon = _canonicalize_species_token(cols[6].strip(), meta)
        if sp_canon is None or sp_canon not in bonus_by_sp:
            continue
        for mv_tok in cols[16].split(","):
            mv_canon = _canonicalize_move_token(mv_tok.strip(), meta)
            if mv_canon is not None and mv_canon in bonus_by_sp[sp_canon]:
                msg = f"tools/custom_colosseum/opponent_variants.tsv:{lineno}: {sp_canon} uses {mv_canon}"
                if msg not in seen:
                    seen.add(msg)
                    collisions.append(msg)
    return collisions


def _expect_value_error(label: str, fn) -> None:
    """Assert that callable fn raises ValueError; fail with AssertionError otherwise.

    Args:
      label: Short description of the negative fixture under test.
      fn: Zero-argument callable expected to raise ValueError.
    Returns:
      None.
    Preconditions:
      fn encapsulates one isolated invalid input test.
    Postconditions:
      Returns cleanly only if fn raised ValueError.
    Edge cases:
      Non-ValueError exceptions propagate untouched; returning normally raises AssertionError.
    """
    try:
        fn()
    except ValueError:
        return
    raise AssertionError(f"Expected ValueError for negative fixture: {label}")


def run_self_test(repo_root: pathlib.Path, data_dir: pathlib.Path) -> int:
    """Run synthetic negative validation tests, real-TSV checks, and TSV export smoke test.

    Args:
      repo_root: Repository root path containing headers, learnsets, and test/battle/.
      data_dir: Directory containing the four real balance/bonus-move TSV files.
    Returns:
      0 when every fixture, real-TSV invariant, collision check, and export check passes.
    Preconditions:
      repo_root headers are preprocessable and data_dir holds valid TSV inputs.
    Postconditions:
      Leaves the workspace untouched; all synthetic files are created inside TemporaryDirectory.
    Edge cases:
      Includes synthetic collision tests for nested braces, multiple Moves(...) calls,
      commented Moves(...), and species/move aliases alongside 24 negative TSV fixtures.
    """
    meta = load_repo_metadata(repo_root)

    with tempfile.TemporaryDirectory() as tmp:
        tmp_dir = pathlib.Path(tmp)

        def write_tmp(name: str, header: tuple[str, ...], body: str) -> pathlib.Path:
            """Write one synthetic TSV fixture file inside the temporary test directory.

            Args:
              name: Output filename relative to tmp_dir.
              header: Column header tuple joined with tabs.
              body: Newline-delimited TSV data rows.
            Returns:
              Absolute path to the newly written TSV file.
            Preconditions:
              tmp_dir exists and is writable.
            Postconditions:
              File contains the UTF-8 LF-terminated header followed by body.
            Edge cases:
              Overwrites any earlier temp file with the same name.
            """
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
            "Shedinja HP lock violation",
            lambda: load_species_overrides(
                write_tmp("sp_shedinja_hp.tsv", SPECIES_TSV_HEADER, "SPECIES_SHEDINJA\t2\t\t\t\t\t\t\t\t\t\t\tnote"),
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
            "move pp not in Champions 4-tier scale",
            lambda: load_move_overrides(
                write_tmp("mv_pp_tier.tsv", MOVE_TSV_HEADER, "MOVE_SPORE\t\t\t10\t\t\tnote"),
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
        assert len(data.item_overrides) == 33, f"Unexpected item override count: {len(data.item_overrides)}"
        assert len(data.move_overrides) == 17, f"Unexpected move override count: {len(data.move_overrides)}"
        assert len(data.champions_move_overrides) == 53, (
            f"Unexpected champions move override count: {len(data.champions_move_overrides)}"
        )
        # 32+ curated base species with Unown expanded to 28 forms => at least 59 entries.
        assert len(data.bonus_moves) >= 59, f"Unexpected bonus move entry count: {len(data.bonus_moves)}"

        sp_override_syms = {e.species for e in data.species_overrides}
        bm_syms = {e.species for e in data.bonus_moves}
        for u_sym in meta.unown_forms:
            assert u_sym in sp_override_syms, f"Missing Unown species override: {u_sym}"
            assert u_sym in bm_syms, f"Missing Unown bonus moves: {u_sym}"
        for group_base, forms in meta.species_form_groups.items():
            if group_base in sp_override_syms:
                for f_sym in forms:
                    assert f_sym in sp_override_syms, f"Missing propagated species override: {f_sym}"
        for group_base, forms in meta.bonus_form_groups.items():
            if group_base in bm_syms:
                for f_sym in forms:
                    assert f_sym in bm_syms, f"Missing propagated bonus moves: {f_sym}"

        # Verify strict pre-evolution graph (no condition-species leakage) and inherited bonus invariants.
        assert "SPECIES_MANTYKE" not in meta.pre_evos_by_sp.get("SPECIES_REMORAID", frozenset())
        assert "SPECIES_KARRABLAST" not in meta.pre_evos_by_sp.get("SPECIES_SHELMET", frozenset())
        assert "SPECIES_SHELMET" not in meta.pre_evos_by_sp.get("SPECIES_KARRABLAST", frozenset())
        assert {"SPECIES_GIMMIGHOUL_CHEST", "SPECIES_GIMMIGHOUL_ROAMING"}.issubset(
            meta.pre_evos_by_sp.get("SPECIES_GHOLDENGO", frozenset())
        )
        own_map = {e.species: {m for m in e.moves[: e.count] if m != "MOVE_NONE"} for e in data.bonus_moves}
        inh_map = {e.species: set(e.moves) for e in data.inherited_bonus_moves}
        assert len(inh_map) > 500, f"Unexpectedly low inherited species count: {len(inh_map)}"
        assert "MOVE_SLACK_OFF" in inh_map.get("SPECIES_ARCANINE", set())
        assert "MOVE_POWER_UP_PUNCH" in inh_map.get("SPECIES_URSHIFU_SINGLE_STRIKE", set())
        assert "MOVE_POWER_UP_PUNCH" in inh_map.get("SPECIES_URSHIFU_RAPID_STRIKE", set())
        assert {"MOVE_RECOVER", "MOVE_WISH", "MOVE_GRAVITY"}.issubset(inh_map.get("SPECIES_SOLGALEO", set()))
        assert "MOVE_BODY_PRESS" in inh_map.get("SPECIES_SILVALLY_FIRE", set())
        assert "MOVE_LEAF_BLADE" in inh_map.get("SPECIES_AEGISLASH_BLADE", set())
        for sp_sym, mv_set in inh_map.items():
            assert not (mv_set & own_map.get(sp_sym, set())), f"Inherited overlaps own bonus on {sp_sym}"
            assert not (mv_set & meta.learnable_pools.get(sp_sym, frozenset())), (
                f"Inherited overlaps vanilla learnset on {sp_sym}"
            )

        collisions = find_test_battle_collisions(
            repo_root, data.bonus_moves, meta, data.inherited_bonus_moves
        )
        assert not collisions, f"test/battle collisions found:\n" + "\n".join(collisions)
        colosseum_collisions = find_colosseum_roster_collisions(
            repo_root, data.bonus_moves, meta, data.inherited_bonus_moves
        )
        assert not colosseum_collisions, (
            "Colosseum roster collisions found:\n" + "\n".join(colosseum_collisions)
        )

        # Synthetic collision scanner test: nested braces, multiple Moves(...), comments, aliases, and TURN { MOVE(...) }.
        synth_repo = tmp_dir / "synth_repo"
        synth_battle = synth_repo / "test" / "battle"
        synth_battle.mkdir(parents=True)
        (synth_battle / "nested_alias.c").write_text(
            """
            SINGLE_BATTLE_TEST("synthetic")
            {
                GIVEN {
                    OPPONENT(SPECIES_CASTFORM) {
                        Item(ITEM_NONE);
                        /* comment with fake { and Moves(MOVE_FLAMETHROWER) */
                        { .nested = 1; }
                        Moves(MOVE_TACKLE);
                        Moves(MOVE_AURORA_VEIL);
                    }
                    PLAYER(SPECIES_UNOWN) {
                        // Moves(MOVE_HEART_SWAP);
                        { { int x = 0; (void)x; } }
                        Moves(MOVE_POWER_SWAP);
                    }
                }
            }
            """,
            encoding="utf-8",
        )
        (synth_battle / "turn_move_collision.c").write_text(
            """
            SINGLE_BATTLE_TEST("turn move synthetic")
            {
                GIVEN {
                    PLAYER(SPECIES_WOBBUFFET);
                    OPPONENT(SPECIES_SPINDA) { Ability(ABILITY_CONTRARY); }
                } WHEN {
                    TURN { MOVE(opponent, MOVE_OVERHEAT); }
                }
            }
            SINGLE_BATTLE_TEST("parametrize move synthetic")
            {
                enum Move move;
                PARAMETRIZE { move = MOVE_CELEBRATE; }
                PARAMETRIZE { move = MOVE_OVERHEAT; }
                GIVEN {
                    PLAYER(SPECIES_SPINDA);
                    OPPONENT(SPECIES_WOBBUFFET);
                } WHEN {
                    TURN { MOVE(player, move); }
                }
            }
            """,
            encoding="utf-8",
        )
        spinda_overheat_bonus = list(data.bonus_moves) + [
            BonusMoveEntry(
                species_id=meta.species_ids["SPECIES_SPINDA"],
                species="SPECIES_SPINDA",
                moves=("MOVE_OVERHEAT", "MOVE_NONE", "MOVE_NONE", "MOVE_NONE"),
                count=1,
            )
        ]
        synth_collisions = find_test_battle_collisions(synth_repo, spinda_overheat_bonus, meta)
        assert len(synth_collisions) == 4, f"Expected 4 synthetic collisions, got {synth_collisions}"
        assert any("SPECIES_CASTFORM_NORMAL uses MOVE_AURORA_VEIL" in c for c in synth_collisions), synth_collisions
        assert any("SPECIES_UNOWN uses MOVE_POWER_SWAP" in c for c in synth_collisions), synth_collisions
        assert any(
            "SPECIES_SPINDA uses MOVE_OVERHEAT (opponent in TURN)" in c for c in synth_collisions
        ), synth_collisions
        assert any(
            "SPECIES_SPINDA uses MOVE_OVERHEAT (player in TURN)" in c for c in synth_collisions
        ), synth_collisions

        # Synthetic inherited-move collision test on explicit Moves(...).
        (synth_battle / "inherited_collision.c").write_text(
            """
            SINGLE_BATTLE_TEST("inherited synthetic")
            {
                GIVEN {
                    PLAYER(SPECIES_ARCANINE) { Moves(MOVE_SLACK_OFF); }
                    OPPONENT(SPECIES_WOBBUFFET);
                }
            }
            """,
            encoding="utf-8",
        )
        inh_synth_collisions = find_test_battle_collisions(
            synth_repo, data.bonus_moves, meta, data.inherited_bonus_moves
        )
        assert any(
            "SPECIES_ARCANINE uses MOVE_SLACK_OFF" in c for c in inh_synth_collisions
        ), inh_synth_collisions

        # Verify --out-tsv-dir export emits all 5 normalized files with matching row counts.
        tsv_out = tmp_dir / "host_tsv"
        write_host_tsvs(tsv_out, data)
        expected_counts = {
            "balance_species.tsv": len(data.species_overrides),
            "balance_items.tsv": len(data.item_overrides),
            "balance_moves.tsv": len(data.move_overrides),
            "champions_moves.tsv": len(data.champions_move_overrides),
            "bonus_moves.tsv": len(data.bonus_moves),
        }
        for fname, exp_rows in expected_counts.items():
            fpath = tsv_out / fname
            assert fpath.is_file(), f"Missing exported TSV: {fpath}"
            actual_rows = len(fpath.read_text(encoding="utf-8").splitlines()) - 1
            assert actual_rows == exp_rows, f"{fname}: expected {exp_rows} rows, got {actual_rows}"

        header_text = render_header(data, meta)
        assert "GUARD_DATA_CUSTOM_GENERATED_BALANCE_H" in header_text
        assert "sCustomBalanceSpeciesOverrides" in header_text
        assert "sCustomBalanceItemOverrides" in header_text
        assert "sCustomBalanceMoveOverrides" in header_text
        assert "sCustomBalanceChampionsMoveOverrides" in header_text
        assert "sCustomBalanceBonusMoves" in header_text
        assert "sCustomBalanceInheritedBonusMoves" in header_text
        assert "sCustomBalanceInheritedBonusSpans" in header_text
        assert "sCustomBalanceInheritedBonusIndex" in header_text
        assert "gCustomBalanceBonusSpeciesBits" in header_text
        assert "gCustomBalanceEffectiveBonusSpeciesBits" in header_text
        assert "gCustomBalanceMovePowerBits" in header_text
        assert "gCustomBalanceChampionsEffectIdx" in header_text

    print(
        "gen_balance --self-test PASSED: "
        f"species={len(data.species_overrides)}, "
        f"items={len(data.item_overrides)}, "
        f"moves={len(data.move_overrides)}, "
        f"champions_moves={len(data.champions_move_overrides)}, "
        f"bonus={len(data.bonus_moves)}, "
        f"inherited_species={len(data.inherited_bonus_moves)}, "
        f"inherited_pairs={sum(len(e.moves) for e in data.inherited_bonus_moves)}, "
        "negative_fixtures=26, collision_synth_checks=5, test_battle_collisions=0"
    )
    return 0


def main() -> int:
    """CLI entry point for validation, header generation, TSV export, and self-tests.

    Returns:
      Process exit code (0 on success).
    Preconditions:
      Invoked from repo root or supplied with an explicit --repo-root path.
    Postconditions:
      Unless --self-test is set, atomically updates --output only when contents change and
      optionally writes normalized host TSVs to --out-tsv-dir.
    Edge cases:
      When --data-dir is omitted, defaults to <repo-root>/tools/custom_balance.
    """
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
    header_text = render_header(data, meta)
    gsr.write_atomic_if_changed(args.output, header_text)
    if args.out_tsv_dir is not None:
        write_host_tsvs(args.out_tsv_dir, data)
    return 0


if __name__ == "__main__":
    sys.exit(main())

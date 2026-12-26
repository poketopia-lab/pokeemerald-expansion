#!/usr/bin/env python3
"""Generate ROM lookup tables for relative species rank bands and Scout eligibility.

Inputs:
  - include/constants/species.h (canonical SPECIES_* IDs and alias links)
  - src/data/abilities.h (ability aiRating metadata)
  - src/data/pokemon/species_info.h and included *_families.h files
  - src/data/pokemon/form_change_tables.h (battle-only form detection)
  - tools/custom_species_rank/rank_overrides.tsv (curated anchor overrides)
  - tools/custom_species_rank/scout_pre_evo_allowlist.tsv (pre-evo Scout exceptions)

Outputs:
  - src/data/custom/generated_species_rank.h (gitignored, built via Makefile):
      static const u8 sCustomSpeciesCostQuarter[NUM_SPECIES]
      static const u8 sCustomSpeciesRankFlags[NUM_SPECIES]
  - Optional host TSV (--out-tsv):
      species_id<TAB>symbol<TAB>cost_quarter<TAB>tier<TAB>flags
"""

from __future__ import annotations

import argparse
from collections import Counter
from dataclasses import dataclass
import os
import pathlib
import re
import shutil
import subprocess
import sys

FLAG_SCOUT_ELIGIBLE = 1 << 0
FLAG_HAS_OVERRIDE = 1 << 1
FLAG_PRE_EVO_EXCEPTION = 1 << 2
FLAG_FINAL_STAGE = 1 << 3

COST_MIN = 1
COST_MAX = 40

TIER_BOUNDS: tuple[tuple[int, int, str], ...] = (
    (1, 2, "F"),
    (3, 6, "E"),
    (7, 10, "D"),
    (11, 14, "C"),
    (15, 18, "B"),
    (19, 22, "A"),
    (23, 26, "S"),
    (27, 32, "SS"),
    (33, 40, "EX"),
)

# Piecewise linear breakpoints mapping raw relative score -> quarter-point cost [1..40].
SCORE_TO_COST_BREAKPOINTS: tuple[tuple[float, float], ...] = (
    (140.0, 1.0),
    (240.0, 3.0),
    (330.0, 7.0),
    (410.0, 11.0),
    (485.0, 15.0),
    (555.0, 19.0),
    (620.0, 23.0),
    (685.0, 27.0),
    (755.0, 33.0),
    (900.0, 40.0),
)

# Standard Gen 6+ defensive type chart (defender type -> attacker type matchups).
TYPE_CHART_WEAKNESS: dict[str, frozenset[str]] = {
    "TYPE_NORMAL": frozenset({"TYPE_FIGHTING"}),
    "TYPE_FIGHTING": frozenset({"TYPE_FLYING", "TYPE_PSYCHIC", "TYPE_FAIRY"}),
    "TYPE_FLYING": frozenset({"TYPE_ROCK", "TYPE_ELECTRIC", "TYPE_ICE"}),
    "TYPE_POISON": frozenset({"TYPE_GROUND", "TYPE_PSYCHIC"}),
    "TYPE_GROUND": frozenset({"TYPE_WATER", "TYPE_GRASS", "TYPE_ICE"}),
    "TYPE_ROCK": frozenset({"TYPE_FIGHTING", "TYPE_GROUND", "TYPE_STEEL", "TYPE_WATER", "TYPE_GRASS"}),
    "TYPE_BUG": frozenset({"TYPE_FLYING", "TYPE_ROCK", "TYPE_FIRE"}),
    "TYPE_GHOST": frozenset({"TYPE_GHOST", "TYPE_DARK"}),
    "TYPE_STEEL": frozenset({"TYPE_FIGHTING", "TYPE_GROUND", "TYPE_FIRE"}),
    "TYPE_FIRE": frozenset({"TYPE_GROUND", "TYPE_ROCK", "TYPE_WATER"}),
    "TYPE_WATER": frozenset({"TYPE_GRASS", "TYPE_ELECTRIC"}),
    "TYPE_GRASS": frozenset({"TYPE_FLYING", "TYPE_POISON", "TYPE_BUG", "TYPE_FIRE", "TYPE_ICE"}),
    "TYPE_ELECTRIC": frozenset({"TYPE_GROUND"}),
    "TYPE_PSYCHIC": frozenset({"TYPE_BUG", "TYPE_GHOST", "TYPE_DARK"}),
    "TYPE_ICE": frozenset({"TYPE_FIGHTING", "TYPE_ROCK", "TYPE_STEEL", "TYPE_FIRE"}),
    "TYPE_DRAGON": frozenset({"TYPE_ICE", "TYPE_DRAGON", "TYPE_FAIRY"}),
    "TYPE_DARK": frozenset({"TYPE_FIGHTING", "TYPE_BUG", "TYPE_FAIRY"}),
    "TYPE_FAIRY": frozenset({"TYPE_POISON", "TYPE_STEEL"}),
}

TYPE_CHART_RESIST: dict[str, frozenset[str]] = {
    "TYPE_NORMAL": frozenset(),
    "TYPE_FIGHTING": frozenset({"TYPE_ROCK", "TYPE_BUG", "TYPE_DARK"}),
    "TYPE_FLYING": frozenset({"TYPE_FIGHTING", "TYPE_BUG", "TYPE_GRASS"}),
    "TYPE_POISON": frozenset({"TYPE_FIGHTING", "TYPE_POISON", "TYPE_BUG", "TYPE_GRASS", "TYPE_FAIRY"}),
    "TYPE_GROUND": frozenset({"TYPE_POISON", "TYPE_ROCK"}),
    "TYPE_ROCK": frozenset({"TYPE_NORMAL", "TYPE_FLYING", "TYPE_POISON", "TYPE_FIRE"}),
    "TYPE_BUG": frozenset({"TYPE_FIGHTING", "TYPE_GROUND", "TYPE_GRASS"}),
    "TYPE_GHOST": frozenset({"TYPE_POISON", "TYPE_BUG"}),
    "TYPE_STEEL": frozenset({
        "TYPE_NORMAL", "TYPE_FLYING", "TYPE_ROCK", "TYPE_BUG", "TYPE_STEEL",
        "TYPE_GRASS", "TYPE_PSYCHIC", "TYPE_ICE", "TYPE_DRAGON", "TYPE_FAIRY",
    }),
    "TYPE_FIRE": frozenset({"TYPE_BUG", "TYPE_STEEL", "TYPE_FIRE", "TYPE_GRASS", "TYPE_ICE", "TYPE_FAIRY"}),
    "TYPE_WATER": frozenset({"TYPE_STEEL", "TYPE_FIRE", "TYPE_WATER", "TYPE_ICE"}),
    "TYPE_GRASS": frozenset({"TYPE_GROUND", "TYPE_WATER", "TYPE_GRASS", "TYPE_ELECTRIC"}),
    "TYPE_ELECTRIC": frozenset({"TYPE_FLYING", "TYPE_STEEL", "TYPE_ELECTRIC"}),
    "TYPE_PSYCHIC": frozenset({"TYPE_FIGHTING", "TYPE_PSYCHIC"}),
    "TYPE_ICE": frozenset({"TYPE_ICE"}),
    "TYPE_DRAGON": frozenset({"TYPE_FIRE", "TYPE_WATER", "TYPE_GRASS", "TYPE_ELECTRIC"}),
    "TYPE_DARK": frozenset({"TYPE_GHOST", "TYPE_DARK"}),
    "TYPE_FAIRY": frozenset({"TYPE_FIGHTING", "TYPE_BUG", "TYPE_DARK"}),
}

TYPE_CHART_IMMUNE: dict[str, frozenset[str]] = {
    "TYPE_NORMAL": frozenset({"TYPE_GHOST"}),
    "TYPE_FLYING": frozenset({"TYPE_GROUND"}),
    "TYPE_GROUND": frozenset({"TYPE_ELECTRIC"}),
    "TYPE_GHOST": frozenset({"TYPE_NORMAL", "TYPE_FIGHTING"}),
    "TYPE_STEEL": frozenset({"TYPE_POISON"}),
    "TYPE_DARK": frozenset({"TYPE_PSYCHIC"}),
    "TYPE_FAIRY": frozenset({"TYPE_DRAGON"}),
}

# Competitive ability trait bonuses (highest single ability applies; no double-stacking).
ABILITY_TRAIT_TIER_1: frozenset[str] = frozenset({
    "ABILITY_HUGE_POWER", "ABILITY_PURE_POWER", "ABILITY_WONDER_GUARD",
    "ABILITY_SHADOW_TAG", "ABILITY_ARENA_TRAP",
    "ABILITY_AS_ONE_ICE_RIDER", "ABILITY_AS_ONE_SHADOW_RIDER",
    "ABILITY_HADRON_ENGINE", "ABILITY_ORICHALCUM_PULSE", "ABILITY_INTREPID_SWORD",
    "ABILITY_DESOLATE_LAND", "ABILITY_PRIMORDIAL_SEA", "ABILITY_DELTA_STREAM",
})

ABILITY_TRAIT_TIER_2: frozenset[str] = frozenset({
    "ABILITY_DROUGHT", "ABILITY_DRIZZLE", "ABILITY_SAND_STREAM", "ABILITY_SNOW_WARNING",
    "ABILITY_ELECTRIC_SURGE", "ABILITY_GRASSY_SURGE", "ABILITY_PSYCHIC_SURGE", "ABILITY_MISTY_SURGE",
    "ABILITY_INTIMIDATE", "ABILITY_PRANKSTER", "ABILITY_UNAWARE",
    "ABILITY_MULTISCALE", "ABILITY_SHADOW_SHIELD", "ABILITY_REGENERATOR", "ABILITY_MAGIC_GUARD",
    "ABILITY_GOOD_AS_GOLD", "ABILITY_SWORD_OF_RUIN", "ABILITY_BEADS_OF_RUIN",
    "ABILITY_TABLETS_OF_RUIN", "ABILITY_VESSEL_OF_RUIN", "ABILITY_UNSEEN_FIST",
    "ABILITY_SUPREME_OVERLORD", "ABILITY_SPEED_BOOST", "ABILITY_PARENTAL_BOND",
    "ABILITY_GORILLA_TACTICS", "ABILITY_WATER_BUBBLE", "ABILITY_PROTOSYNTHESIS",
    "ABILITY_QUARK_DRIVE", "ABILITY_MOODY", "ABILITY_TERA_SHELL",
})

ABILITY_TRAIT_TIER_3: frozenset[str] = frozenset({
    "ABILITY_ADAPTABILITY", "ABILITY_TOUGH_CLAWS", "ABILITY_SHEER_FORCE", "ABILITY_TECHNICIAN",
    "ABILITY_PROTEAN", "ABILITY_LIBERO", "ABILITY_POISON_HEAL", "ABILITY_PURIFYING_SALT",
    "ABILITY_DEFIANT", "ABILITY_COMPETITIVE", "ABILITY_MAGIC_BOUNCE", "ABILITY_CONTRARY",
    "ABILITY_SHARPNESS", "ABILITY_ICE_SCALES", "ABILITY_FUR_COAT", "ABILITY_FRIEND_GUARD",
    "ABILITY_ARMOR_TAIL", "ABILITY_DAZZLING", "ABILITY_QUEENLY_MAJESTY", "ABILITY_DISGUISE",
    "ABILITY_BEAST_BOOST", "ABILITY_SOUL_HEART", "ABILITY_GUTS", "ABILITY_TINTED_LENS",
    "ABILITY_STAMINA", "ABILITY_PRISM_ARMOR", "ABILITY_LEVITATE", "ABILITY_FLASH_FIRE",
    "ABILITY_STORM_DRAIN", "ABILITY_LIGHTNING_ROD", "ABILITY_VOLT_ABSORB", "ABILITY_WATER_ABSORB",
    "ABILITY_EARTH_EATER", "ABILITY_WELL_BAKED_BODY",
})

NEGATIVE_ABILITIES: frozenset[str] = frozenset({
    "ABILITY_TRUANT", "ABILITY_SLOW_START", "ABILITY_DEFEATIST",
})

# Explicit non-standard / unobtainable / cosmetic-only species excluded from Scout pools.
EXPLICIT_EXCLUDED_SPECIES: frozenset[str] = frozenset({
    "SPECIES_ETERNATUS_ETERNAMAX",
    "SPECIES_PICHU_SPIKY_EARED",
    "SPECIES_PIKACHU_STARTER",
    "SPECIES_EEVEE_STARTER",
    "SPECIES_PIKACHU_COSPLAY",
    "SPECIES_PIKACHU_ROCK_STAR",
    "SPECIES_PIKACHU_BELLE",
    "SPECIES_PIKACHU_POP_STAR",
    "SPECIES_PIKACHU_PHD",
    "SPECIES_PIKACHU_LIBRE",
    "SPECIES_PIKACHU_ORIGINAL",
    "SPECIES_PIKACHU_HOENN",
    "SPECIES_PIKACHU_SINNOH",
    "SPECIES_PIKACHU_UNOVA",
    "SPECIES_PIKACHU_KALOS",
    "SPECIES_PIKACHU_ALOLA",
    "SPECIES_PIKACHU_PARTNER",
    "SPECIES_PIKACHU_WORLD",
    "SPECIES_GRENINJA_ASH",
    "SPECIES_ZYGARDE_COMPLETE",
})

# Multi-type Plate/Memory species where only the canonical Normal base form is Scout-eligible.
SINGLE_BASE_FORM_DEX: dict[str, str] = {
    "NATIONAL_DEX_ARCEUS": "SPECIES_ARCEUS_NORMAL",
    "NATIONAL_DEX_SILVALLY": "SPECIES_SILVALLY_NORMAL",
}

# Battle form changes whose targets must not score below their END_BATTLE base override.
# Scoped to Terastallization and battle switch-in forms (e.g. Ogerpon Tera, Terapagos) so
# Mega/Primal/Ultra/G-Max entries keep their independent scoring rules.
BATTLE_FLOOR_CHANGE_KINDS: frozenset[str] = frozenset({
    "FORM_CHANGE_BATTLE_TERASTALLIZATION",
    "FORM_CHANGE_BATTLE_SWITCH_IN",
})


@dataclass(frozen=True)
class SpeciesRecord:
    """Extracted ROM properties for one canonical species entry.

    Preconditions:
      - species_id is strictly within [1, NUM_SPECIES - 1] and not SPECIES_EGG.
      - types holds two valid TYPE_* identifiers (mono-types repeat the primary type).
      - abilities holds up to three ABILITY_* identifiers.
    """

    species_id: int
    symbol: str
    nat_dex_symbol: str
    base_hp: int
    base_atk: int
    base_def: int
    base_spa: int
    base_spd: int
    base_spe: int
    types: tuple[str, str]
    abilities: tuple[str, ...]
    can_evolve: bool
    is_mega: bool
    is_primal: bool
    is_ultra_burst: bool
    is_gigantamax: bool
    is_totem: bool
    is_frontier_banned: bool
    no_flip: bool
    species_name: str
    form_change_table: str
    form_species_table: str


@dataclass(frozen=True)
class SpeciesRankResult:
    """Final rank cost, tier label, and bitmask flags for one canonical species."""

    species_id: int
    symbol: str
    auto_score: float
    cost_quarter: int
    tier: str
    flags: int


def cost_to_tier(cost_quarter: int) -> str:
    """Map a validated cost_quarter value [1..40] to its rank tier label.

    Args:
      cost_quarter: Quarter-point cost integer in [1..40].
    Returns:
      One of 'F', 'E', 'D', 'C', 'B', 'A', 'S', 'SS', 'EX'.
    Raises:
      ValueError: If cost_quarter is outside [1..40].
    """
    # Match against contiguous tier ranges defined in TIER_BOUNDS.
    for low, high, label in TIER_BOUNDS:
        if low <= cost_quarter <= high:
            return label
    raise ValueError(f"cost_quarter out of range [{COST_MIN}..{COST_MAX}]: {cost_quarter}")


def find_cpp() -> str:
    """Locate a C preprocessor capable of expanding pokeemerald headers.

    Returns:
      Absolute path or executable name of arm-none-eabi-gcc or gcc.
    Raises:
      RuntimeError: If neither arm-none-eabi-gcc nor gcc is available.
    """
    candidates = (
        "/opt/devkitpro/devkitARM/bin/arm-none-eabi-gcc",
        "arm-none-eabi-gcc",
        "gcc",
    )
    for cand in candidates:
        if os.path.isabs(cand) and os.path.isfile(cand):
            return cand
        found = shutil.which(cand)
        if found:
            return found
    raise RuntimeError("No C preprocessor (arm-none-eabi-gcc or gcc) found on PATH")


def run_cpp(
    cpp: str,
    repo_root: pathlib.Path,
    source_snippet: str,
    extra_defs: list[str] | None = None,
) -> str:
    """Preprocess a C include snippet against repository headers.

    Args:
      cpp: Path or executable name of the C preprocessor.
      repo_root: Path to the emerald-poketopia repository root.
      source_snippet: C source snippet containing #include directives.
      extra_defs: Optional extra -D macro definitions.
    Returns:
      Preprocessed C source text.
    Raises:
      RuntimeError: If preprocessing exits with a non-zero status.
    """
    cmd = [
        cpp, "-E", "-P",
        "-DMODERN=1", "-DENGLISH=1", "-DLANGUAGE=1", "-DTRUE=1", "-DFALSE=0",
        f"-I{repo_root / 'include'}",
        f"-I{repo_root / 'src'}",
        f"-I{repo_root / 'tools' / 'agbcc' / 'include'}",
    ]
    if extra_defs:
        cmd.extend(extra_defs)
    cmd.extend(["-x", "c", "-"])

    proc = subprocess.run(cmd, input=source_snippet, text=True, capture_output=True, check=False)
    # Guard: fail loudly with preprocessor diagnostics rather than silently dropping entries.
    if proc.returncode != 0:
        raise RuntimeError(f"Preprocessor failed:\n{proc.stderr[:2000]}")
    return proc.stdout


def eval_c_int(expr: str, env: dict[str, int]) -> int:
    """Evaluate a constant C integer expression using resolved enum symbols.

    Args:
      expr: Constant C expression string.
      env: Symbol-to-integer map for identifier substitution.
    Returns:
      Evaluated integer value.
    Raises:
      ValueError: If the expression cannot be converted to an integer.
      SyntaxError: If the expression contains unsupported C syntax.
    """
    cleaned = re.sub(r"\b(0x[0-9a-fA-F]+|\d+)[uUlL]+\b", r"\1", expr.strip())

    def repl(match: re.Match[str]) -> str:
        tok = match.group(0)
        return str(env[tok]) if tok in env else tok

    cleaned = re.sub(r"\b[A-Za-z_][A-Za-z0-9_]*\b", repl, cleaned)
    return int(eval(cleaned, {"__builtins__": {}}, {}))


def eval_c_expr(expr: str, env: dict[str, int]) -> int:
    """Evaluate a constant C expression supporting ternary and boolean operators.

    Args:
      expr: Constant C expression string.
      env: Symbol-to-integer lookup table.
    Returns:
      Evaluated integer value.
    """
    cur = expr.strip()
    while cur.startswith("(") and cur.endswith(")"):
        depth = 0
        balanced = True
        for idx, ch in enumerate(cur):
            depth += (ch == "(") - (ch == ")")
            if depth == 0 and idx != len(cur) - 1:
                balanced = False
                break
        if not balanced:
            break
        cur = cur[1:-1].strip()

    depth = 0
    for idx, ch in enumerate(cur):
        if ch == "(":
            depth += 1
        elif ch == ")":
            depth -= 1
        elif ch == "?" and depth == 0:
            inner = 0
            for j in range(idx + 1, len(cur)):
                cj = cur[j]
                if cj == "(":
                    inner += 1
                elif cj == ")":
                    inner -= 1
                elif cj == "?" and inner == 0:
                    inner += 100
                elif cj == ":" and inner >= 100:
                    inner -= 100
                elif cj == ":" and inner == 0:
                    cond = eval_c_expr(cur[:idx], env)
                    branch = cur[idx + 1 : j] if cond else cur[j + 1 :]
                    return eval_c_expr(branch, env)

    py_expr = cur.replace("&&", " and ").replace("||", " or ")
    py_expr = re.sub(r"!(?!=)", " not ", py_expr)
    return eval_c_int(py_expr, env)


def parse_enum_values(preprocessed: str, prefix: str) -> dict[str, int]:
    """Parse all enum blocks containing symbols starting with prefix.

    Args:
      preprocessed: Preprocessed C source containing enum declarations.
      prefix: Identifier prefix to filter in the returned map (e.g. 'SPECIES_').
    Returns:
      Dict mapping matching enum symbol names -> evaluated integer values.
    """
    values: dict[str, int] = {}
    for match in re.finditer(r"enum\b[^{};]*\{([^}]*)\}", preprocessed, re.DOTALL):
        body = match.group(1)
        if prefix not in body:
            continue
        cur = -1
        for raw_item in body.split(","):
            item = raw_item.strip()
            if not item:
                continue
            if "=" in item:
                name, expr = item.split("=", 1)
                name = name.strip()
                try:
                    cur = eval_c_int(expr, values)
                except Exception:
                    continue
            else:
                name = item
                cur += 1
            if re.match(r"^[A-Za-z_][A-Za-z0-9_]*$", name):
                values[name] = cur
    return {k: v for k, v in values.items() if k.startswith(prefix)}


def extract_c_brace_body(text: str, brace_start: int) -> tuple[str, int] | None:
    """Return (inner_body, index_after_closing_brace) for a C '{ ... }' block.

    Args:
      text: Full C source string.
      brace_start: Index of the opening '{' character.
    Returns:
      Tuple (inner_body, end_index), or None if unbalanced before EOF.
    """
    length = len(text)
    if brace_start < 0 or brace_start >= length or text[brace_start] != "{":
        return None

    depth = 0
    idx = brace_start
    in_str = False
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
        else:
            if ch == '"':
                in_str = True
            elif ch == "{":
                depth += 1
            elif ch == "}":
                depth -= 1
                if depth == 0:
                    return text[brace_start + 1 : idx], idx + 1
        idx += 1
    return None


def extract_designated_entries(text: str, key_prefix: str) -> list[tuple[str, str]]:
    """Extract top-level [KEY_PREFIX...] = { ... } designated initializer blocks.

    Args:
      text: Preprocessed C source containing an array initializer.
      key_prefix: Prefix of the designated index symbols (e.g. 'SPECIES_').
    Returns:
      List of (symbol_name, inner_block_text) tuples in declaration order.
    """
    results: list[tuple[str, str]] = []
    pat = re.compile(rf"\[\s*({re.escape(key_prefix)}[A-Z0-9_]+)\s*\]\s*=\s*\{{")
    pos = 0
    while True:
        match = pat.search(text, pos)
        if not match:
            break
        parsed = extract_c_brace_body(text, match.end() - 1)
        if parsed is None:
            break
        body, pos = parsed
        results.append((match.group(1), body))
    return results


def parse_species_aliases(species_h_path: pathlib.Path) -> tuple[set[str], dict[str, str]]:
    """Parse SPECIES_* symbols and flattened alias mappings from species.h.

    Args:
      species_h_path: Path to include/constants/species.h.
    Returns:
      Tuple (valid_species_symbols, alias_to_canonical_map).
    Raises:
      FileNotFoundError: If species_h_path does not exist.
    """
    # Guard: fail loudly when the species constants header is missing.
    if not species_h_path.is_file():
        raise FileNotFoundError(f"species header not found: {species_h_path}")

    text = species_h_path.read_text(encoding="utf-8")
    valid_species = set(re.findall(r"\b(SPECIES_[A-Z0-9_]+)\b", text))

    # Collect both `#define SPECIES_A SPECIES_B` and `SPECIES_A = SPECIES_B` aliases.
    raw_aliases: dict[str, str] = {}
    alias_pat = re.compile(
        r"(?:#define\s+(SPECIES_[A-Z0-9_]+)\s+(SPECIES_[A-Z0-9_]+)"
        r"|\b(SPECIES_[A-Z0-9_]+)\s*=\s*(SPECIES_[A-Z0-9_]+))"
    )
    for match in alias_pat.finditer(text):
        src = match.group(1) or match.group(3)
        dst = match.group(2) or match.group(4)
        if src != dst and dst in valid_species:
            raw_aliases[src] = dst

    # Flatten transitive alias chains with cycle protection so every key maps directly to canonical.
    alias_map: dict[str, str] = {}
    for src in raw_aliases:
        cur = src
        seen: set[str] = set()
        while cur in raw_aliases and cur not in seen:
            seen.add(cur)
            cur = raw_aliases[cur]
        alias_map[src] = cur

    # Return both the full declared symbol set and flattened alias map.
    return valid_species, alias_map


def _resolve_species_id(
    symbol: str,
    species_ids: dict[str, int],
    alias_map: dict[str, str],
    active_ids: set[int],
    context: str,
) -> int:
    """Resolve a SPECIES_* symbol to its validated canonical active numeric ID.

    Args:
      symbol: Raw SPECIES_* symbol name from a TSV row.
      species_ids: Map from SPECIES_* name to numeric enum ID.
      alias_map: Flattened alias-to-canonical SPECIES_* map.
      active_ids: Valid active canonical species IDs (excluding NONE and EGG).
      context: Human-readable file:line prefix for error messages.
    Returns:
      Canonical numeric species ID present in active_ids.
    Raises:
      ValueError: If the symbol is unknown or does not resolve to an active species.
    """
    canonical = alias_map.get(symbol, symbol)
    sid = species_ids.get(canonical)
    if sid is None:
        sid = species_ids.get(symbol)
    if sid is None or sid not in active_ids:
        raise ValueError(f"{context}: unknown or inactive species symbol '{symbol}'")
    return sid


def load_rank_overrides(
    tsv_path: pathlib.Path,
    species_ids: dict[str, int],
    alias_map: dict[str, str],
    active_ids: set[int],
) -> dict[int, int]:
    """Load and strictly validate rank_overrides.tsv into canonical_id -> cost_quarter.

    Args:
      tsv_path: Path to tab-separated override file (species, cost_quarter, reason).
      species_ids: Map from SPECIES_* enum name to numeric ID.
      alias_map: Map from alias SPECIES_* name to canonical SPECIES_* name.
      active_ids: Set of valid active canonical species IDs (excluding NONE and EGG).
    Returns:
      Dict mapping canonical species ID -> validated integer cost_quarter in [1..40].
    Raises:
      FileNotFoundError: If tsv_path does not exist.
      ValueError: On malformed row, unknown symbol, duplicate canonical ID, or out-of-range cost.
    """
    # Guard: missing override table must fail rather than silently dropping curation.
    if not tsv_path.is_file():
        raise FileNotFoundError(f"rank override TSV not found: {tsv_path}")

    overrides: dict[int, int] = {}
    for lineno, raw_line in enumerate(tsv_path.read_text(encoding="utf-8").splitlines(), start=1):
        line = raw_line.strip()
        if not line or line.startswith("#"):
            continue
        parts = raw_line.split("\t")
        if len(parts) < 2:
            raise ValueError(f"{tsv_path}:{lineno}: expected at least 2 tab-separated columns")
        symbol = parts[0].strip()
        cost_text = parts[1].strip()
        ctx = f"{tsv_path}:{lineno}"

        sid = _resolve_species_id(symbol, species_ids, alias_map, active_ids, ctx)
        if sid in overrides:
            raise ValueError(f"{ctx}: duplicate override for canonical species ID {sid} ('{symbol}')")
        try:
            cost = int(cost_text)
        except ValueError as exc:
            raise ValueError(f"{ctx}: invalid integer cost_quarter '{cost_text}'") from exc
        if not (COST_MIN <= cost <= COST_MAX):
            raise ValueError(f"{ctx}: cost_quarter {cost} out of range [{COST_MIN}..{COST_MAX}]")
        overrides[sid] = cost

    # Return validated canonical_id -> cost_quarter mapping.
    return overrides


def load_pre_evo_allowlist(
    tsv_path: pathlib.Path,
    species_ids: dict[str, int],
    alias_map: dict[str, str],
    active_ids: set[int],
) -> set[int]:
    """Load and strictly validate scout_pre_evo_allowlist.tsv into canonical species IDs.

    Args:
      tsv_path: Path to tab-separated allowlist file (species, reason).
      species_ids: Map from SPECIES_* enum name to numeric ID.
      alias_map: Map from alias SPECIES_* name to canonical SPECIES_* name.
      active_ids: Set of valid active canonical species IDs (excluding NONE and EGG).
    Returns:
      Set of canonical species IDs granted FLAG_PRE_EVO_EXCEPTION.
    Raises:
      FileNotFoundError: If tsv_path does not exist.
      ValueError: On malformed row, unknown symbol, or duplicate canonical ID.
    """
    # Guard: missing allowlist must fail loudly so pre-evo exceptions cannot disappear silently.
    if not tsv_path.is_file():
        raise FileNotFoundError(f"pre-evo allowlist TSV not found: {tsv_path}")

    allowlist: set[int] = set()
    for lineno, raw_line in enumerate(tsv_path.read_text(encoding="utf-8").splitlines(), start=1):
        line = raw_line.strip()
        if not line or line.startswith("#"):
            continue
        parts = raw_line.split("\t")
        symbol = parts[0].strip()
        ctx = f"{tsv_path}:{lineno}"

        sid = _resolve_species_id(symbol, species_ids, alias_map, active_ids, ctx)
        if sid in allowlist:
            raise ValueError(f"{ctx}: duplicate allowlist entry for canonical species ID {sid} ('{symbol}')")
        allowlist.add(sid)

    # Return validated set of canonical species IDs.
    return allowlist


def compute_defensive_type_score(types: tuple[str, str]) -> float:
    """Evaluate a species' defensive type matchup profile on the Gen 6+ chart.

    Args:
      types: Pair of TYPE_* symbols (mono-types repeat the primary type).
    Returns:
      Signed defensive matchup score with heavy penalties for 4x weaknesses.
    """
    def_types = (types[0],) if types[0] == types[1] else types
    score = 0.0
    for atk_type in TYPE_CHART_WEAKNESS:
        mult = 1.0
        for dt in def_types:
            if atk_type in TYPE_CHART_IMMUNE.get(dt, ()):
                mult = 0.0
                break
            if atk_type in TYPE_CHART_WEAKNESS.get(dt, ()):
                mult *= 2.0
            elif atk_type in TYPE_CHART_RESIST.get(dt, ()):
                mult *= 0.5
        if mult >= 4.0:
            score -= 18.0
        elif mult >= 2.0:
            score -= 3.5
        elif mult == 0.0:
            score += 6.0
        elif mult <= 0.25:
            score += 3.5
        elif mult <= 0.5:
            score += 2.0
    return score


def _compute_ability_score(abilities: tuple[str, ...], ability_ratings: dict[str, int]) -> float:
    """Score a species' best practical ability without flat rarity bonuses.

    Args:
      abilities: Up to three ABILITY_* symbols from species_info.h.
      ability_ratings: Map from ABILITY_* symbol to aiRating integer.
    Returns:
      Signed ability score combining aiRating, competitive trait tier, and negative penalties.
    """
    non_none = [ab for ab in abilities if ab and ab != "ABILITY_NONE"]
    # Guard: missing ability data contributes neutral 0.0.
    if not non_none:
        return 0.0

    best_rating = max(ability_ratings.get(ab, 0) for ab in non_none)
    trait_bonus = 0.0
    for ab in non_none:
        if ab in ABILITY_TRAIT_TIER_1:
            trait_bonus = max(trait_bonus, 28.0)
        elif ab in ABILITY_TRAIT_TIER_2:
            trait_bonus = max(trait_bonus, 22.0)
        elif ab in ABILITY_TRAIT_TIER_3:
            trait_bonus = max(trait_bonus, 14.0)

    # Only apply crippling penalty when every available ability is negative (e.g., Regigigas/Slaking).
    neg_penalty = -45.0 if all(ab in NEGATIVE_ABILITIES for ab in non_none) else 0.0
    return best_rating * 2.5 + trait_bonus + neg_penalty


def compute_relative_score(rec: SpeciesRecord, ability_ratings: dict[str, int]) -> float:
    """Compute a relative competitive power score without flat rarity-group bonuses.

    Args:
      rec: Extracted SpeciesRecord for one canonical species.
      ability_ratings: Map from ABILITY_* symbol to aiRating integer from abilities.h.
    Returns:
      Floating-point relative score where stronger combat profiles score higher.
    """
    # Effective BST discounts the unused weaker attacking stat so specialists outrank flat lines.
    peak_off = max(rec.base_atk, rec.base_spa)
    off_off = min(rec.base_atk, rec.base_spa)
    eff_bst = rec.base_hp + rec.base_def + rec.base_spd + rec.base_spe + peak_off + 0.35 * off_off

    # Reward concentrated offensive peaks beyond 95 so optimized spreads stay ahead of flat 600 BST.
    peak_off_bonus = max(0.0, (peak_off - 95.0) * 0.65)

    # Speed tier bonus favors decisive turn order without crushing slow Trick Room walls.
    spe = rec.base_spe
    if spe >= 130:
        speed_bonus = 28.0
    elif spe >= 110:
        speed_bonus = 20.0 + (spe - 110.0) * 0.4
    elif spe >= 95:
        speed_bonus = 11.0 + (spe - 95.0) * 0.6
    elif spe >= 80:
        speed_bonus = 4.0 + (spe - 80.0) * 0.46
    else:
        speed_bonus = max(-6.0, (spe - 80.0) * 0.08)

    # Bulk bonus approximates combined physical/special survivability.
    avg_bulk = 0.5 * (rec.base_hp * rec.base_def + rec.base_hp * rec.base_spd)
    bulk_bonus = max(-12.0, min(28.0, (avg_bulk - 6500.0) / 500.0))

    # Defensive typing, ability value, and unevolved stage penalty.
    type_score = compute_defensive_type_score(rec.types)
    ability_score = _compute_ability_score(rec.abilities, ability_ratings)
    evo_penalty = -45.0 if rec.can_evolve else 0.0

    # Combine unweighted effective BST with combat-shaping modifiers.
    return eff_bst + peak_off_bonus + speed_bonus + bulk_bonus + type_score + ability_score + evo_penalty


def map_score_to_cost(score: float) -> int:
    """Map a continuous relative score piecewise linearly into [1..40].

    Args:
      score: Relative score produced by compute_relative_score.
    Returns:
      Integer quarter-point cost clamped to [COST_MIN, COST_MAX].
    """
    bps = SCORE_TO_COST_BREAKPOINTS
    if score <= bps[0][0]:
        return COST_MIN
    if score >= bps[-1][0]:
        return COST_MAX

    for (x0, y0), (x1, y1) in zip(bps, bps[1:]):
        if x0 <= score <= x1:
            t = (score - x0) / (x1 - x0)
            return max(COST_MIN, min(COST_MAX, int(round(y0 + t * (y1 - y0)))))
    return COST_MAX


def parse_ability_ratings(cpp: str, repo_root: pathlib.Path, str_defs: list[str]) -> dict[str, int]:
    """Extract ABILITY_* -> aiRating integers from src/data/abilities.h.

    Args:
      cpp: C preprocessor binary path.
      repo_root: Path to the emerald-poketopia repository root.
      str_defs: String-macro stubs passed to the preprocessor.
    Returns:
      Dict mapping ABILITY_* symbol -> integer aiRating (default 0 when absent).
    """
    abilities_pp = run_cpp(
        cpp,
        repo_root,
        """
        #include "config/general.h"
        #include "config/battle.h"
        #include "constants/global.h"
        #include "constants/abilities.h"
        #include "constants/battle.h"
        #include "data/abilities.h"
        """,
        extra_defs=str_defs,
    )
    ratings: dict[str, int] = {}
    for sym, block in extract_designated_entries(abilities_pp, "ABILITY_"):
        match = re.search(r"\.aiRating\s*=\s*(-?\d+)", block)
        ratings[sym] = int(match.group(1)) if match else 0
    return ratings


def parse_battle_form_tables(cpp: str, repo_root: pathlib.Path) -> tuple[set[str], dict[str, set[str]]]:
    """Extract battle-only form targets and battle-form floor links from form_change_tables.h.

    Args:
      cpp: C preprocessor binary path.
      repo_root: Path to the emerald-poketopia repository root.
    Returns:
      Tuple (battle_only_targets, battle_floor_links):
        - battle_only_targets: SPECIES_* symbols entered only via battle form changes.
        - battle_floor_links: Map from BATTLE_FLOOR_CHANGE_KINDS target symbols to the
          FORM_CHANGE_END_BATTLE base symbols they revert to.
    """
    fct_pp = run_cpp(
        cpp,
        repo_root,
        """
        #include "config/general.h"
        #include "config/pokemon.h"
        #include "config/battle.h"
        #include "config/item.h"
        #include "constants/global.h"
        #include "constants/pokemon.h"
        #include "constants/species.h"
        #include "constants/items.h"
        #include "constants/moves.h"
        #include "constants/form_change_types.h"
        #include "data/pokemon/form_change_tables.h"
        """,
    )
    battle_targets: set[str] = set()
    end_battle_bases: set[str] = set()
    battle_floor_links: dict[str, set[str]] = {}
    hdr_pat = re.compile(r"\b(s[A-Za-z0-9_]+FormChangeTable)\s*\[\s*\]\s*=\s*\{")
    pos = 0
    while True:
        match = hdr_pat.search(fct_pp, pos)
        if not match:
            break
        parsed = extract_c_brace_body(fct_pp, match.end() - 1)
        if parsed is None:
            break
        body, pos = parsed
        table_bases: set[str] = set()
        table_floor_targets: set[str] = set()
        for entry_match in re.finditer(r"\{([^{}]+)\}", body):
            toks = [tok.strip() for tok in entry_match.group(1).split(",") if tok.strip()]
            if len(toks) < 2 or not toks[1].startswith("SPECIES_"):
                continue
            kind, target = toks[0], toks[1]
            if kind == "FORM_CHANGE_END_BATTLE":
                table_bases.add(target)
                end_battle_bases.add(target)
            elif kind.startswith("FORM_CHANGE_BATTLE_") or kind == "FORM_CHANGE_BEGIN_BATTLE":
                battle_targets.add(target)
                if kind in BATTLE_FLOOR_CHANGE_KINDS:
                    table_floor_targets.add(target)
        # Link Tera/switch-in targets to the base form(s) their table reverts to after battle.
        for target in table_floor_targets - table_bases:
            battle_floor_links.setdefault(target, set()).update(table_bases)

    # Exclude canonical base forms that FORM_CHANGE_END_BATTLE reverts to from battle-only sets.
    filtered_floor_links = {
        target: bases
        for target, bases in battle_floor_links.items()
        if target not in end_battle_bases and bases
    }
    return battle_targets - end_battle_bases, filtered_floor_links


def _has_real_evolutions(block: str) -> bool:
    """Return True if a preprocessed SpeciesInfo initializer lists real evolutions."""
    match = re.search(r"\.evolutions\s*=\s*(?:\([^)]*\)\s*)?\{", block)
    if not match:
        return False
    parsed = extract_c_brace_body(block, match.end() - 1)
    if parsed is None:
        return False
    evo_body, _ = parsed
    return "EVO_" in evo_body


def _is_true_field(block: str, field_name: str) -> bool:
    """Return True when a boolean SpeciesInfo field evaluates to 1/TRUE."""
    return re.search(rf"\.{re.escape(field_name)}\s*=\s*(?:1|TRUE)\b", block) is not None


def extract_species_records(
    cpp: str,
    repo_root: pathlib.Path,
    species_ids: dict[str, int],
    type_ids: dict[str, int],
    str_defs: list[str],
) -> dict[int, SpeciesRecord]:
    """Preprocess species_info.h and extract all active canonical species records.

    Args:
      cpp: C preprocessor binary path.
      repo_root: Path to the emerald-poketopia repository root.
      species_ids: Map from SPECIES_* symbol to numeric enum ID.
      type_ids: Map from TYPE_* symbol to numeric enum ID.
      str_defs: String-macro stubs passed to the preprocessor.
    Returns:
      Dict mapping canonical species_id -> SpeciesRecord (excluding NONE and EGG).
    Raises:
      ValueError: If duplicate canonical IDs appear in species_info.h.
    """
    species_pp = run_cpp(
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
        extra_defs=str_defs,
    )
    records: dict[int, SpeciesRecord] = {}
    for sym, block in extract_designated_entries(species_pp, "SPECIES_"):
        sid = species_ids.get(sym)
        if sid is None or sid <= 0 or sym == "SPECIES_EGG":
            continue
        if sid in records:
            raise ValueError(f"Duplicate canonical species ID {sid} in species_info.h: {records[sid].symbol} vs {sym}")

        def read_stat(field: str) -> int:
            fm = re.search(rf"\.{field}\s*=\s*([^,\n}}]+)", block)
            if not fm:
                return 0
            try:
                return max(0, min(255, eval_c_expr(fm.group(1), type_ids)))
            except Exception:
                return 0

        hp = read_stat("baseHP")
        if hp <= 0:
            continue

        tm = re.search(r"\.types\s*=\s*\{([^}]*)\}", block)
        t_names = re.findall(r"\b(TYPE_[A-Z0-9_]+)\b", tm.group(1)) if tm else []
        t1 = t_names[0] if len(t_names) >= 1 else "TYPE_NORMAL"
        t2 = t_names[1] if len(t_names) >= 2 else t1

        am = re.search(r"\.abilities\s*=\s*\{([^}]*)\}", block)
        ab_names = tuple(re.findall(r"\b(ABILITY_[A-Z0-9_]+)\b", am.group(1))) if am else ()

        dm = re.search(r"\.natDexNum\s*=\s*(NATIONAL_DEX_[A-Z0-9_]+)", block)
        nat_dex = dm.group(1) if dm else "NATIONAL_DEX_NONE"

        nm = re.search(r'\.speciesName\s*=\s*__STR__\("([^"]*)"\)', block)
        sp_name = nm.group(1) if nm else sym

        fct_m = re.search(r"\.formChangeTable\s*=\s*([A-Za-z0-9_]+)", block)
        fst_m = re.search(r"\.formSpeciesIdTable\s*=\s*([A-Za-z0-9_]+)", block)

        records[sid] = SpeciesRecord(
            species_id=sid,
            symbol=sym,
            nat_dex_symbol=nat_dex,
            base_hp=hp,
            base_atk=read_stat("baseAttack"),
            base_def=read_stat("baseDefense"),
            base_spa=read_stat("baseSpAttack"),
            base_spd=read_stat("baseSpDefense"),
            base_spe=read_stat("baseSpeed"),
            types=(t1, t2),
            abilities=ab_names,
            can_evolve=_has_real_evolutions(block),
            is_mega=_is_true_field(block, "isMegaEvolution"),
            is_primal=_is_true_field(block, "isPrimalReversion"),
            is_ultra_burst=_is_true_field(block, "isUltraBurst"),
            is_gigantamax=_is_true_field(block, "isGigantamax"),
            is_totem=_is_true_field(block, "isTotem"),
            is_frontier_banned=_is_true_field(block, "isFrontierBanned"),
            no_flip=_is_true_field(block, "noFlip"),
            species_name=sp_name,
            form_change_table=fct_m.group(1) if fct_m else "",
            form_species_table=fst_m.group(1) if fst_m else "",
        )

    # Return canonical ID-keyed species metadata table.
    return records


def identify_excluded_and_cosmetic_bases(
    records: dict[int, SpeciesRecord],
    battle_only_targets: set[str],
    alias_map: dict[str, str],
) -> tuple[set[int], dict[int, int]]:
    """Identify excluded forms and map Pass 2 cosmetic duplicates to their canonical base ID.

    Args:
      records: Active canonical species records keyed by species_id.
      battle_only_targets: Species symbols entered only via battle form changes.
      alias_map: Flattened alias-to-canonical species symbol mapping.
    Returns:
      Tuple (excluded_ids, cosmetic_base_by_variant):
        - excluded_ids: Canonical species IDs excluded from FINAL_STAGE and SCOUT_ELIGIBLE.
        - cosmetic_base_by_variant: Map from excluded Pass 2 duplicate ID to kept base ID.
    """
    excluded: set[int] = set()
    cosmetic_base_by_variant: dict[int, int] = {}
    canon_battle_targets = {alias_map.get(s, s) for s in battle_only_targets}
    canon_explicit = {alias_map.get(s, s) for s in EXPLICIT_EXCLUDED_SPECIES}

    # Pass 1: flag explicit battle-only / gimmick / unobtainable / non-base Plate-Memory forms.
    for sid, rec in records.items():
        if (
            rec.is_mega
            or rec.is_primal
            or rec.is_ultra_burst
            or rec.is_gigantamax
            or rec.is_totem
            or rec.symbol in canon_battle_targets
            or rec.symbol in canon_explicit
        ):
            excluded.add(sid)
            continue
        allowed_base = SINGLE_BASE_FORM_DEX.get(rec.nat_dex_symbol)
        if allowed_base is not None and rec.symbol != allowed_base:
            excluded.add(sid)

    # Pass 2: collapse identical-signature cosmetic duplicates per National Dex number,
    # keeping only the lowest canonical species ID in each equivalent group.
    # This naturally retains a single canonical out-of-battle base form for multi-color
    # families such as Minior (Pass 1 keeps FORM_CHANGE_END_BATTLE targets CORE_* and
    # excludes METEOR_* battle targets, so Pass 2 selects SPECIES_MINIOR_CORE_RED).
    groups: dict[tuple, list[int]] = {}
    for sid, rec in records.items():
        if sid in excluded or rec.nat_dex_symbol == "NATIONAL_DEX_NONE":
            continue
        sig = (
            rec.nat_dex_symbol,
            rec.types,
            (rec.base_hp, rec.base_atk, rec.base_def, rec.base_spa, rec.base_spd, rec.base_spe),
            rec.abilities,
            rec.can_evolve,
        )
        groups.setdefault(sig, []).append(sid)

    for sids in groups.values():
        if len(sids) > 1:
            sids.sort()
            # Keep index 0 (canonical base form) and exclude remaining cosmetic variants.
            base_sid = sids[0]
            for variant_sid in sids[1:]:
                excluded.add(variant_sid)
                cosmetic_base_by_variant[variant_sid] = base_sid

    return excluded, cosmetic_base_by_variant


def resolve_form_override_adjustments(
    records: dict[int, SpeciesRecord],
    species_ids: dict[str, int],
    alias_map: dict[str, str],
    overrides: dict[int, int],
    cosmetic_base_by_variant: dict[int, int],
    battle_floor_links: dict[str, set[str]],
) -> tuple[dict[int, int], dict[int, int]]:
    """Derive inherited override costs and battle-form cost floors from curated base overrides.

    Explicit entries in overrides always take precedence and are the only entries that set
    FLAG_HAS_OVERRIDE. Variants returned here inherit their cost without setting that flag so
    curated override counts stay exact.

    Args:
      records: Active canonical species records keyed by species_id.
      species_ids: Map from SPECIES_* enum name to numeric ID.
      alias_map: Flattened alias-to-canonical species symbol mapping.
      overrides: Explicit canonical_id -> cost_quarter entries from rank_overrides.tsv.
      cosmetic_base_by_variant: Pass 2 duplicate ID -> kept canonical base ID map.
      battle_floor_links: Target symbol -> END_BATTLE base symbol(s) for Tera/switch-in forms.
    Returns:
      Tuple (propagated_overrides, battle_form_floors):
        - propagated_overrides: Exact inherited cost for SINGLE_BASE_FORM_DEX variants and
          Pass 2 identical-signature cosmetic duplicates with no explicit override.
        - battle_form_floors: Minimum cost floor for Tera/switch-in targets whose base form
          has an explicit or propagated override (preserving higher auto-scores).
    """
    propagated_overrides: dict[int, int] = {}

    def lookup_sid(symbol: str) -> int | None:
        canon = alias_map.get(symbol, symbol)
        sid = species_ids.get(canon)
        return sid if sid is not None else species_ids.get(symbol)

    # Propagate explicit SINGLE_BASE_FORM_DEX overrides (e.g. Arceus Plate forms, Silvally later).
    for dex, base_sym in SINGLE_BASE_FORM_DEX.items():
        base_sid = lookup_sid(base_sym)
        if base_sid is None or base_sid not in overrides:
            continue
        base_cost = overrides[base_sid]
        for sid, rec in records.items():
            if rec.nat_dex_symbol == dex and sid != base_sid and sid not in overrides:
                propagated_overrides[sid] = base_cost

    # Propagate explicit overrides to Pass 2 identical-signature cosmetic duplicates.
    for variant_sid, base_sid in cosmetic_base_by_variant.items():
        if variant_sid not in overrides and base_sid in overrides:
            propagated_overrides[variant_sid] = overrides[base_sid]

    # Floor Tera and battle switch-in forms at their END_BATTLE base form's override cost.
    battle_form_floors: dict[int, int] = {}
    for target_sym, base_syms in battle_floor_links.items():
        target_sid = lookup_sid(target_sym)
        if target_sid is None or target_sid not in records or target_sid in overrides:
            continue
        base_costs: list[int] = []
        for base_sym in base_syms:
            base_sid = lookup_sid(base_sym)
            if base_sid is None:
                continue
            if base_sid in overrides:
                base_costs.append(overrides[base_sid])
            elif base_sid in propagated_overrides:
                base_costs.append(propagated_overrides[base_sid])
        if base_costs:
            battle_form_floors[target_sid] = max(base_costs)

    return propagated_overrides, battle_form_floors


def render_header(results: list[SpeciesRankResult]) -> str:
    """Render src/data/custom/generated_species_rank.h with unique canonical keys.

    Args:
      results: SpeciesRankResult rows sorted by species_id ascending.
    Returns:
      Complete C header source text with trailing newline.
    Raises:
      ValueError: If duplicate canonical species IDs or symbols are passed.
    """
    seen_ids: set[int] = set()
    seen_syms: set[str] = set()
    cost_lines: list[str] = []
    flag_lines: list[str] = []

    for row in results:
        # Guard: guarantee zero -Woverride-init collisions under -Werror.
        if row.species_id in seen_ids or row.symbol in seen_syms:
            raise ValueError(f"Duplicate canonical species emitted: {row.symbol} ({row.species_id})")
        seen_ids.add(row.species_id)
        seen_syms.add(row.symbol)

        cost_lines.append(f"    [{row.symbol}] = {row.cost_quarter}u,")
        flag_lines.append(f"    [{row.symbol}] = 0x{row.flags:02X}u,")

    lines = [
        "/* AUTO-GENERATED FILE — DO NOT EDIT DIRECTLY.",
        " * Generated by tools/custom_species_rank/gen_species_rank.py.",
        " * Inputs: include/constants/species.h, src/data/abilities.h,",
        " *         src/data/pokemon/species_info.h, form_change_tables.h,",
        " *         tools/custom_species_rank/rank_overrides.tsv,",
        " *         tools/custom_species_rank/scout_pre_evo_allowlist.tsv.",
        " *",
        " * Note: SPECIES_NONE (0) is zero-initialized (cost 0, flags 0).",
        " *       SPECIES_EGG equals NUM_SPECIES and is outside array bounds;",
        " *       callers must guard (species == SPECIES_NONE || species >= NUM_SPECIES).",
        " *       CUSTOM_SPECIES_RANK_FLAG_HAS_OVERRIDE marks explicit rank_overrides.tsv",
        " *       entries only; propagated Plate/Memory/cosmetic copies and Tera/switch-in",
        " *       floors inherit cost without setting that flag.",
        " */",
        "#ifndef GUARD_CUSTOM_GENERATED_SPECIES_RANK_H",
        "#define GUARD_CUSTOM_GENERATED_SPECIES_RANK_H",
        "",
        '#include "constants/species.h"',
        "",
        "#ifndef CUSTOM_SPECIES_RANK_FLAG_SCOUT_ELIGIBLE",
        "#define CUSTOM_SPECIES_RANK_FLAG_SCOUT_ELIGIBLE    (1u << 0)",
        "#endif",
        "#ifndef CUSTOM_SPECIES_RANK_FLAG_HAS_OVERRIDE",
        "#define CUSTOM_SPECIES_RANK_FLAG_HAS_OVERRIDE      (1u << 1)",
        "#endif",
        "#ifndef CUSTOM_SPECIES_RANK_FLAG_PRE_EVO_EXCEPTION",
        "#define CUSTOM_SPECIES_RANK_FLAG_PRE_EVO_EXCEPTION (1u << 2)",
        "#endif",
        "#ifndef CUSTOM_SPECIES_RANK_FLAG_FINAL_STAGE",
        "#define CUSTOM_SPECIES_RANK_FLAG_FINAL_STAGE       (1u << 3)",
        "#endif",
        "",
        "static const u8 sCustomSpeciesCostQuarter[NUM_SPECIES] =",
        "{",
        *cost_lines,
        "};",
        "",
        "static const u8 sCustomSpeciesRankFlags[NUM_SPECIES] =",
        "{",
        *flag_lines,
        "};",
        "",
        "#endif // GUARD_CUSTOM_GENERATED_SPECIES_RANK_H",
        "",
    ]
    return "\n".join(lines)


def write_atomic_if_changed(output_path: pathlib.Path, content: str) -> bool:
    """Write output atomically, skipping rewrite when bytes are identical.

    Args:
      output_path: Destination file path.
      content: Full UTF-8 text content to persist.
    Returns:
      True when output_path was created or modified; False when already up to date.
    """
    output_path.parent.mkdir(parents=True, exist_ok=True)
    if output_path.is_file() and output_path.read_text(encoding="utf-8") == content:
        return False

    tmp_path = output_path.with_suffix(f"{output_path.suffix}.tmp.{os.getpid()}")
    tmp_path.write_text(content, encoding="utf-8", newline="\n")
    os.replace(tmp_path, output_path)
    return True


def write_host_tsv(tsv_path: pathlib.Path, results: list[SpeciesRankResult]) -> None:
    """Write the optional host-side species rank TSV table.

    Args:
      tsv_path: Destination TSV path.
      results: SpeciesRankResult rows sorted by species_id ascending.
    """
    lines = ["species_id\tsymbol\tcost_quarter\ttier\tflags"]
    for row in results:
        lines.append(f"{row.species_id}\t{row.symbol}\t{row.cost_quarter}\t{row.tier}\t{row.flags}")
    write_atomic_if_changed(tsv_path, "\n".join(lines) + "\n")


def generate_ranks(repo_root: pathlib.Path) -> tuple[list[SpeciesRankResult], dict[int, SpeciesRecord], str]:
    """Run the full extraction, scoring, override, and C header rendering pipeline.

    Args:
      repo_root: Path to the emerald-poketopia repository root.
    Returns:
      Tuple (sorted rank results, species record map by canonical ID, rendered C header text).
    Raises:
      RuntimeError: If preprocessing fails or no C preprocessor is found.
      ValueError: If curated TSVs or extracted species data fail validation.
    """
    cpp = find_cpp()
    str_defs = ["-D_(x)=__STR__(x)", "-DCOMPOUND_STRING(x)=__STR__(x)", "-DITEM_NAME(x)=__STR__(x)"]

    # Step 1: Parse species/type enum IDs and canonical alias table.
    enum_pp = run_cpp(
        cpp,
        repo_root,
        """
        #include "config/general.h"
        #include "config/pokemon.h"
        #include "config/battle.h"
        #include "constants/global.h"
        #include "constants/species.h"
        #include "constants/pokemon.h"
        """,
    )
    species_ids = parse_enum_values(enum_pp, "SPECIES_")
    type_ids = parse_enum_values(enum_pp, "TYPE_")
    _, alias_map = parse_species_aliases(repo_root / "include" / "constants" / "species.h")

    # Step 2: Extract abilities, battle-only targets, floor links, and active species metadata.
    ability_ratings = parse_ability_ratings(cpp, repo_root, str_defs)
    battle_only_targets, battle_floor_links = parse_battle_form_tables(cpp, repo_root)
    records = extract_species_records(cpp, repo_root, species_ids, type_ids, str_defs)
    active_ids = set(records.keys())

    # Step 3: Load and strictly validate curated override and pre-evo allowlist TSVs.
    curated_dir = repo_root / "tools" / "custom_species_rank"
    overrides = load_rank_overrides(curated_dir / "rank_overrides.tsv", species_ids, alias_map, active_ids)
    allowlist = load_pre_evo_allowlist(curated_dir / "scout_pre_evo_allowlist.tsv", species_ids, alias_map, active_ids)

    # Step 4: Determine excluded forms, cosmetic base links, and inherited override adjustments.
    excluded_ids, cosmetic_base_by_variant = identify_excluded_and_cosmetic_bases(
        records, battle_only_targets, alias_map
    )
    propagated_overrides, battle_form_floors = resolve_form_override_adjustments(
        records, species_ids, alias_map, overrides, cosmetic_base_by_variant, battle_floor_links
    )

    # Step 5: Compute auto-scores, apply explicit/propagated overrides and floors, and pack flags.
    results: list[SpeciesRankResult] = []
    for sid in sorted(active_ids):
        rec = records[sid]
        auto_score = compute_relative_score(rec, ability_ratings)
        cost = map_score_to_cost(auto_score)
        flags = 0

        if sid in overrides:
            cost = overrides[sid]
            flags |= FLAG_HAS_OVERRIDE
        else:
            # Propagated variants and Tera/switch-in floors inherit cost without FLAG_HAS_OVERRIDE
            # so HAS_OVERRIDE strictly tracks explicit rank_overrides.tsv rows.
            if sid in propagated_overrides:
                cost = propagated_overrides[sid]
            if sid in battle_form_floors:
                cost = max(cost, battle_form_floors[sid])

        is_excluded = sid in excluded_ids
        is_final_stage = (not rec.can_evolve) and (not is_excluded)
        is_pre_evo_exc = sid in allowlist

        if is_final_stage:
            flags |= FLAG_FINAL_STAGE
        if is_pre_evo_exc:
            flags |= FLAG_PRE_EVO_EXCEPTION
        if (is_final_stage or is_pre_evo_exc) and (not is_excluded):
            flags |= FLAG_SCOUT_ELIGIBLE

        results.append(
            SpeciesRankResult(
                species_id=sid,
                symbol=rec.symbol,
                auto_score=auto_score,
                cost_quarter=cost,
                tier=cost_to_tier(cost),
                flags=flags,
            )
        )

    header_text = render_header(results)
    return results, records, header_text


def print_summary(results: list[SpeciesRankResult]) -> None:
    """Print tier distribution, override count, and Scout eligibility summary.

    Args:
      results: SpeciesRankResult rows for all active canonical species.
    """
    tier_order = [label for _, _, label in TIER_BOUNDS]
    all_tiers = Counter(r.tier for r in results)
    elig_tiers = Counter(r.tier for r in results if r.flags & FLAG_SCOUT_ELIGIBLE)
    overrides = sum(1 for r in results if r.flags & FLAG_HAS_OVERRIDE)
    pre_evos = sum(1 for r in results if r.flags & FLAG_PRE_EVO_EXCEPTION)
    finals = sum(1 for r in results if r.flags & FLAG_FINAL_STAGE)
    elig = sum(1 for r in results if r.flags & FLAG_SCOUT_ELIGIBLE)

    print(
        f"Total active species: {len(results)} | FINAL_STAGE: {finals} | "
        f"PRE_EVO_EXCEPTION: {pre_evos} | HAS_OVERRIDE: {overrides} | SCOUT_ELIGIBLE: {elig}"
    )
    print("Tier  All  ScoutEligible")
    for tier in tier_order:
        print(f"{tier:<4} {all_tiers[tier]:>4}  {elig_tiers[tier]:>13}")


def run_self_test(repo_root: pathlib.Path) -> int:
    """Execute synthetic unit checks and end-to-end repository invariants.

    Args:
      repo_root: Path to the emerald-poketopia repository root.
    Returns:
      0 when every assertion passes.
    Raises:
      AssertionError: If any ranking, TSV validation, eligibility, or determinism check fails.
    """
    import tempfile

    # Synthetic pure auto-scorer ordering checks (zero overrides involved).
    fake_ratings = {
        "ABILITY_ROUGH_SKIN": 5,
        "ABILITY_HYDRATION": 5,
        "ABILITY_UNAWARE": 8,
        "ABILITY_UNNERVE": 3,
    }

    def mk_rec(
        sid: int,
        sym: str,
        stats: tuple[int, int, int, int, int, int],
        types: tuple[str, str],
        abilities: tuple[str, ...],
        can_evolve: bool = False,
    ) -> SpeciesRecord:
        return SpeciesRecord(
            species_id=sid,
            symbol=sym,
            nat_dex_symbol=f"NATIONAL_DEX_{sid}",
            base_hp=stats[0],
            base_atk=stats[1],
            base_def=stats[2],
            base_spa=stats[3],
            base_spd=stats[4],
            base_spe=stats[5],
            types=types,
            abilities=abilities,
            can_evolve=can_evolve,
            is_mega=False,
            is_primal=False,
            is_ultra_burst=False,
            is_gigantamax=False,
            is_totem=False,
            is_frontier_banned=False,
            no_flip=False,
            species_name=sym,
            form_change_table="",
            form_species_table="",
        )

    syn_garchomp = mk_rec(1, "SYN_GARCHOMP", (108, 130, 95, 80, 85, 102), ("TYPE_DRAGON", "TYPE_GROUND"), ("ABILITY_ROUGH_SKIN",))
    syn_manaphy = mk_rec(2, "SYN_MANAPHY", (100, 100, 100, 100, 100, 100), ("TYPE_WATER", "TYPE_WATER"), ("ABILITY_HYDRATION",))
    syn_phione = mk_rec(3, "SYN_PHIONE", (80, 80, 80, 80, 80, 80), ("TYPE_WATER", "TYPE_WATER"), ("ABILITY_HYDRATION",))
    syn_cosmog = mk_rec(4, "SYN_COSMOG", (43, 29, 31, 29, 31, 37), ("TYPE_PSYCHIC", "TYPE_PSYCHIC"), ("ABILITY_UNAWARE",), can_evolve=True)
    syn_calyrex_like = mk_rec(5, "SYN_CALYREX_LIKE", (100, 80, 80, 80, 80, 80), ("TYPE_PSYCHIC", "TYPE_GRASS"), ("ABILITY_UNNERVE",))
    syn_bulk_500 = mk_rec(6, "SYN_BULK_500", (100, 80, 80, 80, 80, 80), ("TYPE_WATER", "TYPE_WATER"), ("ABILITY_UNNERVE",))

    s_gar = compute_relative_score(syn_garchomp, fake_ratings)
    s_man = compute_relative_score(syn_manaphy, fake_ratings)
    s_phi = compute_relative_score(syn_phione, fake_ratings)
    s_cos = compute_relative_score(syn_cosmog, fake_ratings)
    s_cal = compute_relative_score(syn_calyrex_like, fake_ratings)
    s_blk = compute_relative_score(syn_bulk_500, fake_ratings)
    assert s_gar > s_man > s_phi > s_cos, f"Unexpected auto-score order: {s_gar}, {s_man}, {s_phi}, {s_cos}"
    assert s_cal < s_blk, f"Expected Psychic/Grass quad-weak 500 BST ({s_cal}) < Water 500 BST ({s_blk})"

    # Strict TSV rejection checks (unknown symbol, duplicate row, out-of-range cost).
    fake_ids = {"SPECIES_FOO": 1, "SPECIES_BAR": 2, "SPECIES_FOO_ALIAS": 1}
    fake_aliases = {"SPECIES_FOO_ALIAS": "SPECIES_FOO"}
    fake_active = {1, 2}
    bad_cases = [
        ("unknown", "SPECIES_DOES_NOT_EXIST\t10\tbad\n"),
        ("duplicate", "SPECIES_FOO\t10\ta\nSPECIES_FOO_ALIAS\t11\tb\n"),
        ("cost_zero", "SPECIES_FOO\t0\tlow\n"),
        ("cost_41", "SPECIES_FOO\t41\thigh\n"),
    ]
    with tempfile.TemporaryDirectory() as tmpdir:
        tmp = pathlib.Path(tmpdir)
        for label, payload in bad_cases:
            p = tmp / f"{label}.tsv"
            p.write_text(payload, encoding="utf-8")
            try:
                load_rank_overrides(p, fake_ids, fake_aliases, fake_active)
            except ValueError:
                pass
            else:
                raise AssertionError(f"Expected ValueError for bad override case: {label}")

    # Synthetic propagation and battle-form floor checks.
    syn_silvally_base = SpeciesRecord(
        species_id=10, symbol="SPECIES_SILVALLY_NORMAL", nat_dex_symbol="NATIONAL_DEX_SILVALLY",
        base_hp=95, base_atk=95, base_def=95, base_spa=95, base_spd=95, base_spe=95,
        types=("TYPE_NORMAL", "TYPE_NORMAL"), abilities=("ABILITY_RKS_SYSTEM",),
        can_evolve=False, is_mega=False, is_primal=False, is_ultra_burst=False,
        is_gigantamax=False, is_totem=False, is_frontier_banned=False, no_flip=False,
        species_name="Silvally", form_change_table="", form_species_table="",
    )
    syn_silvally_fire = SpeciesRecord(
        species_id=11, symbol="SPECIES_SILVALLY_FIRE", nat_dex_symbol="NATIONAL_DEX_SILVALLY",
        base_hp=95, base_atk=95, base_def=95, base_spa=95, base_spd=95, base_spe=95,
        types=("TYPE_FIRE", "TYPE_FIRE"), abilities=("ABILITY_RKS_SYSTEM",),
        can_evolve=False, is_mega=False, is_primal=False, is_ultra_burst=False,
        is_gigantamax=False, is_totem=False, is_frontier_banned=False, no_flip=False,
        species_name="Silvally", form_change_table="", form_species_table="",
    )
    syn_silvally_water = SpeciesRecord(
        species_id=12, symbol="SPECIES_SILVALLY_WATER", nat_dex_symbol="NATIONAL_DEX_SILVALLY",
        base_hp=95, base_atk=95, base_def=95, base_spa=95, base_spd=95, base_spe=95,
        types=("TYPE_WATER", "TYPE_WATER"), abilities=("ABILITY_RKS_SYSTEM",),
        can_evolve=False, is_mega=False, is_primal=False, is_ultra_burst=False,
        is_gigantamax=False, is_totem=False, is_frontier_banned=False, no_flip=False,
        species_name="Silvally", form_change_table="", form_species_table="",
    )
    syn_cos_base = mk_rec(20, "SYN_COS_BASE", (60, 60, 60, 60, 60, 60), ("TYPE_NORMAL", "TYPE_NORMAL"), ())
    syn_cos_dup = mk_rec(21, "SYN_COS_DUP", (60, 60, 60, 60, 60, 60), ("TYPE_NORMAL", "TYPE_NORMAL"), ())
    syn_tera_tgt = mk_rec(22, "SYN_TERA_TGT", (60, 60, 60, 60, 60, 60), ("TYPE_NORMAL", "TYPE_NORMAL"), ())
    syn_records = {
        r.species_id: r
        for r in (syn_silvally_base, syn_silvally_fire, syn_silvally_water, syn_cos_base, syn_cos_dup, syn_tera_tgt)
    }
    syn_ids = {r.symbol: r.species_id for r in syn_records.values()}
    syn_prop, syn_floors = resolve_form_override_adjustments(
        syn_records,
        syn_ids,
        {},
        {10: 19, 12: 24, 20: 15},
        {21: 20},
        {"SYN_TERA_TGT": {"SYN_COS_BASE"}},
    )
    assert syn_prop == {11: 19, 21: 15}, f"Unexpected propagated overrides: {syn_prop}"
    assert syn_floors == {22: 15}, f"Unexpected battle form floors: {syn_floors}"

    # End-to-end real repository generation and determinism check.
    results1, records1, header1 = generate_ranks(repo_root)
    results2, _, header2 = generate_ranks(repo_root)
    assert header1 == header2, "Generated C header is not deterministic across two runs"
    assert len(results1) > 1000, f"Too few active species generated: {len(results1)}"

    by_id = {r.species_id: r for r in results1}
    cpp = find_cpp()
    enum_pp = run_cpp(
        cpp,
        repo_root,
        """
        #include "config/general.h"
        #include "config/pokemon.h"
        #include "config/battle.h"
        #include "constants/global.h"
        #include "constants/species.h"
        #include "constants/pokemon.h"
        """,
    )
    species_ids = parse_enum_values(enum_pp, "SPECIES_")
    _, alias_map = parse_species_aliases(repo_root / "include" / "constants" / "species.h")
    curated_overrides = load_rank_overrides(
        repo_root / "tools" / "custom_species_rank" / "rank_overrides.tsv",
        species_ids,
        alias_map,
        set(records1.keys()),
    )

    def get_res(sym: str) -> SpeciesRankResult:
        canon = alias_map.get(sym, sym)
        sid = species_ids.get(canon)
        if sid is None:
            sid = species_ids.get(sym)
        assert sid is not None and sid in by_id, f"Missing canonical species {canon} (from {sym})"
        return by_id[sid]

    # Verify alias-named Battle Bond lookup resolves cleanly via species_id.
    assert get_res("SPECIES_GRENINJA_BATTLE_BOND").symbol == "SPECIES_GRENINJA_BATTLE_BOND"

    # Verify FLAG_HAS_OVERRIDE matches explicit rank_overrides.tsv entries exactly.
    override_flagged = {r.species_id for r in results1 if r.flags & FLAG_HAS_OVERRIDE}
    assert override_flagged == set(curated_overrides.keys()), (
        f"FLAG_HAS_OVERRIDE mismatch: flagged={len(override_flagged)} explicit={len(curated_overrides)}"
    )

    # Verify all active species stay strictly inside [1..40].
    for r in results1:
        assert COST_MIN <= r.cost_quarter <= COST_MAX, f"Invalid cost for {r.symbol}: {r.cost_quarter}"
        assert r.tier == cost_to_tier(r.cost_quarter), f"Tier mismatch for {r.symbol}: {r.tier}"

    # Verify key relative ordering anchors.
    assert get_res("SPECIES_GARCHOMP").cost_quarter > get_res("SPECIES_MANAPHY").cost_quarter
    assert get_res("SPECIES_MANAPHY").cost_quarter > get_res("SPECIES_PHIONE").cost_quarter
    assert get_res("SPECIES_PHIONE").cost_quarter > get_res("SPECIES_COSMOG").cost_quarter
    assert get_res("SPECIES_CALYREX_SHADOW").cost_quarter > get_res("SPECIES_CALYREX").cost_quarter
    assert get_res("SPECIES_NECROZMA_ULTRA").cost_quarter > get_res("SPECIES_NECROZMA_DUSK_MANE").cost_quarter
    assert get_res("SPECIES_NECROZMA_DUSK_MANE").cost_quarter > get_res("SPECIES_NECROZMA").cost_quarter
    assert get_res("SPECIES_FLUTTER_MANE").cost_quarter > get_res("SPECIES_IRON_THORNS").cost_quarter

    # Verify Scout eligibility rules on final stages, allowlist pre-evos, weak pre-evos, battle-only, and cosmetic dups.
    for sym in ("SPECIES_GARCHOMP", "SPECIES_BUTTERFREE"):
        assert get_res(sym).flags & FLAG_SCOUT_ELIGIBLE, f"Expected eligible: {sym}"
        assert get_res(sym).flags & FLAG_FINAL_STAGE, f"Expected FINAL_STAGE: {sym}"

    for sym in ("SPECIES_PIKACHU", "SPECIES_HAPPINY", "SPECIES_CHANSEY", "SPECIES_PORYGON2"):
        r = get_res(sym)
        assert r.flags & FLAG_SCOUT_ELIGIBLE, f"Expected eligible allowlist pre-evo: {sym}"
        assert r.flags & FLAG_PRE_EVO_EXCEPTION, f"Expected PRE_EVO_EXCEPTION: {sym}"

    for sym in ("SPECIES_CATERPIE", "SPECIES_COSMOG"):
        assert not (get_res(sym).flags & FLAG_SCOUT_ELIGIBLE), f"Expected ineligible weak pre-evo: {sym}"

    for sym in (
        "SPECIES_RAYQUAZA_MEGA",
        "SPECIES_NECROZMA_ULTRA",
        "SPECIES_GROUDON_PRIMAL",
        "SPECIES_ETERNATUS_ETERNAMAX",
        "SPECIES_CHARIZARD_GMAX",
    ):
        assert not (get_res(sym).flags & FLAG_SCOUT_ELIGIBLE), f"Expected ineligible battle-only form: {sym}"

    # Cosmetic duplicates: base form eligible, variant forms excluded.
    assert get_res("SPECIES_ARCEUS_NORMAL").flags & FLAG_SCOUT_ELIGIBLE
    assert not (get_res("SPECIES_ARCEUS_FIRE").flags & FLAG_SCOUT_ELIGIBLE)
    assert get_res("SPECIES_VIVILLON_ICY_SNOW").flags & FLAG_SCOUT_ELIGIBLE
    assert not (get_res("SPECIES_VIVILLON_POLAR").flags & FLAG_SCOUT_ELIGIBLE)
    assert get_res("SPECIES_UNOWN").flags & FLAG_SCOUT_ELIGIBLE
    assert not (get_res("SPECIES_UNOWN_B").flags & FLAG_SCOUT_ELIGIBLE)
    assert get_res("SPECIES_FURFROU_NATURAL").flags & FLAG_SCOUT_ELIGIBLE
    assert not (get_res("SPECIES_FURFROU_HEART").flags & FLAG_SCOUT_ELIGIBLE)

    # Propagated override and battle-form floor regressions.
    arceus_base = get_res("SPECIES_ARCEUS_NORMAL")
    assert arceus_base.cost_quarter == 38 and arceus_base.tier == "EX"
    for sym in ("SPECIES_ARCEUS_FAIRY", "SPECIES_ARCEUS_GHOST"):
        r = get_res(sym)
        assert r.cost_quarter == arceus_base.cost_quarter and r.tier == "EX", f"Unexpected Arceus form rank: {r}"
        assert not (r.flags & FLAG_HAS_OVERRIDE), f"Propagated form must not set FLAG_HAS_OVERRIDE: {sym}"
    arceus_rows = [r for r in results1 if records1[r.species_id].nat_dex_symbol == "NATIONAL_DEX_ARCEUS"]
    assert len(arceus_rows) == 18, f"Expected 18 Arceus forms, found {len(arceus_rows)}"
    bad_arceus = [r.symbol for r in arceus_rows if r.cost_quarter != 38 or r.tier != "EX"]
    assert not bad_arceus, f"Arceus Plate forms drifted from base override: {bad_arceus}"

    unown_base = get_res("SPECIES_UNOWN")
    assert unown_base.cost_quarter == 1 and unown_base.tier == "F"
    assert get_res("SPECIES_UNOWN_B").cost_quarter == unown_base.cost_quarter
    assert get_res("SPECIES_UNOWN_B").tier == "F"
    unown_rows = [r for r in results1 if records1[r.species_id].nat_dex_symbol == "NATIONAL_DEX_UNOWN"]
    bad_unown = [r.symbol for r in unown_rows if r.cost_quarter != 1 or r.tier != "F"]
    assert not bad_unown, f"Unown cosmetic variants drifted from base override: {bad_unown}"

    magearna_base = get_res("SPECIES_MAGEARNA")
    assert magearna_base.cost_quarter == 26 and magearna_base.tier == "S"
    magearna_orig = get_res("SPECIES_MAGEARNA_ORIGINAL")
    assert magearna_orig.cost_quarter == magearna_base.cost_quarter and magearna_orig.tier == "S"
    assert not (magearna_orig.flags & FLAG_SCOUT_ELIGIBLE)

    for base_sym, tera_sym in (
        ("SPECIES_OGERPON_TEAL", "SPECIES_OGERPON_TEAL_TERA"),
        ("SPECIES_OGERPON_WELLSPRING", "SPECIES_OGERPON_WELLSPRING_TERA"),
        ("SPECIES_OGERPON_HEARTHFLAME", "SPECIES_OGERPON_HEARTHFLAME_TERA"),
        ("SPECIES_OGERPON_CORNERSTONE", "SPECIES_OGERPON_CORNERSTONE_TERA"),
        ("SPECIES_TERAPAGOS_NORMAL", "SPECIES_TERAPAGOS_TERASTAL"),
        ("SPECIES_TERAPAGOS_NORMAL", "SPECIES_TERAPAGOS_STELLAR"),
    ):
        b_res = get_res(base_sym)
        t_res = get_res(tera_sym)
        assert t_res.cost_quarter >= b_res.cost_quarter, (
            f"Battle form {tera_sym} ({t_res.cost_quarter}) scored below base {base_sym} ({b_res.cost_quarter})"
        )

    # Verify flag macros emitted into the generated header are #ifndef-guarded.
    for macro in (
        "CUSTOM_SPECIES_RANK_FLAG_SCOUT_ELIGIBLE",
        "CUSTOM_SPECIES_RANK_FLAG_HAS_OVERRIDE",
        "CUSTOM_SPECIES_RANK_FLAG_PRE_EVO_EXCEPTION",
        "CUSTOM_SPECIES_RANK_FLAG_FINAL_STAGE",
    ):
        assert f"#ifndef {macro}\n#define {macro}" in header1, f"Missing #ifndef guard for {macro}"

    # Minior regression: exactly one canonical out-of-battle form (CORE_RED) is eligible.
    minior_rows = [r for r in results1 if records1[r.species_id].nat_dex_symbol == "NATIONAL_DEX_MINIOR"]
    minior_eligible = [r.symbol for r in minior_rows if r.flags & FLAG_SCOUT_ELIGIBLE]
    minior_finals = [r.symbol for r in minior_rows if r.flags & FLAG_FINAL_STAGE]
    assert len(minior_rows) == 14, f"Expected 14 Minior forms, found {len(minior_rows)}"
    assert minior_eligible == ["SPECIES_MINIOR_CORE_RED"], f"Unexpected eligible Minior forms: {minior_eligible}"
    assert minior_finals == ["SPECIES_MINIOR_CORE_RED"], f"Unexpected final-stage Minior forms: {minior_finals}"

    # Per-dex coverage regression: every National Dex with a non-gimmick, non-explicitly-excluded
    # final form (ignoring Mega/Primal/Ultra/G-Max/Totem/event variants of evolving species such
    # as Pikachu, Eevee, Meowth, Pichu, and Duraludon) has >= 1 eligible final-stage form.
    dex_has_non_evo: set[str] = set()
    dex_has_eligible: set[str] = set()
    canon_explicit = {alias_map.get(s, s) for s in EXPLICIT_EXCLUDED_SPECIES}
    for r in results1:
        rec = records1[r.species_id]
        dex = rec.nat_dex_symbol
        if dex == "NATIONAL_DEX_NONE":
            continue
        is_special_variant = (
            rec.is_mega
            or rec.is_primal
            or rec.is_ultra_burst
            or rec.is_gigantamax
            or rec.is_totem
            or rec.symbol in canon_explicit
        )
        if not rec.can_evolve and not is_special_variant:
            dex_has_non_evo.add(dex)
        if (r.flags & FLAG_FINAL_STAGE) and (r.flags & FLAG_SCOUT_ELIGIBLE):
            dex_has_eligible.add(dex)
    uncovered_dex = sorted(dex_has_non_evo - dex_has_eligible)
    assert not uncovered_dex, f"Non-unevolved National Dex entries with zero eligible final-stage forms: {uncovered_dex}"

    # Verify all 92 curated Scout catalog species in curated_scout_sets.tsv are SCOUT_ELIGIBLE.
    curated_path = repo_root / "tools" / "custom_scout" / "curated_scout_sets.tsv"
    assert curated_path.is_file(), f"Missing curated Scout sets TSV: {curated_path}"
    scout_species: list[str] = []
    for lineno, raw_line in enumerate(curated_path.read_text(encoding="utf-8").splitlines(), start=1):
        line = raw_line.strip()
        if not line or line.startswith("#"):
            continue
        col0 = raw_line.split("\t", 1)[0].strip()
        if lineno == 1 and col0 == "species":
            continue
        scout_species.append(col0)
    assert len(scout_species) == 92, f"Expected 92 curated Scout catalog species, found {len(scout_species)}"
    ineligible_scout = [sym for sym in scout_species if not (get_res(sym).flags & FLAG_SCOUT_ELIGIBLE)]
    assert not ineligible_scout, f"Curated Scout catalog species missing SCOUT_ELIGIBLE: {ineligible_scout}"

    # Verify no duplicate designated initializer keys appear in rendered header.
    init_keys = re.findall(r"\[(SPECIES_[A-Z0-9_]+)\]\s*=", header1)
    assert len(init_keys) == 2 * len(results1), f"Expected {2 * len(results1)} initializers, got {len(init_keys)}"
    assert len(set(init_keys)) == len(results1), "Duplicate canonical species initializer detected"
    assert "SPECIES_EGG" not in init_keys, "SPECIES_EGG must not appear in [NUM_SPECIES] table"

    print(f"SELF-TEST OK: {len(results1)} active species, {len(scout_species)} Scout catalog species verified.")
    return 0


def main() -> int:
    """Parse CLI arguments and run generation or self-test mode.

    Returns:
      0 on success.
    """
    parser = argparse.ArgumentParser(description="Generate relative species rank band ROM tables.")
    parser.add_argument("--repo-root", type=pathlib.Path, default=pathlib.Path("."))
    parser.add_argument("--output", type=pathlib.Path, default=pathlib.Path("src/data/custom/generated_species_rank.h"))
    parser.add_argument("--out-tsv", type=pathlib.Path, default=None)
    parser.add_argument("--print-summary", action="store_true")
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()

    if args.self_test:
        return run_self_test(args.repo_root)

    results, _, header_text = generate_ranks(args.repo_root)
    write_atomic_if_changed(args.output, header_text)
    if args.out_tsv is not None:
        write_host_tsv(args.out_tsv, results)
    if args.print_summary:
        print_summary(results)
    return 0


if __name__ == "__main__":
    sys.exit(main())

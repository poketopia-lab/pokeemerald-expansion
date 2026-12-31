#!/usr/bin/env python3
"""Generate the 675-species ROM Scout catalog and precomputed Direct sort tables.

Inputs:
  - Phase A-1 species ranks and Scout eligibility via tools/custom_species_rank/gen_species_rank.py
  - Curated 92 battle-ready sets from tools/custom_scout/curated_scout_sets.tsv
  - Move metadata from src/data/moves_info.h (preprocessed via C preprocessor)
  - All-gen learnable moves from tools/learnset_helpers/porymoves_files/*.json
    via tools/custom_move_editor/gen_learnables.py
  - Gen 9 level-up learnsets from src/data/pokemon/level_up_learnsets/gen_9.h
  - Exact TYPE_* enum values from include/constants/pokemon.h

Outputs:
  - src/data/custom/generated_scout_catalog.h (gitignored, built via Makefile):
      #define CUSTOM_SCOUT_GENERATED_COUNT <N>u
      static const struct CustomScoutEntry sScoutCatalog[CUSTOM_SCOUT_GENERATED_COUNT]
      static const u16 sScoutDirectSortOrder[CUSTOM_MGBA_SCOUT_SORT_COUNT][CUSTOM_SCOUT_GENERATED_COUNT]
"""

from __future__ import annotations

import argparse
from collections import Counter
from dataclasses import dataclass
import pathlib
import re
import sys

SCRIPT_DIR = pathlib.Path(__file__).resolve().parent
TOOLS_DIR = SCRIPT_DIR.parent
sys.path.insert(0, str(TOOLS_DIR / "custom_species_rank"))
sys.path.insert(0, str(TOOLS_DIR / "custom_move_editor"))

import gen_learnables as gl
import gen_species_rank as gsr

EXPECTED_CURATED_COUNT = 95
MIN_EXPECTED_ELIGIBLE_COUNT = 1100
MAX_STAT_POINTS = 32
MAX_TOTAL_POINTS = 66
MAX_MOVES = 4

# Rank-tier (macro F..EX or 16-tier F..EX) -> (CustomScoutRarity enum symbol, numeric rarity / requiredTier).
TIER_TO_SCOUT_RARITY: dict[str, tuple[str, int]] = {
    "F": ("CUSTOM_SCOUT_RARITY_N", 0),
    "E": ("CUSTOM_SCOUT_RARITY_N", 0),
    "D": ("CUSTOM_SCOUT_RARITY_N", 0),
    "C": ("CUSTOM_SCOUT_RARITY_N", 0),
    "B": ("CUSTOM_SCOUT_RARITY_R", 1),
    "A": ("CUSTOM_SCOUT_RARITY_SR", 2),
    "S": ("CUSTOM_SCOUT_RARITY_SR", 2),
    "SS": ("CUSTOM_SCOUT_RARITY_UR", 3),
    "EX": ("CUSTOM_SCOUT_RARITY_UR", 3),
}

# Preferred utility/support candidates for synthesized slot 3 (priority order).
UTILITY_MOVE_PRIORITY: tuple[str, ...] = (
    "MOVE_PROTECT",
    "MOVE_RECOVER",
    "MOVE_ROOST",
    "MOVE_TAILWIND",
    "MOVE_TRICK_ROOM",
    "MOVE_WILL_O_WISP",
    "MOVE_THUNDER_WAVE",
    "MOVE_SWORDS_DANCE",
    "MOVE_NASTY_PLOT",
    "MOVE_CALM_MIND",
    "MOVE_DRAGON_DANCE",
    "MOVE_QUIVER_DANCE",
    "MOVE_U_TURN",
    "MOVE_VOLT_SWITCH",
    "MOVE_FLIP_TURN",
    "MOVE_FAKE_OUT",
    "MOVE_KNOCK_OFF",
    "MOVE_SPORE",
    "MOVE_ENCORE",
    "MOVE_TAUNT",
)

# Self-KO, recharge, joke, obsolete, or passive-wait moves excluded from auto-synthesis.
BANNED_SYNTH_MOVES: frozenset[str] = frozenset({
    "MOVE_NONE",
    "MOVE_EXPLOSION",
    "MOVE_SELF_DESTRUCT",
    "MOVE_MISTY_EXPLOSION",
    "MOVE_FINAL_GAMBIT",
    "MOVE_MEMENTO",
    "MOVE_HEALING_WISH",
    "MOVE_LUNAR_DANCE",
    "MOVE_HYPER_BEAM",
    "MOVE_GIGA_IMPACT",
    "MOVE_FRENZY_PLANT",
    "MOVE_BLAST_BURN",
    "MOVE_HYDRO_CANNON",
    "MOVE_ROAR_OF_TIME",
    "MOVE_ROCK_WRECKER",
    "MOVE_PRISMATIC_LASER",
    "MOVE_METEOR_ASSAULT",
    "MOVE_ETERNABEAM",
    "MOVE_SPLASH",
    "MOVE_STRUGGLE",
    "MOVE_FOCUS_PUNCH",
    "MOVE_RETURN",
    "MOVE_FRUSTRATION",
    "MOVE_HIDDEN_POWER",
    "MOVE_LAST_RESORT",
    "MOVE_SYNCHRONOISE",
    "MOVE_DREAM_EATER",
    "MOVE_SNORE",
    "MOVE_BELCH",
    "MOVE_SPIT_UP",
    "MOVE_STEEL_BEAM",
    "MOVE_STEEL_ROLLER",
    "MOVE_MIND_BLOWN",
    "MOVE_CHLOROBLAST",
    "MOVE_BURN_UP",
    "MOVE_DOUBLE_SHOCK",
    "MOVE_THRASH",
    "MOVE_PETAL_DANCE",
    "MOVE_UPROAR",
    "MOVE_BIDE",
    "MOVE_CELEBRATE",
    "MOVE_HOLD_HANDS",
    "MOVE_HAPPY_HOUR",
    "MOVE_TELEPORT",
    "MOVE_METRONOME",
    "MOVE_ASSIST",
    "MOVE_COPYCAT",
    "MOVE_ME_FIRST",
    "MOVE_NATURAL_GIFT",
    "MOVE_BESTOW",
    "MOVE_PRESENT",
    "MOVE_TRUMP_CARD",
    "MOVE_WRING_OUT",
    "MOVE_CRUSH_GRIP",
    "MOVE_FLAIL",
    "MOVE_REVERSAL",
    "MOVE_FUTURE_SIGHT",
    "MOVE_DOOM_DESIRE",
    "MOVE_COUNTER",
    "MOVE_MIRROR_COAT",
    "MOVE_METAL_BURST",
    "MOVE_COMEUPPANCE",
})

# Two-turn charge/semi-invulnerable moves avoided unless a species has no other legal attack.
TWO_TURN_SYNTH_MOVES: frozenset[str] = frozenset({
    "MOVE_SOLAR_BEAM",
    "MOVE_SOLAR_BLADE",
    "MOVE_SKULL_BASH",
    "MOVE_SKY_ATTACK",
    "MOVE_METEOR_BEAM",
    "MOVE_FLY",
    "MOVE_DIG",
    "MOVE_BOUNCE",
    "MOVE_DIVE",
    "MOVE_PHANTOM_FORCE",
    "MOVE_SHADOW_FORCE",
    "MOVE_FREEZE_SHOCK",
    "MOVE_ICE_BURN",
    "MOVE_RAZOR_WIND",
})

# Lock-in rampage moves penalized unless used as STAB by a physical attacker.
LOCK_IN_SYNTH_MOVES: frozenset[str] = frozenset({
    "MOVE_OUTRAGE",
    "MOVE_RAGING_FURY",
})

# Moves strictly forbidden in synthesized (non-curated) sets (verified in --self-test).
FORBIDDEN_SYNTH_REGRESSION_MOVES: tuple[str, ...] = (
    "MOVE_STEEL_ROLLER",
    "MOVE_THRASH",
    "MOVE_PETAL_DANCE",
    "MOVE_UPROAR",
    "MOVE_BURN_UP",
    "MOVE_DOUBLE_SHOCK",
)

BANNED_SYNTH_EFFECTS: frozenset[str] = frozenset({
    "EFFECT_EXPLOSION",
    "EFFECT_MISTY_EXPLOSION",
    "EFFECT_RECHARGE",
    "EFFECT_SOLAR_BEAM",
    "EFFECT_TWO_TURNS_ATTACK",
    "EFFECT_SEMI_INVULNERABLE",
    "EFFECT_FLY",
    "EFFECT_SKULL_BASH",
    "EFFECT_RAZOR_WIND",
    "EFFECT_SKY_ATTACK",
    "EFFECT_FOCUS_PUNCH",
    "EFFECT_MEMENTO",
    "EFFECT_FINAL_GAMBIT",
    "EFFECT_HEALING_WISH",
    "EFFECT_BIDE",
})

# Special gimmick/minimal species whose synthesized movesets stay strictly iconic.
SPECIAL_MINIMAL_SETS: dict[str, tuple[str, str, str, str]] = {
    "SPECIES_DITTO": ("MOVE_TRANSFORM", "MOVE_NONE", "MOVE_NONE", "MOVE_NONE"),
    "SPECIES_UNOWN": ("MOVE_HIDDEN_POWER", "MOVE_NONE", "MOVE_NONE", "MOVE_NONE"),
    "SPECIES_SMEARGLE": ("MOVE_SKETCH", "MOVE_NONE", "MOVE_NONE", "MOVE_NONE"),
}

SPECIAL_PREFERRED_LISTS: dict[str, tuple[str, ...]] = {
    "SPECIES_WOBBUFFET": (
        "MOVE_COUNTER",
        "MOVE_MIRROR_COAT",
        "MOVE_ENCORE",
        "MOVE_DESTINY_BOND",
        "MOVE_SAFEGUARD",
        "MOVE_AMNESIA",
    ),
    "SPECIES_PYUKUMUKU": (
        "MOVE_RECOVER",
        "MOVE_PROTECT",
        "MOVE_TOXIC",
        "MOVE_TAUNT",
        "MOVE_COUNTER",
        "MOVE_MIRROR_COAT",
        "MOVE_HELPING_HAND",
        "MOVE_PAIN_SPLIT",
    ),
}

STR_DEFS = [
    "-D_(x)=__STR__(x)",
    "-DCOMPOUND_STRING(x)=__STR__(x)",
    "-DITEM_NAME(x)=__STR__(x)",
]


@dataclass(frozen=True)
class MoveMeta:
    """Extracted metadata for one MOVE_* constant from src/data/moves_info.h."""

    symbol: str
    power: int
    move_type: str
    accuracy: int
    category: str
    priority: int
    effect: str


@dataclass(frozen=True)
class CuratedSet:
    """One hand-authored Scout moveset/EV/trait entry from curated_scout_sets.tsv."""

    species_raw: str
    ability_slot: int
    nature: str
    tera_type: str
    iv_speed_zero: bool
    points: tuple[int, int, int, int, int, int]
    moves: tuple[str, str, str, str]


@dataclass(frozen=True)
class CatalogEntry:
    """Resolved Scout catalog row ready for C header emission and sort table generation."""

    catalog_index: int
    species_id: int
    species: str
    cost_quarter: int
    tier: str
    rarity_sym: str
    rarity_num: int
    required_tier: int
    type1: str
    ability_slot: int
    nature: str
    tera_type: str
    iv_speed_zero: bool
    points: tuple[int, int, int, int, int, int]
    moves: tuple[str, str, str, str]


def _parse_bool_flag(raw: str, ctx: str) -> bool:
    """Parse a TRUE/FALSE or 1/0 boolean token strictly.

    Args:
      raw: Raw TSV cell text.
      ctx: File/line context for error messages.
    Returns:
      Parsed boolean value.
    Raises:
      ValueError: If raw is not a recognized boolean token.
    """
    token = raw.strip().upper()
    # Accept both C boolean macros and numeric flags.
    if token in ("TRUE", "1"):
        return True
    if token in ("FALSE", "0"):
        return False
    raise ValueError(f"{ctx}: invalid boolean flag '{raw}'")


def load_curated_sets(
    tsv_path: pathlib.Path,
    species_ids: dict[str, int],
    alias_map: dict[str, str],
) -> dict[int, CuratedSet]:
    """Load and validate curated_scout_sets.tsv keyed by canonical species ID.

    Args:
      tsv_path: Path to curated_scout_sets.tsv.
      species_ids: Map from SPECIES_* symbol to numeric ID.
      alias_map: Map from alias SPECIES_* symbol to canonical SPECIES_* symbol.
    Returns:
      Mapping from canonical species_id -> CuratedSet.
    Raises:
      FileNotFoundError: If tsv_path does not exist.
      ValueError: On malformed rows, duplicate canonical species, or invalid EV/move constraints.
    """
    # Guard: missing curated TSV must fail loudly instead of silently synthesizing replacements.
    if not tsv_path.is_file():
        raise FileNotFoundError(f"curated scout TSV not found: {tsv_path}")

    curated: dict[int, CuratedSet] = {}
    for lineno, raw_line in enumerate(tsv_path.read_text(encoding="utf-8").splitlines(), start=1):
        line = raw_line.strip()
        if not line or line.startswith("#"):
            continue
        parts = raw_line.split("\t")
        if lineno == 1 and parts[0].strip() == "species":
            continue
        ctx = f"{tsv_path}:{lineno}"
        if len(parts) != 15:
            raise ValueError(f"{ctx}: expected 15 tab-separated columns, got {len(parts)}")

        sp_raw = parts[0].strip()
        canon = alias_map.get(sp_raw, sp_raw)
        sid = species_ids.get(canon)
        if sid is None:
            sid = species_ids.get(sp_raw)
        if sid is None or sid <= 0:
            raise ValueError(f"{ctx}: unknown species '{sp_raw}'")
        if sid in curated:
            raise ValueError(f"{ctx}: duplicate curated species '{sp_raw}' (id={sid})")

        ability_slot = int(parts[1].strip())
        if not (0 <= ability_slot <= 2):
            raise ValueError(f"{ctx}: ability_slot {ability_slot} out of [0..2]")

        nature = parts[2].strip()
        tera_type = parts[3].strip()
        iv_speed_zero = _parse_bool_flag(parts[4], ctx)
        pts = tuple(int(parts[5 + i].strip()) for i in range(6))
        if any(p < 0 or p > MAX_STAT_POINTS for p in pts):
            raise ValueError(f"{ctx}: stat points out of [0..{MAX_STAT_POINTS}]: {pts}")
        if sum(pts) > MAX_TOTAL_POINTS:
            raise ValueError(f"{ctx}: stat point sum {sum(pts)} exceeds {MAX_TOTAL_POINTS}")

        moves = tuple(parts[11 + i].strip() for i in range(MAX_MOVES))
        if moves[0] == "MOVE_NONE":
            raise ValueError(f"{ctx}: move1 cannot be MOVE_NONE")
        non_none = [m for m in moves if m != "MOVE_NONE"]
        if len(set(non_none)) != len(non_none):
            raise ValueError(f"{ctx}: duplicate moves in {moves}")

        curated[sid] = CuratedSet(
            species_raw=sp_raw,
            ability_slot=ability_slot,
            nature=nature,
            tera_type=tera_type,
            iv_speed_zero=iv_speed_zero,
            points=pts,  # type: ignore[arg-type]
            moves=moves,  # type: ignore[arg-type]
        )

    # Return canonical species_id -> CuratedSet map.
    return curated


def parse_moves_metadata(
    cpp: str,
    repo_root: pathlib.Path,
    type_ids: dict[str, int],
) -> dict[str, MoveMeta]:
    """Preprocess src/data/moves_info.h and extract competitive synthesis metadata.

    Args:
      cpp: C preprocessor binary path.
      repo_root: Repository root path.
      type_ids: Map from TYPE_* enum symbol to numeric value.
    Returns:
      Mapping from MOVE_* symbol -> MoveMeta.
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

    def read_int(block: str, field: str, default: int = 0) -> int:
        m = re.search(rf"\.{field}\s*=\s*([^,\n}}]+)", block)
        if not m:
            return default
        try:
            return int(gsr.eval_c_expr(m.group(1), type_ids))
        except Exception:
            return default

    meta_by_move: dict[str, MoveMeta] = {}
    for sym, block in gsr.extract_designated_entries(moves_pp, "MOVE_"):
        tm = re.search(r"\.type\s*=\s*(TYPE_[A-Z0-9_]+)", block)
        cm = re.search(r"\.category\s*=\s*(DAMAGE_CATEGORY_[A-Z]+)", block)
        em = re.search(r"\.effect\s*=\s*(EFFECT_[A-Z0-9_]+)", block)
        meta_by_move[sym] = MoveMeta(
            symbol=sym,
            power=read_int(block, "power", 0),
            move_type=tm.group(1) if tm else "TYPE_NORMAL",
            accuracy=read_int(block, "accuracy", 0),
            category=cm.group(1) if cm else "DAMAGE_CATEGORY_STATUS",
            priority=read_int(block, "priority", 0),
            effect=em.group(1) if em else "EFFECT_HIT",
        )

    # Return move symbol -> extracted metadata mapping.
    return meta_by_move


def parse_gen9_level_up_learnsets(repo_root: pathlib.Path) -> dict[str, list[str]]:
    """Parse static LevelUpMove arrays from src/data/pokemon/level_up_learnsets/gen_9.h.

    Args:
      repo_root: Repository root path.
    Returns:
      Mapping from C array symbol (e.g. 'sBulbasaurLevelUpLearnset') -> MOVE_* list.
    Raises:
      FileNotFoundError: If gen_9.h does not exist.
    """
    gen9_path = repo_root / "src" / "data" / "pokemon" / "level_up_learnsets" / "gen_9.h"
    # Guard: fail loudly if Gen 9 level-up source file is absent.
    if not gen9_path.is_file():
        raise FileNotFoundError(f"gen_9 level-up learnsets not found: {gen9_path}")

    text = gen9_path.read_text(encoding="utf-8")
    learnsets: dict[str, list[str]] = {}
    pat = re.compile(
        r"static const struct LevelUpMove\s+(s[A-Za-z0-9_]+LevelUpLearnset)\s*\[\]\s*=\s*\{(.*?)\};",
        re.DOTALL,
    )
    for match in pat.finditer(text):
        moves = re.findall(r"LEVEL_UP_MOVE\([^,]+,\s*(MOVE_[A-Z0-9_]+)\)", match.group(2))
        learnsets[match.group(1)] = moves

    # Return array symbol -> ordered MOVE_* list.
    return learnsets


def parse_species_level_up_symbols(cpp: str, repo_root: pathlib.Path) -> dict[str, str]:
    """Map canonical SPECIES_* symbols to their declared .levelUpLearnset array names.

    Args:
      cpp: C preprocessor binary path.
      repo_root: Repository root path.
    Returns:
      Mapping from SPECIES_* symbol -> C array symbol name.
    """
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
    symbol_map: dict[str, str] = {}
    for sym, block in gsr.extract_designated_entries(species_pp, "SPECIES_"):
        lm = re.search(r"\.levelUpLearnset\s*=\s*([A-Za-z0-9_]+)", block)
        if lm:
            symbol_map[sym] = lm.group(1)

    # Return species -> level-up array symbol lookup.
    return symbol_map


def choose_best_ability_slot(
    abilities: tuple[str, ...],
    ability_ratings: dict[str, int],
) -> int:
    """Pick the strongest legal ability slot [0..2], avoiding negative abilities when possible.

    Args:
      abilities: Up to three ABILITY_* symbols from SpeciesRecord.
      ability_ratings: Map from ABILITY_* symbol to aiRating integer.
    Returns:
      Selected ability slot index in [0..2] (0 if no non-NONE slot exists).
    """
    candidates: list[tuple[int, int, int, int, int]] = []
    for slot, ab in enumerate(abilities[:3]):
        if not ab or ab == "ABILITY_NONE":
            continue
        non_negative = 0 if ab in gsr.NEGATIVE_ABILITIES else 1
        if ab in gsr.ABILITY_TRAIT_TIER_1:
            trait_tier = 3
        elif ab in gsr.ABILITY_TRAIT_TIER_2:
            trait_tier = 2
        elif ab in gsr.ABILITY_TRAIT_TIER_3:
            trait_tier = 1
        else:
            trait_tier = 0
        rating = ability_ratings.get(ab, 0)
        # Sort descending on quality, ascending on slot for deterministic tie-breaks.
        candidates.append((-non_negative, -trait_tier, -rating, slot, slot))

    # Guard: fallback cleanly to slot 0 when species metadata omits abilities.
    if not candidates:
        return 0
    candidates.sort()
    return candidates[0][4]


def collect_species_learnable_pool(
    rec: gsr.SpeciesRecord,
    alias_map: dict[str, str],
    porymoves_merged: dict[str, dict[str, int]],
    porymoves_by_natdex: dict[str, set[str]],
    species_level_sym: dict[str, str],
    gen9_level_sets: dict[str, list[str]],
    move_order: dict[str, int],
) -> set[str]:
    """Assemble all legal moves for a species from porymoves, gen_9 level-up, and natDex fallback.

    Args:
      rec: SpeciesRecord for one canonical eligible species.
      alias_map: Flattened species alias map from species.h.
      porymoves_merged: Canonical species -> {move: source_mask} from gen_learnables.
      porymoves_by_natdex: Union of porymoves MOVE_* sets keyed by NATIONAL_DEX_*.
      species_level_sym: SPECIES_* -> levelUpLearnset array symbol.
      gen9_level_sets: Array symbol -> ordered MOVE_* list from gen_9.h.
      move_order: Valid standard MOVE_* symbols before MOVES_COUNT_GEN9.
    Returns:
      Set of valid MOVE_* symbols legal for the species.
    """
    canon = alias_map.get(rec.symbol, rec.symbol)
    pool: set[str] = set()

    # Layer 1: Direct porymoves history across all generations.
    pm_direct = porymoves_merged.get(rec.symbol) or porymoves_merged.get(canon)
    if pm_direct:
        pool.update(pm_direct.keys())

    # Layer 2: Gen 9 level-up learnset referenced by species_info.h.
    lvl_sym = species_level_sym.get(rec.symbol) or species_level_sym.get(canon)
    if lvl_sym and lvl_sym in gen9_level_sets:
        for mv in gen9_level_sets[lvl_sym]:
            if mv in move_order:
                pool.add(mv)

    # Layer 3: Same-natDexNum porymoves union fallback for form variants missing direct porymoves data.
    if not pm_direct and rec.nat_dex_symbol != "NATIONAL_DEX_NONE":
        pool.update(porymoves_by_natdex.get(rec.nat_dex_symbol, ()))

    # Return deduplicated legal standard move set.
    return pool


def _score_attack_move(
    meta: MoveMeta,
    pref_cat: str,
    stab_types: tuple[str, str],
) -> tuple[float, int, str]:
    """Score an attacking move for deterministic slot selection.

    Args:
      meta: Extracted MoveMeta record.
      pref_cat: Preferred damage category ('DAMAGE_CATEGORY_PHYSICAL' or 'SPECIAL').
      stab_types: Species (type1, type2) tuple used to exempt STAB physical lock-ins.
    Returns:
      Sortable tuple (score, priority, symbol) for direct comparison.
    """
    acc = meta.accuracy if meta.accuracy > 0 else 100
    eff = meta.power * (acc / 100.0)
    # Strongly prefer moves matching the species' higher attacking stat.
    cat_mult = 1.0 if meta.category == pref_cat else 0.35
    prio_bonus = 15.0 if meta.priority > 0 else 0.0
    acc_penalty = -12.0 if acc < 80 else 0.0
    is_stab_phys_lockin = (
        pref_cat == "DAMAGE_CATEGORY_PHYSICAL"
        and meta.category == "DAMAGE_CATEGORY_PHYSICAL"
        and meta.move_type in stab_types
    )
    lock_penalty = -25.0 if (meta.symbol in LOCK_IN_SYNTH_MOVES and not is_stab_phys_lockin) else 0.0
    return (eff * cat_mult + prio_bonus + acc_penalty + lock_penalty, meta.priority, meta.symbol)


def _is_legal_attack(meta: MoveMeta | None, allow_two_turn: bool = False) -> bool:
    """Check whether a move is eligible as a synthesized attacking slot.

    Args:
      meta: Move metadata entry, or None if missing from moves_info.h.
      allow_two_turn: When True, permits two-turn charge attacks as last-resort fallback.
    Returns:
      True if the move can be selected for an attacking slot.
    """
    if meta is None or meta.symbol == "MOVE_NONE":
        return False
    if meta.category not in ("DAMAGE_CATEGORY_PHYSICAL", "DAMAGE_CATEGORY_SPECIAL"):
        return False
    if meta.power <= 0:
        return False
    if meta.symbol in BANNED_SYNTH_MOVES:
        return False
    if not allow_two_turn and meta.symbol in TWO_TURN_SYNTH_MOVES:
        return False
    if meta.effect in BANNED_SYNTH_EFFECTS and not (allow_two_turn and meta.symbol in TWO_TURN_SYNTH_MOVES):
        return False
    return True


def synthesize_moves(
    rec: gsr.SpeciesRecord,
    learnable_pool: set[str],
    move_meta: dict[str, MoveMeta],
    pref_cat: str,
) -> tuple[str, str, str, str]:
    """Deterministically build up to 4 legal moves matching the species archetype.

    Args:
      rec: SpeciesRecord for the target species.
      learnable_pool: Legal standard MOVE_* set for this species.
      move_meta: Metadata lookup from src/data/moves_info.h.
      pref_cat: Preferred damage category based on base Atk vs SpA.
    Returns:
      4-tuple of MOVE_* symbols with moves[0] != MOVE_NONE and zero duplicate non-NONE moves.
    Raises:
      ValueError: If no legal move exists for the species.
    """
    # Special minimal sets (Ditto, Unown, Smeargle) bypass generic attack synthesis.
    if rec.symbol in SPECIAL_MINIMAL_SETS:
        return SPECIAL_MINIMAL_SETS[rec.symbol]

    # Special signature-role sets (Wobbuffet, Pyukumuku) select strictly from their own learnset.
    if rec.symbol in SPECIAL_PREFERRED_LISTS:
        picked: list[str] = []
        for mv in SPECIAL_PREFERRED_LISTS[rec.symbol]:
            if mv in learnable_pool and mv not in picked:
                picked.append(mv)
            if len(picked) == MAX_MOVES:
                break
        if not picked:
            for mv in sorted(learnable_pool):
                if mv != "MOVE_NONE" and mv not in picked:
                    picked.append(mv)
                if len(picked) == MAX_MOVES:
                    break
        while len(picked) < MAX_MOVES:
            picked.append("MOVE_NONE")
        return tuple(picked)  # type: ignore[return-value]

    type1, type2 = rec.types
    is_dual = type2 != type1

    # Gather eligible attacks excluding two-turn moves unless no other legal attack exists.
    all_attacks = [
        move_meta[mv]
        for mv in sorted(learnable_pool)
        if _is_legal_attack(move_meta.get(mv), allow_two_turn=False)
    ]
    if not all_attacks:
        all_attacks = [
            move_meta[mv]
            for mv in sorted(learnable_pool)
            if _is_legal_attack(move_meta.get(mv), allow_two_turn=True)
        ]
    strong_attacks = [m for m in all_attacks if m.power >= 40]
    attack_candidates = strong_attacks if strong_attacks else all_attacks

    def best_from(pool: list[MoveMeta]) -> MoveMeta | None:
        if not pool:
            return None
        return max(pool, key=lambda m: _score_attack_move(m, pref_cat, rec.types))

    picked_moves: list[str] = []
    picked_types: set[str] = set()

    # Slot 0: Strongest primary STAB (fallback: secondary STAB -> best attack -> any non-banned move).
    slot0 = (
        best_from([m for m in attack_candidates if m.move_type == type1])
        or best_from([m for m in attack_candidates if m.move_type == type2])
        or best_from(attack_candidates)
    )
    if slot0 is not None:
        picked_moves.append(slot0.symbol)
        picked_types.add(slot0.move_type)

    # Slot 1: Secondary STAB for dual-types, otherwise best coverage of a distinct type.
    if is_dual:
        slot1 = best_from([
            m for m in attack_candidates
            if m.symbol not in picked_moves and m.move_type == type2 and m.move_type not in picked_types
        ])
    else:
        slot1 = None
    if slot1 is None:
        slot1 = best_from([
            m for m in attack_candidates
            if m.symbol not in picked_moves and m.move_type not in picked_types
        ])
    if slot1 is not None:
        picked_moves.append(slot1.symbol)
        picked_types.add(slot1.move_type)

    # Slot 2: Strongest distinct-type coverage move.
    slot2 = best_from([
        m for m in attack_candidates
        if m.symbol not in picked_moves and m.move_type not in picked_types
    ])
    if slot2 is not None:
        picked_moves.append(slot2.symbol)
        picked_types.add(slot2.move_type)

    # Slot 3: Highest-priority competitive utility move, else 4th distinct-type coverage move.
    slot3_sym: str | None = None
    for util_mv in UTILITY_MOVE_PRIORITY:
        if util_mv in learnable_pool and util_mv not in picked_moves and util_mv in move_meta:
            slot3_sym = util_mv
            break
    if slot3_sym is None:
        slot3 = best_from([
            m for m in attack_candidates
            if m.symbol not in picked_moves and m.move_type not in picked_types
        ])
        if slot3 is not None:
            slot3_sym = slot3.symbol
            picked_types.add(slot3.move_type)
    if slot3_sym is not None:
        picked_moves.append(slot3_sym)

    # Backfill remaining slots with strongest unused attacks, then any non-banned legal move.
    for cand in sorted(all_attacks, key=lambda m: (-_score_attack_move(m, pref_cat, rec.types)[0], m.symbol)):
        if len(picked_moves) >= MAX_MOVES:
            break
        if cand.symbol not in picked_moves:
            picked_moves.append(cand.symbol)

    if len(picked_moves) < MAX_MOVES:
        fallback_status = sorted(
            mv for mv in learnable_pool
            if mv not in picked_moves and mv not in BANNED_SYNTH_MOVES and mv in move_meta
        )
        for mv in fallback_status:
            if len(picked_moves) >= MAX_MOVES:
                break
            picked_moves.append(mv)

    # Defensive guard: never emit MOVE_NONE in slot 0.
    if not picked_moves:
        for mv in sorted(learnable_pool):
            if mv != "MOVE_NONE":
                picked_moves.append(mv)
                break
    if not picked_moves:
        raise ValueError(f"no legal moves found for {rec.symbol}")

    while len(picked_moves) < MAX_MOVES:
        picked_moves.append("MOVE_NONE")

    # Return exact 4-move tuple with unique non-NONE entries.
    return tuple(picked_moves[:MAX_MOVES])  # type: ignore[return-value]


def synthesize_traits_and_points(
    rec: gsr.SpeciesRecord,
    learnable_pool: set[str],
) -> tuple[str, bool, tuple[int, int, int, int, int, int], str]:
    """Choose deterministic nature, Speed-0 IV flag, Champions stat points, and preferred move category.

    Args:
      rec: SpeciesRecord for the target species.
      learnable_pool: Legal standard move set (checked for MOVE_TRICK_ROOM).
    Returns:
      Tuple (nature_sym, iv_speed_zero, points_6_tuple, preferred_damage_category).
    """
    is_phys = rec.base_atk >= rec.base_spa
    peak_off = max(rec.base_atk, rec.base_spa)
    is_tr_slow = rec.base_spe <= 45 and "MOVE_TRICK_ROOM" in learnable_pool
    is_fast = rec.base_spe >= 80 and not is_tr_slow
    is_wall = peak_off < 75 and not is_tr_slow
    pref_cat = "DAMAGE_CATEGORY_PHYSICAL" if is_phys else "DAMAGE_CATEGORY_SPECIAL"

    # Special case: Ditto only cares about HP survival.
    if rec.symbol == "SPECIES_DITTO":
        return ("NATURE_TIMID", False, (32, 0, 0, 0, 2, 32), pref_cat)

    # Defensive wall archetype for low-offense species.
    if is_wall:
        if rec.base_def >= rec.base_spd:
            nat = "NATURE_IMPISH" if is_phys else "NATURE_BOLD"
            return (nat, False, (32, 0, 20, 0, 14, 0), pref_cat)
        nat = "NATURE_CAREFUL" if is_phys else "NATURE_CALM"
        return (nat, False, (32, 0, 14, 0, 20, 0), pref_cat)

    # Physical attacker archetypes.
    if is_phys:
        if is_tr_slow:
            return ("NATURE_BRAVE", True, (32, 32, 0, 0, 2, 0), pref_cat)
        if is_fast:
            nat = "NATURE_JOLLY" if rec.base_spe >= 90 else "NATURE_ADAMANT"
            return (nat, False, (2, 32, 0, 0, 0, 32), pref_cat)
        return ("NATURE_ADAMANT", False, (32, 32, 0, 0, 2, 0), pref_cat)

    # Special attacker archetypes.
    if is_tr_slow:
        return ("NATURE_QUIET", True, (32, 0, 2, 32, 0, 0), pref_cat)
    if is_fast:
        nat = "NATURE_TIMID" if rec.base_spe >= 90 else "NATURE_MODEST"
        return (nat, False, (2, 0, 0, 32, 0, 32), pref_cat)
    return ("NATURE_MODEST", False, (32, 0, 0, 32, 2, 0), pref_cat)


def build_sort_tables(
    entries: list[CatalogEntry],
    type_ids: dict[str, int],
) -> list[list[int]]:
    """Precompute the 6 deterministic Direct Scout sort order permutations.

    Args:
      entries: Full list of CatalogEntry rows sorted by ascending species_id.
      type_ids: Exact TYPE_* enum numeric values parsed from include/constants/pokemon.h.
    Returns:
      List of 6 index permutations matching enum CustomMgbaScoutDirectSort [0..5]:
        0 (TIER):       (requiredTier asc, rarity asc, costQuarter asc, idx asc)
        1 (TYPE):       (type1_enum_num asc, rarity asc, costQuarter desc, idx asc)
        2 (PRICE_ASC):  (rarity asc, costQuarter asc, idx asc)
        3 (PRICE_DESC): (rarity desc, costQuarter desc, idx asc)
        4 (COST_DESC):  (costQuarter desc, idx asc)
        5 (COST_ASC):   (costQuarter asc, idx asc)
    """
    indices = list(range(len(entries)))
    tier_order = sorted(
        indices,
        key=lambda i: (entries[i].required_tier, entries[i].rarity_num, entries[i].cost_quarter, i),
    )
    type_order = sorted(
        indices,
        key=lambda i: (type_ids[entries[i].type1], entries[i].rarity_num, -entries[i].cost_quarter, i),
    )
    price_asc = sorted(
        indices,
        key=lambda i: (entries[i].rarity_num, entries[i].cost_quarter, i),
    )
    price_desc = sorted(
        indices,
        key=lambda i: (-entries[i].rarity_num, -entries[i].cost_quarter, i),
    )
    cost_desc = sorted(
        indices,
        key=lambda i: (-entries[i].cost_quarter, i),
    )
    cost_asc = sorted(
        indices,
        key=lambda i: (entries[i].cost_quarter, i),
    )
    # Return all 6 permutations ordered strictly by enum CustomMgbaScoutDirectSort ID.
    return [tier_order, type_order, price_asc, price_desc, cost_desc, cost_asc]


def render_header(entries: list[CatalogEntry], sort_tables: list[list[int]]) -> str:
    """Render src/data/custom/generated_scout_catalog.h containing catalog and sort tables.

    Args:
      entries: Full list of generated CatalogEntry rows.
      sort_tables: Six permutation arrays matching enum CustomMgbaScoutDirectSort.
    Returns:
      Complete C header source text with trailing newline.
    """
    sort_labels = (
        "CUSTOM_MGBA_SCOUT_SORT_TIER",
        "CUSTOM_MGBA_SCOUT_SORT_TYPE",
        "CUSTOM_MGBA_SCOUT_SORT_PRICE_ASC",
        "CUSTOM_MGBA_SCOUT_SORT_PRICE_DESC",
        "CUSTOM_MGBA_SCOUT_SORT_COST_DESC",
        "CUSTOM_MGBA_SCOUT_SORT_COST_ASC",
    )

    entry_lines: list[str] = []
    for e in entries:
        pts_str = ", ".join(f"{p:2d}" for p in e.points)
        mvs_str = ", ".join(e.moves)
        iv_zero = "TRUE " if e.iv_speed_zero else "FALSE"
        entry_lines.append(
            f"    {{ {e.species}, {e.rarity_sym}, {e.required_tier}u, {e.ability_slot}u, "
            f"{e.nature}, {e.tera_type}, {iv_zero}, {{ {pts_str} }}, {{ {mvs_str} }} }},"
        )

    sort_blocks: list[str] = []
    for label, perm in zip(sort_labels, sort_tables):
        row_lines: list[str] = []
        for start in range(0, len(perm), 16):
            chunk = ", ".join(f"{idx:3d}u" for idx in perm[start : start + 16])
            row_lines.append(f"        {chunk},")
        sort_blocks.append(f"    [{label}] = {{\n" + "\n".join(row_lines) + "\n    },")

    lines = [
        "/* AUTO-GENERATED FILE — DO NOT EDIT DIRECTLY.",
        " * Generated by tools/custom_scout/gen_scout_catalog.py from Phase A-1",
        " * species ranks, curated_scout_sets.tsv, moves_info.h, porymoves JSONs,",
        " * and src/data/pokemon/level_up_learnsets/gen_9.h.",
        " */",
        "#ifndef GUARD_CUSTOM_GENERATED_SCOUT_CATALOG_H",
        "#define GUARD_CUSTOM_GENERATED_SCOUT_CATALOG_H",
        "",
        f"#define CUSTOM_SCOUT_GENERATED_COUNT {len(entries)}u",
        "",
        "static const struct CustomScoutEntry sScoutCatalog[CUSTOM_SCOUT_GENERATED_COUNT] =",
        "{",
        *entry_lines,
        "};",
        "",
        "static const u16 sScoutDirectSortOrder[CUSTOM_MGBA_SCOUT_SORT_COUNT][CUSTOM_SCOUT_GENERATED_COUNT] =",
        "{",
        *sort_blocks,
        "};",
        "",
        "#endif // GUARD_CUSTOM_GENERATED_SCOUT_CATALOG_H",
        "",
    ]

    # Return rendered header text.
    return "\n".join(lines)


def generate_catalog(
    repo_root: pathlib.Path,
) -> tuple[list[CatalogEntry], list[list[int]], dict[int, CuratedSet], str]:
    """Run the full rank-synced Scout catalog and sort table generation pipeline.

    Args:
      repo_root: Repository root path.
    Returns:
      Tuple (catalog_entries, sort_tables, curated_sets_by_id, rendered_header_text).
    Raises:
      RuntimeError: If C preprocessing fails.
      ValueError: If curated sets, rank tiers, or legal move synthesis fail validation.
    """
    rank_results, records, _ = gsr.generate_ranks(repo_root)
    cpp = gsr.find_cpp()
    enum_pp = gsr.run_cpp(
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
    species_ids = gsr.parse_enum_values(enum_pp, "SPECIES_")
    type_ids = gsr.parse_enum_values(enum_pp, "TYPE_")
    _, alias_map = gsr.parse_species_aliases(repo_root / "include" / "constants" / "species.h")

    # Load curated 92 sets and external data tables.
    curated_path = repo_root / "tools" / "custom_scout" / "curated_scout_sets.tsv"
    curated_by_id = load_curated_sets(curated_path, species_ids, alias_map)
    ability_ratings = gsr.parse_ability_ratings(cpp, repo_root, STR_DEFS)
    move_meta = parse_moves_metadata(cpp, repo_root, type_ids)
    species_level_sym = parse_species_level_up_symbols(cpp, repo_root)
    gen9_level_sets = parse_gen9_level_up_learnsets(repo_root)

    valid_sp, gl_alias = gl.parse_species_table(repo_root / "include" / "constants" / "species.h")
    move_order = gl.parse_standard_moves(repo_root / "include" / "constants" / "moves.h")
    porymoves_merged = gl.collect_all_learnables(
        repo_root / "tools" / "learnset_helpers" / "porymoves_files",
        valid_sp,
        gl_alias,
        move_order,
    )

    # Precompute same-natDexNum porymoves union for the 26 form variants absent from porymoves.
    porymoves_by_natdex: dict[str, set[str]] = {}
    for rec in records.values():
        if rec.nat_dex_symbol == "NATIONAL_DEX_NONE":
            continue
        pm = porymoves_merged.get(rec.symbol) or porymoves_merged.get(gl_alias.get(rec.symbol, rec.symbol))
        if pm:
            porymoves_by_natdex.setdefault(rec.nat_dex_symbol, set()).update(pm.keys())

    # Emit every SCOUT_ELIGIBLE species in strictly ascending species_id order.
    eligible = sorted(
        (r for r in rank_results if r.flags & gsr.FLAG_SCOUT_ELIGIBLE),
        key=lambda r: r.species_id,
    )
    entries: list[CatalogEntry] = []
    for idx, rank_row in enumerate(eligible):
        rec = records[rank_row.species_id]
        rarity_sym, rarity_num = TIER_TO_SCOUT_RARITY[gsr.tier_to_macro(rank_row.tier)]

        if rank_row.species_id in curated_by_id:
            cur = curated_by_id[rank_row.species_id]
            ability_slot = cur.ability_slot
            nature = cur.nature
            tera_type = cur.tera_type
            iv_speed_zero = cur.iv_speed_zero
            points = cur.points
            moves = cur.moves
        else:
            learnable_pool = collect_species_learnable_pool(
                rec,
                alias_map,
                porymoves_merged,
                porymoves_by_natdex,
                species_level_sym,
                gen9_level_sets,
                move_order,
            )
            ability_slot = choose_best_ability_slot(rec.abilities, ability_ratings)
            nature, iv_speed_zero, points, pref_cat = synthesize_traits_and_points(rec, learnable_pool)
            tera_type = rec.types[0]
            moves = synthesize_moves(rec, learnable_pool, move_meta, pref_cat)

        entries.append(
            CatalogEntry(
                catalog_index=idx,
                species_id=rank_row.species_id,
                species=rank_row.symbol,
                cost_quarter=rank_row.cost_quarter,
                tier=rank_row.tier,
                rarity_sym=rarity_sym,
                rarity_num=rarity_num,
                required_tier=rarity_num,
                type1=rec.types[0],
                ability_slot=ability_slot,
                nature=nature,
                tera_type=tera_type,
                iv_speed_zero=iv_speed_zero,
                points=points,
                moves=moves,
            )
        )

    sort_tables = build_sort_tables(entries, type_ids)
    header_text = render_header(entries, sort_tables)
    return entries, sort_tables, curated_by_id, header_text


def run_self_test(repo_root: pathlib.Path) -> int:
    """Validate determinism, exact counts, curated verbatim preservation, move legality, and sort tables.

    Args:
      repo_root: Repository root path.
    Returns:
      0 when all checks pass.
    Raises:
      AssertionError: If any catalog or sort invariant fails.
    """
    entries1, sort_tables1, curated_by_id, header1 = generate_catalog(repo_root)
    entries2, _, _, header2 = generate_catalog(repo_root)

    # Determinism and exact catalog size checks.
    assert header1 == header2, "Generated Scout catalog header is not deterministic across two runs"
    assert len(entries1) >= MIN_EXPECTED_ELIGIBLE_COUNT, f"Expected >= {MIN_EXPECTED_ELIGIBLE_COUNT} entries, got {len(entries1)}"
    assert len(entries2) == len(entries1)
    assert len(curated_by_id) == EXPECTED_CURATED_COUNT, f"Expected {EXPECTED_CURATED_COUNT} curated sets, got {len(curated_by_id)}"

    # Verify ascending species_id order and healthy 16-tier / 4-rarity distribution.
    prev_sid = 0
    tier_counts = Counter(e.tier for e in entries1)
    rarity_counts = Counter(e.rarity_num for e in entries1)
    assert sum(rarity_counts.values()) == len(entries1)
    assert all(rarity_counts[r] > 0 for r in range(4)), f"Empty Scout rarity band: {rarity_counts}"
    valid_tiers = {lbl for _, _, lbl in gsr.TIER_BOUNDS}
    assert set(tier_counts.keys()).issubset(valid_tiers), f"Invalid tier labels: {set(tier_counts.keys()) - valid_tiers}"
    assert tier_counts["EX"] >= 5 and tier_counts["F"] >= 1, f"Unexpected extreme tier counts: {tier_counts}"

    by_id = {e.species_id: e for e in entries1}
    for e in entries1:
        assert e.species_id > prev_sid, f"Catalog not strictly sorted at {e.species}"
        prev_sid = e.species_id
        assert e.required_tier == e.rarity_num
        assert e.moves[0] != "MOVE_NONE", f"move0 is MOVE_NONE for {e.species}"
        non_none = [m for m in e.moves if m != "MOVE_NONE"]
        assert len(set(non_none)) == len(non_none), f"Duplicate moves for {e.species}: {e.moves}"
        assert sum(e.points) <= MAX_TOTAL_POINTS, f"Point sum overflow for {e.species}: {e.points}"
        assert all(0 <= p <= MAX_STAT_POINTS for p in e.points), f"Stat point out of range for {e.species}: {e.points}"

    # Verify all 92 curated entries survived verbatim on moves, EVs, nature, abilitySlot, teraType, ivSpeedZero.
    for sid, cur in curated_by_id.items():
        assert sid in by_id, f"Curated species ID {sid} ({cur.species_raw}) missing from catalog"
        e = by_id[sid]
        assert e.ability_slot == cur.ability_slot, f"Curated ability_slot mismatch for {e.species}"
        assert e.nature == cur.nature, f"Curated nature mismatch for {e.species}"
        assert e.tera_type == cur.tera_type, f"Curated tera_type mismatch for {e.species}"
        assert e.iv_speed_zero == cur.iv_speed_zero, f"Curated iv_speed_zero mismatch for {e.species}"
        assert e.points == cur.points, f"Curated points mismatch for {e.species}"
        assert e.moves == cur.moves, f"Curated moves mismatch for {e.species}"

    # Verify Phase 4A newly Scout-eligible battle-distinct and notable collectible forms exist in catalog.
    by_sym = {e.species: e for e in entries1}
    for req_form in (
        "SPECIES_TATSUGIRI_DROOPY",
        "SPECIES_TATSUGIRI_STRETCHY",
        "SPECIES_PIKACHU_COSPLAY",
        "SPECIES_PIKACHU_ROCK_STAR",
        "SPECIES_PIKACHU_BELLE",
        "SPECIES_PIKACHU_POP_STAR",
        "SPECIES_PIKACHU_PHD",
        "SPECIES_PIKACHU_LIBRE",
        "SPECIES_DUDUNSPARCE_THREE_SEGMENT",
        "SPECIES_MAUSHOLD_FOUR",
        "SPECIES_SQUAWKABILLY_BLUE",
        "SPECIES_SQUAWKABILLY_WHITE",
        "SPECIES_SHELLOS_EAST",
        "SPECIES_GASTRODON_EAST",
        "SPECIES_SINISTEA_ANTIQUE",
        "SPECIES_POLTEAGEIST_ANTIQUE",
        "SPECIES_POLTCHAGEIST_ARTISAN",
        "SPECIES_SINISTCHA_MASTERPIECE",
        "SPECIES_KELDEO_RESOLUTE",
        "SPECIES_MAGEARNA_ORIGINAL",
        "SPECIES_ZARUDE_DADA",
        "SPECIES_PICHU_SPIKY_EARED",
    ):
        assert req_form in by_sym, f"Phase 4A Scout form missing from catalog: {req_form}"

    # Verify special minimal sets and synthesized move-quality regressions.
    for sym, expected_moves in SPECIAL_MINIMAL_SETS.items():
        assert by_sym[sym].moves == expected_moves, f"Unexpected minimal set for {sym}: {by_sym[sym].moves}"
    for e in entries1:
        if e.species_id in curated_by_id:
            continue
        bad = [m for m in e.moves if m in FORBIDDEN_SYNTH_REGRESSION_MOVES]
        assert not bad, f"Forbidden synthesized move(s) {bad} on {e.species}: {e.moves}"
    assert "MOVE_OUTRAGE" not in by_sym["SPECIES_BLASTOISE"].moves, (
        f"Modest Blastoise must not receive MOVE_OUTRAGE: {by_sym['SPECIES_BLASTOISE'].moves}"
    )

    # Verify all 6 sort tables are exact permutations of 0..674 with expected EX/F extremes.
    assert len(sort_tables1) == 6, f"Expected 6 sort tables, got {len(sort_tables1)}"
    expected_set = set(range(len(entries1)))
    for mode, perm in enumerate(sort_tables1):
        assert len(perm) == len(entries1), f"Sort mode {mode} length mismatch"
        assert set(perm) == expected_set, f"Sort mode {mode} is not a permutation of 0..{len(entries1) - 1}"
    assert entries1[sort_tables1[4][0]].tier == "EX", f"COST_DESC[0] not EX: {entries1[sort_tables1[4][0]]}"
    assert entries1[sort_tables1[5][0]].tier == "F", f"COST_ASC[0] not F: {entries1[sort_tables1[5][0]]}"

    print(
        f"SELF-TEST OK: {len(entries1)} entries, {len(curated_by_id)} curated verified, "
        f"N={rarity_counts[0]} R={rarity_counts[1]} SR={rarity_counts[2]} UR={rarity_counts[3]}, "
        f"6 sort tables verified."
    )
    return 0


def main() -> int:
    """CLI entry point for Scout catalog header generation or self-test.

    Returns:
      0 on success.
    """
    parser = argparse.ArgumentParser(description="Generate rank-synced 675-species Scout catalog header.")
    parser.add_argument("--repo-root", type=pathlib.Path, default=pathlib.Path("."))
    parser.add_argument(
        "--output",
        type=pathlib.Path,
        default=pathlib.Path("src/data/custom/generated_scout_catalog.h"),
    )
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()

    if args.self_test:
        return run_self_test(args.repo_root)

    _, _, _, header_text = generate_catalog(args.repo_root)
    gsr.write_atomic_if_changed(args.output, header_text)
    return 0


if __name__ == "__main__":
    sys.exit(main())

#!/usr/bin/env python3
"""Generate ROM lookup tables for Champions-aware multi-rule 16-tier species ranks.

Inputs:
  - include/constants/species.h (canonical SPECIES_* IDs and alias links)
  - include/constants/moves.h (standard MOVE_* ordering)
  - src/data/abilities.h (ability aiRating metadata)
  - src/data/pokemon/species_info.h and included *_families.h files
  - src/data/pokemon/form_change_tables.h (battle/Mega/G-Max form links)
  - src/data/pokemon/level_up_learnsets/gen_9.h + tools/learnset_helpers/porymoves_files/*.json
  - tools/custom_species_rank/rank_overrides_base.tsv (curated 4-base anchors)
  - tools/custom_species_rank/rank_overrides_gimmicks.tsv (curated 4-gimmick bonuses)
  - tools/custom_species_rank/rank_overrides_rules.tsv (composite rule exceptions)
  - tools/custom_species_rank/scout_pre_evo_allowlist.tsv (pre-evo Scout exceptions)
  - tools/custom_species_rank/showdown_formats_snapshot.json (MIT offline reference signal)

Outputs:
  - src/data/custom/generated_species_rank.h (gitignored, built via Makefile):
      static const u8 sCustomSpeciesCostQuarter[NUM_SPECIES]      (default anchor = max(S_ALL, D_ALL))
      static const u8 sCustomSpeciesBaseMaxCost[NUM_SPECIES]      (base ceiling = max(S_BASE, D_BASE))
      static const u8 sCustomSpeciesBaseCost[4][NUM_SPECIES]          (S_NORM, D_NORM, S_INV, D_INV)
      static const s8 sCustomSpeciesGimmickBonus[4][4][NUM_SPECIES]   (4 base contexts x MEGA, Z, DYNAMAX, TERA)
      static const u8 sCustomSpeciesRankFlags[NUM_SPECIES]
      static const struct CustomSpeciesRuleOverride sCustomSpeciesRuleOverrides[...]
  - Optional host TSV (--out-tsv):
      species_id<TAB>symbol<TAB>cost_quarter<TAB>tier<TAB>flags<TAB>s_base<TAB>d_base<TAB>s_inv<TAB>d_inv<TAB>g_mega<TAB>g_z<TAB>g_dmax<TAB>g_tera<TAB>base_max<TAB>dg_mega<TAB>dg_z<TAB>dg_dmax<TAB>dg_tera<TAB>si_mega<TAB>si_z<TAB>si_dmax<TAB>si_tera<TAB>di_mega<TAB>di_z<TAB>di_dmax<TAB>di_tera
"""

from __future__ import annotations

import argparse
from collections import Counter
from dataclasses import dataclass
import json
import os
import pathlib
import re
import shutil
import subprocess
import sys

SCRIPT_DIR = pathlib.Path(__file__).resolve().parent
TOOLS_DIR = SCRIPT_DIR.parent
if str(TOOLS_DIR / "custom_move_editor") not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR / "custom_move_editor"))

import gen_learnables as gl

FLAG_SCOUT_ELIGIBLE = 1 << 0
FLAG_HAS_OVERRIDE = 1 << 1
FLAG_PRE_EVO_EXCEPTION = 1 << 2
FLAG_FINAL_STAGE = 1 << 3

COST_MIN = 1
COST_MAX = 40

# Normalized 4-bit gimmick mask shared identically between Python and ROM C.
NORM_GIMMICK_MEGA = 1 << 0
NORM_GIMMICK_Z = 1 << 1
NORM_GIMMICK_DYNAMAX = 1 << 2
NORM_GIMMICK_TERA = 1 << 3
NORM_GIMMICK_ALL = NORM_GIMMICK_MEGA | NORM_GIMMICK_Z | NORM_GIMMICK_DYNAMAX | NORM_GIMMICK_TERA

GIMMICK_NAME_TO_BIT: dict[str, int] = {
    "MEGA": NORM_GIMMICK_MEGA,
    "Z": NORM_GIMMICK_Z,
    "DYNAMAX": NORM_GIMMICK_DYNAMAX,
    "TERA": NORM_GIMMICK_TERA,
}

# 16 fine display tiers covering costQuarter [1..40] contiguously.
TIER_BOUNDS: tuple[tuple[int, int, str], ...] = (
    (1, 2, "F"),
    (3, 4, "E-"),
    (5, 6, "E+"),
    (7, 8, "D-"),
    (9, 10, "D+"),
    (11, 12, "C-"),
    (13, 14, "C+"),
    (15, 16, "B-"),
    (17, 18, "B+"),
    (19, 20, "A-"),
    (21, 22, "A+"),
    (23, 24, "S-"),
    (25, 26, "S+"),
    (27, 29, "SS-"),
    (30, 32, "SS+"),
    (33, 40, "EX"),
)

# 9 macro buckets aligned cleanly onto the 16 fine tiers (used for Box/Scout filters & Scout rarity).
MACRO_TIER_BOUNDS: tuple[tuple[int, int, str], ...] = (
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

# Piecewise linear breakpoints tuned so Singles and Doubles share the same median band.
SCORE_BP_SINGLES: tuple[tuple[float, float], ...] = (
    (175.0, 1.0),
    (255.0, 3.0),
    (315.0, 5.0),
    (370.0, 7.0),
    (425.0, 9.0),
    (475.0, 11.0),
    (525.0, 13.0),
    (575.0, 15.0),
    (625.0, 17.0),
    (675.0, 19.0),
    (725.0, 21.0),
    (775.0, 23.0),
    (830.0, 25.0),
    (895.0, 27.0),
    (970.0, 30.0),
    (1045.0, 33.0),
    (1240.0, 40.0),
)

SCORE_BP_DOUBLES: tuple[tuple[float, float], ...] = (
    (180.0, 1.0),
    (265.0, 3.0),
    (330.0, 5.0),
    (390.0, 7.0),
    (445.0, 9.0),
    (500.0, 11.0),
    (550.0, 13.0),
    (600.0, 15.0),
    (650.0, 17.0),
    (700.0, 19.0),
    (750.0, 21.0),
    (800.0, 23.0),
    (855.0, 25.0),
    (915.0, 27.0),
    (985.0, 30.0),
    (1060.0, 33.0),
    (1250.0, 40.0),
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

ALL_TYPES: tuple[str, ...] = tuple(sorted(TYPE_CHART_WEAKNESS.keys()))

ABILITY_TYPE_IMMUNITIES: dict[str, str] = {
    "ABILITY_LEVITATE": "TYPE_GROUND",
    "ABILITY_EELEVATE": "TYPE_GROUND",
    "ABILITY_EARTH_EATER": "TYPE_GROUND",
    "ABILITY_FLASH_FIRE": "TYPE_FIRE",
    "ABILITY_WELL_BAKED_BODY": "TYPE_FIRE",
    "ABILITY_WATER_ABSORB": "TYPE_WATER",
    "ABILITY_STORM_DRAIN": "TYPE_WATER",
    "ABILITY_DRY_SKIN": "TYPE_WATER",
    "ABILITY_VOLT_ABSORB": "TYPE_ELECTRIC",
    "ABILITY_LIGHTNING_ROD": "TYPE_ELECTRIC",
    "ABILITY_MOTOR_DRIVE": "TYPE_ELECTRIC",
    "ABILITY_SAP_SIPPER": "TYPE_GRASS",
}

# Retained public ability trait tiers used by downstream tools (e.g. gen_scout_catalog.py).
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

# High-impact G-Max users whose signature Max Move adds genuine extra value over generic Max Moves.
HIGH_IMPACT_GMAX: frozenset[str] = frozenset({
    "SPECIES_CHARIZARD", "SPECIES_VENUSAUR", "SPECIES_BLASTOISE", "SPECIES_LAPRAS",
    "SPECIES_COALOSSAL", "SPECIES_PIKACHU", "SPECIES_GRIMMSNARL", "SPECIES_HATTERENE",
    "SPECIES_CINDERACE", "SPECIES_RILLABOOM", "SPECIES_INTELEON",
    "SPECIES_URSHIFU_SINGLE_STRIKE", "SPECIES_URSHIFU_RAPID_STRIKE",
    "SPECIES_GENGAR", "SPECIES_SNORLAX", "SPECIES_DURALUDON",
})

# Bounded Showdown empirical signal (offline MIT snapshot; never overrides Champions or VGC/BSS facts).
SD_SINGLES_BONUS: dict[str, float] = {
    "AG": 46.0, "Uber": 34.0, "OU": 24.0, "(OU)": 20.0,
    "UUBL": 15.0, "UU": 10.0, "RUBL": 5.0, "RU": 0.0,
    "NUBL": -4.0, "NU": -8.0, "PUBL": -12.0, "PU": -16.0,
    "ZUBL": -20.0, "ZU": -24.0,
}

SD_DOUBLES_BONUS: dict[str, float] = {
    "DUber": 40.0, "DOU": 32.0, "DUU": 12.0, "(DUU)": -8.0,
}

# Champions Mode Phase 1 & 2 adjustments applied during auto-scoring (in raw score points; ~25 pts = 1 quarter).
RAW_CHAMPIONS_DELTAS: dict[str, tuple[float, float]] = {
    "SPECIES_URSHIFU_RAPID_STRIKE": (-25.0, -55.0),
    "SPECIES_URSHIFU_SINGLE_STRIKE": (-25.0, -50.0),
    "SPECIES_EXCADRILL_MEGA": (-15.0, -35.0),
    "SPECIES_GOLURK_MEGA": (-15.0, -35.0),
    "SPECIES_GHOLDENGO": (-28.0, -45.0),
    "SPECIES_ANNIHILAPE": (-70.0, -45.0),
    "SPECIES_PRIMEAPE": (-35.0, -20.0),
    "SPECIES_GARGANACL": (-75.0, -45.0),
    "SPECIES_NACLSTACK": (-40.0, -25.0),
    "SPECIES_SNEASLER": (-42.0, -32.0),
    "SPECIES_CALYREX_SHADOW": (-20.0, -25.0),
    "SPECIES_URSALUNA_BLOODMOON": (-20.0, -25.0),
    "SPECIES_DRACOVISH": (-22.0, -18.0),
    "SPECIES_ARCTOVISH": (-15.0, -12.0),
    "SPECIES_DRACOZOLT": (-20.0, -16.0),
    "SPECIES_ARCTOZOLT": (-15.0, -12.0),
    "SPECIES_JIRACHI": (-35.0, -20.0),
    "SPECIES_TOGEKISS": (-18.0, -12.0),
    "SPECIES_AMOONGUSS": (-18.0, -22.0),
    "SPECIES_BRELOOM": (-22.0, -20.0),
    "SPECIES_SMEARGLE": (-20.0, -22.0),
    "SPECIES_DARKRAI": (-22.0, -20.0),
    "SPECIES_DARKRAI_MEGA": (-20.0, -18.0),
    "SPECIES_BLISSEY": (-25.0, -10.0),
    "SPECIES_CHANSEY": (-25.0, -10.0),
    "SPECIES_ALOMOMOLA": (-25.0, -12.0),
    "SPECIES_TOXAPEX": (-22.0, -10.0),
    "SPECIES_AEGISLASH_SHIELD": (-20.0, -20.0),
    "SPECIES_SINISTCHA_UNREMARKABLE": (-12.0, -12.0),
    "SPECIES_CORSOLA_GALAR": (-22.0, -12.0),
    "SPECIES_GLISCOR": (-18.0, -10.0),
    "SPECIES_GALLADE": (22.0, 15.0),
    "SPECIES_ABSOL_MEGA_Z": (22.0, 15.0),
    "SPECIES_KLEAVOR": (12.0, 10.0),
    "SPECIES_PAWMOT": (22.0, 20.0),
    "SPECIES_RABSCA": (10.0, 14.0),
    "SPECIES_PALAFIN_ZERO": (10.0, 12.0),
    "SPECIES_LOKIX": (22.0, 15.0),
    "SPECIES_GOLISOPOD": (20.0, 15.0),
    "SPECIES_GOLISOPOD_MEGA": (22.0, 18.0),
    "SPECIES_SLITHER_WING": (18.0, 15.0),
    "SPECIES_DURANT": (15.0, 12.0),
    "SPECIES_SIRFETCHD": (25.0, 15.0),
    "SPECIES_AVALUGG_HISUI": (24.0, 18.0),
    "SPECIES_DUDUNSPARCE_TWO_SEGMENT": (20.0, 14.0),
    "SPECIES_TOUCANNON": (20.0, 16.0),
    "SPECIES_KLINKLANG": (24.0, 15.0),
    "SPECIES_WYRDEER": (18.0, 14.0),
    "SPECIES_TSAREENA": (18.0, 20.0),
    "SPECIES_DECIDUEYE": (16.0, 12.0),
    "SPECIES_DHELMISE": (16.0, 12.0),
    "SPECIES_CENTISKORCH": (18.0, 12.0),
    "SPECIES_HEATMOR": (18.0, 10.0),
    "SPECIES_ORICORIO_BAILE": (16.0, 18.0),
    "SPECIES_ORICORIO_POM_POM": (16.0, 18.0),
    "SPECIES_ORICORIO_PAU": (16.0, 18.0),
    "SPECIES_ORICORIO_SENSU": (16.0, 18.0),
    "SPECIES_EXEGGUTOR_ALOLA": (15.0, 12.0),
    "SPECIES_TROPIUS": (15.0, 12.0),
    "SPECIES_APPLETUN": (16.0, 14.0),
    "SPECIES_FLAPPLE": (16.0, 14.0),
    "SPECIES_WUGTRIO": (15.0, 10.0),
    "SPECIES_INTELEON": (10.0, 10.0),
    "SPECIES_KOMMO_O": (15.0, 18.0),
    "SPECIES_STUNFISK_GALAR": (18.0, 12.0),
    "SPECIES_ARIADOS": (15.0, 18.0),
    "SPECIES_MILTANK": (5.0, 22.0),
    "SPECIES_GOGOAT": (5.0, 18.0),
    "SPECIES_TYPHLOSION_HISUI": (8.0, 8.0),
    "SPECIES_ZOROARK": (8.0, 6.0),
}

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

# Battle form changes whose targets must not score below their END_BATTLE base form.
BATTLE_FLOOR_CHANGE_KINDS: frozenset[str] = frozenset({
    "FORM_CHANGE_BATTLE_TERASTALLIZATION",
    "FORM_CHANGE_BATTLE_SWITCH_IN",
})


@dataclass(frozen=True)
class SpeciesRecord:
    """Extracted ROM properties for one canonical species entry."""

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
    is_dynamax_banned: bool = False
    is_restricted_legendary: bool = False
    is_mythical: bool = False
    level_up_symbol: str = ""


@dataclass(frozen=True)
class RuleOverrideRow:
    """One validated composite rule exception row emitted into ROM."""

    species_id: int
    symbol: str
    format_filter: int       # 0=any, 1=singles, 2=doubles
    inverse_filter: int      # 0=any, 1=normal, 2=inverse
    required_gimmicks: int   # bitmask of NORM_GIMMICK_*
    cost_quarter: int
    specificity: int


@dataclass(frozen=True)
class SpeciesRankResult:
    """Final multi-rule rank costs, 16-tier labels, and metadata flags for one species."""

    species_id: int
    symbol: str
    auto_score: float
    cost_quarter: int        # Default anchor = max(S_ALL, D_ALL)
    tier: str                # 16-tier label for cost_quarter
    flags: int
    s_base: int = 1
    d_base: int = 1
    s_inv: int = 1
    d_inv: int = 1
    # Singles Normal (S_NORMAL) gimmick deltas — kept in cols 9..12 for backwards compatibility.
    g_mega: int = 0
    g_z: int = 0
    g_dmax: int = 0
    g_tera: int = 0
    # Doubles Normal (D_NORMAL), Singles Inverse (S_INVERSE), and Doubles Inverse (D_INVERSE) deltas.
    dg_mega: int = 0
    dg_z: int = 0
    dg_dmax: int = 0
    dg_tera: int = 0
    si_mega: int = 0
    si_z: int = 0
    si_dmax: int = 0
    si_tera: int = 0
    di_mega: int = 0
    di_z: int = 0
    di_dmax: int = 0
    di_tera: int = 0
    base_max_cost: int = 1   # max(S_BASE, D_BASE) used for passive ability band scaling
    base_max_tier: str = "F"
    macro_tier: str = "F"

    def gimmick_matrix(self) -> tuple[tuple[int, int, int, int], ...]:
        """Return the 4x4 (context x gimmick) signed delta matrix matching ROM table order."""
        return (
            (self.g_mega, self.g_z, self.g_dmax, self.g_tera),
            (self.dg_mega, self.dg_z, self.dg_dmax, self.dg_tera),
            (self.si_mega, self.si_z, self.si_dmax, self.si_tera),
            (self.di_mega, self.di_z, self.di_dmax, self.di_tera),
        )


def cost_to_tier(cost_quarter: int) -> str:
    """Map a validated cost_quarter value [1..40] to its 16-tier display label.

    Args:
      cost_quarter: Quarter-point cost integer in [1..40].
    Returns:
      One of 'F', 'E-', 'E+', ..., 'SS+', 'EX'.
    Raises:
      ValueError: If cost_quarter is outside [1..40].
    """
    for low, high, label in TIER_BOUNDS:
        if low <= cost_quarter <= high:
            return label
    raise ValueError(f"cost_quarter out of range [{COST_MIN}..{COST_MAX}]: {cost_quarter}")


def cost_to_macro_tier(cost_quarter: int) -> str:
    """Map a validated cost_quarter value [1..40] to its 9-bucket macro tier label.

    Args:
      cost_quarter: Quarter-point cost integer in [1..40].
    Returns:
      One of 'F', 'E', 'D', 'C', 'B', 'A', 'S', 'SS', 'EX'.
    Raises:
      ValueError: If cost_quarter is outside [1..40].
    """
    for low, high, label in MACRO_TIER_BOUNDS:
        if low <= cost_quarter <= high:
            return label
    raise ValueError(f"cost_quarter out of range [{COST_MIN}..{COST_MAX}]: {cost_quarter}")


def tier_to_macro(tier: str) -> str:
    """Convert any 16-tier or 9-tier label ('A+', 'A-', 'A') to its macro bucket ('A').

    Args:
      tier: Valid 16-tier or 9-tier label string.
    Returns:
      Corresponding macro bucket label in {'F','E','D','C','B','A','S','SS','EX'}.
    Raises:
      ValueError: If tier does not map to a recognized macro bucket.
    """
    macro = tier.rstrip("+-")
    valid = {lbl for _, _, lbl in MACRO_TIER_BOUNDS}
    if macro not in valid:
        raise ValueError(f"Unknown tier label: '{tier}'")
    return macro


def find_cpp() -> str:
    """Locate a C preprocessor capable of expanding pokeemerald headers."""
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
    """Preprocess a C include snippet against repository headers."""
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
    if proc.returncode != 0:
        raise RuntimeError(f"Preprocessor failed:\n{proc.stderr[:2000]}")
    return proc.stdout


def eval_c_int(expr: str, env: dict[str, int]) -> int:
    """Evaluate a constant C integer expression using resolved enum symbols."""
    cleaned = re.sub(r"\b(0x[0-9a-fA-F]+|\d+)[uUlL]+\b", r"\1", expr.strip())

    def repl(match: re.Match[str]) -> str:
        tok = match.group(0)
        return str(env[tok]) if tok in env else tok

    cleaned = re.sub(r"\b[A-Za-z_][A-Za-z0-9_]*\b", repl, cleaned)
    return int(eval(cleaned, {"__builtins__": {}}, {}))


def eval_c_expr(expr: str, env: dict[str, int]) -> int:
    """Evaluate a constant C expression supporting ternary and boolean operators."""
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
    """Parse all enum blocks containing symbols starting with prefix."""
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
    """Return (inner_body, index_after_closing_brace) for a C '{ ... }' block."""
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
    """Extract top-level [KEY_PREFIX...] = { ... } designated initializer blocks."""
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
    """Parse SPECIES_* symbols and flattened alias mappings from species.h."""
    if not species_h_path.is_file():
        raise FileNotFoundError(f"species header not found: {species_h_path}")

    text = species_h_path.read_text(encoding="utf-8")
    valid_species = set(re.findall(r"\b(SPECIES_[A-Z0-9_]+)\b", text))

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

    alias_map: dict[str, str] = {}
    for src in raw_aliases:
        cur = src
        seen: set[str] = set()
        while cur in raw_aliases and cur not in seen:
            seen.add(cur)
            cur = raw_aliases[cur]
        alias_map[src] = cur

    return valid_species, alias_map


def _resolve_species_id(
    symbol: str,
    species_ids: dict[str, int],
    alias_map: dict[str, str],
    active_ids: set[int],
    context: str,
) -> int:
    """Resolve a SPECIES_* symbol to its validated canonical active numeric ID."""
    canonical = alias_map.get(symbol, symbol)
    sid = species_ids.get(canonical)
    if sid is None:
        sid = species_ids.get(symbol)
    if sid is None or sid not in active_ids:
        raise ValueError(f"{context}: unknown or inactive species symbol '{symbol}'")
    return sid


def _parse_opt_int(cell: str, lo: int, hi: int, ctx: str, field: str) -> int | None:
    """Parse an optional bounded integer TSV cell (empty returns None)."""
    txt = cell.strip()
    if not txt:
        return None
    try:
        val = int(txt)
    except ValueError as exc:
        raise ValueError(f"{ctx}: invalid integer for {field} '{txt}'") from exc
    if not (lo <= val <= hi):
        raise ValueError(f"{ctx}: {field} {val} out of range [{lo}..{hi}]")
    return val


def load_base_overrides(
    tsv_path: pathlib.Path,
    species_ids: dict[str, int],
    alias_map: dict[str, str],
    active_ids: set[int],
) -> dict[int, tuple[int | None, int | None, int | None, int | None]]:
    """Load and validate rank_overrides_base.tsv into sid -> (s_base, d_base, s_inv, d_inv)."""
    if not tsv_path.is_file():
        raise FileNotFoundError(f"base rank override TSV not found: {tsv_path}")

    overrides: dict[int, tuple[int | None, int | None, int | None, int | None]] = {}
    for lineno, raw_line in enumerate(tsv_path.read_text(encoding="utf-8").splitlines(), start=1):
        line = raw_line.strip()
        if not line or line.startswith("#"):
            continue
        parts = raw_line.split("\t")
        if parts[0].strip() == "species":
            continue
        ctx = f"{tsv_path}:{lineno}"
        if len(parts) < 5:
            raise ValueError(f"{ctx}: expected at least 5 tab-separated columns")
        sid = _resolve_species_id(parts[0].strip(), species_ids, alias_map, active_ids, ctx)
        if sid in overrides:
            raise ValueError(f"{ctx}: duplicate base override for canonical ID {sid} ('{parts[0].strip()}')")
        vals = (
            _parse_opt_int(parts[1], COST_MIN, COST_MAX, ctx, "s_base"),
            _parse_opt_int(parts[2], COST_MIN, COST_MAX, ctx, "d_base"),
            _parse_opt_int(parts[3], COST_MIN, COST_MAX, ctx, "s_inv"),
            _parse_opt_int(parts[4], COST_MIN, COST_MAX, ctx, "d_inv"),
        )
        if all(v is None for v in vals):
            raise ValueError(f"{ctx}: base override row has all empty cost columns")
        overrides[sid] = vals
    return overrides


def load_gimmick_overrides(
    tsv_path: pathlib.Path,
    species_ids: dict[str, int],
    alias_map: dict[str, str],
    active_ids: set[int],
) -> dict[int, list[list[int | None]]]:
    """Load and validate context-scoped rank_overrides_gimmicks.tsv into a 4x4 sparse override grid.

    Each row specifies (species, format, inverse, g_mega, g_z, g_dmax, g_tera, reason) where
    format is '*', 'S', or 'D' and inverse is '*', 'NORMAL', or 'INVERSE'. Matching rows apply
    in ascending specificity (*/* -> S/* or */NORMAL -> S/NORMAL) so specific contexts refine
    broader wildcard entries cleanly.

    Args:
      tsv_path: Path to tools/custom_species_rank/rank_overrides_gimmicks.tsv.
      species_ids: Mapping of SPECIES_* symbol to numeric species ID.
      alias_map: Flattened species alias map from constants/species.h.
      active_ids: Set of active canonical species IDs.
    Returns:
      Mapping of canonical species ID to a 4x4 list [ctx_idx][g_idx] of optional int overrides.
    Raises:
      FileNotFoundError: If tsv_path does not exist.
      ValueError: On malformed rows, invalid scope tokens, out-of-range deltas, or duplicate keys.
    """
    if not tsv_path.is_file():
        raise FileNotFoundError(f"gimmick override TSV not found: {tsv_path}")

    fmt_map = {"*": 0, "S": 1, "D": 2}
    inv_map = {"*": 0, "NORMAL": 1, "INVERSE": 2}
    staged: list[tuple[int, int, int, int, tuple[int | None, int | None, int | None, int | None]]] = []
    seen_keys: set[tuple[int, int, int]] = set()

    for lineno, raw_line in enumerate(tsv_path.read_text(encoding="utf-8").splitlines(), start=1):
        line = raw_line.strip()
        if not line or line.startswith("#"):
            continue
        parts = raw_line.split("\t")
        if parts[0].strip() == "species":
            continue
        ctx = f"{tsv_path}:{lineno}"
        if len(parts) < 7:
            raise ValueError(f"{ctx}: expected at least 7 tab-separated columns")
        sid = _resolve_species_id(parts[0].strip(), species_ids, alias_map, active_ids, ctx)

        fmt_tok = parts[1].strip().upper()
        if fmt_tok not in fmt_map:
            raise ValueError(f"{ctx}: invalid format '{fmt_tok}' (expected S, D, or *)")
        inv_tok = parts[2].strip().upper()
        if inv_tok not in inv_map:
            raise ValueError(f"{ctx}: invalid inverse '{inv_tok}' (expected NORMAL, INVERSE, or *)")

        fmt_val = fmt_map[fmt_tok]
        inv_val = inv_map[inv_tok]
        key = (sid, fmt_val, inv_val)
        if key in seen_keys:
            raise ValueError(f"{ctx}: duplicate gimmick override for canonical ID {sid} scope ({fmt_tok}, {inv_tok})")
        seen_keys.add(key)

        vals = (
            _parse_opt_int(parts[3], -6, 24, ctx, "g_mega"),
            _parse_opt_int(parts[4], -6, 24, ctx, "g_z"),
            _parse_opt_int(parts[5], -6, 24, ctx, "g_dmax"),
            _parse_opt_int(parts[6], -6, 24, ctx, "g_tera"),
        )
        if all(v is None for v in vals):
            raise ValueError(f"{ctx}: gimmick override row has all empty bonus columns")

        spec = (1 if fmt_val != 0 else 0) + (1 if inv_val != 0 else 0)
        staged.append((spec, sid, fmt_val, inv_val, vals))

    # Apply wildcard rows before specific rows so narrower scopes cleanly override broader ones.
    staged.sort(key=lambda item: (item[0], item[1], item[2], item[3]))
    overrides: dict[int, list[list[int | None]]] = {}
    for _, sid, fmt_val, inv_val, vals in staged:
        grid = overrides.setdefault(sid, [[None, None, None, None] for _ in range(4)])
        for ctx_idx in range(4):
            ctx_fmt = 2 if (ctx_idx & 1) else 1
            ctx_inv = 2 if (ctx_idx & 2) else 1
            if fmt_val != 0 and fmt_val != ctx_fmt:
                continue
            if inv_val != 0 and inv_val != ctx_inv:
                continue
            for g_idx, val in enumerate(vals):
                if val is not None:
                    grid[ctx_idx][g_idx] = val
    return overrides


def load_rule_overrides(
    tsv_path: pathlib.Path,
    species_ids: dict[str, int],
    alias_map: dict[str, str],
    active_ids: set[int],
    records: dict[int, SpeciesRecord],
) -> list[RuleOverrideRow]:
    """Load and validate rank_overrides_rules.tsv into sorted RuleOverrideRow list."""
    if not tsv_path.is_file():
        raise FileNotFoundError(f"rule override TSV not found: {tsv_path}")

    fmt_map = {"*": 0, "S": 1, "D": 2}
    inv_map = {"*": 0, "NORMAL": 1, "INVERSE": 2}
    rows: list[RuleOverrideRow] = []
    seen_keys: set[tuple[int, int, int, int]] = set()

    for lineno, raw_line in enumerate(tsv_path.read_text(encoding="utf-8").splitlines(), start=1):
        line = raw_line.strip()
        if not line or line.startswith("#"):
            continue
        parts = raw_line.split("\t")
        if parts[0].strip() == "species":
            continue
        ctx = f"{tsv_path}:{lineno}"
        if len(parts) < 5:
            raise ValueError(f"{ctx}: expected at least 5 tab-separated columns")
        sid = _resolve_species_id(parts[0].strip(), species_ids, alias_map, active_ids, ctx)

        fmt_tok = parts[1].strip().upper()
        if fmt_tok not in fmt_map:
            raise ValueError(f"{ctx}: invalid format '{fmt_tok}' (expected S, D, or *)")
        inv_tok = parts[2].strip().upper()
        if inv_tok not in inv_map:
            raise ValueError(f"{ctx}: invalid inverse '{inv_tok}' (expected NORMAL, INVERSE, or *)")

        g_tok = parts[3].strip().upper()
        g_mask = 0
        g_count = 0
        if g_tok and g_tok != "NONE":
            for piece in g_tok.split("+"):
                piece = piece.strip()
                if piece not in GIMMICK_NAME_TO_BIT:
                    raise ValueError(f"{ctx}: unknown gimmick '{piece}' in '{g_tok}'")
                bit = GIMMICK_NAME_TO_BIT[piece]
                if not (g_mask & bit):
                    g_mask |= bit
                    g_count += 1

        cost = _parse_opt_int(parts[4], COST_MIN, COST_MAX, ctx, "cost_quarter")
        if cost is None:
            raise ValueError(f"{ctx}: missing cost_quarter")

        key = (sid, fmt_map[fmt_tok], inv_map[inv_tok], g_mask)
        if key in seen_keys:
            raise ValueError(f"{ctx}: duplicate rule override key {key}")
        seen_keys.add(key)

        spec = (1 if fmt_map[fmt_tok] != 0 else 0) + (1 if inv_map[inv_tok] != 0 else 0) + g_count * 2
        rows.append(
            RuleOverrideRow(
                species_id=sid,
                symbol=records[sid].symbol,
                format_filter=fmt_map[fmt_tok],
                inverse_filter=inv_map[inv_tok],
                required_gimmicks=g_mask,
                cost_quarter=cost,
                specificity=spec,
            )
        )

    # Sort by species_id ascending, then specificity descending for fast deterministic C lookup.
    rows.sort(key=lambda r: (r.species_id, -r.specificity, r.format_filter, r.inverse_filter, r.required_gimmicks))
    return rows


def load_pre_evo_allowlist(
    tsv_path: pathlib.Path,
    species_ids: dict[str, int],
    alias_map: dict[str, str],
    active_ids: set[int],
) -> set[int]:
    """Load and validate scout_pre_evo_allowlist.tsv into canonical species IDs."""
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
    return allowlist


def normal_type_mult(atk: str, def_types: tuple[str, str]) -> float:
    """Return standard Gen 6+ type effectiveness multiplier for atk vs def_types."""
    dts = (def_types[0],) if def_types[0] == def_types[1] else def_types
    mult = 1.0
    for dt in dts:
        if atk in TYPE_CHART_IMMUNE.get(dt, ()):
            return 0.0
        if atk in TYPE_CHART_WEAKNESS.get(dt, ()):
            mult *= 2.0
        elif atk in TYPE_CHART_RESIST.get(dt, ()):
            mult *= 0.5
    return mult


def inverse_type_mult(atk: str, def_types: tuple[str, str]) -> float:
    """Return Inverse Battle effectiveness multiplier (0x->2x, 0.5x->2x, 2x->0.5x)."""
    dts = (def_types[0],) if def_types[0] == def_types[1] else def_types
    mult = 1.0
    for dt in dts:
        if atk in TYPE_CHART_IMMUNE.get(dt, ()):
            mult *= 2.0
        elif atk in TYPE_CHART_RESIST.get(dt, ()):
            mult *= 2.0
        elif atk in TYPE_CHART_WEAKNESS.get(dt, ()):
            mult *= 0.5
    return mult


def compute_defensive_type_score(
    types: tuple[str, str],
    abilities: tuple[str, ...] = (),
    inverse: bool = False,
) -> float:
    """Evaluate defensive type matchup profile under Normal or Inverse Battle rules."""
    fn = inverse_type_mult if inverse else normal_type_mult
    imms = {ABILITY_TYPE_IMMUNITIES[a] for a in abilities if a in ABILITY_TYPE_IMMUNITIES}
    best_score = -9999.0
    for imm_t in [None] + sorted(imms):
        score = 0.0
        for atk in ALL_TYPES:
            mult = 0.0 if imm_t == atk else fn(atk, types)
            if mult >= 4.0:
                score -= 20.0
            elif mult >= 2.0:
                score -= 4.5
            elif mult == 0.0:
                score += 7.0
            elif mult <= 0.25:
                score += 4.5
            elif mult <= 0.5:
                score += 2.5
        if score > best_score:
            best_score = score
    return best_score


def compute_offensive_stab_score(types: tuple[str, str], inverse: bool = False) -> float:
    """Evaluate offensive STAB coverage across all 18 mono defender types."""
    fn = inverse_type_mult if inverse else normal_type_mult
    dts = (types[0],) if types[0] == types[1] else types
    se_count = 0
    res_count = 0
    imm_count = 0
    for target in ALL_TYPES:
        best_m = max(fn(st, (target, target)) for st in dts)
        if best_m >= 2.0:
            se_count += 1
        elif best_m == 0.0:
            imm_count += 1
        elif best_m <= 0.5:
            res_count += 1
    return se_count * 2.6 - res_count * 2.8 - imm_count * 8.0


def _map_bp(score: float, bps: tuple[tuple[float, float], ...]) -> int:
    """Map a continuous score piecewise linearly into [COST_MIN..COST_MAX]."""
    if score <= bps[0][0]:
        return COST_MIN
    if score >= bps[-1][0]:
        return COST_MAX
    for (x0, y0), (x1, y1) in zip(bps, bps[1:]):
        if x0 <= score <= x1:
            t = (score - x0) / (x1 - x0)
            return max(COST_MIN, min(COST_MAX, int(round(y0 + t * (y1 - y0)))))
    return COST_MAX


def _calc_stat_core(
    hp: int, atk: int, df: int, spa: int, spd: int, spe: int, is_doubles: bool
) -> float:
    """Compute stat-distribution combat core for Singles or Doubles."""
    peak_off = max(atk, spa)
    off_off = min(atk, spa)
    eff_bst = hp + df + spd + spe + peak_off + 0.30 * off_off
    peak_off_bonus = max(0.0, (peak_off - 90.0) * 0.85)

    if not is_doubles:
        if spe >= 130:
            speed_bonus = 36.0 + (spe - 130.0) * 0.25
        elif spe >= 110:
            speed_bonus = 24.0 + (spe - 110.0) * 0.6
        elif spe >= 95:
            speed_bonus = 12.0 + (spe - 95.0) * 0.8
        elif spe >= 80:
            speed_bonus = 3.0 + (spe - 80.0) * 0.6
        else:
            speed_bonus = max(-14.0, (spe - 80.0) * 0.22)
    else:
        if spe >= 130:
            speed_bonus = 28.0 + (spe - 130.0) * 0.2
        elif spe >= 105:
            speed_bonus = 16.0 + (spe - 105.0) * 0.48
        elif spe >= 85:
            speed_bonus = 5.0 + (spe - 85.0) * 0.55
        elif spe <= 50 and (peak_off >= 100 or (hp * (df + spd)) >= 15000):
            speed_bonus = 11.0
        else:
            speed_bonus = 0.0

    avg_bulk = 0.5 * (hp * df + hp * spd)
    bulk_bonus = max(-18.0, min(42.0, (avg_bulk - 6500.0) / 420.0))
    return eff_bst + peak_off_bonus + speed_bonus + bulk_bonus


def _candidate_abilities(rec: SpeciesRecord) -> list[str]:
    """Return deduplicated active candidate abilities for independent per-ability scoring.

    Args:
      rec: Extracted species record whose ROM ability slots are evaluated.
    Returns:
      Non-empty ordered list of unique ABILITY_* symbols, falling back to ['ABILITY_NONE'].
    """
    # Strip empty/ABILITY_NONE slots while preserving slot order so each real ability is scored once.
    cands = list(dict.fromkeys(a for a in rec.abilities if a and a != "ABILITY_NONE"))
    # Fallback sentinel ensures ability-less entries still run through the single-ability pipeline.
    if not cands:
        return ["ABILITY_NONE"]
    # Always returns at least one ability symbol for max-over-abilities aggregation.
    return cands


def _compute_ability_score(
    abilities: tuple[str, ...],
    ability_ratings: dict[str, int],
    is_doubles: bool = False,
) -> float:
    """Score a species' best single ability under Singles or Doubles Champions rules.

    Each candidate ability is evaluated strictly on its own aiRating and trait bonus
    without mixing one slot's aiRating with another slot's trait score.

    Args:
      abilities: Candidate ABILITY_* tuple (single-element when called per ability).
      ability_ratings: Mapping of ABILITY_* symbol to ROM aiRating integer.
      is_doubles: True to evaluate Doubles trait weights, False for Singles.
    Returns:
      Highest single-ability score across non-NONE candidates, or 0.0 if none exist.
    """
    # Empty or ABILITY_NONE-only tuples contribute zero ability score.
    non_none = [a for a in abilities if a and a != "ABILITY_NONE"]
    if not non_none:
        return 0.0

    za_ab_bonus = {
        "ABILITY_MEGA_SOL": 32.0,
        "ABILITY_DRAGONIZE": 28.0,
        "ABILITY_EELEVATE": 34.0,
        "ABILITY_PIERCING_DRILL": 18.0 if not is_doubles else 16.0,
        "ABILITY_FIRE_MANE": 20.0,
        "ABILITY_SPICY_SPRAY": 18.0,
        "ABILITY_AURA_GUARD": 30.0,
    }
    doubles_special = {
        "ABILITY_INTIMIDATE": 42.0, "ABILITY_FRIEND_GUARD": 48.0, "ABILITY_PRANKSTER": 38.0,
        "ABILITY_SHADOW_TAG": 48.0, "ABILITY_DROUGHT": 38.0, "ABILITY_DRIZZLE": 38.0,
        "ABILITY_SAND_STREAM": 28.0, "ABILITY_SNOW_WARNING": 32.0, "ABILITY_GRASSY_SURGE": 36.0,
        "ABILITY_ELECTRIC_SURGE": 34.0, "ABILITY_PSYCHIC_SURGE": 36.0, "ABILITY_MISTY_SURGE": 24.0,
        "ABILITY_ARMOR_TAIL": 36.0, "ABILITY_DAZZLING": 34.0, "ABILITY_QUEENLY_MAJESTY": 34.0,
        "ABILITY_BEADS_OF_RUIN": 42.0, "ABILITY_SWORD_OF_RUIN": 42.0, "ABILITY_TABLETS_OF_RUIN": 36.0,
        "ABILITY_VESSEL_OF_RUIN": 36.0, "ABILITY_GOOD_AS_GOLD": 34.0, "ABILITY_COMMANDER": 32.0,
        "ABILITY_HOSPITALITY": 28.0, "ABILITY_COMPETITIVE": 26.0, "ABILITY_DEFIANT": 26.0,
        "ABILITY_STORM_DRAIN": 26.0, "ABILITY_LIGHTNING_ROD": 26.0, "ABILITY_UNSEEN_FIST": 18.0,
        "ABILITY_PARENTAL_BOND": 44.0, "ABILITY_AS_ONE_SHADOW_RIDER": 44.0, "ABILITY_AS_ONE_ICE_RIDER": 44.0,
        "ABILITY_HADRON_ENGINE": 44.0, "ABILITY_ORICHALCUM_PULSE": 44.0, "ABILITY_DESOLATE_LAND": 44.0,
        "ABILITY_PRIMORDIAL_SEA": 44.0, "ABILITY_DELTA_STREAM": 42.0, "ABILITY_INTREPID_SWORD": 38.0,
        "ABILITY_DAUNTLESS_SHIELD": 34.0, "ABILITY_SOUL_HEART": 38.0, "ABILITY_TERA_SHELL": 36.0,
        "ABILITY_FAIRY_AURA": 38.0, "ABILITY_DARK_AURA": 36.0, "ABILITY_INNER_FOCUS": 18.0,
        "ABILITY_PROTOSYNTHESIS": 26.0, "ABILITY_QUARK_DRIVE": 26.0, "ABILITY_STAMINA": 28.0,
        "ABILITY_REGENERATOR": 26.0, "ABILITY_MULTISCALE": 28.0, "ABILITY_SHADOW_SHIELD": 32.0,
        "ABILITY_DISGUISE": 24.0, "ABILITY_SUPREME_OVERLORD": 26.0,
        "ABILITY_PROTEAN": 16.0, "ABILITY_LIBERO": 16.0,
        "ABILITY_FLOWER_GIFT": 26.0, "ABILITY_NEUTRALIZING_GAS": 32.0,
    }
    singles_special = {
        "ABILITY_SHADOW_TAG": 46.0, "ABILITY_ARENA_TRAP": 42.0, "ABILITY_MAGIC_GUARD": 34.0,
        "ABILITY_REGENERATOR": 34.0, "ABILITY_MULTISCALE": 34.0, "ABILITY_SHADOW_SHIELD": 36.0,
        "ABILITY_UNAWARE": 34.0, "ABILITY_POISON_HEAL": 34.0, "ABILITY_SPEED_BOOST": 36.0,
        "ABILITY_DROUGHT": 34.0, "ABILITY_DRIZZLE": 34.0, "ABILITY_SAND_STREAM": 28.0,
        "ABILITY_SNOW_WARNING": 28.0, "ABILITY_GRASSY_SURGE": 32.0, "ABILITY_ELECTRIC_SURGE": 32.0,
        "ABILITY_PSYCHIC_SURGE": 30.0, "ABILITY_INTIMIDATE": 28.0, "ABILITY_PRANKSTER": 26.0,
        "ABILITY_GOOD_AS_GOLD": 34.0, "ABILITY_SUPREME_OVERLORD": 36.0, "ABILITY_UNSEEN_FIST": 20.0,
        "ABILITY_SWORD_OF_RUIN": 40.0, "ABILITY_BEADS_OF_RUIN": 38.0, "ABILITY_TABLETS_OF_RUIN": 34.0,
        "ABILITY_VESSEL_OF_RUIN": 34.0, "ABILITY_PARENTAL_BOND": 42.0, "ABILITY_AS_ONE_SHADOW_RIDER": 44.0,
        "ABILITY_AS_ONE_ICE_RIDER": 42.0, "ABILITY_HADRON_ENGINE": 44.0, "ABILITY_ORICHALCUM_PULSE": 44.0,
        "ABILITY_DESOLATE_LAND": 44.0, "ABILITY_PRIMORDIAL_SEA": 44.0, "ABILITY_DELTA_STREAM": 42.0,
        "ABILITY_INTREPID_SWORD": 40.0, "ABILITY_SOUL_HEART": 36.0, "ABILITY_TERA_SHELL": 36.0,
        "ABILITY_FAIRY_AURA": 36.0, "ABILITY_DARK_AURA": 34.0, "ABILITY_PROTOSYNTHESIS": 28.0,
        "ABILITY_QUARK_DRIVE": 28.0, "ABILITY_PROTEAN": 26.0, "ABILITY_LIBERO": 26.0,
        "ABILITY_ADAPTABILITY": 28.0, "ABILITY_TOUGH_CLAWS": 28.0, "ABILITY_SHEER_FORCE": 28.0,
        "ABILITY_TECHNICIAN": 24.0, "ABILITY_SHARPNESS": 28.0, "ABILITY_MAGIC_BOUNCE": 28.0,
        "ABILITY_CONTRARY": 28.0, "ABILITY_DISGUISE": 30.0, "ABILITY_PURIFYING_SALT": 24.0,
        "ABILITY_STAMINA": 24.0, "ABILITY_TINTED_LENS": 24.0, "ABILITY_BEAST_BOOST": 28.0,
        "ABILITY_MOODY": 10.0,
    }
    tbl = doubles_special if is_doubles else singles_special
    protean_rating = ability_ratings.get("ABILITY_PROTEAN", 8)

    # Evaluate each candidate ability in isolation so aiRating and trait never cross slots.
    best_score = -9999.0
    for ab in non_none:
        if ab == "ABILITY_TRUANT":
            score = -255.0 if not is_doubles else -195.0
        elif ab == "ABILITY_SLOW_START":
            score = -235.0 if not is_doubles else -180.0
        elif ab == "ABILITY_DEFEATIST":
            score = -95.0
        else:
            raw_r = ability_ratings.get(ab, 0)
            # Upstream abilities.h leaves Libero and Friend Guard at aiRating=0; normalize them
            # onto their functional equivalents so per-ability evaluation never under-rates them.
            if ab == "ABILITY_LIBERO" and raw_r == 0:
                raw_r = protean_rating
            elif ab == "ABILITY_FRIEND_GUARD" and is_doubles and raw_r == 0:
                raw_r = 7
            trait = max(tbl.get(ab, 0.0), za_ab_bonus.get(ab, 0.0))
            score = raw_r * 2.2 + trait
        if score > best_score:
            best_score = score
    # Returns the single strongest ability's independent score.
    return best_score


def compute_relative_score(rec: SpeciesRecord, ability_ratings: dict[str, int]) -> float:
    """Compute a pure stat+type+ability baseline score taking the best single ability.

    Args:
      rec: Species record to evaluate.
      ability_ratings: Mapping of ABILITY_* symbol to ROM aiRating integer.
    Returns:
      Maximum single-ability relative score across rec's candidate abilities.
    """
    raw = _calc_stat_core(
        rec.base_hp, rec.base_atk, rec.base_def, rec.base_spa, rec.base_spd, rec.base_spe,
        is_doubles=False,
    )
    if rec.can_evolve:
        evio = _calc_stat_core(
            rec.base_hp, rec.base_atk, int(rec.base_def * 1.38), rec.base_spa,
            int(rec.base_spd * 1.38), rec.base_spe, is_doubles=False,
        ) - 10.0
        core = max(raw - 16.0, evio)
    else:
        core = raw
    off_norm = compute_offensive_stab_score(rec.types, inverse=False)

    # Evaluate each candidate ability independently and keep the highest-scoring slot.
    best = -9999.0
    for ab in _candidate_abilities(rec):
        ab_tup = () if ab == "ABILITY_NONE" else (ab,)
        cand = (
            core
            + compute_defensive_type_score(rec.types, ab_tup, inverse=False)
            + off_norm
            + _compute_ability_score(ab_tup, ability_ratings, is_doubles=False)
        )
        if cand > best:
            best = cand
    # Guaranteed finite score because _candidate_abilities is always non-empty.
    return best


def _match_showdown(sym: str, sd: dict[str, dict[str, str]]) -> dict[str, str] | None:
    """Map a ROM SPECIES_* symbol onto its Showdown formats-data.ts key if present."""
    raw = sym.removeprefix("SPECIES_").lower()
    explicit_map = {
        "vivillon_icy_snow": "vivillon",
        "florges_red": "florges",
        "furfrou_natural": "furfrou",
        "polteageist_phony": "polteageist",
        "alcremie_strawberry_vanilla_cream": "alcremie",
        "eiscue_ice": "eiscue",
        "greninja_battle_bond": "greninjabond",
        "meowstic_f": "meowsticf",
        "zygarde_10_aura_break": "zygarde10",
        "zygarde_10_power_construct": "zygarde10",
        "zygarde_50_power_construct": "zygarde",
        "minior_core_red": "minior",
        "toxtricity_low_key": "toxtricitylowkey",
        "maushold_three": "maushold",
        "squawkabilly_green": "squawkabilly",
        "squawkabilly_yellow": "squawkabillyyellow",
        "sinistcha_unremarkable": "sinistcha",
        "darmanitan_standard": "darmanitan",
        "darmanitan_galar_standard": "darmanitangalar",
        "urshifu_single_strike": "urshifu",
        "urshifu_rapid_strike": "urshifurapidstrike",
        "palafin_zero": "palafin",
        "palafin_hero": "palafinhero",
        "wishiwashi_solo": "wishiwashi",
        "wishiwashi_school": "wishiwashischool",
        "basculegion_m": "basculegion",
        "basculegion_f": "basculegionf",
        "oinkologne_m": "oinkologne",
        "oinkologne_f": "oinkolognef",
        "indeedee_m": "indeedee",
        "indeedee_f": "indeedeef",
        "tauros_paldea_combat": "taurospaldeacombat",
        "tauros_paldea_blaze": "taurospaldeablaze",
        "tauros_paldea_aqua": "taurospaldeaaqua",
        "ogerpon_teal": "ogerpon",
        "ogerpon_wellspring": "ogerponwellspring",
        "ogerpon_hearthflame": "ogerponhearthflame",
        "ogerpon_cornerstone": "ogerponcornerstone",
        "terapagos_normal": "terapagos",
        "terapagos_terastal": "terapagosterastal",
        "terapagos_stellar": "terapagosstellar",
    }
    if raw in explicit_map and explicit_map[raw] in sd:
        return sd[explicit_map[raw]]

    cands = [raw.replace("_", "")]
    swaps = (
        ("_alola", "alola"), ("_galar", "galar"), ("_hisui", "hisui"), ("_paldea", "paldea"),
        ("_mega_x", "megax"), ("_mega_y", "megay"), ("_mega_z", "megaz"), ("_mega", "mega"),
        ("_gmax", "gmax"), ("_therian", "therian"), ("_incarnate", ""),
        ("_origin", "origin"), ("_altered", ""), ("_crowned", "crowned"), ("_hero", ""),
        ("_single_strike", ""), ("_rapid_strike", "rapidstrike"),
        ("_dusk_mane", "duskmane"), ("_dawn_wings", "dawnwings"), ("_ultra", "ultra"),
        ("_shadow", "shadow"), ("_ice", "ice"),
        ("_land", ""), ("_sky", "sky"),
        ("_standard", ""), ("_zen", "zen"),
        ("_shield", ""), ("_blade", "blade"),
        ("_disguised", ""), ("_busted", ""),
        ("_normal", ""), ("_overcast", ""), ("_sunshine", "sunshine"),
        ("_solo", ""), ("_school", "school"),
        ("_zero", ""), ("_full_belly", ""), ("_hangry", ""),
        ("_midday", ""), ("_midnight", "midnight"), ("_dusk", "dusk"),
        ("_amped", ""), ("_low_key", "lowkey"),
        ("_baile", ""), ("_pom_pom", "pompom"), ("_pau", "pau"), ("_sensu", "sensu"),
        ("_teal", ""), ("_wellspring", "wellspring"), ("_hearthflame", "hearthflame"), ("_cornerstone", "cornerstone"),
        ("_m", ""), ("_f", "f"), ("_male", ""), ("_female", "f"),
        ("_red_striped", ""), ("_blue_striped", ""), ("_white_striped", "whitestriped"),
        ("_spring", ""), ("_average", ""), ("_small", "small"), ("_large", "large"), ("_super", "super"),
        ("_50", ""), ("_10", "10"), ("_complete", "complete"),
        ("_ordinary", ""), ("_resolute", "resolute"),
        ("_aria", ""), ("_pirouette", "pirouette"),
        ("_confined", ""), ("_unbound", "unbound"),
        ("_neutral", ""), ("_active", ""),
        ("_curly", ""), ("_droopy", ""), ("_stretchy", ""),
        ("_two_segment", ""), ("_three_segment", ""),
        ("_family_of_four", ""), ("_family_of_three", ""),
        ("_east", ""), ("_west", ""), ("_plant", ""), ("_sandy", "sandy"), ("_trash", "trash"),
        ("_primal", "primal"), ("_eternamax", "eternamax"),
    )
    for old, new in swaps:
        if raw.endswith(old):
            cands.append((raw[: -len(old)] + new).replace("_", ""))
    for cand in cands:
        if cand in sd:
            return sd[cand]
    return None


def _parse_gen9_level_up_learnsets(repo_root: pathlib.Path) -> dict[str, list[str]]:
    """Parse LevelUpMove arrays from src/data/pokemon/level_up_learnsets/gen_9.h."""
    gen9_path = repo_root / "src" / "data" / "pokemon" / "level_up_learnsets" / "gen_9.h"
    if not gen9_path.is_file():
        raise FileNotFoundError(f"gen_9 level-up learnsets not found: {gen9_path}")
    text = gen9_path.read_text(encoding="utf-8")
    learnsets: dict[str, list[str]] = {}
    pat = re.compile(
        r"static const struct LevelUpMove\s+(s[A-Za-z0-9_]+LevelUpLearnset)\s*\[\]\s*=\s*\{(.*?)\};",
        re.DOTALL,
    )
    for match in pat.finditer(text):
        learnsets[match.group(1)] = re.findall(r"LEVEL_UP_MOVE\([^,]+,\s*(MOVE_[A-Z0-9_]+)\)", match.group(2))
    return learnsets


def _parse_z_move_effects(
    cpp: str, repo_root: pathlib.Path, str_defs: list[str]
) -> dict[str, set[str]]:
    """Preprocess moves_info.h and map Z_EFFECT_* constants to the set of MOVE_* symbols using them."""
    moves_pp = run_cpp(
        cpp,
        repo_root,
        """
        #include "config/general.h"
        #include "config/battle.h"
        #include "config/pokemon.h"
        #include "constants/moves.h"
        #include "constants/battle.h"
        #include "constants/pokemon.h"
        #include "constants/battle_z_move_effects.h"
        #include "data/moves_info.h"
        """,
        extra_defs=str_defs + ["-DGUARD_CUSTOM_BALANCE_H", "-DGUARD_GLOBAL_H"],
    )
    by_effect: dict[str, set[str]] = {}
    for sym, block in extract_designated_entries(moves_pp, "MOVE_"):
        zm = re.search(r"\.zMove\s*=\s*\{([^}]*)\}", block)
        if not zm:
            continue
        ze = re.search(r"\.effect\s*=\s*(Z_EFFECT_[A-Z0-9_]+)", zm.group(1))
        if ze:
            by_effect.setdefault(ze.group(1), set()).add(sym)
    return by_effect


def _compute_movepool_scores(
    pool: set[str],
    rec: SpeciesRecord,
    z_effects_by_kind: dict[str, set[str]] | None = None,
) -> tuple[float, float, dict[str, bool]]:
    """Evaluate Singles/Doubles competitive movepool value and gimmick aptitude flags."""
    s_pts = 0.0
    d_pts = 0.0
    flags: dict[str, bool] = {}

    if "MOVE_STEALTH_ROCK" in pool:
        s_pts += 12.0
    if "MOVE_SPIKES" in pool or "MOVE_CEASELESS_EDGE" in pool:
        s_pts += 10.0
    if "MOVE_STICKY_WEB" in pool:
        s_pts += 14.0
    if pool & {"MOVE_RAPID_SPIN", "MOVE_DEFOG", "MOVE_MORTAL_SPIN", "MOVE_TIDY_UP", "MOVE_COURT_CHANGE"}:
        s_pts += 10.0

    reliable_rec = {
        "MOVE_RECOVER", "MOVE_ROOST", "MOVE_SOFT_BOILED", "MOVE_SLACK_OFF",
        "MOVE_SHORE_UP", "MOVE_MILK_DRINK", "MOVE_HEAL_ORDER", "MOVE_STRENGTH_SAP",
        "MOVE_SYNTHESIS", "MOVE_MOONLIGHT", "MOVE_MORNING_SUN", "MOVE_WISH",
    }
    if pool & reliable_rec:
        s_pts += 16.0
        d_pts += 5.0

    top_setup = {
        "MOVE_SHELL_SMASH", "MOVE_QUIVER_DANCE", "MOVE_SHIFT_GEAR", "MOVE_VICTORY_DANCE",
        "MOVE_GEOMANCY", "MOVE_TAIL_GLOW", "MOVE_CLANGOROUS_SOUL",
    }
    good_setup = {
        "MOVE_DRAGON_DANCE", "MOVE_SWORDS_DANCE", "MOVE_NASTY_PLOT", "MOVE_CALM_MIND",
        "MOVE_BULK_UP", "MOVE_BELLY_DRUM", "MOVE_COIL", "MOVE_TORCH_SONG",
        "MOVE_TIDY_UP", "MOVE_NO_RETREAT",
    }
    if pool & top_setup:
        s_pts += 22.0
        d_pts += 10.0
    elif pool & good_setup:
        s_pts += 14.0
        d_pts += 7.0

    pivots = {
        "MOVE_U_TURN", "MOVE_VOLT_SWITCH", "MOVE_FLIP_TURN",
        "MOVE_PARTING_SHOT", "MOVE_CHILLY_RECEPTION", "MOVE_SHED_TAIL",
    }
    if pool & pivots:
        s_pts += 12.0
        d_pts += 9.0
    if "MOVE_PARTING_SHOT" in pool:
        d_pts += 14.0

    strong_prio = {
        "MOVE_EXTREME_SPEED", "MOVE_SUCKER_PUNCH", "MOVE_FIRST_IMPRESSION", "MOVE_JET_PUNCH",
        "MOVE_THUNDERCLAP", "MOVE_GRASSY_GLIDE", "MOVE_BULLET_PUNCH", "MOVE_AQUA_JET",
        "MOVE_MACH_PUNCH", "MOVE_ICE_SHARD", "MOVE_SHADOW_SNEAK", "MOVE_ACCELEROCK",
        "MOVE_WATER_SHURIKEN",
    }
    if pool & strong_prio:
        s_pts += 10.0
        d_pts += 9.0

    if "MOVE_KNOCK_OFF" in pool:
        s_pts += 10.0
        d_pts += 5.0
    if "MOVE_ENCORE" in pool or "MOVE_TAUNT" in pool:
        s_pts += 6.0
        d_pts += 9.0

    if "MOVE_FAKE_OUT" in pool:
        s_pts += 4.0
        d_pts += 22.0
    if "MOVE_FOLLOW_ME" in pool or "MOVE_RAGE_POWDER" in pool:
        d_pts += 32.0
    if "MOVE_TAILWIND" in pool:
        d_pts += 18.0
    if "MOVE_TRICK_ROOM" in pool:
        d_pts += 22.0 if rec.base_spe <= 65 else 13.0
    if "MOVE_WIDE_GUARD" in pool:
        d_pts += 15.0
    if "MOVE_HELPING_HAND" in pool:
        d_pts += 6.0
    if pool & {"MOVE_ICY_WIND", "MOVE_ELECTROWEB", "MOVE_SNARL"}:
        d_pts += 9.0
    if "MOVE_SPORE" in pool or "MOVE_DARK_VOID" in pool:
        # Champions 1-2 turn sleep cap moderates sleep utility ceiling.
        s_pts += 14.0
        d_pts += 20.0
    elif "MOVE_SLEEP_POWDER" in pool or "MOVE_YAWN" in pool:
        s_pts += 6.0
        d_pts += 7.0
    if pool & {"MOVE_DECORATE", "MOVE_COACHING", "MOVE_INSTRUCT", "MOVE_AFTER_YOU", "MOVE_POLLEN_PUFF", "MOVE_ALLY_SWITCH"}:
        d_pts += 11.0

    spread_nukes = {
        "MOVE_HEAT_WAVE", "MOVE_DAZZLING_GLEAM", "MOVE_ROCK_SLIDE", "MOVE_EARTHQUAKE",
        "MOVE_BLIZZARD", "MOVE_ERUPTION", "MOVE_WATER_SPOUT", "MOVE_HYPER_VOICE",
        "MOVE_ASTRAL_BARRAGE", "MOVE_GLACIAL_LANCE", "MOVE_MAKE_IT_RAIN",
        "MOVE_PRECIPICE_BLADES", "MOVE_ORIGIN_PULSE", "MOVE_BLEAKWIND_STORM",
        "MOVE_WILDBOLT_STORM", "MOVE_SANDSEAR_STORM", "MOVE_SPRINGTIDE_STORM",
        "MOVE_EXPANDING_FORCE", "MOVE_MUDDY_WATER", "MOVE_DISCHARGE",
        "MOVE_MATCHA_GOTCHA", "MOVE_LAVA_PLUME",
    }
    if pool & spread_nukes:
        d_pts += 8.0
    flags["has_tera_spread_nuke"] = bool(pool & (spread_nukes | {"MOVE_DRAGON_ENERGY", "MOVE_SURF", "MOVE_SLUDGE_WAVE"}))
    flags["has_hp_spread_nuke"] = bool(pool & {"MOVE_ERUPTION", "MOVE_WATER_SPOUT", "MOVE_DRAGON_ENERGY"})
    flags["has_normal_z_nuke"] = ("TYPE_NORMAL" in rec.types) and bool(pool & {
        "MOVE_GIGA_IMPACT", "MOVE_HYPER_BEAM", "MOVE_BLOOD_MOON", "MOVE_BOOMBURST",
        "MOVE_DOUBLE_EDGE", "MOVE_EXTREME_SPEED", "MOVE_BODY_SLAM", "MOVE_FACADE",
        "MOVE_LAST_RESORT", "MOVE_HYPER_VOICE", "MOVE_TRI_ATTACK", "MOVE_RETURN",
        "MOVE_FRUSTRATION", "MOVE_EXPLOSION", "MOVE_SELF_DESTRUCT", "MOVE_MULTI_ATTACK",
        "MOVE_TERA_STARSTORM", "MOVE_POPULATION_BOMB",
    })
    flags["has_ground_z_doubles"] = ("TYPE_GROUND" in rec.types) and bool(pool & {
        "MOVE_EARTHQUAKE", "MOVE_PRECIPICE_BLADES", "MOVE_HEADLONG_RUSH", "MOVE_HIGH_HORSEPOWER",
    })

    if pool & {"MOVE_FISHIOUS_REND", "MOVE_BOLT_BEAK"}:
        # 160 BP when moving first (still potent after Champions 85->80 trim).
        s_pts += 24.0
        d_pts += 18.0
    if "MOVE_POPULATION_BOMB" in pool:
        s_pts += 16.0
        d_pts += 14.0

    flags["has_flying_attack"] = bool(pool & {
        "MOVE_BRAVE_BIRD", "MOVE_HURRICANE", "MOVE_AIR_SLASH", "MOVE_DUAL_WINGBEAT",
        "MOVE_ACROBATICS", "MOVE_BOUNCE", "MOVE_FLY", "MOVE_DRILL_PECK",
        "MOVE_AEROBLAST", "MOVE_DRAGON_ASCENT", "MOVE_BLEAKWIND_STORM",
        "MOVE_OBLIVION_WING", "MOVE_SKY_ATTACK",
    })
    flags["has_hustle_aerial_ace"] = ("MOVE_AERIAL_ACE" in pool and rec.base_atk >= 85)
    flags["has_steel_or_ground_attack"] = bool(pool & {
        "MOVE_IRON_HEAD", "MOVE_FLASH_CANNON", "MOVE_METEOR_MASH", "MOVE_HEAVY_SLAM",
        "MOVE_EARTHQUAKE", "MOVE_HIGH_HORSEPOWER", "MOVE_EARTH_POWER", "MOVE_HEADLONG_RUSH",
        "MOVE_PRECIPICE_BLADES", "MOVE_SANDSEAR_STORM", "MOVE_STOMPING_TANTRUM",
        "MOVE_MAKE_IT_RAIN", "MOVE_STEEL_BEAM",
    })
    ze = z_effects_by_kind or {}
    z_all_stats = ze.get("Z_EFFECT_ALL_STATS_UP_1", {
        "MOVE_CONVERSION", "MOVE_TRICK_OR_TREAT", "MOVE_FORESTS_CURSE",
        "MOVE_GEOMANCY", "MOVE_CELEBRATE", "MOVE_HAPPY_HOUR", "MOVE_HOLD_HANDS",
    }) - {"MOVE_SKETCH", "MOVE_PURIFY"}
    z_spd_up_1 = ze.get("Z_EFFECT_SPD_UP_1", set())
    z_spd_up_2 = ze.get("Z_EFFECT_SPD_UP_2", {
        "MOVE_TRICK", "MOVE_SWITCHEROO", "MOVE_SNATCH", "MOVE_RECYCLE", "MOVE_ME_FIRST",
    })
    z_atk_up_3 = ze.get("Z_EFFECT_ATK_UP_3", {"MOVE_SPLASH"})
    z_atk_up_2 = ze.get("Z_EFFECT_ATK_UP_2", {"MOVE_MIRROR_MOVE"})
    z_recover_hp = ze.get("Z_EFFECT_RECOVER_HP", {"MOVE_BELLY_DRUM", "MOVE_FILLET_AWAY"})
    z_replace_hp = ze.get("Z_EFFECT_RESTORE_REPLACEMENT_HP", {"MOVE_PARTING_SHOT", "MOVE_MEMENTO"})
    z_follow_me = ze.get("Z_EFFECT_FOLLOW_ME", {"MOVE_DESTINY_BOND"})
    z_boost_crits = ze.get("Z_EFFECT_BOOST_CRITS", {"MOVE_TAILWIND", "MOVE_HEART_SWAP", "MOVE_ACUPRESSURE"})

    flags["has_z_omniboost"] = bool(pool & z_all_stats)
    flags["has_z_belly_drum"] = bool(pool & (z_recover_hp & {"MOVE_BELLY_DRUM", "MOVE_FILLET_AWAY"}))
    flags["has_z_splash"] = bool(pool & z_atk_up_3)
    flags["has_z_mirror_move"] = bool(pool & z_atk_up_2)
    flags["has_z_sleep_speed"] = bool(
        pool & (z_spd_up_1 & {"MOVE_HYPNOSIS", "MOVE_LOVELY_KISS"})
    ) or bool(pool & {"MOVE_HYPNOSIS", "MOVE_LOVELY_KISS"})
    flags["has_z_spd2_status"] = bool(
        pool & (z_spd_up_2 & {"MOVE_TRICK", "MOVE_SWITCHEROO", "MOVE_SNATCH", "MOVE_ME_FIRST"})
    )
    flags["has_z_parting_heal"] = bool(pool & z_replace_hp)
    flags["has_z_destiny_redirect"] = bool(pool & (z_follow_me & {"MOVE_DESTINY_BOND"}))
    # Store pure move-only prerequisites; ability-dependent pairings (Swift Swim, Chlorophyll,
    # Solar Power, Contrary) are resolved strictly per candidate ability in Step 6.
    z_weather_setup_moves = {"MOVE_TAIL_GLOW", "MOVE_QUIVER_DANCE", "MOVE_NASTY_PLOT"}
    flags["has_rain_dance_setup"] = ("MOVE_RAIN_DANCE" in pool) and bool(pool & z_weather_setup_moves)
    flags["has_sunny_day_setup"] = ("MOVE_SUNNY_DAY" in pool) and bool(pool & z_weather_setup_moves)
    flags["has_top_setup"] = bool(pool & top_setup)
    flags["has_stat_drop_nuke"] = bool(
        pool & {
            "MOVE_LEAF_STORM", "MOVE_DRACO_METEOR", "MOVE_OVERHEAT",
            "MOVE_FLEUR_CANNON", "MOVE_SUPERPOWER", "MOVE_V_CREATE",
        }
    )
    flags["has_z_nature_power"] = ("MOVE_NATURE_POWER" in pool)
    flags["has_z_tailwind"] = ("MOVE_TAILWIND" in pool)
    flags["has_z_crit_combo"] = bool(pool & (z_boost_crits & {"MOVE_TAILWIND", "MOVE_ACUPRESSURE", "MOVE_HEART_SWAP"}))
    flags["has_z_ice_two_turn"] = bool(pool & {"MOVE_FREEZE_SHOCK", "MOVE_ICE_BURN"})
    flags["has_z_sky_attack"] = ("MOVE_SKY_ATTACK" in pool)
    flags["has_z_ghost_two_turn"] = bool(pool & {"MOVE_PHANTOM_FORCE", "MOVE_SHADOW_FORCE"})
    flags["has_z_fly_two_turn"] = bool(pool & {"MOVE_FLY", "MOVE_BOUNCE"})
    flags["has_z_charge_special"] = bool(pool & {"MOVE_METEOR_BEAM", "MOVE_ELECTRO_SHOT"})
    flags["has_z_solar_lure"] = bool(pool & {"MOVE_SOLAR_BEAM", "MOVE_SOLAR_BLADE"})
    flags["has_z_dig"] = ("MOVE_DIG" in pool)
    flags["has_z_v_create"] = ("MOVE_V_CREATE" in pool)

    z_nuke_buckets = (
        {"MOVE_DRACO_METEOR", "MOVE_OUTRAGE", "MOVE_CLANGING_SCALES"},
        {"MOVE_OVERHEAT", "MOVE_FIRE_BLAST", "MOVE_FLARE_BLITZ", "MOVE_V_CREATE", "MOVE_PYRO_BALL", "MOVE_ARMOR_CANNON"},
        {"MOVE_LEAF_STORM", "MOVE_SOLAR_BEAM", "MOVE_SOLAR_BLADE", "MOVE_POWER_WHIP", "MOVE_WOOD_HAMMER"},
        {"MOVE_HYDRO_PUMP", "MOVE_WAVE_CRASH", "MOVE_WATER_SPOUT"},
        {"MOVE_THUNDER", "MOVE_THUNDERBOLT", "MOVE_VOLT_TACKLE", "MOVE_BOLT_STRIKE", "MOVE_PLASMA_FISTS", "MOVE_ELECTRO_SHOT", "MOVE_WILD_CHARGE", "MOVE_SUPERCELL_SLAM"},
        {"MOVE_FOCUS_BLAST", "MOVE_HIGH_JUMP_KICK", "MOVE_CLOSE_COMBAT", "MOVE_SUPERPOWER", "MOVE_DYNAMIC_PUNCH"},
        {"MOVE_FLEUR_CANNON", "MOVE_PLAY_ROUGH", "MOVE_MOONBLAST"},
        {"MOVE_STEEL_BEAM", "MOVE_MAKE_IT_RAIN", "MOVE_IRON_TAIL", "MOVE_METEOR_MASH"},
        {"MOVE_HEAD_SMASH", "MOVE_STONE_EDGE", "MOVE_METEOR_BEAM"},
        {"MOVE_HURRICANE", "MOVE_BRAVE_BIRD", "MOVE_DRAGON_ASCENT", "MOVE_SKY_ATTACK", "MOVE_FLY", "MOVE_BOUNCE"},
        {"MOVE_BLIZZARD", "MOVE_FREEZE_SHOCK", "MOVE_ICE_BURN"},
        {"MOVE_GUNK_SHOT", "MOVE_BELCH"},
        {"MOVE_MEGAHORN", "MOVE_BUG_BUZZ"},
        {"MOVE_GIGA_IMPACT", "MOVE_HYPER_BEAM", "MOVE_BLOOD_MOON", "MOVE_DOUBLE_EDGE", "MOVE_BOOMBURST"},
        {"MOVE_EARTHQUAKE", "MOVE_HEADLONG_RUSH", "MOVE_HIGH_HORSEPOWER", "MOVE_PRECIPICE_BLADES"},
        {"MOVE_PHANTOM_FORCE", "MOVE_SHADOW_FORCE", "MOVE_POLTERGEIST", "MOVE_ASTRAL_BARRAGE"},
        {"MOVE_HYPERSPACE_FURY", "MOVE_FOUL_PLAY", "MOVE_DARK_PULSE", "MOVE_KNOCK_OFF"},
        {"MOVE_PSYCHO_BOOST", "MOVE_FUTURE_SIGHT", "MOVE_EXPANDING_FORCE"},
    )
    high_impact_nukes = {
        "MOVE_DRACO_METEOR", "MOVE_OVERHEAT", "MOVE_LEAF_STORM", "MOVE_FLEUR_CANNON",
        "MOVE_STEEL_BEAM", "MOVE_MAKE_IT_RAIN", "MOVE_HEAD_SMASH", "MOVE_GIGA_IMPACT",
        "MOVE_HYPER_BEAM", "MOVE_OUTRAGE", "MOVE_HIGH_JUMP_KICK", "MOVE_FOCUS_BLAST",
        "MOVE_HYDRO_PUMP", "MOVE_FIRE_BLAST", "MOVE_HURRICANE", "MOVE_BLIZZARD",
        "MOVE_THUNDER", "MOVE_GUNK_SHOT", "MOVE_MEGAHORN", "MOVE_STONE_EDGE",
        "MOVE_V_CREATE", "MOVE_CLOSE_COMBAT", "MOVE_FLARE_BLITZ", "MOVE_BRAVE_BIRD",
        "MOVE_WAVE_CRASH", "MOVE_HEADLONG_RUSH", "MOVE_PYRO_BALL", "MOVE_BLOOD_MOON",
        "MOVE_VOLT_TACKLE", "MOVE_BOLT_STRIKE", "MOVE_PLASMA_FISTS", "MOVE_HYPERSPACE_FURY",
        "MOVE_PSYCHO_BOOST", "MOVE_ARMOR_CANNON", "MOVE_DRAGON_ASCENT", "MOVE_CLANGING_SCALES",
        "MOVE_SUPERPOWER", "MOVE_FREEZE_SHOCK", "MOVE_ICE_BURN", "MOVE_METEOR_BEAM",
        "MOVE_ELECTRO_SHOT", "MOVE_SKY_ATTACK", "MOVE_THUNDERBOLT",
    }
    flags["has_z_nuke"] = bool(pool & high_impact_nukes)
    flags["has_z_multi_coverage"] = sum(1 for bucket in z_nuke_buckets if pool & bucket) >= 3
    flags["has_espeed_or_boomburst"] = bool(pool & {"MOVE_EXTREME_SPEED", "MOVE_BOOMBURST"})
    flags["has_extreme_speed"] = ("MOVE_EXTREME_SPEED" in pool)
    flags["has_boomburst"] = ("MOVE_BOOMBURST" in pool)
    flags["has_setup"] = bool(pool & (top_setup | good_setup))
    flags["has_tera_setup"] = bool(
        pool & (top_setup | good_setup | {"MOVE_CURSE", "MOVE_IRON_DEFENSE", "MOVE_STORED_POWER", "MOVE_POWER_TRIP"})
    )
    flags["has_stored_power"] = bool(pool & {"MOVE_STORED_POWER", "MOVE_POWER_TRIP"})
    flags["has_recovery"] = bool(pool & reliable_rec)
    flags["has_fake_out"] = ("MOVE_FAKE_OUT" in pool)
    flags["has_spore_or_sleep_powder"] = bool(pool & {"MOVE_SPORE", "MOVE_SLEEP_POWDER"})
    flags["has_rage_powder"] = ("MOVE_RAGE_POWDER" in pool)
    flags["has_tailwind"] = ("MOVE_TAILWIND" in pool)
    flags["has_trick_room"] = ("MOVE_TRICK_ROOM" in pool)
    flags["has_dual_screens"] = ("MOVE_REFLECT" in pool and "MOVE_LIGHT_SCREEN" in pool)
    flags["has_burn_up"] = ("MOVE_BURN_UP" in pool)
    flags["has_double_shock"] = ("MOVE_DOUBLE_SHOCK" in pool)
    flags["has_rage_fist"] = ("MOVE_RAGE_FIST" in pool)
    flags["has_draining_kiss"] = ("MOVE_DRAINING_KISS" in pool)
    # High-impact non-priority, non-multi-hit BP < 60 moves boosted by the ROM BP-60 Tera floor.
    flags["has_tera_bp60_strong"] = bool(pool & {
        "MOVE_DRAINING_KISS", "MOVE_POWER_UP_PUNCH", "MOVE_TRAILBLAZE", "MOVE_FLAME_CHARGE",
        "MOVE_RAPID_SPIN", "MOVE_MORTAL_SPIN", "MOVE_SALT_CURE", "MOVE_NUZZLE", "MOVE_ACID_SPRAY",
    })
    flags["has_tera_bp60_util"] = bool(pool & {
        "MOVE_CLEAR_SMOG", "MOVE_ICY_WIND", "MOVE_ELECTROWEB", "MOVE_SNARL",
        "MOVE_CHILLING_WATER", "MOVE_BULLDOZE", "MOVE_STRUGGLE_BUG", "MOVE_CHARGE_BEAM",
    })
    # True Tera-defining priority, multi-hit, spread, or signature nukes magnified by 2.0x STAB.
    flags["has_tera_sig_nuke"] = bool(pool & {
        "MOVE_SUCKER_PUNCH", "MOVE_SURGING_STRIKES", "MOVE_WICKED_BLOW", "MOVE_RAGE_FIST",
        "MOVE_WATER_SPOUT", "MOVE_ERUPTION", "MOVE_ASTRAL_BARRAGE", "MOVE_GLACIAL_LANCE",
        "MOVE_FISHIOUS_REND", "MOVE_BOLT_BEAK", "MOVE_BLOOD_MOON", "MOVE_ELECTRO_DRIFT",
        "MOVE_COLLISION_COURSE", "MOVE_MAKE_IT_RAIN", "MOVE_THUNDERCLAP", "MOVE_GRASSY_GLIDE",
        "MOVE_JET_PUNCH", "MOVE_BULLET_PUNCH", "MOVE_AQUA_JET", "MOVE_FIRST_IMPRESSION",
        "MOVE_IVY_CUDGEL", "MOVE_POPULATION_BOMB", "MOVE_KOWTOW_CLEAVE", "MOVE_TORCH_SONG",
        "MOVE_FLOWER_TRICK", "MOVE_LAST_RESPECTS",
    })
    flags["has_hyper_voice"] = ("MOVE_HYPER_VOICE" in pool)
    # Shallow natural attacking coverage unlocked by Tera Blast (e.g. mono-Electric/Ghost/Grass/Fire-Bug).
    tset = set(rec.types)
    ice_cov = {"MOVE_ICE_BEAM", "MOVE_BLIZZARD", "MOVE_FREEZE_DRY", "MOVE_ICE_PUNCH", "MOVE_ICICLE_CRASH", "MOVE_TRIPLE_AXEL"}
    ground_cov = {"MOVE_EARTHQUAKE", "MOVE_EARTH_POWER", "MOVE_HIGH_HORSEPOWER", "MOVE_SCORCHING_SANDS", "MOVE_HEADLONG_RUSH", "MOVE_STOMPING_TANTRUM"}
    fight_fairy_cov = {"MOVE_FOCUS_BLAST", "MOVE_AURA_SPHERE", "MOVE_MOONBLAST", "MOVE_DAZZLING_GLEAM", "MOVE_CLOSE_COMBAT", "MOVE_SECRET_SWORD", "MOVE_ALLURING_VOICE"}
    fire_rock_ground_cov = ground_cov | {
        "MOVE_FLAMETHROWER", "MOVE_FIRE_BLAST", "MOVE_MYSTICAL_FIRE", "MOVE_HEAT_WAVE",
        "MOVE_POWER_GEM", "MOVE_ROCK_SLIDE", "MOVE_STONE_EDGE", "MOVE_SCALD", "MOVE_SURF", "MOVE_HYDRO_PUMP",
    }
    flags["has_shallow_tera_blast_cov"] = (
        (tset == {"TYPE_ELECTRIC"} and not bool(pool & (ice_cov | ground_cov | {"MOVE_AURA_SPHERE", "MOVE_FOCUS_BLAST", "MOVE_FLAMETHROWER", "MOVE_SCALD"})))
        or (tset == {"TYPE_GHOST"} and not bool(pool & fight_fairy_cov))
        or (tset == {"TYPE_GRASS"} and not bool(pool & fire_rock_ground_cov))
        or (tset == {"TYPE_FIRE", "TYPE_BUG"} and not bool(pool & (ground_cov | {"MOVE_SCALD", "MOVE_HYDRO_PUMP", "MOVE_POWER_GEM"})))
        or (tset == {"TYPE_ELECTRIC", "TYPE_FLYING"} and not bool(pool & (ice_cov | ground_cov | {"MOVE_HEAT_WAVE", "MOVE_FOCUS_BLAST"})))
    )
    flags["has_phaze"] = bool(pool & {
        "MOVE_ROAR", "MOVE_WHIRLWIND", "MOVE_DRAGON_TAIL", "MOVE_CIRCLE_THROW",
    })
    flags["has_fixed_or_counter"] = bool(pool & {
        "MOVE_SEISMIC_TOSS", "MOVE_NIGHT_SHADE", "MOVE_SUPER_FANG", "MOVE_RUINATION",
        "MOVE_NATURES_MADNESS", "MOVE_COUNTER", "MOVE_MIRROR_COAT", "MOVE_METAL_BURST",
        "MOVE_DESTINY_BOND",
    })
    flags["has_tera_fixed_or_counter"] = bool(pool & {
        "MOVE_SEISMIC_TOSS", "MOVE_NIGHT_SHADE", "MOVE_COUNTER", "MOVE_MIRROR_COAT", "MOVE_METAL_BURST",
    })
    flags["has_ruination"] = ("MOVE_RUINATION" in pool)
    flags["has_electric_stab_nuke"] = (
        "TYPE_ELECTRIC" in rec.types
        and bool(pool & {
            "MOVE_THUNDER", "MOVE_THUNDERBOLT", "MOVE_VOLT_TACKLE", "MOVE_WILD_CHARGE",
            "MOVE_SUPERCELL_SLAM", "MOVE_PLASMA_FISTS", "MOVE_FUSION_BOLT", "MOVE_BOLT_STRIKE",
            "MOVE_ZAP_CANNON", "MOVE_RISING_VOLTAGE", "MOVE_ELECTRO_DRIFT", "MOVE_THUNDERCLAP",
            "MOVE_WILDBOLT_STORM",
        })
    )
    return min(s_pts, 75.0), min(d_pts, 90.0), flags


def _parse_signature_z_moves(repo_root: pathlib.Path) -> dict[str, set[str]]:
    """Parse sSignatureZMoves[] from src/battle_z_move.c into species -> {z_move} links."""
    z_path = repo_root / "src" / "battle_z_move.c"
    if not z_path.is_file():
        raise FileNotFoundError(f"battle_z_move.c not found: {z_path}")
    text = z_path.read_text(encoding="utf-8")
    match = re.search(r"static const struct SignatureZMove sSignatureZMoves\[\]\s*=\s*\{(.*?)\};", text, re.DOTALL)
    if not match:
        raise ValueError("Could not locate sSignatureZMoves[] in src/battle_z_move.c")
    sig_z: dict[str, set[str]] = {}
    for row in re.finditer(
        r"\{\s*(SPECIES_[A-Z0-9_]+)\s*,\s*(ITEM_[A-Z0-9_]+)\s*,\s*(MOVE_[A-Z0-9_]+)\s*,\s*(MOVE_[A-Z0-9_]+)\s*\}",
        match.group(1),
    ):
        sig_z.setdefault(row.group(1), set()).add(row.group(4))
    return sig_z


def parse_ability_ratings(cpp: str, repo_root: pathlib.Path, str_defs: list[str]) -> dict[str, int]:
    """Extract ABILITY_* -> aiRating integers from src/data/abilities.h."""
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


def parse_battle_form_tables(
    cpp: str, repo_root: pathlib.Path
) -> tuple[set[str], dict[str, set[str]]]:
    """Extract battle-only form targets and battle-form floor links from form_change_tables.h."""
    battle_targets, floor_links, _, _, _, _ = _parse_form_change_tables_full(cpp, repo_root)
    return battle_targets, floor_links


def _parse_form_change_tables_full(
    cpp: str, repo_root: pathlib.Path
) -> tuple[set[str], dict[str, set[str]], dict[str, set[str]], set[str], dict[str, list[str]], dict[str, set[str]]]:
    """Extract battle-only forms, Tera/switch-in floor links, Mega links, G-Max bases, per-table battle targets, and per-table Mega targets."""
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
    mega_links: dict[str, set[str]] = {}
    gmax_bases: set[str] = set()
    table_battle_targets: dict[str, list[str]] = {}
    table_mega_targets: dict[str, set[str]] = {}

    hdr_pat = re.compile(r"\b(s[A-Za-z0-9_]+FormChangeTable)\s*\[\s*\]\s*=\s*\{")
    pos = 0
    while True:
        match = hdr_pat.search(fct_pp, pos)
        if not match:
            break
        table_name = match.group(1)
        parsed = extract_c_brace_body(fct_pp, match.end() - 1)
        if parsed is None:
            break
        body, pos = parsed
        table_bases: set[str] = set()
        table_floor_targets: set[str] = set()
        table_megas: set[str] = set()
        non_gimmick_battle_targets: list[str] = []
        has_gmax = False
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
                if kind in (
                    "FORM_CHANGE_BATTLE_MEGA_EVOLUTION_ITEM",
                    "FORM_CHANGE_BATTLE_MEGA_EVOLUTION_MOVE",
                    "FORM_CHANGE_BATTLE_ULTRA_BURST",
                    "FORM_CHANGE_BATTLE_PRIMAL_REVERSION",
                ):
                    table_megas.add(target)
                elif kind == "FORM_CHANGE_BATTLE_GIGANTAMAX":
                    has_gmax = True
                elif kind != "FORM_CHANGE_BATTLE_TERASTAL":
                    if target not in non_gimmick_battle_targets:
                        non_gimmick_battle_targets.append(target)

        for target in table_floor_targets - table_bases:
            battle_floor_links.setdefault(target, set()).update(table_bases)
        for base in table_bases:
            if table_megas:
                mega_links.setdefault(base, set()).update(table_megas - table_bases)
            if has_gmax:
                gmax_bases.add(base)
        if non_gimmick_battle_targets:
            table_battle_targets[table_name] = non_gimmick_battle_targets
        if table_megas:
            table_mega_targets[table_name] = set(table_megas)

    filtered_floor_links = {
        target: bases
        for target, bases in battle_floor_links.items()
        if target not in end_battle_bases and bases
    }
    return battle_targets - end_battle_bases, filtered_floor_links, mega_links, gmax_bases, table_battle_targets, table_mega_targets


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
    """Preprocess species_info.h and extract all active canonical species records."""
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
        t_names: list[str] = []
        if tm:
            id_to_type = {v: k for k, v in type_ids.items()}
            for elem in tm.group(1).split(","):
                elem = elem.strip()
                if not elem:
                    continue
                if "?" in elem:
                    try:
                        resolved_id = eval_c_expr(elem, type_ids)
                        if resolved_id in id_to_type:
                            t_names.append(id_to_type[resolved_id])
                            continue
                    except Exception:
                        pass
                found_t = re.findall(r"\b(TYPE_[A-Z0-9_]+)\b", elem)
                if found_t:
                    t_names.append(found_t[0])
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
        lvl_m = re.search(r"\.levelUpLearnset\s*=\s*([A-Za-z0-9_]+)", block)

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
            is_dynamax_banned=_is_true_field(block, "isDynamaxBanned"),
            is_restricted_legendary=_is_true_field(block, "isRestrictedLegendary"),
            is_mythical=_is_true_field(block, "isMythical"),
            level_up_symbol=lvl_m.group(1) if lvl_m else "",
        )
    return records


def identify_excluded_and_cosmetic_bases(
    records: dict[int, SpeciesRecord],
    battle_only_targets: set[str],
    alias_map: dict[str, str],
) -> tuple[set[int], dict[int, int]]:
    """Identify excluded forms and map Pass 2 cosmetic duplicates to their canonical base ID."""
    excluded: set[int] = set()
    cosmetic_base_by_variant: dict[int, int] = {}
    canon_battle_targets = {alias_map.get(s, s) for s in battle_only_targets}
    canon_explicit = {alias_map.get(s, s) for s in EXPLICIT_EXCLUDED_SPECIES}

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
            base_sid = sids[0]
            for variant_sid in sids[1:]:
                excluded.add(variant_sid)
                cosmetic_base_by_variant[variant_sid] = base_sid

    return excluded, cosmetic_base_by_variant


def resolve_context_cost(
    base4: tuple[int, int, int, int],
    gimmick_4x4: tuple[tuple[int, int, int, int], ...],
    rule_rows: list[RuleOverrideRow],
    is_doubles: bool,
    is_inverse: bool,
    norm_gimmick_mask: int,
) -> int:
    """Resolve one rule-context cost using the exact 4x4 algorithm mirrored in C."""
    base_idx = (2 if is_inverse else 0) + (1 if is_doubles else 0)
    base = base4[base_idx]
    ctx_g = gimmick_4x4[base_idx]
    best = base if norm_gimmick_mask == 0 else -1000
    strong_count = 0

    for g_idx in range(4):
        if norm_gimmick_mask & (1 << g_idx):
            bonus = ctx_g[g_idx]
            if bonus >= 4:
                strong_count += 1
            cand = base + bonus
            if cand > best:
                best = cand

    # +1 versatility bump when 2+ enabled gimmicks each contribute >= 4 quarters.
    if strong_count >= 2 and best < COST_MAX:
        best += 1

    # Rule overrides are already sorted by specificity descending; first match wins.
    fmt_val = 2 if is_doubles else 1
    inv_val = 2 if is_inverse else 1
    for row in rule_rows:
        if row.format_filter != 0 and row.format_filter != fmt_val:
            continue
        if row.inverse_filter != 0 and row.inverse_filter != inv_val:
            continue
        if (row.required_gimmicks & norm_gimmick_mask) != row.required_gimmicks:
            continue
        best = row.cost_quarter
        break

    return max(COST_MIN, min(COST_MAX, best))


def render_header(
    results: list[SpeciesRankResult],
    rule_overrides: list[RuleOverrideRow],
) -> str:
    """Render src/data/custom/generated_species_rank.h with 4x4 context-separated ROM tables."""
    seen_ids: set[int] = set()
    seen_syms: set[str] = set()
    anchor_lines: list[str] = []
    base_max_lines: list[str] = []
    base_lines: list[list[str]] = [[], [], [], []]
    gimmick_lines: list[list[list[str]]] = [[[], [], [], []] for _ in range(4)]
    flag_lines: list[str] = []

    for row in results:
        if row.species_id in seen_ids or row.symbol in seen_syms:
            raise ValueError(f"Duplicate canonical species emitted: {row.symbol} ({row.species_id})")
        seen_ids.add(row.species_id)
        seen_syms.add(row.symbol)

        anchor_lines.append(f"    [{row.symbol}] = {row.cost_quarter}u,")
        base_max_lines.append(f"    [{row.symbol}] = {row.base_max_cost}u,")
        base_lines[0].append(f"    [{row.symbol}] = {row.s_base}u,")
        base_lines[1].append(f"    [{row.symbol}] = {row.d_base}u,")
        base_lines[2].append(f"    [{row.symbol}] = {row.s_inv}u,")
        base_lines[3].append(f"    [{row.symbol}] = {row.d_inv}u,")
        g_mat = row.gimmick_matrix()
        for ctx_idx in range(4):
            for g_idx in range(4):
                gimmick_lines[ctx_idx][g_idx].append(f"            [{row.symbol}] = {g_mat[ctx_idx][g_idx]},")
        flag_lines.append(f"    [{row.symbol}] = 0x{row.flags:02X}u,")

    rule_lines: list[str] = []
    for ovr in rule_overrides:
        rule_lines.append(
            f"    {{ {ovr.symbol}, {ovr.format_filter}u, {ovr.inverse_filter}u, "
            f"0x{ovr.required_gimmicks:02X}u, {ovr.cost_quarter}u, {ovr.specificity}u, 0u }},"
        )
    if not rule_lines:
        rule_lines.append("    { SPECIES_NONE, 0u, 0u, 0u, 0u, 0u, 0u },")

    ctx_macros = (
        "CUSTOM_SPECIES_RANK_BASE_S_NORMAL",
        "CUSTOM_SPECIES_RANK_BASE_D_NORMAL",
        "CUSTOM_SPECIES_RANK_BASE_S_INVERSE",
        "CUSTOM_SPECIES_RANK_BASE_D_INVERSE",
    )
    gidx_macros = (
        "CUSTOM_SPECIES_RANK_GIDX_MEGA",
        "CUSTOM_SPECIES_RANK_GIDX_Z",
        "CUSTOM_SPECIES_RANK_GIDX_DYNAMAX",
        "CUSTOM_SPECIES_RANK_GIDX_TERA",
    )
    gimmick_block_lines: list[str] = []
    for ctx_idx, ctx_macro in enumerate(ctx_macros):
        gimmick_block_lines.append(f"    [{ctx_macro}] = {{")
        for g_idx, g_macro in enumerate(gidx_macros):
            gimmick_block_lines.append(f"        [{g_macro}] = {{")
            gimmick_block_lines.extend(gimmick_lines[ctx_idx][g_idx])
            gimmick_block_lines.append("        },")
        gimmick_block_lines.append("    },")

    lines = [
        "/* AUTO-GENERATED FILE — DO NOT EDIT DIRECTLY.",
        " * Generated by tools/custom_species_rank/gen_species_rank.py.",
        " * Multi-rule vanilla + Champions Mode (Phase 1/2) 16-tier species rank tables.",
        " * 4 base contexts (S_NORMAL, D_NORMAL, S_INVERSE, D_INVERSE) x 4 gimmicks (MEGA, Z, DYNAMAX, TERA).",
        " *",
        " * Note: SPECIES_NONE (0) is zero-initialized (cost 0, flags 0).",
        " *       SPECIES_EGG equals NUM_SPECIES and is outside array bounds;",
        " *       callers must guard (species == SPECIES_NONE || species >= NUM_SPECIES).",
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
        "#define CUSTOM_SPECIES_RANK_BASE_S_NORMAL   0u",
        "#define CUSTOM_SPECIES_RANK_BASE_D_NORMAL   1u",
        "#define CUSTOM_SPECIES_RANK_BASE_S_INVERSE  2u",
        "#define CUSTOM_SPECIES_RANK_BASE_D_INVERSE  3u",
        "#define CUSTOM_SPECIES_RANK_BASE_COUNT      4u",
        "",
        "#define CUSTOM_SPECIES_RANK_GIDX_MEGA       0u",
        "#define CUSTOM_SPECIES_RANK_GIDX_Z          1u",
        "#define CUSTOM_SPECIES_RANK_GIDX_DYNAMAX    2u",
        "#define CUSTOM_SPECIES_RANK_GIDX_TERA       3u",
        "#define CUSTOM_SPECIES_RANK_GIDX_COUNT      4u",
        "",
        "#define CUSTOM_SPECIES_RANK_NORM_MEGA       (1u << 0)",
        "#define CUSTOM_SPECIES_RANK_NORM_Z          (1u << 1)",
        "#define CUSTOM_SPECIES_RANK_NORM_DYNAMAX    (1u << 2)",
        "#define CUSTOM_SPECIES_RANK_NORM_TERA       (1u << 3)",
        "",
        f"#define CUSTOM_SPECIES_RULE_OVERRIDE_COUNT  {len(rule_overrides)}u",
        "",
        "struct CustomSpeciesRuleOverride",
        "{",
        "    u16 species;",
        "    u8 formatFilter;     /* 0 = any, 1 = singles, 2 = doubles */",
        "    u8 inverseFilter;    /* 0 = any, 1 = normal,  2 = inverse */",
        "    u8 requiredGimmicks; /* bitmask of CUSTOM_SPECIES_RANK_NORM_* */",
        "    u8 costQuarter;      /* [1..40] */",
        "    u8 specificity;      /* higher value wins */",
        "    u8 reserved;",
        "};",
        "",
        "static const u8 sCustomSpeciesCostQuarter[NUM_SPECIES] =",
        "{",
        *anchor_lines,
        "};",
        "",
        "static const u8 sCustomSpeciesBaseMaxCost[NUM_SPECIES] =",
        "{",
        *base_max_lines,
        "};",
        "",
        "static const u8 sCustomSpeciesBaseCost[CUSTOM_SPECIES_RANK_BASE_COUNT][NUM_SPECIES] =",
        "{",
        "    [CUSTOM_SPECIES_RANK_BASE_S_NORMAL] = {",
        *base_lines[0],
        "    },",
        "    [CUSTOM_SPECIES_RANK_BASE_D_NORMAL] = {",
        *base_lines[1],
        "    },",
        "    [CUSTOM_SPECIES_RANK_BASE_S_INVERSE] = {",
        *base_lines[2],
        "    },",
        "    [CUSTOM_SPECIES_RANK_BASE_D_INVERSE] = {",
        *base_lines[3],
        "    },",
        "};",
        "",
        "static const s8 sCustomSpeciesGimmickBonus[CUSTOM_SPECIES_RANK_BASE_COUNT][CUSTOM_SPECIES_RANK_GIDX_COUNT][NUM_SPECIES] =",
        "{",
        *gimmick_block_lines,
        "};",
        "",
        "static const u8 sCustomSpeciesRankFlags[NUM_SPECIES] =",
        "{",
        *flag_lines,
        "};",
        "",
        f"static const struct CustomSpeciesRuleOverride sCustomSpeciesRuleOverrides[{max(1, len(rule_overrides))}] =",
        "{",
        *rule_lines,
        "};",
        "",
        "#endif // GUARD_CUSTOM_GENERATED_SPECIES_RANK_H",
        "",
    ]
    return "\n".join(lines)


def write_atomic_if_changed(output_path: pathlib.Path, content: str) -> bool:
    """Write output atomically, skipping rewrite when bytes are identical."""
    output_path.parent.mkdir(parents=True, exist_ok=True)
    if output_path.is_file() and output_path.read_text(encoding="utf-8") == content:
        return False

    tmp_path = output_path.with_suffix(f"{output_path.suffix}.tmp.{os.getpid()}")
    tmp_path.write_text(content, encoding="utf-8", newline="\n")
    os.replace(tmp_path, output_path)
    return True


def write_host_tsv(tsv_path: pathlib.Path, results: list[SpeciesRankResult]) -> None:
    """Write the host-side species_rank.tsv with backwards-compatible columns 0..13 plus D/Inverse gimmick columns."""
    lines = [
        "species_id\tsymbol\tcost_quarter\ttier\tflags\ts_base\td_base\ts_inv\td_inv"
        "\tg_mega\tg_z\tg_dmax\tg_tera\tbase_max"
        "\tdg_mega\tdg_z\tdg_dmax\tdg_tera"
        "\tsi_mega\tsi_z\tsi_dmax\tsi_tera"
        "\tdi_mega\tdi_z\tdi_dmax\tdi_tera"
    ]
    for row in results:
        lines.append(
            f"{row.species_id}\t{row.symbol}\t{row.cost_quarter}\t{row.tier}\t{row.flags}"
            f"\t{row.s_base}\t{row.d_base}\t{row.s_inv}\t{row.d_inv}"
            f"\t{row.g_mega}\t{row.g_z}\t{row.g_dmax}\t{row.g_tera}\t{row.base_max_cost}"
            f"\t{row.dg_mega}\t{row.dg_z}\t{row.dg_dmax}\t{row.dg_tera}"
            f"\t{row.si_mega}\t{row.si_z}\t{row.si_dmax}\t{row.si_tera}"
            f"\t{row.di_mega}\t{row.di_z}\t{row.di_dmax}\t{row.di_tera}"
        )
    write_atomic_if_changed(tsv_path, "\n".join(lines) + "\n")


def _compute_ability_move_synergy(
    ab: str,
    pool: set[str],
    rec: SpeciesRecord,
) -> tuple[float, float]:
    """Evaluate movepool synergy that applies strictly when a species runs ability `ab`.

    Args:
      ab: Single candidate ABILITY_* symbol being evaluated.
      pool: Legal MOVE_* symbol set for the species.
      rec: Extracted species record providing base stats and evolution stage.
    Returns:
      Pair (singles_bonus, doubles_bonus) in raw score points; (0.0, 0.0) when `ab`
      has no ability-specific movepool multiplier.
    """
    # Only Prankster currently turns status-move suites into +1 priority disruption.
    if ab != "ABILITY_PRANKSTER":
        return 0.0, 0.0

    bst = rec.base_hp + rec.base_atk + rec.base_def + rec.base_spa + rec.base_spd + rec.base_spe
    # Guard against inflating low-BST unevolved babies (e.g. Impidimp, Cottonee, Purrloin).
    if bst < 340:
        return 0.0, 0.0

    # Score distinct high-impact +1 priority status categories present in the learnset.
    ps = 0.0
    pd = 0.0
    if "MOVE_REFLECT" in pool and "MOVE_LIGHT_SCREEN" in pool:
        ps += 14.0
        pd += 18.0
    if pool & {"MOVE_WILL_O_WISP", "MOVE_THUNDER_WAVE"}:
        ps += 10.0
        pd += 12.0
    if pool & {"MOVE_ENCORE", "MOVE_TAUNT", "MOVE_DISABLE", "MOVE_QUASH"}:
        ps += 8.0
        pd += 14.0
        if "MOVE_QUASH" in pool or ({"MOVE_ENCORE", "MOVE_DISABLE"} <= pool):
            pd += 14.0
    if "MOVE_SPIKES" in pool or "MOVE_PARTING_SHOT" in pool:
        ps += 8.0
        pd += 10.0

    # Dampen mid-stage pre-evos below 390 BST while keeping mature Eviolite users (e.g. Murkrow).
    scale = 0.55 if (rec.can_evolve and bst < 390) else 1.0
    # Returns bounded raw score bonuses isolated to the Prankster ability slot.
    return min(ps, 34.0) * scale, min(pd, 50.0) * scale


def _effective_gimmick_offense(
    rec: SpeciesRecord,
    ab: str,
    estats: tuple[int, int, int, int, int, int],
) -> tuple[int, int, int, int]:
    """Compute effective offensive stats for one candidate ability under gimmick rules.

    Separates inherent ability multipliers (active under all gimmicks) from signature
    held items (Light Ball, Thick Club, Deep Sea Tooth) that stay active under
    item-free gimmicks (Dynamax / Tera) but are forfeited under Z-Moves.

    Args:
      rec: Extracted species record.
      ab: Single candidate ABILITY_* symbol being evaluated.
      estats: Un-multiplied combat-form (hp, atk, def, spa, spd, spe) tuple for `ab`.
    Returns:
      Tuple (ab_atk, ab_spa, item_free_atk, item_free_spa).
    """
    _, eatk, _, espa, _, _ = estats
    # Apply inherent single-ability attack/special-attack multipliers.
    ab_atk = eatk
    ab_spa = espa
    if ab in ("ABILITY_HUGE_POWER", "ABILITY_PURE_POWER"):
        ab_atk = min(255, int(eatk * 2.0 + 20))
    elif ab == "ABILITY_WATER_BUBBLE":
        ab_atk = min(220, int(eatk * 1.45))
        ab_spa = min(220, int(espa * 1.45))

    # Layer signature held-item multipliers onto item-free gimmick offense only.
    item_free_atk = ab_atk
    item_free_spa = ab_spa
    if rec.symbol.startswith("SPECIES_MAROWAK") or rec.symbol == "SPECIES_CUBONE":
        item_free_atk = min(230, int(ab_atk * 1.85 + 15))
    elif rec.symbol.startswith("SPECIES_PIKACHU"):
        item_free_atk = min(200, int(ab_atk * 1.80 + 15))
        item_free_spa = min(200, int(ab_spa * 1.80 + 15))
    elif rec.symbol == "SPECIES_CLAMPERL":
        item_free_spa = min(200, int(ab_spa * 1.85 + 15))

    # Returns both item-consuming and item-free offensive peaks for this single ability.
    return ab_atk, ab_spa, item_free_atk, item_free_spa


def _eval_single_ability_base(
    rec: SpeciesRecord,
    ab: str,
    target_rec: SpeciesRecord | None,
    pool: set[str],
    ability_ratings: dict[str, int],
    m_s: float,
    m_d: float,
    sd_s: float,
    sd_d: float,
    ch_s: float,
    ch_d: float,
    off_norm: float,
    off_inv: float,
    inv_extra: float,
) -> tuple[int, int, int, int, float, float, tuple[int, int, int, int, int, int]]:
    """Evaluate one candidate ability independently across all four base rule axes.

    Args:
      rec: Species record being scored.
      ab: Single candidate ABILITY_* symbol (or 'ABILITY_NONE').
      target_rec: Highest-BST combat battle-form linked in form_change_tables.h, if any.
      pool: Full legal MOVE_* set for ability-move synergy evaluation.
      ability_ratings: Mapping of ABILITY_* symbol to ROM aiRating integer.
      m_s: Ability-independent Singles movepool score.
      m_d: Ability-independent Doubles movepool score.
      sd_s: Bounded Showdown Singles signal.
      sd_d: Bounded Showdown Doubles signal.
      ch_s: Champions Mode Singles raw point adjustment.
      ch_d: Champions Mode Doubles raw point adjustment.
      off_norm: Normal-battle offensive STAB coverage score.
      off_inv: Inverse-battle offensive STAB coverage score.
      inv_extra: Extra Inverse Battle Normal-STAB priority/Boomburst bonus.
    Returns:
      Tuple (s_base, d_base, s_inv, d_inv, score_s, score_d, eff_combat_stats) for `ab`.
    """
    hp, atk, df, spa, spd, spe = (
        rec.base_hp, rec.base_atk, rec.base_def, rec.base_spa, rec.base_spd, rec.base_spe
    )
    stat_tax = 0.0

    # Resolve ability-driven combat-form transformations strictly when `ab` triggers them.
    if target_rec is not None:
        if ab == "ABILITY_ZERO_TO_HERO" and target_rec.base_atk > atk:
            hp, atk, df, spa, spd, spe = (
                target_rec.base_hp, target_rec.base_atk, target_rec.base_def,
                target_rec.base_spa, target_rec.base_spd, target_rec.base_spe,
            )
            stat_tax -= 36.0
        elif ab == "ABILITY_SCHOOLING" and target_rec.base_atk > atk:
            hp, atk, df, spa, spd, spe = (
                target_rec.base_hp, target_rec.base_atk, target_rec.base_def,
                target_rec.base_spa, target_rec.base_spd, target_rec.base_spe,
            )
            stat_tax -= 75.0
        elif ab == "ABILITY_STANCE_CHANGE":
            atk = max(atk, target_rec.base_atk)
            spa = max(spa, target_rec.base_spa)
            df = max(df, target_rec.base_def)
            spd = max(spd, target_rec.base_spd)
            stat_tax -= 18.0
        elif ab == "ABILITY_SHIELDS_DOWN":
            atk = max(atk, target_rec.base_atk)
            spa = max(spa, target_rec.base_spa)
            spe = max(spe, target_rec.base_spe)
            df = int(0.5 * (df + target_rec.base_def))
            spd = int(0.5 * (spd + target_rec.base_spd))
            stat_tax -= 22.0
        elif ab == "ABILITY_POWER_CONSTRUCT" and target_rec.base_hp > hp:
            hp = int(0.75 * target_rec.base_hp + 0.25 * hp)
            atk = int(0.75 * target_rec.base_atk + 0.25 * atk)
            df = int(0.75 * target_rec.base_def + 0.25 * df)
            spa = int(0.75 * target_rec.base_spa + 0.25 * spa)
            spd = int(0.75 * target_rec.base_spd + 0.25 * spd)
            spe = max(spe, target_rec.base_spe)
            stat_tax += 24.0
        elif ab == "ABILITY_ICE_FACE" and target_rec.base_spe > spe:
            spe = max(spe, int(0.75 * target_rec.base_spe + 0.25 * spe))
            stat_tax += 14.0

    # Snapshot un-multiplied combat-form stats for this ability's Step 6 gimmick checks.
    eff_stats = (hp, atk, df, spa, spd, spe)

    # Apply effective stat multipliers belonging exclusively to `ab`.
    if ab in ("ABILITY_HUGE_POWER", "ABILITY_PURE_POWER"):
        atk = min(255, int(atk * 2.0 + 25))
    elif ab == "ABILITY_GORILLA_TACTICS":
        atk = min(230, int(atk * 1.42))
        stat_tax -= 10.0
    elif ab == "ABILITY_HUSTLE" and rec.base_atk >= 75 and rec.base_atk >= rec.base_spa - 5:
        # 1.5x Attack offset by 0.8x accuracy outside guaranteed-hit gimmicks.
        atk = min(220, int(atk * 1.26))
        stat_tax -= 8.0
    if ab == "ABILITY_WATER_BUBBLE":
        atk = min(210, int(atk * 1.45))
        spa = min(210, int(spa * 1.45))
        stat_tax += 20.0
    if ab == "ABILITY_FUR_COAT":
        df = min(255, int(df * 1.65))
    if ab == "ABILITY_FLUFFY":
        df = min(255, int(df * 1.42))
    if ab == "ABILITY_AURA_GUARD":
        df = min(255, int(df * 1.48))
    if ab == "ABILITY_ICE_SCALES":
        spd = min(255, int(spd * 1.65))

    # Apply optimal signature held items (Thick Club, Light Ball, Deep Sea Tooth, Leek).
    if rec.symbol in ("SPECIES_MAROWAK", "SPECIES_MAROWAK_ALOLA", "SPECIES_CUBONE"):
        atk = min(230, int(atk * 1.9 + 18))
        stat_tax -= 15.0
    elif rec.symbol.startswith("SPECIES_PIKACHU"):
        atk = min(200, int(atk * 1.85 + 15))
        spa = min(200, int(spa * 1.85 + 15))
        stat_tax -= 18.0
    elif rec.symbol == "SPECIES_CLAMPERL":
        spa = min(200, int(spa * 1.9 + 15))
        stat_tax -= 18.0
    elif rec.symbol in ("SPECIES_FARFETCHD", "SPECIES_FARFETCHD_GALAR", "SPECIES_SIRFETCHD"):
        stat_tax += 10.0

    # Held-item lock opportunity cost: forms locked to a Mega Stone / Primal Orb /
    # Ultra Z-Crystal / Origin Orb / Memory / Drive cannot hold Choice/Life Orb/Boots/Sash/Vest.
    # Mega Rayquaza is uniquely exempt because Dragon Ascent requires no held item.
    if (rec.is_mega and rec.symbol != "SPECIES_RAYQUAZA_MEGA") or rec.is_primal or rec.is_ultra_burst:
        stat_tax -= 32.0
    elif (
        (rec.nat_dex_symbol == "NATIONAL_DEX_SILVALLY" and rec.symbol != "SPECIES_SILVALLY_NORMAL")
        or (rec.nat_dex_symbol == "NATIONAL_DEX_GENESECT" and rec.symbol != "SPECIES_GENESECT")
        or rec.symbol in ("SPECIES_DIALGA_ORIGIN", "SPECIES_PALKIA_ORIGIN", "SPECIES_GIRATINA_ORIGIN")
    ):
        stat_tax -= 28.0

    # Gen 9+ Snow +1.5x Defense synergy for Ice types (Snow Warning scoped strictly to `ab`).
    snow_bonus = 0.0
    if "TYPE_ICE" in rec.types:
        snow_bonus = 18.0 if (ab == "ABILITY_SNOW_WARNING" or hp * df >= 6500) else 10.0

    def eval_core(is_dbl: bool) -> float:
        raw = _calc_stat_core(hp, atk, df, spa, spd, spe, is_dbl)
        if rec.can_evolve:
            evio = _calc_stat_core(hp, atk, int(df * 1.38), spa, int(spd * 1.38), spe, is_dbl) - 10.0
            return max(raw - 16.0, evio)
        return raw

    core_s = eval_core(False) + stat_tax + snow_bonus
    core_d = eval_core(True) + stat_tax + snow_bonus

    # Score type immunities, ability traits, and ability-move synergy strictly for `ab`.
    ab_tup = () if ab == "ABILITY_NONE" else (ab,)
    def_norm = compute_defensive_type_score(rec.types, ab_tup, inverse=False)
    def_inv = compute_defensive_type_score(rec.types, ab_tup, inverse=True)
    ab_s = _compute_ability_score(ab_tup, ability_ratings, is_doubles=False)
    ab_d = _compute_ability_score(ab_tup, ability_ratings, is_doubles=True)
    ab_mv_s, ab_mv_d = _compute_ability_move_synergy(ab, pool, rec)

    score_s = core_s + def_norm + off_norm + ab_s + m_s + ab_mv_s + sd_s + ch_s
    score_d = core_d + def_norm * 0.9 + off_norm + ab_d + m_d + ab_mv_d + sd_d + ch_d

    inv_delta_s = (def_inv - def_norm) * 0.85 + (off_inv - off_norm) * 1.15 + inv_extra
    inv_delta_d = (def_inv - def_norm) * 0.78 + (off_inv - off_norm) * 1.10 + inv_extra

    s_base = _map_bp(score_s, SCORE_BP_SINGLES)
    d_base = _map_bp(score_d, SCORE_BP_DOUBLES)
    s_inv = _map_bp(score_s + inv_delta_s, SCORE_BP_SINGLES)
    d_inv = _map_bp(score_d + inv_delta_d, SCORE_BP_DOUBLES)

    # Returns all four mapped base costs, continuous scores, and combat-form stats for `ab`.
    return s_base, d_base, s_inv, d_inv, score_s, score_d, eff_stats


_WP_SURVIVAL_ABS: frozenset[str] = frozenset({
    "ABILITY_MULTISCALE", "ABILITY_SHADOW_SHIELD", "ABILITY_SOLID_ROCK",
    "ABILITY_FILTER", "ABILITY_PRISM_ARMOR",
})
_WP_TRIGGER_ABS: frozenset[str] = frozenset({
    "ABILITY_WATER_COMPACTION", "ABILITY_STAMINA", "ABILITY_WEAK_ARMOR",
    "ABILITY_BERSERK", "ABILITY_THERMAL_EXCHANGE", "ABILITY_ANGER_SHELL",
    "ABILITY_RATTLED",
})
_STAT_PROTECT_ABS: frozenset[str] = frozenset({
    "ABILITY_CLEAR_BODY", "ABILITY_FULL_METAL_BODY", "ABILITY_WHITE_SMOKE",
    "ABILITY_MIRROR_ARMOR",
})
_DMAX_SUPPORT_EXEMPT_ABS: frozenset[str] = frozenset({
    "ABILITY_UNAWARE", "ABILITY_REGENERATOR", "ABILITY_DROUGHT", "ABILITY_DRIZZLE",
    "ABILITY_SNOW_WARNING", "ABILITY_ELECTRIC_SURGE", "ABILITY_GRASSY_SURGE",
    "ABILITY_PSYCHIC_SURGE", "ABILITY_MISTY_SURGE", "ABILITY_PRANKSTER",
    "ABILITY_FRIEND_GUARD", "ABILITY_GALE_WINGS", "ABILITY_INTIMIDATE",
    "ABILITY_CONTRARY", "ABILITY_SPEED_BOOST", "ABILITY_COMPOUND_EYES",
})
_DMAX_SWEEPER_ABS: frozenset[str] = frozenset({
    "ABILITY_SWIFT_SWIM", "ABILITY_CHLOROPHYLL", "ABILITY_SAND_RUSH",
    "ABILITY_SLUSH_RUSH", "ABILITY_SOLAR_POWER", "ABILITY_PROTOSYNTHESIS",
    "ABILITY_QUARK_DRIVE", "ABILITY_SURGE_SURFER", "ABILITY_COMPETITIVE",
    "ABILITY_DEFIANT", "ABILITY_MOXIE", "ABILITY_BEAST_BOOST",
    "ABILITY_CHILLING_NEIGH", "ABILITY_GRIM_NEIGH",
    "ABILITY_AS_ONE_ICE_RIDER", "ABILITY_AS_ONE_SHADOW_RIDER",
    "ABILITY_SPEED_BOOST", "ABILITY_LIBERO", "ABILITY_PROTEAN",
    "ABILITY_SCRAPPY", "ABILITY_DARK_AURA", "ABILITY_FAIRY_AURA",
    "ABILITY_HADRON_ENGINE", "ABILITY_ORICHALCUM_PULSE",
    "ABILITY_TRANSISTOR", "ABILITY_DRAGONS_MAW",
})
_DMAX_AV_ABS: frozenset[str] = frozenset({
    "ABILITY_REGENERATOR", "ABILITY_INTIMIDATE", "ABILITY_THICK_FAT",
    "ABILITY_STAMINA", "ABILITY_SAND_STREAM", "ABILITY_CLEAR_BODY",
    "ABILITY_FULL_METAL_BODY",
})
_PRE_MEGA_CARRYOVER_ABS_SINGLES: frozenset[str] = frozenset({
    "ABILITY_INTIMIDATE", "ABILITY_SPEED_BOOST", "ABILITY_PRANKSTER",
    "ABILITY_MAGIC_GUARD", "ABILITY_MULTISCALE", "ABILITY_MOXIE",
    "ABILITY_PROTEAN",
})
_PRE_MEGA_CARRYOVER_ABS_DOUBLES: frozenset[str] = frozenset({
    "ABILITY_INTIMIDATE", "ABILITY_SPEED_BOOST", "ABILITY_PRANKSTER",
    "ABILITY_MULTISCALE", "ABILITY_MOXIE", "ABILITY_COMMANDER",
})
_ANTI_FAKE_OUT_ABS: frozenset[str] = frozenset({
    "ABILITY_INNER_FOCUS", "ABILITY_ARMOR_TAIL", "ABILITY_DAZZLING",
    "ABILITY_QUEENLY_MAJESTY", "ABILITY_PSYCHIC_SURGE", "ABILITY_SHIELD_DUST",
})
_SIG_Z_SCORES_SINGLES: dict[str, float] = {
    "MOVE_EXTREME_EVOBOOST": 5.6,
    "MOVE_CLANGOROUS_SOULBLAZE": 4.8,
    "MOVE_LETS_SNUGGLE_FOREVER": 3.4,
    "MOVE_MALICIOUS_MOONSAULT": 2.8,
    "MOVE_GENESIS_SUPERNOVA": 2.6,
    "MOVE_SINISTER_ARROW_RAID": 2.2,
    "MOVE_OCEANIC_OPERETTA": 2.2,
    "MOVE_MENACING_MOONRAZE_MAELSTROM": 2.2,
    "MOVE_SEARING_SUNRAZE_SMASH": 2.0,
    "MOVE_SPLINTERED_STORMSHARDS": 2.0,
    "MOVE_PULVERIZING_PANCAKE": 2.2,
    "MOVE_STOKED_SPARKSURFER": 2.1,
    "MOVE_SOUL_STEALING_7_STAR_STRIKE": 1.8,
    # Tapus overwhelmingly prefer regular Type-Z (Electrium/Psychium/Grassium/Fightinium) over Tapunium Z.
    "MOVE_GUARDIAN_OF_ALOLA": 1.0,
    # Pikachu signature Z forfeits Light Ball 2x stats; keep minimal.
    "MOVE_CATASTROPIKA": 0.4,
    "MOVE_10000000_VOLT_THUNDERBOLT": 0.4,
}
_SIG_Z_SCORES_DOUBLES: dict[str, float] = {
    "MOVE_EXTREME_EVOBOOST": 6.2,
    "MOVE_CLANGOROUS_SOULBLAZE": 5.4,
    "MOVE_LETS_SNUGGLE_FOREVER": 2.6,
    "MOVE_MALICIOUS_MOONSAULT": 2.2,
    "MOVE_GENESIS_SUPERNOVA": 2.4,
    "MOVE_SINISTER_ARROW_RAID": 1.8,
    "MOVE_OCEANIC_OPERETTA": 1.8,
    "MOVE_MENACING_MOONRAZE_MAELSTROM": 2.2,
    "MOVE_SEARING_SUNRAZE_SMASH": 2.1,
    "MOVE_SPLINTERED_STORMSHARDS": 1.9,
    "MOVE_PULVERIZING_PANCAKE": 1.8,
    "MOVE_STOKED_SPARKSURFER": 1.7,
    "MOVE_SOUL_STEALING_7_STAR_STRIKE": 1.6,
    "MOVE_GUARDIAN_OF_ALOLA": 1.1,
    "MOVE_CATASTROPIKA": 0.4,
    "MOVE_10000000_VOLT_THUNDERBOLT": 0.4,
}


def _eval_context_g_mega(
    rec: SpeciesRecord,
    ctx_idx: int,
    ref_base: int,
    auto_ref_best: int,
    ab_rows: list[tuple[str, tuple[int, int, int, int], tuple[int, int, int, int, int, int]]],
    mega_links: dict[str, set[str]],
    by_sym: dict[str, SpeciesRecord],
    base_costs: dict[int, list[int]],
    is_doubles: bool,
    is_inverse: bool,
) -> int:
    """Compute Mega / Primal / Ultra Burst delta for one exact (format, inverse) battle context.

    Uses the matching context column of every linked Mega target (`base_costs[mega_id][ctx_idx]`),
    applies format-separated pre-Mega carryover and dual-Mega ambiguity rules under the tiered
    1-Mega-per-team slot opportunity-cost curve, and grants non-Mega Mega-rule risers only in the
    contexts where they apply (Imposter Ditto in Singles; Drizzle Mega-Swampert enablers in Normal).

    Args:
      rec: Species record being evaluated.
      ctx_idx: Active context index (0=S_NORM, 1=D_NORM, 2=S_INV, 3=D_INV).
      ref_base: Species base cost in ctx_idx.
      auto_ref_best: Best auto-scored single-ability base cost in ctx_idx.
      ab_rows: Per-ability (ability, 4-context bases, combat stats) tuples from Step 5.
      mega_links: Base species symbol -> set of reachable Mega/Primal/Ultra target symbols.
      by_sym: Canonical symbol -> SpeciesRecord map.
      base_costs: Species ID -> [s_base, d_base, s_inv, d_inv].
      is_doubles: True for Doubles, False for Singles.
      is_inverse: True for Inverse Battle, False for Normal Battle.
    Returns:
      Non-negative Mega rule bonus delta in [0..24] for ctx_idx.
    """
    is_already_gimmick_form = rec.is_mega or rec.is_primal or rec.is_ultra_burst or rec.is_gigantamax
    carryover_abs = _PRE_MEGA_CARRYOVER_ABS_DOUBLES if is_doubles else _PRE_MEGA_CARRYOVER_ABS_SINGLES

    if rec.symbol in mega_links:
        target_costs = sorted(
            (base_costs[by_sym[m_sym].species_id][ctx_idx] for m_sym in mega_links[rec.symbol] if m_sym in by_sym),
            reverse=True,
        )
        if not target_costs or target_costs[0] <= 0:
            return 0

        best_target = target_costs[0]
        # True dual-Mega set ambiguity requires two distinct Mega forms within 2 quarters of peak in this context.
        has_dual_viable = len(target_costs) >= 2 and target_costs[1] >= 18 and (best_target - target_costs[1]) <= 2
        best_mega = 0

        for ab, _, _ in ab_rows:
            if rec.symbol in (
                "SPECIES_RAYQUAZA", "SPECIES_GROUDON", "SPECIES_KYOGRE",
                "SPECIES_NECROZMA_DUSK_MANE", "SPECIES_NECROZMA_DAWN_WINGS",
                "SPECIES_ZYGARDE_50_POWER_CONSTRUCT", "SPECIES_ZYGARDE_COMPLETE",
            ):
                slot_tax = 0
            elif rec.symbol == "SPECIES_ZYGARDE_10_POWER_CONSTRUCT":
                slot_tax = 2
            else:
                if best_target >= 22:
                    slot_tax = 0
                elif best_target >= 20:
                    slot_tax = 1
                elif best_target >= 18:
                    slot_tax = 2
                elif best_target >= 16:
                    slot_tax = 3
                else:
                    slot_tax = 4
                if best_target >= 18 and (has_dual_viable or ab in carryover_abs) and slot_tax > 0:
                    slot_tax -= 1

            # Singles team-preview mindgame (+1) when two >=20 Mega forms compete at the top (e.g. Charizard X/Y, Mewtwo X/Y).
            dual_bonus = 1 if (not is_doubles and has_dual_viable and best_target >= 22 and slot_tax == 0 and best_target < COST_MAX) else 0
            cand_delta = max(0, min(24, best_target + dual_bonus - ref_base - slot_tax))
            if cand_delta > best_mega:
                best_mega = cand_delta
        return best_mega

    if not is_already_gimmick_form and not rec.is_restricted_legendary:
        best_mega_tot = ref_base
        for ab, ab_bases, _ in ab_rows:
            ab_ref = max(COST_MIN, ref_base - (auto_ref_best - ab_bases[ctx_idx]))
            # Drizzle Rain setters enable Mega Swampert under Normal Mega rules (Water/Ground weakens in Inverse).
            if ab == "ABILITY_DRIZZLE" and not is_inverse and ab_ref >= 13:
                best_mega_tot = max(best_mega_tot, ab_ref + 1)
            # Scarf Imposter Ditto copies 600-780 BST Mega sweepers in Singles (far weaker in Doubles).
            elif ab == "ABILITY_IMPOSTER" and not is_doubles:
                best_mega_tot = max(best_mega_tot, ab_ref + 1)
        return max(0, best_mega_tot - ref_base)

    return 0


def _eval_single_ability_dmax(
    rec: SpeciesRecord,
    ab: str,
    ab_ref: int,
    ceiling: int,
    estats: tuple[int, int, int, int, int, int],
    mf: dict[str, bool],
    weak_2x: int,
    weak_4x: int,
    is_doubles: bool,
    is_inverse: bool,
) -> int:
    """Compute total Dynamax rule cost for one candidate ability `ab` in a specific battle context.

    Models Singles vs Doubles divergence (ally-procced Steam Engine / Justified Beat Up / Weakness
    Policy, team-wide Max Airstream / Steelspike / Quake, dual-target G-Max moves vs Singles-only
    passive phazer regressions, Hustle 1v1 sweeps, and -2/-1 fixed-damage wall regressions) and
    Normal vs Inverse Battle type-chart flips (Inverse Weakness Policy counts, unresisted Normal
    Max Strike speed control, and Ice/Grass Max Moves).

    Args:
      rec: Species record being scored.
      ab: Single candidate ABILITY_* symbol.
      ab_ref: Base quarter cost anchored to this ability's own Step 5 baseline for this context.
      ceiling: Species maximum allowed quarter cost for non-Mega gimmicks in this context.
      estats: Un-multiplied combat-form (hp, atk, def, spa, spd, spe) tuple for `ab`.
      mf: Pure move-based flags from _compute_movepool_scores.
      weak_2x: Count of 2x type weaknesses under the active (Normal or Inverse) type chart.
      weak_4x: Count of 4x type weaknesses under the active (Normal or Inverse) type chart.
      is_doubles: True for Doubles, False for Singles.
      is_inverse: True for Inverse Battle, False for Normal Battle.
    Returns:
      Total Dynamax quarter cost (ab_ref + signed delta) for ability `ab`.
    """
    ehp, eatk, edf, espa, espd, espe = estats
    ab_atk, ab_spa, item_free_atk, item_free_spa = _effective_gimmick_offense(rec, ab, estats)

    # Compute effective bulk incorporating single-ability weather Defense/SpDef boosts and Eviolite.
    eff_bulk = 0.5 * ehp * (edf + espd)
    if "TYPE_ROCK" in rec.types and ab == "ABILITY_SAND_STREAM":
        eff_bulk = 0.5 * ehp * (edf + espd * 1.45)
    elif "TYPE_ICE" in rec.types and ab == "ABILITY_SNOW_WARNING":
        eff_bulk = 0.5 * ehp * (edf * 1.45 + espd)
    if rec.can_evolve:
        eff_bulk *= 1.38
    wall_bulk = max(eff_bulk, float(ehp * edf), float(ehp * espd))

    peak_off = max(item_free_atk, item_free_spa)
    has_wp_weaknesses = (weak_4x >= 1) or (weak_2x >= 3)
    # In Inverse Battle, types collapsing to 9+ weakness weight (e.g. Steel/Fairy) cannot reliably tank hits for WP.
    inv_weak_overload = is_inverse and ((weak_2x + 2 * weak_4x) >= 9)
    is_physical_hustle = (ab == "ABILITY_HUSTLE" and eatk >= 70 and eatk >= espa - 5)
    # Physical Justified Beat Up sweepers include 90-Atk Cobalion/Virizion alongside Terrakion/Lucario/Arcanine.
    is_phys_justified = (ab == "ABILITY_JUSTIFIED" and ab_atk >= ab_spa - 5 and ab_atk >= 85)

    has_active_wp_ab = (
        (ab == "ABILITY_STEAM_ENGINE" and peak_off >= 75 and eff_bulk >= 7500)
        or (ab in _WP_SURVIVAL_ABS and has_wp_weaknesses and peak_off >= 90)
        or ((ab in _WP_TRIGGER_ABS or (is_phys_justified and is_doubles)) and peak_off >= 90)
        or (ab in _STAT_PROTECT_ABS and has_wp_weaknesses and peak_off >= 100 and (eff_bulk >= 8000 or espe >= 110))
    )
    # Passive bulky walls do not spend Dynamax on offensive WP/Quake/AV sweeps in either format.
    # Only Singles additionally applies the -1 anti-phazing regression (phazing is a Singles core).
    is_passive_wall = (
        mf["has_phaze"]
        and not rec.can_evolve
        and not has_active_wp_ab
        and ab not in _DMAX_SUPPORT_EXEMPT_ABS
        and wall_bulk >= 8500.0
        and espe <= 80
        and (
            peak_off <= 90
            or (not mf["has_setup"] and espe <= 60 and peak_off <= 115 and (mf["has_recovery"] or mf["has_ruination"]))
        )
    )
    is_singles_phazer = (not is_doubles) and is_passive_wall

    pts = 0.0
    if ab == "ABILITY_GORILLA_TACTICS":
        # Gorilla Tactics is disabled while Dynamaxed (forfeits its 1.5x Choice multiplier).
        pts = 0.0
    elif ab in ("ABILITY_TRUANT", "ABILITY_SLOW_START"):
        # Truant and Slow Start persist throughout Dynamax turns.
        pts = 1.0 if peak_off >= 110 else 0.0
    else:
        # 1) Max Move tactical effects (team Max Airstream / Steelspike / Quake, Hustle, Inverse Max Strike).
        is_elec_flying_dmax = False
        if "TYPE_FLYING" in rec.types and mf["has_flying_attack"] and (peak_off >= 95 or (peak_off >= 90 and ab in _WP_SURVIVAL_ABS)) and espe >= 75:
            pts += 3.3 if is_doubles else 3.0
            if "TYPE_ELECTRIC" in rec.types and espe >= 90:
                pts += 1.6
                is_elec_flying_dmax = True
        elif mf["has_flying_attack"] and peak_off >= 115 and espe >= 90:
            pts += 2.1 if is_doubles else 1.9
        elif is_physical_hustle and mf["has_hustle_aerial_ace"] and espe >= 75:
            pts += 1.0 if is_doubles else 1.2

        if ("TYPE_STEEL" in rec.types or "TYPE_GROUND" in rec.types) and mf["has_steel_or_ground_attack"] and (peak_off >= 100 or (is_doubles and is_phys_justified and peak_off >= 85)) and not is_passive_wall:
            pts += 1.4 if is_doubles else 1.2

        # Inverse Battle: Normal Max Strike is unresisted (-1 Spe to both foes in Doubles),
        # and Ice/Grass Max Moves hit broad defensive cores super-effectively.
        if is_inverse and peak_off >= 100:
            if mf["has_normal_z_nuke"]:
                pts += 1.6 if is_doubles else 1.4
            elif "TYPE_ICE" in rec.types or "TYPE_GRASS" in rec.types:
                pts += 0.5

        if is_physical_hustle:
            if eatk >= 95:
                pts += 2.3 if is_doubles else 2.8
            elif eatk >= 80:
                pts += 1.6 if is_doubles else 2.0
            else:
                pts += 0.8 if is_doubles else 1.0
        if ab == "ABILITY_DEFEATIST":
            pts += 1.5
        if ab == "ABILITY_SIMPLE" and peak_off >= 75:
            pts += 1.6 if is_doubles else 1.8

        # 2) Held-Item Meta A — Weakness Policy under 2x HP (Doubles ally self-proc vs Singles).
        wp_pts = 0.0
        if ab == "ABILITY_STEAM_ENGINE" and peak_off >= 75 and eff_bulk >= 7500:
            if is_doubles:
                # Doubles ally Surf/Aqua Jet (Normal) or Flame Charge (Inverse 4x Fire) Turn-1 self-proc.
                wp_pts = max(wp_pts, 5.6 if is_inverse else 8.6)
            else:
                wp_pts = max(wp_pts, 3.2 if is_inverse else 4.2)
        if ab in _WP_SURVIVAL_ABS and has_wp_weaknesses and peak_off >= 90:
            wp_pts = max(wp_pts, (2.1 if is_doubles else 1.8) * (0.75 if inv_weak_overload else 1.0))
        if ab in _WP_TRIGGER_ABS and peak_off >= 90:
            wp_pts = max(wp_pts, 1.9 if is_doubles else 1.6)
        if is_phys_justified:
            # Beat Up + Justified Turn-1 +4 Atk is a Doubles-only self-proc strategy.
            wp_pts = max(wp_pts, 2.3 if is_doubles else 0.5)
        if ab in _STAT_PROTECT_ABS and has_wp_weaknesses and peak_off >= 100 and (eff_bulk >= 8000 or espe >= 110):
            wp_pts = max(wp_pts, (1.9 if is_doubles else 1.6) * (0.75 if inv_weak_overload else 1.0))
        if eff_bulk >= 9200 and peak_off >= 100 and has_wp_weaknesses and not is_passive_wall:
            bulky_wp = (2.1 if is_doubles else 1.8) if (eff_bulk >= 10500 and peak_off >= 115) else (1.6 if is_doubles else 1.3)
            if inv_weak_overload:
                bulky_wp *= 0.55
            add_wp = (0.8 if is_doubles else 0.7) * (0.6 if inv_weak_overload else 1.0)
            wp_pts = wp_pts + add_wp if wp_pts > 0.0 else bulky_wp
        pts += wp_pts

        # 3) Held-Item Meta B — Life Orb (5% Dmax recoil / Magic Guard 0%) & Assault Vest bruisers.
        if ab == "ABILITY_MAGIC_GUARD" and peak_off >= 95:
            pts += 1.2 if is_doubles else 1.4
        if ab in _DMAX_SWEEPER_ABS and peak_off >= 95:
            pts += 1.4 if is_doubles else 1.5
        elif not is_elec_flying_dmax and peak_off >= 115 and espe >= 100 and (mf["has_setup"] or mf["has_flying_attack"]):
            pts += 0.6

        if (
            eff_bulk >= 9000
            and peak_off >= 105
            and not is_passive_wall
            and (mf["has_steel_or_ground_attack"] or ab in _DMAX_AV_ABS)
        ):
            pts += 0.9 if is_doubles else 0.8

        # 4) Anti-phazing / anti-Encore / anti-flinch setup resilience while Dynamaxed.
        if mf["has_setup"] and peak_off >= 105 and (eff_bulk >= 8500 or espe >= 95) and not is_passive_wall:
            pts += 0.5 if is_doubles else 0.7

        if rec.symbol in HIGH_IMPACT_GMAX:
            # Dual-target G-Max chip/status/Aurora Veil hits both slots in Doubles.
            pts += 2.2 if is_doubles else 1.6
        if ehp <= 55 and not is_physical_hustle:
            pts *= 0.65
        if rec.can_evolve:
            pts *= 0.55
        if peak_off < 85 and not is_physical_hustle and ab not in ("ABILITY_SIMPLE", "ABILITY_STEAM_ENGINE"):
            pts = 0.0

        if ab_ref >= 28:
            pts = min(pts, 3.0)
        elif ab_ref >= 24:
            pts = min(pts, 2.5)
        elif ab_ref >= 20:
            pts = min(pts, 3.5)
        elif ab_ref >= 17 and not (is_physical_hustle or ("TYPE_ELECTRIC" in rec.types and "TYPE_FLYING" in rec.types) or rec.symbol in HIGH_IMPACT_GMAX or has_active_wp_ab):
            pts = min(pts, 4.5)
        if is_physical_hustle and "TYPE_FLYING" in rec.types and espe < 95:
            pts = min(pts, 5.0)

    is_doubles_steam_engine = is_doubles and ab == "ABILITY_STEAM_ENGINE" and ab_ref <= 12
    if is_doubles_steam_engine:
        max_dmax_cap = 11 if not is_inverse else 8
    else:
        max_dmax_cap = 7 if (pts >= 6.2 and ab_ref <= 16) else 6

    delta = max(0, min(max_dmax_cap, int(round(pts))))
    delta = min(delta, max(0, ceiling - ab_ref))

    # 5) Dynamax meta regressions when this ability gains no Dynamax role and is not support-exempt.
    if (
        delta == 0
        and ab_ref >= 10
        and ab not in ("ABILITY_GORILLA_TACTICS", "ABILITY_TRUANT", "ABILITY_SLOW_START")
        and ab not in _DMAX_SUPPORT_EXEMPT_ABS
    ):
        if (
            peak_off <= 75
            and espe <= 90
            and mf["has_fixed_or_counter"]
            and (
                (mf["has_recovery"] and wall_bulk >= 7500.0 and (not rec.can_evolve or rec.symbol in ("SPECIES_CHANSEY", "SPECIES_CORSOLA_GALAR")))
                or rec.symbol in ("SPECIES_WOBBUFFET", "SPECIES_WYNAUT", "SPECIES_PYUKUMUKU", "SPECIES_SHUCKLE")
            )
        ):
            delta = -1 if is_doubles else -2
        elif is_singles_phazer:
            delta = -1

    # Returns total Dynamax cost (may be below ab_ref for Singles passive phazers / fixed-damage walls).
    return ab_ref + delta


_TERA_IMMUNITY_TIER1: frozenset[str] = frozenset({
    "ABILITY_LEVITATE", "ABILITY_EELEVATE", "ABILITY_EARTH_EATER", "ABILITY_WELL_BAKED_BODY",
})
_TERA_IMMUNITY_TIER2: frozenset[str] = frozenset({
    "ABILITY_SAP_SIPPER", "ABILITY_FLASH_FIRE", "ABILITY_WATER_ABSORB",
    "ABILITY_STORM_DRAIN", "ABILITY_DRY_SKIN", "ABILITY_VOLT_ABSORB",
    "ABILITY_LIGHTNING_ROD", "ABILITY_MOTOR_DRIVE",
})
_TERA_REDIRECT_ABS: frozenset[str] = frozenset({
    "ABILITY_STORM_DRAIN", "ABILITY_LIGHTNING_ROD",
})
_TERA_DEF_CORE_ABS: frozenset[str] = frozenset({
    "ABILITY_UNAWARE", "ABILITY_MULTISCALE", "ABILITY_SHADOW_SHIELD",
    "ABILITY_STAMINA", "ABILITY_ICE_SCALES",
})
_TERA_OFF_AMP_ABS: frozenset[str] = frozenset({
    "ABILITY_SUPREME_OVERLORD", "ABILITY_SWORD_OF_RUIN", "ABILITY_BEADS_OF_RUIN",
    "ABILITY_STRONG_JAW", "ABILITY_TECHNICIAN", "ABILITY_TRANSISTOR",
    "ABILITY_DRAGONS_MAW", "ABILITY_HADRON_ENGINE", "ABILITY_ORICHALCUM_PULSE",
    "ABILITY_WATER_BUBBLE", "ABILITY_HUGE_POWER", "ABILITY_PURE_POWER",
    "ABILITY_UNSEEN_FIST",
})
_TERA_REG_EXEMPT_ABS: frozenset[str] = frozenset({
    "ABILITY_UNAWARE", "ABILITY_REGENERATOR", "ABILITY_PSYCHIC_SURGE", "ABILITY_FRIEND_GUARD",
    "ABILITY_ARMOR_TAIL", "ABILITY_INTIMIDATE", "ABILITY_GRASSY_SURGE", "ABILITY_QUARK_DRIVE",
    "ABILITY_PROTOSYNTHESIS", "ABILITY_DROUGHT", "ABILITY_DRIZZLE", "ABILITY_SNOW_WARNING",
    "ABILITY_ELECTRIC_SURGE", "ABILITY_MISTY_SURGE",
})
_OGERPON_MASK_FORMS: frozenset[str] = frozenset({
    "SPECIES_OGERPON_TEAL", "SPECIES_OGERPON_WELLSPRING",
    "SPECIES_OGERPON_HEARTHFLAME", "SPECIES_OGERPON_CORNERSTONE",
})
_TERA_BATTLE_ONLY_FORMS: frozenset[str] = frozenset({
    "SPECIES_OGERPON_TEAL_TERA", "SPECIES_OGERPON_WELLSPRING_TERA",
    "SPECIES_OGERPON_HEARTHFLAME_TERA", "SPECIES_OGERPON_CORNERSTONE_TERA",
    "SPECIES_TERAPAGOS_TERASTAL", "SPECIES_TERAPAGOS_STELLAR",
})


def _eval_single_ability_tera(
    rec: SpeciesRecord,
    ab: str,
    ab_ref: int,
    ceiling: int,
    estats: tuple[int, int, int, int, int, int],
    mf: dict[str, bool],
    weak_2x: int,
    weak_4x: int,
    is_doubles: bool,
    is_inverse: bool,
) -> int:
    """Compute total Terastallization rule cost for one candidate ability `ab` in a specific context.

    Separates Singles vs Doubles (Doubles Tera Ghost anti-Fake-Out survival, Doubles-only Rage
    Powder drag, 2.0x spread nukes, Storm Drain/Lightning Rod redirection, and Fake Out bot drops vs
    Singles 1v1 Shadow Tag/Arena Trap -2, Extreme Speed/setup sweeps, and fixed-damage wall drops)
    and Normal vs Inverse Battle (Inverse chart shedding of 7-11 Steel/Fairy/Ghost weaknesses via
    Tera Ice/Normal/Grass/Rock, unresisted 2.0x Tera Normal STAB, stronger Tera Grass vs Spore/Rage
    Powder counterplay, and removal of Tera-Ghost Fake Out/trapping regressions where Normal/Fighting
    hit Ghost for 2x).

    Args:
      rec: Species record being scored.
      ab: Single candidate ABILITY_* symbol.
      ab_ref: Base quarter cost anchored to this ability's own Step 5 baseline for this context.
      ceiling: Species maximum allowed quarter cost for non-Mega gimmicks in this context.
      estats: Un-multiplied combat-form (hp, atk, def, spa, spd, spe) tuple for `ab`.
      mf: Pure move-based flags from _compute_movepool_scores.
      weak_2x: Count of 2x type weaknesses under the active (Normal or Inverse) type chart.
      weak_4x: Count of 4x type weaknesses under the active (Normal or Inverse) type chart.
      is_doubles: True for Doubles, False for Singles.
      is_inverse: True for Inverse Battle, False for Normal Battle.
    Returns:
      Total Terastallization quarter cost (ab_ref + signed delta) for `ab`.
    """
    ehp, _, edf, espa, espd, espe = estats
    _, _, item_free_atk, item_free_spa = _effective_gimmick_offense(rec, ab, estats)
    peak_off = max(item_free_atk, item_free_spa)

    # Effective bulk keeps Eviolite and single-ability Sand/Snow boosts because Tera uses no item slot.
    eff_bulk = 0.5 * ehp * (edf + espd)
    if "TYPE_ROCK" in rec.types and ab == "ABILITY_SAND_STREAM":
        eff_bulk = 0.5 * ehp * (edf + espd * 1.45)
    elif "TYPE_ICE" in rec.types and ab == "ABILITY_SNOW_WARNING":
        eff_bulk = 0.5 * ehp * (edf * 1.45 + espd)
    if rec.can_evolve:
        eff_bulk *= 1.38

    pts = 0.0
    has_sig_tera = False

    if ab in ("ABILITY_TRUANT", "ABILITY_SLOW_START"):
        # Demerit abilities persist through Terastallization; defensive type flip still helps modestly.
        pts = 1.0
    elif ab == "ABILITY_GORILLA_TACTICS":
        # Choice-locked offense is easily wall-flipped by opposing defensive Tera, offsetting 2.0x Tera Ice.
        pts = 0.0
    elif rec.symbol in _OGERPON_MASK_FORMS:
        # Forced mask Tera prevents defensive choice, but Embody Aspect (+1 stat) + 2.0x Ivy Cudgel merits +2.
        pts = 2.0
        has_sig_tera = True
    else:
        # 1) Primary defensive Terastallization under the active (Normal or Inverse) type chart.
        has_wincon_body = (
            eff_bulk >= 8500.0
            or mf["has_tera_setup"]
            or mf["has_recovery"]
            or (is_doubles and mf["has_trick_room"] and eff_bulk >= 7200.0)
        )
        if is_inverse:
            # In Inverse Battle, Steel/Fairy/Ghost/Water shed 7-11 weaknesses by Terastallizing into Ice/Normal/Grass/Rock.
            # Include bulky Steel walls whose Inverse base dropped into 11..13 (e.g. Ferrothorn, Corviknight, Duraludon).
            if weak_2x >= 7 or weak_4x >= 2:
                if ab_ref >= 11:
                    is_viable_inv_rescue = has_wincon_body or peak_off >= 110
                    pts += 2.4 if (is_viable_inv_rescue and ab_ref >= 13) else (1.9 if is_viable_inv_rescue else 1.5)
                    if is_viable_inv_rescue:
                        has_sig_tera = True
            elif weak_4x >= 1 or weak_2x >= 5:
                if ab_ref >= 12:
                    pts += 1.6 if (has_wincon_body and ab_ref >= 15) else 1.1
            elif weak_2x == 4 and has_wincon_body and ab_ref >= 14:
                pts += 0.8
            elif eff_bulk >= 10000.0 and (mf["has_recovery"] or mf["has_tera_setup"]) and ab_ref >= 16 and weak_2x >= 3:
                pts += 0.6
        else:
            if weak_4x >= 1 or weak_2x >= 5 or ("TYPE_ICE" in rec.types and weak_2x >= 4):
                if ab_ref >= 13:
                    pts += 1.6 if (has_wincon_body and ab_ref >= 16) else 1.1
            elif weak_2x == 4 and has_wincon_body and ab_ref >= 14:
                pts += 0.9
            elif eff_bulk >= 10000.0 and (mf["has_recovery"] or mf["has_tera_setup"]) and ab_ref >= 16 and weak_2x >= 2:
                pts += 0.7

        # Doubles Normal anti-Fake-Out Tera Ghost survival for Trick Room / Tailwind setters.
        # Not granted in Inverse Battle because Normal hits Ghost for 2x super-effective damage.
        if (
            is_doubles
            and not is_inverse
            and (mf["has_trick_room"] or mf["has_tailwind"])
            and ab not in _ANTI_FAKE_OUT_ABS
            and "TYPE_GHOST" not in rec.types
            and ab_ref >= 14
        ):
            pts += 0.6

        # 2) Primary ability x Tera synergies (strictly isolated to `ab`).
        if ab == "ABILITY_PURIFYING_SALT" and ab_ref >= 13:
            if mf["has_recovery"] and weak_2x >= 4:
                pts += 2.2 if is_doubles else 2.6
            else:
                pts += 1.4 if is_doubles else 1.5
            has_sig_tera = True
        elif ab == "ABILITY_CONTRARY" and peak_off >= 75:
            # Stellar Tera Blast (+1 Atk / +1 SpA on every hit, super-effective vs Tera'd foes).
            if peak_off >= 90:
                pts += 2.3 if is_doubles else 2.6
            else:
                pts += 1.5 if is_doubles else 1.8
            has_sig_tera = True
        elif ab in _TERA_IMMUNITY_TIER1 and (eff_bulk >= 7000.0 or mf["has_tera_setup"] or mf["has_recovery"]):
            # Levitate / Earth Eater / Well-Baked Body retain 0x ability immunity under both Normal & Inverse.
            pts += 1.5 if is_inverse else 1.7
            has_sig_tera = True
        elif ab in _TERA_IMMUNITY_TIER2 and (eff_bulk >= 7200.0 or mf["has_tera_setup"] or mf["has_recovery"] or peak_off >= 100):
            # Storm Drain / Lightning Rod also redirect ally-targeted attacks in Doubles while Terastallized.
            if is_doubles and ab in _TERA_REDIRECT_ABS:
                pts += 1.4 if is_inverse else 1.5
            else:
                pts += 1.1 if is_inverse else 1.3
            has_sig_tera = True
        elif ab in _TERA_DEF_CORE_ABS and ab_ref >= 11:
            pts += 1.5 if is_doubles else 1.6
            has_sig_tera = True
        elif ab == "ABILITY_FLUFFY" and ab_ref >= 12:
            pts += 1.4 if is_inverse else 1.5
            has_sig_tera = True
        elif ab == "ABILITY_TRIAGE" and mf["has_draining_kiss"]:
            # ROM BP-60 floor checks base priority <= 0, so Triage +3 Draining Kiss gets 50->60 BP + 2.0x Fairy STAB.
            pts += 2.2
            has_sig_tera = True
        elif ab == "ABILITY_MAGIC_BOUNCE" and (mf["has_tera_setup"] or mf["has_recovery"]) and ab_ref >= 14:
            pts += 1.1
            has_sig_tera = True
        elif ab in ("ABILITY_THICK_FAT", "ABILITY_HEATPROOF") and eff_bulk >= 8000.0 and ab_ref >= 12:
            pts += 0.9
        elif ab == "ABILITY_SPEED_BOOST" and (mf["has_tera_setup"] or mf["has_stored_power"] or peak_off >= 95) and ab_ref >= 12:
            pts += 1.0 if is_doubles else 1.6
            if ab_ref >= 14 or not is_doubles:
                has_sig_tera = True

        if ab == "ABILITY_ADAPTABILITY" and peak_off >= 90:
            # ROM GetTeraMultiplier grants 2.25x same-type Tera STAB and 2.0x new-type Tera STAB.
            pts += 1.7
            has_sig_tera = True

        # 3) Offensive Terastallization: 2.0x STAB (Doubles spread vs Singles priority/1v1),
        # Burn Up/Double Shock, ROM BP-60 floor, shallow Tera Blast, and Inverse 2.0x Normal/Ice/Grass/Bug STAB.
        has_stab_hyper_voice = mf["has_hyper_voice"] and (
            "TYPE_NORMAL" in rec.types
            or ab in ("ABILITY_PIXILATE", "ABILITY_LIQUID_VOICE", "ABILITY_PUNK_ROCK", "ABILITY_REFRIGERATE", "ABILITY_GALVANIZE")
        )
        has_weather_spread_amp = (
            ab in ("ABILITY_DROUGHT", "ABILITY_DRIZZLE", "ABILITY_SOLAR_POWER")
            and (
                (mf["has_hp_spread_nuke"] and peak_off >= 80)
                or (peak_off >= 100 and (mf["has_tera_spread_nuke"] or mf["has_tera_sig_nuke"]))
            )
        )
        if (mf["has_extreme_speed"] and item_free_atk >= 95) or (mf["has_boomburst"] and item_free_spa >= 95):
            pts += 1.1 if is_doubles else 1.5
            has_sig_tera = True
        elif is_doubles and mf["has_tera_spread_nuke"] and (peak_off >= 105 or (peak_off >= 90 and ab in _TERA_OFF_AMP_ABS) or has_weather_spread_amp):
            # 2.0x Tera STAB on spread attacks hits both opposing slots in Doubles (e.g. Sun Tera Fire Eruption Torkoal).
            pts += 1.8 if (has_weather_spread_amp and mf["has_hp_spread_nuke"]) else (1.3 if has_weather_spread_amp else 1.2)
            if ab in _TERA_OFF_AMP_ABS:
                pts += 0.4
            if ab_ref >= 18 or ab in _TERA_OFF_AMP_ABS or has_weather_spread_amp:
                has_sig_tera = True
        elif (mf["has_tera_sig_nuke"] or has_stab_hyper_voice) and (peak_off >= 105 or (peak_off >= 90 and ab in _TERA_OFF_AMP_ABS) or has_weather_spread_amp):
            pts += 0.9 if is_doubles else 1.0
            if ab in _TERA_OFF_AMP_ABS or mf["has_rage_fist"]:
                pts += 0.5
            if ab_ref >= 18 or mf["has_rage_fist"] or ab in _TERA_OFF_AMP_ABS or has_weather_spread_amp:
                has_sig_tera = True
        elif peak_off >= 125 and ab_ref >= 18:
            pts += 0.6

        if is_inverse and peak_off >= 100:
            if "TYPE_NORMAL" in rec.types:
                # 2.0x Tera Normal is completely unresisted in Inverse (hits Ghost/Rock/Steel 2x).
                pts += 1.0 if is_doubles else 1.1
                if peak_off >= 110:
                    has_sig_tera = True
            elif peak_off >= 110 and ("TYPE_ICE" in rec.types or "TYPE_GRASS" in rec.types or "TYPE_BUG" in rec.types):
                pts += 0.5

        # Burn Up (130 BP) and Double Shock (120 BP) never lose their Fire/Electric type under matching Tera.
        if mf["has_double_shock"] and peak_off >= 95:
            pts += 1.3 if is_doubles else 1.6
            has_sig_tera = True
        elif mf["has_burn_up"] and peak_off >= 95:
            pts += 0.9 if is_doubles else 1.1
            has_sig_tera = True

        # ROM BP-60 floor (non-priority, non-multi-hit <60 BP moves matching Tera or first-use Stellar).
        if ab != "ABILITY_TRIAGE":
            if mf["has_draining_kiss"] and item_free_spa >= 100 and (mf["has_tera_setup"] or ab_ref >= 17):
                pts += 0.7
                if mf["has_tera_setup"]:
                    has_sig_tera = True
            elif mf["has_tera_bp60_strong"] and peak_off >= 95 and ab_ref >= 15:
                pts += 0.4
            elif mf["has_tera_bp60_util"] and eff_bulk >= 8500.0 and ab_ref >= 16:
                pts += 0.25

        # Shallow-movepool Tera Blast coverage unlock (mono-Electric doesn't need Ground coverage in Inverse).
        needs_tera_blast = mf["has_shallow_tera_blast_cov"] and not (is_inverse and set(rec.types) <= {"TYPE_ELECTRIC", "TYPE_FLYING"})
        if needs_tera_blast and peak_off >= 105 and espe >= 90:
            pts += 1.1 if is_doubles else 1.3
            has_sig_tera = True

        # Defensive setup turn purchase (buying 1+ decisive turns via type flip — stronger in 1v1 Singles).
        if mf["has_tera_setup"] and (eff_bulk >= 7800.0 or espe >= 95) and ab_ref >= 14 and peak_off >= 85:
            pts += 0.55 if is_doubles else 0.85
            if ab_ref >= 16 and (eff_bulk >= 9500.0 or mf["has_stored_power"]):
                has_sig_tera = True

        # Protean / Libero stops triggering once Terastallized.
        if ab in ("ABILITY_PROTEAN", "ABILITY_LIBERO"):
            pts = max(0.0, pts - 0.5)

        # 4) Context-specific opponent Tera counterplay drag.
        # Rage Powder is Doubles-only; Tera Grass is even more ubiquitous in Inverse Battle.
        if is_doubles and mf["has_spore_or_sleep_powder"] and mf["has_rage_powder"]:
            pts -= 2.0 if is_inverse else 1.6
        elif mf["has_spore_or_sleep_powder"] and not mf["has_tera_setup"]:
            pts -= 1.4 if is_inverse else 0.9

        if ab == "ABILITY_PRANKSTER":
            if not mf["has_tailwind"] and not mf["has_dual_screens"]:
                pts -= 1.4
            elif mf["has_tailwind"] and peak_off >= 115:
                pts -= 0.4
            else:
                pts -= 1.0

        # Tera Ghost dodges Fake Out only in Normal Battle (Normal hits Ghost 2x in Inverse).
        if not is_inverse and mf["has_fake_out"] and peak_off <= 105 and ab not in _TERA_REG_EXEMPT_ABS:
            pts -= 1.1 if is_doubles else 0.5

        # 5) 1-Tera-per-team opportunity-cost curve ("why spend your only Tera on this mon?").
        if not has_sig_tera:
            if ab_ref <= 13:
                pts = max(0.0, pts - 1.5)
            elif ab_ref <= 16:
                pts = max(0.0, pts - 0.8)
            elif ab_ref <= 19:
                pts = max(0.0, pts - 0.4)
        else:
            if ab_ref <= 12:
                pts = min(pts, 2.2)
            elif ab_ref <= 14:
                pts = min(pts, 2.8)
            elif ab_ref <= 16:
                pts = min(pts, 3.2)
            elif ab_ref <= 17 and eff_bulk < 8000.0 and ab not in ("ABILITY_PURIFYING_SALT", "ABILITY_CONTRARY", "ABILITY_ADAPTABILITY", "ABILITY_UNAWARE", "ABILITY_SPEED_BOOST"):
                pts = min(pts, 3.2)

        if rec.can_evolve:
            pts *= 0.6
        if ab_ref >= 24:
            pts = min(pts, 2.0)

    delta = max(0, min(4, int(round(pts))))
    delta = min(delta, max(0, ceiling - ab_ref))

    # 6) Context-specific signed negative Tera-meta regressions (-1 / -2).
    if (
        delta == 0
        and ab_ref >= 9
        and ab not in ("ABILITY_TRUANT", "ABILITY_SLOW_START", "ABILITY_GORILLA_TACTICS")
    ):
        is_evo_exempt = rec.can_evolve and rec.symbol not in ("SPECIES_CHANSEY", "SPECIES_CORSOLA_GALAR", "SPECIES_WYNAUT")
        if not is_evo_exempt:
            # Tera Ghost escaping Shadow Tag / Arena Trap applies in Normal Battle (Ghost is unviable in Inverse).
            if not is_inverse and ab in ("ABILITY_SHADOW_TAG", "ABILITY_ARENA_TRAP"):
                if not is_doubles and ((peak_off <= 80 and not mf["has_tera_setup"]) or (ab == "ABILITY_ARENA_TRAP" and ehp <= 50)):
                    delta = -2
                else:
                    delta = -1
            elif ab_ref >= 10:
                if rec.symbol == "SPECIES_SMEARGLE":
                    # Tera Grass blanks Spore in all formats; Normal also loses Fake Out to Tera Ghost.
                    delta = -1 if (is_inverse and not is_doubles) else -2
                elif (
                    not is_doubles
                    and not is_inverse
                    and mf["has_tera_fixed_or_counter"]
                    and peak_off <= 75
                    and (mf["has_recovery"] or rec.symbol in ("SPECIES_PYUKUMUKU", "SPECIES_SHUCKLE"))
                    and ab not in _TERA_REG_EXEMPT_ABS
                ):
                    # Singles Normal: Tera Ghost blanks Seismic Toss/Counter; Tera Dark blanks Mirror Coat.
                    delta = -1
                elif ab == "ABILITY_PRANKSTER" and peak_off <= 95 and not mf["has_tailwind"]:
                    # Tera Dark blanks Prankster disruption across all 4 contexts.
                    delta = -1
                elif (
                    not is_inverse
                    and mf["has_fake_out"]
                    and peak_off <= 105
                    and not has_sig_tera
                    and not mf["has_recovery"]
                    and ab not in _TERA_REG_EXEMPT_ABS
                    and "TYPE_STEEL" not in rec.types
                    and (is_doubles or "TYPE_NORMAL" in rec.types)
                ):
                    # Normal Doubles: low-offense Fake Out disruptors dodged by Tera Ghost;
                    # Normal Singles: only Normal-STAB Fake Out bots (e.g. Ambipom/Lopunny) whose whole kit is blanked.
                    delta = -1
                elif (
                    is_doubles
                    and is_inverse
                    and mf["has_spore_or_sleep_powder"]
                    and mf["has_rage_powder"]
                    and peak_off <= 100
                ):
                    # Inverse Doubles: ubiquitous defensive Tera Grass blanks both Spore and Rage Powder (even Amoonguss).
                    delta = -1
                elif (
                    (mf["has_spore_or_sleep_powder"] or (is_doubles and mf["has_rage_powder"]))
                    and peak_off <= 100
                    and not has_sig_tera
                    and ab not in _TERA_REG_EXEMPT_ABS
                ):
                    # Low-offense Spore / Sleep Powder (and Doubles Rage Powder) specialists blanked by Tera Grass.
                    delta = -1

    # Returns total Tera cost anchored on this single ability's own context base.
    return ab_ref + delta


def _eval_single_ability_z(
    rec: SpeciesRecord,
    ab: str,
    ab_ref: int,
    ceiling: int,
    estats: tuple[int, int, int, int, int, int],
    mf: dict[str, bool],
    sig_z_pts: float,
    is_sig_omniboost: bool,
    is_restr: bool,
    is_doubles: bool,
    is_inverse: bool,
) -> int:
    """Compute total Z-Move rule cost for one candidate ability `ab` in a specific battle context.

    Separates Singles vs Doubles (Doubles-only Z-Destiny Bond Follow Me, stronger Clangorous
    Soulblaze / Extreme Evoboost / Z-Tailwind / Groundium Z ally-safe Tectonic Rage vs Singles 1v1
    Z-Conversion / Z-Hypnosis / Z-Belly Drum / Z-Splash / Z-Mirror Move / Solar Beam lure) and
    Normal vs Inverse Battle (unresisted Normal Breakneck Blitz / Pulverizing Pancake and
    Ice/Grass/Bug/Dragon Z-nukes).

    Args:
      rec: Species record being scored.
      ab: Single candidate ABILITY_* symbol.
      ab_ref: Base quarter cost anchored to this ability's own Step 5 baseline for this context.
      ceiling: Species maximum allowed quarter cost for non-Mega gimmicks in this context.
      estats: Un-multiplied combat-form (hp, atk, def, spa, spd, spe) tuple for `ab`.
      mf: Pure move-based flags from _compute_movepool_scores.
      sig_z_pts: Format-specific curated signature Z-Move score for rec (0.0 if none).
      is_sig_omniboost: True for Extreme Evoboost / Clangorous Soulblaze users.
      is_restr: True for restricted legendaries.
      is_doubles: True for Doubles, False for Singles.
      is_inverse: True for Inverse Battle, False for Normal Battle.
    Returns:
      Total Z-Move quarter cost (ab_ref + non-negative delta) for `ab`.
    """
    _, eatk, _, espa, _, espe = estats
    ab_atk, ab_spa, _, _ = _effective_gimmick_offense(rec, ab, estats)
    is_physical_hustle = (ab == "ABILITY_HUSTLE" and eatk >= 70 and eatk >= espa - 5)

    z_status_pts = 0.0
    z_off_pts = 0.0
    z_ab_pts = 0.0

    if ab in ("ABILITY_TRUANT", "ABILITY_SLOW_START"):
        pts = 0.0
    else:
        peak_off = max(ab_atk, ab_spa)

        # 1) Best Z-Status combo path derived from ROM Z_EFFECT_* table (Singles vs Doubles).
        if mf["has_z_omniboost"] and peak_off >= 85 and ab_ref >= 11:
            z_status_pts = max(z_status_pts, 1.5 if is_doubles else 2.8)
        if mf["has_z_sleep_speed"] and peak_off >= 100 and espe >= 75:
            if peak_off >= 110 and mf["has_setup"]:
                z_status_pts = max(z_status_pts, 1.3 if is_doubles else 2.2)
            else:
                z_status_pts = max(z_status_pts, 0.9 if is_doubles else 1.5)
        if mf["has_z_belly_drum"] and ab_atk >= 70:
            z_status_pts = max(z_status_pts, 1.5 if is_doubles else 2.2)
        has_z_weather_setup = (
            (mf["has_rain_dance_setup"] and ("TYPE_WATER" in rec.types or ab == "ABILITY_SWIFT_SWIM"))
            or (mf["has_sunny_day_setup"] and ("TYPE_FIRE" in rec.types or ab in ("ABILITY_CHLOROPHYLL", "ABILITY_SOLAR_POWER")))
        )
        if has_z_weather_setup and ab_spa >= 95:
            z_status_pts = max(z_status_pts, 1.2 if is_doubles else 2.0)
        if mf["has_z_nature_power"] and ab == "ABILITY_PRANKSTER":
            z_status_pts = max(z_status_pts, 1.6 if is_doubles else 1.8)
        if mf["has_z_mirror_move"] and ab_atk >= 95 and ab_atk >= ab_spa:
            z_status_pts = max(z_status_pts, 1.1 if is_doubles else 1.8)
        if mf["has_z_splash"] and ab_atk >= 90 and ab_atk >= ab_spa:
            z_status_pts = max(z_status_pts, 1.1 if is_doubles else 1.8)
        if mf["has_z_crit_combo"] and ab in ("ABILITY_SUPER_LUCK", "ABILITY_SNIPER"):
            z_status_pts = max(z_status_pts, 1.7 if is_doubles else 1.3)
        elif is_doubles and mf["has_z_tailwind"] and peak_off >= 100 and ab_ref >= 13:
            # Z-Tailwind gives team Speed + +2 Crit stages in Doubles.
            z_status_pts = max(z_status_pts, 1.1)
        if mf["has_z_spd2_status"] and peak_off >= 115 and 60 <= espe <= 95:
            z_status_pts = max(z_status_pts, 1.0 if is_doubles else 1.4)
        if mf["has_z_parting_heal"] and ab_ref >= 12:
            if is_doubles:
                z_status_pts = max(z_status_pts, 1.2 if ab == "ABILITY_PRANKSTER" else 1.0)
            else:
                z_status_pts = max(z_status_pts, 1.6 if ab == "ABILITY_PRANKSTER" else 1.3)
        if is_doubles and mf["has_z_destiny_redirect"] and (espe >= 95 or ab == "ABILITY_PRANKSTER") and ab_ref >= 13:
            # Z-Destiny Bond grants Follow Me redirection ONLY in Doubles.
            z_status_pts = max(z_status_pts, 1.5)

        # 2) Best regular offensive Type-Z path: 2-turn bypass vs drawback/setup/coverage Type-Z.
        two_turn_pts = 0.0
        if mf["has_z_ice_two_turn"] and peak_off >= 120:
            two_turn_pts = max(two_turn_pts, 2.3 if is_doubles else 2.6)
        if mf["has_z_sky_attack"] and "TYPE_FLYING" in rec.types and ab_atk >= 90:
            two_turn_pts = max(two_turn_pts, 1.6 if is_doubles else 2.0)
        if mf["has_z_ghost_two_turn"] and "TYPE_GHOST" in rec.types and ab_atk >= 90:
            two_turn_pts = max(two_turn_pts, 1.6 if is_doubles else 2.0)
        if mf["has_z_fly_two_turn"] and ab_atk >= 100:
            if "TYPE_FLYING" in rec.types or mf["has_setup"]:
                two_turn_pts = max(two_turn_pts, 1.4 if is_doubles else 1.9)
            elif ab_atk >= 105:
                two_turn_pts = max(two_turn_pts, 1.1 if is_doubles else 1.4)
        if mf["has_z_charge_special"] and ab_spa >= 105:
            two_turn_pts = max(two_turn_pts, 1.5 if is_doubles else 1.7)
        if mf["has_z_solar_lure"] and peak_off >= 100 and "TYPE_GRASS" not in rec.types:
            solar_base = 1.1 if is_doubles else 1.6
            if is_inverse:
                # Grass hits 7 types 2x in Inverse Battle.
                solar_base += 0.3
            two_turn_pts = max(two_turn_pts, solar_base)
        if mf["has_z_dig"] and ab in ("ABILITY_PROTEAN", "ABILITY_LIBERO") and peak_off >= 95:
            two_turn_pts = max(two_turn_pts, 1.1 if is_doubles else 1.5)

        nuke_pts = 0.0
        if ab == "ABILITY_CONTRARY" and mf["has_stat_drop_nuke"]:
            nuke_pts = max(nuke_pts, 1.2 if is_doubles else 1.8)
        if mf["has_z_nuke"] and peak_off >= 100:
            if mf["has_z_v_create"]:
                nuke_pts = max(nuke_pts, 2.0 if is_doubles else 2.2)
            elif peak_off >= 120 and mf["has_setup"]:
                nuke_pts = max(nuke_pts, 1.7 if is_doubles else 2.0)
            elif mf["has_setup"]:
                nuke_pts = max(nuke_pts, 1.3 if is_doubles else 1.6)
            elif peak_off >= 115:
                nuke_pts = max(nuke_pts, 1.3)
            else:
                nuke_pts = max(nuke_pts, 1.0)
            if mf["has_z_multi_coverage"] and peak_off >= 100:
                nuke_pts += 0.3
        if mf["has_electric_stab_nuke"] and peak_off >= 95:
            elec_z = 1.8 if (peak_off >= 115 or mf["has_setup"]) else 1.2
            nuke_pts = max(nuke_pts, elec_z)
        if is_doubles and mf["has_ground_z_doubles"] and ab_atk >= 100:
            # Groundium Z converts Earthquake into single-target 180 BP Tectonic Rage (ally-safe, ignores Grassy Terrain).
            nuke_pts = max(nuke_pts, 1.4) + 0.3

        # Inverse Battle: unresisted Normal Breakneck Blitz / Pulverizing Pancake and 7-SE Ice/Grass/Bug/Dragon Z-nukes.
        inv_z_extra = 0.0
        if is_inverse and peak_off >= 95:
            if mf["has_normal_z_nuke"]:
                inv_z_extra = 0.9 if is_doubles else 1.0
            elif peak_off >= 100 and (mf["has_z_nuke"] or mf["has_z_ice_two_turn"]) and (
                "TYPE_ICE" in rec.types or "TYPE_GRASS" in rec.types or "TYPE_BUG" in rec.types or "TYPE_DRAGON" in rec.types
            ):
                inv_z_extra = 0.4

        z_off_pts = max(two_turn_pts, nuke_pts) + inv_z_extra
        if two_turn_pts >= 1.5 and nuke_pts >= 1.4:
            z_off_pts += 0.3

        # 3) Ability synergy with single-turn Z nukes (KO snowball, Terrain/Weather/Transistor, Hustle).
        if (
            ab in {
                "ABILITY_BEAST_BOOST", "ABILITY_MOXIE", "ABILITY_SOUL_HEART",
                "ABILITY_GRIM_NEIGH", "ABILITY_CHILLING_NEIGH", "ABILITY_BATTLE_BOND",
            }
            and peak_off >= 100
        ):
            if is_doubles and ab == "ABILITY_SOUL_HEART":
                z_ab_pts += 1.3
            else:
                z_ab_pts += 1.0 if is_doubles else 1.2
        if is_physical_hustle and eatk >= 85:
            z_ab_pts += 1.1 if is_doubles else 1.4
        if (
            ab in {
                "ABILITY_ELECTRIC_SURGE", "ABILITY_PSYCHIC_SURGE", "ABILITY_GRASSY_SURGE",
                "ABILITY_TRANSISTOR", "ABILITY_DRAGONS_MAW", "ABILITY_ADAPTABILITY",
                "ABILITY_PROTEAN", "ABILITY_LIBERO", "ABILITY_DROUGHT", "ABILITY_DRIZZLE",
                "ABILITY_HADRON_ENGINE", "ABILITY_ORICHALCUM_PULSE",
            }
            and peak_off >= 95
        ):
            z_ab_pts += 0.9

        # Inverse Battle lifts Normal/Dragon signature Z-Moves (Pulverizing Pancake, Clangorous Soulblaze).
        eff_sig_z = sig_z_pts
        if is_inverse and eff_sig_z >= 1.8:
            if "TYPE_NORMAL" in rec.types:
                eff_sig_z += 1.0
            elif "TYPE_DRAGON" in rec.types:
                eff_sig_z += 0.3

        # Regular Type-Z / Z-Status and Signature Z compete for the single held-item slot.
        gen_z_pts = max(z_status_pts, z_off_pts) + z_ab_pts
        if z_status_pts >= 1.3 and z_off_pts >= 1.4:
            gen_z_pts += 0.4
        pts = max(eff_sig_z, gen_z_pts)
        if eff_sig_z >= 2.0 and z_status_pts >= 1.5:
            pts += 0.4

        # Gorilla Tactics prefers Choice items; Schooling prefers recovery items to stay >25% HP.
        if ab == "ABILITY_GORILLA_TACTICS":
            pts = min(pts, 1.0)
        if ab == "ABILITY_SCHOOLING":
            pts *= 0.7

        # Signature held-item users (Light Ball / Thick Club / Deep Sea Tooth) pay item-loss tax.
        if (
            rec.symbol.startswith("SPECIES_PIKACHU")
            or rec.symbol.startswith("SPECIES_MAROWAK")
            or rec.symbol in ("SPECIES_CUBONE", "SPECIES_CLAMPERL")
        ):
            pts = max(0.0, pts - 2.0)

        if rec.can_evolve and not is_sig_omniboost:
            pts *= 0.5
        if ab_ref >= 24:
            pts = min(pts, 3.0 if (is_restr and mf["has_z_ice_two_turn"]) else 2.0)
        elif ab_ref >= 20 and not is_sig_omniboost:
            pts = min(pts, 3.0)

    has_elite_z = (
        (mf["has_z_omniboost"] and not is_doubles)
        or (not is_doubles and mf["has_z_sleep_speed"] and mf["has_top_setup"] and z_ab_pts >= 1.2)
        or (sig_z_pts >= 3.0 and z_status_pts >= 1.5)
        or (is_inverse and mf["has_normal_z_nuke"] and (mf["has_z_omniboost"] or sig_z_pts >= 1.8))
    )
    z_cap = 6 if is_sig_omniboost else (4 if has_elite_z else 3)
    delta = max(0, min(z_cap, int(round(pts))))
    delta = min(delta, max(0, ceiling - ab_ref))
    # Returns total Z-Move cost anchored on this single ability's own context base.
    return ab_ref + delta


def generate_ranks(
    repo_root: pathlib.Path,
) -> tuple[list[SpeciesRankResult], dict[int, SpeciesRecord], str]:
    """Run the full multi-rule Champions-aware scoring and ROM header generation pipeline."""
    cpp = find_cpp()
    str_defs = ["-D_(x)=__STR__(x)", "-DCOMPOUND_STRING(x)=__STR__(x)", "-DITEM_NAME(x)=__STR__(x)"]

    # Step 1: Parse species/type enums and canonical alias links.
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

    # Step 2: Extract abilities, form change tables, signature Z-Moves, and all active species metadata.
    ability_ratings = parse_ability_ratings(cpp, repo_root, str_defs)
    battle_only_targets, battle_floor_links, mega_links, gmax_bases, table_battle_targets, table_mega_targets = (
        _parse_form_change_tables_full(cpp, repo_root)
    )
    signature_z_moves = _parse_signature_z_moves(repo_root)
    z_effects_by_kind = _parse_z_move_effects(cpp, repo_root, str_defs)
    records = extract_species_records(cpp, repo_root, species_ids, type_ids, str_defs)
    active_ids = set(records.keys())
    by_sym = {r.symbol: r for r in records.values()}

    # Transitively link direct and 2-hop battle-form Mega targets (e.g. Zygarde Power Construct
    # -> Zygarde-Complete -> SPECIES_ZYGARDE_MEGA) directly from form_change_tables.h.
    for rec in records.values():
        if rec.is_mega or rec.is_primal or rec.is_ultra_burst or rec.is_gigantamax:
            continue
        direct_megas = table_mega_targets.get(rec.form_change_table, set()) - {rec.symbol}
        if direct_megas:
            mega_links.setdefault(rec.symbol, set()).update(direct_megas)
        for bt_sym in table_battle_targets.get(rec.form_change_table, ()):
            bt_rec = by_sym.get(bt_sym)
            if bt_rec:
                hop_megas = table_mega_targets.get(bt_rec.form_change_table, set()) - {rec.symbol}
                if hop_megas:
                    mega_links.setdefault(rec.symbol, set()).update(hop_megas)

    # Step 3: Load curated base, gimmick, rule override, pre-evo allowlist, and Showdown snapshot.
    curated_dir = repo_root / "tools" / "custom_species_rank"
    base_overrides = load_base_overrides(
        curated_dir / "rank_overrides_base.tsv", species_ids, alias_map, active_ids
    )
    gimmick_overrides = load_gimmick_overrides(
        curated_dir / "rank_overrides_gimmicks.tsv", species_ids, alias_map, active_ids
    )
    rule_overrides = load_rule_overrides(
        curated_dir / "rank_overrides_rules.tsv", species_ids, alias_map, active_ids, records
    )
    allowlist = load_pre_evo_allowlist(
        curated_dir / "scout_pre_evo_allowlist.tsv", species_ids, alias_map, active_ids
    )

    sd_path = curated_dir / "showdown_formats_snapshot.json"
    if not sd_path.is_file():
        raise FileNotFoundError(f"Showdown snapshot JSON not found: {sd_path}")
    sd_entries: dict[str, dict[str, str]] = json.loads(sd_path.read_text(encoding="utf-8"))["entries"]

    # Resolve Champions raw point adjustments by canonical species ID.
    champions_deltas: dict[int, tuple[float, float]] = {}
    for raw_sym, delta_pair in RAW_CHAMPIONS_DELTAS.items():
        sid = _resolve_species_id(raw_sym, species_ids, alias_map, active_ids, raw_sym)
        champions_deltas[sid] = delta_pair

    # Step 4: Load full legal learnsets (porymoves + Gen 9 level-up + same-natDex fallback).
    valid_sp, gl_alias = gl.parse_species_table(repo_root / "include" / "constants" / "species.h")
    move_order = gl.parse_standard_moves(repo_root / "include" / "constants" / "moves.h")
    porymoves_merged = gl.collect_all_learnables(
        repo_root / "tools" / "learnset_helpers" / "porymoves_files",
        valid_sp,
        gl_alias,
        move_order,
    )
    porymoves_by_natdex: dict[str, set[str]] = {}
    for rec in records.values():
        if rec.nat_dex_symbol == "NATIONAL_DEX_NONE":
            continue
        pm = porymoves_merged.get(rec.symbol) or porymoves_merged.get(gl_alias.get(rec.symbol, rec.symbol))
        if pm:
            porymoves_by_natdex.setdefault(rec.nat_dex_symbol, set()).update(pm.keys())
    gen9_level_sets = _parse_gen9_level_up_learnsets(repo_root)

    excluded_ids, cosmetic_base_by_variant = identify_excluded_and_cosmetic_bases(
        records, battle_only_targets, alias_map
    )

    # Step 5: Compute the 4 base rule costs (S_BASE, D_BASE, S_INV, D_INV) for all 1,571 species
    # by evaluating each candidate ability slot independently and taking the highest-scoring slot.
    base_costs: dict[int, list[int]] = {}
    auto_scores: dict[int, float] = {}
    move_flags_by_id: dict[int, dict[str, bool]] = {}
    per_ab_base: dict[int, list[tuple[str, tuple[int, int, int, int], tuple[int, int, int, int, int, int]]]] = {}

    for sid in sorted(active_ids):
        rec = records[sid]
        canon = alias_map.get(rec.symbol, rec.symbol)
        pool: set[str] = set()
        pm_direct = porymoves_merged.get(rec.symbol) or porymoves_merged.get(canon)
        if pm_direct:
            pool.update(pm_direct.keys())
        if rec.level_up_symbol and rec.level_up_symbol in gen9_level_sets:
            for mv in gen9_level_sets[rec.level_up_symbol]:
                if mv in move_order:
                    pool.add(mv)
        if not pm_direct and rec.nat_dex_symbol != "NATIONAL_DEX_NONE":
            pool.update(porymoves_by_natdex.get(rec.nat_dex_symbol, ()))

        m_s, m_d, mflags = _compute_movepool_scores(pool, rec, z_effects_by_kind)
        move_flags_by_id[sid] = mflags

        # Pick the highest-BST distinct combat form linked in this species' FormChangeTable.
        alt_targets = [
            by_sym[t]
            for t in table_battle_targets.get(rec.form_change_table, ())
            if t != rec.symbol and t in by_sym
        ]
        target_rec = (
            max(
                alt_targets,
                key=lambda r: r.base_hp + r.base_atk + r.base_def + r.base_spa + r.base_spd + r.base_spe,
            )
            if alt_targets
            else None
        )

        off_norm = compute_offensive_stab_score(rec.types, inverse=False)
        off_inv = compute_offensive_stab_score(rec.types, inverse=True)
        inv_extra = 12.0 if (mflags["has_espeed_or_boomburst"] and "TYPE_NORMAL" in rec.types) else 0.0

        sd_ent = _match_showdown(rec.symbol, sd_entries)
        sd_s = 0.0
        sd_d = 0.0
        if sd_ent:
            t_lbl = sd_ent.get("tier")
            ndt_lbl = sd_ent.get("natDexTier")
            dt_lbl = sd_ent.get("doublesTier")
            if t_lbl in SD_SINGLES_BONUS:
                sd_s = SD_SINGLES_BONUS[t_lbl]
            elif ndt_lbl in SD_SINGLES_BONUS:
                sd_s = SD_SINGLES_BONUS[ndt_lbl] * 0.85
            if dt_lbl in SD_DOUBLES_BONUS:
                sd_d = SD_DOUBLES_BONUS[dt_lbl]
            elif t_lbl in ("AG", "Uber") or ndt_lbl in ("AG", "Uber"):
                sd_d = 24.0

        ch_s, ch_d = champions_deltas.get(sid, (0.0, 0.0))

        # Score each candidate ability slot independently and take max per base axis.
        s_base = COST_MIN
        d_base = COST_MIN
        s_inv = COST_MIN
        d_inv = COST_MIN
        best_auto = -9999.0
        ab_rows: list[tuple[str, tuple[int, int, int, int], tuple[int, int, int, int, int, int]]] = []
        for ab in _candidate_abilities(rec):
            sb_a, db_a, si_a, di_a, sc_s_a, sc_d_a, estats_a = _eval_single_ability_base(
                rec, ab, target_rec, pool, ability_ratings,
                m_s, m_d, sd_s, sd_d, ch_s, ch_d, off_norm, off_inv, inv_extra,
            )
            ab_rows.append((ab, (sb_a, db_a, si_a, di_a), estats_a))
            s_base = max(s_base, sb_a)
            d_base = max(d_base, db_a)
            s_inv = max(s_inv, si_a)
            d_inv = max(d_inv, di_a)
            best_auto = max(best_auto, sc_s_a, sc_d_a)

        auto_scores[sid] = best_auto
        per_ab_base[sid] = ab_rows

        cur = base_overrides.get(sid)
        if cur:
            if cur[0] is not None:
                s_base = cur[0]
            if cur[1] is not None:
                d_base = cur[1]
            if cur[2] is not None:
                s_inv = cur[2]
            if cur[3] is not None:
                d_inv = cur[3]

        base_costs[sid] = [s_base, d_base, s_inv, d_inv]

    # Propagate SINGLE_BASE_FORM_DEX (Arceus/Silvally) and Pass 2 cosmetic duplicates.
    # Arceus Plates keep Plate 1.2x STAB + type freedom (-1 vs free-item Normal);
    # Silvally Memories get no damage boost (-1 vs free-item Normal).
    for dex, base_sym in SINGLE_BASE_FORM_DEX.items():
        base_rec = by_sym.get(base_sym)
        if not base_rec:
            continue
        item_lock_drop = 1 if dex == "NATIONAL_DEX_SILVALLY" else 0
        for sid, rec in records.items():
            if rec.nat_dex_symbol == dex and sid != base_rec.species_id and sid not in base_overrides:
                base_costs[sid] = [max(COST_MIN, v - item_lock_drop) for v in base_costs[base_rec.species_id]]
    for var_sid, base_sid in cosmetic_base_by_variant.items():
        if var_sid not in base_overrides:
            base_costs[var_sid] = list(base_costs[base_sid])

    # Propagate curated cosmetic Mega variants sharing identical stats/types/abilities
    # (e.g. Magearna-Original-Mega from Magearna-Mega, Tatsugiri Droopy/Stretchy-Mega from Curly-Mega).
    mega_cosmetic_groups: dict[tuple, list[int]] = {}
    for sid, rec in records.items():
        if not rec.is_mega or rec.nat_dex_symbol == "NATIONAL_DEX_NONE":
            continue
        sig = (
            rec.nat_dex_symbol,
            rec.types,
            (rec.base_hp, rec.base_atk, rec.base_def, rec.base_spa, rec.base_spd, rec.base_spe),
            rec.abilities,
        )
        mega_cosmetic_groups.setdefault(sig, []).append(sid)
    for group_sids in mega_cosmetic_groups.values():
        if len(group_sids) <= 1:
            continue
        curated_sids = [s for s in sorted(group_sids) if s in base_overrides]
        if curated_sids:
            src_sid = curated_sids[0]
            for dst_sid in group_sids:
                if dst_sid not in base_overrides:
                    base_costs[dst_sid] = list(base_costs[src_sid])

    # Floor battle-only Tera and switch-in forms at their END_BATTLE base forms across all 4 bases.
    for target_sym, base_syms in battle_floor_links.items():
        target_sid = species_ids.get(alias_map.get(target_sym, target_sym))
        if target_sid is None or target_sid not in base_costs or target_sid in base_overrides:
            continue
        for base_sym in base_syms:
            base_sid = species_ids.get(alias_map.get(base_sym, base_sym))
            if base_sid is None or base_sid not in base_costs:
                continue
            for idx in range(4):
                base_costs[target_sid][idx] = max(base_costs[target_sid][idx], base_costs[base_sid][idx])

    # Step 6: Compute all 16 context-separated gimmick bonus tables
    # (4 base contexts [S_NORM, D_NORM, S_INV, D_INV] x 4 gimmicks [MEGA, Z, DMAX, TERA])
    # via independent per-ability evaluation anchored strictly to each context's own base.
    gimmick_bonuses: dict[int, list[list[int]]] = {}
    for sid in sorted(active_ids):
        rec = records[sid]
        mf = move_flags_by_id[sid]
        is_restr = rec.is_restricted_legendary
        is_already_gimmick_form = rec.is_mega or rec.is_primal or rec.is_ultra_burst or rec.is_gigantamax
        ab_rows = per_ab_base[sid]

        weak_2x_norm = sum(1 for a in ALL_TYPES if normal_type_mult(a, rec.types) == 2.0)
        weak_4x_norm = sum(1 for a in ALL_TYPES if normal_type_mult(a, rec.types) >= 4.0)
        weak_2x_inv = sum(1 for a in ALL_TYPES if inverse_type_mult(a, rec.types) == 2.0)
        weak_4x_inv = sum(1 for a in ALL_TYPES if inverse_type_mult(a, rec.types) >= 4.0)

        is_item_locked_form = (
            is_already_gimmick_form
            or rec.symbol in (
                "SPECIES_DIALGA_ORIGIN", "SPECIES_PALKIA_ORIGIN", "SPECIES_GIRATINA_ORIGIN",
                "SPECIES_ZACIAN_CROWNED", "SPECIES_ZAMAZENTA_CROWNED",
                "SPECIES_OGERPON_WELLSPRING", "SPECIES_OGERPON_HEARTHFLAME", "SPECIES_OGERPON_CORNERSTONE",
                "SPECIES_OGERPON_WELLSPRING_TERA", "SPECIES_OGERPON_HEARTHFLAME_TERA", "SPECIES_OGERPON_CORNERSTONE_TERA",
            )
            or (rec.nat_dex_symbol == "NATIONAL_DEX_SILVALLY" and rec.symbol != "SPECIES_SILVALLY_NORMAL")
            or (rec.nat_dex_symbol == "NATIONAL_DEX_ARCEUS" and rec.symbol != "SPECIES_ARCEUS_NORMAL")
            or (rec.nat_dex_symbol == "NATIONAL_DEX_GENESECT" and rec.symbol != "SPECIES_GENESECT")
        )
        own_sig_z = signature_z_moves.get(rec.symbol, set())
        is_sig_omniboost = bool(own_sig_z & {"MOVE_EXTREME_EVOBOOST", "MOVE_CLANGOROUS_SOULBLAZE"})
        sig_z_s = max((_SIG_Z_SCORES_SINGLES.get(zm, 0.0) for zm in own_sig_z), default=0.0)
        sig_z_d = max((_SIG_Z_SCORES_DOUBLES.get(zm, 0.0) for zm in own_sig_z), default=0.0)

        cur_g_grid = gimmick_overrides.get(sid)
        ctx_matrix: list[list[int]] = []
        for ctx_idx in range(4):
            is_doubles = bool(ctx_idx & 1)
            is_inverse = bool(ctx_idx & 2)
            ref_base = base_costs[sid][ctx_idx]
            auto_ref_best = max(ab_bases[ctx_idx] for _, ab_bases, _ in ab_rows)
            ceiling = COST_MAX if is_restr else (26 if ref_base <= 24 else max(27, min(30, ref_base + 1)))
            weak_2x = weak_2x_inv if is_inverse else weak_2x_norm
            weak_4x = weak_4x_inv if is_inverse else weak_4x_norm
            sig_z_pts = sig_z_d if is_doubles else sig_z_s

            # 1) Gen 6: Mega Evolution / Primal / Ultra Burst delta for this exact context.
            g_mega = _eval_context_g_mega(
                rec, ctx_idx, ref_base, auto_ref_best, ab_rows,
                mega_links, by_sym, base_costs, is_doubles, is_inverse,
            )

            # 2) Gen 7: Z-Move delta for this exact context.
            g_z = 0
            if not is_item_locked_form and (ref_base >= 9 or is_sig_omniboost):
                best_z_tot = ref_base
                for ab, ab_bases, estats in ab_rows:
                    ab_ref = max(COST_MIN, ref_base - (auto_ref_best - ab_bases[ctx_idx]))
                    cand_tot = _eval_single_ability_z(
                        rec, ab, ab_ref, ceiling, estats, mf, sig_z_pts,
                        is_sig_omniboost, is_restr, is_doubles, is_inverse,
                    )
                    if cand_tot > best_z_tot:
                        best_z_tot = cand_tot
                g_z = max(0, best_z_tot - ref_base)

            # 3) Gen 8: Dynamax delta for this exact context.
            g_dmax = 0
            if not is_already_gimmick_form and not rec.is_dynamax_banned and ref_base >= 9:
                best_dmax_tot = -999
                for ab, ab_bases, estats in ab_rows:
                    ab_ref = max(COST_MIN, ref_base - (auto_ref_best - ab_bases[ctx_idx]))
                    cand_tot = _eval_single_ability_dmax(
                        rec, ab, ab_ref, ceiling, estats, mf, weak_2x, weak_4x,
                        is_doubles, is_inverse,
                    )
                    if cand_tot > best_dmax_tot:
                        best_dmax_tot = cand_tot
                g_dmax = best_dmax_tot - ref_base

            # 4) Gen 9: Terastallization delta for this exact context.
            g_tera = 0
            if not is_already_gimmick_form and rec.symbol not in _TERA_BATTLE_ONLY_FORMS and ref_base >= 9:
                best_tera_tot = -999
                for ab, ab_bases, estats in ab_rows:
                    ab_ref = max(COST_MIN, ref_base - (auto_ref_best - ab_bases[ctx_idx]))
                    cand_tot = _eval_single_ability_tera(
                        rec, ab, ab_ref, ceiling, estats, mf, weak_2x, weak_4x,
                        is_doubles, is_inverse,
                    )
                    if cand_tot > best_tera_tot:
                        best_tera_tot = cand_tot
                g_tera = best_tera_tot - ref_base

            row_g = [g_mega, g_z, g_dmax, g_tera]
            if cur_g_grid is not None:
                for g_idx in range(4):
                    if cur_g_grid[ctx_idx][g_idx] is not None:
                        row_g[g_idx] = cur_g_grid[ctx_idx][g_idx]
            ctx_matrix.append(row_g)

        gimmick_bonuses[sid] = ctx_matrix

    # Propagate 4x4 gimmick matrices to Arceus/Silvally and Pass 2 cosmetic duplicates so anchor matches base.
    for dex, base_sym in SINGLE_BASE_FORM_DEX.items():
        base_rec = by_sym.get(base_sym)
        if not base_rec:
            continue
        for sid, rec in records.items():
            if rec.nat_dex_symbol == dex and sid != base_rec.species_id and sid not in gimmick_overrides:
                gimmick_bonuses[sid] = [list(r) for r in gimmick_bonuses[base_rec.species_id]]
    for var_sid, base_sid in cosmetic_base_by_variant.items():
        if var_sid not in gimmick_overrides:
            gimmick_bonuses[var_sid] = [list(r) for r in gimmick_bonuses[base_sid]]

    # Step 7: Group rule overrides by species_id and assemble final SpeciesRankResult rows.
    rules_by_id: dict[int, list[RuleOverrideRow]] = {}
    for ovr in rule_overrides:
        rules_by_id.setdefault(ovr.species_id, []).append(ovr)

    # First compute raw anchors so battle-only Tera/switch-in targets can be floored cleanly against bases.
    anchors_by_id: dict[int, int] = {}
    for sid in sorted(active_ids):
        b4 = tuple(base_costs[sid])
        g4x4 = tuple(tuple(r) for r in gimmick_bonuses[sid])
        rrows = rules_by_id.get(sid, [])
        s_all = resolve_context_cost(b4, g4x4, rrows, False, False, NORM_GIMMICK_ALL)
        d_all = resolve_context_cost(b4, g4x4, rrows, True, False, NORM_GIMMICK_ALL)
        anchors_by_id[sid] = max(s_all, d_all)

    for target_sym, base_syms in battle_floor_links.items():
        target_sid = species_ids.get(alias_map.get(target_sym, target_sym))
        if target_sid is None or target_sid not in anchors_by_id or target_sid in base_overrides:
            continue
        for base_sym in base_syms:
            base_sid = species_ids.get(alias_map.get(base_sym, base_sym))
            if base_sid is not None and base_sid in anchors_by_id:
                anchors_by_id[target_sid] = max(anchors_by_id[target_sid], anchors_by_id[base_sid])

    results: list[SpeciesRankResult] = []
    for sid in sorted(active_ids):
        rec = records[sid]
        sb, db, si, di = base_costs[sid]
        g_sn, g_dn, g_si, g_di = gimmick_bonuses[sid]
        anchor = anchors_by_id[sid]
        base_max = max(sb, db)

        flags = 0
        if sid in base_overrides:
            flags |= FLAG_HAS_OVERRIDE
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
                auto_score=auto_scores[sid],
                cost_quarter=anchor,
                tier=cost_to_tier(anchor),
                flags=flags,
                s_base=sb,
                d_base=db,
                s_inv=si,
                d_inv=di,
                g_mega=g_sn[0],
                g_z=g_sn[1],
                g_dmax=g_sn[2],
                g_tera=g_sn[3],
                dg_mega=g_dn[0],
                dg_z=g_dn[1],
                dg_dmax=g_dn[2],
                dg_tera=g_dn[3],
                si_mega=g_si[0],
                si_z=g_si[1],
                si_dmax=g_si[2],
                si_tera=g_si[3],
                di_mega=g_di[0],
                di_z=g_di[1],
                di_dmax=g_di[2],
                di_tera=g_di[3],
                base_max_cost=base_max,
                base_max_tier=cost_to_tier(base_max),
                macro_tier=cost_to_macro_tier(anchor),
            )
        )

    header_text = render_header(results, rule_overrides)
    return results, records, header_text


def print_summary(results: list[SpeciesRankResult]) -> None:
    """Print 16-tier distribution, override counts, and Scout eligibility summary."""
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
    """Execute synthetic unit checks and end-to-end multi-rule repository invariants."""
    import tempfile

    # Synthetic pure auto-scorer and Inverse chart checks.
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
    assert (
        compute_relative_score(syn_garchomp, fake_ratings)
        > compute_relative_score(syn_manaphy, fake_ratings)
        > compute_relative_score(syn_phione, fake_ratings)
        > compute_relative_score(syn_cosmog, fake_ratings)
    )

    # Verify per-ability max evaluation never mixes aiRating and trait across slots or stacks immunities.
    assert _compute_ability_score(("ABILITY_LIBERO",), {"ABILITY_LIBERO": 0, "ABILITY_PROTEAN": 8}, False) == _compute_ability_score(("ABILITY_PROTEAN",), {"ABILITY_PROTEAN": 8}, False)
    syn_no_stack_a = mk_rec(5, "SYN_NO_STACK_A", (80, 80, 80, 80, 80, 80), ("TYPE_WATER", "TYPE_WATER"), ("ABILITY_UNAWARE", "ABILITY_SAP_SIPPER"))
    syn_no_stack_b = mk_rec(6, "SYN_NO_STACK_B", (80, 80, 80, 80, 80, 80), ("TYPE_WATER", "TYPE_WATER"), ("ABILITY_UNAWARE",))
    assert compute_relative_score(syn_no_stack_a, {"ABILITY_UNAWARE": 6, "ABILITY_SAP_SIPPER": 7}) == compute_relative_score(syn_no_stack_b, {"ABILITY_UNAWARE": 6})

    # Verify Inverse chart flips Ice up and Steel down dramatically.
    assert compute_defensive_type_score(("TYPE_ICE", "TYPE_ICE"), inverse=True) > compute_defensive_type_score(("TYPE_ICE", "TYPE_ICE"), inverse=False)
    assert compute_defensive_type_score(("TYPE_STEEL", "TYPE_STEEL"), inverse=True) < compute_defensive_type_score(("TYPE_STEEL", "TYPE_STEEL"), inverse=False)

    # Verify strict TSV validation rejects bad rows cleanly.
    fake_ids = {"SPECIES_FOO": 1, "SPECIES_BAR": 2, "SPECIES_FOO_ALIAS": 1}
    fake_aliases = {"SPECIES_FOO_ALIAS": "SPECIES_FOO"}
    fake_active = {1, 2}
    bad_base_cases = [
        ("unknown", "SPECIES_NOPE\t10\t10\t10\t10\tbad\n"),
        ("duplicate", "SPECIES_FOO\t10\t10\t10\t10\ta\nSPECIES_FOO_ALIAS\t11\t11\t11\t11\tb\n"),
        ("cost_zero", "SPECIES_FOO\t0\t10\t10\t10\tlow\n"),
        ("cost_41", "SPECIES_FOO\t41\t10\t10\t10\thigh\n"),
    ]
    with tempfile.TemporaryDirectory() as tmpdir:
        tmp = pathlib.Path(tmpdir)
        for label, payload in bad_base_cases:
            p = tmp / f"{label}.tsv"
            p.write_text(payload, encoding="utf-8")
            try:
                load_base_overrides(p, fake_ids, fake_aliases, fake_active)
            except ValueError:
                pass
            else:
                raise AssertionError(f"Expected ValueError for bad base override case: {label}")

        # Verify context-scoped gimmick override validation and specificity layering.
        bad_gimmick_cases = [
            ("bad_fmt", "SPECIES_FOO\tX\t*\t1\t\t\t\tbad\n"),
            ("bad_inv", "SPECIES_FOO\t*\tWEIRD\t1\t\t\t\tbad\n"),
            ("dup_scope", "SPECIES_FOO\tS\tNORMAL\t1\t\t\t\ta\nSPECIES_FOO_ALIAS\tS\tNORMAL\t2\t\t\t\tb\n"),
            ("empty_vals", "SPECIES_FOO\t*\t*\t\t\t\t\tempty\n"),
        ]
        for label, payload in bad_gimmick_cases:
            p = tmp / f"g_{label}.tsv"
            p.write_text(payload, encoding="utf-8")
            try:
                load_gimmick_overrides(p, fake_ids, fake_aliases, fake_active)
            except ValueError:
                pass
            else:
                raise AssertionError(f"Expected ValueError for bad gimmick override case: {label}")

        ok_g = tmp / "ok_g.tsv"
        ok_g.write_text(
            "species\tformat\tinverse\tg_mega\tg_z\tg_dmax\tg_tera\treason\n"
            "SPECIES_FOO\t*\t*\t1\t2\t3\t4\tbase\n"
            "SPECIES_FOO\tD\t*\t\t\t9\t\tdoubles dmax\n"
            "SPECIES_FOO\tD\tINVERSE\t\t\t\t-1\tdoubles inv tera\n",
            encoding="utf-8",
        )
        parsed_g = load_gimmick_overrides(ok_g, fake_ids, fake_aliases, fake_active)[1]
        assert parsed_g == [[1, 2, 3, 4], [1, 2, 9, 4], [1, 2, 3, 4], [1, 2, 9, -1]]

    # End-to-end real repository generation and determinism check.
    results1, records1, header1 = generate_ranks(repo_root)
    results2, _, header2 = generate_ranks(repo_root)
    assert header1 == header2, "Generated C header is not deterministic across two runs"
    assert len(results1) == 1571, f"Unexpected active species count: {len(results1)}"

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
    curated_dir = repo_root / "tools" / "custom_species_rank"
    curated_base = load_base_overrides(curated_dir / "rank_overrides_base.tsv", species_ids, alias_map, set(records1.keys()))
    curated_rules = load_rule_overrides(curated_dir / "rank_overrides_rules.tsv", species_ids, alias_map, set(records1.keys()), records1)
    rules_by_id: dict[int, list[RuleOverrideRow]] = {}
    for ovr in curated_rules:
        rules_by_id.setdefault(ovr.species_id, []).append(ovr)

    def get_res(sym: str) -> SpeciesRankResult:
        canon = alias_map.get(sym, sym)
        sid = species_ids.get(canon) or species_ids.get(sym)
        assert sid is not None and sid in by_id, f"Missing canonical species {canon} (from {sym})"
        return by_id[sid]

    def ctx_cost(sym: str, is_doubles: bool, is_inverse: bool, mask: int) -> int:
        r = get_res(sym)
        return resolve_context_cost(
            (r.s_base, r.d_base, r.s_inv, r.d_inv),
            r.gimmick_matrix(),
            rules_by_id.get(r.species_id, []),
            is_doubles,
            is_inverse,
            mask,
        )

    # Verify FLAG_HAS_OVERRIDE matches explicit rank_overrides_base.tsv exactly.
    override_flagged = {r.species_id for r in results1 if r.flags & FLAG_HAS_OVERRIDE}
    assert override_flagged == set(curated_base.keys())

    # Verify bounds and 16-tier consistency for all 1,571 active species.
    for r in results1:
        assert COST_MIN <= r.cost_quarter <= COST_MAX
        assert COST_MIN <= r.base_max_cost <= COST_MAX
        assert r.tier == cost_to_tier(r.cost_quarter)
        assert r.macro_tier == cost_to_macro_tier(r.cost_quarter)
        assert r.base_max_tier == cost_to_tier(r.base_max_cost)
        for v in (r.s_base, r.d_base, r.s_inv, r.d_inv):
            assert COST_MIN <= v <= COST_MAX

    # Verify Champions-aware relative anchors & key fixes.
    assert get_res("SPECIES_REGICE").d_base > get_res("SPECIES_EELEKTROSS").d_base
    assert get_res("SPECIES_VICTINI").s_base > get_res("SPECIES_ZEBSTRIKA").s_base
    assert get_res("SPECIES_VICTINI").s_base > get_res("SPECIES_BOUFFALANT").s_base
    assert get_res("SPECIES_SLAKING").s_base <= 12
    assert get_res("SPECIES_WISHIWASHI_SOLO").s_base >= 11
    assert get_res("SPECIES_DITTO").s_base >= 18
    assert get_res("SPECIES_SMEARGLE").d_base >= 20
    assert get_res("SPECIES_FARIGIRAF").d_base >= 21
    assert get_res("SPECIES_GOTHITELLE").d_base >= 20
    assert get_res("SPECIES_FERROTHORN").s_base >= 19
    assert get_res("SPECIES_FERROTHORN").s_inv <= 14
    assert get_res("SPECIES_REGICE").s_inv > get_res("SPECIES_REGICE").s_base
    assert get_res("SPECIES_CLEFAIRY").d_base >= 17
    assert get_res("SPECIES_MAROWAK_ALOLA").d_base >= 16
    assert get_res("SPECIES_CLAMPERL").s_base >= 10
    assert get_res("SPECIES_WOBBUFFET").s_base > get_res("SPECIES_WOBBUFFET").d_base
    # Verify held-item lock opportunity cost: item-free base forms can outrank item-locked forms.
    assert get_res("SPECIES_PALKIA").s_base >= get_res("SPECIES_PALKIA_ORIGIN").s_base
    assert get_res("SPECIES_DIALGA").s_base > get_res("SPECIES_DIALGA_ORIGIN").s_base
    assert get_res("SPECIES_GARCHOMP").s_base > get_res("SPECIES_GARCHOMP_MEGA").s_base
    assert get_res("SPECIES_SILVALLY_NORMAL").s_base > get_res("SPECIES_SILVALLY_FIRE").s_base

    # Verify C-ternary .types evaluation (Gen 6 Fairy updates on types[0]).
    assert records1[get_res("SPECIES_TOGEKISS").species_id].types == ("TYPE_FAIRY", "TYPE_FLYING")
    assert records1[get_res("SPECIES_TOGETIC").species_id].types == ("TYPE_FAIRY", "TYPE_FLYING")

    # Verify generalized automatic rules (no manual base/rule overrides needed for these archetypes).
    for auto_sym in (
        "SPECIES_DURANT", "SPECIES_DRACOZOLT", "SPECIES_FLAPPLE", "SPECIES_SQUAWKABILLY_GREEN",
        "SPECIES_KILOWATTREL", "SPECIES_SLAKING", "SPECIES_REGIGIGAS", "SPECIES_ARCHEOPS",
        "SPECIES_MINIOR_METEOR_RED", "SPECIES_MINIOR_CORE_RED", "SPECIES_PALAFIN_ZERO",
        "SPECIES_AEGISLASH_SHIELD", "SPECIES_TOGEKISS",
    ):
        assert not (get_res(auto_sym).flags & FLAG_HAS_OVERRIDE), f"{auto_sym} should be auto-computed"

    # Verify Hustle Dynamax generalizes beyond Durant to Dracozolt, Flapple, Squawkabilly, and Raticate
    # without cross-ability stacking (Dracozolt no longer stacks Hustle + Sand Rush; Lilligant-Hisui no longer stacks Hustle + Chlorophyll).
    assert ctx_cost("SPECIES_DURANT", False, False, NORM_GIMMICK_DYNAMAX) == 21
    assert get_res("SPECIES_DRACOZOLT").g_dmax == 4
    assert ctx_cost("SPECIES_DRACOZOLT", False, False, NORM_GIMMICK_DYNAMAX) == 17
    assert get_res("SPECIES_LILLIGANT_HISUI").g_dmax == 5
    assert ctx_cost("SPECIES_LILLIGANT_HISUI", False, False, NORM_GIMMICK_DYNAMAX) == 21
    assert ctx_cost("SPECIES_FLAPPLE", False, False, NORM_GIMMICK_DYNAMAX) >= 15
    assert ctx_cost("SPECIES_SQUAWKABILLY_GREEN", True, False, NORM_GIMMICK_DYNAMAX) >= 17
    assert ctx_cost("SPECIES_RATICATE", False, False, NORM_GIMMICK_DYNAMAX) >= 11

    # Verify independent per-ability max evaluation prevents cross-slot stacking and lets dominant abilities lead.
    assert get_res("SPECIES_SABLEYE").s_base >= 11 and get_res("SPECIES_SABLEYE").d_base >= 12
    assert get_res("SPECIES_KLEFKI").s_base >= 14 and get_res("SPECIES_KLEFKI").d_base >= 14
    assert get_res("SPECIES_CINDERACE").s_base >= 18 and get_res("SPECIES_CINDERACE").d_base >= 16
    assert get_res("SPECIES_NINETALES").s_base >= 13 and get_res("SPECIES_NINETALES").d_base >= 14
    assert get_res("SPECIES_GOTHITELLE").g_dmax == 0
    assert get_res("SPECIES_ARCANINE").g_dmax == 0
    assert get_res("SPECIES_THUNDURUS_INCARNATE").g_dmax == 4

    # Verify Electric/Flying Dynamax generalizes beyond Kilowattrel to Zapdos, Thundurus, and Oricorio-Pom-Pom.
    assert ctx_cost("SPECIES_KILOWATTREL", True, False, NORM_GIMMICK_DYNAMAX) >= 20
    assert ctx_cost("SPECIES_ORICORIO_POM_POM", False, False, NORM_GIMMICK_DYNAMAX) >= 18
    assert ctx_cost("SPECIES_TOGEKISS", True, False, NORM_GIMMICK_DYNAMAX) >= 21

    # Verify ability battle-form linking and demerit abilities operate automatically.
    assert get_res("SPECIES_MINIOR_METEOR_RED").cost_quarter >= 16
    assert get_res("SPECIES_PALAFIN_ZERO").s_base >= 20
    assert get_res("SPECIES_AEGISLASH_SHIELD").s_base >= 18
    assert get_res("SPECIES_SLAKING").s_base <= 12
    assert get_res("SPECIES_REGIGIGAS").s_base <= 11
    assert get_res("SPECIES_ARCHEOPS").g_dmax >= 4
    assert get_res("SPECIES_DARMANITAN_GALAR_STANDARD").g_dmax == 0

    # Verify Dynamax held-item meta (Weakness Policy under 2x HP, Steam Engine, Clear Body,
    # Solid Rock, Multiscale, Life Orb, Assault Vest) and anti-phazing / fixed-damage regressions.
    # Coalossal's Steam Engine (base 10) gains +6 -> 16 Singles (g_dmax=5 over Flash Fire's base 11), 21 Doubles.
    assert get_res("SPECIES_COALOSSAL").g_dmax == 5
    assert ctx_cost("SPECIES_COALOSSAL", False, False, NORM_GIMMICK_DYNAMAX) == 16
    assert ctx_cost("SPECIES_COALOSSAL", True, False, NORM_GIMMICK_DYNAMAX) == 21
    assert get_res("SPECIES_TYRANITAR").g_dmax >= 3
    assert get_res("SPECIES_METAGROSS").g_dmax >= 3
    assert get_res("SPECIES_RHYPERIOR").g_dmax >= 4
    assert get_res("SPECIES_GLASTRIER").g_dmax >= 4
    assert get_res("SPECIES_LUGIA").g_dmax >= 3
    assert get_res("SPECIES_ALAKAZAM").g_dmax >= 2
    assert get_res("SPECIES_GARGANACL").g_tera == 4
    # Verify full-spec defensive-first 1-Tera-per-team Terastallization model:
    # immunity abilities (Levitate/Earth Eater/Well-Baked Body/Sap Sipper/Flash Fire),
    # Contrary + Stellar Tera Blast, Triage + ROM BP-60 floor (Draining Kiss), Burn Up / Double Shock,
    # 1-Tera slot moderation on generic 4x-weak mid-tiers, and signed -1/-2 Tera-meta regressions.
    assert get_res("SPECIES_HEATRAN").g_tera == 4
    assert get_res("SPECIES_SKELEDIRGE").g_tera == 4
    assert get_res("SPECIES_CRESSELIA").g_tera == 3
    assert get_res("SPECIES_DONDOZO").g_tera == 3
    assert get_res("SPECIES_ARCHALUDON").g_tera == 3
    assert get_res("SPECIES_SERPERIOR").g_tera >= 3
    assert get_res("SPECIES_ENAMORUS_INCARNATE").g_tera == 4
    assert get_res("SPECIES_GOODRA_HISUI").g_tera == 3
    assert get_res("SPECIES_ORTHWORM").g_tera == 2
    assert get_res("SPECIES_DACHSBUN").g_tera == 2
    assert get_res("SPECIES_COMFEY").g_tera == 2
    assert get_res("SPECIES_HATTERENE").g_tera == 2
    assert get_res("SPECIES_PAWMOT").g_tera == 3
    assert get_res("SPECIES_QUAGSIRE").g_tera == 2
    assert get_res("SPECIES_CLODSIRE").g_tera == 2
    assert get_res("SPECIES_DARMANITAN_GALAR_STANDARD").g_tera == 0
    assert get_res("SPECIES_AMOONGUSS").g_tera == 0
    assert get_res("SPECIES_WHIMSICOTT").g_tera == 0
    assert get_res("SPECIES_SWAMPERT").g_tera <= 1
    assert get_res("SPECIES_PANGORO").g_tera <= 1
    assert get_res("SPECIES_WOBBUFFET").g_tera == -2
    assert get_res("SPECIES_DUGTRIO").g_tera == -2
    assert get_res("SPECIES_SMEARGLE").g_tera == -2
    assert get_res("SPECIES_GOTHITELLE").g_tera == -1
    assert get_res("SPECIES_SABLEYE").g_tera == -1
    assert get_res("SPECIES_KLEFKI").g_tera == -1
    assert get_res("SPECIES_AMBIPOM").g_tera == -1
    assert get_res("SPECIES_TOEDSCRUEL").g_tera == -1
    assert get_res("SPECIES_BLISSEY").g_tera == -1
    assert get_res("SPECIES_CLEFAIRY").g_tera == 0
    assert get_res("SPECIES_INDEEDEE_F").g_tera == 0
    # Passive phazers (Roar/Whirlwind/Dragon Tail) and fixed-damage/Counter walls drop under Dynamax;
    # Unaware walls (Dondozo/Quagsire/Skeledirge) and Tailwind/Aurora Veil supports remain exempt.
    assert ctx_cost("SPECIES_SKARMORY", False, False, NORM_GIMMICK_DYNAMAX) < get_res("SPECIES_SKARMORY").s_base
    assert ctx_cost("SPECIES_HIPPOWDON", False, False, NORM_GIMMICK_DYNAMAX) < get_res("SPECIES_HIPPOWDON").s_base
    assert ctx_cost("SPECIES_TING_LU", False, False, NORM_GIMMICK_DYNAMAX) < get_res("SPECIES_TING_LU").s_base
    assert ctx_cost("SPECIES_CHANSEY", False, False, NORM_GIMMICK_DYNAMAX) <= get_res("SPECIES_CHANSEY").s_base - 2
    assert ctx_cost("SPECIES_BLISSEY", False, False, NORM_GIMMICK_DYNAMAX) <= get_res("SPECIES_BLISSEY").s_base - 2
    assert ctx_cost("SPECIES_WOBBUFFET", False, False, NORM_GIMMICK_DYNAMAX) <= get_res("SPECIES_WOBBUFFET").s_base - 2
    assert get_res("SPECIES_DONDOZO").g_dmax >= 0
    assert get_res("SPECIES_QUAGSIRE").g_dmax >= 0
    assert get_res("SPECIES_NINETALES_ALOLA").g_dmax >= 0
    assert get_res("SPECIES_CLEFAIRY").g_dmax >= 0

    # Verify ROM-parsed signature Z-Moves, Z_EFFECT_* status combos, 2-turn Z, and regular Type-Z
    # (regular Type-Z & Z-Status compete equally with signature Z; Pikachu stays Light-Ball-restrained).
    assert ctx_cost("SPECIES_INCINEROAR", False, False, NORM_GIMMICK_Z) == 21
    assert ctx_cost("SPECIES_INCINEROAR", True, False, NORM_GIMMICK_Z) == 26
    assert ctx_cost("SPECIES_DECIDUEYE", False, False, NORM_GIMMICK_Z) == 17
    assert ctx_cost("SPECIES_MIMIKYU_DISGUISED", False, False, NORM_GIMMICK_Z) == 23
    assert ctx_cost("SPECIES_XURKITREE", False, False, NORM_GIMMICK_Z) == 23
    assert ctx_cost("SPECIES_PORYGON_Z", False, False, NORM_GIMMICK_Z) == 20
    assert ctx_cost("SPECIES_KOMMO_O", False, False, NORM_GIMMICK_Z) == 22
    assert ctx_cost("SPECIES_EEVEE", False, False, NORM_GIMMICK_Z) == 14
    assert ctx_cost("SPECIES_VICTINI", False, False, NORM_GIMMICK_Z) == 20
    assert ctx_cost("SPECIES_MANAPHY", False, False, NORM_GIMMICK_Z) == 20
    assert ctx_cost("SPECIES_KYUREM_BLACK", False, False, NORM_GIMMICK_Z) == 33
    assert ctx_cost("SPECIES_AZUMARILL", False, False, NORM_GIMMICK_Z) == 21
    assert ctx_cost("SPECIES_TAPU_KOKO", False, False, NORM_GIMMICK_Z) == 23
    assert ctx_cost("SPECIES_DRAGAPULT", False, False, NORM_GIMMICK_Z) == 25
    assert ctx_cost("SPECIES_SERPERIOR", False, False, NORM_GIMMICK_Z) == 18
    assert ctx_cost("SPECIES_HAWLUCHA", False, False, NORM_GIMMICK_Z) == 17
    assert get_res("SPECIES_PIKACHU").g_z == 0
    assert get_res("SPECIES_MAROWAK_ALOLA").g_z == 0
    assert get_res("SPECIES_REGIELEKI").g_z >= 2
    assert get_res("SPECIES_ZERAORA").g_z >= 2

    # Verify tiered 1-Mega-per-team slot competition model, transitive Zygarde-Mega linking,
    # and native 4-context (S/D x Normal/Inverse) separation across all 4 gimmicks.
    assert ctx_cost("SPECIES_ZYGARDE_50_POWER_CONSTRUCT", False, False, NORM_GIMMICK_MEGA) == 37
    assert ctx_cost("SPECIES_GROUDON", True, False, NORM_GIMMICK_MEGA) == 37
    assert ctx_cost("SPECIES_KYOGRE", True, False, NORM_GIMMICK_MEGA) == 37
    assert ctx_cost("SPECIES_GENGAR", False, False, NORM_GIMMICK_MEGA) == 26
    assert ctx_cost("SPECIES_SALAMENCE", False, False, NORM_GIMMICK_MEGA) == 25
    assert ctx_cost("SPECIES_CHARIZARD", False, False, NORM_GIMMICK_MEGA) == 23
    assert ctx_cost("SPECIES_CHARIZARD", True, False, NORM_GIMMICK_MEGA) == 24
    assert ctx_cost("SPECIES_CHARIZARD", False, True, NORM_GIMMICK_MEGA) == 18
    assert ctx_cost("SPECIES_CHARIZARD", True, True, NORM_GIMMICK_MEGA) == 20
    assert ctx_cost("SPECIES_CHARIZARD", True, False, NORM_GIMMICK_MEGA | NORM_GIMMICK_DYNAMAX) == 26
    assert ctx_cost("SPECIES_DIANCIE", False, False, NORM_GIMMICK_MEGA) == 22
    assert ctx_cost("SPECIES_DIANCIE", True, False, NORM_GIMMICK_MEGA) == 17
    assert ctx_cost("SPECIES_SABLEYE", False, False, NORM_GIMMICK_MEGA) == 20
    assert ctx_cost("SPECIES_SABLEYE", True, False, NORM_GIMMICK_MEGA) == 13
    assert ctx_cost("SPECIES_TATSUGIRI_CURLY", False, False, NORM_GIMMICK_MEGA) == 17
    assert ctx_cost("SPECIES_TATSUGIRI_CURLY", True, False, NORM_GIMMICK_MEGA) == 20
    assert ctx_cost("SPECIES_LOPUNNY", False, False, NORM_GIMMICK_MEGA) == 19
    assert ctx_cost("SPECIES_LOPUNNY", True, False, NORM_GIMMICK_MEGA) == 16
    assert get_res("SPECIES_MAGEARNA_ORIGINAL_MEGA").s_base == get_res("SPECIES_MAGEARNA_MEGA").s_base
    assert get_res("SPECIES_AUDINO").g_mega == 0 and get_res("SPECIES_AUDINO").dg_mega == 0
    assert get_res("SPECIES_PIDGEOT").g_mega == 0 and get_res("SPECIES_PIDGEOT").dg_mega == 0
    assert get_res("SPECIES_ALTARIA").g_mega == 0
    assert get_res("SPECIES_ABOMASNOW").g_mega == 0
    assert get_res("SPECIES_CAMERUPT").g_mega <= 1 and get_res("SPECIES_CAMERUPT").dg_mega == 0
    assert get_res("SPECIES_SLOWBRO").g_mega == 0
    # Non-Mega risers are context-isolated: Imposter Ditto in Singles only; Drizzle in Normal only.
    assert get_res("SPECIES_DITTO").g_mega == 1 and get_res("SPECIES_DITTO").dg_mega == 0
    assert get_res("SPECIES_DITTO").si_mega == 1 and get_res("SPECIES_DITTO").di_mega == 0
    assert get_res("SPECIES_PELIPPER").g_mega == 1 and get_res("SPECIES_PELIPPER").dg_mega == 1
    assert get_res("SPECIES_PELIPPER").si_mega == 0 and get_res("SPECIES_PELIPPER").di_mega == 0
    assert get_res("SPECIES_POLITOED").g_mega == 1 and get_res("SPECIES_POLITOED").si_mega == 0
    assert get_res("SPECIES_CHARIZARD_GMAX").g_mega == 0

    # Verify full 4-context separation (S_NORM / D_NORM / S_INV / D_INV) across Z, Dynamax, Tera, and Mega.
    assert ctx_cost("SPECIES_SHEDINJA", False, False, NORM_GIMMICK_TERA) == 25
    assert ctx_cost("SPECIES_SHEDINJA", True, False, NORM_GIMMICK_TERA) == 24
    assert ctx_cost("SPECIES_SHEDINJA", False, True, NORM_GIMMICK_TERA) == 17
    assert ctx_cost("SPECIES_SHEDINJA", True, True, NORM_GIMMICK_TERA) == 16
    assert ctx_cost("SPECIES_SHEDINJA", False, True, 0) == 5
    assert ctx_cost("SPECIES_MAWILE", False, False, NORM_GIMMICK_MEGA) == 22
    assert ctx_cost("SPECIES_MAWILE", True, False, NORM_GIMMICK_MEGA) == 23
    assert ctx_cost("SPECIES_MAWILE", False, True, NORM_GIMMICK_MEGA) == 14
    assert ctx_cost("SPECIES_MAWILE", True, True, NORM_GIMMICK_MEGA) == 17
    assert ctx_cost("SPECIES_KANGASKHAN", False, False, NORM_GIMMICK_MEGA) == 24
    assert ctx_cost("SPECIES_KANGASKHAN", True, False, NORM_GIMMICK_MEGA) == 25
    assert ctx_cost("SPECIES_KANGASKHAN", False, True, NORM_GIMMICK_MEGA) == 27
    assert ctx_cost("SPECIES_KANGASKHAN", True, True, NORM_GIMMICK_MEGA) == 28
    # Z-Move S/D and Inverse separation (Incineroar, Mimikyu, Xurkitree, Snorlax, Sableye Z-Destiny Bond).
    assert ctx_cost("SPECIES_INCINEROAR", False, True, NORM_GIMMICK_Z) == 19
    assert ctx_cost("SPECIES_INCINEROAR", True, True, NORM_GIMMICK_Z) == 23
    assert ctx_cost("SPECIES_MIMIKYU_DISGUISED", False, False, NORM_GIMMICK_Z) > ctx_cost("SPECIES_MIMIKYU_DISGUISED", True, False, NORM_GIMMICK_Z)
    assert ctx_cost("SPECIES_XURKITREE", False, False, NORM_GIMMICK_Z) > ctx_cost("SPECIES_XURKITREE", True, False, NORM_GIMMICK_Z)
    assert get_res("SPECIES_SNORLAX").si_z > get_res("SPECIES_SNORLAX").g_z
    assert get_res("SPECIES_SABLEYE").g_z == 0 and get_res("SPECIES_SABLEYE").dg_z >= 1
    # Dynamax S/D and Inverse separation (Coalossal, Cobalion Beat Up, Lapras, Singles-only phazers, Inverse Max Strike).
    assert ctx_cost("SPECIES_COALOSSAL", False, True, NORM_GIMMICK_DYNAMAX) == 15
    assert ctx_cost("SPECIES_COALOSSAL", True, True, NORM_GIMMICK_DYNAMAX) == 18
    assert get_res("SPECIES_COBALION").g_dmax == 0 and get_res("SPECIES_COBALION").dg_dmax >= 4
    assert get_res("SPECIES_LAPRAS").dg_dmax > get_res("SPECIES_LAPRAS").g_dmax
    assert get_res("SPECIES_SKARMORY").g_dmax == -1 and get_res("SPECIES_SKARMORY").dg_dmax == 0
    assert get_res("SPECIES_HIPPOWDON").g_dmax == -1 and get_res("SPECIES_HIPPOWDON").dg_dmax == 0
    assert get_res("SPECIES_TING_LU").g_dmax == -1 and get_res("SPECIES_TING_LU").dg_dmax == 0
    assert get_res("SPECIES_BLISSEY").g_dmax == -2 and get_res("SPECIES_BLISSEY").dg_dmax == -1
    assert get_res("SPECIES_SNORLAX").si_dmax > get_res("SPECIES_SNORLAX").g_dmax
    assert get_res("SPECIES_PORYGON_Z").si_dmax > get_res("SPECIES_PORYGON_Z").g_dmax
    # Tera S/D and Inverse separation (Torkoal Doubles Eruption, Ferrothorn Inverse Steel rescue,
    # Normal-only Tera Ghost Fake Out/Shadow Tag regressions vs Inverse Tera Grass Amoonguss drop).
    assert get_res("SPECIES_TORKOAL").dg_tera == 2 and get_res("SPECIES_TORKOAL").g_tera == 1
    assert get_res("SPECIES_PELIPPER").dg_tera == 2 and get_res("SPECIES_PELIPPER").g_tera == 1
    assert get_res("SPECIES_FERROTHORN").si_tera >= 2 and get_res("SPECIES_FERROTHORN").di_tera >= 2
    assert get_res("SPECIES_WOBBUFFET").g_tera == -2 and get_res("SPECIES_WOBBUFFET").dg_tera == -1
    assert get_res("SPECIES_WOBBUFFET").si_tera == 0 and get_res("SPECIES_WOBBUFFET").di_tera == 0
    assert get_res("SPECIES_GOTHITELLE").g_tera == -1 and get_res("SPECIES_GOTHITELLE").si_tera == 0
    assert get_res("SPECIES_HITMONCHAN").g_tera == 0 and get_res("SPECIES_HITMONCHAN").dg_tera == -1
    assert get_res("SPECIES_HITMONCHAN").di_tera == 0
    assert get_res("SPECIES_BLISSEY").g_tera == -1 and get_res("SPECIES_BLISSEY").dg_tera == 0
    assert get_res("SPECIES_BLISSEY").si_tera == 0
    assert get_res("SPECIES_AMOONGUSS").dg_tera == 0 and get_res("SPECIES_AMOONGUSS").di_tera == -1

    # Verify Scout eligibility & Arceus/cosmetic/Tera propagation invariants.
    elig_count = sum(1 for r in results1 if r.flags & FLAG_SCOUT_ELIGIBLE)
    assert elig_count == 675, f"Expected 675 Scout-eligible species, got {elig_count}"
    arceus_base = get_res("SPECIES_ARCEUS_NORMAL")
    assert arceus_base.cost_quarter >= 38 and arceus_base.tier == "EX"
    for r in results1:
        if records1[r.species_id].nat_dex_symbol == "NATIONAL_DEX_ARCEUS":
            assert r.cost_quarter == arceus_base.cost_quarter
    assert get_res("SPECIES_UNOWN_B").cost_quarter == get_res("SPECIES_UNOWN").cost_quarter == 1
    assert get_res("SPECIES_MAGEARNA_ORIGINAL").cost_quarter == get_res("SPECIES_MAGEARNA").cost_quarter
    for sym_tera, sym_base in (
        ("SPECIES_OGERPON_TEAL_TERA", "SPECIES_OGERPON_TEAL"),
        ("SPECIES_OGERPON_WELLSPRING_TERA", "SPECIES_OGERPON_WELLSPRING"),
        ("SPECIES_OGERPON_HEARTHFLAME_TERA", "SPECIES_OGERPON_HEARTHFLAME"),
        ("SPECIES_OGERPON_CORNERSTONE_TERA", "SPECIES_OGERPON_CORNERSTONE"),
        ("SPECIES_TERAPAGOS_TERASTAL", "SPECIES_TERAPAGOS_NORMAL"),
        ("SPECIES_TERAPAGOS_STELLAR", "SPECIES_TERAPAGOS_NORMAL"),
    ):
        assert get_res(sym_tera).cost_quarter >= get_res(sym_base).cost_quarter

    print(
        f"Self-test PASSED: {len(results1)} active species, {elig_count} Scout-eligible, "
        f"{len(curated_base)} base overrides, {len(curated_rules)} rule overrides."
    )
    return 0


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Generate Champions-aware multi-rule 16-tier species rank ROM tables.")
    parser.add_argument("--repo-root", type=pathlib.Path, default=pathlib.Path("."), help="Repository root path")
    parser.add_argument("--output", type=pathlib.Path, help="Output generated C header path")
    parser.add_argument("--out-tsv", type=pathlib.Path, help="Optional host TSV output path")
    parser.add_argument("--summary", action="store_true", help="Print 16-tier distribution summary")
    parser.add_argument("--self-test", action="store_true", help="Run unit and repository invariant checks")
    args = parser.parse_args(argv)

    repo_root = args.repo_root.resolve()
    if args.self_test:
        return run_self_test(repo_root)

    results, _, header_text = generate_ranks(repo_root)
    if args.output:
        write_atomic_if_changed(args.output, header_text)
    if args.out_tsv:
        write_host_tsv(args.out_tsv, results)
    if args.summary or (not args.output and not args.out_tsv):
        print_summary(results)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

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
      static const u8 sCustomSpeciesCostQuarter[NUM_SPECIES]      (default anchor = max(S_BASE, D_BASE))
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
    "AG": 68.0, "Uber": 54.0, "OU": 40.0, "(OU)": 34.0,
    "UUBL": 26.0, "UU": 18.0, "RUBL": 11.0, "RU": 2.0,
    "NUBL": -4.0, "NU": -12.0, "PUBL": -21.0, "PU": -30.0,
    "ZUBL": -40.0, "ZU": -50.0,
}

SD_DOUBLES_BONUS: dict[str, float] = {
    "DUber": 56.0, "DOU": 44.0, "DUU": 18.0, "(DUU)": -12.0,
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
    "SPECIES_JIRACHI": (-35.0, -20.0),
    "SPECIES_TOGEKISS": (-18.0, -12.0),
    "SPECIES_AMOONGUSS": (-18.0, -22.0),
    "SPECIES_BRELOOM": (-22.0, -20.0),
    "SPECIES_SMEARGLE": (-20.0, -22.0),
    "SPECIES_DARKRAI": (-22.0, -20.0),
    "SPECIES_DARKRAI_MEGA": (-12.0, -12.0),
    "SPECIES_BLISSEY": (-25.0, -10.0),
    "SPECIES_CHANSEY": (-25.0, -10.0),
    "SPECIES_ALOMOMOLA": (-10.0, -6.0),
    "SPECIES_TOXAPEX": (-22.0, -10.0),
    "SPECIES_AEGISLASH_SHIELD": (-20.0, -20.0),
    "SPECIES_SINISTCHA_UNREMARKABLE": (-12.0, -12.0),
    "SPECIES_CORSOLA_GALAR": (-22.0, -12.0),
    "SPECIES_GLISCOR": (-18.0, -10.0),
    "SPECIES_GALLADE": (16.0, 12.0),
    "SPECIES_ABSOL_MEGA_Z": (18.0, 12.0),
    "SPECIES_KLEAVOR": (10.0, 8.0),
    "SPECIES_PAWMOT": (6.0, 6.0),
    "SPECIES_RABSCA": (8.0, 10.0),
    "SPECIES_PALAFIN_ZERO": (10.0, 12.0),
    "SPECIES_LOKIX": (16.0, 10.0),
    "SPECIES_GOLISOPOD": (14.0, 10.0),
    "SPECIES_GOLISOPOD_MEGA": (16.0, 12.0),
    "SPECIES_SLITHER_WING": (14.0, 12.0),
    "SPECIES_DURANT": (12.0, 10.0),
    "SPECIES_SIRFETCHD": (12.0, 8.0),
    "SPECIES_AVALUGG_HISUI": (10.0, 8.0),
    "SPECIES_DUDUNSPARCE_TWO_SEGMENT": (8.0, 6.0),
    "SPECIES_TOUCANNON": (8.0, 6.0),
    "SPECIES_KLINKLANG": (10.0, 6.0),
    "SPECIES_WYRDEER": (8.0, 6.0),
    "SPECIES_TSAREENA": (12.0, 14.0),
    "SPECIES_DECIDUEYE": (8.0, 6.0),
    "SPECIES_DHELMISE": (8.0, 6.0),
    "SPECIES_CENTISKORCH": (8.0, 6.0),
    "SPECIES_HEATMOR": (8.0, 4.0),
    "SPECIES_ORICORIO_BAILE": (10.0, 12.0),
    "SPECIES_ORICORIO_POM_POM": (10.0, 12.0),
    "SPECIES_ORICORIO_PAU": (10.0, 12.0),
    "SPECIES_ORICORIO_SENSU": (10.0, 12.0),
    "SPECIES_EXEGGUTOR_ALOLA": (4.0, 4.0),
    "SPECIES_TROPIUS": (6.0, 4.0),
    "SPECIES_APPLETUN": (8.0, 6.0),
    "SPECIES_FLAPPLE": (8.0, 6.0),
    "SPECIES_WUGTRIO": (6.0, 4.0),
    "SPECIES_INTELEON": (8.0, 8.0),
    "SPECIES_KOMMO_O": (12.0, 14.0),
    "SPECIES_STUNFISK_GALAR": (8.0, 6.0),
    "SPECIES_ARIADOS": (6.0, 8.0),
    "SPECIES_MILTANK": (4.0, 10.0),
    "SPECIES_GOGOAT": (4.0, 8.0),
    "SPECIES_TYPHLOSION_HISUI": (8.0, 8.0),
    "SPECIES_ZOROARK": (8.0, 6.0),
}

# Explicit non-standard / unobtainable / cosmetic-only species excluded from Scout pools.
EXPLICIT_EXCLUDED_SPECIES: frozenset[str] = frozenset({
    "SPECIES_ETERNATUS_ETERNAMAX",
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

# Distinct battle-relevant or notable non-swarm forms kept Scout-eligible even when
# their base stats, types, and abilities match another form of the same National Dex species.
# Pass 2 still maps them in cosmetic_base_by_variant so rank/passive inheritance stays aligned.
SCOUT_DISTINCT_FORM_ALLOWLIST: frozenset[str] = frozenset({
    # Mechanically distinct in battle (Commander/Order Up stat, signature move, or weight bracket).
    "SPECIES_TATSUGIRI_DROOPY",
    "SPECIES_TATSUGIRI_STRETCHY",
    "SPECIES_PIKACHU_COSPLAY",
    "SPECIES_PIKACHU_ROCK_STAR",
    "SPECIES_PIKACHU_BELLE",
    "SPECIES_PIKACHU_POP_STAR",
    "SPECIES_PIKACHU_PHD",
    "SPECIES_PIKACHU_LIBRE",
    "SPECIES_DUDUNSPARCE_THREE_SEGMENT",
    # Notable single/pair collectible forms (excludes high-count cosmetic swarms like Alcremie/Unown/Vivillon).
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
})

# Pikachu forms excluded from Light Ball's 2.0x offensive boost in Poketopia balance.
_NO_LIGHT_BALL_PIKACHU: frozenset[str] = frozenset({
    "SPECIES_PIKACHU_STARTER",
    "SPECIES_PIKACHU_ORIGINAL",
    "SPECIES_PIKACHU_HOENN",
    "SPECIES_PIKACHU_SINNOH",
    "SPECIES_PIKACHU_UNOVA",
    "SPECIES_PIKACHU_KALOS",
    "SPECIES_PIKACHU_ALOLA",
    "SPECIES_PIKACHU_PARTNER",
    "SPECIES_PIKACHU_WORLD",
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
    weight_hg: int = 500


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
    ab_cands = [None] + list(dict.fromkeys(a for a in abilities if a and a != "ABILITY_NONE"))
    best_score = -9999.0
    for ab in ab_cands:
        imm_t = ABILITY_TYPE_IMMUNITIES.get(ab) if ab else None
        if ab == "ABILITY_LEVITATE" and "TYPE_FLYING" in types:
            imm_t = None
        score = 0.0
        weak_total = 0
        w4_total = 0
        for atk in ALL_TYPES:
            mult = 0.0 if imm_t == atk else fn(atk, types)
            if ab == "ABILITY_THICK_FAT" and atk in ("TYPE_FIRE", "TYPE_ICE"):
                mult *= 0.5
            elif ab == "ABILITY_WATER_BUBBLE" and atk == "TYPE_FIRE":
                mult *= 0.5
            elif ab == "ABILITY_HEATPROOF" and atk == "TYPE_FIRE":
                mult *= 0.5
            elif ab == "ABILITY_PURIFYING_SALT" and atk == "TYPE_GHOST":
                mult *= 0.5
            elif ab == "ABILITY_FLUFFY" and atk == "TYPE_FIRE":
                mult *= 2.0
            elif ab == "ABILITY_DRY_SKIN" and atk == "TYPE_FIRE":
                mult *= 1.25
            if ab in ("ABILITY_SOLID_ROCK", "ABILITY_FILTER", "ABILITY_PRISM_ARMOR") and mult >= 2.0:
                mult *= 0.75
            if mult >= 4.0:
                score -= 20.0
                weak_total += 1
                w4_total += 1
            elif mult >= 3.0:
                score -= 16.5
                weak_total += 1
                w4_total += 1
            elif mult >= 1.5:
                score -= 4.5 if mult >= 2.0 else 3.8
                weak_total += 1
            elif mult == 0.0:
                score += 7.0
            elif mult <= 0.25:
                score += 4.5
            elif mult <= 0.5:
                score += 2.5
        # A dual typing with only ONE total weakness (e.g. Water/Ground, Bug/Steel: 17/18 types neutral
        # or resisted/immune) is far easier to play around than a multi-weakness 4x typing.
        if weak_total == 1 and w4_total == 1:
            score += 8.0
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
    # Ultra-fast dual-120+ mixed attackers (e.g. Deoxys-Attack/Normal, Pheromosa) genuinely run mixed sets.
    mixed_weight = 0.55 if (spe >= 130 and peak_off >= 135 and off_off >= 120) else 0.30
    eff_bst = hp + df + spd + spe + peak_off + mixed_weight * off_off
    peak_off_bonus = max(0.0, (peak_off - 90.0) * 0.85)
    # Ultra-fast extreme glass cannons (>=150 offense & >=145 Spe) outspeed and OHKO despite paper defenses.
    if peak_off >= 150 and spe >= 145:
        peak_off_bonus += min(130.0, (peak_off - 140.0) * 2.4)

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
        elif spe <= 50 and (hp * (df + spd)) >= 16500:
            speed_bonus = 8.0
        elif spe <= 50 and (hp * (df + spd)) < 15000:
            speed_bonus = -6.0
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
        "ABILITY_DRAGONIZE": 12.0,
        "ABILITY_EELEVATE": 30.0,
        "ABILITY_PIERCING_DRILL": 20.0 if not is_doubles else 18.0,
        "ABILITY_FIRE_MANE": 34.0,
        "ABILITY_SPICY_SPRAY": 24.0,
        "ABILITY_AURA_GUARD": 26.0,
    }
    doubles_special = {
        "ABILITY_INTIMIDATE": 30.0, "ABILITY_FRIEND_GUARD": 48.0, "ABILITY_PRANKSTER": 38.0,
        "ABILITY_SHADOW_TAG": 48.0, "ABILITY_DROUGHT": 38.0, "ABILITY_DRIZZLE": 38.0,
        "ABILITY_SAND_STREAM": 28.0, "ABILITY_SNOW_WARNING": 24.0, "ABILITY_GRASSY_SURGE": 36.0,
        "ABILITY_ELECTRIC_SURGE": 34.0, "ABILITY_PSYCHIC_SURGE": 36.0, "ABILITY_MISTY_SURGE": 30.0,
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
        "ABILITY_PROTEAN": 20.0, "ABILITY_LIBERO": 20.0,
        "ABILITY_FLOWER_GIFT": 26.0, "ABILITY_NEUTRALIZING_GAS": 48.0,
        "ABILITY_COSTAR": 40.0, "ABILITY_STEAM_ENGINE": 34.0,
        "ABILITY_BATTERY": 24.0, "ABILITY_POWER_SPOT": 24.0, "ABILITY_SYMBIOSIS": 22.0,
        "ABILITY_PIXILATE": 20.0, "ABILITY_AERILATE": 16.0, "ABILITY_REFRIGERATE": 12.0,
        "ABILITY_GALVANIZE": 10.0, "ABILITY_PUNK_ROCK": 12.0, "ABILITY_LIQUID_VOICE": 12.0,
        "ABILITY_MINDS_EYE": 20.0, "ABILITY_MAGIC_BOUNCE": 22.0, "ABILITY_MAGIC_GUARD": 20.0,
        "ABILITY_UNAWARE": 24.0, "ABILITY_ADAPTABILITY": 12.0, "ABILITY_SHEER_FORCE": 8.0,
        "ABILITY_TOUGH_CLAWS": 8.0, "ABILITY_SHARPNESS": 8.0, "ABILITY_TECHNICIAN": 6.0,
        "ABILITY_TINTED_LENS": 16.0, "ABILITY_CONTRARY": 22.0, "ABILITY_PURIFYING_SALT": 24.0,
        "ABILITY_BEAST_BOOST": 22.0, "ABILITY_SPEED_BOOST": 24.0,
        "ABILITY_DRAGONS_MAW": 16.0, "ABILITY_TRANSISTOR": 14.0, "ABILITY_WATER_BUBBLE": 22.0,
        "ABILITY_THICK_FAT": 18.0,
        "ABILITY_STRONG_JAW": 6.0, "ABILITY_TOXIC_DEBRIS": 28.0, "ABILITY_DOWNLOAD": 16.0,
        "ABILITY_ELECTROMORPHOSIS": 10.0, "ABILITY_MEGA_LAUNCHER": 6.0,
        "ABILITY_BATTLE_BOND": 14.0,
        "ABILITY_IRON_FIST": 4.0, "ABILITY_HUSTLE": 12.0, "ABILITY_SKILL_LINK": 10.0,
        "ABILITY_UNBURDEN": 12.0, "ABILITY_SWIFT_SWIM": 16.0, "ABILITY_CHLOROPHYLL": 16.0,
        "ABILITY_SAND_RUSH": 16.0, "ABILITY_SLUSH_RUSH": 16.0,
    }
    singles_special = {
        "ABILITY_SHADOW_TAG": 46.0, "ABILITY_ARENA_TRAP": 42.0, "ABILITY_MAGIC_GUARD": 34.0,
        "ABILITY_REGENERATOR": 34.0, "ABILITY_MULTISCALE": 34.0, "ABILITY_SHADOW_SHIELD": 36.0,
        "ABILITY_UNAWARE": 34.0, "ABILITY_POISON_HEAL": 34.0, "ABILITY_SPEED_BOOST": 36.0,
        "ABILITY_DROUGHT": 34.0, "ABILITY_DRIZZLE": 34.0, "ABILITY_SAND_STREAM": 28.0,
        "ABILITY_SNOW_WARNING": 20.0, "ABILITY_GRASSY_SURGE": 32.0, "ABILITY_ELECTRIC_SURGE": 32.0,
        "ABILITY_PSYCHIC_SURGE": 30.0, "ABILITY_MISTY_SURGE": 24.0, "ABILITY_INTIMIDATE": 28.0, "ABILITY_PRANKSTER": 26.0,
        "ABILITY_GOOD_AS_GOLD": 34.0, "ABILITY_SUPREME_OVERLORD": 36.0, "ABILITY_UNSEEN_FIST": 20.0,
        "ABILITY_SWORD_OF_RUIN": 40.0, "ABILITY_BEADS_OF_RUIN": 38.0, "ABILITY_TABLETS_OF_RUIN": 34.0,
        "ABILITY_VESSEL_OF_RUIN": 34.0, "ABILITY_PARENTAL_BOND": 42.0, "ABILITY_AS_ONE_SHADOW_RIDER": 44.0,
        "ABILITY_AS_ONE_ICE_RIDER": 42.0, "ABILITY_HADRON_ENGINE": 44.0, "ABILITY_ORICHALCUM_PULSE": 44.0,
        "ABILITY_DESOLATE_LAND": 44.0, "ABILITY_PRIMORDIAL_SEA": 44.0, "ABILITY_DELTA_STREAM": 42.0,
        "ABILITY_INTREPID_SWORD": 40.0, "ABILITY_SOUL_HEART": 36.0, "ABILITY_TERA_SHELL": 36.0,
        "ABILITY_FAIRY_AURA": 36.0, "ABILITY_DARK_AURA": 34.0, "ABILITY_PROTOSYNTHESIS": 28.0,
        "ABILITY_QUARK_DRIVE": 28.0, "ABILITY_PROTEAN": 26.0, "ABILITY_LIBERO": 26.0,
        "ABILITY_ADAPTABILITY": 14.0, "ABILITY_TOUGH_CLAWS": 10.0, "ABILITY_SHEER_FORCE": 10.0,
        "ABILITY_TECHNICIAN": 8.0, "ABILITY_SHARPNESS": 10.0, "ABILITY_MAGIC_BOUNCE": 28.0,
        "ABILITY_CONTRARY": 28.0, "ABILITY_DISGUISE": 30.0, "ABILITY_PURIFYING_SALT": 24.0,
        "ABILITY_STAMINA": 24.0, "ABILITY_TINTED_LENS": 18.0, "ABILITY_BEAST_BOOST": 28.0,
        "ABILITY_MOODY": 10.0,
        "ABILITY_PIXILATE": 16.0, "ABILITY_AERILATE": 16.0, "ABILITY_REFRIGERATE": 12.0,
        "ABILITY_GALVANIZE": 10.0, "ABILITY_PUNK_ROCK": 12.0, "ABILITY_LIQUID_VOICE": 10.0,
        "ABILITY_MINDS_EYE": 20.0,
        "ABILITY_DRAGONS_MAW": 16.0, "ABILITY_TRANSISTOR": 14.0, "ABILITY_WATER_BUBBLE": 22.0,
        "ABILITY_THICK_FAT": 14.0,
        "ABILITY_STRONG_JAW": 8.0, "ABILITY_TOXIC_DEBRIS": 30.0, "ABILITY_DOWNLOAD": 16.0,
        "ABILITY_ELECTROMORPHOSIS": 10.0, "ABILITY_MEGA_LAUNCHER": 6.0,
        "ABILITY_BATTLE_BOND": 20.0,
        "ABILITY_IRON_FIST": 4.0, "ABILITY_HUSTLE": 14.0, "ABILITY_SKILL_LINK": 14.0,
        "ABILITY_UNBURDEN": 14.0, "ABILITY_SWIFT_SWIM": 14.0, "ABILITY_CHLOROPHYLL": 14.0,
        "ABILITY_SAND_RUSH": 14.0, "ABILITY_SLUSH_RUSH": 14.0,
    }
    tbl = doubles_special if is_doubles else singles_special
    protean_rating = ability_ratings.get("ABILITY_PROTEAN", 8)

    # Evaluate each candidate ability in isolation so aiRating and trait never cross slots.
    best_score = -9999.0
    for ab in non_none:
        if ab == "ABILITY_TRUANT":
            # In Singles (1v1), Truant cannot be suppressed by a partner; in Doubles (2v2),
            # Neutralizing Gas / Doodle / Skill Swap / Gastro Acid can turn it off from Turn 1,
            # leaving a partner-dependency tax rather than permanent crippling.
            score = -255.0 if not is_doubles else -78.0
        elif ab == "ABILITY_SLOW_START":
            score = -235.0 if not is_doubles else -65.0
        elif ab == "ABILITY_DEFEATIST":
            score = -95.0 if not is_doubles else -14.0
        elif ab in ("ABILITY_EMERGENCY_EXIT", "ABILITY_WIMP_OUT"):
            score = -30.0 if not is_doubles else -36.0
        else:
            raw_r = ability_ratings.get(ab, 0)
            # Upstream abilities.h leaves Libero and Friend Guard at aiRating=0; normalize them
            # onto their functional equivalents so per-ability evaluation never under-rates them.
            if ab == "ABILITY_LIBERO" and raw_r == 0:
                raw_r = protean_rating
            elif ab == "ABILITY_FRIEND_GUARD" and is_doubles and raw_r == 0:
                raw_r = 7
            elif ab == "ABILITY_PUNK_ROCK" and raw_r <= 2:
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
        # Keep Eviolite credit conservative to reflect the held-item lock and Knock Off risk;
        # proven competitive pre-evolutions (Porygon2, Dusclops, Clefairy, Murkrow) live in rank_overrides_base.tsv.
        evio = _calc_stat_core(
            rec.base_hp, rec.base_atk, int(rec.base_def * 1.24), rec.base_spa,
            int(rec.base_spd * 1.24), rec.base_spe, is_doubles=False,
        ) - 24.0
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
        "greninja_battle_bond": "greninja",
        "meowstic_f": "meowstic",
        "zygarde_10_aura_break": "zygarde10",
        "zygarde_10_power_construct": "zygarde10",
        "zygarde_50_power_construct": "zygarde",
        "minior_core_red": "minior",
        "toxtricity_low_key": "toxtricity",
        "maushold_three": "maushold",
        "squawkabilly_green": "squawkabilly",
        "squawkabilly_yellow": "squawkabilly",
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
            # Also allow base-species fallback when a form entry omits tier fields (e.g. Gourgeist sizes).
            if new:
                cands.append(raw[: -len(old)].replace("_", ""))
    fallback_ent: dict[str, str] | None = None
    for cand in cands:
        if cand in sd:
            ent = sd[cand]
            if ent.get("tier") or ent.get("natDexTier") or ent.get("doublesTier"):
                return ent
            if fallback_ent is None:
                fallback_ent = ent
    return fallback_ent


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


@dataclass(frozen=True)
class MoveInfoRecord:
    """Extracted ROM move metadata for first-principles Lv50 combat physics evaluation."""

    symbol: str
    power: int
    move_type: str
    category: str
    accuracy: int
    priority: int
    strike_count: int
    multi_hit: bool
    effect: str
    target: str
    makes_contact: bool
    biting: bool
    slicing: bool
    punching: bool
    sound: bool
    pulse: bool
    always_crit: bool
    recoil_pct: int
    explosion: bool
    recharge: bool
    thrash: bool
    self_off_drop: bool
    self_def_drop: bool
    sheer_force: bool


@dataclass(frozen=True)
class CombatPhysics:
    """First-principles Lv50 firepower, relative durability, and speed-regime metrics."""

    off_index: float
    stab_off_index: float
    dmax_off_index: float
    rel_dur: float
    raw_dur: float
    tera_def_dur: float
    off_excess_pts: float
    dur_excess_pts: float
    speed_synergy_pts: float
    phys_dur: float = 0.0
    spec_dur: float = 0.0
    cov_ratio: float = 0.0
    w4_count: int = 0


# Champions Mode move base-power overrides applied to physics evaluation.
_CHAMPIONS_MOVE_BP: dict[str, int] = {
    "MOVE_BOLT_BEAK": 80,
    "MOVE_FISHIOUS_REND": 80,
    "MOVE_ASTRAL_BARRAGE": 110,
    "MOVE_BLOOD_MOON": 130,
    "MOVE_FIRST_IMPRESSION": 100,
    "MOVE_NIGHT_DAZE": 90,
}

_EXCLUDED_SPAM_EFFECTS: frozenset[str] = frozenset({
    "EFFECT_OHKO", "EFFECT_BIDE", "EFFECT_COUNTER", "EFFECT_MIRROR_COAT",
    "EFFECT_ENDEAVOR", "EFFECT_FINAL_GAMBIT", "EFFECT_SEISMIC_TOSS",
    "EFFECT_SUPER_FANG", "EFFECT_DRAGON_RAGE", "EFFECT_SONIC_BOOM",
    "EFFECT_FUTURE_SIGHT", "EFFECT_SOLAR_BEAM", "EFFECT_SKY_ATTACK",
    "EFFECT_SKULL_BASH", "EFFECT_SEMI_INVULNERABLE", "EFFECT_FOCUS_PUNCH",
    "EFFECT_BELCH", "EFFECT_LAST_RESORT", "EFFECT_STEEL_ROLLER",
    "EFFECT_TWO_TURNS_ATTACK", "EFFECT_FOUL_PLAY", "EFFECT_DREAM_EATER",
    "EFFECT_SNORE", "EFFECT_SPIT_UP", "EFFECT_SYNCHRONOISE",
    "EFFECT_SHELL_TRAP", "EFFECT_SUCKER_PUNCH",
})

_ATE_TYPE_MAP: dict[str, str] = {
    "ABILITY_PIXILATE": "TYPE_FAIRY",
    "ABILITY_AERILATE": "TYPE_FLYING",
    "ABILITY_REFRIGERATE": "TYPE_ICE",
    "ABILITY_GALVANIZE": "TYPE_ELECTRIC",
    "ABILITY_DRAGONIZE": "TYPE_DRAGON",
}

_WEATHER_RUSH_ABS: frozenset[str] = frozenset({
    "ABILITY_SWIFT_SWIM", "ABILITY_CHLOROPHYLL", "ABILITY_SAND_RUSH",
    "ABILITY_SLUSH_RUSH", "ABILITY_SURGE_SURFER",
})


def _parse_moves_info(
    cpp: str, repo_root: pathlib.Path, str_defs: list[str]
) -> tuple[dict[str, set[str]], dict[str, MoveInfoRecord]]:
    """Preprocess moves_info.h once to extract both Z_EFFECT_* sets and MoveInfoRecord combat data."""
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

    def _p_int(block: str, field: str, default: int = 0) -> int:
        m = re.search(rf"\.{field}\s*=\s*([^,\n}}]+)", block)
        if not m:
            return default
        try:
            return eval_c_expr(m.group(1), {})
        except Exception:
            return default

    def _p_bool(block: str, field: str) -> bool:
        m = re.search(rf"\.{field}\s*=\s*([^,\n}}]+)", block)
        if not m:
            return False
        raw = m.group(1).strip()
        if raw in ("1", "TRUE"):
            return True
        if raw in ("0", "FALSE"):
            return False
        try:
            return bool(eval_c_expr(raw, {}))
        except Exception:
            return False

    by_effect: dict[str, set[str]] = {}
    move_infos: dict[str, MoveInfoRecord] = {}
    for sym, block in extract_designated_entries(moves_pp, "MOVE_"):
        zm = re.search(r"\.zMove\s*=\s*\{([^}]*)\}", block)
        if zm:
            ze = re.search(r"\.effect\s*=\s*(Z_EFFECT_[A-Z0-9_]+)", zm.group(1))
            if ze:
                by_effect.setdefault(ze.group(1), set()).add(sym)

        cat_m = re.search(r"\.category\s*=\s*(DAMAGE_CATEGORY_[A-Z_]+)", block)
        typ_m = re.search(r"\.type\s*=\s*(TYPE_[A-Z0-9_]+)", block)
        eff_m = re.search(r"\.effect\s*=\s*(EFFECT_[A-Z0-9_]+)", block)
        tgt_m = re.search(r"\.target\s*=\s*(TARGET_[A-Z0-9_]+)", block)
        rec_m = re.search(r"\.recoilPercentage\s*=\s*(\d+)", block)
        power = _CHAMPIONS_MOVE_BP.get(sym, _p_int(block, "power", 0))
        acc = _p_int(block, "accuracy", 100)
        recharge = "MOVE_EFFECT_RECHARGE" in block
        thrash = "MOVE_EFFECT_THRASH" in block
        self_off_drop = (
            "MOVE_EFFECT_STAT_MINUS" in block
            and (".spAtk" in block or ".atk" in block)
            and (".self = 1" in block or ".self = TRUE" in block)
        )
        self_def_drop = (
            "MOVE_EFFECT_STAT_MINUS" in block
            and (".defense" in block or ".spDef" in block)
            and (".self = 1" in block or ".self = TRUE" in block)
        )
        has_ae = ".additionalEffects" in block
        sheer_force = (
            has_ae
            and not recharge
            and not thrash
            and not self_off_drop
            and not self_def_drop
            and (".self = 1" not in block)
            and (".self = TRUE" not in block)
        )
        move_infos[sym] = MoveInfoRecord(
            symbol=sym,
            power=power,
            move_type=typ_m.group(1) if typ_m else "TYPE_NORMAL",
            category=cat_m.group(1) if cat_m else "DAMAGE_CATEGORY_STATUS",
            accuracy=acc if acc > 0 else 100,
            priority=_p_int(block, "priority", 0),
            strike_count=_p_int(block, "strikeCount", 0),
            multi_hit=_p_bool(block, "multiHit"),
            effect=eff_m.group(1) if eff_m else "EFFECT_HIT",
            target=tgt_m.group(1) if tgt_m else "TARGET_SELECTED",
            makes_contact=_p_bool(block, "makesContact"),
            biting=_p_bool(block, "bitingMove"),
            slicing=_p_bool(block, "slicingMove"),
            punching=_p_bool(block, "punchingMove"),
            sound=_p_bool(block, "soundMove"),
            pulse=_p_bool(block, "pulseMove"),
            always_crit=_p_bool(block, "alwaysCriticalHit"),
            recoil_pct=int(rec_m.group(1)) if rec_m else 0,
            explosion=_p_bool(block, "explosion"),
            recharge=recharge,
            thrash=thrash,
            self_off_drop=self_off_drop,
            self_def_drop=self_def_drop,
            sheer_force=sheer_force,
        )
    return by_effect, move_infos


def _lv50_max_off(base: int) -> float:
    """Return Level 50 252+ nature offensive stat for base stat `base`."""
    return float(int(((2 * base + 94) // 2 + 5) * 1.1))


def _max_move_bp(mi: MoveInfoRecord) -> float:
    """Map a damaging ROM move to its standard Gen 8 Max Move base power."""
    if mi.move_type in ("TYPE_FIGHTING", "TYPE_POISON"):
        if mi.power >= 150:
            return 100.0
        if mi.power >= 110:
            return 95.0
        if mi.power >= 75:
            return 90.0
        if mi.power >= 65:
            return 85.0
        return 75.0
    if mi.power >= 150:
        return 150.0
    if mi.power >= 110:
        return 140.0
    if mi.power >= 75:
        return 130.0
    if mi.power >= 65:
        return 120.0
    if mi.power >= 55:
        return 110.0
    return 90.0


def _compute_combat_physics(
    rec: SpeciesRecord,
    ab: str,
    estats: tuple[int, int, int, int, int, int],
    pool: set[str],
    move_infos: dict[str, MoveInfoRecord],
    is_doubles: bool,
    is_inverse: bool,
) -> CombatPhysics:
    """Compute first-principles Lv50 Offensive Index, Relative Durability Index, and Speed-Regime synergy.

    Evaluates real ROM move powers, types (STAB / Adaptability / -ate), categories, accuracies,
    multi-hit/crit/spread/recoil/flag multipliers, Lv50 HP*Def/SpD relative durability under the
    active Normal or Inverse type chart, and Speed-tier synergy (natural speed, self-acceleration,
    mid-speed Tailwind/Scarf nukes vs pure Trick Room specialists). Zero species-name special-casing.
    """
    ehp, eatk, edf, espa, espd, espe = estats

    # 1) Real Lv50 Relative Durability Index (HP*Def & HP*SpD scaled by incoming type-chart mult).
    hp50 = float(ehp + 107)
    d50 = float(edf + 36)
    sd50 = float(espd + 36)
    if rec.can_evolve and ab not in ("ABILITY_GUTS", "ABILITY_TOXIC_BOOST", "ABILITY_QUICK_FEET"):
        # Pre-evolutions cannot hold both Eviolite and Flame/Toxic Orb simultaneously, and Eviolite
        # forfeits recovery/Focus Sash while remaining vulnerable to Knock Off; apply a conservative multiplier.
        d50 *= 1.28
        sd50 *= 1.28
    if ab == "ABILITY_FUR_COAT":
        d50 *= 1.85
    elif ab == "ABILITY_FLUFFY":
        d50 *= 1.42
    elif ab == "ABILITY_AURA_GUARD":
        d50 *= 1.48
    if ab == "ABILITY_ICE_SCALES":
        sd50 *= 1.85
    if "TYPE_ROCK" in rec.types and ab == "ABILITY_SAND_STREAM":
        sd50 *= 1.45
    if "TYPE_ICE" in rec.types and ab == "ABILITY_SNOW_WARNING":
        d50 *= 1.38
    if ab == "ABILITY_TABLETS_OF_RUIN":
        d50 *= 1.30
    if ab == "ABILITY_VESSEL_OF_RUIN":
        sd50 *= 1.30

    phys_dur = hp50 * d50
    spec_dur = hp50 * sd50
    # Harmonic-tilted bulk catches lopsided glass jaws while preserving true walls (Toxapex, Araquanid, Blissey).
    raw_dur = 0.55 * min(phys_dur, spec_dur) + 0.45 * 0.5 * (phys_dur + spec_dur)
    # Baseline expected bulk from flat base stats before typing & defensive traits.
    base_avg_dur = (ehp + 107.0) * (0.5 * (edf + espd) + 36.0)

    fn = inverse_type_mult if is_inverse else normal_type_mult
    imm_t = ABILITY_TYPE_IMMUNITIES.get(ab)
    if ab == "ABILITY_LEVITATE" and "TYPE_FLYING" in rec.types:
        imm_t = None
    tot_m = 0.0
    w4 = 0
    w2 = 0
    for atk_t in ALL_TYPES:
        m = 0.0 if atk_t == imm_t else fn(atk_t, rec.types)
        if ab == "ABILITY_WATER_BUBBLE" and atk_t == "TYPE_FIRE":
            m *= 0.5
        elif ab == "ABILITY_THICK_FAT" and atk_t in ("TYPE_FIRE", "TYPE_ICE"):
            m *= 0.5
        elif ab == "ABILITY_HEATPROOF" and atk_t == "TYPE_FIRE":
            m *= 0.5
        elif ab == "ABILITY_PURIFYING_SALT" and atk_t == "TYPE_GHOST":
            m *= 0.5
        elif ab == "ABILITY_FLUFFY" and atk_t == "TYPE_FIRE":
            m *= 2.0
        elif ab == "ABILITY_DRY_SKIN" and atk_t == "TYPE_FIRE":
            m *= 1.25
        if ab in ("ABILITY_SOLID_ROCK", "ABILITY_FILTER", "ABILITY_PRISM_ARMOR") and m >= 2.0:
            m *= 0.75
        if m >= 4.0:
            w4 += 1
        elif m >= 2.0:
            w2 += 1
        tot_m += m
    avg_m = max(0.55, tot_m / len(ALL_TYPES))
    def_ab_mult = 1.0
    if ab in ("ABILITY_MULTISCALE", "ABILITY_SHADOW_SHIELD", "ABILITY_TERA_SHELL"):
        def_ab_mult *= 1.16
    if ab == "ABILITY_REGENERATOR":
        def_ab_mult *= 1.15
    if ab == "ABILITY_STURDY":
        # Sturdy guarantees surviving any 4x OHKO from full HP.
        def_ab_mult *= 1.08
    if ab == "ABILITY_GUTS":
        # Flame Orb burn chip reduces effective staying power on non-bulky Guts users.
        def_ab_mult *= 0.90
    if ab == "ABILITY_STURDY":
        w4_base = 0.94
    elif w4 == 1 and w2 == 0:
        # Single-weakness 4x typings (Water/Ground, Bug/Steel) are easy to cover compared to 5-weakness 4x mons.
        w4_base = 0.93
    else:
        w4_base = 0.87
    rel_dur = (raw_dur / avg_m) * (w4_base ** w4) * def_ab_mult
    # Clean single defensive Tera typing eliminates 4x weaknesses and averages ~0.88 incoming multiplier.
    tera_def_dur = (raw_dur / 0.88) * def_ab_mult

    # 2) Real Lv50 Offensive Firepower Index across all legal damaging moves in `pool`.
    atk50 = _lv50_max_off(eatk)
    spa50 = _lv50_max_off(espa)
    def50_off = _lv50_max_off(edf)
    eff_spe_phys = espe
    if ab in ("ABILITY_HUGE_POWER", "ABILITY_PURE_POWER"):
        atk50 *= 2.0
    elif ab == "ABILITY_SLOW_START":
        # Singles (1v1): Slow Start halves Atk and Spe for 5 turns.
        # Doubles (2v2): Partner Neutralizing Gas / Skill Swap / Worry Seed can suppress it
        # from Turn 1 (discounted slightly for partner-KO risk).
        if is_doubles:
            atk50 *= 0.90
            eff_spe_phys = int(espe * 0.92)
        else:
            atk50 *= 0.55
            eff_spe_phys = int(espe * 0.55)
    if rec.symbol in ("SPECIES_MAROWAK", "SPECIES_MAROWAK_ALOLA", "SPECIES_CUBONE"):
        atk50 *= 1.85
    elif rec.symbol.startswith("SPECIES_PIKACHU") and rec.symbol not in _NO_LIGHT_BALL_PIKACHU:
        atk50 *= 1.80
        spa50 *= 1.80
    elif rec.symbol == "SPECIES_CLAMPERL":
        spa50 *= 1.85

    has_rush = ab in _WEATHER_RUSH_ABS
    has_self_spe = (
        has_rush
        or ab in ("ABILITY_UNBURDEN", "ABILITY_SPEED_BOOST")
        or bool(pool & {"MOVE_SHELL_SMASH", "MOVE_DRAGON_DANCE", "MOVE_QUIVER_DANCE", "MOVE_SHIFT_GEAR", "MOVE_VICTORY_DANCE"})
    )

    best_off = 0.0
    best_stab_off = 0.0
    best_dmax_off = 0.0
    best_prio_off = 0.0
    best_type = ""
    best_uses_def = False
    second_off_by_type: dict[str, float] = {}
    has_first_strike_nuke = False

    for mv_sym in pool:
        mi = move_infos.get(mv_sym)
        if mi is None or mi.category == "DAMAGE_CATEGORY_STATUS":
            continue
        is_phys = (mi.category == "DAMAGE_CATEGORY_PHYSICAL")
        mtype = mi.move_type
        ate_mult = 1.0
        if ab in _ATE_TYPE_MAP and mtype == "TYPE_NORMAL":
            mtype = _ATE_TYPE_MAP[ab]
            ate_mult = 1.2
        elif ab == "ABILITY_LIQUID_VOICE" and mi.sound:
            mtype = "TYPE_WATER"

        is_stab = (mtype in rec.types) or ab in ("ABILITY_PROTEAN", "ABILITY_LIBERO")
        stab = (2.0 if ab == "ABILITY_ADAPTABILITY" else 1.5) if is_stab else 1.0

        # Dynamax Max Move index (100% accurate, converts weak/low-acc/recharge moves; removes Hustle acc tax;
        # Gorilla Tactics is disabled while Dynamaxed).
        if not mi.explosion and mi.power > 0 and mi.effect not in ("EFFECT_OHKO", "EFFECT_FOUL_PLAY", "EFFECT_COUNTER", "EFFECT_MIRROR_COAT", "EFFECT_BIDE"):
            dmax_bp = _max_move_bp(mi)
            dmax_ab_mult = ate_mult
            if ab == "ABILITY_HUSTLE" and is_phys:
                dmax_ab_mult *= 1.50
            elif ab == "ABILITY_WATER_BUBBLE" and mtype == "TYPE_WATER":
                dmax_ab_mult *= 2.0
            elif ab == "ABILITY_DRAGONS_MAW" and mtype == "TYPE_DRAGON":
                dmax_ab_mult *= 1.5
            elif ab == "ABILITY_FIRE_MANE" and mtype == "TYPE_FIRE":
                dmax_ab_mult *= 1.5
            elif ab == "ABILITY_TRANSISTOR" and mtype == "TYPE_ELECTRIC":
                dmax_ab_mult *= 1.35
            elif ab in ("ABILITY_STEELWORKER", "ABILITY_STEELY_SPIRIT") and mtype == "TYPE_STEEL":
                dmax_ab_mult *= 1.5
            elif ab == "ABILITY_ROCKY_PAYLOAD" and mtype == "TYPE_ROCK":
                dmax_ab_mult *= 1.5
            elif ab == "ABILITY_SWORD_OF_RUIN" and is_phys:
                dmax_ab_mult *= 1.33
            elif ab == "ABILITY_BEADS_OF_RUIN" and not is_phys:
                dmax_ab_mult *= 1.33
            elif ab == "ABILITY_HADRON_ENGINE" and not is_phys:
                dmax_ab_mult *= (1.73 if mtype == "TYPE_ELECTRIC" else 1.33)
            elif ab == "ABILITY_ORICHALCUM_PULSE" and is_phys:
                dmax_ab_mult *= (1.95 if mtype == "TYPE_FIRE" else 1.33)
            elif ab in ("ABILITY_DROUGHT", "ABILITY_DESOLATE_LAND") and mtype == "TYPE_FIRE":
                dmax_ab_mult *= 1.5
            elif ab in ("ABILITY_DRIZZLE", "ABILITY_PRIMORDIAL_SEA") and mtype == "TYPE_WATER":
                dmax_ab_mult *= 1.5
            elif ab == "ABILITY_ELECTRIC_SURGE" and mtype == "TYPE_ELECTRIC":
                dmax_ab_mult *= 1.3
            elif ab == "ABILITY_GRASSY_SURGE" and mtype == "TYPE_GRASS":
                dmax_ab_mult *= 1.3
            elif ab == "ABILITY_PSYCHIC_SURGE" and mtype == "TYPE_PSYCHIC":
                dmax_ab_mult *= 1.3
            elif ab == "ABILITY_FAIRY_AURA" and mtype == "TYPE_FAIRY":
                dmax_ab_mult *= 1.33
            elif ab == "ABILITY_DARK_AURA" and mtype == "TYPE_DARK":
                dmax_ab_mult *= 1.33
            elif ab == "ABILITY_TINTED_LENS":
                dmax_ab_mult *= 1.22
            elif ab in ("ABILITY_PROTOSYNTHESIS", "ABILITY_QUARK_DRIVE"):
                # Booster Energy / Sun / Electric Terrain only boosts the Pokemon's highest base stat.
                proto_max = max(eatk, edf, espa, espd, espe)
                if (is_phys and eatk >= proto_max) or ((not is_phys) and espa >= proto_max):
                    dmax_ab_mult *= 1.12
            elif ab == "ABILITY_GUTS" and is_phys:
                dmax_ab_mult *= 1.35
            elif ab == "ABILITY_TOXIC_BOOST" and is_phys:
                dmax_ab_mult *= 1.65
            d_stat = atk50 if is_phys else spa50
            d_idx = d_stat * dmax_bp * stab * dmax_ab_mult
            if d_idx > best_dmax_off:
                best_dmax_off = d_idx

        # Skip one-shot / recharge / 2-turn gimmick moves for standard spammable firepower index.
        if mi.explosion or mi.recharge:
            continue
        if mi.effect in _EXCLUDED_SPAM_EFFECTS:
            if not (mi.effect == "EFFECT_SOLAR_BEAM" and ab in ("ABILITY_DROUGHT", "ABILITY_ORICHALCUM_PULSE", "ABILITY_DESOLATE_LAND", "ABILITY_MEGA_SOL")):
                continue

        bp = float(mi.power)
        if mi.symbol == "MOVE_WEATHER_BALL" and ab in ("ABILITY_DROUGHT", "ABILITY_ORICHALCUM_PULSE", "ABILITY_DESOLATE_LAND", "ABILITY_MEGA_SOL"):
            mtype = "TYPE_FIRE"
            bp = 100.0
            is_stab = (mtype in rec.types) or ab in ("ABILITY_PROTEAN", "ABILITY_LIBERO")
            stab = (2.0 if ab == "ABILITY_ADAPTABILITY" else 1.5) if is_stab else 1.0
        elif mi.effect == "EFFECT_LAST_RESPECTS":
            bp = 165.0 if is_doubles else 150.0
        elif mi.effect == "EFFECT_POPULATION_BOMB":
            bp = 175.0
        elif mi.effect == "EFFECT_HEAT_CRASH":
            # Heavy Slam / Heat Crash scale from actual species weight (doubled by Heavy Metal).
            eff_w = rec.weight_hg * (2 if ab == "ABILITY_HEAVY_METAL" else 1)
            bp = 115.0 if eff_w >= 3000 else (105.0 if eff_w >= 1800 else (90.0 if eff_w >= 1000 else 75.0))
        elif mi.effect == "EFFECT_GYRO_BALL":
            bp = 115.0 if eff_spe_phys <= 35 else (95.0 if eff_spe_phys <= 50 else (75.0 if eff_spe_phys <= 65 else 55.0))
        elif mi.effect == "EFFECT_LOW_KICK" or mi.symbol == "MOVE_LOW_KICK":
            bp = 85.0
        elif mi.effect == "EFFECT_KNOCK_OFF":
            # Knock Off deals 97.5 BP vs item-holders (effective average ~92 BP in competitive play).
            bp = 92.0
        elif mi.effect == "EFFECT_ACROBATICS":
            if ab == "ABILITY_UNBURDEN":
                bp = 110.0
            elif ab in ("ABILITY_PROTOSYNTHESIS", "ABILITY_QUARK_DRIVE"):
                bp = 95.0
            else:
                bp = 70.0
        elif mi.effect == "EFFECT_ELECTRO_BALL":
            bp = 110.0 if eff_spe_phys >= 150 else (90.0 if eff_spe_phys >= 120 else 60.0)
        elif mi.symbol == "MOVE_RISING_VOLTAGE" and ab in ("ABILITY_ELECTRIC_SURGE", "ABILITY_HADRON_ENGINE"):
            # Doubles 70 -> 140 BP on grounded targets in self-set Electric Terrain (~120 BP average).
            bp = 120.0
        elif mi.effect == "EFFECT_FACADE":
            bp = 140.0 if ab in ("ABILITY_GUTS", "ABILITY_TOXIC_BOOST", "ABILITY_QUICK_FEET") else 70.0
        elif mi.effect == "EFFECT_BOLT_BEAK":
            # Moving-first probability depends on actual Speed, Rush ability, and Tailwind/TR context.
            if has_rush or espe >= 105:
                p_first = 0.92
            elif espe >= 70:
                p_first = 0.84 if is_doubles else 0.78
            elif espe >= 50:
                p_first = 0.65
            else:
                p_first = 0.76 if is_doubles else 0.45
            bp = bp * (1.0 + p_first)
            has_first_strike_nuke = True
        elif mi.effect == "EFFECT_POWER_BASED_ON_USER_HP":
            has_hp_nuke_enabler = (
                ab in ("ABILITY_DROUGHT", "ABILITY_DRIZZLE", "ABILITY_DESOLATE_LAND", "ABILITY_PRIMORDIAL_SEA", "ABILITY_DRAGONS_MAW")
                or ("MOVE_SHELL_SMASH" in pool)
                or rel_dur >= 22000.0
            )
            if has_hp_nuke_enabler:
                if has_rush or espe >= 100:
                    bp = 140.0
                elif espe >= 75:
                    bp = 136.0 if is_doubles else 128.0
                elif espe <= 45 and is_doubles:
                    bp = 138.0
                else:
                    bp = 115.0
            else:
                # Fragile mons without weather/Shell Smash/high bulk take chip easily, lowering real HP-move BP.
                bp = 104.0 if is_doubles else 98.0
            has_first_strike_nuke = True
        elif mi.effect == "EFFECT_TRIPLE_KICK":
            bp = 100.0
        elif mi.effect == "EFFECT_FIRST_TURN_ONLY":
            # First Impression cannot be clicked after Turn 1, but +2 priority revenge kills reliably.
            bp *= 0.88
        elif mi.effect == "EFFECT_MAX_HP_50_RECOIL":
            bp *= 0.76
        elif mi.strike_count >= 2:
            bp = bp * mi.strike_count
        elif mi.multi_hit:
            bp = bp * (5.0 if ab == "ABILITY_SKILL_LINK" else (4.1 if bp >= 25 else 3.1))

        if bp <= 0.0:
            continue

        if mi.symbol in ("MOVE_GIGATON_HAMMER", "MOVE_BLOOD_MOON"):
            # Non-consecutive cooldown moves alternate with a secondary attack over 2-turn cycles.
            bp *= 0.78
        if mi.symbol == "MOVE_V_CREATE":
            # Triple self-drop (-1 Def/-1 SpD/-1 Spe) forces switches unless reversed by Contrary.
            bp *= 1.12 if ab == "ABILITY_CONTRARY" else 0.85
        if mi.always_crit:
            bp *= 1.45
        if mi.thrash:
            bp *= 0.72 if is_doubles else 0.84
        if mi.self_off_drop:
            bp *= 1.15 if ab == "ABILITY_CONTRARY" else 0.85
        if mi.self_def_drop and mi.symbol != "MOVE_V_CREATE":
            bp *= 0.96
        if mi.recoil_pct > 0:
            if ab == "ABILITY_RECKLESS":
                bp *= 1.20
            elif ab not in ("ABILITY_ROCK_HEAD", "ABILITY_MAGIC_GUARD"):
                bp *= (0.88 if mi.recoil_pct >= 50 else 0.94)

        acc = float(mi.accuracy)
        if ab == "ABILITY_NO_GUARD":
            acc = 100.0
        elif ab == "ABILITY_COMPOUND_EYES":
            acc = min(100.0, acc * 1.3)
        elif ab == "ABILITY_VICTORY_STAR":
            acc = min(100.0, acc * 1.1)
        acc_f = 0.25 + 0.75 * (acc / 100.0)

        ab_mult = ate_mult
        if ab == "ABILITY_GORILLA_TACTICS" and is_phys:
            ab_mult *= 1.42
        elif ab == "ABILITY_HUSTLE" and is_phys:
            ab_mult *= 1.50 * 0.84
        elif ab == "ABILITY_WATER_BUBBLE" and mtype == "TYPE_WATER":
            ab_mult *= 2.0
        elif ab == "ABILITY_DRAGONS_MAW" and mtype == "TYPE_DRAGON":
            ab_mult *= 1.5
        elif ab == "ABILITY_FIRE_MANE" and mtype == "TYPE_FIRE":
            ab_mult *= 1.5
        elif ab == "ABILITY_MEGA_SOL" and mtype == "TYPE_FIRE":
            ab_mult *= 1.5
        elif ab == "ABILITY_TRANSISTOR" and mtype == "TYPE_ELECTRIC":
            ab_mult *= 1.35
        elif ab in ("ABILITY_STEELWORKER", "ABILITY_STEELY_SPIRIT") and mtype == "TYPE_STEEL":
            ab_mult *= 1.5
        elif ab == "ABILITY_ROCKY_PAYLOAD" and mtype == "TYPE_ROCK":
            ab_mult *= 1.5
        elif ab == "ABILITY_STRONG_JAW" and mi.biting:
            ab_mult *= 1.5
        elif ab == "ABILITY_SHARPNESS" and mi.slicing:
            ab_mult *= 1.5
        elif ab == "ABILITY_TOUGH_CLAWS" and mi.makes_contact:
            ab_mult *= 1.3
        elif ab == "ABILITY_IRON_FIST" and mi.punching:
            ab_mult *= 1.2
        elif ab == "ABILITY_PUNK_ROCK" and mi.sound:
            ab_mult *= 1.3
        elif ab == "ABILITY_MEGA_LAUNCHER" and mi.pulse:
            ab_mult *= 1.5
        elif ab == "ABILITY_TECHNICIAN" and mi.power <= 60:
            ab_mult *= 1.5
        elif ab == "ABILITY_SHEER_FORCE" and mi.sheer_force:
            # 1.3x ability boost + no-recoil Life Orb (net ~1.38x over item-free baseline given item lock).
            ab_mult *= 1.38
        elif ab == "ABILITY_TINTED_LENS":
            ab_mult *= (1.30 if max(eatk, espa) >= 90 else 1.20)
        elif ab == "ABILITY_ELECTROMORPHOSIS" and mtype == "TYPE_ELECTRIC" and rel_dur >= 21000.0:
            # Bulky Electromorphosis users convert incoming hits into Charge-boosted 2x Electric counterattacks.
            ab_mult *= 1.45
        elif ab == "ABILITY_ANALYTIC":
            ab_mult *= 1.15
        elif ab == "ABILITY_GUTS" and is_phys:
            # Accounts for Flame Orb item lock and Turn-1 end-of-turn activation delay.
            ab_mult *= 1.20
        elif ab == "ABILITY_TOXIC_BOOST" and is_phys:
            ab_mult *= 1.65
        elif ab == "ABILITY_SWORD_OF_RUIN" and is_phys:
            ab_mult *= 1.33
        elif ab == "ABILITY_BEADS_OF_RUIN" and not is_phys:
            ab_mult *= 1.33
        elif ab == "ABILITY_HADRON_ENGINE" and not is_phys:
            ab_mult *= (1.73 if mtype == "TYPE_ELECTRIC" else 1.33)
        elif ab == "ABILITY_ORICHALCUM_PULSE" and is_phys:
            ab_mult *= (1.95 if mtype == "TYPE_FIRE" else 1.33)
        elif ab in ("ABILITY_DROUGHT", "ABILITY_DESOLATE_LAND") and mtype == "TYPE_FIRE":
            ab_mult *= 1.5
        elif ab in ("ABILITY_DRIZZLE", "ABILITY_PRIMORDIAL_SEA") and mtype == "TYPE_WATER":
            ab_mult *= 1.5
        elif ab == "ABILITY_ELECTRIC_SURGE" and mtype == "TYPE_ELECTRIC":
            ab_mult *= 1.3
        elif ab == "ABILITY_GRASSY_SURGE" and mtype == "TYPE_GRASS":
            ab_mult *= 1.3
        elif ab == "ABILITY_PSYCHIC_SURGE" and mtype == "TYPE_PSYCHIC":
            ab_mult *= (1.5 if mi.symbol == "MOVE_EXPANDING_FORCE" else 1.3)
        elif ab == "ABILITY_FAIRY_AURA" and mtype == "TYPE_FAIRY":
            ab_mult *= 1.33
        elif ab == "ABILITY_DARK_AURA" and mtype == "TYPE_DARK":
            ab_mult *= 1.33
        elif ab == "ABILITY_PARENTAL_BOND":
            ab_mult *= 1.25
        elif ab in ("ABILITY_PROTOSYNTHESIS", "ABILITY_QUARK_DRIVE"):
            # Booster Energy / Sun / Electric Terrain only boosts the Pokemon's highest base stat
            # (and consumes the held item / vanishes on switch-out, so weight at 1.12x).
            proto_max = max(eatk, edf, espa, espd, espe)
            if (is_phys and eatk >= proto_max) or ((not is_phys) and espa >= proto_max):
                ab_mult *= 1.12
        elif ab == "ABILITY_SUPREME_OVERLORD":
            ab_mult *= 1.24
        elif ab == "ABILITY_INTREPID_SWORD" and is_phys:
            ab_mult *= 1.35
        elif ab == "ABILITY_DOWNLOAD":
            ab_mult *= 1.18

        stat = def50_off if mi.effect == "EFFECT_BODY_PRESS" else (atk50 if is_phys else spa50)
        spread_m = 1.26 if (is_doubles and mi.target == "TARGET_BOTH") else (1.04 if (is_doubles and mi.target == "TARGET_FOES_AND_ALLY") else 1.0)
        idx = stat * bp * stab * ab_mult * acc_f * spread_m

        if ab == "ABILITY_TRUANT":
            idx *= (0.88 if is_doubles else 0.50)
        elif ab == "ABILITY_DEFEATIST":
            idx *= (0.94 if is_doubles else 0.80)

        if idx > best_off:
            best_off = idx
            best_type = mtype
            best_uses_def = (mi.effect == "EFFECT_BODY_PRESS")
        if is_stab and idx > best_stab_off:
            best_stab_off = idx
        if mi.priority >= 1 and idx > best_prio_off:
            best_prio_off = idx
        if idx > second_off_by_type.get(mtype, 0.0):
            second_off_by_type[mtype] = idx

    # Coverage completeness factor: reward having a strong 2nd move of a distinct attacking type.
    cov_off = max((v for t, v in second_off_by_type.items() if t != best_type), default=0.0)
    cov_ratio = cov_off / max(best_off, 1.0)
    cov_pts = max(-8.0, min(10.0, (cov_ratio - 0.55) * 28.0)) if best_off >= 20000.0 else 0.0

    # Zero-double-counting excess firepower over what raw base stats already imply in _calc_stat_core.
    # Always anchor on max(atk, spa) (what _calc_stat_core scored) so high-Defense Body Press walls
    # are rewarded for extra Defense-driven offense instead of penalized for non-STAB 80 BP vs 150 BP.
    # Use a [80 BP .. 100 BP] STAB deadzone so standard 80-95 BP STAB types (Dark Pulse, Shadow Ball,
    # Iron Head, Crunch, Moonblast, Thunderbolt) get 0 excess/penalty instead of false negative penalties.
    off_ref_stat = max(eatk, espa)
    expected_off_hi = _lv50_max_off(off_ref_stat) * 100.0 * 1.5
    expected_off_lo = _lv50_max_off(off_ref_stat) * 80.0 * 1.5
    is_sig_item_doubler = (
        rec.symbol in ("SPECIES_MAROWAK", "SPECIES_MAROWAK_ALOLA", "SPECIES_CUBONE", "SPECIES_CLAMPERL")
        or (rec.symbol.startswith("SPECIES_PIKACHU") and rec.symbol not in _NO_LIGHT_BALL_PIKACHU)
    )
    is_stat_doubler = ab in ("ABILITY_HUGE_POWER", "ABILITY_PURE_POWER") or is_sig_item_doubler
    if ab in ("ABILITY_HUGE_POWER", "ABILITY_PURE_POWER"):
        # Huge/Pure Power is already reflected in _eval_single_ability_base stat doubling; avoid double-counting.
        expected_off_hi = _lv50_max_off(min(255, int(eatk * 2.0 + 25))) * 112.0 * 1.5
        expected_off_lo = _lv50_max_off(min(255, int(eatk * 2.0 + 25))) * 80.0 * 1.5
    elif is_sig_item_doubler:
        doubled_s = min(230, int(off_ref_stat * 1.9 + 15))
        expected_off_hi = _lv50_max_off(doubled_s) * 105.0 * 1.5
        expected_off_lo = _lv50_max_off(doubled_s) * 80.0 * 1.5
    elif ab == "ABILITY_GORILLA_TACTICS":
        expected_off_hi = _lv50_max_off(min(230, int(eatk * 1.42))) * 100.0 * 1.5
        expected_off_lo = _lv50_max_off(min(230, int(eatk * 1.42))) * 80.0 * 1.5
    elif ab == "ABILITY_WATER_BUBBLE":
        # Partial stat-core lift is applied for 2.0x Water offense; measure remaining move/multiplier excess cleanly.
        expected_off_hi = _lv50_max_off(min(215, int(eatk * 1.35))) * 95.0 * 1.5
        expected_off_lo = _lv50_max_off(min(215, int(eatk * 1.35))) * 75.0 * 1.5

    # Delivery viability: high firepower only translates into wins when backed by bulk, speed, or speed control.
    dur_score = (rel_dur - 15000.0) / 14000.0
    if has_self_spe:
        spe_score = 1.0
    elif eff_spe_phys >= 105:
        spe_score = 0.85
    elif eff_spe_phys >= 70:
        spe_score = 0.65 if is_doubles else 0.55
    elif eff_spe_phys <= 45 and rel_dur >= 21000.0:
        spe_score = 0.65 if is_doubles else 0.35
    else:
        spe_score = max(0.0, (eff_spe_phys - 55.0) / 70.0)
    delivery = max(0.42, min(1.18, 0.38 + 0.48 * dur_score + 0.45 * spe_score))

    off_excess = best_off - expected_off_hi
    has_recovery_mv = bool(pool & {
        "MOVE_RECOVER", "MOVE_ROOST", "MOVE_SOFT_BOILED", "MOVE_SLACK_OFF",
        "MOVE_SHORE_UP", "MOVE_MILK_DRINK", "MOVE_HEAL_ORDER", "MOVE_STRENGTH_SAP",
        "MOVE_SYNTHESIS", "MOVE_MOONLIGHT", "MOVE_MORNING_SUN", "MOVE_WISH",
    })
    # Non-linear wallbreaker threshold bonus: crossing 34k-50k Lv50 firepower breaks defensive cores (2HKO->OHKO).
    # Skip for Huge/Pure Power / Thick Club / Light Ball unless exceeding their already-doubled stat baseline.
    wb_pts = 0.0
    if best_off > 34000.0 and (not is_stat_doubler or off_excess > 4000.0):
        wb_pts = min(40.0, ((best_off - 34000.0) / 340.0) * delivery)
    if off_excess > 0.0:
        raw_ox = (off_excess / 310.0) * delivery + wb_pts
        if raw_ox > 78.0:
            raw_ox = 78.0 + (raw_ox - 78.0) * 0.50
        off_excess_pts = min(98.0, raw_ox) + cov_pts
    elif best_off >= expected_off_lo:
        off_excess_pts = cov_pts
    elif rel_dur >= 24000.0 and has_recovery_mv:
        # Pure defensive recovery walls (e.g. Alomomola, Slowking-Galar, Toxapex) are not penalized for low attack.
        off_excess_pts = 0.0
    else:
        off_excess_pts = max(-20.0, (best_off - expected_off_lo) / 340.0) + cov_pts

    # Pure type-chart + defensive-ability survival multiplier vs raw Lv50 bulk (never double-penalizes lopsided walls).
    dur_ratio = rel_dur / max(raw_dur, 1.0)
    dur_excess_pts = max(-28.0, min(28.0, (dur_ratio - 1.0) * 44.0))

    # 3) Speed-Regime x Firepower/Durability Synergy (natural speed, self-boost, high-power priority, Tailwind/Scarf, TR).
    speed_synergy_pts = 0.0
    if best_off >= 30000.0 and not is_stat_doubler:
        off_factor = min(1.0, (best_off - 28000.0) / 16000.0)
        if has_self_spe or eff_spe_phys >= 105:
            # High natural speed or self-accelerated sweeper (Weather Rush / Shell Smash / Unburden / Speed Boost / DD).
            speed_synergy_pts = (22.0 if has_self_spe else 14.0) * off_factor * min(1.0, delivery + 0.15)
        elif 68 <= eff_spe_phys <= 104:
            # Mid-speed high-firepower nuke thriving under Tailwind (Doubles) or Choice Scarf (Singles).
            tw_scale = 24.0 if is_doubles else 18.0
            if has_first_strike_nuke:
                tw_scale += 10.0
            speed_synergy_pts = tw_scale * off_factor * min(1.0, delivery + 0.10)
        elif eff_spe_phys <= 50:
            # Pure Trick Room specialist: scales cleanly with true slowness (<=35 strongest) AND real firepower/bulk.
            tr_speed_fit = 1.0 if eff_spe_phys <= 35 else 0.72
            if rel_dur >= 21000.0:
                speed_synergy_pts = (18.0 if is_doubles else 6.0) * tr_speed_fit * off_factor
            elif rel_dur < 17500.0:
                speed_synergy_pts = -(17500.0 - rel_dur) / 320.0
    elif eff_spe_phys <= 50 and rel_dur < 17500.0 and not rec.can_evolve:
        # Slow, fragile, ordinary-firepower mons struggle in both Tailwind and Trick Room.
        speed_synergy_pts = -min(16.0, (17500.0 - rel_dur) / 320.0)
    # High-power priority attacks (e.g. Technician Bullet Punch, Extreme Speed, Thunderclap,
    # Grassy Glide, First Impression) let slow/mid-speed attackers bypass Speed tiers consistently.
    if best_prio_off >= 18500.0 and eff_spe_phys < 105 and not is_stat_doubler:
        prio_bonus = min(12.0, (best_prio_off - 17500.0) / 550.0)
        speed_synergy_pts += prio_bonus

    return CombatPhysics(
        off_index=best_off,
        stab_off_index=best_stab_off,
        dmax_off_index=best_dmax_off,
        rel_dur=rel_dur,
        raw_dur=raw_dur,
        tera_def_dur=tera_def_dur,
        off_excess_pts=off_excess_pts,
        dur_excess_pts=dur_excess_pts,
        speed_synergy_pts=speed_synergy_pts,
        phys_dur=phys_dur,
        spec_dur=spec_dur,
        cov_ratio=cov_ratio,
        w4_count=w4,
    )


def _eval_4slot_builds(
    rec: SpeciesRecord,
    ab: str,
    estats: tuple[int, int, int, int, int, int],
    pool: set[str],
    phys_s: CombatPhysics,
    phys_d: CombatPhysics,
) -> tuple[float, float]:
    """Evaluate real 4-move-slot competitive builds for a fixed (species, ability) pair.

    Rather than summing every utility move in a bloated learnset, this models how a player
    actually builds a set under the 4-move-slot & 1-held-item constraint:
      - Singles: (1) Choice/Orb/Boots Attacker & Pivot, (2) Setup Sweeper,
        (3) Iron Defense+Body Press / Curse Fortress (including Sturdy+Metal Burst),
        (4) Defensive Wall / Hazard Setter (staying-power gated), (5) Light Clay Dual Screens.
      - Doubles: (1) Protect+Attack/Spread/AV/Choice Attacker, (2) Protect+Top-3 Support
        (body/anchor gated), (3) Bulky Setup / Trick Room / Iron Defense Wincon.
    Returns (best_build + modest multi-set unpredictability bonus) for Singles and Doubles.
    """
    hp, atk, df, spa, spd, spe = estats
    bst = hp + atk + df + spa + spd + spe

    reliable_rec = {
        "MOVE_RECOVER", "MOVE_ROOST", "MOVE_SOFT_BOILED", "MOVE_SLACK_OFF",
        "MOVE_SHORE_UP", "MOVE_MILK_DRINK", "MOVE_HEAL_ORDER", "MOVE_STRENGTH_SAP",
        "MOVE_SYNTHESIS", "MOVE_MOONLIGHT", "MOVE_MORNING_SUN", "MOVE_WISH",
    }
    has_rec = bool(pool & reliable_rec)
    pivots = {
        "MOVE_U_TURN", "MOVE_VOLT_SWITCH", "MOVE_FLIP_TURN",
        "MOVE_PARTING_SHOT", "MOVE_CHILLY_RECEPTION", "MOVE_SHED_TAIL",
    }
    has_pivot = bool(pool & pivots)
    strong_prio = {
        "MOVE_EXTREME_SPEED", "MOVE_SUCKER_PUNCH", "MOVE_FIRST_IMPRESSION", "MOVE_JET_PUNCH",
        "MOVE_THUNDERCLAP", "MOVE_GRASSY_GLIDE", "MOVE_BULLET_PUNCH", "MOVE_AQUA_JET",
        "MOVE_MACH_PUNCH", "MOVE_ICE_SHARD", "MOVE_SHADOW_SNEAK", "MOVE_ACCELEROCK",
        "MOVE_WATER_SHURIKEN",
    }
    has_prio = bool(pool & strong_prio)
    spread_nukes = {
        "MOVE_HEAT_WAVE", "MOVE_DAZZLING_GLEAM", "MOVE_ROCK_SLIDE", "MOVE_EARTHQUAKE",
        "MOVE_BLIZZARD", "MOVE_ERUPTION", "MOVE_WATER_SPOUT", "MOVE_HYPER_VOICE",
        "MOVE_ASTRAL_BARRAGE", "MOVE_GLACIAL_LANCE", "MOVE_MAKE_IT_RAIN",
        "MOVE_PRECIPICE_BLADES", "MOVE_ORIGIN_PULSE", "MOVE_BLEAKWIND_STORM",
        "MOVE_WILDBOLT_STORM", "MOVE_SANDSEAR_STORM", "MOVE_SPRINGTIDE_STORM",
        "MOVE_EXPANDING_FORCE", "MOVE_MUDDY_WATER", "MOVE_DISCHARGE",
        "MOVE_MATCHA_GOTCHA", "MOVE_LAVA_PLUME",
    }
    has_spread = bool(pool & spread_nukes)
    has_removal = bool(pool & {"MOVE_RAPID_SPIN", "MOVE_DEFOG", "MOVE_MORTAL_SPIN", "MOVE_TIDY_UP", "MOVE_COURT_CHANGE"})
    has_phaze = bool(pool & {"MOVE_ROAR", "MOVE_WHIRLWIND", "MOVE_DRAGON_TAIL", "MOVE_CIRCLE_THROW"})
    has_dual_screens = ("MOVE_REFLECT" in pool and "MOVE_LIGHT_SCREEN" in pool)
    has_aurora_veil = (ab == "ABILITY_SNOW_WARNING" and "MOVE_AURORA_VEIL" in pool)
    has_power_ab = ab in ("ABILITY_HUGE_POWER", "ABILITY_PURE_POWER")
    can_atk_setup = (atk >= 70) or has_power_ab
    can_spa_setup = (spa >= 70)
    can_mix_setup = (max(atk, spa) >= 70) or has_power_ab
    is_wb_ab = ab in (
        "ABILITY_SCRAPPY", "ABILITY_MEGA_LAUNCHER", "ABILITY_ROCK_HEAD",
        "ABILITY_ADAPTABILITY", "ABILITY_TINTED_LENS", "ABILITY_SHEER_FORCE",
        "ABILITY_DRAGONS_MAW", "ABILITY_WATER_BUBBLE", "ABILITY_STRONG_JAW",
        "ABILITY_SHARPNESS", "ABILITY_TOUGH_CLAWS", "ABILITY_GORILLA_TACTICS",
    )

    # Sturdy + Metal Burst / Counter / Mirror Coat converts weak defensive side or 4x weaknesses into a revenge KO.
    lopsided_def = (
        min(phys_s.phys_dur, phys_s.spec_dur) < 0.75 * max(phys_s.phys_dur, phys_s.spec_dur, 1.0)
        or phys_s.w4_count >= 1
    )
    sturdy_revenge_s = 0.0
    if ab == "ABILITY_STURDY":
        if "MOVE_METAL_BURST" in pool:
            sturdy_revenge_s = 16.0 if lopsided_def else 10.0
        elif pool & {"MOVE_COUNTER", "MOVE_MIRROR_COAT"}:
            sturdy_revenge_s = 12.0 if lopsided_def else 8.0

    # ==================== SINGLES (1v1, 4-MOVE-SLOT BUILDS) ====================
    # S1: Choice / Life Orb / Heavy-Duty Boots Attacker (2-3 attacks + top 2 offensive utility slots).
    s1_slots: list[float] = []
    if has_pivot:
        if "MOVE_CHILLY_RECEPTION" in pool and "MOVE_FUTURE_SIGHT" in pool:
            s1_slots.append(22.0)
        elif "MOVE_PARTING_SHOT" in pool:
            s1_slots.append(14.0)
        else:
            s1_slots.append(12.0)
    if has_prio:
        s1_slots.append(10.0)
    if "MOVE_KNOCK_OFF" in pool and (atk >= 65 or has_power_ab):
        s1_slots.append(10.0)
    if "MOVE_CEASELESS_EDGE" in pool:
        s1_slots.append(22.0)
    elif "MOVE_STEALTH_ROCK" in pool:
        s1_slots.append(11.0)
    elif has_removal:
        s1_slots.append(10.0)
    if "MOVE_SPORE" in pool or "MOVE_DARK_VOID" in pool:
        s1_slots.append(14.0)
    elif "MOVE_SLEEP_POWDER" in pool or "MOVE_YAWN" in pool:
        s1_slots.append(6.0)
    if "MOVE_LUMINA_CRASH" in pool and spa >= 90:
        s1_slots.append(14.0)
    if "MOVE_THOUSAND_ARROWS" in pool and atk >= 95:
        s1_slots.append(22.0)
    if "MOVE_BITTER_BLADE" in pool and atk >= 100:
        s1_slots.append(8.0)
    if "MOVE_MATCHA_GOTCHA" in pool and spa >= 100:
        s1_slots.append(8.0)
    if (pool & {"MOVE_TRICK", "MOVE_SWITCHEROO"}) and phys_s.off_index >= 24000.0:
        s1_slots.append(8.0)
    if (pool & {"MOVE_TAUNT", "MOVE_ENCORE"}) and spe >= 90:
        s1_slots.append(6.0)
    if sturdy_revenge_s > 0.0:
        s1_slots.append(sturdy_revenge_s * 0.75)
    s1_slots.sort(reverse=True)
    # 4-move-slot trade-off for attackers: either 4 attacks (full Choice/Life Orb coverage depth),
    # 3 attacks + 1 utility slot, or 2 attacks + 2 utility slots (no double-dipping 4-attack depth + 2 utility).
    s1_wb_4atk = 0.0
    s1_wb_3atk = 0.0
    if phys_s.off_index >= 26500.0 and ab != "ABILITY_SHEER_FORCE" and (phys_s.cov_ratio >= 0.65 or is_wb_ab):
        s1_wb_4atk = 14.0 if (phys_s.off_index >= 31000.0 or is_wb_ab) else 10.0
        s1_wb_3atk = 8.0 if (phys_s.off_index >= 31000.0 or is_wb_ab) else 5.0
    s1_top1 = s1_slots[0] if s1_slots else 0.0
    s1_attacker = max(s1_wb_4atk, s1_wb_3atk + s1_top1, sum(s1_slots[:2]))

    # S2: Offensive Setup Sweeper (1 setup + 2-3 attacks, or 1 setup + 1 complementary slot + 2 attacks).
    s2_core = 0.0
    if "MOVE_SHELL_SMASH" in pool and can_mix_setup:
        s2_core = 38.0 if (not rec.can_evolve and bst >= 490 and spe >= 55) else 24.0
    elif (
        ((pool & {"MOVE_QUIVER_DANCE", "MOVE_GEOMANCY", "MOVE_TAIL_GLOW"}) and can_spa_setup)
        or ((pool & {"MOVE_SHIFT_GEAR", "MOVE_VICTORY_DANCE"}) and can_atk_setup)
        or ("MOVE_CLANGOROUS_SOUL" in pool and can_mix_setup)
    ):
        s2_core = 24.0
    elif (
        ((pool & {"MOVE_NASTY_PLOT", "MOVE_TORCH_SONG"}) and can_spa_setup)
        or ((pool & {"MOVE_DRAGON_DANCE", "MOVE_SWORDS_DANCE", "MOVE_BULK_UP", "MOVE_BELLY_DRUM", "MOVE_COIL", "MOVE_TIDY_UP"}) and can_atk_setup)
        or ((pool & {"MOVE_CALM_MIND", "MOVE_NO_RETREAT"}) and can_mix_setup)
    ):
        s2_core = 16.0
    elif (pool & {"MOVE_QUIVER_DANCE", "MOVE_TAIL_GLOW"}) and "MOVE_BATON_PASS" in pool:
        s2_core = 8.0

    s2_sweeper = 0.0
    if s2_core > 0.0:
        s2_extra: list[float] = []
        if has_rec and (phys_s.rel_dur >= 19000.0 or spe >= 95):
            s2_extra.append(16.0)
        elif "MOVE_CALM_MIND" in pool and "MOVE_DRAINING_KISS" in pool and spa >= 100:
            s2_extra.append(13.0)
        if has_prio:
            s2_extra.append(10.0)
        if "MOVE_SPORE" in pool or "MOVE_DARK_VOID" in pool:
            s2_extra.append(14.0)
        elif "MOVE_SLEEP_POWDER" in pool:
            s2_extra.append(8.0)
        if "MOVE_KNOCK_OFF" in pool and (atk >= 70 or has_power_ab):
            s2_extra.append(9.0)
        if has_removal:
            s2_extra.append(9.0)
        if pool & {"MOVE_ENCORE", "MOVE_TAUNT"}:
            s2_extra.append(6.0)
        if "MOVE_THOUSAND_ARROWS" in pool and atk >= 95:
            s2_extra.append(20.0)
        if "MOVE_LUMINA_CRASH" in pool and spa >= 90:
            s2_extra.append(12.0)
        s2_extra.sort(reverse=True)
        # Slow fragile mons without priority/Shell Smash/Sturdy/Disguise struggle to find a setup turn.
        s2_viab = 1.0
        if spe < 70 and phys_s.rel_dur < 18000.0 and "MOVE_SHELL_SMASH" not in pool and ab not in ("ABILITY_STURDY", "ABILITY_DISGUISE"):
            s2_viab = 0.80
        s2_sweeper = (s2_core + sum(s2_extra[:1])) * s2_viab

    # S3: Iron Defense + Body Press OR Bulky Curse Fortress (2 slots core + top 2 fortress slots).
    s3_fortress = 0.0
    has_id_bp = ("MOVE_IRON_DEFENSE" in pool and "MOVE_BODY_PRESS" in pool and df >= 100)
    has_bulky_curse = ("MOVE_CURSE" in pool and phys_s.rel_dur >= 23000.0 and atk >= 85)
    if has_id_bp or has_bulky_curse:
        if has_id_bp:
            if df >= 165:
                s3_core = 28.0
            elif df >= 140:
                s3_core = 24.0
            elif df >= 115:
                s3_core = 17.0
            else:
                s3_core = 12.0
        else:
            s3_core = 18.0
        s3_slots: list[float] = []
        if has_rec:
            s3_slots.append(18.0)
        elif "MOVE_AMNESIA" in pool and spd >= 110:
            s3_slots.append(12.0)
        elif "MOVE_REST" in pool and "MOVE_SLEEP_TALK" in pool:
            s3_slots.append(8.0)
        if sturdy_revenge_s > 0.0:
            s3_slots.append(sturdy_revenge_s)
        if "MOVE_STEALTH_ROCK" in pool:
            s3_slots.append(12.0)
        if "MOVE_SALT_CURE" in pool:
            s3_slots.append(16.0)
        if "MOVE_SPIKES" in pool:
            s3_slots.append(11.0)
        if "MOVE_SHED_TAIL" in pool:
            s3_slots.append(14.0)
        if "MOVE_RECYCLE" in pool and ab == "ABILITY_GLUTTONY":
            s3_slots.append(11.0)
        if has_phaze:
            s3_slots.append(8.0)
        if "MOVE_KNOCK_OFF" in pool:
            s3_slots.append(8.0)
        if pool & {"MOVE_THUNDER_WAVE", "MOVE_WILL_O_WISP"}:
            s3_slots.append(7.0)
        if has_prio:
            s3_slots.append(8.0)
        s3_slots.sort(reverse=True)
        s3_fortress = s3_core + sum(s3_slots[:2])
        # Sheer Force does not boost Body Press; prevent double-dipping Sheer Force attack excess with ID+BP.
        if has_id_bp and ab == "ABILITY_SHEER_FORCE":
            s3_fortress = max(0.0, s3_fortress - min(max(0.0, phys_s.off_excess_pts), 22.0))

    # S4: Dedicated Defensive Wall / Hazard Lead / Pivot Support (top 3 slots; staying-power gated).
    # Single-use fragile hazard/phaze users ("set once and faint") are easily outclassed in 1v1 Singles;
    # full hazard/phaze credit requires real bulk, Sturdy, or reliable recovery (or >=100 Spe for Sticky Web).
    has_hazard_bulk = (phys_s.rel_dur >= 19500.0 or ab == "ABILITY_STURDY" or has_rec)
    s4_slots: list[float] = []
    if "MOVE_STRENGTH_SAP" in pool:
        s4_slots.append(22.0)
    elif has_rec:
        s4_slots.append(18.0)
    if "MOVE_CEASELESS_EDGE" in pool:
        s4_slots.append(22.0)
    elif "MOVE_STICKY_WEB" in pool:
        s4_slots.append(16.0 if (has_hazard_bulk or spe >= 100) else 9.0)
    if "MOVE_STEALTH_ROCK" in pool:
        s4_slots.append(12.0 if has_hazard_bulk else 7.0)
    if "MOVE_SALT_CURE" in pool:
        s4_slots.append(16.0)
    if "MOVE_LEECH_SEED" in pool and phys_s.rel_dur >= 24000.0:
        s4_slots.append(11.0)
    if "MOVE_SPIKES" in pool:
        s4_slots.append(12.0 if has_hazard_bulk else 7.0)
    if has_removal:
        s4_slots.append(12.0)
    if has_pivot:
        if "MOVE_CHILLY_RECEPTION" in pool and "MOVE_FUTURE_SIGHT" in pool:
            s4_slots.append(22.0)
        elif "MOVE_PARTING_SHOT" in pool:
            s4_slots.append(14.0)
        else:
            s4_slots.append(12.0)
    elif "MOVE_TELEPORT" in pool and has_rec and (ab == "ABILITY_REGENERATOR" or phys_s.rel_dur >= 23000.0):
        s4_slots.append(14.0)
    if "MOVE_SPORE" in pool or "MOVE_DARK_VOID" in pool:
        s4_slots.append(14.0)
    elif "MOVE_SLEEP_POWDER" in pool or "MOVE_YAWN" in pool:
        s4_slots.append(8.0)
    if "MOVE_KNOCK_OFF" in pool:
        s4_slots.append(10.0)
    if "MOVE_FOUL_PLAY" in pool and atk <= 95:
        s4_slots.append(12.0)
    if (pool & {"MOVE_SEISMIC_TOSS", "MOVE_NIGHT_SHADE"}) and max(atk, spa) <= 95:
        s4_slots.append(12.0)
    if "MOVE_SCALD" in pool:
        s4_slots.append(12.0)
    if "MOVE_BODY_PRESS" in pool and df >= 110:
        s4_slots.append(11.0)
    if "MOVE_WILL_O_WISP" in pool:
        s4_slots.append(11.0)
    elif pool & {"MOVE_THUNDER_WAVE", "MOVE_TOXIC_SPIKES"}:
        s4_slots.append(8.0)
    if "MOVE_TOXIC" in pool:
        s4_slots.append(10.0)
    if pool & {"MOVE_HAZE", "MOVE_CLEAR_SMOG"}:
        s4_slots.append(10.0)
    if sturdy_revenge_s > 0.0:
        s4_slots.append(sturdy_revenge_s)
    elif (pool & {"MOVE_COUNTER", "MOVE_MIRROR_COAT"}) and hp >= 95 and has_rec:
        s4_slots.append(10.0)
    if has_phaze:
        s4_slots.append(9.0 if has_hazard_bulk else 4.0)
    if pool & {"MOVE_ENCORE", "MOVE_TAUNT"}:
        s4_slots.append(8.0)
    s4_slots.sort(reverse=True)
    # Pre-evolutions must earn staying power via actual durability/abilities rather than an unconditional exemption.
    has_stay_power = (
        phys_s.rel_dur >= 20500.0
        or max(phys_s.phys_dur, phys_s.spec_dur) >= 26000.0
        or ab in (
            "ABILITY_STURDY", "ABILITY_REGENERATOR", "ABILITY_UNAWARE",
            "ABILITY_MAGIC_BOUNCE", "ABILITY_MAGIC_GUARD", "ABILITY_MULTISCALE",
            "ABILITY_SHADOW_SHIELD", "ABILITY_INTIMIDATE", "ABILITY_PRANKSTER",
            "ABILITY_TOXIC_DEBRIS", "ABILITY_EARTH_EATER", "ABILITY_PURIFYING_SALT",
            "ABILITY_WATER_ABSORB", "ABILITY_STORM_DRAIN", "ABILITY_VOLT_ABSORB",
            "ABILITY_THICK_FAT", "ABILITY_POISON_HEAL", "ABILITY_NATURAL_CURE",
        )
        or (spe >= 95 and bool(pool & {"MOVE_STEALTH_ROCK", "MOVE_SPIKES", "MOVE_STICKY_WEB", "MOVE_TAUNT", "MOVE_CEASELESS_EDGE"}))
    )
    s4_scale = 1.0 if has_stay_power else (0.80 if (phys_s.rel_dur >= 17500.0 or spe >= 80) else 0.65)
    s4_wall = sum(s4_slots[:3]) * s4_scale

    # S5: Light Clay Dual Screens Setter ("壁残し": Reflect+Light Screen or Aurora Veil + 1 safe-switch slot).
    s5_screens = 0.0
    if has_dual_screens or has_aurora_veil:
        sc_base = 28.0 if has_aurora_veil else 24.0
        sc_exit = 0.0
        if pool & {"MOVE_PARTING_SHOT", "MOVE_MEMENTO", "MOVE_SHED_TAIL"}:
            sc_exit = 14.0
        elif pool & {"MOVE_U_TURN", "MOVE_VOLT_SWITCH", "MOVE_FLIP_TURN", "MOVE_TELEPORT", "MOVE_EXPLOSION", "MOVE_SELF_DESTRUCT"}:
            sc_exit = 10.0
        elif pool & {"MOVE_TAUNT", "MOVE_ENCORE", "MOVE_STEALTH_ROCK", "MOVE_SPIKES"}:
            sc_exit = 8.0
        if spe >= 95 or ab in ("ABILITY_PRANKSTER", "ABILITY_STURDY") or phys_s.rel_dur >= 23000.0:
            sc_scale = 1.0
        elif phys_s.rel_dur >= 19000.0 or spe >= 80:
            sc_scale = 0.75
        else:
            sc_scale = 0.55
        s5_screens = (sc_base + sc_exit) * sc_scale

    s_builds = sorted((s1_attacker, s2_sweeper, s3_fortress, s4_wall, s5_screens), reverse=True)
    # Best 4-slot build + modest unpredictability bonus for having a genuinely distinct viable 2nd build.
    m_s = min(78.0, s_builds[0] + min(12.0, 0.22 * max(0.0, s_builds[1] - 16.0)))

    # ==================== DOUBLES (2v2, PROTECT + 3 ACTIVE SLOTS) ====================
    # D1: Offensive / Spread / Choice / Assault Vest Attacker.
    d1_core = 0.0
    if "MOVE_EXPANDING_FORCE" in pool and spa >= 105 and "TYPE_PSYCHIC" in rec.types and (bst >= 500 or ab == "ABILITY_PSYCHIC_SURGE"):
        d1_core += 24.0
    elif has_spread:
        d1_core += 10.0
    if "MOVE_THOUSAND_ARROWS" in pool and atk >= 95:
        d1_core += 16.0
    if "MOVE_LUMINA_CRASH" in pool and spa >= 90:
        d1_core += 10.0
    if "MOVE_MATCHA_GOTCHA" in pool and spa >= 100:
        d1_core += 10.0
    if "MOVE_BITTER_BLADE" in pool and atk >= 100:
        d1_core += 8.0
    d1_wb_4atk = 0.0
    if phys_d.off_index >= 27500.0 and ab != "ABILITY_SHEER_FORCE" and (phys_d.cov_ratio >= 0.65 or is_wb_ab):
        d1_wb_4atk = 10.0 if (phys_d.off_index >= 31500.0 or is_wb_ab) else 6.0

    d1_slots: list[float] = []
    if "MOVE_FAKE_OUT" in pool:
        d1_slots.append(22.0)
    if "MOVE_PARTING_SHOT" in pool:
        d1_slots.append(20.0)
    elif has_pivot:
        d1_slots.append(9.0)
    if "MOVE_TAILWIND" in pool:
        d1_slots.append(16.0)
    if "MOVE_WIDE_GUARD" in pool:
        d1_slots.append(15.0)
    if "MOVE_TRICK_ROOM" in pool:
        d1_slots.append(20.0 if spe <= 65 else 12.0)
    if "MOVE_COACHING" in pool:
        d1_slots.append(13.0)
    if has_prio:
        d1_slots.append(10.0)
    if pool & {"MOVE_ICY_WIND", "MOVE_ELECTROWEB", "MOVE_SNARL"}:
        d1_slots.append(10.0)
    if "MOVE_SPORE" in pool or "MOVE_DARK_VOID" in pool:
        d1_slots.append(18.0)
    if pool & {"MOVE_ENCORE", "MOVE_TAUNT"}:
        d1_slots.append(8.0)
    if "MOVE_HELPING_HAND" in pool:
        d1_slots.append(6.0)
    if "MOVE_KNOCK_OFF" in pool and (atk >= 70 or has_power_ab):
        d1_slots.append(6.0)
    d1_slots.sort(reverse=True)
    d1_top1 = d1_slots[0] if d1_slots else 0.0
    d1_attacker = d1_core + max(d1_wb_4atk, d1_wb_4atk * 0.5 + d1_top1, sum(d1_slots[:2]))

    # D2: Speed Control / Redirection / Disruption Support (Protect + strictly top 3 active slots!).
    d2_slots: list[float] = []
    if "MOVE_INSTRUCT" in pool and bst >= 460:
        d2_slots.append(44.0)
    if "MOVE_FOLLOW_ME" in pool or "MOVE_RAGE_POWDER" in pool:
        d2_slots.append(32.0)
    if "MOVE_DECORATE" in pool and bst >= 460:
        d2_slots.append(28.0)
    if "MOVE_FAKE_OUT" in pool:
        d2_slots.append(22.0)
    if "MOVE_TRICK_ROOM" in pool:
        d2_slots.append(22.0 if spe <= 65 else 13.0)
    if "MOVE_SPORE" in pool or "MOVE_DARK_VOID" in pool:
        d2_slots.append(22.0)
    elif "MOVE_SLEEP_POWDER" in pool or "MOVE_YAWN" in pool:
        d2_slots.append(8.0)
    if "MOVE_TAILWIND" in pool:
        d2_slots.append(18.0)
    if "MOVE_PARTING_SHOT" in pool:
        d2_slots.append(18.0)
    elif has_pivot:
        d2_slots.append(9.0)
    if "MOVE_AFTER_YOU" in pool and bst >= 440:
        # After You only delivers reliable Doubles value when the user can actually act first
        # (high base Speed, weather Speed doubler, Prankster) or invert Speed via Trick Room.
        can_execute_after_you = (
            spe >= 100
            or ab in _WEATHER_RUSH_ABS
            or ab == "ABILITY_PRANKSTER"
            or "MOVE_TRICK_ROOM" in pool
        )
        d2_slots.append(16.0 if can_execute_after_you else 4.0)
    if "MOVE_WIDE_GUARD" in pool:
        d2_slots.append(15.0)
    if "MOVE_COACHING" in pool:
        d2_slots.append(14.0)
    if "MOVE_QUASH" in pool:
        d2_slots.append(16.0)
    if pool & {"MOVE_POLLEN_PUFF", "MOVE_ALLY_SWITCH"}:
        d2_slots.append(11.0)
    if pool & {"MOVE_ICY_WIND", "MOVE_ELECTROWEB", "MOVE_SNARL"}:
        d2_slots.append(10.0)
    if "MOVE_CLEAR_SMOG" in pool:
        d2_slots.append(10.0)
    if ab in ("ABILITY_STORM_DRAIN", "ABILITY_LIGHTNING_ROD") and has_rec:
        d2_slots.append(10.0)
    if "MOVE_LEECH_SEED" in pool and phys_d.rel_dur >= 26000.0:
        d2_slots.append(12.0)
    if pool & {"MOVE_WILL_O_WISP", "MOVE_THUNDER_WAVE"} and (ab == "ABILITY_PRANKSTER" or phys_d.rel_dur >= 21000.0):
        d2_slots.append(10.0)
    if pool & {"MOVE_ENCORE", "MOVE_TAUNT"}:
        d2_slots.append(9.0)
    if "MOVE_HELPING_HAND" in pool:
        d2_slots.append(6.0)
    if has_rec:
        d2_slots.append(6.0)
    if has_dual_screens:
        # Dual Screens occupy 2 active slots (Reflect + Light Screen).
        d2_slots.extend([11.0, 11.0])
    d2_slots.sort(reverse=True)

    # Pre-evolutions must qualify on actual Doubles tools/bulk instead of getting an unconditional 1.0 scale.
    has_doubles_anchor = (
        bool(pool & {"MOVE_FOLLOW_ME", "MOVE_RAGE_POWDER", "MOVE_FAKE_OUT", "MOVE_SPORE", "MOVE_DARK_VOID", "MOVE_INSTRUCT", "MOVE_DECORATE"})
        or phys_d.rel_dur >= 21000.0
        or spe >= 110
        or ("TYPE_DARK" in rec.types and "TYPE_GHOST" in rec.types)
        or set(rec.types) == {"TYPE_STEEL", "TYPE_FAIRY"}
        or ab in (
            "ABILITY_FRIEND_GUARD", "ABILITY_INTIMIDATE", "ABILITY_NEUTRALIZING_GAS",
            "ABILITY_DROUGHT", "ABILITY_DRIZZLE", "ABILITY_PSYCHIC_SURGE",
            "ABILITY_ELECTRIC_SURGE", "ABILITY_GRASSY_SURGE", "ABILITY_STORM_DRAIN",
            "ABILITY_LIGHTNING_ROD", "ABILITY_ARMOR_TAIL", "ABILITY_DAZZLING",
            "ABILITY_QUEENLY_MAJESTY", "ABILITY_GALE_WINGS",
        )
    )
    d2_scale = 1.0 if has_doubles_anchor else (0.80 if bst >= 465 else 0.68)
    d2_support = sum(d2_slots[:3]) * d2_scale

    # D3: Doubles Setup / Iron Defense + Body Press / Trick Room Wincon.
    d3_core = 0.0
    if "MOVE_SHELL_SMASH" in pool and can_mix_setup:
        d3_core = 18.0 if (not rec.can_evolve and bst >= 490 and spe >= 55) else 12.0
    elif has_id_bp:
        d3_core = 20.0 if df >= 165 else (16.0 if df >= 140 else (11.0 if df >= 115 else 7.0))
    elif (
        ((pool & {"MOVE_QUIVER_DANCE", "MOVE_GEOMANCY", "MOVE_TAIL_GLOW"}) and can_spa_setup)
        or ((pool & {"MOVE_SHIFT_GEAR", "MOVE_VICTORY_DANCE"}) and can_atk_setup)
        or ("MOVE_CLANGOROUS_SOUL" in pool and can_mix_setup)
    ):
        d3_core = 12.0
    elif (
        ((pool & {"MOVE_NASTY_PLOT", "MOVE_TORCH_SONG"}) and can_spa_setup)
        or ((pool & {"MOVE_DRAGON_DANCE", "MOVE_SWORDS_DANCE", "MOVE_BULK_UP", "MOVE_BELLY_DRUM", "MOVE_COIL", "MOVE_TIDY_UP"}) and can_atk_setup)
        or ((pool & {"MOVE_CALM_MIND", "MOVE_NO_RETREAT"}) and can_mix_setup)
        or has_bulky_curse
    ):
        d3_core = 9.0

    d3_setup = 0.0
    if d3_core > 0.0:
        d3_extra: list[float] = []
        if "MOVE_FAKE_OUT" in pool:
            d3_extra.append(18.0)
        if "MOVE_TRICK_ROOM" in pool and spe <= 55:
            d3_extra.append(18.0)
        if "MOVE_WIDE_GUARD" in pool:
            d3_extra.append(14.0)
        if has_spread:
            d3_extra.append(10.0)
        if has_rec or ("MOVE_CALM_MIND" in pool and "MOVE_DRAINING_KISS" in pool and spa >= 100):
            d3_extra.append(10.0)
        if has_prio:
            d3_extra.append(9.0)
        if sturdy_revenge_s > 0.0:
            d3_extra.append(10.0)
        if "MOVE_RECYCLE" in pool and ab == "ABILITY_GLUTTONY":
            d3_extra.append(10.0)
        d3_extra.sort(reverse=True)
        d3_setup = d3_core + sum(d3_extra[:2])
        if has_id_bp and ab == "ABILITY_SHEER_FORCE":
            d3_setup = max(0.0, d3_setup - min(max(0.0, phys_d.off_excess_pts), 18.0))

    d_builds = sorted((d1_attacker, d2_support, d3_setup), reverse=True)
    m_d = min(92.0, d_builds[0] + min(12.0, 0.22 * max(0.0, d_builds[1] - 18.0)))
    # Pre-evolutions inherit their final evolution's move pool without the stats to execute those sets;
    # scale down build scores by body BST so unplayed NFE/LC mons do not match final-stage move scores.
    if rec.can_evolve:
        pre_scale = 0.65 if bst < 320 else (0.80 if bst < 400 else (0.90 if bst < 440 else 1.0))
        m_s *= pre_scale
        m_d *= pre_scale
    return m_s, m_d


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
    if "MOVE_CEASELESS_EDGE" in pool:
        # Damaging Spikes bypasses Taunt/Magic Bounce.
        s_pts += 12.0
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

    top_setup_spa = {"MOVE_QUIVER_DANCE", "MOVE_GEOMANCY", "MOVE_TAIL_GLOW"}
    top_setup_atk = {"MOVE_SHIFT_GEAR", "MOVE_VICTORY_DANCE"}
    good_setup_spa = {"MOVE_NASTY_PLOT", "MOVE_TORCH_SONG"}
    good_setup_atk = {"MOVE_DRAGON_DANCE", "MOVE_SWORDS_DANCE", "MOVE_BULK_UP", "MOVE_BELLY_DRUM", "MOVE_COIL", "MOVE_TIDY_UP"}
    good_setup_mix = {"MOVE_CALM_MIND", "MOVE_NO_RETREAT"}
    top_setup = top_setup_spa | top_setup_atk | {"MOVE_SHELL_SMASH", "MOVE_CLANGOROUS_SOUL"}
    good_setup = good_setup_spa | good_setup_atk | good_setup_mix
    bst_mv = rec.base_hp + rec.base_atk + rec.base_def + rec.base_spa + rec.base_spd + rec.base_spe
    has_power_ab = bool(set(rec.abilities) & {"ABILITY_HUGE_POWER", "ABILITY_PURE_POWER"})
    can_use_atk_setup = (rec.base_atk >= 70) or has_power_ab
    can_use_spa_setup = (rec.base_spa >= 70)
    can_use_mix_setup = (max(rec.base_atk, rec.base_spa) >= 70) or has_power_ab

    setup_s = 0.0
    setup_d = 0.0
    if "MOVE_SHELL_SMASH" in pool and can_use_mix_setup:
        # +2 Atk/+2 SpA/+2 Spe in one turn turns bulky/fast final stages (Blastoise, Cloyster, Polteageist, Torterra) into sweepers.
        if not rec.can_evolve and bst_mv >= 490 and rec.base_spe >= 55:
            setup_s, setup_d = 38.0, 16.0
        else:
            setup_s, setup_d = 24.0, 10.0
    elif (
        ((pool & top_setup_spa) and can_use_spa_setup)
        or ((pool & top_setup_atk) and can_use_atk_setup)
        or ("MOVE_CLANGOROUS_SOUL" in pool and can_use_mix_setup)
    ):
        setup_s, setup_d = 22.0, 10.0
    elif (
        ((pool & good_setup_spa) and can_use_spa_setup)
        or ((pool & good_setup_atk) and can_use_atk_setup)
        or ((pool & good_setup_mix) and can_use_mix_setup)
    ):
        setup_s, setup_d = 14.0, 7.0
    elif (pool & top_setup_spa) and "MOVE_BATON_PASS" in pool:
        # Low-SpA Tail Glow + Baton Pass is telegraphed support rather than a self-sweeper.
        setup_s, setup_d = 8.0, 4.0

    # Iron Defense + Body Press converts extreme physical Defense into an offensive wincon
    # (e.g. Aggron, Regirock, Registeel, Steelix, Bastiodon, Orthworm, Forretress, Bronzong).
    if "MOVE_IRON_DEFENSE" in pool and "MOVE_BODY_PRESS" in pool:
        if rec.base_def >= 140:
            setup_s = max(setup_s, 22.0)
            setup_d = max(setup_d, 14.0)
        elif rec.base_def >= 115:
            setup_s = max(setup_s, 15.0)
            setup_d = max(setup_d, 9.0)
        elif rec.base_def >= 100:
            setup_s = max(setup_s, 10.0)
            setup_d = max(setup_d, 6.0)
    s_pts += setup_s
    d_pts += setup_d

    pivots = {
        "MOVE_U_TURN", "MOVE_VOLT_SWITCH", "MOVE_FLIP_TURN",
        "MOVE_PARTING_SHOT", "MOVE_CHILLY_RECEPTION", "MOVE_SHED_TAIL",
    }
    if pool & pivots:
        s_pts += 12.0
        d_pts += 9.0
    if "MOVE_PARTING_SHOT" in pool:
        d_pts += 14.0
    if "MOVE_CHILLY_RECEPTION" in pool and "MOVE_FUTURE_SIGHT" in pool:
        s_pts += 14.0
        d_pts += 8.0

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
    if "MOVE_INSTRUCT" in pool and bst_mv >= 460:
        # Doubles-unique action doubler: lets a partner's spread nuke fire twice in one turn.
        d_pts += 34.0
    if "MOVE_DECORATE" in pool and bst_mv >= 460:
        # Doubles-unique +2/+2 partner boost bypassing Protect.
        d_pts += 26.0
    if "MOVE_AFTER_YOU" in pool and bst_mv >= 440:
        d_pts += 16.0
    if "MOVE_COACHING" in pool:
        d_pts += 14.0
    if "MOVE_EXPANDING_FORCE" in pool and rec.base_spa >= 105 and "TYPE_PSYCHIC" in rec.types and (bst_mv >= 500 or "ABILITY_PSYCHIC_SURGE" in rec.abilities):
        # Doubles Psychic Terrain partner turns Expanding Force into a 120 BP x1.3 x1.5 spread nuke.
        d_pts += 18.0
    if pool & {"MOVE_POLLEN_PUFF", "MOVE_ALLY_SWITCH"}:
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

    if "MOVE_LUMINA_CRASH" in pool and rec.base_spa >= 90:
        s_pts += 14.0
        d_pts += 12.0
    if "MOVE_THOUSAND_ARROWS" in pool and rec.base_atk >= 95:
        s_pts += 22.0
        d_pts += 18.0
    if "MOVE_BITTER_BLADE" in pool and rec.base_atk >= 100:
        s_pts += 8.0
        d_pts += 8.0
    if "MOVE_MATCHA_GOTCHA" in pool and rec.base_spa >= 100:
        s_pts += 8.0
        d_pts += 12.0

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
    flags["has_follow_me"] = ("MOVE_FOLLOW_ME" in pool)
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
    return min(s_pts, 85.0), min(d_pts, 115.0), flags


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
        wt_m = re.search(r"\.weight\s*=\s*([^,\n}]+)", block)
        weight_hg = 500
        if wt_m:
            try:
                weight_hg = max(1, eval_c_expr(wt_m.group(1), type_ids))
            except Exception:
                weight_hg = 500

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
            weight_hg=weight_hg,
        )
    return records


def identify_excluded_and_cosmetic_bases(
    records: dict[int, SpeciesRecord],
    battle_only_targets: set[str],
    alias_map: dict[str, str],
) -> tuple[set[int], dict[int, int]]:
    """Identify excluded forms and map Pass 2 cosmetic duplicates to their canonical base ID.

    Args:
      records: Active canonical species records keyed by species_id.
      battle_only_targets: Species symbols only reachable via in-battle form changes.
      alias_map: Alias-to-canonical symbol mapping from constants/species.h.
    Returns:
      Tuple (excluded_ids, cosmetic_base_by_variant). Forms in SCOUT_DISTINCT_FORM_ALLOWLIST
      still record cosmetic_base_by_variant for rank/passive parity, but stay out of excluded_ids.
    """
    excluded: set[int] = set()
    cosmetic_base_by_variant: dict[int, int] = {}
    canon_battle_targets = {alias_map.get(s, s) for s in battle_only_targets}
    canon_explicit = {alias_map.get(s, s) for s in EXPLICIT_EXCLUDED_SPECIES}
    canon_distinct_allowlist = {alias_map.get(s, s) for s in SCOUT_DISTINCT_FORM_ALLOWLIST}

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

    # Group functionally equivalent forms while keeping Light-Ball-banned Pikachu separate
    # from Light-Ball-legal Cosplay Pikachu so PIKACHU_ORIGINAL keeps its independent rank.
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
            rec.symbol in _NO_LIGHT_BALL_PIKACHU,
        )
        groups.setdefault(sig, []).append(sid)

    for sids in groups.values():
        if len(sids) > 1:
            sids.sort()
            base_sid = sids[0]
            for variant_sid in sids[1:]:
                cosmetic_base_by_variant[variant_sid] = base_sid
                if records[variant_sid].symbol not in canon_distinct_allowlist:
                    excluded.add(variant_sid)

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

    for g_idx in range(4):
        if norm_gimmick_mask & (1 << g_idx):
            bonus = ctx_g[g_idx]
            cand = base + bonus
            if cand > best:
                best = cand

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
    bst = rec.base_hp + rec.base_atk + rec.base_def + rec.base_spa + rec.base_spd + rec.base_spe

    # 1) Prankster turns status-move suites into +1 priority disruption.
    # Scale by actual body quality (stat floor, Eviolite, offensive/speed threat, or Dark/Ghost
    # immunity to opposing Prankster/Fake Out) so fragile low-BST support mons (e.g. 430-BST bugs)
    # retain a useful niche without matching 530+ BST powerhouses or elite VGC Pranksters.
    if ab == "ABILITY_PRANKSTER":
        # Guard against inflating low-BST unevolved babies (e.g. Impidimp, Cottonee, Purrloin).
        if bst < 340:
            return 0.0, 0.0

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
        if "MOVE_TAILWIND" in pool:
            pd += 18.0

        has_prankster_immunity = ("TYPE_DARK" in rec.types)
        has_fakeout_immunity = ("TYPE_GHOST" in rec.types)
        has_elite_steel_fairy = (set(rec.types) == {"TYPE_STEEL", "TYPE_FAIRY"})
        peak_off_pr = max(rec.base_atk, rec.base_spa)
        if rec.can_evolve:
            # Proven pre-evo Prankster staples (e.g. Murkrow) are curated in rank_overrides_base.tsv;
            # auto-scored pre-evolutions scale strictly by BST instead of getting a free 1.0 scale.
            scale = 0.40 if bst < 400 else (0.55 if bst < 460 else 0.68)
        elif (
            bst >= 500
            or rec.base_spe >= 115
            or has_elite_steel_fairy
            or (has_prankster_immunity and has_fakeout_immunity)
        ):
            scale = 1.0
        elif bst >= 475 and peak_off_pr >= 90:
            scale = 0.78
        elif has_prankster_immunity or bst >= 460:
            scale = 0.68
        else:
            scale = 0.55
        return min(ps, 34.0) * scale, min(pd, 56.0) * scale

    # Guard remaining offensive/weather ability-move synergies against inflating unevolved babies.
    if bst < 420:
        return 0.0, 0.0

    # 1b) High-impact single-ability combat synergies (Rock Head recoil-free Head Smash,
    # Magnet Pull offensive Steel-trapping, Scrappy Boomburst, Unaware recovery walls,
    # Competitive bulky anti-Intimidate pivots).
    if ab == "ABILITY_ROCK_HEAD":
        if "MOVE_HEAD_SMASH" in pool and "TYPE_ROCK" in rec.types and rec.base_atk >= 90:
            return 14.0, 10.0
        if (pool & {"MOVE_FLARE_BLITZ", "MOVE_BRAVE_BIRD", "MOVE_WAVE_CRASH", "MOVE_DOUBLE_EDGE", "MOVE_WOOD_HAMMER"}) and rec.base_atk >= 100:
            return 8.0, 6.0
    if ab == "ABILITY_MAGNET_PULL" and max(rec.base_atk, rec.base_spa) >= 115:
        return 22.0, 8.0
    if ab == "ABILITY_SCRAPPY" and "MOVE_BOOMBURST" in pool and rec.base_spa >= 85:
        return 18.0, 14.0
    if ab == "ABILITY_UNAWARE" and not rec.can_evolve:
        has_rec_u = bool(pool & {
            "MOVE_RECOVER", "MOVE_ROOST", "MOVE_SOFT_BOILED", "MOVE_SLACK_OFF",
            "MOVE_SHORE_UP", "MOVE_MILK_DRINK", "MOVE_MOONLIGHT", "MOVE_SYNTHESIS",
        })
        weak_u = sum(1 for a in ALL_TYPES if normal_type_mult(a, rec.types) >= 2.0)
        if has_rec_u and weak_u <= 2:
            return 14.0, 6.0
    if ab == "ABILITY_COMPETITIVE" and "MOVE_RECOVER" in pool and rec.base_spd >= 100:
        return 6.0, 14.0

    # 2) -ate Normal-conversion abilities: non-firepower tactical mechanics only
    # (1.2x type-converted STAB & spread firepower are already computed by _compute_combat_physics).
    if ab in (
        "ABILITY_PIXILATE", "ABILITY_AERILATE", "ABILITY_REFRIGERATE",
        "ABILITY_GALVANIZE", "ABILITY_DRAGONIZE",
    ):
        ps = 0.0
        pd = 0.0
        if rec.base_spa >= 85 and (pool & {"MOVE_BOOMBURST", "MOVE_HYPER_VOICE"}):
            # Sound attacks bypass Substitute and convert clean spread utility.
            ps += 6.0
            pd += 8.0
        if rec.base_atk >= 90 and "MOVE_EXTREME_SPEED" in pool:
            ps += 14.0
            pd += 10.0
        if "MOVE_FAKE_OUT" in pool:
            ps += 2.0
            pd += 10.0
        if pool & {"MOVE_QUICK_ATTACK", "MOVE_FEINT"}:
            ps += 6.0
            pd += 6.0
        return min(ps, 18.0), min(pd, 20.0)

    # 3) Punk Rock: incoming sound-damage halving + Substitute-piercing utility
    # (1.3x sound offensive multiplier is already computed by _compute_combat_physics).
    if ab == "ABILITY_PUNK_ROCK" and rec.base_spa >= 85:
        if pool & {"MOVE_BOOMBURST", "MOVE_OVERDRIVE", "MOVE_HYPER_VOICE", "MOVE_TORCH_SONG"}:
            return 8.0, 10.0
        return 4.0, 6.0

    # 4) Liquid Voice: Substitute-piercing sound utility on converted Water Hyper Voice
    # (Water STAB & Doubles spread firepower are already computed by _compute_combat_physics).
    if ab == "ABILITY_LIQUID_VOICE" and rec.base_spa >= 85 and "MOVE_HYPER_VOICE" in pool:
        return 4.0, 8.0

    # 5) Snow Warning enables 1-turn Aurora Veil Dual Screens and 100%-accurate spread Blizzard.
    # Scale Aurora Veil sharply by Speed: fast setters (Alolan Ninetales 109) outpace threats,
    # whereas slow fragile Ice types (Vanilluxe 79, Aurorus 58, Abomasnow 60) struggle to set Veil safely.
    if ab == "ABILITY_SNOW_WARNING":
        veil_scale = 1.0 if rec.base_spe >= 95 else (0.55 if rec.base_spe >= 75 else 0.45)
        ps = 0.0
        pd = 0.0
        if "MOVE_AURORA_VEIL" in pool:
            ps += 22.0 * veil_scale
            pd += 28.0 * veil_scale
        if "MOVE_BLIZZARD" in pool:
            ps += 6.0
            pd += 12.0
        return min(ps, 30.0), min(pd, 40.0)

    # 6) Speed Boost + Stored Power snowball (Espathra, Blaziken/Scolipede-style sweepers).
    if ab == "ABILITY_SPEED_BOOST" and rec.base_spa >= 80 and "MOVE_STORED_POWER" in pool:
        return 42.0, 34.0

    # 7) Unburden 2x Speed setup sweepers (Hawlucha, Sneasler, Polteageist, Slurpuff).
    if ab == "ABILITY_UNBURDEN" and bst >= 460 and max(rec.base_atk, rec.base_spa) >= 80:
        if pool & {"MOVE_CLOSE_COMBAT", "MOVE_ACROBATICS", "MOVE_SHELL_SMASH", "MOVE_SWORDS_DANCE", "MOVE_BELLY_DRUM"}:
            return 20.0, 14.0

    # 8) Doubles 2v2 partner-combo engines with clear, un-outclassable ceilings:
    # 8a) Mycelium Might + fast Spore unlocked by Neutralizing Gas partner (100-Spe Spore in Doubles).
    if ab == "ABILITY_MYCELIUM_MIGHT" and rec.base_spe >= 90 and "MOVE_SPORE" in pool:
        return 0.0, 34.0

    # 8b) Gale Wings +1 priority Tailwind (+ Will-O-Wisp / Quick Guard / Feint) in Doubles.
    if ab == "ABILITY_GALE_WINGS" and "MOVE_TAILWIND" in pool:
        return 0.0, 54.0

    # 8c) Turn-1 Weather/Terrain Speed-Doublers standing side-by-side with a setter in Doubles:
    # Reserve top After You credit for proven fast Chlorophyll users (Lilligant + Torkoal sun cores);
    # theoretical Sand Rush / Swift Swim / slow After You lines carry heavy 2-slot opportunity cost.
    if ab in _WEATHER_RUSH_ABS:
        pd = 0.0
        if "MOVE_AFTER_YOU" in pool:
            pd += 34.0 if (ab == "ABILITY_CHLOROPHYLL" and rec.base_spe >= 85) else 6.0
        if rec.base_spe >= 80 and (pool & {"MOVE_TAILWIND", "MOVE_RAGE_POWDER", "MOVE_SLEEP_POWDER"}):
            pd += 26.0 if ab == "ABILITY_CHLOROPHYLL" else 14.0
        elif max(rec.base_atk, rec.base_spa) >= 90 and (
            "MOVE_FAKE_OUT" in pool
            or (pool & {"MOVE_MUDDY_WATER", "MOVE_SURF", "MOVE_BLIZZARD", "MOVE_HEAT_WAVE", "MOVE_ROCK_SLIDE", "MOVE_EARTHQUAKE", "MOVE_RISING_VOLTAGE"})
        ):
            # Full spread-pressure credit requires Fake Out, STAB on the spread move, or >=115 raw offense;
            # off-STAB coverage Rock Slide on a Mono-Normal body (e.g. Stoutland) does not sweep Doubles boards.
            stab_spread = (
                ("TYPE_WATER" in rec.types and bool(pool & {"MOVE_MUDDY_WATER", "MOVE_SURF"}))
                or ("TYPE_ICE" in rec.types and "MOVE_BLIZZARD" in pool)
                or ("TYPE_FIRE" in rec.types and "MOVE_HEAT_WAVE" in pool)
                or ("TYPE_ROCK" in rec.types and "MOVE_ROCK_SLIDE" in pool)
                or ("TYPE_GROUND" in rec.types and "MOVE_EARTHQUAKE" in pool)
                or ("TYPE_ELECTRIC" in rec.types and "MOVE_RISING_VOLTAGE" in pool)
            )
            if "MOVE_FAKE_OUT" in pool or stab_spread or max(rec.base_atk, rec.base_spa) >= 115:
                pd += 12.0
            else:
                pd += 4.0
        return 0.0, min(pd, 50.0)

    # 8d) Anger Point guaranteed-crit partner combo (Frost Breath / Flower Trick / Wicked Blow -> +6 Atk spread).
    if ab == "ABILITY_ANGER_POINT" and rec.base_atk >= 105 and rec.base_spe >= 85:
        if pool & {"MOVE_EARTHQUAKE", "MOVE_ROCK_SLIDE", "MOVE_POWER_TRIP"}:
            return 0.0, 26.0

    # 8e) Partner-protection Lightning Rod / Storm Drain paired with Fake Out or Recover+Yawn disruption.
    if ab in ("ABILITY_LIGHTNING_ROD", "ABILITY_STORM_DRAIN"):
        if "MOVE_FAKE_OUT" in pool:
            return 0.0, (32.0 if bst >= 470 else 18.0)
        if "MOVE_RECOVER" in pool and ("MOVE_YAWN" in pool or "MOVE_CLEAR_SMOG" in pool or "MOVE_ICY_WIND" in pool):
            return 0.0, 30.0

    # 8f) Intimidate paired with real Doubles cycling/disruption tools (separates VGC pivots from bare ZU stat-sticks).
    # Require true pivot/board-control moves for full credit; Snarl/Icy Wind alone do not justify a 1-slot pivot tax exemption.
    if ab == "ABILITY_INTIMIDATE":
        if pool & {
            "MOVE_FAKE_OUT", "MOVE_PARTING_SHOT", "MOVE_U_TURN", "MOVE_VOLT_SWITCH",
            "MOVE_FLIP_TURN", "MOVE_TAILWIND", "MOVE_WIDE_GUARD",
        }:
            return 0.0, 12.0
        if "MOVE_WILL_O_WISP" in pool:
            return 0.0, 4.0

    return 0.0, 0.0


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
    elif ab == "ABILITY_HUSTLE" and eatk >= 75 and eatk >= espa - 5:
        ab_atk = min(220, int(eatk * 1.26))
    elif ab == "ABILITY_WATER_BUBBLE":
        ab_atk = min(230, int(eatk * 1.85 + 15))
        ab_spa = min(210, int(espa * 1.45))
    elif ab == "ABILITY_DRAGONS_MAW":
        ab_atk = min(230, int(eatk * 1.32))
        ab_spa = min(230, int(espa * 1.38))
    elif ab == "ABILITY_TRANSISTOR":
        ab_atk = min(230, int(eatk * 1.25))
        ab_spa = min(230, int(espa * 1.28))

    # Layer signature held-item multipliers onto item-free gimmick offense only.
    item_free_atk = ab_atk
    item_free_spa = ab_spa
    if rec.symbol.startswith("SPECIES_MAROWAK") or rec.symbol == "SPECIES_CUBONE":
        item_free_atk = min(230, int(ab_atk * 1.85 + 15))
    elif rec.symbol.startswith("SPECIES_PIKACHU") and rec.symbol not in _NO_LIGHT_BALL_PIKACHU:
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
    move_infos: dict[str, MoveInfoRecord],
    ability_ratings: dict[str, int],
    m_s: float,
    m_d: float,
    sd_s: float,
    sd_d: float,
    sd_d_raw: float,
    ch_s: float,
    ch_d: float,
    off_norm: float,
    off_inv: float,
    inv_extra: float,
    mega_base_rec: SpeciesRecord | None = None,
) -> tuple[int, int, int, int, float, float, tuple[int, int, int, int, int, int], tuple[CombatPhysics, CombatPhysics, CombatPhysics, CombatPhysics]]:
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
    # (Hustle's 1.50x * 0.84 accuracy offense is computed directly by _compute_combat_physics.)
    if ab in ("ABILITY_HUGE_POWER", "ABILITY_PURE_POWER"):
        atk = min(255, int(atk * 2.0 + 25))
    elif ab == "ABILITY_GORILLA_TACTICS":
        atk = min(230, int(atk * 1.42))
        stat_tax -= 10.0
    if ab == "ABILITY_WATER_BUBBLE":
        # 2.0x Water moves (reflected across stat-core + physics) plus halved Fire damage & Burn immunity.
        atk = min(215, int(atk * 1.45 + 10))
        spa = min(200, int(spa * 1.35))
        stat_tax += 22.0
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
    elif rec.symbol.startswith("SPECIES_PIKACHU") and rec.symbol not in _NO_LIGHT_BALL_PIKACHU:
        atk = min(200, int(atk * 1.85 + 15))
        spa = min(200, int(spa * 1.85 + 15))
        stat_tax -= 18.0
    elif rec.symbol == "SPECIES_CLAMPERL":
        spa = min(200, int(spa * 1.9 + 15))
        stat_tax -= 18.0
    elif rec.symbol in ("SPECIES_FARFETCHD", "SPECIES_FARFETCHD_GALAR", "SPECIES_SIRFETCHD"):
        stat_tax += 10.0

    # Held-item lock + 1-Mega-per-team opportunity cost:
    # Non-restricted Megas sacrifice BOTH a held item (no Choice/Boots/Life Orb/Sash/Leftovers)
    # AND the team's single Mega Evolution slot against top-tier Mega competitors.
    # Megas that also downgrade Speed (>=50 Spe non-TR), lose a permanent elite base ability
    # (Magic Guard, Unaware, Regenerator, Sharpness, Sturdy, Toxic Debris, Unburden, etc.),
    # or take unmitigated Stealth Rock damage without Heavy-Duty Boots pay additional slot taxes.
    # Mega Rayquaza is uniquely exempt because Dragon Ascent requires no held item.
    mega_sr_tax_s = 0.0
    if rec.is_mega and rec.symbol != "SPECIES_RAYQUAZA_MEGA":
        if rec.is_restricted_legendary:
            stat_tax -= 32.0
        else:
            stat_tax -= 80.0
            # Stealth Rock switch-in vulnerability in Singles without Heavy-Duty Boots.
            rock_m = normal_type_mult("TYPE_ROCK", rec.types)
            if ab != "ABILITY_MAGIC_GUARD":
                if rock_m >= 4.0:
                    mega_sr_tax_s = -14.0
                elif rock_m >= 2.0:
                    mega_sr_tax_s = -6.0
            # Compare against base form for Speed regression and permanent elite-ability loss.
            if mega_base_rec is not None:
                if rec.base_spe < mega_base_rec.base_spe and rec.base_spe >= 50:
                    stat_tax -= min(28.0, (mega_base_rec.base_spe - rec.base_spe) * 0.70)
                _perm_base_elite_abs = {
                    "ABILITY_MAGIC_GUARD", "ABILITY_UNAWARE", "ABILITY_REGENERATOR",
                    "ABILITY_SHARPNESS", "ABILITY_STURDY", "ABILITY_TOXIC_DEBRIS",
                    "ABILITY_UNBURDEN", "ABILITY_CHLOROPHYLL", "ABILITY_SWIFT_SWIM",
                    "ABILITY_SAND_RUSH", "ABILITY_SHEER_FORCE", "ABILITY_GUTS",
                    "ABILITY_CONTRARY", "ABILITY_PRANKSTER",
                }
                _top_mega_upgrade_abs = {
                    "ABILITY_SHADOW_TAG", "ABILITY_PARENTAL_BOND", "ABILITY_HUGE_POWER",
                    "ABILITY_PURE_POWER", "ABILITY_DROUGHT", "ABILITY_DRIZZLE",
                    "ABILITY_THICK_FAT", "ABILITY_AERILATE", "ABILITY_PIXILATE",
                    "ABILITY_TOUGH_CLAWS", "ABILITY_SPEED_BOOST", "ABILITY_MULTISCALE",
                    "ABILITY_SOUL_HEART", "ABILITY_FAIRY_AURA", "ABILITY_FIRE_MANE",
                    "ABILITY_TECHNICIAN",
                }
                base_abs = set(_candidate_abilities(mega_base_rec))
                lost_perm_elite = (base_abs & _perm_base_elite_abs) - {ab}
                # Prankster -> Magic Bounce keeps Turn-1 Prankster carryover (e.g. Mega Sableye).
                if lost_perm_elite == {"ABILITY_PRANKSTER"} and ab == "ABILITY_MAGIC_BOUNCE":
                    lost_perm_elite = set()
                if lost_perm_elite and ab not in _top_mega_upgrade_abs:
                    stat_tax -= 22.0
    elif rec.is_primal or rec.is_ultra_burst:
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
        if hp * df >= 8000 or (ab == "ABILITY_SNOW_WARNING" and spe >= 95):
            snow_bonus = 16.0
        elif ab == "ABILITY_SNOW_WARNING":
            snow_bonus = 8.0
        else:
            snow_bonus = 6.0

    def eval_core(is_dbl: bool) -> float:
        raw = _calc_stat_core(hp, atk, df, spa, spd, spe, is_dbl)
        if rec.can_evolve and ab not in ("ABILITY_GUTS", "ABILITY_TOXIC_BOOST", "ABILITY_QUICK_FEET"):
            # Conservative Eviolite baseline: item-slot lock + Knock Off vulnerability outweigh raw bulk
            # for unplayed mid-stage evolutions; proven Eviolite staples are curated in rank_overrides_base.tsv.
            evio = _calc_stat_core(hp, atk, int(df * 1.24), spa, int(spd * 1.24), spe, is_dbl) - 24.0
            return max(raw - 16.0, evio)
        return raw

    core_s = eval_core(False) + stat_tax + snow_bonus
    core_d = eval_core(True) + stat_tax + snow_bonus

    # Score type immunities, ability traits, and ability-move synergy strictly for `ab`.
    # Redundant Levitate on a Flying-type (e.g. Rotom-Fan) grants no defensive or trait value.
    ab_tup = () if (ab == "ABILITY_NONE" or (ab == "ABILITY_LEVITATE" and "TYPE_FLYING" in rec.types)) else (ab,)
    def_norm = compute_defensive_type_score(rec.types, ab_tup, inverse=False)
    def_inv = compute_defensive_type_score(rec.types, ab_tup, inverse=True)
    ab_s = _compute_ability_score(ab_tup, ability_ratings, is_doubles=False)
    ab_d = _compute_ability_score(ab_tup, ability_ratings, is_doubles=True)
    ab_mv_s, ab_mv_d = _compute_ability_move_synergy(ab, pool, rec)

    # Gate offense-bound abilities against the species' actual physical/special stats so mismatched
    # traits (e.g. Hustle on special Togekiss/Togetic, Moxie on special Pyroar, Competitive on <=90 SpA)
    # cannot beat or inflate the species' legitimate build.
    if ab in (
        "ABILITY_HUSTLE", "ABILITY_MOXIE", "ABILITY_DEFIANT", "ABILITY_STRONG_JAW",
        "ABILITY_IRON_FIST", "ABILITY_SHARPNESS", "ABILITY_TOUGH_CLAWS",
        "ABILITY_RECKLESS", "ABILITY_GORILLA_TACTICS",
    ):
        if spa >= atk + 20 and atk < 90:
            ab_s *= 0.20
            ab_d *= 0.20
        elif atk < 75:
            ab_s *= 0.55
            ab_d *= 0.55
    elif ab in (
        "ABILITY_COMPETITIVE", "ABILITY_SOUL_HEART", "ABILITY_PUNK_ROCK",
        "ABILITY_MEGA_LAUNCHER", "ABILITY_LIQUID_VOICE", "ABILITY_TRANSISTOR",
    ):
        if atk >= spa + 20 and spa < 90:
            ab_s *= 0.20
            ab_d *= 0.20
        elif spa < 75:
            ab_s *= 0.45
            ab_d *= 0.45
        elif spa <= 90:
            ab_s *= 0.60
            ab_d *= 0.60

    # Low-BST pre-evolutions cannot convert flat top-tier support/trap ability bonuses (Shadow Tag,
    # Prankster, Intimidate, Regenerator, etc.) at final-stage efficiency; scale down by body BST.
    bst_ab = hp + atk + df + spa + spd + spe
    if rec.can_evolve and bst_ab < 425 and ab_s > 0.0:
        pre_ab_scale = 0.55 if bst_ab < 320 else (0.70 if bst_ab < 380 else 0.85)
        ab_s *= pre_ab_scale
        if ab_d > 0.0:
            ab_d *= pre_ab_scale

    # Fragile low-BST Prankster users without Dark/Ghost immunities or Steel/Fairy typing
    # still have a useful priority niche, but their low stat floor caps how dominant Prankster can be.
    if ab == "ABILITY_PRANKSTER":
        bst_pr = hp + atk + df + spa + spd + spe
        is_premium_prankster_body = (
            (not rec.can_evolve)
            and (
                bst_pr >= 500
                or spe >= 115
                or set(rec.types) == {"TYPE_STEEL", "TYPE_FAIRY"}
                or ("TYPE_DARK" in rec.types and "TYPE_GHOST" in rec.types)
            )
        )
        if not is_premium_prankster_body:
            pr_ab_scale = 0.82 if (bst_pr >= 475 and max(atk, spa) >= 90) else (0.78 if ("TYPE_DARK" in rec.types or bst_pr >= 460) else 0.74)
            ab_s *= pr_ab_scale
            ab_d *= pr_ab_scale

    # Slow Pokemon burdened by severe defensive typing (e.g. 4x weakness + 4-6 weaknesses:
    # Exeggutor-Alola, Aurorus, Abomasnow, Crabominable, Rhyperior) take extra vulnerability tax.
    slow_type_tax = 0.0
    if def_norm <= -22.0 and spe <= 70:
        slow_type_tax = max(-24.0, (def_norm + 20.0) * 0.75)
        if ab in ("ABILITY_SOLID_ROCK", "ABILITY_FILTER", "ABILITY_PRISM_ARMOR"):
            slow_type_tax *= 0.5

    # Compute first-principles Lv50 combat physics across all 4 base contexts (S/D x Normal/Inverse).
    phys_sn = _compute_combat_physics(rec, ab, eff_stats, pool, move_infos, is_doubles=False, is_inverse=False)
    phys_dn = _compute_combat_physics(rec, ab, eff_stats, pool, move_infos, is_doubles=True, is_inverse=False)
    phys_si = _compute_combat_physics(rec, ab, eff_stats, pool, move_infos, is_doubles=False, is_inverse=True)
    phys_di = _compute_combat_physics(rec, ab, eff_stats, pool, move_infos, is_doubles=True, is_inverse=True)
    phys_4 = (phys_sn, phys_dn, phys_si, phys_di)

    # Evaluate real 4-move-slot competitive build archetypes for this specific (species, ability) pair
    # instead of summing unbounded learnset utility bags across incompatible sets.
    b_s, b_d = _eval_4slot_builds(rec, ab, eff_stats, pool, phys_sn, phys_dn)

    phys_s_pts = phys_sn.off_excess_pts + phys_sn.dur_excess_pts + phys_sn.speed_synergy_pts
    phys_d_pts = phys_dn.off_excess_pts + phys_dn.dur_excess_pts + phys_dn.speed_synergy_pts
    phys_si_delta = (phys_si.dur_excess_pts - phys_sn.dur_excess_pts) + (phys_si.speed_synergy_pts - phys_sn.speed_synergy_pts)
    phys_di_delta = (phys_di.dur_excess_pts - phys_dn.dur_excess_pts) + (phys_di.speed_synergy_pts - phys_dn.speed_synergy_pts)

    # Intimidate users without real Doubles follow-up actions (pivoting, Fake Out, speed control,
    # burn, redirection, or high offensive threat) get outclassed in the team slot by premier VGC pivots.
    if (
        ab == "ABILITY_INTIMIDATE"
        and not rec.is_mega
        and not rec.is_restricted_legendary
        and (hp + atk + df + spa + spd + spe) <= 510
        and phys_dn.off_index < 28000.0
        and not bool(pool & {
            "MOVE_FAKE_OUT", "MOVE_PARTING_SHOT", "MOVE_U_TURN", "MOVE_VOLT_SWITCH",
            "MOVE_FLIP_TURN", "MOVE_TAILWIND", "MOVE_WIDE_GUARD", "MOVE_WILL_O_WISP",
            "MOVE_FOLLOW_ME", "MOVE_RAGE_POWDER", "MOVE_TRICK_ROOM",
        })
    ):
        ab_d *= 0.72

    # Outclassed / downside-heavy tax: distinguish species with a clear irreplaceable merit peak
    # (wallbreaker offense, speed/self-speed, elite recovery bulk, or distinct utility/partner combo)
    # from mediocre downside-heavy species that are strictly outclassed by higher-tier peers.
    _elite_niche_abs = {
        "ABILITY_PRANKSTER", "ABILITY_DROUGHT", "ABILITY_DRIZZLE", "ABILITY_SAND_STREAM",
        "ABILITY_ELECTRIC_SURGE", "ABILITY_GRASSY_SURGE", "ABILITY_PSYCHIC_SURGE", "ABILITY_MISTY_SURGE",
        "ABILITY_INTIMIDATE", "ABILITY_REGENERATOR", "ABILITY_UNAWARE", "ABILITY_MAGIC_GUARD",
        "ABILITY_MAGIC_BOUNCE", "ABILITY_MULTISCALE", "ABILITY_SHADOW_SHIELD", "ABILITY_NEUTRALIZING_GAS",
        "ABILITY_FRIEND_GUARD", "ABILITY_COSTAR", "ABILITY_STEAM_ENGINE", "ABILITY_COMMANDER",
        "ABILITY_HOSPITALITY", "ABILITY_ARMOR_TAIL", "ABILITY_DAZZLING", "ABILITY_QUEENLY_MAJESTY",
        "ABILITY_GOOD_AS_GOLD", "ABILITY_PURIFYING_SALT", "ABILITY_SWORD_OF_RUIN", "ABILITY_BEADS_OF_RUIN",
        "ABILITY_TABLETS_OF_RUIN", "ABILITY_VESSEL_OF_RUIN", "ABILITY_PROTOSYNTHESIS", "ABILITY_QUARK_DRIVE",
        "ABILITY_HUGE_POWER", "ABILITY_PURE_POWER", "ABILITY_WATER_BUBBLE", "ABILITY_DRAGONS_MAW",
        "ABILITY_TRANSISTOR", "ABILITY_DISGUISE", "ABILITY_SPEED_BOOST", "ABILITY_WONDER_GUARD",
        "ABILITY_SHADOW_TAG", "ABILITY_ARENA_TRAP", "ABILITY_POISON_HEAL", "ABILITY_IMPOSTER",
        "ABILITY_STAMINA", "ABILITY_SUPREME_OVERLORD", "ABILITY_BEAST_BOOST", "ABILITY_SOUL_HEART",
        "ABILITY_UNSEEN_FIST", "ABILITY_ADAPTABILITY", "ABILITY_CONTRARY", "ABILITY_TRIAGE",
        "ABILITY_PIXILATE", "ABILITY_AERILATE", "ABILITY_PUNK_ROCK", "ABILITY_GALE_WINGS",
        "ABILITY_POWER_SPOT", "ABILITY_BATTERY", "ABILITY_SYMBIOSIS", "ABILITY_UNBURDEN",
        "ABILITY_HUSTLE", "ABILITY_SHARPNESS", "ABILITY_TOXIC_DEBRIS", "ABILITY_DOWNLOAD",
        "ABILITY_GORILLA_TACTICS", "ABILITY_LIBERO", "ABILITY_PROTEAN", "ABILITY_TOXIC_BOOST",
        "ABILITY_MOXIE", "ABILITY_SKILL_LINK", "ABILITY_ZERO_TO_HERO", "ABILITY_STANCE_CHANGE",
        "ABILITY_ELECTROMORPHOSIS", "ABILITY_MAGNET_PULL", "ABILITY_MEGA_LAUNCHER",
        "ABILITY_COMPETITIVE", "ABILITY_DEFIANT", "ABILITY_TINTED_LENS",
        "ABILITY_STORM_DRAIN", "ABILITY_LIGHTNING_ROD", "ABILITY_SOLID_ROCK",
        "ABILITY_FILTER", "ABILITY_PRISM_ARMOR", "ABILITY_ROCK_HEAD",
        "ABILITY_CHILLING_NEIGH", "ABILITY_GRIM_NEIGH", "ABILITY_EARTH_EATER",
        "ABILITY_WELL_BAKED_BODY", "ABILITY_BATTLE_BOND",
    }
    has_recovery_pool = bool(pool & {
        "MOVE_RECOVER", "MOVE_ROOST", "MOVE_SOFT_BOILED", "MOVE_SLACK_OFF",
        "MOVE_SHORE_UP", "MOVE_MILK_DRINK", "MOVE_HEAL_ORDER", "MOVE_STRENGTH_SAP",
        "MOVE_SYNTHESIS", "MOVE_MOONLIGHT", "MOVE_MORNING_SUN", "MOVE_WISH",
    })
    has_top_setup_pool = (
        bool(pool & {
            "MOVE_SHELL_SMASH", "MOVE_DRAGON_DANCE", "MOVE_QUIVER_DANCE",
            "MOVE_SHIFT_GEAR", "MOVE_VICTORY_DANCE", "MOVE_BELLY_DRUM",
        })
        or ("MOVE_IRON_DEFENSE" in pool and "MOVE_BODY_PRESS" in pool and df >= 115)
        or ("MOVE_CALM_MIND" in pool and spa >= 105 and (has_recovery_pool or "MOVE_DRAINING_KISS" in pool))
        or (
            bool(pool & {"MOVE_SWORDS_DANCE", "MOVE_NASTY_PLOT", "MOVE_BULK_UP", "MOVE_BELLY_DRUM"})
            and bool(pool & {
                "MOVE_EXTREME_SPEED", "MOVE_SUCKER_PUNCH", "MOVE_FIRST_IMPRESSION",
                "MOVE_JET_PUNCH", "MOVE_THUNDERCLAP", "MOVE_GRASSY_GLIDE",
                "MOVE_BULLET_PUNCH", "MOVE_AQUA_JET", "MOVE_MACH_PUNCH",
                "MOVE_ICE_SHARD", "MOVE_SHADOW_SNEAK", "MOVE_ACCELEROCK",
            })
            and max(atk, spa) >= 95
        )
    )
    has_support_anchor_pool = bool(pool & {"MOVE_SPORE", "MOVE_DARK_VOID", "MOVE_FOLLOW_ME", "MOVE_RAGE_POWDER"})
    bst_out = hp + atk + df + spa + spd + spe
    weak_total_norm = sum(1 for a in ALL_TYPES if normal_type_mult(a, rec.types) >= 2.0)

    def _outclassed_tax(phys: CombatPhysics, ab_mv_pts: float, mv_pts: float, is_dbl: bool) -> float:
        if rec.is_mega or rec.is_restricted_legendary:
            return 0.0
        if ab in ("ABILITY_SLOW_START", "ABILITY_TRUANT", "ABILITY_DEFEATIST"):
            return 0.0
        has_fast_snow = (ab == "ABILITY_SNOW_WARNING" and spe >= 95)
        has_sturdy_fortress = (ab == "ABILITY_STURDY" and (df >= 130 or "MOVE_STEALTH_ROCK" in pool))
        has_thick_fat_wall = (ab == "ABILITY_THICK_FAT" and (has_recovery_pool or phys.rel_dur >= 24000.0))
        has_bulky_high_bst = (
            bst_out >= 525
            and (
                phys.rel_dur >= 24000.0
                or weak_total_norm <= 2
                or (max(atk, spa) >= 120 and phys.rel_dur >= 21000.0)
            )
        )
        has_scrappy_off = (ab == "ABILITY_SCRAPPY" and max(atk, spa) >= 90)
        has_clear_peak = (
            phys.off_index >= 34000.0
            or spe >= 110
            or (ab in _WEATHER_RUSH_ABS and (max(atk, spa) >= 90 or ab_mv_pts >= 20.0))
            or has_top_setup_pool
            or has_support_anchor_pool
            or has_sturdy_fortress
            or has_thick_fat_wall
            or has_bulky_high_bst
            or has_scrappy_off
            or (phys.rel_dur >= 25000.0 and (has_recovery_pool or phys.off_index >= 28500.0))
            or ab in _elite_niche_abs
            or has_fast_snow
            or ab_mv_pts >= 16.0
            or mv_pts >= (42.0 if is_dbl else 35.0)
        )
        if has_clear_peak:
            return 0.0
        downsides = 0
        if spe <= 75:
            downsides += 1
        if spe <= 50 and phys.rel_dur < 24500.0:
            downsides += 1
        if def_norm <= -10.0:
            downsides += 1
        if def_norm <= -20.0:
            downsides += 1
        if phys.rel_dur < 20500.0:
            downsides += 1
        if phys.off_index < 27500.0:
            downsides += 1
        if spe <= 60 and not has_recovery_pool:
            downsides += 1
        if downsides >= 2:
            return -min(28.0, 9.0 * (downsides - 1))
        return 0.0

    out_tax_s = _outclassed_tax(phys_sn, ab_mv_s, b_s, is_dbl=False)
    out_tax_d = _outclassed_tax(phys_dn, ab_mv_d, b_d, is_dbl=True)

    # Doubles 2v2 partner-combo engines (Neutralizing Gas targets, Instruct, Decorate,
    # After You Chlorophyll, Gale Wings Tailwind, Steam Engine, Costar, Lightning Rod Fake Out,
    # Mycelium Might 100-Spe Spore, premium VGC Prankster bodies) must not be dragged down by
    # their 1v1 Smogon Singles ZU tier — without exempting fragile low-BST support mons,
    # slow Snow Warning bodies, or generic Intimidate filler.
    is_premium_prankster_engine = (
        ab == "ABILITY_PRANKSTER"
        and ab_mv_d >= 26.0
        and (
            rec.can_evolve
            or bst_out >= 480
            or spe >= 115
            or ("TYPE_DARK" in rec.types and "TYPE_GHOST" in rec.types)
            or set(rec.types) == {"TYPE_STEEL", "TYPE_FAIRY"}
        )
    )
    is_fast_snow_engine = (ab == "ABILITY_SNOW_WARNING" and spe >= 95 and ab_mv_d >= 22.0)
    is_non_prankster_snow_engine = (
        ab not in ("ABILITY_PRANKSTER", "ABILITY_SNOW_WARNING")
        and ab_mv_d >= 22.0
    )
    has_doubles_partner_engine = (
        ab in (
            "ABILITY_SLOW_START", "ABILITY_TRUANT", "ABILITY_DEFEATIST",
            "ABILITY_NEUTRALIZING_GAS", "ABILITY_COSTAR", "ABILITY_STEAM_ENGINE",
            "ABILITY_FRIEND_GUARD", "ABILITY_COMMANDER", "ABILITY_HOSPITALITY",
            "ABILITY_BATTERY", "ABILITY_POWER_SPOT", "ABILITY_SYMBIOSIS",
            "ABILITY_SHADOW_TAG",
        )
        or is_premium_prankster_engine
        or is_fast_snow_engine
        or is_non_prankster_snow_engine
        or bool(pool & {"MOVE_INSTRUCT", "MOVE_DECORATE", "MOVE_FOLLOW_ME", "MOVE_RAGE_POWDER"})
    )
    eff_sd_d = max(sd_d, sd_d_raw) if has_doubles_partner_engine else sd_d

    # 1v1 Singles Dedicated Defensive Wall Synergy:
    # Offensive breakers receive up to +98 off_excess_pts + +34 speed_synergy_pts, whereas pure
    # Singles walls win through switching, recovery, status/fixed-damage/Foul Play/Body Press,
    # anti-setup (Unaware/Haze/Clear Smog/Phaze), and single-side specialization (physical or
    # special walls switch out of their weak side in 1v1).
    singles_wall_pts = 0.0
    if not rec.is_mega and not rec.is_restricted_legendary and not rec.can_evolve:
        _wall_progress_moves = {
            "MOVE_TOXIC", "MOVE_WILL_O_WISP", "MOVE_SCALD", "MOVE_FOUL_PLAY",
            "MOVE_SEISMIC_TOSS", "MOVE_NIGHT_SHADE", "MOVE_BODY_PRESS", "MOVE_SALT_CURE",
            "MOVE_LEECH_SEED", "MOVE_STEALTH_ROCK", "MOVE_SPIKES", "MOVE_TOXIC_SPIKES",
            "MOVE_KNOCK_OFF", "MOVE_HAZE", "MOVE_CLEAR_SMOG", "MOVE_ROAR", "MOVE_WHIRLWIND",
            "MOVE_DRAGON_TAIL", "MOVE_CIRCLE_THROW", "MOVE_YAWN", "MOVE_SLEEP_POWDER",
            "MOVE_SPORE", "MOVE_U_TURN", "MOVE_VOLT_SWITCH", "MOVE_FLIP_TURN",
            "MOVE_PARTING_SHOT", "MOVE_CHILLY_RECEPTION", "MOVE_TELEPORT",
            "MOVE_COUNTER", "MOVE_MIRROR_COAT", "MOVE_METAL_BURST", "MOVE_STRENGTH_SAP",
        }
        _wall_elite_abs = {
            "ABILITY_UNAWARE", "ABILITY_REGENERATOR", "ABILITY_POISON_HEAL",
            "ABILITY_MAGIC_GUARD", "ABILITY_PURIFYING_SALT", "ABILITY_NATURAL_CURE",
            "ABILITY_WATER_ABSORB", "ABILITY_STORM_DRAIN", "ABILITY_VOLT_ABSORB",
            "ABILITY_EARTH_EATER", "ABILITY_WELL_BAKED_BODY", "ABILITY_FLASH_FIRE",
            "ABILITY_STURDY", "ABILITY_OVERCOAT", "ABILITY_STAMINA", "ABILITY_THICK_FAT",
            "ABILITY_FUR_COAT", "ABILITY_ICE_SCALES", "ABILITY_MARVEL_SCALE",
            "ABILITY_PRANKSTER", "ABILITY_PRESSURE", "ABILITY_SAND_STREAM",
            "ABILITY_LEVITATE", "ABILITY_EFFECT_SPORE", "ABILITY_MULTISCALE",
            "ABILITY_SHADOW_SHIELD", "ABILITY_MAGIC_BOUNCE", "ABILITY_CURSED_BODY",
            "ABILITY_STATIC", "ABILITY_SYNCHRONIZE", "ABILITY_INNARDS_OUT",
        }
        _wall_s_tier_abs = {
            "ABILITY_UNAWARE", "ABILITY_REGENERATOR", "ABILITY_POISON_HEAL",
            "ABILITY_MAGIC_GUARD", "ABILITY_PURIFYING_SALT", "ABILITY_NATURAL_CURE",
            "ABILITY_WATER_ABSORB", "ABILITY_STORM_DRAIN", "ABILITY_STURDY",
            "ABILITY_OVERCOAT", "ABILITY_PRANKSTER", "ABILITY_MULTISCALE",
            "ABILITY_SHADOW_SHIELD", "ABILITY_MAGIC_BOUNCE", "ABILITY_EARTH_EATER",
        }
        wall_tools = len(pool & _wall_progress_moves)
        has_sustain = has_recovery_pool or ab in ("ABILITY_REGENERATOR", "ABILITY_POISON_HEAL")
        # In 1v1 Singles, dedicated physical or special walls switch out of their weak side.
        eff_wall_dur = max(phys_sn.rel_dur, 0.80 * max(phys_sn.phys_dur, phys_sn.spec_dur))
        is_wall_stat_profile = (
            (spe <= 92 and max(atk, spa) <= 115)
            or (spe <= 95 and max(df, spd) >= 130 and max(atk, spa) <= 115)
        )
        has_wall_durability = (
            eff_wall_dur >= 21000.0
            or ("MOVE_STRENGTH_SAP" in pool and eff_wall_dur >= 19000.0)
            or (ab in ("ABILITY_UNAWARE", "ABILITY_REGENERATOR") and phys_sn.rel_dur >= 17500.0)
            or (ab == "ABILITY_PRANKSTER" and has_recovery_pool and "MOVE_WILL_O_WISP" in pool and weak_total_norm <= 2)
        )
        if (
            is_wall_stat_profile
            and has_sustain
            and wall_tools >= 2
            and phys_sn.off_index < 30500.0
            and has_wall_durability
        ):
            dur_w = max(0.0, min(1.0, (eff_wall_dur - 19000.0) / 11000.0))
            pts_w = 10.0 + 14.0 * dur_w
            if has_recovery_pool and ab in ("ABILITY_REGENERATOR", "ABILITY_UNAWARE", "ABILITY_POISON_HEAL", "ABILITY_MAGIC_GUARD", "ABILITY_PURIFYING_SALT"):
                pts_w += 15.0
            elif ab in _wall_s_tier_abs:
                pts_w += 8.0
            elif ab in _wall_elite_abs:
                pts_w += 4.0
            # Regenerator + slow pivot (Flip Turn / Teleport / Chilly Reception / U-turn) forms an infinite 1v1 engine.
            if ab == "ABILITY_REGENERATOR" and bool(pool & {"MOVE_FLIP_TURN", "MOVE_TELEPORT", "MOVE_CHILLY_RECEPTION", "MOVE_U_TURN", "MOVE_VOLT_SWITCH"}):
                pts_w += 10.0
            # Low-weakness defensive typing (<=2 weaknesses, zero 4x, OR 1 single weakness like Water/Ground or Bug/Steel).
            if weak_total_norm <= 2 and phys_sn.w4_count == 0:
                pts_w += 6.0
            elif weak_total_norm == 1 and phys_sn.w4_count == 1:
                pts_w += 10.0
            elif weak_total_norm >= 5:
                pts_w *= 0.85
            # Cap so walls align cleanly with OU/UU benchmarks without over-inflating offensive tanks.
            singles_wall_pts = min(38.0, pts_w)

    # In 2v2 Doubles, lopsided glass walls (5-25 Def physical glass OR <=55 SpD special glass
    # without redirection/Fake Out/Wide Guard) get double-targeted cleanly, AND passive 0-pressure
    # Singles walls without a real 2v2 disruption engine get ignored while their partner is KO'd.
    has_real_2v2_tool = (
        has_doubles_partner_engine
        or ab in (
            "ABILITY_INTIMIDATE", "ABILITY_STORM_DRAIN", "ABILITY_LIGHTNING_ROD",
            "ABILITY_DROUGHT", "ABILITY_DRIZZLE", "ABILITY_SAND_STREAM", "ABILITY_SNOW_WARNING",
            "ABILITY_ELECTRIC_SURGE", "ABILITY_GRASSY_SURGE", "ABILITY_PSYCHIC_SURGE", "ABILITY_MISTY_SURGE",
            "ABILITY_ARMOR_TAIL", "ABILITY_DAZZLING", "ABILITY_QUEENLY_MAJESTY",
            "ABILITY_COMPETITIVE", "ABILITY_DEFIANT", "ABILITY_TABLETS_OF_RUIN", "ABILITY_VESSEL_OF_RUIN",
            "ABILITY_SWORD_OF_RUIN", "ABILITY_BEADS_OF_RUIN", "ABILITY_MAGIC_BOUNCE",
        )
        or bool(pool & {
            "MOVE_FOLLOW_ME", "MOVE_RAGE_POWDER", "MOVE_FAKE_OUT", "MOVE_TRICK_ROOM",
            "MOVE_TAILWIND", "MOVE_WIDE_GUARD", "MOVE_SPORE", "MOVE_DARK_VOID",
            "MOVE_INSTRUCT", "MOVE_DECORATE", "MOVE_POLLEN_PUFF", "MOVE_PARTING_SHOT",
            "MOVE_SNARL", "MOVE_ICY_WIND", "MOVE_ELECTROWEB", "MOVE_COACHING",
            "MOVE_PERISH_SONG", "MOVE_ALLY_SWITCH", "MOVE_AFTER_YOU",
        })
    )
    dbl_phys_glass_tax = 0.0
    if df <= 25 and phys_dn.spec_dur > 2.5 * phys_dn.phys_dur:
        dbl_phys_glass_tax = -42.0
    elif (
        not rec.is_mega
        and not rec.is_restricted_legendary
        and spd <= 55
        and phys_dn.phys_dur > 2.2 * phys_dn.spec_dur
        and not bool(pool & {"MOVE_FAKE_OUT", "MOVE_WIDE_GUARD", "MOVE_FOLLOW_ME", "MOVE_RAGE_POWDER"})
        and phys_dn.off_index < 32000.0
    ):
        dbl_phys_glass_tax = -22.0
    dbl_passive_wall_tax = 0.0
    if (
        not rec.is_mega
        and not rec.is_restricted_legendary
        and not rec.can_evolve
        and phys_dn.off_index < 25000.0
        and phys_dn.rel_dur >= 20500.0
        and not has_real_2v2_tool
    ):
        dbl_passive_wall_tax = -20.0

    # True defensive-fortress Mega upgrade: a Mega that dramatically upgrades defensive typing
    # over its base form (e.g. Thick Fat erasing Fire/Ice weaknesses on Grass/Poison, or Filter
    # Steel) while achieving 28k+ Lv50 durability and reliable recovery earns its 1-Mega slot.
    mega_def_fortress_bonus = 0.0
    if rec.is_mega and not rec.is_restricted_legendary and mega_base_rec is not None:
        base_def_n = compute_defensive_type_score(
            mega_base_rec.types, tuple(_candidate_abilities(mega_base_rec)), inverse=False
        )
        if def_norm - base_def_n >= 8.5 and phys_sn.rel_dur >= 28000.0:
            mega_def_fortress_bonus = 28.0 if has_recovery_pool else 10.0

    score_s = core_s + def_norm + slow_type_tax + off_norm + ab_s + b_s + ab_mv_s + phys_s_pts + out_tax_s + sd_s + ch_s + mega_sr_tax_s + mega_def_fortress_bonus + singles_wall_pts
    score_d = core_d + (def_norm + slow_type_tax) * 0.9 + off_norm + ab_d + b_d + ab_mv_d + phys_d_pts + out_tax_d + eff_sd_d + ch_d + dbl_phys_glass_tax + dbl_passive_wall_tax + mega_def_fortress_bonus

    inv_delta_s = (def_inv - def_norm) * 0.85 + (off_inv - off_norm) * 1.15 + inv_extra + phys_si_delta * 0.5
    inv_delta_d = (def_inv - def_norm) * 0.78 + (off_inv - off_norm) * 1.10 + inv_extra + phys_di_delta * 0.5

    s_base = _map_bp(score_s, SCORE_BP_SINGLES)
    d_base = _map_bp(score_d, SCORE_BP_DOUBLES)
    s_inv = _map_bp(score_s + inv_delta_s, SCORE_BP_SINGLES)
    d_inv = _map_bp(score_d + inv_delta_d, SCORE_BP_DOUBLES)

    # Returns all four mapped base costs, continuous scores, combat-form stats, and 4-context physics for `ab`.
    return s_base, d_base, s_inv, d_inv, score_s, score_d, eff_stats, phys_4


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
    "ABILITY_DROUGHT", "ABILITY_DRIZZLE",
    "ABILITY_SNOW_WARNING", "ABILITY_ELECTRIC_SURGE", "ABILITY_GRASSY_SURGE",
    "ABILITY_PSYCHIC_SURGE", "ABILITY_MISTY_SURGE", "ABILITY_PRANKSTER",
    "ABILITY_FRIEND_GUARD", "ABILITY_GALE_WINGS", "ABILITY_INTIMIDATE",
    "ABILITY_CONTRARY", "ABILITY_SPEED_BOOST", "ABILITY_COMPOUND_EYES",
})
_META_DOUBLES_SUPPORT_ABS: frozenset[str] = frozenset({
    "ABILITY_FRIEND_GUARD", "ABILITY_DROUGHT", "ABILITY_DRIZZLE",
    "ABILITY_SNOW_WARNING", "ABILITY_ELECTRIC_SURGE", "ABILITY_GRASSY_SURGE",
    "ABILITY_PSYCHIC_SURGE", "ABILITY_MISTY_SURGE", "ABILITY_INTIMIDATE",
    "ABILITY_ARMOR_TAIL", "ABILITY_DAZZLING", "ABILITY_QUEENLY_MAJESTY",
})
_ALREADY_GIMMICK_OR_BOSS_FORMS: frozenset[str] = frozenset({
    "SPECIES_ETERNATUS_ETERNAMAX",
    "SPECIES_TERAPAGOS_STELLAR",
    "SPECIES_OGERPON_TEAL_TERA",
    "SPECIES_OGERPON_WELLSPRING_TERA",
    "SPECIES_OGERPON_HEARTHFLAME_TERA",
    "SPECIES_OGERPON_CORNERSTONE_TERA",
})
_MEGA_ANTI_PRIORITY_ABS: frozenset[str] = frozenset({
    "ABILITY_PSYCHIC_SURGE", "ABILITY_ARMOR_TAIL", "ABILITY_DAZZLING",
    "ABILITY_QUEENLY_MAJESTY",
})
_MEGA_SPEED_EXEMPT_ABS: frozenset[str] = frozenset({
    "ABILITY_SWIFT_SWIM", "ABILITY_CHLOROPHYLL", "ABILITY_SAND_RUSH",
    "ABILITY_SLUSH_RUSH", "ABILITY_SURGE_SURFER", "ABILITY_SPEED_BOOST",
    "ABILITY_UNBURDEN", "ABILITY_PROTOSYNTHESIS", "ABILITY_QUARK_DRIVE",
    "ABILITY_PRANKSTER", "ABILITY_GALE_WINGS", "ABILITY_INTIMIDATE",
    "ABILITY_IMPOSTER", "ABILITY_HUGE_POWER", "ABILITY_PURE_POWER",
    "ABILITY_GORILLA_TACTICS", "ABILITY_DISGUISE",
    "ABILITY_DROUGHT", "ABILITY_DRIZZLE", "ABILITY_SNOW_WARNING",
    "ABILITY_SAND_STREAM", "ABILITY_PSYCHIC_SURGE", "ABILITY_ARMOR_TAIL",
    "ABILITY_DAZZLING", "ABILITY_QUEENLY_MAJESTY",
})
_Z_WALL_EXEMPT_OFF_ABS: frozenset[str] = frozenset({
    "ABILITY_STRONG_JAW", "ABILITY_SAND_RUSH", "ABILITY_SLUSH_RUSH",
    "ABILITY_SWIFT_SWIM", "ABILITY_CHLOROPHYLL", "ABILITY_HUGE_POWER",
    "ABILITY_PURE_POWER", "ABILITY_GORILLA_TACTICS",
})
_MEGA_RESTR_EXEMPT_ABS: frozenset[str] = frozenset({
    "ABILITY_DROUGHT", "ABILITY_DRIZZLE", "ABILITY_HADRON_ENGINE",
    "ABILITY_ORICHALCUM_PULSE", "ABILITY_INTREPID_SWORD", "ABILITY_DAUNTLESS_SHIELD",
    "ABILITY_SHADOW_SHIELD", "ABILITY_MULTISCALE", "ABILITY_REGENERATOR",
    "ABILITY_AS_ONE_SHADOW_RIDER", "ABILITY_AS_ONE_ICE_RIDER",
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
    ceiling: int,
    ab_rows: list[tuple[str, tuple[int, int, int, int], tuple[int, int, int, int, int, int]]],
    mf: dict[str, bool],
    is_doubles: bool,
    is_inverse: bool,
) -> int:
    """Compute Mega-metagame delta for one exact (format, inverse) battle context.

    Mega, Primal, and Ultra Burst forms are scored and listed as standalone species
    entries (and billed directly when holding their Mega Stone / Orb / Ultra-Z).
    Base forms therefore do NOT inherit their Mega form's rank; instead, every
    non-Mega species is evaluated on its own performance with regular held items
    inside a Mega-Evolution metagame:
      - Positive (+1..+2): Mega-team weather/Sun/Rain enablers, Imposter Ditto,
        anti-Fake-Out/priority checks, contact punishers, and bulky Intimidate pivots.
      - Negative (-1..-2): passive defensive walls overwhelmed by Mega wallbreakers
        and Shadow Tag, plus frail speed-crept mid-tiers below the 110-151 Mega tier.

    Args:
      rec: Species record being evaluated.
      ctx_idx: Active context index (0=S_NORM, 1=D_NORM, 2=S_INV, 3=D_INV).
      ref_base: Species base cost in ctx_idx.
      auto_ref_best: Best auto-scored single-ability base cost in ctx_idx.
      ceiling: Species maximum allowed quarter cost for non-Mega meta adjustments.
      ab_rows: Per-ability (ability, 4-context bases, combat stats) tuples from Step 5.
      mf: Pure move-based flags from _compute_movepool_scores.
      is_doubles: True for Doubles, False for Singles.
      is_inverse: True for Inverse Battle, False for Normal Battle.
    Returns:
      Signed Mega-metagame delta in [-2..+2] for ctx_idx.
    """
    is_already_gimmick_form = (
        rec.is_mega
        or rec.is_primal
        or rec.is_ultra_burst
        or rec.is_gigantamax
        or rec.symbol in _ALREADY_GIMMICK_OR_BOSS_FORMS
    )
    if is_already_gimmick_form or ref_base < 9:
        return 0

    best_mega_tot = -999
    for ab, ab_bases, estats in ab_rows:
        ab_ref = max(COST_MIN, ref_base - (auto_ref_best - ab_bases[ctx_idx]))
        ehp, _, edf, _, espd, espe = estats
        _, _, item_free_atk, item_free_spa = _effective_gimmick_offense(rec, ab, estats)
        peak_off = max(item_free_atk, item_free_spa)

        eff_bulk = 0.5 * ehp * (edf + espd)
        if "TYPE_ROCK" in rec.types and ab == "ABILITY_SAND_STREAM":
            eff_bulk = 0.5 * ehp * (edf + espd * 1.45)
        elif "TYPE_ICE" in rec.types and ab == "ABILITY_SNOW_WARNING":
            eff_bulk = 0.5 * ehp * (edf * 1.45 + espd)
        if rec.can_evolve:
            eff_bulk *= 1.38
        wall_bulk = max(eff_bulk, float(ehp * edf), float(ehp * espd))
        has_wall_body = (wall_bulk >= 7000.0) or (max(edf, espd) >= 130 and ehp >= 20)
        is_doubles_team_support = is_doubles and (
            ab in _META_DOUBLES_SUPPORT_ABS
            or mf["has_rage_powder"]
            or mf["has_follow_me"]
            or (ab == "ABILITY_PRANKSTER" and mf["has_tailwind"])
        )

        delta = 0

        # 1) Positive Mega-meta risers (with regular held items).
        if ab == "ABILITY_IMPOSTER":
            # Choice Scarf Imposter Ditto copies 600-780 BST Mega sweepers.
            delta = 1 if is_doubles else 2
        elif not rec.is_restricted_legendary:
            if ab == "ABILITY_DRIZZLE" and not is_inverse and ab_ref >= 13:
                # Rain setters enable Mega Swampert under Normal Mega rules.
                delta = 1
            elif ab == "ABILITY_DROUGHT" and is_doubles and not is_inverse and ab_ref >= 13:
                # Sun setters amplify Mega Charizard Y / Mega Houndoom / Chlorophyll cores.
                delta = 1
            elif ab == "ABILITY_CHLOROPHYLL" and is_doubles and not is_inverse and peak_off >= 90 and ab_ref >= 12:
                # Chlorophyll sweepers thrive beside Drought Mega Charizard Y.
                delta = 1
            elif ab in _MEGA_ANTI_PRIORITY_ABS and ab_ref >= 13:
                if is_doubles or (ab == "ABILITY_PSYCHIC_SURGE" and peak_off >= 115):
                    delta = 1
            elif ab in ("ABILITY_ROUGH_SKIN", "ABILITY_IRON_BARBS") and not is_doubles and not is_inverse and wall_bulk >= 8500.0 and ab_ref >= 18:
                # Rocky Helmet contact punishers check Parental Bond Mega Kangaskhan & physical contact Megas.
                delta = 1
            elif (
                ab == "ABILITY_INTIMIDATE"
                and 15 <= ab_ref <= 22
                and eff_bulk >= 7200.0
                and (is_doubles or peak_off >= 115 or mf["has_recovery"])
            ):
                delta = 1

        if delta > 0:
            delta = min(delta, max(0, ceiling - ab_ref))

        # 2) Negative Mega-meta pressure when gaining no Mega-meta advantage.
        if delta == 0 and ab_ref >= 10:
            is_evo_exempt = rec.can_evolve and rec.symbol not in ("SPECIES_CHANSEY", "SPECIES_CORSOLA_GALAR", "SPECIES_WYNAUT")
            if rec.is_restricted_legendary:
                # Non-Mega 670-680 Restricted attackers without top speed (>=135) or weather/defensive shield
                # face heavier competition from Mega Rayquaza, Primal Groudon/Kyogre, and Mega Mewtwo X/Y.
                if peak_off < 160 and espe < 135 and ab not in _MEGA_RESTR_EXEMPT_ABS:
                    delta = -1
            elif not is_evo_exempt:
                if (
                    has_wall_body
                    and peak_off <= 75
                    and espe <= 85
                    and (mf["has_recovery"] or mf["has_fixed_or_counter"] or mf["has_phaze"])
                    and not is_doubles_team_support
                ):
                    # Ultra-passive stall walls get broken by 145-190 offense Megas and Shadow Tag Mega Gengar.
                    delta = -1 if is_doubles else -2
                elif (
                    not is_doubles
                    and has_wall_body
                    and wall_bulk >= 8500.0
                    and peak_off <= 95
                    and espe <= 75
                    and (mf["has_recovery"] or mf["has_phaze"])
                    and not mf["has_setup"]
                    and ab != "ABILITY_UNAWARE"
                ):
                    # Static Singles walls lose reliability against Mega wallbreakers.
                    delta = -1
                elif (
                    10 <= ab_ref <= 19
                    and not has_wall_body
                    and peak_off >= 90
                    and eff_bulk < 7200.0
                    and 70 <= espe <= 108
                    and ab not in _MEGA_SPEED_EXEMPT_ABS
                    and not mf["has_fake_out"]
                    and not mf["has_trick_room"]
                    and not mf["has_extreme_speed"]
                    and not is_doubles_team_support
                ):
                    # Frail mid-tier attackers sitting right under the crowded 110-151 Mega Speed tier.
                    delta = -1

        cand_tot = max(COST_MIN, ab_ref + delta)
        if cand_tot > best_mega_tot:
            best_mega_tot = cand_tot

    return best_mega_tot - ref_base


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
    phys: CombatPhysics | None = None,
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
        or ("TYPE_ROCK" in rec.types and ab == "ABILITY_SAND_STREAM" and has_wp_weaknesses and peak_off >= 100 and eff_bulk >= 9000)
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
    elif ab in ("ABILITY_TRUANT", "ABILITY_SLOW_START") and not is_doubles:
        # In 1v1 Singles, Truant and Slow Start cannot be suppressed by a partner during Dynamax.
        pts = 1.0 if peak_off >= 110 else 0.0
    else:
        # In 2v2 Doubles, Neutralizing Gas / Skill Swap suppresses Slow Start & Truant while Dynamaxed,
        # turning 670-BST bodies into premier 2x-HP Max Strike / Max Knuckle sweepers (VGC champion combo).
        if is_doubles and ab in ("ABILITY_SLOW_START", "ABILITY_TRUANT") and peak_off >= 130 and eff_bulk >= 10000.0:
            pts += 3.6 if ab == "ABILITY_SLOW_START" else 3.2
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
        if "TYPE_ROCK" in rec.types and ab == "ABILITY_SAND_STREAM" and has_wp_weaknesses and peak_off >= 100 and eff_bulk >= 9000:
            wp_pts = max(wp_pts, (2.0 if is_doubles else 1.8) * (0.75 if inv_weak_overload else 1.0))
        if ab in _WP_TRIGGER_ABS and peak_off >= 90:
            wp_pts = max(wp_pts, 1.9 if is_doubles else 1.6)
        if is_phys_justified:
            # Beat Up + Justified Turn-1 +4 Atk is a Doubles-only self-proc strategy.
            wp_pts = max(wp_pts, 2.3 if is_doubles else 0.5)
        if ab in _STAT_PROTECT_ABS and has_wp_weaknesses and peak_off >= 100 and (eff_bulk >= 8000 or espe >= 110):
            wp_pts = max(wp_pts, (1.9 if is_doubles else 1.6) * (0.75 if inv_weak_overload else 1.0))
        if eff_bulk >= 9200 and peak_off >= 100 and has_wp_weaknesses and not is_passive_wall:
            bulky_wp = (1.3 if is_doubles else 1.1) if (eff_bulk >= 10500 and peak_off >= 115) else (1.0 if is_doubles else 0.8)
            if inv_weak_overload:
                bulky_wp *= 0.55
            add_wp = (0.6 if is_doubles else 0.5) * (0.6 if inv_weak_overload else 1.0)
            wp_pts = wp_pts + add_wp if wp_pts > 0.0 else bulky_wp
        pts += wp_pts

        # 3) Held-Item Meta B — Life Orb (5% Dmax recoil / Magic Guard 0%) & Assault Vest bruisers.
        if ab == "ABILITY_MAGIC_GUARD" and peak_off >= 95:
            pts += 1.2 if is_doubles else 1.4
        if ab in _DMAX_SWEEPER_ABS and peak_off >= 95:
            pts += 1.1 if is_doubles else 1.2
        elif not is_elec_flying_dmax and peak_off >= 115 and espe >= 100 and (mf["has_setup"] or mf["has_flying_attack"]):
            pts += 0.5

        if (
            eff_bulk >= 9000
            and peak_off >= 105
            and not is_passive_wall
            and (mf["has_steel_or_ground_attack"] or ab in _DMAX_AV_ABS)
        ):
            pts += 0.6 if is_doubles else 0.5

        # 4) Anti-phazing / anti-Encore / anti-flinch setup resilience while Dynamaxed.
        if mf["has_setup"] and peak_off >= 105 and (eff_bulk >= 8500 or espe >= 95) and not is_passive_wall:
            pts += 0.4 if is_doubles else 0.5

        # 4b) Physics-driven Dynamax firepower & 2x-HP durability check:
        # reward genuine non-Hustle Max-Move firepower surges (low-acc/weak-STAB -> 130-150 BP 100% Max Moves)
        # and temper non-Hustle moves whose base firepower already exceeds Max Move conversion (Bolt Beak / Dragon Energy).
        if phys is not None and phys.off_index >= 24000.0 and not is_passive_wall:
            dmax_ratio = phys.dmax_off_index / max(phys.off_index, 1.0)
            if not is_physical_hustle and dmax_ratio >= 1.25 and phys.dmax_off_index >= 34000.0 and ab_ref >= 13:
                pts += min(1.0, (dmax_ratio - 1.20) * 2.2)
            elif dmax_ratio < 0.85 and not is_physical_hustle and rec.symbol not in HIGH_IMPACT_GMAX and not has_active_wp_ab:
                # Special moves losing their bonus under Dynamax (e.g. non-Hustle Bolt Beak/Fishious Rend/Dragon Energy)
                # get slightly moderated unless backed by Max Airstream or WP.
                pts = max(0.0, pts - 0.6)
            if pts >= 0.8 and (2.0 * phys.rel_dur) >= 48000.0 and phys.dmax_off_index >= 35000.0 and ab_ref >= 14:
                pts += 0.4

        if rec.symbol in HIGH_IMPACT_GMAX:
            # Dual-target G-Max chip/status/Aurora Veil hits both slots in Doubles.
            pts += 2.2 if is_doubles else 1.6
        if ehp <= 55 and not is_physical_hustle:
            pts *= 0.65
        if rec.can_evolve:
            pts *= 0.55
        if peak_off < 85 and not is_physical_hustle and ab not in ("ABILITY_SIMPLE", "ABILITY_STEAM_ENGINE"):
            pts = 0.0

        is_dmax_specialist = (
            is_physical_hustle
            or ("TYPE_FLYING" in rec.types and mf["has_flying_attack"])
            or (rec.symbol in HIGH_IMPACT_GMAX)
            or has_active_wp_ab
            or (is_doubles and ab in ("ABILITY_SLOW_START", "ABILITY_TRUANT") and peak_off >= 130 and eff_bulk >= 10000.0)
        )
        if ab_ref >= 24:
            pts = min(pts, 2.0)
        elif ab_ref >= 20:
            pts = min(pts, 4.0 if (is_doubles and ab in ("ABILITY_SLOW_START", "ABILITY_TRUANT")) else (3.0 if is_dmax_specialist else 2.4))
        elif ab_ref >= 15 and not is_dmax_specialist:
            pts = min(pts, 2.4)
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
        has_wall_body = (wall_bulk >= 7000.0) or (max(edf, espd) >= 130 and ehp >= 20)
        is_evo_exempt = rec.can_evolve and rec.symbol not in ("SPECIES_CHANSEY", "SPECIES_CORSOLA_GALAR", "SPECIES_WYNAUT")
        is_doubles_team_support = is_doubles and (mf["has_rage_powder"] or mf["has_follow_me"] or mf["has_trick_room"])

        if (
            not is_evo_exempt
            and has_wall_body
            and peak_off <= 75
            and espe <= 90
            and (mf["has_recovery"] or mf["has_fixed_or_counter"] or mf["has_phaze"])
            and not is_doubles_team_support
        ):
            # Passive defensive/stall walls get broken by 3-turn snowballing & Protect-piercing Max Moves.
            # Unaware holds up slightly better against Max Knuckle/WP boosts than Regenerator/generic walls.
            if ab == "ABILITY_UNAWARE":
                delta = 0 if (is_doubles and peak_off >= 75) else -1
            else:
                delta = -1 if is_doubles else -2
        elif is_singles_phazer:
            delta = -1
        elif (
            not is_doubles
            and not is_evo_exempt
            and has_wall_body
            and wall_bulk >= 8500.0
            and peak_off <= 100
            and espe <= 80
            and (mf["has_recovery"] or mf["has_phaze"])
            and not mf["has_setup"]
            and not (ab == "ABILITY_UNAWARE" and peak_off >= 85)
        ):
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
    phys: CombatPhysics | None = None,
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

    if ab in ("ABILITY_TRUANT", "ABILITY_SLOW_START") and not is_doubles:
        # In 1v1 Singles, demerit abilities persist through Terastallization; type flip helps modestly.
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

        # 3b) First-principles physics Terastallization lift:
        # Offensive 2.0x STAB gain on high-firepower single-type nukes (Dragon's Maw, Water Bubble, Bolt Beak, etc.)
        # plus Defensive Tera relative-durability jump when shedding severe weaknesses under Normal or Inverse.
        if phys is not None:
            if phys.stab_off_index >= 34000.0 and ab_ref >= 14:
                tera_off_add = min(1.2, (phys.stab_off_index - 32000.0) / 18000.0)
                pts += tera_off_add
                if phys.stab_off_index >= 38000.0:
                    has_sig_tera = True
            tera_dur_ratio = phys.tera_def_dur / max(phys.rel_dur, 1.0)
            if phys.raw_dur >= 18500.0 and tera_dur_ratio >= 1.38 and ab_ref >= 14 and (phys.off_index >= 26000.0 or mf["has_tera_setup"] or mf["has_recovery"]):
                pts += min(0.9, (tera_dur_ratio - 1.30) * 1.4)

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
        and ab not in ("ABILITY_TRUANT", "ABILITY_SLOW_START")
    ):
        wall_bulk = max(eff_bulk, float(ehp * edf), float(ehp * espd))
        has_wall_body = (wall_bulk >= 7000.0) or (max(edf, espd) >= 130 and ehp >= 20)
        is_evo_exempt = rec.can_evolve and rec.symbol not in ("SPECIES_CHANSEY", "SPECIES_CORSOLA_GALAR", "SPECIES_WYNAUT")
        is_doubles_team_support = is_doubles and (
            ab in _META_DOUBLES_SUPPORT_ABS
            or mf["has_rage_powder"]
            or mf["has_follow_me"]
            or mf["has_trick_room"]
            or (ab == "ABILITY_PRANKSTER" and mf["has_tailwind"])
        )
        if not is_evo_exempt:
            # Choice-locked Gorilla Tactics STAB gets reversed into setup bait by defensive Tera in Normal Battle.
            if ab == "ABILITY_GORILLA_TACTICS":
                if not is_doubles and not is_inverse:
                    delta = -1
            # Tera Ghost escaping Shadow Tag / Arena Trap applies in Normal Battle (Ghost is unviable in Inverse).
            elif not is_inverse and ab in ("ABILITY_SHADOW_TAG", "ABILITY_ARENA_TRAP"):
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
                elif (
                    has_wall_body
                    and peak_off <= 75
                    and espe <= 75
                    and (mf["has_recovery"] or mf["has_phaze"] or mf["has_fixed_or_counter"])
                    and not has_sig_tera
                    and not is_doubles_team_support
                    and ab not in _TERA_DEF_CORE_ABS
                    and ab not in _TERA_IMMUNITY_TIER1
                    and ab != "ABILITY_PURIFYING_SALT"
                ):
                    # Rigid ultra-passive walls (e.g. Toxapex, Alomomola, Umbreon) let setup foes Tera out of checks.
                    if not is_doubles or peak_off <= 70:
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
    ehp, eatk, edf, espa, espd, espe = estats
    ab_atk, ab_spa, item_free_atk, item_free_spa = _effective_gimmick_offense(rec, ab, estats)
    is_physical_hustle = (ab == "ABILITY_HUSTLE" and eatk >= 70 and eatk >= espa - 5)

    eff_bulk = 0.5 * ehp * (edf + espd)
    if "TYPE_ROCK" in rec.types and ab == "ABILITY_SAND_STREAM":
        eff_bulk = 0.5 * ehp * (edf + espd * 1.45)
    elif "TYPE_ICE" in rec.types and ab == "ABILITY_SNOW_WARNING":
        eff_bulk = 0.5 * ehp * (edf * 1.45 + espd)
    if rec.can_evolve:
        eff_bulk *= 1.38
    wall_bulk = max(eff_bulk, float(ehp * edf), float(ehp * espd))
    has_wall_body = (wall_bulk >= 7000.0) or (max(edf, espd) >= 130 and ehp >= 20)

    z_status_pts = 0.0
    z_off_pts = 0.0
    z_ab_pts = 0.0

    if ab in ("ABILITY_TRUANT", "ABILITY_SLOW_START") and not is_doubles:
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
            (rec.symbol.startswith("SPECIES_PIKACHU") and rec.symbol not in _NO_LIGHT_BALL_PIKACHU)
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

    # 4) Signed negative Z-Move metagame pressure when holding a Z-Crystal adds no role:
    # passive defensive/stall walls get lured and broken by 175-200 BP Z-Nukes, Z-Setup sweepers,
    # and 25% Protect-piercing Z-Moves across both Normal and Inverse contexts.
    if (
        delta == 0
        and ab_ref >= 10
        and ab not in ("ABILITY_TRUANT", "ABILITY_SLOW_START")
    ):
        is_evo_exempt = rec.can_evolve and rec.symbol not in ("SPECIES_CHANSEY", "SPECIES_CORSOLA_GALAR", "SPECIES_WYNAUT")
        is_doubles_team_support = is_doubles and (
            ab in _META_DOUBLES_SUPPORT_ABS
            or mf["has_rage_powder"]
            or mf["has_follow_me"]
            or (ab == "ABILITY_PRANKSTER" and mf["has_tailwind"])
        )
        if not is_evo_exempt and not is_doubles_team_support and ab not in _Z_WALL_EXEMPT_OFF_ABS:
            peak_item_free = max(item_free_atk, item_free_spa)
            if (
                has_wall_body
                and peak_item_free <= 75
                and espe <= 85
                and (mf["has_recovery"] or mf["has_fixed_or_counter"] or mf["has_phaze"])
            ):
                # Ultra-passive walls (e.g. Toxapex, Blissey, Chansey, Alomomola, Clodsire, Umbreon)
                # cannot meaningfully abuse Z-Crystals and crumble to coverage Z-Nukes / Z-Setup lures.
                delta = -1 if is_doubles else -2
            elif (
                has_wall_body
                and wall_bulk >= 8500.0
                and peak_item_free <= 100
                and espe <= 85
                and (mf["has_recovery"] or mf["has_phaze"])
                and not mf["has_setup"]
            ):
                # Static defensive walls lose safety to Z-lures and Protect-piercing chip.
                if not is_doubles or (peak_item_free <= 80 and not mf["has_trick_room"]):
                    delta = -1

    # Returns total Z-Move cost anchored on this single ability's own context base.
    return max(COST_MIN, ab_ref + delta)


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
    z_effects_by_kind, move_infos = _parse_moves_info(cpp, repo_root, str_defs)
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
    form_special_moves: dict[str, set[str]] = {}
    move_editor_path = repo_root / "src" / "custom_move_editor.c"
    if move_editor_path.is_file():
        me_text = move_editor_path.read_text(encoding="utf-8")
        me_match = re.search(r"sCustomFormSpecialMoves\[\]\s*=\s*\{(.*?)\};", me_text, re.DOTALL)
        if me_match:
            for sp_sym, mv_sym in re.findall(r"\{\s*(SPECIES_[A-Z0-9_]+)\s*,\s*(MOVE_[A-Z0-9_]+)\s*\}", me_match.group(1)):
                if mv_sym in move_order:
                    form_special_moves.setdefault(sp_sym, set()).add(mv_sym)

    excluded_ids, cosmetic_base_by_variant = identify_excluded_and_cosmetic_bases(
        records, battle_only_targets, alias_map
    )

    # Step 5: Compute the 4 base rule costs (S_BASE, D_BASE, S_INV, D_INV) for all 1,571 species
    # by evaluating each candidate ability slot independently and taking the highest-scoring slot.
    base_costs: dict[int, list[int]] = {}
    auto_scores: dict[int, float] = {}
    move_flags_by_id: dict[int, dict[str, bool]] = {}
    per_ab_base: dict[int, list[tuple[str, tuple[int, int, int, int], tuple[int, int, int, int, int, int]]]] = {}
    per_ab_phys: dict[int, dict[str, tuple[CombatPhysics, CombatPhysics, CombatPhysics, CombatPhysics]]] = {}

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
        if rec.symbol in form_special_moves:
            pool.update(form_special_moves[rec.symbol])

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
        sd_d_raw = 0.0
        if sd_ent:
            t_lbl = sd_ent.get("tier")
            ndt_lbl = sd_ent.get("natDexTier")
            dt_lbl = sd_ent.get("doublesTier")
            if t_lbl in SD_SINGLES_BONUS:
                sd_s = SD_SINGLES_BONUS[t_lbl]
            elif t_lbl in ("NFE", "LC") or (t_lbl == "Illegal" and ndt_lbl in ("NFE", "LC")):
                # Untiered pre-evolutions (NFE/LC) lack a Smogon Singles tier entry; anchor them below
                # ZUBL (-44) so regular pre-evos (e.g. Lairon, Metang, Raboot) never leapfrog their
                # evolutions via a free 0.0 Showdown baseline while strong Eviolite users still earn C-band.
                sd_s = -44.0
            elif ndt_lbl == "RU" and t_lbl == "Illegal":
                # National Dex has no tiers below RU, so ND=RU aggregates RU/NU/PU/ZU Dexited species.
                # Classic Megas in ND=RU still compete in Mega-heavy NatDex OU (-16), while regular
                # Dexited species have mean stats matching SV ZU and anchor at -34 so filler drops cleanly.
                sd_s = -16.0 if rec.is_mega else -34.0
            elif rec.is_mega and t_lbl == "Illegal" and ndt_lbl is None and not rec.is_restricted_legendary:
                # Legends Z-A Megas have no NatDex tier yet; do NOT blindly inherit their base form's
                # OU/Uber tier (since Mega Evolution can lose key abilities/Speed/items). Anchor them
                # cleanly at -16 beside Classic ND=RU Megas so their own stats, real ROM ability, and
                # Mega-slot value determine their rank.
                sd_s = -16.0
            elif ndt_lbl in SD_SINGLES_BONUS:
                sd_s = SD_SINGLES_BONUS[ndt_lbl] * 0.92
            if dt_lbl in SD_DOUBLES_BONUS:
                sd_d_raw = SD_DOUBLES_BONUS[dt_lbl]
                sd_d = sd_d_raw
                if dt_lbl == "(DUU)" and t_lbl in ("ZU", "ZUBL", "PU", "PUBL", "NU"):
                    # (DUU) is an untiered catch-all in Doubles; avoid giving ZU/PU mons an artificial Doubles bump
                    # unless they carry a real 2v2 Doubles partner-combo engine (handled per ability).
                    sd_d = min(sd_d, SD_SINGLES_BONUS[t_lbl] * 0.78)
                elif dt_lbl == "(DUU)" and t_lbl in ("NFE", "LC"):
                    sd_d = min(sd_d, -34.0)
            elif dt_lbl in ("NFE", "LC") or t_lbl in ("NFE", "LC") or (t_lbl == "Illegal" and ndt_lbl in ("NFE", "LC")):
                sd_d = sd_d_raw = -34.0
            elif t_lbl in ("AG", "Uber") or ndt_lbl in ("AG", "Uber"):
                sd_d = sd_d_raw = 32.0
            elif ndt_lbl in ("OU", "(OU)"):
                sd_d = sd_d_raw = 20.0
            elif ndt_lbl == "RU" and t_lbl == "Illegal":
                # Align regular Dexited ND=RU species closer to SV ZU (-34) while keeping sd_d_raw=-26
                # for true 2v2 partner-combo engines (e.g. Defeatist Archeops) via has_doubles_partner_engine.
                if rec.is_mega:
                    sd_d = sd_d_raw = -14.0
                else:
                    sd_d = -34.0
                    sd_d_raw = -26.0
            elif rec.is_mega and t_lbl == "Illegal" and ndt_lbl is None and not rec.is_restricted_legendary:
                sd_d = sd_d_raw = -14.0

        mega_base_rec: SpeciesRecord | None = None
        if rec.is_mega and not rec.is_restricted_legendary:
            base_m_sym = re.sub(r"_MEGA(_[XYZ])?$", "", rec.symbol)
            mega_base_rec = by_sym.get(base_m_sym)
            if mega_base_rec is None and rec.nat_dex_symbol != "NATIONAL_DEX_NONE":
                for cand_r in records.values():
                    if (
                        cand_r.nat_dex_symbol == rec.nat_dex_symbol
                        and not cand_r.is_mega
                        and not cand_r.is_gigantamax
                        and not cand_r.is_primal
                    ):
                        mega_base_rec = cand_r
                        break

        ch_s, ch_d = champions_deltas.get(sid, (0.0, 0.0))

        # Score each candidate ability slot independently and take max per base axis.
        s_base = COST_MIN
        d_base = COST_MIN
        s_inv = COST_MIN
        d_inv = COST_MIN
        best_auto = -9999.0
        ab_rows: list[tuple[str, tuple[int, int, int, int], tuple[int, int, int, int, int, int]]] = []
        ab_phys_map: dict[str, tuple[CombatPhysics, CombatPhysics, CombatPhysics, CombatPhysics]] = {}
        for ab in _candidate_abilities(rec):
            sb_a, db_a, si_a, di_a, sc_s_a, sc_d_a, estats_a, phys_4_a = _eval_single_ability_base(
                rec, ab, target_rec, pool, move_infos, ability_ratings,
                m_s, m_d, sd_s, sd_d, sd_d_raw, ch_s, ch_d, off_norm, off_inv, inv_extra,
                mega_base_rec=mega_base_rec,
            )
            ab_rows.append((ab, (sb_a, db_a, si_a, di_a), estats_a))
            ab_phys_map[ab] = phys_4_a
            s_base = max(s_base, sb_a)
            d_base = max(d_base, db_a)
            s_inv = max(s_inv, si_a)
            d_inv = max(d_inv, di_a)
            best_auto = max(best_auto, sc_s_a, sc_d_a)

        auto_scores[sid] = best_auto
        per_ab_base[sid] = ab_rows
        per_ab_phys[sid] = ab_phys_map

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
        is_already_gimmick_form = (
            rec.is_mega
            or rec.is_primal
            or rec.is_ultra_burst
            or rec.is_gigantamax
            or rec.symbol in _ALREADY_GIMMICK_OR_BOSS_FORMS
        )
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

            # 1) Gen 6: Mega-metagame delta for this exact context (no Mega-form inheritance onto base).
            g_mega = _eval_context_g_mega(
                rec, ctx_idx, ref_base, auto_ref_best, ceiling, ab_rows,
                mf, is_doubles, is_inverse,
            )

            # 2) Gen 7: Z-Move delta for this exact context (signed: positive Z-Crystal fit vs negative Z-meta pressure).
            g_z = 0
            if not is_item_locked_form and (ref_base >= 9 or is_sig_omniboost):
                best_z_tot = -999
                for ab, ab_bases, estats in ab_rows:
                    ab_ref = max(COST_MIN, ref_base - (auto_ref_best - ab_bases[ctx_idx]))
                    cand_tot = _eval_single_ability_z(
                        rec, ab, ab_ref, ceiling, estats, mf, sig_z_pts,
                        is_sig_omniboost, is_restr, is_doubles, is_inverse,
                    )
                    if cand_tot > best_z_tot:
                        best_z_tot = cand_tot
                g_z = best_z_tot - ref_base

            # 3) Gen 8: Dynamax delta for this exact context.
            g_dmax = 0
            if not is_already_gimmick_form and not rec.is_dynamax_banned and ref_base >= 9:
                best_dmax_tot = -999
                for ab, ab_bases, estats in ab_rows:
                    ab_ref = max(COST_MIN, ref_base - (auto_ref_best - ab_bases[ctx_idx]))
                    ab_phys = per_ab_phys[sid][ab][ctx_idx]
                    cand_tot = _eval_single_ability_dmax(
                        rec, ab, ab_ref, ceiling, estats, mf, weak_2x, weak_4x,
                        is_doubles, is_inverse, ab_phys,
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
                    ab_phys = per_ab_phys[sid][ab][ctx_idx]
                    cand_tot = _eval_single_ability_tera(
                        rec, ab, ab_ref, ceiling, estats, mf, weak_2x, weak_4x,
                        is_doubles, is_inverse, ab_phys,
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

    # Anchor default cost_quarter to no-gimmick base ceiling max(S_BASE, D_BASE),
    # floored cleanly for battle-only Tera/switch-in target forms against their base forms.
    anchors_by_id: dict[int, int] = {}
    for sid in sorted(active_ids):
        sb, db, _, _ = base_costs[sid]
        anchors_by_id[sid] = max(sb, db)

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
        if not is_excluded:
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
    assert get_res("SPECIES_CLAMPERL").s_base == 9 and get_res("SPECIES_CLAMPERL").d_base == 8
    assert get_res("SPECIES_CLAMPERL").d_base < get_res("SPECIES_GOREBYSS").d_base
    assert get_res("SPECIES_CLAMPERL").d_base < get_res("SPECIES_HUNTAIL").d_base
    assert get_res("SPECIES_SHIINOTIC").s_base == 8 and get_res("SPECIES_SHIINOTIC").d_base == 10
    assert get_res("SPECIES_STOUTLAND").d_base <= 12
    assert get_res("SPECIES_MABOSSTIFF").d_base <= 12
    assert get_res("SPECIES_BOLTUND").d_base <= 10
    assert get_res("SPECIES_PYROAR").s_base <= 12
    assert get_res("SPECIES_TOGETIC").d_base <= 9
    for pre_sym in (
        "SPECIES_MORGREM", "SPECIES_LAIRON", "SPECIES_METANG", "SPECIES_RABOOT",
        "SPECIES_THWACKEY", "SPECIES_TORRACAT", "SPECIES_KADABRA",
        "SPECIES_GOTHORITA", "SPECIES_TINKATUFF",
    ):
        assert get_res(pre_sym).d_base <= 9, f"{pre_sym} inflated at D={get_res(pre_sym).d_base}"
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

    # Verify no-gimmick base anchor & calibrated meta fixes (Mewtwo, Sylveon, Ting-Lu, Ursaluna, Paradox, -ate).
    assert get_res("SPECIES_MEWTWO").cost_quarter == 27 and get_res("SPECIES_MEWTWO").tier == "SS-"
    assert get_res("SPECIES_MEWTWO").cost_quarter < get_res("SPECIES_MEWTWO_MEGA_X").cost_quarter
    assert get_res("SPECIES_MEWTWO_MEGA_X").cost_quarter < get_res("SPECIES_MEWTWO_MEGA_Y").cost_quarter
    # Base Mewtwo does NOT inherit Mega Mewtwo Y's rank; holding Mewtwonite Y resolves to Mega Mewtwo Y directly.
    assert ctx_cost("SPECIES_MEWTWO", False, False, NORM_GIMMICK_MEGA) == 26
    assert ctx_cost("SPECIES_MEWTWO", True, False, NORM_GIMMICK_MEGA) == 25
    assert ctx_cost("SPECIES_MEWTWO", False, False, NORM_GIMMICK_ALL) < get_res("SPECIES_MEWTWO_MEGA_Y").s_base
    assert get_res("SPECIES_MEWTWO_MEGA_Y").g_mega == 0 and get_res("SPECIES_MEWTWO_MEGA_Y").g_z == 0
    assert get_res("SPECIES_SYLVEON").s_base >= 18 and get_res("SPECIES_SYLVEON").d_base >= 19
    assert get_res("SPECIES_SYLVEON").cost_quarter > get_res("SPECIES_VAPOREON").cost_quarter
    assert get_res("SPECIES_SYLVEON").cost_quarter > get_res("SPECIES_ESPEON").cost_quarter
    assert get_res("SPECIES_TING_LU").s_base >= 25 and get_res("SPECIES_TING_LU").d_base >= 24
    assert get_res("SPECIES_URSALUNA_BLOODMOON").s_base >= get_res("SPECIES_URSALUNA").s_base + 3
    assert get_res("SPECIES_URSALUNA_BLOODMOON").d_base > get_res("SPECIES_URSALUNA").d_base
    assert get_res("SPECIES_IRON_CROWN").cost_quarter == 20
    assert get_res("SPECIES_IRON_BOULDER").cost_quarter == 18
    assert get_res("SPECIES_IRON_THORNS").cost_quarter == 15
    assert get_res("SPECIES_IRON_CROWN").g_dmax <= 2
    assert get_res("SPECIES_IRON_BOULDER").g_dmax <= 2
    assert get_res("SPECIES_IRON_THORNS").g_dmax <= 2
    assert get_res("SPECIES_GARDEVOIR_MEGA").s_base >= 20 and get_res("SPECIES_GARDEVOIR_MEGA").d_base >= 21 and not (get_res("SPECIES_GARDEVOIR_MEGA").flags & FLAG_HAS_OVERRIDE)
    assert get_res("SPECIES_PINSIR_MEGA").s_base >= 19 and not (get_res("SPECIES_PINSIR_MEGA").flags & FLAG_HAS_OVERRIDE)
    assert get_res("SPECIES_ALTARIA_MEGA").s_base >= 17 and not (get_res("SPECIES_ALTARIA_MEGA").flags & FLAG_HAS_OVERRIDE)
    assert get_res("SPECIES_TOXTRICITY_AMPED").s_base >= 14 and not (get_res("SPECIES_TOXTRICITY_AMPED").flags & FLAG_HAS_OVERRIDE)
    assert get_res("SPECIES_TOXTRICITY_LOW_KEY").s_base >= 13 and get_res("SPECIES_TOXTRICITY_LOW_KEY").d_base == get_res("SPECIES_TOXTRICITY_AMPED").d_base
    # Verify Wave 7/8 full-roster consistency: 1-Mega-slot opportunity cost (separating true Mega-slot
    # winners like Mega Venusaur / Mega Pyroar / Mega Scizor from speed/ability-regressing Megas like
    # Mega Darkrai / Mega Clefable / Mega Audino), low-tier rescue, Pyukumuku Singles stall, and Blissey S > D.
    assert get_res("SPECIES_VENUSAUR_MEGA").s_base >= 19 and get_res("SPECIES_PYROAR_MEGA").s_base >= 19 and get_res("SPECIES_PYROAR_MEGA").d_base >= 19
    assert get_res("SPECIES_SCIZOR_MEGA").s_base >= 20 and get_res("SPECIES_HEATRAN_MEGA").s_base >= 20
    assert get_res("SPECIES_DARKRAI_MEGA").cost_quarter <= 17 and get_res("SPECIES_DARKRAI_MEGA").cost_quarter < get_res("SPECIES_DARKRAI").cost_quarter
    assert get_res("SPECIES_CLEFABLE_MEGA").cost_quarter <= 15 and get_res("SPECIES_CLEFABLE_MEGA").cost_quarter < get_res("SPECIES_CLEFABLE").cost_quarter
    assert get_res("SPECIES_AUDINO_MEGA").cost_quarter <= 12 and get_res("SPECIES_SCEPTILE_MEGA").cost_quarter <= 15
    assert get_res("SPECIES_VENUSAUR_MEGA").cost_quarter > get_res("SPECIES_DARKRAI_MEGA").cost_quarter
    assert get_res("SPECIES_PYROAR_MEGA").cost_quarter > get_res("SPECIES_CLEFABLE_MEGA").cost_quarter
    assert get_res("SPECIES_APPLETUN").cost_quarter >= 10 and get_res("SPECIES_ABSOL").cost_quarter >= 10
    assert get_res("SPECIES_PACHIRISU").d_base >= 9 and get_res("SPECIES_PACHIRISU").d_base > get_res("SPECIES_PACHIRISU").s_base
    assert get_res("SPECIES_PYUKUMUKU").s_base == 11 and get_res("SPECIES_PYUKUMUKU").d_base == 5
    # Verify Wave 9 Singles defensive wall model & Doubles passive-wall separation.
    assert get_res("SPECIES_ALOMOMOLA").s_base >= 17 and get_res("SPECIES_ALOMOMOLA").s_base >= get_res("SPECIES_ALOMOMOLA").d_base + 4
    assert get_res("SPECIES_BLISSEY").s_base >= 17 and get_res("SPECIES_BLISSEY").s_base > get_res("SPECIES_BLISSEY").d_base
    assert get_res("SPECIES_SKARMORY").s_base >= 18 and get_res("SPECIES_SKARMORY").s_base >= get_res("SPECIES_SKARMORY").d_base + 4
    assert get_res("SPECIES_SLOWKING_GALAR").s_base >= 18 and get_res("SPECIES_SLOWKING").s_base >= 17 and get_res("SPECIES_SLOWBRO").s_base >= 16
    assert get_res("SPECIES_QUAGSIRE").s_base >= 14 and get_res("SPECIES_QUAGSIRE").s_base >= get_res("SPECIES_QUAGSIRE").d_base + 4
    assert get_res("SPECIES_UMBREON").s_base >= 15 and get_res("SPECIES_UMBREON").s_base > get_res("SPECIES_UMBREON").d_base
    assert get_res("SPECIES_GASTRODON_WEST").s_base >= 14 and get_res("SPECIES_MANTINE").s_base >= 13 and get_res("SPECIES_JELLICENT").s_base >= 14
    assert get_res("SPECIES_HAPPINY").s_base == 2 and get_res("SPECIES_HAPPINY").d_base == 4
    assert get_res("SPECIES_BLISSEY").s_base > get_res("SPECIES_BLISSEY").d_base
    assert get_res("SPECIES_TINKATON").s_base <= 17 and get_res("SPECIES_COPPERAJAH").s_base <= 15 and get_res("SPECIES_BRAVIARY").s_base <= 16
    assert get_res("SPECIES_CHARIZARD").cost_quarter == 13
    assert get_res("SPECIES_GARCHOMP").cost_quarter == 20
    assert get_res("SPECIES_SHEDINJA").cost_quarter == 10

    # Verify first-principles Lv50 combat-physics & 4-move-slot build ordering (zero species special-casing):
    # high firepower/speed/bulk combos (Dracozolt, Regidrago, Araquanid, Blastoise, Deoxys-Attack, Melmetal),
    # Iron Defense+Body Press / Sturdy+Metal Burst fortresses (Aggron, Regirock, Registeel), and
    # body-scaled Prankster supports (Volbeat/Illumise < Sableye < Klefki < Murkrow < Grimmsnarl/Whimsicott).
    assert get_res("SPECIES_AGGRON").cost_quarter > get_res("SPECIES_CHARIZARD").cost_quarter
    assert get_res("SPECIES_AGGRON").s_base >= 14 and get_res("SPECIES_AGGRON").d_base >= 13
    assert get_res("SPECIES_LAIRON").cost_quarter < get_res("SPECIES_AGGRON").cost_quarter
    assert get_res("SPECIES_METANG").cost_quarter <= 11
    assert get_res("SPECIES_URSARING").cost_quarter <= 15
    assert get_res("SPECIES_VOLBEAT").cost_quarter <= 9 and get_res("SPECIES_ILLUMISE").cost_quarter <= 9
    assert get_res("SPECIES_VOLBEAT").cost_quarter < get_res("SPECIES_CHARIZARD").cost_quarter
    assert get_res("SPECIES_VOLBEAT").cost_quarter < get_res("SPECIES_SABLEYE").cost_quarter
    assert get_res("SPECIES_REGIROCK").cost_quarter >= 15 and get_res("SPECIES_REGISTEEL").cost_quarter >= 16
    assert get_res("SPECIES_ENAMORUS_THERIAN").cost_quarter >= 16 and get_res("SPECIES_MAGNEZONE").cost_quarter >= 16
    assert get_res("SPECIES_MR_RIME").cost_quarter <= 12 and get_res("SPECIES_UNFEZANT").cost_quarter <= 12
    assert get_res("SPECIES_DRACOZOLT").cost_quarter >= 16 and get_res("SPECIES_DRACOZOLT").cost_quarter > get_res("SPECIES_RHYPERIOR").cost_quarter
    assert get_res("SPECIES_REGIDRAGO").cost_quarter >= 18 and get_res("SPECIES_REGIDRAGO").g_tera >= 3
    assert get_res("SPECIES_REGIELEKI").cost_quarter >= 17 and get_res("SPECIES_REGIELEKI").g_tera >= 4
    assert get_res("SPECIES_ARAQUANID").cost_quarter >= 16 and get_res("SPECIES_ARAQUANID").cost_quarter > get_res("SPECIES_RHYPERIOR").cost_quarter
    assert get_res("SPECIES_BLASTOISE").cost_quarter >= 16 and get_res("SPECIES_BLASTOISE").cost_quarter > get_res("SPECIES_CHARIZARD").cost_quarter
    assert 14 <= get_res("SPECIES_RHYPERIOR").cost_quarter <= 15
    assert 13 <= get_res("SPECIES_VIRIZION").cost_quarter <= 14
    assert get_res("SPECIES_EXEGGUTOR_ALOLA").cost_quarter <= 11
    assert get_res("SPECIES_DEOXYS_ATTACK").cost_quarter >= 24
    assert get_res("SPECIES_MELMETAL").cost_quarter >= 22
    assert get_res("SPECIES_BASCULEGION_M").cost_quarter >= 22
    assert get_res("SPECIES_IRON_TREADS").cost_quarter <= 22

    # Verify Doubles 2v2 partner-combo engines (Neutralizing Gas + Slow Start/Truant/Defeatist/Mycelium Might,
    # Instruct, Expanding Force, Gale Wings Tailwind, Costar) cleanly split Singles vs Doubles.
    assert get_res("SPECIES_REGIGIGAS").s_base <= 10 and get_res("SPECIES_REGIGIGAS").d_base >= 18
    assert ctx_cost("SPECIES_REGIGIGAS", True, False, NORM_GIMMICK_DYNAMAX) >= 23
    assert ctx_cost("SPECIES_REGIGIGAS", False, False, NORM_GIMMICK_DYNAMAX) <= 10
    assert get_res("SPECIES_SLAKING").s_base <= 11 and get_res("SPECIES_SLAKING").d_base >= 17
    assert ctx_cost("SPECIES_SLAKING", True, False, NORM_GIMMICK_DYNAMAX) >= 22
    assert get_res("SPECIES_ARCHEOPS").d_base >= 14 and get_res("SPECIES_ARCHEOPS").d_base >= get_res("SPECIES_ARCHEOPS").s_base + 3
    assert get_res("SPECIES_TOEDSCRUEL").d_base >= 14 and get_res("SPECIES_TOEDSCRUEL").d_base >= get_res("SPECIES_TOEDSCRUEL").s_base + 3
    assert get_res("SPECIES_ORANGURU").d_base >= 13 and get_res("SPECIES_ORANGURU").d_base >= get_res("SPECIES_ORANGURU").s_base + 4
    assert get_res("SPECIES_WEEZING_GALAR").d_base == 19 and get_res("SPECIES_WEEZING").d_base == 17
    assert get_res("SPECIES_ARMAROUGE").d_base >= 17 and get_res("SPECIES_TALONFLAME").d_base >= 14

    # Verify Hustle Dynamax generalizes beyond Durant to Dracozolt, Flapple, Squawkabilly, and Raticate
    # without cross-ability stacking (Dracozolt no longer stacks Hustle + Sand Rush; Lilligant-Hisui no longer stacks Hustle + Chlorophyll).
    assert ctx_cost("SPECIES_DURANT", False, False, NORM_GIMMICK_DYNAMAX) == 19
    assert get_res("SPECIES_DRACOZOLT").g_dmax == 4
    assert ctx_cost("SPECIES_DRACOZOLT", False, False, NORM_GIMMICK_DYNAMAX) == 20
    assert get_res("SPECIES_LILLIGANT_HISUI").g_dmax == 6
    assert ctx_cost("SPECIES_LILLIGANT_HISUI", False, False, NORM_GIMMICK_DYNAMAX) == 21
    assert ctx_cost("SPECIES_FLAPPLE", False, False, NORM_GIMMICK_DYNAMAX) >= 13
    assert ctx_cost("SPECIES_SQUAWKABILLY_GREEN", True, False, NORM_GIMMICK_DYNAMAX) >= 15
    assert ctx_cost("SPECIES_RATICATE", False, False, NORM_GIMMICK_DYNAMAX) >= 11

    # Verify independent per-ability max evaluation prevents cross-slot stacking and lets dominant abilities lead.
    assert get_res("SPECIES_SABLEYE").s_base >= 9 and get_res("SPECIES_SABLEYE").d_base >= 12
    assert get_res("SPECIES_KLEFKI").s_base >= 14 and get_res("SPECIES_KLEFKI").d_base >= 14
    assert get_res("SPECIES_CINDERACE").s_base >= 18 and get_res("SPECIES_CINDERACE").d_base >= 16
    assert get_res("SPECIES_NINETALES").s_base >= 13 and get_res("SPECIES_NINETALES").d_base >= 16
    assert get_res("SPECIES_GOTHITELLE").g_dmax == 0
    assert get_res("SPECIES_ARCANINE").g_dmax == 0
    assert get_res("SPECIES_THUNDURUS_INCARNATE").g_dmax >= 4

    # Verify Electric/Flying Dynamax generalizes beyond Kilowattrel to Zapdos, Thundurus, and Oricorio-Pom-Pom.
    assert ctx_cost("SPECIES_KILOWATTREL", True, False, NORM_GIMMICK_DYNAMAX) >= 19
    assert ctx_cost("SPECIES_ORICORIO_POM_POM", False, False, NORM_GIMMICK_DYNAMAX) >= 18
    # Togekiss legitimately selects Serene Grace (no Hustle mismatch on 50 Atk / 120 SpA) for 15 base + 4 Dmax = 19.
    assert get_res("SPECIES_TOGEKISS").d_base == 15
    assert ctx_cost("SPECIES_TOGEKISS", True, False, NORM_GIMMICK_DYNAMAX) >= 19

    # Verify ability battle-form linking and demerit abilities operate automatically.
    assert get_res("SPECIES_MINIOR_METEOR_RED").cost_quarter >= 14
    assert ctx_cost("SPECIES_MINIOR_METEOR_RED", False, False, NORM_GIMMICK_DYNAMAX) >= 17
    assert get_res("SPECIES_PALAFIN_ZERO").s_base >= 20
    assert get_res("SPECIES_AEGISLASH_SHIELD").s_base >= 18
    assert get_res("SPECIES_SLAKING").s_base <= 12
    assert get_res("SPECIES_REGIGIGAS").s_base <= 11
    assert get_res("SPECIES_ARCHEOPS").g_dmax >= 4
    assert get_res("SPECIES_DARMANITAN_GALAR_STANDARD").g_dmax == 0

    # Verify Dynamax held-item meta (Weakness Policy under 2x HP, Steam Engine, Clear Body,
    # Solid Rock, Multiscale, Life Orb, Assault Vest) and anti-phazing / fixed-damage regressions.
    # Coalossal's Steam Engine reaches 15 Singles and 22 Doubles.
    assert get_res("SPECIES_COALOSSAL").g_dmax >= 5
    assert ctx_cost("SPECIES_COALOSSAL", False, False, NORM_GIMMICK_DYNAMAX) == 15
    assert ctx_cost("SPECIES_COALOSSAL", True, False, NORM_GIMMICK_DYNAMAX) == 22
    assert get_res("SPECIES_TYRANITAR").g_dmax >= 3
    assert get_res("SPECIES_METAGROSS").g_dmax >= 3
    assert get_res("SPECIES_RHYPERIOR").g_dmax >= 4
    assert get_res("SPECIES_GLASTRIER").g_dmax >= 2
    assert get_res("SPECIES_LUGIA").g_dmax >= 2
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
    assert get_res("SPECIES_QUAGSIRE").g_tera >= 2
    assert get_res("SPECIES_CLODSIRE").g_tera >= 2
    assert get_res("SPECIES_DARMANITAN_GALAR_STANDARD").g_tera == -1
    assert get_res("SPECIES_DARMANITAN_GALAR_STANDARD").dg_tera == 0
    assert get_res("SPECIES_AMOONGUSS").g_tera == 0
    assert get_res("SPECIES_WHIMSICOTT").g_tera == 0
    assert get_res("SPECIES_SWAMPERT").g_tera <= 1
    assert get_res("SPECIES_PANGORO").g_tera <= 2
    assert get_res("SPECIES_WOBBUFFET").g_tera == -2
    assert get_res("SPECIES_DUGTRIO").g_tera == -2
    assert get_res("SPECIES_SMEARGLE").g_tera == -2
    assert get_res("SPECIES_GOTHITELLE").g_tera == -1
    assert get_res("SPECIES_SABLEYE").dg_tera == -1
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
    assert ctx_cost("SPECIES_DECIDUEYE", False, False, NORM_GIMMICK_Z) == 16
    assert ctx_cost("SPECIES_MIMIKYU_DISGUISED", False, False, NORM_GIMMICK_Z) == 23
    assert ctx_cost("SPECIES_XURKITREE", False, False, NORM_GIMMICK_Z) == 23
    assert ctx_cost("SPECIES_PORYGON_Z", False, False, NORM_GIMMICK_Z) == 21
    assert ctx_cost("SPECIES_KOMMO_O", False, False, NORM_GIMMICK_Z) == 23
    # Eevee base drops from E+ (6) to E- (4) under conservative pre-evo Eviolite scaling; Extreme Evoboost (+6) lifts it to 10.
    assert get_res("SPECIES_EEVEE").s_base == 4 and get_res("SPECIES_EEVEE").g_z == 6
    assert ctx_cost("SPECIES_EEVEE", False, False, NORM_GIMMICK_Z) == 10
    assert ctx_cost("SPECIES_VICTINI", False, False, NORM_GIMMICK_Z) == 20
    assert ctx_cost("SPECIES_MANAPHY", False, False, NORM_GIMMICK_Z) == 20
    assert ctx_cost("SPECIES_KYUREM_BLACK", False, False, NORM_GIMMICK_Z) == 33
    assert ctx_cost("SPECIES_AZUMARILL", False, False, NORM_GIMMICK_Z) == 21
    assert ctx_cost("SPECIES_TAPU_KOKO", False, False, NORM_GIMMICK_Z) == 24
    assert ctx_cost("SPECIES_DRAGAPULT", False, False, NORM_GIMMICK_Z) == 25
    assert ctx_cost("SPECIES_SERPERIOR", False, False, NORM_GIMMICK_Z) == 18
    assert ctx_cost("SPECIES_HAWLUCHA", False, False, NORM_GIMMICK_Z) == 19
    assert get_res("SPECIES_PIKACHU").g_z == 0
    assert get_res("SPECIES_MAROWAK_ALOLA").g_z == 0
    assert get_res("SPECIES_REGIELEKI").g_z >= 2
    assert get_res("SPECIES_ZERAORA").g_z >= 2

    # Verify meta-relative held-item-aware Mega evaluation (no Mega-form inheritance onto base forms):
    # standalone Mega/Primal/Ultra/Tera-only forms stay neutral (0) while base forms are scored on
    # regular held items inside a Mega metagame (Ditto/Pelipper/Tapu Lele/Garchomp/Ferrothorn rise;
    # passive walls like Toxapex/Blissey/Audino and speed-crept frail attackers drop).
    assert get_res("SPECIES_KANGASKHAN").g_mega == 0 and get_res("SPECIES_KANGASKHAN").dg_mega == 0
    assert get_res("SPECIES_KANGASKHAN_MEGA").s_base == 24 and get_res("SPECIES_KANGASKHAN_MEGA").d_base == 25
    assert get_res("SPECIES_KANGASKHAN_MEGA").s_inv == 27 and get_res("SPECIES_KANGASKHAN_MEGA").d_inv == 28
    assert get_res("SPECIES_KANGASKHAN_MEGA").g_mega == 0
    assert get_res("SPECIES_MAWILE").g_mega == 0 and get_res("SPECIES_MAWILE").dg_mega == 0
    assert get_res("SPECIES_MAWILE_MEGA").s_base == 22 and get_res("SPECIES_MAWILE_MEGA").d_base == 23
    assert get_res("SPECIES_MAWILE_MEGA").s_inv == 17 and get_res("SPECIES_MAWILE_MEGA").d_inv == 18
    assert get_res("SPECIES_CHARIZARD").g_mega == -1 and get_res("SPECIES_CHARIZARD").dg_mega == -1
    assert get_res("SPECIES_CHARIZARD_MEGA_X").s_base == 21 and get_res("SPECIES_CHARIZARD_MEGA_Y").s_base == 22
    assert get_res("SPECIES_CHARIZARD_MEGA_Y").d_base == 24
    assert ctx_cost("SPECIES_CHARIZARD", True, False, NORM_GIMMICK_MEGA | NORM_GIMMICK_DYNAMAX) == 19
    assert get_res("SPECIES_GENGAR").g_mega == 0 and get_res("SPECIES_GENGAR_MEGA").s_base == 26
    assert get_res("SPECIES_SABLEYE").g_mega == 0 and get_res("SPECIES_SABLEYE_MEGA").s_base == 20
    assert get_res("SPECIES_ZYGARDE_50_POWER_CONSTRUCT").g_mega == -1 and get_res("SPECIES_ZYGARDE_MEGA").s_base == 37
    assert get_res("SPECIES_GROUDON").g_mega == 0 and get_res("SPECIES_GROUDON_PRIMAL").d_base == 37
    assert get_res("SPECIES_MAGEARNA_ORIGINAL_MEGA").s_base == get_res("SPECIES_MAGEARNA_MEGA").s_base
    assert get_res("SPECIES_AUDINO").g_mega == -2 and get_res("SPECIES_AUDINO").dg_mega == -1
    assert get_res("SPECIES_CHARIZARD_GMAX").g_mega == 0
    assert get_res("SPECIES_ETERNATUS_ETERNAMAX").g_mega == 0
    assert get_res("SPECIES_TERAPAGOS_STELLAR").g_mega == 0 and get_res("SPECIES_TERAPAGOS_STELLAR").g_z == 0
    assert get_res("SPECIES_TERAPAGOS_STELLAR").g_dmax == 0 and get_res("SPECIES_TERAPAGOS_STELLAR").g_tera == 0
    # Meta-relative Mega risers (Imposter Ditto, Drizzle/Drought/Chlorophyll, Anti-Priority, Rocky Helmet).
    assert get_res("SPECIES_DITTO").g_mega == 2 and get_res("SPECIES_DITTO").dg_mega == 1
    assert get_res("SPECIES_DITTO").si_mega == 2 and get_res("SPECIES_DITTO").di_mega == 1
    assert get_res("SPECIES_PELIPPER").g_mega == 1 and get_res("SPECIES_PELIPPER").dg_mega == 1
    assert get_res("SPECIES_PELIPPER").si_mega == 0 and get_res("SPECIES_PELIPPER").di_mega == 0
    assert get_res("SPECIES_POLITOED").g_mega == 1 and get_res("SPECIES_POLITOED").si_mega == 0
    assert get_res("SPECIES_GARCHOMP").g_mega == 1 and get_res("SPECIES_FERROTHORN").g_mega == 1
    assert get_res("SPECIES_TAPU_LELE").g_mega == 1 and get_res("SPECIES_TAPU_LELE").si_mega == 1
    assert get_res("SPECIES_VENUSAUR").dg_mega == 1 and get_res("SPECIES_TORKOAL").dg_mega == 1
    # Meta-relative negative pressures across Mega, Z, Dynamax, and Tera for passive stall walls.
    assert get_res("SPECIES_TOXAPEX").g_mega == -2 and get_res("SPECIES_TOXAPEX").dg_mega == -1
    assert get_res("SPECIES_TOXAPEX").g_z == -2 and get_res("SPECIES_TOXAPEX").dg_z == -1
    assert get_res("SPECIES_TOXAPEX").g_dmax == -2 and get_res("SPECIES_TOXAPEX").dg_dmax == -1
    assert get_res("SPECIES_TOXAPEX").g_tera == -1 and get_res("SPECIES_TOXAPEX").si_tera >= 1
    assert get_res("SPECIES_BLISSEY").g_mega == -2 and get_res("SPECIES_BLISSEY").g_z == -2
    assert get_res("SPECIES_CHANSEY").g_mega == -2 and get_res("SPECIES_CHANSEY").g_z == -2
    assert get_res("SPECIES_ALOMOMOLA").g_mega == -2 and get_res("SPECIES_ALOMOMOLA").g_z == -2
    assert get_res("SPECIES_DRACOVISH").g_z == 0 and get_res("SPECIES_DRACOVISH").si_z == 0

    # Verify full 4-context separation (S_NORM / D_NORM / S_INV / D_INV) across Z, Dynamax, Tera, and Mega.
    assert ctx_cost("SPECIES_SHEDINJA", False, False, NORM_GIMMICK_TERA) == 25
    assert ctx_cost("SPECIES_SHEDINJA", True, False, NORM_GIMMICK_TERA) == 24
    assert ctx_cost("SPECIES_SHEDINJA", False, True, NORM_GIMMICK_TERA) == 17
    assert ctx_cost("SPECIES_SHEDINJA", True, True, NORM_GIMMICK_TERA) == 16
    assert ctx_cost("SPECIES_SHEDINJA", False, True, 0) == 5
    # Z-Move S/D and Inverse separation (Incineroar, Mimikyu, Xurkitree, Snorlax, Sableye Z-Destiny Bond).
    assert ctx_cost("SPECIES_INCINEROAR", False, True, NORM_GIMMICK_Z) == 19
    assert ctx_cost("SPECIES_INCINEROAR", True, True, NORM_GIMMICK_Z) == 23
    assert ctx_cost("SPECIES_MIMIKYU_DISGUISED", False, False, NORM_GIMMICK_Z) > ctx_cost("SPECIES_MIMIKYU_DISGUISED", True, False, NORM_GIMMICK_Z)
    assert ctx_cost("SPECIES_XURKITREE", False, False, NORM_GIMMICK_Z) > ctx_cost("SPECIES_XURKITREE", True, False, NORM_GIMMICK_Z)
    assert get_res("SPECIES_SNORLAX").si_z > get_res("SPECIES_SNORLAX").g_z
    assert get_res("SPECIES_SABLEYE").g_z == 0 and get_res("SPECIES_SABLEYE").dg_z >= 1
    # Dynamax S/D and Inverse separation (Coalossal, Cobalion Beat Up, Lapras, Singles-only phazers, Inverse Max Strike).
    assert ctx_cost("SPECIES_COALOSSAL", False, True, NORM_GIMMICK_DYNAMAX) == 14
    assert ctx_cost("SPECIES_COALOSSAL", True, True, NORM_GIMMICK_DYNAMAX) == 19
    assert get_res("SPECIES_COBALION").g_dmax == 0 and get_res("SPECIES_COBALION").dg_dmax >= 4
    assert get_res("SPECIES_LAPRAS").dg_dmax > get_res("SPECIES_LAPRAS").g_dmax
    assert get_res("SPECIES_SKARMORY").g_dmax == -1 and get_res("SPECIES_SKARMORY").dg_dmax == 0
    assert get_res("SPECIES_SKARMORY").g_mega == 0 and get_res("SPECIES_SKARMORY").dg_mega == 0
    assert get_res("SPECIES_HIPPOWDON").g_dmax == -1 and get_res("SPECIES_HIPPOWDON").dg_dmax == 0
    assert get_res("SPECIES_TING_LU").g_dmax == -1 and get_res("SPECIES_TING_LU").dg_dmax == 0
    assert get_res("SPECIES_BLISSEY").g_dmax == -2 and get_res("SPECIES_BLISSEY").dg_dmax == -1
    assert get_res("SPECIES_SNORLAX").si_dmax > get_res("SPECIES_SNORLAX").g_dmax
    assert get_res("SPECIES_PORYGON_Z").si_dmax > get_res("SPECIES_PORYGON_Z").g_dmax
    # Tera S/D and Inverse separation (Torkoal Doubles Eruption, Ferrothorn Inverse Steel rescue,
    # Normal-only Tera Ghost Fake Out/Shadow Tag regressions vs Inverse Tera Grass Amoonguss drop).
    assert get_res("SPECIES_TORKOAL").dg_tera == 3 and get_res("SPECIES_TORKOAL").g_tera == 1
    assert get_res("SPECIES_PELIPPER").dg_tera == 2 and get_res("SPECIES_PELIPPER").g_tera == 1
    assert get_res("SPECIES_FERROTHORN").si_tera >= 2 and get_res("SPECIES_FERROTHORN").di_tera >= 2
    assert get_res("SPECIES_WOBBUFFET").g_tera == -2 and get_res("SPECIES_WOBBUFFET").dg_tera == -1
    assert get_res("SPECIES_WOBBUFFET").si_tera == -1 and get_res("SPECIES_WOBBUFFET").di_tera == -1
    assert get_res("SPECIES_GOTHITELLE").g_tera == -1 and get_res("SPECIES_GOTHITELLE").si_tera == 0
    assert get_res("SPECIES_HITMONCHAN").g_tera == 0 and get_res("SPECIES_HITMONCHAN").dg_tera == -1
    assert get_res("SPECIES_HITMONCHAN").di_tera == 0
    assert get_res("SPECIES_BLISSEY").g_tera == -1 and get_res("SPECIES_BLISSEY").dg_tera == 0
    assert get_res("SPECIES_BLISSEY").si_tera == -1
    assert get_res("SPECIES_AMOONGUSS").dg_tera == 0 and get_res("SPECIES_AMOONGUSS").di_tera == -1

    # Verify Scout eligibility (all non-excluded species, including unevolved and Phase 4A distinct forms)
    # & Arceus/cosmetic/Tera propagation invariants.
    elig_count = sum(1 for r in results1 if r.flags & FLAG_SCOUT_ELIGIBLE)
    assert elig_count == 1163, f"Expected 1163 Scout-eligible species (incl. Phase 4A forms), got {elig_count}"
    assert get_res("SPECIES_CATERPIE").flags & FLAG_SCOUT_ELIGIBLE
    assert not (get_res("SPECIES_CATERPIE").flags & FLAG_FINAL_STAGE)
    assert get_res("SPECIES_COSMOG").flags & FLAG_SCOUT_ELIGIBLE
    assert get_res("SPECIES_PIKACHU_ORIGINAL").flags & FLAG_SCOUT_ELIGIBLE
    assert get_res("SPECIES_PIKACHU_ORIGINAL").cost_quarter == 4
    for distinct_sym in (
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
        assert get_res(distinct_sym).flags & FLAG_SCOUT_ELIGIBLE, f"Expected {distinct_sym} to be Scout-eligible"
    assert not (get_res("SPECIES_RAYQUAZA_MEGA").flags & FLAG_SCOUT_ELIGIBLE)
    assert not (get_res("SPECIES_ARCEUS_FAIRY").flags & FLAG_SCOUT_ELIGIBLE)
    assert not (get_res("SPECIES_UNOWN_B").flags & FLAG_SCOUT_ELIGIBLE)
    assert not (get_res("SPECIES_PIKACHU_HOENN").flags & FLAG_SCOUT_ELIGIBLE)
    assert not (get_res("SPECIES_VIVILLON_POLAR").flags & FLAG_SCOUT_ELIGIBLE)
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

    # Verify Champions 2.0x Toxic Boost Zangoose and Terapagos base vs Tera Stellar split.
    assert get_res("SPECIES_ZANGOOSE").cost_quarter == 16 and get_res("SPECIES_ZANGOOSE").tier == "B-"
    assert get_res("SPECIES_TERAPAGOS_NORMAL").cost_quarter == 24 and get_res("SPECIES_TERAPAGOS_NORMAL").tier == "S-"
    assert get_res("SPECIES_TERAPAGOS_TERASTAL").cost_quarter == 24 and get_res("SPECIES_TERAPAGOS_TERASTAL").tier == "S-"
    assert get_res("SPECIES_TERAPAGOS_STELLAR").cost_quarter == 36 and get_res("SPECIES_TERAPAGOS_STELLAR").tier == "EX"
    assert ctx_cost("SPECIES_TERAPAGOS_NORMAL", False, False, NORM_GIMMICK_TERA) == 35
    assert ctx_cost("SPECIES_TERAPAGOS_NORMAL", True, False, NORM_GIMMICK_TERA) == 36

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

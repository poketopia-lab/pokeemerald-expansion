#!/usr/bin/env python3
"""Generate clean-room ROM lookup tables and optional host TSV for Passive Abilities.

Inputs (under --repo-root, default .):
  - tools/custom_passive/passive_overrides.tsv (curated per-species overrides)
  - tools/custom_species_rank/gen_species_rank.py + rank TSVs (Phase A rank tiers F..EX)
  - tools/custom_balance/species_overrides.tsv (Balance Mode ability collision avoidance)
  - include/constants/species.h, include/constants/abilities.h
  - src/data/abilities.h (.aiRating per ABILITY_*)
  - src/data/pokemon/species_info.h and *_families.h (vanilla abilities, stats, types)
  - src/data/pokemon/form_change_tables.h, src/data/pokemon/form_species_tables.h

Outputs:
  - src/data/custom/generated_passive.h (or --output path), gitignored and ROM-const:
      static const u16 gCustomSpeciesPassiveAbility[NUM_SPECIES]
  - Optional host TSV (--out-tsv):
      species_id<TAB>species_symbol<TAB>passive_ability_id<TAB>passive_ability_symbol<TAB>tier<TAB>source

Pipeline overview:
  1. Load Phase A rank tiers, active species records, ability enum/aiRatings, cosmetic/minor
     form links, and Balance Mode ability overrides (including 28-form Unown propagation).
  2. Validate curated overrides from passive_overrides.tsv against strict symbol, forbidden,
     tier-cap, and vanilla/Balance collision checks.
  3. Assign passives for all remaining active base species deterministically using
     band-stratified (LOW/MID/HIGH) type + stat-archetype pools with zero hash randomization.
  4. Inherit base passives onto cosmetic/minor forms when collision-free and band-compliant;
     otherwise fall back to deterministic auto-assignment.
  5. Emit ID-sorted ROM header and optional host TSV atomically.
"""

from __future__ import annotations

import argparse
from dataclasses import dataclass
import pathlib
import re
import sys
import tempfile

SCRIPT_DIR = pathlib.Path(__file__).resolve().parent
TOOLS_DIR = SCRIPT_DIR.parent
sys.path.insert(0, str(TOOLS_DIR / "custom_species_rank"))

import gen_species_rank as gsr

OVERRIDE_TSV_HEADER: tuple[str, ...] = ("species", "passiveAbility", "reason")
BALANCE_SPECIES_HEADER: tuple[str, ...] = (
    "species", "hp", "atk", "def", "spa", "spd", "spe",
    "type1", "type2", "ability0", "ability1", "ability2", "note",
)

UNOWN_BASE_SYMBOL = "SPECIES_UNOWN"
EXPECTED_UNOWN_FORM_COUNT = 28

STR_DEFS: list[str] = [
    "-D_(x)=__STR__(x)",
    "-DCOMPOUND_STRING(x)=__STR__(x)",
    "-DITEM_NAME(x)=__STR__(x)",
]

BAND_LOW = "LOW"
BAND_MID = "MID"
BAND_HIGH = "HIGH"

TIER_TO_INDEX: dict[str, int] = {
    label: idx for idx, (_, _, label) in enumerate(gsr.TIER_BOUNDS)
}

# Band-level aiRating contracts enforcing strict inverse strength scaling vs Phase A rank.
BAND_AUTO_RATING_BOUNDS: dict[str, tuple[int, int]] = {
    BAND_LOW: (7, 9),
    BAND_MID: (4, 6),
    BAND_HIGH: (1, 3),
}
HIGH_TIER_MAX_AI_RATING = 3

# Abilities strictly forbidden in BOTH curated overrides and auto-assignment:
# negative / self-handicapping, form-locked / transformation, engine-warping, and placeholder slots.
FORBIDDEN_ALWAYS_ABILITIES: frozenset[str] = frozenset({
    "ABILITY_NONE",
    # Negative / self-handicapping
    "ABILITY_TRUANT",
    "ABILITY_SLOW_START",
    "ABILITY_DEFEATIST",
    "ABILITY_KLUTZ",
    "ABILITY_STALL",
    "ABILITY_MYCELIUM_MIGHT",
    "ABILITY_WIMP_OUT",
    "ABILITY_EMERGENCY_EXIT",
    "ABILITY_NORMALIZE",
    "ABILITY_PERISH_BODY",
    # Form-locked / species-locked / transformation
    "ABILITY_MULTITYPE",
    "ABILITY_RKS_SYSTEM",
    "ABILITY_STANCE_CHANGE",
    "ABILITY_SCHOOLING",
    "ABILITY_DISGUISE",
    "ABILITY_ZEN_MODE",
    "ABILITY_SHIELDS_DOWN",
    "ABILITY_BATTLE_BOND",
    "ABILITY_POWER_CONSTRUCT",
    "ABILITY_GULP_MISSILE",
    "ABILITY_ICE_FACE",
    "ABILITY_HUNGER_SWITCH",
    "ABILITY_ZERO_TO_HERO",
    "ABILITY_COMMANDER",
    "ABILITY_FORECAST",
    "ABILITY_FLOWER_GIFT",
    "ABILITY_MIMICRY",
    "ABILITY_TERA_SHIFT",
    "ABILITY_TERA_SHELL",
    "ABILITY_TERAFORM_ZERO",
    "ABILITY_EMBODY_ASPECT_TEAL_MASK",
    "ABILITY_EMBODY_ASPECT_HEARTHFLAME_MASK",
    "ABILITY_EMBODY_ASPECT_WELLSPRING_MASK",
    "ABILITY_EMBODY_ASPECT_CORNERSTONE_MASK",
    "ABILITY_POISON_PUPPETEER",
    "ABILITY_AS_ONE_ICE_RIDER",
    "ABILITY_AS_ONE_SHADOW_RIDER",
    "ABILITY_ORICHALCUM_PULSE",
    "ABILITY_HADRON_ENGINE",
    "ABILITY_PROTOSYNTHESIS",
    "ABILITY_QUARK_DRIVE",
    # Engine-breaking / game-warping
    "ABILITY_WONDER_GUARD",
    "ABILITY_ILLUSION",
    "ABILITY_IMPOSTER",
    "ABILITY_NEUTRALIZING_GAS",
    "ABILITY_MOODY",
    "ABILITY_SHADOW_TAG",
    "ABILITY_ARENA_TRAP",
    "ABILITY_PARENTAL_BOND",
    "ABILITY_PRIMORDIAL_SEA",
    "ABILITY_DESOLATE_LAND",
    "ABILITY_DELTA_STREAM",
    # Unimplemented placeholder slots and range-start aliases in abilities.h
    "ABILITY_314",
    "ABILITY_317",
    "ABILITY_CUSTOM_FIRST",
})

# Extreme multiplier / Uber-signature abilities permitted ONLY in explicit LOW-tier curated overrides,
# never chosen by the deterministic auto-assigner.
FORBIDDEN_AUTO_ONLY_ABILITIES: frozenset[str] = frozenset({
    "ABILITY_HUGE_POWER",
    "ABILITY_PURE_POWER",
    "ABILITY_SPEED_BOOST",
    "ABILITY_FUR_COAT",
    "ABILITY_WATER_BUBBLE",
    "ABILITY_SIMPLE",
    "ABILITY_CONTRARY",
    "ABILITY_PROTEAN",
    "ABILITY_LIBERO",
    "ABILITY_GOOD_AS_GOLD",
    "ABILITY_GORILLA_TACTICS",
    "ABILITY_UNSEEN_FIST",
    "ABILITY_SUPREME_OVERLORD",
    "ABILITY_SWORD_OF_RUIN",
    "ABILITY_BEADS_OF_RUIN",
    "ABILITY_TABLETS_OF_RUIN",
    "ABILITY_VESSEL_OF_RUIN",
    "ABILITY_INTREPID_SWORD",
    "ABILITY_DAUNTLESS_SHIELD",
    "ABILITY_SOUL_HEART",
    "ABILITY_BEAST_BOOST",
    "ABILITY_CHILLING_NEIGH",
    "ABILITY_GRIM_NEIGH",
    "ABILITY_SHADOW_SHIELD",
    # Unrated late-gen entries without explicit aiRating metadata
    "ABILITY_PIERCING_DRILL",
    "ABILITY_DRAGONIZE",
    "ABILITY_EELEVATE",
    "ABILITY_MEGA_SOL",
    "ABILITY_FIRE_MANE",
    "ABILITY_SPICY_SPRAY",
    "ABILITY_AURA_GUARD",
})

# Combined auto-assignment exclusion set for fast membership checks.
FORBIDDEN_PASSIVE_ABILITIES: frozenset[str] = (
    FORBIDDEN_ALWAYS_ABILITIES | FORBIDDEN_AUTO_ONLY_ABILITIES
)

# Stat-bias filters preventing anti-synergistic auto-assignments (e.g. Tough Claws on special walls).
PHYSICAL_ONLY_ABILITIES: frozenset[str] = frozenset({
    "ABILITY_TOUGH_CLAWS",
    "ABILITY_MOXIE",
    "ABILITY_SHARPNESS",
    "ABILITY_IRON_FIST",
    "ABILITY_STRONG_JAW",
    "ABILITY_RECKLESS",
    "ABILITY_HYPER_CUTTER",
    "ABILITY_GUTS",
    "ABILITY_DEFIANT",
    "ABILITY_POISON_TOUCH",
    "ABILITY_LONG_REACH",
    "ABILITY_GUARD_DOG",
    "ABILITY_ROCKY_PAYLOAD",
})

SPECIAL_ONLY_ABILITIES: frozenset[str] = frozenset({
    "ABILITY_MEGA_LAUNCHER",
    "ABILITY_COMPETITIVE",
    "ABILITY_BERSERK",
    "ABILITY_SOLAR_POWER",
    "ABILITY_LIQUID_VOICE",
    "ABILITY_PUNK_ROCK",
})

# Explicit same-band cosmetic / minor in-battle form links supplementing Pass 2 cosmetic groups
# and SINGLE_BASE_FORM_DEX so in-battle minor shifts retain a consistent passive.
MINOR_FORM_BASE_SYMBOLS: dict[str, str] = {
    "SPECIES_PIKACHU_COSPLAY": "SPECIES_PIKACHU",
    "SPECIES_PIKACHU_ROCK_STAR": "SPECIES_PIKACHU",
    "SPECIES_PIKACHU_BELLE": "SPECIES_PIKACHU",
    "SPECIES_PIKACHU_POP_STAR": "SPECIES_PIKACHU",
    "SPECIES_PIKACHU_PHD": "SPECIES_PIKACHU",
    "SPECIES_PIKACHU_LIBRE": "SPECIES_PIKACHU",
    "SPECIES_PIKACHU_ORIGINAL": "SPECIES_PIKACHU",
    "SPECIES_PIKACHU_HOENN": "SPECIES_PIKACHU",
    "SPECIES_PIKACHU_SINNOH": "SPECIES_PIKACHU",
    "SPECIES_PIKACHU_UNOVA": "SPECIES_PIKACHU",
    "SPECIES_PIKACHU_KALOS": "SPECIES_PIKACHU",
    "SPECIES_PIKACHU_ALOLA": "SPECIES_PIKACHU",
    "SPECIES_PIKACHU_PARTNER": "SPECIES_PIKACHU",
    "SPECIES_PIKACHU_WORLD": "SPECIES_PIKACHU",
    "SPECIES_PIKACHU_STARTER": "SPECIES_PIKACHU",
    "SPECIES_PICHU_SPIKY_EARED": "SPECIES_PICHU",
    "SPECIES_EEVEE_STARTER": "SPECIES_EEVEE",
    "SPECIES_XERNEAS_ACTIVE": "SPECIES_XERNEAS_NEUTRAL",
    "SPECIES_CHERRIM_SUNSHINE": "SPECIES_CHERRIM_OVERCAST",
    "SPECIES_CASTFORM_SUNNY": "SPECIES_CASTFORM_NORMAL",
    "SPECIES_CASTFORM_RAINY": "SPECIES_CASTFORM_NORMAL",
    "SPECIES_CASTFORM_SNOWY": "SPECIES_CASTFORM_NORMAL",
    "SPECIES_MINIOR_METEOR_RED": "SPECIES_MINIOR_CORE_RED",
    "SPECIES_MINIOR_METEOR_ORANGE": "SPECIES_MINIOR_CORE_RED",
    "SPECIES_MINIOR_METEOR_YELLOW": "SPECIES_MINIOR_CORE_RED",
    "SPECIES_MINIOR_METEOR_GREEN": "SPECIES_MINIOR_CORE_RED",
    "SPECIES_MINIOR_METEOR_BLUE": "SPECIES_MINIOR_CORE_RED",
    "SPECIES_MINIOR_METEOR_INDIGO": "SPECIES_MINIOR_CORE_RED",
    "SPECIES_MINIOR_METEOR_VIOLET": "SPECIES_MINIOR_CORE_RED",
    "SPECIES_MIMIKYU_BUSTED": "SPECIES_MIMIKYU_DISGUISED",
    "SPECIES_CRAMORANT_GULPING": "SPECIES_CRAMORANT",
    "SPECIES_CRAMORANT_GORGING": "SPECIES_CRAMORANT",
    "SPECIES_EISCUE_NOICE": "SPECIES_EISCUE_ICE",
    "SPECIES_MORPEKO_HANGRY": "SPECIES_MORPEKO_FULL_BELLY",
    "SPECIES_AEGISLASH_BLADE": "SPECIES_AEGISLASH_SHIELD",
}

# Vetted per-band type-themed auto-assignment pools.
# Every entry strictly obeys BAND_AUTO_RATING_BOUNDS and avoids FORBIDDEN_PASSIVE_ABILITIES.
TYPE_CANDIDATES: dict[str, dict[str, tuple[str, ...]]] = {
    BAND_LOW: {
        "TYPE_NORMAL": ("ABILITY_ADAPTABILITY", "ABILITY_TECHNICIAN", "ABILITY_MINDS_EYE", "ABILITY_SHEER_FORCE", "ABILITY_NATURAL_CURE", "ABILITY_REGENERATOR"),
        "TYPE_FIGHTING": ("ABILITY_NO_GUARD", "ABILITY_TOUGH_CLAWS", "ABILITY_MOXIE", "ABILITY_MOLD_BREAKER", "ABILITY_SHEER_FORCE", "ABILITY_INTIMIDATE"),
        "TYPE_FLYING": ("ABILITY_AERILATE", "ABILITY_TINTED_LENS", "ABILITY_SERENE_GRACE", "ABILITY_MULTISCALE", "ABILITY_INTIMIDATE", "ABILITY_UNBURDEN"),
        "TYPE_POISON": ("ABILITY_TOXIC_CHAIN", "ABILITY_REGENERATOR", "ABILITY_SHEER_FORCE", "ABILITY_LEVITATE", "ABILITY_ADAPTABILITY", "ABILITY_NATURAL_CURE"),
        "TYPE_GROUND": ("ABILITY_SAND_STREAM", "ABILITY_SHEER_FORCE", "ABILITY_EARTH_EATER", "ABILITY_MOLD_BREAKER", "ABILITY_INTIMIDATE", "ABILITY_ADAPTABILITY"),
        "TYPE_ROCK": ("ABILITY_SAND_STREAM", "ABILITY_SHEER_FORCE", "ABILITY_NO_GUARD", "ABILITY_BULLETPROOF", "ABILITY_MOLD_BREAKER", "ABILITY_EARTH_EATER"),
        "TYPE_BUG": ("ABILITY_TINTED_LENS", "ABILITY_COMPOUND_EYES", "ABILITY_TECHNICIAN", "ABILITY_SKILL_LINK", "ABILITY_SHARPNESS", "ABILITY_ADAPTABILITY"),
        "TYPE_GHOST": ("ABILITY_MAGIC_GUARD", "ABILITY_LEVITATE", "ABILITY_PRANKSTER", "ABILITY_NO_GUARD", "ABILITY_ADAPTABILITY", "ABILITY_TINTED_LENS"),
        "TYPE_STEEL": ("ABILITY_BULLETPROOF", "ABILITY_SHARPNESS", "ABILITY_EARTH_EATER", "ABILITY_MAGIC_GUARD", "ABILITY_SHEER_FORCE", "ABILITY_DOWNLOAD"),
        "TYPE_FIRE": ("ABILITY_DROUGHT", "ABILITY_SHEER_FORCE", "ABILITY_MAGIC_GUARD", "ABILITY_ADAPTABILITY", "ABILITY_TOUGH_CLAWS", "ABILITY_MOLD_BREAKER"),
        "TYPE_WATER": ("ABILITY_DRIZZLE", "ABILITY_WATER_ABSORB", "ABILITY_STORM_DRAIN", "ABILITY_REGENERATOR", "ABILITY_ADAPTABILITY", "ABILITY_MEGA_LAUNCHER"),
        "TYPE_GRASS": ("ABILITY_GRASSY_SURGE", "ABILITY_REGENERATOR", "ABILITY_SAP_SIPPER", "ABILITY_TRIAGE", "ABILITY_NATURAL_CURE", "ABILITY_SERENE_GRACE"),
        "TYPE_ELECTRIC": ("ABILITY_ELECTRIC_SURGE", "ABILITY_GALVANIZE", "ABILITY_VOLT_ABSORB", "ABILITY_LIGHTNING_ROD", "ABILITY_LEVITATE", "ABILITY_DOWNLOAD"),
        "TYPE_PSYCHIC": ("ABILITY_PSYCHIC_SURGE", "ABILITY_MAGIC_BOUNCE", "ABILITY_MAGIC_GUARD", "ABILITY_SERENE_GRACE", "ABILITY_LEVITATE", "ABILITY_TINTED_LENS"),
        "TYPE_ICE": ("ABILITY_SNOW_WARNING", "ABILITY_REFRIGERATE", "ABILITY_ICE_SCALES", "ABILITY_THICK_FAT", "ABILITY_SHEER_FORCE", "ABILITY_SKILL_LINK"),
        "TYPE_DRAGON": ("ABILITY_MULTISCALE", "ABILITY_SHEER_FORCE", "ABILITY_TOUGH_CLAWS", "ABILITY_MOLD_BREAKER", "ABILITY_INTIMIDATE", "ABILITY_ADAPTABILITY"),
        "TYPE_DARK": ("ABILITY_MOXIE", "ABILITY_PRANKSTER", "ABILITY_TOUGH_CLAWS", "ABILITY_SHARPNESS", "ABILITY_INTIMIDATE", "ABILITY_ADAPTABILITY"),
        "TYPE_FAIRY": ("ABILITY_MISTY_SURGE", "ABILITY_PIXILATE", "ABILITY_MAGIC_BOUNCE", "ABILITY_SERENE_GRACE", "ABILITY_TRIAGE", "ABILITY_MAGIC_GUARD"),
    },
    BAND_MID: {
        "TYPE_NORMAL": ("ABILITY_SCRAPPY", "ABILITY_GUTS", "ABILITY_QUICK_FEET", "ABILITY_SHIELD_DUST", "ABILITY_SOUNDPROOF", "ABILITY_IMMUNITY"),
        "TYPE_FIGHTING": ("ABILITY_IRON_FIST", "ABILITY_GUTS", "ABILITY_RECKLESS", "ABILITY_JUSTIFIED", "ABILITY_DEFIANT", "ABILITY_STAMINA"),
        "TYPE_FLYING": ("ABILITY_WIND_RIDER", "ABILITY_INFILTRATOR", "ABILITY_SHIELD_DUST", "ABILITY_COMPETITIVE", "ABILITY_EARLY_BIRD", "ABILITY_OVERCOAT"),
        "TYPE_POISON": ("ABILITY_CORROSION", "ABILITY_TOXIC_DEBRIS", "ABILITY_POISON_TOUCH", "ABILITY_MERCILESS", "ABILITY_INFILTRATOR", "ABILITY_PASTEL_VEIL"),
        "TYPE_GROUND": ("ABILITY_SAND_RUSH", "ABILITY_SAND_FORCE", "ABILITY_STAMINA", "ABILITY_SOLID_ROCK", "ABILITY_ROUGH_SKIN", "ABILITY_OVERCOAT"),
        "TYPE_ROCK": ("ABILITY_SOLID_ROCK", "ABILITY_ROCK_HEAD", "ABILITY_STURDY", "ABILITY_SAND_FORCE", "ABILITY_FILTER", "ABILITY_ROCKY_PAYLOAD"),
        "TYPE_BUG": ("ABILITY_SHIELD_DUST", "ABILITY_OVERCOAT", "ABILITY_INFILTRATOR", "ABILITY_QUICK_FEET", "ABILITY_ANALYTIC", "ABILITY_SWARM"),
        "TYPE_GHOST": ("ABILITY_INFILTRATOR", "ABILITY_CURSED_BODY", "ABILITY_AFTERMATH", "ABILITY_INSOMNIA", "ABILITY_ANALYTIC", "ABILITY_PRESSURE"),
        "TYPE_STEEL": ("ABILITY_FILTER", "ABILITY_IRON_BARBS", "ABILITY_HEATPROOF", "ABILITY_CLEAR_BODY", "ABILITY_MIRROR_ARMOR", "ABILITY_STAMINA"),
        "TYPE_FIRE": ("ABILITY_FLASH_FIRE", "ABILITY_FLAME_BODY", "ABILITY_THERMAL_EXCHANGE", "ABILITY_WELL_BAKED_BODY", "ABILITY_WHITE_SMOKE", "ABILITY_INFILTRATOR"),
        "TYPE_WATER": ("ABILITY_SWIFT_SWIM", "ABILITY_HYDRATION", "ABILITY_WATER_VEIL", "ABILITY_DRY_SKIN", "ABILITY_COMPETITIVE", "ABILITY_FILTER"),
        "TYPE_GRASS": ("ABILITY_CHLOROPHYLL", "ABILITY_SEED_SOWER", "ABILITY_HARVEST", "ABILITY_OVERCOAT", "ABILITY_SWEET_VEIL", "ABILITY_RIPEN"),
        "TYPE_ELECTRIC": ("ABILITY_MOTOR_DRIVE", "ABILITY_STATIC", "ABILITY_WIND_POWER", "ABILITY_SURGE_SURFER", "ABILITY_ELECTROMORPHOSIS", "ABILITY_COMPETITIVE"),
        "TYPE_PSYCHIC": ("ABILITY_SYNCHRONIZE", "ABILITY_TRACE", "ABILITY_ANALYTIC", "ABILITY_COMPETITIVE", "ABILITY_SOUNDPROOF", "ABILITY_DAZZLING"),
        "TYPE_ICE": ("ABILITY_SLUSH_RUSH", "ABILITY_OVERCOAT", "ABILITY_CLEAR_BODY", "ABILITY_SHIELD_DUST", "ABILITY_ANALYTIC", "ABILITY_FILTER"),
        "TYPE_DRAGON": ("ABILITY_ROUGH_SKIN", "ABILITY_MARVEL_SCALE", "ABILITY_BERSERK", "ABILITY_INFILTRATOR", "ABILITY_PRESSURE", "ABILITY_CLEAR_BODY"),
        "TYPE_DARK": ("ABILITY_STRONG_JAW", "ABILITY_INFILTRATOR", "ABILITY_DEFIANT", "ABILITY_STAKEOUT", "ABILITY_INSOMNIA", "ABILITY_OPPORTUNIST"),
        "TYPE_FAIRY": ("ABILITY_DAZZLING", "ABILITY_PASTEL_VEIL", "ABILITY_SWEET_VEIL", "ABILITY_SHIELD_DUST", "ABILITY_COMPETITIVE", "ABILITY_HOSPITALITY"),
    },
    BAND_HIGH: {
        "TYPE_NORMAL": ("ABILITY_OWN_TEMPO", "ABILITY_INNER_FOCUS", "ABILITY_LIMBER", "ABILITY_KEEN_EYE", "ABILITY_OBLIVIOUS", "ABILITY_FRISK"),
        "TYPE_FIGHTING": ("ABILITY_INNER_FOCUS", "ABILITY_STEADFAST", "ABILITY_HYPER_CUTTER", "ABILITY_LIMBER", "ABILITY_BATTLE_ARMOR", "ABILITY_LONG_REACH"),
        "TYPE_FLYING": ("ABILITY_KEEN_EYE", "ABILITY_BIG_PECKS", "ABILITY_INNER_FOCUS", "ABILITY_TANGLED_FEET", "ABILITY_FRISK", "ABILITY_LIMBER"),
        "TYPE_POISON": ("ABILITY_LIQUID_OOZE", "ABILITY_STICKY_HOLD", "ABILITY_STENCH", "ABILITY_UNNERVE", "ABILITY_ANTICIPATION", "ABILITY_FRISK"),
        "TYPE_GROUND": ("ABILITY_BATTLE_ARMOR", "ABILITY_HYPER_CUTTER", "ABILITY_OBLIVIOUS", "ABILITY_STICKY_HOLD", "ABILITY_SAND_VEIL", "ABILITY_INNER_FOCUS"),
        "TYPE_ROCK": ("ABILITY_BATTLE_ARMOR", "ABILITY_SHELL_ARMOR", "ABILITY_MAGMA_ARMOR", "ABILITY_SAND_VEIL", "ABILITY_SUCTION_CUPS", "ABILITY_OBLIVIOUS"),
        "TYPE_BUG": ("ABILITY_HYPER_CUTTER", "ABILITY_UNNERVE", "ABILITY_FRISK", "ABILITY_LIMBER", "ABILITY_INNER_FOCUS", "ABILITY_BATTLE_ARMOR"),
        "TYPE_GHOST": ("ABILITY_FRISK", "ABILITY_UNNERVE", "ABILITY_FOREWARN", "ABILITY_ANTICIPATION", "ABILITY_INNER_FOCUS", "ABILITY_OWN_TEMPO"),
        "TYPE_STEEL": ("ABILITY_BATTLE_ARMOR", "ABILITY_SHELL_ARMOR", "ABILITY_LIGHT_METAL", "ABILITY_INNER_FOCUS", "ABILITY_STALWART", "ABILITY_HYPER_CUTTER"),
        "TYPE_FIRE": ("ABILITY_MAGMA_ARMOR", "ABILITY_INNER_FOCUS", "ABILITY_UNNERVE", "ABILITY_OBLIVIOUS", "ABILITY_KEEN_EYE", "ABILITY_STALWART"),
        "TYPE_WATER": ("ABILITY_DAMP", "ABILITY_SHELL_ARMOR", "ABILITY_RAIN_DISH", "ABILITY_SUCTION_CUPS", "ABILITY_PROPELLER_TAIL", "ABILITY_OBLIVIOUS"),
        "TYPE_GRASS": ("ABILITY_LEAF_GUARD", "ABILITY_AROMA_VEIL", "ABILITY_GRASS_PELT", "ABILITY_OWN_TEMPO", "ABILITY_STICKY_HOLD", "ABILITY_LONG_REACH"),
        "TYPE_ELECTRIC": ("ABILITY_LIMBER", "ABILITY_INNER_FOCUS", "ABILITY_KEEN_EYE", "ABILITY_ANTICIPATION", "ABILITY_FRISK", "ABILITY_STALWART"),
        "TYPE_PSYCHIC": ("ABILITY_FOREWARN", "ABILITY_INNER_FOCUS", "ABILITY_OWN_TEMPO", "ABILITY_ANTICIPATION", "ABILITY_FRISK", "ABILITY_OBLIVIOUS"),
        "TYPE_ICE": ("ABILITY_ICE_BODY", "ABILITY_SNOW_CLOAK", "ABILITY_INNER_FOCUS", "ABILITY_SHELL_ARMOR", "ABILITY_OBLIVIOUS", "ABILITY_OWN_TEMPO"),
        "TYPE_DRAGON": ("ABILITY_INNER_FOCUS", "ABILITY_UNNERVE", "ABILITY_BATTLE_ARMOR", "ABILITY_KEEN_EYE", "ABILITY_STALWART", "ABILITY_OBLIVIOUS"),
        "TYPE_DARK": ("ABILITY_UNNERVE", "ABILITY_FRISK", "ABILITY_INNER_FOCUS", "ABILITY_KEEN_EYE", "ABILITY_STALWART", "ABILITY_OBLIVIOUS"),
        "TYPE_FAIRY": ("ABILITY_AROMA_VEIL", "ABILITY_OWN_TEMPO", "ABILITY_CUTE_CHARM", "ABILITY_FOREWARN", "ABILITY_FRISK", "ABILITY_OBLIVIOUS"),
    },
}

# Vetted per-band stat-archetype pools supplementing type candidates.
ARCHETYPE_CANDIDATES: dict[str, dict[str, tuple[str, ...]]] = {
    BAND_LOW: {
        "physical": ("ABILITY_TOUGH_CLAWS", "ABILITY_MOXIE", "ABILITY_SHARPNESS", "ABILITY_TECHNICIAN", "ABILITY_MOLD_BREAKER", "ABILITY_ADAPTABILITY"),
        "special": ("ABILITY_SHEER_FORCE", "ABILITY_SERENE_GRACE", "ABILITY_TINTED_LENS", "ABILITY_DOWNLOAD", "ABILITY_MAGIC_GUARD", "ABILITY_ADAPTABILITY"),
        "bulky": ("ABILITY_REGENERATOR", "ABILITY_MULTISCALE", "ABILITY_THICK_FAT", "ABILITY_ICE_SCALES", "ABILITY_NATURAL_CURE", "ABILITY_INTIMIDATE"),
        "fast": ("ABILITY_UNBURDEN", "ABILITY_TECHNICIAN", "ABILITY_COMPOUND_EYES", "ABILITY_NO_GUARD", "ABILITY_ADAPTABILITY", "ABILITY_TINTED_LENS"),
        "general": ("ABILITY_ADAPTABILITY", "ABILITY_SHEER_FORCE", "ABILITY_REGENERATOR", "ABILITY_MAGIC_GUARD", "ABILITY_NATURAL_CURE", "ABILITY_INTIMIDATE"),
    },
    BAND_MID: {
        "physical": ("ABILITY_DEFIANT", "ABILITY_IRON_FIST", "ABILITY_STRONG_JAW", "ABILITY_RECKLESS", "ABILITY_SCRAPPY", "ABILITY_GUARD_DOG"),
        "special": ("ABILITY_COMPETITIVE", "ABILITY_BERSERK", "ABILITY_ANALYTIC", "ABILITY_INFILTRATOR", "ABILITY_SHIELD_DUST", "ABILITY_SOUNDPROOF"),
        "bulky": ("ABILITY_STAMINA", "ABILITY_FILTER", "ABILITY_OVERCOAT", "ABILITY_ROUGH_SKIN", "ABILITY_IRON_BARBS", "ABILITY_PURIFYING_SALT"),
        "fast": ("ABILITY_INFILTRATOR", "ABILITY_SHIELD_DUST", "ABILITY_QUICK_FEET", "ABILITY_OPPORTUNIST", "ABILITY_DAZZLING", "ABILITY_ARMOR_TAIL"),
        "general": ("ABILITY_SHIELD_DUST", "ABILITY_OVERCOAT", "ABILITY_CLEAR_BODY", "ABILITY_INFILTRATOR", "ABILITY_ANALYTIC", "ABILITY_FILTER"),
    },
    BAND_HIGH: {
        "physical": ("ABILITY_HYPER_CUTTER", "ABILITY_INNER_FOCUS", "ABILITY_BATTLE_ARMOR", "ABILITY_LONG_REACH", "ABILITY_STEADFAST", "ABILITY_KEEN_EYE"),
        "special": ("ABILITY_FOREWARN", "ABILITY_INNER_FOCUS", "ABILITY_FRISK", "ABILITY_OWN_TEMPO", "ABILITY_STALWART", "ABILITY_KEEN_EYE"),
        "bulky": ("ABILITY_SHELL_ARMOR", "ABILITY_BATTLE_ARMOR", "ABILITY_OBLIVIOUS", "ABILITY_STICKY_HOLD", "ABILITY_SUCTION_CUPS", "ABILITY_OWN_TEMPO"),
        "fast": ("ABILITY_LIMBER", "ABILITY_INNER_FOCUS", "ABILITY_KEEN_EYE", "ABILITY_FRISK", "ABILITY_ANTICIPATION", "ABILITY_PROPELLER_TAIL"),
        "general": ("ABILITY_INNER_FOCUS", "ABILITY_OWN_TEMPO", "ABILITY_UNNERVE", "ABILITY_FRISK", "ABILITY_BATTLE_ARMOR", "ABILITY_KEEN_EYE"),
    },
}

# Broad band-level fallbacks guaranteed to outnumber max vanilla + Balance Mode slots (6).
FALLBACK_CANDIDATES: dict[str, tuple[str, ...]] = {
    BAND_LOW: (
        "ABILITY_ADAPTABILITY", "ABILITY_SHEER_FORCE", "ABILITY_MAGIC_GUARD", "ABILITY_REGENERATOR",
        "ABILITY_SERENE_GRACE", "ABILITY_TINTED_LENS", "ABILITY_NATURAL_CURE", "ABILITY_MOLD_BREAKER",
        "ABILITY_THICK_FAT", "ABILITY_INTIMIDATE",
    ),
    BAND_MID: (
        "ABILITY_SHIELD_DUST", "ABILITY_OVERCOAT", "ABILITY_INFILTRATOR", "ABILITY_ANALYTIC",
        "ABILITY_CLEAR_BODY", "ABILITY_FILTER", "ABILITY_SOUNDPROOF", "ABILITY_INSOMNIA",
        "ABILITY_PRESSURE", "ABILITY_DAZZLING",
    ),
    BAND_HIGH: (
        "ABILITY_INNER_FOCUS", "ABILITY_OWN_TEMPO", "ABILITY_BATTLE_ARMOR", "ABILITY_SHELL_ARMOR",
        "ABILITY_OBLIVIOUS", "ABILITY_KEEN_EYE", "ABILITY_FRISK", "ABILITY_UNNERVE",
        "ABILITY_FOREWARN", "ABILITY_ANTICIPATION",
    ),
}


@dataclass(frozen=True)
class PassiveRepoMetadata:
    """Preprocessed repository metadata required for passive validation and generation."""

    species_ids: dict[str, int]
    num_species: int
    alias_map: dict[str, str]
    ability_ids: dict[str, int]
    abilities_count_gen9: int
    abilities_count: int
    ability_ratings: dict[str, int]
    rank_by_id: dict[int, gsr.SpeciesRankResult]
    records: dict[int, gsr.SpeciesRecord]
    balance_abilities_by_id: dict[int, frozenset[str]]
    minor_form_base_by_variant: dict[int, int]


@dataclass(frozen=True)
class PassiveAssignment:
    """Final validated passive ability assignment for one canonical active species."""

    species_id: int
    species_symbol: str
    passive_ability_id: int
    passive_ability_symbol: str
    tier: str
    source: str
    fallback_ability_symbol: str | None = None


def tier_to_band(tier: str) -> str:
    """Map a Phase A rank tier label ('F'..'EX') to its passive macro-band.

    Args:
      tier: Phase A rank tier label from gen_species_rank.TIER_BOUNDS.
    Returns:
      One of BAND_LOW ('F'..'C'), BAND_MID ('B'..'A'), or BAND_HIGH ('S'..'EX').
    Preconditions:
      tier is a valid key in TIER_TO_INDEX.
    Postconditions:
      Tiers 0..3 map to BAND_LOW, tiers 4..5 map to BAND_MID, and tiers 6..8 map to BAND_HIGH.
    Edge cases:
      Raises ValueError if tier is not one of the 9 known tier labels.
    """
    # Guard: reject unknown tier strings explicitly rather than misclassifying into HIGH.
    if tier not in TIER_TO_INDEX:
        raise ValueError(f"Unknown rank tier label: '{tier}'")
    idx = TIER_TO_INDEX[tier]
    if idx <= 3:
        return BAND_LOW
    if idx <= 5:
        return BAND_MID
    return BAND_HIGH


def classify_stat_archetype(rec: gsr.SpeciesRecord) -> str:
    """Classify a species into a deterministic combat stat archetype.

    Args:
      rec: Extracted SpeciesRecord containing baseHP..baseSpeed.
    Returns:
      One of 'physical', 'special', 'bulky', 'fast', or 'general'.
    Preconditions:
      rec base stat fields are non-negative integers.
    Postconditions:
      Offense skew (>= 15 gap) takes priority so attackers receive compatible damage passives;
      balanced spreads fall through to bulk (>= 270 combined HP+Def+SpD), speed (>= 95), or general.
    Edge cases:
      Ties (e.g. atk == spa) fall through to bulky/fast/general rather than picking an offense bias.
    """
    # Prioritize clear physical or special attacking skew to avoid anti-synergistic picks.
    if rec.base_atk >= rec.base_spa + 15:
        return "physical"
    if rec.base_spa >= rec.base_atk + 15:
        return "special"
    # Classify balanced spreads by defensive bulk first, then high speed, else general.
    if rec.base_hp + rec.base_def + rec.base_spd >= 270:
        return "bulky"
    if rec.base_spe >= 95:
        return "fast"
    return "general"


def _read_tsv_rows(path: pathlib.Path, expected_header: tuple[str, ...]) -> list[tuple[int, list[str]]]:
    """Read a UTF-8 TSV file, skipping blank lines and '#' comments, validating header and columns.

    Args:
      path: Path to the TSV file to parse.
      expected_header: Exact expected column header tuple.
    Returns:
      List of (1-based line_number, cell_list) pairs for all data rows.
    Preconditions:
      expected_header is non-empty.
    Postconditions:
      Every returned row satisfies len(cells) == len(expected_header).
    Edge cases:
      Raises FileNotFoundError if path does not exist, or ValueError on missing/mismatched
      header or ragged row widths.
    """
    # Guard: fail loudly when a required TSV source file is absent.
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

    # Guard: an empty or comment-only TSV without the required header is invalid.
    if not header_seen:
        raise ValueError(f"{path}: missing required header row {expected_header}")
    return rows


def _parse_unown_form_ids(repo_root: pathlib.Path, species_ids: dict[str, int]) -> tuple[int, ...]:
    """Extract all 28 Unown form numeric IDs from sUnownFormSpeciesIdTable.

    Args:
      repo_root: Path to the emerald-poketopia repository root.
      species_ids: SPECIES_* symbol -> numeric enum ID lookup.
    Returns:
      Ordered tuple of 28 canonical numeric Unown species IDs starting with SPECIES_UNOWN.
    Preconditions:
      src/data/pokemon/form_species_tables.h defines sUnownFormSpeciesIdTable.
    Postconditions:
      len(result) == EXPECTED_UNOWN_FORM_COUNT with no duplicate IDs.
    Edge cases:
      Raises ValueError if form_species_tables.h or sUnownFormSpeciesIdTable is missing,
      references an unknown species symbol, or does not contain exactly 28 forms.
    """
    table_path = repo_root / "src" / "data" / "pokemon" / "form_species_tables.h"
    # Guard: require form_species_tables.h so Unown Balance Mode propagation stays exact.
    if not table_path.is_file():
        raise ValueError(f"form_species_tables.h not found: {table_path}")

    text = table_path.read_text(encoding="utf-8")
    match = re.search(r"sUnownFormSpeciesIdTable\s*\[\]\s*=\s*\{(.*?)\};", text, re.DOTALL)
    if not match:
        raise ValueError("sUnownFormSpeciesIdTable not found in form_species_tables.h")

    form_ids: list[int] = []
    for sym in re.findall(r"\b(SPECIES_[A-Z0-9_]+)\b", match.group(1)):
        if sym not in species_ids:
            raise ValueError(f"Unknown Unown form symbol in sUnownFormSpeciesIdTable: {sym}")
        sid = species_ids[sym]
        if sid not in form_ids:
            form_ids.append(sid)

    if len(form_ids) != EXPECTED_UNOWN_FORM_COUNT or form_ids[0] != species_ids.get(UNOWN_BASE_SYMBOL):
        raise ValueError(
            f"Expected {EXPECTED_UNOWN_FORM_COUNT} Unown forms starting with {UNOWN_BASE_SYMBOL}, got {len(form_ids)}"
        )
    # Return validated 28-element Unown form ID tuple.
    return tuple(form_ids)


def load_balance_mode_abilities(
    tsv_path: pathlib.Path,
    species_ids: dict[str, int],
    alias_map: dict[str, str],
    active_ids: set[int],
    unown_form_ids: tuple[int, ...],
) -> dict[int, frozenset[str]]:
    """Parse Balance Mode ability0..2 overrides per canonical species ID (with Unown propagation).

    Args:
      tsv_path: Path to tools/custom_balance/species_overrides.tsv.
      species_ids: SPECIES_* symbol -> numeric enum ID lookup.
      alias_map: Flattened alias -> canonical SPECIES_* symbol lookup.
      active_ids: Set of valid active canonical species IDs.
      unown_form_ids: All 28 Unown numeric species IDs for Balance Mode propagation parity.
    Returns:
      Dict mapping canonical species ID -> frozenset of non-empty, non-ABILITY_NONE Balance abilities.
    Preconditions:
      tsv_path follows BALANCE_SPECIES_HEADER; unown_form_ids contains all 28 Unown forms.
    Postconditions:
      Every SPECIES_UNOWN Balance Mode ability override is propagated to all 28 Unown forms.
    Edge cases:
      Blank cells (keep vanilla) and ABILITY_NONE (slot clear) are omitted from the collision set.
      Raises FileNotFoundError or ValueError on malformed TSV structure or unknown species.
    """
    rows = _read_tsv_rows(tsv_path, BALANCE_SPECIES_HEADER)
    unown_base_id = species_ids.get(UNOWN_BASE_SYMBOL)
    raw_map: dict[int, set[str]] = {}

    for line_no, cells in rows:
        ctx = f"{tsv_path}:{line_no}"
        sym = cells[0].strip()
        canon = alias_map.get(sym, sym)
        sid = species_ids.get(canon)
        # Guard: reject unknown or inactive species symbols in Balance Mode TSV.
        if sid is None or sid not in active_ids:
            raise ValueError(f"{ctx}: unknown or inactive species symbol '{sym}'")

        abilities = {
            tok
            for tok in (cells[9].strip(), cells[10].strip(), cells[11].strip())
            if tok and tok != "ABILITY_NONE"
        }
        if not abilities:
            continue

        # Mirror gen_balance.py's SPECIES_UNOWN -> 28 Unown forms propagation.
        targets = unown_form_ids if sid == unown_base_id else (sid,)
        for target_id in targets:
            raw_map.setdefault(target_id, set()).update(abilities)

    # Return immutable frozenset values keyed by canonical species ID.
    return {sid: frozenset(abs_) for sid, abs_ in raw_map.items()}


def build_minor_form_base_map(
    records: dict[int, gsr.SpeciesRecord],
    species_ids: dict[str, int],
    alias_map: dict[str, str],
    cosmetic_base_by_variant: dict[int, int],
) -> dict[int, int]:
    """Combine Pass 2 cosmetic duplicates, Plate/Memory bases, and same-band minor form links.

    Args:
      records: Active canonical species records keyed by species_id.
      species_ids: SPECIES_* symbol -> numeric enum ID lookup.
      alias_map: Flattened alias -> canonical SPECIES_* symbol lookup.
      cosmetic_base_by_variant: Pass 2 duplicate ID -> base ID map from gen_species_rank.
    Returns:
      Dict mapping variant canonical species ID -> base canonical species ID.
    Preconditions:
      Every base ID in cosmetic_base_by_variant is present in records.
    Postconditions:
      Returned map contains zero self-edges and every key/value exists in records.
    Edge cases:
      Ignores any explicit MINOR_FORM_BASE_SYMBOLS entry not present in records.
    """
    minor_map: dict[int, int] = dict(cosmetic_base_by_variant)

    def resolve_id(symbol: str) -> int | None:
        """Resolve a SPECIES_* symbol or alias to an active canonical species ID if present.

        Args:
          symbol: Raw or alias SPECIES_* identifier.
        Returns:
          Active canonical species ID, or None if missing from records.
        Preconditions:
          species_ids, alias_map, and records are populated.
        Postconditions:
          Non-None return values are guaranteed keys in records.
        Edge cases:
          Returns None for unknown, inactive, or excluded-from-records symbols.
        """
        canon = alias_map.get(symbol, symbol)
        sid = species_ids.get(canon)
        return sid if sid in records else None

    # Link Arceus Plate forms and Silvally Memory forms to their canonical Normal base form.
    for dex_sym, base_sym in gsr.SINGLE_BASE_FORM_DEX.items():
        base_id = resolve_id(base_sym)
        if base_id is None:
            continue
        for sid, rec in records.items():
            if rec.nat_dex_symbol == dex_sym and sid != base_id:
                minor_map[sid] = base_id

    # Link explicit same-band cosmetic/in-battle minor forms (e.g. Pikachu caps, Castform, Cherrim).
    for variant_sym, base_sym in MINOR_FORM_BASE_SYMBOLS.items():
        var_id = resolve_id(variant_sym)
        base_id = resolve_id(base_sym)
        if var_id is not None and base_id is not None and var_id != base_id:
            minor_map[var_id] = base_id

    # Return unified variant -> base species ID inheritance table.
    return minor_map


def validate_candidate_tables(
    ability_ids: dict[str, int],
    abilities_count_gen9: int,
    ability_ratings: dict[str, int],
) -> None:
    """Verify every ability in TYPE/ARCHETYPE/FALLBACK auto pools is legal and band-rated.

    Args:
      ability_ids: ABILITY_* symbol -> numeric enum ID lookup.
      abilities_count_gen9: Exclusive upper bound (320) for valid Gen 9 abilities.
      ability_ratings: ABILITY_* symbol -> integer aiRating map from src/data/abilities.h.
    Returns:
      None.
    Preconditions:
      ability_ids and ability_ratings are parsed from repo headers.
    Postconditions:
      Every auto-assigner candidate has 0 < id < abilities_count_gen9, is excluded from
      FORBIDDEN_PASSIVE_ABILITIES, and lies inside its band's BAND_AUTO_RATING_BOUNDS.
    Edge cases:
      Raises ValueError immediately if any pool entry is unknown, forbidden, or out of rating band.
    """
    pools: list[tuple[str, str, tuple[str, ...]]] = []
    for band, type_map in TYPE_CANDIDATES.items():
        for type_sym, cands in type_map.items():
            pools.append((band, f"TYPE_CANDIDATES[{band}][{type_sym}]", cands))
    for band, arch_map in ARCHETYPE_CANDIDATES.items():
        for arch_name, cands in arch_map.items():
            pools.append((band, f"ARCHETYPE_CANDIDATES[{band}][{arch_name}]", cands))
    for band, cands in FALLBACK_CANDIDATES.items():
        pools.append((band, f"FALLBACK_CANDIDATES[{band}]", cands))

    for band, pool_name, cands in pools:
        low_r, high_r = BAND_AUTO_RATING_BOUNDS[band]
        if not cands:
            raise ValueError(f"Empty candidate pool: {pool_name}")
        for ab in cands:
            ab_id = ability_ids.get(ab)
            # Guard: every candidate must resolve inside [1, ABILITIES_COUNT_GEN9 - 1].
            if ab_id is None or ab_id <= 0 or ab_id >= abilities_count_gen9:
                raise ValueError(f"{pool_name}: invalid ability '{ab}' (id={ab_id})")
            if ab in FORBIDDEN_PASSIVE_ABILITIES:
                raise ValueError(f"{pool_name}: forbidden auto-assigner ability '{ab}'")
            rating = ability_ratings.get(ab, 0)
            if not (low_r <= rating <= high_r):
                raise ValueError(
                    f"{pool_name}: ability '{ab}' has aiRating={rating}, expected [{low_r}..{high_r}]"
                )


def load_repo_metadata(repo_root: pathlib.Path) -> PassiveRepoMetadata:
    """Load Phase A ranks, active species, ability metadata, cosmetic links, and Balance abilities.

    Args:
      repo_root: Path to the emerald-poketopia repository root.
    Returns:
      Populated PassiveRepoMetadata instance ready for override loading and generation.
    Preconditions:
      repo_root contains include/constants/*, src/data/*, tools/custom_species_rank/*, and
      tools/custom_balance/species_overrides.tsv; a C preprocessor is available.
    Postconditions:
      rank_by_id and records share the exact same set of active canonical species IDs;
      candidate pools are validated against abilities_count_gen9 and ability_ratings.
    Edge cases:
      Raises RuntimeError if preprocessing fails; raises ValueError if expected enum bounds
      (NUM_SPECIES, ABILITIES_COUNT_GEN9) or TSV inputs are malformed.
    """
    # Step 1: Reuse gen_species_rank.generate_ranks as single source of truth for ranks & records.
    rank_results, records, _ = gsr.generate_ranks(repo_root)
    rank_by_id = {r.species_id: r for r in rank_results}
    active_ids = set(records.keys())

    # Step 2: Preprocess species/ability constants, aiRatings, and battle form tables.
    cpp = gsr.find_cpp()
    const_pp = gsr.run_cpp(
        cpp,
        repo_root,
        """
        #include "config/general.h"
        #include "config/pokemon.h"
        #include "config/battle.h"
        #include "constants/global.h"
        #include "constants/species.h"
        #include "constants/abilities.h"
        """,
    )
    species_ids = gsr.parse_enum_values(const_pp, "SPECIES_")
    num_counts = gsr.parse_enum_values(const_pp, "NUM_")
    if "NUM_SPECIES" not in num_counts:
        raise ValueError("NUM_SPECIES not found in include/constants/species.h")
    num_species = num_counts["NUM_SPECIES"]

    ability_ids = gsr.parse_enum_values(const_pp, "ABILITY_")
    ab_counts = gsr.parse_enum_values(const_pp, "ABILITIES_COUNT")
    if "ABILITIES_COUNT_GEN9" not in ab_counts:
        raise ValueError("ABILITIES_COUNT_GEN9 not found in include/constants/abilities.h")
    abilities_count_gen9 = ab_counts["ABILITIES_COUNT_GEN9"]
    abilities_count = ab_counts.get("ABILITIES_COUNT", abilities_count_gen9)

    _, alias_map = gsr.parse_species_aliases(repo_root / "include" / "constants" / "species.h")
    ability_ratings = gsr.parse_ability_ratings(cpp, repo_root, STR_DEFS)
    battle_only_targets, _ = gsr.parse_battle_form_tables(cpp, repo_root)
    _, cosmetic_base_by_variant = gsr.identify_excluded_and_cosmetic_bases(
        records, battle_only_targets, alias_map
    )

    # Step 3: Load Balance Mode abilities (with 28-Unown propagation) and minor form inheritance links.
    unown_form_ids = _parse_unown_form_ids(repo_root, species_ids)
    balance_abilities = load_balance_mode_abilities(
        repo_root / "tools" / "custom_balance" / "species_overrides.tsv",
        species_ids,
        alias_map,
        active_ids,
        unown_form_ids,
    )
    minor_form_base = build_minor_form_base_map(
        records, species_ids, alias_map, cosmetic_base_by_variant
    )

    # Step 4: Validate all static auto-assignment pools against parsed ability metadata.
    validate_candidate_tables(ability_ids, abilities_count_gen9, ability_ratings)

    # Return consolidated metadata snapshot.
    return PassiveRepoMetadata(
        species_ids=species_ids,
        num_species=num_species,
        alias_map=alias_map,
        ability_ids=ability_ids,
        abilities_count_gen9=abilities_count_gen9,
        abilities_count=abilities_count,
        ability_ratings=ability_ratings,
        rank_by_id=rank_by_id,
        records=records,
        balance_abilities_by_id=balance_abilities,
        minor_form_base_by_variant=minor_form_base,
    )


def get_excluded_abilities_for_species(
    species_id: int,
    meta: PassiveRepoMetadata,
) -> frozenset[str]:
    """Return all vanilla and Balance Mode abilities that must not collide with a species' passive.

    Args:
      species_id: Canonical active numeric species ID.
      meta: Loaded repository metadata.
    Returns:
      Frozenset of non-ABILITY_NONE ability symbols owned by species_id in vanilla or Balance Mode.
    Preconditions:
      species_id exists in meta.records.
    Postconditions:
      Returned set never contains 'ABILITY_NONE' or empty strings.
    Edge cases:
      Species absent from Balance Mode overrides return only their vanilla abilities.
    """
    rec = meta.records[species_id]
    # Merge non-empty vanilla slots with any Balance Mode overrides (including Unown propagation).
    vanilla = {ab for ab in rec.abilities if ab and ab != "ABILITY_NONE"}
    balance = meta.balance_abilities_by_id.get(species_id, frozenset())
    # Return combined exclusion set so passives remain collision-free in both Vanilla and Balance Mode.
    return frozenset(vanilla | balance)


def load_passive_overrides(
    tsv_path: pathlib.Path,
    meta: PassiveRepoMetadata,
) -> dict[int, str]:
    """Load and strictly validate curated overrides from passive_overrides.tsv.

    Args:
      tsv_path: Path to tools/custom_passive/passive_overrides.tsv.
      meta: Loaded PassiveRepoMetadata for symbol, collision, and tier validation.
    Returns:
      Dict mapping canonical active species_id -> validated passive ABILITY_* symbol.
    Preconditions:
      tsv_path follows OVERRIDE_TSV_HEADER; meta is fully populated.
    Postconditions:
      Every entry resolves to a unique active species ID, uses a valid Gen 9 ability outside
      FORBIDDEN_ALWAYS_ABILITIES, avoids all vanilla and Balance Mode abilities, obeys the
      HIGH-tier aiRating <= 3 cap, and restricts FORBIDDEN_AUTO_ONLY_ABILITIES to LOW tiers.
    Edge cases:
      Alias species symbols canonicalize before duplicate checking; unknown symbols, ABILITY_NONE,
      out-of-range IDs, empty reasons, overlaps, and forbidden abilities raise ValueError.
    """
    rows = _read_tsv_rows(tsv_path, OVERRIDE_TSV_HEADER)
    active_ids = set(meta.records.keys())
    overrides: dict[int, str] = {}

    for line_no, cells in rows:
        ctx = f"{tsv_path}:{line_no}"
        sp_tok = cells[0].strip()
        ab_tok = cells[1].strip()
        reason = cells[2].strip()

        # Guard: resolve and validate canonical active species symbol (excluding NONE/EGG/inactive).
        canon_sp = meta.alias_map.get(sp_tok, sp_tok)
        sid = meta.species_ids.get(canon_sp)
        if sid is None or sid <= 0 or sid >= meta.num_species or sid not in active_ids:
            raise ValueError(f"{ctx}: unknown or inactive species symbol '{sp_tok}'")
        if sid in overrides:
            raise ValueError(f"{ctx}: duplicate passive override for canonical species ID {sid} ('{sp_tok}')")

        # Guard: validate ability enum bounds (accepting ABILITY_CUSTOM_* < ABILITIES_COUNT) and always-forbidden list.
        ab_id = meta.ability_ids.get(ab_tok)
        if ab_id is None:
            raise ValueError(f"{ctx}: unknown ability symbol '{ab_tok}'")
        if ab_id <= 0 or ab_id >= meta.abilities_count:
            raise ValueError(
                f"{ctx}: ability '{ab_tok}' (id={ab_id}) outside [1..{meta.abilities_count - 1}]"
            )
        if ab_tok in FORBIDDEN_ALWAYS_ABILITIES:
            raise ValueError(f"{ctx}: ability '{ab_tok}' is in FORBIDDEN_ALWAYS_ABILITIES")

        # Guard: reject collisions with vanilla abilities[0..2] or Balance Mode ability0..2.
        rec = meta.records[sid]
        vanilla_abs = {ab for ab in rec.abilities if ab and ab != "ABILITY_NONE"}
        if ab_tok in vanilla_abs:
            raise ValueError(f"{ctx}: passive '{ab_tok}' collides with vanilla ability of {rec.symbol}")
        balance_abs = meta.balance_abilities_by_id.get(sid, frozenset())
        if ab_tok in balance_abs:
            raise ValueError(f"{ctx}: passive '{ab_tok}' collides with Balance Mode ability of {rec.symbol}")

        # Guard: enforce inverse strength scaling caps on curated overrides.
        tier = meta.rank_by_id[sid].tier
        band = tier_to_band(tier)
        if ab_tok in FORBIDDEN_AUTO_ONLY_ABILITIES and band != BAND_LOW:
            raise ValueError(
                f"{ctx}: high-impact curated-only ability '{ab_tok}' is restricted to LOW tiers (F..C), "
                f"got {rec.symbol} in tier {tier}"
            )
        if band == BAND_HIGH:
            rating = meta.ability_ratings.get(ab_tok, 0)
            if rating > HIGH_TIER_MAX_AI_RATING:
                raise ValueError(
                    f"{ctx}: HIGH-tier species {rec.symbol} (tier {tier}) requires aiRating <= "
                    f"{HIGH_TIER_MAX_AI_RATING}, got '{ab_tok}' (aiRating={rating})"
                )

        if not reason:
            raise ValueError(f"{ctx}: missing non-empty reason for {rec.symbol}")

        overrides[sid] = ab_tok

    # Return validated canonical_id -> passive ability symbol mapping.
    return overrides


def _filter_by_archetype(candidates: tuple[str, ...], archetype: str) -> list[str]:
    """Filter out abilities incompatible with a species' physical or special stat skew.

    Args:
      candidates: Ordered tuple of candidate ABILITY_* symbols.
      archetype: Stat archetype produced by classify_stat_archetype.
    Returns:
      Filtered list preserving input order.
    Preconditions:
      archetype is one of 'physical', 'special', 'bulky', 'fast', 'general'.
    Postconditions:
      'physical' lists exclude SPECIAL_ONLY_ABILITIES; 'special' lists exclude PHYSICAL_ONLY_ABILITIES.
    Edge cases:
      Balanced archetypes ('bulky', 'fast', 'general') preserve all candidates unchanged.
    """
    if archetype == "physical":
        return [ab for ab in candidates if ab not in SPECIAL_ONLY_ABILITIES]
    if archetype == "special":
        return [ab for ab in candidates if ab not in PHYSICAL_ONLY_ABILITIES]
    return list(candidates)


def auto_assign_passive(
    species_id: int,
    meta: PassiveRepoMetadata,
) -> str:
    """Deterministically select a vetted, non-colliding auto passive for one active species.

    Uses band-stratified (LOW/MID/HIGH) type-themed and stat-archetype pools walked from a
    stable `species_id % len(pool)` offset so output is 100% independent of PYTHONHASHSEED.

    Args:
      species_id: Canonical active numeric species ID.
      meta: Loaded repository metadata.
    Returns:
      Valid non-colliding ABILITY_* symbol outside FORBIDDEN_PASSIVE_ABILITIES.
    Preconditions:
      species_id exists in meta.records and meta.rank_by_id; candidate tables are validated.
    Postconditions:
      Returned ability has 0 < id < abilities_count_gen9, is not in FORBIDDEN_PASSIVE_ABILITIES,
      does not collide with vanilla or Balance Mode abilities, and matches the species' band rating.
    Edge cases:
      Falls back from primary type+archetype pool to FALLBACK_CANDIDATES[band] when all primary
      candidates collide; raises RuntimeError only if every candidate in the band collides.
    """
    rec = meta.records[species_id]
    tier = meta.rank_by_id[species_id].tier
    band = tier_to_band(tier)
    archetype = classify_stat_archetype(rec)
    excluded = get_excluded_abilities_for_species(species_id, meta) | FORBIDDEN_PASSIVE_ABILITIES

    # Build deduplicated preferred pool: primary type + secondary type + stat archetype.
    preferred: list[str] = []
    seen: set[str] = set()
    t1, t2 = rec.types
    type_list = (t1,) if t1 == t2 else (t1, t2)
    for t_sym in type_list:
        raw_pool = TYPE_CANDIDATES[band].get(t_sym, ())
        for ab in _filter_by_archetype(raw_pool, archetype):
            if ab not in seen:
                seen.add(ab)
                preferred.append(ab)

    for ab in _filter_by_archetype(ARCHETYPE_CANDIDATES[band][archetype], archetype):
        if ab not in seen:
            seen.add(ab)
            preferred.append(ab)

    # Walk preferred pool deterministically starting at species_id % len(preferred).
    if preferred:
        start = species_id % len(preferred)
        for step in range(len(preferred)):
            cand = preferred[(start + step) % len(preferred)]
            if cand not in excluded:
                return cand

    # Fallback pool guarantees a valid band-compliant pick even after 6 excluded abilities.
    fallback = FALLBACK_CANDIDATES[band]
    fb_start = species_id % len(fallback)
    for step in range(len(fallback)):
        cand = fallback[(fb_start + step) % len(fallback)]
        if cand not in excluded:
            return cand

    raise RuntimeError(f"Exhausted all auto-assigner passive candidates for {rec.symbol} (band={band})")


def assign_all_passives(
    meta: PassiveRepoMetadata,
    overrides: dict[int, str],
) -> list[PassiveAssignment]:
    """Assign validated passives for every active species using curated, auto, and inherited passes.

    Args:
      meta: Loaded repository metadata.
      overrides: Validated curated overrides keyed by canonical species ID.
    Returns:
      Strictly species_id-sorted list of PassiveAssignment records covering all active species.
    Preconditions:
      overrides has passed load_passive_overrides validation against meta.
    Postconditions:
      len(result) == len(meta.records); every active species has a valid, non-colliding passive;
      minor/cosmetic forms without explicit overrides inherit their base passive when legal.
    Edge cases:
      If a base species' passive collides with a variant's vanilla/Balance abilities or violates
      the variant's HIGH-tier aiRating cap, the variant cleanly falls back to auto_assign_passive.
    """
    assigned: dict[int, tuple[str, str]] = {}

    # Pass 1: apply curated overrides and auto-assign all non-minor-variant base species.
    for sid in sorted(meta.records.keys()):
        if sid in overrides:
            assigned[sid] = (overrides[sid], "curated")
        elif sid not in meta.minor_form_base_by_variant:
            assigned[sid] = (auto_assign_passive(sid, meta), "auto")

    # Pass 2: inherit base passives for cosmetic/minor variants without explicit overrides.
    for sid in sorted(meta.minor_form_base_by_variant.keys()):
        if sid in assigned:
            continue
        base_id = meta.minor_form_base_by_variant[sid]
        excluded = get_excluded_abilities_for_species(sid, meta)
        tier = meta.rank_by_id[sid].tier
        band = tier_to_band(tier)

        if base_id in assigned:
            base_ab, _ = assigned[base_id]
            rating_ok = (band != BAND_HIGH) or (meta.ability_ratings.get(base_ab, 0) <= HIGH_TIER_MAX_AI_RATING)
            if base_ab not in excluded and base_ab not in FORBIDDEN_ALWAYS_ABILITIES and rating_ok:
                assigned[sid] = (base_ab, "inherited")
                continue

        # Fallback to deterministic auto-assigner when inheritance collides or violates band caps.
        assigned[sid] = (auto_assign_passive(sid, meta), "auto")

    # Materialize strictly ID-sorted assignment rows with vanilla compile-out fallbacks for ABILITY_CUSTOM_*.
    results: list[PassiveAssignment] = []
    for sid in sorted(meta.records.keys()):
        ab_sym, source = assigned[sid]
        fallback_sym = auto_assign_passive(sid, meta) if ab_sym.startswith("ABILITY_CUSTOM_") else None
        results.append(
            PassiveAssignment(
                species_id=sid,
                species_symbol=meta.records[sid].symbol,
                passive_ability_id=meta.ability_ids[ab_sym],
                passive_ability_symbol=ab_sym,
                tier=meta.rank_by_id[sid].tier,
                source=source,
                fallback_ability_symbol=fallback_sym,
            )
        )
    return results


def render_header(assignments: list[PassiveAssignment]) -> str:
    """Render src/data/custom/generated_passive.h with unique ID-sorted designated initializers.

    Args:
      assignments: PassiveAssignment rows sorted strictly by ascending species_id.
    Returns:
      Complete UTF-8 C header text ending with a single LF newline.
    Preconditions:
      Every entry uses canonical SPECIES_* and ABILITY_* symbols with strictly increasing IDs.
    Postconditions:
      SPECIES_NONE (0), SPECIES_EGG, and inactive slots are omitted (zero-initialized to
      ABILITY_NONE), preventing -Woverride-init errors under -Werror.
    Edge cases:
      Raises ValueError if species IDs are not strictly ascending or symbols repeat.
    """
    seen_syms: set[str] = set()
    prev_id = 0
    curated_count = 0
    entry_lines: list[str] = []

    for row in assignments:
        # Guard: guarantee strict ascending ID order and zero duplicate initializers.
        if row.species_id <= prev_id:
            raise ValueError(
                f"Passive assignments not strictly ascending at {row.species_symbol}: "
                f"{row.species_id} <= {prev_id}"
            )
        if row.species_symbol in seen_syms:
            raise ValueError(f"Duplicate species symbol in passive header: {row.species_symbol}")
        prev_id = row.species_id
        seen_syms.add(row.species_symbol)
        if row.source == "curated":
            curated_count += 1
        if row.passive_ability_symbol.startswith("ABILITY_CUSTOM_"):
            if not row.fallback_ability_symbol or row.fallback_ability_symbol.startswith("ABILITY_CUSTOM_"):
                raise ValueError(
                    f"Missing valid vanilla fallback for custom passive {row.species_symbol} -> {row.passive_ability_symbol}"
                )
            entry_lines.extend([
                "#if CUSTOM_ABILITIES",
                f"    [{row.species_symbol}] = {row.passive_ability_symbol},",
                "#else",
                f"    [{row.species_symbol}] = {row.fallback_ability_symbol},",
                "#endif",
            ])
        else:
            entry_lines.append(f"    [{row.species_symbol}] = {row.passive_ability_symbol},")

    lines = [
        "/* AUTO-GENERATED FILE — DO NOT EDIT DIRECTLY.",
        " * Generated by tools/custom_passive/gen_passive.py.",
        " */",
        "#ifndef GUARD_CUSTOM_GENERATED_PASSIVE_H",
        "#define GUARD_CUSTOM_GENERATED_PASSIVE_H",
        "",
        '#include "constants/abilities.h"',
        '#include "constants/species.h"',
        "",
        f"#define CUSTOM_PASSIVE_ACTIVE_SPECIES_COUNT {len(assignments)}u",
        f"#define CUSTOM_PASSIVE_CURATED_COUNT {curated_count}u",
        "",
        "static const u16 gCustomSpeciesPassiveAbility[NUM_SPECIES] =",
        "{",
        *entry_lines,
        "};",
        "",
        "#endif /* GUARD_CUSTOM_GENERATED_PASSIVE_H */",
        "",
    ]
    return "\n".join(lines)


def render_host_tsv(assignments: list[PassiveAssignment]) -> str:
    """Render the normalized host-side TSV table for mgba-poketopia consumption.

    Args:
      assignments: PassiveAssignment rows sorted strictly by ascending species_id.
    Returns:
      UTF-8 LF-terminated TSV text with header and one row per active species.
    Preconditions:
      assignments are sorted by ascending species_id.
    Postconditions:
      Output starts with the exact 6-column header and ends with a single trailing newline.
    Edge cases:
      Returns header-only text if assignments is empty.
    """
    # Emit fixed 6-column TSV header followed by ID-sorted species rows.
    lines = ["species_id\tspecies_symbol\tpassive_ability_id\tpassive_ability_symbol\ttier\tsource"]
    for row in assignments:
        lines.append(
            f"{row.species_id}\t{row.species_symbol}\t{row.passive_ability_id}\t"
            f"{row.passive_ability_symbol}\t{row.tier}\t{row.source}"
        )
    # Return LF-terminated TSV payload with trailing newline.
    return "\n".join(lines) + "\n"


def compute_band_mean_ratings(
    assignments: list[PassiveAssignment],
    ability_ratings: dict[str, int],
) -> dict[str, float]:
    """Compute mean aiRating per macro-band (LOW=F..C, MID=B..A, HIGH=S..EX).

    Args:
      assignments: Completed PassiveAssignment rows for all active species.
      ability_ratings: ABILITY_* symbol -> integer aiRating map from src/data/abilities.h.
    Returns:
      Dict mapping BAND_LOW, BAND_MID, BAND_HIGH -> arithmetic mean aiRating float.
    Preconditions:
      Every band contains at least one assigned species.
    Postconditions:
      All three band keys are present in the returned dict.
    Edge cases:
      Raises ValueError if any macro-band has zero species.
    """
    # Accumulate aiRating sums and species counts per macro-band.
    sums: dict[str, int] = {BAND_LOW: 0, BAND_MID: 0, BAND_HIGH: 0}
    counts: dict[str, int] = {BAND_LOW: 0, BAND_MID: 0, BAND_HIGH: 0}

    for row in assignments:
        band = tier_to_band(row.tier)
        sums[band] += ability_ratings.get(row.passive_ability_symbol, 0)
        counts[band] += 1

    means: dict[str, float] = {}
    for band in (BAND_LOW, BAND_MID, BAND_HIGH):
        # Guard: avoid ZeroDivisionError if an input subset omits an entire band.
        if counts[band] == 0:
            raise ValueError(f"Macro-band {band} has zero assigned species")
        means[band] = sums[band] / counts[band]
    # Return arithmetic mean aiRating per macro-band.
    return means


def _expect_value_error(label: str, fn) -> None:
    """Assert that callable fn raises ValueError; raise AssertionError otherwise.

    Args:
      label: Short label identifying the negative test fixture.
      fn: Zero-argument callable expected to raise ValueError.
    Returns:
      None.
    Preconditions:
      fn executes one isolated invalid-input scenario.
    Postconditions:
      Returns cleanly only when ValueError is raised.
    Edge cases:
      Non-ValueError exceptions propagate untouched; silent success raises AssertionError.
    """
    try:
        fn()
    except ValueError:
        return
    raise AssertionError(f"Expected ValueError for negative fixture: {label}")


def run_self_test(repo_root: pathlib.Path, overrides_path: pathlib.Path) -> int:
    """Run all real-data invariants, determinism checks, and synthetic negative fixtures.

    Args:
      repo_root: Path to the emerald-poketopia repository root.
      overrides_path: Path to tools/custom_passive/passive_overrides.tsv.
    Returns:
      0 when every invariant and negative fixture passes.
    Preconditions:
      repo_root headers and overrides_path are readable; a C preprocessor is available.
    Postconditions:
      Leaves the repository untouched; synthetic fixtures live solely inside TemporaryDirectory.
    Edge cases:
      Raises AssertionError on any collision, forbidden ability, non-monotonic tier mean,
      non-determinism, or accepted negative fixture.
    """
    meta1 = load_repo_metadata(repo_root)
    overrides1 = load_passive_overrides(overrides_path, meta1)
    assignments1 = assign_all_passives(meta1, overrides1)
    header1 = render_header(assignments1)
    tsv1 = render_host_tsv(assignments1)

    # Check 1: active species coverage, valid ability bounds, and NONE/EGG omission.
    assert len(assignments1) >= 1500, f"Expected >= 1500 active species, got {len(assignments1)}"
    assigned_ids = {row.species_id for row in assignments1}
    assert 0 not in assigned_ids, "SPECIES_NONE (0) must not be assigned a passive"
    egg_id = meta1.species_ids.get("SPECIES_EGG")
    if egg_id is not None:
        assert egg_id not in assigned_ids, "SPECIES_EGG must not be assigned a passive"
    assert "[SPECIES_NONE]" not in header1, "SPECIES_NONE must be omitted from generated header"
    assert "[SPECIES_EGG]" not in header1, "SPECIES_EGG must be omitted from generated header"

    # Check 2 & 3: zero vanilla/Balance collisions, valid bounds, and zero forbidden abilities.
    curated_tiers: set[str] = set()
    source_counts = {"curated": 0, "auto": 0, "inherited": 0}
    custom_rows: list[PassiveAssignment] = []
    for row in assignments1:
        assert 0 < row.passive_ability_id < meta1.abilities_count, (
            f"Ability ID out of range for {row.species_symbol}: {row.passive_ability_id}"
        )
        assert row.passive_ability_symbol not in FORBIDDEN_ALWAYS_ABILITIES, (
            f"FORBIDDEN_ALWAYS_ABILITIES assigned to {row.species_symbol}: {row.passive_ability_symbol}"
        )
        if row.source == "auto":
            assert row.passive_ability_id < meta1.abilities_count_gen9, (
                f"Auto-assigner selected non-vanilla ability for {row.species_symbol}: {row.passive_ability_symbol}"
            )
            assert row.passive_ability_symbol not in FORBIDDEN_AUTO_ONLY_ABILITIES, (
                f"FORBIDDEN_AUTO_ONLY_ABILITIES auto-assigned to {row.species_symbol}: {row.passive_ability_symbol}"
            )
        if row.passive_ability_symbol.startswith("ABILITY_CUSTOM_"):
            custom_rows.append(row)
            assert row.fallback_ability_symbol is not None, (
                f"Missing vanilla fallback for {row.species_symbol} ({row.passive_ability_symbol})"
            )
            fb_id = meta1.ability_ids.get(row.fallback_ability_symbol, 0)
            assert 0 < fb_id < meta1.abilities_count_gen9, (
                f"Invalid vanilla fallback {row.fallback_ability_symbol} (id={fb_id}) for {row.species_symbol}"
            )
            expected_guard = (
                "#if CUSTOM_ABILITIES\n"
                f"    [{row.species_symbol}] = {row.passive_ability_symbol},\n"
                "#else\n"
                f"    [{row.species_symbol}] = {row.fallback_ability_symbol},\n"
                "#endif"
            )
            assert expected_guard in header1, (
                f"Missing #if CUSTOM_ABILITIES fallback block for {row.species_symbol} in generated header"
            )
        excluded = get_excluded_abilities_for_species(row.species_id, meta1)
        assert row.passive_ability_symbol not in excluded, (
            f"Passive collision for {row.species_symbol}: {row.passive_ability_symbol} in {excluded}"
        )
        if tier_to_band(row.tier) == BAND_HIGH:
            rating = meta1.ability_ratings.get(row.passive_ability_symbol, 0)
            assert rating <= HIGH_TIER_MAX_AI_RATING, (
                f"HIGH-tier {row.species_symbol} ({row.tier}) exceeded aiRating <= {HIGH_TIER_MAX_AI_RATING}: "
                f"{row.passive_ability_symbol} ({rating})"
            )
        source_counts[row.source] += 1
        if row.source == "curated":
            curated_tiers.add(row.tier)

    # Verify CUSTOM_ABILITIES curated integration when custom abilities are enabled in enum.
    if meta1.abilities_count > meta1.abilities_count_gen9:
        assert len(custom_rows) >= 8, f"Expected >= 8 ABILITY_CUSTOM_* rows, got {len(custom_rows)}"

    # Verify curated overrides span all 9 Phase A tiers (F..EX).
    all_tiers = {label for _, _, label in gsr.TIER_BOUNDS}
    assert curated_tiers == all_tiers, f"Curated overrides missing tiers: {all_tiers - curated_tiers}"

    # Verify Unown 28-form Balance Mode non-collision and inheritance consistency.
    unown_ids = _parse_unown_form_ids(repo_root, meta1.species_ids)
    by_id = {row.species_id: row for row in assignments1}
    unown_base_passive = by_id[unown_ids[0]].passive_ability_symbol
    for uid in unown_ids:
        assert by_id[uid].passive_ability_symbol == unown_base_passive, (
            f"Unown form {by_id[uid].species_symbol} drifted from base passive {unown_base_passive}"
        )
        assert by_id[uid].passive_ability_symbol != "ABILITY_MAGIC_GUARD", (
            f"Unown form {by_id[uid].species_symbol} collided with Balance Mode ABILITY_MAGIC_GUARD"
        )

    # Check 4: deterministic reproducibility across two full pipeline runs.
    meta2 = load_repo_metadata(repo_root)
    overrides2 = load_passive_overrides(overrides_path, meta2)
    assignments2 = assign_all_passives(meta2, overrides2)
    header2 = render_header(assignments2)
    tsv2 = render_host_tsv(assignments2)
    assert header1 == header2, "Generated C header is not deterministic across two runs"
    assert tsv1 == tsv2, "Generated host TSV is not deterministic across two runs"

    # Check 5: strict inverse tier strength monotonicity.
    band_means = compute_band_mean_ratings(assignments1, meta1.ability_ratings)
    assert band_means[BAND_LOW] > band_means[BAND_MID] > band_means[BAND_HIGH], (
        f"Band mean aiRating monotonicity failed: {band_means}"
    )

    # Check 6: synthetic negative fixtures (11 distinct failure modes).
    with tempfile.TemporaryDirectory() as tmp:
        tmp_dir = pathlib.Path(tmp)

        def write_fixture(name: str, body: str) -> pathlib.Path:
            """Write a temporary passive_overrides TSV fixture with standard header.

            Args:
              name: Filename relative to tmp_dir.
              body: Data row lines without header.
            Returns:
              Absolute path to the created fixture file.
            Preconditions:
              tmp_dir exists and is writable.
            Postconditions:
              Fixture file contains OVERRIDE_TSV_HEADER followed by body.
            Edge cases:
              Overwrites any earlier fixture of the same name.
            """
            path = tmp_dir / name
            path.write_text("\t".join(OVERRIDE_TSV_HEADER) + "\n" + body + "\n", encoding="utf-8")
            return path

        _expect_value_error(
            "unknown species symbol",
            lambda: load_passive_overrides(
                write_fixture("bad_species.tsv", "SPECIES_DOES_NOT_EXIST\tABILITY_ADAPTABILITY\tbad"),
                meta1,
            ),
        )
        _expect_value_error(
            "SPECIES_NONE rejected",
            lambda: load_passive_overrides(
                write_fixture("none_species.tsv", "SPECIES_NONE\tABILITY_ADAPTABILITY\tbad"),
                meta1,
            ),
        )
        _expect_value_error(
            "unknown ability symbol",
            lambda: load_passive_overrides(
                write_fixture("bad_ability.tsv", "SPECIES_CATERPIE\tABILITY_NO_SUCH\tbad"),
                meta1,
            ),
        )
        _expect_value_error(
            "ABILITY_NONE rejected",
            lambda: load_passive_overrides(
                write_fixture("none_ability.tsv", "SPECIES_CATERPIE\tABILITY_NONE\tbad"),
                meta1,
            ),
        )
        _expect_value_error(
            "duplicate species row (including alias collision)",
            lambda: load_passive_overrides(
                write_fixture(
                    "dup_species.tsv",
                    "SPECIES_CHERRIM\tABILITY_CHLOROPHYLL\ta\n"
                    "SPECIES_CHERRIM_OVERCAST\tABILITY_REGENERATOR\tb",
                ),
                meta1,
            ),
        )
        _expect_value_error(
            "vanilla ability overlap rejected",
            lambda: load_passive_overrides(
                write_fixture("vanilla_overlap.tsv", "SPECIES_BUTTERFREE\tABILITY_COMPOUND_EYES\tbad"),
                meta1,
            ),
        )
        _expect_value_error(
            "Balance Mode ability overlap rejected (direct)",
            lambda: load_passive_overrides(
                write_fixture("balance_overlap.tsv", "SPECIES_LEDIAN\tABILITY_TINTED_LENS\tbad"),
                meta1,
            ),
        )
        _expect_value_error(
            "Balance Mode ability overlap rejected (Unown propagated)",
            lambda: load_passive_overrides(
                write_fixture("unown_balance_overlap.tsv", "SPECIES_UNOWN_B\tABILITY_MAGIC_GUARD\tbad"),
                meta1,
            ),
        )
        _expect_value_error(
            "FORBIDDEN_ALWAYS_ABILITIES rejected in overrides",
            lambda: load_passive_overrides(
                write_fixture("forbidden_always.tsv", "SPECIES_CATERPIE\tABILITY_WONDER_GUARD\tbad"),
                meta1,
            ),
        )
        _expect_value_error(
            "HIGH-tier aiRating > 3 rejected in overrides",
            lambda: load_passive_overrides(
                write_fixture("high_tier_cap.tsv", "SPECIES_KYOGRE\tABILITY_ADAPTABILITY\tbad"),
                meta1,
            ),
        )
        _expect_value_error(
            "FORBIDDEN_AUTO_ONLY_ABILITIES rejected on non-LOW tier override",
            lambda: load_passive_overrides(
                write_fixture("auto_only_mid.tsv", "SPECIES_GARCHOMP\tABILITY_HUGE_POWER\tbad"),
                meta1,
            ),
        )
        if meta1.abilities_count > meta1.abilities_count_gen9:
            _expect_value_error(
                "HIGH-tier aiRating > 3 rejected for ABILITY_CUSTOM_* override",
                lambda: load_passive_overrides(
                    write_fixture("high_tier_custom.tsv", "SPECIES_KYOGRE\tABILITY_CUSTOM_FROST_AURA\tbad"),
                    meta1,
                ),
            )

    print(
        "gen_passive --self-test PASSED: "
        f"active={len(assignments1)}, curated={source_counts['curated']}, "
        f"custom={len(custom_rows)}, inherited={source_counts['inherited']}, auto={source_counts['auto']}, "
        f"mean_aiRating[F..C]={band_means[BAND_LOW]:.3f}, "
        f"mean_aiRating[B..A]={band_means[BAND_MID]:.3f}, "
        f"mean_aiRating[S..EX]={band_means[BAND_HIGH]:.3f}, "
        f"negative_fixtures={12 if meta1.abilities_count > meta1.abilities_count_gen9 else 11}"
    )
    return 0


def main() -> int:
    """CLI entry point for passive header generation, host TSV export, and self-tests.

    Args:
      None (reads sys.argv via argparse).
    Returns:
      Process exit code (0 on success).
    Preconditions:
      Invoked from repository root or supplied with --repo-root pointing to a valid checkout.
    Postconditions:
      Unless --self-test is set, atomically writes --output only when contents change and
      optionally writes --out-tsv.
    Edge cases:
      When --overrides is omitted, defaults to <repo-root>/tools/custom_passive/passive_overrides.tsv.
    """
    parser = argparse.ArgumentParser(
        description="Generate ROM-const Passive Ability lookup table and optional host TSV."
    )
    parser.add_argument("--repo-root", type=pathlib.Path, default=pathlib.Path("."))
    parser.add_argument("--overrides", type=pathlib.Path, default=None)
    parser.add_argument(
        "--output",
        type=pathlib.Path,
        default=pathlib.Path("src/data/custom/generated_passive.h"),
    )
    parser.add_argument("--out-tsv", type=pathlib.Path, default=None)
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()

    repo_root = args.repo_root.resolve()
    overrides_path = (
        args.overrides.resolve()
        if args.overrides is not None
        else (repo_root / "tools" / "custom_passive" / "passive_overrides.tsv")
    )

    # Self-test mode validates repo invariants and synthetic fixtures without modifying workspace files.
    if args.self_test:
        return run_self_test(repo_root, overrides_path)

    # Full generation mode: load metadata, validate overrides, assign all species, and write outputs atomically.
    meta = load_repo_metadata(repo_root)
    overrides = load_passive_overrides(overrides_path, meta)
    assignments = assign_all_passives(meta, overrides)
    header_text = render_header(assignments)
    gsr.write_atomic_if_changed(args.output, header_text)
    if args.out_tsv is not None:
        gsr.write_atomic_if_changed(args.out_tsv, render_host_tsv(assignments))
    # Return 0 after all requested artifacts have been verified and persisted.
    return 0


if __name__ == "__main__":
    sys.exit(main())

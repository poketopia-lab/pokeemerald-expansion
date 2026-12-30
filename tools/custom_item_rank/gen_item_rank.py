#!/usr/bin/env python3
"""Validate Poketopia item rank TSV and generate ROM const item pack/rank header.

Inputs:
  - tools/custom_item_rank/item_rank.tsv
    (item, category, rank_tier, pack_id, gate, bp_override, rank_source, note)
  - src/data/items.h
    (verifies item existence, zero Key/Mail/non-battle leakage, and 100% coverage
     of all 353 competitive held items including 92 Mega Stones, 35 Z-Crystals,
     and 47 battle-effect Berries)
  - src/data/pokemon/form_change_tables.h
    (resolves each Mega Stone to its battle Mega Evolution target species)
  - src/data/custom/generated_species_rank.h
    (verifies AUTO_MEGA_SD_MAX rows against max(BASE_S_NORMAL, BASE_D_NORMAL))

Output:
  - src/data/custom/generated_item_packs.h (gitignored, ROM const)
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
    "item",
    "category",
    "rank_tier",
    "pack_id",
    "gate",
    "bp_override",
    "rank_source",
    "note",
)

# Ordered pack IDs matching COLOSSEUM_ITEM_PACK_* indices [0..15].
PACK_ORDER: tuple[str, ...] = (
    "ITEM_1",
    "ITEM_2",
    "ITEM_3",
    "ITEM_4",
    "BERRY_1",
    "BERRY_2",
    "BERRY_3",
    "MEGA_1",
    "MEGA_2",
    "MEGA_3",
    "MEGA_4",
    "MEGA_5",
    "Z_1",
    "Z_2",
    "Z_3",
    "LEGEND_GEAR",
)

# Expected (category, gate) contract for each pack so TSV rows stay aligned with sShopDefs.
PACK_CONTRACT: dict[str, tuple[str, str]] = {
    "ITEM_1": ("GENERAL", "NONE"),
    "ITEM_2": ("GENERAL", "NONE"),
    "ITEM_3": ("GENERAL", "CLEAR_1"),
    "ITEM_4": ("GENERAL", "CLEAR_2"),
    "BERRY_1": ("BERRY", "NONE"),
    "BERRY_2": ("BERRY", "CLEAR_1"),
    "BERRY_3": ("BERRY", "CLEAR_2"),
    "MEGA_1": ("MEGA", "NONE"),
    "MEGA_2": ("MEGA", "NONE"),
    "MEGA_3": ("MEGA", "CLEAR_1"),
    "MEGA_4": ("MEGA", "CLEAR_2"),
    "MEGA_5": ("MEGA", "CASTLE_OR_3"),
    "Z_1": ("Z_CRYSTAL", "NONE"),
    "Z_2": ("Z_CRYSTAL", "CLEAR_1"),
    "Z_3": ("Z_CRYSTAL", "CLEAR_2"),
    "LEGEND_GEAR": ("LEGEND_GEAR", "CASTLE_CLEAR"),
}

VALID_CATEGORIES: frozenset[str] = frozenset({"GENERAL", "BERRY", "MEGA", "Z_CRYSTAL", "LEGEND_GEAR"})
VALID_GATES: frozenset[str] = frozenset({"NONE", "CLEAR_1", "CLEAR_2", "CASTLE_OR_3", "CASTLE_CLEAR"})
VALID_RANK_SOURCES: frozenset[str] = frozenset({"AUTO_MEGA_SD_MAX", "MANUAL", "OVERRIDE"})

TIER_TO_ENUM: dict[str, str] = {
    "D": "CUSTOM_ITEM_RANK_D",
    "C": "CUSTOM_ITEM_RANK_C",
    "B": "CUSTOM_ITEM_RANK_B",
    "A": "CUSTOM_ITEM_RANK_A",
    "S": "CUSTOM_ITEM_RANK_S",
    "EX": "CUSTOM_ITEM_RANK_EX",
}

TIER_SORT_ORDER: dict[str, int] = {
    "D": 1,
    "C": 2,
    "B": 3,
    "A": 4,
    "S": 5,
    "EX": 6,
}

# Individual BP prices by competitive rank tier (overridable per row via bp_override).
TIER_DEFAULT_BP: dict[str, int] = {
    "D": 3,
    "C": 5,
    "B": 8,
    "A": 12,
    "S": 16,
    "EX": 20,
}

CATEGORY_SORT_ORDER: dict[str, int] = {
    "GENERAL": 0,
    "BERRY": 1,
    "MEGA": 2,
    "Z_CRYSTAL": 3,
    "LEGEND_GEAR": 4,
}

CATEGORY_TO_ENUM: dict[str, str] = {
    "GENERAL": "CUSTOM_BATTLE_ITEM_CAT_GENERAL",
    "BERRY": "CUSTOM_BATTLE_ITEM_CAT_BERRY",
    "MEGA": "CUSTOM_BATTLE_ITEM_CAT_MEGA",
    "Z_CRYSTAL": "CUSTOM_BATTLE_ITEM_CAT_Z_CRYSTAL",
    "LEGEND_GEAR": "CUSTOM_BATTLE_ITEM_CAT_LEGEND_GEAR",
}

# Effect-similarity sub-group ordering and C enum names matching
# enum CustomBattleItemSubGroup in include/custom/colosseum.h.
SUBGROUP_ORDER: dict[str, int] = {
    "CORE_STAPLE": 1,
    "CHOICE": 2,
    "DEFENSE_GUARD": 3,
    "SWITCH_DISRUPT": 4,
    "STAT_TRIGGER": 5,
    "MOVE_MOD": 6,
    "FIELD_WEATHER": 7,
    "TYPE_BOOST": 8,
    "GEM": 9,
    "SPECIES_SIG": 10,
    "MEMORY": 11,
    "DRIVE": 12,
    "BERRY_HEAL": 13,
    "BERRY_STATUS": 14,
    "BERRY_RESIST": 15,
    "BERRY_PINCH": 16,
    "MEGA": 17,
    "Z_GENERIC": 18,
    "Z_SIGNATURE": 19,
    "LEGEND_SIG": 20,
    "PLATE": 21,
}

SUBGROUP_TO_ENUM: dict[str, str] = {
    name: f"CUSTOM_ITEM_SUB_{name}" for name in SUBGROUP_ORDER
}

GENERAL_SUBGROUP_SETS: dict[str, frozenset[str]] = {
    "CORE_STAPLE": frozenset({
        "ITEM_LIFE_ORB",
        "ITEM_ASSAULT_VEST",
        "ITEM_LEFTOVERS",
        "ITEM_ROCKY_HELMET",
        "ITEM_FOCUS_SASH",
        "ITEM_EVIOLITE",
        "ITEM_HEAVY_DUTY_BOOTS",
        "ITEM_BOOSTER_ENERGY",
    }),
    "CHOICE": frozenset({
        "ITEM_CHOICE_BAND",
        "ITEM_CHOICE_SPECS",
        "ITEM_CHOICE_SCARF",
    }),
    "DEFENSE_GUARD": frozenset({
        "ITEM_COVERT_CLOAK",
        "ITEM_CLEAR_AMULET",
        "ITEM_ABILITY_SHIELD",
        "ITEM_SAFETY_GOGGLES",
        "ITEM_PROTECTIVE_PADS",
        "ITEM_AIR_BALLOON",
        "ITEM_UTILITY_UMBRELLA",
        "ITEM_FOCUS_BAND",
        "ITEM_BRIGHT_POWDER",
        "ITEM_LAX_INCENSE",
        "ITEM_BLACK_SLUDGE",
        "ITEM_SHELL_BELL",
        "ITEM_BIG_ROOT",
        "ITEM_BERRY_JUICE",
    }),
    "SWITCH_DISRUPT": frozenset({
        "ITEM_EJECT_BUTTON",
        "ITEM_EJECT_PACK",
        "ITEM_RED_CARD",
        "ITEM_SHED_SHELL",
        "ITEM_IRON_BALL",
        "ITEM_LAGGING_TAIL",
        "ITEM_FULL_INCENSE",
        "ITEM_RING_TARGET",
        "ITEM_STICKY_BARB",
        "ITEM_BINDING_BAND",
        "ITEM_GRIP_CLAW",
        "ITEM_DESTINY_KNOT",
        "ITEM_FLOAT_STONE",
    }),
    "STAT_TRIGGER": frozenset({
        "ITEM_WEAKNESS_POLICY",
        "ITEM_WHITE_HERB",
        "ITEM_POWER_HERB",
        "ITEM_MENTAL_HERB",
        "ITEM_MIRROR_HERB",
        "ITEM_THROAT_SPRAY",
        "ITEM_ADRENALINE_ORB",
        "ITEM_BLUNDER_POLICY",
        "ITEM_ROOM_SERVICE",
        "ITEM_ABSORB_BULB",
        "ITEM_CELL_BATTERY",
        "ITEM_LUMINOUS_MOSS",
        "ITEM_SNOWBALL",
        "ITEM_FLAME_ORB",
        "ITEM_TOXIC_ORB",
        "ITEM_BERSERK_GENE",
    }),
    "MOVE_MOD": frozenset({
        "ITEM_EXPERT_BELT",
        "ITEM_MUSCLE_BAND",
        "ITEM_WISE_GLASSES",
        "ITEM_METRONOME",
        "ITEM_LOADED_DICE",
        "ITEM_PUNCHING_GLOVE",
        "ITEM_WIDE_LENS",
        "ITEM_ZOOM_LENS",
        "ITEM_SCOPE_LENS",
        "ITEM_RAZOR_CLAW",
        "ITEM_KINGS_ROCK",
        "ITEM_RAZOR_FANG",
        "ITEM_QUICK_CLAW",
    }),
    "FIELD_WEATHER": frozenset({
        "ITEM_HEAT_ROCK",
        "ITEM_DAMP_ROCK",
        "ITEM_SMOOTH_ROCK",
        "ITEM_ICY_ROCK",
        "ITEM_TERRAIN_EXTENDER",
        "ITEM_LIGHT_CLAY",
        "ITEM_ELECTRIC_SEED",
        "ITEM_GRASSY_SEED",
        "ITEM_MISTY_SEED",
        "ITEM_PSYCHIC_SEED",
    }),
    "TYPE_BOOST": frozenset({
        "ITEM_SILK_SCARF",
        "ITEM_CHARCOAL",
        "ITEM_MYSTIC_WATER",
        "ITEM_MAGNET",
        "ITEM_MIRACLE_SEED",
        "ITEM_NEVER_MELT_ICE",
        "ITEM_BLACK_BELT",
        "ITEM_POISON_BARB",
        "ITEM_SOFT_SAND",
        "ITEM_SHARP_BEAK",
        "ITEM_TWISTED_SPOON",
        "ITEM_SILVER_POWDER",
        "ITEM_HARD_STONE",
        "ITEM_SPELL_TAG",
        "ITEM_DRAGON_FANG",
        "ITEM_BLACK_GLASSES",
        "ITEM_METAL_COAT",
        "ITEM_FAIRY_FEATHER",
        "ITEM_ODD_INCENSE",
        "ITEM_ROCK_INCENSE",
        "ITEM_ROSE_INCENSE",
        "ITEM_SEA_INCENSE",
        "ITEM_WAVE_INCENSE",
    }),
    "SPECIES_SIG": frozenset({
        "ITEM_LIGHT_BALL",
        "ITEM_THICK_CLUB",
        "ITEM_LEEK",
        "ITEM_LUCKY_PUNCH",
        "ITEM_DEEP_SEA_TOOTH",
        "ITEM_DEEP_SEA_SCALE",
        "ITEM_METAL_POWDER",
        "ITEM_QUICK_POWDER",
    }),
}

BERRY_HEAL_ITEMS: frozenset[str] = frozenset({
    "ITEM_SITRUS_BERRY",
    "ITEM_FIGY_BERRY",
    "ITEM_WIKI_BERRY",
    "ITEM_MAGO_BERRY",
    "ITEM_AGUAV_BERRY",
    "ITEM_IAPAPA_BERRY",
    "ITEM_ORAN_BERRY",
    "ITEM_ENIGMA_BERRY",
    "ITEM_LEPPA_BERRY",
})

BERRY_STATUS_ITEMS: frozenset[str] = frozenset({
    "ITEM_LUM_BERRY",
    "ITEM_CHERI_BERRY",
    "ITEM_CHESTO_BERRY",
    "ITEM_PECHA_BERRY",
    "ITEM_RAWST_BERRY",
    "ITEM_ASPEAR_BERRY",
    "ITEM_PERSIM_BERRY",
})

BERRY_RESIST_ITEMS: frozenset[str] = frozenset({
    "ITEM_OCCA_BERRY",
    "ITEM_PASSHO_BERRY",
    "ITEM_WACAN_BERRY",
    "ITEM_RINDO_BERRY",
    "ITEM_YACHE_BERRY",
    "ITEM_CHOPLE_BERRY",
    "ITEM_KEBIA_BERRY",
    "ITEM_SHUCA_BERRY",
    "ITEM_COBA_BERRY",
    "ITEM_PAYAPA_BERRY",
    "ITEM_TANGA_BERRY",
    "ITEM_CHARTI_BERRY",
    "ITEM_KASIB_BERRY",
    "ITEM_HABAN_BERRY",
    "ITEM_COLBUR_BERRY",
    "ITEM_BABIRI_BERRY",
    "ITEM_CHILAN_BERRY",
    "ITEM_ROSELI_BERRY",
})

BERRY_PINCH_ITEMS: frozenset[str] = frozenset({
    "ITEM_LIECHI_BERRY",
    "ITEM_GANLON_BERRY",
    "ITEM_SALAC_BERRY",
    "ITEM_PETAYA_BERRY",
    "ITEM_APICOT_BERRY",
    "ITEM_LANSAT_BERRY",
    "ITEM_STARF_BERRY",
    "ITEM_MICLE_BERRY",
    "ITEM_CUSTAP_BERRY",
    "ITEM_KEE_BERRY",
    "ITEM_MARANGA_BERRY",
    "ITEM_JABOCA_BERRY",
    "ITEM_ROWAP_BERRY",
})

Z_GENERIC_ITEMS: frozenset[str] = frozenset({
    "ITEM_NORMALIUM_Z",
    "ITEM_FIRIUM_Z",
    "ITEM_WATERIUM_Z",
    "ITEM_ELECTRIUM_Z",
    "ITEM_GRASSIUM_Z",
    "ITEM_ICIUM_Z",
    "ITEM_FIGHTINIUM_Z",
    "ITEM_POISONIUM_Z",
    "ITEM_GROUNDIUM_Z",
    "ITEM_FLYINIUM_Z",
    "ITEM_PSYCHIUM_Z",
    "ITEM_BUGINIUM_Z",
    "ITEM_ROCKIUM_Z",
    "ITEM_GHOSTIUM_Z",
    "ITEM_DRAGONIUM_Z",
    "ITEM_DARKINIUM_Z",
    "ITEM_STEELIUM_Z",
    "ITEM_FAIRIUM_Z",
})


def resolve_item_subgroup(row: ItemRankRow) -> str:
    """Resolve the effect-similarity sub-group key for a validated catalog item.

    Args:
      row: Validated ItemRankRow from item_rank.tsv.
    Returns:
      Sub-group key present in SUBGROUP_ORDER / SUBGROUP_TO_ENUM.
    Raises:
      ValueError: If an item is missing from explicit sub-group tables or mapped ambiguously.
    """
    if row.category == "MEGA":
        return "MEGA"
    if row.category == "Z_CRYSTAL":
        return "Z_GENERIC" if row.item in Z_GENERIC_ITEMS else "Z_SIGNATURE"
    if row.category == "LEGEND_GEAR":
        return "PLATE" if row.item.endswith("_PLATE") else "LEGEND_SIG"
    if row.category == "BERRY":
        if row.item in BERRY_HEAL_ITEMS:
            return "BERRY_HEAL"
        if row.item in BERRY_STATUS_ITEMS:
            return "BERRY_STATUS"
        if row.item in BERRY_RESIST_ITEMS:
            return "BERRY_RESIST"
        if row.item in BERRY_PINCH_ITEMS:
            return "BERRY_PINCH"
        raise ValueError(f"Unclassified BERRY item '{row.item}'")
    if row.category == "GENERAL":
        if row.item.endswith("_GEM"):
            return "GEM"
        if row.item.endswith("_MEMORY"):
            return "MEMORY"
        if row.item.endswith("_DRIVE"):
            return "DRIVE"
        matched = [sg for sg, members in GENERAL_SUBGROUP_SETS.items() if row.item in members]
        if len(matched) == 1:
            return matched[0]
        if len(matched) > 1:
            raise ValueError(f"Ambiguous GENERAL sub-groups for '{row.item}': {matched}")
        raise ValueError(f"Unclassified GENERAL item '{row.item}'")
    raise ValueError(f"Unsupported category '{row.category}' for '{row.item}'")

GATE_SORT_ORDER: dict[str, int] = {
    "NONE": 0,
    "CLEAR_1": 1,
    "CLEAR_2": 2,
    "CASTLE_OR_3": 3,
    "CASTLE_CLEAR": 4,
}

GATE_TO_ENUM: dict[str, str] = {
    "NONE": "CUSTOM_COLOSSEUM_SHOP_GATE_NONE",
    "CLEAR_1": "CUSTOM_COLOSSEUM_SHOP_GATE_CLEAR_1",
    "CLEAR_2": "CUSTOM_COLOSSEUM_SHOP_GATE_CLEAR_2",
    "CASTLE_OR_3": "CUSTOM_COLOSSEUM_SHOP_GATE_CASTLE_OR_3",
    "CASTLE_CLEAR": "CUSTOM_COLOSSEUM_SHOP_GATE_CASTLE_CLEAR",
}

MEGA_PACK_IDS: frozenset[str] = frozenset({"MEGA_1", "MEGA_2", "MEGA_3", "MEGA_4", "MEGA_5"})
Z_PACK_IDS: frozenset[str] = frozenset({"Z_1", "Z_2", "Z_3"})
BERRY_PACK_IDS: frozenset[str] = frozenset({"BERRY_1", "BERRY_2", "BERRY_3"})

# Form-change battle items whose holdEffect is HOLD_EFFECT_NONE in upstream items.h.
SPECIAL_BATTLE_ITEMS_WITHOUT_HOLD_EFFECT: frozenset[str] = frozenset({
    "ITEM_RUSTED_SWORD",
    "ITEM_RUSTED_SHIELD",
})

# Non-battle, training, overworld, and e-Reader items explicitly excluded from competitive packs.
EXCLUDED_NON_BATTLE_ITEMS: frozenset[str] = frozenset({
    "ITEM_SMOKE_BALL",
    "ITEM_AMULET_COIN",
    "ITEM_LUCK_INCENSE",
    "ITEM_SOOTHE_BELL",
    "ITEM_LUCKY_EGG",
    "ITEM_MACHO_BRACE",
    "ITEM_POWER_ANKLET",
    "ITEM_POWER_BAND",
    "ITEM_POWER_BELT",
    "ITEM_POWER_BRACER",
    "ITEM_POWER_LENS",
    "ITEM_POWER_WEIGHT",
    "ITEM_EVERSTONE",
    "ITEM_CLEANSE_TAG",
    "ITEM_PURE_INCENSE",
    "ITEM_ENIGMA_BERRY_E_READER",
})


@dataclass(frozen=True)
class ItemMeta:
    """Minimal item classification parsed directly from src/data/items.h."""

    name: str
    pocket: str
    hold_effect: str
    is_mail: bool


@dataclass(frozen=True)
class ItemRankRow:
    """Single validated row parsed from tools/custom_item_rank/item_rank.tsv."""

    item: str
    category: str
    rank_tier: str
    pack_id: str
    gate: str
    bp_override: str
    rank_source: str
    note: str


def compute_mega_auto_tier(max_sd_cost: int) -> tuple[str, str, str]:
    """Map a Mega form's max(S_NORMAL, D_NORMAL) quarter-cost to (pack_id, rank_tier, gate).

    Thresholds follow the PR #108 species rank distribution so Charizard X (21u)
    lands in MEGA_3 and Charizard Y (24u) lands in MEGA_4 automatically.

    Args:
      max_sd_cost: Quarter-point cost max(BASE_S_NORMAL, BASE_D_NORMAL) for the Mega species.
    Returns:
      Tuple of (pack_id, rank_tier, gate).
    Raises:
      ValueError: If max_sd_cost is not positive.
    """
    # Reject sentinel/unranked species before computing bucket thresholds.
    if max_sd_cost <= 0:
        raise ValueError(f"Invalid Mega max_sd_cost: {max_sd_cost}")

    if max_sd_cost <= 14:
        return ("MEGA_1", "D", "NONE")
    if max_sd_cost <= 17:
        return ("MEGA_2", "C", "NONE")
    if max_sd_cost <= 21:
        return ("MEGA_3", "B", "CLEAR_1")
    if max_sd_cost <= 26:
        return ("MEGA_4", "A", "CLEAR_2")
    return ("MEGA_5", "S", "CASTLE_OR_3")


def _parse_items_header(items_h_path: pathlib.Path) -> dict[str, ItemMeta]:
    """Parse src/data/items.h designated initializers into an ItemMeta dictionary.

    Args:
      items_h_path: Path to src/data/items.h.
    Returns:
      Mapping from ITEM_* symbol to ItemMeta.
    Raises:
      FileNotFoundError: If src/data/items.h does not exist.
      ValueError: If no ITEM_* entries could be parsed.
    """
    # Fail fast when repository path is misconfigured.
    if not items_h_path.is_file():
        raise FileNotFoundError(f"items.h not found: {items_h_path}")

    text = items_h_path.read_text(encoding="utf-8")
    pat = re.compile(r"\[(ITEM_[A-Z0-9_]+)\]\s*=\s*\{(.*?)\n\s*\},", re.DOTALL)
    items: dict[str, ItemMeta] = {}

    # Extract pocket, holdEffect, and mail flag for every non-NONE item definition.
    for m in pat.finditer(text):
        sym, body = m.group(1), m.group(2)
        if sym == "ITEM_NONE":
            continue
        pkt_m = re.search(r"\.pocket\s*=\s*(POCKET_[A-Z0-9_]+)", body)
        he_m = re.search(r"\.holdEffect\s*=\s*(HOLD_EFFECT_[A-Z0-9_]+)", body)
        type_m = re.search(r"\.type\s*=\s*(ITEM_USE_[A-Z0-9_]+)", body)
        pocket = pkt_m.group(1) if pkt_m else "POCKET_NONE"
        hold_effect = he_m.group(1) if he_m else "HOLD_EFFECT_NONE"
        is_mail = (type_m is not None and type_m.group(1) == "ITEM_USE_MAIL")
        items[sym] = ItemMeta(name=sym, pocket=pocket, hold_effect=hold_effect, is_mail=is_mail)

    # Guard against upstream formatting changes breaking regex extraction.
    if not items:
        raise ValueError(f"No [ITEM_*] entries parsed from {items_h_path}")
    return items


def _parse_mega_stone_targets(form_change_path: pathlib.Path) -> dict[str, str]:
    """Resolve each Mega Stone ITEM_* to its Mega Evolution SPECIES_* target.

    Args:
      form_change_path: Path to src/data/pokemon/form_change_tables.h.
    Returns:
      Mapping from Mega Stone ITEM_* symbol to its Mega SPECIES_* symbol.
    Raises:
      FileNotFoundError: If form_change_tables.h does not exist.
      ValueError: If no Mega Evolution item mappings are found.
    """
    # Fail fast when form_change_tables.h is unavailable.
    if not form_change_path.is_file():
        raise FileNotFoundError(f"form_change_tables.h not found: {form_change_path}")

    text = form_change_path.read_text(encoding="utf-8")
    mapping: dict[str, str] = {}
    for m in re.finditer(
        r"FORM_CHANGE_BATTLE_MEGA_EVOLUTION_ITEM,\s*(SPECIES_[A-Z0-9_]+),\s*(ITEM_[A-Z0-9_]+)",
        text,
    ):
        target_species, item_sym = m.group(1), m.group(2)
        if item_sym not in mapping:
            mapping[item_sym] = target_species

    # Guard against empty extraction on upstream refactors.
    if not mapping:
        raise ValueError(f"No Mega Evolution item mappings parsed from {form_change_path}")
    return mapping


def _parse_species_sd_normal_max(species_rank_h_path: pathlib.Path) -> dict[str, int]:
    """Parse max(BASE_S_NORMAL, BASE_D_NORMAL) per species from generated_species_rank.h.

    Args:
      species_rank_h_path: Path to src/data/custom/generated_species_rank.h.
    Returns:
      Mapping from SPECIES_* symbol to max(S_NORMAL, D_NORMAL) quarter-point cost.
    Raises:
      FileNotFoundError: If generated_species_rank.h has not been generated yet.
      ValueError: If S_NORMAL or D_NORMAL base tables cannot be parsed.
    """
    # Require generated_species_rank.h so Makefile ordering errors fail loudly.
    if not species_rank_h_path.is_file():
        raise FileNotFoundError(f"generated_species_rank.h not found: {species_rank_h_path}")

    text = species_rank_h_path.read_text(encoding="utf-8")
    m_base = re.search(
        r"static const u8 sCustomSpeciesBaseCost\[[^\]]+\]\[NUM_SPECIES\]\s*=\s*\{(.*?)\n\};",
        text,
        re.DOTALL,
    )
    if m_base is None:
        raise ValueError(f"sCustomSpeciesBaseCost table not found in {species_rank_h_path}")

    body = m_base.group(1)
    ctxs = list(re.finditer(r"\[([A-Z0-9_]+)\]\s*=\s*\{", body))
    parsed: dict[str, dict[str, int]] = {}
    for idx, cm in enumerate(ctxs):
        end = ctxs[idx + 1].start() if idx + 1 < len(ctxs) else len(body)
        chunk = body[cm.end() : end]
        parsed[cm.group(1)] = {
            mm.group(1): int(mm.group(2))
            for mm in re.finditer(r"\[(SPECIES_[A-Z0-9_]+)\]\s*=\s*(\d+)u", chunk)
        }

    s_map = parsed.get("CUSTOM_SPECIES_RANK_BASE_S_NORMAL")
    d_map = parsed.get("CUSTOM_SPECIES_RANK_BASE_D_NORMAL")
    if not s_map or not d_map:
        raise ValueError("Missing S_NORMAL or D_NORMAL entries in sCustomSpeciesBaseCost")

    all_species = set(s_map) | set(d_map)
    return {sp: max(s_map.get(sp, 0), d_map.get(sp, 0)) for sp in all_species}


def _read_item_rank_tsv(path: pathlib.Path) -> list[ItemRankRow]:
    """Read and structurally validate tools/custom_item_rank/item_rank.tsv.

    Args:
      path: Path to item_rank.tsv.
    Returns:
      Ordered list of ItemRankRow entries.
    Raises:
      FileNotFoundError: If path does not exist.
      ValueError: On header mismatch, malformed columns, invalid enums, or duplicate items.
    """
    # Fail fast when TSV正本 is missing.
    if not path.is_file():
        raise FileNotFoundError(f"item_rank.tsv not found: {path}")

    rows: list[ItemRankRow] = []
    seen_items: dict[str, int] = {}
    header_seen = False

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

        item, category, rank_tier, pack_id, gate, bp_override, rank_source, note = (
            c.strip() for c in cells
        )
        if not re.fullmatch(r"ITEM_[A-Z0-9_]+", item) or item == "ITEM_NONE":
            raise ValueError(f"{path}:{line_no}: invalid item symbol '{item}'")
        if item in seen_items:
            raise ValueError(f"{path}:{line_no}: duplicate item '{item}' (first seen on line {seen_items[item]})")
        if category not in VALID_CATEGORIES:
            raise ValueError(f"{path}:{line_no}: invalid category '{category}'")
        if rank_tier not in TIER_TO_ENUM:
            raise ValueError(f"{path}:{line_no}: invalid rank_tier '{rank_tier}'")
        if pack_id not in PACK_CONTRACT:
            raise ValueError(f"{path}:{line_no}: unknown pack_id '{pack_id}'")
        if gate not in VALID_GATES:
            raise ValueError(f"{path}:{line_no}: invalid gate '{gate}'")
        if bp_override and not bp_override.isdigit():
            raise ValueError(f"{path}:{line_no}: bp_override must be empty or integer, got '{bp_override}'")
        if rank_source not in VALID_RANK_SOURCES:
            raise ValueError(f"{path}:{line_no}: invalid rank_source '{rank_source}'")
        if rank_source == "OVERRIDE" and not note:
            raise ValueError(f"{path}:{line_no}: OVERRIDE row '{item}' requires a non-empty note")

        expected_cat, expected_gate = PACK_CONTRACT[pack_id]
        if category != expected_cat:
            raise ValueError(
                f"{path}:{line_no}: item '{item}' in pack '{pack_id}' must use category '{expected_cat}', got '{category}'"
            )
        if gate != expected_gate:
            raise ValueError(
                f"{path}:{line_no}: item '{item}' in pack '{pack_id}' must use gate '{expected_gate}', got '{gate}'"
            )

        seen_items[item] = line_no
        rows.append(
            ItemRankRow(
                item=item,
                category=category,
                rank_tier=rank_tier,
                pack_id=pack_id,
                gate=gate,
                bp_override=bp_override,
                rank_source=rank_source,
                note=note,
            )
        )

    if not header_seen:
        raise ValueError(f"{path}: missing required header {TSV_HEADER}")
    return rows


def validate_rows(
    rows: list[ItemRankRow],
    items_meta: dict[str, ItemMeta],
    mega_targets: dict[str, str],
    species_sd_max: dict[str, int],
) -> tuple[dict[str, list[ItemRankRow]], int, int, int]:
    """Validate full 353-item coverage, category rules, and AUTO_MEGA_SD_MAX alignment.

    Args:
      rows: Parsed ItemRankRow entries from item_rank.tsv.
      items_meta: Parsed src/data/items.h metadata.
      mega_targets: Mega Stone ITEM_* -> Mega SPECIES_* mapping.
      species_sd_max: SPECIES_* -> max(S_NORMAL, D_NORMAL) quarter-point cost mapping.
    Returns:
      Tuple (packs_by_id, mega_count, z_count, berry_count).
    Raises:
      ValueError: On unknown/excluded/missing/misclassified items or AUTO_MEGA_SD_MAX drift.
    """
    # Compute exact expected competitive held-item populations directly from items.h.
    expected_megas = {
        sym for sym, meta in items_meta.items() if meta.hold_effect == "HOLD_EFFECT_MEGA_STONE"
    }
    expected_z = {
        sym for sym, meta in items_meta.items() if meta.hold_effect == "HOLD_EFFECT_Z_CRYSTAL"
    }
    expected_berries = {
        sym
        for sym, meta in items_meta.items()
        if meta.pocket == "POCKET_BERRIES"
        and meta.hold_effect != "HOLD_EFFECT_NONE"
        and sym not in EXCLUDED_NON_BATTLE_ITEMS
    }
    expected_all_battle = {
        sym
        for sym, meta in items_meta.items()
        if sym not in EXCLUDED_NON_BATTLE_ITEMS
        and meta.pocket != "POCKET_KEY_ITEMS"
        and not meta.is_mail
        and (
            meta.hold_effect != "HOLD_EFFECT_NONE"
            or sym in SPECIAL_BATTLE_ITEMS_WITHOUT_HOLD_EFFECT
        )
    }

    packs: dict[str, list[ItemRankRow]] = {pid: [] for pid in PACK_ORDER}
    actual_all: set[str] = set()
    actual_megas: set[str] = set()
    actual_z: set[str] = set()
    actual_berries: set[str] = set()

    for row in rows:
        meta = items_meta.get(row.item)
        if meta is None:
            raise ValueError(f"Unknown item '{row.item}' in pack '{row.pack_id}'")
        if row.item in EXCLUDED_NON_BATTLE_ITEMS:
            raise ValueError(f"Excluded non-battle item '{row.item}' found in pack '{row.pack_id}'")
        if meta.pocket == "POCKET_KEY_ITEMS" or meta.is_mail:
            raise ValueError(f"Ineligible Key/Mail item '{row.item}' found in pack '{row.pack_id}'")

        # Enforce strict category boundaries for Mega Stones, Z-Crystals, and Battle Berries.
        if meta.hold_effect == "HOLD_EFFECT_MEGA_STONE":
            if row.pack_id not in MEGA_PACK_IDS:
                raise ValueError(f"Mega Stone '{row.item}' must belong to MEGA_1..MEGA_5, found in '{row.pack_id}'")
            actual_megas.add(row.item)
            if row.rank_source == "AUTO_MEGA_SD_MAX":
                tgt = mega_targets.get(row.item)
                if tgt is None:
                    raise ValueError(f"Mega Stone '{row.item}' missing from form_change_tables.h")
                sd_max = species_sd_max.get(tgt, 0)
                exp_pack, exp_tier, exp_gate = compute_mega_auto_tier(sd_max)
                if (row.pack_id, row.rank_tier, row.gate) != (exp_pack, exp_tier, exp_gate):
                    raise ValueError(
                        f"AUTO_MEGA_SD_MAX mismatch for '{row.item}' ({tgt} maxSD={sd_max}u): "
                        f"expected {(exp_pack, exp_tier, exp_gate)}, got {(row.pack_id, row.rank_tier, row.gate)}"
                    )
        elif row.pack_id in MEGA_PACK_IDS:
            raise ValueError(f"Non-Mega Stone '{row.item}' cannot be placed in '{row.pack_id}'")
        elif row.rank_source == "AUTO_MEGA_SD_MAX":
            raise ValueError(f"Non-Mega Stone '{row.item}' cannot use rank_source AUTO_MEGA_SD_MAX")

        if meta.hold_effect == "HOLD_EFFECT_Z_CRYSTAL":
            if row.pack_id not in Z_PACK_IDS:
                raise ValueError(f"Z-Crystal '{row.item}' must belong to Z_1..Z_3, found in '{row.pack_id}'")
            actual_z.add(row.item)
        elif row.pack_id in Z_PACK_IDS:
            raise ValueError(f"Non-Z-Crystal '{row.item}' placed in Z pack '{row.pack_id}'")

        if meta.pocket == "POCKET_BERRIES":
            if row.pack_id not in BERRY_PACK_IDS:
                raise ValueError(f"Battle Berry '{row.item}' must belong to BERRY_1..BERRY_3, found in '{row.pack_id}'")
            actual_berries.add(row.item)
        elif row.pack_id in BERRY_PACK_IDS:
            raise ValueError(f"Non-Berry '{row.item}' placed in berry pack '{row.pack_id}'")

        actual_all.add(row.item)
        packs[row.pack_id].append(row)

    # Guarantee every pack is non-empty.
    for pid in PACK_ORDER:
        if not packs[pid]:
            raise ValueError(f"Pack '{pid}' has 0 items")

    # Verify zero omissions and zero unexpected extras across all populations.
    missing_megas = sorted(expected_megas - actual_megas)
    if missing_megas:
        raise ValueError(f"Missing {len(missing_megas)} Mega Stones: {missing_megas}")

    missing_z = sorted(expected_z - actual_z)
    if missing_z:
        raise ValueError(f"Missing {len(missing_z)} Z-Crystals: {missing_z}")

    missing_berries = sorted(expected_berries - actual_berries)
    extra_berries = sorted(actual_berries - expected_berries)
    if missing_berries or extra_berries:
        raise ValueError(f"Berry coverage mismatch: missing={missing_berries}, extra={extra_berries}")

    missing_all = sorted(expected_all_battle - actual_all)
    extra_all = sorted(actual_all - expected_all_battle)
    if missing_all or extra_all:
        raise ValueError(
            f"Competitive held-item coverage mismatch: missing={len(missing_all)} {missing_all[:10]}, "
            f"extra={len(extra_all)} {extra_all[:10]}"
        )

    return packs, len(actual_megas), len(actual_z), len(actual_berries)


def resolve_item_cost_bp(row: ItemRankRow) -> int:
    """Resolve the individual BP purchase price for a ranked battle item.

    Uses explicit `bp_override` when present; otherwise uses `TIER_DEFAULT_BP`.
    """
    if row.bp_override:
        cost = int(row.bp_override)
        if cost <= 0 or cost > 255:
            raise ValueError(f"bp_override for '{row.item}' must be in 1..255, got {cost}")
        return cost
    return TIER_DEFAULT_BP[row.rank_tier]


def render_header(
    packs: dict[str, list[ItemRankRow]],
    mega_count: int,
    z_count: int,
    berry_count: int,
) -> str:
    """Emit deterministic ROM const C header for individual BP shop catalog and rank lookup.

    Args:
      packs: Validated pack_id -> ItemRankRow list mapping (used to preserve all 353 rows).
      mega_count: Verified count of Mega Stones (92).
      z_count: Verified count of Z-Crystals (35).
      berry_count: Verified count of battle berries (47).
    Returns:
      Full C header text ready to write atomically to generated_item_packs.h.
    """
    all_rows: list[ItemRankRow] = []
    for pid in PACK_ORDER:
        all_rows.extend(packs[pid])

    # Validate that every single item maps cleanly to an effect-similarity sub-group.
    for row in all_rows:
        resolve_item_subgroup(row)

    # Sort deterministically in default "分類順":
    # (category, effect sub-group, rank tier descending, symbol) so similar-effect
    # items stay grouped together with staples at the top of each group.
    catalog = sorted(
        all_rows,
        key=lambda r: (
            CATEGORY_SORT_ORDER[r.category],
            SUBGROUP_ORDER[resolve_item_subgroup(r)],
            -TIER_SORT_ORDER[r.rank_tier],
            r.item,
        ),
    )

    lines: list[str] = [
        "/* AUTO-GENERATED FILE — DO NOT EDIT DIRECTLY.",
        " * Generated by tools/custom_item_rank/gen_item_rank.py from",
        " * tools/custom_item_rank/item_rank.tsv, src/data/items.h,",
        " * src/data/pokemon/form_change_tables.h, and src/data/custom/generated_species_rank.h.",
        " */",
        "#ifndef GUARD_DATA_CUSTOM_GENERATED_ITEM_PACKS_H",
        "#define GUARD_DATA_CUSTOM_GENERATED_ITEM_PACKS_H",
        "",
        '#include "global.h"',
        '#include "constants/items.h"',
        '#include "custom/colosseum.h"',
        "",
        f"#define CUSTOM_COLOSSEUM_BATTLE_ITEM_COUNT       {len(catalog)}u",
        f"#define CUSTOM_COLOSSEUM_MEGA_STONE_TOTAL        {mega_count}u",
        f"#define CUSTOM_COLOSSEUM_Z_CRYSTAL_TOTAL         {z_count}u",
        f"#define CUSTOM_COLOSSEUM_BATTLE_BERRY_TOTAL      {berry_count}u",
        "",
        "/* Individual BP shop catalog (353 competitive held items, grouped by effect sub-group). */",
        "static const struct CustomColosseumBattleItemEntry sCustomColosseumBattleItems[CUSTOM_COLOSSEUM_BATTLE_ITEM_COUNT] =",
        "{",
    ]

    for row in catalog:
        cost_bp = resolve_item_cost_bp(row)
        sub_enum = SUBGROUP_TO_ENUM[resolve_item_subgroup(row)]
        lines.append(
            f"    {{ {row.item}, {CATEGORY_TO_ENUM[row.category]}, {sub_enum}, "
            f"{TIER_TO_ENUM[row.rank_tier]}, {GATE_TO_ENUM[row.gate]}, {cost_bp}u, 0u }},"
        )

    lines.extend([
        "};",
        "",
        "/* Per-item competitive rank tier (0 = CUSTOM_ITEM_RANK_NONE / non-competitive item). */",
        "static const u8 sCustomItemRankTier[ITEMS_COUNT] =",
        "{",
    ])

    for row in sorted(catalog, key=lambda r: r.item):
        lines.append(f"    [{row.item}] = {TIER_TO_ENUM[row.rank_tier]},")

    lines.extend([
        "};",
        "",
        "/* Per-item catalog index + 1 (0 = not sold in individual BP battle-item catalog). */",
        "static const u16 sCustomItemCatalogIndexPlusOne[ITEMS_COUNT] =",
        "{",
    ])

    for idx, row in enumerate(catalog):
        lines.append(f"    [{row.item}] = {idx + 1}u,")

    lines.extend([
        "};",
        "",
        "STATIC_ASSERT(ARRAY_COUNT(sCustomColosseumBattleItems) == CUSTOM_COLOSSEUM_BATTLE_ITEM_COUNT,",
        "              CustomColosseumBattleItemCountMismatch);",
        "STATIC_ASSERT(ARRAY_COUNT(sCustomItemRankTier) == ITEMS_COUNT,",
        "              CustomItemRankTierLengthMismatch);",
        "STATIC_ASSERT(ARRAY_COUNT(sCustomItemCatalogIndexPlusOne) == ITEMS_COUNT,",
        "              CustomItemCatalogIndexLengthMismatch);",
        "",
        "#endif // GUARD_DATA_CUSTOM_GENERATED_ITEM_PACKS_H",
        "",
    ])
    return "\n".join(lines)


def _atomic_write_if_changed(path: pathlib.Path, content: str) -> bool:
    """Atomically write content only when changed so Make timestamps stay stable.

    Args:
      path: Destination output file path.
      content: New UTF-8 file text.
    Returns:
      True if file was created or updated, False if already identical.
    """
    # Avoid touching mtime on no-op rebuilds.
    if path.is_file() and path.read_text(encoding="utf-8") == content:
        return False

    path.parent.mkdir(parents=True, exist_ok=True)
    fd, tmp_name = tempfile.mkstemp(prefix=".gen_item_rank_", dir=str(path.parent))
    try:
        with os.fdopen(fd, "w", encoding="utf-8", newline="\n") as f:
            f.write(content)
        os.replace(tmp_name, path)
    except BaseException:
        if os.path.exists(tmp_name):
            os.unlink(tmp_name)
        raise
    return True


def _run_self_test(repo_root: pathlib.Path, tsv_path: pathlib.Path) -> None:
    """Verify positive generation and negative error-detection guards.

    Args:
      repo_root: Repository root containing src/data/items.h and generated_species_rank.h.
      tsv_path: Production tools/custom_item_rank/item_rank.tsv path.
    Raises:
      AssertionError: If any positive invariant or negative guard fails.
    """
    items_meta = _parse_items_header(repo_root / "src" / "data" / "items.h")
    mega_targets = _parse_mega_stone_targets(repo_root / "src" / "data" / "pokemon" / "form_change_tables.h")
    species_sd_max = _parse_species_sd_normal_max(
        repo_root / "src" / "data" / "custom" / "generated_species_rank.h"
    )
    rows = _read_item_rank_tsv(tsv_path)
    packs, mega_c, z_c, berry_c = validate_rows(rows, items_meta, mega_targets, species_sd_max)
    total_c = sum(len(v) for v in packs.values())
    assert total_c == 353, f"Expected 353 total items, got {total_c}"
    assert mega_c == 92, f"Expected 92 Mega Stones, got {mega_c}"
    assert z_c == 35, f"Expected 35 Z-Crystals, got {z_c}"
    assert berry_c == 47, f"Expected 47 Battle Berries, got {berry_c}"

    # Negative 1: missing Mega Stone must fail.
    broken_missing = [r for r in rows if r.item != "ITEM_AUDINITE"]
    try:
        validate_rows(broken_missing, items_meta, mega_targets, species_sd_max)
        raise AssertionError("Expected missing Mega Stone to raise ValueError")
    except ValueError as exc:
        assert "ITEM_AUDINITE" in str(exc)

    # Negative 2: duplicate item across packs must fail at TSV parse time.
    with tempfile.TemporaryDirectory() as td:
        dup_tsv = pathlib.Path(td) / "dup.tsv"
        raw = tsv_path.read_text(encoding="utf-8") + "\nITEM_AUDINITE\tGENERAL\tD\tITEM_1\tNONE\t\tMANUAL\tdup\n"
        dup_tsv.write_text(raw, encoding="utf-8")
        try:
            _read_item_rank_tsv(dup_tsv)
            raise AssertionError("Expected duplicate item to raise ValueError")
        except ValueError as exc:
            assert "duplicate" in str(exc)

    # Negative 3: Mega Stone placed outside MEGA_1..MEGA_5 must fail.
    broken_cat = [
        ItemRankRow(r.item, "GENERAL", "D", "ITEM_1", "NONE", "", "MANUAL", "bad")
        if r.item == "ITEM_AUDINITE"
        else r
        for r in rows
    ]
    try:
        validate_rows(broken_cat, items_meta, mega_targets, species_sd_max)
        raise AssertionError("Expected misplaced Mega Stone to raise ValueError")
    except ValueError as exc:
        assert "MEGA_1..MEGA_5" in str(exc)

    # Negative 4: excluded non-battle item must fail.
    broken_excl = list(rows) + [
        ItemRankRow("ITEM_AMULET_COIN", "GENERAL", "D", "ITEM_1", "NONE", "", "MANUAL", "excluded")
    ]
    try:
        validate_rows(broken_excl, items_meta, mega_targets, species_sd_max)
        raise AssertionError("Expected excluded non-battle item to raise ValueError")
    except ValueError as exc:
        assert "Excluded non-battle" in str(exc)

    # Negative 5: AUTO_MEGA_SD_MAX drift must fail when pack disagrees with max(S_NORMAL, D_NORMAL).
    broken_auto = [
        ItemRankRow(r.item, "MEGA", "A", "MEGA_4", "CLEAR_2", "", "AUTO_MEGA_SD_MAX", r.note)
        if r.item == "ITEM_AUDINITE"
        else r
        for r in rows
    ]
    try:
        validate_rows(broken_auto, items_meta, mega_targets, species_sd_max)
        raise AssertionError("Expected AUTO_MEGA_SD_MAX drift to raise ValueError")
    except ValueError as exc:
        assert "AUTO_MEGA_SD_MAX mismatch" in str(exc)

    # Negative 6: missing general held item must fail coverage check.
    broken_gen = [r for r in rows if r.item != "ITEM_STICKY_BARB"]
    try:
        validate_rows(broken_gen, items_meta, mega_targets, species_sd_max)
        raise AssertionError("Expected missing general held item to raise ValueError")
    except ValueError as exc:
        assert "ITEM_STICKY_BARB" in str(exc)

    # Verify individual BP price resolution (tier defaults + explicit override).
    assert resolve_item_cost_bp(ItemRankRow("ITEM_FOCUS_SASH", "GENERAL", "A", "ITEM_4", "CLEAR_2", "", "MANUAL", "")) == 12
    assert resolve_item_cost_bp(ItemRankRow("ITEM_FOCUS_SASH", "GENERAL", "A", "ITEM_4", "CLEAR_2", "15", "MANUAL", "")) == 15
    rendered = render_header(packs, mega_c, z_c, berry_c)
    assert "CUSTOM_COLOSSEUM_BATTLE_ITEM_COUNT       353u" in rendered
    assert "sCustomColosseumBattleItems" in rendered

    print(
        f"gen_item_rank.py --self-test PASS "
        f"(total={total_c}, megas={mega_c}, z={z_c}, berries={berry_c})"
    )


def main(argv: list[str] | None = None) -> int:
    """CLI entrypoint for Poketopia item rank validation and C header generation."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo-root", type=pathlib.Path, default=pathlib.Path("."))
    parser.add_argument("--input", type=pathlib.Path, default=None)
    parser.add_argument("--output", type=pathlib.Path, default=None)
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args(argv)

    repo_root = args.repo_root.resolve()
    tsv_path = (args.input or (repo_root / "tools" / "custom_item_rank" / "item_rank.tsv")).resolve()

    if args.self_test:
        _run_self_test(repo_root, tsv_path)
        return 0

    output_path = (
        args.output or (repo_root / "src" / "data" / "custom" / "generated_item_packs.h")
    ).resolve()
    items_meta = _parse_items_header(repo_root / "src" / "data" / "items.h")
    mega_targets = _parse_mega_stone_targets(repo_root / "src" / "data" / "pokemon" / "form_change_tables.h")
    species_sd_max = _parse_species_sd_normal_max(
        repo_root / "src" / "data" / "custom" / "generated_species_rank.h"
    )
    rows = _read_item_rank_tsv(tsv_path)
    packs, mega_c, z_c, berry_c = validate_rows(rows, items_meta, mega_targets, species_sd_max)
    header = render_header(packs, mega_c, z_c, berry_c)
    _atomic_write_if_changed(output_path, header)
    return 0


if __name__ == "__main__":
    sys.exit(main())

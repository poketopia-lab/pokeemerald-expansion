#ifndef GUARD_CUSTOM_COLOSSEUM_H
#define GUARD_CUSTOM_COLOSSEUM_H

#include "global.h"
#include "battle_gimmick.h"
#include "data.h"
#include "pokemon.h"
#include "constants/battle_ai.h"
#include "constants/trainers.h"
#include "custom/battle_rules.h"
#include "custom/save_data.h"

/*
 * Standalone Poketopia Colosseum battle facility core.
 *
 * Architecture & invariants:
 * - Completely isolated from vanilla Battle Frontier (battle_tower.c /
 *   battle_frontier.c remain untouched).
 * - Every Colosseum challenge consists of 7 battles: 6 distinct themed
 *   opponents followed by the Colosseum Leader on Battle 7.
 * - All 5 theme Colosseums support both Singles (6->3) and Doubles (6->4) at
 *   fixed Lv50, with Standard and Master ranks.
 * - Persistent BP, win/loss/streak totals, unlock flags, and 8 per-cup record
 *   slots reside in gSaveBlock3Ptr->custom.colosseum (CustomSaveData v5).
 * - Thin #if CUSTOM_COLOSSEUM battle hooks in data.h, battle_ai_main.c,
 *   battle_gimmick.c, battle_main.c, and battle_script_commands.c activate ONLY
 *   while CustomColosseum_IsBattleActive() is TRUE.
 */

#define CUSTOM_COLOSSEUM_BATTLES_PER_CUP        7u
#define CUSTOM_COLOSSEUM_REGULAR_BATTLES_PER_CUP (CUSTOM_COLOSSEUM_BATTLES_PER_CUP - 1u)
#define CUSTOM_COLOSSEUM_LEADER_BATTLE_INDEX    (CUSTOM_COLOSSEUM_BATTLES_PER_CUP - 1u)
#define CUSTOM_COLOSSEUM_BO3_FULL_BATTLES       4u
#define CUSTOM_COLOSSEUM_BO3_FULL_LEADER_INDEX  (CUSTOM_COLOSSEUM_BO3_FULL_BATTLES - 1u)
#define CUSTOM_COLOSSEUM_BO3_WINS_REQUIRED      2u
#define CUSTOM_COLOSSEUM_BO3_MAX_GAMES          3u
#define CUSTOM_COLOSSEUM_SINGLES_PICK_COUNT     3u
#define CUSTOM_COLOSSEUM_DOUBLES_PICK_COUNT     4u
#define CUSTOM_COLOSSEUM_RENTAL_COUNT           8u
#define CUSTOM_COLOSSEUM_REGULAR_POOL_PER_TIER  10u
#define CUSTOM_COLOSSEUM_ROSTER_VARIANT_COUNT   3u
#define CUSTOM_COLOSSEUM_SHOP_COUNT             4u
#define CUSTOM_COLOSSEUM_ITEM_QUEST_TARGET      30u
#define CUSTOM_COLOSSEUM_CAULDRON_MAX           14u  /* 0..14 = 0%..350% in 25% intensity steps */
#define CUSTOM_COLOSSEUM_CAULDRON_NEUTRAL       4u   /* Step 4 = 100% (1.00x base reward) */
#define CUSTOM_COLOSSEUM_CAULDRON_SPILL_STEPS   2u   /* Defeat spills Fiend's Cauldron down by 2 steps (-50%) */
#define CUSTOM_COLOSSEUM_CAULDRON_NONE          0xFFu
#define CUSTOM_COLOSSEUM_MIDRUN_RETRY_MAX       1u   /* Single mid-run rematch chance per 7-battle challenge */
#define CUSTOM_COLOSSEUM_SURVIVAL_MAX_HEALS     2u
#define CUSTOM_COLOSSEUM_NEON_SLOT_NONE         0xFFu
#define CUSTOM_COLOSSEUM_ROSTER_POOL_NONE       0xFFFFu
#define CUSTOM_COLOSSEUM_ROSTER_SET_NONE        0xFFFFu

/* Metadata bitflags stored per set in sGeneratedRosterSetMeta[] (mirrored in gen_colosseum_rosters.py). */
#define COLOSSEUM_SET_META_SINGLES              (1u << 0)
#define COLOSSEUM_SET_META_DOUBLES              (1u << 1)
#define COLOSSEUM_SET_META_INVERSE_ONLY         (1u << 2)
#define COLOSSEUM_SET_META_NEEDS_MEGA           (1u << 3)
#define COLOSSEUM_SET_META_NEEDS_Z              (1u << 4)
#define COLOSSEUM_SET_META_NEEDS_DMAX           (1u << 5)
#define COLOSSEUM_SET_META_IS_UNEVOLVED         (1u << 6)
#define COLOSSEUM_SET_META_IS_LEGEND_OR_MYTH    (1u << 7)

/* Bitflags stored in CustomColosseumRosterMember.flags. */
#define COLOSSEUM_ROSTER_MEM_FLAG_BATTLE_CORE   (1u << 0)
#define COLOSSEUM_ROSTER_MEM_FLAG_DECOY         (1u << 1)

/* 3-layer generated roster condition flags (mirrored in gen_colosseum_rosters.py). */
#define COLOSSEUM_ROSTER_COND_GIMMICK_NONE        (1u << 0)
#define COLOSSEUM_ROSTER_COND_GIMMICK_TERA        (1u << 1)
#define COLOSSEUM_ROSTER_COND_GIMMICK_ALL         (1u << 2)
#define COLOSSEUM_ROSTER_COND_CHAMPIONS           (1u << 3)
#define COLOSSEUM_ROSTER_COND_BAL_STATS           (1u << 4)
#define COLOSSEUM_ROSTER_COND_BAL_ABILITY         (1u << 5)
#define COLOSSEUM_ROSTER_COND_BAL_ITEM            (1u << 6)
#define COLOSSEUM_ROSTER_COND_BAL_MOVE            (1u << 7)
#define COLOSSEUM_ROSTER_COND_BONUS               (1u << 8)
#define COLOSSEUM_ROSTER_COND_PASSIVE             (1u << 9)
#define COLOSSEUM_ROSTER_COND_PASSIVE_SLOT_ACTIVE (1u << 10)
#define COLOSSEUM_ROSTER_COND_OPEN_SHEET          (1u << 11)
#define COLOSSEUM_ROSTER_COND_CLOSED_SHEET        (1u << 12)

/* 3-layer generated roster overlay field bitmasks (mirrored in gen_colosseum_rosters.py). */
#define COLOSSEUM_OVL_FIELD_SPECIES               (1u << 0)
#define COLOSSEUM_OVL_FIELD_ITEM                  (1u << 1)
#define COLOSSEUM_OVL_FIELD_ABILITY_SLOT          (1u << 2)
#define COLOSSEUM_OVL_FIELD_NATURE                (1u << 3)
#define COLOSSEUM_OVL_FIELD_TERA_TYPE             (1u << 4)
#define COLOSSEUM_OVL_FIELD_IV_SPEED_ZERO         (1u << 5)
#define COLOSSEUM_OVL_FIELD_DMAX_LEVEL            (1u << 6)
#define COLOSSEUM_OVL_FIELD_GMAX_FACTOR           (1u << 7)
#define COLOSSEUM_OVL_FIELD_IS_SHINY              (1u << 8)
#define COLOSSEUM_OVL_FIELD_POINTS                (1u << 9)
#define COLOSSEUM_OVL_FIELD_MOVES                 (1u << 10)
#define COLOSSEUM_OVL_FIELD_BATTLE_CORE           (1u << 11)
#define COLOSSEUM_OVL_FIELD_DECOY_FLAG            (1u << 12)

/* Gimmick permission bitmasks indexed by (1u << enum Gimmick). */
#define CUSTOM_COLOSSEUM_GIMMICKS_NONE          0u
#define CUSTOM_COLOSSEUM_GIMMICKS_TERA_ONLY     ((u8)(1u << GIMMICK_TERA))
#define CUSTOM_COLOSSEUM_GIMMICKS_ALL           ((u8)((1u << GIMMICK_MEGA) \
                                                    | (1u << GIMMICK_ULTRA_BURST) \
                                                    | (1u << GIMMICK_Z_MOVE) \
                                                    | (1u << GIMMICK_DYNAMAX) \
                                                    | (1u << GIMMICK_TERA)))

/* Unlock bitflags persisted in CustomColosseumSaveData.unlockFlags (u32).
 * Bits 0..3 remain stable for Rentals and Cup Passes so debug/reset helpers
 * clearing CUSTOM_COLOSSEUM_UNLOCK_ALL_PACKS_MASK never disturb passes. */
#define CUSTOM_COLOSSEUM_UNLOCK_RENTAL_3        (1u << 0)
#define CUSTOM_COLOSSEUM_UNLOCK_RENTAL_5        (1u << 1)
#define CUSTOM_COLOSSEUM_UNLOCK_PASS_CASTLE     (1u << 2)
#define CUSTOM_COLOSSEUM_UNLOCK_PASS_STARVIEW   (1u << 3)
#define CUSTOM_COLOSSEUM_UNLOCK_PACK_ITEM_1     (1u << 4)
#define CUSTOM_COLOSSEUM_UNLOCK_PACK_ITEM_2     (1u << 5)
#define CUSTOM_COLOSSEUM_UNLOCK_PACK_ITEM_3     (1u << 6)
#define CUSTOM_COLOSSEUM_UNLOCK_PACK_ITEM_4     (1u << 7)
#define CUSTOM_COLOSSEUM_UNLOCK_PACK_BERRY_1    (1u << 8)
#define CUSTOM_COLOSSEUM_UNLOCK_PACK_BERRY_2    (1u << 9)
#define CUSTOM_COLOSSEUM_UNLOCK_PACK_BERRY_3    (1u << 10)
#define CUSTOM_COLOSSEUM_UNLOCK_PACK_MEGA_1     (1u << 11)
#define CUSTOM_COLOSSEUM_UNLOCK_PACK_MEGA_2     (1u << 12)
#define CUSTOM_COLOSSEUM_UNLOCK_PACK_MEGA_3     (1u << 13)
#define CUSTOM_COLOSSEUM_UNLOCK_PACK_MEGA_4     (1u << 14)
#define CUSTOM_COLOSSEUM_UNLOCK_PACK_MEGA_5     (1u << 15)
#define CUSTOM_COLOSSEUM_UNLOCK_PACK_Z_1        (1u << 16)
#define CUSTOM_COLOSSEUM_UNLOCK_PACK_Z_2        (1u << 17)
#define CUSTOM_COLOSSEUM_UNLOCK_PACK_Z_3        (1u << 18)
#define CUSTOM_COLOSSEUM_UNLOCK_PACK_LEGEND_GEAR (1u << 19)

#define CUSTOM_COLOSSEUM_UNLOCK_ALL_PACKS_MASK \
    (CUSTOM_COLOSSEUM_UNLOCK_PACK_ITEM_1 \
   | CUSTOM_COLOSSEUM_UNLOCK_PACK_ITEM_2 \
   | CUSTOM_COLOSSEUM_UNLOCK_PACK_ITEM_3 \
   | CUSTOM_COLOSSEUM_UNLOCK_PACK_ITEM_4 \
   | CUSTOM_COLOSSEUM_UNLOCK_PACK_BERRY_1 \
   | CUSTOM_COLOSSEUM_UNLOCK_PACK_BERRY_2 \
   | CUSTOM_COLOSSEUM_UNLOCK_PACK_BERRY_3 \
   | CUSTOM_COLOSSEUM_UNLOCK_PACK_MEGA_1 \
   | CUSTOM_COLOSSEUM_UNLOCK_PACK_MEGA_2 \
   | CUSTOM_COLOSSEUM_UNLOCK_PACK_MEGA_3 \
   | CUSTOM_COLOSSEUM_UNLOCK_PACK_MEGA_4 \
   | CUSTOM_COLOSSEUM_UNLOCK_PACK_MEGA_5 \
   | CUSTOM_COLOSSEUM_UNLOCK_PACK_Z_1 \
   | CUSTOM_COLOSSEUM_UNLOCK_PACK_Z_2 \
   | CUSTOM_COLOSSEUM_UNLOCK_PACK_Z_3 \
   | CUSTOM_COLOSSEUM_UNLOCK_PACK_LEGEND_GEAR)

enum CustomColosseumId
{
    CUSTOM_COLOSSEUM_GATE = 0,     /* Introductory Pure Tactics (0 Restricted, 0 Mythical, No Gimmicks) */
    CUSTOM_COLOSSEUM_SUNSET = 1,   /* Standard Tera (0 Restricted, 0 Mythical, Tera) */
    CUSTOM_COLOSSEUM_FACTORY = 2,  /* Rental Only (0 Restricted, 0 Mythical, Tera) */
    CUSTOM_COLOSSEUM_CASTLE = 3,   /* GS Cup (<= 2 Restricted, 0 Mythical, Tera) */
    CUSTOM_COLOSSEUM_STARVIEW = 4, /* Unrestricted All-Gimmicks (Mega/Z/Dmax/Tera/Mythical) */
    CUSTOM_COLOSSEUM_REVERSE = 5,  /* Inverse Battle (type chart inverted, Tera) */
    CUSTOM_COLOSSEUM_SURVIVAL = 6, /* HP/PP/Status carry-over + 2 intermission supplies (Tera) */
    CUSTOM_COLOSSEUM_NEON = 7,     /* Neon Trade: swap 1 defeated opponent mon after wins (Tera) */
    CUSTOM_COLOSSEUM_PRISM = 8,    /* Non-restricted 4-Gimmicks Open (Mega/Z/Dmax/Tera, 0 Restricted/Mythical) */
    CUSTOM_COLOSSEUM_COUNT = 9,
};

enum CustomColosseumSpecialRule
{
    CUSTOM_COLOSSEUM_RULE_NORMAL = 0,
    CUSTOM_COLOSSEUM_RULE_REVERSE = 1,
    CUSTOM_COLOSSEUM_RULE_SURVIVAL = 2,
    CUSTOM_COLOSSEUM_RULE_NEON_TRADE = 3,
};

enum CustomColosseumSupplyKind
{
    CUSTOM_COLOSSEUM_SUPPLY_HP_HALF = 0,    /* Heal all alive mons +50% Max HP */
    CUSTOM_COLOSSEUM_SUPPLY_PP_STATUS = 1,  /* Restore full PP and cure status1 on all mons */
    CUSTOM_COLOSSEUM_SUPPLY_REVIVE_ONE = 2, /* Revive 1 fainted mon to 50% Max HP */
    CUSTOM_COLOSSEUM_SUPPLY_COUNT = 3,
};

enum CustomColosseumFormat
{
    CUSTOM_COLOSSEUM_FORMAT_SINGLES = 0, /* 6->3 Singles */
    CUSTOM_COLOSSEUM_FORMAT_DOUBLES = 1, /* 6->4 Doubles */
    CUSTOM_COLOSSEUM_FORMAT_COUNT = 2,
};

/*
 * Information disclosure policy for a Colosseum challenge run.
 *   OPEN   - Full Open Team Sheet (default): items, abilities, 4 moves, Tera, nature,
 *            passives, and Plate/Memory types disclosed symmetrically (EV/IV spreads hidden).
 *   CLOSED - Traditional Japanese Closed Team Sheet (items/abilities/moves/Tera/Arceus types hidden).
 *   HYBRID - Closed Sheet on regular rounds, switching to Open Sheet for the Leader Final.
 */
enum CustomColosseumSheetMode
{
    CUSTOM_COLOSSEUM_SHEET_OPEN = 0,
    CUSTOM_COLOSSEUM_SHEET_CLOSED = 1,
    CUSTOM_COLOSSEUM_SHEET_HYBRID = 2,
    CUSTOM_COLOSSEUM_SHEET_COUNT = 3,
};

/*
 * Match length & Best-of-3 format for a Colosseum challenge run.
 *   BO1        - All 7 rounds are single-game matches.
 *   LEADER_BO3 - Rounds 1..6 are BO1; Round 7 Leader Final is BO3 (first to 2 wins). Default.
 *   FULL_BO3   - Shortened 4-round tournament (3 regular rounds + Leader Final), all rounds BO3.
 */
enum CustomColosseumMatchFormat
{
    CUSTOM_COLOSSEUM_MATCH_BO1 = 0,
    CUSTOM_COLOSSEUM_MATCH_LEADER_BO3 = 1,
    CUSTOM_COLOSSEUM_MATCH_FULL_BO3 = 2,
    CUSTOM_COLOSSEUM_MATCH_COUNT = 3,
};

enum CustomColosseumRank
{
    CUSTOM_COLOSSEUM_RANK_STANDARD = 0,
    CUSTOM_COLOSSEUM_RANK_MASTER = 1,
    CUSTOM_COLOSSEUM_RANK_COUNT = 2,
};

enum CustomColosseumEntrySource
{
    CUSTOM_COLOSSEUM_ENTRY_PARTY = 0,
    CUSTOM_COLOSSEUM_ENTRY_BATTLE_TEAM = 1,
    CUSTOM_COLOSSEUM_ENTRY_RENTAL = 2,
    CUSTOM_COLOSSEUM_ENTRY_COUNT = 3,
};

enum CustomColosseumShopKind
{
    CUSTOM_COLOSSEUM_SHOP_RENTAL = 1,
    CUSTOM_COLOSSEUM_SHOP_CUP_PASS = 2,
};

/*
 * Category buckets for individual BP battle items in tools/custom_item_rank/item_rank.tsv.
 */
enum CustomBattleItemCategory
{
    CUSTOM_BATTLE_ITEM_CAT_GENERAL = 0,
    CUSTOM_BATTLE_ITEM_CAT_BERRY = 1,
    CUSTOM_BATTLE_ITEM_CAT_MEGA = 2,
    CUSTOM_BATTLE_ITEM_CAT_Z_CRYSTAL = 3,
    CUSTOM_BATTLE_ITEM_CAT_LEGEND_GEAR = 4,
    CUSTOM_BATTLE_ITEM_CAT_COUNT = 5,
};

/*
 * Effect-similarity sub-groups for competitive held items (353 items total).
 * Used as the primary ordering key in HPTM default "分類順" and rendered as
 * compact category chips so related items (Choice, Gems, Memories, Resist Berries,
 * Plates, etc.) always appear together instead of scattered by English enum name.
 */
enum CustomBattleItemSubGroup
{
    CUSTOM_ITEM_SUB_NONE = 0,
    /* GENERAL (147 items across 12 effect groups) */
    CUSTOM_ITEM_SUB_CORE_STAPLE = 1,     /* 定番・汎用 (Life Orb, Leftovers, Sash, Vest, etc.) */
    CUSTOM_ITEM_SUB_CHOICE = 2,          /* こだわり (Band, Specs, Scarf) */
    CUSTOM_ITEM_SUB_DEFENSE_GUARD = 3,   /* 防御・回復 (Cloak, Amulet, Shield, Balloon, Sludge, etc.) */
    CUSTOM_ITEM_SUB_SWITCH_DISRUPT = 4,  /* 交代・妨害 (Eject, Red Card, Shed Shell, Iron Ball, etc.) */
    CUSTOM_ITEM_SUB_STAT_TRIGGER = 5,    /* 能力・ハーブ (Policy, Herbs, Spray, Orbs, etc.) */
    CUSTOM_ITEM_SUB_MOVE_MOD = 6,        /* 技補正 (Expert Belt, Dice, Lenses, Claws, etc.) */
    CUSTOM_ITEM_SUB_FIELD_WEATHER = 7,   /* 天候・場 (Rocks, Clay, Terrain Extender, Seeds) */
    CUSTOM_ITEM_SUB_TYPE_BOOST = 8,      /* タイプ強化 (1.2x type items + type incenses) */
    CUSTOM_ITEM_SUB_GEM = 9,             /* ジュエル (18 type Gems) */
    CUSTOM_ITEM_SUB_SPECIES_SIG = 10,    /* 種族専用 (Light Ball, Thick Club, Leek, etc.) */
    CUSTOM_ITEM_SUB_MEMORY = 11,         /* メモリ (17 Silvally Memories) */
    CUSTOM_ITEM_SUB_DRIVE = 12,          /* カセット (4 Genesect Drives) */
    /* BERRY (47 items across 4 effect groups) */
    CUSTOM_ITEM_SUB_BERRY_HEAL = 13,     /* HP・PP回復 (Sitrus, 33% pinch berries, Oran, Enigma, Leppa) */
    CUSTOM_ITEM_SUB_BERRY_STATUS = 14,   /* 状態異常 (Lum + 6 single-status berries) */
    CUSTOM_ITEM_SUB_BERRY_RESIST = 15,   /* 半減きのみ (18 type-resist berries) */
    CUSTOM_ITEM_SUB_BERRY_PINCH = 16,    /* ピンチ・反撃 (Liechi..Apicot, Custap, Kee, Maranga, etc.) */
    /* MEGA (92 items) */
    CUSTOM_ITEM_SUB_MEGA = 17,           /* メガ石 (92 Mega Stones) */
    /* Z_CRYSTAL (35 items across 2 groups) */
    CUSTOM_ITEM_SUB_Z_GENERIC = 18,      /* 汎用Z (18 type Z-Crystals) */
    CUSTOM_ITEM_SUB_Z_SIGNATURE = 19,    /* 専用Z (17 signature Z-Crystals) */
    /* LEGEND_GEAR (32 items across 2 groups) */
    CUSTOM_ITEM_SUB_LEGEND_SIG = 20,     /* 伝説専用 (Primal/Origin Orbs, Sword/Shield, Masks, Soul Dew) */
    CUSTOM_ITEM_SUB_PLATE = 21,          /* プレート (18 Arceus Plates incl. Legend Plate) */
    CUSTOM_ITEM_SUB_COUNT = 22,
};

/*
 * Static ROM catalog row for one individually purchasable competitive held item.
 */
struct CustomColosseumBattleItemEntry
{
    u16 item;
    u8 category; /* enum CustomBattleItemCategory */
    u8 subGroup; /* enum CustomBattleItemSubGroup */
    u8 rankTier; /* enum CustomItemRankTier */
    u8 gate;     /* enum CustomColosseumShopGate */
    u8 costBp;   /* Base individual BP price (before free flags) */
    u8 pad0;     /* Explicit alignment padding */
};

/*
 * Progression gate required before a BP Exchange item can be purchased.
 * SANDBOX_UNLOCK (customFlags bit 11) bypasses all gates.
 */
enum CustomColosseumShopGate
{
    CUSTOM_COLOSSEUM_SHOP_GATE_NONE = 0,         /* Purchasable from a fresh save */
    CUSTOM_COLOSSEUM_SHOP_GATE_CLEAR_1 = 1,      /* >= 1 base cup (cups[0..4]) cleared */
    CUSTOM_COLOSSEUM_SHOP_GATE_CLEAR_2 = 2,      /* >= 2 base cups (cups[0..4]) cleared */
    CUSTOM_COLOSSEUM_SHOP_GATE_CASTLE_OR_3 = 3,  /* Castle cleared OR >= 3 base cups cleared */
    CUSTOM_COLOSSEUM_SHOP_GATE_CASTLE_CLEAR = 4, /* Castle Colosseum (GS rules) cleared */
};

/*
 * Competitive held-item rank tier derived from tools/custom_item_rank/item_rank.tsv.
 * Zero represents non-pack / non-competitive items.
 */
enum CustomItemRankTier
{
    CUSTOM_ITEM_RANK_NONE = 0,
    CUSTOM_ITEM_RANK_D = 1,
    CUSTOM_ITEM_RANK_C = 2,
    CUSTOM_ITEM_RANK_B = 3,
    CUSTOM_ITEM_RANK_A = 4,
    CUSTOM_ITEM_RANK_S = 5,
    CUSTOM_ITEM_RANK_EX = 6,
};

enum CustomColosseumAiStyle
{
    CUSTOM_COLOSSEUM_AI_BALANCED = 0,
    CUSTOM_COLOSSEUM_AI_HYPER_OFFENSE = 1,
    CUSTOM_COLOSSEUM_AI_TRICK_ROOM = 2,
    CUSTOM_COLOSSEUM_AI_WEATHER_TERRAIN = 3,
    CUSTOM_COLOSSEUM_AI_BULKY_CYCLE = 4,
    CUSTOM_COLOSSEUM_AI_SETUP_SWEEP = 5,
};

/*
 * Host-side battle AI policy tiers forwarded in HPTL OP_INIT (0x00A).
 * Values match CUSTOM_MGBA_AIB_POLICY_* / POKE_AIB_POLICY_* identically so
 * -DCUSTOM_MGBA_EXT=0 builds remain self-contained without mgba_ext.h.
 */
enum CustomColosseumAiPolicy
{
    CUSTOM_COLOSSEUM_AI_POLICY_AUTO_MAX = 0,
    CUSTOM_COLOSSEUM_AI_POLICY_OPENING = 1,
    CUSTOM_COLOSSEUM_AI_POLICY_STANDARD = 2,
    CUSTOM_COLOSSEUM_AI_POLICY_OPTIMAL = 3,
};

/*
 * Roster variation policy controlling whether an opponent rotates across 3
 * distinct 6-Pokemon patterns (A/B/C) on retries and rematches or stays fixed.
 */
enum CustomColosseumRosterPolicy
{
    CUSTOM_COLOSSEUM_ROSTER_AUTO = 0,         /* Regular NPCs vary (3 patterns); Leaders stay fixed */
    CUSTOM_COLOSSEUM_ROSTER_FIXED = 1,        /* Always fixed to Pattern A regardless of isLeader */
    CUSTOM_COLOSSEUM_ROSTER_VARIANT_POOL = 2, /* Uses 3 patterns even when isLeader == TRUE */
};

/*
 * Facility rule bucket for the 3-layer generated NPC roster tables.
 * Mirrors POOL_GROUP_MAP in tools/custom_colosseum/gen_colosseum_rosters.py.
 */
enum CustomColosseumPoolGroup
{
    COLOSSEUM_POOL_GROUP_GATE_STD = 0,
    COLOSSEUM_POOL_GROUP_SUNSET_NO_GIMMICK = 1,
    COLOSSEUM_POOL_GROUP_REVERSE_INVERSE = 2,
    COLOSSEUM_POOL_GROUP_CASTLE_GS = 3,
    COLOSSEUM_POOL_GROUP_STARVIEW_ALL = 4,
    COLOSSEUM_POOL_GROUP_SURVIVAL_ENDURANCE = 5,
    COLOSSEUM_POOL_GROUP_NEON_TRADE = 6,
    COLOSSEUM_POOL_GROUP_FACTORY_LEADER = 7,
    COLOSSEUM_POOL_GROUP_GIMMICK_OPEN = 8,
    COLOSSEUM_POOL_GROUP_COUNT = 9,
};

/*
 * Progression band within a facility and format for 3-layer roster selection.
 * Mirrors ROUND_BAND_MAP in tools/custom_colosseum/gen_colosseum_rosters.py.
 */
enum CustomColosseumRosterBand
{
    COLOSSEUM_ROSTER_BAND_WARMUP = 0,
    COLOSSEUM_ROSTER_BAND_EARLY = 1,
    COLOSSEUM_ROSTER_BAND_MID_LATE = 2,
    COLOSSEUM_ROSTER_BAND_MASTER = 3,
    COLOSSEUM_ROSTER_BAND_LEADER_STD = 4,
    COLOSSEUM_ROSTER_BAND_LEADER_MST = 5,
    COLOSSEUM_ROSTER_BAND_LEADER_100_STD = 6,
    COLOSSEUM_ROSTER_BAND_LEADER_100_MST = 7,
    COLOSSEUM_ROSTER_BAND_COUNT = 8,
};

enum CustomColosseumResult
{
    CUSTOM_COLOSSEUM_OK = 0,
    CUSTOM_COLOSSEUM_ERR_INVALID_ARG,
    CUSTOM_COLOSSEUM_ERR_LOCKED_CUP,
    CUSTOM_COLOSSEUM_ERR_LOCKED_RANK,
    CUSTOM_COLOSSEUM_ERR_LOCKED_RENTAL,
    CUSTOM_COLOSSEUM_ERR_RENTAL_REQUIRED,
    CUSTOM_COLOSSEUM_ERR_RULE_VIOLATION,
    CUSTOM_COLOSSEUM_ERR_RUN_NOT_ACTIVE,
    CUSTOM_COLOSSEUM_ERR_INSUFFICIENT_BP,
    CUSTOM_COLOSSEUM_ERR_ALREADY_UNLOCKED,
    CUSTOM_COLOSSEUM_ERR_OWN_PARTY_REQUIRED,
    CUSTOM_COLOSSEUM_ERR_LOCKED_SHOP,
    CUSTOM_COLOSSEUM_ERR_LOCKED_CAULDRON,
};

/*
 * Compact ROM specification for one competitive Lv50 Pokemon used by Rental
 * Teams and Opponent/Leader rosters.
 *
 * Stat spread `points[6]` uses UI/Champions order: [HP, Atk, Def, SpA, SpD, Spe]
 * with values in [0..32] and total <= 66. Materialization automatically stores
 * raw points under Champions EV mode or converts to legal Vanilla EVs (<= 252
 * per stat, <= 510 total) under Vanilla EV mode.
 */
struct CustomColosseumMonSpec
{
    enum Species species;
    enum Item heldItem;
    u8 abilitySlot;              /* 0, 1, or 2 (Hidden Ability) */
    u8 nature;                   /* NATURE_* (0..24) */
    u8 teraType;                 /* enum Type */
    bool8 ivSpeedZero;           /* TRUE sets Speed IV = 0 for Trick Room sets */
    u8 dynamaxLevel;             /* 0 or 10 */
    bool8 gmaxFactor;            /* TRUE enables Gigantamax factor */
    bool8 isShiny;               /* Visual shiny flag */
    u8 points[6];                /* Champions ability points: HP, Atk, Def, SpA, SpD, Spe */
    enum Move moves[MAX_MON_MOVES];
};

/*
 * Static descriptor for one theme Colosseum cup.
 */
struct CustomColosseumCupDef
{
    enum CustomColosseumId id;
    const char *nameUtf8;
    const char *subtitleUtf8;
    const char *leaderNameUtf8;
    const u8 *leaderGbaName;
    enum TrainerClassID leaderClass;
    enum TrainerPicID leaderPic;
    u8 restrictedPolicy;         /* enum CustomRestrictedPolicy */
    u8 allowedGimmickMask;       /* Bitmask of (1u << enum Gimmick) */
    u8 specialRule;              /* enum CustomColosseumSpecialRule */
    bool8 rentalOnly;            /* TRUE enforces CUSTOM_COLOSSEUM_ENTRY_RENTAL */
    bool8 defaultUnlocked;       /* TRUE when playable from a brand-new save */
    u8 defaultIntensityStep;     /* Default Fiend's Cauldron 25% step [0..14] (4 = 100% for all cups) */
    u8 baseRankTier;             /* Baseline opponent rank tier [0..14] at 100% intensity (step 4) */
    u32 unlockPassBit;           /* Optional BP unlock pass bit in unlockFlags */
    u8 bpPerWinStandard;
    u8 bpPerWinMaster;
    u8 bpClearStandard;
    u8 bpClearMaster;
    u16 moneyPerWinStandard;
    u16 moneyPerWinMaster;
    u16 moneyClearStandard;
    u16 moneyClearMaster;
};

/*
 * Static descriptor for one built-in 6-Pokemon Rental Team.
 */
struct CustomColosseumRentalDef
{
    u8 id;
    const char *nameUtf8;
    const char *themeUtf8;
    u8 restrictedPolicy;         /* Minimum policy tier required to use this rental */
    u32 unlockFlagBit;           /* 0 = unlocked from start; else unlockFlags bit */
    struct CustomColosseumMonSpec members[PARTY_SIZE];
};

/*
 * Static descriptor for one themed 6-Pokemon Opponent or Leader roster.
 */
struct CustomColosseumOpponentDef
{
    const char *nameUtf8;
    const char *archetypeUtf8;
    const u8 *gbaName;
    enum TrainerClassID trainerClass;
    enum TrainerPicID trainerPic;
    bool8 isLeader;
    u8 rosterPolicy;             /* enum CustomColosseumRosterPolicy */
    u8 aiStyle;                  /* enum CustomColosseumAiStyle */
    u8 doublesCoreCount;         /* 1 or 2: slots locked as opening core in Doubles */
    struct CustomColosseumMonSpec members[PARTY_SIZE];
};

/*
 * Runtime rule predicate for 3-layer roster pool unlocks and overlays.
 * Matches whenever (activeFlags & reqFlags) == reqFlags,
 * (activeFlags & forbidFlags) == 0, and cauldronLevel >= minCauldron.
 */
struct CustomColosseumRosterCond
{
    u16 reqFlags;
    u16 forbidFlags;
    u8 minCauldron;
    u8 pad;
};

/*
 * Weighted reference from a pool slot to one deduplicated build in
 * sGeneratedRosterSets[].
 */
struct CustomColosseumRosterSetRef
{
    u16 setId;                   /* Index into sGeneratedRosterSets[] */
    u8 weight;                   /* Relative draw weight [1..255] */
    u8 pad;
};

/*
 * Compact per-set metadata emitted alongside sGeneratedRosterSets[] so
 * runtime intensity rank-window synthesis can filter formats, gimmick item
 * requirements, inverse-only builds, and base draw weights without parsing TSV.
 */
struct CustomColosseumRosterSetMeta
{
    u8 flags;                    /* COLOSSEUM_SET_META_* bitmask */
    u8 weight;                   /* Base draw weight [1..255] */
    u16 reqFlags;                /* Required COLOSSEUM_ROSTER_COND_* flags (0 = shared CTS+OTS) */
};

/*
 * Compact single member slot descriptor inside a 3-layer generated roster pool
 * (6..12 entries). References 1..8 compatible weighted builds in
 * sGeneratedRosterSetRefs[].
 */
struct CustomColosseumRosterMember
{
    u16 setRefOffset;            /* Offset into sGeneratedRosterSetRefs[] */
    u8 setRefCount;              /* Number of compatible set variants [1..8] */
    u8 flags;                    /* COLOSSEUM_ROSTER_MEM_FLAG_* bitmask */
};

/*
 * Deterministic conditional patch applied to one pool slot when its predicate holds.
 */
struct CustomColosseumRosterOverlay
{
    u8 slotId;
    u8 priority;
    u16 fieldMask;               /* COLOSSEUM_OVL_FIELD_* bitmask */
    struct CustomColosseumRosterCond cond;
    bool8 battleCore;
    bool8 decoyFlag;
    struct CustomColosseumMonSpec spec;
};

/*
 * ROM directory descriptor for one archetype pool (6..12 members + valid 6-mon combos).
 */
struct CustomColosseumRosterPool
{
    u8 poolGroup;                /* enum CustomColosseumPoolGroup */
    u8 format;                   /* enum CustomColosseumFormat */
    u8 roundBand;                /* enum CustomColosseumRosterBand */
    u8 trainerIndex;             /* Aligned trainer slot [0..5] within band */
    u8 archetypeIdx;             /* Archetype index [0..5] for this trainer */
    bool8 isLeader;              /* TRUE for fixed Battle 7 Leaders */
    u8 aiStyle;                  /* enum CustomColosseumAiStyle */
    u8 memberCount;              /* Total members in pool [6..12] */
    u16 memberOffset;            /* Offset into sGeneratedRosterMembers[] */
    u16 comboOffset;             /* Offset into sGeneratedRosterCombos[] */
    u16 comboCount;              /* Number of pre-validated 6-mon bitmasks (>= 1) */
    u16 overlayOffset;           /* Offset into sGeneratedRosterOverlays[] */
    u16 overlayCount;            /* Number of conditional overlays sorted by priority */
    struct CustomColosseumRosterCond unlockCond;
    const char *nameUtf8;
    const char *archetypeUtf8;
    const u8 *gbaName;
    enum TrainerClassID trainerClass;
    enum TrainerPicID trainerPic;
};

/*
 * Static descriptor for one BP Exchange unlock item.
 */
struct CustomColosseumShopDef
{
    u8 id;
    enum CustomColosseumShopKind kind;
    u16 costBp;
    u32 unlockFlagBit;
    u8 targetId;                 /* Rental ID, Colosseum ID, or internal pack index */
    u8 progressionGate;          /* enum CustomColosseumShopGate */
    const char *nameUtf8;
    const char *descUtf8;
};

/*
 * Lightweight pre-battle Survival slot snapshot (12 bytes/mon) used to restore
 * HP, status1, and move PP on an accepted mid-run retry without duplicating
 * struct Pokemon[PARTY_SIZE] in tight EWRAM.
 */
struct CustomColosseumSurvivalSlotSnap
{
    u32 status;
    u16 hp;
    u8 pp[MAX_MON_MOVES];
    u8 pad[2];
};

/*
 * Active 7-battle Colosseum run state stored in EWRAM.
 */
struct CustomColosseumRunState
{
    bool8 runActive;
    bool8 runCleared;
    bool8 runFailed;
    bool8 battleContextActive;
    u8 midRunRetriesLeft;        /* Remaining single-battle retry chances in this run [0..1] */
    bool8 midRunRetryPending;    /* TRUE after a non-forfeit defeat while awaiting retry vs finalize */
    bool8 activeBattleIsRetry;   /* TRUE while replaying a retried round (win reward halved) */
    bool8 activeBattleIsDrawRematch; /* TRUE while replaying the same round after a 15m draw (no penalty) */
    u8 pendingDefeatOutcome;     /* Original B_OUTCOME_* held while midRunRetryPending is TRUE */
    bool8 survivalPreBattleSnapValid; /* TRUE when survivalPreBattleSnap holds pre-battle HP/PP/status */
    struct CustomColosseumSurvivalSlotSnap survivalPreBattleSnap[PARTY_SIZE];
    u8 specialBattleKind;        /* enum CustomMgbaColosseumSpecialKind (0=Normal, 1=Opening, 2=Sparring) */
    u8 colosseumId;              /* enum CustomColosseumId */
    u8 format;                   /* enum CustomColosseumFormat */
    u8 rank;                     /* enum CustomColosseumRank */
    u8 sheetMode;                /* enum CustomColosseumSheetMode (0=Open, 1=Closed, 2=Hybrid) */
    u8 matchFormat;              /* enum CustomColosseumMatchFormat (0=BO1, 1=LeaderBO3, 2=FullBO3) */
    u8 entrySource;              /* enum CustomColosseumEntrySource */
    u8 entryIndex;               /* BattleTeam [0..5] or Rental [0..7] */
    u8 battleIndex;              /* Current round [0..totalBattles-1]; final == Colosseum Leader */
    u8 battlesWonInRun;          /* Round wins accrued during this challenge [0..7] */
    u8 bo3PlayerWins;            /* Games won by player in active BO3 series [0..2] */
    u8 bo3OppWins;               /* Games won by opponent in active BO3 series [0..2] */
    u8 bo3GameIndex;             /* Current 0-based game index inside active BO3 series [0..2] */
    bool8 bo3MidSeries;          /* TRUE while continuing Game 2/3 of the same BO3 opponent */
    u8 bo3PrevPlayerPickedMask;  /* Publicly observed playerRoster slots brought in prior BO3 game(s) */
    u8 bo3PrevPlayerLeadMask;    /* Publicly observed playerRoster slots led in prior BO3 game */
    u8 bo3CurGamePickedMask;     /* Pending current game picked mask committed after game finishes */
    u8 bo3CurGameLeadMask;       /* Pending current game lead mask committed after game finishes */
    u8 cauldronLevel;            /* Fiend's Cauldron level [0..4] (1.0x..2.5x) */
    u8 survivalHealsLeft;        /* Remaining Survival supplies [0..2] */
    bool8 neonTradeAvailable;    /* TRUE after winning Rounds 1..6 in Neon Colosseum */
    bool8 neonTradeDoneThisRound;/* TRUE once 1 Neon swap executed in current Intermission */
    bool8 lastTradeClearedDupItem;/* TRUE if last Neon trade stripped a duplicate held item */
    u8 lastSelectedCount;        /* Valid entries in lastSelectedSlots[] for active battle */
    u16 bpEarnedInRun;           /* Total BP earned so far during this challenge (incl. Cauldron) */
    u16 baseBpEarnedInRun;       /* 1.0x base BP earned so far (guaranteed kept on defeat) */
    u16 lastBattleBpAwarded;     /* BP awarded by the most recent RecordBattleOutcome() */
    u32 moneyEarnedInRun;        /* Total prize money earned so far during this challenge */
    u32 baseMoneyEarnedInRun;    /* 1.0x base money earned so far (guaranteed kept on defeat) */
    u32 lastBattleMoneyAwarded;  /* Prize money awarded by the most recent RecordBattleOutcome() */
    u8 playerRosterCount;        /* Valid entries in playerRoster[] */
    u8 activeVariantIndex;       /* Active opponent roster pattern [0..5] for current battle */
    u8 opponentOrder[CUSTOM_COLOSSEUM_REGULAR_BATTLES_PER_CUP]; /* 6 unique pool indices drawn from [0..9] */
    u8 opponentVariants[CUSTOM_COLOSSEUM_BATTLES_PER_CUP];      /* Pre-rolled pattern [0..2] per round */
    u8 lastSelectedSlots[PARTY_SIZE]; /* playerRoster indices sent into active battle */
    u8 activeGimmickMask;        /* Cached allowedGimmickMask for active battle hooks */
    u8 neonOwnedMask;            /* Bits 0..5: playerRoster slots still originally player-owned in Neon */
    u8 oppPassiveEligibleMask;   /* Bits 0..5: currentOpponentRoster slots eligible for passive */
    u8 battleOppPassiveMask;     /* Bits 0..5: remapped gEnemyParty slots eligible in live battle */
    u8 lastBattlePassiveExpGained; /* Passive EXP awarded to selected slots on most recent win */
    u8 lastBattlePassiveUnlockedCount; /* Count of species newly unlocking passive on most recent win */
    u8 activeAiPolicy;           /* Cached CUSTOM_MGBA_AIB_POLICY_* for active HPTL battle */
    u8 activeAiStyle;            /* Cached enum CustomColosseumAiStyle for active battle */
    u64 activeAiFlags;           /* Cached u64 fallback AI flags for active battle hooks */
    bool8 activeSynthOppValid;   /* TRUE when activeSynthOppDef holds a 3-layer synthesized roster */
    bool8 usedIntensityDynamicRoster; /* TRUE when active round used dynamic rank-window synthesis */
    u8 activeBattleCoreMask;     /* Bits 0..5: opening core hint mask for current opponent */
    u8 activeDecoyMask;          /* Bits 0..5: bluff/decoy slot mask forwarded via HPTB 0x130 */
    u16 activeRosterPoolIdx;     /* Index into sGeneratedRosterPools[], or ROSTER_POOL_NONE */
    u16 activeRosterComboMask;   /* Selected 6-bit-popcount slot bitmask inside active pool */
    u32 runRosterSeed;           /* Per-run entropy seed for weighted set_id selection (active from run 1) */
    u16 activeRosterSetIds[PARTY_SIZE]; /* Selected setId per materialized party slot, or SET_NONE */
    struct CustomColosseumOpponentDef activeSynthOppDef; /* Synthesized 6-mon active opponent */
    struct Pokemon playerRoster[PARTY_SIZE];
    struct Pokemon currentOpponentRoster[PARTY_SIZE];
    struct Pokemon lastDefeatedOpponentRoster[PARTY_SIZE]; /* Snapshot for Neon 1-for-1 trade */
    struct Trainer activeTrainer;/* Synthesized opponent trainer metadata for GetTrainerStructFromId() */
};

/* -------------------------------------------------------------------------
 * Static catalogs & rule construction
 * ------------------------------------------------------------------------- */

/*
 * Returns the static definition for colosseumId, or NULL if out of range.
 */
const struct CustomColosseumCupDef *CustomColosseum_GetCupDef(enum CustomColosseumId colosseumId);

/*
 * Returns the static definition for rentalId in [0, CUSTOM_COLOSSEUM_RENTAL_COUNT),
 * or NULL if out of range.
 */
const struct CustomColosseumRentalDef *CustomColosseum_GetRentalDef(u8 rentalId);

/*
 * Returns the static definition for non-item shopId in [0, CUSTOM_COLOSSEUM_SHOP_COUNT)
 * (Rentals and Cup Passes), or NULL if out of range.
 */
const struct CustomColosseumShopDef *CustomColosseum_GetShopDef(u8 shopId);

/*
 * Returns the competitive rank tier [D..EX] for item from generated_item_packs.h,
 * or CUSTOM_ITEM_RANK_NONE when item is out of range or not a ranked battle item.
 *
 * Params:
 *   item - Upstream enum Item ID.
 * Returns:
 *   enum CustomItemRankTier in [CUSTOM_ITEM_RANK_NONE..CUSTOM_ITEM_RANK_EX].
 */
enum CustomItemRankTier CustomColosseum_GetItemRankTier(enum Item item);

/*
 * Returns the total number of individually purchasable competitive battle items
 * generated from tools/custom_item_rank/item_rank.tsv (353).
 */
u16 CustomColosseum_GetBattleItemCount(void);

/*
 * Returns the static catalog entry at zero-based index in
 * [0, CustomColosseum_GetBattleItemCount()), or NULL if out of range.
 */
const struct CustomColosseumBattleItemEntry *CustomColosseum_GetBattleItemByIndex(u16 index);

/*
 * Looks up the static catalog entry for enum Item in O(1), or returns NULL
 * when item is not in the 353-item competitive BP shop catalog.
 */
const struct CustomColosseumBattleItemEntry *CustomColosseum_FindBattleItem(enum Item item);

/*
 * Reports how many of the 5 base Colosseums (Gate..Starview) have been cleared
 * at least once in either Singles or Doubles.
 */
u8 CustomColosseum_CountClearedBaseCups(void);

/*
 * Reports whether Castle Colosseum (GS rules) has been cleared in Singles or Doubles.
 */
bool32 CustomColosseum_IsCastleCleared(void);

/*
 * Evaluates whether progression gate `gate` is satisfied on the active save
 * (SANDBOX_UNLOCK bypasses all gates).
 */
bool32 CustomColosseum_IsShopGateSatisfied(enum CustomColosseumShopGate gate);

/*
 * Reports whether competitive battle item `item` is currently owned by the player
 * (via ownedItemFlags when Owned Items mode is ON, or SaveBlock1.bag when OFF).
 */
bool32 CustomColosseum_IsBattleItemOwned(enum Item item);

/*
 * Reports whether competitive battle item `item` has passed its Colosseum
 * progression unlock gate (already-owned items and SANDBOX_UNLOCK return TRUE).
 */
bool32 CustomColosseum_IsBattleItemUnlocked(enum Item item);

/*
 * Returns the effective individual BP cost for competitive battle item `item`
 * after applying ITEM_PACK_FREE (bit 19) and SANDBOX_UNLOCK (bit 11).
 * Returns 0 when free or when `item` is not in the battle-item catalog.
 */
u16 CustomColosseum_GetBattleItemEffectiveCostBp(enum Item item);

/*
 * Purchases a single competitive battle item with BP once its Colosseum
 * progression gate is satisfied. Grants ownership in SaveBlock3 ownedItemFlags
 * (or SaveBlock1.bag when Owned Items mode is OFF).
 *
 * Params:
 *   item - Competitive enum Item ID from the 353-item catalog.
 * Returns:
 *   CUSTOM_COLOSSEUM_OK on purchase;
 *   CUSTOM_COLOSSEUM_ERR_INVALID_ARG if not in catalog;
 *   CUSTOM_COLOSSEUM_ERR_ALREADY_UNLOCKED if already owned;
 *   CUSTOM_COLOSSEUM_ERR_LOCKED_SHOP if progression gate is unmet;
 *   CUSTOM_COLOSSEUM_ERR_INSUFFICIENT_BP if BP is short.
 */
enum CustomColosseumResult CustomColosseum_PurchaseBattleItem(enum Item item);

/*
 * Counts how many of the 353 competitive battle items the player currently owns.
 */
u16 CustomColosseum_CountOwnedBattleItems(void);

/*
 * Returns the static opponent roster definition for a regular pool tier
 * (0=Standard, 1=GS, 2=Unrestricted) and index [0..9], or NULL if out of range.
 */
const struct CustomColosseumOpponentDef *CustomColosseum_GetRegularOpponentDef(u8 tier, u8 index);

/*
 * Returns the static Standard-rank Colosseum Leader roster definition for
 * colosseumId, or NULL if colosseumId is out of range.
 */
const struct CustomColosseumOpponentDef *CustomColosseum_GetLeaderOpponentDef(enum CustomColosseumId colosseumId);

/*
 * Returns the rank-specific Colosseum Leader roster definition (Standard vs
 * Master upgraded rematch team) for (colosseumId, rank), or NULL if invalid.
 */
const struct CustomColosseumOpponentDef *CustomColosseum_GetLeaderOpponentDefForRank(enum CustomColosseumId colosseumId, enum CustomColosseumRank rank);

/*
 * Resolves the Battle 7 Leader preview roster (6 specs, display name, and
 * archetype subtitle) for the Colosseum Lobby UI from the compiled 3-layer
 * generated roster pools matching (colosseumId, previewLeaderCup, format,
 * rank, cauldronLevel).
 *
 * Params:
 *   colosseumId      - Selected Colosseum cup (drives intensity tier curve).
 *   previewLeaderCup - Effective Leader cup (equals colosseumId except Factory
 *                      GS/Unrestricted rentals mapped to Castle/Starview).
 *   format           - Selected format (Singles or Doubles).
 *   rank             - Selected rank (Standard or Master).
 *   cauldronLevel    - Selected Fiend's Cauldron step [0..14] (4 = 100%).
 *   outMembers       - Output buffer receiving the 6 Leader specs.
 *   outNameUtf8      - Optional output receiving the Leader UTF-8 name.
 *   outArchetypeUtf8 - Optional output receiving the archetype/mode subtitle.
 * Returns:
 *   TRUE when a matching generated Leader pool was resolved; FALSE otherwise.
 */
bool32 CustomColosseum_GetLeaderPreviewRoster(
    enum CustomColosseumId colosseumId,
    enum CustomColosseumId previewLeaderCup,
    enum CustomColosseumFormat format,
    enum CustomColosseumRank rank,
    u8 cauldronLevel,
    struct CustomColosseumMonSpec outMembers[PARTY_SIZE],
    const char **outNameUtf8,
    const char **outArchetypeUtf8);

/*
 * Reports whether opp is allowed to vary across multiple 6-Pokemon roster
 * patterns according to its explicit rosterPolicy and isLeader boss flag.
 *
 * Params:
 *   opp - Base or variant opponent descriptor (returns FALSE if NULL).
 * Returns:
 *   TRUE when FIXED is not set and either VARIANT_POOL is set or (AUTO && !isLeader).
 */
bool32 CustomColosseum_OpponentAllowsRosterVariants(const struct CustomColosseumOpponentDef *opp);

/*
 * Returns how many roster patterns (1 or CUSTOM_COLOSSEUM_ROSTER_VARIANT_COUNT)
 * are available for baseOpp (0 if baseOpp is NULL).
 *
 * Params:
 *   baseOpp - Pointer to a base opponent descriptor in ROM.
 * Returns:
 *   0 if NULL; 3 when policy allows variants and variant tables exist; 1 otherwise.
 */
u8 CustomColosseum_GetOpponentVariantCount(const struct CustomColosseumOpponentDef *baseOpp);

/*
 * Resolves a specific roster pattern [0..count-1] for baseOpp.
 * Variant 0 always returns baseOpp; variants 1..2 return generated ROM patterns
 * when enabled for baseOpp.
 *
 * Params:
 *   baseOpp      - Base opponent descriptor pointer (returns NULL if NULL).
 *   variantIndex - Zero-based pattern index [0..2].
 * Returns:
 *   Pointer to the resolved opponent descriptor, or NULL if out of range.
 */
const struct CustomColosseumOpponentDef *CustomColosseum_GetOpponentVariantDef(const struct CustomColosseumOpponentDef *baseOpp, u8 variantIndex);

/*
 * Returns the active variant opponent descriptor for the current battle round
 * (or NULL when no Colosseum run is active).
 *
 * Preconditions:
 *   sRunState.runActive == TRUE.
 * Returns:
 *   Active Pattern A/B/C descriptor matching currentOpponentRoster, or NULL if idle.
 */
const struct CustomColosseumOpponentDef *CustomColosseum_GetActiveOpponentVariantDef(void);

/*
 * Returns the active opponent roster pattern index [0..2] for the current round
 * (always 0 when idle or facing a fixed-roster opponent).
 */
u8 CustomColosseum_GetActiveVariantIndex(void);

/*
 * Returns the 6-bit bluff/decoy slot bitmask for the active Colosseum opponent
 * roster (bits 0..5 map to currentOpponentRoster[0..5]).
 *
 * Preconditions:
 *   Safe to call in any state.
 * Returns:
 *   6-bit decoy mask when a 3-layer synthesized Colosseum battle is active;
 *   0 when idle or using legacy fixed/variant tables.
 */
u8 CustomColosseum_GetActiveDecoyMask(void);

/*
 * Returns the 6-bit battle-core slot bitmask for the active Colosseum opponent
 * roster (bits 0..5 map to currentOpponentRoster[0..5]).
 *
 * Preconditions:
 *   Safe to call in any state.
 * Returns:
 *   6-bit battle-core mask when a 3-layer synthesized Colosseum battle is active;
 *   0 when idle or using legacy fixed/variant tables.
 */
u8 CustomColosseum_GetActiveBattleCoreMask(void);

/*
 * Returns the active index into sGeneratedRosterPools[] for diagnostics/tests,
 * or CUSTOM_COLOSSEUM_ROSTER_POOL_NONE (0xFFFF) when idle or on the legacy path.
 */
u16 CustomColosseum_GetActiveRosterPoolIndex(void);

/*
 * Returns the active 6-mon combo bitmask selected inside the active pool
 * (0 when idle or on the legacy path).
 */
u16 CustomColosseum_GetActiveRosterComboMask(void);

/*
 * Returns the selected sGeneratedRosterSets[] index for opponent party slot
 * `slotIndex` [0..PARTY_SIZE-1], or CUSTOM_COLOSSEUM_ROSTER_SET_NONE (0xFFFF)
 * when idle, out of range, or running on legacy tables.
 *
 * Params:
 *   slotIndex - Opponent party slot [0..5].
 * Returns:
 *   Active setId in [0, CUSTOM_COLOSSEUM_GENERATED_SET_COUNT), or SET_NONE.
 */
u16 CustomColosseum_GetActiveRosterSetId(u8 slotIndex);

/*
 * Returns the per-run roster RNG seed rolled at run start for weighted set_id
 * selection (0 when no run is active).
 *
 * Returns:
 *   Non-zero 32-bit seed while a Colosseum run is active; 0 when idle.
 */
u32 CustomColosseum_GetRunRosterSeed(void);

/*
 * Populates outRules with the exact entry clauses (Species/Item/Egg clauses,
 * Lv50 normalization, min/max party size for format, and restrictedPolicy)
 * enforced by (colosseumId, format).
 *
 * Returns:
 *   TRUE if outRules was populated; FALSE if arguments are invalid.
 */
bool32 CustomColosseum_BuildBattleRules(enum CustomColosseumId colosseumId, enum CustomColosseumFormat format, struct CustomBattleRules *outRules);

/*
 * Populates outRules with the effective Team Preview validation rules for the
 * currently active Colosseum run. Inherits baseline cup/format clauses from
 * CustomColosseum_BuildBattleRules(), then aligns restrictedPolicy with the
 * chosen Factory rental tier (Standard / GS Max-2 / Unlimited) or allows
 * restricted/mythical species legally acquired via Neon Trade.
 *
 * Params:
 *   outRules - Destination rule struct (returns FALSE if NULL).
 * Preconditions:
 *   A Colosseum run has been started via CustomColosseum_StartRun*() (runActive == TRUE).
 * Postconditions:
 *   When returning TRUE, outRules contains valid clauses ready for CustomTeamPreview_InitFromParties().
 * Returns:
 *   TRUE when a run is active and outRules was populated; FALSE if outRules is NULL or no run is active.
 */
bool32 CustomColosseum_BuildActiveRunRules(struct CustomBattleRules *outRules);

/*
 * Returns the required Team Preview pick count (3 for Singles, 4 for Doubles).
 */
u8 CustomColosseum_GetPickCount(enum CustomColosseumFormat format);

/*
 * Computes the competitive AI flag bitmask for the given format, rank, and
 * leader flag (compat entry point delegating to ComputeAiFlagsForBattle).
 */
u64 CustomColosseum_ComputeAiFlags(enum CustomColosseumFormat format, enum CustomColosseumRank rank, bool32 isLeader);

/*
 * Computes round-scaled and archetype-tuned AI flags for a Colosseum battle
 * (early rounds use fair baseline scoring; later rounds, Master Rank, and
 * Leaders escalate switching, field-effect priority, deep Doubles partner
 * thinking, Singles ace ordering, and Master Leader prediction).
 */
u64 CustomColosseum_ComputeAiFlagsForBattle(
    enum CustomColosseumFormat format,
    enum CustomColosseumRank rank,
    u8 battleIndex,
    enum CustomColosseumAiStyle aiStyle);

/*
 * Computes the external beginner AI flag preset for the Opening Exhibition
 * single battle (no core battle_ai_main.c mutation; avoids smart switching,
 * assumptions, and prediction so first-time players can enjoy a natural win).
 */
u64 CustomColosseum_ComputeAiFlagsForOpening(void);

/*
 * Returns the static 6-mon Welcome Challenger roster used for the Opening
 * Exhibition 3v3 battle (slots 0..2 are sent into battle in order).
 */
const struct CustomColosseumOpponentDef *CustomColosseum_GetOpeningOpponentDef(void);

/*
 * Starts the 1-battle Opening Exhibition in Gate Colosseum (3v3 Singles,
 * external beginner AI preset, zero mutation to SaveBlock3 cup records).
 *
 * Returns:
 *   CUSTOM_COLOSSEUM_OK on success; CUSTOM_COLOSSEUM_ERR_RULE_VIOLATION if
 *   fewer than 3 non-egg player party mons are available.
 */
enum CustomColosseumResult CustomColosseum_StartOpeningExhibition(void);

/*
 * Starts a zero-stakes 1-battle Sparring test match from HPTD using the
 * player's current Party (normalized non-destructively to Lv50) against a
 * Gate Standard opponent on Gate Normal BG. Never mutates BP, money, streak,
 * wins, losses, or cup records.
 *
 * Params:
 *   format - Singles (3v3, needs >= 3 mons) or Doubles (4v4, needs >= 4 mons).
 * Returns:
 *   CUSTOM_COLOSSEUM_OK on success; CUSTOM_COLOSSEUM_ERR_RULE_VIOLATION if
 *   party lacks enough non-egg mons.
 */
enum CustomColosseumResult CustomColosseum_StartSparringBattle(enum CustomColosseumFormat format);

/*
 * Reports active special single-battle mode (0=Normal cup, 1=Opening, 2=Sparring).
 */
u8 CustomColosseum_GetActiveSpecialKind(void);

/*
 * Materializes a single struct CustomColosseumMonSpec into a battle-ready Lv50
 * struct Pokemon, adapting ability points to Champions or Vanilla EV mode and
 * gating AI Tera/Dynamax metadata against allowedGimmickMask.
 *
 * Preconditions:
 *   outMon and spec are non-NULL and spec->species is valid.
 */
void CustomColosseum_BuildMonFromSpec(struct Pokemon *outMon, const struct CustomColosseumMonSpec *spec, u8 allowedGimmickMask);

/*
 * Materializes all 6 members of rentalId into outParty[0..5].
 *
 * Returns:
 *   6 on success; 0 if outParty is NULL or rentalId is out of range.
 */
u8 CustomColosseum_BuildRentalTeam(u8 rentalId, u8 allowedGimmickMask, struct Pokemon *outParty);

/* -------------------------------------------------------------------------
 * Persistent progression, unlocks, BP economy, and Sandbox mode
 * ------------------------------------------------------------------------- */

/*
 * Reports whether Option Menu SANDBOX UNLOCK (customFlags bit 11) is enabled.
 * When TRUE, all cups, ranks, and rentals are playable immediately without
 * altering earned BP or persisted unlockFlags.
 */
bool32 CustomColosseum_IsSandboxUnlocked(void);
void CustomColosseum_SetSandboxUnlocked(bool32 enabled);

/*
 * Reports unlock eligibility for cups, ranks, and rental teams.
 * Returns FALSE for out-of-range IDs.
 */
bool32 CustomColosseum_IsCupUnlocked(enum CustomColosseumId colosseumId);
bool32 CustomColosseum_IsRankUnlocked(enum CustomColosseumId colosseumId, enum CustomColosseumRank rank);
bool32 CustomColosseum_IsRentalUnlocked(u8 rentalId);
bool32 CustomColosseum_IsRentalEligibleForCup(u8 rentalId, enum CustomColosseumId colosseumId);

/*
 * Persistent BP & record accessors backed by gSaveBlock3Ptr->custom.colosseum.
 */
u16 CustomColosseum_GetBp(void);
u32 CustomColosseum_GetLifetimeBp(void);
void CustomColosseum_AddBp(u16 amount);
bool32 CustomColosseum_TrySpendBp(u16 amount);
const struct CustomColosseumSaveData *CustomColosseum_GetSaveData(void);
const struct CustomColosseumCupRecord *CustomColosseum_GetCupRecord(enum CustomColosseumId colosseumId);

/*
 * Returns the effective BP cost for a BP Exchange entry after applying
 * ITEM_PACK_FREE (bit 19) for item packs and SANDBOX_UNLOCK (bit 11).
 *
 * Params:
 *   shopId - Zero-based shop index in [0, CUSTOM_COLOSSEUM_SHOP_COUNT).
 * Returns:
 *   Effective BP cost (0 when free-override applies or shopId is invalid).
 */
u16 CustomColosseum_GetShopEffectiveCostBp(u8 shopId);

/*
 * Reports whether a BP Exchange entry's progression gate is currently met.
 * Already-purchased items and SANDBOX_UNLOCK (bit 11) always return TRUE.
 *
 * Params:
 *   shopId - Zero-based shop index in [0, CUSTOM_COLOSSEUM_SHOP_COUNT).
 * Returns:
 *   TRUE when shopId is in range and purchasable (or already owned); FALSE if
 *   shopId is out of range or locked behind an unmet Colosseum clear milestone.
 */
bool32 CustomColosseum_IsShopItemUnlocked(u8 shopId);

/*
 * Purchases a BP Exchange entry (item pack, rental unlock, or cup pass).
 * Item packs route cost/free/balance checks through CustomEconomy so
 * ITEM_PACK_FREE (bit 19) and SANDBOX_UNLOCK (bit 11) apply consistently.
 *
 * Returns:
 *   CUSTOM_COLOSSEUM_OK on purchase (deducts BP, sets unlock bit, grants pack items);
 *   CUSTOM_COLOSSEUM_ERR_INVALID_ARG / ALREADY_UNLOCKED / LOCKED_SHOP / INSUFFICIENT_BP on failure.
 */
enum CustomColosseumResult CustomColosseum_PurchaseShopItem(u8 shopId);
bool32 CustomColosseum_IsShopItemPurchased(u8 shopId);

/*
 * Backfills missing items in CustomOwnedItems for every item pack whose unlock
 * bit is already set in gSaveBlock3Ptr->custom.colosseum.unlockFlags.
 *
 * Preconditions:
 *   Safe to call on any SaveBlock3 state; no-op when CustomSave_IsValid() is FALSE.
 * Postconditions:
 *   Every item currently defined in an unlocked pack has its ownership bit set.
 *   BP, unlockFlags, and SaveBlock1.bag are never modified.
 */
void CustomColosseum_SyncUnlockedItemPacks(void);

/* -------------------------------------------------------------------------
 * 7-battle challenge state machine & battle-engine hooks
 * ------------------------------------------------------------------------- */

/*
 * Validates eligibility and starts a new 7-battle Colosseum run in EWRAM,
 * snapshotting a non-mutating Lv50 copy of the player's entry party and
 * scheduling 6 unique themed opponents plus the Colosseum Leader on Battle 7.
 *
 * Params:
 *   colosseumId   - Target theme Colosseum [0..CUSTOM_COLOSSEUM_COUNT-1].
 *   format        - Singles (6->3) or Doubles (6->4).
 *   rank          - Standard or Master.
 *   entrySource   - Party, BattleTeam, or Rental.
 *   entryIndex    - BattleTeam ID [0..5] or Rental ID [0..5] (ignored for Party).
 *   outRuleResult - Optional detailed rule violation when RULE_VIOLATION is returned.
 * Returns:
 *   CUSTOM_COLOSSEUM_OK if run is active and ready for Battle 1/7; specific error code otherwise.
 */
enum CustomColosseumResult CustomColosseum_StartRun(
    enum CustomColosseumId colosseumId,
    enum CustomColosseumFormat format,
    enum CustomColosseumRank rank,
    enum CustomColosseumEntrySource entrySource,
    u8 entryIndex,
    struct CustomBattleRuleResult *outRuleResult);

/*
 * Builds the current round's 6-Pokemon opponent roster and refreshes the
 * synthesized activeTrainer / activeAiFlags / activeGimmickMask for battle launch.
 *
 * Params:
 *   outOpponentRoster - Optional buffer receiving up to 6 materialized opponent mons.
 *   outOpponentCount  - Optional output receiving opponent roster count (6).
 * Returns:
 *   Pointer to the active opponent's static definition, or NULL if no run is active.
 */
const struct CustomColosseumOpponentDef *CustomColosseum_PrepareCurrentBattle(
    struct Pokemon *outOpponentRoster,
    u8 *outOpponentCount);

/*
 * Resolves the active Colosseum battle's AI team-selection variety context
 * (FIRST_MEETING / LOSS_RETRY / REMATCH_VARIETY) and a non-zero RNG seed
 * derived from persistent cup attempts/clears (or sparring attempts) without
 * growing SaveBlock3.
 *
 * Preconditions:
 *   sRunState.runActive == TRUE for meaningful run state; returns DETERMINISTIC / 0 when idle.
 */
void CustomColosseum_ResolveSelectionVariety(u8 *outContext, u32 *outSeed);

/*
 * Computes the fair matchup-aware opponent team selection indices [0..5] for
 * the active Colosseum battle (3 for Singles, 4 for Doubles), preserving
 * Doubles synergy lead pairs and avoiding pure Doubles-support slots in Singles.
 *
 * Returns:
 *   Number of selected indices written to outIndices (0 if idle or NULL).
 */
u8 CustomColosseum_SelectOpponentIndices(u8 *outIndices, u8 maxOutCount);

/*
 * Selects pickCount (3 for Singles, 4 for Doubles) battle-ready opponent mons
 * from the prepared 6-Pokemon opponent roster into outSlice[0..pickCount-1]
 * using CustomColosseum_SelectOpponentIndices().
 *
 * Returns:
 *   Number of opponent mons written (0 if no run is active or outSlice is NULL).
 */
u8 CustomColosseum_BuildOpponentBattleSlice(struct Pokemon *outSlice, u8 maxOutCount);

/*
 * Records the outcome of the current Colosseum battle (B_OUTCOME_WON vs defeat/forfeit),
 * awards per-battle BP and Battle-7 Clear Bonus BP, updates persistent SaveBlock3
 * records, and advances or concludes the run.
 *
 * Returns:
 *   CUSTOM_COLOSSEUM_OK when processed; CUSTOM_COLOSSEUM_ERR_RUN_NOT_ACTIVE if idle.
 */
enum CustomColosseumResult CustomColosseum_RecordBattleOutcome(u8 battleOutcome);

/*
 * Aborts any active Colosseum run and clears live battle hook state safely.
 */
void CustomColosseum_AbortRun(void);

/*
 * Returns read-only pointer to the EWRAM Colosseum run state.
 */
const struct CustomColosseumRunState *CustomColosseum_GetRunState(void);

/*
 * Brackets live battle execution so thin upstream hooks (trainer struct, AI flags,
 * gimmick gating, bag lock, forfeit, EXP/money suppression) activate ONLY inside
 * an active Colosseum battle.
 */
void CustomColosseum_BeginBattleContext(void);
void CustomColosseum_EndBattleContext(void);

/*
 * Returns the special rule mode for colosseumId (NORMAL for out-of-range IDs).
 */
enum CustomColosseumSpecialRule CustomColosseum_GetSpecialRule(enum CustomColosseumId colosseumId);

/*
 * Returns the quarter-unit reward multiplier numerator (4, 5, 6, 8, or 10) for
 * Fiend's Cauldron level [0..4] representing 1.00x / 1.25x / 1.50x / 2.00x / 2.50x.
 */
u8 CustomColosseum_GetCauldronMultiplierQuarter(u8 cauldronLevel);

/*
 * Validates eligibility and starts a new 7-battle Colosseum run with explicit
 * Fiend's Cauldron level [0..4]. Progressive opponent tier rank-up and boosted
 * rewards apply across all 8 Colosseums.
 */
enum CustomColosseumResult CustomColosseum_StartRunWithCauldron(
    enum CustomColosseumId colosseumId,
    enum CustomColosseumFormat format,
    enum CustomColosseumRank rank,
    enum CustomColosseumEntrySource entrySource,
    u8 entryIndex,
    u8 cauldronLevel,
    struct CustomBattleRuleResult *outRuleResult);

/*
 * Validates eligibility and starts a new Colosseum run with explicit Fiend's Cauldron
 * level [0..14], team sheet disclosure mode (Open / Closed / Hybrid), and match format
 * (All-BO1 / Leader-BO3 / 4-Round Full-BO3).
 *
 * Preconditions:
 *   colosseumId, format, rank, entrySource, sheetMode, matchFormat, and cauldronLevel
 *   must be within enum bounds; SaveBlock3 is lazily initialized if needed.
 * Postconditions:
 *   On CUSTOM_COLOSSEUM_OK, persists last preferences into SaveBlock3 v9 and initializes
 *   EWRAM run state at Round 1 (battleIndex == 0, BO3 counters zeroed).
 * Returns:
 *   CUSTOM_COLOSSEUM_OK on success, or CUSTOM_COLOSSEUM_ERR_* on validation/lock failure.
 */
enum CustomColosseumResult CustomColosseum_StartRunWithRules(
    enum CustomColosseumId colosseumId,
    enum CustomColosseumFormat format,
    enum CustomColosseumRank rank,
    enum CustomColosseumEntrySource entrySource,
    u8 entryIndex,
    u8 cauldronLevel,
    enum CustomColosseumSheetMode sheetMode,
    enum CustomColosseumMatchFormat matchFormat,
    struct CustomBattleRuleResult *outRuleResult);

/*
 * Returns total rounds in a run for matchFormat: 4 for FULL_BO3, 7 for BO1 / LEADER_BO3.
 */
u8 CustomColosseum_GetTotalBattlesForMatchFormat(enum CustomColosseumMatchFormat matchFormat);

/*
 * Returns total rounds in the currently active run (4 for FULL_BO3, 7 otherwise).
 */
u8 CustomColosseum_GetTotalBattlesInRun(void);

/*
 * Reports whether battleIndex is the Colosseum Leader final round for matchFormat.
 */
bool32 CustomColosseum_IsLeaderBattleIndex(u8 battleIndex, enum CustomColosseumMatchFormat matchFormat);

/*
 * Reports whether Open Team Sheet disclosure applies for (sheetMode, battleIndex, matchFormat).
 */
bool32 CustomColosseum_IsRoundOpenSheet(
    enum CustomColosseumSheetMode sheetMode,
    u8 battleIndex,
    enum CustomColosseumMatchFormat matchFormat);

/*
 * Reports whether Best-of-3 (first to 2 wins) applies for (matchFormat, battleIndex).
 */
bool32 CustomColosseum_IsRoundBo3(enum CustomColosseumMatchFormat matchFormat, u8 battleIndex);

/*
 * Queries active run's current round / live battle Open Sheet and BO3 states.
 * All return FALSE outside normal Colosseum runs (including Opening and Sparring).
 */
bool32 CustomColosseum_IsCurrentRoundOpenSheet(void);
bool32 CustomColosseum_IsActiveBattleOpenSheet(void);
bool32 CustomColosseum_IsCurrentRoundBo3(void);
bool32 CustomColosseum_IsActiveBattleBo3(void);

/*
 * Reads/writes persisted v9 sheet mode, match format, and records filter preferences.
 */
enum CustomColosseumSheetMode CustomColosseum_GetLastSheetMode(void);
enum CustomColosseumMatchFormat CustomColosseum_GetLastMatchFormat(void);
u8 CustomColosseum_GetLastRecordCombo(void);
void CustomColosseum_SetLastRecordCombo(u8 combo);

/*
 * Returns read-only pointer to v9 per-mode cup record for colosseumId, or NULL if invalid.
 */
const struct CustomColosseumModeCupRecord *CustomColosseum_GetModeCupRecord(enum CustomColosseumId colosseumId);

/*
 * Returns the 2-bit clear rank (0=none, 1=Standard, 2=Master) achieved for one
 * (colosseumId, format, sheetMode, matchFormat) combination.
 */
u8 CustomColosseum_GetModeClearRank(
    enum CustomColosseumId colosseumId,
    enum CustomColosseumFormat format,
    enum CustomColosseumSheetMode sheetMode,
    enum CustomColosseumMatchFormat matchFormat);

/*
 * Voluntarily retires from an active Colosseum run during Intermission.
 * Resets streak and concludes the run while preserving 100% of Cauldron-boosted
 * BP and prize money already earned during this run, unless a defeat or active
 * mid-run retry is still unresolved (in which case >100% bonus is clawed back).
 */
enum CustomColosseumResult CustomColosseum_RetireRun(void);

/*
 * Reports whether the active Colosseum run is paused after a first non-forfeit
 * defeat awaiting the player's choice to retry the same battle or finalize loss.
 *
 * Returns:
 *   TRUE when runActive && midRunRetryPending; FALSE otherwise.
 */
bool32 CustomColosseum_IsMidRunRetryPending(void);

/*
 * Consumes the run's remaining mid-run retry chance and prepares the exact same
 * round and opponent roster for an immediate rematch (halving that battle's win
 * BP and prize money on victory while preserving Fiend's Cauldron and clear bonus).
 *
 * Preconditions:
 *   CustomColosseum_IsMidRunRetryPending() == TRUE and midRunRetriesLeft > 0.
 * Postconditions:
 *   On CUSTOM_COLOSSEUM_OK, midRunRetriesLeft is decremented, midRunRetryPending
 *   is cleared, activeBattleIsRetry is TRUE, Survival pre-battle HP/PP/status is
 *   restored if captured, and neonTradeAvailable is cleared.
 * Returns:
 *   CUSTOM_COLOSSEUM_OK on success; CUSTOM_COLOSSEUM_ERR_RUN_NOT_ACTIVE when no
 *   run is active or no mid-run retry is pending; CUSTOM_COLOSSEUM_ERR_RULE_VIOLATION
 *   when no retry chances remain.
 */
enum CustomColosseumResult CustomColosseum_AcceptMidRunRetry(void);

/*
 * Finalizes a pending first defeat when the player declines the mid-run retry,
 * executing >100% Fiend's Cauldron bonus clawback, loss/streak persistence, and
 * run termination using the stored pendingDefeatOutcome.
 *
 * Preconditions:
 *   CustomColosseum_IsMidRunRetryPending() == TRUE.
 * Postconditions:
 *   On CUSTOM_COLOSSEUM_OK, runActive == FALSE, runFailed == TRUE,
 *   midRunRetryPending == FALSE, and defeat stats/clawback are persisted.
 * Returns:
 *   CUSTOM_COLOSSEUM_OK on success; CUSTOM_COLOSSEUM_ERR_RUN_NOT_ACTIVE if no
 *   pending defeat exists.
 */
enum CustomColosseumResult CustomColosseum_FinalizePendingDefeat(void);

/*
 * Records which playerRoster[] slot indices were sent into the active battle
 * so Survival Colosseum writes post-battle HP/PP/status back to the exact slots.
 */
void CustomColosseum_RecordSelectedSlots(const u8 *rosterSlots, u8 count);

/*
 * Returns a 6-bit mask of alive (HP > 0) members in sRunState.playerRoster[].
 */
u8 CustomColosseum_GetSurvivalAliveMask(void);

/*
 * Returns the count of alive (HP > 0) members in sRunState.playerRoster[].
 */
u8 CustomColosseum_GetSurvivalAliveCount(void);

/*
 * Copies post-battle HP, PP, and status1 from postBattleParty[0..count-1] back
 * into sRunState.playerRoster[lastSelectedSlots[i]] for Survival Colosseum runs
 * without mutating held items or the player's real party/box storage.
 */
bool32 CustomColosseum_SyncSurvivalPartyAfterBattle(const struct Pokemon *postBattleParty, u8 count);

/*
 * Consumes 1 Survival supply charge during Intermission to heal alive HP (+50%),
 * restore all PP & cure status1, or revive 1 fainted mon (targetSlot or first
 * fainted when 0xFF) to 50% Max HP. Rejects no-op supplies without burning uses.
 */
enum CustomColosseumResult CustomColosseum_ApplySurvivalSupply(enum CustomColosseumSupplyKind kind, u8 targetSlot);

/*
 * Checks whether Neon Colosseum 1-for-1 trade (oppSlot -> selfSlot) obeys
 * Species Clause and reports whether duplicate held item auto-clear will trigger.
 */
bool32 CustomColosseum_CanTradeNeonSlot(u8 oppSlot, u8 selfSlot, bool32 *outWillClearDupItem);

/*
 * Executes a single Neon Colosseum 1-for-1 trade copying
 * lastDefeatedOpponentRoster[oppSlot] into playerRoster[selfSlot] (clearing any
 * duplicate held item cleanly) without modifying real party or PC storage.
 */
enum CustomColosseumResult CustomColosseum_ExecuteNeonTrade(u8 oppSlot, u8 selfSlot, bool32 *outClearedDupItem);

/*
 * Thin battle-engine hook queries (safe no-op defaults outside Colosseum battles).
 */
bool32 CustomColosseum_IsBattleActive(void);
const struct Trainer *CustomColosseum_GetActiveTrainerStruct(void);
/*
 * Returns the UTF-8 Japanese display name of the active Colosseum opponent
 * (including Opening Exhibition / Sparring / Leaders), or NULL outside an
 * active Colosseum battle.
 */
const char *CustomColosseum_GetActiveTrainerNameUtf8(void);
u64 CustomColosseum_GetActiveAiFlags(void);
/*
 * Returns the host-side HPTL policy tier (CUSTOM_MGBA_AIB_POLICY_*) for the
 * active Colosseum battle. Returns CUSTOM_MGBA_AIB_POLICY_AUTO_MAX outside an
 * active Colosseum battle so non-Colosseum battles default to full host search.
 */
u8 CustomColosseum_GetActiveAiPolicy(void);
/*
 * Returns the opponent's archetype style hint (enum CustomColosseumAiStyle)
 * for the active Colosseum battle, or CUSTOM_COLOSSEUM_AI_BALANCED outside an
 * active Colosseum battle.
 */
u8 CustomColosseum_GetActiveAiStyle(void);
bool32 CustomColosseum_IsGimmickAllowed(enum Gimmick gimmick);

/* -------------------------------------------------------------------------
 * BGM presentation lookup (single table for FRLG defaults & future custom MIDI)
 * ------------------------------------------------------------------------- */

/*
 * Returns the BGM song ID for Poketopia Home Hub, PoketopiaLobby, and HPT7 Lobby.
 *
 * Preconditions:
 *   None (pure ROM constant lookup).
 * Postconditions:
 *   Returns MUS_RG_TRAINER_TOWER when CUSTOM_KANTO_PRESENTATION is TRUE,
 *   or MUS_B_TOWER_RS otherwise.
 */
u16 CustomColosseum_GetHomeBgm(void);

/*
 * Returns the BGM song ID played on the 7-win Cup Clear Result screen.
 *
 * Preconditions:
 *   None (pure ROM constant lookup).
 * Postconditions:
 *   Returns MUS_RG_HALL_OF_FAME when CUSTOM_KANTO_PRESENTATION is TRUE,
 *   or MUS_B_TOWER_RS otherwise.
 */
u16 CustomColosseum_GetClearResultBgm(void);

/*
 * Returns the per-facility Intermission BGM song ID for colosseumId.
 *
 * Params:
 *   colosseumId - Facility index in [0, CUSTOM_COLOSSEUM_COUNT).
 * Returns:
 *   Facility-specific FRLG BGM when CUSTOM_KANTO_PRESENTATION is TRUE;
 *   falls back to CustomColosseum_GetHomeBgm() if colosseumId is out of range
 *   or CUSTOM_KANTO_PRESENTATION is FALSE.
 */
u16 CustomColosseum_GetIntermissionBgm(enum CustomColosseumId colosseumId);

/*
 * Resolves the battle BGM song ID for a Colosseum, Opening Exhibition, or
 * Sparring battle from a single static per-facility table.
 *
 * Params:
 *   colosseumId       - Facility index in [0, CUSTOM_COLOSSEUM_COUNT).
 *   rank              - Standard or Master rank.
 *   battleIndex       - Current round [0..6]; 6 selects the Leader track.
 *   cauldronLevel     - Fiend's Cauldron level [0..4]; >= 4 escalates Battle 7
 *                       to the Master Leader track even in Standard rank.
 *   specialBattleKind - 0=Normal cup, 1=Opening Exhibition, 2=Sparring.
 * Returns:
 *   Non-zero MUS_* song ID. Special battles (Opening/Sparring) and invalid
 *   colosseumId fall back to MUS_RG_VS_TRAINER (or MUS_VS_TRAINER when Kanto
 *   presentation is disabled).
 */
u16 CustomColosseum_GetBattleBgm(
    enum CustomColosseumId colosseumId,
    enum CustomColosseumRank rank,
    u8 battleIndex,
    u8 cauldronLevel,
    u8 specialBattleKind);

/*
 * Returns the post-battle Victory BGM song ID for an active Colosseum battle.
 *
 * Params:
 *   isLeaderBattle - TRUE for Round 7 (Colosseum Leader), FALSE for Rounds 1..6.
 * Returns:
 *   FRLG victory BGM (MUS_RG_VICTORY_GYM_LEADER / MUS_RG_VICTORY_TRAINER) when
 *   CUSTOM_KANTO_PRESENTATION is TRUE; Hoenn defaults otherwise.
 */
u16 CustomColosseum_GetVictoryBgm(bool32 isLeaderBattle);

/*
 * Starts songNum on the BGM player via PlayBGM() unless that exact song header
 * is already actively playing (when forceRestart is FALSE).
 *
 * Params:
 *   songNum      - Target MUS_* song ID (MUS_NONE is a safe no-op).
 *   forceRestart - TRUE restarts songNum unconditionally; FALSE avoids
 *                  stuttering when songNum is already playing.
 * Postconditions:
 *   Respects sound.c global music mute state via PlayBGM().
 */
void CustomColosseum_PlayBgmIfChanged(u16 songNum, bool32 forceRestart);

/*
 * Clears all BP-exchange item pack unlock bits (bits 4..15,
 * CUSTOM_COLOSSEUM_UNLOCK_ALL_PACKS_MASK) in SaveBlock3.custom.colosseum.unlockFlags
 * without altering rental/pass unlocks (bits 0..3), BP, lifetimeBp, cups[], or quest.
 *
 * Preconditions:
 *   gSaveBlock3Ptr points to valid SaveBlock3 storage; initializes defaults if invalid.
 * Postconditions:
 *   Subsequent EnsureSaveReady() / CustomColosseum_SyncUnlockedItemPacks() calls will
 *   not re-grant any item pack until repurchased.
 */
void CustomColosseum_ResetItemPacks(void);

/*
 * Sets spendable Colosseum BP directly to `amount` (clamped at CUSTOM_COLOSSEUM_MAX_BP)
 * without modifying cumulative `lifetimeBp` so additive Poketopia Rating never drops.
 *
 * Params:
 *   amount - Target spendable BP balance.
 * Preconditions:
 *   gSaveBlock3Ptr points to valid SaveBlock3 storage.
 */
void CustomColosseum_SetBp(u16 amount);

/*
 * Returns the gimmick bitmask matched to a Factory Rental Team's rule tier
 * (All-Gimmicks for Unrestricted rentals, Tera-only for Standard and GS rentals).
 *
 * Params:
 *   rentalId - Rental index in [0, CUSTOM_COLOSSEUM_RENTAL_COUNT).
 * Returns:
 *   CUSTOM_COLOSSEUM_GIMMICKS_ALL or CUSTOM_COLOSSEUM_GIMMICKS_TERA_ONLY.
 */
u8 CustomColosseum_GetRentalEffectiveGimmickMask(u8 rentalId);

/*
 * Returns the default 25%-step Fiend's Cauldron intensity [0..14] for a cup
 * (unified to step 4 = 100% across all 9 facilities so players start at 1.00x
 * base reward and choose whether to lower or raise intensity).
 *
 * Params:
 *   colosseumId - Target Colosseum cup ID.
 * Returns:
 *   Default intensity step in [0..CUSTOM_COLOSSEUM_CAULDRON_MAX], or
 *   CUSTOM_COLOSSEUM_CAULDRON_NEUTRAL when colosseumId is out of range.
 */
u8 CustomColosseum_GetDefaultIntensityStep(enum CustomColosseumId colosseumId);

/*
 * Maps a (colosseumId, intensityStep) pair to its effective opponent rank tier
 * [0..14] (0=F .. 14=EX):
 *   - step 0 (0%)   -> always tier 0 (F, 0 reward breakthrough band)
 *   - step 4 (100%) -> cup's calibrated baseRankTier (Gate=E, Sunset=D, Factory=C,
 *                      Prism=B, Castle=B+..A-, Starview=A-..A+)
 *   - step 1..3     -> smooth proportional reduction below 100%
 *   - step 5..14    -> smooth escalation from baseRankTier up to 14 (EX at 350%)
 *
 * Params:
 *   colosseumId   - Target Colosseum cup ID.
 *   intensityStep - 25%-step intensity [0..14] (clamped on overflow).
 * Returns:
 *   Effective rank tier index in [0..CUSTOM_COLOSSEUM_CAULDRON_MAX].
 */
u8 CustomColosseum_GetCupIntensityRankTier(enum CustomColosseumId colosseumId, u8 intensityStep);

/*
 * Converts a 25%-step intensity index [0..14] into a display percentage
 * (0, 25, 50, ..., 350). Values above CUSTOM_COLOSSEUM_CAULDRON_MAX clamp.
 */
u16 CustomColosseum_GetIntensityPercent(u8 intensityStep);

/*
 * Computes the inclusive quarter-point species rank window [minQ..maxQ]
 * corresponding to a 25%-step intensity level [0..14] (1..40 scale).
 *
 * Params:
 *   intensityStep - Intensity step [0..14] (clamped on overflow).
 *   outMinQ       - Optional destination for lower quarter-point bound.
 *   outMaxQ       - Optional destination for upper quarter-point bound.
 */
void CustomColosseum_GetIntensityRankWindow(u8 intensityStep, u8 *outMinQ, u8 *outMaxQ);

/*
 * Returns a short static UTF-8 label describing the expected opponent rank
 * band for intensityStep (e.g. "F", "E-〜E+", "D-〜D+", "EX"), matching HD
 * Pokedex rank filter tiers.
 */
const char *CustomColosseum_GetIntensityRankRangeUtf8(u8 intensityStep);

/*
 * Queries whether the player has cleared at least one full 7-battle cup at any
 * intensity step for (colosseumId, format) in SaveBlock3.
 *
 * Params:
 *   colosseumId       - Target Colosseum cup ID.
 *   format            - Singles or Doubles.
 *   outMaxClearedStep - Optional output receiving the highest cleared step [0..14].
 * Returns:
 *   TRUE when at least one clear is recorded (outMaxClearedStep valid); FALSE otherwise.
 */
bool32 CustomColosseum_HasClearedIntensity(
    enum CustomColosseumId colosseumId,
    enum CustomColosseumFormat format,
    u8 *outMaxClearedStep);

/*
 * Computes the maximum selectable Fiend's Cauldron intensity step [0..14] for
 * (colosseumId, format). Starts at each cup's defaultIntensityStep (0%..default
 * selectable immediately), unlocks +1 step on each clear above default, and
 * opens all 15 steps (0%..350%) under SANDBOX_UNLOCK.
 */
u8 CustomColosseum_GetMaxUnlockedIntensityStep(
    enum CustomColosseumId colosseumId,
    enum CustomColosseumFormat format);

/*
 * Reports whether intensityStep is currently unlocked for (colosseumId, format).
 */
bool32 CustomColosseum_IsIntensityStepUnlocked(
    enum CustomColosseumId colosseumId,
    enum CustomColosseumFormat format,
    u8 intensityStep);

/*
 * Computes the post-defeat spilled intensity step (2 steps / -50% down,
 * clamped at 0 = 0%) used when prompting a retry after a loss or forfeit.
 */
u8 CustomColosseum_ComputeSpilledIntensityStep(u8 attemptedStep);

/*
 * Selects a deterministic, role-appropriate unused fallback held item when
 * strict NPC Item Clause encounters a duplicate item and no alternate set
 * for the same species is conflict-free.
 *
 * Params:
 *   spec          - Member spec whose heldItem collided (must be non-NULL).
 *   usedItems     - Non-empty items already committed to earlier slots.
 *   usedCount     - Valid entry count in usedItems [0..PARTY_SIZE].
 *   futureMembers - Optional full party array checked from slotIdx+1..PARTY_SIZE-1
 *                   to avoid colliding with upcoming slots (may be NULL).
 *   slotIdx       - Current slot index within futureMembers [0..PARTY_SIZE-1].
 * Returns:
 *   First unused role-compatible held item, or ITEM_NONE if spec is NULL or
 *   every candidate is already taken. Never returns ITEM_ASSAULT_VEST when
 *   spec->moves contains any status move.
 */
enum Item CustomColosseum_PickRoleAwareFallbackItem(
    const struct CustomColosseumMonSpec *spec,
    const enum Item *usedItems,
    u8 usedCount,
    const struct CustomColosseumMonSpec *futureMembers,
    u32 slotIdx);

#endif // GUARD_CUSTOM_COLOSSEUM_H

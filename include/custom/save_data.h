#ifndef GUARD_CUSTOM_SAVE_DATA_H
#define GUARD_CUSTOM_SAVE_DATA_H

#include "gba/types.h"

/*
 * Persistent custom save container embedded at the tail of struct SaveBlock3.
 *
 * Layout and migration contract:
 * - magic ("PTC1") and version sit at offsets 0x00 and 0x04 so future builds
 *   can validate and migrate older saves without shifting upstream blocks.
 * - SaveBlock3 is persisted in 116-byte chunks across sectors 0..13, which
 *   HandleWriteSector zero-fills and excludes from sector data checksums.
 *   Appending new fields at the tail of struct CustomSaveData and incrementing
 *   CUSTOM_SAVE_VERSION preserves prior saves cleanly instead of requiring a
 *   large speculative reserved array in EWRAM.
 * - v3 expanded ownedItemFlags to 112 B (896 bits, 1:1 by enum Item).
 * - v4 appends struct CustomBattleTeamRegistry (148 B: 6 teams x 6 slots with
 *   boxId, boxPosition, and per-team heldItemOverride). CustomSaveData grows
 *   from 136 B to 284 B and SaveBlock3 from 140 B to 288 B (sectors 0..2).
 * - v5 appends struct CustomColosseumSaveData (116 B: BP, lifetime stats,
 *   unlock bitmask, last UI selection, and 8 per-colosseum 12-byte records).
 *   CustomSaveData grows from 284 B to 400 B and SaveBlock3 from 288 B to 404 B
 *   (sectors 0..3).
 * - v6 appends struct CustomQuestSaveData (128 B: 128-quest completion/claim
 *   bitsets, 32-bit quest unlock/mono-type/challenge bitmasks, 16 cumulative
 *   battle/training counters, quest reward totals, and UI preferences).
 *   CustomSaveData grows from 400 B to 528 B and SaveBlock3 from 404 B to 532 B
 *   (sectors 0..4), leaving 48 B free inside SAVE_LINK's 5-sector budget (580 B).
 * - v7 appends struct CustomPassiveUnlockSaveData (772 B: 1,025 National Dex
 *   species x 6-bit passive unlock EXP [0..63], padded to 4-byte alignment).
 *   CustomSaveData grows from 528 B to 1,300 B and SaveBlock3 from 532 B to
 *   1,304 B (sectors 0..11), leaving 320 B free in total SaveBlock3 capacity
 *   (1,624 B). Fields past 580 B persist on SAVE_NORMAL (not partial SAVE_LINK).
 * - v8 appends colosseumExtraCups[4] (48 B: 4 additional 12-byte Colosseum cup
 *   record slots for cups[8..11], starting with Prism Colosseum at slot 8) at
 *   the tail of struct CustomSaveData without shifting v1..v7 offsets.
 *   CustomSaveData grows from 1,300 B to 1,348 B and SaveBlock3 from 1,304 B
 *   to 1,352 B (sectors 0..11), leaving 272 B free in total SaveBlock3 capacity.
 * - v9 appends colosseumModeMeta (4 B: lastSheetMode, lastMatchFormat,
 *   lastRecordCombo) and colosseumModeCups[12] (192 B: 12 x 16-byte per-cup
 *   records tracking all 9 sheetMode x matchFormat clear ranks plus Open Sheet
 *   clears, streaks, max intensity, and BO3 series wins) without shifting
 *   v1..v8 offsets. CustomSaveData grows from 1,348 B to 1,544 B and
 *   SaveBlock3 from 1,352 B to 1,548 B (sectors 0..13), leaving 76 B free.
 * - Because v3+ uses direct enum Item bit indexing, any future upstream upgrade
 *   that renumbers enum Item must bump CUSTOM_SAVE_VERSION and remap bits inside
 *   CustomSave_OnLoad().
 */
#define CUSTOM_SAVE_MAGIC               0x31435450u /* "PTC1" in little-endian */
#define CUSTOM_SAVE_VERSION             9u

#define CUSTOM_SAVE_FLAG_BYTES          16u
#define CUSTOM_SAVE_FLAG_COUNT          (CUSTOM_SAVE_FLAG_BYTES * 8u)

#define CUSTOM_SAVE_OWNED_ITEM_V2_BYTES 64u
#define CUSTOM_SAVE_OWNED_ITEM_BYTES    112u
#define CUSTOM_SAVE_OWNED_ITEM_COUNT    (CUSTOM_SAVE_OWNED_ITEM_BYTES * 8u)

/* Reserved bit indices inside customFlags[]. */
#define CUSTOM_SAVE_FLAG_OWNED_ITEMS_MODE        0u
#define CUSTOM_SAVE_FLAG_TRAINER_AFTERCARE_OFF   1u
#define CUSTOM_SAVE_FLAG_BATTLE_TEAM_PREVIEW_OFF 2u
/* Bits 8..10 (byte 1): State-editor & Champions stat rules (0 = default ON, 1 = OFF/unlocked). */
#define CUSTOM_SAVE_FLAG_VANILLA_EV_MODE         8u
#define CUSTOM_SAVE_FLAG_IV_UNLOCKED             9u
#define CUSTOM_SAVE_FLAG_LEVEL_UNLOCKED          10u
/* Bit 11 (byte 1): Colosseum sandbox all-unlock mode (0 = default OFF progression, 1 = ON all unlocked). */
#define CUSTOM_SAVE_FLAG_COLOSSEUM_SANDBOX_UNLOCK 11u
/* Bit 12 (byte 1): In-battle Bag slot toggle (0 = default OFF Battle Mode, 1 = ON Normal Mode). */
#define CUSTOM_SAVE_FLAG_BATTLE_BAG_ENABLED       12u
/* Bits 13..14 (byte 1): 2-bit Surrender trigger mode (00=DIALOG default, 01=HOLD, 10=HOLD+DIALOG). */
#define CUSTOM_SAVE_FLAG_SURRENDER_MODE_LO        13u
#define CUSTOM_SAVE_FLAG_SURRENDER_MODE_HI        14u
/* Bit 15 (byte 1): Default-OFF affection battle assist toggle (0 = default OFF, 1 = ON). */
#define CUSTOM_SAVE_FLAG_AFFECTION_ASSIST_ON      15u
/* Bits 16..19 (byte 2): Per-category economy free-mode flags (0 = default PAID, 1 = FREE). */
#define CUSTOM_SAVE_FLAG_SCOUT_FREE               16u
#define CUSTOM_SAVE_FLAG_MOVE_EDIT_FREE           17u
#define CUSTOM_SAVE_FLAG_STATE_EDIT_FREE          18u
#define CUSTOM_SAVE_FLAG_ITEM_PACK_FREE           19u
/* Bit 20 (byte 2): 1 when save resumes directly into CB2_PoketopiaHome on Poketopia mGBA. */
#define CUSTOM_SAVE_FLAG_POKETOPIA_HOME_ACTIVE    20u
/* Bit 21 (byte 2): 1 once Opening Exhibition battle has been completed or skipped. */
#define CUSTOM_SAVE_FLAG_ONBOARDING_DONE          21u
/* Bit 22 (byte 2): 1 when all 10 Home Hub items are unlocked immediately (veteran toggle). */
#define CUSTOM_SAVE_FLAG_HOME_ALL_UNLOCKED        22u
/* Bit 23 (byte 2): Default-OFF Singles post-KO switch prompt assist (0 = SET default, 1 = SHIFT assist). */
#define CUSTOM_SAVE_FLAG_SHIFT_ASSIST_ON          23u
/* Byte 3 (bits 24..31): Runtime balance/bonus/passive (0=OFF, 1=ON) and Champions Mode (bit 31: 0=ON, 1=OFF). */
#define CUSTOM_SAVE_FLAG_BALANCE_STATS_TYPES_ON   24u /* Species base stats & types overrides */
#define CUSTOM_SAVE_FLAG_BALANCE_ABILITIES_ON     25u /* Normal/hidden ability slot overrides */
#define CUSTOM_SAVE_FLAG_BALANCE_ITEMS_ON         26u /* Held item effect/param overrides */
#define CUSTOM_SAVE_FLAG_BALANCE_MOVES_ON         27u /* Move power/acc/PP/type/priority overrides */
#define CUSTOM_SAVE_FLAG_BONUS_MOVES_ON           28u /* 4 per-species bonus egg moves unlock */
#define CUSTOM_SAVE_FLAG_PASSIVE_ABILITY_ON       29u /* 2nd species passive ability (0=OFF default, 1=ON) */
#define CUSTOM_SAVE_FLAG_PARTY_GUIDE_SEEN         30u /* 1 once Colosseum Party Guide FAQ intro has been acknowledged */
#define CUSTOM_SAVE_FLAG_CHAMPIONS_MODE_OFF       31u /* 0 = Champions Mode ON (default), 1 = OFF (vanilla GEN_9 moves/PP) */
/* Byte 4 (bits 32..39): Passive unlock boost, battle timer, and future custom toggles. */
#define CUSTOM_SAVE_FLAG_PASSIVE_ALL_UNLOCKED     32u /* 0 = per-species EXP unlock (default), 1 = all species passives unlocked */
#define CUSTOM_SAVE_FLAG_BATTLE_TIMER_OFF         33u /* 0 = Battle Timer ON (60s/turn & 15m total, default), 1 = OFF */
#define CUSTOM_SAVE_FLAG_AUTOSAVE_OFF             34u /* 0 = Auto-Save ON (default), 1 = OFF (manual save confirm before Colosseum) */
#define CUSTOM_SAVE_FLAG_PREVIEW_TIMER_OFF        35u /* 0 = Team Preview Timer ON (120s, default), 1 = OFF */
#define CUSTOM_SAVE_FLAG_PREVIEW_TIMER_NO_PAUSE   36u /* 0 = Team Preview Timer Pause Allowed (screen hidden, default), 1 = Disallowed */
#define CUSTOM_SAVE_FLAG_BATTLE_TIMER_TOD_ON      37u /* 0 = 15m expiry Draw/Rematch (default), 1 = TOD judgment */
#define CUSTOM_SAVE_FLAG_SCOUT_INCLUDE_PRE_EVO    38u /* 0 = final-stage + allowlisted pre-evos only (default), 1 = include all pre-evos */

#define CUSTOM_BATTLE_TEAM_COUNT          6u
#define CUSTOM_BATTLE_TEAM_MEMBER_COUNT   6u
#define CUSTOM_BATTLE_TEAM_SLOT_NONE      0xFFu

#define CUSTOM_COLOSSEUM_BASE_SAVE_SLOTS  8u
#define CUSTOM_COLOSSEUM_EXTRA_SAVE_SLOTS 4u
#define CUSTOM_COLOSSEUM_SAVE_SLOTS       (CUSTOM_COLOSSEUM_BASE_SAVE_SLOTS + CUSTOM_COLOSSEUM_EXTRA_SAVE_SLOTS)
#define CUSTOM_COLOSSEUM_MAX_BP           9999u
#define CUSTOM_COLOSSEUM_CUP_FLAG_SINGLES_LAST_LOST (1u << 0)
#define CUSTOM_COLOSSEUM_CUP_FLAG_DOUBLES_LAST_LOST (1u << 1)
#define CUSTOM_COLOSSEUM_MODE_SHEET_COUNT  3u /* 0=Open, 1=Closed, 2=Hybrid */
#define CUSTOM_COLOSSEUM_MODE_MATCH_COUNT  3u /* 0=BO1, 1=Leader-BO3, 2=Full-BO3 */
#define CUSTOM_COLOSSEUM_MODE_COMBO_COUNT  (CUSTOM_COLOSSEUM_MODE_SHEET_COUNT * CUSTOM_COLOSSEUM_MODE_MATCH_COUNT)
#define CUSTOM_COLOSSEUM_RECORD_COMBO_ALL  0xFFu

#define CUSTOM_QUEST_MAX_COUNT            128u
#define CUSTOM_QUEST_BIT_BYTES            (CUSTOM_QUEST_MAX_COUNT / 8u)
#define CUSTOM_QUEST_COUNTER_COUNT        16u
#define CUSTOM_QUEST_ID_NONE              0xFFu

#define CUSTOM_PASSIVE_DEX_COUNT          1025u /* NATIONAL_DEX_BULBASAUR..NATIONAL_DEX_PECHARUNT */
#define CUSTOM_PASSIVE_EXP_BITS           6u
#define CUSTOM_PASSIVE_EXP_MAX            63u
#define CUSTOM_PASSIVE_EXP_PACKED_BYTES   772u /* ceil(1025 * 6 / 8) = 769, padded to 4-byte align */

/*
 * Runtime toggle controlling whether infinite owned-item behavior is active.
 * Kept as a runtime enum (backed by customFlags bit 0) while ownedItemFlags[]
 * always stays in struct CustomSaveData so toggling OFF <-> ON never changes
 * SaveBlock3 layout or breaks .sav compatibility.
 * New Game and v1 migrations default to CUSTOM_OWNED_ITEMS_MODE_ON; v2+
 * migrations preserve the previously saved mode bit.
 */
enum CustomOwnedItemsMode
{
    CUSTOM_OWNED_ITEMS_MODE_OFF = 0, /* Vanilla item behavior */
    CUSTOM_OWNED_ITEMS_MODE_ON = 1,  /* Infinite 1-bit ownership mode (default) */
};

/*
 * Single member reference inside a persistent Battle Team preset.
 * Empty slots use boxId == CUSTOM_BATTLE_TEAM_SLOT_NONE and
 * boxPosition == CUSTOM_BATTLE_TEAM_SLOT_NONE because (0, 0) is a valid Box 1 slot.
 */
struct CustomBattleTeamSlot
{
    /*0x00*/ u8 boxId;
    /*0x01*/ u8 boxPosition;
    /*0x02*/ u16 heldItemOverride; /* ITEM_NONE (0) uses box mon's item; else override enum Item */
};

/*
 * Persistent 6-team battle preset registry embedded in CustomSaveData (v4+).
 */
struct CustomBattleTeamRegistry
{
    /*0x00*/ u8 lastViewedTeam;
    /*0x01*/ u8 reserved[3];
    /*0x04*/ struct CustomBattleTeamSlot teams[CUSTOM_BATTLE_TEAM_COUNT][CUSTOM_BATTLE_TEAM_MEMBER_COUNT];
};

/*
 * Persistent per-colosseum progression & record slot embedded in CustomSaveData (v5+).
 * Keeps Singles (6->3) and Doubles (6->4) clear ranks, best win streaks, and clear counts
 * independent while staying naturally aligned at 12 bytes per slot.
 */
struct CustomColosseumCupRecord
{
    /*0x00*/ u8 singlesClearRank;   /* 0=none, 1=Standard cleared, 2=Master cleared */
    /*0x01*/ u8 doublesClearRank;   /* 0=none, 1=Standard cleared, 2=Master cleared */
    /*0x02*/ u8 singlesBestWins;    /* Highest consecutive wins in Singles [0..255] */
    /*0x03*/ u8 doublesBestWins;    /* Highest consecutive wins in Doubles [0..255] */
    /*0x04*/ u16 singlesClears;     /* Total full 7-battle Singles cup clears */
    /*0x06*/ u16 doublesClears;     /* Total full 7-battle Doubles cup clears */
    /*0x08*/ u8 flags;              /* CUSTOM_COLOSSEUM_CUP_FLAG_* (0 in prior saves) */
    /*0x09*/ u8 singlesAttempts;    /* Saturating Singles battle/retry count [0..255] */
    /*0x0A*/ u8 doublesAttempts;    /* Saturating Doubles battle/retry count [0..255] */
    /*0x0B*/ u8 maxClearedIntensityPacked; /* Low 4b: Singles (0=none, 1..15=step 0..14), High 4b: Doubles */
};

/*
 * Persistent Poketopia Colosseum BP, progression, unlocks, and cup records (v5+).
 * Allocated with 8 cup slots so adding future colosseums requires no SaveBlock migration.
 */
struct CustomColosseumSaveData
{
    /*0x00*/ u16 battlePoints;       /* Current spendable BP [0..CUSTOM_COLOSSEUM_MAX_BP] */
    /*0x02*/ u16 totalWins;          /* Lifetime colosseum battle victories (capped 65535) */
    /*0x04*/ u16 totalLosses;        /* Lifetime colosseum battle defeats/forfeits (capped 65535) */
    /*0x06*/ u16 currentStreak;      /* Active win streak across colosseum battles (capped 65535) */
    /*0x08*/ u32 lifetimeBp;         /* Cumulative BP earned across save lifetime */
    /*0x0C*/ u32 unlockFlags;        /* Bitmask for BP-purchased rentals, item packs, and cups */
    /*0x10*/ u8 lastColosseumId;     /* Last selected colosseum index [0..CUSTOM_COLOSSEUM_SAVE_SLOTS-1] */
    /*0x11*/ u8 lastFormat;          /* 0=Singles 6->3, 1=Doubles 6->4 */
    /*0x12*/ u8 lastRank;            /* 0=Standard, 1=Master */
    /*0x13*/ u8 lastEntrySource;     /* 0=Party, 1=BattleTeam, 2=Rental */
    /*0x14*/ struct CustomColosseumCupRecord cups[CUSTOM_COLOSSEUM_BASE_SAVE_SLOTS];
};

/*
 * Persistent Poketopia Quest progression, reward claims, and battle/training
 * challenge counters appended at the tail of struct CustomSaveData (v6+).
 * Every multi-byte member is naturally aligned (zero implicit padding).
 */
struct CustomQuestSaveData
{
    /*0x00*/ u8 completedBits[CUSTOM_QUEST_BIT_BYTES];   /* bit q == 1: quest q completed */
    /*0x10*/ u8 claimedBits[CUSTOM_QUEST_BIT_BYTES];     /* bit q == 1: quest q reward claimed */
    /*0x20*/ u32 questUnlockFlags;                       /* Quest-granted unlock/title bitmask */
    /*0x24*/ u32 monoTypeClearMask;                      /* bit (enum Type) == 1: mono-type 7-win clear */
    /*0x28*/ u32 challengeFlags;                         /* One-shot challenge completion bitmask */
    /*0x2C*/ u16 counters[CUSTOM_QUEST_COUNTER_COUNT];   /* Saturating u16 cumulative counters */
    /*0x4C*/ u32 lifetimeQuestBp;                        /* Cumulative BP claimed from quests */
    /*0x50*/ u32 lifetimeQuestMoney;                     /* Cumulative yen claimed from quests */
    /*0x54*/ u16 totalCompleted;                         /* Cached count of completed quests */
    /*0x56*/ u8 lastCategory;                            /* Last viewed quest category tab [0..4] */
    /*0x57*/ u8 lastFilter;                              /* 0=All, 1=Claimable, 2=Active, 3=Done */
    /*0x58*/ u8 pinnedQuestId;                           /* Pinned quest ID for Home strip (0xFF=auto) */
    /*0x59*/ u8 reserved[39];                            /* Zero-filled space for future quest stats */
};

/*
 * Persistent per-National-Dex passive unlock EXP table appended at the tail of
 * struct CustomSaveData (v7+). Each entry holds a 6-bit saturating EXP value
 * [0..63] indexed by (natDexNum - 1) across 1..CUSTOM_PASSIVE_DEX_COUNT.
 * Trailing 3 bytes [769..771] stay zero-filled for 4-byte alignment and safe
 * 16-bit unaligned-byte-pair access on the final species.
 */
struct CustomPassiveUnlockSaveData
{
    /*0x000*/ u8 packedExp[CUSTOM_PASSIVE_EXP_PACKED_BYTES];
};

/*
 * Persistent Colosseum rule preferences appended at v9 (4 B, 4-byte aligned).
 * Defaults: lastSheetMode = 0 (Open Sheet), lastMatchFormat = 1 (Leader BO3),
 * lastRecordCombo = CUSTOM_COLOSSEUM_RECORD_COMBO_ALL (0xFF).
 */
struct CustomColosseumModeMeta
{
    /*0x00*/ u8 lastSheetMode;   /* 0=Open, 1=Closed, 2=Hybrid */
    /*0x01*/ u8 lastMatchFormat; /* 0=All-BO1 (7), 1=Leader-BO3 (7), 2=All-BO3 (4) */
    /*0x02*/ u8 lastRecordCombo; /* 0..8 = specific (sheet*3+match), 0xFF = All */
    /*0x03*/ u8 reserved;
};

/*
 * Persistent per-cup multi-mode record block appended at v9 (16 B x 12 = 192 B).
 * Encodes all 9 (sheetMode x matchFormat) clear ranks (2 bits each: 0=none,
 * 1=Standard, 2=Master) independently for Singles and Doubles, alongside
 * Open Sheet clear counts, best win streaks, max cleared intensity, and BO3
 * series victories.
 */
struct CustomColosseumModeCupRecord
{
    /*0x00*/ u32 singlesModeClearBits; /* 9 x 2-bit clear ranks at (comboIdx * 2) */
    /*0x04*/ u32 doublesModeClearBits; /* 9 x 2-bit clear ranks at (comboIdx * 2) */
    /*0x08*/ u16 otsSinglesClears;     /* Total Open Sheet Singles cup clears */
    /*0x0A*/ u16 otsDoublesClears;     /* Total Open Sheet Doubles cup clears */
    /*0x0C*/ u8 otsSinglesBestWins;    /* Highest consecutive wins in Open Sheet Singles */
    /*0x0D*/ u8 otsDoublesBestWins;    /* Highest consecutive wins in Open Sheet Doubles */
    /*0x0E*/ u8 bo3SeriesWon;          /* Saturating count of BO3 series wins [0..255] */
    /*0x0F*/ u8 otsMaxIntensityPacked; /* Low 4b: OTS Singles max step+1, High 4b: OTS Doubles */
};

struct CustomSaveData
{
    /*0x000*/ u32 magic;                                         /* CUSTOM_SAVE_MAGIC ("PTC1") */
    /*0x004*/ u16 version;                                       /* CUSTOM_SAVE_VERSION */
    /*0x006*/ u16 reserved;                                      /* Explicit header padding (0 in v1..v9) */
    /*0x008*/ u8 customFlags[CUSTOM_SAVE_FLAG_BYTES];            /* 128 persistent C-owned custom bit flags */
    /*0x018*/ u8 ownedItemFlags[CUSTOM_SAVE_OWNED_ITEM_BYTES];   /* 896 persistent 1-bit infinite-item ownership flags (v2: 512, v3+: 896) */
    /*0x088*/ struct CustomBattleTeamRegistry battleTeams;       /* 6x6 persistent battle team presets with held-item overrides (v4+) */
    /*0x11C*/ struct CustomColosseumSaveData colosseum;          /* Poketopia Colosseum BP, unlocks, and 8-slot cup records (v5+) */
    /*0x190*/ struct CustomQuestSaveData quest;                  /* Poketopia Quest completion, claims, and challenge counters (v6+) */
    /*0x210*/ struct CustomPassiveUnlockSaveData passiveUnlock;  /* 1,025-species 6-bit passive unlock EXP table (v7+) */
    /*0x514*/ struct CustomColosseumCupRecord colosseumExtraCups[CUSTOM_COLOSSEUM_EXTRA_SAVE_SLOTS]; /* cups[8..11] (v8+) */
    /*0x544*/ struct CustomColosseumModeMeta colosseumModeMeta;  /* Last sheet/match mode & record filter (v9+) */
    /*0x548*/ struct CustomColosseumModeCupRecord colosseumModeCups[CUSTOM_COLOSSEUM_SAVE_SLOTS]; /* 12 x 16 B per-mode cup records (v9+) */
};

#ifdef STATIC_ASSERT
STATIC_ASSERT(sizeof(struct CustomBattleTeamSlot) == 4, CustomBattleTeamSlotAbiSize);
STATIC_ASSERT(sizeof(struct CustomBattleTeamRegistry) == 148, CustomBattleTeamRegistryAbiSize);
STATIC_ASSERT(sizeof(struct CustomColosseumCupRecord) == 12, CustomColosseumCupRecordAbiSize);
STATIC_ASSERT(sizeof(struct CustomColosseumSaveData) == 116, CustomColosseumSaveDataAbiSize);
STATIC_ASSERT(sizeof(struct CustomQuestSaveData) == 128, CustomQuestSaveDataAbiSize);
STATIC_ASSERT(sizeof(struct CustomPassiveUnlockSaveData) == 772, CustomPassiveUnlockSaveDataAbiSize);
STATIC_ASSERT(sizeof(struct CustomColosseumModeMeta) == 4, CustomColosseumModeMetaAbiSize);
STATIC_ASSERT(sizeof(struct CustomColosseumModeCupRecord) == 16, CustomColosseumModeCupRecordAbiSize);
STATIC_ASSERT(sizeof(struct CustomSaveData) == 1544, CustomSaveDataAbiSize);
STATIC_ASSERT((sizeof(struct CustomSaveData) % 4) == 0, CustomSaveDataAlign4);
#endif

/*
 * Returns a mutable pointer to persistent v9 per-mode cup record for cupId,
 * or NULL when data is NULL or cupId is out of range.
 */
static inline struct CustomColosseumModeCupRecord *CustomSave_GetColosseumModeCupRecordMut(
    struct CustomSaveData *data,
    u32 cupId)
{
    if (data == NULL || cupId >= CUSTOM_COLOSSEUM_SAVE_SLOTS)
        return NULL;
    return &data->colosseumModeCups[cupId];
}

/*
 * Returns a read-only pointer to persistent v9 per-mode cup record for cupId,
 * or NULL when data is NULL or cupId is out of range.
 */
static inline const struct CustomColosseumModeCupRecord *CustomSave_GetColosseumModeCupRecordConst(
    const struct CustomSaveData *data,
    u32 cupId)
{
    if (data == NULL || cupId >= CUSTOM_COLOSSEUM_SAVE_SLOTS)
        return NULL;
    return &data->colosseumModeCups[cupId];
}

/*
 * Reads the 2-bit clear rank (0=none, 1=Standard, 2=Master) for one
 * (sheetMode, matchFormat) combination from a v9 per-mode cup record.
 */
static inline u8 CustomSave_GetColosseumModeClearRank(
    const struct CustomColosseumModeCupRecord *rec,
    bool32 isDoubles,
    u8 sheetMode,
    u8 matchFormat)
{
    u32 comboIdx;
    u32 bits;

    if (rec == NULL
     || sheetMode >= CUSTOM_COLOSSEUM_MODE_SHEET_COUNT
     || matchFormat >= CUSTOM_COLOSSEUM_MODE_MATCH_COUNT)
        return 0u;

    comboIdx = (u32)sheetMode * CUSTOM_COLOSSEUM_MODE_MATCH_COUNT + (u32)matchFormat;
    bits = isDoubles ? rec->doublesModeClearBits : rec->singlesModeClearBits;
    return (u8)((bits >> (comboIdx * 2u)) & 0x03u);
}

/*
 * Promotes the 2-bit clear rank (never downgrading) for one
 * (sheetMode, matchFormat) combination inside a v9 per-mode cup record.
 */
static inline void CustomSave_PromoteColosseumModeClearRank(
    struct CustomColosseumModeCupRecord *rec,
    bool32 isDoubles,
    u8 sheetMode,
    u8 matchFormat,
    u8 rankValue)
{
    u32 comboIdx;
    u32 shift;
    u32 *bits;
    u8 prev;

    if (rec == NULL
     || sheetMode >= CUSTOM_COLOSSEUM_MODE_SHEET_COUNT
     || matchFormat >= CUSTOM_COLOSSEUM_MODE_MATCH_COUNT)
        return;

    if (rankValue > 2u)
        rankValue = 2u;
    comboIdx = (u32)sheetMode * CUSTOM_COLOSSEUM_MODE_MATCH_COUNT + (u32)matchFormat;
    shift = comboIdx * 2u;
    bits = isDoubles ? &rec->doublesModeClearBits : &rec->singlesModeClearBits;
    prev = (u8)(((*bits) >> shift) & 0x03u);
    if (rankValue > prev)
        *bits = ((*bits) & ~(0x03u << shift)) | ((u32)rankValue << shift);
}

/*
 * Returns a mutable pointer to persistent cup record slot cupId in [0, CUSTOM_COLOSSEUM_SAVE_SLOTS),
 * bridging base cups[0..7] and v8 tail colosseumExtraCups[0..3], or NULL if out of range.
 */
static inline struct CustomColosseumCupRecord *CustomSave_GetColosseumCupRecordMut(
    struct CustomSaveData *data,
    u32 cupId)
{
    if (data == NULL)
        return NULL;
    if (cupId < CUSTOM_COLOSSEUM_BASE_SAVE_SLOTS)
        return &data->colosseum.cups[cupId];
    if (cupId < CUSTOM_COLOSSEUM_SAVE_SLOTS)
        return &data->colosseumExtraCups[cupId - CUSTOM_COLOSSEUM_BASE_SAVE_SLOTS];
    return NULL;
}

/*
 * Returns a read-only pointer to persistent cup record slot cupId in [0, CUSTOM_COLOSSEUM_SAVE_SLOTS),
 * bridging base cups[0..7] and v8 tail colosseumExtraCups[0..3], or NULL if out of range.
 */
static inline const struct CustomColosseumCupRecord *CustomSave_GetColosseumCupRecordConst(
    const struct CustomSaveData *data,
    u32 cupId)
{
    if (data == NULL)
        return NULL;
    if (cupId < CUSTOM_COLOSSEUM_BASE_SAVE_SLOTS)
        return &data->colosseum.cups[cupId];
    if (cupId < CUSTOM_COLOSSEUM_SAVE_SLOTS)
        return &data->colosseumExtraCups[cupId - CUSTOM_COLOSSEUM_BASE_SAVE_SLOTS];
    return NULL;
}

/*
 * Resets gSaveBlock3Ptr->custom to clean defaults for CUSTOM_SAVE_VERSION.
 *
 * Preconditions:
 *   gSaveBlock3Ptr points to valid SaveBlock3 storage (initialized in EWRAM/IWRAM).
 * Postconditions:
 *   magic == CUSTOM_SAVE_MAGIC, version == CUSTOM_SAVE_VERSION,
 *   CustomSave_GetOwnedItemsMode() == CUSTOM_OWNED_ITEMS_MODE_ON,
 *   ownedItemFlags[] zeroed, and all battleTeams slots initialized to empty (0xFF).
 */
void CustomSave_InitDefaults(void);

/*
 * Validates and migrates gSaveBlock3Ptr->custom immediately after loading a save slot.
 *
 * Behavior:
 *   - Keeps loaded fields intact when magic == CUSTOM_SAVE_MAGIC and
 *     version == CUSTOM_SAVE_VERSION (clamping out-of-range cached UI selectors
 *     and BP safely).
 *   - Migrates v1..v6 -> v7 in place:
 *     v6 -> v7 preserves customFlags, ownedItemFlags, battleTeams, colosseum,
 *     and quest while zero-initializing the appended passiveUnlock EXP table.
 *   - Resets to clean defaults via CustomSave_InitDefaults() when magic does not
 *     match, when version == 0, or when version exceeds CUSTOM_SAVE_VERSION.
 * Preconditions:
 *   SaveBlock3 bytes from a valid save slot have been copied into gSaveblock3.
 * Postconditions:
 *   CustomSave_IsValid() is TRUE.
 */
void CustomSave_OnLoad(void);

bool32 CustomSave_IsValid(void);
bool32 CustomSave_GetFlag(u16 flagId);
void CustomSave_SetFlag(u16 flagId);
void CustomSave_ClearFlag(u16 flagId);
bool32 CustomSave_HasOwnedItem(u16 ownedItemId);
void CustomSave_GrantOwnedItem(u16 ownedItemId);
void CustomSave_RevokeOwnedItem(u16 ownedItemId);
void CustomSave_ClearAllOwnedItems(void);
u16 CustomSave_CountOwnedItems(void);
enum CustomOwnedItemsMode CustomSave_GetOwnedItemsMode(void);
void CustomSave_SetOwnedItemsMode(enum CustomOwnedItemsMode mode);

/*
 * Reports whether Poketopia automatic report saving is enabled.
 *
 * Preconditions:
 *   SaveBlock3 is mapped.
 * Returns:
 *   TRUE when Auto-Save is active (default ON for uninitialized saves or when
 *   CUSTOM_SAVE_FLAG_AUTOSAVE_OFF bit 34 is clear); FALSE when bit 34 is set.
 */
bool32 CustomSave_IsAutosaveEnabled(void);

/*
 * Enables or disables Poketopia automatic report saving.
 *
 * Params:
 *   enabled - TRUE clears CUSTOM_SAVE_FLAG_AUTOSAVE_OFF (default ON);
 *             FALSE sets bit 34 so Colosseum entry asks before saving.
 * Postconditions:
 *   Initializes CustomSaveData defaults first if SaveBlock3 custom header is
 *   not yet valid, then updates bit 34 without altering SaveBlock3 layout.
 */
void CustomSave_SetAutosaveEnabled(bool32 enabled);

/*
 * Marks in-memory EWRAM save state as having committed edits (Training commits,
 * held-item swaps, Scout claims, BP purchases, Box/Team/Option edits) awaiting
 * the next batched Auto-Save boundary (e.g. returning to Home Hub or finishing
 * a multi-member Training batch).
 *
 * Postconditions:
 *   CustomSave_IsAutosaveDirty() becomes TRUE whenever Auto-Save is enabled.
 */
void CustomSave_MarkAutosaveDirty(void);

/*
 * Reports whether batched Auto-Save has unsaved committed changes AND Auto-Save
 * is currently enabled.
 *
 * Returns:
 *   TRUE when both the EWRAM dirty flag is set and CustomSave_IsAutosaveEnabled()
 *   is TRUE; FALSE otherwise.
 */
bool32 CustomSave_IsAutosaveDirty(void);

/*
 * Clears the in-memory batched Auto-Save dirty flag after a Flash write succeeds
 * or when resetting save/test state.
 */
void CustomSave_ClearAutosaveDirty(void);

#endif // GUARD_CUSTOM_SAVE_DATA_H

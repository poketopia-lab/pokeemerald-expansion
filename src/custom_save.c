#include "global.h"

/*
 * Volatile EWRAM dirty flag tracking committed edits (Training, Scout, BP Shop,
 * Box/Team, Options) awaiting the next batched Auto-Save boundary so multi-mon
 * editing flushes Flash once after finishing rather than after every single edit.
 */
static EWRAM_DATA bool8 sAutosaveDirty = FALSE;

static bool32 GetBit(const u8 *bitset, u16 bitCount, u16 index)
{
    // Guard out-of-range indices so callers never read past the bitset buffer.
    if (index >= bitCount)
        return FALSE;

    // Return TRUE iff the bit for index is set.
    return (bitset[index >> 3] & (u8)(1u << (index & 7u))) != 0;
}

static void SetBit(u8 *bitset, u16 bitCount, u16 index)
{
    // Guard out-of-range indices so callers never write past the bitset buffer.
    if (index >= bitCount)
        return;

    // Set the target bit inside the caller-supplied bitset.
    bitset[index >> 3] |= (u8)(1u << (index & 7u));
}

static void ClearBit(u8 *bitset, u16 bitCount, u16 index)
{
    // Guard out-of-range indices so callers never write past the bitset buffer.
    if (index >= bitCount)
        return;

    // Clear the target bit inside the caller-supplied bitset.
    bitset[index >> 3] &= (u8)(~(1u << (index & 7u)));
}

static void ResetBattleTeamsPayload(struct CustomBattleTeamRegistry *registry)
{
    u32 teamId;
    u32 pos;

    // Zero header/reserved bytes first, then stamp 0xFF empty markers because (0, 0) is valid Box 1 slot 1.
    memset(registry, 0, sizeof(*registry));
    for (teamId = 0; teamId < CUSTOM_BATTLE_TEAM_COUNT; teamId++)
    {
        for (pos = 0; pos < CUSTOM_BATTLE_TEAM_MEMBER_COUNT; pos++)
        {
            registry->teams[teamId][pos].boxId = CUSTOM_BATTLE_TEAM_SLOT_NONE;
            registry->teams[teamId][pos].boxPosition = CUSTOM_BATTLE_TEAM_SLOT_NONE;
            registry->teams[teamId][pos].heldItemOverride = 0;
        }
    }
}

static void ResetColosseumPayload(struct CustomColosseumSaveData *colosseum)
{
    // Zero BP, cumulative stats, unlock flags, last selectors, and all 8 cup record slots.
    memset(colosseum, 0, sizeof(*colosseum));
}

static void ResetQuestPayload(struct CustomQuestSaveData *quest)
{
    // Zero all completion/claim bits and counters, then mark no pinned quest (0xFF).
    memset(quest, 0, sizeof(*quest));
    quest->pinnedQuestId = CUSTOM_QUEST_ID_NONE;
}

static void ResetPassiveUnlockPayload(struct CustomPassiveUnlockSaveData *passiveUnlock)
{
    // Zero all 1,025 packed 6-bit species passive unlock EXP slots and trailing pad bytes.
    memset(passiveUnlock, 0, sizeof(*passiveUnlock));
}

static void ResetColosseumExtraCupsPayload(struct CustomSaveData *data)
{
    // Zero appended v8 Colosseum cup record slots [8..11].
    memset(data->colosseumExtraCups, 0, sizeof(data->colosseumExtraCups));
}

static void ResetColosseumModePayload(struct CustomSaveData *data, bool32 backfillLegacyCtsBo1)
{
    u32 cupId;

    // Default to Open Sheet + Leader-only BO3 and All-mode record overview.
    memset(&data->colosseumModeMeta, 0, sizeof(data->colosseumModeMeta));
    data->colosseumModeMeta.lastSheetMode = 0u;    /* Open Sheet */
    data->colosseumModeMeta.lastMatchFormat = 1u;  /* Leader BO3 */
    data->colosseumModeMeta.lastRecordCombo = CUSTOM_COLOSSEUM_RECORD_COMBO_ALL;
    memset(data->colosseumModeCups, 0, sizeof(data->colosseumModeCups));

    // When migrating from v8, copy existing cup clear ranks into (Closed=1, BO1=0).
    if (backfillLegacyCtsBo1)
    {
        for (cupId = 0; cupId < CUSTOM_COLOSSEUM_SAVE_SLOTS; cupId++)
        {
            const struct CustomColosseumCupRecord *legacy = CustomSave_GetColosseumCupRecordConst(data, cupId);
            struct CustomColosseumModeCupRecord *modeRec = &data->colosseumModeCups[cupId];
            if (legacy == NULL)
                continue;
            if (legacy->singlesClearRank > 0u)
                CustomSave_PromoteColosseumModeClearRank(modeRec, FALSE, 1u, 0u, legacy->singlesClearRank);
            if (legacy->doublesClearRank > 0u)
                CustomSave_PromoteColosseumModeClearRank(modeRec, TRUE, 1u, 0u, legacy->doublesClearRank);
        }
    }
}

void CustomSave_InitDefaults(void)
{
    struct CustomSaveData *data = &gSaveBlock3Ptr->custom;

    // Zero the entire custom payload before stamping header, default ON mode, teams, colosseum, quest, passive EXP, extra cups, and v9 mode records.
    memset(data, 0, sizeof(*data));
    data->magic = CUSTOM_SAVE_MAGIC;
    data->version = CUSTOM_SAVE_VERSION;
    CustomSave_SetOwnedItemsMode(CUSTOM_OWNED_ITEMS_MODE_ON);
    ResetBattleTeamsPayload(&data->battleTeams);
    ResetColosseumPayload(&data->colosseum);
    ResetQuestPayload(&data->quest);
    ResetPassiveUnlockPayload(&data->passiveUnlock);
    ResetColosseumExtraCupsPayload(data);
    ResetColosseumModePayload(data, FALSE);
    sAutosaveDirty = FALSE;
}

void CustomSave_OnLoad(void)
{
    struct CustomSaveData *data = &gSaveBlock3Ptr->custom;

    // Unrecognized magic means either a pre-CustomSaveData .sav (zero-filled tail)
    // or corrupted SaveBlock3 chunk bytes; reset safely to current defaults.
    if (data->magic != CUSTOM_SAVE_MAGIC)
    {
        CustomSave_InitDefaults();
        return;
    }

    // Dispatch by saved schema version using stepwise [[fallthrough]] migrations.
    switch (data->version)
    {
    case 1:
        // v1 -> v2: zero the initial 64-byte ownership range and apply default ON mode
        // (bit 0 was unallocated in v1) while preserving customFlags bits 1..127.
        memset(data->ownedItemFlags, 0, CUSTOM_SAVE_OWNED_ITEM_V2_BYTES);
        CustomSave_SetOwnedItemsMode(CUSTOM_OWNED_ITEMS_MODE_ON);
        data->version = 2u;
        [[fallthrough]];
    case 2:
        // v2 -> v3: preserve customFlags (including saved mode toggle) and v2
        // ownedItemFlags[0..63], while explicitly zeroing newly appended [64..111].
        memset(&data->ownedItemFlags[CUSTOM_SAVE_OWNED_ITEM_V2_BYTES],
               0,
               CUSTOM_SAVE_OWNED_ITEM_BYTES - CUSTOM_SAVE_OWNED_ITEM_V2_BYTES);
        data->version = 3u;
        [[fallthrough]];
    case 3:
        // v3 -> v4: preserve customFlags and full 896-bit ownedItemFlags, while
        // initializing appended battleTeams to explicit 0xFF empty markers.
        ResetBattleTeamsPayload(&data->battleTeams);
        data->version = 4u;
        [[fallthrough]];
    case 4:
        // v4 -> v5: preserve customFlags, ownedItemFlags, and battleTeams, while
        // zero-initializing the newly appended Poketopia Colosseum payload.
        ResetColosseumPayload(&data->colosseum);
        data->version = 5u;
        [[fallthrough]];
    case 5:
        // v5 -> v6: preserve customFlags, ownedItemFlags, battleTeams, and colosseum,
        // while initializing the newly appended Poketopia Quest payload.
        ResetQuestPayload(&data->quest);
        data->version = 6u;
        [[fallthrough]];
    case 6:
        // v6 -> v7: preserve all v1..v6 payloads (including customFlags bits 0..31),
        // while zero-initializing the newly appended 6-bit passive unlock EXP table.
        ResetPassiveUnlockPayload(&data->passiveUnlock);
        data->version = 7u;
        [[fallthrough]];
    case 7:
        // v7 -> v8: preserve all v1..v7 payloads without shifting offsets,
        // while zero-initializing appended colosseumExtraCups[0..3] (cups[8..11]).
        ResetColosseumExtraCupsPayload(data);
        data->version = 8u;
        [[fallthrough]];
    case 8:
        // v8 -> v9: preserve all v1..v8 payloads, initialize v9 Open/Closed/Hybrid + BO3
        // preferences/records, and backfill prior clears into (Closed, BO1).
        ResetColosseumModePayload(data, TRUE);
        data->version = 9u;
        [[fallthrough]];
    case CUSTOM_SAVE_VERSION:
        // Current schema version (v9): clamp corrupted cached selectors and BP safely.
        if (data->battleTeams.lastViewedTeam >= CUSTOM_BATTLE_TEAM_COUNT)
            data->battleTeams.lastViewedTeam = 0;
        if (data->colosseum.battlePoints > CUSTOM_COLOSSEUM_MAX_BP)
            data->colosseum.battlePoints = CUSTOM_COLOSSEUM_MAX_BP;
        if (data->colosseum.lastColosseumId >= CUSTOM_COLOSSEUM_SAVE_SLOTS)
            data->colosseum.lastColosseumId = 0;
        if (data->colosseum.lastFormat > 1u)
            data->colosseum.lastFormat = 0;
        if (data->colosseum.lastRank > 1u)
            data->colosseum.lastRank = 0;
        if (data->colosseum.lastEntrySource > 2u)
            data->colosseum.lastEntrySource = 0;
        if (data->colosseumModeMeta.lastSheetMode >= CUSTOM_COLOSSEUM_MODE_SHEET_COUNT)
            data->colosseumModeMeta.lastSheetMode = 0u;
        if (data->colosseumModeMeta.lastMatchFormat >= CUSTOM_COLOSSEUM_MODE_MATCH_COUNT)
            data->colosseumModeMeta.lastMatchFormat = 1u;
        if (data->colosseumModeMeta.lastRecordCombo >= CUSTOM_COLOSSEUM_MODE_COMBO_COUNT
         && data->colosseumModeMeta.lastRecordCombo != CUSTOM_COLOSSEUM_RECORD_COMBO_ALL)
            data->colosseumModeMeta.lastRecordCombo = CUSTOM_COLOSSEUM_RECORD_COMBO_ALL;
        if (data->quest.lastCategory >= 5u)
            data->quest.lastCategory = 0;
        if (data->quest.lastFilter >= 4u)
            data->quest.lastFilter = 0;
        if (data->quest.pinnedQuestId >= CUSTOM_QUEST_MAX_COUNT)
            data->quest.pinnedQuestId = CUSTOM_QUEST_ID_NONE;
        break;
    case 0:
    default:
        // Reject uninitialized (0), unsupported, or newer-than-build schema versions.
        CustomSave_InitDefaults();
        break;
    }
}

bool32 CustomSave_IsValid(void)
{
    const struct CustomSaveData *data = &gSaveBlock3Ptr->custom;

    // Valid only when both magic and current schema version match.
    return data->magic == CUSTOM_SAVE_MAGIC && data->version == CUSTOM_SAVE_VERSION;
}

bool32 CustomSave_GetFlag(u16 flagId)
{
    // Read flagId from customFlags (returns FALSE if out of range).
    return GetBit(gSaveBlock3Ptr->custom.customFlags, CUSTOM_SAVE_FLAG_COUNT, flagId);
}

void CustomSave_SetFlag(u16 flagId)
{
    // Set flagId in customFlags (no-op if out of range).
    SetBit(gSaveBlock3Ptr->custom.customFlags, CUSTOM_SAVE_FLAG_COUNT, flagId);
}

void CustomSave_ClearFlag(u16 flagId)
{
    // Clear flagId in customFlags (no-op if out of range).
    ClearBit(gSaveBlock3Ptr->custom.customFlags, CUSTOM_SAVE_FLAG_COUNT, flagId);
}

bool32 CustomSave_HasOwnedItem(u16 ownedItemId)
{
    // Read ownedItemId from ownedItemFlags (returns FALSE if out of range).
    return GetBit(gSaveBlock3Ptr->custom.ownedItemFlags, CUSTOM_SAVE_OWNED_ITEM_COUNT, ownedItemId);
}

void CustomSave_GrantOwnedItem(u16 ownedItemId)
{
    // Mark ownedItemId as owned in ownedItemFlags (no-op if out of range).
    SetBit(gSaveBlock3Ptr->custom.ownedItemFlags, CUSTOM_SAVE_OWNED_ITEM_COUNT, ownedItemId);
}

void CustomSave_RevokeOwnedItem(u16 ownedItemId)
{
    // Clear ownedItemId ownership in ownedItemFlags (no-op if out of range).
    ClearBit(gSaveBlock3Ptr->custom.ownedItemFlags, CUSTOM_SAVE_OWNED_ITEM_COUNT, ownedItemId);
}

void CustomSave_ClearAllOwnedItems(void)
{
    // Clear only ownedItemFlags so customFlags, header, and battleTeams remain intact.
    memset(gSaveBlock3Ptr->custom.ownedItemFlags, 0, sizeof(gSaveBlock3Ptr->custom.ownedItemFlags));
}

u16 CustomSave_CountOwnedItems(void)
{
    const u8 *bytes = gSaveBlock3Ptr->custom.ownedItemFlags;
    u16 count = 0;
    u32 i;

    // Count set bits byte by byte across ownedItemFlags.
    for (i = 0; i < CUSTOM_SAVE_OWNED_ITEM_BYTES; i++)
    {
        u8 v = bytes[i];
        while (v != 0)
        {
            v &= (u8)(v - 1u);
            count++;
        }
    }

    // Total number of owned items in [0, CUSTOM_SAVE_OWNED_ITEM_COUNT].
    return count;
}

enum CustomOwnedItemsMode CustomSave_GetOwnedItemsMode(void)
{
    // Stored as bit 0 of customFlags so toggling never changes SaveBlock3 layout.
    if (CustomSave_GetFlag(CUSTOM_SAVE_FLAG_OWNED_ITEMS_MODE))
        return CUSTOM_OWNED_ITEMS_MODE_ON;

    return CUSTOM_OWNED_ITEMS_MODE_OFF;
}

void CustomSave_SetOwnedItemsMode(enum CustomOwnedItemsMode mode)
{
    // Toggle only the mode bit; ownedItemFlags[] and battleTeams are preserved across switches.
    if (mode != CUSTOM_OWNED_ITEMS_MODE_OFF)
        CustomSave_SetFlag(CUSTOM_SAVE_FLAG_OWNED_ITEMS_MODE);
    else
        CustomSave_ClearFlag(CUSTOM_SAVE_FLAG_OWNED_ITEMS_MODE);
}

bool32 CustomSave_IsAutosaveEnabled(void)
{
    // Uninitialized SaveBlock3 defaults to Auto-Save ON so fresh saves never miss reports.
    if (!CustomSave_IsValid())
        return TRUE;

    // Inverted bit 34 keeps existing v1..v8 saves defaulted to ON with zero migration.
    return !CustomSave_GetFlag(CUSTOM_SAVE_FLAG_AUTOSAVE_OFF);
}

void CustomSave_SetAutosaveEnabled(bool32 enabled)
{
    // Ensure CustomSaveData header exists before mutating customFlags[].
    if (!CustomSave_IsValid())
        CustomSave_InitDefaults();

    // Clear bit 34 for ON (default) or set bit 34 for OFF (manual confirmation mode).
    if (enabled)
        CustomSave_ClearFlag(CUSTOM_SAVE_FLAG_AUTOSAVE_OFF);
    else
        CustomSave_SetFlag(CUSTOM_SAVE_FLAG_AUTOSAVE_OFF);
}

void CustomSave_MarkAutosaveDirty(void)
{
    sAutosaveDirty = TRUE;
}

bool32 CustomSave_IsAutosaveDirty(void)
{
    return (sAutosaveDirty && CustomSave_IsAutosaveEnabled()) ? TRUE : FALSE;
}

void CustomSave_ClearAutosaveDirty(void)
{
    sAutosaveDirty = FALSE;
}

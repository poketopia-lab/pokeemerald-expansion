#include "global.h"
#include "load_save.h"
#include "save.h"
#include "test/test.h"

TEST("CustomSaveData v9 layout matches ABI and fits SaveBlock3 14-sector budget")
{
    EXPECT_EQ(sizeof(struct CustomBattleTeamSlot), 4);
    EXPECT_EQ(sizeof(struct CustomBattleTeamRegistry), 148);
    EXPECT_EQ(sizeof(struct CustomColosseumCupRecord), 12);
    EXPECT_EQ(sizeof(struct CustomColosseumSaveData), 116);
    EXPECT_EQ(sizeof(struct CustomQuestSaveData), 128);
    EXPECT_EQ(sizeof(struct CustomPassiveUnlockSaveData), 772);
    EXPECT_EQ(sizeof(struct CustomColosseumModeMeta), 4);
    EXPECT_EQ(sizeof(struct CustomColosseumModeCupRecord), 16);
    EXPECT_EQ(sizeof(struct CustomSaveData), 1544);
    EXPECT_EQ(sizeof(struct CustomSaveData) % 4, 0);
    EXPECT_EQ(offsetof(struct CustomSaveData, magic), 0);
    EXPECT_EQ(offsetof(struct CustomSaveData, version), 4);
    EXPECT_EQ(offsetof(struct CustomSaveData, reserved), 6);
    EXPECT_EQ(offsetof(struct CustomSaveData, customFlags), 8);
    EXPECT_EQ(offsetof(struct CustomSaveData, ownedItemFlags), 24);
    EXPECT_EQ(offsetof(struct CustomSaveData, battleTeams), 136);
    EXPECT_EQ(offsetof(struct CustomSaveData, colosseum), 284);
    EXPECT_EQ(offsetof(struct CustomSaveData, quest), 400);
    EXPECT_EQ(offsetof(struct CustomSaveData, passiveUnlock), 528);
    EXPECT_EQ(offsetof(struct CustomSaveData, colosseumExtraCups), 1300);
    EXPECT_EQ(offsetof(struct CustomSaveData, colosseumModeMeta), 1348);
    EXPECT_EQ(offsetof(struct CustomSaveData, colosseumModeCups), 1352);

    // v1..v6 core payloads stay within SAVE_LINK sectors 0..4 (580 B); full v9 SaveBlock3
    // (1,548 B) fits within 14 * 116-byte SAVE_NORMAL chunks (1,624 B) with even/4-byte alignment.
    EXPECT_LE(sizeof(struct SaveBlock3), SAVE_BLOCK_3_CHUNK_SIZE * NUM_SECTORS_PER_SLOT);
    EXPECT_LE(offsetof(struct SaveBlock3, custom) + offsetof(struct CustomSaveData, passiveUnlock), SAVE_BLOCK_3_CHUNK_SIZE * 5);
    EXPECT_EQ(sizeof(struct SaveBlock3) % 2, 0);
    EXPECT_EQ(sizeof(struct SaveBlock3) % 4, 0);
}

TEST("CustomSave_InitDefaults and ClearSav3 initialize v6 header, default ON mode, bitsets, empty teams, colosseum, and quest")
{
    u16 i;
    u32 t, p;

    memset(&gSaveBlock3Ptr->custom, 0xFF, sizeof(gSaveBlock3Ptr->custom));
    EXPECT_EQ(CustomSave_IsValid(), FALSE);

    CustomSave_InitDefaults();
    EXPECT_EQ(gSaveBlock3Ptr->custom.magic, CUSTOM_SAVE_MAGIC);
    EXPECT_EQ(gSaveBlock3Ptr->custom.version, CUSTOM_SAVE_VERSION);
    EXPECT_EQ(gSaveBlock3Ptr->custom.reserved, 0);
    EXPECT_EQ(CustomSave_IsValid(), TRUE);
    EXPECT_EQ(CustomSave_GetOwnedItemsMode(), CUSTOM_OWNED_ITEMS_MODE_ON);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_OWNED_ITEMS_MODE), TRUE);
    EXPECT_EQ(CustomSave_CountOwnedItems(), 0);
    for (i = 1; i < CUSTOM_SAVE_FLAG_COUNT; i++)
        EXPECT_EQ(CustomSave_GetFlag(i), FALSE);
    EXPECT_EQ(gSaveBlock3Ptr->custom.battleTeams.lastViewedTeam, 0);
    for (t = 0; t < CUSTOM_BATTLE_TEAM_COUNT; t++)
    {
        for (p = 0; p < CUSTOM_BATTLE_TEAM_MEMBER_COUNT; p++)
        {
            EXPECT_EQ(gSaveBlock3Ptr->custom.battleTeams.teams[t][p].boxId, CUSTOM_BATTLE_TEAM_SLOT_NONE);
            EXPECT_EQ(gSaveBlock3Ptr->custom.battleTeams.teams[t][p].boxPosition, CUSTOM_BATTLE_TEAM_SLOT_NONE);
            EXPECT_EQ(gSaveBlock3Ptr->custom.battleTeams.teams[t][p].heldItemOverride, 0);
        }
    }

    // ClearSav3 must clear upstream SaveBlock3 fields and re-stamp CustomSaveData defaults.
    gSaveBlock3Ptr->dexNavChain = 42;
    memset(&gSaveBlock3Ptr->custom, 0xAA, sizeof(gSaveBlock3Ptr->custom));
    ClearSav3();
    EXPECT_EQ(gSaveBlock3Ptr->dexNavChain, 0);
    EXPECT_EQ(gSaveBlock3Ptr->custom.magic, CUSTOM_SAVE_MAGIC);
    EXPECT_EQ(gSaveBlock3Ptr->custom.version, CUSTOM_SAVE_VERSION);
    EXPECT_EQ(gSaveBlock3Ptr->custom.reserved, 0);
    EXPECT_EQ(CustomSave_IsValid(), TRUE);
    EXPECT_EQ(CustomSave_GetOwnedItemsMode(), CUSTOM_OWNED_ITEMS_MODE_ON);
    EXPECT_EQ(CustomSave_CountOwnedItems(), 0);
    EXPECT_EQ(gSaveBlock3Ptr->custom.battleTeams.teams[0][0].boxId, CUSTOM_BATTLE_TEAM_SLOT_NONE);
    EXPECT_EQ(gSaveBlock3Ptr->custom.battleTeams.teams[5][5].boxId, CUSTOM_BATTLE_TEAM_SLOT_NONE);
    EXPECT_EQ(gSaveBlock3Ptr->custom.colosseum.battlePoints, 0);
    EXPECT_EQ(gSaveBlock3Ptr->custom.colosseum.totalWins, 0);
    EXPECT_EQ(gSaveBlock3Ptr->custom.colosseum.unlockFlags, 0);
    EXPECT_EQ(gSaveBlock3Ptr->custom.colosseum.cups[0].singlesClearRank, 0);
    EXPECT_EQ(gSaveBlock3Ptr->custom.quest.totalCompleted, 0);
    EXPECT_EQ(gSaveBlock3Ptr->custom.quest.pinnedQuestId, CUSTOM_QUEST_ID_NONE);
    EXPECT_EQ(gSaveBlock3Ptr->custom.passiveUnlock.packedExp[0], 0);
    EXPECT_EQ(gSaveBlock3Ptr->custom.passiveUnlock.packedExp[CUSTOM_PASSIVE_EXP_PACKED_BYTES - 1], 0);
    EXPECT_EQ(gSaveBlock3Ptr->custom.colosseumExtraCups[0].singlesClearRank, 0);
    EXPECT_EQ(gSaveBlock3Ptr->custom.colosseumExtraCups[CUSTOM_COLOSSEUM_EXTRA_SAVE_SLOTS - 1].doublesClears, 0);
}

TEST("CustomSave_OnLoad preserves valid v6 data across flags, owned items, battle teams, colosseum, and quest records")
{
    CustomSave_InitDefaults();
    CustomSave_SetFlag(0);
    CustomSave_SetFlag(7);
    CustomSave_SetFlag(63);
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_COUNT - 1);

    CustomSave_GrantOwnedItem(0);
    CustomSave_GrantOwnedItem(511);
    CustomSave_GrantOwnedItem(512);
    CustomSave_GrantOwnedItem(CUSTOM_SAVE_OWNED_ITEM_COUNT - 1);

    gSaveBlock3Ptr->custom.battleTeams.lastViewedTeam = 4;
    gSaveBlock3Ptr->custom.battleTeams.teams[4][2].boxId = 3;
    gSaveBlock3Ptr->custom.battleTeams.teams[4][2].boxPosition = 11;
    gSaveBlock3Ptr->custom.battleTeams.teams[4][2].heldItemOverride = ITEM_BOOSTER_ENERGY;

    gSaveBlock3Ptr->custom.colosseum.battlePoints = 350;
    gSaveBlock3Ptr->custom.colosseum.totalWins = 21;
    gSaveBlock3Ptr->custom.colosseum.totalLosses = 2;
    gSaveBlock3Ptr->custom.colosseum.currentStreak = 7;
    gSaveBlock3Ptr->custom.colosseum.lifetimeBp = 500;
    gSaveBlock3Ptr->custom.colosseum.unlockFlags = 0x5Au;
    gSaveBlock3Ptr->custom.colosseum.lastColosseumId = 3;
    gSaveBlock3Ptr->custom.colosseum.lastFormat = 1;
    gSaveBlock3Ptr->custom.colosseum.lastRank = 1;
    gSaveBlock3Ptr->custom.colosseum.lastEntrySource = 2;
    gSaveBlock3Ptr->custom.colosseum.cups[3].doublesClearRank = 2;
    gSaveBlock3Ptr->custom.colosseum.cups[3].doublesClears = 4;
    gSaveBlock3Ptr->custom.quest.completedBits[0] = 0x05u;
    gSaveBlock3Ptr->custom.quest.claimedBits[0] = 0x01u;
    gSaveBlock3Ptr->custom.quest.counters[0] = 3;
    gSaveBlock3Ptr->custom.quest.totalCompleted = 2;
    gSaveBlock3Ptr->custom.quest.pinnedQuestId = 7;

    CustomSave_OnLoad();

    EXPECT_EQ(CustomSave_IsValid(), TRUE);
    EXPECT_EQ(gSaveBlock3Ptr->custom.version, CUSTOM_SAVE_VERSION);
    EXPECT_EQ(CustomSave_GetFlag(7), TRUE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_COUNT - 1), TRUE);
    EXPECT_EQ(CustomSave_CountOwnedItems(), 4);
    EXPECT_EQ(CustomSave_HasOwnedItem(512), TRUE);
    EXPECT_EQ(CustomSave_HasOwnedItem(CUSTOM_SAVE_OWNED_ITEM_COUNT - 1), TRUE);
    EXPECT_EQ(gSaveBlock3Ptr->custom.battleTeams.lastViewedTeam, 4);
    EXPECT_EQ(gSaveBlock3Ptr->custom.battleTeams.teams[4][2].boxId, 3);
    EXPECT_EQ(gSaveBlock3Ptr->custom.battleTeams.teams[4][2].boxPosition, 11);
    EXPECT_EQ(gSaveBlock3Ptr->custom.battleTeams.teams[4][2].heldItemOverride, ITEM_BOOSTER_ENERGY);
    EXPECT_EQ(gSaveBlock3Ptr->custom.colosseum.battlePoints, 350);
    EXPECT_EQ(gSaveBlock3Ptr->custom.colosseum.totalWins, 21);
    EXPECT_EQ(gSaveBlock3Ptr->custom.colosseum.totalLosses, 2);
    EXPECT_EQ(gSaveBlock3Ptr->custom.colosseum.currentStreak, 7);
    EXPECT_EQ(gSaveBlock3Ptr->custom.colosseum.lifetimeBp, 500);
    EXPECT_EQ(gSaveBlock3Ptr->custom.colosseum.unlockFlags, 0x5Au);
    EXPECT_EQ(gSaveBlock3Ptr->custom.colosseum.lastColosseumId, 3);
    EXPECT_EQ(gSaveBlock3Ptr->custom.colosseum.lastFormat, 1);
    EXPECT_EQ(gSaveBlock3Ptr->custom.colosseum.lastRank, 1);
    EXPECT_EQ(gSaveBlock3Ptr->custom.colosseum.lastEntrySource, 2);
    EXPECT_EQ(gSaveBlock3Ptr->custom.colosseum.cups[3].doublesClearRank, 2);
    EXPECT_EQ(gSaveBlock3Ptr->custom.colosseum.cups[3].doublesClears, 4);
    EXPECT_EQ(gSaveBlock3Ptr->custom.quest.completedBits[0], 0x05u);
    EXPECT_EQ(gSaveBlock3Ptr->custom.quest.claimedBits[0], 0x01u);
    EXPECT_EQ(gSaveBlock3Ptr->custom.quest.counters[0], 3);
    EXPECT_EQ(gSaveBlock3Ptr->custom.quest.totalCompleted, 2);
    EXPECT_EQ(gSaveBlock3Ptr->custom.quest.pinnedQuestId, 7);
}

TEST("CustomSave_OnLoad migrates v1 saves to v6 enabling default ON mode and resetting items, teams, colosseum, and quest")
{
    u16 i;

    CustomSave_InitDefaults();
    gSaveBlock3Ptr->custom.version = 1;
    CustomSave_ClearFlag(0);
    CustomSave_SetFlag(42);
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_COUNT - 1);
    memset(gSaveBlock3Ptr->custom.ownedItemFlags, 0xFF, sizeof(gSaveBlock3Ptr->custom.ownedItemFlags));
    memset(&gSaveBlock3Ptr->custom.battleTeams, 0x11, sizeof(gSaveBlock3Ptr->custom.battleTeams));
    memset(&gSaveBlock3Ptr->custom.colosseum, 0x33, sizeof(gSaveBlock3Ptr->custom.colosseum));

    EXPECT_EQ(CustomSave_IsValid(), FALSE);
    CustomSave_OnLoad();

    EXPECT_EQ(CustomSave_IsValid(), TRUE);
    EXPECT_EQ(gSaveBlock3Ptr->custom.version, CUSTOM_SAVE_VERSION);
    EXPECT_EQ(CustomSave_GetOwnedItemsMode(), CUSTOM_OWNED_ITEMS_MODE_ON);
    EXPECT_EQ(CustomSave_GetFlag(42), TRUE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_COUNT - 1), TRUE);
    EXPECT_EQ(CustomSave_CountOwnedItems(), 0);
    for (i = 0; i < CUSTOM_SAVE_OWNED_ITEM_COUNT; i++)
        EXPECT_EQ(CustomSave_HasOwnedItem(i), FALSE);
    EXPECT_EQ(gSaveBlock3Ptr->custom.battleTeams.lastViewedTeam, 0);
    EXPECT_EQ(gSaveBlock3Ptr->custom.battleTeams.teams[0][0].boxId, CUSTOM_BATTLE_TEAM_SLOT_NONE);
    EXPECT_EQ(gSaveBlock3Ptr->custom.battleTeams.teams[5][5].heldItemOverride, 0);
    EXPECT_EQ(gSaveBlock3Ptr->custom.colosseum.battlePoints, 0);
    EXPECT_EQ(gSaveBlock3Ptr->custom.colosseum.unlockFlags, 0);
}

TEST("CustomSave_OnLoad migrates v2 saves to v6 preserving mode and v2 bits while resetting tail, teams, colosseum, and quest")
{
    u16 i;

    CustomSave_InitDefaults();
    gSaveBlock3Ptr->custom.version = 2;
    CustomSave_SetOwnedItemsMode(CUSTOM_OWNED_ITEMS_MODE_OFF);
    CustomSave_SetFlag(17);
    CustomSave_GrantOwnedItem(3);
    CustomSave_GrantOwnedItem(511);
    memset(&gSaveBlock3Ptr->custom.ownedItemFlags[CUSTOM_SAVE_OWNED_ITEM_V2_BYTES],
           0xFF,
           CUSTOM_SAVE_OWNED_ITEM_BYTES - CUSTOM_SAVE_OWNED_ITEM_V2_BYTES);
    memset(&gSaveBlock3Ptr->custom.battleTeams, 0x22, sizeof(gSaveBlock3Ptr->custom.battleTeams));
    memset(&gSaveBlock3Ptr->custom.colosseum, 0x44, sizeof(gSaveBlock3Ptr->custom.colosseum));

    EXPECT_EQ(CustomSave_IsValid(), FALSE);
    CustomSave_OnLoad();

    EXPECT_EQ(CustomSave_IsValid(), TRUE);
    EXPECT_EQ(gSaveBlock3Ptr->custom.version, CUSTOM_SAVE_VERSION);
    EXPECT_EQ(CustomSave_GetOwnedItemsMode(), CUSTOM_OWNED_ITEMS_MODE_OFF);
    EXPECT_EQ(CustomSave_GetFlag(17), TRUE);
    EXPECT_EQ(CustomSave_HasOwnedItem(3), TRUE);
    EXPECT_EQ(CustomSave_HasOwnedItem(511), TRUE);
    EXPECT_EQ(CustomSave_CountOwnedItems(), 2);
    for (i = CUSTOM_SAVE_OWNED_ITEM_V2_BYTES * 8u; i < CUSTOM_SAVE_OWNED_ITEM_COUNT; i++)
        EXPECT_EQ(CustomSave_HasOwnedItem(i), FALSE);
    EXPECT_EQ(gSaveBlock3Ptr->custom.battleTeams.lastViewedTeam, 0);
    EXPECT_EQ(gSaveBlock3Ptr->custom.battleTeams.teams[0][0].boxId, CUSTOM_BATTLE_TEAM_SLOT_NONE);
    EXPECT_EQ(gSaveBlock3Ptr->custom.battleTeams.teams[5][5].heldItemOverride, 0);
    EXPECT_EQ(gSaveBlock3Ptr->custom.colosseum.battlePoints, 0);
    EXPECT_EQ(gSaveBlock3Ptr->custom.colosseum.unlockFlags, 0);
}

TEST("CustomSave_OnLoad migrates v4 saves to v6 preserving battleTeams and zeroing colosseum and quest payloads")
{
    CustomSave_InitDefaults();
    gSaveBlock3Ptr->custom.version = 4;
    CustomSave_SetFlag(10);
    CustomSave_GrantOwnedItem(ITEM_CHOICE_SCARF);
    gSaveBlock3Ptr->custom.battleTeams.lastViewedTeam = 2;
    gSaveBlock3Ptr->custom.battleTeams.teams[2][1].boxId = 1;
    gSaveBlock3Ptr->custom.battleTeams.teams[2][1].boxPosition = 7;
    gSaveBlock3Ptr->custom.battleTeams.teams[2][1].heldItemOverride = ITEM_CHOICE_SCARF;
    memset(&gSaveBlock3Ptr->custom.colosseum, 0xCC, sizeof(gSaveBlock3Ptr->custom.colosseum));

    EXPECT_EQ(CustomSave_IsValid(), FALSE);
    CustomSave_OnLoad();

    EXPECT_EQ(CustomSave_IsValid(), TRUE);
    EXPECT_EQ(gSaveBlock3Ptr->custom.version, CUSTOM_SAVE_VERSION);
    EXPECT_EQ(CustomSave_GetFlag(10), TRUE);
    EXPECT_EQ(CustomSave_HasOwnedItem(ITEM_CHOICE_SCARF), TRUE);
    EXPECT_EQ(gSaveBlock3Ptr->custom.battleTeams.lastViewedTeam, 2);
    EXPECT_EQ(gSaveBlock3Ptr->custom.battleTeams.teams[2][1].boxId, 1);
    EXPECT_EQ(gSaveBlock3Ptr->custom.battleTeams.teams[2][1].boxPosition, 7);
    EXPECT_EQ(gSaveBlock3Ptr->custom.battleTeams.teams[2][1].heldItemOverride, ITEM_CHOICE_SCARF);
    EXPECT_EQ(gSaveBlock3Ptr->custom.colosseum.battlePoints, 0);
    EXPECT_EQ(gSaveBlock3Ptr->custom.colosseum.totalWins, 0);
    EXPECT_EQ(gSaveBlock3Ptr->custom.colosseum.lifetimeBp, 0);
    EXPECT_EQ(gSaveBlock3Ptr->custom.colosseum.unlockFlags, 0);
    EXPECT_EQ(gSaveBlock3Ptr->custom.colosseum.cups[0].singlesClearRank, 0);
    EXPECT_EQ(gSaveBlock3Ptr->custom.colosseum.cups[7].doublesClears, 0);
    EXPECT_EQ(gSaveBlock3Ptr->custom.quest.totalCompleted, 0);
    EXPECT_EQ(gSaveBlock3Ptr->custom.quest.pinnedQuestId, CUSTOM_QUEST_ID_NONE);
}

TEST("CustomSave_OnLoad migrates v5 saves to v6 preserving colosseum and initializing quest payload")
{
    CustomSave_InitDefaults();
    gSaveBlock3Ptr->custom.version = 5;
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_ONBOARDING_DONE);
    CustomSave_GrantOwnedItem(ITEM_LIFE_ORB);
    gSaveBlock3Ptr->custom.colosseum.battlePoints = 120;
    gSaveBlock3Ptr->custom.colosseum.totalWins = 14;
    gSaveBlock3Ptr->custom.colosseum.cups[0].singlesClearRank = 2;
    memset(&gSaveBlock3Ptr->custom.quest, 0xEE, sizeof(gSaveBlock3Ptr->custom.quest));

    EXPECT_EQ(CustomSave_IsValid(), FALSE);
    CustomSave_OnLoad();

    EXPECT_EQ(CustomSave_IsValid(), TRUE);
    EXPECT_EQ(gSaveBlock3Ptr->custom.version, CUSTOM_SAVE_VERSION);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_ONBOARDING_DONE), TRUE);
    EXPECT_EQ(CustomSave_HasOwnedItem(ITEM_LIFE_ORB), TRUE);
    EXPECT_EQ(gSaveBlock3Ptr->custom.colosseum.battlePoints, 120);
    EXPECT_EQ(gSaveBlock3Ptr->custom.colosseum.totalWins, 14);
    EXPECT_EQ(gSaveBlock3Ptr->custom.colosseum.cups[0].singlesClearRank, 2);
    EXPECT_EQ(gSaveBlock3Ptr->custom.quest.completedBits[0], 0);
    EXPECT_EQ(gSaveBlock3Ptr->custom.quest.claimedBits[0], 0);
    EXPECT_EQ(gSaveBlock3Ptr->custom.quest.counters[0], 0);
    EXPECT_EQ(gSaveBlock3Ptr->custom.quest.totalCompleted, 0);
    EXPECT_EQ(gSaveBlock3Ptr->custom.quest.pinnedQuestId, CUSTOM_QUEST_ID_NONE);
    EXPECT_EQ(gSaveBlock3Ptr->custom.passiveUnlock.packedExp[0], 0);
}

TEST("CustomSave_OnLoad migrates v6 saves to v7 preserving quest and zeroing passiveUnlock payload")
{
    CustomSave_InitDefaults();
    gSaveBlock3Ptr->custom.version = 6;
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_PASSIVE_ABILITY_ON);
    gSaveBlock3Ptr->custom.quest.completedBits[0] = 0x0Au;
    gSaveBlock3Ptr->custom.quest.totalCompleted = 2;
    gSaveBlock3Ptr->custom.quest.pinnedQuestId = 9;
    memset(&gSaveBlock3Ptr->custom.passiveUnlock, 0xFF, sizeof(gSaveBlock3Ptr->custom.passiveUnlock));

    EXPECT_EQ(CustomSave_IsValid(), FALSE);
    CustomSave_OnLoad();

    EXPECT_EQ(CustomSave_IsValid(), TRUE);
    EXPECT_EQ(gSaveBlock3Ptr->custom.version, CUSTOM_SAVE_VERSION);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_PASSIVE_ABILITY_ON), TRUE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_PASSIVE_ALL_UNLOCKED), FALSE);
    EXPECT_EQ(gSaveBlock3Ptr->custom.quest.completedBits[0], 0x0Au);
    EXPECT_EQ(gSaveBlock3Ptr->custom.quest.totalCompleted, 2);
    EXPECT_EQ(gSaveBlock3Ptr->custom.quest.pinnedQuestId, 9);
    EXPECT_EQ(gSaveBlock3Ptr->custom.passiveUnlock.packedExp[0], 0);
    EXPECT_EQ(gSaveBlock3Ptr->custom.passiveUnlock.packedExp[CUSTOM_PASSIVE_EXP_PACKED_BYTES - 1], 0);
    EXPECT_EQ(gSaveBlock3Ptr->custom.colosseumExtraCups[0].singlesClearRank, 0);
    EXPECT_EQ(gSaveBlock3Ptr->custom.colosseumExtraCups[CUSTOM_COLOSSEUM_EXTRA_SAVE_SLOTS - 1].doublesClears, 0);
}

TEST("CustomSave_OnLoad migrates v7 saves to v8 preserving passiveUnlock and zeroing colosseumExtraCups")
{
    CustomSave_InitDefaults();
    gSaveBlock3Ptr->custom.version = 7;
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_PASSIVE_ABILITY_ON);
    gSaveBlock3Ptr->custom.colosseum.cups[7].singlesClearRank = 2;
    gSaveBlock3Ptr->custom.passiveUnlock.packedExp[0] = 0x5Au;
    gSaveBlock3Ptr->custom.passiveUnlock.packedExp[CUSTOM_PASSIVE_EXP_PACKED_BYTES - 1] = 0xA5u;
    memset(gSaveBlock3Ptr->custom.colosseumExtraCups, 0xFF, sizeof(gSaveBlock3Ptr->custom.colosseumExtraCups));

    EXPECT_EQ(CustomSave_IsValid(), FALSE);
    CustomSave_OnLoad();

    EXPECT_EQ(CustomSave_IsValid(), TRUE);
    EXPECT_EQ(gSaveBlock3Ptr->custom.version, CUSTOM_SAVE_VERSION);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_PASSIVE_ABILITY_ON), TRUE);
    EXPECT_EQ(gSaveBlock3Ptr->custom.colosseum.cups[7].singlesClearRank, 2);
    EXPECT_EQ(gSaveBlock3Ptr->custom.passiveUnlock.packedExp[0], 0x5Au);
    EXPECT_EQ(gSaveBlock3Ptr->custom.passiveUnlock.packedExp[CUSTOM_PASSIVE_EXP_PACKED_BYTES - 1], 0xA5u);
    EXPECT_EQ(CustomSave_GetColosseumCupRecordConst(&gSaveBlock3Ptr->custom, 8)->singlesClearRank, 0);
    EXPECT_EQ(CustomSave_GetColosseumCupRecordConst(&gSaveBlock3Ptr->custom, 8)->doublesClears, 0);
    EXPECT_EQ(CustomSave_GetColosseumCupRecordConst(&gSaveBlock3Ptr->custom, CUSTOM_COLOSSEUM_SAVE_SLOTS - 1)->singlesBestWins, 0);
    EXPECT_EQ(CustomSave_GetColosseumCupRecordConst(&gSaveBlock3Ptr->custom, CUSTOM_COLOSSEUM_SAVE_SLOTS), NULL);
}

TEST("CustomSave_OnLoad migrates v8 saves to v9 with OPEN/LEADER_BO3 defaults and backfills legacy clears to CLOSED/BO1")
{
    const struct CustomColosseumModeCupRecord *modeGate;
    const struct CustomColosseumModeCupRecord *modePrism;
    struct CustomColosseumModeCupRecord *mutGate;

    CustomSave_InitDefaults();
    gSaveBlock3Ptr->custom.version = 8;
    gSaveBlock3Ptr->custom.colosseum.cups[0].singlesClearRank = 2u;
    gSaveBlock3Ptr->custom.colosseum.cups[0].doublesClearRank = 1u;
    gSaveBlock3Ptr->custom.colosseumExtraCups[0].doublesClearRank = 2u;
    memset(&gSaveBlock3Ptr->custom.colosseumModeMeta, 0xFF, sizeof(gSaveBlock3Ptr->custom.colosseumModeMeta));
    memset(&gSaveBlock3Ptr->custom.colosseumModeCups, 0xFF, sizeof(gSaveBlock3Ptr->custom.colosseumModeCups));

    EXPECT_EQ(CustomSave_IsValid(), FALSE);
    CustomSave_OnLoad();

    EXPECT_EQ(CustomSave_IsValid(), TRUE);
    EXPECT_EQ(gSaveBlock3Ptr->custom.version, CUSTOM_SAVE_VERSION);
    EXPECT_EQ(gSaveBlock3Ptr->custom.colosseumModeMeta.lastSheetMode, 0u);   /* OPEN default */
    EXPECT_EQ(gSaveBlock3Ptr->custom.colosseumModeMeta.lastMatchFormat, 1u); /* LEADER_BO3 default */
    EXPECT_EQ(gSaveBlock3Ptr->custom.colosseumModeMeta.lastRecordCombo, CUSTOM_COLOSSEUM_RECORD_COMBO_ALL);

    /* Legacy v8 clears backfill strictly into (sheet=1 CLOSED, match=0 BO1) and leave OPEN/BO3 at 0. */
    modeGate = CustomSave_GetColosseumModeCupRecordConst(&gSaveBlock3Ptr->custom, 0u);
    modePrism = CustomSave_GetColosseumModeCupRecordConst(&gSaveBlock3Ptr->custom, 8u);
    EXPECT(modeGate != NULL);
    EXPECT(modePrism != NULL);
    EXPECT_EQ(CustomSave_GetColosseumModeClearRank(modeGate, FALSE, 1u, 0u), 2u);
    EXPECT_EQ(CustomSave_GetColosseumModeClearRank(modeGate, TRUE, 1u, 0u), 1u);
    EXPECT_EQ(CustomSave_GetColosseumModeClearRank(modeGate, FALSE, 0u, 1u), 0u);
    EXPECT_EQ(CustomSave_GetColosseumModeClearRank(modePrism, TRUE, 1u, 0u), 2u);
    EXPECT_EQ(CustomSave_GetColosseumModeClearRank(modePrism, TRUE, 0u, 2u), 0u);

    /* Promotion never downgrades higher ranks and isolates all 9 mode slots independently. */
    mutGate = CustomSave_GetColosseumModeCupRecordMut(&gSaveBlock3Ptr->custom, 0u);
    CustomSave_PromoteColosseumModeClearRank(mutGate, TRUE, 0u, 2u, 2u);
    CustomSave_PromoteColosseumModeClearRank(mutGate, TRUE, 0u, 2u, 1u);
    EXPECT_EQ(CustomSave_GetColosseumModeClearRank(mutGate, TRUE, 0u, 2u), 2u);
    EXPECT_EQ(CustomSave_GetColosseumModeClearRank(mutGate, FALSE, 0u, 2u), 0u);
    EXPECT_EQ(CustomSave_GetColosseumModeClearRank(mutGate, TRUE, 2u, 1u), 0u);
}

TEST("CustomSave_OnLoad migrates v3 saves to v6 preserving all 896-bit owned items and resetting teams, colosseum, and quest")
{
    u32 t, p;

    CustomSave_InitDefaults();
    gSaveBlock3Ptr->custom.version = 3;
    CustomSave_SetOwnedItemsMode(CUSTOM_OWNED_ITEMS_MODE_ON);
    CustomSave_SetFlag(88);
    CustomSave_GrantOwnedItem(ITEM_LEFTOVERS);
    CustomSave_GrantOwnedItem(ITEM_TM01);
    CustomSave_GrantOwnedItem(ITEM_BOOSTER_ENERGY);
    memset(&gSaveBlock3Ptr->custom.battleTeams, 0x00, sizeof(gSaveBlock3Ptr->custom.battleTeams));
    memset(&gSaveBlock3Ptr->custom.colosseum, 0x55, sizeof(gSaveBlock3Ptr->custom.colosseum));

    EXPECT_EQ(CustomSave_IsValid(), FALSE);
    CustomSave_OnLoad();

    EXPECT_EQ(CustomSave_IsValid(), TRUE);
    EXPECT_EQ(gSaveBlock3Ptr->custom.version, CUSTOM_SAVE_VERSION);
    EXPECT_EQ(CustomSave_GetOwnedItemsMode(), CUSTOM_OWNED_ITEMS_MODE_ON);
    EXPECT_EQ(CustomSave_GetFlag(88), TRUE);
    EXPECT_EQ(CustomSave_CountOwnedItems(), 3);
    EXPECT_EQ(CustomSave_HasOwnedItem(ITEM_LEFTOVERS), TRUE);
    EXPECT_EQ(CustomSave_HasOwnedItem(ITEM_TM01), TRUE);
    EXPECT_EQ(CustomSave_HasOwnedItem(ITEM_BOOSTER_ENERGY), TRUE);
    EXPECT_EQ(gSaveBlock3Ptr->custom.battleTeams.lastViewedTeam, 0);
    for (t = 0; t < CUSTOM_BATTLE_TEAM_COUNT; t++)
    {
        for (p = 0; p < CUSTOM_BATTLE_TEAM_MEMBER_COUNT; p++)
        {
            EXPECT_EQ(gSaveBlock3Ptr->custom.battleTeams.teams[t][p].boxId, CUSTOM_BATTLE_TEAM_SLOT_NONE);
            EXPECT_EQ(gSaveBlock3Ptr->custom.battleTeams.teams[t][p].boxPosition, CUSTOM_BATTLE_TEAM_SLOT_NONE);
            EXPECT_EQ(gSaveBlock3Ptr->custom.battleTeams.teams[t][p].heldItemOverride, 0);
        }
    }
    EXPECT_EQ(gSaveBlock3Ptr->custom.colosseum.battlePoints, 0);
    EXPECT_EQ(gSaveBlock3Ptr->custom.colosseum.unlockFlags, 0);
}

TEST("CustomSave_OnLoad safely reinitializes zeroed, corrupt magic, zero version, and future version data")
{
    memset(&gSaveBlock3Ptr->custom, 0, sizeof(gSaveBlock3Ptr->custom));
    EXPECT_EQ(CustomSave_IsValid(), FALSE);
    CustomSave_OnLoad();
    EXPECT_EQ(CustomSave_IsValid(), TRUE);
    EXPECT_EQ(gSaveBlock3Ptr->custom.version, CUSTOM_SAVE_VERSION);
    EXPECT_EQ(CustomSave_GetOwnedItemsMode(), CUSTOM_OWNED_ITEMS_MODE_ON);
    EXPECT_EQ(gSaveBlock3Ptr->custom.battleTeams.teams[0][0].boxId, CUSTOM_BATTLE_TEAM_SLOT_NONE);

    CustomSave_SetFlag(12);
    CustomSave_GrantOwnedItem(55);
    gSaveBlock3Ptr->custom.magic = 0xDEADBEEFu;
    CustomSave_OnLoad();
    EXPECT_EQ(CustomSave_IsValid(), TRUE);
    EXPECT_EQ(CustomSave_GetFlag(12), FALSE);
    EXPECT_EQ(CustomSave_CountOwnedItems(), 0);

    CustomSave_SetFlag(33);
    gSaveBlock3Ptr->custom.version = 0;
    CustomSave_OnLoad();
    EXPECT_EQ(CustomSave_IsValid(), TRUE);
    EXPECT_EQ(CustomSave_GetFlag(33), FALSE);

    CustomSave_SetFlag(99);
    gSaveBlock3Ptr->custom.version = CUSTOM_SAVE_VERSION + 1;
    CustomSave_OnLoad();
    EXPECT_EQ(CustomSave_IsValid(), TRUE);
    EXPECT_EQ(CustomSave_GetFlag(99), FALSE);
}

TEST("CustomSave flag API sets, clears, reads in-range bits and guards out-of-range IDs")
{
    u16 i;

    CustomSave_InitDefaults();
    for (i = 0; i < CUSTOM_SAVE_FLAG_COUNT; i++)
        CustomSave_SetFlag(i);
    for (i = 0; i < CUSTOM_SAVE_FLAG_COUNT; i++)
        EXPECT_EQ(CustomSave_GetFlag(i), TRUE);

    for (i = 0; i < CUSTOM_SAVE_FLAG_COUNT; i += 2)
        CustomSave_ClearFlag(i);
    for (i = 0; i < CUSTOM_SAVE_FLAG_COUNT; i++)
        EXPECT_EQ(CustomSave_GetFlag(i), (i & 1u) != 0);

    for (i = 1; i < CUSTOM_SAVE_FLAG_COUNT; i += 2)
        CustomSave_ClearFlag(i);
    for (i = 0; i < CUSTOM_SAVE_FLAG_COUNT; i++)
        EXPECT_EQ(CustomSave_GetFlag(i), FALSE);

    CustomSave_SetFlag(0);
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_COUNT);
    CustomSave_SetFlag(0xFFFFu);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_COUNT), FALSE);
    EXPECT_EQ(CustomSave_CountOwnedItems(), 0);
}

TEST("CustomSave owned-item API handles full 896-bit range, isolation, count, and bounds")
{
    u16 i;

    CustomSave_InitDefaults();
    CustomSave_SetFlag(5);

    for (i = 0; i < CUSTOM_SAVE_OWNED_ITEM_COUNT; i++)
        CustomSave_GrantOwnedItem(i);
    EXPECT_EQ(CustomSave_CountOwnedItems(), CUSTOM_SAVE_OWNED_ITEM_COUNT);

    for (i = 0; i < CUSTOM_SAVE_OWNED_ITEM_COUNT; i += 2)
        CustomSave_RevokeOwnedItem(i);
    EXPECT_EQ(CustomSave_CountOwnedItems(), CUSTOM_SAVE_OWNED_ITEM_COUNT / 2);

    CustomSave_ClearAllOwnedItems();
    EXPECT_EQ(CustomSave_CountOwnedItems(), 0);
    EXPECT_EQ(CustomSave_GetFlag(5), TRUE);

    CustomSave_GrantOwnedItem(3);
    CustomSave_GrantOwnedItem(CUSTOM_SAVE_OWNED_ITEM_COUNT);
    EXPECT_EQ(CustomSave_CountOwnedItems(), 1);
    EXPECT_EQ(CustomSave_HasOwnedItem(CUSTOM_SAVE_OWNED_ITEM_COUNT), FALSE);
}

TEST("CustomSave owned-item runtime mode toggles cleanly without losing ownedItemFlags")
{
    CustomSave_InitDefaults();
    EXPECT_EQ(CustomSave_GetOwnedItemsMode(), CUSTOM_OWNED_ITEMS_MODE_ON);

    CustomSave_GrantOwnedItem(10);
    CustomSave_GrantOwnedItem(764);
    CustomSave_SetOwnedItemsMode(CUSTOM_OWNED_ITEMS_MODE_OFF);
    EXPECT_EQ(CustomSave_GetOwnedItemsMode(), CUSTOM_OWNED_ITEMS_MODE_OFF);
    EXPECT_EQ(CustomSave_CountOwnedItems(), 2);
    EXPECT_EQ(CustomSave_HasOwnedItem(764), TRUE);

    CustomSave_SetOwnedItemsMode(CUSTOM_OWNED_ITEMS_MODE_ON);
    EXPECT_EQ(CustomSave_GetOwnedItemsMode(), CUSTOM_OWNED_ITEMS_MODE_ON);
    EXPECT_EQ(CustomSave_CountOwnedItems(), 2);
}

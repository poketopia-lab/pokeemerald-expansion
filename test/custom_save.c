#include "global.h"
#include "load_save.h"
#include "save.h"
#include "test/test.h"

TEST("CustomSaveData v5 layout matches ABI and fits SAVE_LINK sectors of SaveBlock3")
{
    EXPECT_EQ(sizeof(struct CustomBattleTeamSlot), 4);
    EXPECT_EQ(sizeof(struct CustomBattleTeamRegistry), 148);
    EXPECT_EQ(sizeof(struct CustomColosseumCupRecord), 12);
    EXPECT_EQ(sizeof(struct CustomColosseumSaveData), 116);
    EXPECT_EQ(sizeof(struct CustomSaveData), 400);
    EXPECT_EQ(sizeof(struct CustomSaveData) % 4, 0);
    EXPECT_EQ(offsetof(struct CustomSaveData, magic), 0);
    EXPECT_EQ(offsetof(struct CustomSaveData, version), 4);
    EXPECT_EQ(offsetof(struct CustomSaveData, reserved), 6);
    EXPECT_EQ(offsetof(struct CustomSaveData, customFlags), 8);
    EXPECT_EQ(offsetof(struct CustomSaveData, ownedItemFlags), 24);
    EXPECT_EQ(offsetof(struct CustomSaveData, battleTeams), 136);
    EXPECT_EQ(offsetof(struct CustomSaveData, colosseum), 284);

    // SaveBlock3 must fit within 14 * 116-byte chunks, stay within SAVE_LINK sectors 0..4
    // (580 B) for full link/frontier persistence, and keep even/4-byte alignment for CpuFill16.
    EXPECT_LE(sizeof(struct SaveBlock3), SAVE_BLOCK_3_CHUNK_SIZE * NUM_SECTORS_PER_SLOT);
    EXPECT_LE(sizeof(struct SaveBlock3), SAVE_BLOCK_3_CHUNK_SIZE * 5);
    EXPECT_EQ(sizeof(struct SaveBlock3) % 2, 0);
    EXPECT_EQ(sizeof(struct SaveBlock3) % 4, 0);
}

TEST("CustomSave_InitDefaults and ClearSav3 initialize v5 header, default ON mode, bitsets, empty teams, and colosseum")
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
}

TEST("CustomSave_OnLoad preserves valid v5 data across flags, owned items, battle teams, and colosseum records")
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
}

TEST("CustomSave_OnLoad migrates v1 saves to v5 enabling default ON mode and resetting items, teams, and colosseum")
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

TEST("CustomSave_OnLoad migrates v2 saves to v5 preserving mode and v2 bits while resetting tail, teams, and colosseum")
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

TEST("CustomSave_OnLoad migrates v4 saves to v5 preserving battleTeams and zeroing colosseum payload")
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
}

TEST("CustomSave_OnLoad migrates v3 saves to v5 preserving all 896-bit owned items and resetting teams and colosseum")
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

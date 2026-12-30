#include "global.h"
#include "battle.h"
#include "item.h"
#include "pokemon.h"
#include "pokemon_storage_system.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/pokemon.h"
#include "constants/species.h"
#include "custom/battle_teams.h"
#if CUSTOM_BALANCE
#include "custom/balance.h"
#endif
#include "custom/box_ui.h"
#include "custom/colosseum.h"
#include "custom/item_ui.h"
#include "custom/mgba_ext.h"
#include "custom/owned_items.h"
#if CUSTOM_PASSIVE_ABILITY
#include "custom/passive.h"
#endif
#include "custom/pokedex_ui.h"
#include "custom/save_data.h"
#include "custom/state_editor_ui.h"
#include "test/test.h"

#if CUSTOM_BOX_HD_UI && CUSTOM_MGBA_EXT

static void ResetBoxUiTestEnv(void)
{
    if (CustomPokedexUi_IsOpen())
        CustomPokedexUi_CloseImmediate();
    CustomSave_InitDefaults();
    ZeroPlayerPartyMons();
    ClearBag();
    memset(gPokemonStoragePtr, 0, sizeof(*gPokemonStoragePtr));
    CalculatePlayerPartyCount();
}

static void OpenBoxSortFilter(void)
{
    CustomBoxUi_StepInput(A_BUTTON, 0);
    if (CustomBoxUi_GetState()->modalKind == CUSTOM_BOX_MODAL_ACTION_MENU)
    {
        /* Action Menu: 0=MOVE -> UP x3 wraps 0->7(RELEASE)->6(ASSIST)->5(SORT_FILTER). */
        CustomBoxUi_StepInput(DPAD_UP, 0);
        CustomBoxUi_StepInput(DPAD_UP, 0);
        CustomBoxUi_StepInput(DPAD_UP, 0);
        CustomBoxUi_StepInput(A_BUTTON, 0);
    }
}

static void OpenBoxAssist(void)
{
    CustomBoxUi_StepInput(A_BUTTON, 0);
    /* Action Menu: 0=MOVE -> UP x2 wraps 0->7(RELEASE)->6(ASSIST). */
    CustomBoxUi_StepInput(DPAD_UP, 0);
    CustomBoxUi_StepInput(DPAD_UP, 0);
    CustomBoxUi_StepInput(A_BUTTON, 0);
}

static void ExecuteBoxTransferViaMenu(void)
{
    CustomBoxUi_StepInput(A_BUTTON, 0);
    /* Action Menu: 0=MOVE -> DOWN x1 -> 1(TRANSFER). */
    CustomBoxUi_StepInput(DPAD_DOWN, 0);
    CustomBoxUi_StepInput(A_BUTTON, 0);
}

static void SeedBoxMon(u8 boxId, u8 pos, enum Species species, u8 level, enum Item item, u8 teraType, bool32 shiny)
{
    struct Pokemon mon;
    u32 shinyFlag = shiny ? 1u : 0u;

    CreateMonWithIVs(&mon, species, level, 0, OTID_STRUCT_PLAYER_ID, 31);
    if (item != ITEM_NONE)
        SetMonData(&mon, MON_DATA_HELD_ITEM, &item);
    if (teraType != TYPE_NONE)
        SetMonData(&mon, MON_DATA_TERA_TYPE, &teraType);
    if (shiny)
        SetMonData(&mon, MON_DATA_IS_SHINY, &shinyFlag);
    SetBoxMonAt(boxId, pos, &mon.box);
}

static void SeedPartyMon(u8 slot, enum Species species, u8 level, enum Item item)
{
    struct Pokemon *mon = &gParties[B_TRAINER_PLAYER][slot];

    CreateMonWithIVs(mon, species, level, 0, OTID_STRUCT_PLAYER_ID, 31);
    if (item != ITEM_NONE)
        SetMonData(mon, MON_DATA_HELD_ITEM, &item);
    CalculatePlayerPartyCount();
}

TEST("CustomBoxUi HPTD packet ABI is 464 bytes and serializes Party, Box, and Filter matches")
{
    struct CustomMgbaBoxUiPacket pkt;

    ResetBoxUiTestEnv();
    SeedPartyMon(0, SPECIES_RAICHU, 50, ITEM_NONE);
    SeedPartyMon(1, SPECIES_CHARIZARD, 50, ITEM_LEFTOVERS);
    SeedBoxMon(0, 0, SPECIES_LAPRAS, 50, ITEM_ASSAULT_VEST, TYPE_FAIRY, FALSE);
    SeedBoxMon(0, 4, SPECIES_GARCHOMP, 60, ITEM_NONE, TYPE_FIRE, TRUE);
    SeedBoxMon(2, 7, SPECIES_MEWTWO, 50, ITEM_LIFE_ORB, TYPE_PSYCHIC, FALSE);

    EXPECT_EQ(sizeof(struct CustomMgbaBoxUiPacket), 464u);
    CustomBoxUi_Init(0);
    CustomBoxUi_BuildPacket(&pkt);

    EXPECT_EQ(pkt.magic, CUSTOM_MGBA_EXT_BOX_UI_MAGIC);
    EXPECT_EQ(pkt.screenId, CUSTOM_MGBA_CMD_BOX_UI_V1);
    EXPECT_EQ(pkt.pane, CUSTOM_BOX_PANE_BOX);
    EXPECT_EQ(pkt.boxId, 0u);
    EXPECT_EQ(pkt.partyCount, 2u);
    EXPECT_EQ(pkt.boxOccupiedCount, 2u);
    EXPECT_EQ(pkt.totalPcMons, 3u);
    EXPECT_EQ(pkt.focusedMon.species, SPECIES_LAPRAS);
    EXPECT_EQ(pkt.boxCells[0].species, SPECIES_LAPRAS);
    EXPECT_EQ(pkt.boxCells[4].species, SPECIES_GARCHOMP);
    EXPECT_NE(pkt.boxCells[4].flags & CUSTOM_BOX_CELL_FLAG_SHINY, 0u);

    /* Open Sort/Filter modal via Action Menu, select Attr = SPECIAL (index 5) -> matches Mewtwo in Box 2 only. */
    OpenBoxSortFilter();
    CustomBoxUi_StepInput(DPAD_DOWN, 0);
    CustomBoxUi_StepInput(DPAD_LEFT, 0); /* Wrap 0 -> 5 (SPECIAL) */
    CustomBoxUi_StepInput(A_BUTTON, 0);
    CustomBoxUi_BuildPacket(&pkt);

    EXPECT_EQ(pkt.filterAttr, CUSTOM_BOX_FILTER_SPECIAL);
    EXPECT_EQ(pkt.boxMatchCount, 0u);
    EXPECT_EQ(pkt.totalMatchedMons, 1u);
    EXPECT_EQ(pkt.boxMatchMask, (u16)(1u << 2));

    /* Reset filter via Row 4 (wraps 0 -> 4). */
    OpenBoxSortFilter();
    CustomBoxUi_StepInput(DPAD_UP, 0); /* Wrap 0 -> 4 (Reset) */
    CustomBoxUi_StepInput(A_BUTTON, 0);
    CustomBoxUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.filterAttr, CUSTOM_BOX_FILTER_ALL);
    EXPECT_EQ(pkt.totalMatchedMons, 5u);

    ResetBoxUiTestEnv();
}

TEST("CustomBoxUi moves and swaps Pokemon across Party and Boxes while preserving Battle Team references")
{
    struct CustomBattleTeamSlot teamSlot;

    ResetBoxUiTestEnv();
    SeedPartyMon(0, SPECIES_RAICHU, 50, ITEM_NONE);
    SeedPartyMon(1, SPECIES_VENUSAUR, 50, ITEM_NONE);
    SeedBoxMon(0, 0, SPECIES_DRAGONITE, 50, ITEM_NONE, TYPE_NORMAL, FALSE);
    EXPECT_EQ(CustomBattleTeams_TryRegister(0, 0, 0, 0), TRUE);

    CustomBoxUi_Init(0);
    /* Pick up Dragonite at Box 0 Slot 0 via [Y], move to Box 1 Slot 2, place via [Y]. */
    CustomBoxUi_StepInput(0, CUSTOM_MGBA_VKEY_Y);
    CustomBoxUi_StepInput(R_BUTTON, 0);
    CustomBoxUi_StepInput(DPAD_RIGHT, 0);
    CustomBoxUi_StepInput(DPAD_RIGHT, 0);
    CustomBoxUi_StepInput(0, CUSTOM_MGBA_VKEY_Y);

    EXPECT_EQ(GetBoxMonDataAt(0, 0, MON_DATA_SPECIES), SPECIES_NONE);
    EXPECT_EQ(GetBoxMonDataAt(1, 2, MON_DATA_SPECIES), SPECIES_DRAGONITE);
    /* Battle Team 0 Slot 0 must follow Dragonite automatically to (Box 1, Slot 2). */
    EXPECT_EQ(CustomBattleTeams_TryGetMember(0, 0, &teamSlot), TRUE);
    EXPECT_EQ(teamSlot.boxId, 1u);
    EXPECT_EQ(teamSlot.boxPosition, 2u);

    /* Quick-deposit Party slot 1 (Venusaur) into Box 1 via Action Menu -> Transfer. */
    CustomBoxUi_StepInput(DPAD_LEFT, 0);
    CustomBoxUi_StepInput(DPAD_LEFT, 0);
    CustomBoxUi_StepInput(DPAD_LEFT, 0); /* Col 0 -> Party pane slot 0 */
    CustomBoxUi_StepInput(DPAD_DOWN, 0); /* Party slot 1 */
    ExecuteBoxTransferViaMenu();
    EXPECT_EQ(CalculatePlayerPartyCount(), 1u);
    EXPECT_EQ(GetBoxMonDataAt(1, 0, MON_DATA_SPECIES), SPECIES_VENUSAUR);

    /* Trying to deposit the LAST alive Party mon (Raichu at slot 0) must be blocked. */
    CustomBoxUi_StepInput(DPAD_UP, 0);
    ExecuteBoxTransferViaMenu();
    EXPECT_EQ(CalculatePlayerPartyCount(), 1u);
    EXPECT_EQ(CustomBoxUi_GetState()->statusCode, CUSTOM_BOX_STATUS_ERR);

    /* Quick-withdraw Dragonite from Box 1 Slot 2 into Party via Action Menu (clears stale team ref). */
    CustomBoxUi_StepInput(DPAD_RIGHT, 0); /* Box 1 Slot 0 */
    CustomBoxUi_StepInput(DPAD_RIGHT, 0);
    CustomBoxUi_StepInput(DPAD_RIGHT, 0); /* Box 1 Slot 2 */
    ExecuteBoxTransferViaMenu();
    EXPECT_EQ(CalculatePlayerPartyCount(), 2u);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][1], MON_DATA_SPECIES), SPECIES_DRAGONITE);
    EXPECT_EQ(GetBoxMonDataAt(1, 2, MON_DATA_SPECIES), SPECIES_NONE);
    EXPECT_EQ(CustomBattleTeams_TryGetMember(0, 0, &teamSlot), FALSE);

    ResetBoxUiTestEnv();
}

TEST("CustomBoxUi sorts active PC Box in place across modes while preserving Battle Team references")
{
    struct CustomBattleTeamSlot teamSlot;
    struct CustomMgbaBoxUiPacket pkt;

    ResetBoxUiTestEnv();
    SeedPartyMon(0, SPECIES_RAICHU, 50, ITEM_NONE);
    /* Place mons out-of-order with gaps: Snorlax (143, Lv40), Bulbasaur (1, Lv30), Mewtwo (150, Lv70, Team 0). */
    SeedBoxMon(0, 5, SPECIES_SNORLAX, 40, ITEM_NONE, TYPE_NORMAL, FALSE);
    SeedBoxMon(0, 12, SPECIES_BULBASAUR, 30, ITEM_NONE, TYPE_GRASS, FALSE);
    SeedBoxMon(0, 20, SPECIES_MEWTWO, 70, ITEM_NONE, TYPE_PSYCHIC, FALSE);
    EXPECT_EQ(CustomBattleTeams_TryRegister(0, 0, 0, 20), TRUE);

    CustomBoxUi_Init(0);
    /* Open Sort/Filter modal -> Row 3 (Sort, default DEX_ASC) -> A executes sort. */
    OpenBoxSortFilter();
    CustomBoxUi_StepInput(DPAD_DOWN, 0);
    CustomBoxUi_StepInput(DPAD_DOWN, 0);
    CustomBoxUi_StepInput(DPAD_DOWN, 0);
    CustomBoxUi_StepInput(A_BUTTON, 0);

    EXPECT_EQ(GetBoxMonDataAt(0, 0, MON_DATA_SPECIES), SPECIES_BULBASAUR);
    EXPECT_EQ(GetBoxMonDataAt(0, 1, MON_DATA_SPECIES), SPECIES_SNORLAX);
    EXPECT_EQ(GetBoxMonDataAt(0, 2, MON_DATA_SPECIES), SPECIES_MEWTWO);
    EXPECT_EQ(GetBoxMonDataAt(0, 20, MON_DATA_SPECIES), SPECIES_NONE);
    EXPECT_EQ(CustomBattleTeams_TryGetMember(0, 0, &teamSlot), TRUE);
    EXPECT_EQ(teamSlot.boxId, 0u);
    EXPECT_EQ(teamSlot.boxPosition, 2u);

    /* Sort by LEVEL_DESC (mode 1): Mewtwo (70) -> Snorlax (40) -> Bulbasaur (30). */
    OpenBoxSortFilter();
    CustomBoxUi_StepInput(DPAD_DOWN, 0);
    CustomBoxUi_StepInput(DPAD_DOWN, 0);
    CustomBoxUi_StepInput(DPAD_DOWN, 0);
    CustomBoxUi_StepInput(DPAD_RIGHT, 0);
    CustomBoxUi_StepInput(A_BUTTON, 0);

    EXPECT_EQ(GetBoxMonDataAt(0, 0, MON_DATA_SPECIES), SPECIES_MEWTWO);
    EXPECT_EQ(GetBoxMonDataAt(0, 1, MON_DATA_SPECIES), SPECIES_SNORLAX);
    EXPECT_EQ(GetBoxMonDataAt(0, 2, MON_DATA_SPECIES), SPECIES_BULBASAUR);
    EXPECT_EQ(CustomBattleTeams_TryGetMember(0, 0, &teamSlot), TRUE);
    EXPECT_EQ(teamSlot.boxId, 0u);
    EXPECT_EQ(teamSlot.boxPosition, 0u);

    /* Seed 5 relative-rank species out of order and track Arceus-Normal in Battle Team 0. */
    ResetBoxUiTestEnv();
    SeedPartyMon(0, SPECIES_RAICHU, 50, ITEM_NONE);
    SeedBoxMon(0, 1, SPECIES_COSMOG, 50, ITEM_NONE, TYPE_PSYCHIC, FALSE);
    SeedBoxMon(0, 4, SPECIES_MANAPHY, 50, ITEM_NONE, TYPE_WATER, FALSE);
    SeedBoxMon(0, 9, SPECIES_ARCEUS_NORMAL, 50, ITEM_NONE, TYPE_NORMAL, FALSE);
    SeedBoxMon(0, 15, SPECIES_CALYREX, 50, ITEM_NONE, TYPE_PSYCHIC, FALSE);
    SeedBoxMon(0, 22, SPECIES_GARCHOMP, 50, ITEM_NONE, TYPE_DRAGON, FALSE);
    EXPECT_EQ(CustomBattleTeams_TryRegister(0, 0, 0, 9), TRUE);

    CustomBoxUi_Init(0);
    /* Row 3 Sort: wrap 0 -> 6 (COST_ASC) -> 5 (COST_DESC) via 2x DPAD_LEFT. */
    OpenBoxSortFilter();
    CustomBoxUi_StepInput(DPAD_DOWN, 0);
    CustomBoxUi_StepInput(DPAD_DOWN, 0);
    CustomBoxUi_StepInput(DPAD_DOWN, 0);
    CustomBoxUi_StepInput(DPAD_LEFT, 0);
    CustomBoxUi_StepInput(DPAD_LEFT, 0);
    CustomBoxUi_StepInput(A_BUTTON, 0);
    CustomBoxUi_BuildPacket(&pkt);

    EXPECT_EQ(pkt.sortMode, CUSTOM_BOX_SORT_COST_DESC);
    EXPECT_EQ(GetBoxMonDataAt(0, 0, MON_DATA_SPECIES), SPECIES_ARCEUS_NORMAL);
    EXPECT_EQ(GetBoxMonDataAt(0, 1, MON_DATA_SPECIES), SPECIES_GARCHOMP);
    EXPECT_EQ(GetBoxMonDataAt(0, 2, MON_DATA_SPECIES), SPECIES_MANAPHY);
    EXPECT_EQ(GetBoxMonDataAt(0, 3, MON_DATA_SPECIES), SPECIES_CALYREX);
    EXPECT_EQ(GetBoxMonDataAt(0, 4, MON_DATA_SPECIES), SPECIES_COSMOG);
    EXPECT_EQ(GetBoxMonDataAt(0, 9, MON_DATA_SPECIES), SPECIES_NONE);
    EXPECT_EQ(CustomBattleTeams_TryGetMember(0, 0, &teamSlot), TRUE);
    EXPECT_EQ(teamSlot.boxId, 0u);
    EXPECT_EQ(teamSlot.boxPosition, 0u);

    /* Row 3 Sort: advance 5 (COST_DESC) -> 6 (COST_ASC) via DPAD_RIGHT. */
    OpenBoxSortFilter();
    CustomBoxUi_StepInput(DPAD_DOWN, 0);
    CustomBoxUi_StepInput(DPAD_DOWN, 0);
    CustomBoxUi_StepInput(DPAD_DOWN, 0);
    CustomBoxUi_StepInput(DPAD_RIGHT, 0);
    CustomBoxUi_StepInput(A_BUTTON, 0);
    CustomBoxUi_BuildPacket(&pkt);

    EXPECT_EQ(pkt.sortMode, CUSTOM_BOX_SORT_COST_ASC);
    EXPECT_EQ(GetBoxMonDataAt(0, 0, MON_DATA_SPECIES), SPECIES_COSMOG);
    EXPECT_EQ(GetBoxMonDataAt(0, 1, MON_DATA_SPECIES), SPECIES_CALYREX);
    EXPECT_EQ(GetBoxMonDataAt(0, 2, MON_DATA_SPECIES), SPECIES_MANAPHY);
    EXPECT_EQ(GetBoxMonDataAt(0, 3, MON_DATA_SPECIES), SPECIES_GARCHOMP);
    EXPECT_EQ(GetBoxMonDataAt(0, 4, MON_DATA_SPECIES), SPECIES_ARCEUS_NORMAL);
    EXPECT_EQ(CustomBattleTeams_TryGetMember(0, 0, &teamSlot), TRUE);
    EXPECT_EQ(teamSlot.boxId, 0u);
    EXPECT_EQ(teamSlot.boxPosition, 4u);

    ResetBoxUiTestEnv();
}

TEST("CustomBoxUi BST sort respects Balance Mode species base-stat overrides")
{
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;
    struct CustomMgbaBoxUiPacket pkt;

    ResetBoxUiTestEnv();
    SeedPartyMon(0, SPECIES_RAICHU, 50, ITEM_NONE);
    /* Vanilla BST: Ivysaur (405) > Ledian (390). Balance BST: Ledian (490) > Ivysaur (405). */
    SeedBoxMon(0, 0, SPECIES_LEDIAN, 50, ITEM_NONE, TYPE_BUG, FALSE);
    SeedBoxMon(0, 1, SPECIES_IVYSAUR, 50, ITEM_NONE, TYPE_GRASS, FALSE);

    CustomBoxUi_Init(0);
    /* Row 3 Sort: advance 0 (DEX_ASC) -> 3 (BST_DESC) via 3x DPAD_RIGHT. */
    OpenBoxSortFilter();
    CustomBoxUi_StepInput(DPAD_DOWN, 0);
    CustomBoxUi_StepInput(DPAD_DOWN, 0);
    CustomBoxUi_StepInput(DPAD_DOWN, 0);
    CustomBoxUi_StepInput(DPAD_RIGHT, 0);
    CustomBoxUi_StepInput(DPAD_RIGHT, 0);
    CustomBoxUi_StepInput(DPAD_RIGHT, 0);
    CustomBoxUi_StepInput(A_BUTTON, 0);
    CustomBoxUi_BuildPacket(&pkt);

    EXPECT_EQ(pkt.sortMode, CUSTOM_BOX_SORT_BST_DESC);
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_IVYSAUR), 405u);
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_LEDIAN), 390u);
    EXPECT_EQ(GetBoxMonDataAt(0, 0, MON_DATA_SPECIES), SPECIES_IVYSAUR);
    EXPECT_EQ(GetBoxMonDataAt(0, 1, MON_DATA_SPECIES), SPECIES_LEDIAN);

    /* Enable Balance stats/types -> Ledian jumps to 490 and sorts ahead of Ivysaur. */
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_BALANCE_STATS_TYPES_ON);
    OpenBoxSortFilter();
    CustomBoxUi_StepInput(DPAD_DOWN, 0);
    CustomBoxUi_StepInput(DPAD_DOWN, 0);
    CustomBoxUi_StepInput(DPAD_DOWN, 0);
    CustomBoxUi_StepInput(A_BUTTON, 0);
    CustomBoxUi_BuildPacket(&pkt);

    EXPECT_EQ(pkt.sortMode, CUSTOM_BOX_SORT_BST_DESC);
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_LEDIAN), 490u);
    EXPECT_EQ(GetBoxMonDataAt(0, 0, MON_DATA_SPECIES), SPECIES_LEDIAN);
    EXPECT_EQ(GetBoxMonDataAt(0, 1, MON_DATA_SPECIES), SPECIES_IVYSAUR);

    ResetBoxUiTestEnv();
    gSaveBlock3Ptr->custom = savedCustom;
}

TEST("CustomBoxUi filters Party and 14 PC Boxes by species rank tier and resets cleanly")
{
    struct CustomMgbaBoxUiPacket pkt;

    ResetBoxUiTestEnv();
    EXPECT_EQ(offsetof(struct CustomMgbaBoxUiPacket, filterRank), 0x1BFu);
    EXPECT_EQ(sizeof(struct CustomMgbaBoxUiPacket), 464u);

    SeedPartyMon(0, SPECIES_WISHIWASHI_SOLO, 50, ITEM_NONE);              /* Water, Macro Tier C (4) */
    SeedBoxMon(0, 0, SPECIES_COSMOG, 50, ITEM_NONE, TYPE_PSYCHIC, FALSE); /* Macro Tier F (1) */
    SeedBoxMon(0, 1, SPECIES_HEATRAN, 50, ITEM_NONE, TYPE_FIRE, FALSE);   /* Macro Tier A (6) */
    SeedBoxMon(3, 4, SPECIES_ARCEUS_NORMAL, 50, ITEM_NONE, TYPE_NORMAL, FALSE); /* Macro Tier EX (9) */

    CustomBoxUi_Init(0);

    /* Open Sort/Filter -> Row 2 (Rank) -> DPAD_LEFT wraps 0 -> 9 (EX) -> A applies. */
    OpenBoxSortFilter();
    CustomBoxUi_StepInput(DPAD_DOWN, 0);
    CustomBoxUi_StepInput(DPAD_DOWN, 0);
    CustomBoxUi_StepInput(DPAD_LEFT, 0);
    CustomBoxUi_StepInput(A_BUTTON, 0);
    CustomBoxUi_BuildPacket(&pkt);

    EXPECT_EQ(pkt.filterRank, 9u);
    EXPECT_EQ(pkt.totalMatchedMons, 1u);
    EXPECT_EQ(pkt.boxMatchMask, (u16)(1u << 3));
    EXPECT_EQ(pkt.boxMatchCount, 0u);

    /* Open Sort/Filter -> Row 2 (Rank) -> DPAD_LEFT x3 (9 -> 8 -> 7 -> 6 = A) -> A applies. */
    OpenBoxSortFilter();
    CustomBoxUi_StepInput(DPAD_DOWN, 0);
    CustomBoxUi_StepInput(DPAD_DOWN, 0);
    CustomBoxUi_StepInput(DPAD_LEFT, 0);
    CustomBoxUi_StepInput(DPAD_LEFT, 0);
    CustomBoxUi_StepInput(DPAD_LEFT, 0);
    CustomBoxUi_StepInput(A_BUTTON, 0);
    CustomBoxUi_BuildPacket(&pkt);

    EXPECT_EQ(pkt.filterRank, 6u);
    EXPECT_EQ(pkt.totalMatchedMons, 1u);
    EXPECT_EQ(pkt.boxMatchMask, (u16)(1u << 0));
    EXPECT_EQ(pkt.boxMatchCount, 1u);
    EXPECT_NE(pkt.boxCells[1].flags & CUSTOM_BOX_CELL_FLAG_FILTER_MATCH, 0u);
    EXPECT_EQ(pkt.boxCells[0].flags & CUSTOM_BOX_CELL_FLAG_FILTER_MATCH, 0u);

    /* Combine Type (Water, index 3) + Rank C (6 -> 4) -> matches Party Wishiwashi-Solo only. */
    OpenBoxSortFilter();
    CustomBoxUi_StepInput(DPAD_RIGHT, 0);
    CustomBoxUi_StepInput(DPAD_RIGHT, 0);
    CustomBoxUi_StepInput(DPAD_RIGHT, 0); /* Row 0 Type: NONE -> NORMAL -> FIRE -> WATER */
    CustomBoxUi_StepInput(DPAD_DOWN, 0);
    CustomBoxUi_StepInput(DPAD_DOWN, 0);  /* Row 2 Rank */
    CustomBoxUi_StepInput(DPAD_LEFT, 0);
    CustomBoxUi_StepInput(DPAD_LEFT, 0);  /* 6 -> 5 -> 4 (C) */
    CustomBoxUi_StepInput(A_BUTTON, 0);
    CustomBoxUi_BuildPacket(&pkt);

    EXPECT_EQ(pkt.filterType, TYPE_WATER);
    EXPECT_EQ(pkt.filterRank, 4u);
    EXPECT_EQ(pkt.totalMatchedMons, 1u);
    EXPECT_EQ(pkt.boxMatchMask, 0u);
    EXPECT_EQ(pkt.boxMatchCount, 0u);
    EXPECT_NE(pkt.partyCells[0].flags & CUSTOM_BOX_CELL_FLAG_FILTER_MATCH, 0u);

    /* Open Sort/Filter -> DPAD_UP wraps 0 -> 4 (Reset) -> A clears Type, Attr, and Rank. */
    OpenBoxSortFilter();
    CustomBoxUi_StepInput(DPAD_UP, 0);
    CustomBoxUi_StepInput(A_BUTTON, 0);
    CustomBoxUi_BuildPacket(&pkt);

    EXPECT_EQ(pkt.filterRank, 0u);
    EXPECT_EQ(pkt.filterType, 0u);
    EXPECT_EQ(pkt.filterAttr, CUSTOM_BOX_FILTER_ALL);
    EXPECT_EQ(pkt.totalMatchedMons, 4u);

    ResetBoxUiTestEnv();
}

TEST("CustomBoxUi enforces safe Release guards for last Party mon and Battle Team members")
{
    ResetBoxUiTestEnv();
    SeedPartyMon(0, SPECIES_RAICHU, 50, ITEM_NONE);
    SeedBoxMon(0, 0, SPECIES_CHARIZARD, 50, ITEM_NONE, TYPE_FIRE, FALSE);
    SeedBoxMon(0, 1, SPECIES_LAPRAS, 50, ITEM_NONE, TYPE_ICE, FALSE);
    EXPECT_EQ(CustomBattleTeams_TryRegister(0, 0, 0, 0), TRUE);

    CustomBoxUi_Init(0);
    /* Attempting to release Battle-Team-registered Charizard at Box 0 Slot 0 must fail cleanly. */
    CustomBoxUi_StepInput(A_BUTTON, 0);
    CustomBoxUi_StepInput(DPAD_UP, 0); /* Wrap 0 -> 4 (RELEASE) */
    CustomBoxUi_StepInput(A_BUTTON, 0);
    EXPECT_EQ(CustomBoxUi_GetState()->modalKind, CUSTOM_BOX_MODAL_NONE);
    EXPECT_EQ(CustomBoxUi_GetState()->statusCode, CUSTOM_BOX_STATUS_ERR);
    EXPECT_EQ(GetBoxMonDataAt(0, 0, MON_DATA_SPECIES), SPECIES_CHARIZARD);

    /* Unregistered Lapras at Box 0 Slot 1 opens Release Confirm defaulting to safe NO (0). */
    CustomBoxUi_StepInput(DPAD_RIGHT, 0);
    CustomBoxUi_StepInput(A_BUTTON, 0);
    CustomBoxUi_StepInput(DPAD_UP, 0);
    CustomBoxUi_StepInput(A_BUTTON, 0);
    EXPECT_EQ(CustomBoxUi_GetState()->modalKind, CUSTOM_BOX_MODAL_RELEASE_CONFIRM);
    EXPECT_EQ(CustomBoxUi_GetState()->modalCursor, 0u);

    /* Pressing A on default NO keeps Lapras safe. */
    CustomBoxUi_StepInput(A_BUTTON, 0);
    EXPECT_EQ(GetBoxMonDataAt(0, 1, MON_DATA_SPECIES), SPECIES_LAPRAS);

    /* Explicitly choosing YES (1) releases Lapras cleanly. */
    CustomBoxUi_StepInput(A_BUTTON, 0);
    CustomBoxUi_StepInput(DPAD_UP, 0);
    CustomBoxUi_StepInput(A_BUTTON, 0);
    CustomBoxUi_StepInput(DPAD_RIGHT, 0);
    EXPECT_EQ(CustomBoxUi_GetState()->modalCursor, 1u);
    CustomBoxUi_StepInput(A_BUTTON, 0);
    EXPECT_EQ(GetBoxMonDataAt(0, 1, MON_DATA_SPECIES), SPECIES_NONE);

    /* Last alive Party mon (Raichu) cannot be released. */
    CustomBoxUi_StepInput(DPAD_LEFT, 0);
    CustomBoxUi_StepInput(DPAD_LEFT, 0); /* Party slot 0 */
    CustomBoxUi_StepInput(A_BUTTON, 0);
    CustomBoxUi_StepInput(DPAD_UP, 0);
    CustomBoxUi_StepInput(A_BUTTON, 0);
    EXPECT_EQ(CalculatePlayerPartyCount(), 1u);
    EXPECT_EQ(CustomBoxUi_GetState()->statusCode, CUSTOM_BOX_STATUS_ERR);

    ResetBoxUiTestEnv();
}

TEST("CustomBoxUi embeds HPT3, HPT4, HPTM, HPTI Summary, and HPTK Pokedex via Option 3 buttons")
{
    struct CustomMgbaItemUiPacket itemPkt;

    ResetBoxUiTestEnv();
    SeedPartyMon(0, SPECIES_RAICHU, 50, ITEM_NONE);
    SeedBoxMon(0, 0, SPECIES_SNORLAX, 50, ITEM_NONE, TYPE_NORMAL, FALSE);
    CustomOwnedItems_GrantItem(ITEM_LEFTOVERS);

    CustomBoxUi_Init(0);
    /* Box 0 Slot 0 -> [ZL] opens embedded HPT3 -> B returns to HPTD. */
    CustomBoxUi_StepInput(0, CUSTOM_MGBA_VKEY_ZL);
    EXPECT_EQ(CustomBoxUi_IsEditingStatus(), TRUE);
    CustomBoxUi_StepInput(B_BUTTON, 0);
    EXPECT_EQ(CustomBoxUi_IsEditingStatus(), FALSE);

    /* Box 0 Slot 0 -> [ZR] opens embedded HPT4 -> B returns to HPTD. */
    CustomBoxUi_StepInput(0, CUSTOM_MGBA_VKEY_ZR);
    EXPECT_EQ(CustomBoxUi_IsEditingMoves(), TRUE);
    CustomBoxUi_StepInput(B_BUTTON, 0);
    EXPECT_EQ(CustomBoxUi_IsEditingMoves(), FALSE);

    /* Box 0 Slot 0 -> [SELECT] opens embedded HPTM (MODE_EQUIP) -> B returns to HPTD. */
    CustomBoxUi_StepInput(SELECT_BUTTON, 0);
    EXPECT_EQ(CustomBoxUi_IsEditingStatus(), TRUE);
    EXPECT_EQ(CustomStateEditorUi_IsItemPickerActive(), TRUE);
    CustomItemUi_BuildPacket(&itemPkt);
    EXPECT_EQ(itemPkt.mode, CUSTOM_MGBA_ITEM_UI_MODE_EQUIP);
    CustomBoxUi_StepInput(B_BUTTON, 0);
    EXPECT_EQ(CustomBoxUi_IsEditingStatus(), FALSE);

    /* Box 0 Slot 0 -> [X] opens inline HPTI Summary -> B closes cleanly. */
    CustomBoxUi_StepInput(0, 0);
    CustomBoxUi_StepInput(0, CUSTOM_MGBA_VKEY_X);
    EXPECT_EQ(CustomBoxUi_GetState()->viewingSummary, TRUE);
    CustomBoxUi_StepInput(B_BUTTON, 0);
    EXPECT_EQ(CustomBoxUi_GetState()->viewingSummary, FALSE);

    /* Box 0 Slot 0 -> [START] opens HPTK Pokedex -> B closes cleanly. */
    CustomBoxUi_StepInput(START_BUTTON, 0);
    EXPECT_EQ(CustomBoxUi_GetState()->viewingPokedex, TRUE);
    EXPECT_EQ(CustomPokedexUi_IsOpen(), TRUE);
    CustomBoxUi_StepInput(B_BUTTON, 0);
    EXPECT_EQ(CustomBoxUi_GetState()->viewingPokedex, FALSE);
    EXPECT_EQ(CustomPokedexUi_IsOpen(), FALSE);

    /* Party Slot 0 -> [ZL] opens embedded HPT3 -> B returns to HPTD. */
    CustomBoxUi_StepInput(DPAD_LEFT, 0);
    EXPECT_EQ(CustomBoxUi_GetState()->pane, CUSTOM_BOX_PANE_PARTY);
    CustomBoxUi_StepInput(0, CUSTOM_MGBA_VKEY_ZL);
    EXPECT_EQ(CustomBoxUi_IsEditingStatus(), TRUE);
    CustomBoxUi_StepInput(B_BUTTON, 0);
    EXPECT_EQ(CustomBoxUi_IsEditingStatus(), FALSE);

    ResetBoxUiTestEnv();
}

TEST("CustomBoxUi Assist modal supports balanced/BST Auto-Party with team sync, Kanto recall, and Sparring")
{
    struct CustomMgbaBoxUiPacket pkt;
    struct CustomBattleTeamSlot teamSlot;

    ResetBoxUiTestEnv();
    /* Seed weak party + strong diverse Box mons (including a Battle-Team registered Box mon). */
    SeedPartyMon(0, SPECIES_CATERPIE, 50, ITEM_NONE);
    SeedPartyMon(1, SPECIES_WEEDLE, 50, ITEM_NONE);
    SeedBoxMon(0, 0, SPECIES_RAICHU, 50, ITEM_NONE, TYPE_ELECTRIC, FALSE);
    SeedBoxMon(0, 1, SPECIES_CHARIZARD, 50, ITEM_NONE, TYPE_FIRE, FALSE);
    SeedBoxMon(0, 2, SPECIES_VENUSAUR, 50, ITEM_NONE, TYPE_GRASS, FALSE);
    SeedBoxMon(0, 3, SPECIES_BLASTOISE, 50, ITEM_NONE, TYPE_WATER, FALSE);
    SeedBoxMon(0, 4, SPECIES_SNORLAX, 50, ITEM_NONE, TYPE_NORMAL, FALSE);
    SeedBoxMon(0, 5, SPECIES_LAPRAS, 50, ITEM_NONE, TYPE_ICE, FALSE);
    SeedBoxMon(0, 6, SPECIES_DRAGONITE, 50, ITEM_LIFE_ORB, TYPE_DRAGON, FALSE);
    EXPECT_EQ(CustomBattleTeams_TryRegister(0, 0, 0, 0), TRUE); /* Raichu at Box 0 Slot 0 */

    CustomBoxUi_Init(0);
    /* Open Action Menu -> Assist (Option 3: START opens Pokedex). */
    OpenBoxAssist();
    CustomBoxUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.modalKind, CUSTOM_BOX_MODAL_ASSIST);
    EXPECT_EQ(pkt.assistCursor, CUSTOM_BOX_ASSIST_AUTO_BALANCED);

    /* Row 1: BST-priority Auto-Party pulls Dragonite (BST 600) into Party slot 0, filling 6 distinct mons. */
    CustomBoxUi_StepInput(DPAD_DOWN, 0);
    EXPECT_EQ(CustomBoxUi_GetState()->modalCursor, CUSTOM_BOX_ASSIST_AUTO_BST);
    CustomBoxUi_StepInput(A_BUTTON, 0);
    EXPECT_EQ(CalculatePlayerPartyCount(), 6u);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_SPECIES), SPECIES_DRAGONITE);
    /* Displaced weak mons live safely in Box 0 without losing any mon. */
    EXPECT_EQ(CustomBoxUi_GetState()->modalKind, CUSTOM_BOX_MODAL_NONE);

    /* Row 2: Kanto 6 recall brings Raichu..Lapras back into Party without duplicating any mon. */
    OpenBoxAssist();
    CustomBoxUi_StepInput(DPAD_DOWN, 0);
    CustomBoxUi_StepInput(DPAD_DOWN, 0);
    EXPECT_EQ(CustomBoxUi_GetState()->modalCursor, CUSTOM_BOX_ASSIST_KANTO_RECALL);
    CustomBoxUi_StepInput(A_BUTTON, 0);
    EXPECT_EQ(CalculatePlayerPartyCount(), 6u);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_SPECIES), SPECIES_RAICHU);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][5], MON_DATA_SPECIES), SPECIES_LAPRAS);
    /* Raichu moved out of Box 0 Slot 0 -> Battle Team ref pruned safely (no dangling pointer). */
    EXPECT_EQ(CustomBattleTeams_TryGetMember(0, 0, &teamSlot), FALSE);

    /* Row 3: Sparring toggles Singles/Doubles with Left/Right and queues pendingSparring on A. */
    OpenBoxAssist();
    CustomBoxUi_StepInput(DPAD_UP, 0); /* Wrap 0 -> 3 (Sparring) */
    EXPECT_EQ(CustomBoxUi_GetState()->modalCursor, CUSTOM_BOX_ASSIST_SPARRING);
    CustomBoxUi_StepInput(DPAD_RIGHT, 0);
    EXPECT_EQ(CustomBoxUi_GetState()->sparringFormat, CUSTOM_COLOSSEUM_FORMAT_DOUBLES);
    CustomBoxUi_StepInput(A_BUTTON, 0);
    EXPECT_EQ(CustomBoxUi_GetState()->pendingSparring, TRUE);

    /* Guard: with only 2 party mons, Sparring Singles (needs >= 3) is blocked with ERR toast. */
    ZeroPlayerPartyMons();
    SeedPartyMon(0, SPECIES_RAICHU, 50, ITEM_NONE);
    SeedPartyMon(1, SPECIES_CHARIZARD, 50, ITEM_NONE);
    CustomBoxUi_Init(0);
    OpenBoxAssist();
    CustomBoxUi_StepInput(DPAD_UP, 0);
    CustomBoxUi_StepInput(A_BUTTON, 0);
    EXPECT_EQ(CustomBoxUi_GetState()->pendingSparring, FALSE);
    EXPECT_EQ(CustomBoxUi_GetState()->statusCode, CUSTOM_BOX_STATUS_ERR);

    ResetBoxUiTestEnv();
}

#if CUSTOM_BALANCE && CUSTOM_PASSIVE_ABILITY
TEST("CustomBoxUi HPTD syncs balanceModeMask 0x00 -> 0x0F -> 0x2F -> 0x00 and focused mon parity")
{
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;
    struct CustomMgbaBoxUiPacket pkt;
    u16 vanillaParasectHp;

    ResetBoxUiTestEnv();
    EXPECT_EQ(sizeof(struct CustomMgbaBoxUiPacket), 464u);
    EXPECT_EQ(offsetof(struct CustomMgbaBoxUiPacket, balanceModeMask), 0x1C0u);
    EXPECT_EQ(offsetof(struct CustomMgbaBoxUiPacket, reserved), 0x1C1u);
    EXPECT_EQ(sizeof(pkt.reserved), 15u);

    SeedPartyMon(0, SPECIES_RAICHU, 50, ITEM_NONE);
    SeedBoxMon(0, 0, SPECIES_PARASECT, 50, ITEM_NONE, TYPE_BUG, FALSE);
    CustomBoxUi_Init(0);

    /* Default Champions ON exposes bit 6; turning Champions OFF gives clean 0x00 baseline. */
    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomBalance_SetBonusMovesEnabled(FALSE);
    CustomPassive_SetEnabled(FALSE);
    CustomBoxUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.balanceModeMask, CUSTOM_BALANCE_MODE_MASK_CHAMPIONS);
    CustomBalance_SetChampionsModeEnabled(FALSE);
    CustomBoxUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.balanceModeMask, 0x00u);
    EXPECT_EQ(pkt.focusedMon.species, SPECIES_PARASECT);
    EXPECT_EQ(pkt.focusedMon.type1, TYPE_BUG);
    EXPECT_EQ(pkt.focusedMon.type2, TYPE_GRASS);
    vanillaParasectHp = pkt.focusedMon.stats[0];

    /* Balance ON: balanceModeMask == 0x0F and Parasect reflects Bug/Ghost + buffed HP. */
    CustomBalance_SetBalanceModeEnabled(TRUE);
    CustomBoxUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.balanceModeMask, 0x0Fu);
    EXPECT_EQ(pkt.focusedMon.type1, TYPE_BUG);
    EXPECT_EQ(pkt.focusedMon.type2, TYPE_GHOST);
    EXPECT_GT(pkt.focusedMon.stats[0], vanillaParasectHp);

    /* Balance ON + Passive ON: balanceModeMask == 0x2F (including published EWRAM packet). */
    CustomPassive_SetEnabled(TRUE);
    CustomBoxUi_Publish();
    EXPECT_EQ(CustomMgbaExt_GetLastBoxUiPacket()->balanceModeMask, 0x2Fu);

    /* All OFF again: balanceModeMask == 0x00 and vanilla Parasect restored cleanly. */
    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomPassive_SetEnabled(FALSE);
    CustomBoxUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.balanceModeMask, 0x00u);
    EXPECT_EQ(pkt.focusedMon.type1, TYPE_BUG);
    EXPECT_EQ(pkt.focusedMon.type2, TYPE_GRASS);
    EXPECT_EQ(pkt.focusedMon.stats[0], vanillaParasectHp);

    ResetBoxUiTestEnv();
    gSaveBlock3Ptr->custom = savedCustom;
}
#endif // CUSTOM_BALANCE && CUSTOM_PASSIVE_ABILITY

#endif // CUSTOM_BOX_HD_UI && CUSTOM_MGBA_EXT

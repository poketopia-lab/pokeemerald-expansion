#include "global.h"
#include "item.h"
#include "pokemon.h"
#include "pokemon_storage_system.h"
#include "task.h"
#include "constants/battle.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/species.h"
#include "custom/battle_teams.h"
#include "custom/colosseum.h"
#include "custom/colosseum_ui.h"
#include "custom/item_ui.h"
#include "custom/mgba_ext.h"
#include "custom/party_picker_ui.h"
#include "custom/poketopia_home.h"
#include "custom/save_data.h"
#if CUSTOM_SUMMARY_HD_UI
#include "custom/summary_ui.h"
#endif
#include "test/test.h"

#if CUSTOM_MGBA_EXT && CUSTOM_COLOSSEUM

static void ResetPickerTestEnv(void)
{
    CustomColosseum_AbortRun();
    CustomSave_InitDefaults();
    ZeroPlayerPartyMons();
    ClearBag();
    memset(gPokemonStoragePtr, 0, sizeof(*gPokemonStoragePtr));
    ResetTasks();
}

static void SeedBoxBattleTeam(u8 teamId)
{
    static const enum Species sTeamSpecies[6] = {
        SPECIES_GARCHOMP,
        SPECIES_ROTOM_WASH,
        SPECIES_METAGROSS,
        SPECIES_TOGEKISS,
        SPECIES_VOLCARONA,
        SPECIES_WEAVILE,
    };
    u32 i;

    for (i = 0; i < 6; i++)
    {
        struct Pokemon mon;
        enum Item item = (i == 0) ? ITEM_FOCUS_SASH : ITEM_NONE;
        CreateMonWithIVs(&mon, sTeamSpecies[i], 50, 0x11111111u + i, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
        SetMonData(&mon, MON_DATA_HELD_ITEM, &item);
        SetMonMoveSlot(&mon, MOVE_PROTECT, 0);
        CalculateMonStats(&mon);
        gPokemonStoragePtr->boxes[0][i] = mon.box;
        CustomBattleTeams_TryRegister(teamId, (u8)i, 0, (u8)i);
    }
}

TEST("CustomPartyPickerUi HPTJ ABI is 464 bytes, enforces cup split, and handles first-time/SELECT FAQ")
{
    struct CustomMgbaPartyPickerPacket pkt;

    ResetPickerTestEnv();
    CustomHome_InitNewGameData();
    SeedBoxBattleTeam(2);

    EXPECT_EQ(sizeof(struct CustomMgbaPartyPickerRow), 16);
    EXPECT_EQ(sizeof(struct CustomMgbaPartyPickerMon), 12);
    EXPECT_EQ(sizeof(struct CustomMgbaPartyPickerPacket), 464);

    /* First open on Gate Doubles auto-shows mandatory FAQ popup and flags OWN_ONLY. */
    CustomPartyPickerUi_Init(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_DOUBLES,
        CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, TRUE);
    CustomPartyPickerUi_Publish();
    CustomPartyPickerUi_BuildPacket(&pkt);

    EXPECT_EQ(pkt.magic, CUSTOM_MGBA_EXT_PARTY_PICKER_MAGIC);
    EXPECT_EQ(pkt.version, CUSTOM_MGBA_EXT_ABI_VERSION);
    EXPECT_EQ(pkt.screenId, CUSTOM_MGBA_CMD_PARTY_PICKER_V1);
    EXPECT_EQ(pkt.category, CUSTOM_COLOSSEUM_ENTRY_PARTY);
    EXPECT_EQ(pkt.rowCount, 1u);
    EXPECT_EQ(pkt.partyMonCount, 6u);
    EXPECT_EQ(pkt.teamConfiguredCount, 1u);
    EXPECT_EQ(pkt.rentalUsableCount, 4u); /* Standard-policy unlocked rentals (#1, #2, #3, #7) are usable on Gate */
    EXPECT_EQ(pkt.focusedValid, 1u);
    EXPECT_EQ(pkt.focusedMonCount, 6u);
    EXPECT_EQ(pkt.rows[0].species[0], SPECIES_RAICHU);
    EXPECT_NE(pkt.rows[0].rowFlags & CUSTOM_MGBA_PICKER_ROW_FLAG_EQUIPPED, 0u);
    EXPECT_EQ(pkt.flags & CUSTOM_MGBA_PICKER_FLAG_OWN_ONLY, 0u);
    EXPECT_NE(pkt.flags & CUSTOM_MGBA_PICKER_FLAG_FAQ_OPEN, 0u);
    EXPECT_NE(pkt.flags & CUSTOM_MGBA_PICKER_FLAG_FAQ_FIRST, 0u);
    EXPECT_NE(pkt.flags & CUSTOM_MGBA_PICKER_FLAG_CAN_INSPECT, 0u);
    EXPECT_NE(pkt.flags & CUSTOM_MGBA_PICKER_FLAG_CAN_EDIT, 0u);

    /* While FAQ is open, R_BUTTON is ignored; [A] dismisses FAQ and persists PARTY_GUIDE_SEEN. */
    EXPECT_EQ(CustomPartyPickerUi_StepInput(R_BUTTON, 0), CUSTOM_PARTY_PICKER_ACTION_STAY);
    EXPECT_EQ(CustomPartyPickerUi_GetState()->category, CUSTOM_COLOSSEUM_ENTRY_PARTY);
    EXPECT_EQ(CustomPartyPickerUi_StepInput(A_BUTTON, 0), CUSTOM_PARTY_PICKER_ACTION_STAY);
    EXPECT_EQ(CustomPartyPickerUi_GetState()->faqOpen, FALSE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_PARTY_GUIDE_SEEN), TRUE);

    /* Non-Factory cups cycle cleanly across all 3 tabs: Party (0) -> Battle Team (1) -> Rental (2) -> Party (0). */
    EXPECT_EQ(CustomPartyPickerUi_StepInput(R_BUTTON, 0), CUSTOM_PARTY_PICKER_ACTION_STAY);
    CustomPartyPickerUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.category, CUSTOM_COLOSSEUM_ENTRY_BATTLE_TEAM);
    EXPECT_EQ(pkt.rowCount, 6u);
    EXPECT_EQ(pkt.rows[0].monCount, 0u);
    EXPECT_NE(pkt.rows[0].rowFlags & CUSTOM_MGBA_PICKER_ROW_FLAG_EMPTY, 0u);
    EXPECT_EQ(pkt.rows[2].monCount, 6u);
    EXPECT_EQ(pkt.rows[2].species[0], SPECIES_GARCHOMP);
    EXPECT_NE(pkt.rows[2].rowFlags & CUSTOM_MGBA_PICKER_ROW_FLAG_VALID, 0u);

    /* R_BUTTON advances to Rental tab where Standard rentals are valid and GS/Unlimited rentals are flagged INELIGIBLE. */
    EXPECT_EQ(CustomPartyPickerUi_StepInput(R_BUTTON, 0), CUSTOM_PARTY_PICKER_ACTION_STAY);
    CustomPartyPickerUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.category, CUSTOM_COLOSSEUM_ENTRY_RENTAL);
    EXPECT_NE(pkt.rows[0].rowFlags & CUSTOM_MGBA_PICKER_ROW_FLAG_VALID, 0u);
    EXPECT_NE(pkt.rows[4].rowFlags & CUSTOM_MGBA_PICKER_ROW_FLAG_INELIGIBLE, 0u);

    /* Another R_BUTTON wraps back to Party (0). */
    EXPECT_EQ(CustomPartyPickerUi_StepInput(R_BUTTON, 0), CUSTOM_PARTY_PICKER_ACTION_STAY);
    EXPECT_EQ(CustomPartyPickerUi_GetState()->category, CUSTOM_COLOSSEUM_ENTRY_PARTY);

    /* [SELECT] opens on-demand FAQ (firstTime == FALSE), [SELECT] again closes it. */
    EXPECT_EQ(CustomPartyPickerUi_StepInput(SELECT_BUTTON, 0), CUSTOM_PARTY_PICKER_ACTION_STAY);
    CustomPartyPickerUi_BuildPacket(&pkt);
    EXPECT_NE(pkt.flags & CUSTOM_MGBA_PICKER_FLAG_FAQ_OPEN, 0u);
    EXPECT_EQ(pkt.flags & CUSTOM_MGBA_PICKER_FLAG_FAQ_FIRST, 0u);
    EXPECT_EQ(CustomPartyPickerUi_StepInput(SELECT_BUTTON, 0), CUSTOM_PARTY_PICKER_ACTION_STAY);
    EXPECT_EQ(CustomPartyPickerUi_GetState()->faqOpen, FALSE);
    EXPECT_EQ(CustomMgbaExt_GetLastPartyPickerPacket()->screenId, CUSTOM_MGBA_CMD_PARTY_PICKER_V1);

    ResetPickerTestEnv();
}

TEST("CustomPartyPickerUi locks Factory to all-tier Rentals, rejects locked rentals, and jumps to BP Shop")
{
    struct CustomMgbaPartyPickerPacket pkt;
    u8 src = 0;
    u8 idx = 0;
    u8 shop = 0xFFu;

    ResetPickerTestEnv();
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_PARTY_GUIDE_SEEN);

    /* Factory is rentalOnly: forces Rental tab, exposes all 6 unlocked rentals across Standard/GS tiers (0 ineligible). */
    CustomPartyPickerUi_Init(CUSTOM_COLOSSEUM_FACTORY, CUSTOM_COLOSSEUM_FORMAT_DOUBLES,
        CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, TRUE);
    CustomPartyPickerUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.category, CUSTOM_COLOSSEUM_ENTRY_RENTAL);
    EXPECT_EQ(pkt.rowCount, 8u);
    EXPECT_EQ(pkt.rentalUsableCount, 6u); /* #1, #2, #3, #5(GS), #7, #8(GS) all playable on Factory! */
    EXPECT_NE(pkt.flags & CUSTOM_MGBA_PICKER_FLAG_RENTAL_ONLY, 0u);
    EXPECT_EQ(pkt.flags & CUSTOM_MGBA_PICKER_FLAG_FAQ_OPEN, 0u); /* Already seen -> no auto-open */
    EXPECT_NE(pkt.rows[4].rowFlags & CUSTOM_MGBA_PICKER_ROW_FLAG_VALID, 0u); /* GS #5 eligible! */
    EXPECT_EQ(pkt.rows[4].rowFlags & CUSTOM_MGBA_PICKER_ROW_FLAG_INELIGIBLE, 0u);
    EXPECT_NE(pkt.conceptUtf8[0], 0u);

    /* Attempting L_BUTTON stays on Rental tab. */
    EXPECT_EQ(CustomPartyPickerUi_StepInput(L_BUTTON, 0), CUSTOM_PARTY_PICKER_ACTION_STAY);
    EXPECT_EQ(CustomPartyPickerUi_GetState()->category, CUSTOM_COLOSSEUM_ENTRY_RENTAL);

    /* Move down 3 rows to Rental #3 (Hyper Offense, locked 20 BP): [A] rejects, [X] inspects, [Y] jumps Shop. */
    EXPECT_EQ(CustomPartyPickerUi_StepInput(DPAD_DOWN, 0), CUSTOM_PARTY_PICKER_ACTION_STAY);
    EXPECT_EQ(CustomPartyPickerUi_StepInput(DPAD_DOWN, 0), CUSTOM_PARTY_PICKER_ACTION_STAY);
    EXPECT_EQ(CustomPartyPickerUi_StepInput(DPAD_DOWN, 0), CUSTOM_PARTY_PICKER_ACTION_STAY);
    EXPECT_EQ(CustomPartyPickerUi_GetState()->listCursor, 3u);
    EXPECT_EQ(CustomPartyPickerUi_StepInput(A_BUTTON, 0), CUSTOM_PARTY_PICKER_ACTION_STAY);
    EXPECT_EQ(CustomPartyPickerUi_StepInput(0, CUSTOM_MGBA_VKEY_X), CUSTOM_PARTY_PICKER_ACTION_INSPECT);
    EXPECT_EQ(CustomPartyPickerUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), CUSTOM_PARTY_PICKER_ACTION_JUMP_SHOP);
    CustomPartyPickerUi_GetSelection(&src, &idx, &shop);
    EXPECT_EQ(src, CUSTOM_COLOSSEUM_ENTRY_RENTAL);
    EXPECT_EQ(idx, 3u);
    EXPECT_EQ(shop, 0u);

    ResetPickerTestEnv();
}

TEST("CustomColosseumUi integrates HPTJ picker, inline HPTI inspect, cup-split memory, and HPT2 round-trips")
{
    ResetPickerTestEnv();
    CustomHome_InitNewGameData();
    CustomColosseum_SetSandboxUnlocked(TRUE);
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_PARTY_GUIDE_SEEN);
    SeedBoxBattleTeam(2);

    /* Start on Cups tab (Gate), open HPTJ via [Y], navigate to BT3 (index 2), inspect via [X], confirm via [A]. */
    CustomColosseumUi_Init();
    EXPECT_EQ(CustomColosseumUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->inPartyPicker, TRUE);

    /* Switch to BattleTeam tab: auto-focuses lastViewedTeam (index 2 = BT3) set by TryRegister! */
    EXPECT_EQ(CustomColosseumUi_StepInput(R_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomPartyPickerUi_GetState()->category, CUSTOM_COLOSSEUM_ENTRY_BATTLE_TEAM);
    EXPECT_EQ(CustomPartyPickerUi_GetState()->listCursor, 2u);

#if CUSTOM_SUMMARY_HD_UI
    /* [X] opens inline HPTI on Garchomp without dropping HPTJ; [B] returns cleanly to HPTJ. */
    EXPECT_EQ(CustomColosseumUi_StepInput(0, CUSTOM_MGBA_VKEY_X), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->inSummaryInspect, TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->inPartyPicker, TRUE);
    EXPECT_EQ(CustomMgbaExt_GetLastSummaryPacket()->species, SPECIES_GARCHOMP);
    EXPECT_EQ(CustomColosseumUi_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->inSummaryInspect, FALSE);
    EXPECT_EQ(CustomColosseumUi_GetState()->inPartyPicker, TRUE);
    EXPECT_EQ(CustomMgbaExt_GetLastPartyPickerPacket()->screenId, CUSTOM_MGBA_CMD_PARTY_PICKER_V1);
#endif

    /* [A] confirms BT3 and updates HPT7 active entry. */
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->inPartyPicker, FALSE);
    EXPECT_EQ(CustomColosseumUi_GetState()->entrySource, CUSTOM_COLOSSEUM_ENTRY_BATTLE_TEAM);
    EXPECT_EQ(CustomColosseumUi_GetState()->entryIndex, 2u);
    EXPECT_EQ(CustomColosseumUi_GetState()->entryValid, 1u);

    /* Moving Tab 0 cursor down to Factory switches seamlessly to Rental; moving back to Gate restores BT3! */
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_DOWN, 0), TRUE); /* Sunset */
    EXPECT_EQ(CustomColosseumUi_GetState()->entrySource, CUSTOM_COLOSSEUM_ENTRY_BATTLE_TEAM);
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_DOWN, 0), TRUE); /* Factory */
    EXPECT_EQ(CustomColosseumUi_GetState()->entrySource, CUSTOM_COLOSSEUM_ENTRY_RENTAL);
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_UP, 0), TRUE); /* Sunset */
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_UP, 0), TRUE); /* Gate */
    EXPECT_EQ(CustomColosseumUi_GetState()->entrySource, CUSTOM_COLOSSEUM_ENTRY_BATTLE_TEAM);
    EXPECT_EQ(CustomColosseumUi_GetState()->entryIndex, 2u);

    /* Enter Setup: lands on ROW_START because entryValid==1; [A] on Format toggles Format without jumping to Start. */
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->activeTab, CUSTOM_MGBA_COLOSSEUM_TAB_SETUP);
    EXPECT_EQ(CustomColosseumUi_GetState()->setupCursor, CUSTOM_COLOSSEUM_SETUP_ROW_START);
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_DOWN, 0), TRUE); /* Wrap to Row 0 (Format) */
    EXPECT_EQ(CustomColosseumUi_GetState()->setupCursor, CUSTOM_COLOSSEUM_SETUP_ROW_FORMAT);
    {
        u8 prevFmt = CustomColosseumUi_GetState()->selectedFormat;
        EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
        EXPECT_EQ(CustomColosseumUi_GetState()->selectedFormat, prevFmt ^ 1u);
        EXPECT_EQ(CustomColosseumUi_GetState()->setupCursor, CUSTOM_COLOSSEUM_SETUP_ROW_FORMAT);
    }

    /* Quick-cycle on Gate Row 4 (Party) cycles eligible entries: BT3 -> Standard Rental #1 -> ... -> Party. */
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_DOWN, 0), TRUE); /* Row 1: Rank */
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_DOWN, 0), TRUE); /* Row 2: Sheet */
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_DOWN, 0), TRUE); /* Row 3: Match */
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_DOWN, 0), TRUE); /* Row 4: Party */
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_RIGHT, 0), TRUE); /* BT3 -> Rental #1 */
    EXPECT_EQ(CustomColosseumUi_GetState()->entrySource, CUSTOM_COLOSSEUM_ENTRY_RENTAL);
    EXPECT_EQ(CustomColosseumUi_GetState()->entryValid, 1u);
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_LEFT, 0), TRUE); /* Rental #1 -> BT3 */
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_LEFT, 0), TRUE); /* BT3 -> Party */
    EXPECT_EQ(CustomColosseumUi_GetState()->entrySource, CUSTOM_COLOSSEUM_ENTRY_PARTY);
    EXPECT_EQ(CustomColosseumUi_GetState()->entryValid, 1u);

    /* [A] on Row 2 opens HPTJ; [R] to BattleTeam tab + [Y] requests HPT2 jump when fromHomeHub. */
    CustomColosseumUi_StartFromHome(CUSTOM_MGBA_COLOSSEUM_TAB_SETUP);
    EXPECT_EQ(CustomColosseumUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->inPartyPicker, TRUE);
    /* Move from Party (0) -> BattleTeam (1, auto-focused on BT3 = index 2) -> [Y] -> EXIT_TO_TEAM_EDITOR(2). */
    EXPECT_EQ(CustomColosseumUi_StepInput(R_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomPartyPickerUi_GetState()->listCursor, 2u);
    EXPECT_EQ(CustomColosseumUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), FALSE);
    EXPECT_EQ(CustomColosseumUi_GetState()->exitAction, CUSTOM_COLOSSEUM_EXIT_TO_TEAM_EDITOR);
    EXPECT_EQ(CustomColosseumUi_GetState()->exitTeamId, 2u);

    /* Re-initializing HPT7 restores the preserved BT3 selection cleanly! */
    CustomColosseumUi_InitOnTab(CUSTOM_MGBA_COLOSSEUM_TAB_SETUP);
    EXPECT_EQ(CustomColosseumUi_GetState()->entrySource, CUSTOM_COLOSSEUM_ENTRY_BATTLE_TEAM);
    EXPECT_EQ(CustomColosseumUi_GetState()->entryIndex, 2u);

    ResetPickerTestEnv();
}

TEST("CustomColosseumUi HPTJ [Y] BP Shop jump opens HPTM on rental, confirms purchase, and returns to HPTJ on B")
{
    struct CustomMgbaItemUiPacket itemPkt;

    ResetPickerTestEnv();
    CustomColosseum_AddBp(40);
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_PARTY_GUIDE_SEEN);

    /* Open Colosseum on Factory Setup and launch HPTJ Rental picker via [Y]. */
    CustomColosseumUi_Init();
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_DOWN, 0), TRUE); /* Sunset */
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_DOWN, 0), TRUE); /* Factory */
    EXPECT_EQ(CustomColosseumUi_GetState()->selectedCup, CUSTOM_COLOSSEUM_FACTORY);
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);  /* Enter Setup */
    EXPECT_EQ(CustomColosseumUi_GetState()->activeTab, CUSTOM_MGBA_COLOSSEUM_TAB_SETUP);
    EXPECT_EQ(CustomColosseumUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->inPartyPicker, TRUE);
    EXPECT_EQ(CustomPartyPickerUi_GetState()->category, CUSTOM_COLOSSEUM_ENTRY_RENTAL);

    /* Focus locked Rental #3 (index 3, shop item 0, 30 BP) and press [Y] to jump to BP Shop. */
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_DOWN, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_DOWN, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_DOWN, 0), TRUE);
    EXPECT_EQ(CustomPartyPickerUi_GetState()->listCursor, 3u);
    EXPECT_EQ(CustomColosseumUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);

    EXPECT_EQ(CustomColosseumUi_GetState()->inPartyPicker, FALSE);
    EXPECT_EQ(CustomColosseumUi_GetState()->activeTab, CUSTOM_MGBA_COLOSSEUM_TAB_SHOP);
    EXPECT_EQ(CustomColosseumUi_GetState()->inItemShop, TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->shopCursor, 0u);
    EXPECT_EQ(CustomColosseumUi_GetState()->shopReturnToPicker, TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->shopReturnTab, CUSTOM_MGBA_COLOSSEUM_TAB_SETUP);
    EXPECT_EQ(CustomItemUi_GetState()->category, CUSTOM_ITEM_UI_SHOP_CAT_SPECIAL);
    EXPECT_EQ(CustomItemUi_GetState()->cursor, 0u);
    EXPECT_EQ(CustomItemUi_GetState()->returnToPicker, TRUE);
    CustomItemUi_BuildPacket(&itemPkt);
    EXPECT_EQ(itemPkt.magic, CUSTOM_MGBA_EXT_ITEM_UI_MAGIC);
    EXPECT_NE(itemPkt.uiFlags & CUSTOM_MGBA_ITEM_UI_FLAG_RETURN_TO_PICKER, 0u);
    EXPECT_NE(itemPkt.rows[0].flags & CUSTOM_MGBA_ITEM_ROW_FLAG_NON_ITEM, 0u);
    EXPECT_EQ(itemPkt.rows[0].itemOrShopId, 0u);
    EXPECT_EQ(itemPkt.rows[0].costBp, 30u);

    /* Purchase Rental #3 via HPTM confirmation modal (30 BP -> 10 BP remaining) and press [B] to return to HPTJ. */
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomItemUi_GetState()->confirmOpen, TRUE);
    EXPECT_EQ(CustomItemUi_GetState()->confirmYes, FALSE);
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_RIGHT, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseum_GetBp(), 10u);
    EXPECT_EQ(CustomColosseum_IsRentalUnlocked(3u), TRUE);

    EXPECT_EQ(CustomColosseumUi_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->inItemShop, FALSE);
    EXPECT_EQ(CustomColosseumUi_GetState()->shopReturnToPicker, FALSE);
    EXPECT_EQ(CustomColosseumUi_GetState()->inPartyPicker, TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->activeTab, CUSTOM_MGBA_COLOSSEUM_TAB_SETUP);
    EXPECT_EQ(CustomPartyPickerUi_GetState()->active, TRUE);
    EXPECT_EQ(CustomPartyPickerUi_GetState()->listCursor, 3u);
    EXPECT_EQ(CustomPartyPickerUi_GetState()->focusedValid, 1u);
    EXPECT_EQ(CustomPartyPickerUi_GetState()->shopJumpCursor, CUSTOM_PARTY_PICKER_SHOP_NONE);
    EXPECT_EQ(CustomMgbaExt_GetLastPartyPickerPacket()->screenId, CUSTOM_MGBA_CMD_PARTY_PICKER_V1);

    /* Confirming Rental #3 returns cleanly to Setup with Rental #3 equipped. */
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->inPartyPicker, FALSE);
    EXPECT_EQ(CustomColosseumUi_GetState()->activeTab, CUSTOM_MGBA_COLOSSEUM_TAB_SETUP);
    EXPECT_EQ(CustomColosseumUi_GetState()->entrySource, CUSTOM_COLOSSEUM_ENTRY_RENTAL);
    EXPECT_EQ(CustomColosseumUi_GetState()->entryIndex, 3u);
    EXPECT_EQ(CustomColosseumUi_GetState()->entryValid, 1u);

    /* Cancelling from an HPTJ [Y] shop jump launched from Cups returns to HPTJ and then Cups. */
    EXPECT_EQ(CustomColosseumUi_StepInput(B_BUTTON, 0), TRUE); /* Setup -> Cups */
    EXPECT_EQ(CustomColosseumUi_GetState()->activeTab, CUSTOM_MGBA_COLOSSEUM_TAB_CUPS);
    EXPECT_EQ(CustomColosseumUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE); /* Open HPTJ at Rental #3 */
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_DOWN, 0), TRUE); /* #4 */
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_DOWN, 0), TRUE); /* #5 (locked, 50 BP, shop item 1) */
    EXPECT_EQ(CustomPartyPickerUi_GetState()->listCursor, 5u);
    EXPECT_EQ(CustomColosseumUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->shopCursor, 1u);
    EXPECT_EQ(CustomItemUi_GetState()->cursor, 1u);
    EXPECT_EQ(CustomColosseumUi_GetState()->shopReturnTab, CUSTOM_MGBA_COLOSSEUM_TAB_CUPS);
    EXPECT_EQ(CustomColosseumUi_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->inPartyPicker, TRUE);
    EXPECT_EQ(CustomPartyPickerUi_GetState()->listCursor, 5u);
    EXPECT_EQ(CustomPartyPickerUi_GetState()->focusedValid, 0u);
    EXPECT_EQ(CustomColosseumUi_StepInput(B_BUTTON, 0), TRUE); /* Close HPTJ -> back to Cups */
    EXPECT_EQ(CustomColosseumUi_GetState()->inPartyPicker, FALSE);
    EXPECT_EQ(CustomColosseumUi_GetState()->activeTab, CUSTOM_MGBA_COLOSSEUM_TAB_CUPS);

    ResetPickerTestEnv();
}

TEST("CustomPartyPickerUi HPTJ serializes multi-slot NG masks and duplicate groups cleanly")
{
    struct CustomMgbaPartyPickerPacket pkt;
    u16 itemLeftovers = ITEM_LEFTOVERS;
    u16 itemChoiceScarf = ITEM_CHOICE_SCARF;

    ResetPickerTestEnv();
    CreateMonWithIVs(&gParties[B_TRAINER_PLAYER][0], SPECIES_GARCHOMP, 50, 0x11111111u, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
    CreateMonWithIVs(&gParties[B_TRAINER_PLAYER][1], SPECIES_DRAGONITE, 50, 0x11111112u, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
    CreateMonWithIVs(&gParties[B_TRAINER_PLAYER][2], SPECIES_ZAPDOS, 50, 0x11111113u, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
    CreateMonWithIVs(&gParties[B_TRAINER_PLAYER][3], SPECIES_TYRANITAR, 50, 0x11111114u, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
    SetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_HELD_ITEM, &itemLeftovers);
    SetMonData(&gParties[B_TRAINER_PLAYER][2], MON_DATA_HELD_ITEM, &itemLeftovers);
    SetMonData(&gParties[B_TRAINER_PLAYER][1], MON_DATA_HELD_ITEM, &itemChoiceScarf);
    SetMonData(&gParties[B_TRAINER_PLAYER][3], MON_DATA_HELD_ITEM, &itemChoiceScarf);

    CustomPartyPickerUi_Init(
        CUSTOM_COLOSSEUM_GATE,
        CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_ENTRY_PARTY,
        0,
        TRUE);
    CustomPartyPickerUi_BuildPacket(&pkt);

    EXPECT_EQ(pkt.focusedValid, 0u);
    EXPECT_EQ(pkt.focusedViolation, CUSTOM_RULE_ERR_DUPLICATE_ITEM);
    EXPECT_EQ(pkt.focusedNgIssueCount, 2u);
    EXPECT_EQ(pkt.focusedSlotNgMask[0], CUSTOM_SLOT_NG_DUPLICATE_ITEM);
    EXPECT_EQ(pkt.focusedSlotNgMask[1], CUSTOM_SLOT_NG_DUPLICATE_ITEM);
    EXPECT_EQ(pkt.focusedSlotNgMask[2], CUSTOM_SLOT_NG_DUPLICATE_ITEM);
    EXPECT_EQ(pkt.focusedSlotNgMask[3], CUSTOM_SLOT_NG_DUPLICATE_ITEM);
    EXPECT_EQ(pkt.focusedSlotDupGroup[0] & CUSTOM_DUP_GROUP_ITEM_MASK, 1u);
    EXPECT_EQ(pkt.focusedSlotDupGroup[2] & CUSTOM_DUP_GROUP_ITEM_MASK, 1u);
    EXPECT_EQ(pkt.focusedSlotDupGroup[1] & CUSTOM_DUP_GROUP_ITEM_MASK, 2u);
    EXPECT_EQ(pkt.focusedSlotDupGroup[3] & CUSTOM_DUP_GROUP_ITEM_MASK, 2u);

    ResetPickerTestEnv();
}

#endif // CUSTOM_MGBA_EXT && CUSTOM_COLOSSEUM

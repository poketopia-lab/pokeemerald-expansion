#include "global.h"
#include "item.h"
#include "constants/battle.h"
#include "custom/colosseum.h"
#include "custom/colosseum_ui.h"
#include "custom/mgba_ext.h"
#include "custom/owned_items.h"
#include "custom/save_data.h"
#include "test/test.h"

static void ResetColosseumUiTestEnv(void)
{
    CustomColosseum_AbortRun();
    CustomSave_InitDefaults();
    ZeroPlayerPartyMons();
    ClearBag();
}

TEST("CustomColosseumUi HPT7 packet ABI is 464 bytes and serializes Lobby state cleanly")
{
    struct CustomMgbaColosseumPacket pkt;

    ResetColosseumUiTestEnv();
    EXPECT_EQ(sizeof(struct CustomMgbaColosseumCupView), 12);
    EXPECT_EQ(sizeof(struct CustomMgbaColosseumMonSlot), 4);
    EXPECT_EQ(sizeof(struct CustomMgbaColosseumPacket), 464);

    CustomColosseumUi_Init();
    CustomColosseumUi_Publish();
    CustomColosseumUi_BuildPacket(&pkt);

    EXPECT_EQ(pkt.magic, CUSTOM_MGBA_EXT_COLOSSEUM_MAGIC);
    EXPECT_EQ(pkt.version, CUSTOM_MGBA_EXT_ABI_VERSION);
    EXPECT_EQ(pkt.screenId, CUSTOM_MGBA_CMD_COLOSSEUM_V1);
    EXPECT_EQ(pkt.screenMode, CUSTOM_MGBA_COLOSSEUM_MODE_LOBBY);
    EXPECT_EQ(pkt.activeTab, CUSTOM_MGBA_COLOSSEUM_TAB_CUPS);
    EXPECT_EQ(pkt.selectedCup, CUSTOM_COLOSSEUM_GATE);
    EXPECT_EQ(pkt.cups[CUSTOM_COLOSSEUM_GATE].unlocked, 1);
    EXPECT_EQ(pkt.cups[CUSTOM_COLOSSEUM_CASTLE].unlocked, 0);
    EXPECT_EQ(pkt.cups[CUSTOM_COLOSSEUM_STARVIEW].unlocked, 0);
    EXPECT_EQ(pkt.oppPreviewCount, PARTY_SIZE);
    EXPECT_EQ(pkt.opponentIsLeader, 1);

    EXPECT_EQ(CustomMgbaExt_GetLastColosseumPacket()->magic, CUSTOM_MGBA_EXT_COLOSSEUM_MAGIC);
    EXPECT_EQ(CustomMgbaExt_GetLastColosseumPacket()->screenId, CUSTOM_MGBA_CMD_COLOSSEUM_V1);

    ResetColosseumUiTestEnv();
}

TEST("CustomColosseumUi navigates Lobby tabs, Setup options, BP Exchange, and exits via B")
{
    struct CustomMgbaColosseumPacket pkt;

    ResetColosseumUiTestEnv();
    CustomColosseum_AddBp(60);
    CustomColosseumUi_Init();

    /* Select Rental source via Tab 1 (Setup) and cycle Rental index */
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->activeTab, CUSTOM_MGBA_COLOSSEUM_TAB_SETUP);
    EXPECT_EQ(CustomColosseumUi_GetState()->setupCursor, CUSTOM_COLOSSEUM_SETUP_ROW_START);

    /* Move to Source row (2) and switch to Rental (2) */
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_UP, 0), TRUE); /* row 3 */
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_UP, 0), TRUE); /* row 2 */
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_LEFT, 0), TRUE); /* 0 -> 2 (Rental) */
    EXPECT_EQ(CustomColosseumUi_GetState()->entrySource, CUSTOM_COLOSSEUM_ENTRY_RENTAL);
    EXPECT_EQ(CustomColosseumUi_GetState()->entryValid, 1);
    EXPECT_EQ(CustomColosseumUi_GetState()->previewCount, PARTY_SIZE);

    /* R -> Tab 2 (BP Shop), purchase Choice Pack (item 0, 15 BP) and Castle Pass (item 7, 25 BP) */
    EXPECT_EQ(CustomColosseumUi_StepInput(R_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->activeTab, CUSTOM_MGBA_COLOSSEUM_TAB_SHOP);
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseum_GetBp(), 45);
    EXPECT_EQ(CustomOwnedItems_HasItem(ITEM_CHOICE_BAND), TRUE);

    /* Jump to shop item 7 (2x UP from 0 -> 8 -> 7) and buy Castle Pass */
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_UP, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_UP, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->shopCursor, 7);
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseum_GetBp(), 20);
    EXPECT_EQ(CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_CASTLE), TRUE);

    /* R -> Tab 3 (Records), B -> Tab 0 (Cups), B -> Exit (returns FALSE) */
    EXPECT_EQ(CustomColosseumUi_StepInput(R_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->activeTab, CUSTOM_MGBA_COLOSSEUM_TAB_RECORDS);
    CustomColosseumUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.battlePoints, 20);
    EXPECT_EQ(pkt.cups[CUSTOM_COLOSSEUM_CASTLE].unlocked, 1);
    EXPECT((pkt.shopPurchasedMask & (1u << 0)) != 0);
    EXPECT((pkt.shopPurchasedMask & (1u << 7)) != 0);

    EXPECT_EQ(CustomColosseumUi_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->activeTab, CUSTOM_MGBA_COLOSSEUM_TAB_CUPS);
    EXPECT_EQ(CustomColosseumUi_StepInput(B_BUTTON, 0), FALSE);
    EXPECT_EQ(CustomColosseumUi_GetState()->active, FALSE);

    ResetColosseumUiTestEnv();
}

TEST("CustomColosseumUi drives full 7-battle loop to Result screen with milestone unlocks and 2-step retire")
{
    struct CustomMgbaColosseumPacket pkt;
    u32 round;

    ResetColosseumUiTestEnv();
    CustomColosseumUi_Init();

    /* Enter Setup, pick Rental 0, press START to launch Gate Colosseum 7-battle run */
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_UP, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_UP, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_LEFT, 0), TRUE); /* Entry = Rental */
    EXPECT_EQ(CustomColosseumUi_StepInput(START_BUTTON, 0), TRUE);

    EXPECT_EQ(CustomColosseumUi_GetState()->screenMode, CUSTOM_MGBA_COLOSSEUM_MODE_INTERMISSION);
    EXPECT_EQ(CustomColosseum_GetRunState()->battleIndex, 0);

    /* Verify 2-step retire cancel on Battle 1 */
    EXPECT_EQ(CustomColosseumUi_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->retireConfirm, TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->retireConfirm, FALSE);
    EXPECT_EQ(CustomColosseumUi_GetState()->screenMode, CUSTOM_MGBA_COLOSSEUM_MODE_INTERMISSION);

    /* Play through all 7 rounds via A (pendingBattlePreview) + OnBattleFinished(WON) */
    for (round = 0; round < CUSTOM_COLOSSEUM_BATTLES_PER_CUP; round++)
    {
        CustomColosseumUi_BuildPacket(&pkt);
        EXPECT_EQ(pkt.screenMode, CUSTOM_MGBA_COLOSSEUM_MODE_INTERMISSION);
        EXPECT_EQ(pkt.battleIndex, round);
        EXPECT_EQ(pkt.opponentIsLeader, (round == CUSTOM_COLOSSEUM_LEADER_BATTLE_INDEX) ? 1 : 0);

        EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
        EXPECT_EQ(CustomColosseumUi_GetState()->pendingBattlePreview, TRUE);
        CustomColosseumUi_OnBattleFinished(B_OUTCOME_WON);
    }

    /* Result screen celebrates 7/7 clear + Master Rank & Castle newly unlocked */
    CustomColosseumUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.screenMode, CUSTOM_MGBA_COLOSSEUM_MODE_RESULT);
    EXPECT_EQ(pkt.runCleared, 1);
    EXPECT_EQ(pkt.battlesWonInRun, 7);
    EXPECT_EQ(pkt.bpEarnedInRun, 34);
    EXPECT((pkt.newlyUnlockedMask & CUSTOM_MGBA_COLOSSEUM_NEW_MASTER) != 0);
    EXPECT((pkt.newlyUnlockedMask & CUSTOM_MGBA_COLOSSEUM_NEW_CASTLE) != 0);

    /* A returns to Lobby with updated clear badge */
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->screenMode, CUSTOM_MGBA_COLOSSEUM_MODE_LOBBY);

    /* Start another run and confirm 2-step retire (B -> B) ends cleanly on Result screen */
    EXPECT_EQ(CustomColosseumUi_StepInput(START_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->screenMode, CUSTOM_MGBA_COLOSSEUM_MODE_INTERMISSION);
    EXPECT_EQ(CustomColosseumUi_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->screenMode, CUSTOM_MGBA_COLOSSEUM_MODE_RESULT);
    EXPECT_EQ(CustomColosseum_GetRunState()->runFailed, TRUE);
    EXPECT_EQ(CustomColosseum_GetBp(), 34);

    ResetColosseumUiTestEnv();
}

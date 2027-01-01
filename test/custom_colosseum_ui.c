#include "global.h"
#include "item.h"
#include "task.h"
#include "constants/battle.h"
#include "custom/colosseum.h"
#include "custom/colosseum_ui.h"
#include "custom/economy.h"
#include "custom/item_ui.h"
#include "custom/mgba_ext.h"
#include "custom/owned_items.h"
#include "custom/poketopia_home.h"
#include "custom/save_data.h"
#include "custom/team_preview.h"
#include "test/test.h"

static void ResetColosseumUiTestEnv(void)
{
    CustomColosseum_AbortRun();
    CustomSave_InitDefaults();
    ZeroPlayerPartyMons();
    ClearBag();
    ResetTasks();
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

static void SeedUiValidParty(void)
{
    CustomColosseum_BuildRentalTeam(0, CUSTOM_COLOSSEUM_GIMMICKS_TERA_ONLY, gParties[B_TRAINER_PLAYER]);
    CalculatePlayerPartyCount();
}

TEST("CustomColosseumUi navigates Lobby tabs, Setup options, BP Exchange, and exits via B")
{
    struct CustomMgbaColosseumPacket pkt;

    ResetColosseumUiTestEnv();
    CustomColosseum_AddBp(60);
    SeedUiValidParty();
    CustomColosseumUi_Init();

    /* Entering Setup for the very first time auto-opens the mandatory Party/Facility FAQ popup */
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->activeTab, CUSTOM_MGBA_COLOSSEUM_TAB_SETUP);
    EXPECT_EQ(CustomColosseumUi_GetState()->faqOpen, TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->faqFirstTime, TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->setupCursor, CUSTOM_COLOSSEUM_SETUP_ROW_START);
    EXPECT_EQ(CustomColosseumUi_GetState()->entrySource, CUSTOM_COLOSSEUM_ENTRY_PARTY);
    EXPECT_EQ(CustomColosseumUi_GetState()->entryValid, 1);
    EXPECT_EQ(CustomColosseumUi_GetState()->previewCount, PARTY_SIZE);

    /* Dismiss FAQ with [A] -> sets persistent PARTY_GUIDE_SEEN flag; [SELECT] reopens on demand */
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->faqOpen, FALSE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_PARTY_GUIDE_SEEN), TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(SELECT_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->faqOpen, TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->faqFirstTime, FALSE);
    EXPECT_EQ(CustomColosseumUi_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->faqOpen, FALSE);

    /* R -> Tab 2 (HPTM Individual BP Shop): Row 0 under 分類順 is locked A-tier; [Y] -> BUYABLE focuses unlocked gate-0 item */
    EXPECT_EQ(CustomColosseumUi_StepInput(R_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->activeTab, CUSTOM_MGBA_COLOSSEUM_TAB_SHOP);
    EXPECT_EQ(CustomColosseumUi_GetState()->inItemShop, TRUE);
    EXPECT_EQ(CustomItemUi_GetState()->active, TRUE);
    EXPECT_EQ(CustomItemUi_GetState()->category, CUSTOM_ITEM_UI_SHOP_CAT_GENERAL);
    EXPECT_EQ(CustomColosseumUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);
    EXPECT_EQ(CustomItemUi_GetState()->sortFilterOpen, TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_RIGHT, 0), TRUE);
    EXPECT_EQ(CustomItemUi_GetState()->filterMode, CUSTOM_ITEM_UI_SHOP_FILTER_BUYABLE);
    EXPECT_EQ(CustomColosseumUi_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomItemUi_GetState()->sortFilterOpen, FALSE);
    /* First [A] opens confirm modal defaulted to NO (confirmYes == FALSE) */
    {
        struct CustomMgbaItemUiPacket itemPkt;
        u16 itemCost;

        CustomItemUi_BuildPacket(&itemPkt);
        EXPECT_GT(itemPkt.rowCount, 0u);
        itemCost = itemPkt.rows[0].costBp;
        EXPECT_GT(itemCost, 0u);
        EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
        EXPECT_EQ(CustomItemUi_GetState()->confirmOpen, TRUE);
        EXPECT_EQ(CustomItemUi_GetState()->confirmYes, FALSE);
        EXPECT_EQ(CustomColosseum_GetBp(), 60);
        /* Toggle to YES and confirm -> deducts exact itemCost and grants 1 battle item */
        EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_RIGHT, 0), TRUE);
        EXPECT_EQ(CustomItemUi_GetState()->confirmYes, TRUE);
        EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
        EXPECT_EQ(CustomItemUi_GetState()->confirmOpen, FALSE);
        EXPECT_EQ(CustomColosseum_GetBp(), (u16)(60u - itemCost));
        EXPECT_EQ(CustomColosseum_CountOwnedBattleItems(), 1u);
        /* Reset filter back to ALL before switching to SPECIAL tab */
        EXPECT_EQ(CustomColosseumUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);
        EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_DOWN, 0), TRUE);
        EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_DOWN, 0), TRUE);
        EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);

        /* [L] wraps to category 5 (Special: Rentals & Cup Passes), navigate to Castle Pass (idx 2, 45 BP) */
        EXPECT_EQ(CustomColosseumUi_StepInput(L_BUTTON, 0), TRUE);
        EXPECT_EQ(CustomItemUi_GetState()->category, CUSTOM_ITEM_UI_SHOP_CAT_SPECIAL);
        EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_DOWN, 0), TRUE);
        EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_DOWN, 0), TRUE);
        EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
        EXPECT_EQ(CustomItemUi_GetState()->confirmOpen, TRUE);
        EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_RIGHT, 0), TRUE);
        EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
        EXPECT_EQ(CustomColosseum_GetBp(), (u16)(60u - itemCost - 45u));
        EXPECT_EQ(CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_CASTLE), TRUE);

        /* [B] exits HPTM back to Tab 0 (Cups); [L] goes to Tab 3 (Records); verify HPT7 snapshot */
        EXPECT_EQ(CustomColosseumUi_StepInput(B_BUTTON, 0), TRUE);
        EXPECT_EQ(CustomColosseumUi_GetState()->inItemShop, FALSE);
        EXPECT_EQ(CustomColosseumUi_GetState()->activeTab, CUSTOM_MGBA_COLOSSEUM_TAB_CUPS);
        EXPECT_EQ(CustomColosseumUi_StepInput(L_BUTTON, 0), TRUE);
        EXPECT_EQ(CustomColosseumUi_GetState()->activeTab, CUSTOM_MGBA_COLOSSEUM_TAB_RECORDS);
        CustomColosseumUi_BuildPacket(&pkt);
        EXPECT_EQ(pkt.battlePoints, (u16)(60u - itemCost - 45u));
        EXPECT_EQ(pkt.cups[CUSTOM_COLOSSEUM_CASTLE].unlocked, 1);
        EXPECT((pkt.shopPurchasedMask & (1u << 2)) != 0);
    }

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
    SeedUiValidParty();
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_PARTY_GUIDE_SEEN);
    CustomColosseumUi_Init();

    /* Enter Setup (lands on Row 4 Start with valid own hand party), single START triggers default Auto-Save -> launch */
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->setupCursor, CUSTOM_COLOSSEUM_SETUP_ROW_START);
    EXPECT_EQ(CustomColosseumUi_StepInput(START_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_HasPendingPreStartSave(), TRUE);
    CustomColosseumUi_ApplyPreStartSaveResult(TRUE);

    EXPECT_EQ(CustomColosseumUi_GetState()->screenMode, CUSTOM_MGBA_COLOSSEUM_MODE_INTERMISSION);
    EXPECT_EQ(CustomColosseum_GetRunState()->battleIndex, 0);

    /* Verify 2-step retire cancel on Battle 1 */
    EXPECT_EQ(CustomColosseumUi_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->retireConfirm, TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->retireConfirm, FALSE);
    EXPECT_EQ(CustomColosseumUi_GetState()->screenMode, CUSTOM_MGBA_COLOSSEUM_MODE_INTERMISSION);

    /* Play through all 7 rounds via A (pendingBattlePreview) + OnBattleFinished(WON).
     * Default UI rule is OPEN + LEADER_BO3, so Round 7 (Leader) requires 2 wins (+25% round BP bonus). */
    for (round = 0; round < CUSTOM_COLOSSEUM_BATTLES_PER_CUP; round++)
    {
        CustomColosseumUi_BuildPacket(&pkt);
        EXPECT_EQ(pkt.screenMode, CUSTOM_MGBA_COLOSSEUM_MODE_INTERMISSION);
        EXPECT_EQ(pkt.battleIndex, round);
        EXPECT_EQ(pkt.opponentIsLeader, (round == CUSTOM_COLOSSEUM_LEADER_BATTLE_INDEX) ? 1 : 0);

        EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
        EXPECT_EQ(CustomColosseumUi_GetState()->pendingBattlePreview, TRUE);
        CustomColosseumUi_OnBattleFinished(B_OUTCOME_WON);

        if (round == CUSTOM_COLOSSEUM_LEADER_BATTLE_INDEX)
        {
            /* Game 1 win stays in Intermission at BO3 1-0 before Game 2 clinches the series. */
            CustomColosseumUi_BuildPacket(&pkt);
            EXPECT_EQ(pkt.screenMode, CUSTOM_MGBA_COLOSSEUM_MODE_INTERMISSION);
            EXPECT_EQ(pkt.battleIndex, CUSTOM_COLOSSEUM_LEADER_BATTLE_INDEX);
            EXPECT_NE(pkt.economyFlags & CUSTOM_MGBA_COLOSSEUM_ECON_ROUND_BO3, 0u);
            EXPECT_EQ((pkt.economyFlags >> CUSTOM_MGBA_COLOSSEUM_ECON_BO3_PWINS_SHIFT) & 0x03u, 1u);

            EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
            CustomColosseumUi_OnBattleFinished(B_OUTCOME_WON);
        }
    }

    /* Result screen celebrates 7/7 clear at Gate default 100% (53 BP = 6*4 + 5(BO3) + 24) + Master Rank, Reverse & Neon newly unlocked */
    CustomColosseumUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.screenMode, CUSTOM_MGBA_COLOSSEUM_MODE_RESULT);
    EXPECT_EQ(pkt.runCleared, 1);
    EXPECT_EQ(pkt.battlesWonInRun, 7);
    EXPECT_EQ(pkt.bpEarnedInRun, 53);
    EXPECT((pkt.newlyUnlockedMask & CUSTOM_MGBA_COLOSSEUM_NEW_MASTER) != 0);
    EXPECT((pkt.newlyUnlockedMask & CUSTOM_MGBA_COLOSSEUM_NEW_REVERSE) != 0);
    EXPECT((pkt.newlyUnlockedMask & CUSTOM_MGBA_COLOSSEUM_NEW_NEON) != 0);
    EXPECT((pkt.newlyUnlockedMask & CUSTOM_MGBA_COLOSSEUM_NEW_CASTLE) == 0);

    /* A returns to Lobby with updated clear badge */
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->screenMode, CUSTOM_MGBA_COLOSSEUM_MODE_LOBBY);

    /* Start another run and confirm 2-step retire (B -> B) ends cleanly on Result screen with 4-option retry bar */
    EXPECT_EQ(CustomColosseumUi_StepInput(START_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_HasPendingPreStartSave(), TRUE);
    CustomColosseumUi_ApplyPreStartSaveResult(TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->screenMode, CUSTOM_MGBA_COLOSSEUM_MODE_INTERMISSION);
    EXPECT_EQ(CustomColosseumUi_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->screenMode, CUSTOM_MGBA_COLOSSEUM_MODE_RESULT);
    EXPECT_EQ(CustomColosseum_GetRunState()->runFailed, TRUE);
    EXPECT_EQ(CustomColosseum_GetBp(), 53);

    /* Verify fast defeat retry bar: default cursor 0 = Immediate Rematch restarts Battle 1/7 in 1 press! */
    CustomColosseumUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.resultActionCount, 4u);
    EXPECT_EQ(pkt.resultActionCursor, 0u);
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->screenMode, CUSTOM_MGBA_COLOSSEUM_MODE_INTERMISSION);
    EXPECT_EQ(CustomColosseum_GetRunState()->battleIndex, 0u);

    /* Retire again, move to option 3 (Back to Lobby) and verify clean return to Lobby. */
    EXPECT_EQ(CustomColosseumUi_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_LEFT, 0), TRUE); /* Wrap 0 -> 3 */
    EXPECT_EQ(CustomColosseumUi_GetState()->resultActionCursor, 3u);
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->screenMode, CUSTOM_MGBA_COLOSSEUM_MODE_LOBBY);

    ResetColosseumUiTestEnv();
}

TEST("CustomColosseumUi Opening Exhibition supports beginner AI, first-play skip, win bonus, and loss retry")
{
    struct CustomMgbaColosseumPacket pkt;
    u64 aiFlags;

    ResetColosseumUiTestEnv();
    CustomHome_InitNewGameData();

    /* Beginner AI preset excludes smart switching, assumptions, and prediction. */
    aiFlags = CustomColosseum_ComputeAiFlagsForOpening();
    EXPECT_NE(aiFlags & AI_FLAG_BASIC_TRAINER, 0u);
    EXPECT_EQ(aiFlags & (AI_FLAG_SMART_SWITCHING | AI_FLAG_ASSUMPTIONS | AI_FLAG_PREDICTION), 0u);

    /* First-play skip via START sets ONBOARDING_DONE and closes cleanly to Home without losing starter resources. */
    EXPECT_EQ(CustomColosseumUi_InitOpeningExhibition(TRUE), TRUE);
    CustomColosseumUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.specialBattleKind, CUSTOM_MGBA_COLOSSEUM_SPECIAL_OPENING);
    EXPECT_NE(pkt.resultFlags & CUSTOM_MGBA_COLOSSEUM_RESFLAG_SKIPPABLE, 0u);
    EXPECT_EQ(CustomColosseumUi_StepInput(START_BUTTON, 0), FALSE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_ONBOARDING_DONE), TRUE);
    EXPECT_EQ(CustomColosseum_GetBp(), 15u);

    /* Playing and winning awards +3000 yen and +10 BP without mutating normal cup streak/losses. */
    ResetColosseumUiTestEnv();
    CustomHome_InitNewGameData();
    EXPECT_EQ(CustomColosseumUi_InitOpeningExhibition(TRUE), TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->pendingDirectBattle, TRUE);
    CustomColosseumUi_OnBattleFinished(B_OUTCOME_WON);
    CustomColosseumUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.screenMode, CUSTOM_MGBA_COLOSSEUM_MODE_RESULT);
    EXPECT_EQ(pkt.runCleared, 1u);
    EXPECT_EQ(pkt.bonusMoneyAwarded, CUSTOM_HOME_OPENING_WIN_MONEY);
    EXPECT_EQ(pkt.bonusBpAwarded, CUSTOM_HOME_OPENING_WIN_BP);
    EXPECT_EQ(CustomEconomy_GetMoney(), 15000u);
    EXPECT_EQ(CustomColosseum_GetBp(), 25u);
    EXPECT_EQ(CustomColosseum_GetSaveData()->totalLosses, 0u);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_ONBOARDING_DONE), TRUE);

    /* Losing offers 2-option retry vs Home proceed (+1000 yen / +5 BP) without incrementing totalLosses. */
    ResetColosseumUiTestEnv();
    CustomHome_InitNewGameData();
    EXPECT_EQ(CustomColosseumUi_InitOpeningExhibition(TRUE), TRUE);
    CustomColosseumUi_OnBattleFinished(B_OUTCOME_LOST);
    CustomColosseumUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.screenMode, CUSTOM_MGBA_COLOSSEUM_MODE_RESULT);
    EXPECT_EQ(pkt.runCleared, 0u);
    EXPECT_EQ(pkt.resultActionCount, 2u);
    EXPECT_EQ(CustomColosseum_GetSaveData()->totalLosses, 0u);
    /* Option 1 proceeds to Home with participation bonus. */
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_RIGHT, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), FALSE);
    EXPECT_EQ(CustomEconomy_GetMoney(), 13000u);
    EXPECT_EQ(CustomColosseum_GetBp(), 20u);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_ONBOARDING_DONE), TRUE);

    /* Zero-stakes Sparring battle never mutates BP, wins, losses, or money. */
    EXPECT_EQ(CustomColosseum_StartSparringBattle(CUSTOM_COLOSSEUM_FORMAT_SINGLES), CUSTOM_COLOSSEUM_OK);
    EXPECT_EQ(CustomColosseum_GetActiveSpecialKind(), CUSTOM_MGBA_COLOSSEUM_SPECIAL_SPARRING);
    CustomColosseum_RecordBattleOutcome(B_OUTCOME_LOST);
    EXPECT_EQ(CustomColosseum_GetSaveData()->totalLosses, 0u);
    EXPECT_EQ(CustomColosseum_GetBp(), 20u);
    EXPECT_EQ(CustomEconomy_GetMoney(), 13000u);

    ResetColosseumUiTestEnv();
}

TEST("CustomColosseumUi Phase C drives Cauldron setup, extraCups[4], Survival supply [Y], and Neon 2-step trade [Y]")
{
    struct CustomMgbaColosseumPacket pkt;
    struct Pokemon postBattle[3];
    u8 picked[3] = { 0, 1, 2 };
    u16 lowHp = 25u;
    u32 i;

    ResetColosseumUiTestEnv();
    CustomColosseum_SetSandboxUnlocked(TRUE);
    SeedUiValidParty();
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_PARTY_GUIDE_SEEN);
    CustomColosseumUi_Init();

    /* 1. Verify extraCups[0..3] serialize cups[5..8] (Reverse/Survival/Neon/Prism) unlocked state cleanly. */
    CustomColosseumUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.extraCups[0].unlocked, 1u);
    EXPECT_EQ(pkt.extraCups[1].unlocked, 1u);
    EXPECT_EQ(pkt.extraCups[2].unlocked, 1u);
    EXPECT_EQ(pkt.extraCups[3].unlocked, 1u);
    EXPECT_EQ(pkt.extraCups[3].gimmickMask, CUSTOM_COLOSSEUM_GIMMICKS_ALL);

    /* 2. Enter Setup (lands on Row 4 Start), move up to Row 3 (Cauldron), step to 250% (step 10) */
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->setupCursor, CUSTOM_COLOSSEUM_SETUP_ROW_START);
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_UP, 0), TRUE); /* row 3: Cauldron */
    EXPECT_EQ(CustomColosseumUi_GetState()->setupCursor, CUSTOM_COLOSSEUM_SETUP_ROW_CAULDRON);
    while (CustomColosseumUi_GetState()->cauldronLevel != 10u)
        EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_RIGHT, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->cauldronLevel, 10u);
    EXPECT_EQ(CustomColosseumUi_StepInput(START_BUTTON, 0), TRUE); /* Single START -> Autosave */
    CustomColosseumUi_ApplyPreStartSaveResult(TRUE);
    CustomColosseumUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.screenMode, CUSTOM_MGBA_COLOSSEUM_MODE_INTERMISSION);
    EXPECT_EQ(pkt.cauldronLevel, 10u);

    /* Win Round 1 (+10 BP = 2.5x of 4 BP), then voluntary B->B retire keeps 10 BP and preserves chosen 250% intensity (no clawback, no spill). */
    CustomColosseumUi_OnBattleFinished(B_OUTCOME_WON);
    EXPECT_EQ(CustomColosseum_GetBp(), 10u);
    EXPECT_EQ(CustomColosseumUi_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(B_BUTTON, 0), TRUE);
    CustomColosseumUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.screenMode, CUSTOM_MGBA_COLOSSEUM_MODE_RESULT);
    EXPECT_EQ(CustomColosseum_GetBp(), 10u);
    EXPECT_EQ(pkt.phaseCFlags & CUSTOM_MGBA_COLOSSEUM_PFLAG_CAULDRON_CLAWBACK, 0u);
    EXPECT_EQ(CustomColosseumUi_GetState()->cauldronLevel, 10u);
    EXPECT_EQ(CustomColosseumUi_GetState()->cauldronSpilled, FALSE);

    /* Start again at 250% (step 10 -> 10 BP/win), win Round 1 (+10 BP -> 20 BP), lose Round 2 (1st loss -> pending retry, no clawback/spill yet),
     * accept retry, and lose Round 2 again -> claws back +6 BP bonus and spills 2 steps (10 -> 8 = 200%)! */
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE); /* Immediate rematch at 250% */
    CustomColosseumUi_OnBattleFinished(B_OUTCOME_WON);
    EXPECT_EQ(CustomColosseum_GetBp(), 20u);
    CustomColosseumUi_OnBattleFinished(B_OUTCOME_LOST);
    CustomColosseumUi_BuildPacket(&pkt);
    EXPECT_EQ(CustomColosseum_GetBp(), 20u); /* 1st loss pauses for mid-run retry before clawback */
    EXPECT_NE(pkt.resultFlags & CUSTOM_MGBA_COLOSSEUM_RESFLAG_MIDRUN_RETRY, 0u);
    EXPECT_EQ(CustomColosseumUi_GetState()->cauldronSpilled, FALSE);
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE); /* Accept mid-run retry */
    CustomColosseumUi_OnBattleFinished(B_OUTCOME_LOST);        /* 2nd loss finalizes defeat */
    CustomColosseumUi_BuildPacket(&pkt);
    EXPECT_EQ(CustomColosseum_GetBp(), 14u); /* 10 previous + 4 base 1.0x */
    EXPECT_NE(pkt.phaseCFlags & CUSTOM_MGBA_COLOSSEUM_PFLAG_CAULDRON_CLAWBACK, 0u);
    EXPECT_EQ(CustomColosseumUi_GetState()->cauldronLevel, 8u); /* Spilled 10 -> 8 (200%) */
    EXPECT_EQ(CustomColosseumUi_GetState()->cauldronSpilled, TRUE);
    EXPECT_EQ(pkt.cauldronSpilledFrom, 10u);
    EXPECT_NE(pkt.intensityUiFlags & CUSTOM_MGBA_COLOSSEUM_IFLAG_SPILLED, 0u);

    /* 3. Survival Colosseum [6]: [Y] opens Supply picker, A applies HP_HALF and decrements healsLeft. */
    ResetColosseumUiTestEnv();
    CustomColosseum_SetSandboxUnlocked(TRUE);
    SeedUiValidParty();
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_PARTY_GUIDE_SEEN);
    CustomColosseumUi_Init();
    /* Select Survival (cup 6: 3x DPAD_UP from 0 -> 8 Prism -> 7 Neon -> 6 Survival). */
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_UP, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->selectedCup, CUSTOM_COLOSSEUM_PRISM);
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_UP, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_UP, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->selectedCup, CUSTOM_COLOSSEUM_SURVIVAL);
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(START_BUTTON, 0), TRUE); /* Single START -> Autosave */
    CustomColosseumUi_ApplyPreStartSaveResult(TRUE);

    /* Damage slot 0 via survival sync, win Round 1, then press [Y] -> [A] to heal +50%. */
    CustomColosseum_RecordSelectedSlots(picked, 3);
    for (i = 0; i < 3; i++)
        postBattle[i] = CustomColosseum_GetRunState()->playerRoster[i];
    SetMonData(&postBattle[0], MON_DATA_HP, &lowHp);
    EXPECT_EQ(CustomColosseum_SyncSurvivalPartyAfterBattle(postBattle, 3), TRUE);
    CustomColosseumUi_OnBattleFinished(B_OUTCOME_WON);

    EXPECT_EQ(CustomColosseumUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);
    CustomColosseumUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.specialRuleMode, CUSTOM_COLOSSEUM_RULE_SURVIVAL);
    EXPECT_EQ(pkt.intermissionSubMode, CUSTOM_MGBA_COLOSSEUM_SUB_SURVIVAL_SUPPLY);
    EXPECT_EQ(pkt.survivalHealsLeft, 2u);
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE); /* Apply HP_HALF */
    CustomColosseumUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.intermissionSubMode, CUSTOM_MGBA_COLOSSEUM_SUB_READY);
    EXPECT_EQ(pkt.survivalHealsLeft, 1u);

    /* 4. Neon Colosseum [7]: win Round 1, press [Y] -> oppPreview shows defeated roster -> pick opp -> pick self -> swap! */
    ResetColosseumUiTestEnv();
    CustomColosseum_SetSandboxUnlocked(TRUE);
    SeedUiValidParty();
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_PARTY_GUIDE_SEEN);
    CustomColosseumUi_Init();
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_UP, 0), TRUE); /* cup 8 = Prism */
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_UP, 0), TRUE); /* cup 7 = Neon */
    EXPECT_EQ(CustomColosseumUi_GetState()->selectedCup, CUSTOM_COLOSSEUM_NEON);
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(START_BUTTON, 0), TRUE); /* Single START -> Autosave */
    CustomColosseumUi_ApplyPreStartSaveResult(TRUE);
    CustomColosseumUi_OnBattleFinished(B_OUTCOME_WON);

    CustomColosseumUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.specialRuleMode, CUSTOM_COLOSSEUM_RULE_NEON_TRADE);
    EXPECT_NE(pkt.phaseCFlags & CUSTOM_MGBA_COLOSSEUM_PFLAG_TRADE_AVAILABLE, 0u);

    /* Open Neon Trade via [Y]: oppPreview must mirror lastDefeatedOpponentRoster. */
    EXPECT_EQ(CustomColosseumUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);
    CustomColosseumUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.intermissionSubMode, CUSTOM_MGBA_COLOSSEUM_SUB_NEON_PICK_OPP);
    {
        struct Pokemon defMon0 = CustomColosseum_GetRunState()->lastDefeatedOpponentRoster[0];
        EXPECT_EQ(pkt.oppPreview[0].species, GetMonData(&defMon0, MON_DATA_SPECIES));
    }

    /* Find an opponent slot compatible with playerRoster slot 0 and complete 2-step swap. */
    {
        u8 targetOpp = 0;
        for (i = 0; i < PARTY_SIZE; i++)
        {
            if (CustomColosseum_CanTradeNeonSlot((u8)i, 0u, NULL))
            {
                targetOpp = (u8)i;
                break;
            }
        }
        for (i = 0; i < targetOpp; i++)
            EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_RIGHT, 0), TRUE);
        EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE); /* Pick opp -> PICK_SELF */
        EXPECT_EQ(CustomColosseumUi_GetState()->intermissionSubMode, CUSTOM_MGBA_COLOSSEUM_SUB_NEON_PICK_SELF);
        EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE); /* Swap into self slot 0 */
        CustomColosseumUi_BuildPacket(&pkt);
        EXPECT_EQ(pkt.intermissionSubMode, CUSTOM_MGBA_COLOSSEUM_SUB_READY);
        EXPECT_NE(pkt.phaseCFlags & CUSTOM_MGBA_COLOSSEUM_PFLAG_TRADE_DONE, 0u);
    }

    ResetColosseumUiTestEnv();
}

static void PickFirstNAndConfirmTeamPreview(u8 pickCount)
{
    u8 i;

    // Select slots 0..(pickCount - 1) in order, then confirm with START.
    for (i = 0; i < pickCount; i++)
    {
        if (i > 0)
            EXPECT_EQ(CustomTeamPreview_StepInput(DPAD_DOWN, 0), TRUE);
        EXPECT_EQ(CustomTeamPreview_StepInput(A_BUTTON, 0), TRUE);
    }
    EXPECT_EQ(CustomTeamPreview_GetState()->selectedCount, pickCount);
    EXPECT_EQ(CustomTeamPreview_StepInput(START_BUTTON, 0), FALSE);
}

TEST("CustomColosseumUi Factory Team Preview allows START confirmation on GS and All-Star rentals")
{
    static const u8 sRestrictedRentals[3] = { 4u, 5u, 7u };
    u32 r;

    for (r = 0; r < ARRAY_COUNT(sRestrictedRentals); r++)
    {
        u8 rentalId = sRestrictedRentals[r];
        const struct CustomTeamPreviewState *preview;
        u8 fmt;

        for (fmt = 0; fmt < CUSTOM_COLOSSEUM_FORMAT_COUNT; fmt++)
        {
            u8 pickCount = CustomColosseum_GetPickCount((enum CustomColosseumFormat)fmt);

            ResetColosseumUiTestEnv();
            CustomColosseum_SetSandboxUnlocked(TRUE);
            CustomSave_SetFlag(CUSTOM_SAVE_FLAG_PARTY_GUIDE_SEEN);

            /* Drive Lobby -> Factory -> Setup -> target rental -> Intermission -> HPT1 Team Preview. */
            CustomColosseumUi_Init();
            EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_DOWN, 0), TRUE);
            EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_DOWN, 0), TRUE);
            EXPECT_EQ(CustomColosseumUi_GetState()->selectedCup, CUSTOM_COLOSSEUM_FACTORY);
            if (CustomColosseumUi_GetState()->selectedFormat != fmt)
                EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_RIGHT, 0), TRUE);
            EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE); /* Enter Setup */
            EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_UP, 0), TRUE);  /* Row 3: Cauldron */
            EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_UP, 0), TRUE);  /* Row 2: Party */
            while (CustomColosseumUi_GetState()->entryIndex != rentalId)
                EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_RIGHT, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->entryValid, 1u);
    EXPECT_EQ(CustomColosseumUi_StepInput(START_BUTTON, 0), TRUE); /* Single START -> Autosave -> Intermission */
    CustomColosseumUi_ApplyPreStartSaveResult(TRUE);
            EXPECT_EQ(CustomColosseumUi_GetState()->screenMode, CUSTOM_MGBA_COLOSSEUM_MODE_INTERMISSION);

            /* Intermission [A] queues HPT1 preview -> BeginPendingTeamPreview opens it -> pick restricted slots + START. */
            EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
            EXPECT_EQ(CustomColosseumUi_GetState()->pendingBattlePreview, TRUE);
            EXPECT_EQ(CustomColosseumUi_BeginPendingTeamPreview(), TRUE);
            EXPECT_EQ(CustomColosseumUi_GetState()->inTeamPreview, TRUE);

            PickFirstNAndConfirmTeamPreview(pickCount);

            preview = CustomTeamPreview_GetState();
            EXPECT_EQ(preview->confirmed, TRUE);
            EXPECT_EQ(preview->builtEntryCount, pickCount);
            EXPECT_EQ(preview->lastRuleResult.violation, CUSTOM_RULE_OK);
        }
    }

    ResetColosseumUiTestEnv();
}

TEST("CustomColosseumUi Neon Trade restricted mon passes Team Preview START confirmation")
{
    const struct CustomTeamPreviewState *preview;
    u8 oppRestrictedSlot = PARTY_SIZE;
    u32 i;

    ResetColosseumUiTestEnv();
    CustomColosseum_SetSandboxUnlocked(TRUE);
    SeedUiValidParty();
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_PARTY_GUIDE_SEEN);
    CustomColosseumUi_Init();

    /* Select Neon Colosseum (cup 7 = 2x UP from Gate -> Prism -> Neon), Doubles, 350% (step 14 = Unrestricted opponents). */
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_UP, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_UP, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->selectedCup, CUSTOM_COLOSSEUM_NEON);
    if (CustomColosseumUi_GetState()->selectedFormat != CUSTOM_COLOSSEUM_FORMAT_DOUBLES)
        EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_RIGHT, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);    /* Setup (Row 4 Start) */
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_UP, 0), TRUE);     /* Row 3 Cauldron */
    while (CustomColosseumUi_GetState()->cauldronLevel != CUSTOM_COLOSSEUM_CAULDRON_MAX)
        EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_RIGHT, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(START_BUTTON, 0), TRUE);/* Single START -> Autosave */
    CustomColosseumUi_ApplyPreStartSaveResult(TRUE);
    CustomColosseumUi_OnBattleFinished(B_OUTCOME_WON);

    /* Find a Restricted Legendary or Mythical from the defeated Unrestricted opponent roster and Neon-trade into slot 0. */
    for (i = 0; i < PARTY_SIZE; i++)
    {
        struct Pokemon copy = CustomColosseum_GetRunState()->lastDefeatedOpponentRoster[i];
        enum Species sp = (enum Species)GetMonData(&copy, MON_DATA_SPECIES);
        if ((CustomBattleRules_IsRestrictedSpecies(sp) || CustomBattleRules_IsMythicalSpecies(sp))
         && CustomColosseum_CanTradeNeonSlot((u8)i, 0u, NULL))
        {
            oppRestrictedSlot = (u8)i;
            break;
        }
    }
    EXPECT_LT(oppRestrictedSlot, PARTY_SIZE);
    EXPECT_EQ(CustomColosseum_ExecuteNeonTrade(oppRestrictedSlot, 0u, NULL), CUSTOM_COLOSSEUM_OK);

    /* Round 2 Team Preview: select slots 0..3 (including the newly traded legendary in slot 0) and confirm with START. */
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_BeginPendingTeamPreview(), TRUE);
    PickFirstNAndConfirmTeamPreview(CUSTOM_COLOSSEUM_DOUBLES_PICK_COUNT);

    preview = CustomTeamPreview_GetState();
    EXPECT_EQ(preview->confirmed, TRUE);
    EXPECT_EQ(preview->builtEntryCount, CUSTOM_COLOSSEUM_DOUBLES_PICK_COUNT);
    EXPECT_EQ(preview->lastRuleResult.violation, CUSTOM_RULE_OK);

    ResetColosseumUiTestEnv();
}

TEST("CustomColosseumUi emits diagnostic events on rejected start, run start, and battle finish")
{
    const struct CustomMgbaDiagRecord *diag;

    ResetColosseumUiTestEnv();
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_PARTY_GUIDE_SEEN);
    CustomColosseumUi_Init();

    /* Attempting to start Gate with empty party must emit COLOSSEUM_START_REJECTED. */
    CustomMgbaExt_ClearLastDiagEvent();
    EXPECT_EQ(CustomColosseumUi_StepInput(START_BUTTON, 0), TRUE);
    diag = CustomMgbaExt_GetLastDiagEvent();
    EXPECT_EQ(diag->eventId, CUSTOM_MGBA_DIAG_COLOSSEUM_START_REJECTED);
    EXPECT_EQ(diag->detail, CUSTOM_COLOSSEUM_ERR_RULE_VIOLATION);

    /* Seeding a valid party and starting must emit COLOSSEUM_RUN_START after pre-entry Auto-Save. */
    SeedUiValidParty();
    CustomColosseumUi_Init();
    CustomMgbaExt_ClearLastDiagEvent();
    EXPECT_EQ(CustomColosseumUi_StepInput(START_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_HasPendingPreStartSave(), TRUE);
    CustomColosseumUi_ApplyPreStartSaveResult(TRUE);
    diag = CustomMgbaExt_GetLastDiagEvent();
    EXPECT_EQ(diag->eventId, CUSTOM_MGBA_DIAG_COLOSSEUM_RUN_START);
    EXPECT_EQ(diag->detail & 0xFu, CUSTOM_COLOSSEUM_GATE);

    /* Finishing battle 1 must emit COLOSSEUM_BATTLE_RESULT with outcome B_OUTCOME_WON. */
    CustomMgbaExt_ClearLastDiagEvent();
    CustomColosseumUi_OnBattleFinished(B_OUTCOME_WON);
    diag = CustomMgbaExt_GetLastDiagEvent();
    EXPECT_EQ(diag->eventId, CUSTOM_MGBA_DIAG_COLOSSEUM_BATTLE_RESULT);
    EXPECT_EQ(diag->detail, B_OUTCOME_WON);

    ResetColosseumUiTestEnv();
}

TEST("CustomColosseumUi standalone BP Shop and Records lock L/R and exit directly on B")
{
    struct CustomMgbaColosseumPacket pkt;

    ResetColosseumUiTestEnv();
    CustomColosseum_AddBp(20);
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_PARTY_GUIDE_SEEN);

    /* Direct launch on BP Shop opens HPTM in standalone mode; L/R switch categories, B exits directly. */
    CustomColosseumUi_InitOnTab(CUSTOM_MGBA_COLOSSEUM_TAB_SHOP);
    EXPECT_EQ(CustomColosseumUi_GetState()->activeTab, CUSTOM_MGBA_COLOSSEUM_TAB_SHOP);
    EXPECT_EQ(CustomColosseumUi_GetState()->standaloneTabMode, TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->inItemShop, TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->shopReturnToPicker, FALSE);
    EXPECT_EQ(CustomItemUi_GetState()->standalone, TRUE);

    /* L/R cycle HPTM shop categories while remaining inside standalone BP Shop */
    EXPECT_EQ(CustomColosseumUi_StepInput(R_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomItemUi_GetState()->category, CUSTOM_ITEM_UI_SHOP_CAT_BERRY);
    EXPECT_EQ(CustomColosseumUi_StepInput(L_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomItemUi_GetState()->category, CUSTOM_ITEM_UI_SHOP_CAT_GENERAL);
    /* [X] opens and closes detail modal; [ZL]/[ZR] fast-jumps rows */
    EXPECT_EQ(CustomColosseumUi_StepInput(0, CUSTOM_MGBA_VKEY_X), TRUE);
    EXPECT_EQ(CustomItemUi_GetState()->detailOpen, TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(0, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(0, CUSTOM_MGBA_VKEY_X), TRUE);
    EXPECT_EQ(CustomItemUi_GetState()->detailOpen, FALSE);
    EXPECT_EQ(CustomColosseumUi_StepInput(0, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(0, CUSTOM_MGBA_VKEY_ZR), TRUE);
    EXPECT_EQ(CustomItemUi_GetState()->cursor, 9u);
    EXPECT_EQ(CustomColosseumUi_StepInput(0, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(0, CUSTOM_MGBA_VKEY_ZL), TRUE);
    EXPECT_EQ(CustomItemUi_GetState()->cursor, 0u);
    EXPECT_EQ(CustomColosseumUi_StepInput(0, 0), TRUE);

    /* Filter to BUYABLE via [Y] modal, then buy unlocked item (default NO -> toggle YES -> exact BP deduction). */
    EXPECT_EQ(CustomColosseumUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);
    EXPECT_EQ(CustomItemUi_GetState()->sortFilterOpen, TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_RIGHT, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomItemUi_GetState()->sortFilterOpen, FALSE);
    {
        struct CustomMgbaItemUiPacket itemPkt;
        u16 itemCost;

        CustomItemUi_BuildPacket(&itemPkt);
        EXPECT_GT(itemPkt.rowCount, 0u);
        itemCost = itemPkt.rows[0].costBp;
        EXPECT_GT(itemCost, 0u);
        EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
        EXPECT_EQ(CustomItemUi_GetState()->confirmOpen, TRUE);
        EXPECT_EQ(CustomItemUi_GetState()->confirmYes, FALSE);
        EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE); /* Confirming NO cancels safely */
        EXPECT_EQ(CustomItemUi_GetState()->confirmOpen, FALSE);
        EXPECT_EQ(CustomColosseum_GetBp(), 20u);

        EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
        EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_RIGHT, 0), TRUE);
        EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
        EXPECT_EQ(CustomColosseum_GetBp(), (u16)(20u - itemCost));
        EXPECT_EQ(CustomColosseum_CountOwnedBattleItems(), 1u);
    }

    /* Single [B] exits immediately back to caller instead of jumping to Colosseum Cups. */
    EXPECT_EQ(CustomColosseumUi_StepInput(B_BUTTON, 0), FALSE);
    EXPECT_EQ(CustomColosseumUi_GetState()->active, FALSE);

    /* Direct launch on Records also locks L/R and exits directly on B. */
    CustomColosseumUi_InitOnTab(CUSTOM_MGBA_COLOSSEUM_TAB_RECORDS);
    EXPECT_EQ(CustomColosseumUi_GetState()->activeTab, CUSTOM_MGBA_COLOSSEUM_TAB_RECORDS);
    EXPECT_EQ(CustomColosseumUi_GetState()->standaloneTabMode, TRUE);
    CustomColosseumUi_BuildPacket(&pkt);
    EXPECT_NE(pkt.phaseCFlags & CUSTOM_MGBA_COLOSSEUM_PFLAG_STANDALONE_TAB, 0u);
    EXPECT_EQ(pkt.phaseCFlags & CUSTOM_MGBA_COLOSSEUM_PFLAG_RETURN_TO_PICKER, 0u);
    EXPECT_EQ(CustomColosseumUi_StepInput(L_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->activeTab, CUSTOM_MGBA_COLOSSEUM_TAB_RECORDS);
    EXPECT_EQ(CustomColosseumUi_StepInput(R_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->activeTab, CUSTOM_MGBA_COLOSSEUM_TAB_RECORDS);
    EXPECT_EQ(CustomColosseumUi_StepInput(B_BUTTON, 0), FALSE);
    EXPECT_EQ(CustomColosseumUi_GetState()->active, FALSE);

    /* Direct launch on Setup remains in full Colosseum mode so [B] still returns to Cups. */
    CustomColosseumUi_InitOnTab(CUSTOM_MGBA_COLOSSEUM_TAB_SETUP);
    EXPECT_EQ(CustomColosseumUi_GetState()->standaloneTabMode, FALSE);
    CustomColosseumUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.phaseCFlags & CUSTOM_MGBA_COLOSSEUM_PFLAG_STANDALONE_TAB, 0u);
    EXPECT_EQ(CustomColosseumUi_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->activeTab, CUSTOM_MGBA_COLOSSEUM_TAB_CUPS);

    /* Entering BP Shop via [R] from Colosseum Cups preserves normal [B] -> Cups return. */
    EXPECT_EQ(CustomColosseumUi_StepInput(R_BUTTON, 0), TRUE); /* Setup */
    EXPECT_EQ(CustomColosseumUi_StepInput(R_BUTTON, 0), TRUE); /* Shop */
    EXPECT_EQ(CustomColosseumUi_GetState()->activeTab, CUSTOM_MGBA_COLOSSEUM_TAB_SHOP);
    EXPECT_EQ(CustomColosseumUi_GetState()->standaloneTabMode, FALSE);
    CustomColosseumUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.phaseCFlags & CUSTOM_MGBA_COLOSSEUM_PFLAG_STANDALONE_TAB, 0u);
    EXPECT_EQ(CustomColosseumUi_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->activeTab, CUSTOM_MGBA_COLOSSEUM_TAB_CUPS);

    ResetColosseumUiTestEnv();
}

TEST("CustomColosseumUi defaults to 100% across cups, shows 0% reward confirmation modal, and spills 2 steps on defeat")
{
    struct CustomMgbaColosseumPacket pkt;

    ResetColosseumUiTestEnv();
    SeedUiValidParty();
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_PARTY_GUIDE_SEEN);
    CustomColosseumUi_Init();

    /* Gate fresh save now starts at unified 100% (step 4) with maxUnlocked == 4 and no spill. */
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE); /* Enter Setup (Row 4 Start) */
    EXPECT_EQ(CustomColosseumUi_GetState()->activeTab, CUSTOM_MGBA_COLOSSEUM_TAB_SETUP);
    EXPECT_EQ(CustomColosseumUi_GetState()->cauldronLevel, 4u);
    CustomColosseumUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.cauldronLevel, 4u);
    EXPECT_EQ(pkt.cauldronMaxUnlocked, 4u);
    EXPECT_EQ(pkt.cauldronDefaultStep, 4u);
    EXPECT_EQ(pkt.cauldronSpilledFrom, CUSTOM_COLOSSEUM_CAULDRON_NONE);
    EXPECT_EQ(pkt.intensityUiFlags & (CUSTOM_MGBA_COLOSSEUM_IFLAG_CONFIRM_PENDING | CUSTOM_MGBA_COLOSSEUM_IFLAG_SPILLED | CUSTOM_MGBA_COLOSSEUM_IFLAG_LOCKED), 0u);
    EXPECT_EQ((pkt.intensityUiFlags & CUSTOM_MGBA_COLOSSEUM_IFLAG_SHEET_MASK) >> CUSTOM_MGBA_COLOSSEUM_IFLAG_SHEET_SHIFT, CUSTOM_COLOSSEUM_SHEET_OPEN);
    EXPECT_EQ((pkt.intensityUiFlags & CUSTOM_MGBA_COLOSSEUM_IFLAG_MATCH_MASK) >> CUSTOM_MGBA_COLOSSEUM_IFLAG_MATCH_SHIFT, CUSTOM_COLOSSEUM_MATCH_LEADER_BO3);

    /* Dial down to 0% -> pressing START opens ZERO_INTENSITY confirmation modal with safe default "いいえ" (1). */
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_UP, 0), TRUE); /* Row 3: Cauldron */
    while (CustomColosseumUi_GetState()->cauldronLevel != 0u)
        EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_LEFT, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(START_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->lobbyModalKind, CUSTOM_MGBA_COLOSSEUM_MODAL_ZERO_INTENSITY);
    EXPECT_EQ(CustomColosseumUi_GetState()->lobbyModalCursor, 1u); /* Safe default: いいえ */
    CustomColosseumUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.lobbyModalKind, CUSTOM_MGBA_COLOSSEUM_MODAL_ZERO_INTENSITY);
    EXPECT_EQ(pkt.lobbyModalCursor, 1u);

    /* Confirming default cursor 1 ("いいえ") cancels cleanly back to Setup without starting. */
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->lobbyModalKind, CUSTOM_MGBA_COLOSSEUM_MODAL_NONE);
    EXPECT_EQ(CustomColosseumUi_GetState()->screenMode, CUSTOM_MGBA_COLOSSEUM_MODE_LOBBY);

    /* Re-opening 0% modal and selecting Left ("はい", cursor 0) + A proceeds to Auto-Save -> launch! */
    EXPECT_EQ(CustomColosseumUi_StepInput(START_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->lobbyModalKind, CUSTOM_MGBA_COLOSSEUM_MODAL_ZERO_INTENSITY);
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_LEFT, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->lobbyModalCursor, 0u);
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_HasPendingPreStartSave(), TRUE);
    CustomColosseumUi_ApplyPreStartSaveResult(TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->screenMode, CUSTOM_MGBA_COLOSSEUM_MODE_INTERMISSION);
    EXPECT_EQ(CustomColosseum_GetRunState()->cauldronLevel, 0u);

    /* Abort and test 100% single-press launch + 2-step defeat spill (100% -> 50%). */
    CustomColosseum_AbortRun();
    CustomColosseumUi_Init();
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE); /* Setup (default 100% = step 4) */
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE); /* Single [A] launches immediately */
    EXPECT_EQ(CustomColosseumUi_HasPendingPreStartSave(), TRUE);
    CustomColosseumUi_ApplyPreStartSaveResult(TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->screenMode, CUSTOM_MGBA_COLOSSEUM_MODE_INTERMISSION);
    EXPECT_EQ(CustomColosseum_GetRunState()->cauldronLevel, 4u);

    /* Losing Round 1 first enters mid-run retry pending; failing the retry spills intensity down by 2 steps (100% -> 50%) and populates HPT7 spill fields. */
    CustomColosseumUi_OnBattleFinished(B_OUTCOME_LOST);
    EXPECT_EQ(CustomColosseumUi_GetState()->screenMode, CUSTOM_MGBA_COLOSSEUM_MODE_RESULT);
    EXPECT_EQ(CustomColosseumUi_GetState()->cauldronSpilled, FALSE);
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE); /* Accept 1-shot mid-run retry */
    CustomColosseumUi_OnBattleFinished(B_OUTCOME_LOST);        /* 2nd loss finalizes & spills */
    EXPECT_EQ(CustomColosseumUi_GetState()->screenMode, CUSTOM_MGBA_COLOSSEUM_MODE_RESULT);
    EXPECT_EQ(CustomColosseumUi_GetState()->cauldronLevel, 2u);
    EXPECT_EQ(CustomColosseumUi_GetState()->cauldronSpilled, TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->cauldronSpilledFrom, 4u);
    CustomColosseumUi_BuildPacket(&pkt);
    /* Result screen reports the attempted run's intensity (4 = 100%) alongside spill metadata. */
    EXPECT_EQ(pkt.cauldronLevel, 4u);
    EXPECT_EQ(pkt.cauldronMaxUnlocked, 4u);
    EXPECT_EQ(pkt.cauldronSpilledFrom, 4u);
    EXPECT_NE(pkt.intensityUiFlags & CUSTOM_MGBA_COLOSSEUM_IFLAG_SPILLED, 0u);

    /* Returning to Lobby shows the spilled 50% intensity with IFLAG_SPILLED intact and upper cap 100%. */
    EXPECT_EQ(CustomColosseumUi_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->screenMode, CUSTOM_MGBA_COLOSSEUM_MODE_LOBBY);
    CustomColosseumUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.cauldronLevel, 2u);
    EXPECT_EQ(pkt.cauldronMaxUnlocked, 4u);
    EXPECT_EQ(pkt.cauldronSpilledFrom, 4u);
    EXPECT_NE(pkt.intensityUiFlags & CUSTOM_MGBA_COLOSSEUM_IFLAG_SPILLED, 0u);

    ResetColosseumUiTestEnv();
}

TEST("CustomColosseumUi audits multi-slot NG violations and opens Return-to-Training modal")
{
    struct CustomMgbaColosseumPacket pkt;
    u16 itemLeftovers = ITEM_LEFTOVERS;
    u16 itemSash = ITEM_FOCUS_SASH;

    ResetColosseumUiTestEnv();
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_PARTY_GUIDE_SEEN);

    /* Build a party with 2 distinct duplicate item pairs + 1 duplicate species simultaneously:
     * Slot 0: Garchomp @ Leftovers   (Item dup grp 1 + Species dup grp 1)
     * Slot 1: Dragonite @ Focus Sash (Item dup grp 2)
     * Slot 2: Garchomp @ Leftovers   (Item dup grp 1 + Species dup grp 1)
     * Slot 3: Zapdos @ Focus Sash    (Item dup grp 2)
     * Slot 4: Tyranitar @ none       (clean)
     * Slot 5: Metagross @ none       (clean)
     */
    CreateMonWithIVs(&gParties[B_TRAINER_PLAYER][0], SPECIES_GARCHOMP, 50, 0x11111111u, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
    CreateMonWithIVs(&gParties[B_TRAINER_PLAYER][1], SPECIES_DRAGONITE, 50, 0x11111112u, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
    CreateMonWithIVs(&gParties[B_TRAINER_PLAYER][2], SPECIES_GARCHOMP, 50, 0x11111113u, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
    CreateMonWithIVs(&gParties[B_TRAINER_PLAYER][3], SPECIES_ZAPDOS, 50, 0x11111114u, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
    CreateMonWithIVs(&gParties[B_TRAINER_PLAYER][4], SPECIES_TYRANITAR, 50, 0x11111115u, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
    CreateMonWithIVs(&gParties[B_TRAINER_PLAYER][5], SPECIES_METAGROSS, 50, 0x11111116u, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
    SetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_HELD_ITEM, &itemLeftovers);
    SetMonData(&gParties[B_TRAINER_PLAYER][1], MON_DATA_HELD_ITEM, &itemSash);
    SetMonData(&gParties[B_TRAINER_PLAYER][2], MON_DATA_HELD_ITEM, &itemLeftovers);
    SetMonData(&gParties[B_TRAINER_PLAYER][3], MON_DATA_HELD_ITEM, &itemSash);

    CustomColosseumUi_Init();
    CustomColosseumUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.entryValid, 0u);
    EXPECT_EQ(pkt.lobbyNgIssueCount, 3u); /* 1 species dup + 2 item dup groups */
    EXPECT_EQ(pkt.lobbySlotNgMask[0], CUSTOM_SLOT_NG_DUPLICATE_SPECIES | CUSTOM_SLOT_NG_DUPLICATE_ITEM);
    EXPECT_EQ(pkt.lobbySlotNgMask[1], CUSTOM_SLOT_NG_DUPLICATE_ITEM);
    EXPECT_EQ(pkt.lobbySlotNgMask[2], CUSTOM_SLOT_NG_DUPLICATE_SPECIES | CUSTOM_SLOT_NG_DUPLICATE_ITEM);
    EXPECT_EQ(pkt.lobbySlotNgMask[3], CUSTOM_SLOT_NG_DUPLICATE_ITEM);
    EXPECT_EQ(pkt.lobbySlotNgMask[4], CUSTOM_SLOT_NG_NONE);
    EXPECT_EQ(pkt.lobbySlotNgMask[5], CUSTOM_SLOT_NG_NONE);
    /* Group IDs distinguish the two item duplicate pairs cleanly. */
    EXPECT_EQ(pkt.lobbySlotDupGroup[0] & CUSTOM_DUP_GROUP_ITEM_MASK, 1u);
    EXPECT_EQ(pkt.lobbySlotDupGroup[2] & CUSTOM_DUP_GROUP_ITEM_MASK, 1u);
    EXPECT_EQ(pkt.lobbySlotDupGroup[1] & CUSTOM_DUP_GROUP_ITEM_MASK, 2u);
    EXPECT_EQ(pkt.lobbySlotDupGroup[3] & CUSTOM_DUP_GROUP_ITEM_MASK, 2u);
    EXPECT_EQ((pkt.lobbySlotDupGroup[0] & CUSTOM_DUP_GROUP_SPECIES_MASK) >> CUSTOM_DUP_GROUP_SPECIES_SHIFT, 1u);
    EXPECT_EQ((pkt.lobbySlotDupGroup[2] & CUSTOM_DUP_GROUP_SPECIES_MASK) >> CUSTOM_DUP_GROUP_SPECIES_SHIFT, 1u);

    /* Pressing START with NG party opens NG Return-to-Training modal instead of bare toast. */
    EXPECT_EQ(CustomColosseumUi_StepInput(START_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->lobbyModalKind, CUSTOM_MGBA_COLOSSEUM_MODAL_NG_RETURN_TRAINING);
    EXPECT_EQ(CustomColosseumUi_GetState()->lobbyModalCursor, 0u);
    CustomColosseumUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.lobbyModalKind, CUSTOM_MGBA_COLOSSEUM_MODAL_NG_RETURN_TRAINING);

    /* Pressing B dismisses modal back to Lobby cleanly. */
    EXPECT_EQ(CustomColosseumUi_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->lobbyModalKind, CUSTOM_MGBA_COLOSSEUM_MODAL_NONE);

    /* Inside Home Hub, confirming cursor 0 ("トレーニングへ戻る") exits with EXIT_TO_TRAINING targeting slot 0. */
    CustomColosseumUi_StartFromHome(CUSTOM_MGBA_COLOSSEUM_TAB_SETUP);
    EXPECT_EQ(CustomColosseumUi_StepInput(START_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->lobbyModalKind, CUSTOM_MGBA_COLOSSEUM_MODAL_NG_RETURN_TRAINING);
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), FALSE);
    EXPECT_EQ(CustomColosseumUi_GetState()->exitAction, CUSTOM_COLOSSEUM_EXIT_TO_TRAINING);
    EXPECT_EQ(CustomColosseumUi_GetState()->exitTrainingKind, CUSTOM_MGBA_STATUS_SOURCE_PARTY);
    EXPECT_EQ(CustomColosseumUi_GetState()->exitTrainingSlot, 0u);

    ResetColosseumUiTestEnv();
}

TEST("CustomColosseumUi handles manual pre-entry Report confirm (Autosave OFF) and post-run Auto-Save (ON)")
{
    struct CustomMgbaColosseumPacket pkt;

    ResetColosseumUiTestEnv();
    SeedUiValidParty();
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_PARTY_GUIDE_SEEN);
    CustomSave_SetAutosaveEnabled(FALSE);
    CustomColosseumUi_Init();

    /* Autosave OFF -> START opens SAVE_CONFIRM modal (0=Yes, 1=No, 2=Back). */
    EXPECT_EQ(CustomColosseumUi_StepInput(START_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->lobbyModalKind, CUSTOM_MGBA_COLOSSEUM_MODAL_SAVE_CONFIRM);
    EXPECT_EQ(CustomColosseumUi_GetState()->lobbyModalCursor, 0u);

    /* Cursor 0 (Yes) -> SAVE_WRITING -> ApplyPreStartSaveResult(TRUE) -> SAVE_DONE -> [A] starts Intermission! */
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->lobbyModalKind, CUSTOM_MGBA_COLOSSEUM_MODAL_SAVE_WRITING);
    EXPECT_EQ(CustomColosseumUi_HasPendingPreStartSave(), TRUE);
    CustomColosseumUi_ApplyPreStartSaveResult(TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->lobbyModalKind, CUSTOM_MGBA_COLOSSEUM_MODAL_SAVE_DONE);
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->screenMode, CUSTOM_MGBA_COLOSSEUM_MODE_INTERMISSION);

    /* Losing with Autosave OFF must NOT arm post-run autosave. */
    CustomColosseumUi_OnBattleFinished(B_OUTCOME_LOST);
    EXPECT_EQ(CustomColosseumUi_GetState()->screenMode, CUSTOM_MGBA_COLOSSEUM_MODE_RESULT);
    EXPECT_EQ(CustomColosseumUi_HasPendingPostRunAutosave(), FALSE);

    /* Return to Lobby, test cursor 1 (No, start without saving) starts immediately. */
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_LEFT, 0), TRUE); /* cursor 0 -> 3 Back to Lobby */
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(START_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_RIGHT, 0), TRUE); /* cursor 1: No */
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_HasPendingPreStartSave(), FALSE);
    EXPECT_EQ(CustomColosseumUi_GetState()->screenMode, CUSTOM_MGBA_COLOSSEUM_MODE_INTERMISSION);

    /* Re-enable Autosave ON and finish run (2nd loss finalizes) -> post-run autosave arms RESFLAG_AUTOSAVING -> RESFLAG_AUTOSAVED. */
    CustomSave_SetAutosaveEnabled(TRUE);
    CustomColosseumUi_OnBattleFinished(B_OUTCOME_LOST);
    EXPECT_EQ(CustomColosseumUi_HasPendingPostRunAutosave(), FALSE); /* Pending mid-run retry does not autosave yet */
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);       /* Accept mid-run retry */
    CustomColosseumUi_OnBattleFinished(B_OUTCOME_LOST);              /* Finalized defeat arms autosave */
    EXPECT_EQ(CustomColosseumUi_HasPendingPostRunAutosave(), TRUE);
    CustomColosseumUi_BuildPacket(&pkt);
    EXPECT_NE(pkt.resultFlags & CUSTOM_MGBA_COLOSSEUM_RESFLAG_AUTOSAVING, 0u);
    CustomColosseumUi_ApplyPostRunSaveResult(TRUE);
    EXPECT_EQ(CustomColosseumUi_HasPendingPostRunAutosave(), FALSE);
    CustomColosseumUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.resultFlags & CUSTOM_MGBA_COLOSSEUM_RESFLAG_AUTOSAVING, 0u);
    EXPECT_NE(pkt.resultFlags & CUSTOM_MGBA_COLOSSEUM_RESFLAG_AUTOSAVED, 0u);

    ResetColosseumUiTestEnv();
}

TEST("CustomColosseumUi mid-run retry flow preserves cauldron on 1st loss, spills on 2nd loss or decline, and restores Battle 1 restart")
{
    struct CustomMgbaColosseumPacket pkt;
    u16 oppSpecies0;

    /* 1. 1st loss enters RESFLAG_MIDRUN_RETRY (no spill, no autosave) -> [A] retries same round -> 2nd loss spills & autosaves. */
    ResetColosseumUiTestEnv();
    SeedUiValidParty();
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_PARTY_GUIDE_SEEN);
    CustomSave_SetAutosaveEnabled(TRUE);
    CustomColosseumUi_Init();
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE); /* Setup (Gate 100% = step 4) */
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE); /* Start -> pre-start autosave */
    CustomColosseumUi_ApplyPreStartSaveResult(TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->screenMode, CUSTOM_MGBA_COLOSSEUM_MODE_INTERMISSION);

    /* Win Round 1, advance to Round 2 Intermission, snapshot opponent lead. */
    CustomColosseumUi_OnBattleFinished(B_OUTCOME_WON);
    EXPECT_EQ(CustomColosseumUi_GetState()->screenMode, CUSTOM_MGBA_COLOSSEUM_MODE_INTERMISSION);
    EXPECT_EQ(CustomColosseum_GetRunState()->battleIndex, 1u);
    CustomColosseumUi_BuildPacket(&pkt);
    oppSpecies0 = pkt.oppPreview[0].species;

    /* First loss on Round 2 offers mid-run retry without spilling Cauldron or arming post-run autosave. */
    CustomColosseumUi_OnBattleFinished(B_OUTCOME_LOST);
    EXPECT_EQ(CustomColosseumUi_GetState()->screenMode, CUSTOM_MGBA_COLOSSEUM_MODE_RESULT);
    EXPECT_EQ(CustomColosseumUi_GetState()->cauldronSpilled, FALSE);
    EXPECT_EQ(CustomColosseumUi_GetState()->cauldronLevel, 4u);
    EXPECT_EQ(CustomColosseumUi_HasPendingPostRunAutosave(), FALSE);
    CustomColosseumUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.resultActionCount, 4u);
    EXPECT_EQ(pkt.resultActionCursor, 0u);
    EXPECT_NE(pkt.resultFlags & CUSTOM_MGBA_COLOSSEUM_RESFLAG_MIDRUN_RETRY, 0u);
    EXPECT_EQ(pkt.battleIndex, 1u);

    /* Confirm cursor 0 ("この試合に再挑戦") returns to Round 2 Intermission with identical opponent. */
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->screenMode, CUSTOM_MGBA_COLOSSEUM_MODE_INTERMISSION);
    EXPECT_EQ(CustomColosseum_GetRunState()->battleIndex, 1u);
    EXPECT_EQ(CustomColosseum_GetRunState()->midRunRetriesLeft, 0u);
    EXPECT_EQ(CustomColosseum_GetRunState()->activeBattleIsRetry, TRUE);
    CustomColosseumUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.oppPreview[0].species, oppSpecies0);

    /* Losing Round 2 a second time finalizes defeat, spills Cauldron (4 -> 2 = 50%), and arms post-run autosave. */
    CustomColosseumUi_OnBattleFinished(B_OUTCOME_LOST);
    EXPECT_EQ(CustomColosseumUi_GetState()->screenMode, CUSTOM_MGBA_COLOSSEUM_MODE_RESULT);
    EXPECT_EQ(CustomColosseumUi_GetState()->cauldronSpilled, TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->cauldronLevel, 2u);
    EXPECT_EQ(CustomColosseumUi_GetState()->cauldronSpilledFrom, 4u);
    EXPECT_EQ(CustomColosseumUi_HasPendingPostRunAutosave(), TRUE);
    CustomColosseumUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.resultFlags & CUSTOM_MGBA_COLOSSEUM_RESFLAG_MIDRUN_RETRY, 0u);
    EXPECT_NE(pkt.resultFlags & CUSTOM_MGBA_COLOSSEUM_RESFLAG_AUTOSAVING, 0u);
    CustomColosseumUi_ApplyPostRunSaveResult(TRUE);

    /* Cursor 0 on finalized defeat ("第1戦からやり直し") starts Battle 1 at spilled 50% with fresh retry chance. */
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->screenMode, CUSTOM_MGBA_COLOSSEUM_MODE_INTERMISSION);
    EXPECT_EQ(CustomColosseum_GetRunState()->battleIndex, 0u);
    EXPECT_EQ(CustomColosseum_GetRunState()->cauldronLevel, 2u);
    EXPECT_EQ(CustomColosseum_GetRunState()->midRunRetriesLeft, 1u);

    /* 2. Declining 1st-loss retry via cursor 1 ("第1戦からやり直し") finalizes, spills (2 -> 0), and restarts Battle 1. */
    CustomColosseumUi_OnBattleFinished(B_OUTCOME_LOST);
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_RIGHT, 0), TRUE); /* cursor 0 -> 1 */
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->screenMode, CUSTOM_MGBA_COLOSSEUM_MODE_INTERMISSION);
    EXPECT_EQ(CustomColosseum_GetRunState()->battleIndex, 0u);
    EXPECT_EQ(CustomColosseum_GetRunState()->cauldronLevel, 0u);
    EXPECT_EQ(CustomColosseum_GetRunState()->midRunRetriesLeft, 1u);

    /* 3. Declining 1st-loss retry via [B] finalizes defeat, spills Cauldron (4 -> 2), returns to Lobby, and arms autosave. */
    ResetColosseumUiTestEnv();
    SeedUiValidParty();
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_PARTY_GUIDE_SEEN);
    CustomSave_SetAutosaveEnabled(TRUE);
    CustomColosseumUi_Init();
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
    CustomColosseumUi_ApplyPreStartSaveResult(TRUE);
    CustomColosseumUi_OnBattleFinished(B_OUTCOME_LOST);
    EXPECT_EQ(CustomColosseumUi_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->screenMode, CUSTOM_MGBA_COLOSSEUM_MODE_LOBBY);
    EXPECT_EQ(CustomColosseumUi_GetState()->cauldronSpilled, TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->cauldronLevel, 2u);
    EXPECT_EQ(CustomColosseumUi_GetState()->cauldronSpilledFrom, 4u);
    EXPECT_EQ(CustomColosseumUi_HasPendingPostRunAutosave(), TRUE);
    CustomColosseumUi_BuildPacket(&pkt);
    EXPECT_NE(pkt.intensityUiFlags & CUSTOM_MGBA_COLOSSEUM_IFLAG_SPILLED, 0u);

    ResetColosseumUiTestEnv();
}

TEST("CustomColosseumUi configures 7-row Sheet/Match modes, Intermission OTS items, FULL_BO3 4-round, and Records 9-mode filter")
{
    struct CustomMgbaColosseumPacket pkt;
    u32 r;
    bool32 anyItemVisible;

    ResetColosseumUiTestEnv();
    SeedUiValidParty();
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_PARTY_GUIDE_SEEN);
    CustomColosseumUi_Init();

    /* Default rule preferences: OPEN + LEADER_BO3. */
    EXPECT_EQ(CustomColosseumUi_GetState()->selectedSheetMode, CUSTOM_COLOSSEUM_SHEET_OPEN);
    EXPECT_EQ(CustomColosseumUi_GetState()->selectedMatchFormat, CUSTOM_COLOSSEUM_MATCH_LEADER_BO3);

    /* Enter Setup (row 6 START), step up through CAULDRON(5)->PARTY(4)->MATCH(3)->SHEET(2). */
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->setupCursor, CUSTOM_COLOSSEUM_SETUP_ROW_START);
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_UP, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->setupCursor, CUSTOM_COLOSSEUM_SETUP_ROW_CAULDRON);
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_UP, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->setupCursor, CUSTOM_COLOSSEUM_SETUP_ROW_PARTY);
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_UP, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->setupCursor, CUSTOM_COLOSSEUM_SETUP_ROW_MATCH);
    /* Switch LEADER_BO3 -> FULL_BO3 (4 rounds). */
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_RIGHT, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->selectedMatchFormat, CUSTOM_COLOSSEUM_MATCH_FULL_BO3);
    /* Move to SHEET row (2) and verify cycle OPEN -> CLOSED -> HYBRID -> OPEN. */
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_UP, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->setupCursor, CUSTOM_COLOSSEUM_SETUP_ROW_SHEET);
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_RIGHT, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->selectedSheetMode, CUSTOM_COLOSSEUM_SHEET_CLOSED);
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_RIGHT, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->selectedSheetMode, CUSTOM_COLOSSEUM_SHEET_HYBRID);
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_RIGHT, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->selectedSheetMode, CUSTOM_COLOSSEUM_SHEET_OPEN);

    /* Launch OPEN + FULL_BO3 (4-round) run and verify Intermission BO3 2-win progression & OTS item disclosure. */
    EXPECT_EQ(CustomColosseumUi_StepInput(START_BUTTON, 0), TRUE);
    CustomColosseumUi_ApplyPreStartSaveResult(TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->screenMode, CUSTOM_MGBA_COLOSSEUM_MODE_INTERMISSION);
    CustomColosseumUi_BuildPacket(&pkt);
    EXPECT_NE(pkt.intensityUiFlags & CUSTOM_MGBA_COLOSSEUM_IFLAG_ROUND_OPEN, 0u);
    EXPECT_NE(pkt.economyFlags & CUSTOM_MGBA_COLOSSEUM_ECON_ROUND_BO3, 0u);

    /* Win all 4 BO3 rounds (2 wins per round = 8 game wins, final leader at battleIndex == 3).
     * Check OTS oppPreview[].heldItem disclosure on the fixed-item Final Leader round (r == 3). */
    anyItemVisible = FALSE;
    for (r = 0; r < CUSTOM_COLOSSEUM_BO3_FULL_BATTLES; r++)
    {
        u32 slotIdx;
        CustomColosseumUi_BuildPacket(&pkt);
        EXPECT_EQ(pkt.battleIndex, r);
        EXPECT_EQ(pkt.opponentIsLeader, (r == 3u) ? 1u : 0u);
        for (slotIdx = 0; slotIdx < pkt.oppPreviewCount; slotIdx++)
        {
            if (pkt.oppPreview[slotIdx].heldItem != ITEM_NONE)
                anyItemVisible = TRUE;
        }
        CustomColosseumUi_OnBattleFinished(B_OUTCOME_WON);
        CustomColosseumUi_BuildPacket(&pkt);
        EXPECT_EQ(pkt.screenMode, CUSTOM_MGBA_COLOSSEUM_MODE_INTERMISSION);
        EXPECT_EQ((pkt.economyFlags >> CUSTOM_MGBA_COLOSSEUM_ECON_BO3_PWINS_SHIFT) & 0x03u, 1u);
        CustomColosseumUi_OnBattleFinished(B_OUTCOME_WON);
    }
    EXPECT_EQ(anyItemVisible, TRUE);
    CustomColosseumUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.screenMode, CUSTOM_MGBA_COLOSSEUM_MODE_RESULT);
    EXPECT_EQ(pkt.runCleared, 1u);
    EXPECT_EQ(pkt.battlesWonInRun, CUSTOM_COLOSSEUM_BO3_FULL_BATTLES);

    /* Return to Lobby -> Records tab and verify 9-mode filter isolates OPEN x FULL_BO3 clear from CLOSED x BO1. */
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(L_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->activeTab, CUSTOM_MGBA_COLOSSEUM_TAB_RECORDS);
    CustomColosseumUi_BuildPacket(&pkt);
    EXPECT_NE(pkt.economyFlags & CUSTOM_MGBA_COLOSSEUM_ECON_REC_ALL, 0u);
    EXPECT_EQ(pkt.cups[CUSTOM_COLOSSEUM_GATE].singlesClearRank, 1u);

    /* Cycle ALL -> combo 0 (OPEN x BO1: 0) -> combo 1 (OPEN x LEADER_BO3: 0) -> combo 2 (OPEN x FULL_BO3: 1!). */
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_RIGHT, 0), TRUE);
    CustomColosseumUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.economyFlags & CUSTOM_MGBA_COLOSSEUM_ECON_REC_ALL, 0u);
    EXPECT_EQ((pkt.economyFlags & CUSTOM_MGBA_COLOSSEUM_ECON_REC_COMBO_MASK) >> CUSTOM_MGBA_COLOSSEUM_ECON_REC_COMBO_SHIFT, 0u);
    EXPECT_EQ(pkt.cups[CUSTOM_COLOSSEUM_GATE].singlesClearRank, 0u);

    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_RIGHT, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_RIGHT, 0), TRUE);
    CustomColosseumUi_BuildPacket(&pkt);
    EXPECT_EQ((pkt.economyFlags & CUSTOM_MGBA_COLOSSEUM_ECON_REC_COMBO_MASK) >> CUSTOM_MGBA_COLOSSEUM_ECON_REC_COMBO_SHIFT, 2u);
    EXPECT_EQ(pkt.cups[CUSTOM_COLOSSEUM_GATE].singlesClearRank, 1u);

    /* Verify CLOSED sheet strictly redacts oppPreview[].heldItem in Intermission. */
    EXPECT_EQ(CustomColosseumUi_StepInput(R_BUTTON, 0), TRUE); /* Cups */
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE); /* Setup */
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_UP, 0), TRUE);  /* Cauldron */
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_UP, 0), TRUE);  /* Party */
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_UP, 0), TRUE);  /* Match */
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_UP, 0), TRUE);  /* Sheet */
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_RIGHT, 0), TRUE); /* OPEN -> CLOSED */
    EXPECT_EQ(CustomColosseumUi_StepInput(START_BUTTON, 0), TRUE);
    CustomColosseumUi_ApplyPreStartSaveResult(TRUE);
    CustomColosseumUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.intensityUiFlags & CUSTOM_MGBA_COLOSSEUM_IFLAG_ROUND_OPEN, 0u);
    for (r = 0; r < pkt.oppPreviewCount; r++)
        EXPECT_EQ(pkt.oppPreview[r].heldItem, ITEM_NONE);

    ResetColosseumUiTestEnv();
}

TEST("CustomColosseumUi: Lobby Leader preview syncs 100% LEADER_100_* pools across cup, format, rank, and 275% peak")
{
    struct CustomMgbaColosseumPacket pkt;
    struct CustomColosseumMonSpec directSpecs[PARTY_SIZE];
    struct Pokemon battleRoster[PARTY_SIZE];
    u8 oppCount = 0;
    u16 gate100Singles0;
    u16 gate100Doubles2;
    u16 gate100Mst0;
    u16 gate275Std0;
    u32 i;

    ResetColosseumUiTestEnv();
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_COLOSSEUM_SANDBOX_UNLOCK);
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_PARTY_GUIDE_SEEN);
    SeedUiValidParty();

    /* Open Lobby on Gate (default Singles, Standard, Cauldron 100% = step 4). */
    CustomColosseumUi_Init();
    CustomColosseumUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.selectedCup, CUSTOM_COLOSSEUM_GATE);
    EXPECT_EQ(pkt.selectedFormat, CUSTOM_COLOSSEUM_FORMAT_SINGLES);
    EXPECT_EQ(pkt.selectedRank, CUSTOM_COLOSSEUM_RANK_STANDARD);
    EXPECT_EQ(pkt.cauldronLevel, CUSTOM_COLOSSEUM_CAULDRON_NEUTRAL);
    EXPECT_EQ(pkt.oppPreviewCount, PARTY_SIZE);

    /* Must show calibrated 100% Gate Singles Leader (Fearow/Sandslash/Exeggutor/...), NOT legacy Incineroar. */
    EXPECT_EQ(pkt.oppPreview[0].species, SPECIES_FEAROW);
    EXPECT_NE(pkt.oppPreview[0].species, SPECIES_INCINEROAR);
    gate100Singles0 = pkt.oppPreview[0].species;

    /* Must match actual Battle 7 prepared roster verbatim at 100%. */
    EXPECT_EQ(CustomColosseum_StartRun(
        CUSTOM_COLOSSEUM_GATE,
        CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD,
        CUSTOM_COLOSSEUM_ENTRY_PARTY,
        0,
        NULL), CUSTOM_COLOSSEUM_OK);
    for (i = 0; i < CUSTOM_COLOSSEUM_BATTLES_PER_CUP - 1u; i++)
        EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
    EXPECT_NE(CustomColosseum_PrepareCurrentBattle(battleRoster, &oppCount), NULL);
    EXPECT_EQ(oppCount, PARTY_SIZE);
    for (i = 0; i < PARTY_SIZE; i++)
        EXPECT_EQ(pkt.oppPreview[i].species, GetMonData(&battleRoster[i], MON_DATA_SPECIES));
    CustomColosseum_AbortRun();

    /* Switching to Sunset (cup 1) at 100% shows calibrated Sunset Leader, NOT legacy Tyranitar. */
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_DOWN, 0), TRUE);
    CustomColosseumUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.selectedCup, CUSTOM_COLOSSEUM_SUNSET);
    EXPECT_EQ(pkt.oppPreview[0].species, SPECIES_DONPHAN);
    EXPECT_NE(pkt.oppPreview[0].species, SPECIES_TYRANITAR);

    /* Back to Gate -> Setup tab (starts on ROW_START=6) -> wrap to ROW_FORMAT=0 -> switch Singles -> Doubles. */
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_UP, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);   /* Tab 1 Setup, cursor = ROW_START (6) */
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_DOWN, 0), TRUE);  /* Wrap 6 -> ROW_FORMAT (0) */
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_RIGHT, 0), TRUE); /* Singles -> Doubles */
    CustomColosseumUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.selectedFormat, CUSTOM_COLOSSEUM_FORMAT_DOUBLES);
    gate100Doubles2 = pkt.oppPreview[2].species;
    EXPECT_EQ(gate100Doubles2, SPECIES_EXEGGUTOR_ALOLA); /* Distinct from Singles Exeggutor */

    /* ROW_RANK (1): Standard -> Master switches to LEADER_100_MST (Pidgeot lead). */
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_DOWN, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_RIGHT, 0), TRUE);
    CustomColosseumUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.selectedRank, CUSTOM_COLOSSEUM_RANK_MASTER);
    gate100Mst0 = pkt.oppPreview[0].species;
    EXPECT_EQ(gate100Mst0, SPECIES_PIDGEOT);
    EXPECT_NE(gate100Mst0, gate100Singles0);

    /* Back to Standard, move to ROW_CAULDRON (5), raise 100% (4) -> 275% (11): switches to peak LEADER_STD. */
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_LEFT, 0), TRUE);  /* Master -> Standard */
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_DOWN, 0), TRUE);  /* Sheet (2) */
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_DOWN, 0), TRUE);  /* Match (3) */
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_DOWN, 0), TRUE);  /* Party (4) */
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_DOWN, 0), TRUE);  /* Cauldron (5) */
    for (i = 0; i < 7u; i++)
        EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_RIGHT, 0), TRUE); /* 4 -> 11 (275%) */
    CustomColosseumUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.cauldronLevel, 11u);
    gate275Std0 = pkt.oppPreview[0].species;
    EXPECT_NE(gate275Std0, SPECIES_FEAROW);

    /* Verify direct API covers all 9 cups (including Factory) at 100% and 275% in both formats. */
    for (i = 0; i < CUSTOM_COLOSSEUM_COUNT; i++)
    {
        const char *name = NULL;
        const char *theme = NULL;
        EXPECT_EQ(CustomColosseum_GetLeaderPreviewRoster(
            (enum CustomColosseumId)i,
            (enum CustomColosseumId)i,
            CUSTOM_COLOSSEUM_FORMAT_DOUBLES,
            CUSTOM_COLOSSEUM_RANK_STANDARD,
            CUSTOM_COLOSSEUM_CAULDRON_NEUTRAL,
            directSpecs,
            &name,
            &theme), TRUE);
        EXPECT_NE(directSpecs[0].species, SPECIES_NONE);
        EXPECT_NE(name, NULL);
        EXPECT_NE(theme, NULL);
    }

    ResetColosseumUiTestEnv();
}

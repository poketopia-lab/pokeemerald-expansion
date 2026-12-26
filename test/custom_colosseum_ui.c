#include "global.h"
#include "item.h"
#include "constants/battle.h"
#include "custom/colosseum.h"
#include "custom/colosseum_ui.h"
#include "custom/economy.h"
#include "custom/mgba_ext.h"
#include "custom/owned_items.h"
#include "custom/poketopia_home.h"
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
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_UP, 0), TRUE); /* row 4 (Cauldron) */
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_UP, 0), TRUE); /* row 3 (Index) */
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_UP, 0), TRUE); /* row 2 (Source) */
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
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_UP, 0), TRUE); /* row 4 (Cauldron) */
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_UP, 0), TRUE); /* row 3 (Index) */
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_UP, 0), TRUE); /* row 2 (Source) */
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

    /* Start another run and confirm 2-step retire (B -> B) ends cleanly on Result screen with 4-option retry bar */
    EXPECT_EQ(CustomColosseumUi_StepInput(START_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->screenMode, CUSTOM_MGBA_COLOSSEUM_MODE_INTERMISSION);
    EXPECT_EQ(CustomColosseumUi_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->screenMode, CUSTOM_MGBA_COLOSSEUM_MODE_RESULT);
    EXPECT_EQ(CustomColosseum_GetRunState()->runFailed, TRUE);
    EXPECT_EQ(CustomColosseum_GetBp(), 34);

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

TEST("CustomColosseumUi Phase C drives Cauldron setup, extraCups[3], Survival supply [Y], and Neon 2-step trade [Y]")
{
    struct CustomMgbaColosseumPacket pkt;
    struct Pokemon postBattle[3];
    u8 picked[3] = { 0, 1, 2 };
    u16 lowHp = 25u;
    u32 i;

    ResetColosseumUiTestEnv();
    CustomColosseum_SetSandboxUnlocked(TRUE);
    CustomColosseumUi_Init();

    /* 1. Verify extraCups[0..2] serialize cups[5..7] unlocked state cleanly. */
    CustomColosseumUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.extraCups[0].unlocked, 1u);
    EXPECT_EQ(pkt.extraCups[1].unlocked, 1u);
    EXPECT_EQ(pkt.extraCups[2].unlocked, 1u);

    /* 2. Navigate to Setup Row 4 (Cauldron), bump to Lv.4, start Gate run, win 1, voluntary retire keeps 2.5x! */
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->setupCursor, CUSTOM_COLOSSEUM_SETUP_ROW_START);
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_UP, 0), TRUE); /* row 4: Cauldron */
    EXPECT_EQ(CustomColosseumUi_GetState()->setupCursor, CUSTOM_COLOSSEUM_SETUP_ROW_CAULDRON);
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_LEFT, 0), TRUE); /* wrap 0 -> 4 */
    EXPECT_EQ(CustomColosseumUi_GetState()->cauldronLevel, 4u);

    /* Switch source to Rental 0 and launch run. */
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_UP, 0), TRUE); /* row 3 */
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_UP, 0), TRUE); /* row 2 */
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_LEFT, 0), TRUE); /* Rental */
    EXPECT_EQ(CustomColosseumUi_StepInput(START_BUTTON, 0), TRUE);
    CustomColosseumUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.screenMode, CUSTOM_MGBA_COLOSSEUM_MODE_INTERMISSION);
    EXPECT_EQ(pkt.cauldronLevel, 4u);

    /* Win Round 1 (+5 BP = 2.5x of 2 BP), then voluntary B->B retire keeps 5 BP (no clawback!). */
    CustomColosseumUi_OnBattleFinished(B_OUTCOME_WON);
    EXPECT_EQ(CustomColosseum_GetBp(), 5u);
    EXPECT_EQ(CustomColosseumUi_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(B_BUTTON, 0), TRUE);
    CustomColosseumUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.screenMode, CUSTOM_MGBA_COLOSSEUM_MODE_RESULT);
    EXPECT_EQ(CustomColosseum_GetBp(), 5u);
    EXPECT_EQ(pkt.phaseCFlags & CUSTOM_MGBA_COLOSSEUM_PFLAG_CAULDRON_CLAWBACK, 0u);

    /* Start again with Cauldron Lv.4, win Round 1 (+5 BP -> 10 BP), then LOSE Round 2 -> claws back +3 BP bonus! */
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE); /* Immediate rematch */
    CustomColosseumUi_OnBattleFinished(B_OUTCOME_WON);
    EXPECT_EQ(CustomColosseum_GetBp(), 10u);
    CustomColosseumUi_OnBattleFinished(B_OUTCOME_LOST);
    CustomColosseumUi_BuildPacket(&pkt);
    EXPECT_EQ(CustomColosseum_GetBp(), 7u); /* 5 previous + 2 base 1.0x */
    EXPECT_NE(pkt.phaseCFlags & CUSTOM_MGBA_COLOSSEUM_PFLAG_CAULDRON_CLAWBACK, 0u);

    /* 3. Survival Colosseum [6]: [Y] opens Supply picker, A applies HP_HALF and decrements healsLeft. */
    ResetColosseumUiTestEnv();
    CustomColosseum_SetSandboxUnlocked(TRUE);
    CustomColosseumUi_Init();
    /* Select Survival (cup 6: 2x DPAD_UP from 0 -> 7 -> 6). */
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_UP, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_UP, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_GetState()->selectedCup, CUSTOM_COLOSSEUM_SURVIVAL);
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_UP, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_UP, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_UP, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_LEFT, 0), TRUE); /* Rental */
    EXPECT_EQ(CustomColosseumUi_StepInput(START_BUTTON, 0), TRUE);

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
    CustomColosseumUi_Init();
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_UP, 0), TRUE); /* cup 7 = Neon */
    EXPECT_EQ(CustomColosseumUi_GetState()->selectedCup, CUSTOM_COLOSSEUM_NEON);
    EXPECT_EQ(CustomColosseumUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_UP, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_UP, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_UP, 0), TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(DPAD_LEFT, 0), TRUE); /* Rental */
    EXPECT_EQ(CustomColosseumUi_StepInput(START_BUTTON, 0), TRUE);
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

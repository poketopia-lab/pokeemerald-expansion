#include "global.h"
#include "money.h"
#include "pokemon.h"
#include "constants/battle.h"
#include "constants/species.h"
#include "custom/colosseum.h"
#include "custom/economy.h"
#include "custom/mgba_ext.h"
#include "custom/poketopia_home.h"
#include "custom/quest.h"
#include "custom/quest_ui.h"
#include "custom/save_data.h"
#include "custom/scout.h"
#include "test/test.h"

#if CUSTOM_QUEST && CUSTOM_MGBA_EXT

static void ResetQuestUiTestEnv(void)
{
    CustomSave_InitDefaults();
    SetMoney(&gSaveBlock1Ptr->money, 0);
    ZeroPlayerPartyMons();
    CustomQuest_ClearPendingToasts();
}

TEST("CustomQuestUi HPTE (464 B) and HPTF (64 B) ABIs match spec and Home ZL opens Quest Board")
{
    struct CustomMgbaHomePacket homePkt;
    struct CustomMgbaQuestUiPacket uiPkt;
    struct CustomMgbaQuestToastPacket toastPkt;

    EXPECT_EQ(sizeof(struct CustomMgbaQuestRow), 12u);
    EXPECT_EQ(sizeof(struct CustomMgbaQuestDetail), 20u);
    EXPECT_EQ(sizeof(struct CustomMgbaQuestUiPacket), 464u);
    EXPECT_EQ(sizeof(struct CustomMgbaQuestToastPacket), 64u);
    EXPECT_EQ(sizeof(struct CustomMgbaHomePacket), 464u);

    ResetQuestUiTestEnv();

    // Complete 2 quests (Q01 onboarding + Q02 first win) and inspect HPTC summary fields.
    CustomHome_NotifyOpeningComplete(TRUE, "OK");
    gSaveBlock3Ptr->custom.colosseum.totalWins = 1;
    EXPECT_EQ(CustomQuest_EvaluateAndNotify(), 1u);

    CustomHome_Init();
    CustomHome_BuildPacket(&homePkt);
    EXPECT_EQ(homePkt.questActiveTotal, CUSTOM_QUEST_ACTIVE_COUNT);
    EXPECT_EQ(homePkt.questCompletedCount, 2u);
    EXPECT_EQ(homePkt.questClaimableCount, 2u);
    EXPECT_EQ(homePkt.questCompletionPercent, 4u);
    EXPECT_EQ(homePkt.questFeaturedId, 0u);
    EXPECT_EQ(homePkt.questFeaturedState, CUSTOM_QUEST_STATE_CLAIMABLE);

    // Pressing [ZL] on HPTC Home queues CUSTOM_HOME_ACTION_QUESTS even in Stage 1.
    EXPECT(CustomHome_StepInput(0, CUSTOM_MGBA_VKEY_ZL));
    EXPECT_EQ(CustomHome_ConsumePendingAction(), CUSTOM_HOME_ACTION_QUESTS);

    // HPTF publish stamps invariants into static EWRAM buffer cleanly.
    memset(&toastPkt, 0, sizeof(toastPkt));
    toastPkt.batchSeq = 7;
    toastPkt.count = 2;
    toastPkt.totalClaimable = 2;
    toastPkt.completedCount = 2;
    toastPkt.totalActiveQuests = CUSTOM_QUEST_ACTIVE_COUNT;
    toastPkt.questIds[0] = 0;
    toastPkt.questIds[1] = 1;
    CustomMgbaExt_PublishQuestToast(&toastPkt);
    EXPECT_EQ(CustomMgbaExt_GetLastQuestToastPacket()->magic, CUSTOM_MGBA_EXT_QUEST_TOAST_MAGIC);
    EXPECT_EQ(CustomMgbaExt_GetLastQuestToastPacket()->screenId, CUSTOM_MGBA_CMD_QUEST_TOAST_V1);
    EXPECT_EQ(CustomMgbaExt_GetLastQuestToastPacket()->count, 2u);

    // Quest Board defaults to CLAIMABLE tab when claimable rewards exist.
    CustomQuestUi_Init();
    CustomQuestUi_BuildPacket(&uiPkt);
    EXPECT_EQ(uiPkt.magic, CUSTOM_MGBA_EXT_QUEST_UI_MAGIC);
    EXPECT_EQ(uiPkt.screenId, CUSTOM_MGBA_CMD_QUEST_UI_V1);
    EXPECT_EQ(uiPkt.tab, CUSTOM_QUEST_TAB_CLAIMABLE);
    EXPECT_EQ(uiPkt.filteredTotal, 2u);
    EXPECT_EQ(uiPkt.visibleCount, 2u);
    EXPECT_EQ(uiPkt.focused.questId, 0u);
    EXPECT_EQ(uiPkt.focused.state, CUSTOM_QUEST_STATE_CLAIMABLE);
}

TEST("CustomQuestUi handles tabs, individual A claim, bulk X claim-all, Y pin, and B close")
{
    struct CustomMgbaQuestUiPacket pkt;

    ResetQuestUiTestEnv();

    // Satisfy 4 opening quests simultaneously (Q01, Q02, Q03, Q05) and verify cascade SE timer.
    gSaveBlock3Ptr->custom.colosseum.totalWins = 1;
    CustomQuest_BattleBegin();
    CustomQuest_BattleRecordSuperEffectiveKo();
    EXPECT_EQ(CustomQuest_BattleFinish(B_OUTCOME_WON), 4u);
    EXPECT_EQ(CustomQuest_GetPendingSeCount(), 3u);

    // Advancing 64 frames triggers next cascade SE chime cleanly.
    for (u32 f = 0; f < 64u; f++)
        CustomQuest_TickToastSe();
    EXPECT_EQ(CustomQuest_GetPendingSeCount(), 2u);

    // Open Quest Board -> defaults to CLAIMABLE tab with 4 rows.
    CustomQuestUi_Init();
    CustomQuestUi_SyncInitialVkeys(0);

    // [Y] pins Q01 (id 0), second [Y] unpins it; pin Q02 (id 1) via Down + Y.
    EXPECT(CustomQuestUi_StepInput(DPAD_DOWN, 0));
    EXPECT(CustomQuestUi_StepInput(0, CUSTOM_MGBA_VKEY_Y));
    EXPECT_EQ(CustomQuest_GetPinnedQuestId(), 1u);
    EXPECT(CustomQuestUi_StepInput(0, 0)); // release Y
    EXPECT(CustomQuestUi_StepInput(0, CUSTOM_MGBA_VKEY_Y));
    EXPECT_EQ(CustomQuest_GetPinnedQuestId(), CUSTOM_QUEST_ID_NONE);

    // [A] claims Q02 individually (+¥2,000 / +10 BP).
    EXPECT(CustomQuestUi_StepInput(A_BUTTON, 0));
    EXPECT_EQ(CustomQuest_IsClaimed(1), TRUE);
    EXPECT_EQ(CustomColosseum_GetBp(), 10u);
    EXPECT_EQ(CustomEconomy_GetMoney(), 2000u);
    EXPECT_EQ(CustomQuest_CountClaimable(), 3u);

    // [X] claims all remaining 3 quests atomically (+¥1,000+1,500+2,000 = ¥4,500 / +5+5+10 = 20 BP).
    EXPECT(CustomQuestUi_StepInput(0, CUSTOM_MGBA_VKEY_X));
    EXPECT_EQ(CustomQuest_CountClaimable(), 0u);
    EXPECT_EQ(CustomColosseum_GetBp(), 30u);
    EXPECT_EQ(CustomEconomy_GetMoney(), 6500u);
    CustomQuestUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.statusCode, CUSTOM_QUEST_UI_STATUS_CLAIM);
    EXPECT_EQ(pkt.lastClaimedCount, 3u);
    EXPECT_EQ(pkt.lastClaimedBp, 20u);
    EXPECT_EQ(pkt.lastClaimedMoney, 4500u);
    EXPECT_EQ(pkt.filteredTotal, 0u);

    // [R] switches from CLAIMABLE (0) to ALL (1) with all 50 quests ordered ACTIVE before COMPLETED.
    EXPECT(CustomQuestUi_StepInput(R_BUTTON, 0));
    CustomQuestUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.tab, CUSTOM_QUEST_TAB_ALL);
    EXPECT_EQ(pkt.filteredTotal, CUSTOM_QUEST_ACTIVE_COUNT);
    EXPECT_EQ(pkt.visibleCount, CUSTOM_MGBA_QUEST_UI_VISIBLE_ROWS);
    EXPECT_EQ(pkt.rows[0].state, CUSTOM_QUEST_STATE_ACTIVE);

    // [B] closes the overlay cleanly.
    EXPECT_EQ(CustomQuestUi_StepInput(B_BUTTON, 0), FALSE);
}

TEST("CustomQuest Step 2 hooks auto-complete Colosseum, Shop, Cauldron, Survival, and Scout quests")
{
    struct CustomBattleRuleResult ruleRes;
    enum CustomScoutGrantDest dest;
    u16 i;
    u16 catalogCount;
    u16 unlockedIdx = 0;
    bool32 foundUnlocked = FALSE;

    ResetQuestUiTestEnv();
    CustomColosseum_AddBp(100);
    CustomEconomy_AddMoney(50000);

    // Purchasing an individual BP battle item triggers Q32 (id 32) automatically.
    EXPECT_EQ(CustomColosseum_PurchaseBattleItem(ITEM_STICKY_BARB), CUSTOM_COLOSSEUM_OK);
    EXPECT_EQ(CustomQuest_IsCompleted(32), TRUE);

    // Direct Scout triggers Q29 (id 28) automatically.
    catalogCount = CustomScout_GetCatalogCount();
    for (i = 0; i < catalogCount; i++)
    {
        const struct CustomScoutEntry *entry = CustomScout_GetCatalogEntry(i);
        if (entry != NULL && CustomScout_IsEntryUnlocked(i) && CustomScout_IsSpeciesInActivePool(entry->species))
        {
            unlockedIdx = i;
            foundUnlocked = TRUE;
            break;
        }
    }
    EXPECT_EQ(foundUnlocked, TRUE);
    if (CustomEconomy_GetMoney() < CustomScout_GetDirectBaseCost(unlockedIdx))
        CustomEconomy_AddMoney(CustomScout_GetDirectBaseCost(unlockedIdx) - CustomEconomy_GetMoney());
    EXPECT_EQ(CustomScout_PurchaseDirect(unlockedIdx, &dest, NULL, NULL, NULL), CUSTOM_SCOUT_OK);
    EXPECT_EQ(CustomQuest_GetCounter(CUSTOM_QUEST_CTR_SCOUT_COUNT), 1u);
    EXPECT_EQ(CustomQuest_IsCompleted(28), TRUE);

    // Starting a Gate Colosseum run at 125% intensity (step 5, unlocked via Sandbox) + winning 1 battle
    // records Cauldron win and cascades Q02, Q04 (Tera), Q05 (Deathless), Q07, Q27!
    CustomColosseum_BuildRentalTeam(0, CUSTOM_COLOSSEUM_GIMMICKS_TERA_ONLY, gParties[B_TRAINER_PLAYER]);
    CalculatePlayerPartyCount();
    CustomColosseum_SetSandboxUnlocked(TRUE);
    gSaveBlock3Ptr->custom.colosseum.cups[CUSTOM_COLOSSEUM_GATE].singlesClearRank = 1;
    EXPECT_EQ(CustomColosseum_StartRunWithCauldron(
        CUSTOM_COLOSSEUM_GATE,
        CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD,
        CUSTOM_COLOSSEUM_ENTRY_PARTY,
        0,
        5u,
        &ruleRes), CUSTOM_COLOSSEUM_OK);
    CustomQuest_BattleBegin();
    CustomQuest_BattleRecordGimmick(GIMMICK_TERA);
    EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
    EXPECT_EQ(CustomQuest_GetCounter(CUSTOM_QUEST_CTR_CAULDRON_WINS), 1u);
    EXPECT_EQ(CustomQuest_IsCompleted(1), TRUE);  /* Q02: 1st win */
    EXPECT_EQ(CustomQuest_IsCompleted(3), TRUE);  /* Q04: Tera win */
    EXPECT_EQ(CustomQuest_IsCompleted(4), TRUE);  /* Q05: Deathless win */
    EXPECT_EQ(CustomQuest_IsCompleted(6), TRUE);  /* Q07: Gate clear */
    EXPECT_EQ(CustomQuest_IsCompleted(26), TRUE); /* Q27: Cauldron Lv.1 win (cascaded!) */
    CustomColosseum_AbortRun();
}

#endif // CUSTOM_QUEST && CUSTOM_MGBA_EXT

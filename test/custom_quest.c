#include "global.h"
#include "battle.h"
#include "money.h"
#include "pokemon.h"
#include "pokemon_storage_system.h"
#include "constants/battle.h"
#include "constants/pokemon.h"
#include "constants/species.h"
#include "custom/colosseum.h"
#include "custom/economy.h"
#include "custom/quest.h"
#include "custom/save_data.h"
#include "test/test.h"

#if CUSTOM_QUEST

static void ResetQuestTestEnv(void)
{
    CustomSave_InitDefaults();
    SetMoney(&gSaveBlock1Ptr->money, 0);
    ZeroPlayerPartyMons();
    CustomQuest_ClearPendingToasts();
}

TEST("CustomQuest catalog has 50 unique stable IDs with explicit condition strings")
{
    u8 seen[CUSTOM_QUEST_MAX_COUNT];
    u16 count = CustomQuest_GetCount();
    u16 i;

    memset(seen, 0, sizeof(seen));
    EXPECT_EQ(count, CUSTOM_QUEST_ACTIVE_COUNT);

    for (i = 0; i < count; i++)
    {
        const struct CustomQuestDef *def = CustomQuest_GetDefByIndex(i);
        EXPECT(def != NULL);
        EXPECT_LT(def->questId, CUSTOM_QUEST_MAX_COUNT);
        EXPECT_EQ(seen[def->questId], 0);
        seen[def->questId] = 1;
        EXPECT_LT(def->category, CUSTOM_QUEST_CAT_COUNT);
        EXPECT(def->nameUtf8 != NULL && def->nameUtf8[0] != '\0');
        EXPECT(def->conditionUtf8 != NULL && def->conditionUtf8[0] != '\0');
        EXPECT(def->rewardNoteUtf8 != NULL && def->rewardNoteUtf8[0] != '\0');
        if (def->prereqQuestId != CUSTOM_QUEST_ID_NONE)
            EXPECT(CustomQuest_GetDefById(def->prereqQuestId) != NULL);
    }

    EXPECT(CustomQuest_GetDefByIndex(count) == NULL);
    EXPECT(CustomQuest_GetDefById(CUSTOM_QUEST_ID_NONE) == NULL);
}

TEST("CustomQuest auto-completes multiple quests simultaneously and queues toast batches")
{
    struct CustomQuestToastBatch batch;
    struct CustomQuestProgress prog;
    u8 newly;

    ResetQuestTestEnv();

    // Simulate a strong opening win: 1st Colosseum win + Super-Effective KO + Tera + Deathless.
    gSaveBlock3Ptr->custom.colosseum.totalWins = 1;
    CustomQuest_BattleBegin();
    CustomQuest_BattleRecordGimmick(GIMMICK_TERA);
    CustomQuest_BattleRecordSuperEffectiveKo();
    newly = CustomQuest_BattleFinish(B_OUTCOME_WON);

    // Q01 (onboarding via history), Q02 (1st win), Q03 (SE KO), Q04 (Tera win), Q05 (Deathless)
    // must all complete simultaneously in a single event!
    EXPECT_EQ(newly, 5u);
    EXPECT_EQ(CustomQuest_CountCompleted(), 5u);
    EXPECT_EQ(CustomQuest_CountClaimable(), 5u);
    EXPECT_EQ(CustomQuest_GetState(0), CUSTOM_QUEST_STATE_CLAIMABLE);
    EXPECT_EQ(CustomQuest_GetState(1), CUSTOM_QUEST_STATE_CLAIMABLE);
    EXPECT_EQ(CustomQuest_GetState(2), CUSTOM_QUEST_STATE_CLAIMABLE);
    EXPECT_EQ(CustomQuest_GetState(3), CUSTOM_QUEST_STATE_CLAIMABLE);
    EXPECT_EQ(CustomQuest_GetState(4), CUSTOM_QUEST_STATE_CLAIMABLE);

    // Gate Clear (Q07, id 6) was LOCKED on Q02 and must now be ACTIVE.
    EXPECT_EQ(CustomQuest_GetState(6), CUSTOM_QUEST_STATE_ACTIVE);
    EXPECT_EQ(CustomQuest_GetProgress(6, &prog), TRUE);
    EXPECT_EQ(prog.state, CUSTOM_QUEST_STATE_ACTIVE);
    EXPECT_EQ(prog.targetValue, CUSTOM_COLOSSEUM_BATTLES_PER_CUP);

    // Verify top-right toast batch carries all 5 simultaneous completions.
    EXPECT_EQ(CustomQuest_HasPendingToast(), TRUE);
    EXPECT_EQ(CustomQuest_ConsumePendingToast(&batch), TRUE);
    EXPECT_EQ(batch.count, 5u);
    EXPECT_EQ(batch.totalClaimable, 5u);
    EXPECT_EQ(batch.completedCount, 5u);
    EXPECT_EQ(batch.totalActiveQuests, CUSTOM_QUEST_ACTIVE_COUNT);
    EXPECT_EQ(CustomQuest_HasPendingToast(), FALSE);
}

TEST("CustomQuest cascades completion-rate milestones and supports ClaimOne and ClaimAll")
{
    struct CustomQuestClaimSummary one;
    struct CustomQuestClaimSummary all;
    u8 newly;

    ResetQuestTestEnv();

    // Satisfy 13 base quests at once so Q47 (25% milestone, id 46) cascades in pass 2.
    gSaveBlock3Ptr->custom.colosseum.totalWins = 14;
    gSaveBlock3Ptr->custom.colosseum.currentStreak = 14;
    gSaveBlock3Ptr->custom.colosseum.cups[0].singlesClearRank = 1;
    gSaveBlock3Ptr->custom.colosseum.cups[1].singlesClearRank = 1;
    gSaveBlock3Ptr->custom.colosseum.cups[2].singlesClearRank = 1;
    gSaveBlock3Ptr->custom.colosseum.unlockFlags |= CUSTOM_COLOSSEUM_UNLOCK_PACK_CHOICE;
    CustomQuest_IncrementCounter(CUSTOM_QUEST_CTR_SUPER_EFF_KOS, 1);
    CustomQuest_IncrementCounter(CUSTOM_QUEST_CTR_TERA_WINS, 1);
    CustomQuest_IncrementCounter(CUSTOM_QUEST_CTR_DEATHLESS_WINS, 1);
    CustomQuest_IncrementCounter(CUSTOM_QUEST_CTR_SCOUT_COUNT, 1);
    CustomQuest_IncrementCounter(CUSTOM_QUEST_CTR_STATE_COMMITS, 1);
    CustomQuest_IncrementCounter(CUSTOM_QUEST_CTR_MOVE_COMMITS, 1);
    CustomQuest_IncrementCounter(CUSTOM_QUEST_CTR_SPARRING_COUNT, 1);

    newly = CustomQuest_EvaluateAll(FALSE, NULL);
    EXPECT_GE(newly, 14u);
    EXPECT_EQ(CustomQuest_IsCompleted(46), TRUE); /* Q47: 25% milestone */
    EXPECT_EQ(CustomQuest_GetCompletionPercent(), (u8)((CustomQuest_CountCompleted() * 100u) / CUSTOM_QUEST_ACTIVE_COUNT));

    // Claim Q02 individually and reject duplicate claim.
    EXPECT_EQ(CustomQuest_ClaimOne(1, &one), TRUE);
    EXPECT_EQ(one.claimedCount, 1u);
    EXPECT_EQ(one.totalBp, 10u);
    EXPECT_EQ(one.totalMoney, 2000u);
    EXPECT_EQ(CustomQuest_GetState(1), CUSTOM_QUEST_STATE_COMPLETED);
    EXPECT_EQ(CustomQuest_ClaimOne(1, &one), FALSE);

    // Claim all remaining rewards atomically.
    u16 beforeRemaining = CustomQuest_CountClaimable();
    EXPECT_GT(beforeRemaining, 0u);
    EXPECT_EQ(CustomQuest_ClaimAll(&all), (u8)beforeRemaining);
    EXPECT_EQ(CustomQuest_CountClaimable(), 0u);
    EXPECT_GT(all.totalBp, 0u);
    EXPECT_GT(all.totalMoney, 0u);
    EXPECT_EQ(CustomColosseum_GetBp(), (u16)(10u + all.totalBp));
    EXPECT_EQ(CustomEconomy_GetMoney(), 2000u + all.totalMoney);
    EXPECT_EQ(gSaveBlock3Ptr->custom.quest.lifetimeQuestBp, (u32)(10u + all.totalBp));
    EXPECT_EQ(gSaveBlock3Ptr->custom.quest.lifetimeQuestMoney, 2000u + all.totalMoney);
}

TEST("CustomQuest backfill silently marks v5 progress without emitting toast flood")
{
    u8 backfilled;

    ResetQuestTestEnv();
    gSaveBlock3Ptr->custom.colosseum.totalWins = 7;
    gSaveBlock3Ptr->custom.colosseum.currentStreak = 7;
    gSaveBlock3Ptr->custom.colosseum.cups[0].singlesClearRank = 1;
    gSaveBlock3Ptr->custom.colosseum.cups[0].doublesClearRank = 1;

    backfilled = CustomQuest_BackfillFromExistingSave();
    EXPECT_GE(backfilled, 4u);
    EXPECT_EQ(CustomQuest_IsCompleted(6), TRUE);  /* Gate Clear */
    EXPECT_EQ(CustomQuest_IsCompleted(42), TRUE); /* Both Formats Cup derived automatically */
    EXPECT_EQ(CustomQuest_CountClaimable(), backfilled);
    EXPECT_EQ(CustomQuest_HasPendingToast(), FALSE);
}

TEST("CustomQuest battle tracker ignores defeats and validates mono-type and Kanto-6 parties")
{
    struct Pokemon party[PARTY_SIZE];
    u32 i;

    ResetQuestTestEnv();

    // Defeat must not credit win counters.
    CustomQuest_BattleBegin();
    CustomQuest_BattleRecordGimmick(GIMMICK_MEGA);
    CustomQuest_BattleRecordSuperEffectiveKo();
    CustomQuest_BattleRecordOhkoKo();
    CustomQuest_BattleRecordPlayerFaint();
    EXPECT_EQ(CustomQuest_BattleFinish(B_OUTCOME_LOST), 0u);
    EXPECT_EQ(CustomQuest_GetCounter(CUSTOM_QUEST_CTR_MEGA_WINS), 0u);
    EXPECT_EQ(CustomQuest_GetCounter(CUSTOM_QUEST_CTR_SUPER_EFF_KOS), 0u);
    EXPECT_EQ(CustomQuest_GetCounter(CUSTOM_QUEST_CTR_OHKO_KOS), 0u);

    // Mono-Water 6-mon party check.
    memset(party, 0, sizeof(party));
    CreateMon(&party[0], SPECIES_BLASTOISE, 50, 0, OTID_STRUCT_PLAYER_ID);
    CreateMon(&party[1], SPECIES_LAPRAS, 50, 0, OTID_STRUCT_PLAYER_ID);
    CreateMon(&party[2], SPECIES_GYARADOS, 50, 0, OTID_STRUCT_PLAYER_ID);
    CreateMon(&party[3], SPECIES_VAPOREON, 50, 0, OTID_STRUCT_PLAYER_ID);
    CreateMon(&party[4], SPECIES_STARMIE, 50, 0, OTID_STRUCT_PLAYER_ID);
    CreateMon(&party[5], SPECIES_SLOWBRO, 50, 0, OTID_STRUCT_PLAYER_ID);
    EXPECT_EQ(CustomQuest_CheckMonoTypeParty(party, PARTY_SIZE), (1u << TYPE_WATER));
    EXPECT_EQ(CustomQuest_CheckKantoStarterParty(party, PARTY_SIZE), FALSE);

    // Kanto-6 starter party check (not mono-type, valid Kanto-6).
    CreateMon(&party[0], SPECIES_RAICHU, 50, 0, OTID_STRUCT_PLAYER_ID);
    CreateMon(&party[1], SPECIES_CHARIZARD, 50, 0, OTID_STRUCT_PLAYER_ID);
    CreateMon(&party[2], SPECIES_VENUSAUR, 50, 0, OTID_STRUCT_PLAYER_ID);
    CreateMon(&party[3], SPECIES_BLASTOISE, 50, 0, OTID_STRUCT_PLAYER_ID);
    CreateMon(&party[4], SPECIES_SNORLAX, 50, 0, OTID_STRUCT_PLAYER_ID);
    CreateMon(&party[5], SPECIES_LAPRAS, 50, 0, OTID_STRUCT_PLAYER_ID);
    EXPECT_EQ(CustomQuest_CheckMonoTypeParty(party, PARTY_SIZE), 0u);
    EXPECT_EQ(CustomQuest_CheckKantoStarterParty(party, PARTY_SIZE), TRUE);

    // Pinning and recommendation routing.
    EXPECT_EQ(CustomQuest_SetPinnedQuestId(5), TRUE);
    EXPECT_EQ(CustomQuest_GetRecommendedQuestId(), 5u);
    EXPECT_EQ(CustomQuest_SetPinnedQuestId(CUSTOM_QUEST_ID_NONE), TRUE);
    EXPECT_EQ(CustomQuest_GetRecommendedQuestId(), 0u);

    for (i = 0; i < PARTY_SIZE; i++)
        ZeroMonData(&party[i]);
}

#endif // CUSTOM_QUEST

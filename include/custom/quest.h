#ifndef GUARD_CUSTOM_QUEST_H
#define GUARD_CUSTOM_QUEST_H

#include "global.h"
#include "battle_gimmick.h"
#include "pokemon.h"
#include "custom/save_data.h"

/*
 * Poketopia Quest System core (SaveBlock3 v6, up to 128 persistent quests).
 *
 * Architecture & invariants:
 * - Replaces Gym Badge progression with explicit, data-driven quests whose
 *   exact completion conditions are displayed to the player.
 * - All unlocked quests evaluate concurrently (no active-slot cap), allowing
 *   2+ quests and milestone cascades to complete from a single battle or action.
 * - Newly completed quests are queued into compact EWRAM toast batches for
 *   non-blocking top-right HPTF notifications, while reward claims stay manual
 *   (individual [A] or claim-all [X]) so players collect accumulated payouts.
 * - Quest IDs [0..127] are stable across future edits: retire removed quests
 *   by leaving their ID unused rather than shifting existing IDs.
 */

#define CUSTOM_QUEST_ACTIVE_COUNT         50u
#define CUSTOM_QUEST_TOAST_BATCH_MAX      8u
#define CUSTOM_QUEST_TOAST_QUEUE_CAPACITY 4u

/*
 * High-level grouping tabs displayed in the HPTE Quest Board.
 */
enum CustomQuestCategory
{
    CUSTOM_QUEST_CAT_MAIN = 0,       /* Early start-dash & core progression */
    CUSTOM_QUEST_CAT_FACILITY = 1,   /* Per-Colosseum clears, Master & Cauldron */
    CUSTOM_QUEST_CAT_TRAINING = 2,   /* Scout, HPT3/HPT4 training, Teams, Box */
    CUSTOM_QUEST_CAT_CHALLENGE = 3,  /* Gimmicks, mono-type, Kanto-6 & streak rules */
    CUSTOM_QUEST_CAT_MILESTONE = 4,  /* Completion-rate milestones (25/50/75/100%) */
    CUSTOM_QUEST_CAT_COUNT = 5,
};

/*
 * 4-state lifecycle for each quest.
 */
enum CustomQuestState
{
    CUSTOM_QUEST_STATE_LOCKED = 0,    /* Prerequisite quest not yet completed */
    CUSTOM_QUEST_STATE_ACTIVE = 1,    /* Unlocked and auto-tracking progress */
    CUSTOM_QUEST_STATE_CLAIMABLE = 2, /* Completed; reward ready to claim */
    CUSTOM_QUEST_STATE_COMPLETED = 3, /* Completed and reward already claimed */
};

/*
 * Cumulative saturating u16 counters stored in SaveBlock3.custom.quest.counters[].
 */
enum CustomQuestCounterId
{
    CUSTOM_QUEST_CTR_TERA_WINS = 0,
    CUSTOM_QUEST_CTR_MEGA_WINS = 1,
    CUSTOM_QUEST_CTR_DMAX_WINS = 2,
    CUSTOM_QUEST_CTR_ZMOVE_WINS = 3,
    CUSTOM_QUEST_CTR_DEATHLESS_WINS = 4,
    CUSTOM_QUEST_CTR_SUPER_EFF_KOS = 5,
    CUSTOM_QUEST_CTR_OHKO_KOS = 6,
    CUSTOM_QUEST_CTR_CAULDRON_WINS = 7,
    CUSTOM_QUEST_CTR_CAULDRON_LV3_CLEARS = 8,
    CUSTOM_QUEST_CTR_CAULDRON_LV4_CLEARS = 9,
    CUSTOM_QUEST_CTR_SCOUT_COUNT = 10,
    CUSTOM_QUEST_CTR_STATE_COMMITS = 11,
    CUSTOM_QUEST_CTR_MOVE_COMMITS = 12,
    CUSTOM_QUEST_CTR_SPARRING_COUNT = 13,
    CUSTOM_QUEST_CTR_NEON_TRADES = 14,
    CUSTOM_QUEST_CTR_SURVIVAL_NO_SUPPLY_CLEARS = 15,
};

/* One-shot challenge bits stored in SaveBlock3.custom.quest.challengeFlags. */
#define CUSTOM_QUEST_CHAL_KANTO6_GATE_CLEAR  (1u << 0)
#define CUSTOM_QUEST_CHAL_BOTH_FORMATS_CUP   (1u << 1)
#define CUSTOM_QUEST_CHAL_DEATHLESS_7RUN     (1u << 2)
#define CUSTOM_QUEST_CHAL_RENTAL_4_USED      (1u << 3)

/* Quest-granted unlock/title bits stored in SaveBlock3.custom.quest.questUnlockFlags. */
#define CUSTOM_QUEST_UNLOCK_TITLE_FIVE_CUPS   (1u << 0)
#define CUSTOM_QUEST_UNLOCK_TITLE_NO_SUPPLY   (1u << 1)
#define CUSTOM_QUEST_UNLOCK_SPECIAL_ALL_8     (1u << 2)
#define CUSTOM_QUEST_UNLOCK_TITLE_ALL_MASTER  (1u << 3)
#define CUSTOM_QUEST_UNLOCK_TITLE_KANTO6      (1u << 4)
#define CUSTOM_QUEST_UNLOCK_SPECIAL_CAULDRON4 (1u << 5)
#define CUSTOM_QUEST_UNLOCK_SPECIAL_RENTAL_50 (1u << 6)
#define CUSTOM_QUEST_UNLOCK_SPECIAL_SCOUT_75  (1u << 7)
#define CUSTOM_QUEST_UNLOCK_TITLE_GRAND_100   (1u << 8)

/*
 * Data-driven rule evaluator types shared across all quests.
 */
enum CustomQuestRuleKind
{
    CUSTOM_QUEST_RULE_ONBOARDING_DONE = 0,   /* CUSTOM_SAVE_FLAG_ONBOARDING_DONE or history */
    CUSTOM_QUEST_RULE_TOTAL_WINS,            /* colosseum.totalWins >= targetValue */
    CUSTOM_QUEST_RULE_MAX_STREAK,            /* max(currentStreak, cup bestWins) >= targetValue */
    CUSTOM_QUEST_RULE_CUP_BEST_WINS,         /* cup[ruleParam] bestWins >= targetValue */
    CUSTOM_QUEST_RULE_CUP_RANK_CLEAR,        /* cup[ruleParam] clearRank >= targetValue (1=Std,2=Master) */
    CUSTOM_QUEST_RULE_CUP_MASK_CLEAR,        /* all cups in bitmask ruleParam have clearRank >= targetValue */
    CUSTOM_QUEST_RULE_COUNTER_AT_LEAST,      /* quest.counters[ruleParam] >= targetValue */
    CUSTOM_QUEST_RULE_PACK_COUNT,            /* unlocked BP item packs >= targetValue */
    CUSTOM_QUEST_RULE_FULL_TEAM_COUNT,       /* 6-mon configured battle teams >= targetValue */
    CUSTOM_QUEST_RULE_TOTAL_OWNED_MONS,      /* non-egg Party + PC mons >= targetValue */
    CUSTOM_QUEST_RULE_CHALLENGE_BIT,         /* (quest.challengeFlags & (1u << ruleParam)) != 0 */
    CUSTOM_QUEST_RULE_MONO_TYPE_ANY,         /* quest.monoTypeClearMask != 0 */
    CUSTOM_QUEST_RULE_COMPLETED_COUNT,       /* completed quests (excl. self) >= targetValue */
};

/*
 * Static ROM descriptor for one quest entry.
 * nameUtf8 and conditionUtf8 serve as the single source of truth for both
 * ROM-side inspection and host-side quests_ja.tsv generation.
 */
struct CustomQuestDef
{
    u8 questId;               /* Stable persistent bit index [0..127] */
    u8 category;              /* enum CustomQuestCategory */
    u8 prereqQuestId;         /* CUSTOM_QUEST_ID_NONE (0xFF) if unlocked from start */
    u8 ruleKind;              /* enum CustomQuestRuleKind */
    u16 ruleParam;            /* Cup ID, cup mask, counter ID, or challenge bit */
    u16 targetValue;          /* Target threshold for completion */
    u16 rewardBp;             /* BP granted when claimed */
    u16 rewardMoneyHundred;   /* Yen granted when claimed (in units of 100 yen) */
    u32 rewardUnlockBit;      /* Optional bit set in questUnlockFlags when claimed */
    const char *nameUtf8;
    const char *conditionUtf8;
    const char *rewardNoteUtf8;
};

/*
 * Evaluated progress snapshot for one quest.
 */
struct CustomQuestProgress
{
    u8 state;        /* enum CustomQuestState */
    u8 percent;      /* [0..100] */
    u16 currentValue;
    u16 targetValue;
};

/*
 * Single batch of simultaneously newly completed quests prepared for HPTF
 * top-right cascade toast rendering.
 */
struct CustomQuestToastBatch
{
    u16 batchSeq;
    u8 count;                                   /* [0..CUSTOM_QUEST_TOAST_BATCH_MAX] */
    u8 totalClaimable;
    u16 completedCount;
    u16 totalActiveQuests;
    u8 questIds[CUSTOM_QUEST_TOAST_BATCH_MAX];
    u8 categories[CUSTOM_QUEST_TOAST_BATCH_MAX];
    u16 rewardBp[CUSTOM_QUEST_TOAST_BATCH_MAX];
    u16 rewardMoneyHundred[CUSTOM_QUEST_TOAST_BATCH_MAX];
};

/*
 * Aggregated payout summary returned by CustomQuest_ClaimOne() / ClaimAll().
 */
struct CustomQuestClaimSummary
{
    u8 claimedCount;
    u16 totalBp;
    u32 totalMoney;
    u32 unlockMask;
};

/*
 * Transient per-battle tracker (16 B EWRAM) recording battle conditions before
 * committing win-only counters on battle completion.
 */
struct CustomQuestBattleTracker
{
    bool8 active;
    bool8 playerFainted;
    u8 usedGimmickMask;     /* Bitmask of (1u << enum Gimmick) used by player */
    u8 reserved;
    u16 superEffectiveKos;  /* Player super-effective KOs accrued this battle */
    u16 ohkoKos;            /* Player full-HP one-hit KOs accrued this battle */
    u32 pad[2];
};

#if CUSTOM_QUEST

/* -------------------------------------------------------------------------
 * Catalog queries
 * ------------------------------------------------------------------------- */

/*
 * Returns the number of active quest definitions in the ROM catalog.
 */
u16 CustomQuest_GetCount(void);

/*
 * Returns the quest definition at catalog position `index` [0..GetCount()-1],
 * or NULL if out of range.
 */
const struct CustomQuestDef *CustomQuest_GetDefByIndex(u16 index);

/*
 * Returns the quest definition matching stable `questId` [0..127], or NULL if
 * no active quest owns that ID.
 */
const struct CustomQuestDef *CustomQuest_GetDefById(u8 questId);

/* -------------------------------------------------------------------------
 * State, progress, completion rate & pin queries
 * ------------------------------------------------------------------------- */

/*
 * Returns TRUE iff `questId` [0..127] is marked completed in SaveBlock3.
 * Returns FALSE when SaveBlock3 is invalid or `questId` is out of range.
 */
bool32 CustomQuest_IsCompleted(u8 questId);

/*
 * Returns TRUE iff `questId` [0..127] has had its reward claimed in SaveBlock3.
 * Returns FALSE when SaveBlock3 is invalid or `questId` is out of range.
 */
bool32 CustomQuest_IsClaimed(u8 questId);

/*
 * Returns the 4-state lifecycle value (LOCKED / ACTIVE / CLAIMABLE / COMPLETED)
 * for `questId`, or CUSTOM_QUEST_STATE_LOCKED for unknown IDs.
 */
enum CustomQuestState CustomQuest_GetState(u8 questId);

/*
 * Evaluates current state, progress numerator/denominator, and [0..100]
 * percentage for `questId`. Safe no-op (returns FALSE) for unknown IDs or NULL.
 */
bool32 CustomQuest_GetProgress(u8 questId, struct CustomQuestProgress *outProgress);

/*
 * Returns counts/percentage across active ROM catalog quests (0 when save invalid).
 */
u16 CustomQuest_CountCompleted(void);
u16 CustomQuest_CountClaimable(void);
u8 CustomQuest_GetCompletionPercent(void);

/*
 * Returns the quest ID that should appear on the HPTC Home goal strip:
 * honors a valid non-completed pinned quest first, then prefers the earliest
 * CLAIMABLE quest, then the earliest ACTIVE quest, or CUSTOM_QUEST_ID_NONE
 * when all quests are completed and claimed.
 */
u8 CustomQuest_GetRecommendedQuestId(void);

/*
 * Returns the user-pinned quest ID, or CUSTOM_QUEST_ID_NONE when unset/invalid.
 */
u8 CustomQuest_GetPinnedQuestId(void);

/*
 * Pins `questId` to the Home goal strip (or clears with CUSTOM_QUEST_ID_NONE).
 * Returns FALSE without mutating SaveBlock3 when `questId` is unknown.
 */
bool32 CustomQuest_SetPinnedQuestId(u8 questId);

/* -------------------------------------------------------------------------
 * Multi-pass auto-evaluation & toast batch queue
 * ------------------------------------------------------------------------- */

/*
 * Evaluates all unlocked quests in multiple passes (so completion-rate
 * milestones cascade in the same call), marks newly satisfied quests completed,
 * and enqueues non-blocking toast batch(es) unless `suppressToast` is TRUE.
 *
 * Params:
 *   suppressToast - TRUE during silent v5->v6 backfill; FALSE during live play.
 *   outBatch      - Optional output receiving the first newly completed batch.
 * Returns:
 *   Total count of newly completed quests across all passes.
 */
u8 CustomQuest_EvaluateAll(bool32 suppressToast, struct CustomQuestToastBatch *outBatch);

/*
 * Silently marks quests already satisfied by an imported v5 save as CLAIMABLE
 * without emitting a flood of top-right toast notifications.
 *
 * Returns:
 *   Number of quests backfilled as newly completed.
 */
u8 CustomQuest_BackfillFromExistingSave(void);

/*
 * Pending top-right toast queue helpers for HPTF transport.
 * Consume returns FALSE when empty; Clear resets head/tail/count to 0.
 */
bool32 CustomQuest_HasPendingToast(void);
bool32 CustomQuest_ConsumePendingToast(struct CustomQuestToastBatch *outBatch);
void CustomQuest_ClearPendingToasts(void);

/*
 * Flushes all queued toast batches to the Poketopia mGBA host via HPTF
 * (0x000F) when CustomMgbaExt_Probe() is TRUE. Leaves the queue untouched when
 * running on stock mGBA / unit tests without host extension unless explicitly
 * called by CustomQuest_EvaluateAndNotify().
 *
 * Returns:
 *   Number of HPTF batches published to host (0 if queue empty or no HD host).
 */
u8 CustomQuest_FlushPendingToasts(void);

/*
 * Convenience entry point for live game hooks (battle, colosseum, scout,
 * editor, team, box): runs CustomQuest_EvaluateAll(FALSE, NULL), flushes
 * newly completed batches over HPTF when Poketopia mGBA is attached, and arms
 * synchronized cascade completion SE chimes.
 *
 * Returns:
 *   Total count of newly completed quests across all evaluation passes.
 */
u8 CustomQuest_EvaluateAndNotify(void);

/*
 * Advances the lightweight per-frame cascade chime SE timer (64F spacing
 * matching mGBA HPTF chain slide-in cadence). Safe no-op when idle.
 */
void CustomQuest_TickToastSe(void);

/*
 * Returns remaining deferred cascade SE chimes (0 when idle; used by unit tests).
 */
u8 CustomQuest_GetPendingSeCount(void);

/* -------------------------------------------------------------------------
 * Reward claiming
 * ------------------------------------------------------------------------- */

/*
 * Claims the reward for one CLAIMABLE quest, atomically marking claimedBits,
 * adding BP via CustomColosseum_AddBp(), adding Money via CustomEconomy_AddMoney(),
 * setting rewardUnlockBit in questUnlockFlags, and recording lifetime totals.
 *
 * Returns:
 *   TRUE when claimed; FALSE if questId is invalid or not in CLAIMABLE state.
 */
bool32 CustomQuest_ClaimOne(u8 questId, struct CustomQuestClaimSummary *outSummary);

/*
 * Claims rewards for every currently CLAIMABLE quest in catalog order.
 *
 * Returns:
 *   Number of quests claimed (0 if none were CLAIMABLE).
 */
u8 CustomQuest_ClaimAll(struct CustomQuestClaimSummary *outSummary);

/* -------------------------------------------------------------------------
 * Persistent counters, challenge flags & party validators
 * ------------------------------------------------------------------------- */

/*
 * Increments persistent counter `counterId` saturating at 0xFFFF.
 * No-op when `counterId` is out of range or `delta == 0`.
 */
void CustomQuest_IncrementCounter(enum CustomQuestCounterId counterId, u16 delta);

/*
 * Returns current value of persistent counter `counterId`, or 0 if invalid/out of range.
 */
u16 CustomQuest_GetCounter(enum CustomQuestCounterId counterId);

/*
 * Sets/queries one-shot challenge bit(s) in SaveBlock3.custom.quest.challengeFlags.
 * HasChallengeFlag returns FALSE when save is invalid or `flagBit == 0`.
 */
void CustomQuest_SetChallengeFlag(u32 flagBit);
bool32 CustomQuest_HasChallengeFlag(u32 flagBit);

/*
 * ORs a (1u << enum Type) bitmask into SaveBlock3.custom.quest.monoTypeClearMask.
 */
void CustomQuest_RecordMonoTypeClear(u32 typeBitMask);

/*
 * Checks whether all 6 party Pokemon share at least one standard Pokemon type
 * (TYPE_NORMAL..TYPE_FAIRY, excluding TYPE_MYSTERY).
 *
 * Returns:
 *   Non-zero bitmask of shared (1u << enum Type) bit(s) when valid 6-mon
 *   mono-type party; 0 otherwise.
 */
u32 CustomQuest_CheckMonoTypeParty(const struct Pokemon *party, u8 count);

/*
 * Returns TRUE iff `party[0..5]` consists of the 6 distinct Gen 1 Kanto
 * starter species (Raichu, Charizard, Venusaur, Blastoise, Snorlax, Lapras).
 */
bool32 CustomQuest_CheckKantoStarterParty(const struct Pokemon *party, u8 count);

/* -------------------------------------------------------------------------
 * Per-battle transient tracker
 * ------------------------------------------------------------------------- */

/*
 * Starts a fresh per-battle tracking window in EWRAM, clearing prior battle state.
 * Postcondition: subsequent BattleRecord* calls accumulate until BattleFinish().
 */
void CustomQuest_BattleBegin(void);

/*
 * Records battle events for the active tracking window (safe no-op if inactive).
 * Counters saturate at 0xFFFF and are committed only on B_OUTCOME_WON.
 */
void CustomQuest_BattleRecordGimmick(enum Gimmick gimmick);
void CustomQuest_BattleRecordSuperEffectiveKo(void);
void CustomQuest_BattleRecordOhkoKo(void);
void CustomQuest_BattleRecordPlayerFaint(void);

/*
 * Commits tracked battle counters into SaveBlock3 on B_OUTCOME_WON and runs
 * CustomQuest_EvaluateAll(FALSE, NULL). Defeats/forfeits clear the tracker
 * without mutating persistent counters.
 *
 * Returns:
 *   Number of quests newly completed by this battle outcome.
 */
u8 CustomQuest_BattleFinish(u8 battleOutcome);

#endif // CUSTOM_QUEST

#endif // GUARD_CUSTOM_QUEST_H

#include "global.h"
#include "battle.h"
#include "main.h"
#include "pokemon.h"
#include "constants/battle.h"
#include "constants/moves.h"
#include "constants/pokemon.h"
#include "constants/species.h"
#include "custom/battle_timer.h"
#include "custom/save_data.h"

#define CUSTOM_BTIMER_TURN_WARN_FRAMES  (15u * 60u)
#define CUSTOM_BTIMER_TOTAL_WARN_FRAMES (120u * 60u)
#define CUSTOM_BTIMER_MAX_TURN_TENTHS   600u
#define CUSTOM_BTIMER_MAX_TOTAL_SECONDS 900u

struct CustomBattleTimerState
{
    u32 totalFrames;
    u32 lastTotalVblank;
    u32 lastInputVblank;
    u16 turnFrames;
    u16 lastTurnNumber;
    u8 phase;
    bool8 initialized;
    bool8 enabled;
    bool8 hasTurnNumber;
    bool8 hasTotalVblank;
    bool8 hasInputVblank;
    bool8 activeThisFrame;
    bool8 expiredTurn;
    bool8 expiredTotal;
    bool8 totalExpiredPending;
};

static EWRAM_DATA struct CustomBattleTimerState sTimer = {0};
/* Persists past FreeRestoreBattleData()->InitBattle(TRUE) until CB2_EndTrainerBattle consumes it. */
static EWRAM_DATA bool8 sLastDrawFromTimer = FALSE;

static bool32 IsBattleTimerOptionEnabled(void)
{
    // Treat uninitialized CustomSaveData as default ON (matching bit 33 == 0).
    if (!CustomSave_IsValid())
        return TRUE;

    return CustomSave_GetFlag(CUSTOM_SAVE_FLAG_BATTLE_TIMER_OFF) ? FALSE : TRUE;
}

enum CustomBattleTimerExpiryMode CustomBattleTimer_GetExpiryMode(void)
{
    // Bit 37 clear (default) => Draw/Rematch; set => TOD judgment.
    if (!CustomSave_IsValid())
        return CUSTOM_BTIMER_EXPIRY_DRAW;

    return CustomSave_GetFlag(CUSTOM_SAVE_FLAG_BATTLE_TIMER_TOD_ON)
        ? CUSTOM_BTIMER_EXPIRY_TOD
        : CUSTOM_BTIMER_EXPIRY_DRAW;
}

void CustomBattleTimer_SetExpiryMode(enum CustomBattleTimerExpiryMode mode)
{
    if (!CustomSave_IsValid())
        CustomSave_InitDefaults();

    if (mode == CUSTOM_BTIMER_EXPIRY_TOD)
        CustomSave_SetFlag(CUSTOM_SAVE_FLAG_BATTLE_TIMER_TOD_ON);
    else
        CustomSave_ClearFlag(CUSTOM_SAVE_FLAG_BATTLE_TIMER_TOD_ON);
}

bool32 CustomBattleTimer_IsBattleTypeSupported(void)
{
#if TESTING
    // Keep existing test/battle/ suites unaffected unless unit tests call InitBattle(FALSE).
    return FALSE;
#else
    if (!IsTrainerBattle())
        return FALSE;

    // Exclude link, recorded, tutorial, Safari, Raid, Palace (AI-picked moves), and Arena (no switch).
    if (HasAnyBattleFlags(
            BATTLE_TYPE_LINK
            | BATTLE_TYPE_LINK_IN_BATTLE
            | BATTLE_TYPE_RECORDED
            | BATTLE_TYPE_RECORDED_LINK
            | BATTLE_TYPE_FIRST_BATTLE
            | BATTLE_TYPE_SAFARI
            | BATTLE_TYPE_CATCH_TUTORIAL
            | BATTLE_TYPE_POKEDUDE
            | BATTLE_TYPE_PALACE
            | BATTLE_TYPE_ARENA
            | BATTLE_TYPE_RAID))
        return FALSE;

    return TRUE;
#endif
}

void CustomBattleTimer_InitBattle(bool32 forceDisable)
{
    memset(&sTimer, 0, sizeof(sTimer));
    sTimer.totalFrames = CUSTOM_BTIMER_TOTAL_MAX_FRAMES;
    sTimer.turnFrames = CUSTOM_BTIMER_TURN_MAX_FRAMES;
    sTimer.initialized = TRUE;
    sTimer.enabled = (!forceDisable && IsBattleTimerOptionEnabled()) ? TRUE : FALSE;
    // Clear previous timer-draw flag only when starting a new battle, not on post-battle teardown.
    if (!forceDisable)
        sLastDrawFromTimer = FALSE;
}

void CustomBattleTimer_BeginTurnInput(u16 turnNumber)
{
    if (!sTimer.initialized || !sTimer.enabled)
        return;

    // Only refresh the 60s turn budget when entering a new turn/replacement cycle
    // so Doubles Left and Right actions share one turn clock.
    if (!sTimer.hasTurnNumber || turnNumber != sTimer.lastTurnNumber)
    {
        sTimer.hasTurnNumber = TRUE;
        sTimer.lastTurnNumber = turnNumber;
        sTimer.turnFrames = CUSTOM_BTIMER_TURN_MAX_FRAMES;
        sTimer.expiredTurn = FALSE;
    }
}

void CustomBattleTimer_PauseLivePhase(void)
{
    sTimer.activeThisFrame = FALSE;
    sTimer.phase = CUSTOM_BTIMER_PHASE_IDLE;
}

/*
 * Decrements the 15-minute total match clock by one frame while deduplicating
 * across BattleMainCB1 (StepInputFrame) and BattleMainCB2 (StepTotalFrame) on
 * the same VBlank. Tight-loop unit tests that only invoke StepInputFrame()
 * without advancing gMain.vblankCounter1 still decrement once per call.
 */
static enum CustomBattleTimerEvent StepTotalClockOnce(bool32 fromInputStep)
{
    u32 vblank;

    if (!sTimer.initialized || !sTimer.enabled)
        return CUSTOM_BTIMER_EVT_NONE;
    if (gBattleOutcome != 0)
        return CUSTOM_BTIMER_EVT_NONE;

    if (sTimer.expiredTotal || sTimer.totalFrames == 0u)
    {
        sTimer.totalFrames = 0u;
        sTimer.expiredTotal = TRUE;
        sTimer.totalExpiredPending = TRUE;
        return CUSTOM_BTIMER_EVT_TOTAL_EXPIRED;
    }

    vblank = gMain.vblankCounter1;
    if (fromInputStep)
    {
        // Skip only if StepTotalFrame() already ticked on this exact VBlank.
        if (vblank != 0u && sTimer.hasTotalVblank && sTimer.lastTotalVblank == vblank)
            return CUSTOM_BTIMER_EVT_NONE;
        sTimer.lastInputVblank = vblank;
        sTimer.hasInputVblank = TRUE;
    }
    else
    {
        // Skip if either StepInputFrame() or StepTotalFrame() already ticked on this VBlank.
        if (vblank != 0u)
        {
            if (sTimer.hasInputVblank && sTimer.lastInputVblank == vblank)
                return CUSTOM_BTIMER_EVT_NONE;
            if (sTimer.hasTotalVblank && sTimer.lastTotalVblank == vblank)
                return CUSTOM_BTIMER_EVT_NONE;
            sTimer.lastTotalVblank = vblank;
            sTimer.hasTotalVblank = TRUE;
        }
    }

    sTimer.totalFrames--;
    if (sTimer.totalFrames == 0u)
    {
        sTimer.expiredTotal = TRUE;
        sTimer.totalExpiredPending = TRUE;
        return CUSTOM_BTIMER_EVT_TOTAL_EXPIRED;
    }

    return CUSTOM_BTIMER_EVT_NONE;
}

enum CustomBattleTimerEvent CustomBattleTimer_StepTotalFrame(void)
{
    return StepTotalClockOnce(FALSE);
}

enum CustomBattleTimerEvent CustomBattleTimer_StepInputFrame(enum CustomBattleTimerPhase phase, enum BattlerId battler)
{
    (void)battler;

    if (!sTimer.initialized || !sTimer.enabled || phase == CUSTOM_BTIMER_PHASE_IDLE)
    {
        sTimer.activeThisFrame = FALSE;
        sTimer.phase = CUSTOM_BTIMER_PHASE_IDLE;
        return CUSTOM_BTIMER_EVT_NONE;
    }

    sTimer.activeThisFrame = TRUE;
    sTimer.phase = (u8)phase;

    // Total 15m match expiry always overrides turn expiry and arms immediate resolution.
    if (StepTotalClockOnce(TRUE) == CUSTOM_BTIMER_EVT_TOTAL_EXPIRED)
        return CUSTOM_BTIMER_EVT_TOTAL_EXPIRED;

    if (sTimer.turnFrames > 0u)
        sTimer.turnFrames--;

    if (sTimer.turnFrames == 0u)
    {
        sTimer.expiredTurn = TRUE;
        return CUSTOM_BTIMER_EVT_TURN_EXPIRED;
    }

    return CUSTOM_BTIMER_EVT_NONE;
}

u8 CustomBattleTimer_SelectTopUsableMoveSlot(enum BattlerId battler, const u16 *moves, const u8 *pp, u8 unusableMask)
{
    u32 slot;

    (void)battler;

    if (moves == NULL)
        return 0u;

    for (slot = 0u; slot < MAX_MON_MOVES; slot++)
    {
        if (moves[slot] == MOVE_NONE)
            continue;
        if (pp != NULL && pp[slot] == 0u)
            continue;
        if (unusableMask & (1u << slot))
            continue;
        return (u8)slot;
    }

    // All slots unusable: fall back to slot 0 so Struggle handling proceeds safely.
    return 0u;
}

enum BattlerId CustomBattleTimer_PickRandomLivingFoeTarget(enum BattlerId attacker, u32 rngSeed)
{
    enum BattlerId foes[MAX_BATTLERS_COUNT];
    u32 count = 0u;
    enum BattlerId b;
    enum BattlerId fallback;

    (void)attacker;

    for (b = 0; b < gBattlersCount && b < MAX_BATTLERS_COUNT; b++)
    {
        if (GetBattlerSide(b) == B_SIDE_OPPONENT && IsBattlerAlive(b))
            foes[count++] = b;
    }

    if (count > 0u)
        return foes[rngSeed % count];

    // Fallback when no foe is alive: never target a player-side battler.
    fallback = GetBattlerAtPosition(B_POSITION_OPPONENT_LEFT);
    if (fallback < MAX_BATTLERS_COUNT && GetBattlerSide(fallback) == B_SIDE_OPPONENT)
        return fallback;

    for (b = 0; b < gBattlersCount && b < MAX_BATTLERS_COUNT; b++)
    {
        if (GetBattlerSide(b) == B_SIDE_OPPONENT)
            return b;
    }

    return B_BATTLER_1;
}

u8 CustomBattleTimer_PickFirstSwitchPartySlot(enum BattlerId battler, u8 alreadyChosenMask)
{
    u32 i;

    (void)battler;

    for (i = 0u; i < PARTY_SIZE; i++)
    {
        struct Pokemon *mon;
        enum Species species;
        bool32 activeOnField = FALSE;
        enum BattlerId b;

        if (alreadyChosenMask & (1u << i))
            continue;

        mon = &gParties[B_TRAINER_PLAYER][i];
        species = (enum Species)GetMonData(mon, MON_DATA_SPECIES);
        if (species == SPECIES_NONE || species >= NUM_SPECIES)
            continue;
        if (GetMonData(mon, MON_DATA_IS_EGG))
            continue;
        if (GetMonData(mon, MON_DATA_HP) == 0)
            continue;

        for (b = 0; b < gBattlersCount && b < MAX_BATTLERS_COUNT; b++)
        {
            // Compare party pointers so an AI partner's separate party index never blocks player bench slots.
            if (IsOnPlayerSide(b)
             && !(gAbsentBattlerFlags & (1u << b))
             && GetBattlerParty(b) == gParties[B_TRAINER_PLAYER]
             && gBattlerPartyIndexes[b] == i)
            {
                activeOnField = TRUE;
                break;
            }
        }

        if (!activeOnField)
            return (u8)i;
    }

    return PARTY_SLOT_NONE;
}

struct TodSideSummary
{
    u32 aliveCount;
    u32 hpRatioScaledSum; /* Sum of (hp * 10000 / maxHP) across alive mons */
    u32 rawHpSum;
};

/*
 * Accumulates alive count, scaled HP% sum, and raw HP sum for one battle party,
 * substituting live gBattleMons[] HP for any battler currently active on the field.
 */
static void AccumulatePartyTodSummary(const struct Pokemon *party, u8 side, struct TodSideSummary *out)
{
    u32 i;

    if (party == NULL || out == NULL)
        return;

    for (i = 0u; i < PARTY_SIZE; i++)
    {
        const struct Pokemon *mon = &party[i];
        enum Species species = (enum Species)GetMonData((struct Pokemon *)mon, MON_DATA_SPECIES);
        u32 hp;
        u32 maxHp;
        enum BattlerId b;
        bool32 matchedActive = FALSE;

        if (species == SPECIES_NONE || species >= NUM_SPECIES)
            continue;
        if (GetMonData((struct Pokemon *)mon, MON_DATA_IS_EGG))
            continue;

        hp = GetMonData((struct Pokemon *)mon, MON_DATA_HP);
        maxHp = GetMonData((struct Pokemon *)mon, MON_DATA_MAX_HP);

        // Prefer live field HP/maxHP over stale party HP (which only syncs on switch/end-of-battle).
        for (b = 0; b < gBattlersCount && b < MAX_BATTLERS_COUNT; b++)
        {
            if (GetBattlerSide(b) == side
             && !(gAbsentBattlerFlags & (1u << b))
             && GetBattlerParty(b) == party
             && gBattlerPartyIndexes[b] == i
             && gBattleMons[b].species != SPECIES_NONE
             && gBattleMons[b].maxHP > 0u)
            {
                hp = gBattleMons[b].hp;
                maxHp = gBattleMons[b].maxHP;
                matchedActive = TRUE;
                break;
            }
        }
        (void)matchedActive;

        if (hp == 0u || maxHp == 0u)
            continue;
        if (hp > maxHp)
            hp = maxHp;

        out->aliveCount++;
        out->hpRatioScaledSum += (u32)(((u64)hp * 10000u) / maxHp);
        out->rawHpSum += hp;
    }
}

u8 CustomBattleTimer_EvaluateTodOutcome(void)
{
    struct TodSideSummary playerSum = {0};
    struct TodSideSummary oppSum = {0};

    AccumulatePartyTodSummary(gParties[B_TRAINER_PLAYER], B_SIDE_PLAYER, &playerSum);
    if (HasAnyBattleFlags(BATTLE_TYPE_INGAME_PARTNER | BATTLE_TYPE_MULTI))
        AccumulatePartyTodSummary(gParties[B_TRAINER_PARTNER], B_SIDE_PLAYER, &playerSum);

    AccumulatePartyTodSummary(gParties[B_TRAINER_OPPONENT_A], B_SIDE_OPPONENT, &oppSum);
    if (HasAnyBattleFlags(BATTLE_TYPE_TWO_OPPONENTS | BATTLE_TYPE_MULTI))
        AccumulatePartyTodSummary(gParties[B_TRAINER_OPPONENT_B], B_SIDE_OPPONENT, &oppSum);

    // 1. Living Pokemon count.
    if (playerSum.aliveCount != oppSum.aliveCount)
        return (playerSum.aliveCount > oppSum.aliveCount) ? B_OUTCOME_WON : B_OUTCOME_LOST;

    // 2. Remaining HP percentage sum.
    if (playerSum.hpRatioScaledSum != oppSum.hpRatioScaledSum)
        return (playerSum.hpRatioScaledSum > oppSum.hpRatioScaledSum) ? B_OUTCOME_WON : B_OUTCOME_LOST;

    // 3. Remaining raw HP sum.
    if (playerSum.rawHpSum != oppSum.rawHpSum)
        return (playerSum.rawHpSum > oppSum.rawHpSum) ? B_OUTCOME_WON : B_OUTCOME_LOST;

    // 4. Exact tie resolves as Draw (rematch).
    return B_OUTCOME_DREW;
}

u8 CustomBattleTimer_ResolveTotalExpiredOutcome(void)
{
    if (CustomBattleTimer_GetExpiryMode() == CUSTOM_BTIMER_EXPIRY_TOD)
        return CustomBattleTimer_EvaluateTodOutcome();

    return B_OUTCOME_DREW;
}

bool32 CustomBattleTimer_ConsumeTotalExpiredOutcome(u8 *outOutcome)
{
    u8 resolved;

    if (!sTimer.totalExpiredPending)
        return FALSE;

    sTimer.totalExpiredPending = FALSE;
    resolved = CustomBattleTimer_ResolveTotalExpiredOutcome();
    sLastDrawFromTimer = (resolved == B_OUTCOME_DREW) ? TRUE : FALSE;
    if (outOutcome != NULL)
        *outOutcome = resolved;
    return TRUE;
}

bool32 CustomBattleTimer_ConsumeTotalExpiredForfeit(void)
{
    return CustomBattleTimer_ConsumeTotalExpiredOutcome(NULL);
}

bool32 CustomBattleTimer_ConsumeDrawNoWhiteout(void)
{
    if (!sLastDrawFromTimer)
        return FALSE;

    sLastDrawFromTimer = FALSE;
    return TRUE;
}

void CustomBattleTimer_GetHudSnapshot(u16 *outTurnTenths, u16 *outTotalSeconds, u8 *outFlags)
{
    u16 turnTenths = (u16)((sTimer.turnFrames + 5u) / 6u);
    u16 totalSeconds = (u16)((sTimer.totalFrames + 59u) / 60u);
    u8 flags = 0u;

    if (turnTenths > CUSTOM_BTIMER_MAX_TURN_TENTHS)
        turnTenths = CUSTOM_BTIMER_MAX_TURN_TENTHS;
    if (totalSeconds > CUSTOM_BTIMER_MAX_TOTAL_SECONDS)
        totalSeconds = CUSTOM_BTIMER_MAX_TOTAL_SECONDS;

    if (sTimer.initialized && sTimer.enabled)
    {
        flags |= CUSTOM_BTIMER_HUD_ENABLED;
        if (sTimer.activeThisFrame)
            flags |= CUSTOM_BTIMER_HUD_ACTIVE;
        if (sTimer.turnFrames <= CUSTOM_BTIMER_TURN_WARN_FRAMES)
            flags |= CUSTOM_BTIMER_HUD_TURN_WARN;
        if (sTimer.totalFrames <= CUSTOM_BTIMER_TOTAL_WARN_FRAMES)
            flags |= CUSTOM_BTIMER_HUD_TOTAL_WARN;
        if (sTimer.expiredTurn || sTimer.turnFrames == 0u)
            flags |= CUSTOM_BTIMER_HUD_EXPIRED_TURN;
        if (sTimer.expiredTotal || sTimer.totalFrames == 0u)
            flags |= CUSTOM_BTIMER_HUD_EXPIRED_TOTAL;
    }

    if (outTurnTenths != NULL)
        *outTurnTenths = turnTenths;
    if (outTotalSeconds != NULL)
        *outTotalSeconds = totalSeconds;
    if (outFlags != NULL)
        *outFlags = flags;
}

void CustomBattleTimer_SetRemainingTotalFramesForTest(u32 totalFrames)
{
    if (totalFrames > CUSTOM_BTIMER_TOTAL_MAX_FRAMES)
        totalFrames = CUSTOM_BTIMER_TOTAL_MAX_FRAMES;

    sTimer.totalFrames = totalFrames;
    sTimer.expiredTotal = (totalFrames == 0u) ? TRUE : FALSE;
    if (totalFrames > 0u)
        sTimer.totalExpiredPending = FALSE;
}

void CustomBattleTimer_SetRemainingTurnFramesForTest(u16 turnFrames)
{
    if (turnFrames > CUSTOM_BTIMER_TURN_MAX_FRAMES)
        turnFrames = CUSTOM_BTIMER_TURN_MAX_FRAMES;

    sTimer.turnFrames = turnFrames;
    sTimer.expiredTurn = (turnFrames == 0u) ? TRUE : FALSE;
}

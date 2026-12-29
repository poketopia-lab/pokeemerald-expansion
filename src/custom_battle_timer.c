#include "global.h"
#include "battle.h"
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
    u16 turnFrames;
    u16 lastTurnNumber;
    u8 phase;
    bool8 initialized;
    bool8 enabled;
    bool8 hasTurnNumber;
    bool8 activeThisFrame;
    bool8 expiredTurn;
    bool8 expiredTotal;
    bool8 totalExpiredForfeitPending;
};

static EWRAM_DATA struct CustomBattleTimerState sTimer = {0};

static bool32 IsBattleTimerOptionEnabled(void)
{
    // Treat uninitialized CustomSaveData as default ON (matching bit 33 == 0).
    if (!CustomSave_IsValid())
        return TRUE;

    return CustomSave_GetFlag(CUSTOM_SAVE_FLAG_BATTLE_TIMER_OFF) ? FALSE : TRUE;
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

    // Total 15m match expiry always overrides turn expiry and arms immediate forfeit.
    if (sTimer.expiredTotal || sTimer.totalFrames == 0u)
    {
        sTimer.totalFrames = 0u;
        sTimer.expiredTotal = TRUE;
        sTimer.totalExpiredForfeitPending = TRUE;
        return CUSTOM_BTIMER_EVT_TOTAL_EXPIRED;
    }

    sTimer.totalFrames--;
    if (sTimer.totalFrames == 0u)
    {
        sTimer.expiredTotal = TRUE;
        sTimer.totalExpiredForfeitPending = TRUE;
        return CUSTOM_BTIMER_EVT_TOTAL_EXPIRED;
    }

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

bool32 CustomBattleTimer_ConsumeTotalExpiredForfeit(void)
{
    if (!sTimer.totalExpiredForfeitPending)
        return FALSE;

    sTimer.totalExpiredForfeitPending = FALSE;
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
        sTimer.totalExpiredForfeitPending = FALSE;
}

void CustomBattleTimer_SetRemainingTurnFramesForTest(u16 turnFrames)
{
    if (turnFrames > CUSTOM_BTIMER_TURN_MAX_FRAMES)
        turnFrames = CUSTOM_BTIMER_TURN_MAX_FRAMES;

    sTimer.turnFrames = turnFrames;
    sTimer.expiredTurn = (turnFrames == 0u) ? TRUE : FALSE;
}

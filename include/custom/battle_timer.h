#ifndef GUARD_CUSTOM_BATTLE_TIMER_H
#define GUARD_CUSTOM_BATTLE_TIMER_H

#include "global.h"
#include "constants/battle.h"

/* Player-side turn and total match clock limits (60 fps). */
#define CUSTOM_BTIMER_TURN_MAX_FRAMES  (60u * 60u)
#define CUSTOM_BTIMER_TOTAL_MAX_FRAMES (900u * 60u)

/* HUD snapshot flag bits exported to HPT8 / HPT9 overlay builders. */
#define CUSTOM_BTIMER_HUD_ENABLED       (1u << 0)
#define CUSTOM_BTIMER_HUD_ACTIVE        (1u << 1)
#define CUSTOM_BTIMER_HUD_TURN_WARN     (1u << 2) /* <= 15s (900 frames) */
#define CUSTOM_BTIMER_HUD_TOTAL_WARN    (1u << 3) /* <= 120s (7200 frames) */
#define CUSTOM_BTIMER_HUD_EXPIRED_TURN  (1u << 4)
#define CUSTOM_BTIMER_HUD_EXPIRED_TOTAL (1u << 5)

/* Player input phase currently consuming clock time. */
enum CustomBattleTimerPhase
{
    CUSTOM_BTIMER_PHASE_IDLE = 0,
    CUSTOM_BTIMER_PHASE_ACTION,
    CUSTOM_BTIMER_PHASE_MOVE,
    CUSTOM_BTIMER_PHASE_TARGET,
    CUSTOM_BTIMER_PHASE_SWITCH,
};

/* Event emitted when a single input frame reaches a clock deadline. */
enum CustomBattleTimerEvent
{
    CUSTOM_BTIMER_EVT_NONE = 0,
    CUSTOM_BTIMER_EVT_TURN_EXPIRED,
    CUSTOM_BTIMER_EVT_TOTAL_EXPIRED,
};

/*
 * Reports whether the active battle mode should auto-enable the player battle timer.
 *
 * Returns:
 *   TRUE only for supported local player trainer battles; FALSE for wild battles,
 *   link/recorded battles, Safari, tutorials/First Battle/Pokedude, Palace, Arena,
 *   Raid, and auto-init during TESTING=1 test runs.
 */
bool32 CustomBattleTimer_IsBattleTypeSupported(void);

/*
 * Initializes battle timer state for a new battle (or resets it after battle exit).
 *
 * Params:
 *   forceDisable - When TRUE, disables ticking regardless of CustomSave option state.
 * Postconditions:
 *   turnFrames == CUSTOM_BTIMER_TURN_MAX_FRAMES, totalFrames == CUSTOM_BTIMER_TOTAL_MAX_FRAMES,
 *   pending forfeit/expiry flags cleared, and enabled == (!forceDisable && option ON).
 */
void CustomBattleTimer_InitBattle(bool32 forceDisable);

/*
 * Marks entry into a player turn input cycle (or forced replacement cycle using a
 * distinct key such as turnNumber | 0x8000u). Refreshes turnFrames to 60s ONLY when
 * turnNumber differs from the last seen turnNumber so Doubles Left and Right share
 * one 60s turn budget.
 *
 * Params:
 *   turnNumber - Monotonic turn identifier for the current player decision cycle.
 * Postconditions:
 *   totalFrames and total-expiry flags are never modified.
 */
void CustomBattleTimer_BeginTurnInput(u16 turnNumber);

/*
 * Clears the active-ticking HUD indicator during animations, fades, scripts, or
 * opponent turns without modifying remaining frame counts.
 */
void CustomBattleTimer_PauseLivePhase(void);

/*
 * Advances the player turn and total match clocks by exactly one input frame.
 * Total-clock expiry takes priority over simultaneous turn-clock expiry and arms
 * the one-shot forfeit flag consumed by battle_main.c.
 *
 * Params:
 *   phase   - Active player selection phase (IDLE is a non-decrementing no-op).
 *   battler - Currently acting player battler ID (reserved for future diagnostics).
 * Returns:
 *   CUSTOM_BTIMER_EVT_TOTAL_EXPIRED when totalFrames hits or is already 0,
 *   CUSTOM_BTIMER_EVT_TURN_EXPIRED when turnFrames hits or is already 0,
 *   otherwise CUSTOM_BTIMER_EVT_NONE.
 */
enum CustomBattleTimerEvent CustomBattleTimer_StepInputFrame(enum CustomBattleTimerPhase phase, enum BattlerId battler);

/*
 * Returns the lowest-index legal move slot usable on turn expiry, skipping
 * MOVE_NONE, 0-PP slots, and bits set in unusableMask (Encore/Taunt/Imprison/Choice/etc.).
 *
 * Params:
 *   battler      - Acting battler ID.
 *   moves        - Pointer to up to MAX_MON_MOVES move IDs (NULL safely returns 0).
 *   pp           - Optional pointer to MAX_MON_MOVES PP counts (NULL skips PP check).
 *   unusableMask - Bitmask from CheckMoveLimitations(battler, 0, MOVE_LIMITATIONS_ALL).
 * Returns:
 *   First usable slot index in [0..MAX_MON_MOVES - 1], or 0 when all 4 are unusable
 *   so engine Struggle handling runs safely.
 */
u8 CustomBattleTimer_SelectTopUsableMoveSlot(enum BattlerId battler, const u16 *moves, const u8 *pp, u8 unusableMask);

/*
 * Picks a living opponent battler deterministically from rngSeed for enemy-target
 * moves in Doubles/Singles. Never returns a player-side battler.
 *
 * Params:
 *   attacker - Acting player battler ID.
 *   rngSeed  - Caller-supplied entropy (e.g. Random() in live play).
 * Returns:
 *   Living B_SIDE_OPPONENT battler chosen by rngSeed % livingCount, or opponent-left
 *   fallback if no living foe is currently present.
 */
enum BattlerId CustomBattleTimer_PickRandomLivingFoeTarget(enum BattlerId attacker, u32 rngSeed);

/*
 * Finds the lowest-index legal replacement party slot in normal party order
 * (gParties[B_TRAINER_PLAYER]), skipping empty slots, eggs, fainted mons, active
 * non-absent player battlers, and slots reserved in alreadyChosenMask.
 *
 * Params:
 *   battler           - Player battler being switched/replaced.
 *   alreadyChosenMask - Bitmask of party indices already claimed by a partner.
 * Returns:
 *   First legal party slot in [0..PARTY_SIZE - 1], or PARTY_SLOT_NONE if none exist.
 */
u8 CustomBattleTimer_PickFirstSwitchPartySlot(enum BattlerId battler, u8 alreadyChosenMask);

/*
 * Consumes the one-shot immediate-forfeit flag armed by total-clock expiry so
 * battle_main.c ends the match with B_OUTCOME_FORFEITED without a YES/NO prompt.
 *
 * Returns:
 *   TRUE once after total expiry; FALSE on subsequent calls until re-armed.
 */
bool32 CustomBattleTimer_ConsumeTotalExpiredForfeit(void);

/*
 * Captures the current HUD-facing timer snapshot rounded up so 0.1s/1s remains
 * visible until the final frame expires.
 *
 * Params:
 *   outTurnTenths   - Optional output receiving clamped [0..600] tenths of a second.
 *   outTotalSeconds - Optional output receiving clamped [0..900] whole seconds.
 *   outFlags        - Optional output receiving CUSTOM_BTIMER_HUD_* bitmask.
 */
void CustomBattleTimer_GetHudSnapshot(u16 *outTurnTenths, u16 *outTotalSeconds, u8 *outFlags);

/* Test-only setters to jump near expiry/warning thresholds without 54k-frame loops. */
void CustomBattleTimer_SetRemainingTotalFramesForTest(u32 totalFrames);
void CustomBattleTimer_SetRemainingTurnFramesForTest(u16 turnFrames);

#endif // GUARD_CUSTOM_BATTLE_TIMER_H

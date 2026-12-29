#ifndef GUARD_CUSTOM_LIST_SCROLL_REPEAT_H
#define GUARD_CUSTOM_LIST_SCROLL_REPEAT_H

#include "global.h"

/*
 * Shared 3-stage accelerated hold-to-scroll controller for long Poketopia HD
 * lists (HPT4 Move Candidates, HPT4 Move Detail candidate stepping, and HPT3
 * Held Item Picker).
 *
 * Design notes:
 * - GBA's global ReadKeys() repeat uses a slow 40-frame (~0.67s) initial delay
 *   and flat 5-frame (~12 items/s) interval, and resets on any diagonal jitter.
 * - Tracking held keys directly here provides:
 *     * Step keys (e.g. DPAD_UP/DOWN): immediate move on press, then
 *         - 12f (~0.20s) initial hold delay -> 4f interval (15 items/s)
 *         - 36f (~0.60s) total hold         -> 2f interval (30 items/s)
 *         - 66f (~1.10s) total hold         -> 1f interval (60 items/s)
 *     * Page keys (+/-10 jumps): immediate jump on press, then
 *         - 15f (~0.25s) initial hold delay -> 6f interval (10 pages/s)
 *         - 45f (~0.75s) total hold         -> 4f interval (15 pages/s)
 * - Suppresses buttons that were already held on pane entry (for example
 *   DPAD_RIGHT used to enter HPT4 Candidates from Slots) until released.
 * - Ignores redundant GBA newAndRepeatedKeys pulses while a key is tracked,
 *   preventing double-stepping at frame 40/45/50.
 * - Falls back cleanly to single-press inputKeys when gMain.heldKeys == 0 so
 *   existing edge-driven unit tests keep working unchanged.
 */

#define CUSTOM_LIST_REPEAT_STEP_INITIAL_DELAY 12u
#define CUSTOM_LIST_REPEAT_STEP_STAGE2_FRAMES 36u
#define CUSTOM_LIST_REPEAT_STEP_STAGE3_FRAMES 66u
#define CUSTOM_LIST_REPEAT_STEP_INTERVAL_SLOW  4u
#define CUSTOM_LIST_REPEAT_STEP_INTERVAL_MED   2u
#define CUSTOM_LIST_REPEAT_STEP_INTERVAL_FAST  1u

#define CUSTOM_LIST_REPEAT_PAGE_INITIAL_DELAY 15u
#define CUSTOM_LIST_REPEAT_PAGE_STAGE2_FRAMES 45u
#define CUSTOM_LIST_REPEAT_PAGE_INTERVAL_SLOW  6u
#define CUSTOM_LIST_REPEAT_PAGE_INTERVAL_FAST  4u

#define CUSTOM_LIST_REPEAT_SE_INTERVAL         4u

struct CustomListScrollRepeat
{
    u16 activeKey;      /* Currently tracked held key (single bit, or 0 when idle). */
    u16 suppressedHeld; /* Scroll keys already held on pane entry; ignored until released. */
    u16 holdFrames;     /* Consecutive frames activeKey has been held (saturates at 0xFFFF). */
    u8 repeatCooldown;  /* Frames remaining until next auto-repeat firing. */
    u8 seCooldown;      /* Frames remaining before next auto-repeat SE_SELECT is allowed. */
};

/*
 * Resets scroll-repeat state on pane entry, modal transitions, or list rebuilds,
 * suppressing any scroll keys already held so entry inputs never trigger an
 * unintended immediate repeat or jump on the next frame.
 *
 * Params:
 *   state    - Target repeat state (no-op if NULL).
 *   heldKeys - Current live GBA held-key bitmask (typically gMain.heldKeys).
 */
static inline void CustomListScrollRepeat_Reset(struct CustomListScrollRepeat *state, u16 heldKeys)
{
    if (state == NULL)
        return;

    state->activeKey = 0;
    state->suppressedHeld = (u16)(heldKeys & (DPAD_ANY | L_BUTTON | R_BUTTON));
    state->holdFrames = 0;
    state->repeatCooldown = 0;
    state->seCooldown = 0;
}

/*
 * Selects a single deterministic navigation key bit from `mask`, giving step
 * keys priority over page keys so diagonal jitter favors row movement.
 *
 * Params:
 *   mask     - Non-zero subset of eligible scroll keys.
 *   stepMask - Bitmask of single-step scroll keys.
 *   pageMask - Bitmask of page-jump scroll keys.
 * Returns:
 *   Single GBA key bit, or 0 when no supported bit is set.
 */
static inline u16 CustomListScrollRepeat_PickKey(u16 mask, u16 stepMask, u16 pageMask)
{
    u16 stepBits = (u16)(mask & stepMask);
    u16 pageBits = (u16)(mask & pageMask);

    if (stepBits & DPAD_UP)
        return DPAD_UP;
    if (stepBits & DPAD_DOWN)
        return DPAD_DOWN;
    if (stepBits & DPAD_LEFT)
        return DPAD_LEFT;
    if (stepBits & DPAD_RIGHT)
        return DPAD_RIGHT;

    if (pageBits & DPAD_LEFT)
        return DPAD_LEFT;
    if (pageBits & DPAD_RIGHT)
        return DPAD_RIGHT;
    if (pageBits & L_BUTTON)
        return L_BUTTON;
    if (pageBits & R_BUTTON)
        return R_BUTTON;

    return 0;
}

/*
 * Computes the frame interval until the next auto-repeat firing based on total
 * hold duration and whether the active key is a page-jump or single-step key.
 *
 * Params:
 *   holdFrames - Total consecutive frames the key has been held.
 *   isPage     - TRUE for +/-10 page-jump keys, FALSE for single-step keys.
 * Returns:
 *   Next repeat cooldown in frames (>= 1).
 */
static inline u8 CustomListScrollRepeat_NextInterval(u16 holdFrames, bool32 isPage)
{
    if (isPage)
    {
        return (holdFrames >= CUSTOM_LIST_REPEAT_PAGE_STAGE2_FRAMES)
            ? CUSTOM_LIST_REPEAT_PAGE_INTERVAL_FAST
            : CUSTOM_LIST_REPEAT_PAGE_INTERVAL_SLOW;
    }

    if (holdFrames >= CUSTOM_LIST_REPEAT_STEP_STAGE3_FRAMES)
        return CUSTOM_LIST_REPEAT_STEP_INTERVAL_FAST;
    if (holdFrames >= CUSTOM_LIST_REPEAT_STEP_STAGE2_FRAMES)
        return CUSTOM_LIST_REPEAT_STEP_INTERVAL_MED;
    return CUSTOM_LIST_REPEAT_STEP_INTERVAL_SLOW;
}

/*
 * Advances the accelerated scroll-repeat state machine by one frame.
 *
 * Params:
 *   state       - Persistent per-list repeat state (returns 0 if NULL).
 *   inputKeys   - Edge/repeat input mask passed to StepInput (used as fallback when heldKeys == 0).
 *   heldKeys    - Live held-key bitmask (typically gMain.heldKeys).
 *   stepMask    - Eligible 3-stage single-step keys (e.g. DPAD_UP | DPAD_DOWN).
 *   pageMask    - Eligible 2-stage page-jump keys (e.g. DPAD_LEFT | DPAD_RIGHT or L_BUTTON | R_BUTTON).
 *   outIsRepeat - Optional output set to TRUE on auto-repeat ticks and FALSE on fresh presses.
 * Returns:
 *   Single triggered key bit for this frame, or 0 if no scroll action fires.
 * Edge cases:
 *   - While `activeKey` remains held, redundant GBA newAndRepeatedKeys bits in `inputKeys`
 *     are ignored so no double-stepping occurs.
 *   - Keys already held when Reset() was called stay suppressed until released.
 */
static inline u16 CustomListScrollRepeat_Step(
    struct CustomListScrollRepeat *state,
    u16 inputKeys,
    u16 heldKeys,
    u16 stepMask,
    u16 pageMask,
    bool32 *outIsRepeat)
{
    u16 eligibleMask = (u16)(stepMask | pageMask);
    u16 heldEligible = (u16)(heldKeys & eligibleMask);
    u16 usableHeld;
    u16 key;

    if (outIsRepeat != NULL)
        *outIsRepeat = FALSE;

    if (state == NULL || eligibleMask == 0)
        return 0;

    if (state->seCooldown > 0)
        state->seCooldown--;

    // Release suppression bits as soon as those buttons are let go.
    state->suppressedHeld = (u16)(state->suppressedHeld & heldEligible);
    usableHeld = (u16)(heldEligible & (u16)(~state->suppressedHeld));

    // Advance an already-held scroll key with multi-stage acceleration.
    if (state->activeKey != 0)
    {
        if ((usableHeld & state->activeKey) != 0)
        {
            if (state->holdFrames < 0xFFFFu)
                state->holdFrames++;
            if (state->repeatCooldown > 0)
                state->repeatCooldown--;
            if (state->repeatCooldown == 0)
            {
                bool32 isPage = (state->activeKey & pageMask) != 0;
                state->repeatCooldown = CustomListScrollRepeat_NextInterval(state->holdFrames, isPage);
                if (outIsRepeat != NULL)
                    *outIsRepeat = TRUE;
                return state->activeKey;
            }
            return 0;
        }

        // Previously tracked key was released; clear before evaluating any remaining held key.
        state->activeKey = 0;
        state->holdFrames = 0;
        state->repeatCooldown = 0;
    }

    // Start tracking a newly held eligible scroll key and fire immediately as a fresh press.
    if (usableHeld != 0)
    {
        key = CustomListScrollRepeat_PickKey(usableHeld, stepMask, pageMask);
        if (key != 0)
        {
            bool32 isPage = (key & pageMask) != 0;
            state->activeKey = key;
            state->holdFrames = 0;
            state->repeatCooldown = isPage
                ? CUSTOM_LIST_REPEAT_PAGE_INITIAL_DELAY
                : CUSTOM_LIST_REPEAT_STEP_INITIAL_DELAY;
            return key;
        }
    }

    // Fallback for edge-only unit tests where gMain.heldKeys stays 0.
    if (heldEligible == 0)
    {
        u16 fallback = (u16)(inputKeys & eligibleMask & (u16)(~state->suppressedHeld));
        if (fallback != 0)
            return CustomListScrollRepeat_PickKey(fallback, stepMask, pageMask);
    }

    return 0;
}

/*
 * Throttles cursor SE playback during high-speed auto-repeat so 30-60 rows/sec
 * scrolling sounds crisp instead of buzzing on GBA audio channels.
 *
 * Params:
 *   state    - Persistent per-list repeat state.
 *   isRepeat - FALSE for fresh taps (always plays), TRUE for auto-repeat ticks.
 * Returns:
 *   TRUE when caller should call PlaySE(SE_SELECT); FALSE when throttled.
 */
static inline bool32 CustomListScrollRepeat_ShouldPlaySe(struct CustomListScrollRepeat *state, bool32 isRepeat)
{
    if (state == NULL || !isRepeat)
    {
        if (state != NULL)
            state->seCooldown = CUSTOM_LIST_REPEAT_SE_INTERVAL;
        return TRUE;
    }

    if (state->seCooldown == 0)
    {
        state->seCooldown = CUSTOM_LIST_REPEAT_SE_INTERVAL;
        return TRUE;
    }
    return FALSE;
}

#endif // GUARD_CUSTOM_LIST_SCROLL_REPEAT_H

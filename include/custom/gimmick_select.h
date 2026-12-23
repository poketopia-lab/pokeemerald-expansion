#ifndef GUARD_CUSTOM_GIMMICK_SELECT_H
#define GUARD_CUSTOM_GIMMICK_SELECT_H

#include "global.h"
#include "battle.h"
#include "battle_gimmick.h"

#if CUSTOM_GIMMICK_SELECT

/* Sprite tile/palette tag range reserved for multi-candidate trigger sprites.
 * Verified unused beyond TAG_TERA_TRIGGER_TILE (0xD790). */
#define CUSTOM_GIMMICK_TRIGGER_TAG_BASE   0xD791u
#define CUSTOM_GIMMICK_MAX_CANDIDATES     (GIMMICKS_COUNT - 1)

/* Horizontal spacing (px) between candidate trigger sprites (icon bbox is 23px). */
#define CUSTOM_GIMMICK_TRIGGER_STEP_X     24
#define CUSTOM_GIMMICK_TRIGGER_MIN_X      20

/* Vertical nudge (px) differentiating the focused candidate from unfocused ones. */
#define CUSTOM_GIMMICK_FOCUS_OFFSET_Y     (-2)
#define CUSTOM_GIMMICK_UNFOCUS_OFFSET_Y   1

/*
 * Returns the bitmask of all gimmicks (1u << enum Gimmick) currently usable
 * by battler, as recorded by AssignUsableGimmicks().
 *
 * Params:
 *   battler - Valid battler index.
 *
 * Returns:
 *   Bitmask of usable gimmicks, or 0 when gBattleStruct is unavailable or
 *   battler is out of range.
 */
u8 CustomGimmickSelect_GetMask(enum BattlerId battler);

/*
 * Counts how many usable gimmicks are set in battler's candidate bitmask.
 *
 * Params:
 *   battler - Valid battler index.
 *
 * Returns:
 *   Number of usable gimmick candidates (0..GIMMICKS_COUNT - 1).
 */
u8 CustomGimmickSelect_GetCandidateCount(enum BattlerId battler);

/*
 * Reports whether battler currently has two or more usable gimmick candidates.
 *
 * Params:
 *   battler - Valid battler index.
 *
 * Returns:
 *   TRUE when at least two gimmicks can be selected.
 */
bool32 CustomGimmickSelect_HasMultiple(enum BattlerId battler);

/*
 * Retrieves the candidate gimmick at slotIndex in enum Gimmick order.
 *
 * Params:
 *   battler   - Valid battler index.
 *   slotIndex - Zero-based index into the ordered candidate list.
 *
 * Returns:
 *   The enum Gimmick at slotIndex, or GIMMICK_NONE if out of range.
 */
enum Gimmick CustomGimmickSelect_GetCandidateAt(enum BattlerId battler, u8 slotIndex);

/*
 * Selects a specific gimmick from battler's usableGimmickMask if permitted.
 * Resets playerSelect to FALSE and updates Z-Move viability/view state.
 *
 * Params:
 *   battler          - Valid battler index.
 *   targetGimmick    - Desired gimmick from usableGimmickMask.
 *   moves            - Current four move slots (used when switching to Z-Move; may be NULL).
 *   outNeedsReload   - Set TRUE when Z-Move preview names must be reverted via ReloadMoveNames.
 *
 * Returns:
 *   TRUE if the selected gimmick changed, FALSE otherwise.
 */
bool32 CustomGimmickSelect_SetSelected(enum BattlerId battler, enum Gimmick targetGimmick, enum Move *moves, bool32 *outNeedsReload);

/*
 * Cycles battler's selected candidate gimmick forward or backward within
 * usableGimmickMask, wrapping around enum Gimmick order.
 *
 * Params:
 *   battler        - Valid battler index.
 *   moves          - Current four move slots (used when switching to Z-Move; may be NULL).
 *   delta          - Direction (+1 next, -1 previous).
 *   outNeedsReload - Set TRUE when Z-Move preview names must be reverted via ReloadMoveNames.
 *
 * Returns:
 *   TRUE if battler has multiple candidates and selection changed, FALSE otherwise.
 */
bool32 CustomGimmickSelect_Cycle(enum BattlerId battler, enum Move *moves, s8 delta, bool32 *outNeedsReload);

/*
 * Creates or reveals the simultaneous multi-candidate trigger sprite bar for
 * battler when two or more gimmicks are usable.
 *
 * Params:
 *   battler - Player-side battler whose candidates should be displayed.
 *
 * Returns:
 *   TRUE if multi-candidate sprites are managed by this module, FALSE when caller
 *   should fall back to the single vanilla trigger sprite.
 */
bool32 CustomGimmickSelect_CreateTriggerSprites(enum BattlerId battler);

/*
 * Updates focus elevation, palette brightness, and armed ON/OFF frame on all
 * active multi-candidate trigger sprites.
 *
 * Params:
 *   battler - Player-side battler whose active candidate state changed.
 */
void CustomGimmickSelect_RefreshTriggerSprites(enum BattlerId battler);

/*
 * Reports whether the multi-candidate trigger sprite bar is currently active.
 */
bool32 CustomGimmickSelect_AreTriggerSpritesActive(void);

/*
 * Reports whether the active multi-candidate trigger bar belongs to battler.
 */
bool32 CustomGimmickSelect_IsTriggerBarMatchingBattler(enum BattlerId battler);

/*
 * Updates the animation frame of the currently focused candidate sprite.
 *
 * Params:
 *   spriteId - Sprite ID passed by upstream ChangeGimmickTriggerSprite callers.
 *   animId   - 0 (OFF) or 1 (armed ON).
 *
 * Returns:
 *   TRUE if handled by the multi-candidate bar, FALSE for vanilla sprite fallback.
 */
bool32 CustomGimmickSelect_ChangeTriggerAnim(u32 spriteId, u32 animId);

/*
 * Slides out all active candidate trigger sprites and frees them once hidden.
 *
 * Returns:
 *   TRUE if handled by the multi-candidate bar, FALSE for vanilla sprite fallback.
 */
bool32 CustomGimmickSelect_HideTriggerSprites(void);

/*
 * Immediately destroys all active multi-candidate trigger sprites and frees
 * their reserved tile/palette tags.
 *
 * Returns:
 *   TRUE if any multi-candidate state was cleaned up, FALSE otherwise.
 */
bool32 CustomGimmickSelect_DestroyTriggerSprites(void);

#endif // CUSTOM_GIMMICK_SELECT

#endif // GUARD_CUSTOM_GIMMICK_SELECT_H

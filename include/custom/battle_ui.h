#ifndef GUARD_CUSTOM_BATTLE_UI_H
#define GUARD_CUSTOM_BATTLE_UI_H

#include "global.h"
#include "constants/battle.h"
#include "custom/mgba_ext.h"

/*
 * 720x480 HD Battle Command UI and top-left Surrender confirmation dialog (HPT8).
 *
 * Design boundaries:
 * - Persistent runtime settings reuse CustomSaveData.customFlags[] bits 12..14
 *   so SaveBlock3 (404 B) and CUSTOM_SAVE_VERSION (v5) remain unchanged.
 * - Default mode is Battle Mode (Bag OFF) with top-left Surrender in DIALOG mode.
 * - On stock mGBA / real GBA (CustomMgbaExt_Probe() == FALSE), all input hooks
 *   and overlay sync calls bypass completely so vanilla 240x160 battle UI runs.
 */

/* Number of 60fps frames required to complete a HOLD / HOLD+DIALOG surrender gauge (0.6s). */
#define CUSTOM_SURRENDER_HOLD_FRAMES 36u

/*
 * Runtime integer mode selecting how the top-left virtual Surrender button behaves.
 * Backed by CustomSaveData.customFlags[] bits 13..14 (00 = DIALOG default).
 */
enum CustomSurrenderMode
{
    CUSTOM_SURRENDER_MODE_DIALOG = 0,      /* Single press opens confirm dialog (default) */
    CUSTOM_SURRENDER_MODE_HOLD = 1,        /* Hold gauge completion surrenders directly */
    CUSTOM_SURRENDER_MODE_HOLD_DIALOG = 2, /* Hold gauge completion opens confirm dialog */
    CUSTOM_SURRENDER_MODE_COUNT = 3,
};

/*
 * Fixed cursor states inside the Surrender confirmation dialog.
 * Opening the dialog always starts at NONE (0) so accidental A presses cannot fire.
 * Left is fixed to YES (1) and Right is fixed to NO (2).
 */
enum CustomSurrenderCursor
{
    CUSTOM_SURRENDER_CURSOR_NONE = 0, /* Initial unselected state: A is ignored */
    CUSTOM_SURRENDER_CURSOR_YES = 1,  /* Left button ("はい"): highlighted only when focused */
    CUSTOM_SURRENDER_CURSOR_NO = 2,   /* Right button ("いいえ"): neutral selection */
};

/*
 * Returns whether Normal Mode (in-battle Bag slot visible) is enabled in CustomSaveData.
 *
 * Returns:
 *   FALSE in default Battle Mode (Bag OFF), TRUE in Normal Mode (Bag ON).
 * Preconditions:
 *   CustomSaveData initialized (falls back safely to FALSE when invalid).
 */
bool32 CustomBattleUi_IsBattleBagEnabled(void);

/*
 * Persists the runtime Battle Bag toggle into CustomSaveData.customFlags[] bit 12.
 *
 * Params:
 *   enabled - FALSE for Battle Mode (Bag OFF, default), TRUE for Normal Mode (Bag ON).
 * Side effects:
 *   Initializes CustomSaveData defaults first if CustomSave_IsValid() is FALSE.
 */
void CustomBattleUi_SetBattleBagEnabled(bool32 enabled);

/*
 * Returns the persisted Surrender trigger mode from CustomSaveData.customFlags[] bits 13..14.
 *
 * Returns:
 *   Valid enum CustomSurrenderMode in [0..2] (invalid bit pattern 3 clamps to DIALOG).
 */
enum CustomSurrenderMode CustomBattleUi_GetSurrenderMode(void);

/*
 * Persists the runtime Surrender trigger mode into CustomSaveData.customFlags[] bits 13..14.
 *
 * Params:
 *   mode - Desired mode in [0..2]; out-of-range values clamp to CUSTOM_SURRENDER_MODE_DIALOG.
 * Side effects:
 *   Initializes CustomSaveData defaults first if CustomSave_IsValid() is FALSE.
 */
void CustomBattleUi_SetSurrenderMode(enum CustomSurrenderMode mode);

/*
 * Resolves the initial Doubles target cursor so opponent targeting defaults to
 * the player's screen-left foe (B_POSITION_OPPONENT_RIGHT) before falling back
 * to screen-right (B_POSITION_OPPONENT_LEFT).
 *
 * Params:
 *   battler    - Active player battler choosing a target.
 *   moveTarget - Resolved enum MoveTarget for the chosen move.
 * Returns:
 *   Initial target enum BattlerId for gMultiUsePlayerCursor.
 */
enum BattlerId CustomBattleUi_GetDefaultDoublesTarget(enum BattlerId battler, enum MoveTarget moveTarget);

#if CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HD_UI

/*
 * Resets all transient HD Battle UI, surrender dialog, hold counter, and dirty
 * publish cache state, and sends an inactive HPT8 packet if currently visible.
 *
 * Side effects:
 *   Clears EWRAM module state and notifies host to drop HPT8 if previously active.
 */
void CustomBattleUi_Reset(void);

/*
 * Reports whether the HPT8 Surrender confirmation modal is currently open.
 * Used by CustomBattleHud to prevent HPT5 from opening over the surrender dialog.
 *
 * Returns:
 *   TRUE while the surrender confirmation modal is open; FALSE otherwise.
 */
bool32 CustomBattleUi_IsSurrenderDialogOpen(void);

/*
 * Returns the current cursor state inside the Surrender confirmation dialog.
 *
 * Returns:
 *   enum CustomSurrenderCursor (0 = unselected, 1 = YES, 2 = NO).
 */
enum CustomSurrenderCursor CustomBattleUi_GetSurrenderCursor(void);

/*
 * Returns the live hold progress gauge percentage [0..100] for HOLD / HOLD+DIALOG modes.
 *
 * Returns:
 *   0 when idle, 1..100 while holding CUSTOM_MGBA_VKEY_SURRENDER.
 */
u8 CustomBattleUi_GetSurrenderHoldPercent(void);

/*
 * Consumes a one-shot pre-confirmed surrender flag for battler so battle_main.c
 * does not show a duplicate GBA vanilla YES/NO forfeit prompt after HD confirmation.
 *
 * Params:
 *   battler - Battler emitting B_ACTION_RUN.
 * Returns:
 *   TRUE once if battler already confirmed surrender via HPT8; FALSE otherwise.
 * Side effects:
 *   Clears battler's pre-confirmed bit when returning TRUE.
 */
bool32 CustomBattleUi_ConsumePreConfirmedSurrender(enum BattlerId battler);

/*
 * Reports whether the Bag slot should be accessible in the active battle.
 * Returns TRUE unconditionally on stock mGBA (Probe() == FALSE) to preserve vanilla fallback.
 *
 * Returns:
 *   TRUE when stock mGBA is active or Normal Mode (Bag ON) is enabled; FALSE in Battle Mode.
 */
bool32 CustomBattleUi_CanUseBagInCurrentBattle(void);

/*
 * Reports whether the active battle allows running or forfeiting (wild battle,
 * Battle Frontier, Trainer Hill, Colosseum, or forfeitable normal trainer battle).
 * Used identically for HPT8's CUSTOM_MGBA_BATTLE_UI_FLAG_CAN_FORFEIT bit and to
 * gate top-left virtual Surrender input so non-forfeitable battles never open the modal.
 *
 * Returns:
 *   TRUE when running or forfeiting is permitted in the active battle; FALSE otherwise.
 */
bool32 CustomBattleUi_CanForfeitInCurrentBattle(void);

/*
 * Reports whether vanilla GBA battle healthboxes, gimmick indicators, weather
 * popup, and L-button hint banners should be suppressed because Poketopia mGBA
 * renders full-time HD healthbar plates and HUD strips instead.
 *
 * Returns:
 *   TRUE when Poketopia mGBA is attached during a supported live battle;
 *   FALSE on stock mGBA / real GBA or unsupported special battle types.
 */
bool32 CustomBattleUi_ShouldHideVanillaHud(void);

/*
 * Records a battler's logical healthbox visibility transition driven by
 * battle_interface.c (SetHealthboxSpriteVisible / SetHealthboxSpriteInvisible)
 * while the physical GBA sprites remain hidden on Poketopia mGBA.
 *
 * Params:
 *   battler - Battler whose healthbox changed logical visibility.
 *   visible - TRUE when shown (send-out / reshow), FALSE when hidden (faint / withdraw).
 * Side effects:
 *   Updates sBattleUi.logicalHealthboxMask and clears screenClosed on visible == TRUE.
 */
void CustomBattleUi_NotifyHealthboxVisibility(enum BattlerId battler, bool32 visible);

/*
 * Marks the battle screen closed when transitioning to Party / Bag / Status
 * submenus and immediately drops any active HPT8 overlay on the host.
 *
 * Side effects:
 *   Sets sBattleUi.screenClosed = TRUE, clears logicalHealthboxMask, and sends
 *   an inactive HPT8 packet if currently visible.
 */
void CustomBattleUi_OnCloseBattleScreen(void);

/*
 * Returns the 4-bit logical healthbox visibility mask (bits 0..3 = slots 0..3).
 *
 * Returns:
 *   Bitmask of slots whose healthboxes are logically visible.
 */
u8 CustomBattleUi_GetLogicalHealthboxMask(void);

/*
 * Pure deterministic evaluator for 1-button direct Action Select shortcuts:
 * rising edge of [Y] emits B_ACTION_SWITCH unconditionally; rising edge of [X]
 * emits B_ACTION_USE_ITEM strictly when bagEnabled is TRUE (Normal Mode).
 *
 * Params:
 *   vkeys      - Live virtual key mask (CUSTOM_MGBA_VKEY_*).
 *   bagEnabled - FALSE for Battle Mode (Bag OFF), TRUE for Normal Mode (Bag ON).
 *   outAction  - Optional output set to B_ACTION_SWITCH or B_ACTION_USE_ITEM.
 * Returns:
 *   TRUE if a shortcut fired on this rising edge; FALSE otherwise.
 */
bool32 CustomBattleUi_StepActionShortcut(u16 vkeys, bool32 bagEnabled, u8 *outAction);

/*
 * Cancels any in-progress surrender hold charge or open confirmation dialog and
 * latches the current virtual key bitmask so resuming HPT8 after HPT5, fades, or
 * animations never carries over stale holdFrames or fires a false rising edge.
 *
 * Params:
 *   rawVkeys - Current live virtual key bitmask (CUSTOM_MGBA_VKEY_*).
 * Side effects:
 *   Clears surrenderDialogOpen, surrenderCursor, and holdFrames; sets
 *   holdRequireRelease when CUSTOM_MGBA_VKEY_SURRENDER is currently held and
 *   updates prevVkeys to rawVkeys.
 */
void CustomBattleUi_CancelSurrenderHoldAndLatchKeys(u16 rawVkeys);

/*
 * Pure deterministic step function for the top-left Surrender virtual key and
 * confirmation dialog state machine (Modes 0/1/2, hold counter, cursor 0/1/2, SE).
 *
 * Params:
 *   newKeys              - Rising-edge GBA button mask (e.g. gMain.newKeys).
 *   vkeys                - Live virtual key mask (CUSTOM_MGBA_VKEY_*).
 *   outConfirmedSurrender- Optional output set TRUE only when surrender executes.
 *   outSeId              - Optional output set to the SE song ID to play (or 0 for silent).
 * Returns:
 *   TRUE if battle controller input for this frame is consumed (dialog open,
 *   dialog just closed/confirmed, or hold gesture actively charging); FALSE otherwise.
 */
bool32 CustomBattleUi_StepSurrenderInput(u16 newKeys, u16 vkeys, bool32 *outConfirmedSurrender, u16 *outSeId);

/*
 * Pure deterministic D-Pad action-cursor navigator honoring the HPT8 bottom-center
 * POKEMON layout across Battle Mode (2 slots: FIGHT/POKEMON), Normal Trainer Mode
 * (3 slots: FIGHT/BAG/POKEMON), and Normal Wild Mode (4 slots: FIGHT/BAG/POKEMON/RUN).
 *
 * Precondition:
 *   cursor points to the current action slot (or NULL for a safe no-op).
 * Postcondition:
 *   *cursor is always a valid slot for the active mode; DPAD_DOWN from FIGHT (0)
 *   moves to POKEMON (2) consistently in all three modes.
 *
 * Params:
 *   cursor     - In/out cursor value (0=FIGHT, 1=BAG, 2=POKEMON, 3=RUN); no-op if NULL.
 *   newKeys    - Rising-edge GBA button mask.
 *   bagEnabled - FALSE for Battle Mode, TRUE for Normal Mode.
 *   isWild     - TRUE for wild battles, FALSE for trainer/facility battles.
 * Returns:
 *   TRUE if *cursor moved or was normalized to a valid slot; FALSE otherwise.
 */
bool32 CustomBattleUi_StepActionCursor(u8 *cursor, u16 newKeys, bool32 bagEnabled, bool32 isWild);

/*
 * Serializes live battle command state, 4 field battlers (with strict opponent
 * hidden-info redaction), acting player moves (with dynamic types and public
 * matchups), multi-gimmick candidates, and surrender dialog state into HPT8 (464 B).
 *
 * Params:
 *   outPkt  - Destination 464-byte HPT8 buffer (no-op if NULL).
 *   battler - Currently acting player battler.
 *   phase   - Active battle selection phase.
 */
void CustomBattleUi_BuildPacket(struct CustomMgbaBattleUiPacket *outPkt, enum BattlerId battler, enum CustomMgbaBattleUiPhase phase);

/*
 * Per-frame input hook called at the top of HandleInputChooseAction() after HPT5.
 * Bypasses completely on stock mGBA (Probe() == FALSE) and special tutorial/Safari modes.
 *
 * Params:
 *   battler - Player battler choosing an action.
 * Returns:
 *   TRUE if this frame's input was fully handled (caller must return); FALSE to let
 *   vanilla A/B/START/SELECT handling proceed.
 */
bool32 CustomBattleUi_TryHandleActionInput(enum BattlerId battler);

/*
 * Per-frame input hook called at the top of Move/Target selection handlers after HPT5.
 * Tracks active phase for HPT8 sync and handles top-left Surrender trigger / modal.
 *
 * Params:
 *   battler - Player battler choosing a move or target.
 *   phase   - CUSTOM_MGBA_BATTLE_UI_PHASE_MOVE or TARGET_* phase.
 * Returns:
 *   TRUE if this frame's input was consumed by surrender / pending cancel unwind;
 *   FALSE to let vanilla move/target controls run normally.
 */
bool32 CustomBattleUi_TryHandleMoveOrTargetInput(enum BattlerId battler, enum CustomMgbaBattleUiPhase phase);

/*
 * Reports whether the vanilla GBA 6-Pokeball party status summary bar and its
 * ~93-frame slide/wait animation should be skipped because Poketopia HPT8
 * already displays both 6-slot Pokeball rows permanently in the top HUD bar.
 *
 * Returns:
 *   TRUE on live Poketopia mGBA battles outside the test runner; FALSE otherwise.
 */
bool32 CustomBattleUi_ShouldSkipVanillaPartySummary(void);

/*
 * Starts an HD Ability popup in sBattleUi.popups[] for battler and marks
 * activeAbilityPopUps = TRUE while suppressing vanilla GBA English sprites.
 *
 * Params:
 *   battler - Battler whose ability triggered.
 *   ability - Effective enum Ability ID to display in Japanese.
 * Returns:
 *   TRUE when HD popup took ownership (caller must skip vanilla GBA sprite work);
 *   FALSE on stock mGBA, unsupported battle types, or test runner.
 */
bool32 CustomBattleUi_StartAbilityPopUp(enum BattlerId battler, enum Ability ability);

/*
 * Updates an already-active HD Ability popup (e.g. Trace, Mummy, Receiver) with
 * a new ability ID and sets CUSTOM_MGBA_BATTLE_POPUP_FLAG_UPDATED.
 *
 * Params:
 *   battler - Battler whose popup is being updated.
 *   ability - Replacement enum Ability ID.
 * Returns:
 *   TRUE when handled by the HD popup state; FALSE to let vanilla update sprites.
 */
bool32 CustomBattleUi_UpdateAbilityPopUp(enum BattlerId battler, enum Ability ability);

/*
 * Starts an HD Item popup in sBattleUi.popups[] for battler (e.g. Air Balloon,
 * Booster Energy, Focus Sash) while suppressing vanilla GBA English sprites.
 *
 * Params:
 *   battler - Battler whose item triggered.
 *   item    - enum Item ID to render with icon and Japanese name.
 * Returns:
 *   TRUE when HD popup took ownership; FALSE on stock mGBA or test runner.
 */
bool32 CustomBattleUi_StartItemPopUp(enum BattlerId battler, enum Item item);

/*
 * Requests early slide-out of an active HD popup for battler (matches
 * DestroyAbilityPopUp for fixedPopup abilities/items).
 *
 * Params:
 *   battler - Battler whose popup should slide out.
 * Returns:
 *   TRUE when an HD popup owned this battler; FALSE to let vanilla destroy sprites.
 */
bool32 CustomBattleUi_DestroyPopUp(enum BattlerId battler);

/*
 * Pure deterministic popup state-machine primitives used internally by the live
 * hooks above and directly exercised by CustomBattleUi unit tests without
 * requiring a Poketopia mGBA Probe() attachment.
 */
bool32 CustomBattleUi_BeginPopupSlot(enum BattlerId battler, u8 kind, u16 entryId);
bool32 CustomBattleUi_UpdatePopupSlot(enum BattlerId battler, u16 entryId);
bool32 CustomBattleUi_RequestDestroyPopupSlot(enum BattlerId battler);
void CustomBattleUi_TickPopups(bool32 fixedPopup, u16 *outSeId);
bool32 CustomBattleUi_HasActivePopups(void);

/*
 * Clears any pending surrender unwind, active phase cache, surrender dialog/hold
 * state, and HPT8 overlay when the player battle timer expires on Action, Move,
 * or Target input.
 *
 * Params:
 *   battler - Active player battler whose timer expired.
 */
void CustomBattleUi_ResetInputForTimerExpiry(enum BattlerId battler);

/*
 * Dirty-checked per-frame synchronizer called from BattleMainCB2().
 * Publishes active HPT8 snapshots during player command selection and immediately
 * publishes active=0 on animations, fades, HPT5 open, Bag/Party menus, or battle end.
 * Complete no-op on stock mGBA / real GBA.
 */
void CustomBattleUi_SyncOverlay(void);

#endif // CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HD_UI

#endif // GUARD_CUSTOM_BATTLE_UI_H

#ifndef GUARD_CUSTOM_BATTLE_MSG_HD_H
#define GUARD_CUSTOM_BATTLE_MSG_HD_H

#include "global.h"
#include "constants/battle_string_ids.h"
#include "custom/mgba_ext.h"

#if CUSTOM_MGBA_EXT

/*
 * Resets transient HPTG battle message state at battle initialization and
 * clears any stale host battle message overlay cleanly.
 *
 * Preconditions:
 *   Called when initializing a new battle before the first battle string.
 * Postconditions:
 *   Local pending snapshot is cleared; if Poketopia mGBA is attached, a hidden
 *   HPTG packet (visible = 0) is published.
 */
void CustomBattleMsgHd_Reset(void);

/*
 * Populates an HPTG battle message packet from the current battle state for the
 * given stringID and battler without touching hardware I/O registers.
 * Exposed for deterministic unit testing and used internally by
 * CustomBattleMsgHd_OnBufferString(). No-op if outPkt is NULL.
 */
void CustomBattleMsgHd_BuildPacket(enum StringID stringID, enum BattlerId battler, struct CustomMgbaBattleMsgPacket *outPkt);

/*
 * Captures structured battle string metadata (stringID, special subVariant,
 * Champions 4x/0.25x effectiveness tier, Illusion-safe public species for all
 * active battlers, typed B_BUFF1..3 payloads, move/item/ability/trainer IDs,
 * and cleaned ASCII fallback) immediately after BufferStringBattle() expands
 * gDisplayedStringBattle.
 *
 * Does not publish to the host yet; publication occurs when BattlePutTextOnWindow()
 * actually displays the string on B_WIN_MSG so off-screen/test expansions do not
 * flicker the live HUD.
 */
void CustomBattleMsgHd_OnBufferString(enum StringID stringID, enum BattlerId battler);

/*
 * Handles a B_WIN_MSG display call from BattlePutTextOnWindow().
 *
 * Behavior:
 *   - No-op on stock mGBA (CustomMgbaExt_Probe() == FALSE) or outside battle.
 *   - Hides HPTG when text is NULL or empty (e.g. gText_EmptyString3 clear).
 *   - Publishes the pending structured HPTG snapshot when text matches
 *     gDisplayedStringBattle; otherwise publishes a fallback-only ASCII HPTG
 *     packet (e.g. Link Standby text) so frame styling stays uniform.
 */
void CustomBattleMsgHd_OnPutMsgText(const u8 *text);

/*
 * Synchronizes lightweight per-frame printer status (waiting-for-key indicator)
 * while an HPTG message box is visible. No-op when hidden or on stock mGBA.
 */
void CustomBattleMsgHd_Tick(void);

/*
 * Reports whether GBA B_WIN_MSG text rendering should run in headless mode
 * (skipping BG0 glyph decompression, pixel fills, and VRAM copies while
 * preserving PLAY_SE / WAIT_SE / PAUSE / \p page control flow).
 *
 * Returns:
 *   TRUE on live Poketopia mGBA battles outside the test runner; FALSE otherwise.
 */
bool32 CustomBattleMsgHd_ShouldUseHeadlessPrinter(void);

/*
 * Pure predicate returning whether a GBA battle window ID is completely
 * superseded by the 720x480 HPT8 / HPTG overlays (B_WIN_MSG, Action/Move/PP/
 * Type/Switch/MoveDescription) while preserving rare non-HD windows such as
 * B_WIN_YESNO and B_WIN_LEVEL_UP_BOX.
 *
 * Params:
 *   windowId - Raw GBA battle window ID (B_WIN_* without B_WIN_COPYTOVRAM).
 * Returns:
 *   TRUE if replaced by HD UI; FALSE if vanilla GBA window rendering is needed.
 */
bool32 CustomBattleMsgHd_IsReplaceableBattleWindow(u8 windowId);

/*
 * Live runtime wrapper combining CustomBattleMsgHd_ShouldUseHeadlessPrinter()
 * and CustomBattleMsgHd_IsReplaceableBattleWindow(windowId) for BattlePutTextOnWindow.
 */
bool32 CustomBattleMsgHd_ShouldSkipVanillaBattleWindow(u8 windowId);

/*
 * Pure deterministic waitmessage duration resolver for snappy HD battle pacing:
 * caps long passive waits (requestedFrames > 36 -> 36) and allows A/B skip once
 * currentElapsed reaches the minimum readability floor (8 frames).
 *
 * Params:
 *   requestedFrames - Original battle-script waitmessage frame budget.
 *   currentElapsed  - Current gPauseCounterBattle count before this frame's tick.
 *   newKeys         - Rising-edge GBA button mask (gMain.newKeys).
 *   heldKeys        - Held GBA button mask (gMain.heldKeys).
 * Returns:
 *   Effective frame threshold for this frame's waitmessage comparison.
 */
u16 CustomBattleMsgHd_ComputeFastWaitFrames(u16 requestedFrames, u16 currentElapsed, u16 newKeys, u16 heldKeys);

/*
 * Live runtime hook for Cmd_waitmessage(): applies fast pacing when headless
 * battle messaging is active, and returns requestedFrames unchanged otherwise.
 */
u16 CustomBattleMsgHd_ResolveWaitMessageFrames(u16 requestedFrames, u16 currentElapsed, u16 newKeys, u16 heldKeys);

/*
 * Hides the HPTG battle message text between in-battle lines while keeping the
 * IN_BATTLE flag set so the host maintains the dark Stadium tray and mini-log.
 */
void CustomBattleMsgHd_Hide(void);

/*
 * Signals full battle exit (ReturnFromBattleToOverworld / FreeRestoreBattleData):
 * clears visible=0 and IN_BATTLE=0 so the host drops the bottom tray and resets
 * the battle log ring buffer cleanly before the next battle.
 */
void CustomBattleMsgHd_ExitBattle(void);

#endif // CUSTOM_MGBA_EXT

#endif // GUARD_CUSTOM_BATTLE_MSG_HD_H

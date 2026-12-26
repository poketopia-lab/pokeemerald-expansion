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
 * Hides the HPTG battle message overlay cleanly (e.g. when returning to the
 * overworld / Home / Colosseum after battle). No-op on stock mGBA.
 */
void CustomBattleMsgHd_Hide(void);

#endif // CUSTOM_MGBA_EXT

#endif // GUARD_CUSTOM_BATTLE_MSG_HD_H

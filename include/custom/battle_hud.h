#ifndef GUARD_CUSTOM_BATTLE_HUD_H
#define GUARD_CUSTOM_BATTLE_HUD_H

#include "global.h"
#include "constants/battle.h"
#include "custom/mgba_ext.h"

#if CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HUD

/*
 * Resets the in-battle Field State HD HUD (HPT5) state machine and dismisses
 * the host overlay if it was open.
 *
 * Side effects:
 *   Clears EWRAM HUD state and calls CustomMgbaExt_HideOverlay() when closing.
 */
void CustomBattleHud_Reset(void);

/*
 * Returns whether the 720x480 in-battle Field State HD HUD is currently open.
 *
 * Returns:
 *   TRUE while HPT5 is active and consuming battle controller inputs; FALSE otherwise.
 */
bool32 CustomBattleHud_IsOpen(void);

/*
 * Opens the HPT5 in-battle Field State HUD focused on actingBattler, latches
 * the current virtual-key state, and publishes the initial 464-byte snapshot.
 *
 * Params:
 *   actingBattler - Battler currently choosing an action/move/target.
 *   rawVkeys      - Live bitmask read from CustomMgbaExt_ReadVirtualKeys().
 * Postconditions:
 *   CustomBattleHud_IsOpen() == TRUE and an HPT5 packet has been published.
 */
void CustomBattleHud_Open(enum BattlerId actingBattler, u16 rawVkeys);

/*
 * Advances the HPT5 HUD state machine for one frame of directional / shoulder /
 * dismiss input. Intended for both live gameplay and deterministic unit tests.
 *
 * Params:
 *   newKeys - Rising-edge GBA button bitmask (e.g. gMain.newKeys).
 *   vkeys   - Live host virtual-key bitmask (CUSTOM_MGBA_VKEY_*).
 * Returns:
 *   TRUE if the HUD remains open; FALSE if it was closed or already inactive.
 * Side effects:
 *   Republishes HPT5 when focusSlot changes, or calls CustomMgbaExt_HideOverlay()
 *   when dismissed with B or [ZL].
 */
bool32 CustomBattleHud_StepInput(u16 newKeys, u16 vkeys);

/*
 * Serializes the live battle field, side conditions, and active battlers into
 * a 464-byte HPT5 v1 packet while redacting hidden opponent information
 * (raw HP, ability, held item, moves, PP, unrevealed Tera, Illusion identity,
 * Arceus/Silvally form types, and unrevealed opponent Rock/Extender/Light Clay
 * turn extensions).
 *
 * Params:
 *   outPkt - Destination packet buffer (no-op if NULL).
 */
void CustomBattleHud_BuildPacket(struct CustomMgbaBattleHudPacket *outPkt);

/*
 * Rebuilds the HPT5 packet from live battle state and commits it to the host.
 */
void CustomBattleHud_Publish(void);

/*
 * Per-frame input interceptor for player battle decision screens
 * (Action Select, Move Select, and Doubles Target Select).
 * Safely bypasses on stock mGBA / real GBA and in non-standard battle modes.
 *
 * Params:
 *   battler - Player battler currently awaiting input.
 * Returns:
 *   TRUE if HPT5 opened, handled, or closed on this frame (caller must return
 *   without processing GBA battle inputs); FALSE to let vanilla battle input run.
 */
bool32 CustomBattleHud_TryHandleBattleInput(enum BattlerId battler);

#endif // CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HUD

#endif // GUARD_CUSTOM_BATTLE_HUD_H

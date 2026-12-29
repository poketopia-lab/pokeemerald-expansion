#ifndef GUARD_CUSTOM_BATTLE_HUD_H
#define GUARD_CUSTOM_BATTLE_HUD_H

#include "global.h"
#include "constants/abilities.h"
#include "constants/battle.h"
#include "constants/moves.h"
#include "custom/mgba_ext.h"

#if CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HUD

/*
 * Resets the in-battle Field State HD HUD (HPT5) state machine, clears the
 * player-observed public opponent ledger, and dismisses active HPT5 / HPT6
 * host overlays.
 *
 * Side effects:
 *   Clears EWRAM HUD state, calls CustomMgbaExt_HideOverlay() when HPT5 was
 *   open, and publishes an inactive HPT6 packet when live badges were active.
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
 * Opens the HPT5 in-battle HUD directly on a requested page (`FIELD` or `DETAIL`)
 * focused on actingBattler (used by the Action Select [L] shortcut).
 */
void CustomBattleHud_OpenOnPage(enum BattlerId actingBattler, u16 rawVkeys, u8 page);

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
 * Serializes the live battle field, side conditions, active battlers, player
 * move power/category/public type matchups, and strictly player-observed
 * opponent moves/abilities into a 464-byte HPT5 v1 packet while redacting
 * hidden opponent information.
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
 * Records a move genuinely executed on screen by battler into the isolated
 * player-observed public ledger (never contaminated by omniscient AI structs,
 * and skipped while opponent Illusion is active).
 *
 * Params:
 *   battler - Battler that executed the move.
 *   move    - Move ID executed in combat.
 */
void CustomBattleHud_RecordPublicMove(enum BattlerId battler, enum Move move);

/*
 * Records an ability genuinely triggered or popped up on screen for battler
 * into the isolated player-observed public ledger (skipped while opponent
 * Illusion is active).
 *
 * Params:
 *   battler - Battler whose ability activated publicly.
 *   ability - Revealed enum Ability value.
 */
void CustomBattleHud_RecordPublicAbility(enum BattlerId battler, enum Ability ability);

/*
 * Clears the per-active-slot observed ability override when a battler leaves
 * or enters the field while preserving party-slot memory for normal abilities.
 *
 * Params:
 *   battler - Active battler slot being reset.
 */
void CustomBattleHud_ClearActiveAbility(enum BattlerId battler);

/*
 * Returns the strictly public active ability of battler as known to the player:
 * for player-side battlers returns the current effective ability; for opponents
 * returns ONLY an ability recorded in the player-observed public ledger
 * (ABILITY_NONE when unrevealed, suppressed by Gastro Acid / Neutralizing Gas,
 * or masked by an active Illusion disguise).
 *
 * Params:
 *   battler - Battler whose public ability is queried.
 * Returns:
 *   Observed/public enum Ability, or ABILITY_NONE if unrevealed or suppressed.
 */
enum Ability CustomBattleHud_GetPublicObservedAbility(enum BattlerId battler);

/*
 * Computes the fair-play public move effectiveness code (0..8, supporting up to
 * 8x and down to 1/8x) of atkBattler using move (with displayed moveType) against
 * defBattler. Accounts for all 3 active types (Trick-or-Treat / Forest's Curse),
 * publicly active Air Balloon (only while unpopped and ungrounded), public field
 * effects (Gravity / Smack Down / Ingrain / Magnet Rise / Telekinesis / Primal
 * Weather / Delta Stream / Tar Shot), Mold Breaker, and strictly revealed
 * defender abilities (e.g. Flash Fire, Levitate, Water Absorb, Wonder Guard,
 * Thick Fat, Fluffy, Telepathy). Never leaks unrevealed opponent abilities or
 * hidden Arceus/Silvally/Illusion secrets.
 *
 * Params:
 *   atkBattler    - Acting player battler.
 *   defBattler    - Candidate target battler (opponent or Doubles ally).
 *   move          - Base move ID being evaluated.
 *   moveType      - Resolved dynamic display type of move.
 *   defHiddenType - TRUE when defBattler's type is redacted (Arceus/Silvally).
 * Returns:
 *   enum CustomMgbaTypeEffCode in [0..8].
 */
enum CustomMgbaTypeEffCode CustomBattleHud_ComputePublicMoveEff(
    enum BattlerId atkBattler,
    enum BattlerId defBattler,
    enum Move move,
    enum Type moveType,
    bool32 defHiddenType);

/*
 * Builds the 32-byte HPT6 non-modal live battle HUD packet describing live
 * Doubles opponent HP percentage badges (only visible when Doubles healthboxes
 * are settled, visible, not faded, and not toggled to native START % text).
 *
 * Params:
 *   outPkt - Destination 32-byte HPT6 buffer (no-op if NULL).
 */
void CustomBattleHud_BuildLivePacket(struct CustomMgbaBattleLivePacket *outPkt);

/*
 * Dirty-checked per-frame synchronizer called from BattleMainCB2().
 * Publishes HPT6 to Poketopia mGBA ONLY when badge state or coordinates change;
 * complete no-op on stock mGBA / real GBA.
 */
void CustomBattleHud_SyncLiveOverlay(void);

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

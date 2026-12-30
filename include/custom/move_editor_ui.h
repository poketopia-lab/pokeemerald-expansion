#ifndef GUARD_CUSTOM_MOVE_EDITOR_UI_H
#define GUARD_CUSTOM_MOVE_EDITOR_UI_H

#include "global.h"
#include "custom/mgba_ext.h"

struct ScriptContext;

/*
 * 720x480 HD Move Editor (HPT4 v1) ROM-side state machine and entry points.
 *
 * Design contract:
 * - All learnability queries, duplicate/last-move guards, left-compaction,
 *   slot swaps, and PP Max toggles are delegated strictly to
 *   include/custom/move_editor.h so validation rules are never duplicated.
 * - Move edits (HPT4) and Status edits (HPT3) share one working draft session
 *   (include/custom/editor_session.h) so players can adjust stats, nature, and
 *   moves across both screens and commit all changes together once with B.
 * - Pure state machine entry points (InitForParty / InitForBox / StepInput /
 *   BuildPacket) are public for automated unit tests and HPT3 ZR embedding.
 */

#define CUSTOM_MOVE_AUTO_SLOT 0xFFu
#define CUSTOM_MOVE_SWAP_NONE 0xFFu

/*
 * Initializes the HPT4 Move Editor targeting a Pokemon in gParties[B_TRAINER_PLAYER].
 *
 * Params:
 *   partySlot - Zero-based slot [0..PARTY_SIZE-1], or CUSTOM_MOVE_AUTO_SLOT (0xFF)
 *               to select the first editable non-egg Pokemon in the player party.
 * Returns:
 *   TRUE when a valid editable Party Pokemon was selected; FALSE if partySlot is
 *   out of range, empty, an Egg, a Bad Egg, or (for auto) party has no valid mon.
 * Preconditions:
 *   gParties[B_TRAINER_PLAYER] is initialized.
 * Postconditions:
 *   On TRUE, editor starts on SLOTS pane (slotCursor 0), ALL filter, clean status.
 */
bool32 CustomMoveEditorUi_InitForParty(u8 partySlot);

/*
 * Initializes the HPT4 Move Editor targeting a BoxPokemon in PC storage.
 *
 * Params:
 *   boxId   - Box index in [0..TOTAL_BOXES_COUNT-1].
 *   boxSlot - Slot index in [0..IN_BOX_COUNT-1].
 * Returns:
 *   TRUE when the target Box slot contains a valid editable non-egg Pokemon;
 *   FALSE if gPokemonStoragePtr is NULL, indices are out of range, or slot is
 *   empty / Egg / Bad Egg.
 * Preconditions:
 *   gPokemonStoragePtr is initialized.
 * Postconditions:
 *   On TRUE, editor starts on SLOTS pane (slotCursor 0), ALL filter, bound to (boxId, boxSlot).
 */
bool32 CustomMoveEditorUi_InitForBox(u8 boxId, u8 boxSlot);

/*
 * Initializes the HPT4 Move Editor attached to an already-active shared
 * CustomEditorSession (e.g. when flipping from HPT3 via [ZR]), preserving all
 * unsaved status and move edits without resetting the session snapshot.
 *
 * Params:
 *   sourceKind  - enum CustomMgbaStatusSourceKind (PARTY or BOX).
 *   sourceBoxId - Box index [0..TOTAL_BOXES_COUNT-1] for BOX, or 0xFF for PARTY.
 *   sourceSlot  - Party [0..PARTY_SIZE-1] or Box [0..IN_BOX_COUNT-1] index.
 * Returns:
 *   TRUE when the shared session is active on the requested target; FALSE otherwise.
 */
bool32 CustomMoveEditorUi_InitFromSharedSession(u8 sourceKind, u8 sourceBoxId, u8 sourceSlot);

/*
 * Reports whether the most recent HPT4 exit closed the entire unified editor
 * session (via B exit / Commit / Discard) rather than flipping via [ZL] back to HPT3.
 *
 * Returns:
 *   TRUE when the parent HPT3 should also close immediately; FALSE on [ZL] flip.
 */
bool32 CustomMoveEditorUi_DidCloseSession(void);

/*
 * Reports whether the most recent HPT4 exit requested a full unwind back to
 * Poketopia Home Hub (via confirmed START inside embedded HPTK Pokedex).
 */
bool32 CustomMoveEditorUi_DidRequestHome(void);

/*
 * Reports whether the most recent embedded HPT4 exit requested an immediate
 * switch to the shared HPTM [道具] tab (via [SELECT] under Option 3 controls).
 */
bool32 CustomMoveEditorUi_DidRequestItemUi(void);

/*
 * Synchronizes the edge-detection baseline for virtual keys (REG_CUSTOM_MGBA_EXT_VKEYS)
 * right after opening from another HD screen (such as HPT3 via ZR) so held launch
 * buttons do not fire a spurious action on the first HPT4 frame.
 *
 * Params:
 *   vkeys - Current virtual key bitmask.
 */
void CustomMoveEditorUi_SyncInitialVkeys(u16 vkeys);

/*
 * Advances the HPT4 Move Editor state machine by one input step.
 *
 * Params:
 *   newKeys - Newly pressed (or D-Pad repeated) GBA button bitmask.
 *   vkeys   - Live modified-mGBA virtual button bitmask (REG_CUSTOM_MGBA_EXT_VKEYS).
 * Returns:
 *   TRUE while the editor remains open; FALSE when the player exits from the
 *   SLOTS pane via B (after sending CUSTOM_MGBA_CMD_HIDE via CustomMgbaExt_HideOverlay()).
 * Preconditions:
 *   CustomMoveEditorUi_InitForParty() or InitForBox() succeeded.
 * Postconditions:
 *   Every mutation is persisted immediately to gParties[B_TRAINER_PLAYER] or
 *   gPokemonStoragePtr and published to the host as an HPT4 packet.
 */
bool32 CustomMoveEditorUi_StepInput(u16 newKeys, u16 vkeys);

/*
 * Serializes the currently targeted Pokemon, 4 active move slots, visible
 * candidate window, and editor state into `outPkt` (HPT4 v1, exact 464 B ABI).
 *
 * Params:
 *   outPkt - Destination packet buffer (no-op if NULL).
 * Preconditions:
 *   CustomMoveEditorUi_InitForParty() or InitForBox() was called.
 */
void CustomMoveEditorUi_BuildPacket(struct CustomMgbaMoveEditorPacket *outPkt);

/*
 * Rebuilds the HPT4 packet from live state and publishes it to the mGBA host.
 */
void CustomMoveEditorUi_Publish(void);

/*
 * Marks whether this HPT4 session was launched embedded inside HPT3 via [ZR].
 * When embedded, [ZL] flips cleanly back to the parent HPT3 session without
 * recursive nesting or emitting an intermediate HIDE doorbell.
 *
 * Params:
 *   embedded - TRUE when owned by parent HPT3; FALSE when standalone or under HPT2.
 */
void CustomMoveEditorUi_SetEmbeddedInStatus(bool32 embedded);

/*
 * Retrieves the currently targeted container and slot so a parent HPT3 session
 * can stay synchronized if the player cycled Pokemon via [ZR] inside HPT4.
 *
 * Params:
 *   outSourceKind - Optional output receiving enum CustomMgbaStatusSourceKind.
 *   outBoxId      - Optional output receiving box index (or 0xFF for Party).
 *   outSlot       - Optional output receiving Party [0..5] or Box [0..29] slot.
 * Returns:
 *   TRUE if a valid target was populated; FALSE otherwise.
 */
bool32 CustomMoveEditorUi_GetTarget(u8 *outSourceKind, u8 *outBoxId, u8 *outSlot);

/*
 * Reports whether an embedded HPT3 Status Editor sub-screen (launched via [ZL]
 * from a top-level HPT4 session) is currently active.
 *
 * Returns:
 *   TRUE while HPT3 is active inside HPT4; FALSE otherwise.
 */
bool32 CustomMoveEditorUi_IsEditingStatus(void);

/*
 * Computes the effective BP cost required to commit the current HPT4 move draft
 * relative to the session-start snapshot (after MOVE_EDIT_FREE / SANDBOX_UNLOCK).
 * Pure slot reordering, forgetting, and reverted edits contribute 0 BP.
 *
 * Returns:
 *   Effective BP cost (>= 0), or 0 when inactive, clean, or free.
 */
u16 CustomMoveEditorUi_ComputePendingBpCost(void);

/*
 * Reports whether the HPT4 working draft's 4 move slots or PP bonuses differ
 * from the session-start snapshot.
 *
 * Returns:
 *   TRUE when unsaved draft changes exist; FALSE otherwise.
 */
bool32 CustomMoveEditorUi_IsDraftDirty(void);

/*
 * Validates BP balance, deducts the effective diff BP cost, persists the HPT4
 * working draft to the backing Party or PC Box slot, and refreshes the snapshot.
 * On insufficient BP, preserves the draft intact without modifying BP or backing storage.
 *
 * Params:
 *   outPaidBp - Optional output receiving actual BP deducted (0 when free or clean).
 * Returns:
 *   CUSTOM_MOVE_EDIT_OK on commit (or no-op when clean);
 *   CUSTOM_MOVE_EDIT_ERR_INSUFFICIENT_BP when player BP < effective cost;
 *   CUSTOM_MOVE_EDIT_ERR_INVALID_MON when editor is inactive.
 */
enum CustomMoveEditorResult CustomMoveEditorUi_TryCommit(u16 *outPaidBp);

/*
 * Discards all unsaved HPT4 move draft changes by restoring the session-start
 * snapshot with 0 BP deducted and leaving backing Party/PC storage unmodified.
 */
void CustomMoveEditorUi_DiscardDraft(void);

/*
 * Debug script entry point (Debug -> Scripts... -> Move Editor HD):
 * Safely bypasses on stock mGBA / real GBA (sets gSpecialVar_Result = FALSE).
 * On Poketopia-extended mGBA, seeds a representative sample party (including
 * Incineroar, Smeargle, Rotom-Wash, and Koraidon) when the party has no editable
 * Pokemon, opens the interactive HPT4 editor, and resumes script execution on B exit.
 *
 * Params:
 *   ctx - Active script context (waitAfterCallNative set when non-NULL).
 */
void CustomMoveEditorUi_ScriptLaunch(struct ScriptContext *ctx);

/*
 * Lobby NPC script entry point: opens HPT4 on the player's real party or first
 * populated PC box without injecting sandbox Pokemon.
 *
 * Sets VAR_RESULT = 0 if HD host is absent, 2 if no editable Pokemon exists,
 * or 1 when HPT4 launches successfully.
 */
void CustomMoveEditorUi_ScriptLaunchNoSeed(struct ScriptContext *ctx);

#endif // GUARD_CUSTOM_MOVE_EDITOR_UI_H

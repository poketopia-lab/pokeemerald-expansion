#ifndef GUARD_CUSTOM_STATE_EDITOR_UI_H
#define GUARD_CUSTOM_STATE_EDITOR_UI_H

#include "global.h"
#include "custom/mgba_ext.h"

struct ScriptContext;

/*
 * 720x480 HD Status Editor (HPT3 v1) ROM-side state machine and entry points.
 *
 * Design contract:
 * - All stat calculations, bounds checks, mode locks, and species locks are
 *   delegated strictly to include/custom/state_editor.h so validation rules are
 *   never duplicated in UI code.
 * - Status edits (HPT3) and Move edits (HPT4) share one working draft session
 *   (include/custom/editor_session.h) so players can edit EVs, IVs, Level,
 *   Nature, Ability, Tera, Cosmetics, and Moves together and commit once with B.
 * - Pure state machine entry points (InitForParty / InitForBox / StepInput /
 *   BuildPacket) are public so automated unit tests can exercise all 4 tabs,
 *   lock notifications, quick actions, target switching, and HPT2 round-trips
 *   without running a task loop.
 */

/* Row indices for Tab 0 (CUSTOM_MGBA_STATUS_TAB_EV): UI display order. */
enum CustomStatusEvRow
{
    CUSTOM_STATUS_ROW_EV_HP = 0,
    CUSTOM_STATUS_ROW_EV_ATK = 1,
    CUSTOM_STATUS_ROW_EV_DEF = 2,
    CUSTOM_STATUS_ROW_EV_SPA = 3,
    CUSTOM_STATUS_ROW_EV_SPD = 4,
    CUSTOM_STATUS_ROW_EV_SPE = 5,
    CUSTOM_STATUS_ROW_EV_COUNT = 6,
};

/* Row indices for Tab 1 (CUSTOM_MGBA_STATUS_TAB_IV_LV). */
enum CustomStatusIvLvRow
{
    CUSTOM_STATUS_ROW_IV_HP = 0,
    CUSTOM_STATUS_ROW_IV_ATK = 1,
    CUSTOM_STATUS_ROW_IV_DEF = 2,
    CUSTOM_STATUS_ROW_IV_SPA = 3,
    CUSTOM_STATUS_ROW_IV_SPD = 4,
    CUSTOM_STATUS_ROW_IV_SPE = 5,
    CUSTOM_STATUS_ROW_LEVEL = 6,
    CUSTOM_STATUS_ROW_IV_LV_COUNT = 7,
};

/* Row indices for Tab 2 (CUSTOM_MGBA_STATUS_TAB_TRAITS). */
enum CustomStatusTraitsRow
{
    CUSTOM_STATUS_ROW_NATURE = 0,
    CUSTOM_STATUS_ROW_ABILITY = 1,
    CUSTOM_STATUS_ROW_GENDER = 2,
    CUSTOM_STATUS_ROW_BALL = 3,
    CUSTOM_STATUS_ROW_HELD_ITEM = 4,
    CUSTOM_STATUS_ROW_TRAITS_COUNT = 5,
};

/* Row indices for Tab 3 (CUSTOM_MGBA_STATUS_TAB_GIMMICK). */
enum CustomStatusGimmickRow
{
    CUSTOM_STATUS_ROW_TERA_TYPE = 0,
    CUSTOM_STATUS_ROW_DYNAMAX = 1,
    CUSTOM_STATUS_ROW_GMAX = 2,
    CUSTOM_STATUS_ROW_FRIENDSHIP = 3,
    CUSTOM_STATUS_ROW_GIMMICK_COUNT = 4,
    CUSTOM_STATUS_ROW_GIMMICK_CAP_FORM = 4,
    CUSTOM_STATUS_ROW_GIMMICK_CAP_COUNT = 5,
};

#define CUSTOM_STATUS_AUTO_SLOT 0xFFu

/*
 * Initializes the HPT3 Status Editor targeting a Pokemon in gParties[B_TRAINER_PLAYER].
 *
 * Params:
 *   partySlot - Zero-based slot [0..PARTY_SIZE-1], or CUSTOM_STATUS_AUTO_SLOT (0xFF)
 *               to select the first editable non-egg Pokemon in the player party.
 * Returns:
 *   TRUE when a valid editable Party Pokemon was selected; FALSE if partySlot is
 *   out of range, empty, an Egg, a Bad Egg, or (for auto) party has no valid mon.
 * Preconditions:
 *   gParties[B_TRAINER_PLAYER] and gSaveBlock3Ptr are initialized.
 * Postconditions:
 *   On TRUE, editor starts at Tab 0 (EV), cursorRow 0, with clean status feedback.
 */
bool32 CustomStateEditorUi_InitForParty(u8 partySlot);

/*
 * Initializes the HPT3 Status Editor targeting a BoxPokemon in PC storage.
 *
 * Params:
 *   boxId   - Box index in [0..TOTAL_BOXES_COUNT-1].
 *   boxSlot - Slot index in [0..IN_BOX_COUNT-1].
 * Returns:
 *   TRUE when the target Box slot contains a valid editable non-egg Pokemon;
 *   FALSE if gPokemonStoragePtr is NULL, indices are out of range, or slot is
 *   empty / Egg / Bad Egg.
 * Preconditions:
 *   gPokemonStoragePtr and gSaveBlock3Ptr are initialized.
 * Postconditions:
 *   On TRUE, editor starts at Tab 0 (EV), cursorRow 0, bound to (boxId, boxSlot).
 */
bool32 CustomStateEditorUi_InitForBox(u8 boxId, u8 boxSlot);

/*
 * Initializes the HPT3 Status Editor attached to an already-active shared
 * CustomEditorSession (e.g. when flipping from HPT4 via [ZL]), preserving all
 * unsaved status and move edits without resetting the session snapshot.
 *
 * Params:
 *   sourceKind  - enum CustomMgbaStatusSourceKind (PARTY or BOX).
 *   sourceBoxId - Box index [0..TOTAL_BOXES_COUNT-1] for BOX, or 0xFF for PARTY.
 *   sourceSlot  - Party [0..PARTY_SIZE-1] or Box [0..IN_BOX_COUNT-1] index.
 * Returns:
 *   TRUE when the shared session is active on the requested target; FALSE otherwise.
 */
bool32 CustomStateEditorUi_InitFromSharedSession(u8 sourceKind, u8 sourceBoxId, u8 sourceSlot);

/*
 * Initializes the shared training editor directly on the unified HPTM [道具] tab
 * (Option 3 [SELECT] entry from HPT9 / HPTD / HPT2 Box pane / HPT4).
 * Pressing [ZL] flips to HPT3, [ZR] flips to HPT4, and [B] exits cleanly.
 */
bool32 CustomStateEditorUi_InitForPartyOnItems(u8 partySlot);
bool32 CustomStateEditorUi_InitForBoxOnItems(u8 boxId, u8 boxSlot);
bool32 CustomStateEditorUi_InitFromSharedSessionOnItems(u8 sourceKind, u8 sourceBoxId, u8 sourceSlot);

/*
 * Reports whether the most recent HPT3 exit closed the entire unified editor
 * session (via B exit / Commit / Discard) rather than flipping via [ZR] back to HPT4.
 *
 * Returns:
 *   TRUE when the parent HPT4 should also close immediately; FALSE on [ZR] flip.
 */
bool32 CustomStateEditorUi_DidCloseSession(void);

/*
 * Reports whether the most recent HPT3 exit requested a full unwind back to
 * Poketopia Home Hub (via confirmed START inside embedded HPTK Pokedex).
 */
bool32 CustomStateEditorUi_DidRequestHome(void);

/*
 * Synchronizes the edge-detection baseline for virtual keys (REG_CUSTOM_MGBA_EXT_VKEYS)
 * right after opening from another HD screen (such as HPT2 via ZL/X) so held
 * launch buttons do not fire a spurious action on the first HPT3 frame.
 *
 * Params:
 *   vkeys - Current virtual key bitmask.
 */
void CustomStateEditorUi_SyncInitialVkeys(u16 vkeys);

/*
 * Advances the HPT3 Status Editor state machine by one input step.
 *
 * Params:
 *   newKeys - Newly pressed (or D-Pad repeated) GBA button bitmask.
 *   vkeys   - Live modified-mGBA virtual button bitmask (REG_CUSTOM_MGBA_EXT_VKEYS).
 * Returns:
 *   TRUE while the editor remains open; FALSE when the user presses B to exit
 *   (after sending CUSTOM_MGBA_CMD_HIDE via CustomMgbaExt_HideOverlay()).
 * Preconditions:
 *   CustomStateEditorUi_InitForParty() or InitForBox() succeeded.
 * Postconditions:
 *   Every mutation is persisted immediately to gParties[B_TRAINER_PLAYER] or gPokemonStoragePtr
 *   and published to the host as an HPT3 packet.
 */
bool32 CustomStateEditorUi_StepInput(u16 newKeys, u16 vkeys);

/*
 * Serializes the currently targeted Pokemon and editor state into `outPkt`
 * (HPT3 v1, exact 464 B ABI).
 *
 * Params:
 *   outPkt - Destination packet buffer (no-op if NULL).
 * Preconditions:
 *   CustomStateEditorUi_InitForParty() or InitForBox() was called.
 */
void CustomStateEditorUi_BuildPacket(struct CustomMgbaStatusEditorPacket *outPkt);

/*
 * Rebuilds the HPT3 packet from live state and publishes it to the mGBA host.
 */
void CustomStateEditorUi_Publish(void);

/*
 * Marks whether this HPT3 session was launched embedded inside HPT4 via [ZL].
 * When embedded, [ZR] flips cleanly back to the parent HPT4 session without
 * recursive nesting or emitting an intermediate HIDE doorbell.
 *
 * Params:
 *   embedded - TRUE when owned by parent HPT4; FALSE when standalone or under HPT2.
 */
void CustomStateEditorUi_SetEmbeddedInMoves(bool32 embedded);

/*
 * Retrieves the currently targeted container and slot so a parent HPT4 session
 * can stay synchronized if the player cycled Pokemon via [Y] inside HPT3.
 *
 * Params:
 *   outSourceKind - Optional output receiving enum CustomMgbaStatusSourceKind.
 *   outBoxId      - Optional output receiving box index (or 0xFF for Party).
 *   outSlot       - Optional output receiving Party [0..5] or Box [0..29] slot.
 * Returns:
 *   TRUE if a valid target was populated; FALSE otherwise.
 */
bool32 CustomStateEditorUi_GetTarget(u8 *outSourceKind, u8 *outBoxId, u8 *outSlot);

/*
 * Reports whether the embedded HPT4 Move Editor sub-screen (launched via ZR
 * from HPT3) is currently active and receiving forwarded input.
 *
 * Returns:
 *   TRUE while HPT4 is active inside HPT3; FALSE otherwise.
 */
bool32 CustomStateEditorUi_IsEditingMoves(void);

/*
 * Reports whether the HPT3 Held Item Picker sub-pane is currently active.
 *
 * Returns:
 *   TRUE while the held-item picker owns right-pane focus; FALSE otherwise.
 */
bool32 CustomStateEditorUi_IsItemPickerActive(void);

/*
 * Computes the effective BP cost required to commit the current HPT3 draft
 * relative to the session-start snapshot (after STATE_EDIT_FREE / SANDBOX_UNLOCK).
 * Fields modified and later reverted to their snapshot values contribute 0 BP.
 *
 * Returns:
 *   Effective BP cost (>= 0), or 0 when inactive, clean, or free.
 */
u16 CustomStateEditorUi_ComputePendingBpCost(void);

/*
 * Reports whether any billable/tracked field in the HPT3 working draft differs
 * from the session-start snapshot.
 *
 * Returns:
 *   TRUE when unsaved draft changes exist; FALSE otherwise.
 */
bool32 CustomStateEditorUi_IsDraftDirty(void);

/*
 * Validates BP balance, deducts the effective diff BP cost, persists the HPT3
 * working draft to the backing Party or PC Box slot, and refreshes the snapshot.
 * On insufficient BP, preserves the draft intact without modifying BP or backing storage.
 *
 * Params:
 *   outPaidBp - Optional output receiving actual BP deducted (0 when free or clean).
 * Returns:
 *   CUSTOM_STATE_EDIT_OK on commit (or no-op when clean);
 *   CUSTOM_STATE_EDIT_ERR_INSUFFICIENT_BP when player BP < effective cost;
 *   CUSTOM_STATE_EDIT_ERR_INVALID_MON when editor is inactive.
 */
enum CustomStateEditorResult CustomStateEditorUi_TryCommit(u16 *outPaidBp);

/*
 * Discards all unsaved HPT3 draft changes by restoring the session-start snapshot
 * with 0 BP deducted and leaving backing Party/PC storage unmodified.
 */
void CustomStateEditorUi_DiscardDraft(void);

/*
 * Debug script entry point (Debug -> Scripts... -> Status Editor HD):
 * Safely bypasses on stock mGBA / real GBA (sets gSpecialVar_Result = FALSE).
 * On Poketopia-extended mGBA, seeds sample competitive Pokemon into gParties[B_TRAINER_PLAYER]
 * when the party has no editable Pokemon, opens the interactive HPT3 editor,
 * and resumes script execution when the player exits with B.
 *
 * Params:
 *   ctx - Active script context (waitAfterCallNative set when non-NULL).
 */
void CustomStateEditorUi_ScriptLaunch(struct ScriptContext *ctx);

/*
 * Lobby NPC script entry point: opens HPT3 on the player's real party or first
 * populated PC box without injecting sandbox Pokemon.
 *
 * Sets VAR_RESULT = 0 if HD host is absent, 2 if no editable Pokemon exists,
 * or 1 when HPT3 launches successfully.
 */
void CustomStateEditorUi_ScriptLaunchNoSeed(struct ScriptContext *ctx);

/*
 * Launches HPT3 Status Editor (with seamless [ZR] HPT4 shared draft session)
 * as a child task inside CB2_PoketopiaHome against real party or first
 * populated PC Box without seeding or touching overworld controls.
 *
 * Returns:
 *   TRUE when launched; FALSE when host extension is absent or both Party and
 *   PC Boxes contain zero Pokemon.
 */
bool32 CustomStateEditorUi_StartFromHome(void);

/*
 * Launches HPT3 Status Editor from CB2_PoketopiaHome directly on a specific
 * Party or PC Box target chosen by the player on the Home PREP 2x3 grid.
 *
 * Params:
 *   sourceKind  - enum CustomMgbaStatusSourceKind (PARTY or BOX).
 *   sourceBoxId - Box index [0..TOTAL_BOXES_COUNT-1] for BOX, ignored for PARTY.
 *   sourceSlot  - Party [0..PARTY_SIZE-1] or Box [0..IN_BOX_COUNT-1] slot.
 * Returns:
 *   TRUE when launched; FALSE when host extension is absent or target is uneditable.
 */
bool32 CustomStateEditorUi_StartFromHomeForTarget(u8 sourceKind, u8 sourceBoxId, u8 sourceSlot);

#endif // GUARD_CUSTOM_STATE_EDITOR_UI_H

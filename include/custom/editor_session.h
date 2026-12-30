#ifndef GUARD_CUSTOM_EDITOR_SESSION_H
#define GUARD_CUSTOM_EDITOR_SESSION_H

#include "global.h"
#include "pokemon.h"

/*
 * Shared working-draft session for HPT3 (Status Editor) and HPT4 (Move Editor).
 *
 * Design contract:
 * - A single EWRAM snapshot + working draft Pokemon is shared across HPT3 and
 *   HPT4 while editing one Pokemon so players can adjust EVs, IVs, Level,
 *   Nature, Ability, Tera, Cosmetics, Moves, and PP Max together before
 *   committing once.
 * - Switching between HPT3 ([ZR]) and HPT4 ([ZL]) attaches to the same live
 *   session without prompting or billing mid-edit.
 * - Status changes and Move changes retain independent category free flags
 *   (CUSTOM_ECON_CAT_STATE_EDIT vs CUSTOM_ECON_CAT_MOVE_EDIT, plus global
 *   CUSTOM_SAVE_FLAG_COLOSSEUM_SANDBOX_UNLOCK).
 * - Commit verifies total effective BP before deducting either category and
 *   writes the backing Party or PC Box slot once; insufficient BP preserves
 *   both status and move drafts intact without touching BP or storage.
 * - Held item equip/unequip remains 0 BP and synchronizes immediately across
 *   draft, snapshot, and backing storage to preserve Vanilla Bag conservation.
 */

/* Bitmask bits packed into HPT3/HPT4 packet dirtyScopeMask. */
#define CUSTOM_EDITOR_DIRTY_STATE (1u << 0) /* Status/Nature/EV/IV/Tera/etc. differs from snapshot */
#define CUSTOM_EDITOR_DIRTY_MOVE  (1u << 1) /* Moves or PP bonuses differ from snapshot */
#define CUSTOM_EDITOR_FREE_STATE  (1u << 2) /* STATE_EDIT_FREE or SANDBOX_UNLOCK active */
#define CUSTOM_EDITOR_FREE_MOVE   (1u << 3) /* MOVE_EDIT_FREE or SANDBOX_UNLOCK active */

/*
 * Full diff and BP breakdown comparing the shared working draft against the
 * session-start snapshot.
 */
struct CustomEditorDiffSummary
{
    u16 stateRawBp;
    u16 stateEffBp;
    u16 moveRawBp;
    u16 moveEffBp;
    u16 totalRawBp;
    u16 totalEffBp;
    bool8 stateDirty;
    bool8 moveDirty;
    bool8 anyDirty;
    bool8 stateFree;
    bool8 moveFree;
    u8 dirtyScopeMask;
};

/*
 * Starts a fresh shared draft session by snapshotting the backing Party or PC
 * Box Pokemon into EWRAM, discarding any previous session state.
 *
 * Params:
 *   sourceKind  - enum CustomMgbaStatusSourceKind (PARTY or BOX).
 *   sourceBoxId - Box index [0..TOTAL_BOXES_COUNT-1] for BOX, or 0xFF for PARTY.
 *   sourceSlot  - Party [0..PARTY_SIZE-1] or Box [0..IN_BOX_COUNT-1] index.
 * Returns:
 *   TRUE when the target slot holds a valid non-egg editable Pokemon and the
 *   snapshot was loaded; FALSE otherwise (session becomes inactive).
 * Side effects:
 *   Replaces the static EWRAM snapshot and working draft buffers.
 */
bool32 CustomEditorSession_ResetTarget(u8 sourceKind, u8 sourceBoxId, u8 sourceSlot);

/*
 * Attaches to the already-active shared session when it targets the exact same
 * (sourceKind, sourceBoxId, sourceSlot), preserving all unsaved status and move
 * draft changes. Starts a fresh session via ResetTarget() otherwise.
 *
 * Params:
 *   sourceKind  - enum CustomMgbaStatusSourceKind (PARTY or BOX).
 *   sourceBoxId - Box index [0..TOTAL_BOXES_COUNT-1] for BOX, or 0xFF for PARTY.
 *   sourceSlot  - Party [0..PARTY_SIZE-1] or Box [0..IN_BOX_COUNT-1] index.
 * Returns:
 *   TRUE when an active session is ready for the requested target; FALSE if
 *   target is invalid/empty/Egg/BadEgg.
 */
bool32 CustomEditorSession_AttachOrReset(u8 sourceKind, u8 sourceBoxId, u8 sourceSlot);

/*
 * Marks the shared editor session inactive upon exiting the unified editor.
 * Does not mutate backing Party or PC Box storage.
 */
void CustomEditorSession_End(void);

/*
 * Reports whether a shared editor session is currently active.
 *
 * Returns:
 *   TRUE when active; FALSE otherwise.
 */
bool32 CustomEditorSession_IsActive(void);

/*
 * Returns the current working draft's species directly from EWRAM without
 * copying a full struct Pokemon onto the caller's stack.
 *
 * Returns:
 *   Working draft species when active; SPECIES_NONE when inactive.
 */
enum Species CustomEditorSession_GetDraftSpecies(void);

/*
 * Copies the current live working draft into `outMon` and recalculates its
 * derived battle stats.
 *
 * Params:
 *   outMon - Destination Pokemon buffer (returns FALSE if NULL).
 * Returns:
 *   TRUE when the session is active and `outMon` was populated; FALSE otherwise.
 */
bool32 CustomEditorSession_LoadDraft(struct Pokemon *outMon);

/*
 * Stores an updated working draft Pokemon into the shared EWRAM buffer without
 * touching backing Party/PC storage or BP.
 *
 * Params:
 *   mon - Updated working Pokemon (no-op if NULL or session inactive).
 */
void CustomEditorSession_SaveDraft(const struct Pokemon *mon);

/*
 * Synchronizes a 0-BP held-item change across the shared working draft,
 * session snapshot, and backing Party/PC slot simultaneously so Vanilla Bag
 * mode never loses or duplicates physical items.
 *
 * Params:
 *   heldItem - New held item ID (ITEM_NONE to unequip).
 */
void CustomEditorSession_SyncHeldItem(u16 heldItem);

/*
 * Computes separate and combined raw/effective BP costs and dirty flags for
 * status edits (HPT3) and move edits (HPT4) relative to the session snapshot.
 * Fields changed and reverted back to snapshot values contribute 0 BP.
 *
 * Params:
 *   outDiff - Destination summary struct (no-op if NULL).
 */
void CustomEditorSession_ComputeDiff(struct CustomEditorDiffSummary *outDiff);

/*
 * Reports whether any tracked status or move field differs from the snapshot.
 *
 * Returns:
 *   TRUE when unsaved status or move edits exist; FALSE otherwise.
 */
bool32 CustomEditorSession_IsDirty(void);

/*
 * Computes the combined effective BP cost required to commit all unsaved
 * status and move edits in the active session.
 *
 * Returns:
 *   Total effective BP cost (>= 0), or 0 when inactive, clean, or free.
 */
u16 CustomEditorSession_ComputeTotalPendingBp(void);

/*
 * Atomically validates total BP balance, deducts status and move effective BP
 * under their respective economy categories, writes the working draft once to
 * backing Party/PC storage, and refreshes the snapshot.
 * On insufficient BP, preserves the working draft, BP balance, and backing
 * storage untouched.
 *
 * Params:
 *   outPaidBp      - Optional output receiving actual BP deducted (0 if clean/free/failed).
 *   outShortfallBp - Optional output receiving missing BP (> 0 only on BP shortfall).
 * Returns:
 *   TRUE when committed (or clean no-op); FALSE when session is inactive or BP is insufficient.
 */
bool32 CustomEditorSession_TryCommit(u16 *outPaidBp, u16 *outShortfallBp);

/*
 * Discards all unsaved status and move edits in the shared session by restoring
 * the working draft to the session-start snapshot with 0 BP deducted.
 */
void CustomEditorSession_Discard(void);

/*
 * Formats a UTF-8 Japanese shortfall toast ("BP不足: あと N BP必要") into `dst`.
 *
 * Params:
 *   dst       - Destination UTF-8 byte buffer (no-op if NULL or dstSize == 0).
 *   dstSize   - Capacity of `dst` in bytes including NUL terminator.
 *   shortfall - Missing BP amount.
 */
void CustomEditorSession_FormatShortfallToast(u8 *dst, u32 dstSize, u16 shortfall);

/*
 * Reports whether committed status/move edits or synced held-item swaps have
 * not yet been persisted via batched Auto-Save (only TRUE when Auto-Save is ON).
 */
bool32 CustomEditorSession_NeedsAutosave(void);

/*
 * Legacy mid-session commit Auto-Save probe. Always returns FALSE under batched
 * Auto-Save because Flash writes defer until the outer session/Home boundary.
 */
bool32 CustomEditorSession_NeedsCommitAutosave(void);

/*
 * Clears the shared batched Auto-Save dirty flag once Flash save finishes or is
 * acknowledged by the runtime task / unit test.
 */
void CustomEditorSession_ClearAutosaveFlags(void);

#endif // GUARD_CUSTOM_EDITOR_SESSION_H

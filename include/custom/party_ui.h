#ifndef GUARD_CUSTOM_PARTY_UI_H
#define GUARD_CUSTOM_PARTY_UI_H

#include "global.h"
#include "custom/mgba_ext.h"

#if CUSTOM_MGBA_EXT && CUSTOM_PARTY_HD_UI

/* Mirrors party_menu.c private MENU_DIR_* values so linear navigation stays decoupled. */
#define CUSTOM_PARTY_DIR_DOWN   1
#define CUSTOM_PARTY_DIR_UP    -1
#define CUSTOM_PARTY_DIR_RIGHT  2
#define CUSTOM_PARTY_DIR_LEFT  -2

/*
 * Lightweight state snapshot passed from thin hooks in src/party_menu.c to
 * src/custom_party_ui.c so private static party-menu structures stay decoupled.
 */
struct CustomPartyUiMenuSnapshot
{
    u8 subState;         /* enum CustomMgbaPartySubState */
    s8 cursorSlot;       /* Current party cursor slot [0..5] (or >= PARTY_SIZE) */
    s8 reorderSrcSlot;   /* Source slot [0..5] while reordering, else -1 */
    u8 actionCount;      /* Valid entries in actionIds[] (0..8) */
    u8 actionCursor;     /* Highlighted index in actionIds[] */
    u8 actionIds[8];     /* Normalized enum CustomMgbaPartyActionCode values */
    u16 actionMoveIds[8];/* Move ID for CUSTOM_MGBA_PARTY_ACT_FIELD_MOVE rows */
    u8 messageId;        /* enum CustomMgbaPartyMsgCode */
    u16 bannerItemId;    /* Optional item referenced by message banner */
    u16 bannerSpeciesId; /* Optional species referenced by message banner */
    bool8 yesNoCursorNo; /* TRUE when Yes/No prompt highlights NO */
    bool8 canEditStatus; /* TRUE when focused slot can open HPT3 [ZL] */
    bool8 canEditMoves;  /* TRUE when focused slot can open HPT4 [ZR] */
};

/*
 * Resets all battle-scoped opponent reveal tracking state (6-slot tracker,
 * active disguise references, and cached HPT9 dirty payload).
 *
 * Preconditions:
 *   Called when leaving a battle (FreeRestoreBattleData) or before unit tests.
 * Postconditions:
 *   Next battle starts with a fresh uninitialized opponent reveal tracker.
 */
void CustomPartyUi_ResetBattleTracker(void);

/*
 * Observes live battle state once per frame inside BattleMainCB2() to initialize
 * and update the 6-slot opponent reveal tracker (Preview 6 / Trainer Blind / Wild 1).
 *
 * Disclosure contract:
 *   - Unseen preview mons keep their preview disclosure policy (Arceus '?' / Silvally base).
 *   - Unseen blind overworld trainers stay masked ('?') until observed on field.
 *   - Opponent Illusion never reveals the true Zoroark slot or mutates disguise target state.
 *   - Once an opponent enters field without Illusion, its slot activates; Mega Evolution updates
 *     species/types with MEGA_REVEALED; Arceus/Silvally disclose their live type on send-out
 *     with TYPE_FORM_REVEALED; active Terastallization discloses teraType.
 *   - Never exposes opponent raw HP, maxHp, heldItem, or unrevealed Tera.
 */
void CustomPartyUi_ObserveLiveBattle(void);

/*
 * Returns TRUE when the current party menu mode/layout/action belongs to Phase 1
 * HPT9 scope (Field Party or Singles/Doubles In-Battle Switch) and modified mGBA
 * host extension is active.
 *
 * Returns:
 *   TRUE if HPT9 should render and handle linear navigation; FALSE on stock mGBA,
 *   real hardware, Multi/Link/First battles, or non-Phase-1 item/TM/daycare flows.
 */
bool32 CustomPartyUi_IsSupportedPartyMenu(void);

/*
 * Computes the next linear party slot in [0, partyCount - 1] for HPT9's vertical
 * 6-slot list layout (wrapping cleanly on UP/DOWN and ignoring LEFT/RIGHT).
 *
 * Params:
 *   curSlot     - Current slot index.
 *   movementDir - MENU_DIR_UP / DOWN / LEFT / RIGHT.
 *   partyCount  - Number of valid player party slots (0..PARTY_SIZE).
 * Returns:
 *   Next slot index in [0, partyCount - 1], or curSlot unchanged when partyCount <= 1
 *   or movementDir is horizontal/zero.
 */
s8 CustomPartyUi_ComputeLinearNextSlot(s8 curSlot, s8 movementDir, u8 partyCount);

/*
 * Builds a complete 464-byte HPT9 packet from live player party data, the current
 * party menu snapshot, and (in battle mode) the public opponent reveal tracker.
 *
 * Params:
 *   outPkt - Destination 464-byte packet buffer (no-op if NULL).
 *   snap   - Current party menu snapshot (defaults to empty browse state if NULL).
 * Preconditions:
 *   outPkt is valid writable memory.
 * Postconditions:
 *   outPkt is populated with redacted opponent data and valid header fields.
 */
void CustomPartyUi_BuildPacket(struct CustomMgbaPartyUiPacket *outPkt,
                               const struct CustomPartyUiMenuSnapshot *snap);

/*
 * Synchronizes the HPT9 host overlay each frame while CB2_UpdatePartyMenu() runs.
 * Dirty-checks payload changes to avoid redundant doorbell I/O on idle frames, and
 * hides cleanly if HPT9 is unsupported or full-screen fade-out is running.
 *
 * Params:
 *   snap - Current party menu state snapshot.
 */
void CustomPartyUi_SyncPartyMenu(const struct CustomPartyUiMenuSnapshot *snap);

/*
 * Explicitly hides the HPT9 overlay and clears the dirty cache whenever leaving
 * party_menu (Summary, Bag, HPT3/HPT4, Field Move, or returning to Battle/Field).
 * Safe no-op when HPT9 does not currently own the host overlay.
 */
void CustomPartyUi_Hide(void);

/*
 * Marks HPT9 as yielded without sending HIDE (used when handing off directly to
 * HPT3 Status Editor, HPT4 Move Editor, or HPT5 Field HUD so zero black flash occurs).
 */
void CustomPartyUi_NotifyYieldedToSubOverlay(void);

/*
 * Handles [ZL] toggling of HPT5 (In-Battle Field State HUD) directly from the
 * In-Battle HPT9 switch screen. While HPT5 is open, swallows input until dismissed
 * and then re-publishes HPT9 cleanly.
 *
 * Params:
 *   rawVkeys - Current frame raw virtual key bitmask from CustomMgbaExt_ReadVirtualKeys().
 * Returns:
 *   TRUE if HPT5 consumed input this frame (party_menu should skip normal input);
 *   FALSE otherwise.
 */
bool32 CustomPartyUi_TryStepBattleHudSubOverlay(u16 rawVkeys);

/*
 * Latches virtual key edges (e.g. on menu init or return from submenus) so held
 * [X]/[Y]/[ZL]/[ZR] buttons never re-trigger immediately.
 */
void CustomPartyUi_LatchVkeys(u16 rawVkeys);

/*
 * Opens HPTK BATTLE_RESTRICTED Pokedex directly from battle (HPT8 [ZR] or HPT9 [START]/[ZR])
 * populated strictly with the player's party and publicly revealed/previewed opponent tracker entries.
 *
 * Params:
 *   rawVkeys   - Current raw virtual key bitmask latched into HPTK.
 *   focusSlot  - Preferred player party slot index to highlight initially (0..5, or 0xFF for active lead).
 * Returns:
 *   TRUE when HPTK opened successfully; FALSE otherwise.
 */
bool32 CustomPartyUi_OpenBattlePokedex(u16 rawVkeys, u8 focusSlot);

/*
 * Dismisses HPTK (battle-restricted Pokedex), HPT5 (Field HUD), and HPT9 overlays
 * immediately when the in-battle party switch timer forces the party menu closed.
 */
void CustomPartyUi_DismissOverlaysForTimer(void);

/*
 * Consumes rising-edge virtual shortcut keys ([X] Summary, [Y] Reorder) on HPT9.
 *
 * Params:
 *   rawVkeys - Current frame raw virtual key bitmask.
 * Returns:
 *   Rising-edge subset of (CUSTOM_MGBA_VKEY_X | CUSTOM_MGBA_VKEY_Y), or 0 when
 *   HPT9 is inactive.
 */
u16 CustomPartyUi_ConsumeShortcutVkeys(u16 rawVkeys);

#endif // CUSTOM_MGBA_EXT && CUSTOM_PARTY_HD_UI

#endif // GUARD_CUSTOM_PARTY_UI_H

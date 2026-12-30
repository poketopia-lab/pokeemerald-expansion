#ifndef GUARD_CUSTOM_BOX_UI_H
#define GUARD_CUSTOM_BOX_UI_H

#include "global.h"
#include "custom/mgba_ext.h"

/*
 * 720x480 HD Pokemon Box & Party Organizer (HPTD v1, command 0x000D).
 *
 * Design contract:
 * - Operates directly on gParties[B_TRAINER_PLAYER] (6 slots) and
 *   gPokemonStoragePtr->boxes[0..13][0..29] (420 slots) without requiring
 *   CB2_Overworld or vanilla PC fade/tilemap reloads.
 * - Preserves CustomBattleTeams references across Box-to-Box moves/swaps and
 *   in-place Box sorts, blocks releasing Battle-Team-registered Pokemon, Mail
 *   holders, or the last alive non-egg Party Pokemon, and defaults Release
 *   confirmation to safe NO (0).
 * - Embeds HPT3 (Status/Nature/Tera/Item) via [ZL] and HPT4 (Moves) via [ZR]
 *   on both Party and Box targets with zero-fade return back into HPTD.
 */

#define CUSTOM_BOX_SLOT_NONE 0xFFu

/*
 * Compact EWRAM state for the HPTD Box Organizer state machine.
 */
struct CustomBoxUiState
{
    bool8 active;
    bool8 fromHomeHub;
    bool8 editingStatus;
    bool8 editingMoves;
    bool8 viewingSummary;
    bool8 viewingPokedex;
    bool8 pendingSparring;
    u8 pane;            /* enum CustomMgbaBoxPane */
    u8 boxId;           /* [0..TOTAL_BOXES_COUNT-1] */
    u8 boxCursor;       /* [0..IN_BOX_COUNT-1] */
    u8 partyCursor;     /* [0..PARTY_SIZE-1] */
    u8 modalKind;       /* enum CustomMgbaBoxModal */
    u8 modalCursor;     /* active row/button inside modal */
    u8 sparringFormat;  /* 0=Singles 3v3, 1=Doubles 4v4 */
    bool8 holdingActive;
    u8 holdingPane;
    u8 holdingBoxId;
    u8 holdingSlot;
    u8 filterTypeIdx;   /* index into sBoxFilterTypes[0..18] */
    u8 filterAttr;      /* enum CustomMgbaBoxFilterAttr */
    u8 filterRank;      /* 0 = ALL, 1..9 = CUSTOM_SPECIES_TIER_F..EX + 1 */
    u8 sortMode;        /* enum CustomMgbaBoxSortMode */
    u8 statusCode;      /* enum CustomMgbaBoxStatusCode */
    u16 prevVkeys;
    u8 statusUtf8[60];
};

#if CUSTOM_BOX_HD_UI && CUSTOM_MGBA_EXT

/*
 * Initializes the pure HPTD Box Organizer state machine on `initialBoxId`
 * (passing CUSTOM_BOX_SLOT_NONE uses StorageGetCurrentBox()).
 *
 * Preconditions:
 *   gPokemonStoragePtr and gSaveBlock3Ptr are initialized.
 * Postconditions:
 *   Starts on CUSTOM_BOX_PANE_BOX with clean holding/modal/filter state.
 */
void CustomBoxUi_Init(u8 initialBoxId);

/*
 * Synchronizes virtual-key edge detection right after opening from Home Hub
 * or overworld so launch keys do not fire on the first HPTD frame.
 */
void CustomBoxUi_SyncInitialVkeys(u16 vkeys);

/*
 * Advances the HPTD state machine by one input step (routing inputs into
 * embedded HPT3/HPT4 sub-editors when active).
 *
 * Params:
 *   newKeys - Newly pressed GBA button bitmask.
 *   vkeys   - Live modified-mGBA virtual button bitmask (REG_CUSTOM_MGBA_EXT_VKEYS).
 * Returns:
 *   TRUE while HPTD remains open; FALSE when the user exits via B from the
 *   top-level view (after emitting HIDE when not returning directly to Home Hub).
 */
bool32 CustomBoxUi_StepInput(u16 newKeys, u16 vkeys);

/*
 * Serializes Party [0..5], active Box [0..29], cross-box filter match mask,
 * holding state, modal state, and focused Pokemon full detail into `outPkt`
 * (HPTD v1, exact 464 B ABI).
 */
void CustomBoxUi_BuildPacket(struct CustomMgbaBoxUiPacket *outPkt);

/*
 * Rebuilds and publishes the current HPTD packet to the mGBA host.
 */
void CustomBoxUi_Publish(void);

/*
 * Returns read-only state for unit tests and inspection.
 */
const struct CustomBoxUiState *CustomBoxUi_GetState(void);

/*
 * Reports whether an embedded HPT3 or HPT4 editor is currently active inside HPTD.
 */
bool32 CustomBoxUi_IsEditingStatus(void);
bool32 CustomBoxUi_IsEditingMoves(void);

/*
 * Auto-assembles up to 6 distinct-species Lv50-ready Pokemon from Party + all
 * 14 PC Boxes directly into Party slots while swapping displaced Party mons
 * back into the exact source Box slots and keeping CustomBattleTeams references
 * synchronized.
 *
 * Params:
 *   mode - CUSTOM_BOX_ASSIST_AUTO_BALANCED (type diversity + BST),
 *          CUSTOM_BOX_ASSIST_AUTO_BST (highest BST priority), or
 *          CUSTOM_BOX_ASSIST_KANTO_RECALL (gather Kanto starter 6 back to Party).
 * Returns:
 *   Number of non-egg Party Pokemon after assembly (0 if none exist).
 */
u8 CustomBoxUi_AutoBuildParty(enum CustomMgbaBoxAssistItem mode);

/*
 * Resumes HPTD on its preserved Box/cursor inside CB2_PoketopiaHome (or field)
 * right after a zero-stakes Sparring test battle returns.
 */
void CustomBoxUi_ResumeAfterSparring(u8 battleOutcome);

/*
 * Launches HPTD as a child task of standalone CB2_PoketopiaHome; closing HPTD
 * invokes CustomHome_OnSubOverlayClosed() with zero fade.
 *
 * Returns:
 *   TRUE if launched; FALSE when modified-mGBA extension is absent.
 */
bool32 CustomBoxUi_StartFromHome(void);

/*
 * Launches HPTD from overworld scripts/menus (locks field controls while active
 * and unlocks upon exit).
 *
 * Returns:
 *   TRUE if launched; FALSE when modified-mGBA extension is absent.
 */
bool32 CustomBoxUi_StartFromOverworld(void);

#else

static inline bool32 CustomBoxUi_StartFromHome(void) { return FALSE; }
static inline bool32 CustomBoxUi_StartFromOverworld(void) { return FALSE; }

#endif // CUSTOM_BOX_HD_UI && CUSTOM_MGBA_EXT

#endif // GUARD_CUSTOM_BOX_UI_H

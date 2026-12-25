#include "global.h"
#include "event_data.h"
#include "main.h"
#include "move.h"
#include "pokemon.h"
#include "pokemon_storage_system.h"
#include "random.h"
#include "script.h"
#include "sound.h"
#include "task.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/pokemon.h"
#include "constants/songs.h"
#include "constants/species.h"
#include "custom/economy.h"
#include "custom/mgba_ext.h"
#include "custom/move_editor.h"
#include "custom/move_editor_ui.h"
#include "custom/owned_items.h"
#include "custom/save_data.h"
#include "custom/state_editor.h"
#include "custom/state_editor_ui.h"

#if CUSTOM_MGBA_EXT && CUSTOM_MOVE_EDITOR

/* Compact UTF-8 Japanese status toasts (all verified <= 48 B including NUL). */
/* 技を覚えさせました (28 B) */
static const u8 sMsgMoveTaught[] = { 0xE6, 0x8A, 0x80, 0xE3, 0x82, 0x92, 0xE8, 0xA6, 0x9A, 0xE3, 0x81, 0x88, 0xE3, 0x81, 0x95, 0xE3, 0x81, 0x9B, 0xE3, 0x81, 0xBE, 0xE3, 0x81, 0x97, 0xE3, 0x81, 0x9F, 0x00 };
/* 同じ技のためPPを回復しました (42 B) */
static const u8 sMsgMoveRefreshed[] = { 0xE5, 0x90, 0x8C, 0xE3, 0x81, 0x98, 0xE6, 0x8A, 0x80, 0xE3, 0x81, 0xAE, 0xE3, 0x81, 0x9F, 0xE3, 0x82, 0x81, 0x50, 0x50, 0xE3, 0x82, 0x92, 0xE5, 0x9B, 0x9E, 0xE5, 0xBE, 0xA9, 0xE3, 0x81, 0x97, 0xE3, 0x81, 0xBE, 0xE3, 0x81, 0x97, 0xE3, 0x81, 0x9F, 0x00 };
/* 技を忘れさせました (28 B) */
static const u8 sMsgMoveForgot[] = { 0xE6, 0x8A, 0x80, 0xE3, 0x82, 0x92, 0xE5, 0xBF, 0x98, 0xE3, 0x82, 0x8C, 0xE3, 0x81, 0x95, 0xE3, 0x81, 0x9B, 0xE3, 0x81, 0xBE, 0xE3, 0x81, 0x97, 0xE3, 0x81, 0x9F, 0x00 };
/* 技の順番を入れ替えました (37 B) */
static const u8 sMsgMoveSwapped[] = { 0xE6, 0x8A, 0x80, 0xE3, 0x81, 0xAE, 0xE9, 0xA0, 0x86, 0xE7, 0x95, 0xAA, 0xE3, 0x82, 0x92, 0xE5, 0x85, 0xA5, 0xE3, 0x82, 0x8C, 0xE6, 0x9B, 0xBF, 0xE3, 0x81, 0x88, 0xE3, 0x81, 0xBE, 0xE3, 0x81, 0x97, 0xE3, 0x81, 0x9F, 0x00 };
/* 入れ替え先を選んでAで確定 (38 B) */
static const u8 sMsgSwapSelect[] = { 0xE5, 0x85, 0xA5, 0xE3, 0x82, 0x8C, 0xE6, 0x9B, 0xBF, 0xE3, 0x81, 0x88, 0xE5, 0x85, 0x88, 0xE3, 0x82, 0x92, 0xE9, 0x81, 0xB8, 0xE3, 0x82, 0x93, 0xE3, 0x81, 0xA7, 0x41, 0xE3, 0x81, 0xA7, 0xE7, 0xA2, 0xBA, 0xE5, 0xAE, 0x9A, 0x00 };
/* PPを最大(PPマックス)にしました (43 B) */
static const u8 sMsgPpMaxed[] = { 0x50, 0x50, 0xE3, 0x82, 0x92, 0xE6, 0x9C, 0x80, 0xE5, 0xA4, 0xA7, 0x28, 0x50, 0x50, 0xE3, 0x83, 0x9E, 0xE3, 0x83, 0x83, 0xE3, 0x82, 0xAF, 0xE3, 0x82, 0xB9, 0x29, 0xE3, 0x81, 0xAB, 0xE3, 0x81, 0x97, 0xE3, 0x81, 0xBE, 0xE3, 0x81, 0x97, 0xE3, 0x81, 0x9F, 0x00 };
/* PPを基本値に戻しました (33 B) */
static const u8 sMsgPpBase[] = { 0x50, 0x50, 0xE3, 0x82, 0x92, 0xE5, 0x9F, 0xBA, 0xE6, 0x9C, 0xAC, 0xE5, 0x80, 0xA4, 0xE3, 0x81, 0xAB, 0xE6, 0x88, 0xBB, 0xE3, 0x81, 0x97, 0xE3, 0x81, 0xBE, 0xE3, 0x81, 0x97, 0xE3, 0x81, 0x9F, 0x00 };
/* 全ての技のPPを最大にしました (42 B) */
static const u8 sMsgPpAllMaxed[] = { 0xE5, 0x85, 0xA8, 0xE3, 0x81, 0xA6, 0xE3, 0x81, 0xAE, 0xE6, 0x8A, 0x80, 0xE3, 0x81, 0xAE, 0x50, 0x50, 0xE3, 0x82, 0x92, 0xE6, 0x9C, 0x80, 0xE5, 0xA4, 0xA7, 0xE3, 0x81, 0xAB, 0xE3, 0x81, 0x97, 0xE3, 0x81, 0xBE, 0xE3, 0x81, 0x97, 0xE3, 0x81, 0x9F, 0x00 };
/* その技はすでに覚えています (40 B) */
static const u8 sMsgErrDuplicate[] = { 0xE3, 0x81, 0x9D, 0xE3, 0x81, 0xAE, 0xE6, 0x8A, 0x80, 0xE3, 0x81, 0xAF, 0xE3, 0x81, 0x99, 0xE3, 0x81, 0xA7, 0xE3, 0x81, 0xAB, 0xE8, 0xA6, 0x9A, 0xE3, 0x81, 0x88, 0xE3, 0x81, 0xA6, 0xE3, 0x81, 0x84, 0xE3, 0x81, 0xBE, 0xE3, 0x81, 0x99, 0x00 };
/* 最後の1つの技は忘れられません (44 B) */
static const u8 sMsgErrLastMove[] = { 0xE6, 0x9C, 0x80, 0xE5, 0xBE, 0x8C, 0xE3, 0x81, 0xAE, 0x31, 0xE3, 0x81, 0xA4, 0xE3, 0x81, 0xAE, 0xE6, 0x8A, 0x80, 0xE3, 0x81, 0xAF, 0xE5, 0xBF, 0x98, 0xE3, 0x82, 0x8C, 0xE3, 0x82, 0x89, 0xE3, 0x82, 0x8C, 0xE3, 0x81, 0xBE, 0xE3, 0x81, 0x9B, 0xE3, 0x82, 0x93, 0x00 };
/* このスロットには技がありません (46 B) */
static const u8 sMsgErrEmptySlot[] = { 0xE3, 0x81, 0x93, 0xE3, 0x81, 0xAE, 0xE3, 0x82, 0xB9, 0xE3, 0x83, 0xAD, 0xE3, 0x83, 0x83, 0xE3, 0x83, 0x88, 0xE3, 0x81, 0xAB, 0xE3, 0x81, 0xAF, 0xE6, 0x8A, 0x80, 0xE3, 0x81, 0x8C, 0xE3, 0x81, 0x82, 0xE3, 0x82, 0x8A, 0xE3, 0x81, 0xBE, 0xE3, 0x81, 0x9B, 0xE3, 0x82, 0x93, 0x00 };
/* この技は覚えられません (34 B) */
static const u8 sMsgErrNotLearnable[] = { 0xE3, 0x81, 0x93, 0xE3, 0x81, 0xAE, 0xE6, 0x8A, 0x80, 0xE3, 0x81, 0xAF, 0xE8, 0xA6, 0x9A, 0xE3, 0x81, 0x88, 0xE3, 0x82, 0x89, 0xE3, 0x82, 0x8C, 0xE3, 0x81, 0xBE, 0xE3, 0x81, 0x9B, 0xE3, 0x82, 0x93, 0x00 };
/* 該当する候補技がありません (40 B) */
static const u8 sMsgErrNoCandidates[] = { 0xE8, 0xA9, 0xB2, 0xE5, 0xBD, 0x93, 0xE3, 0x81, 0x99, 0xE3, 0x82, 0x8B, 0xE5, 0x80, 0x99, 0xE8, 0xA3, 0x9C, 0xE6, 0x8A, 0x80, 0xE3, 0x81, 0x8C, 0xE3, 0x81, 0x82, 0xE3, 0x82, 0x8A, 0xE3, 0x81, 0xBE, 0xE3, 0x81, 0x9B, 0xE3, 0x82, 0x93, 0x00 };
/* 編集対象を切り替えました (37 B) */
static const u8 sMsgSwitchedMon[] = { 0xE7, 0xB7, 0xA8, 0xE9, 0x9B, 0x86, 0xE5, 0xAF, 0xBE, 0xE8, 0xB1, 0xA1, 0xE3, 0x82, 0x92, 0xE5, 0x88, 0x87, 0xE3, 0x82, 0x8A, 0xE6, 0x9B, 0xBF, 0xE3, 0x81, 0x88, 0xE3, 0x81, 0xBE, 0xE3, 0x81, 0x97, 0xE3, 0x81, 0x9F, 0x00 };
/* 他に編集できる個体がいません (43 B) */
static const u8 sMsgNoOtherMon[] = { 0xE4, 0xBB, 0x96, 0xE3, 0x81, 0xAB, 0xE7, 0xB7, 0xA8, 0xE9, 0x9B, 0x86, 0xE3, 0x81, 0xA7, 0xE3, 0x81, 0x8D, 0xE3, 0x82, 0x8B, 0xE5, 0x80, 0x8B, 0xE4, 0xBD, 0x93, 0xE3, 0x81, 0x8C, 0xE3, 0x81, 0x84, 0xE3, 0x81, 0xBE, 0xE3, 0x81, 0x9B, 0xE3, 0x82, 0x93, 0x00 };
/* ステータス編集を反映しました (43 B) */
static const u8 sMsgStatusSynced[] = { 0xE3, 0x82, 0xB9, 0xE3, 0x83, 0x86, 0xE3, 0x83, 0xBC, 0xE3, 0x82, 0xBF, 0xE3, 0x82, 0xB9, 0xE7, 0xB7, 0xA8, 0xE9, 0x9B, 0x86, 0xE3, 0x82, 0x92, 0xE5, 0x8F, 0x8D, 0xE6, 0x98, 0xA0, 0xE3, 0x81, 0x97, 0xE3, 0x81, 0xBE, 0xE3, 0x81, 0x97, 0xE3, 0x81, 0x9F, 0x00 };
/* 並替: 標準(ID順) (22 B) */
static const u8 sMsgSortDefault[] = { 0xE4, 0xB8, 0xA6, 0xE6, 0x9B, 0xBF, 0x3A, 0x20, 0xE6, 0xA8, 0x99, 0xE6, 0xBA, 0x96, 0x28, 0x49, 0x44, 0xE9, 0xA0, 0x86, 0x29, 0x00 };
/* 並替: 威力が高い順 (27 B) */
static const u8 sMsgSortPower[] = { 0xE4, 0xB8, 0xA6, 0xE6, 0x9B, 0xBF, 0x3A, 0x20, 0xE5, 0xA8, 0x81, 0xE5, 0x8A, 0x9B, 0xE3, 0x81, 0x8C, 0xE9, 0xAB, 0x98, 0xE3, 0x81, 0x84, 0xE9, 0xA0, 0x86, 0x00 };
/* 並替: タイプ順 (21 B) */
static const u8 sMsgSortType[] = { 0xE4, 0xB8, 0xA6, 0xE6, 0x9B, 0xBF, 0x3A, 0x20, 0xE3, 0x82, 0xBF, 0xE3, 0x82, 0xA4, 0xE3, 0x83, 0x97, 0xE9, 0xA0, 0x86, 0x00 };
/* 並替: 分類順 (18 B) */
static const u8 sMsgSortCategory[] = { 0xE4, 0xB8, 0xA6, 0xE6, 0x9B, 0xBF, 0x3A, 0x20, 0xE5, 0x88, 0x86, 0xE9, 0xA1, 0x9E, 0xE9, 0xA0, 0x86, 0x00 };
/* 分類絞込: すべて (24 B) */
static const u8 sMsgMoveCatAll[] = { 0xE5, 0x88, 0x86, 0xE9, 0xA1, 0x9E, 0xE7, 0xB5, 0x9E, 0xE8, 0xBE, 0xBC, 0x3A, 0x20, 0xE3, 0x81, 0x99, 0xE3, 0x81, 0xB9, 0xE3, 0x81, 0xA6, 0x00 };
/* 分類絞込: 物理技 (24 B) */
static const u8 sMsgMoveCatPhys[] = { 0xE5, 0x88, 0x86, 0xE9, 0xA1, 0x9E, 0xE7, 0xB5, 0x9E, 0xE8, 0xBE, 0xBC, 0x3A, 0x20, 0xE7, 0x89, 0xA9, 0xE7, 0x90, 0x86, 0xE6, 0x8A, 0x80, 0x00 };
/* 分類絞込: 特殊技 (24 B) */
static const u8 sMsgMoveCatSpec[] = { 0xE5, 0x88, 0x86, 0xE9, 0xA1, 0x9E, 0xE7, 0xB5, 0x9E, 0xE8, 0xBE, 0xBC, 0x3A, 0x20, 0xE7, 0x89, 0xB9, 0xE6, 0xAE, 0x8A, 0xE6, 0x8A, 0x80, 0x00 };
/* 分類絞込: 変化技 (24 B) */
static const u8 sMsgMoveCatStat[] = { 0xE5, 0x88, 0x86, 0xE9, 0xA1, 0x9E, 0xE7, 0xB5, 0x9E, 0xE8, 0xBE, 0xBC, 0x3A, 0x20, 0xE5, 0xA4, 0x89, 0xE5, 0x8C, 0x96, 0xE6, 0x8A, 0x80, 0x00 };
/* タイプ一致(テラス含む)のみ表示 (45 B) */
static const u8 sMsgStabOn[] = { 0xE3, 0x82, 0xBF, 0xE3, 0x82, 0xA4, 0xE3, 0x83, 0x97, 0xE4, 0xB8, 0x80, 0xE8, 0x87, 0xB4, 0x28, 0xE3, 0x83, 0x86, 0xE3, 0x83, 0xA9, 0xE3, 0x82, 0xB9, 0xE5, 0x90, 0xAB, 0xE3, 0x82, 0x80, 0x29, 0xE3, 0x81, 0xAE, 0xE3, 0x81, 0xBF, 0xE8, 0xA1, 0xA8, 0xE7, 0xA4, 0xBA, 0x00 };
/* 全タイプの技を表示 (28 B) */
static const u8 sMsgStabOff[] = { 0xE5, 0x85, 0xA8, 0xE3, 0x82, 0xBF, 0xE3, 0x82, 0xA4, 0xE3, 0x83, 0x97, 0xE3, 0x81, 0xAE, 0xE6, 0x8A, 0x80, 0xE3, 0x82, 0x92, 0xE8, 0xA1, 0xA8, 0xE7, 0xA4, 0xBA, 0x00 };

static const u8 sNextSortMode[CUSTOM_MGBA_MOVE_SORT_COUNT] =
{
    [CUSTOM_MGBA_MOVE_SORT_TYPE]     = CUSTOM_MGBA_MOVE_SORT_POWER,
    [CUSTOM_MGBA_MOVE_SORT_POWER]    = CUSTOM_MGBA_MOVE_SORT_CATEGORY,
    [CUSTOM_MGBA_MOVE_SORT_CATEGORY] = CUSTOM_MGBA_MOVE_SORT_DEFAULT,
    [CUSTOM_MGBA_MOVE_SORT_DEFAULT]  = CUSTOM_MGBA_MOVE_SORT_TYPE,
};

static const u8 *const sSortToastMessages[CUSTOM_MGBA_MOVE_SORT_COUNT] =
{
    [CUSTOM_MGBA_MOVE_SORT_DEFAULT]  = sMsgSortDefault,
    [CUSTOM_MGBA_MOVE_SORT_POWER]    = sMsgSortPower,
    [CUSTOM_MGBA_MOVE_SORT_TYPE]     = sMsgSortType,
    [CUSTOM_MGBA_MOVE_SORT_CATEGORY] = sMsgSortCategory,
};

static const u8 *const sMoveCatToastMessages[CUSTOM_MGBA_MOVE_CAT_COUNT] =
{
    [CUSTOM_MGBA_MOVE_CAT_ALL]      = sMsgMoveCatAll,
    [CUSTOM_MGBA_MOVE_CAT_PHYSICAL] = sMsgMoveCatPhys,
    [CUSTOM_MGBA_MOVE_CAT_SPECIAL]  = sMsgMoveCatSpec,
    [CUSTOM_MGBA_MOVE_CAT_STATUS]   = sMsgMoveCatStat,
};

enum CustomMoveBillingAction
{
    CUSTOM_MOVE_BILLING_ACTION_NONE = 0,
    CUSTOM_MOVE_BILLING_ACTION_EXIT = 1,
    CUSTOM_MOVE_BILLING_ACTION_SWITCH_MON = 2,
    CUSTOM_MOVE_BILLING_ACTION_FLIP_STATUS = 3,
};

struct CustomMoveEditorUiState
{
    bool8 active;
    bool8 launchedFromScript;
    bool8 embeddedInStatus;
    bool8 editingStatus;
    bool8 draftInitialized;
    u8 sourceKind;        /* enum CustomMgbaStatusSourceKind */
    u8 sourceBoxId;       /* 0..TOTAL_BOXES_COUNT-1, or 0xFF for Party */
    u8 sourceSlot;        /* Party [0..5] or Box [0..29] */
    u8 pane;              /* enum CustomMgbaMovePane */
    u8 slotCursor;        /* 0..3 */
    u8 swapSourceSlot;    /* CUSTOM_MOVE_SWAP_NONE (0xFF) or 0..3 */
    u8 activeFilter;      /* enum CustomMoveFilter */
    u8 sortMode;          /* enum CustomMgbaMoveSort */
    u8 categoryFilter;    /* enum CustomMgbaMoveCatFilter */
    u8 stabOnly;          /* 0 or 1 */
    u8 hasForgetEntry;    /* 1 when candidate index 0 is MOVE_NONE forget action */
    u8 detailOpen;        /* 0 = normal editor, 1 = Champions move detail modal */
    u8 detailPage;        /* 0 = page 1, 1 = page 2 (reset on move change / reopen) */
    u8 statusCode;        /* enum CustomMoveEditorResult */
    u8 billingDialog;     /* 0 = closed, 1 = commit/discard modal open */
    u8 billingCursor;     /* 0 = Commit, 1 = Discard, 2 = Continue editing */
    u8 billingAction;     /* enum CustomMoveBillingAction */
    u16 candidateCount;   /* Cached rows including optional index-0 Forget entry */
    u16 allCandidateCount;/* Cached total learnable moves across all sources */
    u16 candidateCursor;  /* Absolute index in [0, candidateCount) */
    u16 candidateScroll;  /* First visible index in candidate list */
    u16 prevVkeys;
    u8 statusUtf8[48];
};

static EWRAM_DATA struct CustomMoveEditorUiState sMoveUiState = {0};
/* Kept in static EWRAM (~4 KiB) to avoid large GBA stack frames when listing Smeargle/Mew pools. */
static EWRAM_DATA struct CustomMoveCandidate sMoveCandidates[CUSTOM_MOVE_EDITOR_MAX_CANDIDATES + 1u];
static EWRAM_DATA struct Pokemon sMoveDraftSnapshot = {0};
static EWRAM_DATA struct Pokemon sMoveDraftMon = {0};

static void SetStatusFeedback(enum CustomMoveEditorResult code, const u8 *utf8)
{
    u32 i;

    sMoveUiState.statusCode = (u8)code;

    // Clear toast when no feedback banner is requested.
    if (utf8 == NULL)
    {
        sMoveUiState.statusUtf8[0] = 0;
        return;
    }

    // Copy raw UTF-8 bytes up to buffer capacity - 1 with guaranteed NUL terminator.
    for (i = 0; i + 1 < sizeof(sMoveUiState.statusUtf8) && utf8[i] != 0; i++)
        sMoveUiState.statusUtf8[i] = utf8[i];
    sMoveUiState.statusUtf8[i] = 0;
}

static bool32 IsEditablePartySlot(u8 slot)
{
    struct Pokemon *mon;
    enum Species species;

    // Reject out-of-range party indices.
    if (slot >= PARTY_SIZE)
        return FALSE;

    // Reject empty slots, Eggs, and corrupted Bad Eggs.
    mon = &gParties[B_TRAINER_PLAYER][slot];
    if (!GetMonData(mon, MON_DATA_SANITY_HAS_SPECIES)
     || GetMonData(mon, MON_DATA_SANITY_IS_EGG)
     || GetMonData(mon, MON_DATA_SANITY_IS_BAD_EGG))
        return FALSE;

    // Verify decrypted species ID is valid and checksum stayed clean.
    species = GetMonData(mon, MON_DATA_SPECIES);
    if (GetMonData(mon, MON_DATA_SANITY_IS_BAD_EGG) || species == SPECIES_NONE || species >= NUM_SPECIES)
        return FALSE;

    // Confirmed editable party member.
    return TRUE;
}

static bool32 IsEditableBoxSlot(u8 boxId, u8 boxSlot)
{
    struct BoxPokemon *boxMon;
    enum Species species;

    // Reject uninitialized PC storage or out-of-range coordinates.
    if (gPokemonStoragePtr == NULL || boxId >= TOTAL_BOXES_COUNT || boxSlot >= IN_BOX_COUNT)
        return FALSE;

    // Reject empty cells, Eggs, and Bad Eggs.
    boxMon = &gPokemonStoragePtr->boxes[boxId][boxSlot];
    if (!GetBoxMonData(boxMon, MON_DATA_SANITY_HAS_SPECIES)
     || GetBoxMonData(boxMon, MON_DATA_SANITY_IS_EGG)
     || GetBoxMonData(boxMon, MON_DATA_SANITY_IS_BAD_EGG))
        return FALSE;

    // Verify decrypted species ID is valid and checksum stayed clean.
    species = GetBoxMonData(boxMon, MON_DATA_SPECIES);
    if (GetBoxMonData(boxMon, MON_DATA_SANITY_IS_BAD_EGG) || species == SPECIES_NONE || species >= NUM_SPECIES)
        return FALSE;

    // Confirmed editable PC Box Pokemon.
    return TRUE;
}

static bool32 ReadMoveBackingMon(struct Pokemon *outMon)
{
    if (outMon == NULL || !sMoveUiState.active)
        return FALSE;

    if (sMoveUiState.sourceKind == CUSTOM_MGBA_STATUS_SOURCE_PARTY)
    {
        if (!IsEditablePartySlot(sMoveUiState.sourceSlot))
            return FALSE;
        *outMon = gParties[B_TRAINER_PLAYER][sMoveUiState.sourceSlot];
        CalculateMonStats(outMon);
        return TRUE;
    }

    if (!IsEditableBoxSlot(sMoveUiState.sourceBoxId, sMoveUiState.sourceSlot))
        return FALSE;

    BoxMonToMon(&gPokemonStoragePtr->boxes[sMoveUiState.sourceBoxId][sMoveUiState.sourceSlot], outMon);
    return TRUE;
}

static void WriteMoveBackingMon(const struct Pokemon *mon)
{
    if (mon == NULL || !sMoveUiState.active)
        return;

    if (sMoveUiState.sourceKind == CUSTOM_MGBA_STATUS_SOURCE_PARTY)
    {
        if (sMoveUiState.sourceSlot < PARTY_SIZE)
            gParties[B_TRAINER_PLAYER][sMoveUiState.sourceSlot] = *mon;
        return;
    }

    if (gPokemonStoragePtr != NULL
     && sMoveUiState.sourceBoxId < TOTAL_BOXES_COUNT
     && sMoveUiState.sourceSlot < IN_BOX_COUNT)
    {
        gPokemonStoragePtr->boxes[sMoveUiState.sourceBoxId][sMoveUiState.sourceSlot] = mon->box;
    }
}

static bool32 TakeMoveDraftSnapshot(void)
{
    if (!ReadMoveBackingMon(&sMoveDraftSnapshot))
    {
        sMoveUiState.draftInitialized = FALSE;
        return FALSE;
    }

    sMoveDraftMon = sMoveDraftSnapshot;
    sMoveUiState.draftInitialized = TRUE;
    return TRUE;
}

static void FormatMoveShortfallToast(u16 shortfall)
{
    static const char sPrefix[] = "BP不足: あと ";
    static const char sSuffix[] = " BP必要";
    char numBuf[8];
    u32 numLen = 0;
    u32 pos = 0;
    u32 i;
    u16 n = shortfall;

    if (n == 0)
        numBuf[numLen++] = '0';
    else
    {
        char rev[8];
        u32 revLen = 0;
        while (n > 0 && revLen < sizeof(rev))
        {
            rev[revLen++] = (char)('0' + (n % 10u));
            n /= 10u;
        }
        while (revLen > 0)
            numBuf[numLen++] = rev[--revLen];
    }

    sMoveUiState.statusCode = (u8)CUSTOM_MOVE_EDIT_ERR_INSUFFICIENT_BP;
    for (i = 0; sPrefix[i] != '\0' && pos + 1u < sizeof(sMoveUiState.statusUtf8); i++)
        sMoveUiState.statusUtf8[pos++] = (u8)sPrefix[i];
    for (i = 0; i < numLen && pos + 1u < sizeof(sMoveUiState.statusUtf8); i++)
        sMoveUiState.statusUtf8[pos++] = (u8)numBuf[i];
    for (i = 0; sSuffix[i] != '\0' && pos + 1u < sizeof(sMoveUiState.statusUtf8); i++)
        sMoveUiState.statusUtf8[pos++] = (u8)sSuffix[i];
    sMoveUiState.statusUtf8[pos] = 0;
}

/*
 * Computes raw diff BP cost and dirty state for sMoveDraftMon vs sMoveDraftSnapshot.
 * - Pure reordering or forgetting costs 0 BP (still marks dirty for explicit confirm/discard).
 * - Reverting any taught move or PP Max back to snapshot drops its cost back to 0 BP.
 * - Each newly learned move (absent from snapshot moves) costs moveTeachPerSlotBp.
 * - Each slot whose PP bonus increased over its snapshot PP bonus costs movePpMaxPerSlotBp.
 */
static void ComputeMoveDraftDiff(u16 *outRawBp, bool32 *outDirty)
{
    const struct CustomEconomyPrices *prices = CustomEconomy_GetPrices();
    u16 origMoves[MAX_MON_MOVES];
    u8 origBonus[MAX_MON_MOVES];
    u16 curMoves[MAX_MON_MOVES];
    u8 curBonus[MAX_MON_MOVES];
    u32 rawCost = 0;
    bool32 dirty = FALSE;
    u32 i;
    u32 j;

    if (outRawBp != NULL)
        *outRawBp = 0;
    if (outDirty != NULL)
        *outDirty = FALSE;

    if (!sMoveUiState.active || !sMoveUiState.draftInitialized)
        return;

    for (i = 0; i < MAX_MON_MOVES; i++)
    {
        origMoves[i] = (u16)GetMonData(&sMoveDraftSnapshot, MON_DATA_MOVE1 + i);
        origBonus[i] = CustomMoveEditor_GetSlotPpBonus(&sMoveDraftSnapshot, (u8)i);
        curMoves[i] = (u16)GetMonData(&sMoveDraftMon, MON_DATA_MOVE1 + i);
        curBonus[i] = CustomMoveEditor_GetSlotPpBonus(&sMoveDraftMon, (u8)i);
        if (origMoves[i] != curMoves[i] || origBonus[i] != curBonus[i])
            dirty = TRUE;
    }

    if (!dirty)
        return;

    for (i = 0; i < MAX_MON_MOVES; i++)
    {
        bool32 existed = FALSE;
        u8 baseBonus = 0;

        if (curMoves[i] == MOVE_NONE)
            continue;

        for (j = 0; j < MAX_MON_MOVES; j++)
        {
            if (origMoves[j] == curMoves[i])
            {
                existed = TRUE;
                baseBonus = origBonus[j];
                break;
            }
        }

        if (!existed)
            rawCost += prices->moveTeachPerSlotBp;

        if (curBonus[i] > baseBonus)
            rawCost += prices->movePpMaxPerSlotBp;
    }

    if (rawCost > 9999u)
        rawCost = 9999u;

    if (outRawBp != NULL)
        *outRawBp = (u16)rawCost;
    if (outDirty != NULL)
        *outDirty = dirty;
}

static bool32 LoadActiveMon(struct Pokemon *outMon)
{
    // Guard NULL output buffer or inactive editor state.
    if (outMon == NULL || !sMoveUiState.active)
        return FALSE;

    if (!sMoveUiState.draftInitialized && !TakeMoveDraftSnapshot())
        return FALSE;

    *outMon = sMoveDraftMon;
    CalculateMonStats(outMon);
    return TRUE;
}

static void CommitActiveMon(const struct Pokemon *mon)
{
    // Mutate only the EWRAM working draft; backing storage updates only on explicit commit.
    if (mon == NULL || !sMoveUiState.active)
        return;

    sMoveDraftMon = *mon;
    sMoveUiState.draftInitialized = TRUE;
}

static void CountSourceOrdinals(u8 *outOrdinal, u8 *outTotal)
{
    u8 total = 0;
    u8 ordinal = 0;
    u8 i;

    // Scan either Party or active PC Box to compute 1-based ordinal among editable Pokemon.
    if (sMoveUiState.sourceKind == CUSTOM_MGBA_STATUS_SOURCE_PARTY)
    {
        for (i = 0; i < PARTY_SIZE; i++)
        {
            if (!IsEditablePartySlot(i))
                continue;
            total++;
            if (i == sMoveUiState.sourceSlot)
                ordinal = total;
        }
    }
    else
    {
        for (i = 0; i < IN_BOX_COUNT; i++)
        {
            if (!IsEditableBoxSlot(sMoveUiState.sourceBoxId, i))
                continue;
            total++;
            if (i == sMoveUiState.sourceSlot)
                ordinal = total;
        }
    }

    if (outOrdinal != NULL)
        *outOrdinal = ordinal;
    if (outTotal != NULL)
        *outTotal = total;
}

static void NormalizeCandidateScroll(void)
{
    // Keep cursor and scroll offset strictly within [0, candidateCount).
    if (sMoveUiState.candidateCount == 0)
    {
        sMoveUiState.candidateCursor = 0;
        sMoveUiState.candidateScroll = 0;
        return;
    }

    if (sMoveUiState.candidateCursor >= sMoveUiState.candidateCount)
        sMoveUiState.candidateCursor = (u16)(sMoveUiState.candidateCount - 1u);

    if (sMoveUiState.candidateCursor < sMoveUiState.candidateScroll)
        sMoveUiState.candidateScroll = sMoveUiState.candidateCursor;
    else if (sMoveUiState.candidateCursor >= sMoveUiState.candidateScroll + CUSTOM_MGBA_MOVE_VISIBLE)
        sMoveUiState.candidateScroll = (u16)(sMoveUiState.candidateCursor - CUSTOM_MGBA_MOVE_VISIBLE + 1u);

    // Clamp trailing scroll so the viewport stays full whenever enough candidates exist.
    if (sMoveUiState.candidateCount <= CUSTOM_MGBA_MOVE_VISIBLE)
    {
        sMoveUiState.candidateScroll = 0;
    }
    else if (sMoveUiState.candidateScroll > (u16)(sMoveUiState.candidateCount - CUSTOM_MGBA_MOVE_VISIBLE))
    {
        sMoveUiState.candidateScroll = (u16)(sMoveUiState.candidateCount - CUSTOM_MGBA_MOVE_VISIBLE);
    }
}

/*
 * Compares two learnable move candidates according to `sortMode` for deterministic
 * in-place ordering on GBA hardware.
 *
 * Params:
 *   a        - Left candidate.
 *   b        - Right candidate.
 *   sortMode - Active enum CustomMgbaMoveSort.
 * Returns:
 *   Negative if `a` precedes `b`, positive if `b` precedes `a`, 0 if equal.
 */
static s32 CompareMoveCandidates(const struct CustomMoveCandidate *a,
                                 const struct CustomMoveCandidate *b,
                                 u8 sortMode)
{
    enum Move ma = (enum Move)a->move;
    enum Move mb = (enum Move)b->move;

    if (sortMode == CUSTOM_MGBA_MOVE_SORT_POWER)
    {
        u32 pa = GetMovePower(ma);
        u32 pb = GetMovePower(mb);
        u32 aa;
        u32 ab;
        u32 ca;
        u32 cb;

        if (pa != pb)
            return (pa > pb) ? -1 : 1;
        aa = GetMoveAccuracy(ma);
        ab = GetMoveAccuracy(mb);
        if (aa == 0)
            aa = 101u;
        if (ab == 0)
            ab = 101u;
        if (aa != ab)
            return (aa > ab) ? -1 : 1;
        ca = GetMoveCategory(ma);
        cb = GetMoveCategory(mb);
        if (ca != cb)
            return (ca < cb) ? -1 : 1;
    }
    else if (sortMode == CUSTOM_MGBA_MOVE_SORT_TYPE)
    {
        u32 ta = GetMoveType(ma);
        u32 tb = GetMoveType(mb);
        u32 pa;
        u32 pb;

        if (ta != tb)
            return (ta < tb) ? -1 : 1;
        pa = GetMovePower(ma);
        pb = GetMovePower(mb);
        if (pa != pb)
            return (pa > pb) ? -1 : 1;
    }
    else if (sortMode == CUSTOM_MGBA_MOVE_SORT_CATEGORY)
    {
        u32 ca = GetMoveCategory(ma);
        u32 cb = GetMoveCategory(mb);
        u32 pa;
        u32 pb;

        if (ca != cb)
            return (ca < cb) ? -1 : 1;
        pa = GetMovePower(ma);
        pb = GetMovePower(mb);
        if (pa != pb)
            return (pa > pb) ? -1 : 1;
    }

    if (ma == mb)
        return 0;
    return (ma < mb) ? -1 : 1;
}

/*
 * Non-recursive in-place Shell sort (Ciura gap sequence) so sorting ~850 Smeargle
 * candidates stays well under 1 GBA frame with O(1) stack.
 */
static void SortMoveCandidates(struct CustomMoveCandidate *arr, u16 count, u8 sortMode)
{
    static const u16 sCiuraGaps[] = { 701, 301, 132, 57, 23, 10, 4, 1 };
    u32 g;

    // Default Move ID order is already emitted sorted by CustomMoveEditor_CollectCandidates.
    if (count <= 1 || sortMode == CUSTOM_MGBA_MOVE_SORT_DEFAULT)
        return;

    for (g = 0; g < ARRAY_COUNT(sCiuraGaps); g++)
    {
        u16 gap = sCiuraGaps[g];
        u16 i;

        if (gap >= count)
            continue;
        for (i = gap; i < count; i++)
        {
            struct CustomMoveCandidate temp = arr[i];
            u16 j = i;

            while (j >= gap && CompareMoveCandidates(&temp, &arr[j - gap], sortMode) < 0)
            {
                arr[j] = arr[j - gap];
                j = (u16)(j - gap);
            }
            arr[j] = temp;
        }
    }
}

/*
 * Places the candidate cursor on the first learnable move (index 1 when row 0 is
 * the virtual Forget action and at least one learnable move exists) while keeping
 * row 0 visible at candidateScroll == 0 so double-tapping A never deletes a move.
 */
static void ResetCandidateCursorDefault(void)
{
    sMoveUiState.candidateScroll = 0;
    if (sMoveUiState.hasForgetEntry && sMoveUiState.candidateCount > 1)
        sMoveUiState.candidateCursor = 1;
    else
        sMoveUiState.candidateCursor = 0;
    NormalizeCandidateScroll();
}

static void RebuildCandidateCache(bool32 resetCursor)
{
    struct Pokemon mon;
    enum Species species;
    enum Type type1;
    enum Type type2;
    enum Type teraType;
    u16 rawCount;
    u16 selectableCount = 0;
    u16 filteredCount = 0;
    u16 i;
    bool32 slotOccupied;
    bool32 includeForget;

    // Clear cache cleanly if target mon cannot be loaded.
    if (!LoadActiveMon(&mon))
    {
        sMoveUiState.candidateCount = 0;
        sMoveUiState.allCandidateCount = 0;
        sMoveUiState.hasForgetEntry = 0;
        sMoveUiState.candidateCursor = 0;
        sMoveUiState.candidateScroll = 0;
        return;
    }

    // Collect full all-gen learnable pool into [1..rawCount], reserving index 0 for Forget.
    sMoveUiState.activeFilter = CUSTOM_MOVE_FILTER_ALL;
    rawCount = CustomMoveEditor_CollectCandidates(&mon, CUSTOM_MOVE_SRC_ALL, &sMoveCandidates[1], CUSTOM_MOVE_EDITOR_MAX_CANDIDATES);
    if (rawCount > CUSTOM_MOVE_EDITOR_MAX_CANDIDATES)
        rawCount = CUSTOM_MOVE_EDITOR_MAX_CANDIDATES;

    // Exclude already-known moves (duplicates) and filter by category + STAB (species types + Tera).
    species = GetMonData(&mon, MON_DATA_SPECIES);
    type1 = gSpeciesInfo[species].types[0];
    type2 = gSpeciesInfo[species].types[1];
    teraType = (enum Type)GetMonData(&mon, MON_DATA_TERA_TYPE);

    for (i = 0; i < rawCount; i++)
    {
        struct CustomMoveCandidate cand = sMoveCandidates[1u + i];
        enum Move mv = (enum Move)cand.move;

        // Drop moves already present in the Pokemon's 4 active slots.
        if (cand.knownSlot != CUSTOM_MOVE_SLOT_NONE)
            continue;
        selectableCount++;

        if (sMoveUiState.categoryFilter == CUSTOM_MGBA_MOVE_CAT_PHYSICAL
         && GetMoveCategory(mv) != DAMAGE_CATEGORY_PHYSICAL)
            continue;
        if (sMoveUiState.categoryFilter == CUSTOM_MGBA_MOVE_CAT_SPECIAL
         && GetMoveCategory(mv) != DAMAGE_CATEGORY_SPECIAL)
            continue;
        if (sMoveUiState.categoryFilter == CUSTOM_MGBA_MOVE_CAT_STATUS
         && GetMoveCategory(mv) != DAMAGE_CATEGORY_STATUS)
            continue;

        if (sMoveUiState.stabOnly)
        {
            enum Type mvType = GetMoveType(mv);
            if (mvType != type1 && mvType != type2 && mvType != teraType)
                continue;
        }

        sMoveCandidates[1u + filteredCount] = cand;
        filteredCount++;
    }
    sMoveUiState.allCandidateCount = selectableCount;

    // Sort filtered learnable moves in-place before deciding whether to pin Forget at index 0.
    SortMoveCandidates(&sMoveCandidates[1], filteredCount, sMoveUiState.sortMode);

    // Pin virtual "Forget move" action at index 0 whenever focused slot is occupied and list is usable.
    slotOccupied = (GetMonData(&mon, MON_DATA_MOVE1 + sMoveUiState.slotCursor) != MOVE_NONE);
    includeForget = slotOccupied
        && (filteredCount > 0
            || (sMoveUiState.categoryFilter == CUSTOM_MGBA_MOVE_CAT_ALL
             && !sMoveUiState.stabOnly));

    if (includeForget)
    {
        sMoveCandidates[0].move = MOVE_NONE;
        sMoveCandidates[0].sourceMask = 0;
        sMoveCandidates[0].knownSlot = CUSTOM_MOVE_SLOT_NONE;
        sMoveUiState.hasForgetEntry = 1;
        sMoveUiState.candidateCount = (u16)(filteredCount + 1u);
    }
    else
    {
        if (filteredCount > 0)
            memmove(&sMoveCandidates[0], &sMoveCandidates[1], filteredCount * sizeof(sMoveCandidates[0]));
        sMoveUiState.hasForgetEntry = 0;
        sMoveUiState.candidateCount = filteredCount;
    }

    if (resetCursor)
        ResetCandidateCursorDefault();
    else
        NormalizeCandidateScroll();
}

static bool32 SwitchToNextTargetMon(void)
{
    u8 limit;
    u8 step;

    limit = (sMoveUiState.sourceKind == CUSTOM_MGBA_STATUS_SOURCE_PARTY) ? PARTY_SIZE : IN_BOX_COUNT;

    // Scan forward with wrap-around for the next non-empty, non-egg Pokemon in the same container.
    for (step = 1; step < limit; step++)
    {
        u8 cand = (u8)((sMoveUiState.sourceSlot + step) % limit);
        bool32 valid = (sMoveUiState.sourceKind == CUSTOM_MGBA_STATUS_SOURCE_PARTY)
            ? IsEditablePartySlot(cand)
            : IsEditableBoxSlot(sMoveUiState.sourceBoxId, cand);
        if (valid)
        {
            sMoveUiState.sourceSlot = cand;
            sMoveUiState.swapSourceSlot = CUSTOM_MOVE_SWAP_NONE;
            sMoveUiState.detailOpen = 0;
            sMoveUiState.detailPage = 0;
            sMoveUiState.slotCursor = 0;
            TakeMoveDraftSnapshot();
            RebuildCandidateCache(TRUE);
            if (sMoveUiState.candidateCount == 0 && sMoveUiState.pane == CUSTOM_MGBA_MOVE_PANE_CANDIDATES)
                sMoveUiState.pane = CUSTOM_MGBA_MOVE_PANE_SLOTS;
            SetStatusFeedback(CUSTOM_MOVE_EDIT_OK, sMsgSwitchedMon);
            return TRUE;
        }
    }

    // Only one editable Pokemon exists in the current container.
    SetStatusFeedback(CUSTOM_MOVE_EDIT_OK, sMsgNoOtherMon);
    return FALSE;
}

static void SwitchCategoryTab(s8 delta)
{
    u8 nextCat;

    // Step top category tab with wrap-around across All / Physical / Special / Status.
    if (delta < 0)
    {
        nextCat = (sMoveUiState.categoryFilter == 0)
            ? (u8)(CUSTOM_MGBA_MOVE_CAT_COUNT - 1u)
            : (u8)(sMoveUiState.categoryFilter - 1u);
    }
    else
    {
        nextCat = (u8)((sMoveUiState.categoryFilter + 1u) % CUSTOM_MGBA_MOVE_CAT_COUNT);
    }

    sMoveUiState.categoryFilter = nextCat;
    RebuildCandidateCache(TRUE);
    SetStatusFeedback(CUSTOM_MOVE_EDIT_OK,
        (sMoveUiState.candidateCount == 0) ? sMsgErrNoCandidates : sMoveCatToastMessages[nextCat]);
}

static void HandleToggleSlotPpMax(void)
{
    struct Pokemon mon;
    enum CustomMoveEditorResult res;

    // Guard invalid active Pokemon cleanly.
    if (!LoadActiveMon(&mon))
        return;

    // Toggle focused slot PP bonus between 0 (base) and 3 (PP Max) via core API.
    res = CustomMoveEditor_ToggleSlotPpMax(&mon, sMoveUiState.slotCursor);
    if (res == CUSTOM_MOVE_EDIT_OK)
    {
        u8 bonus = CustomMoveEditor_GetSlotPpBonus(&mon, sMoveUiState.slotCursor);
        CommitActiveMon(&mon);
        SetStatusFeedback(res, (bonus >= CUSTOM_MOVE_EDITOR_MAX_PP_BONUS) ? sMsgPpMaxed : sMsgPpBase);
        PlaySE(SE_SELECT);
    }
    else
    {
        SetStatusFeedback(res, sMsgErrEmptySlot);
        PlaySE(SE_BOO);
    }
}

static void HandleMaxAllPp(void)
{
    struct Pokemon mon;
    enum CustomMoveEditorResult res;

    // Guard invalid active Pokemon cleanly.
    if (!LoadActiveMon(&mon))
        return;

    // Maximize PP across all occupied move slots via core API.
    res = CustomMoveEditor_MaxAllPp(&mon);
    if (res == CUSTOM_MOVE_EDIT_OK)
    {
        CommitActiveMon(&mon);
        SetStatusFeedback(res, sMsgPpAllMaxed);
        PlaySE(SE_SELECT);
    }
    else
    {
        SetStatusFeedback(res, NULL);
        PlaySE(SE_BOO);
    }
}

static void HandleForgetSlotMove(void)
{
    struct Pokemon mon;
    enum CustomMoveEditorResult res;

    // Guard invalid active Pokemon cleanly.
    if (!LoadActiveMon(&mon))
        return;

    // Clear focused move slot via core API (enforces last-move guard and left-compaction).
    res = CustomMoveEditor_SetMoveSlot(&mon, sMoveUiState.slotCursor, MOVE_NONE);
    if (res == CUSTOM_MOVE_EDIT_OK)
    {
        u8 remaining = CustomMoveEditor_CountMoves(&mon);
        CommitActiveMon(&mon);
        sMoveUiState.swapSourceSlot = CUSTOM_MOVE_SWAP_NONE;
        if (sMoveUiState.slotCursor >= remaining && remaining > 0)
            sMoveUiState.slotCursor = (u8)(remaining - 1u);
        RebuildCandidateCache(FALSE);
        SetStatusFeedback(res, sMsgMoveForgot);
        PlaySE(SE_SELECT);
    }
    else if (res == CUSTOM_MOVE_EDIT_ERR_LAST_MOVE)
    {
        SetStatusFeedback(res, sMsgErrLastMove);
        PlaySE(SE_BOO);
    }
    else
    {
        SetStatusFeedback(res, sMsgErrEmptySlot);
        PlaySE(SE_BOO);
    }
}

static void HandleSwapButtonOrConfirm(void)
{
    struct Pokemon mon;
    enum CustomMoveEditorResult res;

    // Guard invalid active Pokemon cleanly.
    if (!LoadActiveMon(&mon))
        return;

    // First press grabs the focused occupied slot as swap source.
    if (sMoveUiState.swapSourceSlot == CUSTOM_MOVE_SWAP_NONE)
    {
        enum Move focusedMove = (enum Move)GetMonData(&mon, MON_DATA_MOVE1 + sMoveUiState.slotCursor);
        if (focusedMove == MOVE_NONE)
        {
            SetStatusFeedback(CUSTOM_MOVE_EDIT_ERR_EMPTY_SLOT, sMsgErrEmptySlot);
            PlaySE(SE_BOO);
            return;
        }
        sMoveUiState.swapSourceSlot = sMoveUiState.slotCursor;
        SetStatusFeedback(CUSTOM_MOVE_EDIT_OK, sMsgSwapSelect);
        PlaySE(SE_SELECT);
        return;
    }

    // Pressing on the same slot cancels grab cleanly.
    if (sMoveUiState.swapSourceSlot == sMoveUiState.slotCursor)
    {
        sMoveUiState.swapSourceSlot = CUSTOM_MOVE_SWAP_NONE;
        SetStatusFeedback(CUSTOM_MOVE_EDIT_OK, NULL);
        PlaySE(SE_SELECT);
        return;
    }

    // Confirm swap between swapSourceSlot and slotCursor via core API.
    res = CustomMoveEditor_SwapMoveSlots(&mon, sMoveUiState.swapSourceSlot, sMoveUiState.slotCursor);
    if (res == CUSTOM_MOVE_EDIT_OK)
    {
        CommitActiveMon(&mon);
        sMoveUiState.swapSourceSlot = CUSTOM_MOVE_SWAP_NONE;
        RebuildCandidateCache(FALSE);
        SetStatusFeedback(res, sMsgMoveSwapped);
        PlaySE(SE_SELECT);
    }
    else
    {
        SetStatusFeedback(res, sMsgErrEmptySlot);
        PlaySE(SE_BOO);
    }
}

static void SyncSlotForgetEntry(void)
{
    struct Pokemon mon;
    bool32 nowOccupied;

    if (!LoadActiveMon(&mon))
        return;
    nowOccupied = (GetMonData(&mon, MON_DATA_MOVE1 + sMoveUiState.slotCursor) != MOVE_NONE);
    if ((nowOccupied ? 1u : 0u) != sMoveUiState.hasForgetEntry)
        RebuildCandidateCache(TRUE);
}

static bool32 RequestMoveBillingOrAction(enum CustomMoveBillingAction action, u16 vkeys);

static bool32 HandleSlotsPaneInput(u16 newKeys, u16 newlyPressedVkeys, u16 vkeys)
{
    // B cancels pending swap if active; otherwise prompts commit/discard if dirty or exits cleanly.
    if (newKeys & B_BUTTON)
    {
        if (sMoveUiState.swapSourceSlot != CUSTOM_MOVE_SWAP_NONE)
        {
            sMoveUiState.swapSourceSlot = CUSTOM_MOVE_SWAP_NONE;
            SetStatusFeedback(CUSTOM_MOVE_EDIT_OK, NULL);
            PlaySE(SE_SELECT);
            CustomMoveEditorUi_Publish();
            return TRUE;
        }
        return RequestMoveBillingOrAction(CUSTOM_MOVE_BILLING_ACTION_EXIT, vkeys);
    }

    // Up / Down cycle across the 4 active move slots.
    if (newKeys & DPAD_UP)
    {
        sMoveUiState.slotCursor = (sMoveUiState.slotCursor == 0)
            ? (u8)(MAX_MON_MOVES - 1u)
            : (u8)(sMoveUiState.slotCursor - 1u);
        SyncSlotForgetEntry();
        if (sMoveUiState.swapSourceSlot == CUSTOM_MOVE_SWAP_NONE)
            SetStatusFeedback(CUSTOM_MOVE_EDIT_OK, NULL);
        PlaySE(SE_SELECT);
        CustomMoveEditorUi_Publish();
        return TRUE;
    }
    if (newKeys & DPAD_DOWN)
    {
        sMoveUiState.slotCursor = (u8)((sMoveUiState.slotCursor + 1u) % MAX_MON_MOVES);
        SyncSlotForgetEntry();
        if (sMoveUiState.swapSourceSlot == CUSTOM_MOVE_SWAP_NONE)
            SetStatusFeedback(CUSTOM_MOVE_EDIT_OK, NULL);
        PlaySE(SE_SELECT);
        CustomMoveEditorUi_Publish();
        return TRUE;
    }

    // L / R switch damage category tab (All / Physical / Special / Status) live while browsing slots.
    if (newKeys & L_BUTTON)
    {
        SwitchCategoryTab(-1);
        PlaySE(SE_SELECT);
        CustomMoveEditorUi_Publish();
        return TRUE;
    }
    if (newKeys & R_BUTTON)
    {
        SwitchCategoryTab(1);
        PlaySE(SE_SELECT);
        CustomMoveEditorUi_Publish();
        return TRUE;
    }

    // Virtual [ZR] switches to the next editable Pokemon (prompting commit/discard if dirty).
    if (newlyPressedVkeys & CUSTOM_MGBA_VKEY_ZR)
        return RequestMoveBillingOrAction(CUSTOM_MOVE_BILLING_ACTION_SWITCH_MON, vkeys);

    // Virtual [X] opens Champions move detail modal for the focused occupied slot.
    if (newlyPressedVkeys & CUSTOM_MGBA_VKEY_X)
    {
        struct Pokemon mon;

        if (LoadActiveMon(&mon)
         && GetMonData(&mon, MON_DATA_MOVE1 + sMoveUiState.slotCursor) != MOVE_NONE)
        {
            sMoveUiState.swapSourceSlot = CUSTOM_MOVE_SWAP_NONE;
            sMoveUiState.detailOpen = 1;
            sMoveUiState.detailPage = 0;
            SetStatusFeedback(CUSTOM_MOVE_EDIT_OK, NULL);
            PlaySE(SE_SELECT);
        }
        else
        {
            SetStatusFeedback(CUSTOM_MOVE_EDIT_ERR_EMPTY_SLOT, sMsgErrEmptySlot);
            PlaySE(SE_BOO);
        }
        CustomMoveEditorUi_Publish();
        return TRUE;
    }

    // START toggles PP Max (0 <-> 3) on focused slot.
    if (newKeys & START_BUTTON)
    {
        HandleToggleSlotPpMax();
        CustomMoveEditorUi_Publish();
        return TRUE;
    }

    // SELECT maximizes PP across all occupied move slots.
    if (newKeys & SELECT_BUTTON)
    {
        HandleMaxAllPp();
        CustomMoveEditorUi_Publish();
        return TRUE;
    }

    // Virtual [Y] grabs or confirms reordering of move slots.
    if (newlyPressedVkeys & CUSTOM_MGBA_VKEY_Y)
    {
        HandleSwapButtonOrConfirm();
        CustomMoveEditorUi_Publish();
        return TRUE;
    }

    // A (or Right when not swapping) confirms swap or enters the Candidate pane.
    if ((newKeys & A_BUTTON)
     || ((newKeys & DPAD_RIGHT) && sMoveUiState.swapSourceSlot == CUSTOM_MOVE_SWAP_NONE))
    {
        if (sMoveUiState.swapSourceSlot != CUSTOM_MOVE_SWAP_NONE)
        {
            HandleSwapButtonOrConfirm();
            CustomMoveEditorUi_Publish();
            return TRUE;
        }
        if (sMoveUiState.candidateCount == 0)
        {
            SetStatusFeedback(CUSTOM_MOVE_EDIT_ERR_OUT_OF_RANGE, sMsgErrNoCandidates);
            PlaySE(SE_BOO);
            CustomMoveEditorUi_Publish();
            return TRUE;
        }
        sMoveUiState.pane = CUSTOM_MGBA_MOVE_PANE_CANDIDATES;
        ResetCandidateCursorDefault();
        SetStatusFeedback(CUSTOM_MOVE_EDIT_OK, NULL);
        PlaySE(SE_SELECT);
        CustomMoveEditorUi_Publish();
        return TRUE;
    }

    // Editor stays open awaiting input.
    return TRUE;
}

/*
 * Executes the focused candidate row (either virtual row-0 Forget or teaching
 * the selected learnable move into `slotCursor`) and publishes the new packet.
 *
 * Precondition: `sMoveUiState.candidateCount > 0` and `candidateCursor` is in range.
 * Postcondition: Returns FALSE only if the active Pokemon can no longer be loaded.
 */
static bool32 HandleExecuteFocusedCandidate(void)
{
    struct Pokemon mon;
    enum Move chosenMove;
    enum Move prevSlotMove;
    u8 prevCount;
    enum CustomMoveEditorResult res;

    // Reject empty pool cleanly before indexing sMoveCandidates.
    if (sMoveUiState.candidateCount == 0
     || sMoveUiState.candidateCursor >= sMoveUiState.candidateCount)
    {
        SetStatusFeedback(CUSTOM_MOVE_EDIT_ERR_OUT_OF_RANGE, sMsgErrNoCandidates);
        PlaySE(SE_BOO);
        CustomMoveEditorUi_Publish();
        return TRUE;
    }

    chosenMove = (enum Move)sMoveCandidates[sMoveUiState.candidateCursor].move;

    // Virtual row 0 (MOVE_NONE) forgets the focused slot safely with last-move guard.
    if (chosenMove == MOVE_NONE)
    {
        HandleForgetSlotMove();
        if (sMoveUiState.statusCode == CUSTOM_MOVE_EDIT_OK)
            sMoveUiState.pane = CUSTOM_MGBA_MOVE_PANE_SLOTS;
        CustomMoveEditorUi_Publish();
        return TRUE;
    }

    // Abort if backing Pokemon disappeared unexpectedly.
    if (!LoadActiveMon(&mon))
        return FALSE;

    // Apply move write-back via core API and auto-return to Slots pane on success.
    prevCount = CustomMoveEditor_CountMoves(&mon);
    prevSlotMove = (enum Move)GetMonData(&mon, MON_DATA_MOVE1 + sMoveUiState.slotCursor);
    res = CustomMoveEditor_SetMoveSlot(&mon, sMoveUiState.slotCursor, chosenMove);
    if (res == CUSTOM_MOVE_EDIT_OK)
    {
        CommitActiveMon(&mon);
        // Mirror left-compaction target index when teaching into a trailing empty slot.
        if (sMoveUiState.slotCursor > prevCount && prevCount < MAX_MON_MOVES)
            sMoveUiState.slotCursor = prevCount;
        RebuildCandidateCache(FALSE);
        sMoveUiState.pane = CUSTOM_MGBA_MOVE_PANE_SLOTS;
        SetStatusFeedback(res, (prevSlotMove == chosenMove) ? sMsgMoveRefreshed : sMsgMoveTaught);
        PlaySE(SE_SELECT);
    }
    else if (res == CUSTOM_MOVE_EDIT_ERR_DUPLICATE_MOVE)
    {
        SetStatusFeedback(res, sMsgErrDuplicate);
        PlaySE(SE_BOO);
    }
    else
    {
        SetStatusFeedback(res, sMsgErrNotLearnable);
        PlaySE(SE_BOO);
    }
    CustomMoveEditorUi_Publish();

    // Editor stays open after teaching or reporting validation failure.
    return TRUE;
}

/*
 * Handles all input while the Champions Move Detail modal (`detailOpen == 1`) is
 * displayed over either the Slots pane or Candidates pane.
 *
 * Precondition: `sMoveUiState.detailOpen != 0`.
 * Postcondition: Modal consumes navigation and dismiss inputs so pressing B never
 * exits HPT4 directly; pressing A in Candidates closes the modal and teaches.
 */
static bool32 HandleDetailOverlayInput(u16 newKeys, u16 newlyPressedVkeys)
{
    bool32 inCandidates = (sMoveUiState.pane == CUSTOM_MGBA_MOVE_PANE_CANDIDATES);

    // B, [X], or (in Candidates) START dismisses the detail modal without leaving the current pane.
    if ((newKeys & B_BUTTON)
     || (newlyPressedVkeys & CUSTOM_MGBA_VKEY_X)
     || (inCandidates && (newKeys & START_BUTTON)))
    {
        sMoveUiState.detailOpen = 0;
        sMoveUiState.detailPage = 0;
        PlaySE(SE_SELECT);
        CustomMoveEditorUi_Publish();
        return TRUE;
    }

    // Left / Right / L / R toggle page 1 <-> page 2 for long multi-rule move specs (host clamps safely).
    if (newKeys & (DPAD_LEFT | DPAD_RIGHT | L_BUTTON | R_BUTTON))
    {
        sMoveUiState.detailPage = sMoveUiState.detailPage ? 0u : 1u;
        PlaySE(SE_SELECT);
        CustomMoveEditorUi_Publish();
        return TRUE;
    }

    // Up / Down cycle live across valid non-empty moves (skipping empty slots and row-0 Forget).
    if (newKeys & (DPAD_UP | DPAD_DOWN))
    {
        s32 step = (newKeys & DPAD_UP) ? -1 : 1;

        if (!inCandidates)
        {
            struct Pokemon mon;
            u8 i;

            if (LoadActiveMon(&mon))
            {
                for (i = 1; i < MAX_MON_MOVES; i++)
                {
                    u8 nextSlot = (u8)((sMoveUiState.slotCursor + MAX_MON_MOVES + step * (s32)i) % MAX_MON_MOVES);
                    if (GetMonData(&mon, MON_DATA_MOVE1 + nextSlot) != MOVE_NONE)
                    {
                        sMoveUiState.slotCursor = nextSlot;
                        sMoveUiState.detailPage = 0;
                        SyncSlotForgetEntry();
                        PlaySE(SE_SELECT);
                        CustomMoveEditorUi_Publish();
                        break;
                    }
                }
            }
        }
        else if (sMoveUiState.candidateCount > 1)
        {
            u16 total = sMoveUiState.candidateCount;
            u16 i;

            for (i = 1; i < total; i++)
            {
                u16 nextIdx = (u16)((sMoveUiState.candidateCursor + total + (step < 0 ? (total - i) : i)) % total);
                if (sMoveCandidates[nextIdx].move != MOVE_NONE)
                {
                    sMoveUiState.candidateCursor = nextIdx;
                    sMoveUiState.detailPage = 0;
                    NormalizeCandidateScroll();
                    PlaySE(SE_SELECT);
                    CustomMoveEditorUi_Publish();
                    break;
                }
            }
        }
        return TRUE;
    }

    // In Candidates detail, A confirms learning the inspected move and closes the modal.
    if (inCandidates && (newKeys & A_BUTTON))
    {
        sMoveUiState.detailOpen = 0;
        sMoveUiState.detailPage = 0;
        return HandleExecuteFocusedCandidate();
    }

    // Modal stays open while ignoring unrelated background buttons.
    return TRUE;
}

static bool32 HandleCandidatesPaneInput(u16 newKeys, u16 newlyPressedVkeys, u16 vkeys)
{
    // B returns cleanly to the Slots pane without closing HPT4.
    if (newKeys & B_BUTTON)
    {
        sMoveUiState.pane = CUSTOM_MGBA_MOVE_PANE_SLOTS;
        SetStatusFeedback(CUSTOM_MOVE_EDIT_OK, NULL);
        PlaySE(SE_SELECT);
        CustomMoveEditorUi_Publish();
        return TRUE;
    }

    // L / R switch damage category tab (All / Physical / Special / Status) and reset candidate cursor.
    if (newKeys & L_BUTTON)
    {
        SwitchCategoryTab(-1);
        PlaySE(SE_SELECT);
        CustomMoveEditorUi_Publish();
        return TRUE;
    }
    if (newKeys & R_BUTTON)
    {
        SwitchCategoryTab(1);
        PlaySE(SE_SELECT);
        CustomMoveEditorUi_Publish();
        return TRUE;
    }

    // Virtual [ZR] switches to the next editable Pokemon (prompting commit/discard if dirty).
    if (newlyPressedVkeys & CUSTOM_MGBA_VKEY_ZR)
        return RequestMoveBillingOrAction(CUSTOM_MOVE_BILLING_ACTION_SWITCH_MON, vkeys);

    // Virtual [Y] cycles candidate sort mode (Type [default] -> Power -> Category -> ID).
    if (newlyPressedVkeys & CUSTOM_MGBA_VKEY_Y)
    {
        sMoveUiState.sortMode = sNextSortMode[sMoveUiState.sortMode % CUSTOM_MGBA_MOVE_SORT_COUNT];
        RebuildCandidateCache(TRUE);
        SetStatusFeedback(CUSTOM_MOVE_EDIT_OK, sSortToastMessages[sMoveUiState.sortMode]);
        PlaySE(SE_SELECT);
        CustomMoveEditorUi_Publish();
        return TRUE;
    }

    // Virtual [X] or START opens Champions move detail modal for the focused candidate move.
    if ((newlyPressedVkeys & CUSTOM_MGBA_VKEY_X) || (newKeys & START_BUTTON))
    {
        if (sMoveUiState.candidateCount > 0
         && sMoveUiState.candidateCursor < sMoveUiState.candidateCount
         && sMoveCandidates[sMoveUiState.candidateCursor].move != MOVE_NONE)
        {
            sMoveUiState.detailOpen = 1;
            sMoveUiState.detailPage = 0;
            SetStatusFeedback(CUSTOM_MOVE_EDIT_OK, NULL);
            PlaySE(SE_SELECT);
        }
        else
        {
            if (sMoveUiState.candidateCount == 0)
                SetStatusFeedback(CUSTOM_MOVE_EDIT_ERR_OUT_OF_RANGE, sMsgErrNoCandidates);
            PlaySE(SE_BOO);
        }
        CustomMoveEditorUi_Publish();
        return TRUE;
    }

    // SELECT toggles STAB-only filter (matches species type1/type2 or effective Tera type).
    if (newKeys & SELECT_BUTTON)
    {
        sMoveUiState.stabOnly = sMoveUiState.stabOnly ? 0u : 1u;
        RebuildCandidateCache(TRUE);
        SetStatusFeedback(CUSTOM_MOVE_EDIT_OK,
            (sMoveUiState.candidateCount == 0) ? sMsgErrNoCandidates : (sMoveUiState.stabOnly ? sMsgStabOn : sMsgStabOff));
        PlaySE(SE_SELECT);
        CustomMoveEditorUi_Publish();
        return TRUE;
    }

    // Guard navigation/teach actions when the active filter has zero candidates.
    if (sMoveUiState.candidateCount == 0)
    {
        if (newKeys & A_BUTTON)
        {
            SetStatusFeedback(CUSTOM_MOVE_EDIT_ERR_OUT_OF_RANGE, sMsgErrNoCandidates);
            PlaySE(SE_BOO);
            CustomMoveEditorUi_Publish();
        }
        return TRUE;
    }

    // Up / Down navigate candidate list by 1 with wrap-around.
    if (newKeys & DPAD_UP)
    {
        sMoveUiState.candidateCursor = (sMoveUiState.candidateCursor == 0)
            ? (u16)(sMoveUiState.candidateCount - 1u)
            : (u16)(sMoveUiState.candidateCursor - 1u);
        NormalizeCandidateScroll();
        SetStatusFeedback(CUSTOM_MOVE_EDIT_OK, NULL);
        PlaySE(SE_SELECT);
        CustomMoveEditorUi_Publish();
        return TRUE;
    }
    if (newKeys & DPAD_DOWN)
    {
        sMoveUiState.candidateCursor = (u16)((sMoveUiState.candidateCursor + 1u) % sMoveUiState.candidateCount);
        NormalizeCandidateScroll();
        SetStatusFeedback(CUSTOM_MOVE_EDIT_OK, NULL);
        PlaySE(SE_SELECT);
        CustomMoveEditorUi_Publish();
        return TRUE;
    }

    // Left / Right perform fast page jumps (+/- 10 rows) for Mew and Smeargle pools.
    if (newKeys & DPAD_LEFT)
    {
        if (sMoveUiState.candidateCursor >= CUSTOM_MGBA_MOVE_VISIBLE)
            sMoveUiState.candidateCursor -= CUSTOM_MGBA_MOVE_VISIBLE;
        else
            sMoveUiState.candidateCursor = 0;
        NormalizeCandidateScroll();
        SetStatusFeedback(CUSTOM_MOVE_EDIT_OK, NULL);
        PlaySE(SE_SELECT);
        CustomMoveEditorUi_Publish();
        return TRUE;
    }
    if (newKeys & DPAD_RIGHT)
    {
        if (sMoveUiState.candidateCursor + CUSTOM_MGBA_MOVE_VISIBLE < sMoveUiState.candidateCount)
            sMoveUiState.candidateCursor += CUSTOM_MGBA_MOVE_VISIBLE;
        else
            sMoveUiState.candidateCursor = (u16)(sMoveUiState.candidateCount - 1u);
        NormalizeCandidateScroll();
        SetStatusFeedback(CUSTOM_MOVE_EDIT_OK, NULL);
        PlaySE(SE_SELECT);
        CustomMoveEditorUi_Publish();
        return TRUE;
    }

    // A executes index-0 Forget action or teaches the focused candidate into slotCursor.
    if (newKeys & A_BUTTON)
        return HandleExecuteFocusedCandidate();

    // Editor stays open awaiting input.
    return TRUE;
}

static void FillMoveSlotView(struct CustomMgbaMoveSlotView *outView, struct Pokemon *mon, u8 slot)
{
    enum Move move;

    // Clear slot entry first so empty slots serialize cleanly as all zeroes.
    memset(outView, 0, sizeof(*outView));
    if (mon == NULL || slot >= MAX_MON_MOVES)
        return;

    move = (enum Move)GetMonData(mon, MON_DATA_MOVE1 + slot);
    if (move == MOVE_NONE || move >= MOVES_COUNT)
        return;

    // Populate live move combat metadata and active PP state.
    outView->move = (u16)move;
    outView->power = (u16)GetMovePower(move);
    outView->type = (u8)GetMoveType(move);
    outView->category = (u8)GetMoveCategory(move);
    outView->accuracy = (u8)GetMoveAccuracy(move);
    outView->pp = (u8)GetMonData(mon, MON_DATA_PP1 + slot);
    outView->maxPp = CustomMoveEditor_GetSlotMaxPp(mon, slot);
    outView->ppBonus = CustomMoveEditor_GetSlotPpBonus(mon, slot);
    outView->priority = (s8)gMovesInfo[SanitizeMoveId(move)].priority;
    outView->flags = 0;
}

static void FillMoveCandidateView(struct CustomMgbaMoveCandidateView *outView, const struct CustomMoveCandidate *cand)
{
    enum Move move;

    // Zero-initialize candidate entry; MOVE_NONE encodes the virtual row-0 Forget action.
    memset(outView, 0, sizeof(*outView));
    if (cand == NULL)
        return;
    if (cand->move == MOVE_NONE)
    {
        outView->knownSlot = CUSTOM_MOVE_SLOT_NONE;
        return;
    }
    if (cand->move >= MOVES_COUNT)
        return;

    move = (enum Move)cand->move;
    outView->move = (u16)move;
    outView->power = (u16)GetMovePower(move);
    outView->type = (u8)GetMoveType(move);
    outView->category = (u8)GetMoveCategory(move);
    outView->accuracy = (u8)GetMoveAccuracy(move);
    outView->basePp = (u8)GetMovePP(move);
    outView->sourceMask = cand->sourceMask;
    outView->knownSlot = cand->knownSlot;
    outView->priority = (s8)gMovesInfo[SanitizeMoveId(move)].priority;
    outView->reserved = 0;
}

bool32 CustomMoveEditorUi_InitForParty(u8 partySlot)
{
    u8 resolvedSlot = partySlot;
    u8 i;

    // Ensure SaveBlock3 exists before inspecting or displaying Pokemon stats.
    if (!CustomSave_IsValid())
        CustomSave_InitDefaults();

    // Auto-select the first editable party Pokemon when CUSTOM_MOVE_AUTO_SLOT is passed.
    if (resolvedSlot == CUSTOM_MOVE_AUTO_SLOT)
    {
        for (i = 0; i < PARTY_SIZE; i++)
        {
            if (IsEditablePartySlot(i))
            {
                resolvedSlot = i;
                break;
            }
        }
    }

    // Reject out-of-range, empty, Egg, or corrupted target slots.
    if (!IsEditablePartySlot(resolvedSlot))
        return FALSE;

    // Initialize clean UI state on SLOTS pane and populate candidate cache.
    memset(&sMoveUiState, 0, sizeof(sMoveUiState));
    sMoveUiState.active = TRUE;
    sMoveUiState.sourceKind = CUSTOM_MGBA_STATUS_SOURCE_PARTY;
    sMoveUiState.sourceBoxId = 0xFFu;
    sMoveUiState.sourceSlot = resolvedSlot;
    sMoveUiState.pane = CUSTOM_MGBA_MOVE_PANE_SLOTS;
    sMoveUiState.slotCursor = 0;
    sMoveUiState.swapSourceSlot = CUSTOM_MOVE_SWAP_NONE;
    sMoveUiState.activeFilter = CUSTOM_MOVE_FILTER_ALL;
    sMoveUiState.sortMode = CUSTOM_MGBA_MOVE_SORT_TYPE;
    sMoveUiState.statusCode = CUSTOM_MOVE_EDIT_OK;
    TakeMoveDraftSnapshot();
    RebuildCandidateCache(TRUE);

    // Party move editor initialized cleanly.
    return TRUE;
}

bool32 CustomMoveEditorUi_InitForBox(u8 boxId, u8 boxSlot)
{
    // Ensure SaveBlock3 exists before inspecting or displaying Pokemon stats.
    if (!CustomSave_IsValid())
        CustomSave_InitDefaults();

    // Reject out-of-range, empty, Egg, or corrupted Box cells.
    if (!IsEditableBoxSlot(boxId, boxSlot))
        return FALSE;

    // Initialize clean UI state bound to PC Box target and build candidate cache.
    memset(&sMoveUiState, 0, sizeof(sMoveUiState));
    sMoveUiState.active = TRUE;
    sMoveUiState.sourceKind = CUSTOM_MGBA_STATUS_SOURCE_BOX;
    sMoveUiState.sourceBoxId = boxId;
    sMoveUiState.sourceSlot = boxSlot;
    sMoveUiState.pane = CUSTOM_MGBA_MOVE_PANE_SLOTS;
    sMoveUiState.slotCursor = 0;
    sMoveUiState.swapSourceSlot = CUSTOM_MOVE_SWAP_NONE;
    sMoveUiState.activeFilter = CUSTOM_MOVE_FILTER_ALL;
    sMoveUiState.sortMode = CUSTOM_MGBA_MOVE_SORT_TYPE;
    sMoveUiState.statusCode = CUSTOM_MOVE_EDIT_OK;
    TakeMoveDraftSnapshot();
    RebuildCandidateCache(TRUE);

    // Box move editor initialized cleanly.
    return TRUE;
}

void CustomMoveEditorUi_SyncInitialVkeys(u16 vkeys)
{
    // Seed previous virtual-key mask so buttons held at launch (e.g. ZR from HPT3) do not edge-fire.
    sMoveUiState.prevVkeys = vkeys;
}

void CustomMoveEditorUi_BuildPacket(struct CustomMgbaMoveEditorPacket *outPkt)
{
    struct Pokemon mon;
    enum Species species;
    u8 ordinal = 0;
    u8 total = 0;
    u32 i;
    u8 visCount = 0;

    // Guard NULL destination packet.
    if (outPkt == NULL)
        return;

    // Zero-initialize entire 464 B struct including trailing reserved padding.
    memset(outPkt, 0, sizeof(*outPkt));
    outPkt->magic = CUSTOM_MGBA_EXT_MOVE_PKT_MAGIC;
    outPkt->version = CUSTOM_MGBA_EXT_ABI_VERSION;
    outPkt->screenId = CUSTOM_MGBA_CMD_MOVE_EDITOR_V1;

    // Populate editor navigation, filter, and toast state regardless of mon lookup.
    outPkt->candidateTotal = sMoveUiState.candidateCount;
    outPkt->candidateCursor = sMoveUiState.candidateCursor;
    outPkt->candidateScroll = sMoveUiState.candidateScroll;
    outPkt->allCandidateTotal = sMoveUiState.allCandidateCount;
    outPkt->pane = sMoveUiState.pane;
    outPkt->slotCursor = sMoveUiState.slotCursor;
    outPkt->swapSourceSlot = sMoveUiState.swapSourceSlot;
    outPkt->activeFilter = sMoveUiState.activeFilter;
    outPkt->sortMode = sMoveUiState.sortMode;
    outPkt->categoryFilter = sMoveUiState.categoryFilter;
    outPkt->stabOnly = sMoveUiState.stabOnly;
    outPkt->hasForgetEntry = sMoveUiState.hasForgetEntry;
    outPkt->detailOpen = sMoveUiState.detailOpen;
    outPkt->detailPage = sMoveUiState.detailPage;
    outPkt->sourceKind = sMoveUiState.sourceKind;
    outPkt->sourceSlot = sMoveUiState.sourceSlot;
    outPkt->sourceBoxId = sMoveUiState.sourceBoxId;
    outPkt->statusCode = sMoveUiState.statusCode;
    memcpy(outPkt->statusUtf8, sMoveUiState.statusUtf8, sizeof(outPkt->statusUtf8));
    outPkt->statusUtf8[sizeof(outPkt->statusUtf8) - 1] = 0;

    // Populate live diff-BP billing metadata (commit-time charging).
    {
        u16 rawCost = 0;
        bool32 dirty = FALSE;

        ComputeMoveDraftDiff(&rawCost, &dirty);
        outPkt->rawBpCost = rawCost;
        outPkt->pendingBpCost = CustomEconomy_GetEffectiveBpCost(CUSTOM_ECON_CAT_MOVE_EDIT, rawCost);
        outPkt->playerBp = CustomEconomy_GetBp();
        outPkt->draftDirty = dirty ? 1u : 0u;
        outPkt->billingDialog = sMoveUiState.billingDialog;
        outPkt->billingCursor = sMoveUiState.billingCursor;
        outPkt->editFreeFlag = CustomEconomy_IsCategoryFree(CUSTOM_ECON_CAT_MOVE_EDIT) ? 1u : 0u;
    }

    // Leave species == 0 if target Pokemon cannot be materialized.
    if (!LoadActiveMon(&mon))
        return;

    CountSourceOrdinals(&ordinal, &total);
    outPkt->targetOrdinal = ordinal;
    outPkt->targetTotal = total;

    // Populate target Pokemon identity and compact real stats for Physical/Special context.
    species = GetMonData(&mon, MON_DATA_SPECIES);
    outPkt->species = (u16)species;
    outPkt->heldItem = (u16)GetMonData(&mon, MON_DATA_HELD_ITEM);
    outPkt->ability = (u16)GetMonAbility(&mon);
    outPkt->abilitySlot = (u8)GetMonData(&mon, MON_DATA_ABILITY_NUM);
    outPkt->level = (u8)GetMonData(&mon, MON_DATA_LEVEL);
    outPkt->gender = GetMonGender(&mon);
    outPkt->isShiny = GetMonData(&mon, MON_DATA_IS_SHINY) ? 1u : 0u;
    outPkt->type1 = gSpeciesInfo[species].types[0];
    outPkt->type2 = gSpeciesInfo[species].types[1];
    outPkt->teraType = (u8)GetMonData(&mon, MON_DATA_TERA_TYPE);
    outPkt->nature = (u8)GetMonData(&mon, MON_DATA_HIDDEN_NATURE);
    outPkt->moveCount = CustomMoveEditor_CountMoves(&mon);

    outPkt->stats[0] = (u16)GetMonData(&mon, MON_DATA_MAX_HP);
    outPkt->stats[1] = (u16)GetMonData(&mon, MON_DATA_ATK);
    outPkt->stats[2] = (u16)GetMonData(&mon, MON_DATA_DEF);
    outPkt->stats[3] = (u16)GetMonData(&mon, MON_DATA_SPATK);
    outPkt->stats[4] = (u16)GetMonData(&mon, MON_DATA_SPDEF);
    outPkt->stats[5] = (u16)GetMonData(&mon, MON_DATA_SPEED);

    // Populate the 4 active move slot views.
    for (i = 0; i < MAX_MON_MOVES; i++)
        FillMoveSlotView(&outPkt->slots[i], &mon, (u8)i);

    // Populate up to 10 visible learnable candidate rows starting at candidateScroll.
    for (i = 0; i < CUSTOM_MGBA_MOVE_VISIBLE; i++)
    {
        u32 idx = (u32)sMoveUiState.candidateScroll + i;
        if (idx >= sMoveUiState.candidateCount)
            break;
        FillMoveCandidateView(&outPkt->visibleCandidates[i], &sMoveCandidates[idx]);
        visCount++;
    }
    outPkt->candidateVisibleCount = visCount;
}

void CustomMoveEditorUi_Publish(void)
{
    struct CustomMgbaMoveEditorPacket pkt;

    // Build full 464 B HPT4 snapshot and commit to mGBA host via EWRAM doorbell.
    CustomMoveEditorUi_BuildPacket(&pkt);
    CustomMgbaExt_PublishMoveEditor(&pkt);
}

void CustomMoveEditorUi_SetEmbeddedInStatus(bool32 embedded)
{
    // Record whether a parent HPT3 Status Editor owns this HPT4 session.
    sMoveUiState.embeddedInStatus = embedded ? TRUE : FALSE;
}

bool32 CustomMoveEditorUi_GetTarget(u8 *outSourceKind, u8 *outBoxId, u8 *outSlot)
{
    // Validate tracked target so parent HPT3 can synchronize after [ZR] target switches.
    if (sMoveUiState.sourceKind == CUSTOM_MGBA_STATUS_SOURCE_PARTY)
    {
        if (!IsEditablePartySlot(sMoveUiState.sourceSlot))
            return FALSE;
    }
    else
    {
        if (!IsEditableBoxSlot(sMoveUiState.sourceBoxId, sMoveUiState.sourceSlot))
            return FALSE;
    }

    if (outSourceKind != NULL)
        *outSourceKind = sMoveUiState.sourceKind;
    if (outBoxId != NULL)
        *outBoxId = sMoveUiState.sourceBoxId;
    if (outSlot != NULL)
        *outSlot = sMoveUiState.sourceSlot;
    return TRUE;
}

bool32 CustomMoveEditorUi_IsEditingStatus(void)
{
    // Report whether embedded HPT3 Status Editor owns input focus inside HPT4.
    return sMoveUiState.editingStatus != FALSE;
}

u16 CustomMoveEditorUi_ComputePendingBpCost(void)
{
    u16 rawCost = 0;

    ComputeMoveDraftDiff(&rawCost, NULL);
    return CustomEconomy_GetEffectiveBpCost(CUSTOM_ECON_CAT_MOVE_EDIT, rawCost);
}

bool32 CustomMoveEditorUi_IsDraftDirty(void)
{
    bool32 dirty = FALSE;

    ComputeMoveDraftDiff(NULL, &dirty);
    return dirty;
}

enum CustomMoveEditorResult CustomMoveEditorUi_TryCommit(u16 *outPaidBp)
{
    u16 rawCost = 0;
    u16 effCost;
    u16 playerBp;
    u16 paid = 0;
    bool32 dirty = FALSE;

    if (outPaidBp != NULL)
        *outPaidBp = 0;

    if (!sMoveUiState.active || !sMoveUiState.draftInitialized)
        return CUSTOM_MOVE_EDIT_ERR_INVALID_MON;

    ComputeMoveDraftDiff(&rawCost, &dirty);
    if (!dirty)
        return CUSTOM_MOVE_EDIT_OK;

    effCost = CustomEconomy_GetEffectiveBpCost(CUSTOM_ECON_CAT_MOVE_EDIT, rawCost);
    playerBp = CustomEconomy_GetBp();
    if (effCost > playerBp)
    {
        FormatMoveShortfallToast((u16)(effCost - playerBp));
        return CUSTOM_MOVE_EDIT_ERR_INSUFFICIENT_BP;
    }

    if (!CustomEconomy_TrySpendBp(CUSTOM_ECON_CAT_MOVE_EDIT, rawCost, &paid))
    {
        FormatMoveShortfallToast((effCost > playerBp) ? (u16)(effCost - playerBp) : 1u);
        return CUSTOM_MOVE_EDIT_ERR_INSUFFICIENT_BP;
    }

    CalculateMonStats(&sMoveDraftMon);
    WriteMoveBackingMon(&sMoveDraftMon);
    sMoveDraftSnapshot = sMoveDraftMon;
    if (outPaidBp != NULL)
        *outPaidBp = paid;
    SetStatusFeedback(CUSTOM_MOVE_EDIT_OK, (const u8 *)"技の変更を確定しました");
    return CUSTOM_MOVE_EDIT_OK;
}

void CustomMoveEditorUi_DiscardDraft(void)
{
    if (!sMoveUiState.active || !sMoveUiState.draftInitialized)
        return;

    sMoveDraftMon = sMoveDraftSnapshot;
    sMoveUiState.swapSourceSlot = CUSTOM_MOVE_SWAP_NONE;
    RebuildCandidateCache(FALSE);
    SetStatusFeedback(CUSTOM_MOVE_EDIT_OK, (const u8 *)"技の変更を破棄して元に戻しました");
}

static bool32 ExecutePendingMoveBillingAction(u16 vkeys)
{
    u8 action = sMoveUiState.billingAction;

    sMoveUiState.billingDialog = 0;
    sMoveUiState.billingCursor = 0;
    sMoveUiState.billingAction = CUSTOM_MOVE_BILLING_ACTION_NONE;

    if (action == CUSTOM_MOVE_BILLING_ACTION_EXIT)
    {
        sMoveUiState.active = FALSE;
        if (!sMoveUiState.embeddedInStatus)
            CustomMgbaExt_HideOverlay();
        return FALSE;
    }

    if (action == CUSTOM_MOVE_BILLING_ACTION_SWITCH_MON)
    {
        if (SwitchToNextTargetMon())
            PlaySE(SE_SELECT);
        else
            PlaySE(SE_BOO);
        CustomMoveEditorUi_Publish();
        return TRUE;
    }

#if CUSTOM_STATE_EDITOR
    if (action == CUSTOM_MOVE_BILLING_ACTION_FLIP_STATUS)
    {
        if (sMoveUiState.embeddedInStatus)
        {
            sMoveUiState.detailOpen = 0;
            sMoveUiState.detailPage = 0;
            sMoveUiState.active = FALSE;
            return FALSE;
        }
        {
            bool32 opened = (sMoveUiState.sourceKind == CUSTOM_MGBA_STATUS_SOURCE_PARTY)
                ? CustomStateEditorUi_InitForParty(sMoveUiState.sourceSlot)
                : CustomStateEditorUi_InitForBox(sMoveUiState.sourceBoxId, sMoveUiState.sourceSlot);
            if (opened)
            {
                sMoveUiState.editingStatus = TRUE;
                sMoveUiState.swapSourceSlot = CUSTOM_MOVE_SWAP_NONE;
                sMoveUiState.detailOpen = 0;
                sMoveUiState.detailPage = 0;
                CustomStateEditorUi_SetEmbeddedInMoves(TRUE);
                CustomStateEditorUi_SyncInitialVkeys(vkeys);
                PlaySE(SE_SELECT);
                CustomStateEditorUi_Publish();
            }
            else
            {
                PlaySE(SE_BOO);
                CustomMoveEditorUi_Publish();
            }
        }
        return TRUE;
    }
#endif

    CustomMoveEditorUi_Publish();
    return TRUE;
}

static bool32 HandleMoveBillingDialogInput(u16 newKeys, u16 vkeys)
{
    // B dismisses modal and returns to editing without losing draft or spending BP.
    if (newKeys & B_BUTTON)
    {
        sMoveUiState.billingDialog = 0;
        sMoveUiState.billingCursor = 0;
        sMoveUiState.billingAction = CUSTOM_MOVE_BILLING_ACTION_NONE;
        SetStatusFeedback(CUSTOM_MOVE_EDIT_OK, NULL);
        PlaySE(SE_SELECT);
        CustomMoveEditorUi_Publish();
        return TRUE;
    }

    if (newKeys & (DPAD_LEFT | DPAD_UP))
    {
        sMoveUiState.billingCursor = (sMoveUiState.billingCursor == 0) ? 2u : (u8)(sMoveUiState.billingCursor - 1u);
        PlaySE(SE_SELECT);
        CustomMoveEditorUi_Publish();
        return TRUE;
    }
    if (newKeys & (DPAD_RIGHT | DPAD_DOWN))
    {
        sMoveUiState.billingCursor = (u8)((sMoveUiState.billingCursor + 1u) % 3u);
        PlaySE(SE_SELECT);
        CustomMoveEditorUi_Publish();
        return TRUE;
    }

    if (newKeys & (A_BUTTON | START_BUTTON))
    {
        if (sMoveUiState.billingCursor == 0)
        {
            enum CustomMoveEditorResult res = CustomMoveEditorUi_TryCommit(NULL);
            if (res == CUSTOM_MOVE_EDIT_OK)
            {
                PlaySE(SE_SELECT);
                return ExecutePendingMoveBillingAction(vkeys);
            }
            sMoveUiState.billingDialog = 0;
            sMoveUiState.billingCursor = 0;
            sMoveUiState.billingAction = CUSTOM_MOVE_BILLING_ACTION_NONE;
            PlaySE(SE_BOO);
            CustomMoveEditorUi_Publish();
            return TRUE;
        }
        if (sMoveUiState.billingCursor == 1)
        {
            CustomMoveEditorUi_DiscardDraft();
            PlaySE(SE_SELECT);
            return ExecutePendingMoveBillingAction(vkeys);
        }

        // Cursor 2: Continue editing.
        sMoveUiState.billingDialog = 0;
        sMoveUiState.billingCursor = 0;
        sMoveUiState.billingAction = CUSTOM_MOVE_BILLING_ACTION_NONE;
        SetStatusFeedback(CUSTOM_MOVE_EDIT_OK, NULL);
        PlaySE(SE_SELECT);
        CustomMoveEditorUi_Publish();
        return TRUE;
    }

    return TRUE;
}

static bool32 RequestMoveBillingOrAction(enum CustomMoveBillingAction action, u16 vkeys)
{
    sMoveUiState.billingAction = (u8)action;
    if (CustomMoveEditorUi_IsDraftDirty())
    {
        sMoveUiState.billingDialog = 1;
        sMoveUiState.billingCursor = 0;
        sMoveUiState.detailOpen = 0;
        sMoveUiState.detailPage = 0;
        SetStatusFeedback(CUSTOM_MOVE_EDIT_OK, NULL);
        PlaySE(SE_SELECT);
        CustomMoveEditorUi_Publish();
        return TRUE;
    }

    return ExecutePendingMoveBillingAction(vkeys);
}

bool32 CustomMoveEditorUi_StepInput(u16 newKeys, u16 vkeys)
{
    u16 newlyPressedVkeys;

    // Guard inactive state cleanly.
    if (!sMoveUiState.active)
        return FALSE;

#if CUSTOM_STATE_EDITOR
    // Forward all input to embedded HPT3 Status Editor until player exits (B) or flips back (ZR).
    if (sMoveUiState.editingStatus)
    {
        if (!CustomStateEditorUi_StepInput(newKeys, vkeys))
        {
            u8 retKind = 0;
            u8 retBox = 0;
            u8 retSlot = 0;

            // Synchronize active Pokemon if the player cycled targets via [Y] inside HPT3.
            if (CustomStateEditorUi_GetTarget(&retKind, &retBox, &retSlot)
             && retKind == sMoveUiState.sourceKind)
            {
                if (retBox != sMoveUiState.sourceBoxId || retSlot != sMoveUiState.sourceSlot)
                {
                    sMoveUiState.sourceBoxId = retBox;
                    sMoveUiState.sourceSlot = retSlot;
                    sMoveUiState.swapSourceSlot = CUSTOM_MOVE_SWAP_NONE;
                    sMoveUiState.slotCursor = 0;
                }
            }
            sMoveUiState.editingStatus = FALSE;
            sMoveUiState.prevVkeys = vkeys;
            TakeMoveDraftSnapshot();
            RebuildCandidateCache(FALSE);
            if (sMoveUiState.candidateCount == 0 && sMoveUiState.pane == CUSTOM_MGBA_MOVE_PANE_CANDIDATES)
                sMoveUiState.pane = CUSTOM_MGBA_MOVE_PANE_SLOTS;
            SetStatusFeedback(CUSTOM_MOVE_EDIT_OK, sMsgStatusSynced);
            PlaySE(SE_SELECT);
            CustomMoveEditorUi_Publish();
        }
        return TRUE;
    }
#endif

    newlyPressedVkeys = (u16)(vkeys & (u16)(~sMoveUiState.prevVkeys));
    sMoveUiState.prevVkeys = vkeys;

    // Billing commit/discard modal intercepts input above panes and detail modal.
    if (sMoveUiState.billingDialog != 0)
        return HandleMoveBillingDialogInput(newKeys, vkeys);

    // Champions Move Detail modal intercepts navigation/dismiss input cleanly above both panes.
    if (sMoveUiState.detailOpen)
        return HandleDetailOverlayInput(newKeys, newlyPressedVkeys);

#if CUSTOM_STATE_EDITOR
    // Virtual [ZL] flips seamlessly to HPT3 Status Editor (prompting commit/discard if dirty).
    if (newlyPressedVkeys & CUSTOM_MGBA_VKEY_ZL)
        return RequestMoveBillingOrAction(CUSTOM_MOVE_BILLING_ACTION_FLIP_STATUS, vkeys);
#endif

    // Route input based on active focus pane (Slots vs Candidate List).
    if (sMoveUiState.pane == CUSTOM_MGBA_MOVE_PANE_CANDIDATES)
        return HandleCandidatesPaneInput(newKeys, newlyPressedVkeys, vkeys);

    return HandleSlotsPaneInput(newKeys, newlyPressedVkeys, vkeys);
}

static void SeedMoveSandboxPartyIfEmpty(void)
{
    static const struct
    {
        enum Species species;
        u8 level;
        u8 abilityNum;
        u8 nature;
        enum Item item;
        enum Type teraType;
        enum Move moves[4];
    } sSeedParty[4] = {
        { SPECIES_INCINEROAR, 50, 2, NATURE_CAREFUL, ITEM_SITRUS_BERRY, TYPE_GRASS, { MOVE_FAKE_OUT, MOVE_FLARE_BLITZ, MOVE_PARTING_SHOT, MOVE_PROTECT } },
        { SPECIES_SMEARGLE, 50, 2, NATURE_JOLLY, ITEM_FOCUS_SASH, TYPE_GHOST, { MOVE_SKETCH, MOVE_NONE, MOVE_NONE, MOVE_NONE } },
        { SPECIES_ROTOM_WASH, 50, 0, NATURE_MODEST, ITEM_SITRUS_BERRY, TYPE_STEEL, { MOVE_HYDRO_PUMP, MOVE_VOLT_SWITCH, MOVE_WILL_O_WISP, MOVE_PROTECT } },
        { SPECIES_KORAIDON, 50, 0, NATURE_JOLLY, ITEM_CLEAR_AMULET, TYPE_FIRE, { MOVE_COLLISION_COURSE, MOVE_FLARE_BLITZ, MOVE_CLOSE_COMBAT, MOVE_PROTECT } },
    };
    static const enum Item sSeedItems[] = {
        ITEM_CLEAR_AMULET,
        ITEM_FOCUS_SASH,
        ITEM_SITRUS_BERRY,
        ITEM_ASSAULT_VEST,
        ITEM_CHOICE_SCARF,
        ITEM_CHOICE_BAND,
        ITEM_CHOICE_SPECS,
        ITEM_LIFE_ORB,
        ITEM_LEFTOVERS,
        ITEM_ROCKY_HELMET,
        ITEM_COVERT_CLOAK,
        ITEM_LUM_BERRY,
        ITEM_BOOSTER_ENERGY,
    };
    u32 i;
    bool32 hasEditableParty = FALSE;

    // Preserve any existing player party with at least one editable Pokemon.
    for (i = 0; i < PARTY_SIZE; i++)
    {
        if (IsEditablePartySlot((u8)i))
        {
            hasEditableParty = TRUE;
            break;
        }
    }

    // Seed 4 diverse Pokemon (Egg/TM, Smeargle Sketch, Form signature, Legendary).
    if (!hasEditableParty)
    {
        for (i = 0; i < ARRAY_COUNT(sSeedParty); i++)
        {
            struct Pokemon *mon = &gParties[B_TRAINER_PLAYER][i];
            u8 abNum = sSeedParty[i].abilityNum;
            u8 tera = (u8)sSeedParty[i].teraType;
            u8 nat = sSeedParty[i].nature;
            u32 m;

            CreateMonWithIVs(mon, sSeedParty[i].species, sSeedParty[i].level, Random32(), OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
            SetMonData(mon, MON_DATA_ABILITY_NUM, &abNum);
            SetMonData(mon, MON_DATA_HIDDEN_NATURE, &nat);
            SetMonData(mon, MON_DATA_HELD_ITEM, &sSeedParty[i].item);
            if (CustomStateEditor_CanEditTeraType(sSeedParty[i].species))
                SetMonData(mon, MON_DATA_TERA_TYPE, &tera);
            for (m = 0; m < MAX_MON_MOVES; m++)
                SetMonMoveSlot(mon, sSeedParty[i].moves[m], m);
            CalculateMonStats(mon);
        }
        CalculatePlayerPartyCount();
    }

    // Seed core competitive items in infinite-owned mode only when no held items are unlocked yet.
    if (CustomSave_GetOwnedItemsMode() == CUSTOM_OWNED_ITEMS_MODE_ON
     && !CustomOwnedItems_HasAnyInPocket(POCKET_ITEMS)
     && !CustomOwnedItems_HasAnyInPocket(POCKET_BERRIES))
    {
        for (i = 0; i < ARRAY_COUNT(sSeedItems); i++)
            CustomOwnedItems_GrantItem(sSeedItems[i]);
    }
}

static void Task_CustomMoveEditorUi(u8 taskId)
{
    u16 vkeys = CustomMgbaExt_ReadVirtualKeys();
    u16 inputKeys;

    // Debounce opening frame so the A press that triggered Script 12 does not enter Candidates immediately.
    if (gTasks[taskId].data[0] != 0)
    {
        gTasks[taskId].data[0] = 0;
        sMoveUiState.prevVkeys = vkeys;
        return;
    }

    // Enable smooth D-Pad repeat for scrolling long move lists while keeping action buttons edge-only.
    inputKeys = (u16)(gMain.newKeys | (gMain.newAndRepeatedKeys & DPAD_ANY));
    if (!CustomMoveEditorUi_StepInput(inputKeys, vkeys))
    {
        bool8 fromScript = sMoveUiState.launchedFromScript;

        PlaySE(SE_PC_OFF);
        DestroyTask(taskId);
        if (fromScript)
            ScriptContext_Enable();
    }
}

static void LaunchMoveEditorFromScript(struct ScriptContext *ctx, bool32 seedIfEmpty)
{
    u8 taskId;
    bool32 initialized = FALSE;

    // Safely bypass on stock mGBA / real GBA hardware where HD overlay I/O is absent.
    if (!CustomMgbaExt_Probe())
    {
        gSpecialVar_Result = 0;
        return;
    }

    if (!CustomSave_IsValid())
        CustomSave_InitDefaults();

    if (seedIfEmpty)
    {
        SeedMoveSandboxPartyIfEmpty();
        initialized = CustomMoveEditorUi_InitForParty(CUSTOM_MOVE_AUTO_SLOT);
    }
    else
    {
        // Lobby NPCs inspect real party first, then fall back to the first populated PC box.
        initialized = CustomMoveEditorUi_InitForParty(CUSTOM_MOVE_AUTO_SLOT);
        if (!initialized)
        {
            u8 boxId;
            for (boxId = 0; boxId < TOTAL_BOXES_COUNT; boxId++)
            {
                if (CustomMoveEditorUi_InitForBox(boxId, CUSTOM_MOVE_AUTO_SLOT))
                {
                    initialized = TRUE;
                    break;
                }
            }
        }
    }

    if (!initialized)
    {
        gSpecialVar_Result = seedIfEmpty ? 0 : 2;
        return;
    }

    sMoveUiState.launchedFromScript = TRUE;
    CustomMoveEditorUi_Publish();

    // Pause script execution until the player exits HPT4 with B.
    ScriptContext_Stop();
    if (ctx != NULL)
        ctx->waitAfterCallNative = TRUE;

    gSpecialVar_Result = 1;
    taskId = CreateTask(Task_CustomMoveEditorUi, 8);
    gTasks[taskId].data[0] = 1;
}

void CustomMoveEditorUi_ScriptLaunch(struct ScriptContext *ctx)
{
    LaunchMoveEditorFromScript(ctx, TRUE);
}

void CustomMoveEditorUi_ScriptLaunchNoSeed(struct ScriptContext *ctx)
{
    LaunchMoveEditorFromScript(ctx, FALSE);
}

#else

bool32 CustomMoveEditorUi_InitForParty(u8 partySlot) { (void)partySlot; return FALSE; }
bool32 CustomMoveEditorUi_InitForBox(u8 boxId, u8 boxSlot) { (void)boxId; (void)boxSlot; return FALSE; }
void CustomMoveEditorUi_SyncInitialVkeys(u16 vkeys) { (void)vkeys; }
bool32 CustomMoveEditorUi_StepInput(u16 newKeys, u16 vkeys) { (void)newKeys; (void)vkeys; return FALSE; }
void CustomMoveEditorUi_BuildPacket(struct CustomMgbaMoveEditorPacket *outPkt) { (void)outPkt; }
void CustomMoveEditorUi_Publish(void) {}
void CustomMoveEditorUi_SetEmbeddedInStatus(bool32 embedded) { (void)embedded; }
bool32 CustomMoveEditorUi_GetTarget(u8 *outSourceKind, u8 *outBoxId, u8 *outSlot) { (void)outSourceKind; (void)outBoxId; (void)outSlot; return FALSE; }
bool32 CustomMoveEditorUi_IsEditingStatus(void) { return FALSE; }
void CustomMoveEditorUi_ScriptLaunch(struct ScriptContext *ctx) { (void)ctx; gSpecialVar_Result = FALSE; }
void CustomMoveEditorUi_ScriptLaunchNoSeed(struct ScriptContext *ctx) { (void)ctx; gSpecialVar_Result = FALSE; }

#endif // CUSTOM_MGBA_EXT && CUSTOM_MOVE_EDITOR

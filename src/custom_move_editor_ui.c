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
#include "custom/editor_session.h"
#include "custom/list_scroll_repeat.h"
#include "custom/mgba_ext.h"
#include "custom/move_editor.h"
#include "custom/move_editor_ui.h"
#include "custom/owned_items.h"
#include "custom/pokedex_ui.h"
#include "custom/poketopia_home.h"
#include "custom/save_data.h"
#include "custom/state_editor.h"
#include "custom/state_editor_ui.h"
#if CUSTOM_BALANCE
#include "custom/balance.h"
#endif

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
/* 能力変更を引き継ぎ中 (Bで確定) (44 B) */
static const u8 sMsgStatusSynced[] = { 0xE8, 0x83, 0xBD, 0xE5, 0x8A, 0x9B, 0xE5, 0xA4, 0x89, 0xE6, 0x9B, 0xB4, 0xE3, 0x82, 0x92, 0xE5, 0xBC, 0x95, 0xE3, 0x81, 0x8D, 0xE7, 0xB6, 0x99, 0xE3, 0x81, 0x8E, 0xE4, 0xB8, 0xAD, 0x20, 0x28, 0x42, 0xE3, 0x81, 0xA7, 0xE7, 0xA2, 0xBA, 0xE5, 0xAE, 0x9A, 0x29, 0x00 };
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
#if CUSTOM_BALANCE
/* 無効な追加技：[A]で代替技へ (40 B incl. NUL) */
static const u8 sMsgReplaceDisallowedBonus[] = {
    0xE7, 0x84, 0xA1, 0xE5, 0x8A, 0xB9, 0xE3, 0x81, 0xAA, 0xE8, 0xBF, 0xBD,
    0xE5, 0x8A, 0xA0, 0xE6, 0x8A, 0x80, 0xEF, 0xBC, 0x9A, 0x5B, 0x41, 0x5D,
    0xE3, 0x81, 0xA7, 0xE4, 0xBB, 0xA3, 0xE6, 0x9B, 0xBF, 0xE6, 0x8A, 0x80,
    0xE3, 0x81, 0xB8, 0x00,
};
STATIC_ASSERT(sizeof(sMsgReplaceDisallowedBonus) <= sizeof(((struct CustomMgbaMoveEditorPacket *)0)->statusUtf8), ReplaceDisallowedBonusMsgFitsStatusUtf8);
#endif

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
};

struct CustomMoveEditorUiState
{
    bool8 active;
    bool8 launchedFromScript;
    bool8 embeddedInStatus;
    bool8 editingStatus;
    bool8 viewingPokedex;
    bool8 exitToHome;
    bool8 sessionClosed;
    bool8 switchToItemRequested;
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
    struct CustomListScrollRepeat scrollRepeat;
    u8 statusUtf8[48];
};

static EWRAM_DATA struct CustomMoveEditorUiState sMoveUiState = {0};
/* Kept in static EWRAM (~4 KiB) to avoid large GBA stack frames when listing Smeargle/Mew pools. */
static EWRAM_DATA struct CustomMoveCandidate sMoveCandidates[CUSTOM_MOVE_EDITOR_MAX_CANDIDATES + 1u];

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

static bool32 LoadActiveMon(struct Pokemon *outMon)
{
    // Guard NULL output buffer or inactive editor state.
    if (outMon == NULL || !sMoveUiState.active)
        return FALSE;

    if (!CustomEditorSession_IsActive()
     && !CustomEditorSession_ResetTarget(sMoveUiState.sourceKind, sMoveUiState.sourceBoxId, sMoveUiState.sourceSlot))
        return FALSE;

    return CustomEditorSession_LoadDraft(outMon);
}

static void CommitActiveMon(const struct Pokemon *mon)
{
    // Mutate only the shared EWRAM working draft; backing storage updates only on explicit commit.
    if (mon == NULL || !sMoveUiState.active)
        return;

    CustomEditorSession_SaveDraft(mon);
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
    type1 = GetSpeciesType(species, 0);
    type2 = GetSpeciesType(species, 1);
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
    CustomListScrollRepeat_Reset(&sMoveUiState.scrollRepeat, gMain.heldKeys);
}

static bool32 HasOtherEditableTarget(void)
{
    u8 total = 0;

    CountSourceOrdinals(NULL, &total);
    return total > 1u;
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
            CustomEditorSession_ResetTarget(sMoveUiState.sourceKind, sMoveUiState.sourceBoxId, cand);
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

static bool32 RequestMoveBillingOrAction(enum CustomMoveBillingAction action);

/*
 * Handles button and virtual-key input while the active move-slots pane has focus.
 *
 * Params:
 *   newKeys           - Newly pressed or repeated GBA keypad bits.
 *   newlyPressedVkeys - Rising-edge virtual host key bits (CUSTOM_MGBA_VKEY_*).
 * Preconditions:
 *   sMoveUiState.active is TRUE and pane == CUSTOM_MGBA_MOVE_PANE_SLOTS.
 * Postconditions:
 *   Updates cursor, filters, swap state, detail modal, or pane and publishes HPT4.
 *   When [A] or [Right] targets a disallowed bonus move without swapping, resets
 *   filters only if no legal non-Forget candidate is visible, jumps to Candidates
 *   skipping row-0 Forget, and never mutates the Pokemon's moves or PP.
 * Returns:
 *   TRUE while the editor remains open; FALSE when exiting the session.
 */
static bool32 HandleSlotsPaneInput(u16 newKeys, u16 newlyPressedVkeys)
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
        return RequestMoveBillingOrAction(CUSTOM_MOVE_BILLING_ACTION_EXIT);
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
            CustomListScrollRepeat_Reset(&sMoveUiState.scrollRepeat, gMain.heldKeys);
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

    // DPAD_LEFT toggles PP Max (0 <-> 3) on focused slot only when Champions fixed PP is OFF (START opens HPTK Pokedex).
    if (newKeys & DPAD_LEFT)
    {
#if CUSTOM_BALANCE
        if (CustomBalance_IsChampionsModeActive())
            return TRUE;
#endif
        HandleToggleSlotPpMax();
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
#if CUSTOM_BALANCE
        // Offer a non-destructive 1-button jump to legal replacements for disallowed bonus moves.
        {
            struct Pokemon mon;

            if (LoadActiveMon(&mon))
            {
                enum Species species = (enum Species)GetMonData(&mon, MON_DATA_SPECIES);
                enum Move curMove = (enum Move)GetMonData(&mon, MON_DATA_MOVE1 + sMoveUiState.slotCursor);

                if (CustomBalance_IsDisallowedBonusMove(species, curMove))
                {
                    bool32 hasLegalReplacement = FALSE;
                    u32 i;

                    // Verify at least one non-Forget legal move exists under active filters.
                    for (i = 0; i < sMoveUiState.candidateCount; i++)
                    {
                        if (sMoveCandidates[i].move != MOVE_NONE)
                        {
                            hasLegalReplacement = TRUE;
                            break;
                        }
                    }

                    // Reset restrictive filters if they hide every legal replacement.
                    if (!hasLegalReplacement)
                    {
                        sMoveUiState.activeFilter = CUSTOM_MOVE_FILTER_ALL;
                        sMoveUiState.categoryFilter = CUSTOM_MGBA_MOVE_CAT_ALL;
                        sMoveUiState.stabOnly = 0;
                        RebuildCandidateCache(TRUE);
                    }

                    // Abort gracefully if even the unfiltered pool yields zero entries.
                    if (sMoveUiState.candidateCount == 0)
                    {
                        SetStatusFeedback(CUSTOM_MOVE_EDIT_ERR_OUT_OF_RANGE, sMsgErrNoCandidates);
                        PlaySE(SE_BOO);
                        CustomMoveEditorUi_Publish();
                        return TRUE;
                    }

                    // Focus the first legal candidate so a second [A] replaces instead of forgetting.
                    sMoveUiState.pane = CUSTOM_MGBA_MOVE_PANE_CANDIDATES;
                    ResetCandidateCursorDefault();
                    CustomListScrollRepeat_Reset(&sMoveUiState.scrollRepeat, gMain.heldKeys);
                    if (sMoveUiState.candidateCount > 1u
                     && sMoveCandidates[sMoveUiState.candidateCursor].move == MOVE_NONE)
                    {
                        sMoveUiState.candidateCursor = 1u;
                        NormalizeCandidateScroll();
                    }
                    SetStatusFeedback(CUSTOM_MOVE_EDIT_OK, sMsgReplaceDisallowedBonus);
                    PlaySE(SE_SELECT);
                    CustomMoveEditorUi_Publish();
                    return TRUE;
                }
            }
        }
#endif
        if (sMoveUiState.candidateCount == 0)
        {
            SetStatusFeedback(CUSTOM_MOVE_EDIT_ERR_OUT_OF_RANGE, sMsgErrNoCandidates);
            PlaySE(SE_BOO);
            CustomMoveEditorUi_Publish();
            return TRUE;
        }
        sMoveUiState.pane = CUSTOM_MGBA_MOVE_PANE_CANDIDATES;
        ResetCandidateCursorDefault();
        CustomListScrollRepeat_Reset(&sMoveUiState.scrollRepeat, gMain.heldKeys);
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
        CustomListScrollRepeat_Reset(&sMoveUiState.scrollRepeat, gMain.heldKeys);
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
    if (!inCandidates)
    {
        if (newKeys & (DPAD_UP | DPAD_DOWN))
        {
            s32 step = (newKeys & DPAD_UP) ? -1 : 1;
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
            return TRUE;
        }
    }
    else if (sMoveUiState.candidateCount > 1)
    {
        bool32 isRepeat = FALSE;
        u16 scrollKey = CustomListScrollRepeat_Step(
            &sMoveUiState.scrollRepeat,
            newKeys,
            gMain.heldKeys,
            DPAD_UP | DPAD_DOWN,
            0,
            &isRepeat);

        if (scrollKey != 0)
        {
            u16 total = sMoveUiState.candidateCount;
            u16 cur = sMoveUiState.candidateCursor;
            u16 target = cur;
            bool32 found = FALSE;

            if (scrollKey == DPAD_UP)
            {
                s32 idx;
                for (idx = (s32)cur - 1; idx >= 0; idx--)
                {
                    if (sMoveCandidates[idx].move != MOVE_NONE)
                    {
                        target = (u16)idx;
                        found = TRUE;
                        break;
                    }
                }
                // Wrap on fresh tap only; stop cleanly at top valid move while holding.
                if (!found && !isRepeat)
                {
                    for (idx = (s32)total - 1; idx > (s32)cur; idx--)
                    {
                        if (sMoveCandidates[idx].move != MOVE_NONE)
                        {
                            target = (u16)idx;
                            found = TRUE;
                            break;
                        }
                    }
                }
            }
            else if (scrollKey == DPAD_DOWN)
            {
                u16 idx;
                for (idx = (u16)(cur + 1u); idx < total; idx++)
                {
                    if (sMoveCandidates[idx].move != MOVE_NONE)
                    {
                        target = idx;
                        found = TRUE;
                        break;
                    }
                }
                // Wrap on fresh tap only; stop cleanly at bottom valid move while holding.
                if (!found && !isRepeat)
                {
                    for (idx = 0; idx < cur; idx++)
                    {
                        if (sMoveCandidates[idx].move != MOVE_NONE)
                        {
                            target = idx;
                            found = TRUE;
                            break;
                        }
                    }
                }
            }

            if (found)
            {
                sMoveUiState.candidateCursor = target;
                sMoveUiState.detailPage = 0;
                NormalizeCandidateScroll();
                if (CustomListScrollRepeat_ShouldPlaySe(&sMoveUiState.scrollRepeat, isRepeat))
                    PlaySE(SE_SELECT);
                CustomMoveEditorUi_Publish();
            }
            return TRUE;
        }
    }

    // In Candidates detail, A confirms learning the inspected move and closes the modal.
    if (inCandidates && (newKeys & A_BUTTON))
    {
        sMoveUiState.detailOpen = 0;
        sMoveUiState.detailPage = 0;
        CustomListScrollRepeat_Reset(&sMoveUiState.scrollRepeat, gMain.heldKeys);
        return HandleExecuteFocusedCandidate();
    }

    // Modal stays open while ignoring unrelated background buttons.
    return TRUE;
}

static bool32 HandleCandidatesPaneInput(u16 newKeys, u16 newlyPressedVkeys)
{
    bool32 isRepeat = FALSE;
    u16 scrollKey;

    // B returns cleanly to the Slots pane without closing HPT4.
    if (newKeys & B_BUTTON)
    {
        sMoveUiState.pane = CUSTOM_MGBA_MOVE_PANE_SLOTS;
        CustomListScrollRepeat_Reset(&sMoveUiState.scrollRepeat, gMain.heldKeys);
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

    // Virtual [X] opens Champions move detail modal for the focused candidate move.
    if (newlyPressedVkeys & CUSTOM_MGBA_VKEY_X)
    {
        if (sMoveUiState.candidateCount > 0
         && sMoveUiState.candidateCursor < sMoveUiState.candidateCount
         && sMoveCandidates[sMoveUiState.candidateCursor].move != MOVE_NONE)
        {
            sMoveUiState.detailOpen = 1;
            sMoveUiState.detailPage = 0;
            CustomListScrollRepeat_Reset(&sMoveUiState.scrollRepeat, gMain.heldKeys);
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

    // 3-stage accelerated hold-to-scroll for Up/Down (+/-1) and 2-stage repeat for Left/Right (+/-10).
    // Fresh taps wrap at list ends; continuous holds clamp cleanly at top/bottom.
    scrollKey = CustomListScrollRepeat_Step(
        &sMoveUiState.scrollRepeat,
        newKeys,
        gMain.heldKeys,
        DPAD_UP | DPAD_DOWN,
        DPAD_LEFT | DPAD_RIGHT,
        &isRepeat);

    if (scrollKey == DPAD_UP)
    {
        if (sMoveUiState.candidateCursor > 0)
            sMoveUiState.candidateCursor--;
        else if (!isRepeat)
            sMoveUiState.candidateCursor = (u16)(sMoveUiState.candidateCount - 1u);
        else
            return TRUE;

        NormalizeCandidateScroll();
        SetStatusFeedback(CUSTOM_MOVE_EDIT_OK, NULL);
        if (CustomListScrollRepeat_ShouldPlaySe(&sMoveUiState.scrollRepeat, isRepeat))
            PlaySE(SE_SELECT);
        CustomMoveEditorUi_Publish();
        return TRUE;
    }
    if (scrollKey == DPAD_DOWN)
    {
        if (sMoveUiState.candidateCursor + 1u < sMoveUiState.candidateCount)
            sMoveUiState.candidateCursor++;
        else if (!isRepeat)
            sMoveUiState.candidateCursor = 0;
        else
            return TRUE;

        NormalizeCandidateScroll();
        SetStatusFeedback(CUSTOM_MOVE_EDIT_OK, NULL);
        if (CustomListScrollRepeat_ShouldPlaySe(&sMoveUiState.scrollRepeat, isRepeat))
            PlaySE(SE_SELECT);
        CustomMoveEditorUi_Publish();
        return TRUE;
    }
    if (scrollKey == DPAD_LEFT)
    {
        u16 nextCursor = (sMoveUiState.candidateCursor >= CUSTOM_MGBA_MOVE_VISIBLE)
            ? (u16)(sMoveUiState.candidateCursor - CUSTOM_MGBA_MOVE_VISIBLE)
            : 0u;
        if (nextCursor == sMoveUiState.candidateCursor && isRepeat)
            return TRUE;

        sMoveUiState.candidateCursor = nextCursor;
        NormalizeCandidateScroll();
        SetStatusFeedback(CUSTOM_MOVE_EDIT_OK, NULL);
        if (CustomListScrollRepeat_ShouldPlaySe(&sMoveUiState.scrollRepeat, isRepeat))
            PlaySE(SE_SELECT);
        CustomMoveEditorUi_Publish();
        return TRUE;
    }
    if (scrollKey == DPAD_RIGHT)
    {
        u16 nextCursor = (sMoveUiState.candidateCursor + CUSTOM_MGBA_MOVE_VISIBLE < sMoveUiState.candidateCount)
            ? (u16)(sMoveUiState.candidateCursor + CUSTOM_MGBA_MOVE_VISIBLE)
            : (u16)(sMoveUiState.candidateCount - 1u);
        if (nextCursor == sMoveUiState.candidateCursor && isRepeat)
            return TRUE;

        sMoveUiState.candidateCursor = nextCursor;
        NormalizeCandidateScroll();
        SetStatusFeedback(CUSTOM_MOVE_EDIT_OK, NULL);
        if (CustomListScrollRepeat_ShouldPlaySe(&sMoveUiState.scrollRepeat, isRepeat))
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

/*
 * Populates one 12-byte active move slot view using balance-aware move getters
 * and marks disallowed bonus moves non-destructively.
 *
 * Params:
 *   outView - Destination view struct (zeroed first; must be non-NULL).
 *   mon     - Active Pokemon draft; empty/NULL leaves outView zeroed.
 *   slot    - Move slot index in [0..MAX_MON_MOVES-1].
 * Preconditions:
 *   outView points to writable storage.
 * Postconditions:
 *   outView reflects dynamic power/type/accuracy/priority and active PP state.
 * Edge cases:
 *   MOVE_NONE or out-of-range move IDs leave outView zeroed.
 */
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
#if CUSTOM_BALANCE
    // Hide PP-Up bonus badge while Champions Mode fixes PP to 8/12/16/20.
    outView->ppBonus = CustomBalance_IsChampionsModeActive() ? 0u : CustomMoveEditor_GetSlotPpBonus(mon, slot);
#else
    outView->ppBonus = CustomMoveEditor_GetSlotPpBonus(mon, slot);
#endif
    outView->priority = (s8)GetMovePriority(move);
    outView->flags = 0;
#if CUSTOM_BALANCE
    // Flag bonus moves currently locked by BONUS MOVES == OFF without deleting them.
    if (CustomBalance_IsDisallowedBonusMove((enum Species)GetMonData(mon, MON_DATA_SPECIES), move))
        outView->flags |= CUSTOM_MGBA_MOVE_SLOT_FLAG_DISALLOWED_BONUS;
#endif
}

/*
 * Populates one 12-byte learnable candidate view using balance-aware move getters.
 *
 * Params:
 *   outView - Destination view struct (zeroed first; must be non-NULL).
 *   cand    - Source candidate record; NULL or MOVE_NONE encodes Forget row.
 * Preconditions:
 *   outView points to writable storage.
 * Postconditions:
 *   outView holds move metadata, source flags, known slot, and signed priority.
 * Edge cases:
 *   Out-of-range move IDs leave outView zeroed.
 */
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
    outView->priority = (s8)GetMovePriority(move);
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
    if (!CustomEditorSession_ResetTarget(sMoveUiState.sourceKind, sMoveUiState.sourceBoxId, sMoveUiState.sourceSlot))
    {
        sMoveUiState.active = FALSE;
        return FALSE;
    }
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
    if (!CustomEditorSession_ResetTarget(sMoveUiState.sourceKind, sMoveUiState.sourceBoxId, sMoveUiState.sourceSlot))
    {
        sMoveUiState.active = FALSE;
        return FALSE;
    }
    RebuildCandidateCache(TRUE);

    // Box move editor initialized cleanly.
    return TRUE;
}

bool32 CustomMoveEditorUi_InitFromSharedSession(u8 sourceKind, u8 sourceBoxId, u8 sourceSlot)
{
    u8 normalizedBox = (sourceKind == CUSTOM_MGBA_STATUS_SOURCE_PARTY) ? 0xFFu : sourceBoxId;

    if (!CustomSave_IsValid())
        CustomSave_InitDefaults();

    if (sourceKind == CUSTOM_MGBA_STATUS_SOURCE_PARTY)
    {
        if (!IsEditablePartySlot(sourceSlot))
            return FALSE;
    }
    else if (!IsEditableBoxSlot(normalizedBox, sourceSlot))
    {
        return FALSE;
    }

    // Attach to existing shared draft session (preserving all unsaved HPT3 edits).
    if (!CustomEditorSession_AttachOrReset(sourceKind, normalizedBox, sourceSlot))
        return FALSE;

    memset(&sMoveUiState, 0, sizeof(sMoveUiState));
    sMoveUiState.active = TRUE;
    sMoveUiState.sourceKind = sourceKind;
    sMoveUiState.sourceBoxId = normalizedBox;
    sMoveUiState.sourceSlot = sourceSlot;
    sMoveUiState.pane = CUSTOM_MGBA_MOVE_PANE_SLOTS;
    sMoveUiState.slotCursor = 0;
    sMoveUiState.swapSourceSlot = CUSTOM_MOVE_SWAP_NONE;
    sMoveUiState.activeFilter = CUSTOM_MOVE_FILTER_ALL;
    sMoveUiState.sortMode = CUSTOM_MGBA_MOVE_SORT_TYPE;
    sMoveUiState.statusCode = CUSTOM_MOVE_EDIT_OK;
    RebuildCandidateCache(TRUE);
    return TRUE;
}

bool32 CustomMoveEditorUi_DidCloseSession(void)
{
    return sMoveUiState.sessionClosed != FALSE;
}

bool32 CustomMoveEditorUi_DidRequestHome(void)
{
    return sMoveUiState.exitToHome != FALSE;
}

bool32 CustomMoveEditorUi_DidRequestItemUi(void)
{
    return sMoveUiState.switchToItemRequested != FALSE;
}

void CustomMoveEditorUi_SyncInitialVkeys(u16 vkeys)
{
    // Seed previous virtual-key mask so buttons held at launch (e.g. ZR from HPT3) do not edge-fire.
    sMoveUiState.prevVkeys = vkeys;
}

/*
 * Serializes the live HPT4 Move Editor view, active balance mode mask, and
 * per-slot disallowed bonus mask into a 464-byte host packet.
 *
 * Params:
 *   outPkt - Destination buffer; no-op when NULL.
 * Preconditions:
 *   EWRAM and SaveBlock3 pointers are initialized.
 * Postconditions:
 *   outPkt is zero-filled before populating header, navigation, billing, mode,
 *   slot views, disallowedBonusMask, and visible candidates.
 * Edge cases:
 *   If LoadActiveMon fails, header/mode/filter/billing fields are still written
 *   and species/disallowedBonusMask remain 0.
 */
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
#if CUSTOM_BALANCE
    outPkt->balanceModeMask = CustomBalance_GetActiveModeMask();
#endif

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

    // Populate live combined diff-BP billing metadata (shared HPT3 + HPT4 session).
    {
        struct CustomEditorDiffSummary diff;

        CustomEditorSession_ComputeDiff(&diff);
        outPkt->rawBpCost = diff.totalRawBp;
        outPkt->pendingBpCost = diff.totalEffBp;
        outPkt->playerBp = CustomEconomy_GetBp();
        outPkt->draftDirty = diff.anyDirty ? 1u : 0u;
        outPkt->billingDialog = sMoveUiState.billingDialog;
        outPkt->billingCursor = sMoveUiState.billingCursor;
        outPkt->editFreeFlag = diff.anyDirty
            ? ((diff.totalRawBp > 0 && diff.totalEffBp == 0) ? 1u : 0u)
            : (diff.moveFree ? 1u : 0u);
        outPkt->statePendingBp = (diff.stateEffBp > 255u) ? 255u : (u8)diff.stateEffBp;
        outPkt->movePendingBp = (diff.moveEffBp > 255u) ? 255u : (u8)diff.moveEffBp;
        outPkt->dirtyScopeMask = diff.dirtyScopeMask;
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
    outPkt->type1 = GetSpeciesType(species, 0);
    outPkt->type2 = GetSpeciesType(species, 1);
    outPkt->teraType = (u8)GetMonData(&mon, MON_DATA_TERA_TYPE);
    outPkt->nature = (u8)GetMonData(&mon, MON_DATA_HIDDEN_NATURE);
    outPkt->moveCount = CustomMoveEditor_CountMoves(&mon);

    outPkt->stats[0] = (u16)GetMonData(&mon, MON_DATA_MAX_HP);
    outPkt->stats[1] = (u16)GetMonData(&mon, MON_DATA_ATK);
    outPkt->stats[2] = (u16)GetMonData(&mon, MON_DATA_DEF);
    outPkt->stats[3] = (u16)GetMonData(&mon, MON_DATA_SPATK);
    outPkt->stats[4] = (u16)GetMonData(&mon, MON_DATA_SPDEF);
    outPkt->stats[5] = (u16)GetMonData(&mon, MON_DATA_SPEED);

    // Populate the 4 active move slot views and aggregate disallowed bonus bitmask.
    for (i = 0; i < MAX_MON_MOVES; i++)
    {
        FillMoveSlotView(&outPkt->slots[i], &mon, (u8)i);
        if ((outPkt->slots[i].flags & CUSTOM_MGBA_MOVE_SLOT_FLAG_DISALLOWED_BONUS) != 0u)
            outPkt->disallowedBonusMask |= (u8)(1u << i);
    }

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
    if (!sMoveUiState.active)
        return 0;

    return CustomEditorSession_ComputeTotalPendingBp();
}

bool32 CustomMoveEditorUi_IsDraftDirty(void)
{
    if (!sMoveUiState.active)
        return FALSE;

    return CustomEditorSession_IsDirty();
}

enum CustomMoveEditorResult CustomMoveEditorUi_TryCommit(u16 *outPaidBp)
{
    u16 shortfall = 0;

    if (outPaidBp != NULL)
        *outPaidBp = 0;

    if (!sMoveUiState.active || !CustomEditorSession_IsActive())
        return CUSTOM_MOVE_EDIT_ERR_INVALID_MON;

    if (!CustomEditorSession_TryCommit(outPaidBp, &shortfall))
    {
        sMoveUiState.statusCode = (u8)CUSTOM_MOVE_EDIT_ERR_INSUFFICIENT_BP;
        CustomEditorSession_FormatShortfallToast(sMoveUiState.statusUtf8, sizeof(sMoveUiState.statusUtf8), shortfall);
        return CUSTOM_MOVE_EDIT_ERR_INSUFFICIENT_BP;
    }

    SetStatusFeedback(CUSTOM_MOVE_EDIT_OK, (const u8 *)"変更を確定しました");
    return CUSTOM_MOVE_EDIT_OK;
}

void CustomMoveEditorUi_DiscardDraft(void)
{
    if (!sMoveUiState.active || !CustomEditorSession_IsActive())
        return;

    CustomEditorSession_Discard();
    sMoveUiState.swapSourceSlot = CUSTOM_MOVE_SWAP_NONE;
    RebuildCandidateCache(FALSE);
    SetStatusFeedback(CUSTOM_MOVE_EDIT_OK, (const u8 *)"変更を破棄して元に戻しました");
}

static bool32 ExecutePendingMoveBillingAction(void)
{
    u8 action = sMoveUiState.billingAction;

    sMoveUiState.billingDialog = 0;
    sMoveUiState.billingCursor = 0;
    sMoveUiState.billingAction = CUSTOM_MOVE_BILLING_ACTION_NONE;

    if (action == CUSTOM_MOVE_BILLING_ACTION_EXIT)
    {
        CustomEditorSession_End();
        sMoveUiState.sessionClosed = TRUE;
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

    CustomMoveEditorUi_Publish();
    return TRUE;
}

static bool32 HandleMoveBillingDialogInput(u16 newKeys)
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
                return ExecutePendingMoveBillingAction();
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
            return ExecutePendingMoveBillingAction();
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

static bool32 RequestMoveBillingOrAction(enum CustomMoveBillingAction action)
{
    if (action == CUSTOM_MOVE_BILLING_ACTION_SWITCH_MON && !HasOtherEditableTarget())
    {
        SetStatusFeedback(CUSTOM_MOVE_EDIT_OK, sMsgNoOtherMon);
        PlaySE(SE_BOO);
        CustomMoveEditorUi_Publish();
        return TRUE;
    }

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

    return ExecutePendingMoveBillingAction();
}

#if CUSTOM_POKEDEX_HD_UI
static __attribute__((noinline)) void TryOpenPokedexFromMoveEditor(u16 vkeys)
{
    struct Pokemon mon;

    if (LoadActiveMon(&mon))
    {
        enum Species sp = (enum Species)GetMonData(&mon, MON_DATA_SPECIES);
        if (CustomPokedexUi_OpenEmbedded(CUSTOM_POKEDEX_MODE_TRAINING_JUMP,
                                         sp,
                                         CustomEditorSession_IsDirty(),
                                         TRUE,
                                         vkeys))
        {
            sMoveUiState.viewingPokedex = TRUE;
            sMoveUiState.exitToHome = FALSE;
            PlaySE(SE_SELECT);
            return;
        }
    }
    PlaySE(SE_BOO);
}
#endif

bool32 CustomMoveEditorUi_StepInput(u16 newKeys, u16 vkeys)
{
    u16 newlyPressedVkeys;

    // Guard inactive state cleanly.
    if (!sMoveUiState.active)
        return FALSE;

#if CUSTOM_POKEDEX_HD_UI
    // Route all input to embedded HPTK Pokedex (TRAINING_JUMP) until B back or confirmed START->Home.
    if (sMoveUiState.viewingPokedex)
    {
        if (!CustomPokedexUi_StepInput(newKeys, vkeys))
        {
            sMoveUiState.viewingPokedex = FALSE;
            sMoveUiState.prevVkeys = vkeys;
            if (CustomPokedexUi_DidRequestHome())
            {
                CustomEditorSession_End();
                sMoveUiState.sessionClosed = TRUE;
                sMoveUiState.exitToHome = TRUE;
                sMoveUiState.active = FALSE;
                if (!sMoveUiState.embeddedInStatus)
                    CustomMgbaExt_HideOverlay();
                return FALSE;
            }
            // Normal B exit: return directly to this Pokemon's HPT4 screen with draft intact.
            CustomMoveEditorUi_Publish();
        }
        return TRUE;
    }
#endif

#if CUSTOM_STATE_EDITOR
    // Forward all input to embedded HPT3 Status Editor until player flips back ([ZR]) or finishes session (B).
    if (sMoveUiState.editingStatus)
    {
        if (!CustomStateEditorUi_StepInput(newKeys, vkeys))
        {
            u8 retKind = 0;
            u8 retBox = 0;
            u8 retSlot = 0;

            // If player committed, discarded, or exited via B in HPT3, finish the unified session cleanly in one step.
            if (CustomStateEditorUi_DidCloseSession())
            {
                sMoveUiState.editingStatus = FALSE;
                sMoveUiState.sessionClosed = TRUE;
                sMoveUiState.exitToHome = CustomStateEditorUi_DidRequestHome() ? TRUE : FALSE;
                sMoveUiState.active = FALSE;
                if (!sMoveUiState.embeddedInStatus)
                    CustomMgbaExt_HideOverlay();
                return FALSE;
            }

            // Otherwise [ZR] flipped back to HPT4 while preserving the shared live draft session.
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
            RebuildCandidateCache(FALSE);
            if (sMoveUiState.candidateCount == 0 && sMoveUiState.pane == CUSTOM_MGBA_MOVE_PANE_CANDIDATES)
                sMoveUiState.pane = CUSTOM_MGBA_MOVE_PANE_SLOTS;
            SetStatusFeedback(CUSTOM_MOVE_EDIT_OK, CustomEditorSession_IsDirty() ? sMsgStatusSynced : NULL);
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
        return HandleMoveBillingDialogInput(newKeys);

    // Champions Move Detail modal intercepts navigation/dismiss input cleanly above both panes.
    if (sMoveUiState.detailOpen)
        return HandleDetailOverlayInput(newKeys, newlyPressedVkeys);

#if CUSTOM_POKEDEX_HD_UI
    // [START] (or [G]/[R3] fallback) jumps to HPTK Pokedex (TRAINING_JUMP) preserving draft.
    if ((newKeys & START_BUTTON) || (newlyPressedVkeys & CUSTOM_MGBA_VKEY_POKEDEX))
    {
        TryOpenPokedexFromMoveEditor(vkeys);
        return TRUE;
    }
#endif

#if CUSTOM_STATE_EDITOR
    // Option 3: [SELECT] switches directly to the unified HPTM [道具] tab carrying the shared draft.
    if (newKeys & SELECT_BUTTON)
    {
        if (sMoveUiState.embeddedInStatus)
        {
            sMoveUiState.detailOpen = 0;
            sMoveUiState.detailPage = 0;
            sMoveUiState.sessionClosed = FALSE;
            sMoveUiState.switchToItemRequested = TRUE;
            sMoveUiState.active = FALSE;
            return FALSE;
        }
        if (CustomStateEditorUi_InitFromSharedSessionOnItems(sMoveUiState.sourceKind, sMoveUiState.sourceBoxId, sMoveUiState.sourceSlot))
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
        return TRUE;
    }

    // Virtual [ZL] flips seamlessly to/from HPT3 without prompting, carrying unsaved edits in the shared session.
    if (newlyPressedVkeys & CUSTOM_MGBA_VKEY_ZL)
    {
        if (sMoveUiState.embeddedInStatus)
        {
            sMoveUiState.detailOpen = 0;
            sMoveUiState.detailPage = 0;
            sMoveUiState.sessionClosed = FALSE;
            sMoveUiState.switchToItemRequested = FALSE;
            sMoveUiState.active = FALSE;
            return FALSE;
        }
        if (CustomStateEditorUi_InitFromSharedSession(sMoveUiState.sourceKind, sMoveUiState.sourceBoxId, sMoveUiState.sourceSlot))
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
        return TRUE;
    }
#endif

    // Route input based on active focus pane (Slots vs Candidate List).
    if (sMoveUiState.pane == CUSTOM_MGBA_MOVE_PANE_CANDIDATES)
        return HandleCandidatesPaneInput(newKeys, newlyPressedVkeys);

    return HandleSlotsPaneInput(newKeys, newlyPressedVkeys);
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

    // Deferred 2-frame Auto-Save countdown (data[2] == 1: mid-session commit, 2: exit after save).
    if (gTasks[taskId].data[1] > 0)
    {
        gTasks[taskId].data[1]--;
        if (gTasks[taskId].data[1] == 0)
        {
            s16 mode = gTasks[taskId].data[2];
            bool32 saveOk = CustomHome_ExecuteSafeSaveKind(FALSE, TRUE);

            gTasks[taskId].data[2] = 0;
            CustomEditorSession_ClearAutosaveFlags();

            if (mode == 2)
            {
                bool8 fromScript = sMoveUiState.launchedFromScript;

                CustomMgbaExt_HideOverlay();
                PlaySE(SE_PC_OFF);
                DestroyTask(taskId);
                if (fromScript)
                    ScriptContext_Enable();
                return;
            }

            SetStatusFeedback(
                saveOk ? CUSTOM_MOVE_EDIT_OK : CUSTOM_MOVE_EDIT_ERR_INVALID_MON,
                saveOk
                    ? (const u8 *)"確定しました（オートセーブ済）"
                    : (const u8 *)"オートセーブ失敗（手動保存を）");
            CustomMoveEditorUi_Publish();
        }
        return;
    }

    // Enable smooth D-Pad repeat for scrolling long move lists while keeping action buttons edge-only.
    // When embedded HPTK Pokedex is active, use its slower dedicated repeat throttle.
    if (CustomPokedexUi_IsOpen())
        inputKeys = CustomPokedexUi_FilterLiveKeys(gMain.newKeys, gMain.heldKeys);
    else
        inputKeys = (u16)(gMain.newKeys | (gMain.newAndRepeatedKeys & DPAD_ANY));
    if (!CustomMoveEditorUi_StepInput(inputKeys, vkeys))
    {
        if (CustomEditorSession_NeedsAutosave())
        {
            SetStatusFeedback(CUSTOM_MOVE_EDIT_OK, (const u8 *)"オートセーブ中…");
            CustomMgbaExt_NotifySaveIndicator(CUSTOM_MGBA_SAVE_IND_AUTO_WRITING);
            CustomMoveEditorUi_Publish();
            gTasks[taskId].data[1] = 2;
            gTasks[taskId].data[2] = 2;
            return;
        }

        {
            bool8 fromScript = sMoveUiState.launchedFromScript;

            PlaySE(SE_PC_OFF);
            DestroyTask(taskId);
            if (fromScript)
                ScriptContext_Enable();
        }
        return;
    }

    if (CustomEditorSession_NeedsCommitAutosave())
    {
        SetStatusFeedback(CUSTOM_MOVE_EDIT_OK, (const u8 *)"確定（オートセーブ中…）");
        CustomMgbaExt_NotifySaveIndicator(CUSTOM_MGBA_SAVE_IND_AUTO_WRITING);
        CustomMoveEditorUi_Publish();
        gTasks[taskId].data[1] = 2;
        gTasks[taskId].data[2] = 1;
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
bool32 CustomMoveEditorUi_DidCloseSession(void) { return FALSE; }
bool32 CustomMoveEditorUi_DidRequestHome(void) { return FALSE; }
bool32 CustomMoveEditorUi_DidRequestItemUi(void) { return FALSE; }
void CustomMoveEditorUi_ScriptLaunch(struct ScriptContext *ctx) { (void)ctx; gSpecialVar_Result = FALSE; }
void CustomMoveEditorUi_ScriptLaunchNoSeed(struct ScriptContext *ctx) { (void)ctx; gSpecialVar_Result = FALSE; }

#endif // CUSTOM_MGBA_EXT && CUSTOM_MOVE_EDITOR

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
#include "custom/mgba_ext.h"
#include "custom/move_editor.h"
#include "custom/move_editor_ui.h"
#include "custom/save_data.h"
#include "custom/state_editor.h"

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

struct CustomMoveEditorUiState
{
    bool8 active;
    bool8 launchedFromScript;
    u8 sourceKind;        /* enum CustomMgbaStatusSourceKind */
    u8 sourceBoxId;       /* 0..TOTAL_BOXES_COUNT-1, or 0xFF for Party */
    u8 sourceSlot;        /* Party [0..5] or Box [0..29] */
    u8 pane;              /* enum CustomMgbaMovePane */
    u8 slotCursor;        /* 0..3 */
    u8 swapSourceSlot;    /* CUSTOM_MOVE_SWAP_NONE (0xFF) or 0..3 */
    u8 activeFilter;      /* enum CustomMoveFilter */
    u8 statusCode;        /* enum CustomMoveEditorResult */
    u16 candidateCount;   /* Cached candidates matching activeFilter */
    u16 allCandidateCount;/* Cached total learnable moves across all sources */
    u16 candidateCursor;  /* Absolute index in [0, candidateCount) */
    u16 candidateScroll;  /* First visible index in candidate list */
    u16 prevVkeys;
    u8 statusUtf8[48];
};

static EWRAM_DATA struct CustomMoveEditorUiState sMoveUiState = {0};
/* Kept in static EWRAM (4 KiB) to avoid large GBA stack frames when listing Smeargle/Mew pools. */
static EWRAM_DATA struct CustomMoveCandidate sMoveCandidates[CUSTOM_MOVE_EDITOR_MAX_CANDIDATES];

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

    // Load either a live copy from gParties[B_TRAINER_PLAYER] or materialize the BoxPokemon.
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

    // Working Pokemon ready for move_editor queries and mutations.
    return TRUE;
}

static void CommitActiveMon(const struct Pokemon *mon)
{
    // Guard NULL source or inactive state.
    if (mon == NULL || !sMoveUiState.active)
        return;

    // Persist immediately into gParties[B_TRAINER_PLAYER] or backing BoxPokemon slot.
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

static void RebuildCandidateCache(bool32 resetCursor)
{
    struct Pokemon mon;
    u8 filterMask;
    u16 collected;

    // Reset cursor/scroll on filter or species change.
    if (resetCursor)
    {
        sMoveUiState.candidateCursor = 0;
        sMoveUiState.candidateScroll = 0;
    }

    // Clear cache cleanly if target mon cannot be loaded.
    if (!LoadActiveMon(&mon))
    {
        sMoveUiState.candidateCount = 0;
        sMoveUiState.allCandidateCount = 0;
        sMoveUiState.candidateCursor = 0;
        sMoveUiState.candidateScroll = 0;
        return;
    }

    // Collect candidates under active filter and total count across all sources via core API.
    filterMask = CustomMoveEditor_GetFilterMask((enum CustomMoveFilter)sMoveUiState.activeFilter);
    collected = CustomMoveEditor_CollectCandidates(&mon, filterMask, sMoveCandidates, CUSTOM_MOVE_EDITOR_MAX_CANDIDATES);
    if (collected > CUSTOM_MOVE_EDITOR_MAX_CANDIDATES)
        collected = CUSTOM_MOVE_EDITOR_MAX_CANDIDATES;
    sMoveUiState.candidateCount = collected;

    if (sMoveUiState.activeFilter == CUSTOM_MOVE_FILTER_ALL)
        sMoveUiState.allCandidateCount = collected;
    else
        sMoveUiState.allCandidateCount = CustomMoveEditor_CollectCandidates(&mon, CUSTOM_MOVE_SRC_ALL, NULL, 0);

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
            sMoveUiState.slotCursor = 0;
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

static void SwitchFilterTab(s8 delta)
{
    u8 nextFilter;

    // Step filter tab with wrap-around across the 4 high-level source filters.
    if (delta < 0)
    {
        nextFilter = (sMoveUiState.activeFilter == 0)
            ? (u8)(CUSTOM_MOVE_FILTER_COUNT - 1u)
            : (u8)(sMoveUiState.activeFilter - 1u);
    }
    else
    {
        nextFilter = (u8)((sMoveUiState.activeFilter + 1u) % CUSTOM_MOVE_FILTER_COUNT);
    }

    sMoveUiState.activeFilter = nextFilter;
    RebuildCandidateCache(TRUE);
    SetStatusFeedback(CUSTOM_MOVE_EDIT_OK, (sMoveUiState.candidateCount == 0) ? sMsgErrNoCandidates : NULL);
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

static bool32 HandleSlotsPaneInput(u16 newKeys, u16 newlyPressedVkeys)
{
    // B cancels pending swap if active; otherwise dismisses HPT4 overlay cleanly.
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
        sMoveUiState.active = FALSE;
        CustomMgbaExt_HideOverlay();
        return FALSE;
    }

    // Up / Down cycle across the 4 active move slots.
    if (newKeys & DPAD_UP)
    {
        sMoveUiState.slotCursor = (sMoveUiState.slotCursor == 0)
            ? (u8)(MAX_MON_MOVES - 1u)
            : (u8)(sMoveUiState.slotCursor - 1u);
        if (sMoveUiState.swapSourceSlot == CUSTOM_MOVE_SWAP_NONE)
            SetStatusFeedback(CUSTOM_MOVE_EDIT_OK, NULL);
        PlaySE(SE_SELECT);
        CustomMoveEditorUi_Publish();
        return TRUE;
    }
    if (newKeys & DPAD_DOWN)
    {
        sMoveUiState.slotCursor = (u8)((sMoveUiState.slotCursor + 1u) % MAX_MON_MOVES);
        if (sMoveUiState.swapSourceSlot == CUSTOM_MOVE_SWAP_NONE)
            SetStatusFeedback(CUSTOM_MOVE_EDIT_OK, NULL);
        PlaySE(SE_SELECT);
        CustomMoveEditorUi_Publish();
        return TRUE;
    }

    // L / R switch candidate filter tab live while browsing slots.
    if (newKeys & L_BUTTON)
    {
        SwitchFilterTab(-1);
        PlaySE(SE_SELECT);
        CustomMoveEditorUi_Publish();
        return TRUE;
    }
    if (newKeys & R_BUTTON)
    {
        SwitchFilterTab(1);
        PlaySE(SE_SELECT);
        CustomMoveEditorUi_Publish();
        return TRUE;
    }

    // Virtual [ZR] switches to the next editable Pokemon in Party or current PC Box.
    if (newlyPressedVkeys & CUSTOM_MGBA_VKEY_ZR)
    {
        if (SwitchToNextTargetMon())
            PlaySE(SE_SELECT);
        else
            PlaySE(SE_BOO);
        CustomMoveEditorUi_Publish();
        return TRUE;
    }

    // Virtual [X] or START toggles PP Max (0 <-> 3) on focused slot.
    if ((newlyPressedVkeys & CUSTOM_MGBA_VKEY_X) || (newKeys & START_BUTTON))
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

    // Virtual [ZL] forgets the focused move (guarded against removing the last move).
    if (newlyPressedVkeys & CUSTOM_MGBA_VKEY_ZL)
    {
        HandleForgetSlotMove();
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
        SetStatusFeedback(CUSTOM_MOVE_EDIT_OK, NULL);
        PlaySE(SE_SELECT);
        CustomMoveEditorUi_Publish();
        return TRUE;
    }

    // Editor stays open awaiting input.
    return TRUE;
}

static bool32 HandleCandidatesPaneInput(u16 newKeys, u16 newlyPressedVkeys)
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

    // L / R switch filter tab and reset candidate cursor to top.
    if (newKeys & L_BUTTON)
    {
        SwitchFilterTab(-1);
        PlaySE(SE_SELECT);
        CustomMoveEditorUi_Publish();
        return TRUE;
    }
    if (newKeys & R_BUTTON)
    {
        SwitchFilterTab(1);
        PlaySE(SE_SELECT);
        CustomMoveEditorUi_Publish();
        return TRUE;
    }

    // Virtual [ZR] switches to the next editable Pokemon in Party or current PC Box.
    if (newlyPressedVkeys & CUSTOM_MGBA_VKEY_ZR)
    {
        if (SwitchToNextTargetMon())
            PlaySE(SE_SELECT);
        else
            PlaySE(SE_BOO);
        CustomMoveEditorUi_Publish();
        return TRUE;
    }

    // Virtual [X] / START and SELECT still allow quick PP Max on the target slot.
    if ((newlyPressedVkeys & CUSTOM_MGBA_VKEY_X) || (newKeys & START_BUTTON))
    {
        HandleToggleSlotPpMax();
        CustomMoveEditorUi_Publish();
        return TRUE;
    }
    if (newKeys & SELECT_BUTTON)
    {
        HandleMaxAllPp();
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

    // A teaches the focused candidate into slotCursor via core API and returns to Slots pane.
    if (newKeys & A_BUTTON)
    {
        struct Pokemon mon;
        enum Move chosenMove = (enum Move)sMoveCandidates[sMoveUiState.candidateCursor].move;
        enum Move prevSlotMove;
        u8 prevCount;
        enum CustomMoveEditorResult res;

        if (!LoadActiveMon(&mon))
            return FALSE;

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
        return TRUE;
    }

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

    // Zero-initialize candidate entry before populating live metadata.
    memset(outView, 0, sizeof(*outView));
    if (cand == NULL || cand->move == MOVE_NONE || cand->move >= MOVES_COUNT)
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
    sMoveUiState.statusCode = CUSTOM_MOVE_EDIT_OK;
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
    sMoveUiState.statusCode = CUSTOM_MOVE_EDIT_OK;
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
    outPkt->sourceKind = sMoveUiState.sourceKind;
    outPkt->sourceSlot = sMoveUiState.sourceSlot;
    outPkt->sourceBoxId = sMoveUiState.sourceBoxId;
    outPkt->statusCode = sMoveUiState.statusCode;
    memcpy(outPkt->statusUtf8, sMoveUiState.statusUtf8, sizeof(outPkt->statusUtf8));
    outPkt->statusUtf8[sizeof(outPkt->statusUtf8) - 1] = 0;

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

bool32 CustomMoveEditorUi_StepInput(u16 newKeys, u16 vkeys)
{
    u16 newlyPressedVkeys = (u16)(vkeys & (u16)(~sMoveUiState.prevVkeys));

    sMoveUiState.prevVkeys = vkeys;

    // Guard inactive state cleanly.
    if (!sMoveUiState.active)
        return FALSE;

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
    u32 i;

    // Preserve any existing player party with at least one editable Pokemon.
    for (i = 0; i < PARTY_SIZE; i++)
    {
        if (IsEditablePartySlot((u8)i))
            return;
    }

    // Seed 4 diverse Pokemon (Egg/TM, Smeargle Sketch, Form signature, Legendary).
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

void CustomMoveEditorUi_ScriptLaunch(struct ScriptContext *ctx)
{
    u8 taskId;

    // Safely bypass on stock mGBA / real GBA hardware where HD overlay I/O is absent.
    if (!CustomMgbaExt_Probe())
    {
        gSpecialVar_Result = FALSE;
        return;
    }

    if (!CustomSave_IsValid())
        CustomSave_InitDefaults();

    // Seed sample party if empty, then initialize HPT4 on the first editable party Pokemon.
    SeedMoveSandboxPartyIfEmpty();
    if (!CustomMoveEditorUi_InitForParty(CUSTOM_MOVE_AUTO_SLOT))
    {
        gSpecialVar_Result = FALSE;
        return;
    }

    sMoveUiState.launchedFromScript = TRUE;
    CustomMoveEditorUi_Publish();

    // Pause script execution until the player exits HPT4 with B.
    ScriptContext_Stop();
    if (ctx != NULL)
        ctx->waitAfterCallNative = TRUE;

    gSpecialVar_Result = TRUE;
    taskId = CreateTask(Task_CustomMoveEditorUi, 8);
    gTasks[taskId].data[0] = 1;
}

#else

bool32 CustomMoveEditorUi_InitForParty(u8 partySlot) { (void)partySlot; return FALSE; }
bool32 CustomMoveEditorUi_InitForBox(u8 boxId, u8 boxSlot) { (void)boxId; (void)boxSlot; return FALSE; }
void CustomMoveEditorUi_SyncInitialVkeys(u16 vkeys) { (void)vkeys; }
bool32 CustomMoveEditorUi_StepInput(u16 newKeys, u16 vkeys) { (void)newKeys; (void)vkeys; return FALSE; }
void CustomMoveEditorUi_BuildPacket(struct CustomMgbaMoveEditorPacket *outPkt) { (void)outPkt; }
void CustomMoveEditorUi_Publish(void) {}
void CustomMoveEditorUi_ScriptLaunch(struct ScriptContext *ctx) { (void)ctx; gSpecialVar_Result = FALSE; }

#endif // CUSTOM_MGBA_EXT && CUSTOM_MOVE_EDITOR

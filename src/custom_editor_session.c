#include "global.h"
#include "pokemon.h"
#include "pokemon_storage_system.h"
#include "constants/moves.h"
#include "constants/pokemon.h"
#include "constants/species.h"
#include "custom/economy.h"
#include "custom/editor_session.h"
#include "custom/mgba_ext.h"
#include "custom/save_data.h"
#if CUSTOM_BALANCE
#include "custom/balance.h"
#endif
#if CUSTOM_MOVE_EDITOR
#include "custom/move_editor.h"
#endif
#if CUSTOM_QUEST
#include "custom/quest.h"
#endif

#if CUSTOM_MGBA_EXT && (CUSTOM_STATE_EDITOR || CUSTOM_MOVE_EDITOR)

struct CustomEditorSessionState
{
    bool8 active;
    u8 sourceKind;   /* enum CustomMgbaStatusSourceKind */
    u8 sourceBoxId;  /* 0..TOTAL_BOXES_COUNT-1, or 0xFF for Party */
    u8 sourceSlot;   /* Party [0..5] or Box [0..29] */
    struct Pokemon snapshot;
    struct Pokemon draft;
};

static EWRAM_DATA struct CustomEditorSessionState sEditorSession = {0};

static bool32 IsEditablePartySlot(u8 slot)
{
    struct Pokemon *mon;
    enum Species species;

    if (slot >= PARTY_SIZE)
        return FALSE;

    mon = &gParties[B_TRAINER_PLAYER][slot];
    if (!GetMonData(mon, MON_DATA_SANITY_HAS_SPECIES)
     || GetMonData(mon, MON_DATA_SANITY_IS_EGG)
     || GetMonData(mon, MON_DATA_SANITY_IS_BAD_EGG))
        return FALSE;

    species = GetMonData(mon, MON_DATA_SPECIES);
    if (GetMonData(mon, MON_DATA_SANITY_IS_BAD_EGG) || species == SPECIES_NONE || species >= NUM_SPECIES)
        return FALSE;

    return TRUE;
}

static bool32 IsEditableBoxSlot(u8 boxId, u8 boxSlot)
{
    struct BoxPokemon *boxMon;
    enum Species species;

    if (gPokemonStoragePtr == NULL || boxId >= TOTAL_BOXES_COUNT || boxSlot >= IN_BOX_COUNT)
        return FALSE;

    boxMon = &gPokemonStoragePtr->boxes[boxId][boxSlot];
    if (!GetBoxMonData(boxMon, MON_DATA_SANITY_HAS_SPECIES)
     || GetBoxMonData(boxMon, MON_DATA_SANITY_IS_EGG)
     || GetBoxMonData(boxMon, MON_DATA_SANITY_IS_BAD_EGG))
        return FALSE;

    species = GetBoxMonData(boxMon, MON_DATA_SPECIES);
    if (GetBoxMonData(boxMon, MON_DATA_SANITY_IS_BAD_EGG) || species == SPECIES_NONE || species >= NUM_SPECIES)
        return FALSE;

    return TRUE;
}

static bool32 ReadBackingSlot(u8 sourceKind, u8 sourceBoxId, u8 sourceSlot, struct Pokemon *outMon)
{
    if (outMon == NULL)
        return FALSE;

    if (sourceKind == CUSTOM_MGBA_STATUS_SOURCE_PARTY)
    {
        if (!IsEditablePartySlot(sourceSlot))
            return FALSE;
        *outMon = gParties[B_TRAINER_PLAYER][sourceSlot];
        CalculateMonStats(outMon);
        return TRUE;
    }

    if (!IsEditableBoxSlot(sourceBoxId, sourceSlot))
        return FALSE;

    BoxMonToMon(&gPokemonStoragePtr->boxes[sourceBoxId][sourceSlot], outMon);
    return TRUE;
}

static void WriteBackingSlot(u8 sourceKind, u8 sourceBoxId, u8 sourceSlot, const struct Pokemon *mon)
{
    if (mon == NULL)
        return;

    if (sourceKind == CUSTOM_MGBA_STATUS_SOURCE_PARTY)
    {
        if (sourceSlot < PARTY_SIZE)
            gParties[B_TRAINER_PLAYER][sourceSlot] = *mon;
        return;
    }

    if (gPokemonStoragePtr != NULL
     && sourceBoxId < TOTAL_BOXES_COUNT
     && sourceSlot < IN_BOX_COUNT)
    {
        gPokemonStoragePtr->boxes[sourceBoxId][sourceSlot] = mon->box;
    }
}

static u8 GetSlotPpBonus(struct Pokemon *mon, u8 slot)
{
#if CUSTOM_MOVE_EDITOR
    return CustomMoveEditor_GetSlotPpBonus(mon, slot);
#else
    if (mon == NULL || slot >= MAX_MON_MOVES)
        return 0;
    return (u8)((GetMonData(mon, MON_DATA_PP_BONUSES) >> (slot * 2u)) & 3u);
#endif
}

bool32 CustomEditorSession_ResetTarget(u8 sourceKind, u8 sourceBoxId, u8 sourceSlot)
{
    u8 normalizedBox = (sourceKind == CUSTOM_MGBA_STATUS_SOURCE_PARTY) ? 0xFFu : sourceBoxId;

    // Load fresh snapshot from backing storage; clear session cleanly if target is invalid.
    if (!ReadBackingSlot(sourceKind, normalizedBox, sourceSlot, &sEditorSession.snapshot))
    {
        sEditorSession.active = FALSE;
        return FALSE;
    }

    sEditorSession.sourceKind = sourceKind;
    sEditorSession.sourceBoxId = normalizedBox;
    sEditorSession.sourceSlot = sourceSlot;
    sEditorSession.draft = sEditorSession.snapshot;
    sEditorSession.active = TRUE;
    return TRUE;
}

bool32 CustomEditorSession_AttachOrReset(u8 sourceKind, u8 sourceBoxId, u8 sourceSlot)
{
    u8 normalizedBox = (sourceKind == CUSTOM_MGBA_STATUS_SOURCE_PARTY) ? 0xFFu : sourceBoxId;

    // Preserve live unsaved draft when switching HPT3 <-> HPT4 on the same Pokemon.
    if (sEditorSession.active
     && sEditorSession.sourceKind == sourceKind
     && sEditorSession.sourceBoxId == normalizedBox
     && sEditorSession.sourceSlot == sourceSlot)
    {
        return TRUE;
    }

    return CustomEditorSession_ResetTarget(sourceKind, normalizedBox, sourceSlot);
}

void CustomEditorSession_End(void)
{
    sEditorSession.active = FALSE;
}

bool32 CustomEditorSession_IsActive(void)
{
    return sEditorSession.active != FALSE;
}

enum Species CustomEditorSession_GetDraftSpecies(void)
{
    if (!sEditorSession.active)
        return SPECIES_NONE;

    return (enum Species)GetMonData(&sEditorSession.draft, MON_DATA_SPECIES);
}

bool32 CustomEditorSession_LoadDraft(struct Pokemon *outMon)
{
    if (outMon == NULL || !sEditorSession.active)
        return FALSE;

    *outMon = sEditorSession.draft;
    CalculateMonStats(outMon);
    return TRUE;
}

void CustomEditorSession_SaveDraft(const struct Pokemon *mon)
{
    if (mon == NULL || !sEditorSession.active)
        return;

    sEditorSession.draft = *mon;
}

void CustomEditorSession_SyncHeldItem(u16 heldItem)
{
    struct Pokemon backing;
    u16 prevItem;

    if (!sEditorSession.active)
        return;

    prevItem = (u16)GetMonData(&sEditorSession.snapshot, MON_DATA_HELD_ITEM);

    // Update draft, snapshot, and backing slot together so 0-BP item swaps keep Vanilla Bag consistent.
    SetMonData(&sEditorSession.draft, MON_DATA_HELD_ITEM, &heldItem);
    SetMonData(&sEditorSession.snapshot, MON_DATA_HELD_ITEM, &heldItem);
    if (ReadBackingSlot(sEditorSession.sourceKind, sEditorSession.sourceBoxId, sEditorSession.sourceSlot, &backing))
    {
        SetMonData(&backing, MON_DATA_HELD_ITEM, &heldItem);
        WriteBackingSlot(sEditorSession.sourceKind, sEditorSession.sourceBoxId, sEditorSession.sourceSlot, &backing);
    }

    // Mark shared batched Auto-Save dirty whenever held item actually changed.
    if (prevItem != heldItem)
        CustomSave_MarkAutosaveDirty();
}

void CustomEditorSession_ComputeDiff(struct CustomEditorDiffSummary *outDiff)
{
    const struct CustomEconomyPrices *prices = CustomEconomy_GetPrices();
    enum Species monSpecies;
    u32 stateRaw = 0;
    u32 moveRaw = 0;
    bool32 stateDirty = FALSE;
    bool32 moveDirty = FALSE;
    bool32 evChanged = FALSE;
    u16 origMoves[MAX_MON_MOVES];
    u8 origBonus[MAX_MON_MOVES];
    u16 curMoves[MAX_MON_MOVES];
    u8 curBonus[MAX_MON_MOVES];
    u32 i;
    u32 j;

    if (outDiff == NULL)
        return;

    memset(outDiff, 0, sizeof(*outDiff));
    outDiff->stateFree = CustomEconomy_IsCategoryFree(CUSTOM_ECON_CAT_STATE_EDIT) ? TRUE : FALSE;
    outDiff->moveFree = CustomEconomy_IsCategoryFree(CUSTOM_ECON_CAT_MOVE_EDIT) ? TRUE : FALSE;
    if (outDiff->stateFree)
        outDiff->dirtyScopeMask |= CUSTOM_EDITOR_FREE_STATE;
    if (outDiff->moveFree)
        outDiff->dirtyScopeMask |= CUSTOM_EDITOR_FREE_MOVE;

    if (!sEditorSession.active)
        return;

    // Anchor rank-band scaling to snapshot species so cosmetic form swaps never shift price mid-edit.
    monSpecies = (enum Species)GetMonData(&sEditorSession.snapshot, MON_DATA_SPECIES);

    // --- Part A: Status / Nature / Trait / Gimmick diff (HPT3) ---
    for (i = 0; i < NUM_STATS; i++)
    {
        if (GetMonData(&sEditorSession.draft, MON_DATA_HP_EV + i)
         != GetMonData(&sEditorSession.snapshot, MON_DATA_HP_EV + i))
        {
            evChanged = TRUE;
            stateDirty = TRUE;
        }
    }
    if (evChanged)
        stateRaw += CustomEconomy_ScaleTrainingBpForSpecies(prices->stateEvSpreadBp, monSpecies);

    for (i = 0; i < NUM_STATS; i++)
    {
        if (GetMonData(&sEditorSession.draft, MON_DATA_HP_IV + i)
         != GetMonData(&sEditorSession.snapshot, MON_DATA_HP_IV + i))
        {
            stateRaw += CustomEconomy_ScaleTrainingBpForSpecies(prices->stateIvPerStatBp, monSpecies);
            stateDirty = TRUE;
        }
    }

    if (GetMonData(&sEditorSession.draft, MON_DATA_LEVEL)
     != GetMonData(&sEditorSession.snapshot, MON_DATA_LEVEL))
    {
        stateRaw += CustomEconomy_ScaleTrainingBpForSpecies(prices->stateLevelBp, monSpecies);
        stateDirty = TRUE;
    }

    if (GetMonData(&sEditorSession.draft, MON_DATA_HIDDEN_NATURE)
     != GetMonData(&sEditorSession.snapshot, MON_DATA_HIDDEN_NATURE))
    {
        stateRaw += CustomEconomy_ScaleTrainingBpForSpecies(prices->stateNatureBp, monSpecies);
        stateDirty = TRUE;
    }

    if (GetMonData(&sEditorSession.draft, MON_DATA_ABILITY_NUM)
     != GetMonData(&sEditorSession.snapshot, MON_DATA_ABILITY_NUM))
    {
        stateRaw += CustomEconomy_ScaleTrainingBpForSpecies(prices->stateAbilityBp, monSpecies);
        stateDirty = TRUE;
    }

    if (GetMonData(&sEditorSession.draft, MON_DATA_TERA_TYPE)
     != GetMonData(&sEditorSession.snapshot, MON_DATA_TERA_TYPE))
    {
        stateRaw += CustomEconomy_ScaleTrainingBpForSpecies(prices->stateTeraTypeBp, monSpecies);
        stateDirty = TRUE;
    }

    if (GetMonData(&sEditorSession.draft, MON_DATA_DYNAMAX_LEVEL)
     != GetMonData(&sEditorSession.snapshot, MON_DATA_DYNAMAX_LEVEL))
    {
        stateRaw += CustomEconomy_ScaleTrainingBpForSpecies(prices->stateDynamaxBp, monSpecies);
        stateDirty = TRUE;
    }

    if ((GetMonData(&sEditorSession.draft, MON_DATA_GIGANTAMAX_FACTOR) != 0)
     != (GetMonData(&sEditorSession.snapshot, MON_DATA_GIGANTAMAX_FACTOR) != 0))
    {
        stateRaw += CustomEconomy_ScaleTrainingBpForSpecies(prices->stateGmaxBp, monSpecies);
        stateDirty = TRUE;
    }

    if (GetMonData(&sEditorSession.draft, MON_DATA_POKEBALL)
     != GetMonData(&sEditorSession.snapshot, MON_DATA_POKEBALL))
    {
        stateRaw += prices->stateCosmeticBp;
        stateDirty = TRUE;
    }

    if (GetMonData(&sEditorSession.draft, MON_DATA_FRIENDSHIP)
     != GetMonData(&sEditorSession.snapshot, MON_DATA_FRIENDSHIP))
    {
        stateRaw += prices->stateCosmeticBp;
        stateDirty = TRUE;
    }

    if (GetMonGender(&sEditorSession.draft) != GetMonGender(&sEditorSession.snapshot))
    {
        stateRaw += prices->stateCosmeticBp;
        stateDirty = TRUE;
    }

    // Free cosmetic species/form swap (e.g. Ash Cap Pikachu 8-hat switch): mark dirty at 0 BP.
    if (GetMonData(&sEditorSession.draft, MON_DATA_SPECIES)
     != GetMonData(&sEditorSession.snapshot, MON_DATA_SPECIES))
    {
        stateDirty = TRUE;
    }

    // --- Part B: Moves & PP Bonus diff (HPT4) ---
    for (i = 0; i < MAX_MON_MOVES; i++)
    {
        origMoves[i] = (u16)GetMonData(&sEditorSession.snapshot, MON_DATA_MOVE1 + i);
        origBonus[i] = GetSlotPpBonus(&sEditorSession.snapshot, (u8)i);
        curMoves[i] = (u16)GetMonData(&sEditorSession.draft, MON_DATA_MOVE1 + i);
        curBonus[i] = GetSlotPpBonus(&sEditorSession.draft, (u8)i);
        if (origMoves[i] != curMoves[i] || origBonus[i] != curBonus[i])
            moveDirty = TRUE;
    }

    if (moveDirty)
    {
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
                moveRaw += CustomEconomy_ScaleTrainingBpForSpecies(prices->moveTeachPerSlotBp, monSpecies);
#if CUSTOM_BALANCE
            if (!CustomBalance_IsChampionsModeActive() && curBonus[i] > baseBonus)
                moveRaw += CustomEconomy_ScaleTrainingBpForSpecies(prices->movePpMaxPerSlotBp, monSpecies);
#else
            if (curBonus[i] > baseBonus)
                moveRaw += CustomEconomy_ScaleTrainingBpForSpecies(prices->movePpMaxPerSlotBp, monSpecies);
#endif
        }
    }

    if (stateRaw > 9999u)
        stateRaw = 9999u;
    if (moveRaw > 9999u)
        moveRaw = 9999u;

    outDiff->stateRawBp = (u16)stateRaw;
    outDiff->moveRawBp = (u16)moveRaw;
    outDiff->stateEffBp = CustomEconomy_GetEffectiveBpCost(CUSTOM_ECON_CAT_STATE_EDIT, outDiff->stateRawBp);
    outDiff->moveEffBp = CustomEconomy_GetEffectiveBpCost(CUSTOM_ECON_CAT_MOVE_EDIT, outDiff->moveRawBp);

    {
        u32 sumRaw = (u32)outDiff->stateRawBp + (u32)outDiff->moveRawBp;
        u32 sumEff = (u32)outDiff->stateEffBp + (u32)outDiff->moveEffBp;
        outDiff->totalRawBp = (sumRaw > 9999u) ? 9999u : (u16)sumRaw;
        outDiff->totalEffBp = (sumEff > 9999u) ? 9999u : (u16)sumEff;
    }

    outDiff->stateDirty = stateDirty ? TRUE : FALSE;
    outDiff->moveDirty = moveDirty ? TRUE : FALSE;
    outDiff->anyDirty = (stateDirty || moveDirty) ? TRUE : FALSE;

    if (outDiff->stateDirty)
        outDiff->dirtyScopeMask |= CUSTOM_EDITOR_DIRTY_STATE;
    if (outDiff->moveDirty)
        outDiff->dirtyScopeMask |= CUSTOM_EDITOR_DIRTY_MOVE;
}

bool32 CustomEditorSession_IsDirty(void)
{
    struct CustomEditorDiffSummary diff;

    CustomEditorSession_ComputeDiff(&diff);
    return diff.anyDirty != FALSE;
}

u16 CustomEditorSession_ComputeTotalPendingBp(void)
{
    struct CustomEditorDiffSummary diff;

    CustomEditorSession_ComputeDiff(&diff);
    return diff.totalEffBp;
}

bool32 CustomEditorSession_TryCommit(u16 *outPaidBp, u16 *outShortfallBp)
{
    struct CustomEditorDiffSummary diff;
    u16 playerBp;
    u16 paidState = 0;
    u16 paidMove = 0;

    if (outPaidBp != NULL)
        *outPaidBp = 0;
    if (outShortfallBp != NULL)
        *outShortfallBp = 0;

    if (!sEditorSession.active)
        return FALSE;

    CustomEditorSession_ComputeDiff(&diff);
    if (!diff.anyDirty)
        return TRUE;

    // Pre-validate combined effective BP before touching either category or backing storage.
    playerBp = CustomEconomy_GetBp();
    if (diff.totalEffBp > playerBp)
    {
        if (outShortfallBp != NULL)
            *outShortfallBp = (u16)(diff.totalEffBp - playerBp);
        return FALSE;
    }

    // Deduct status and move categories independently so per-category free flags remain exact.
    if (diff.stateRawBp > 0
     && !CustomEconomy_TrySpendBp(CUSTOM_ECON_CAT_STATE_EDIT, diff.stateRawBp, &paidState))
    {
        if (outShortfallBp != NULL)
            *outShortfallBp = (diff.totalEffBp > playerBp) ? (u16)(diff.totalEffBp - playerBp) : 1u;
        return FALSE;
    }

    if (diff.moveRawBp > 0
     && !CustomEconomy_TrySpendBp(CUSTOM_ECON_CAT_MOVE_EDIT, diff.moveRawBp, &paidMove))
    {
        // Defensive rollback if second spend unexpectedly failed.
        if (paidState > 0)
            CustomEconomy_AddBp(paidState);
        if (outShortfallBp != NULL)
            *outShortfallBp = (diff.totalEffBp > playerBp) ? (u16)(diff.totalEffBp - playerBp) : 1u;
        return FALSE;
    }

    // Persist combined status + move changes once and advance session snapshot.
    CalculateMonStats(&sEditorSession.draft);
    WriteBackingSlot(sEditorSession.sourceKind, sEditorSession.sourceBoxId, sEditorSession.sourceSlot, &sEditorSession.draft);
    sEditorSession.snapshot = sEditorSession.draft;
    // Mark shared batched Auto-Save dirty; Flash write defers until outer session/Home boundary.
    CustomSave_MarkAutosaveDirty();
    if (outPaidBp != NULL)
        *outPaidBp = (u16)(paidState + paidMove);
#if CUSTOM_QUEST
    if (diff.stateDirty)
        CustomQuest_IncrementCounter(CUSTOM_QUEST_CTR_STATE_COMMITS, 1);
    if (diff.moveDirty)
        CustomQuest_IncrementCounter(CUSTOM_QUEST_CTR_MOVE_COMMITS, 1);
    CustomQuest_EvaluateAndNotify();
#endif
    return TRUE;
}

void CustomEditorSession_Discard(void)
{
    if (!sEditorSession.active)
        return;

    sEditorSession.draft = sEditorSession.snapshot;
}

void CustomEditorSession_FormatShortfallToast(u8 *dst, u32 dstSize, u16 shortfall)
{
    static const char sPrefix[] = "BP不足: あと ";
    static const char sSuffix[] = " BP必要";
    char numBuf[8];
    u32 numLen = 0;
    u32 pos = 0;
    u32 i;
    u16 n = shortfall;

    if (dst == NULL || dstSize == 0)
        return;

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

    for (i = 0; sPrefix[i] != '\0' && pos + 1u < dstSize; i++)
        dst[pos++] = (u8)sPrefix[i];
    for (i = 0; i < numLen && pos + 1u < dstSize; i++)
        dst[pos++] = (u8)numBuf[i];
    for (i = 0; sSuffix[i] != '\0' && pos + 1u < dstSize; i++)
        dst[pos++] = (u8)sSuffix[i];
    dst[pos] = 0;
}

bool32 CustomEditorSession_NeedsAutosave(void)
{
    return CustomSave_IsAutosaveDirty();
}

bool32 CustomEditorSession_NeedsCommitAutosave(void)
{
    // Mid-session commits defer to batched exit / Home return Auto-Save.
    return FALSE;
}

void CustomEditorSession_ClearAutosaveFlags(void)
{
    CustomSave_ClearAutosaveDirty();
}

#endif // CUSTOM_MGBA_EXT && (CUSTOM_STATE_EDITOR || CUSTOM_MOVE_EDITOR)

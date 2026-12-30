#include "global.h"
#include "item.h"
#include "mail.h"
#include "main.h"
#include "overworld.h"
#include "pokedex.h"
#include "pokemon.h"
#include "pokemon_storage_system.h"
#include "script.h"
#include "sound.h"
#include "task.h"
#include "constants/characters.h"
#include "constants/items.h"
#include "constants/pokemon.h"
#include "constants/songs.h"
#include "constants/species.h"
#include "custom/battle_teams.h"
#if CUSTOM_BALANCE
#include "custom/balance.h"
#endif
#include "custom/box_ui.h"
#include "custom/colosseum.h"
#include "custom/colosseum_ui.h"
#include "custom/mgba_ext.h"
#include "custom/move_editor_ui.h"
#include "custom/pokedex_ui.h"
#include "custom/poketopia_home.h"
#include "custom/save_data.h"
#include "custom/species_rank.h"
#include "custom/state_editor_ui.h"
#if CUSTOM_SUMMARY_HD_UI
#include "custom/summary_ui.h"
#endif

#if CUSTOM_BOX_HD_UI && CUSTOM_MGBA_EXT

#define BOX_FILTER_TYPE_COUNT 19u
#define BOX_SORT_FILTER_ROWS  5u

static EWRAM_DATA struct CustomBoxUiState sBoxUi = {0};
#if CUSTOM_SUMMARY_HD_UI
static EWRAM_DATA struct Pokemon sBoxSummaryMon = {0};
#endif

/*
 * Real Pokemon types in canonical UI cycle order (skipping TYPE_MYSTERY = 10).
 * Index 0 is TYPE_NONE ("All types").
 */
static const u8 sBoxFilterTypes[BOX_FILTER_TYPE_COUNT] =
{
    TYPE_NONE,
    TYPE_NORMAL,
    TYPE_FIRE,
    TYPE_WATER,
    TYPE_GRASS,
    TYPE_ELECTRIC,
    TYPE_ICE,
    TYPE_FIGHTING,
    TYPE_POISON,
    TYPE_GROUND,
    TYPE_FLYING,
    TYPE_PSYCHIC,
    TYPE_BUG,
    TYPE_ROCK,
    TYPE_GHOST,
    TYPE_DRAGON,
    TYPE_DARK,
    TYPE_STEEL,
    TYPE_FAIRY,
};

static void CopyUtf8(u8 *dst, const char *src, u32 maxBytes)
{
    u32 i;

    if (dst == NULL || maxBytes == 0)
        return;
    if (src == NULL)
    {
        dst[0] = 0;
        return;
    }

    for (i = 0; i + 1u < maxBytes && src[i] != '\0'; i++)
        dst[i] = (u8)src[i];
    dst[i] = 0;
}

static void SetStatus(enum CustomMgbaBoxStatusCode code, const char *utf8)
{
    sBoxUi.statusCode = (u8)code;
    CopyUtf8(sBoxUi.statusUtf8, utf8, sizeof(sBoxUi.statusUtf8));
}

static void ClearStatus(void)
{
    sBoxUi.statusCode = CUSTOM_BOX_STATUS_NONE;
    sBoxUi.statusUtf8[0] = 0;
}

/*
 * Decodes a GBA-encoded PC Box name into compact UTF-8 ASCII, falling back to
 * "BOX <N>" when empty or non-ASCII only.
 */
static void CopyBoxNameUtf8(u8 boxId, u8 *dst, u32 maxBytes)
{
    const u8 *raw;
    u32 i;
    u32 out = 0;

    if (dst == NULL || maxBytes == 0)
        return;

    raw = (gPokemonStoragePtr != NULL && boxId < TOTAL_BOXES_COUNT)
        ? GetBoxNamePtr(boxId)
        : NULL;

    if (raw != NULL)
    {
        for (i = 0; i < BOX_NAME_LENGTH && out + 1u < maxBytes; i++)
        {
            u8 ch = raw[i];
            char ascii = 0;

            if (ch == EOS)
                break;
            if (ch >= CHAR_A && ch <= CHAR_Z)
                ascii = (char)('A' + (ch - CHAR_A));
            else if (ch >= CHAR_a && ch <= CHAR_z)
                ascii = (char)('a' + (ch - CHAR_a));
            else if (ch >= CHAR_0 && ch <= CHAR_9)
                ascii = (char)('0' + (ch - CHAR_0));
            else if (ch == CHAR_SPACE)
                ascii = ' ';
            else if (ch == CHAR_HYPHEN)
                ascii = '-';
            else if (ch == CHAR_PERIOD)
                ascii = '.';

            if (ascii != 0)
                dst[out++] = (u8)ascii;
        }
    }

    if (out > 0)
    {
        dst[out] = 0;
        return;
    }

    /* Deterministic fallback "BOX 1" .. "BOX 14". */
    {
        u8 num = (u8)(boxId + 1u);
        u32 idx = 0;
        dst[idx++] = 'B';
        dst[idx++] = 'O';
        dst[idx++] = 'X';
        dst[idx++] = ' ';
        if (num >= 10u && idx + 2u < maxBytes)
            dst[idx++] = (u8)('0' + (num / 10u));
        if (idx + 1u < maxBytes)
            dst[idx++] = (u8)('0' + (num % 10u));
        dst[idx] = 0;
    }
}

static bool32 IsPartySlotOccupied(u8 slot)
{
    u16 species;

    if (slot >= PARTY_SIZE)
        return FALSE;
    species = GetMonData(&gParties[B_TRAINER_PLAYER][slot], MON_DATA_SPECIES);
    return (species != SPECIES_NONE && species < NUM_SPECIES);
}

static bool32 IsBoxSlotOccupied(u8 boxId, u8 boxPos)
{
    u16 species;

    if (gPokemonStoragePtr == NULL || boxId >= TOTAL_BOXES_COUNT || boxPos >= IN_BOX_COUNT)
        return FALSE;
    species = GetBoxMonData(&gPokemonStoragePtr->boxes[boxId][boxPos], MON_DATA_SPECIES);
    return (species != SPECIES_NONE && species < NUM_SPECIES);
}

static bool32 IsCurrentSlotOccupied(void)
{
    if (sBoxUi.pane == CUSTOM_BOX_PANE_PARTY)
        return IsPartySlotOccupied(sBoxUi.partyCursor);
    return IsBoxSlotOccupied(sBoxUi.boxId, sBoxUi.boxCursor);
}

static u8 CountAlivePartyExcept(u8 skipSlot)
{
    u32 i;
    u8 alive = 0;

    for (i = 0; i < PARTY_SIZE; i++)
    {
        struct Pokemon *mon;
        u16 species;

        if (i == skipSlot)
            continue;
        mon = &gParties[B_TRAINER_PLAYER][i];
        species = GetMonData(mon, MON_DATA_SPECIES);
        if (species == SPECIES_NONE || species >= NUM_SPECIES)
            continue;
        if (GetMonData(mon, MON_DATA_IS_EGG))
            continue;
        if (GetMonData(mon, MON_DATA_HP) > 0)
            alive++;
    }

    return alive;
}

static bool32 IsSpecialSpecies(u16 species)
{
    const struct SpeciesInfo *info;

    if (species == SPECIES_NONE || species >= NUM_SPECIES)
        return FALSE;
    info = &gSpeciesInfo[species];
    return info->isRestrictedLegendary
        || info->isSubLegendary
        || info->isMythical
        || info->isUltraBeast
        || info->isParadox;
}

/*
 * Returns the effective Base Stat Total for species (respecting Balance Mode
 * stat overrides), or 0 for SPECIES_NONE / out-of-range IDs.
 */
static u16 ComputeSpeciesBst(u16 species)
{
    // Reject sentinel and out-of-range species IDs before delegating.
    if (species == SPECIES_NONE || species >= NUM_SPECIES)
        return 0u;
    return (u16)GetSpeciesBaseStatTotal((enum Species)species);
}

static u8 GetActiveFilterType(void)
{
    if (sBoxUi.filterTypeIdx >= BOX_FILTER_TYPE_COUNT)
        return TYPE_NONE;
    return sBoxFilterTypes[sBoxUi.filterTypeIdx];
}

/*
 * Evaluates whether a Party or Box slot matches the active Type, Attribute, and
 * Rank Tier filters.
 *
 * Params:
 *   species  - Species enum ID stored in the slot.
 *   heldItem - Held item ID (ITEM_NONE when empty).
 *   teraType - Effective Tera type enum ID.
 *   isShiny  - Non-zero if the Pokemon is shiny.
 *   isEgg    - Non-zero if the slot is an Egg.
 *   teamMask - Bitmask of Battle Teams (0..5) referencing this Box slot.
 * Returns:
 *   TRUE when the slot satisfies all active filters; FALSE for empty slots,
 *   Eggs while any filter is active, unranked species (cost 0) while a rank
 *   filter is active, or any filter mismatch.
 * Preconditions:
 *   sBoxUi holds the active filterTypeIdx, filterAttr, and filterRank values.
 * Postconditions:
 *   Does not mutate sBoxUi or storage state.
 */
static bool32 MatchesActiveFilter(u16 species, u16 heldItem, u8 teraType, u8 isShiny, u8 isEgg, u8 teamMask)
{
    u8 filterType = GetActiveFilterType();
    u8 filterAttr = sBoxUi.filterAttr;
    u8 type1;
    u8 type2;

    // Reject empty or out-of-range species IDs before indexing gSpeciesInfo.
    if (species == SPECIES_NONE || species >= NUM_SPECIES)
        return FALSE;
    // Match everything when Type, Attr, and Rank filters are all inactive.
    if (filterType == TYPE_NONE && filterAttr == CUSTOM_BOX_FILTER_ALL && sBoxUi.filterRank == 0u)
        return TRUE;
    // Exclude Eggs whenever any filter criterion is active.
    if (isEgg)
        return FALSE;

    // Check species base types against the active Type filter.
    type1 = GetSpeciesType(species, 0);
    type2 = GetSpeciesType(species, 1);

    if (filterType != TYPE_NONE && type1 != filterType && type2 != filterType)
        return FALSE;

    // Enforce Macro Rank Tier filter (0=ALL, 1..9=F..EX; cost 0 is unranked and rejected).
    if (sBoxUi.filterRank != 0u)
    {
        if (CustomSpeciesRank_GetCostQuarter(species) == 0u)
            return FALSE;
        if ((u8)CustomSpeciesRank_GetMacroTier(species) + 1u != sBoxUi.filterRank)
            return FALSE;
    }

    // Evaluate attribute filter criterion.
    switch (filterAttr)
    {
    case CUSTOM_BOX_FILTER_ALL:
        return TRUE;
    case CUSTOM_BOX_FILTER_TEAM:
        return (teamMask != 0);
    case CUSTOM_BOX_FILTER_ITEM:
        return (heldItem != ITEM_NONE);
    case CUSTOM_BOX_FILTER_SHINY:
        return (isShiny != 0);
    case CUSTOM_BOX_FILTER_TERA_CUSTOM:
        return (teraType != TYPE_NONE && teraType != type1 && teraType != type2);
    case CUSTOM_BOX_FILTER_SPECIAL:
        return IsSpecialSpecies(species);
    default:
        // Unknown attribute enum falls open to preserve forward compatibility.
        return TRUE;
    }
}

static bool32 CanReleaseFocusedSlot(const char **outReason)
{
    if (sBoxUi.pane == CUSTOM_BOX_PANE_PARTY)
    {
        struct Pokemon *mon;
        u16 species;
        u16 heldItem;

        if (!IsPartySlotOccupied(sBoxUi.partyCursor))
            return FALSE;
        mon = &gParties[B_TRAINER_PLAYER][sBoxUi.partyCursor];
        species = GetMonData(mon, MON_DATA_SPECIES);
        if (species == SPECIES_NONE || GetMonData(mon, MON_DATA_SANITY_IS_BAD_EGG))
            return FALSE;
        heldItem = GetMonData(mon, MON_DATA_HELD_ITEM);
        if (ItemIsMail(heldItem))
        {
            if (outReason != NULL)
                *outReason = "メール所持中は逃がせません";
            return FALSE;
        }
        if (CountAlivePartyExcept(sBoxUi.partyCursor) == 0)
        {
            if (outReason != NULL)
                *outReason = "最後の戦える手持ちは逃がせません";
            return FALSE;
        }
        return TRUE;
    }
    else
    {
        struct BoxPokemon *boxMon;
        u16 heldItem;

        if (!IsBoxSlotOccupied(sBoxUi.boxId, sBoxUi.boxCursor))
            return FALSE;
        boxMon = &gPokemonStoragePtr->boxes[sBoxUi.boxId][sBoxUi.boxCursor];
        if (GetBoxMonData(boxMon, MON_DATA_SANITY_IS_BAD_EGG))
            return FALSE;
        heldItem = GetBoxMonData(boxMon, MON_DATA_HELD_ITEM);
        if (ItemIsMail(heldItem))
        {
            if (outReason != NULL)
                *outReason = "メール所持中は逃がせません";
            return FALSE;
        }
        if (CustomBattleTeams_IsBoxSlotRegistered(sBoxUi.boxId, sBoxUi.boxCursor))
        {
            if (outReason != NULL)
                *outReason = "バトルチーム登録中は逃がせません";
            return FALSE;
        }
        return TRUE;
    }
}

/* =========================================================================
 * Move / Swap / Quick Transfer / Sort / Release Mutations
 * ========================================================================= */

static void CancelHolding(bool32 showToast)
{
    sBoxUi.holdingActive = FALSE;
    sBoxUi.holdingPane = CUSTOM_BOX_PANE_BOX;
    sBoxUi.holdingBoxId = CUSTOM_BOX_SLOT_NONE;
    sBoxUi.holdingSlot = CUSTOM_BOX_SLOT_NONE;
    if (showToast)
        SetStatus(CUSTOM_BOX_STATUS_NONE, "持ち上げをキャンセルしました");
}

static bool32 StartHoldingCurrent(void)
{
    if (!IsCurrentSlotOccupied())
    {
        PlaySE(SE_BOO);
        return FALSE;
    }

    sBoxUi.holdingActive = TRUE;
    sBoxUi.holdingPane = sBoxUi.pane;
    sBoxUi.holdingBoxId = (sBoxUi.pane == CUSTOM_BOX_PANE_BOX) ? sBoxUi.boxId : CUSTOM_BOX_SLOT_NONE;
    sBoxUi.holdingSlot = (sBoxUi.pane == CUSTOM_BOX_PANE_BOX) ? sBoxUi.boxCursor : sBoxUi.partyCursor;
    SetStatus(CUSTOM_BOX_STATUS_OK, "ポケモンを持ち上げました");
    PlaySE(SE_SELECT);
    return TRUE;
}

static bool32 CommitMoveOrSwapToCurrent(void)
{
    u8 srcPane = sBoxUi.holdingPane;
    u8 srcBox = sBoxUi.holdingBoxId;
    u8 srcSlot = sBoxUi.holdingSlot;
    u8 dstPane = sBoxUi.pane;
    u8 dstBox = (dstPane == CUSTOM_BOX_PANE_BOX) ? sBoxUi.boxId : CUSTOM_BOX_SLOT_NONE;
    u8 dstSlot = (dstPane == CUSTOM_BOX_PANE_BOX) ? sBoxUi.boxCursor : sBoxUi.partyCursor;

    /* Placing back onto the exact source slot cancels silently. */
    if (srcPane == dstPane && srcBox == dstBox && srcSlot == dstSlot)
    {
        CancelHolding(FALSE);
        PlaySE(SE_SELECT);
        return TRUE;
    }

    if (srcPane == CUSTOM_BOX_PANE_BOX && dstPane == CUSTOM_BOX_PANE_BOX)
    {
        struct BoxPokemon tmp;

        if (gPokemonStoragePtr == NULL || srcBox >= TOTAL_BOXES_COUNT || dstBox >= TOTAL_BOXES_COUNT
         || srcSlot >= IN_BOX_COUNT || dstSlot >= IN_BOX_COUNT)
        {
            CancelHolding(FALSE);
            return FALSE;
        }

        tmp = gPokemonStoragePtr->boxes[srcBox][srcSlot];
        gPokemonStoragePtr->boxes[srcBox][srcSlot] = gPokemonStoragePtr->boxes[dstBox][dstSlot];
        gPokemonStoragePtr->boxes[dstBox][dstSlot] = tmp;
        CustomBattleTeams_OnBoxSlotsSwapped(srcBox, srcSlot, dstBox, dstSlot);

        CancelHolding(FALSE);
        SetStatus(CUSTOM_BOX_STATUS_OK,
            IsBoxSlotOccupied(srcBox, srcSlot) ? "位置を入れ替えました" : "ボックスへ移動しました");
        PlaySE(SE_BALL_BOUNCE_1);
        return TRUE;
    }

    if (srcPane == CUSTOM_BOX_PANE_PARTY && dstPane == CUSTOM_BOX_PANE_PARTY)
    {
        u8 partyCount = CalculatePlayerPartyCount();
        struct Pokemon tmp;

        if (srcSlot >= partyCount || partyCount == 0)
        {
            CancelHolding(FALSE);
            return FALSE;
        }
        /* Clamp destination to last occupied slot so party stays contiguous. */
        if (dstSlot >= partyCount)
            dstSlot = (u8)(partyCount - 1u);
        if (srcSlot == dstSlot)
        {
            CancelHolding(FALSE);
            PlaySE(SE_SELECT);
            return TRUE;
        }

        tmp = gParties[B_TRAINER_PLAYER][srcSlot];
        gParties[B_TRAINER_PLAYER][srcSlot] = gParties[B_TRAINER_PLAYER][dstSlot];
        gParties[B_TRAINER_PLAYER][dstSlot] = tmp;
        CalculatePlayerPartyCount();

        CancelHolding(FALSE);
        SetStatus(CUSTOM_BOX_STATUS_OK, "位置を入れ替えました");
        PlaySE(SE_BALL_BOUNCE_1);
        return TRUE;
    }

    if (srcPane == CUSTOM_BOX_PANE_PARTY && dstPane == CUSTOM_BOX_PANE_BOX)
    {
        struct Pokemon partyMon;

        if (!IsPartySlotOccupied(srcSlot) || gPokemonStoragePtr == NULL)
        {
            CancelHolding(FALSE);
            return FALSE;
        }

        if (!IsBoxSlotOccupied(dstBox, dstSlot))
        {
            /* Deposit Party -> empty Box slot: guard last alive non-egg mon. */
            if (CountAlivePartyExcept(srcSlot) == 0)
            {
                PlaySE(SE_BOO);
                SetStatus(CUSTOM_BOX_STATUS_ERR, "最後の戦える手持ちは外せません");
                return FALSE;
            }
            partyMon = gParties[B_TRAINER_PLAYER][srcSlot];
            HealPokemon(&partyMon);
            SetBoxMonAt(dstBox, dstSlot, &partyMon.box);
            ZeroMonData(&gParties[B_TRAINER_PLAYER][srcSlot]);
            CompactPartySlots();
            CalculatePlayerPartyCount();

            CancelHolding(FALSE);
            SetStatus(CUSTOM_BOX_STATUS_OK, "ボックスへ移動しました");
            PlaySE(SE_BALL_BOUNCE_1);
            return TRUE;
        }
        else
        {
            /* Swap Party <-> occupied Box slot. */
            struct Pokemon boxAsMon;
            bool32 clearedTeam;

            BoxMonToMon(&gPokemonStoragePtr->boxes[dstBox][dstSlot], &boxAsMon);
            if ((GetMonData(&boxAsMon, MON_DATA_IS_EGG) || GetMonData(&boxAsMon, MON_DATA_HP) == 0)
             && CountAlivePartyExcept(srcSlot) == 0)
            {
                PlaySE(SE_BOO);
                SetStatus(CUSTOM_BOX_STATUS_ERR, "最後の戦える手持ちは外せません");
                return FALSE;
            }

            partyMon = gParties[B_TRAINER_PLAYER][srcSlot];
            HealPokemon(&partyMon);
            gParties[B_TRAINER_PLAYER][srcSlot] = boxAsMon;
            SetBoxMonAt(dstBox, dstSlot, &partyMon.box);
            clearedTeam = CustomBattleTeams_ClearBoxSlotReferences(dstBox, dstSlot);
            CalculatePlayerPartyCount();

            CancelHolding(FALSE);
            CustomSave_MarkAutosaveDirty();
            SetStatus(CUSTOM_BOX_STATUS_OK,
                clearedTeam ? "手持ちと入替（チーム解除）" : "位置を入れ替えました");
            PlaySE(SE_BALL_BOUNCE_1);
            return TRUE;
        }
    }

    /* srcPane == CUSTOM_BOX_PANE_BOX && dstPane == CUSTOM_BOX_PANE_PARTY */
    {
        u8 partyCount = CalculatePlayerPartyCount();
        struct Pokemon boxAsMon;
        bool32 clearedTeam;

        if (!IsBoxSlotOccupied(srcBox, srcSlot) || gPokemonStoragePtr == NULL)
        {
            CancelHolding(FALSE);
            return FALSE;
        }

        BoxMonToMon(&gPokemonStoragePtr->boxes[srcBox][srcSlot], &boxAsMon);
        if (!IsPartySlotOccupied(dstSlot))
        {
            if (partyCount >= PARTY_SIZE)
            {
                PlaySE(SE_BOO);
                SetStatus(CUSTOM_BOX_STATUS_ERR, "手持ちがいっぱいです");
                return FALSE;
            }
            gParties[B_TRAINER_PLAYER][partyCount] = boxAsMon;
            ZeroBoxMonAt(srcBox, srcSlot);
            clearedTeam = CustomBattleTeams_ClearBoxSlotReferences(srcBox, srcSlot);
            CalculatePlayerPartyCount();

            CancelHolding(FALSE);
            CustomSave_MarkAutosaveDirty();
            SetStatus(CUSTOM_BOX_STATUS_OK,
                clearedTeam ? "手持ちへ移動（チーム解除）" : "手持ちへ移動しました");
            PlaySE(SE_BALL_BOUNCE_1);
            return TRUE;
        }
        else
        {
            struct Pokemon partyMon;

            if ((GetMonData(&boxAsMon, MON_DATA_IS_EGG) || GetMonData(&boxAsMon, MON_DATA_HP) == 0)
             && CountAlivePartyExcept(dstSlot) == 0)
            {
                PlaySE(SE_BOO);
                SetStatus(CUSTOM_BOX_STATUS_ERR, "最後の戦える手持ちは外せません");
                return FALSE;
            }

            partyMon = gParties[B_TRAINER_PLAYER][dstSlot];
            HealPokemon(&partyMon);
            gParties[B_TRAINER_PLAYER][dstSlot] = boxAsMon;
            SetBoxMonAt(srcBox, srcSlot, &partyMon.box);
            clearedTeam = CustomBattleTeams_ClearBoxSlotReferences(srcBox, srcSlot);
            CalculatePlayerPartyCount();

            CancelHolding(FALSE);
            CustomSave_MarkAutosaveDirty();
            SetStatus(CUSTOM_BOX_STATUS_OK,
                clearedTeam ? "手持ちと入替（チーム解除）" : "位置を入れ替えました");
            PlaySE(SE_BALL_BOUNCE_1);
            return TRUE;
        }
    }
}

static bool32 ExecuteQuickTransfer(void)
{
    if (!IsCurrentSlotOccupied())
    {
        PlaySE(SE_BOO);
        return FALSE;
    }

    if (sBoxUi.pane == CUSTOM_BOX_PANE_PARTY)
    {
        s16 freeSpot;
        struct Pokemon partyMon;

        if (CountAlivePartyExcept(sBoxUi.partyCursor) == 0)
        {
            PlaySE(SE_BOO);
            SetStatus(CUSTOM_BOX_STATUS_ERR, "最後の戦える手持ちは外せません");
            return FALSE;
        }

        freeSpot = GetFirstFreeBoxSpot(sBoxUi.boxId);
        if (freeSpot < 0 || freeSpot >= IN_BOX_COUNT)
        {
            PlaySE(SE_BOO);
            SetStatus(CUSTOM_BOX_STATUS_ERR, "このボックスに空きがありません");
            return FALSE;
        }

        partyMon = gParties[B_TRAINER_PLAYER][sBoxUi.partyCursor];
        HealPokemon(&partyMon);
        SetBoxMonAt(sBoxUi.boxId, (u8)freeSpot, &partyMon.box);
        ZeroMonData(&gParties[B_TRAINER_PLAYER][sBoxUi.partyCursor]);
        CompactPartySlots();
        CalculatePlayerPartyCount();

        CustomSave_MarkAutosaveDirty();
        SetStatus(CUSTOM_BOX_STATUS_OK, "ボックスへ移動しました");
        PlaySE(SE_BALL_BOUNCE_1);
        return TRUE;
    }
    else
    {
        u8 partyCount = CalculatePlayerPartyCount();
        struct Pokemon boxAsMon;
        bool32 clearedTeam;

        if (partyCount >= PARTY_SIZE)
        {
            PlaySE(SE_BOO);
            SetStatus(CUSTOM_BOX_STATUS_ERR, "手持ちがいっぱいです");
            return FALSE;
        }

        BoxMonToMon(&gPokemonStoragePtr->boxes[sBoxUi.boxId][sBoxUi.boxCursor], &boxAsMon);
        gParties[B_TRAINER_PLAYER][partyCount] = boxAsMon;
        ZeroBoxMonAt(sBoxUi.boxId, sBoxUi.boxCursor);
        clearedTeam = CustomBattleTeams_ClearBoxSlotReferences(sBoxUi.boxId, sBoxUi.boxCursor);
        CalculatePlayerPartyCount();

        CustomSave_MarkAutosaveDirty();
        SetStatus(CUSTOM_BOX_STATUS_OK,
            clearedTeam ? "手持ちへ移動（チーム解除）" : "手持ちへ移動しました");
        PlaySE(SE_BALL_BOUNCE_1);
        return TRUE;
    }
}

struct BoxSortKey
{
    u8 empty;
    u8 isEgg;
    u8 level;
    u8 type1;
    u8 type2;
    u8 isShiny;
    u8 inTeam;
    u8 costQuarter;
    u16 natDex;
    u16 bst;
};

/*
 * Extracts a stack-local sort key for one PC Box slot so insertion sorting
 * avoids repeated decryption or ROM lookups during comparisons.
 *
 * Params:
 *   boxId  - PC Box index [0..TOTAL_BOXES_COUNT-1].
 *   pos    - Slot index [0..IN_BOX_COUNT-1].
 *   outKey - Output key buffer (fully zero-initialized before populating).
 * Returns:
 *   None. Sets outKey->empty = 1 when the slot is unoccupied or out of bounds.
 * Preconditions:
 *   outKey != NULL; gPokemonStoragePtr initialized for occupied reads.
 * Postconditions:
 *   Does not mutate box storage. costQuarter holds quarter-point rank cost (0 if unranked).
 */
static void BuildBoxSortKey(u8 boxId, u8 pos, struct BoxSortKey *outKey)
{
    struct BoxPokemon *boxMon;
    u16 species;

    memset(outKey, 0, sizeof(*outKey));
    // Mark empty or out-of-range slots so they always sink to the back.
    if (!IsBoxSlotOccupied(boxId, pos))
    {
        outKey->empty = 1;
        return;
    }

    // Populate cached attributes and relative-rank cost for comparison.
    boxMon = &gPokemonStoragePtr->boxes[boxId][pos];
    species = GetBoxMonData(boxMon, MON_DATA_SPECIES);
    outKey->isEgg = GetBoxMonData(boxMon, MON_DATA_IS_EGG) ? 1u : 0u;
    outKey->natDex = SpeciesToNationalPokedexNum(species);
    outKey->level = GetLevelFromBoxMonExp(boxMon);
    outKey->type1 = GetSpeciesType(species, 0);
    outKey->type2 = GetSpeciesType(species, 1);
    outKey->bst = ComputeSpeciesBst(species);
    outKey->isShiny = GetBoxMonData(boxMon, MON_DATA_IS_SHINY) ? 1u : 0u;
    outKey->inTeam = CustomBattleTeams_IsBoxSlotRegistered(boxId, pos) ? 1u : 0u;
    outKey->costQuarter = CustomSpeciesRank_GetCostQuarter(species);
}

/*
 * Defines strict weak ordering between two PC Box sort keys for the selected mode.
 * Empty slots always sort last, Eggs sort after hatched Pokemon, and ties break
 * by National Dex number ascending.
 *
 * Params:
 *   a        - Left-hand sort key.
 *   b        - Right-hand sort key.
 *   sortMode - enum CustomMgbaBoxSortMode selector (0..6).
 * Returns:
 *   -1 if a precedes b, 1 if b precedes a, or 0 when equivalent.
 * Preconditions:
 *   a != NULL && b != NULL, both produced by BuildBoxSortKey().
 * Postconditions:
 *   Pure comparator; does not mutate keys or global state.
 */
static s32 CompareBoxSortKeys(const struct BoxSortKey *a, const struct BoxSortKey *b, u8 sortMode)
{
    // Empty slots always sink to the back of the box.
    if (a->empty != b->empty)
        return (a->empty < b->empty) ? -1 : 1;
    if (a->empty)
        return 0;

    // Eggs sink after hatched Pokemon regardless of sort mode.
    if (a->isEgg != b->isEgg)
        return (a->isEgg < b->isEgg) ? -1 : 1;

    // Apply primary key ordering for the active sort mode.
    switch (sortMode)
    {
    case CUSTOM_BOX_SORT_LEVEL_DESC:
        if (a->level != b->level)
            return (a->level > b->level) ? -1 : 1;
        break;
    case CUSTOM_BOX_SORT_TYPE:
        if (a->type1 != b->type1)
            return (a->type1 < b->type1) ? -1 : 1;
        if (a->type2 != b->type2)
            return (a->type2 < b->type2) ? -1 : 1;
        break;
    case CUSTOM_BOX_SORT_BST_DESC:
        if (a->bst != b->bst)
            return (a->bst > b->bst) ? -1 : 1;
        break;
    case CUSTOM_BOX_SORT_SHINY_TEAM:
        if (a->isShiny != b->isShiny)
            return (a->isShiny > b->isShiny) ? -1 : 1;
        if (a->inTeam != b->inTeam)
            return (a->inTeam > b->inTeam) ? -1 : 1;
        break;
    case CUSTOM_BOX_SORT_COST_DESC:
        if (a->costQuarter != b->costQuarter)
            return (a->costQuarter > b->costQuarter) ? -1 : 1;
        break;
    case CUSTOM_BOX_SORT_COST_ASC:
        if (a->costQuarter != b->costQuarter)
            return (a->costQuarter < b->costQuarter) ? -1 : 1;
        break;
    case CUSTOM_BOX_SORT_DEX_ASC:
    default:
        break;
    }

    // Break ties deterministically by National Dex ascending.
    if (a->natDex != b->natDex)
        return (a->natDex < b->natDex) ? -1 : 1;
    return 0;
}

static void SortActiveBoxInPlace(void)
{
    struct BoxSortKey keys[IN_BOX_COUNT];
    u8 order[IN_BOX_COUNT];
    u8 oldToNew[IN_BOX_COUNT];
    u8 visited[IN_BOX_COUNT];
    u32 i;
    u32 j;

    if (gPokemonStoragePtr == NULL || sBoxUi.boxId >= TOTAL_BOXES_COUNT)
        return;

    for (i = 0; i < IN_BOX_COUNT; i++)
    {
        order[i] = (u8)i;
        BuildBoxSortKey(sBoxUi.boxId, (u8)i, &keys[i]);
    }

    /* Stable insertion sort over 30 slots (deterministic, zero heap). */
    for (i = 1; i < IN_BOX_COUNT; i++)
    {
        u8 curIdx = order[i];
        j = i;
        while (j > 0 && CompareBoxSortKeys(&keys[curIdx], &keys[order[j - 1u]], sBoxUi.sortMode) < 0)
        {
            order[j] = order[j - 1u];
            j--;
        }
        order[j] = curIdx;
    }

    for (i = 0; i < IN_BOX_COUNT; i++)
    {
        oldToNew[order[i]] = (u8)i;
        visited[i] = 0;
    }

    /* In-place cycle permutation using a single 80-byte BoxPokemon temp. */
    for (i = 0; i < IN_BOX_COUNT; i++)
    {
        struct BoxPokemon saved;
        u32 cur;
        u32 next;

        if (visited[i] || order[i] == i)
        {
            visited[i] = 1;
            continue;
        }

        saved = gPokemonStoragePtr->boxes[sBoxUi.boxId][i];
        cur = i;
        while (TRUE)
        {
            visited[cur] = 1;
            next = order[cur];
            if (next == i)
            {
                gPokemonStoragePtr->boxes[sBoxUi.boxId][cur] = saved;
                break;
            }
            gPokemonStoragePtr->boxes[sBoxUi.boxId][cur] = gPokemonStoragePtr->boxes[sBoxUi.boxId][next];
            cur = next;
        }
    }

    /* Keep all 6 persistent Battle Teams pointing at their moved Pokemon. */
    CustomBattleTeams_OnBoxPermuted(sBoxUi.boxId, oldToNew);
    SetStatus(CUSTOM_BOX_STATUS_OK, "ボックスを並び替えました");
    PlaySE(SE_SELECT);
}

static bool32 ExecuteReleaseFocused(void)
{
    const char *reason = NULL;

    if (!CanReleaseFocusedSlot(&reason))
    {
        PlaySE(SE_BOO);
        SetStatus(CUSTOM_BOX_STATUS_ERR, reason != NULL ? reason : "このポケモンは逃がせません");
        return FALSE;
    }

    if (sBoxUi.pane == CUSTOM_BOX_PANE_PARTY)
    {
        ZeroMonData(&gParties[B_TRAINER_PLAYER][sBoxUi.partyCursor]);
        CompactPartySlots();
        CalculatePlayerPartyCount();
    }
    else
    {
        ZeroBoxMonAt(sBoxUi.boxId, sBoxUi.boxCursor);
        CustomBattleTeams_ClearBoxSlotReferences(sBoxUi.boxId, sBoxUi.boxCursor);
    }

    CustomSave_MarkAutosaveDirty();
    SetStatus(CUSTOM_BOX_STATUS_OK, "ポケモンを逃がしました");
    PlaySE(SE_FLEE);
    return TRUE;
}

/* =========================================================================
 * Embedded HPT3 / HPT4 Training Launchers
 * ========================================================================= */

static bool32 TryLaunchEmbeddedStatusEditor(u16 rawVkeys)
{
    bool32 ok;

    if (sBoxUi.pane == CUSTOM_BOX_PANE_PARTY)
        ok = CustomStateEditorUi_InitForParty(sBoxUi.partyCursor);
    else
        ok = CustomStateEditorUi_InitForBox(sBoxUi.boxId, sBoxUi.boxCursor);

    if (!ok)
    {
        PlaySE(SE_BOO);
        SetStatus(CUSTOM_BOX_STATUS_ERR, "この枠は育成できません");
        CustomBoxUi_Publish();
        return FALSE;
    }

    sBoxUi.editingStatus = TRUE;
    sBoxUi.modalKind = CUSTOM_BOX_MODAL_NONE;
    sBoxUi.modalCursor = 0;
    CancelHolding(FALSE);
    CustomStateEditorUi_SyncInitialVkeys(rawVkeys);
    PlaySE(SE_SELECT);
    CustomStateEditorUi_Publish();
    return TRUE;
}

static bool32 TryLaunchEmbeddedMoveEditor(u16 rawVkeys)
{
    bool32 ok;

    if (sBoxUi.pane == CUSTOM_BOX_PANE_PARTY)
        ok = CustomMoveEditorUi_InitForParty(sBoxUi.partyCursor);
    else
        ok = CustomMoveEditorUi_InitForBox(sBoxUi.boxId, sBoxUi.boxCursor);

    if (!ok)
    {
        PlaySE(SE_BOO);
        SetStatus(CUSTOM_BOX_STATUS_ERR, "この枠は育成できません");
        CustomBoxUi_Publish();
        return FALSE;
    }

    sBoxUi.editingMoves = TRUE;
    sBoxUi.modalKind = CUSTOM_BOX_MODAL_NONE;
    sBoxUi.modalCursor = 0;
    CancelHolding(FALSE);
    CustomMoveEditorUi_SyncInitialVkeys(rawVkeys);
    PlaySE(SE_SELECT);
    CustomMoveEditorUi_Publish();
    return TRUE;
}

static bool32 TryLaunchEmbeddedItemEditor(u16 rawVkeys)
{
    bool32 ok;

    if (sBoxUi.pane == CUSTOM_BOX_PANE_PARTY)
        ok = CustomStateEditorUi_InitForPartyOnItems(sBoxUi.partyCursor);
    else
        ok = CustomStateEditorUi_InitForBoxOnItems(sBoxUi.boxId, sBoxUi.boxCursor);

    if (!ok)
    {
        PlaySE(SE_BOO);
        SetStatus(CUSTOM_BOX_STATUS_ERR, "この枠の持ち物は変更できません");
        CustomBoxUi_Publish();
        return FALSE;
    }

    sBoxUi.editingStatus = TRUE;
    sBoxUi.modalKind = CUSTOM_BOX_MODAL_NONE;
    sBoxUi.modalCursor = 0;
    CancelHolding(FALSE);
    CustomStateEditorUi_SyncInitialVkeys(rawVkeys);
    PlaySE(SE_SELECT);
    CustomStateEditorUi_Publish();
    return TRUE;
}

#if CUSTOM_SUMMARY_HD_UI
static bool32 TryOpenSummaryFromBox(u16 rawVkeys)
{
    if (sBoxUi.pane == CUSTOM_BOX_PANE_PARTY && sBoxUi.partyCursor < PARTY_SIZE)
    {
        struct Pokemon *mon = &gParties[B_TRAINER_PLAYER][sBoxUi.partyCursor];
        if (!GetMonData(mon, MON_DATA_SANITY_HAS_SPECIES) || GetMonData(mon, MON_DATA_IS_EGG))
            goto fail;
        sBoxSummaryMon = *mon;
    }
    else if (gPokemonStoragePtr != NULL && sBoxUi.boxId < TOTAL_BOXES_COUNT && sBoxUi.boxCursor < IN_BOX_COUNT)
    {
        struct BoxPokemon *bmon = &gPokemonStoragePtr->boxes[sBoxUi.boxId][sBoxUi.boxCursor];
        if (!GetBoxMonData(bmon, MON_DATA_SANITY_HAS_SPECIES) || GetBoxMonData(bmon, MON_DATA_IS_EGG))
            goto fail;
        BoxMonToMon(bmon, &sBoxSummaryMon);
    }
    else
    {
        goto fail;
    }

    if (!CustomSummaryUi_InitState(SUMMARY_MODE_LOCK_MOVES, &sBoxSummaryMon, 0, 0, NULL))
        goto fail;

    sBoxUi.viewingSummary = TRUE;
    sBoxUi.prevVkeys = rawVkeys;
    PlaySE(SE_SELECT);
    {
        struct CustomMgbaSummaryPacket sumPkt;
        CustomSummaryUi_BuildPacket(&sumPkt);
        CustomMgbaExt_PublishSummaryUi(&sumPkt);
    }
    return TRUE;

fail:
    PlaySE(SE_BOO);
    return FALSE;
}
#endif

/* =========================================================================
 * Pure State Machine & Packet Builder
 * ========================================================================= */

void CustomBoxUi_Init(u8 initialBoxId)
{
    u8 boxId = initialBoxId;

    if (!CustomSave_IsValid())
        CustomSave_InitDefaults();

    if (boxId >= TOTAL_BOXES_COUNT)
        boxId = StorageGetCurrentBox();
    if (boxId >= TOTAL_BOXES_COUNT)
        boxId = 0;

    memset(&sBoxUi, 0, sizeof(sBoxUi));
    sBoxUi.active = TRUE;
    sBoxUi.pane = CUSTOM_BOX_PANE_BOX;
    sBoxUi.boxId = boxId;
    sBoxUi.boxCursor = 0;
    sBoxUi.partyCursor = 0;
    sBoxUi.holdingBoxId = CUSTOM_BOX_SLOT_NONE;
    sBoxUi.holdingSlot = CUSTOM_BOX_SLOT_NONE;
}

void CustomBoxUi_SyncInitialVkeys(u16 vkeys)
{
    sBoxUi.prevVkeys = vkeys;
}

const struct CustomBoxUiState *CustomBoxUi_GetState(void)
{
    return &sBoxUi;
}

bool32 CustomBoxUi_IsEditingStatus(void)
{
    return sBoxUi.editingStatus != FALSE;
}

bool32 CustomBoxUi_IsEditingMoves(void)
{
    return sBoxUi.editingMoves != FALSE;
}

/* =========================================================================
 * Phase B.5 Auto-Party Assembly & Kanto 6 Recall (zero duplication, team-safe)
 * ========================================================================= */

struct AutoPartyPick
{
    bool8 isParty;
    u8 boxId;
    u8 slot;
    u16 species;
};

static bool32 IsSpeciesAlreadyPicked(const struct AutoPartyPick *picks, u8 count, u16 species)
{
    u8 i;
    for (i = 0; i < count; i++)
    {
        if (picks[i].species == species)
            return TRUE;
    }
    return FALSE;
}

static bool32 HasAnyKantoStarterInStorageOrParty(void)
{
    static const enum Species sKanto6[PARTY_SIZE] = {
        SPECIES_RAICHU, SPECIES_CHARIZARD, SPECIES_VENUSAUR,
        SPECIES_BLASTOISE, SPECIES_SNORLAX, SPECIES_LAPRAS
    };
    u32 k, i, b;

    for (k = 0; k < PARTY_SIZE; k++)
    {
        for (i = 0; i < PARTY_SIZE; i++)
        {
            if (IsPartySlotOccupied((u8)i)
             && !GetMonData(&gParties[B_TRAINER_PLAYER][i], MON_DATA_IS_EGG)
             && GetMonData(&gParties[B_TRAINER_PLAYER][i], MON_DATA_SPECIES) == sKanto6[k])
                return TRUE;
        }
        if (gPokemonStoragePtr != NULL)
        {
            for (b = 0; b < TOTAL_BOXES_COUNT; b++)
            {
                for (i = 0; i < IN_BOX_COUNT; i++)
                {
                    struct BoxPokemon *bm = &gPokemonStoragePtr->boxes[b][i];
                    if (!GetBoxMonData(bm, MON_DATA_IS_EGG)
                     && GetBoxMonData(bm, MON_DATA_SPECIES) == sKanto6[k])
                        return TRUE;
                }
            }
        }
    }
    return FALSE;
}

static bool32 FindKantoStarterLocation(enum Species target, struct AutoPartyPick *outPick)
{
    u32 i, b;

    for (i = 0; i < PARTY_SIZE; i++)
    {
        struct Pokemon *mon = &gParties[B_TRAINER_PLAYER][i];
        if (IsPartySlotOccupied((u8)i)
         && !GetMonData(mon, MON_DATA_IS_EGG)
         && GetMonData(mon, MON_DATA_SPECIES) == target)
        {
            outPick->isParty = TRUE;
            outPick->boxId = 0xFFu;
            outPick->slot = (u8)i;
            outPick->species = (u16)target;
            return TRUE;
        }
    }
    if (gPokemonStoragePtr != NULL)
    {
        for (b = 0; b < TOTAL_BOXES_COUNT; b++)
        {
            for (i = 0; i < IN_BOX_COUNT; i++)
            {
                struct BoxPokemon *bm = &gPokemonStoragePtr->boxes[b][i];
                if (!GetBoxMonData(bm, MON_DATA_IS_EGG)
                 && GetBoxMonData(bm, MON_DATA_SPECIES) == target)
                {
                    outPick->isParty = FALSE;
                    outPick->boxId = (u8)b;
                    outPick->slot = (u8)i;
                    outPick->species = (u16)target;
                    return TRUE;
                }
            }
        }
    }
    return FALSE;
}

static s32 ScoreAutoCandidate(enum CustomMgbaBoxAssistItem mode,
                              u16 species,
                              u8 level,
                              u16 heldItem,
                              bool32 inTeam,
                              u32 coveredTypeMask)
{
    u16 bst = ComputeSpeciesBst(species);

    if (mode == CUSTOM_BOX_ASSIST_AUTO_BALANCED)
    {
        u8 t1 = GetSpeciesType(species, 0);
        u8 t2 = GetSpeciesType(species, 1);
        s32 score = (s32)(bst / 4u) + ((heldItem != ITEM_NONE) ? 20 : 0);

        if (t1 < 32u && (coveredTypeMask & (1u << t1)) == 0)
            score += 120;
        if (t2 != t1 && t2 < 32u && (coveredTypeMask & (1u << t2)) == 0)
            score += 90;
        return score;
    }

    /* CUSTOM_BOX_ASSIST_AUTO_BST */
    return (s32)bst * 2 + (s32)level + ((heldItem != ITEM_NONE) ? 15 : 0) + (inTeam ? 10 : 0);
}

u8 CustomBoxUi_AutoBuildParty(enum CustomMgbaBoxAssistItem mode)
{
    static const enum Species sKanto6[PARTY_SIZE] = {
        SPECIES_RAICHU, SPECIES_CHARIZARD, SPECIES_VENUSAUR,
        SPECIES_BLASTOISE, SPECIES_SNORLAX, SPECIES_LAPRAS
    };
    struct AutoPartyPick picks[PARTY_SIZE];
    u8 picked = 0;
    u32 coveredTypes = 0;
    u32 i, j, b;

    memset(picks, 0, sizeof(picks));

    if (mode == CUSTOM_BOX_ASSIST_KANTO_RECALL)
    {
        for (i = 0; i < PARTY_SIZE; i++)
        {
            if (FindKantoStarterLocation(sKanto6[i], &picks[picked]))
                picked++;
        }
    }
    else
    {
        for (i = 0; i < PARTY_SIZE; i++)
        {
            bool32 found = FALSE;
            s32 bestScore = -1;
            struct AutoPartyPick best = {0};

            for (j = 0; j < PARTY_SIZE; j++)
            {
                struct Pokemon *mon = &gParties[B_TRAINER_PLAYER][j];
                u16 sp;
                s32 sc;

                if (!IsPartySlotOccupied((u8)j) || GetMonData(mon, MON_DATA_IS_EGG))
                    continue;
                sp = GetMonData(mon, MON_DATA_SPECIES);
                if (IsSpeciesAlreadyPicked(picks, picked, sp))
                    continue;
                sc = ScoreAutoCandidate(mode, sp,
                                        GetMonData(mon, MON_DATA_LEVEL),
                                        GetMonData(mon, MON_DATA_HELD_ITEM),
                                        FALSE, coveredTypes);
                if (!found || sc > bestScore)
                {
                    found = TRUE;
                    bestScore = sc;
                    best.isParty = TRUE;
                    best.boxId = 0xFFu;
                    best.slot = (u8)j;
                    best.species = sp;
                }
            }

            if (gPokemonStoragePtr != NULL)
            {
                for (b = 0; b < TOTAL_BOXES_COUNT; b++)
                {
                    for (j = 0; j < IN_BOX_COUNT; j++)
                    {
                        struct BoxPokemon *bm = &gPokemonStoragePtr->boxes[b][j];
                        u16 sp = GetBoxMonData(bm, MON_DATA_SPECIES);
                        s32 sc;

                        if (sp == SPECIES_NONE || sp >= NUM_SPECIES || GetBoxMonData(bm, MON_DATA_IS_EGG))
                            continue;
                        if (IsSpeciesAlreadyPicked(picks, picked, sp))
                            continue;
                        sc = ScoreAutoCandidate(mode, sp,
                                                GetLevelFromBoxMonExp(bm),
                                                GetBoxMonData(bm, MON_DATA_HELD_ITEM),
                                                CustomBattleTeams_IsBoxSlotRegistered((u8)b, (u8)j),
                                                coveredTypes);
                        if (!found || sc > bestScore)
                        {
                            found = TRUE;
                            bestScore = sc;
                            best.isParty = FALSE;
                            best.boxId = (u8)b;
                            best.slot = (u8)j;
                            best.species = sp;
                        }
                    }
                }
            }

            if (!found)
                break;

            picks[picked++] = best;
            {
                u8 bestT1 = GetSpeciesType(best.species, 0);
                u8 bestT2 = GetSpeciesType(best.species, 1);
                if (bestT1 < 32u)
                    coveredTypes |= (1u << bestT1);
                if (bestT2 < 32u)
                    coveredTypes |= (1u << bestT2);
            }
        }
    }

    if (picked == 0)
        return CalculatePlayerPartyCount();

    /* Place each picked Pokemon into Party slot i while keeping Box slots & Battle Teams coherent. */
    for (i = 0; i < picked; i++)
    {
        struct AutoPartyPick p = picks[i];

        if (p.isParty)
        {
            if (p.slot != i)
            {
                struct Pokemon tmp = gParties[B_TRAINER_PLAYER][i];
                gParties[B_TRAINER_PLAYER][i] = gParties[B_TRAINER_PLAYER][p.slot];
                gParties[B_TRAINER_PLAYER][p.slot] = tmp;

                for (j = i + 1u; j < picked; j++)
                {
                    if (picks[j].isParty && picks[j].slot == i)
                        picks[j].slot = p.slot;
                }
            }
        }
        else if (gPokemonStoragePtr != NULL)
        {
            struct Pokemon incoming;
            BoxMonToMon(&gPokemonStoragePtr->boxes[p.boxId][p.slot], &incoming);

            if (IsPartySlotOccupied((u8)i))
            {
                struct BoxPokemon displaced = gParties[B_TRAINER_PLAYER][i].box;
                gPokemonStoragePtr->boxes[p.boxId][p.slot] = displaced;
                gParties[B_TRAINER_PLAYER][i] = incoming;

                for (j = i + 1u; j < picked; j++)
                {
                    if (picks[j].isParty && picks[j].slot == i)
                    {
                        picks[j].isParty = FALSE;
                        picks[j].boxId = p.boxId;
                        picks[j].slot = p.slot;
                    }
                }
            }
            else
            {
                gParties[B_TRAINER_PLAYER][i] = incoming;
                ZeroBoxMonAt(p.boxId, p.slot);
            }

            CustomBattleTeams_ClearBoxSlotReferences(p.boxId, p.slot);
        }
    }

    CompactPartySlots();
    return CalculatePlayerPartyCount();
}

/*
 * Advances the active HPTD modal dialog (Action Menu, Sort/Filter, Release
 * Confirm, or Assist) by one input frame.
 *
 * Params:
 *   newKeys  - Newly pressed GBA button bitmask.
 *   rawVkeys - Live modified-mGBA virtual button bitmask forwarded to sub-editors.
 * Returns:
 *   TRUE when state changed and the caller should republish HPTD; FALSE when
 *   input was ignored or an embedded HPT3/HPT4 sub-editor took over publishing.
 * Preconditions:
 *   sBoxUi.modalKind != CUSTOM_BOX_MODAL_NONE.
 * Postconditions:
 *   Updates sBoxUi modal/filter/sort fields or triggers the selected action;
 *   closes the modal cleanly on B or confirm actions.
 */
static bool32 TryOpenPokedexFromBox(u16 rawVkeys)
{
#if CUSTOM_POKEDEX_HD_UI
    enum Species focusSp = SPECIES_NONE;

    if (sBoxUi.pane == CUSTOM_BOX_PANE_PARTY && sBoxUi.partyCursor < PARTY_SIZE)
    {
        struct Pokemon *mon = &gParties[B_TRAINER_PLAYER][sBoxUi.partyCursor];
        if (GetMonData(mon, MON_DATA_SANITY_HAS_SPECIES) && !GetMonData(mon, MON_DATA_IS_EGG))
            focusSp = (enum Species)GetMonData(mon, MON_DATA_SPECIES);
    }
    else if (gPokemonStoragePtr != NULL && sBoxUi.boxId < TOTAL_BOXES_COUNT && sBoxUi.boxCursor < IN_BOX_COUNT)
    {
        struct BoxPokemon *bmon = &gPokemonStoragePtr->boxes[sBoxUi.boxId][sBoxUi.boxCursor];
        if (GetBoxMonData(bmon, MON_DATA_SANITY_HAS_SPECIES) && !GetBoxMonData(bmon, MON_DATA_IS_EGG))
            focusSp = (enum Species)GetBoxMonData(bmon, MON_DATA_SPECIES);
    }

    if (CustomPokedexUi_OpenEmbedded(CUSTOM_POKEDEX_MODE_FULL, focusSp, FALSE, FALSE, rawVkeys))
    {
        sBoxUi.viewingPokedex = TRUE;
        PlaySE(SE_SELECT);
        return TRUE;
    }
#else
    (void)rawVkeys;
#endif
    return FALSE;
}

static bool32 StepModalInput(u16 newKeys, u16 rawVkeys)
{
    if (sBoxUi.modalKind == CUSTOM_BOX_MODAL_ACTION_MENU)
    {
        if (newKeys & DPAD_UP)
        {
            sBoxUi.modalCursor = (sBoxUi.modalCursor == 0)
                ? (CUSTOM_BOX_ACT_COUNT - 1u)
                : (u8)(sBoxUi.modalCursor - 1u);
            PlaySE(SE_SELECT);
            return TRUE;
        }
        if (newKeys & DPAD_DOWN)
        {
            sBoxUi.modalCursor = (sBoxUi.modalCursor + 1u >= CUSTOM_BOX_ACT_COUNT)
                ? 0u
                : (u8)(sBoxUi.modalCursor + 1u);
            PlaySE(SE_SELECT);
            return TRUE;
        }
        if (newKeys & B_BUTTON)
        {
            sBoxUi.modalKind = CUSTOM_BOX_MODAL_NONE;
            sBoxUi.modalCursor = 0;
            PlaySE(SE_PC_OFF);
            return TRUE;
        }
        if (newKeys & A_BUTTON)
        {
            u8 act = sBoxUi.modalCursor;
            sBoxUi.modalKind = CUSTOM_BOX_MODAL_NONE;
            sBoxUi.modalCursor = 0;

            switch (act)
            {
            case CUSTOM_BOX_ACT_MOVE:
                StartHoldingCurrent();
                return TRUE;
            case CUSTOM_BOX_ACT_TRANSFER:
                ExecuteQuickTransfer();
                return TRUE;
            case CUSTOM_BOX_ACT_STATUS_HPT3:
                return TryLaunchEmbeddedStatusEditor(rawVkeys) ? FALSE : TRUE;
            case CUSTOM_BOX_ACT_MOVES_HPT4:
                return TryLaunchEmbeddedMoveEditor(rawVkeys) ? FALSE : TRUE;
            case CUSTOM_BOX_ACT_ITEMS_HPTM:
                return TryLaunchEmbeddedItemEditor(rawVkeys) ? FALSE : TRUE;
            case CUSTOM_BOX_ACT_SORT_FILTER:
                sBoxUi.modalKind = CUSTOM_BOX_MODAL_SORT_FILTER;
                sBoxUi.modalCursor = 0;
                ClearStatus();
                PlaySE(SE_SELECT);
                return TRUE;
            case CUSTOM_BOX_ACT_ASSIST:
                sBoxUi.modalKind = CUSTOM_BOX_MODAL_ASSIST;
                sBoxUi.modalCursor = CUSTOM_BOX_ASSIST_AUTO_BALANCED;
                ClearStatus();
                PlaySE(SE_SELECT);
                return TRUE;
            case CUSTOM_BOX_ACT_RELEASE:
            {
                const char *reason = NULL;
                if (!CanReleaseFocusedSlot(&reason))
                {
                    PlaySE(SE_BOO);
                    SetStatus(CUSTOM_BOX_STATUS_ERR, reason != NULL ? reason : "このポケモンは逃がせません");
                    return TRUE;
                }
                sBoxUi.modalKind = CUSTOM_BOX_MODAL_RELEASE_CONFIRM;
                sBoxUi.modalCursor = 0; /* Safe default: NO */
                PlaySE(SE_SELECT);
                return TRUE;
            }
            default:
                return TRUE;
            }
        }
        return FALSE;
    }

    if (sBoxUi.modalKind == CUSTOM_BOX_MODAL_SORT_FILTER)
    {
        // Row order: 0=Type, 1=Attr, 2=Rank, 3=SortNow, 4=ResetFilter.
        if (newKeys & DPAD_UP)
        {
            sBoxUi.modalCursor = (sBoxUi.modalCursor == 0)
                ? (BOX_SORT_FILTER_ROWS - 1u)
                : (u8)(sBoxUi.modalCursor - 1u);
            PlaySE(SE_SELECT);
            return TRUE;
        }
        if (newKeys & DPAD_DOWN)
        {
            sBoxUi.modalCursor = (sBoxUi.modalCursor + 1u >= BOX_SORT_FILTER_ROWS)
                ? 0u
                : (u8)(sBoxUi.modalCursor + 1u);
            PlaySE(SE_SELECT);
            return TRUE;
        }
        if (newKeys & (DPAD_LEFT | DPAD_RIGHT))
        {
            bool32 right = (newKeys & DPAD_RIGHT) != 0;
            // Row 0 cycles Type filter (0..18).
            if (sBoxUi.modalCursor == 0)
            {
                if (right)
                    sBoxUi.filterTypeIdx = (u8)((sBoxUi.filterTypeIdx + 1u) % BOX_FILTER_TYPE_COUNT);
                else
                    sBoxUi.filterTypeIdx = (sBoxUi.filterTypeIdx == 0)
                        ? (BOX_FILTER_TYPE_COUNT - 1u)
                        : (u8)(sBoxUi.filterTypeIdx - 1u);
                PlaySE(SE_SELECT);
                return TRUE;
            }
            // Row 1 cycles Attribute filter (0..5).
            if (sBoxUi.modalCursor == 1)
            {
                if (right)
                    sBoxUi.filterAttr = (u8)((sBoxUi.filterAttr + 1u) % CUSTOM_BOX_FILTER_ATTR_COUNT);
                else
                    sBoxUi.filterAttr = (sBoxUi.filterAttr == 0)
                        ? (CUSTOM_BOX_FILTER_ATTR_COUNT - 1u)
                        : (u8)(sBoxUi.filterAttr - 1u);
                PlaySE(SE_SELECT);
                return TRUE;
            }
            // Row 2 cycles Macro Rank Tier filter (0=ALL, 1..9=F..EX).
            if (sBoxUi.modalCursor == 2)
            {
                if (right)
                    sBoxUi.filterRank = (u8)((sBoxUi.filterRank + 1u) % (CUSTOM_SPECIES_MACRO_COUNT + 1u));
                else
                    sBoxUi.filterRank = (sBoxUi.filterRank == 0)
                        ? CUSTOM_SPECIES_MACRO_COUNT
                        : (u8)(sBoxUi.filterRank - 1u);
                PlaySE(SE_SELECT);
                return TRUE;
            }
            // Row 3 cycles active Box sort mode (0..6).
            if (sBoxUi.modalCursor == 3)
            {
                if (right)
                    sBoxUi.sortMode = (u8)((sBoxUi.sortMode + 1u) % CUSTOM_BOX_SORT_COUNT);
                else
                    sBoxUi.sortMode = (sBoxUi.sortMode == 0)
                        ? (CUSTOM_BOX_SORT_COUNT - 1u)
                        : (u8)(sBoxUi.sortMode - 1u);
                PlaySE(SE_SELECT);
                return TRUE;
            }
            return FALSE;
        }
        if (newKeys & B_BUTTON)
        {
            sBoxUi.modalKind = CUSTOM_BOX_MODAL_NONE;
            sBoxUi.modalCursor = 0;
            PlaySE(SE_PC_OFF);
            return TRUE;
        }
        if (newKeys & A_BUTTON)
        {
            // Row 3 executes in-place sort on the active PC Box and closes modal.
            if (sBoxUi.modalCursor == 3)
            {
                SortActiveBoxInPlace();
                sBoxUi.modalKind = CUSTOM_BOX_MODAL_NONE;
                sBoxUi.modalCursor = 0;
                return TRUE;
            }
            // Row 4 clears Type, Attribute, and Rank Tier filters.
            if (sBoxUi.modalCursor == 4)
            {
                sBoxUi.filterTypeIdx = 0;
                sBoxUi.filterAttr = CUSTOM_BOX_FILTER_ALL;
                sBoxUi.filterRank = 0;
                SetStatus(CUSTOM_BOX_STATUS_OK, "絞り込みをリセットしました");
                PlaySE(SE_SELECT);
                sBoxUi.modalKind = CUSTOM_BOX_MODAL_NONE;
                sBoxUi.modalCursor = 0;
                return TRUE;
            }
            // Rows 0, 1, and 2 apply the active filter selection and close modal cleanly.
            sBoxUi.modalKind = CUSTOM_BOX_MODAL_NONE;
            sBoxUi.modalCursor = 0;
            PlaySE(SE_SELECT);
            return TRUE;
        }
        return FALSE;
    }

    if (sBoxUi.modalKind == CUSTOM_BOX_MODAL_RELEASE_CONFIRM)
    {
        if (newKeys & (DPAD_LEFT | DPAD_RIGHT | DPAD_UP | DPAD_DOWN))
        {
            sBoxUi.modalCursor ^= 1u;
            PlaySE(SE_SELECT);
            return TRUE;
        }
        if (newKeys & B_BUTTON)
        {
            sBoxUi.modalKind = CUSTOM_BOX_MODAL_NONE;
            sBoxUi.modalCursor = 0;
            PlaySE(SE_PC_OFF);
            return TRUE;
        }
        if (newKeys & A_BUTTON)
        {
            u8 choice = sBoxUi.modalCursor;
            sBoxUi.modalKind = CUSTOM_BOX_MODAL_NONE;
            sBoxUi.modalCursor = 0;

            if (choice == 1u)
                ExecuteReleaseFocused();
            else
                PlaySE(SE_PC_OFF);
            return TRUE;
        }
    }

    if (sBoxUi.modalKind == CUSTOM_BOX_MODAL_ASSIST)
    {
        if (newKeys & DPAD_UP)
        {
            sBoxUi.modalCursor = (sBoxUi.modalCursor == 0)
                ? (CUSTOM_BOX_ASSIST_COUNT - 1u)
                : (u8)(sBoxUi.modalCursor - 1u);
            PlaySE(SE_SELECT);
            return TRUE;
        }
        if (newKeys & DPAD_DOWN)
        {
            sBoxUi.modalCursor = (u8)((sBoxUi.modalCursor + 1u) % CUSTOM_BOX_ASSIST_COUNT);
            PlaySE(SE_SELECT);
            return TRUE;
        }
        if ((newKeys & (DPAD_LEFT | DPAD_RIGHT)) && sBoxUi.modalCursor == CUSTOM_BOX_ASSIST_SPARRING)
        {
            sBoxUi.sparringFormat ^= 1u;
            PlaySE(SE_SELECT);
            return TRUE;
        }
        if (newKeys & B_BUTTON)
        {
            sBoxUi.modalKind = CUSTOM_BOX_MODAL_NONE;
            sBoxUi.modalCursor = 0;
            PlaySE(SE_PC_OFF);
            return TRUE;
        }
        if (newKeys & A_BUTTON)
        {
            u8 act = sBoxUi.modalCursor;
            sBoxUi.modalKind = CUSTOM_BOX_MODAL_NONE;
            sBoxUi.modalCursor = 0;

            if (act == CUSTOM_BOX_ASSIST_SPARRING)
            {
                u8 needed = (sBoxUi.sparringFormat == CUSTOM_COLOSSEUM_FORMAT_DOUBLES)
                    ? CUSTOM_COLOSSEUM_DOUBLES_PICK_COUNT
                    : CUSTOM_COLOSSEUM_SINGLES_PICK_COUNT;
                if (CalculatePlayerPartyCount() < needed)
                {
                    PlaySE(SE_BOO);
                    SetStatus(CUSTOM_BOX_STATUS_ERR,
                              (needed == 4u) ? "ダブル試運転には手持ちが4体以上必要です"
                                             : "シングル試運転には手持ちが3体以上必要です");
                }
                else
                {
                    PlaySE(SE_SELECT);
                    sBoxUi.pendingSparring = TRUE;
                }
                return TRUE;
            }

            if (act == CUSTOM_BOX_ASSIST_KANTO_RECALL && !HasAnyKantoStarterInStorageOrParty())
            {
                PlaySE(SE_BOO);
                SetStatus(CUSTOM_BOX_STATUS_ERR, "カントー初期6体が見つかりません");
                return TRUE;
            }

            CustomBoxUi_AutoBuildParty((enum CustomMgbaBoxAssistItem)act);
            PlaySE(SE_SELECT);
            if (act == CUSTOM_BOX_ASSIST_AUTO_BALANCED)
                SetStatus(CUSTOM_BOX_STATUS_OK, "バランス重視でおまかせ編成しました！");
            else if (act == CUSTOM_BOX_ASSIST_AUTO_BST)
                SetStatus(CUSTOM_BOX_STATUS_OK, "種族値・主力重視でおまかせ編成しました！");
            else
                SetStatus(CUSTOM_BOX_STATUS_OK, "カントー初期メンバーを手持ちへ集めました！");
            return TRUE;
        }
    }

    return FALSE;
}

static bool32 StepMainNavigation(u16 newKeys)
{
    if (sBoxUi.pane == CUSTOM_BOX_PANE_BOX)
    {
        u8 row = (u8)(sBoxUi.boxCursor / IN_BOX_COLUMNS);
        u8 col = (u8)(sBoxUi.boxCursor % IN_BOX_COLUMNS);

        if (newKeys & DPAD_LEFT)
        {
            if (col == 0)
            {
                sBoxUi.pane = CUSTOM_BOX_PANE_PARTY;
                sBoxUi.partyCursor = (row < PARTY_SIZE) ? row : (PARTY_SIZE - 1u);
            }
            else
            {
                sBoxUi.boxCursor--;
            }
            ClearStatus();
            PlaySE(SE_SELECT);
            return TRUE;
        }
        if (newKeys & DPAD_RIGHT)
        {
            if (col + 1u >= IN_BOX_COLUMNS)
            {
                sBoxUi.pane = CUSTOM_BOX_PANE_PARTY;
                sBoxUi.partyCursor = (row < PARTY_SIZE) ? row : (PARTY_SIZE - 1u);
            }
            else
            {
                sBoxUi.boxCursor++;
            }
            ClearStatus();
            PlaySE(SE_SELECT);
            return TRUE;
        }
        if (newKeys & DPAD_UP)
        {
            row = (row == 0) ? (IN_BOX_ROWS - 1u) : (u8)(row - 1u);
            sBoxUi.boxCursor = (u8)(row * IN_BOX_COLUMNS + col);
            ClearStatus();
            PlaySE(SE_SELECT);
            return TRUE;
        }
        if (newKeys & DPAD_DOWN)
        {
            row = (row + 1u >= IN_BOX_ROWS) ? 0u : (u8)(row + 1u);
            sBoxUi.boxCursor = (u8)(row * IN_BOX_COLUMNS + col);
            ClearStatus();
            PlaySE(SE_SELECT);
            return TRUE;
        }
    }
    else
    {
        if (newKeys & DPAD_UP)
        {
            sBoxUi.partyCursor = (sBoxUi.partyCursor == 0)
                ? (PARTY_SIZE - 1u)
                : (u8)(sBoxUi.partyCursor - 1u);
            ClearStatus();
            PlaySE(SE_SELECT);
            return TRUE;
        }
        if (newKeys & DPAD_DOWN)
        {
            sBoxUi.partyCursor = (sBoxUi.partyCursor + 1u >= PARTY_SIZE)
                ? 0u
                : (u8)(sBoxUi.partyCursor + 1u);
            ClearStatus();
            PlaySE(SE_SELECT);
            return TRUE;
        }
        if (newKeys & DPAD_RIGHT)
        {
            u8 row = (sBoxUi.partyCursor < IN_BOX_ROWS) ? sBoxUi.partyCursor : (IN_BOX_ROWS - 1u);
            sBoxUi.pane = CUSTOM_BOX_PANE_BOX;
            sBoxUi.boxCursor = (u8)(row * IN_BOX_COLUMNS);
            ClearStatus();
            PlaySE(SE_SELECT);
            return TRUE;
        }
        if (newKeys & DPAD_LEFT)
        {
            u8 row = (sBoxUi.partyCursor < IN_BOX_ROWS) ? sBoxUi.partyCursor : (IN_BOX_ROWS - 1u);
            sBoxUi.pane = CUSTOM_BOX_PANE_BOX;
            sBoxUi.boxCursor = (u8)(row * IN_BOX_COLUMNS + (IN_BOX_COLUMNS - 1u));
            ClearStatus();
            PlaySE(SE_SELECT);
            return TRUE;
        }
    }

    return FALSE;
}

bool32 CustomBoxUi_StepInput(u16 newKeys, u16 vkeys)
{
    u16 newVkeys;
    bool32 dirty = FALSE;

    if (!sBoxUi.active)
        return FALSE;

#if CUSTOM_SUMMARY_HD_UI
    /* Forward all inputs into inline HPTI Summary ([X]) until closed via [B] or [X]. */
    if (sBoxUi.viewingSummary)
    {
        u16 sumNewVkeys = (u16)(vkeys & (u16)(~sBoxUi.prevVkeys));
        sBoxUi.prevVkeys = vkeys;
        if ((sumNewVkeys & CUSTOM_MGBA_VKEY_X) || (newKeys != 0 && !CustomSummaryUi_StepInput(newKeys)))
        {
            sBoxUi.viewingSummary = FALSE;
            PlaySE(SE_SELECT);
            CustomBoxUi_Publish();
        }
        else if (newKeys != 0)
        {
            struct CustomMgbaSummaryPacket sumPkt;
            CustomSummaryUi_BuildPacket(&sumPkt);
            CustomMgbaExt_PublishSummaryUi(&sumPkt);
        }
        return TRUE;
    }
#endif

    /* Forward all inputs into embedded HPTK Pokedex while active. */
    if (sBoxUi.viewingPokedex)
    {
        if (!CustomPokedexUi_StepInput(newKeys, vkeys))
        {
            sBoxUi.viewingPokedex = FALSE;
            sBoxUi.prevVkeys = vkeys;
            CustomBoxUi_Publish();
        }
        return TRUE;
    }

    /* Forward all inputs into embedded HPT3 Status Editor while active. */
    if (sBoxUi.editingStatus)
    {
        if (!CustomStateEditorUi_StepInput(newKeys, vkeys))
        {
            sBoxUi.editingStatus = FALSE;
            sBoxUi.prevVkeys = vkeys;
            if (CustomStateEditorUi_DidRequestHome() && sBoxUi.fromHomeHub)
            {
                sBoxUi.active = FALSE;
                return FALSE;
            }
            CustomBoxUi_Publish();
        }
        return TRUE;
    }

    /* Forward all inputs into embedded HPT4 Move Editor while active. */
    if (sBoxUi.editingMoves)
    {
        if (!CustomMoveEditorUi_StepInput(newKeys, vkeys))
        {
            sBoxUi.editingMoves = FALSE;
            sBoxUi.prevVkeys = vkeys;
            if (CustomMoveEditorUi_DidRequestHome() && sBoxUi.fromHomeHub)
            {
                sBoxUi.active = FALSE;
                return FALSE;
            }
            CustomBoxUi_Publish();
        }
        return TRUE;
    }

    newVkeys = (u16)(vkeys & ~sBoxUi.prevVkeys);
    sBoxUi.prevVkeys = vkeys;

    if (sBoxUi.modalKind != CUSTOM_BOX_MODAL_NONE)
    {
        if (StepModalInput(newKeys, vkeys))
            CustomBoxUi_Publish();
        return TRUE;
    }

    if (StepMainNavigation(newKeys))
        dirty = TRUE;

    /* [L]/[R] cycles PC Boxes 1..14 even while carrying a Pokemon. */
    if (newKeys & L_BUTTON)
    {
        sBoxUi.boxId = (sBoxUi.boxId == 0) ? (TOTAL_BOXES_COUNT - 1u) : (u8)(sBoxUi.boxId - 1u);
        if (gPokemonStoragePtr != NULL)
            gPokemonStoragePtr->currentBox = sBoxUi.boxId;
        ClearStatus();
        PlaySE(SE_SELECT);
        dirty = TRUE;
    }
    else if (newKeys & R_BUTTON)
    {
        sBoxUi.boxId = (u8)((sBoxUi.boxId + 1u) % TOTAL_BOXES_COUNT);
        if (gPokemonStoragePtr != NULL)
            gPokemonStoragePtr->currentBox = sBoxUi.boxId;
        ClearStatus();
        PlaySE(SE_SELECT);
        dirty = TRUE;
    }
    else if (newVkeys & CUSTOM_MGBA_VKEY_ZL)
    {
        /* Option 3: Direct launch into embedded HPT3 Status/Nature/Tera Editor. */
        TryLaunchEmbeddedStatusEditor(vkeys);
        return TRUE;
    }
    else if (newVkeys & CUSTOM_MGBA_VKEY_ZR)
    {
        /* Option 3: Direct launch into embedded HPT4 Move Editor. */
        TryLaunchEmbeddedMoveEditor(vkeys);
        return TRUE;
    }
    else if (newKeys & SELECT_BUTTON)
    {
        /* Option 3: Direct launch into shared HPTM [道具] tab. */
        if (sBoxUi.holdingActive)
        {
            PlaySE(SE_BOO);
        }
        else
        {
            TryLaunchEmbeddedItemEditor(vkeys);
        }
        return TRUE;
    }
    else if ((newKeys & START_BUTTON) || (newVkeys & CUSTOM_MGBA_VKEY_POKEDEX))
    {
        /* Option 3: [START] (or [R3] fallback) opens HPTK Pokedex on focused Pokemon. */
        if (sBoxUi.holdingActive)
        {
            PlaySE(SE_BOO);
        }
        else if (TryOpenPokedexFromBox(vkeys))
        {
            return TRUE;
        }
    }
    else if (newVkeys & CUSTOM_MGBA_VKEY_Y)
    {
        /* Option 3: 1-button quick pickup / place / swap across Party and all 14 Boxes. */
        if (sBoxUi.holdingActive)
            CommitMoveOrSwapToCurrent();
        else
            StartHoldingCurrent();
        dirty = TRUE;
    }
    else if (newVkeys & CUSTOM_MGBA_VKEY_X)
    {
        /* Option 3: [X] opens inline HPTI Summary on the focused occupied slot. */
        if (sBoxUi.holdingActive)
        {
            PlaySE(SE_BOO);
        }
        else
        {
#if CUSTOM_SUMMARY_HD_UI
            TryOpenSummaryFromBox(vkeys);
#endif
        }
        return TRUE;
    }
    else if (newKeys & A_BUTTON)
    {
        if (sBoxUi.holdingActive)
        {
            CommitMoveOrSwapToCurrent();
        }
        else if (IsCurrentSlotOccupied())
        {
            sBoxUi.modalKind = CUSTOM_BOX_MODAL_ACTION_MENU;
            sBoxUi.modalCursor = 0;
            ClearStatus();
            PlaySE(SE_SELECT);
        }
        else
        {
            /* On an empty slot, [A] opens Sort & Filter modal cleanly. */
            sBoxUi.modalKind = CUSTOM_BOX_MODAL_SORT_FILTER;
            sBoxUi.modalCursor = 0;
            ClearStatus();
            PlaySE(SE_SELECT);
        }
        dirty = TRUE;
    }
    else if (newKeys & B_BUTTON)
    {
        if (sBoxUi.holdingActive)
        {
            CancelHolding(TRUE);
            PlaySE(SE_PC_OFF);
            dirty = TRUE;
        }
        else
        {
            PlaySE(SE_PC_OFF);
            sBoxUi.active = FALSE;
            if (!sBoxUi.fromHomeHub)
                CustomMgbaExt_HideOverlay();
            return FALSE;
        }
    }

    if (dirty)
        CustomBoxUi_Publish();

    return TRUE;
}

static u8 EncodeGenderCode(struct Pokemon *mon)
{
    u8 g = GetMonGender(mon);
    if (g == MON_MALE)
        return 0u;
    if (g == MON_FEMALE)
        return 1u;
    return 2u;
}

static u16 ComputeEvTotal(struct Pokemon *mon, bool32 vanillaMode)
{
    u16 sum = 0;
    static const s32 sEvFields[6] = {
        MON_DATA_HP_EV, MON_DATA_ATK_EV, MON_DATA_DEF_EV,
        MON_DATA_SPATK_EV, MON_DATA_SPDEF_EV, MON_DATA_SPEED_EV
    };
    u32 i;

    for (i = 0; i < 6u; i++)
    {
        u8 val = (u8)GetMonData(mon, sEvFields[i]);
        if (!vanillaMode && val > 32u)
            val = 32u;
        sum = (u16)(sum + val);
    }
    return sum;
}

void CustomBoxUi_BuildPacket(struct CustomMgbaBoxUiPacket *outPkt)
{
    u8 activeTeamMasks[IN_BOX_COUNT];
    u32 i;
    u32 b;
    u16 totalPc = 0;
    u16 totalMatches = 0;
    u16 boxMatchMask = 0;
    u8 boxOccupied = 0;
    u8 boxMatches = 0;
    bool32 vanillaEvMode;

    if (outPkt == NULL)
        return;

    memset(outPkt, 0, sizeof(*outPkt));
    outPkt->magic = CUSTOM_MGBA_EXT_BOX_UI_MAGIC;
    outPkt->version = CUSTOM_MGBA_EXT_ABI_VERSION;
    outPkt->screenId = CUSTOM_MGBA_CMD_BOX_UI_V1;

    outPkt->pane = sBoxUi.pane;
    outPkt->boxId = sBoxUi.boxId;
    outPkt->boxCursor = sBoxUi.boxCursor;
    outPkt->partyCursor = sBoxUi.partyCursor;
    outPkt->partyCount = CalculatePlayerPartyCount();
    outPkt->boxCount = TOTAL_BOXES_COUNT;
    outPkt->modalKind = sBoxUi.modalKind;
    outPkt->modalCursor = sBoxUi.modalCursor;
    outPkt->holdingActive = sBoxUi.holdingActive ? 1u : 0u;
    outPkt->holdingPane = sBoxUi.holdingPane;
    outPkt->holdingBoxId = sBoxUi.holdingBoxId;
    outPkt->holdingSlot = sBoxUi.holdingSlot;
    outPkt->filterType = GetActiveFilterType();
    outPkt->filterAttr = sBoxUi.filterAttr;
    outPkt->filterRank = sBoxUi.filterRank;
#if CUSTOM_BALANCE
    outPkt->balanceModeMask = CustomBalance_GetActiveModeMask();
#endif
    outPkt->sortMode = sBoxUi.sortMode;
    outPkt->statusCode = sBoxUi.statusCode;

    CopyBoxNameUtf8(sBoxUi.boxId, outPkt->boxNameUtf8, sizeof(outPkt->boxNameUtf8));
    CopyUtf8(outPkt->statusUtf8, (const char *)sBoxUi.statusUtf8, sizeof(outPkt->statusUtf8));

    /* Resolve carried Pokemon preview species & item. */
    if (sBoxUi.holdingActive)
    {
        if (sBoxUi.holdingPane == CUSTOM_BOX_PANE_PARTY && IsPartySlotOccupied(sBoxUi.holdingSlot))
        {
            struct Pokemon *hm = &gParties[B_TRAINER_PLAYER][sBoxUi.holdingSlot];
            outPkt->holdingSpecies = GetMonData(hm, MON_DATA_SPECIES);
            outPkt->holdingHeldItem = GetMonData(hm, MON_DATA_HELD_ITEM);
        }
        else if (sBoxUi.holdingPane == CUSTOM_BOX_PANE_BOX && IsBoxSlotOccupied(sBoxUi.holdingBoxId, sBoxUi.holdingSlot))
        {
            struct BoxPokemon *hb = &gPokemonStoragePtr->boxes[sBoxUi.holdingBoxId][sBoxUi.holdingSlot];
            outPkt->holdingSpecies = GetBoxMonData(hb, MON_DATA_SPECIES);
            outPkt->holdingHeldItem = GetBoxMonData(hb, MON_DATA_HELD_ITEM);
        }
    }

    /* Populate Party [0..5] cells. */
    for (i = 0; i < PARTY_SIZE; i++)
    {
        struct CustomMgbaBoxCell *cell = &outPkt->partyCells[i];
        struct Pokemon *mon = &gParties[B_TRAINER_PLAYER][i];
        u16 species = GetMonData(mon, MON_DATA_SPECIES);
        u16 heldItem;
        u8 isEgg;
        u8 isShiny;
        u8 tera;

        if (species == SPECIES_NONE || species >= NUM_SPECIES)
            continue;

        heldItem = GetMonData(mon, MON_DATA_HELD_ITEM);
        isEgg = GetMonData(mon, MON_DATA_IS_EGG) ? 1u : 0u;
        isShiny = IsMonShiny(mon) ? 1u : 0u;
        tera = GetMonData(mon, MON_DATA_TERA_TYPE);

        cell->species = species;
        cell->heldItem = heldItem;
        cell->level = GetMonData(mon, MON_DATA_LEVEL);
        cell->teamMask = 0;
        cell->teraType = tera;
        if (isEgg)
            cell->flags |= CUSTOM_BOX_CELL_FLAG_EGG;
        if (isShiny)
            cell->flags |= CUSTOM_BOX_CELL_FLAG_SHINY;
        if (!isEgg && GetMonData(mon, MON_DATA_HP) == 0)
            cell->flags |= CUSTOM_BOX_CELL_FLAG_FAINTED;
        if (sBoxUi.holdingActive && sBoxUi.holdingPane == CUSTOM_BOX_PANE_PARTY && sBoxUi.holdingSlot == i)
            cell->flags |= CUSTOM_BOX_CELL_FLAG_HOLDING_SRC;
        if (MatchesActiveFilter(species, heldItem, tera, isShiny, isEgg, 0))
        {
            cell->flags |= CUSTOM_BOX_CELL_FLAG_FILTER_MATCH;
            totalMatches++;
        }
    }

    /* Scan all 14 PC Boxes for total counts and cross-box filter match bitmask. */
    memset(activeTeamMasks, 0, sizeof(activeTeamMasks));
    if (gPokemonStoragePtr != NULL)
    {
        for (b = 0; b < TOTAL_BOXES_COUNT; b++)
        {
            u8 teamMasks[IN_BOX_COUNT];
            CustomBattleTeams_BuildBoxSlotTeamMasks((u8)b, teamMasks);
            if (b == sBoxUi.boxId)
                memcpy(activeTeamMasks, teamMasks, sizeof(activeTeamMasks));

            for (i = 0; i < IN_BOX_COUNT; i++)
            {
                struct BoxPokemon *boxMon = &gPokemonStoragePtr->boxes[b][i];
                u16 species = GetBoxMonData(boxMon, MON_DATA_SPECIES);
                u16 heldItem;
                u8 isEgg;
                u8 isShiny;
                u8 tera;
                bool32 matched;

                if (species == SPECIES_NONE || species >= NUM_SPECIES)
                    continue;

                totalPc++;
                heldItem = GetBoxMonData(boxMon, MON_DATA_HELD_ITEM);
                isEgg = GetBoxMonData(boxMon, MON_DATA_IS_EGG) ? 1u : 0u;
                isShiny = GetBoxMonData(boxMon, MON_DATA_IS_SHINY) ? 1u : 0u;
                tera = GetBoxMonData(boxMon, MON_DATA_TERA_TYPE);
                matched = MatchesActiveFilter(species, heldItem, tera, isShiny, isEgg, teamMasks[i]);

                if (matched)
                {
                    totalMatches++;
                    boxMatchMask |= (u16)(1u << b);
                }

                if (b == sBoxUi.boxId)
                {
                    struct CustomMgbaBoxCell *cell = &outPkt->boxCells[i];
                    boxOccupied++;
                    cell->species = species;
                    cell->heldItem = heldItem;
                    cell->level = GetLevelFromBoxMonExp(boxMon);
                    cell->teamMask = teamMasks[i];
                    cell->teraType = tera;
                    if (isEgg)
                        cell->flags |= CUSTOM_BOX_CELL_FLAG_EGG;
                    if (isShiny)
                        cell->flags |= CUSTOM_BOX_CELL_FLAG_SHINY;
                    if (matched)
                    {
                        cell->flags |= CUSTOM_BOX_CELL_FLAG_FILTER_MATCH;
                        boxMatches++;
                    }
                    if (sBoxUi.holdingActive && sBoxUi.holdingPane == CUSTOM_BOX_PANE_BOX
                     && sBoxUi.holdingBoxId == sBoxUi.boxId && sBoxUi.holdingSlot == i)
                        cell->flags |= CUSTOM_BOX_CELL_FLAG_HOLDING_SRC;
                }
            }
        }
    }

    outPkt->boxOccupiedCount = boxOccupied;
    outPkt->boxMatchCount = boxMatches;
    outPkt->totalPcMons = totalPc;
    outPkt->totalMatchedMons = totalMatches;
    outPkt->boxMatchMask = boxMatchMask;

    /* Populate right-pane full detail for the focused Pokemon. */
    outPkt->assistCursor = (sBoxUi.modalKind == CUSTOM_BOX_MODAL_ASSIST) ? sBoxUi.modalCursor : 0u;
    outPkt->sparringFormat = sBoxUi.sparringFormat;
    outPkt->assistFlags = 0u;
    if (HasAnyKantoStarterInStorageOrParty())
        outPkt->assistFlags |= CUSTOM_BOX_ASSIST_FLAG_KANTO_OK;
    {
        u8 needed = (sBoxUi.sparringFormat == CUSTOM_COLOSSEUM_FORMAT_DOUBLES)
            ? CUSTOM_COLOSSEUM_DOUBLES_PICK_COUNT
            : CUSTOM_COLOSSEUM_SINGLES_PICK_COUNT;
        if (outPkt->partyCount >= needed)
            outPkt->assistFlags |= CUSTOM_BOX_ASSIST_FLAG_SPARRING_OK;
    }

    vanillaEvMode = CustomSave_GetFlag(CUSTOM_SAVE_FLAG_VANILLA_EV_MODE);
    outPkt->focusedEvMode = vanillaEvMode ? 1u : 0u;

    if (IsCurrentSlotOccupied())
    {
        struct Pokemon focused;
        u8 isEgg;
        u8 isShiny;

        if (sBoxUi.pane == CUSTOM_BOX_PANE_PARTY)
        {
            focused = gParties[B_TRAINER_PLAYER][sBoxUi.partyCursor];
            outPkt->focusedTeamMask = 0;
            outPkt->focusedFlags |= CUSTOM_BOX_FOCUS_FLAG_FROM_PARTY;
        }
        else
        {
            BoxMonToMon(&gPokemonStoragePtr->boxes[sBoxUi.boxId][sBoxUi.boxCursor], &focused);
            outPkt->focusedTeamMask = activeTeamMasks[sBoxUi.boxCursor];
        }

        CustomMgbaExt_FillPreviewMonFromPokemon(&outPkt->focusedMon, &focused, FALSE, 0);
        outPkt->focusedNature = (u8)GetMonData(&focused, MON_DATA_HIDDEN_NATURE);
        outPkt->focusedGender = EncodeGenderCode(&focused);
        outPkt->focusedBall = (u8)GetMonData(&focused, MON_DATA_POKEBALL);
        outPkt->focusedEvTotal = ComputeEvTotal(&focused, vanillaEvMode);

        isEgg = GetMonData(&focused, MON_DATA_IS_EGG) ? 1u : 0u;
        isShiny = IsMonShiny(&focused) ? 1u : 0u;
        if (isEgg)
            outPkt->focusedFlags |= CUSTOM_BOX_FOCUS_FLAG_EGG;
        if (isShiny)
            outPkt->focusedFlags |= CUSTOM_BOX_FOCUS_FLAG_SHINY;
        if (CanReleaseFocusedSlot(NULL))
            outPkt->focusedFlags |= CUSTOM_BOX_FOCUS_FLAG_CAN_RELEASE;
    }
}

void CustomBoxUi_Publish(void)
{
    struct CustomMgbaBoxUiPacket pkt;

    CustomBoxUi_BuildPacket(&pkt);
    CustomMgbaExt_PublishBoxUi(&pkt);
}

/* =========================================================================
 * Runtime Task Drivers (Home Hub & Overworld)
 * ========================================================================= */

static void Task_CustomBoxUi(u8 taskId)
{
    u16 vkeys = CustomMgbaExt_ReadVirtualKeys();

    /* Debounce opening frame so held launch button never triggers immediately. */
    if (gTasks[taskId].data[0] != 0)
    {
        gTasks[taskId].data[0] = 0;
        CustomBoxUi_SyncInitialVkeys(vkeys);
        return;
    }

    u16 stepKeys;

    if (CustomPokedexUi_IsOpen())
        stepKeys = CustomPokedexUi_FilterLiveKeys(gMain.newKeys, gMain.heldKeys);
    else if (sBoxUi.editingStatus || sBoxUi.editingMoves)
        stepKeys = (u16)(gMain.newKeys | (gMain.newAndRepeatedKeys & DPAD_ANY));
    else
        stepKeys = gMain.newKeys;

    if (!CustomBoxUi_StepInput(stepKeys, vkeys))
    {
        bool32 fromHome = sBoxUi.fromHomeHub;
        sBoxUi.fromHomeHub = FALSE;
        DestroyTask(taskId);
        if (fromHome)
            CustomHome_OnSubOverlayClosed();
        else
            UnlockPlayerFieldControls();
        return;
    }

    if (sBoxUi.pendingSparring)
    {
        u8 fmt = sBoxUi.sparringFormat;
        bool32 fromHome = sBoxUi.fromHomeHub;
        sBoxUi.pendingSparring = FALSE;
        DestroyTask(taskId);
        if (!CustomColosseumUi_StartSparringFromBox((enum CustomColosseumFormat)fmt, fromHome))
        {
            SetStatus(CUSTOM_BOX_STATUS_ERR, "スパーリングを開始できませんでした");
            CustomBoxUi_Publish();
            taskId = CreateTask(Task_CustomBoxUi, 8);
            gTasks[taskId].data[0] = 1;
        }
    }
}

void CustomBoxUi_ResumeAfterSparring(u8 battleOutcome)
{
    u8 taskId;

    sBoxUi.active = TRUE;
    sBoxUi.pendingSparring = FALSE;
    if (battleOutcome == B_OUTCOME_WON)
        SetStatus(CUSTOM_BOX_STATUS_OK, "スパーリング勝利！（戦績・BPに影響なし）");
    else
        SetStatus(CUSTOM_BOX_STATUS_OK, "スパーリング終了！（戦績・BPに影響なし）");
    CustomBoxUi_SyncInitialVkeys(CustomMgbaExt_ReadVirtualKeys());
    CustomBoxUi_Publish();

    taskId = CreateTask(Task_CustomBoxUi, 8);
    gTasks[taskId].data[0] = 1;
}

bool32 CustomBoxUi_StartFromHome(void)
{
    u8 taskId;

    if (!CustomMgbaExt_Probe())
        return FALSE;

    CustomBoxUi_Init(CUSTOM_BOX_SLOT_NONE);
    sBoxUi.fromHomeHub = TRUE;
    CustomBoxUi_SyncInitialVkeys(CustomMgbaExt_ReadVirtualKeys());
    CustomBoxUi_Publish();

    taskId = CreateTask(Task_CustomBoxUi, 8);
    gTasks[taskId].data[0] = 1;
    return TRUE;
}

bool32 CustomBoxUi_StartFromOverworld(void)
{
    u8 taskId;

    if (!CustomMgbaExt_Probe())
        return FALSE;

    LockPlayerFieldControls();
    CustomBoxUi_Init(CUSTOM_BOX_SLOT_NONE);
    sBoxUi.fromHomeHub = FALSE;
    CustomBoxUi_SyncInitialVkeys(CustomMgbaExt_ReadVirtualKeys());
    CustomBoxUi_Publish();

    taskId = CreateTask(Task_CustomBoxUi, 8);
    gTasks[taskId].data[0] = 1;
    return TRUE;
}

#endif // CUSTOM_BOX_HD_UI && CUSTOM_MGBA_EXT

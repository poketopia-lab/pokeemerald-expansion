#include "global.h"
#include "money.h"
#include "custom/colosseum.h"
#include "custom/economy.h"
#include "custom/save_data.h"
#if CUSTOM_SPECIES_RANK
#include "custom/species_rank.h"
#endif

#if CUSTOM_ECONOMY

/*
 * Single centralized ROM const price table (provisional tuning baseline).
 * All scout, move-editor, and status-editor modules query this table through
 * CustomEconomy_GetPrices() so future balance adjustments happen in one place.
 */
static const struct CustomEconomyPrices sEconomyPrices =
{
    .gachaCostByTier = {
        3000u,  /* Tier 0: Initial */
        6000u,  /* Tier 1: Gate cleared */
        12000u, /* Tier 2: Sunset or Factory cleared */
        20000u, /* Tier 3: Castle or Starview cleared */
    },
    .directCostByRarity = {
        15000u,  /* N  (Tier 0) */
        30000u,  /* R  (Tier 1) */
        80000u,  /* SR (Tier 2) */
        150000u, /* UR (Tier 3) */
    },
    .moveTeachPerSlotBp = 2u,
    .movePpMaxPerSlotBp = 1u,
    .stateEvSpreadBp    = 3u,
    .stateNatureBp      = 3u,
    .stateAbilityBp     = 3u,
    .stateTeraTypeBp    = 5u,
    .stateIvPerStatBp   = 2u,
    .stateLevelBp       = 2u,
    .stateDynamaxBp     = 3u,
    .stateGmaxBp        = 3u,
    .stateCosmeticBp    = 1u,
};

static const u16 sCategoryFreeFlagIds[CUSTOM_ECON_CAT_COUNT] =
{
    [CUSTOM_ECON_CAT_SCOUT]      = CUSTOM_SAVE_FLAG_SCOUT_FREE,
    [CUSTOM_ECON_CAT_MOVE_EDIT]  = CUSTOM_SAVE_FLAG_MOVE_EDIT_FREE,
    [CUSTOM_ECON_CAT_STATE_EDIT] = CUSTOM_SAVE_FLAG_STATE_EDIT_FREE,
    [CUSTOM_ECON_CAT_ITEM_PACK]  = CUSTOM_SAVE_FLAG_ITEM_PACK_FREE,
};

const struct CustomEconomyPrices *CustomEconomy_GetPrices(void)
{
    return &sEconomyPrices;
}

bool32 CustomEconomy_IsSandboxAllFree(void)
{
    // Uninitialized or invalid SaveBlock3 safely defaults to normal paid mode.
    if (!CustomSave_IsValid())
        return FALSE;

    return CustomSave_GetFlag(CUSTOM_SAVE_FLAG_COLOSSEUM_SANDBOX_UNLOCK);
}

bool32 CustomEconomy_GetCategoryFreeFlag(enum CustomEconomyCategory category)
{
    // Guard out-of-range category and uninitialized SaveBlock3.
    if (category >= CUSTOM_ECON_CAT_COUNT || !CustomSave_IsValid())
        return FALSE;

    return CustomSave_GetFlag(sCategoryFreeFlagIds[category]);
}

void CustomEconomy_SetCategoryFreeFlag(enum CustomEconomyCategory category, bool32 freeEnabled)
{
    // Ignore out-of-range categories cleanly.
    if (category >= CUSTOM_ECON_CAT_COUNT)
        return;

    // Ensure SaveBlock3 header is valid before writing persistent customFlags.
    if (!CustomSave_IsValid())
        CustomSave_InitDefaults();

    if (freeEnabled)
        CustomSave_SetFlag(sCategoryFreeFlagIds[category]);
    else
        CustomSave_ClearFlag(sCategoryFreeFlagIds[category]);
}

bool32 CustomEconomy_IsCategoryFree(enum CustomEconomyCategory category)
{
    // Reject unknown categories and fail closed (paid) if SaveBlock3 is not valid.
    if (category >= CUSTOM_ECON_CAT_COUNT || !CustomSave_IsValid())
        return FALSE;

    // Global Sandbox Unlock (bit 11) overrides all per-category flags to FREE.
    if (CustomSave_GetFlag(CUSTOM_SAVE_FLAG_COLOSSEUM_SANDBOX_UNLOCK))
        return TRUE;

    return CustomSave_GetFlag(sCategoryFreeFlagIds[category]);
}

u8 CustomEconomy_GetEffectiveFreeMask(void)
{
    u8 mask = 0;
    u32 cat;

    for (cat = 0; cat < CUSTOM_ECON_CAT_COUNT; cat++)
    {
        if (CustomEconomy_IsCategoryFree((enum CustomEconomyCategory)cat))
            mask |= (u8)(1u << cat);
    }

    return mask;
}

u32 CustomEconomy_GetEffectiveMoneyCost(enum CustomEconomyCategory category, u32 baseCost)
{
    if (CustomEconomy_IsCategoryFree(category))
        return 0;

    return baseCost;
}

u16 CustomEconomy_GetEffectiveBpCost(enum CustomEconomyCategory category, u16 baseCost)
{
    if (CustomEconomy_IsCategoryFree(category))
        return 0;

    return baseCost;
}

enum CustomEconomyRankBand CustomEconomy_GetTrainingRankBand(enum Species species)
{
    // Guard empty or out-of-range species IDs with baseline 1.0x MID band.
    if (species == SPECIES_NONE || species >= NUM_SPECIES)
        return CUSTOM_ECON_RANK_BAND_MID;

#if CUSTOM_SPECIES_RANK
    // Map the 9 macro tiers (F..EX) into 4 balanced training cost bands (0.5x..2.0x).
    switch (CustomSpeciesRank_GetMacroTier(species))
    {
    case CUSTOM_SPECIES_MACRO_F:
    case CUSTOM_SPECIES_MACRO_E:
    case CUSTOM_SPECIES_MACRO_D:
        return CUSTOM_ECON_RANK_BAND_LOW;
    case CUSTOM_SPECIES_MACRO_C:
    case CUSTOM_SPECIES_MACRO_B:
        return CUSTOM_ECON_RANK_BAND_MID;
    case CUSTOM_SPECIES_MACRO_A:
    case CUSTOM_SPECIES_MACRO_S:
        return CUSTOM_ECON_RANK_BAND_HIGH;
    case CUSTOM_SPECIES_MACRO_SS:
    case CUSTOM_SPECIES_MACRO_EX:
        return CUSTOM_ECON_RANK_BAND_TOP;
    default:
        return CUSTOM_ECON_RANK_BAND_MID;
    }
#else
    return CUSTOM_ECON_RANK_BAND_MID;
#endif
}

u16 CustomEconomy_ScaleTrainingBpForSpecies(u16 baseBp, enum Species species)
{
    u32 multHalf;
    u32 scaled;

    // Zero-cost items (e.g. reorder/forget) stay strictly 0 BP.
    if (baseBp == 0u)
        return 0u;

    // Band 0..3 -> half-unit multipliers 1..4 (0.5x, 1.0x, 1.5x, 2.0x), rounded up.
    multHalf = (u32)CustomEconomy_GetTrainingRankBand(species) + 1u;
    scaled = ((u32)baseBp * multHalf + 1u) / 2u;
    if (scaled > CUSTOM_COLOSSEUM_MAX_BP)
        scaled = CUSTOM_COLOSSEUM_MAX_BP;

    // Always at least 1 BP for positive baseBp, clamped to CUSTOM_COLOSSEUM_MAX_BP.
    return (u16)scaled;
}

u32 CustomEconomy_GetMoney(void)
{
    return GetMoney(&gSaveBlock1Ptr->money);
}

bool32 CustomEconomy_CanAffordMoney(enum CustomEconomyCategory category, u32 baseCost)
{
    u32 cost = CustomEconomy_GetEffectiveMoneyCost(category, baseCost);

    if (cost == 0)
        return TRUE;

    return (GetMoney(&gSaveBlock1Ptr->money) >= cost) ? TRUE : FALSE;
}

bool32 CustomEconomy_TrySpendMoney(enum CustomEconomyCategory category, u32 baseCost, u32 *outSpent)
{
    u32 cost = CustomEconomy_GetEffectiveMoneyCost(category, baseCost);
    u32 balance;

    if (outSpent != NULL)
        *outSpent = 0;

    // Free categories or 0-yen transactions succeed without touching SaveBlock1 money.
    if (cost == 0)
        return TRUE;

    // Explicit balance check prevents unsigned underflow before RemoveMoney().
    balance = GetMoney(&gSaveBlock1Ptr->money);
    if (balance < cost)
        return FALSE;

    RemoveMoney(&gSaveBlock1Ptr->money, cost);
    if (outSpent != NULL)
        *outSpent = cost;

    return TRUE;
}

void CustomEconomy_AddMoney(u32 amount)
{
    if (amount == 0)
        return;

    AddMoney(&gSaveBlock1Ptr->money, amount);
}

u16 CustomEconomy_GetBp(void)
{
    // Read-only guard: never mutate an invalid/corrupt SaveBlock3 during queries.
    if (!CustomSave_IsValid())
        return 0;

    return gSaveBlock3Ptr->custom.colosseum.battlePoints;
}

bool32 CustomEconomy_CanAffordBp(enum CustomEconomyCategory category, u16 baseCost)
{
    u16 cost = CustomEconomy_GetEffectiveBpCost(category, baseCost);

    if (cost == 0)
        return TRUE;

    return (CustomEconomy_GetBp() >= cost) ? TRUE : FALSE;
}

bool32 CustomEconomy_TrySpendBp(enum CustomEconomyCategory category, u16 baseCost, u16 *outSpent)
{
    u16 cost = CustomEconomy_GetEffectiveBpCost(category, baseCost);
    struct CustomColosseumSaveData *col;

    if (outSpent != NULL)
        *outSpent = 0;

    // Free categories or 0-BP diffs succeed without touching SaveBlock3 BP.
    if (cost == 0)
        return TRUE;

    // Reject cleanly without mutating memory when SaveBlock3 is uninitialized/corrupt.
    if (!CustomSave_IsValid())
        return FALSE;

    // Explicit balance check prevents u16 underflow.
    col = &gSaveBlock3Ptr->custom.colosseum;
    if (col->battlePoints < cost)
        return FALSE;

    col->battlePoints = (u16)(col->battlePoints - cost);
    if (outSpent != NULL)
        *outSpent = cost;

    return TRUE;
}

void CustomEconomy_AddBp(u16 amount)
{
    if (amount == 0)
        return;

#if CUSTOM_COLOSSEUM
    CustomColosseum_AddBp(amount);
#else
    {
        struct CustomColosseumSaveData *col;
        u32 nextBp;

        if (!CustomSave_IsValid())
            CustomSave_InitDefaults();
        col = &gSaveBlock3Ptr->custom.colosseum;
        nextBp = (u32)col->battlePoints + (u32)amount;
        col->battlePoints = (nextBp > CUSTOM_COLOSSEUM_MAX_BP) ? CUSTOM_COLOSSEUM_MAX_BP : (u16)nextBp;
        if (0xFFFFFFFFu - col->lifetimeBp < amount)
            col->lifetimeBp = 0xFFFFFFFFu;
        else
            col->lifetimeBp += amount;
    }
#endif
}

#endif // CUSTOM_ECONOMY

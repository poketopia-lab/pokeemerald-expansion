#include "global.h"
#include "money.h"
#include "custom/colosseum.h"
#include "custom/economy.h"
#include "custom/save_data.h"
#include "test/test.h"

static void ResetEconomyTestEnv(void)
{
    CustomSave_InitDefaults();
    SetMoney(&gSaveBlock1Ptr->money, 0);
}

TEST("CustomEconomy price table exposes provisional Money and BP costs and preserves SaveBlock3 v8 size")
{
    const struct CustomEconomyPrices *prices = CustomEconomy_GetPrices();

    EXPECT_EQ(sizeof(struct CustomSaveData), 1348);
    EXPECT_EQ(sizeof(struct SaveBlock3), 1352);
    EXPECT_EQ(CUSTOM_SAVE_VERSION, 8u);

    EXPECT(prices != NULL);
    EXPECT_EQ(prices->gachaCostByTier[0], 3000u);
    EXPECT_EQ(prices->gachaCostByTier[1], 6000u);
    EXPECT_EQ(prices->gachaCostByTier[2], 12000u);
    EXPECT_EQ(prices->gachaCostByTier[3], 20000u);

    EXPECT_EQ(prices->directCostByRarity[0], 15000u);
    EXPECT_EQ(prices->directCostByRarity[1], 30000u);
    EXPECT_EQ(prices->directCostByRarity[2], 80000u);
    EXPECT_EQ(prices->directCostByRarity[3], 150000u);

    EXPECT_EQ(prices->moveTeachPerSlotBp, 2u);
    EXPECT_EQ(prices->movePpMaxPerSlotBp, 1u);
    EXPECT_EQ(prices->stateEvSpreadBp, 3u);
    EXPECT_EQ(prices->stateNatureBp, 3u);
    EXPECT_EQ(prices->stateAbilityBp, 3u);
    EXPECT_EQ(prices->stateTeraTypeBp, 5u);
    EXPECT_EQ(prices->stateIvPerStatBp, 2u);
    EXPECT_EQ(prices->stateDynamaxBp, 3u);
    EXPECT_EQ(prices->stateGmaxBp, 3u);
    EXPECT_EQ(prices->stateCosmeticBp, 1u);
}

TEST("CustomEconomy Money operations check balance, prevent underflow, and obey Scout free flag")
{
    u32 spent = 999u;

    ResetEconomyTestEnv();
    CustomEconomy_AddMoney(10000u);
    EXPECT_EQ(CustomEconomy_GetMoney(), 10000u);

    /* Reject spend exceeding balance without mutating Money */
    EXPECT_EQ(CustomEconomy_CanAffordMoney(CUSTOM_ECON_CAT_SCOUT, 10001u), FALSE);
    EXPECT_EQ(CustomEconomy_TrySpendMoney(CUSTOM_ECON_CAT_SCOUT, 10001u, &spent), FALSE);
    EXPECT_EQ(spent, 0u);
    EXPECT_EQ(CustomEconomy_GetMoney(), 10000u);

    /* Exact spend deducts cleanly to 0 without underflow */
    EXPECT_EQ(CustomEconomy_CanAffordMoney(CUSTOM_ECON_CAT_SCOUT, 6000u), TRUE);
    EXPECT_EQ(CustomEconomy_TrySpendMoney(CUSTOM_ECON_CAT_SCOUT, 6000u, &spent), TRUE);
    EXPECT_EQ(spent, 6000u);
    EXPECT_EQ(CustomEconomy_GetMoney(), 4000u);

    EXPECT_EQ(CustomEconomy_TrySpendMoney(CUSTOM_ECON_CAT_SCOUT, 4000u, &spent), TRUE);
    EXPECT_EQ(spent, 4000u);
    EXPECT_EQ(CustomEconomy_GetMoney(), 0u);

    /* Enabling Scout free flag makes Money spend succeed at 0 cost */
    CustomEconomy_SetCategoryFreeFlag(CUSTOM_ECON_CAT_SCOUT, TRUE);
    EXPECT_EQ(CustomEconomy_GetEffectiveMoneyCost(CUSTOM_ECON_CAT_SCOUT, 150000u), 0u);
    EXPECT_EQ(CustomEconomy_CanAffordMoney(CUSTOM_ECON_CAT_SCOUT, 150000u), TRUE);
    EXPECT_EQ(CustomEconomy_TrySpendMoney(CUSTOM_ECON_CAT_SCOUT, 150000u, &spent), TRUE);
    EXPECT_EQ(spent, 0u);
    EXPECT_EQ(CustomEconomy_GetMoney(), 0u);
}

TEST("CustomEconomy BP operations prevent underflow and respect per-category free flags independently")
{
    u16 spent = 99u;

    ResetEconomyTestEnv();
    CustomEconomy_AddBp(20u);
    EXPECT_EQ(CustomEconomy_GetBp(), 20u);

    /* Insufficient BP rejects cleanly */
    EXPECT_EQ(CustomEconomy_CanAffordBp(CUSTOM_ECON_CAT_MOVE_EDIT, 21u), FALSE);
    EXPECT_EQ(CustomEconomy_TrySpendBp(CUSTOM_ECON_CAT_MOVE_EDIT, 21u, &spent), FALSE);
    EXPECT_EQ(spent, 0u);
    EXPECT_EQ(CustomEconomy_GetBp(), 20u);

    /* Enabling MOVE_EDIT_FREE does not make STATE_EDIT or ITEM_PACK free */
    CustomEconomy_SetCategoryFreeFlag(CUSTOM_ECON_CAT_MOVE_EDIT, TRUE);
    EXPECT_EQ(CustomEconomy_IsCategoryFree(CUSTOM_ECON_CAT_SCOUT), FALSE);
    EXPECT_EQ(CustomEconomy_IsCategoryFree(CUSTOM_ECON_CAT_MOVE_EDIT), TRUE);
    EXPECT_EQ(CustomEconomy_IsCategoryFree(CUSTOM_ECON_CAT_STATE_EDIT), FALSE);
    EXPECT_EQ(CustomEconomy_IsCategoryFree(CUSTOM_ECON_CAT_ITEM_PACK), FALSE);
    EXPECT_EQ(CustomEconomy_GetEffectiveFreeMask(), (1u << CUSTOM_ECON_CAT_MOVE_EDIT));

    /* Free category costs 0 BP */
    EXPECT_EQ(CustomEconomy_TrySpendBp(CUSTOM_ECON_CAT_MOVE_EDIT, 50u, &spent), TRUE);
    EXPECT_EQ(spent, 0u);
    EXPECT_EQ(CustomEconomy_GetBp(), 20u);

    /* Non-free category still deducts BP */
    EXPECT_EQ(CustomEconomy_TrySpendBp(CUSTOM_ECON_CAT_STATE_EDIT, 12u, &spent), TRUE);
    EXPECT_EQ(spent, 12u);
    EXPECT_EQ(CustomEconomy_GetBp(), 8u);

    /* Saturation at CUSTOM_COLOSSEUM_MAX_BP */
    CustomEconomy_AddBp(20000u);
    EXPECT_EQ(CustomEconomy_GetBp(), CUSTOM_COLOSSEUM_MAX_BP);
}

TEST("CustomEconomy Sandbox Unlock (bit 11) overrides all categories to FREE without mutating bits 16..19")
{
    ResetEconomyTestEnv();

    EXPECT_EQ(CustomEconomy_IsSandboxAllFree(), FALSE);
    EXPECT_EQ(CustomEconomy_GetEffectiveFreeMask(), 0u);

    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_COLOSSEUM_SANDBOX_UNLOCK);
    EXPECT_EQ(CustomEconomy_IsSandboxAllFree(), TRUE);
    EXPECT_EQ(CustomEconomy_IsCategoryFree(CUSTOM_ECON_CAT_SCOUT), TRUE);
    EXPECT_EQ(CustomEconomy_IsCategoryFree(CUSTOM_ECON_CAT_MOVE_EDIT), TRUE);
    EXPECT_EQ(CustomEconomy_IsCategoryFree(CUSTOM_ECON_CAT_STATE_EDIT), TRUE);
    EXPECT_EQ(CustomEconomy_IsCategoryFree(CUSTOM_ECON_CAT_ITEM_PACK), TRUE);
    EXPECT_EQ(CustomEconomy_GetEffectiveFreeMask(), 0x0Fu);

    /* Underlying category bits remain 0 so disabling Sandbox restores PAID defaults */
    EXPECT_EQ(CustomEconomy_GetCategoryFreeFlag(CUSTOM_ECON_CAT_SCOUT), FALSE);
    EXPECT_EQ(CustomEconomy_GetCategoryFreeFlag(CUSTOM_ECON_CAT_MOVE_EDIT), FALSE);
    EXPECT_EQ(CustomEconomy_GetCategoryFreeFlag(CUSTOM_ECON_CAT_STATE_EDIT), FALSE);
    EXPECT_EQ(CustomEconomy_GetCategoryFreeFlag(CUSTOM_ECON_CAT_ITEM_PACK), FALSE);

    CustomSave_ClearFlag(CUSTOM_SAVE_FLAG_COLOSSEUM_SANDBOX_UNLOCK);
    EXPECT_EQ(CustomEconomy_GetEffectiveFreeMask(), 0u);
}

TEST("CustomEconomy fails closed safely when SaveBlock3 is uninitialized or invalid")
{
    u16 spentBp = 7u;

    memset(&gSaveBlock3Ptr->custom, 0, sizeof(gSaveBlock3Ptr->custom));
    EXPECT_EQ(CustomSave_IsValid(), FALSE);

    EXPECT_EQ(CustomEconomy_IsSandboxAllFree(), FALSE);
    EXPECT_EQ(CustomEconomy_IsCategoryFree(CUSTOM_ECON_CAT_SCOUT), FALSE);
    EXPECT_EQ(CustomEconomy_IsCategoryFree(CUSTOM_ECON_CAT_MOVE_EDIT), FALSE);
    EXPECT_EQ(CustomEconomy_GetBp(), 0u);
    EXPECT_EQ(CustomEconomy_CanAffordBp(CUSTOM_ECON_CAT_MOVE_EDIT, 1u), FALSE);
    EXPECT_EQ(CustomEconomy_TrySpendBp(CUSTOM_ECON_CAT_MOVE_EDIT, 1u, &spentBp), FALSE);
    EXPECT_EQ(spentBp, 0u);
    EXPECT_EQ(CustomSave_IsValid(), FALSE);

    /* 0-BP transactions still succeed cleanly */
    EXPECT_EQ(CustomEconomy_TrySpendBp(CUSTOM_ECON_CAT_MOVE_EDIT, 0u, &spentBp), TRUE);
    EXPECT_EQ(spentBp, 0u);

    CustomSave_InitDefaults();
}

TEST("CustomEconomy scales training BP across 4 species rank bands and guards invalid species")
{
    /* Rank band classification: F..D -> LOW (0.5x), C..B -> MID (1.0x), A..S -> HIGH (1.5x), SS..EX -> TOP (2.0x). */
    EXPECT_EQ(CustomEconomy_GetTrainingRankBand(SPECIES_UNOWN), CUSTOM_ECON_RANK_BAND_LOW);
    EXPECT_EQ(CustomEconomy_GetTrainingRankBand(SPECIES_LEDIAN), CUSTOM_ECON_RANK_BAND_LOW);
    EXPECT_EQ(CustomEconomy_GetTrainingRankBand(SPECIES_CHARIZARD), CUSTOM_ECON_RANK_BAND_MID);
    EXPECT_EQ(CustomEconomy_GetTrainingRankBand(SPECIES_INCINEROAR), CUSTOM_ECON_RANK_BAND_HIGH);
    EXPECT_EQ(CustomEconomy_GetTrainingRankBand(SPECIES_MEWTWO), CUSTOM_ECON_RANK_BAND_TOP);
    EXPECT_EQ(CustomEconomy_GetTrainingRankBand(SPECIES_KORAIDON), CUSTOM_ECON_RANK_BAND_TOP);
    EXPECT_EQ(CustomEconomy_GetTrainingRankBand(SPECIES_NONE), CUSTOM_ECON_RANK_BAND_MID);
    EXPECT_EQ(CustomEconomy_GetTrainingRankBand(NUM_SPECIES), CUSTOM_ECON_RANK_BAND_MID);

    /* Ceiling half-step scaling across baseline unit prices (1, 2, 3, 5 BP). */
    EXPECT_EQ(CustomEconomy_ScaleTrainingBpForSpecies(0u, SPECIES_KORAIDON), 0u);

    EXPECT_EQ(CustomEconomy_ScaleTrainingBpForSpecies(1u, SPECIES_LEDIAN), 1u);
    EXPECT_EQ(CustomEconomy_ScaleTrainingBpForSpecies(2u, SPECIES_LEDIAN), 1u);
    EXPECT_EQ(CustomEconomy_ScaleTrainingBpForSpecies(3u, SPECIES_LEDIAN), 2u);
    EXPECT_EQ(CustomEconomy_ScaleTrainingBpForSpecies(5u, SPECIES_LEDIAN), 3u);

    EXPECT_EQ(CustomEconomy_ScaleTrainingBpForSpecies(1u, SPECIES_CHARIZARD), 1u);
    EXPECT_EQ(CustomEconomy_ScaleTrainingBpForSpecies(2u, SPECIES_CHARIZARD), 2u);
    EXPECT_EQ(CustomEconomy_ScaleTrainingBpForSpecies(3u, SPECIES_CHARIZARD), 3u);
    EXPECT_EQ(CustomEconomy_ScaleTrainingBpForSpecies(5u, SPECIES_CHARIZARD), 5u);

    EXPECT_EQ(CustomEconomy_ScaleTrainingBpForSpecies(1u, SPECIES_INCINEROAR), 2u);
    EXPECT_EQ(CustomEconomy_ScaleTrainingBpForSpecies(2u, SPECIES_INCINEROAR), 3u);
    EXPECT_EQ(CustomEconomy_ScaleTrainingBpForSpecies(3u, SPECIES_INCINEROAR), 5u);
    EXPECT_EQ(CustomEconomy_ScaleTrainingBpForSpecies(5u, SPECIES_INCINEROAR), 8u);

    EXPECT_EQ(CustomEconomy_ScaleTrainingBpForSpecies(1u, SPECIES_KORAIDON), 2u);
    EXPECT_EQ(CustomEconomy_ScaleTrainingBpForSpecies(2u, SPECIES_KORAIDON), 4u);
    EXPECT_EQ(CustomEconomy_ScaleTrainingBpForSpecies(3u, SPECIES_KORAIDON), 6u);
    EXPECT_EQ(CustomEconomy_ScaleTrainingBpForSpecies(5u, SPECIES_KORAIDON), 10u);
}

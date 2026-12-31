#ifndef GUARD_CUSTOM_ECONOMY_H
#define GUARD_CUSTOM_ECONOMY_H

#include "global.h"
#include "constants/species.h"
#include "custom/save_data.h"

/*
 * Dual-currency economy layer for Poketopia.
 *
 * Currency split (strict 2-currency contract):
 * - Vanilla Money (gSaveBlock1Ptr->money): Pokemon Scout (Gacha & Direct).
 * - Existing Colosseum BP (gSaveBlock3Ptr->custom.colosseum.battlePoints, 0..9999):
 *   Item Packs (HPT7), Move Editor (HPT4), and Status Editor (HPT3).
 *
 * Per-category pricing and free-mode toggles:
 * - Each spending category owns an independent bit in CustomSaveData.customFlags[]
 *   (bits 16..19, default 0 = PAID, 1 = FREE) without altering SaveBlock3 size (404 B)
 *   or CUSTOM_SAVE_VERSION (5u).
 * - When CUSTOM_SAVE_FLAG_COLOSSEUM_SANDBOX_UNLOCK (bit 11) is ON, every category
 *   resolves as FREE (0 cost) without mutating individual category bits.
 * - All provisional Money / BP prices live in a single ROM const table returned by
 *   CustomEconomy_GetPrices() so future balance tuning edits only one place.
 */

#define CUSTOM_ECONOMY_SCOUT_TIER_COUNT   4u
#define CUSTOM_ECONOMY_SCOUT_RARITY_COUNT 4u

/*
 * Spending categories that own independent price tables and free-mode toggles.
 */
enum CustomEconomyCategory
{
    CUSTOM_ECON_CAT_SCOUT = 0,      /* Money: Gacha & Direct Scout (customFlags bit 16) */
    CUSTOM_ECON_CAT_MOVE_EDIT = 1,  /* BP: HPT4 Move Editor commit billing (customFlags bit 17) */
    CUSTOM_ECON_CAT_STATE_EDIT = 2, /* BP: HPT3 Status Editor commit billing (customFlags bit 18) */
    CUSTOM_ECON_CAT_ITEM_PACK = 3,  /* BP: HPT7 Item Packs sShopDefs[0..11] (customFlags bit 19) */
    CUSTOM_ECON_CAT_COUNT = 4,
};

/*
 * 4 species-rank bands used to scale HPT3/HPT4 functional training BP costs
 * via half-unit multipliers ((band + 1) / 2 = 0.5x / 1.0x / 1.5x / 2.0x).
 */
enum CustomEconomyRankBand
{
    CUSTOM_ECON_RANK_BAND_LOW   = 0, /* Macro F..D   (0.5x, ceiling) */
    CUSTOM_ECON_RANK_BAND_MID   = 1, /* Macro C..B   (1.0x, baseline) */
    CUSTOM_ECON_RANK_BAND_HIGH  = 2, /* Macro A..S   (1.5x, ceiling) */
    CUSTOM_ECON_RANK_BAND_TOP   = 3, /* Macro SS..EX (2.0x) */
    CUSTOM_ECON_RANK_BAND_COUNT = 4,
};

/*
 * Centralized ROM const price table (provisional initial tuning values).
 * Adjust values in sEconomyPrices (src/custom_economy.c) without touching callers.
 */
struct CustomEconomyPrices
{
    /* Money prices for Gacha Scout by tier [0..3]. */
    u32 gachaCostByTier[CUSTOM_ECONOMY_SCOUT_TIER_COUNT];
    /* Money prices for Direct Scout by rarity [N=0, R=1, SR=2, UR=3]. */
    u32 directCostByRarity[CUSTOM_ECONOMY_SCOUT_RARITY_COUNT];

    /* BP unit prices for HPT4 Move Editor (commit-time diff billing). */
    u16 moveTeachPerSlotBp; /* Teaching / replacing a move in a slot (forget & reorder = 0 BP). */
    u16 movePpMaxPerSlotBp; /* Raising PP bonus above the session snapshot. */

    /* BP unit prices for HPT3 Status Editor (commit-time diff billing). */
    u16 stateEvSpreadBp;    /* Flat fee once if any of the 6 EV/ability-point fields changed. */
    u16 stateNatureBp;      /* Changing hidden nature (mint). */
    u16 stateAbilityBp;     /* Changing ability slot. */
    u16 stateTeraTypeBp;    /* Changing Tera type. */
    u16 stateIvPerStatBp;   /* Per-stat fee when IV lock is OFF and an IV changed. */
    u16 stateLevelBp;       /* Flat fee when Level lock is OFF and level changed. */
    u16 stateDynamaxBp;     /* Changing Dynamax level (0 <-> 10). */
    u16 stateGmaxBp;        /* Toggling Gigantamax factor. */
    u16 stateCosmeticBp;    /* Per-field fee for ball, friendship, or gender changes. */
};

/*
 * Returns the read-only pointer to the centralized ROM const price table.
 *
 * Returns:
 *   Non-NULL pointer to static const struct CustomEconomyPrices.
 */
const struct CustomEconomyPrices *CustomEconomy_GetPrices(void);

/*
 * Reports whether the global Sandbox Unlock flag (customFlags bit 11) is active,
 * which overrides all economy categories to FREE (0 cost).
 *
 * Returns:
 *   TRUE when CustomSave_IsValid() and bit 11 is set; FALSE otherwise.
 */
bool32 CustomEconomy_IsSandboxAllFree(void);

/*
 * Reads the persisted per-category free flag (bits 16..19) WITHOUT applying the
 * global Sandbox override. Intended for Option Menu toggle display and persistence.
 *
 * Params:
 *   category - Target enum CustomEconomyCategory [0..CUSTOM_ECON_CAT_COUNT-1].
 * Returns:
 *   TRUE if CustomSave_IsValid() and the category's own free bit is 1; FALSE
 *   if SaveBlock3 is invalid, category is out of range, or the bit is 0.
 */
bool32 CustomEconomy_GetCategoryFreeFlag(enum CustomEconomyCategory category);

/*
 * Sets or clears a category's individual free flag (bits 16..19) in SaveBlock3.
 *
 * Params:
 *   category    - Target enum CustomEconomyCategory [0..CUSTOM_ECON_CAT_COUNT-1].
 *   freeEnabled - TRUE sets the category FREE (bit = 1); FALSE sets PAID (bit = 0).
 * Preconditions:
 *   gSaveBlock3Ptr points to valid SaveBlock3 storage; initializes defaults if
 *   CustomSave_IsValid() is FALSE. No-op when category is out of range.
 */
void CustomEconomy_SetCategoryFreeFlag(enum CustomEconomyCategory category, bool32 freeEnabled);

/*
 * Reports whether spending in `category` is effectively free right now.
 * Returns TRUE if either Sandbox Unlock (bit 11) OR the category's free bit is set.
 *
 * Params:
 *   category - Target enum CustomEconomyCategory.
 * Returns:
 *   TRUE if effective cost is 0; FALSE if normal currency billing applies or
 *   SaveBlock3 is invalid / category is out of range.
 */
bool32 CustomEconomy_IsCategoryFree(enum CustomEconomyCategory category);

/*
 * Packs effective free states for all 4 categories into bits 0..3 for HD packets
 * (bit c == 1 iff CustomEconomy_IsCategoryFree(c) is TRUE).
 *
 * Returns:
 *   4-bit bitmask in [0x00..0x0F].
 */
u8 CustomEconomy_GetEffectiveFreeMask(void);

/*
 * Computes the effective Money cost for `category` after applying free overrides.
 *
 * Params:
 *   category - Spending category.
 *   baseCost - Nominal cost in yen.
 * Returns:
 *   0 if CustomEconomy_IsCategoryFree(category) is TRUE; otherwise baseCost.
 */
u32 CustomEconomy_GetEffectiveMoneyCost(enum CustomEconomyCategory category, u32 baseCost);

/*
 * Computes the effective BP cost for `category` after applying free overrides.
 *
 * Params:
 *   category - Spending category.
 *   baseCost - Nominal cost in BP.
 * Returns:
 *   0 if CustomEconomy_IsCategoryFree(category) is TRUE; otherwise baseCost.
 */
u16 CustomEconomy_GetEffectiveBpCost(enum CustomEconomyCategory category, u16 baseCost);

/*
 * Reads the player's decrypted vanilla Money balance from SaveBlock1.
 *
 * Returns:
 *   Current Money in [0..MAX_MONEY].
 */
u32 CustomEconomy_GetMoney(void);

/*
 * Checks whether the player can pay `baseCost` yen under `category` (accounting
 * for free-mode overrides) without mutating balance.
 *
 * Params:
 *   category - Spending category.
 *   baseCost - Nominal Money cost.
 * Returns:
 *   TRUE if effective cost is 0 or player Money >= effective cost; FALSE otherwise.
 */
bool32 CustomEconomy_CanAffordMoney(enum CustomEconomyCategory category, u32 baseCost);

/*
 * Atomically checks and deducts Money for `category` with underflow protection.
 *
 * Params:
 *   category - Spending category.
 *   baseCost - Nominal Money cost.
 *   outSpent - Optional output receiving actual yen deducted (0 when free or failed).
 * Returns:
 *   TRUE if free or deduction succeeded; FALSE when balance is insufficient (balance unchanged).
 */
bool32 CustomEconomy_TrySpendMoney(enum CustomEconomyCategory category, u32 baseCost, u32 *outSpent);

/*
 * Adds Money to the player's vanilla balance (clamped at MAX_MONEY by AddMoney).
 *
 * Params:
 *   amount - Yen to add (0 is a no-op).
 */
void CustomEconomy_AddMoney(u32 amount);

/*
 * Reads the player's current spendable BP from SaveBlock3 without mutating an
 * uninitialized SaveBlock3.
 *
 * Returns:
 *   Current BP in [0..CUSTOM_COLOSSEUM_MAX_BP], or 0 when CustomSave_IsValid() is FALSE.
 */
u16 CustomEconomy_GetBp(void);

/*
 * Checks whether the player can pay `baseCost` BP under `category` (accounting
 * for free-mode overrides) without mutating balance.
 *
 * Params:
 *   category - Spending category.
 *   baseCost - Nominal BP cost.
 * Returns:
 *   TRUE if effective cost is 0 or player BP >= effective cost; FALSE otherwise.
 */
bool32 CustomEconomy_CanAffordBp(enum CustomEconomyCategory category, u16 baseCost);

/*
 * Atomically checks and deducts BP for `category` with underflow protection.
 *
 * Params:
 *   category - Spending category.
 *   baseCost - Nominal BP cost.
 *   outSpent - Optional output receiving actual BP deducted (0 when free or failed).
 * Returns:
 *   TRUE if free or deduction succeeded; FALSE when SaveBlock3 is invalid (for cost > 0)
 *   or balance is insufficient (balance unchanged).
 */
bool32 CustomEconomy_TrySpendBp(enum CustomEconomyCategory category, u16 baseCost, u16 *outSpent);

/*
 * Maps a species into one of the 4 training BP rank bands (F..D=0.5x, C..B=1.0x,
 * A..S=1.5x, SS..EX=2.0x) using CustomSpeciesRank_GetMacroTier().
 *
 * Params:
 *   species - Target species enum ID.
 * Returns:
 *   enum CustomEconomyRankBand in [0..3]; defaults safely to CUSTOM_ECON_RANK_BAND_MID
 *   for SPECIES_NONE, out-of-range IDs, or when CUSTOM_SPECIES_RANK is disabled.
 */
enum CustomEconomyRankBand CustomEconomy_GetTrainingRankBand(enum Species species);

/*
 * Scales a baseline (C..B = 1.0x) HPT3/HPT4 functional training BP unit price
 * for `species` using ceiling half-step arithmetic ((baseBp * (band + 1) + 1) / 2).
 * Cosmetic changes (ball, friendship, gender) are intentionally NOT passed here.
 *
 * Params:
 *   baseBp  - Baseline BP unit cost from CustomEconomy_GetPrices().
 *   species - Target Pokemon species enum ID.
 * Returns:
 *   0 when baseBp == 0; otherwise ceiling-scaled BP clamped at CUSTOM_COLOSSEUM_MAX_BP.
 */
u16 CustomEconomy_ScaleTrainingBpForSpecies(u16 baseBp, enum Species species);

/*
 * Grants BP into SaveBlock3 (saturating at CUSTOM_COLOSSEUM_MAX_BP and tracking
 * lifetimeBp consistently with CustomColosseum_AddBp).
 *
 * Params:
 *   amount - BP to grant (0 is a no-op).
 */
void CustomEconomy_AddBp(u16 amount);

#endif // GUARD_CUSTOM_ECONOMY_H

#include "global.h"
#include "battle_gimmick.h"
#include "constants/form_change_types.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "custom/species_rank.h"
#include "pokemon.h"

STATIC_ASSERT(CUSTOM_SPECIES_RANK_GIMMICK_MEGA == (1u << GIMMICK_MEGA), CustomSpeciesRankGimmickMegaBitMismatch);
STATIC_ASSERT(CUSTOM_SPECIES_RANK_GIMMICK_ULTRA == (1u << GIMMICK_ULTRA_BURST), CustomSpeciesRankGimmickUltraBitMismatch);
STATIC_ASSERT(CUSTOM_SPECIES_RANK_GIMMICK_Z == (1u << GIMMICK_Z_MOVE), CustomSpeciesRankGimmickZBitMismatch);
STATIC_ASSERT(CUSTOM_SPECIES_RANK_GIMMICK_DYNAMAX == (1u << GIMMICK_DYNAMAX), CustomSpeciesRankGimmickDynamaxBitMismatch);
STATIC_ASSERT(CUSTOM_SPECIES_RANK_GIMMICK_TERA == (1u << GIMMICK_TERA), CustomSpeciesRankGimmickTeraBitMismatch);

#if CUSTOM_SPECIES_RANK

#include "data/custom/generated_species_rank.h"

STATIC_ASSERT(ARRAY_COUNT(sCustomSpeciesCostQuarter) == NUM_SPECIES, CustomSpeciesCostQuarterLengthMismatch);
STATIC_ASSERT(ARRAY_COUNT(sCustomSpeciesBaseMaxCost) == NUM_SPECIES, CustomSpeciesBaseMaxCostLengthMismatch);
STATIC_ASSERT(ARRAY_COUNT(sCustomSpeciesBaseCost) == CUSTOM_SPECIES_RANK_BASE_COUNT, CustomSpeciesBaseCostCountMismatch);
STATIC_ASSERT(ARRAY_COUNT(sCustomSpeciesGimmickBonus) == CUSTOM_SPECIES_RANK_BASE_COUNT, CustomSpeciesGimmickCtxCountMismatch);
STATIC_ASSERT(ARRAY_COUNT(sCustomSpeciesGimmickBonus[0]) == CUSTOM_SPECIES_RANK_GIDX_COUNT, CustomSpeciesGimmickKindCountMismatch);
STATIC_ASSERT(ARRAY_COUNT(sCustomSpeciesGimmickBonus[0][0]) == NUM_SPECIES, CustomSpeciesGimmickSpeciesLengthMismatch);
STATIC_ASSERT(ARRAY_COUNT(sCustomSpeciesRankFlags) == NUM_SPECIES, CustomSpeciesRankFlagsLengthMismatch);

/*
 * Static ROM 16-level fine tier label strings indexed by enum CustomSpeciesTier.
 */
static const char *const sTierLabels[CUSTOM_SPECIES_TIER_COUNT] =
{
    [CUSTOM_SPECIES_TIER_F]        = "F",
    [CUSTOM_SPECIES_TIER_E_MINUS]  = "E-",
    [CUSTOM_SPECIES_TIER_E_PLUS]   = "E+",
    [CUSTOM_SPECIES_TIER_D_MINUS]  = "D-",
    [CUSTOM_SPECIES_TIER_D_PLUS]   = "D+",
    [CUSTOM_SPECIES_TIER_C_MINUS]  = "C-",
    [CUSTOM_SPECIES_TIER_C_PLUS]   = "C+",
    [CUSTOM_SPECIES_TIER_B_MINUS]  = "B-",
    [CUSTOM_SPECIES_TIER_B_PLUS]   = "B+",
    [CUSTOM_SPECIES_TIER_A_MINUS]  = "A-",
    [CUSTOM_SPECIES_TIER_A_PLUS]   = "A+",
    [CUSTOM_SPECIES_TIER_S_MINUS]  = "S-",
    [CUSTOM_SPECIES_TIER_S_PLUS]   = "S+",
    [CUSTOM_SPECIES_TIER_SS_MINUS] = "SS-",
    [CUSTOM_SPECIES_TIER_SS_PLUS]  = "SS+",
    [CUSTOM_SPECIES_TIER_EX]       = "EX",
};

/*
 * Static ROM 9-bucket macro tier label strings indexed by enum CustomSpeciesMacroTier.
 */
static const char *const sMacroTierLabels[CUSTOM_SPECIES_MACRO_COUNT] =
{
    [CUSTOM_SPECIES_MACRO_F]  = "F",
    [CUSTOM_SPECIES_MACRO_E]  = "E",
    [CUSTOM_SPECIES_MACRO_D]  = "D",
    [CUSTOM_SPECIES_MACRO_C]  = "C",
    [CUSTOM_SPECIES_MACRO_B]  = "B",
    [CUSTOM_SPECIES_MACRO_A]  = "A",
    [CUSTOM_SPECIES_MACRO_S]  = "S",
    [CUSTOM_SPECIES_MACRO_SS] = "SS",
    [CUSTOM_SPECIES_MACRO_EX] = "EX",
};

/*
 * Fractional suffixes for quarter-point remainders (costQuarter % 4u) with trailing zeros omitted.
 */
static const char *const sQuarterFractionSuffixes[CUSTOM_SPECIES_COST_UNIT] =
{
    [0] = "",
    [1] = ".25",
    [2] = ".5",
    [3] = ".75",
};

/*
 * Reads a const Pokemon's species without mutating encrypted BoxPokemon storage.
 */
static enum Species ReadMonSpeciesConstSafe(const struct Pokemon *mon)
{
    // Copy BoxPokemon to the stack because GetBoxMonData decrypts/re-encrypts in place.
    struct BoxPokemon boxCopy = mon->box;

    // Treat empty slots, Eggs, and Bad Eggs as SPECIES_NONE so they contribute zero cost.
    if (!GetBoxMonData(&boxCopy, MON_DATA_SANITY_HAS_SPECIES)
     || GetBoxMonData(&boxCopy, MON_DATA_SANITY_IS_EGG)
     || GetBoxMonData(&boxCopy, MON_DATA_SANITY_IS_BAD_EGG))
        return SPECIES_NONE;

    return GetBoxMonData(&boxCopy, MON_DATA_SPECIES);
}

/*
 * Resolves held Mega Stone / Primal Orb / Ultranecrozium Z / Dragon Ascent /
 * Rusted Sword & Shield transformations for live party cost evaluation without
 * mutating const Pokemon storage.
 */
enum Species CustomSpeciesRank_ResolveMonCostSpecies(const struct Pokemon *mon, u8 allowedGimmickMask)
{
    struct BoxPokemon boxCopy;
    enum Species species;
    enum Item heldItem;
    enum Move moves[MAX_MON_MOVES];
    const struct FormChange *changes;
    u32 i;
    u32 m;

    if (mon == NULL)
        return SPECIES_NONE;

    boxCopy = mon->box;
    if (!GetBoxMonData(&boxCopy, MON_DATA_SANITY_HAS_SPECIES)
     || GetBoxMonData(&boxCopy, MON_DATA_SANITY_IS_EGG)
     || GetBoxMonData(&boxCopy, MON_DATA_SANITY_IS_BAD_EGG))
        return SPECIES_NONE;

    species = (enum Species)GetBoxMonData(&boxCopy, MON_DATA_SPECIES);
    if (species == SPECIES_NONE || (u32)species >= NUM_SPECIES)
        return SPECIES_NONE;

    heldItem = (enum Item)GetBoxMonData(&boxCopy, MON_DATA_HELD_ITEM);
    for (m = 0; m < MAX_MON_MOVES; m++)
        moves[m] = (enum Move)GetBoxMonData(&boxCopy, MON_DATA_MOVE1 + m);

    changes = GetSpeciesFormChanges(species);
    if (changes == NULL)
        return species;

    for (i = 0; changes[i].method != FORM_CHANGE_TERMINATOR; i++)
    {
        switch (changes[i].method)
        {
        case FORM_CHANGE_BATTLE_MEGA_EVOLUTION_ITEM:
        case FORM_CHANGE_BATTLE_PRIMAL_REVERSION:
            if ((allowedGimmickMask & CUSTOM_SPECIES_RANK_GIMMICK_MEGA) != 0u
             && heldItem != ITEM_NONE
             && changes[i].param1 == (u16)heldItem
             && changes[i].targetSpecies < NUM_SPECIES)
                return changes[i].targetSpecies;
            break;
        case FORM_CHANGE_BATTLE_MEGA_EVOLUTION_MOVE:
            if ((allowedGimmickMask & CUSTOM_SPECIES_RANK_GIMMICK_MEGA) != 0u
             && changes[i].targetSpecies < NUM_SPECIES)
            {
                for (m = 0; m < MAX_MON_MOVES; m++)
                {
                    if (moves[m] != MOVE_NONE && changes[i].param1 == (u16)moves[m])
                        return changes[i].targetSpecies;
                }
            }
            break;
        case FORM_CHANGE_BATTLE_ULTRA_BURST:
            if ((allowedGimmickMask & (CUSTOM_SPECIES_RANK_GIMMICK_ULTRA | CUSTOM_SPECIES_RANK_GIMMICK_Z)) != 0u
             && heldItem != ITEM_NONE
             && changes[i].param1 == (u16)heldItem
             && changes[i].targetSpecies < NUM_SPECIES)
                return changes[i].targetSpecies;
            break;
        case FORM_CHANGE_BEGIN_BATTLE:
            if (heldItem != ITEM_NONE
             && changes[i].param1 == (u16)heldItem
             && changes[i].targetSpecies < NUM_SPECIES)
                return changes[i].targetSpecies;
            break;
        default:
            break;
        }
    }

    // 2-hop Mega resolution (e.g. Zygarde 50%/10% Power Construct -> Complete -> Mega Zygarde with Zygardite).
    if ((allowedGimmickMask & CUSTOM_SPECIES_RANK_GIMMICK_MEGA) != 0u && heldItem != ITEM_NONE)
    {
        for (i = 0; changes[i].method != FORM_CHANGE_TERMINATOR; i++)
        {
            if (changes[i].method == FORM_CHANGE_BATTLE_HP_PERCENT_TURN_END
             && changes[i].targetSpecies != species
             && changes[i].targetSpecies < NUM_SPECIES)
            {
                const struct FormChange *hop = GetSpeciesFormChanges(changes[i].targetSpecies);
                u32 j;
                if (hop == NULL)
                    continue;
                for (j = 0; hop[j].method != FORM_CHANGE_TERMINATOR; j++)
                {
                    if (hop[j].method == FORM_CHANGE_BATTLE_MEGA_EVOLUTION_ITEM
                     && hop[j].param1 == (u16)heldItem
                     && hop[j].targetSpecies < NUM_SPECIES)
                        return hop[j].targetSpecies;
                }
            }
        }
    }

    return species;
}

u8 CustomSpeciesRank_GetMonCostQuarterForContext(const struct Pokemon *mon, bool32 isDoubles, bool32 isInverse, u8 allowedGimmickMask)
{
    enum Species effSpecies = CustomSpeciesRank_ResolveMonCostSpecies(mon, allowedGimmickMask);

    if (effSpecies == SPECIES_NONE)
        return 0;

    return CustomSpeciesRank_GetCostQuarterForContext(effSpecies, isDoubles, isInverse, allowedGimmickMask);
}

/*
 * Normalizes an upstream enum Gimmick bitmask into the 4-bit table mask
 * (MEGA -> bit 0, Z|ULTRA -> bit 1, DYNAMAX -> bit 2, TERA -> bit 3).
 */
static u8 NormalizeGimmickMask(u8 allowedGimmickMask)
{
    u8 norm = 0;

    if ((allowedGimmickMask & CUSTOM_SPECIES_RANK_GIMMICK_MEGA) != 0u)
        norm |= CUSTOM_SPECIES_RANK_NORM_MEGA;
    if ((allowedGimmickMask & (CUSTOM_SPECIES_RANK_GIMMICK_Z | CUSTOM_SPECIES_RANK_GIMMICK_ULTRA)) != 0u)
        norm |= CUSTOM_SPECIES_RANK_NORM_Z;
    if ((allowedGimmickMask & CUSTOM_SPECIES_RANK_GIMMICK_DYNAMAX) != 0u)
        norm |= CUSTOM_SPECIES_RANK_NORM_DYNAMAX;
    if ((allowedGimmickMask & CUSTOM_SPECIES_RANK_GIMMICK_TERA) != 0u)
        norm |= CUSTOM_SPECIES_RANK_NORM_TERA;

    return norm;
}

/*
 * Binary-searches the species-sorted rule override table for the first matching
 * highest-specificity override entry.
 */
static bool32 TryFindRuleOverride(enum Species species, bool32 isDoubles, bool32 isInverse, u8 normMask, u8 *outCost)
{
    u32 lo = 0;
    u32 hi = CUSTOM_SPECIES_RULE_OVERRIDE_COUNT;
    u32 i;
    u8 fmtVal = isDoubles ? 2u : 1u;
    u8 invVal = isInverse ? 2u : 1u;

    if (CUSTOM_SPECIES_RULE_OVERRIDE_COUNT == 0u)
        return FALSE;

    // Lower-bound binary search locates the first row for `species` (sorted by specificity desc).
    while (lo < hi)
    {
        u32 mid = lo + ((hi - lo) >> 1);
        if (sCustomSpeciesRuleOverrides[mid].species < (u16)species)
            lo = mid + 1u;
        else
            hi = mid;
    }

    // Scan contiguous rows for `species`; first match has the highest specificity.
    for (i = lo; i < CUSTOM_SPECIES_RULE_OVERRIDE_COUNT && sCustomSpeciesRuleOverrides[i].species == (u16)species; i++)
    {
        const struct CustomSpeciesRuleOverride *row = &sCustomSpeciesRuleOverrides[i];

        if (row->formatFilter != 0u && row->formatFilter != fmtVal)
            continue;
        if (row->inverseFilter != 0u && row->inverseFilter != invVal)
            continue;
        if ((row->requiredGimmicks & normMask) != row->requiredGimmicks)
            continue;

        *outCost = row->costQuarter;
        return TRUE;
    }

    return FALSE;
}

u8 CustomSpeciesRank_GetCostQuarter(enum Species species)
{
    // Guard SPECIES_NONE and out-of-range IDs (including SPECIES_EGG == NUM_SPECIES).
    if (species == SPECIES_NONE || species >= NUM_SPECIES)
        return 0;

    return sCustomSpeciesCostQuarter[species];
}

u8 CustomSpeciesRank_GetBaseCostQuarter(enum Species species)
{
    if (species == SPECIES_NONE || species >= NUM_SPECIES)
        return 0;

    return sCustomSpeciesBaseMaxCost[species];
}

u8 CustomSpeciesRank_GetCostQuarterForContext(enum Species species, bool32 isDoubles, bool32 isInverse, u8 allowedGimmickMask)
{
    u8 baseIdx;
    u8 baseCost;
    s32 best;
    u8 normMask;
    u8 gIdx;
    u8 ovrCost = 0;

    if (species == SPECIES_NONE || species >= NUM_SPECIES)
        return 0;

    baseIdx = (u8)((isInverse ? 2u : 0u) + (isDoubles ? 1u : 0u));
    baseCost = sCustomSpeciesBaseCost[baseIdx][species];
    if (baseCost == 0u)
        return 0;

    normMask = NormalizeGimmickMask(allowedGimmickMask);
    best = (normMask == 0u) ? (s32)baseCost : -1000;

    // Combine base cost with the highest enabled gimmick delta from the context-separated
    // [baseIdx][gIdx] table (S_NORMAL, D_NORMAL, S_INVERSE, D_INVERSE x MEGA, Z, DYNAMAX, TERA).
    // Deltas are signed to support negative meta regressions (e.g. Dynamax anti-phazing or Tera counterplay).
    for (gIdx = 0; gIdx < CUSTOM_SPECIES_RANK_GIDX_COUNT; gIdx++)
    {
        if ((normMask & (u8)(1u << gIdx)) != 0u)
        {
            s32 bonus = (s32)sCustomSpeciesGimmickBonus[baseIdx][gIdx][species];
            s32 cand = (s32)baseCost + bonus;

            if (cand > best)
                best = cand;
        }
    }

    // Apply explicit rule-context exception override when present.
    if (TryFindRuleOverride(species, isDoubles, isInverse, normMask, &ovrCost))
        best = (s32)ovrCost;

    if (best < CUSTOM_SPECIES_COST_MIN)
        best = CUSTOM_SPECIES_COST_MIN;
    if (best > CUSTOM_SPECIES_COST_MAX)
        best = CUSTOM_SPECIES_COST_MAX;

    return (u8)best;
}

enum CustomSpeciesTier CustomSpeciesRank_GetTierFromCost(u8 costQuarter)
{
    // Map contiguous quarter-point cost bands across all 16 fine tiers (F .. EX).
    if (costQuarter <= 2u)
        return CUSTOM_SPECIES_TIER_F;
    if (costQuarter <= 4u)
        return CUSTOM_SPECIES_TIER_E_MINUS;
    if (costQuarter <= 6u)
        return CUSTOM_SPECIES_TIER_E_PLUS;
    if (costQuarter <= 8u)
        return CUSTOM_SPECIES_TIER_D_MINUS;
    if (costQuarter <= 10u)
        return CUSTOM_SPECIES_TIER_D_PLUS;
    if (costQuarter <= 12u)
        return CUSTOM_SPECIES_TIER_C_MINUS;
    if (costQuarter <= 14u)
        return CUSTOM_SPECIES_TIER_C_PLUS;
    if (costQuarter <= 16u)
        return CUSTOM_SPECIES_TIER_B_MINUS;
    if (costQuarter <= 18u)
        return CUSTOM_SPECIES_TIER_B_PLUS;
    if (costQuarter <= 20u)
        return CUSTOM_SPECIES_TIER_A_MINUS;
    if (costQuarter <= 22u)
        return CUSTOM_SPECIES_TIER_A_PLUS;
    if (costQuarter <= 24u)
        return CUSTOM_SPECIES_TIER_S_MINUS;
    if (costQuarter <= 26u)
        return CUSTOM_SPECIES_TIER_S_PLUS;
    if (costQuarter <= 29u)
        return CUSTOM_SPECIES_TIER_SS_MINUS;
    if (costQuarter <= 32u)
        return CUSTOM_SPECIES_TIER_SS_PLUS;

    return CUSTOM_SPECIES_TIER_EX;
}

enum CustomSpeciesMacroTier CustomSpeciesRank_GetMacroTierFromCost(u8 costQuarter)
{
    // Map contiguous quarter-point cost bands across all 9 macro buckets (F .. EX).
    if (costQuarter <= 2u)
        return CUSTOM_SPECIES_MACRO_F;
    if (costQuarter <= 6u)
        return CUSTOM_SPECIES_MACRO_E;
    if (costQuarter <= 10u)
        return CUSTOM_SPECIES_MACRO_D;
    if (costQuarter <= 14u)
        return CUSTOM_SPECIES_MACRO_C;
    if (costQuarter <= 18u)
        return CUSTOM_SPECIES_MACRO_B;
    if (costQuarter <= 22u)
        return CUSTOM_SPECIES_MACRO_A;
    if (costQuarter <= 26u)
        return CUSTOM_SPECIES_MACRO_S;
    if (costQuarter <= 32u)
        return CUSTOM_SPECIES_MACRO_SS;

    return CUSTOM_SPECIES_MACRO_EX;
}

enum CustomSpeciesMacroTier CustomSpeciesRank_GetMacroTierFromTier(enum CustomSpeciesTier tier)
{
    static const u8 sFineToMacro[CUSTOM_SPECIES_TIER_COUNT] =
    {
        [CUSTOM_SPECIES_TIER_F]        = CUSTOM_SPECIES_MACRO_F,
        [CUSTOM_SPECIES_TIER_E_MINUS]  = CUSTOM_SPECIES_MACRO_E,
        [CUSTOM_SPECIES_TIER_E_PLUS]   = CUSTOM_SPECIES_MACRO_E,
        [CUSTOM_SPECIES_TIER_D_MINUS]  = CUSTOM_SPECIES_MACRO_D,
        [CUSTOM_SPECIES_TIER_D_PLUS]   = CUSTOM_SPECIES_MACRO_D,
        [CUSTOM_SPECIES_TIER_C_MINUS]  = CUSTOM_SPECIES_MACRO_C,
        [CUSTOM_SPECIES_TIER_C_PLUS]   = CUSTOM_SPECIES_MACRO_C,
        [CUSTOM_SPECIES_TIER_B_MINUS]  = CUSTOM_SPECIES_MACRO_B,
        [CUSTOM_SPECIES_TIER_B_PLUS]   = CUSTOM_SPECIES_MACRO_B,
        [CUSTOM_SPECIES_TIER_A_MINUS]  = CUSTOM_SPECIES_MACRO_A,
        [CUSTOM_SPECIES_TIER_A_PLUS]   = CUSTOM_SPECIES_MACRO_A,
        [CUSTOM_SPECIES_TIER_S_MINUS]  = CUSTOM_SPECIES_MACRO_S,
        [CUSTOM_SPECIES_TIER_S_PLUS]   = CUSTOM_SPECIES_MACRO_S,
        [CUSTOM_SPECIES_TIER_SS_MINUS] = CUSTOM_SPECIES_MACRO_SS,
        [CUSTOM_SPECIES_TIER_SS_PLUS]  = CUSTOM_SPECIES_MACRO_SS,
        [CUSTOM_SPECIES_TIER_EX]       = CUSTOM_SPECIES_MACRO_EX,
    };

    if ((u32)tier >= CUSTOM_SPECIES_TIER_COUNT)
        return CUSTOM_SPECIES_MACRO_F;

    return (enum CustomSpeciesMacroTier)sFineToMacro[tier];
}

enum CustomSpeciesTier CustomSpeciesRank_GetTier(enum Species species)
{
    return CustomSpeciesRank_GetTierFromCost(CustomSpeciesRank_GetCostQuarter(species));
}

enum CustomSpeciesMacroTier CustomSpeciesRank_GetMacroTier(enum Species species)
{
    return CustomSpeciesRank_GetMacroTierFromCost(CustomSpeciesRank_GetCostQuarter(species));
}

enum CustomSpeciesTier CustomSpeciesRank_GetTierForContext(enum Species species, bool32 isDoubles, bool32 isInverse, u8 allowedGimmickMask)
{
    return CustomSpeciesRank_GetTierFromCost(
        CustomSpeciesRank_GetCostQuarterForContext(species, isDoubles, isInverse, allowedGimmickMask));
}

u8 CustomSpeciesRank_GetFlags(enum Species species)
{
    if (species == SPECIES_NONE || species >= NUM_SPECIES)
        return 0;

    return sCustomSpeciesRankFlags[species];
}

bool32 CustomSpeciesRank_IsScoutEligible(enum Species species)
{
    return (CustomSpeciesRank_GetFlags(species) & CUSTOM_SPECIES_RANK_FLAG_SCOUT_ELIGIBLE) != 0;
}

u16 CustomSpeciesRank_CalcPartyCostQuarter(const struct Pokemon *party, u8 count)
{
    u8 i;
    u16 total = 0;

    if (party == NULL || count == 0)
        return 0;

    for (i = 0; i < count; i++)
    {
        enum Species species = ReadMonSpeciesConstSafe(&party[i]);

        if (species == SPECIES_NONE)
            continue;

        total = (u16)(total + CustomSpeciesRank_GetCostQuarter(species));
    }

    return total;
}

u16 CustomSpeciesRank_CalcPartyCostQuarterForContext(const struct Pokemon *party, u8 count, bool32 isDoubles, bool32 isInverse, u8 allowedGimmickMask)
{
    u8 i;
    u16 total = 0;

    if (party == NULL || count == 0)
        return 0;

    for (i = 0; i < count; i++)
        total = (u16)(total + CustomSpeciesRank_GetMonCostQuarterForContext(&party[i], isDoubles, isInverse, allowedGimmickMask));

    return total;
}

const char *CustomSpeciesRank_GetTierLabelUtf8(enum CustomSpeciesTier tier)
{
    if ((u32)tier >= CUSTOM_SPECIES_TIER_COUNT)
        return "?";

    return sTierLabels[tier];
}

const char *CustomSpeciesRank_GetMacroTierLabelUtf8(enum CustomSpeciesMacroTier macroTier)
{
    if ((u32)macroTier >= CUSTOM_SPECIES_MACRO_COUNT)
        return "?";

    return sMacroTierLabels[macroTier];
}

void CustomSpeciesRank_FormatCostUtf8(u8 costQuarter, char *outBuf, u32 bufSize)
{
    u32 whole = costQuarter / CUSTOM_SPECIES_COST_UNIT;
    u32 rem = costQuarter % CUSTOM_SPECIES_COST_UNIT;
    char revDigits[4];
    char tmp[12];
    u32 digitCount = 0;
    u32 tmpLen = 0;
    const char *suffix;
    u32 suffixIdx = 0;
    u32 outPos = 0;

    if (outBuf == NULL || bufSize == 0)
        return;

    do
    {
        revDigits[digitCount++] = (char)('0' + (whole % 10u));
        whole /= 10u;
    } while (whole > 0u);

    while (digitCount > 0u)
        tmp[tmpLen++] = revDigits[--digitCount];

    suffix = sQuarterFractionSuffixes[rem];
    while (suffix[suffixIdx] != '\0')
        tmp[tmpLen++] = suffix[suffixIdx++];
    tmp[tmpLen] = '\0';

    while (outPos + 1u < bufSize && tmp[outPos] != '\0')
    {
        outBuf[outPos] = tmp[outPos];
        outPos++;
    }
    outBuf[outPos] = '\0';
}

#else // !CUSTOM_SPECIES_RANK

u8 CustomSpeciesRank_GetCostQuarter(enum Species species)
{
    (void)species;
    return 0;
}

u8 CustomSpeciesRank_GetBaseCostQuarter(enum Species species)
{
    (void)species;
    return 0;
}

u8 CustomSpeciesRank_GetCostQuarterForContext(enum Species species, bool32 isDoubles, bool32 isInverse, u8 allowedGimmickMask)
{
    (void)species;
    (void)isDoubles;
    (void)isInverse;
    (void)allowedGimmickMask;
    return 0;
}

enum CustomSpeciesTier CustomSpeciesRank_GetTierFromCost(u8 costQuarter)
{
    (void)costQuarter;
    return CUSTOM_SPECIES_TIER_F;
}

enum CustomSpeciesMacroTier CustomSpeciesRank_GetMacroTierFromCost(u8 costQuarter)
{
    (void)costQuarter;
    return CUSTOM_SPECIES_MACRO_F;
}

enum CustomSpeciesMacroTier CustomSpeciesRank_GetMacroTierFromTier(enum CustomSpeciesTier tier)
{
    (void)tier;
    return CUSTOM_SPECIES_MACRO_F;
}

enum CustomSpeciesTier CustomSpeciesRank_GetTier(enum Species species)
{
    (void)species;
    return CUSTOM_SPECIES_TIER_F;
}

enum CustomSpeciesMacroTier CustomSpeciesRank_GetMacroTier(enum Species species)
{
    (void)species;
    return CUSTOM_SPECIES_MACRO_F;
}

enum CustomSpeciesTier CustomSpeciesRank_GetTierForContext(enum Species species, bool32 isDoubles, bool32 isInverse, u8 allowedGimmickMask)
{
    (void)species;
    (void)isDoubles;
    (void)isInverse;
    (void)allowedGimmickMask;
    return CUSTOM_SPECIES_TIER_F;
}

u8 CustomSpeciesRank_GetFlags(enum Species species)
{
    (void)species;
    return 0;
}

bool32 CustomSpeciesRank_IsScoutEligible(enum Species species)
{
    (void)species;
    return FALSE;
}

enum Species CustomSpeciesRank_ResolveMonCostSpecies(const struct Pokemon *mon, u8 allowedGimmickMask)
{
    (void)mon;
    (void)allowedGimmickMask;
    return SPECIES_NONE;
}

u8 CustomSpeciesRank_GetMonCostQuarterForContext(const struct Pokemon *mon, bool32 isDoubles, bool32 isInverse, u8 allowedGimmickMask)
{
    (void)mon;
    (void)isDoubles;
    (void)isInverse;
    (void)allowedGimmickMask;
    return 0;
}

u16 CustomSpeciesRank_CalcPartyCostQuarter(const struct Pokemon *party, u8 count)
{
    (void)party;
    (void)count;
    return 0;
}

u16 CustomSpeciesRank_CalcPartyCostQuarterForContext(const struct Pokemon *party, u8 count, bool32 isDoubles, bool32 isInverse, u8 allowedGimmickMask)
{
    (void)party;
    (void)count;
    (void)isDoubles;
    (void)isInverse;
    (void)allowedGimmickMask;
    return 0;
}

const char *CustomSpeciesRank_GetTierLabelUtf8(enum CustomSpeciesTier tier)
{
    (void)tier;
    return "?";
}

const char *CustomSpeciesRank_GetMacroTierLabelUtf8(enum CustomSpeciesMacroTier macroTier)
{
    (void)macroTier;
    return "?";
}

void CustomSpeciesRank_FormatCostUtf8(u8 costQuarter, char *outBuf, u32 bufSize)
{
    (void)costQuarter;
    if (outBuf == NULL || bufSize == 0)
        return;
    outBuf[0] = '\0';
}

#endif // CUSTOM_SPECIES_RANK

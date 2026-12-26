#include "global.h"
#include "custom/species_rank.h"
#include "pokemon.h"

#if CUSTOM_SPECIES_RANK

#include "data/custom/generated_species_rank.h"

STATIC_ASSERT(ARRAY_COUNT(sCustomSpeciesCostQuarter) == NUM_SPECIES, CustomSpeciesCostQuarterLengthMismatch);
STATIC_ASSERT(ARRAY_COUNT(sCustomSpeciesRankFlags) == NUM_SPECIES, CustomSpeciesRankFlagsLengthMismatch);

/*
 * Static ROM tier label strings indexed by enum CustomSpeciesTier.
 */
static const char *const sTierLabels[CUSTOM_SPECIES_TIER_COUNT] =
{
    [CUSTOM_SPECIES_TIER_F]  = "F",
    [CUSTOM_SPECIES_TIER_E]  = "E",
    [CUSTOM_SPECIES_TIER_D]  = "D",
    [CUSTOM_SPECIES_TIER_C]  = "C",
    [CUSTOM_SPECIES_TIER_B]  = "B",
    [CUSTOM_SPECIES_TIER_A]  = "A",
    [CUSTOM_SPECIES_TIER_S]  = "S",
    [CUSTOM_SPECIES_TIER_SS] = "SS",
    [CUSTOM_SPECIES_TIER_EX] = "EX",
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

static enum Species ReadMonSpeciesConstSafe(const struct Pokemon *mon)
{
    // Copy BoxPokemon to the stack because GetBoxMonData decrypts/re-encrypts in place.
    struct BoxPokemon boxCopy = mon->box;

    // Treat empty slots, Eggs, and Bad Eggs as SPECIES_NONE so they contribute zero cost.
    if (!GetBoxMonData(&boxCopy, MON_DATA_SANITY_HAS_SPECIES)
     || GetBoxMonData(&boxCopy, MON_DATA_SANITY_IS_EGG)
     || GetBoxMonData(&boxCopy, MON_DATA_SANITY_IS_BAD_EGG))
        return SPECIES_NONE;

    // Return the decrypted species ID for this valid non-egg entry.
    return GetBoxMonData(&boxCopy, MON_DATA_SPECIES);
}

u8 CustomSpeciesRank_GetCostQuarter(enum Species species)
{
    // Guard SPECIES_NONE and out-of-range IDs (including SPECIES_EGG == NUM_SPECIES).
    if (species == SPECIES_NONE || species >= NUM_SPECIES)
        return 0;

    // Return the immutable ROM quarter-point cost (0 if compiled out).
    return sCustomSpeciesCostQuarter[species];
}

enum CustomSpeciesTier CustomSpeciesRank_GetTierFromCost(u8 costQuarter)
{
    // Map contiguous inclusive quarter-point cost bands from F (0..2) up to EX (33..255).
    if (costQuarter <= 2u)
        return CUSTOM_SPECIES_TIER_F;
    if (costQuarter <= 6u)
        return CUSTOM_SPECIES_TIER_E;
    if (costQuarter <= 10u)
        return CUSTOM_SPECIES_TIER_D;
    if (costQuarter <= 14u)
        return CUSTOM_SPECIES_TIER_C;
    if (costQuarter <= 18u)
        return CUSTOM_SPECIES_TIER_B;
    if (costQuarter <= 22u)
        return CUSTOM_SPECIES_TIER_A;
    if (costQuarter <= 26u)
        return CUSTOM_SPECIES_TIER_S;
    if (costQuarter <= 32u)
        return CUSTOM_SPECIES_TIER_SS;

    // All values >= 33 (including out-of-scale values up to 255) clamp into EX tier.
    return CUSTOM_SPECIES_TIER_EX;
}

enum CustomSpeciesTier CustomSpeciesRank_GetTier(enum Species species)
{
    // Delegate through GetCostQuarter so invalid IDs resolve via cost 0 to TIER_F.
    return CustomSpeciesRank_GetTierFromCost(CustomSpeciesRank_GetCostQuarter(species));
}

u8 CustomSpeciesRank_GetFlags(enum Species species)
{
    // Guard SPECIES_NONE and out-of-range IDs (including SPECIES_EGG == NUM_SPECIES).
    if (species == SPECIES_NONE || species >= NUM_SPECIES)
        return 0;

    // Return the immutable ROM rank flag bitmask (0 if compiled out).
    return sCustomSpeciesRankFlags[species];
}

bool32 CustomSpeciesRank_IsScoutEligible(enum Species species)
{
    // Delegate bounds checking to GetFlags and test only the Scout eligibility bit.
    return (CustomSpeciesRank_GetFlags(species) & CUSTOM_SPECIES_RANK_FLAG_SCOUT_ELIGIBLE) != 0;
}

u16 CustomSpeciesRank_CalcPartyCostQuarter(const struct Pokemon *party, u8 count)
{
    u8 i;
    u16 total = 0;

    // NULL party or zero slot count contributes zero total cost.
    if (party == NULL || count == 0)
        return 0;

    // Accumulate costs of valid non-egg entries without mutating caller memory.
    for (i = 0; i < count; i++)
    {
        enum Species species = ReadMonSpeciesConstSafe(&party[i]);

        // Skip empty, Egg, and Bad Egg slots cleanly.
        if (species == SPECIES_NONE)
            continue;

        total = (u16)(total + CustomSpeciesRank_GetCostQuarter(species));
    }

    // Sum fits easily in u16 (max 255 slots * 40 cost = 10200).
    return total;
}

const char *CustomSpeciesRank_GetTierLabelUtf8(enum CustomSpeciesTier tier)
{
    // Cast to u32 so negative or >= COUNT values both fall back safely to "?".
    if ((u32)tier >= CUSTOM_SPECIES_TIER_COUNT)
        return "?";

    // Return the static NUL-terminated ROM label pointer.
    return sTierLabels[tier];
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

    // Ignore NULL destination or zero-capacity buffer.
    if (outBuf == NULL || bufSize == 0)
        return;

    // Extract base-10 digits of the integer part in reverse order without floats.
    do
    {
        revDigits[digitCount++] = (char)('0' + (whole % 10u));
        whole /= 10u;
    } while (whole > 0u);

    // Emit the integer part digits in forward order into the scratch buffer.
    while (digitCount > 0u)
        tmp[tmpLen++] = revDigits[--digitCount];

    // Append concise quarter-point suffix ("", ".25", ".5", or ".75").
    suffix = sQuarterFractionSuffixes[rem];
    while (suffix[suffixIdx] != '\0')
        tmp[tmpLen++] = suffix[suffixIdx++];
    tmp[tmpLen] = '\0';

    // Copy up to bufSize - 1 bytes so outBuf is always NUL-terminated when bufSize > 0.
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
    // Feature disabled fallback always returns 0 cost.
    (void)species;
    return 0;
}

enum CustomSpeciesTier CustomSpeciesRank_GetTierFromCost(u8 costQuarter)
{
    // Feature disabled fallback always returns the lowest tier.
    (void)costQuarter;
    return CUSTOM_SPECIES_TIER_F;
}

enum CustomSpeciesTier CustomSpeciesRank_GetTier(enum Species species)
{
    // Feature disabled fallback always returns the lowest tier.
    (void)species;
    return CUSTOM_SPECIES_TIER_F;
}

u8 CustomSpeciesRank_GetFlags(enum Species species)
{
    // Feature disabled fallback reports no rank flags.
    (void)species;
    return 0;
}

bool32 CustomSpeciesRank_IsScoutEligible(enum Species species)
{
    // Feature disabled fallback excludes all species from Scout pools.
    (void)species;
    return FALSE;
}

u16 CustomSpeciesRank_CalcPartyCostQuarter(const struct Pokemon *party, u8 count)
{
    // Feature disabled fallback always returns 0 total party cost.
    (void)party;
    (void)count;
    return 0;
}

const char *CustomSpeciesRank_GetTierLabelUtf8(enum CustomSpeciesTier tier)
{
    // Feature disabled fallback returns the unknown tier marker.
    (void)tier;
    return "?";
}

void CustomSpeciesRank_FormatCostUtf8(u8 costQuarter, char *outBuf, u32 bufSize)
{
    // Feature disabled fallback ignores NULL/empty buffers.
    (void)costQuarter;
    if (outBuf == NULL || bufSize == 0)
        return;

    // Emit an empty NUL-terminated string when writable space exists.
    outBuf[0] = '\0';
}

#endif // CUSTOM_SPECIES_RANK

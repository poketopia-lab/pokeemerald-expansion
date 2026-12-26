#ifndef GUARD_CUSTOM_SPECIES_RANK_H
#define GUARD_CUSTOM_SPECIES_RANK_H

#include "gba/types.h"
#include "constants/species.h"

struct Pokemon;

/*
 * Quarter-point cost scale constants used by the species rank ROM tables.
 * A unit of 4 corresponds to 1.0 displayed cost points (range 0.25..10.0).
 */
#define CUSTOM_SPECIES_COST_UNIT              4u
#define CUSTOM_SPECIES_COST_MIN               1u
#define CUSTOM_SPECIES_COST_MAX               40u

/*
 * Bitmask flags stored in sCustomSpeciesRankFlags[NUM_SPECIES].
 * Keep these bit definitions synchronized with tools/custom_species_rank/gen_species_rank.py.
 */
#define CUSTOM_SPECIES_RANK_FLAG_SCOUT_ELIGIBLE    (1u << 0)
#define CUSTOM_SPECIES_RANK_FLAG_HAS_OVERRIDE      (1u << 1)
#define CUSTOM_SPECIES_RANK_FLAG_PRE_EVO_EXCEPTION (1u << 2)
#define CUSTOM_SPECIES_RANK_FLAG_FINAL_STAGE       (1u << 3)

/*
 * Coarse rank tiers derived from quarter-point cost values.
 * Zero represents the lowest tier so invalid/out-of-range fallback maps safely to F.
 */
enum CustomSpeciesTier
{
    CUSTOM_SPECIES_TIER_F = 0,  /* Cost quarters 1..2   (0.25..0.5) */
    CUSTOM_SPECIES_TIER_E = 1,  /* Cost quarters 3..6   (0.75..1.5) */
    CUSTOM_SPECIES_TIER_D = 2,  /* Cost quarters 7..10  (1.75..2.5) */
    CUSTOM_SPECIES_TIER_C = 3,  /* Cost quarters 11..14 (2.75..3.5) */
    CUSTOM_SPECIES_TIER_B = 4,  /* Cost quarters 15..18 (3.75..4.5) */
    CUSTOM_SPECIES_TIER_A = 5,  /* Cost quarters 19..22 (4.75..5.5) */
    CUSTOM_SPECIES_TIER_S = 6,  /* Cost quarters 23..26 (5.75..6.5) */
    CUSTOM_SPECIES_TIER_SS = 7, /* Cost quarters 27..32 (6.75..8.0) */
    CUSTOM_SPECIES_TIER_EX = 8, /* Cost quarters 33..40 (8.25..10.0) */
    CUSTOM_SPECIES_TIER_COUNT = 9,
};

/*
 * Looks up a species' relative strength cost in quarter-point units (4u == 1.0).
 *
 * Params:
 *   species - Species enum ID to query (aliases resolve to the same enum value).
 * Returns:
 *   Quarter-point cost in [CUSTOM_SPECIES_COST_MIN..CUSTOM_SPECIES_COST_MAX] for
 *   valid generated species, or 0 for SPECIES_NONE, out-of-range IDs (including
 *   SPECIES_EGG == NUM_SPECIES), or entries compiled out of the table.
 * Preconditions:
 *   None (reads immutable ROM lookup data only).
 * Postconditions:
 *   Does not mutate global or caller state. Returns 0 when CUSTOM_SPECIES_RANK is FALSE.
 */
u8 CustomSpeciesRank_GetCostQuarter(enum Species species);

/*
 * Classifies a quarter-point cost value into its corresponding rank tier.
 *
 * Params:
 *   costQuarter - Cost in quarter-point units (0..255).
 * Returns:
 *   Rank tier matching these inclusive ranges:
 *   0..2 -> F, 3..6 -> E, 7..10 -> D, 11..14 -> C, 15..18 -> B,
 *   19..22 -> A, 23..26 -> S, 27..32 -> SS, 33..255 -> EX.
 * Preconditions:
 *   None (pure function).
 * Postconditions:
 *   Always returns a value strictly less than CUSTOM_SPECIES_TIER_COUNT.
 *   Returns CUSTOM_SPECIES_TIER_F when CUSTOM_SPECIES_RANK is FALSE.
 */
enum CustomSpeciesTier CustomSpeciesRank_GetTierFromCost(u8 costQuarter);

/*
 * Looks up a species' rank tier directly from its ROM quarter-point cost.
 *
 * Params:
 *   species - Species enum ID to query.
 * Returns:
 *   Rank tier in [CUSTOM_SPECIES_TIER_F..CUSTOM_SPECIES_TIER_EX].
 *   SPECIES_NONE and out-of-range IDs (including SPECIES_EGG == NUM_SPECIES)
 *   safely resolve through cost 0 to CUSTOM_SPECIES_TIER_F.
 * Preconditions:
 *   None (reads immutable ROM lookup data only).
 * Postconditions:
 *   Always returns a value strictly less than CUSTOM_SPECIES_TIER_COUNT.
 *   Returns CUSTOM_SPECIES_TIER_F when CUSTOM_SPECIES_RANK is FALSE.
 */
enum CustomSpeciesTier CustomSpeciesRank_GetTier(enum Species species);

/*
 * Looks up the rank metadata bitmask for a species.
 *
 * Params:
 *   species - Species enum ID to query.
 * Returns:
 *   Combination of CUSTOM_SPECIES_RANK_FLAG_* bits for valid species, or 0 for
 *   SPECIES_NONE, out-of-range IDs (including SPECIES_EGG == NUM_SPECIES), or
 *   when CUSTOM_SPECIES_RANK is FALSE.
 * Preconditions:
 *   None (reads immutable ROM lookup data only).
 * Postconditions:
 *   Does not mutate global or caller state.
 */
u8 CustomSpeciesRank_GetFlags(enum Species species);

/*
 * Reports whether a species is eligible to appear in Scout pools.
 *
 * Params:
 *   species - Species enum ID to query.
 * Returns:
 *   TRUE iff CUSTOM_SPECIES_RANK_FLAG_SCOUT_ELIGIBLE is set for the species;
 *   FALSE for SPECIES_NONE, out-of-range IDs, ineligible forms/pre-evos, or
 *   when CUSTOM_SPECIES_RANK is FALSE.
 * Preconditions:
 *   None (reads immutable ROM lookup data only).
 * Postconditions:
 *   Does not mutate global or caller state.
 */
bool32 CustomSpeciesRank_IsScoutEligible(enum Species species);

/*
 * Sums quarter-point costs across valid non-egg Pokemon in a party slice.
 *
 * Params:
 *   party - Pointer to at least count struct Pokemon entries (read-only; never mutated).
 *   count - Number of party slots to inspect.
 * Returns:
 *   Sum of CustomSpeciesRank_GetCostQuarter() across slots that have a species
 *   and are neither Eggs nor Bad Eggs. Returns 0 if party is NULL, count is 0,
 *   no valid slots are present, or CUSTOM_SPECIES_RANK is FALSE.
 * Preconditions:
 *   When party is non-NULL, party[0..count-1] must be readable memory.
 * Postconditions:
 *   Caller's const party storage is bit-for-bit unchanged (BoxPokemon is copied
 *   to the stack before GetBoxMonData decrypts/re-encrypts).
 */
u16 CustomSpeciesRank_CalcPartyCostQuarter(const struct Pokemon *party, u8 count);

/*
 * Returns the short ASCII/UTF-8 label string for a rank tier.
 *
 * Params:
 *   tier - Rank tier enum value to format.
 * Returns:
 *   Static ROM string ("F", "E", "D", "C", "B", "A", "S", "SS", or "EX"), or
 *   "?" if tier is out of range (or when CUSTOM_SPECIES_RANK is FALSE).
 * Preconditions:
 *   None (pure table lookup).
 * Postconditions:
 *   Returned pointer refers to static NUL-terminated ROM storage; callers must
 *   not modify or free it.
 */
const char *CustomSpeciesRank_GetTierLabelUtf8(enum CustomSpeciesTier tier);

/*
 * Formats a quarter-point cost as a concise decimal UTF-8 string using integer math.
 * Trailing fractional zeros are omitted (for example: 0 -> "0", 1 -> "0.25",
 * 2 -> "0.5", 3 -> "0.75", 4 -> "1", 18 -> "4.5", 38 -> "9.5", 40 -> "10").
 *
 * Params:
 *   costQuarter - Cost in quarter-point units (0..255).
 *   outBuf      - Destination buffer receiving the formatted string.
 *   bufSize     - Total capacity of outBuf in bytes, including NUL terminator.
 * Returns:
 *   None. No-op when outBuf is NULL or bufSize is 0. Writes "" when bufSize is 1.
 *   Truncates safely without overflowing when bufSize is smaller than the full text.
 * Preconditions:
 *   When outBuf is non-NULL, outBuf[0..bufSize-1] must be writable memory.
 * Postconditions:
 *   Whenever outBuf != NULL && bufSize > 0, outBuf is NUL-terminated.
 *   Writes "" when CUSTOM_SPECIES_RANK is FALSE and outBuf != NULL && bufSize > 0.
 */
void CustomSpeciesRank_FormatCostUtf8(u8 costQuarter, char *outBuf, u32 bufSize);

#endif // GUARD_CUSTOM_SPECIES_RANK_H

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
 * Gimmick bitmask constants matching upstream enum Gimmick bits (verified by
 * _Static_assert in src/custom_species_rank.c) so callers can pass Colosseum
 * cup->allowedGimmickMask directly into context-aware rank APIs without pulling
 * battle_gimmick.h into lightweight headers.
 */
#define CUSTOM_SPECIES_RANK_GIMMICK_NONE     0u
#define CUSTOM_SPECIES_RANK_GIMMICK_MEGA     ((u8)(1u << 1))
#define CUSTOM_SPECIES_RANK_GIMMICK_ULTRA    ((u8)(1u << 2))
#define CUSTOM_SPECIES_RANK_GIMMICK_Z        ((u8)(1u << 3))
#define CUSTOM_SPECIES_RANK_GIMMICK_DYNAMAX  ((u8)(1u << 4))
#define CUSTOM_SPECIES_RANK_GIMMICK_TERA     ((u8)(1u << 5))
#define CUSTOM_SPECIES_RANK_GIMMICK_ALL      ((u8)(CUSTOM_SPECIES_RANK_GIMMICK_MEGA \
                                                 | CUSTOM_SPECIES_RANK_GIMMICK_ULTRA \
                                                 | CUSTOM_SPECIES_RANK_GIMMICK_Z \
                                                 | CUSTOM_SPECIES_RANK_GIMMICK_DYNAMAX \
                                                 | CUSTOM_SPECIES_RANK_GIMMICK_TERA))

/*
 * 16 fine display rank tiers derived from quarter-point cost values [1..40].
 * Zero represents the lowest tier so invalid/out-of-range fallback maps safely to F.
 */
enum CustomSpeciesTier
{
    CUSTOM_SPECIES_TIER_F        = 0,  /* Cost quarters 1..2   (0.25..0.5)  */
    CUSTOM_SPECIES_TIER_E_MINUS  = 1,  /* Cost quarters 3..4   (0.75..1.0)  */
    CUSTOM_SPECIES_TIER_E_PLUS   = 2,  /* Cost quarters 5..6   (1.25..1.5)  */
    CUSTOM_SPECIES_TIER_D_MINUS  = 3,  /* Cost quarters 7..8   (1.75..2.0)  */
    CUSTOM_SPECIES_TIER_D_PLUS   = 4,  /* Cost quarters 9..10  (2.25..2.5)  */
    CUSTOM_SPECIES_TIER_C_MINUS  = 5,  /* Cost quarters 11..12 (2.75..3.0)  */
    CUSTOM_SPECIES_TIER_C_PLUS   = 6,  /* Cost quarters 13..14 (3.25..3.5)  */
    CUSTOM_SPECIES_TIER_B_MINUS  = 7,  /* Cost quarters 15..16 (3.75..4.0)  */
    CUSTOM_SPECIES_TIER_B_PLUS   = 8,  /* Cost quarters 17..18 (4.25..4.5)  */
    CUSTOM_SPECIES_TIER_A_MINUS  = 9,  /* Cost quarters 19..20 (4.75..5.0)  */
    CUSTOM_SPECIES_TIER_A_PLUS   = 10, /* Cost quarters 21..22 (5.25..5.5)  */
    CUSTOM_SPECIES_TIER_S_MINUS  = 11, /* Cost quarters 23..24 (5.75..6.0)  */
    CUSTOM_SPECIES_TIER_S_PLUS   = 12, /* Cost quarters 25..26 (6.25..6.5)  */
    CUSTOM_SPECIES_TIER_SS_MINUS = 13, /* Cost quarters 27..29 (6.75..7.25) */
    CUSTOM_SPECIES_TIER_SS_PLUS  = 14, /* Cost quarters 30..32 (7.5..8.0)   */
    CUSTOM_SPECIES_TIER_EX       = 15, /* Cost quarters 33..40 (8.25..10.0) */
    CUSTOM_SPECIES_TIER_COUNT    = 16,
};

/*
 * 9 macro rank buckets used for ergonomic Box/Scout rank filtering and Scout sub-bands.
 */
enum CustomSpeciesMacroTier
{
    CUSTOM_SPECIES_MACRO_F     = 0, /* Cost quarters 1..2   (F)        */
    CUSTOM_SPECIES_MACRO_E     = 1, /* Cost quarters 3..6   (E-, E+)   */
    CUSTOM_SPECIES_MACRO_D     = 2, /* Cost quarters 7..10  (D-, D+)   */
    CUSTOM_SPECIES_MACRO_C     = 3, /* Cost quarters 11..14 (C-, C+)   */
    CUSTOM_SPECIES_MACRO_B     = 4, /* Cost quarters 15..18 (B-, B+)   */
    CUSTOM_SPECIES_MACRO_A     = 5, /* Cost quarters 19..22 (A-, A+)   */
    CUSTOM_SPECIES_MACRO_S     = 6, /* Cost quarters 23..26 (S-, S+)   */
    CUSTOM_SPECIES_MACRO_SS    = 7, /* Cost quarters 27..32 (SS-, SS+) */
    CUSTOM_SPECIES_MACRO_EX    = 8, /* Cost quarters 33..40 (EX)       */
    CUSTOM_SPECIES_MACRO_COUNT = 9,
};

/*
 * Looks up a species' default anchor cost in quarter-point units (4u == 1.0),
 * representing max(Singles Base, Doubles Base) under vanilla + Champions no-gimmick rules.
 *
 * Params:
 *   species - Species enum ID to query (aliases resolve to the same enum value).
 * Returns:
 *   Quarter-point cost in [CUSTOM_SPECIES_COST_MIN..CUSTOM_SPECIES_COST_MAX] for
 *   valid generated species, or 0 for SPECIES_NONE, out-of-range IDs (including
 *   SPECIES_EGG == NUM_SPECIES), or when CUSTOM_SPECIES_RANK is FALSE.
 */
u8 CustomSpeciesRank_GetCostQuarter(enum Species species);

/*
 * Looks up a species' no-gimmick base ceiling cost in quarter-point units,
 * representing max(Singles Base, Doubles Base) under vanilla + Champions rules.
 *
 * Params:
 *   species - Species enum ID to query.
 * Returns:
 *   Quarter-point cost in [1..40] for valid species, or 0 for invalid/disabled.
 */
u8 CustomSpeciesRank_GetBaseCostQuarter(enum Species species);

/*
 * Resolves a species' exact quarter-point cost for a specific battle rule context
 * from the 3-part ROM model (4 base tables + 16 context-separated gimmick tables
 * [4 base contexts x 4 gimmicks] + composite rule override table).
 *
 * Params:
 *   species            - Species enum ID to query.
 *   isDoubles          - TRUE for Doubles (6->4), FALSE for Singles (6->3).
 *   isInverse          - TRUE for Inverse Battle type chart, FALSE for Normal chart.
 *   allowedGimmickMask - Bitmask of upstream enum Gimmick bits (GIMMICK_MEGA,
 *                        GIMMICK_ULTRA_BURST, GIMMICK_Z_MOVE, GIMMICK_DYNAMAX, GIMMICK_TERA).
 * Returns:
 *   Context-resolved quarter-point cost in [1..40], or 0 for invalid/disabled species.
 */
u8 CustomSpeciesRank_GetCostQuarterForContext(enum Species species, bool32 isDoubles, bool32 isInverse, u8 allowedGimmickMask);

/*
 * Classifies a quarter-point cost value into its corresponding 16-level fine rank tier.
 *
 * Params:
 *   costQuarter - Cost in quarter-point units (0..255).
 * Returns:
 *   Fine rank tier in [CUSTOM_SPECIES_TIER_F..CUSTOM_SPECIES_TIER_EX].
 */
enum CustomSpeciesTier CustomSpeciesRank_GetTierFromCost(u8 costQuarter);

/*
 * Classifies a quarter-point cost value into its corresponding 9-bucket macro rank tier.
 *
 * Params:
 *   costQuarter - Cost in quarter-point units (0..255).
 * Returns:
 *   Macro rank tier in [CUSTOM_SPECIES_MACRO_F..CUSTOM_SPECIES_MACRO_EX].
 */
enum CustomSpeciesMacroTier CustomSpeciesRank_GetMacroTierFromCost(u8 costQuarter);

/*
 * Converts a 16-level fine rank tier into its enclosing 9-bucket macro rank tier.
 *
 * Params:
 *   tier - Fine rank tier value.
 * Returns:
 *   Corresponding macro rank tier, or CUSTOM_SPECIES_MACRO_F when out of range.
 */
enum CustomSpeciesMacroTier CustomSpeciesRank_GetMacroTierFromTier(enum CustomSpeciesTier tier);

/*
 * Looks up a species' default 16-level fine rank tier from its anchor cost.
 */
enum CustomSpeciesTier CustomSpeciesRank_GetTier(enum Species species);

/*
 * Looks up a species' default 9-bucket macro rank tier from its anchor cost.
 */
enum CustomSpeciesMacroTier CustomSpeciesRank_GetMacroTier(enum Species species);

/*
 * Looks up a species' 16-level fine rank tier for a specific battle rule context.
 */
enum CustomSpeciesTier CustomSpeciesRank_GetTierForContext(enum Species species, bool32 isDoubles, bool32 isInverse, u8 allowedGimmickMask);

/*
 * Looks up the rank metadata bitmask for a species.
 */
u8 CustomSpeciesRank_GetFlags(enum Species species);

/*
 * Reports whether a species is eligible to appear in Scout pools.
 */
bool32 CustomSpeciesRank_IsScoutEligible(enum Species species);

/*
 * Resolves the effective battle-cost species of a live Pokemon under
 * `allowedGimmickMask`, mapping held Mega Stones, Primal Orbs, Ultranecrozium Z,
 * Dragon Ascent (Mega Rayquaza), and Rusted Sword/Shield to their active target
 * form while leaving non-Mega/item-free Pokemon on their own base species.
 *
 * Params:
 *   mon                - Const Pokemon pointer (never mutated).
 *   allowedGimmickMask - Active rule gimmick bitmask.
 * Returns:
 *   Effective species ID for costing, or SPECIES_NONE for empty/Egg slots.
 */
enum Species CustomSpeciesRank_ResolveMonCostSpecies(const struct Pokemon *mon, u8 allowedGimmickMask);

/*
 * Computes a live Pokemon's context-resolved quarter-point cost, applying
 * CustomSpeciesRank_ResolveMonCostSpecies() so Mega Stones/Orbs/Ultra-Z bill at
 * the target Mega/Primal/Ultra form's rank while regular items bill at base rank.
 */
u8 CustomSpeciesRank_GetMonCostQuarterForContext(const struct Pokemon *mon, bool32 isDoubles, bool32 isInverse, u8 allowedGimmickMask);

/*
 * Sums default anchor quarter-point costs across valid non-egg Pokemon in a party slice.
 */
u16 CustomSpeciesRank_CalcPartyCostQuarter(const struct Pokemon *party, u8 count);

/*
 * Sums context-resolved quarter-point costs across valid non-egg Pokemon in a party slice.
 */
u16 CustomSpeciesRank_CalcPartyCostQuarterForContext(const struct Pokemon *party, u8 count, bool32 isDoubles, bool32 isInverse, u8 allowedGimmickMask);

/*
 * Returns the short ASCII/UTF-8 label string for a 16-level fine rank tier
 * ("F", "E-", "E+", ..., "SS+", "EX"), or "?" when out of range.
 */
const char *CustomSpeciesRank_GetTierLabelUtf8(enum CustomSpeciesTier tier);

/*
 * Returns the short ASCII/UTF-8 label string for a 9-bucket macro rank tier
 * ("F", "E", "D", "C", "B", "A", "S", "SS", "EX"), or "?" when out of range.
 */
const char *CustomSpeciesRank_GetMacroTierLabelUtf8(enum CustomSpeciesMacroTier macroTier);

/*
 * Formats a quarter-point cost as a concise decimal UTF-8 string using integer math.
 */
void CustomSpeciesRank_FormatCostUtf8(u8 costQuarter, char *outBuf, u32 bufSize);

#endif // GUARD_CUSTOM_SPECIES_RANK_H

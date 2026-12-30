#ifndef GUARD_CUSTOM_BATTLE_RULES_H
#define GUARD_CUSTOM_BATTLE_RULES_H

#include "gba/types.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/species.h"

struct Pokemon;

#define CUSTOM_RULE_SLOT_NONE 0xFFu

/*
 * Specific reason a party failed CustomBattleRules_ValidateParty().
 */
enum CustomBattleRuleViolation
{
    CUSTOM_RULE_OK = 0,
    CUSTOM_RULE_ERR_INVALID_PARTY,
    CUSTOM_RULE_ERR_TOO_FEW_MONS,
    CUSTOM_RULE_ERR_TOO_MANY_MONS,
    CUSTOM_RULE_ERR_EMPTY_OR_EGG_SLOT,
    CUSTOM_RULE_ERR_DUPLICATE_ITEM,
    CUSTOM_RULE_ERR_DUPLICATE_SPECIES,
    CUSTOM_RULE_ERR_RESTRICTED_LIMIT,
    CUSTOM_RULE_ERR_MYTHICAL_DISALLOWED,
    CUSTOM_RULE_ERR_SPECIES_COST_EXCEEDED,
    CUSTOM_RULE_ERR_COST_LIMIT_EXCEEDED,
    CUSTOM_RULE_ERR_DISALLOWED_BONUS_MOVE,
};

/*
 * Legend / Mythical eligibility policy evaluated by CustomBattleRules_ValidateParty().
 * Zero value (CUSTOM_RESTRICTED_UNLIMITED) preserves backwards compatibility for
 * callers that zero-initialize struct CustomBattleRules.
 */
enum CustomRestrictedPolicy
{
    CUSTOM_RESTRICTED_UNLIMITED = 0,   /* Allow Restricted Legendaries and Mythicals */
    CUSTOM_RESTRICTED_NONE = 1,        /* Standard rules: 0 Restricted Legendaries, 0 Mythicals */
    CUSTOM_RESTRICTED_MAX_2 = 2,       /* GS Cup rules: <= 2 Restricted Legendaries, 0 Mythicals */
    CUSTOM_RESTRICTED_NO_MYTHICAL = 3, /* Any Restricted Legendaries, 0 Mythicals */
};

/*
 * Structured validation outcome returned by CustomBattleRules_ValidateParty().
 */
struct CustomBattleRuleResult
{
    enum CustomBattleRuleViolation violation;
    u8 slotA;                /* First offending slot index, or CUSTOM_RULE_SLOT_NONE */
    u8 slotB;                /* Second offending slot index for duplicate errors, or CUSTOM_RULE_SLOT_NONE */
    enum Item dupItem;       /* Offending item when CUSTOM_RULE_ERR_DUPLICATE_ITEM; else ITEM_NONE */
    enum Species dupSpecies; /* Offending species for species/restricted/mythical/species-cost errors; else SPECIES_NONE */
    u16 totalCostQuarter;    /* Sum of valid non-egg party members' costQuarter once cost check runs; 0 if empty/NULL or skipped */
    u8 offendingCostQuarter; /* Offending species' costQuarter on CUSTOM_RULE_ERR_SPECIES_COST_EXCEEDED; else 0 */
    enum Move offendingMove; /* Offending move on CUSTOM_RULE_ERR_DISALLOWED_BONUS_MOVE; else MOVE_NONE */
    u8 offendingMoveSlot;    /* Offending move slot [0..3] on CUSTOM_RULE_ERR_DISALLOWED_BONUS_MOVE; else CUSTOM_RULE_SLOT_NONE */
};

#define CUSTOM_RULE_AUDIT_MAX_SLOTS      6u

/* Per-slot multi-violation bitmask (u8) populated by CustomBattleRules_AuditParty(). */
#define CUSTOM_SLOT_NG_NONE              0u
#define CUSTOM_SLOT_NG_EGG_OR_EMPTY      (1u << 0) /* Empty or Egg slot */
#define CUSTOM_SLOT_NG_DUPLICATE_ITEM    (1u << 1) /* Shares non-empty held item with another slot */
#define CUSTOM_SLOT_NG_DUPLICATE_SPECIES (1u << 2) /* Shares National Dex number with another slot */
#define CUSTOM_SLOT_NG_RESTRICTED_LIMIT  (1u << 3) /* Restricted Legendary in an over-cap party */
#define CUSTOM_SLOT_NG_MYTHICAL          (1u << 4) /* Mythical species disallowed by cup policy */
#define CUSTOM_SLOT_NG_SPECIES_COST      (1u << 5) /* Single-species cost exceeds cup cap */
#define CUSTOM_SLOT_NG_BONUS_MOVE        (1u << 6) /* Knows a disabled Poketopia bonus egg move */

/* Party-wide multi-violation bitmask (u8) populated by CustomBattleRules_AuditParty() / UI gates. */
#define CUSTOM_PARTY_NG_NONE             0u
#define CUSTOM_PARTY_NG_TOO_FEW_MONS     (1u << 0) /* Fewer valid mons than minPartySize */
#define CUSTOM_PARTY_NG_TOO_MANY_MONS    (1u << 1) /* More mons than maxPartySize */
#define CUSTOM_PARTY_NG_COST_LIMIT       (1u << 2) /* Total party cost exceeds maxTotalCostQuarter */
#define CUSTOM_PARTY_NG_LOCKED_CUP       (1u << 3) /* Cup or rank not yet unlocked (UI gate) */
#define CUSTOM_PARTY_NG_LOCKED_RENTAL    (1u << 4) /* Rental team locked or ineligible (UI gate) */
#define CUSTOM_PARTY_NG_SOURCE_LOCKED    (1u << 5) /* Rental-only / own-party-only facility mismatch */

/* Packed duplicate-group nibbles in slotDupGroup[i]: low 4b = item group (1..7), high 4b = species group (1..7). */
#define CUSTOM_DUP_GROUP_ITEM_MASK       0x0Fu
#define CUSTOM_DUP_GROUP_SPECIES_SHIFT   4u
#define CUSTOM_DUP_GROUP_SPECIES_MASK    0xF0u

/*
 * Full-party multi-violation audit output for color-coded UI display (HPT7/HPTJ).
 * Unlike CustomBattleRules_ValidateParty(), evaluates all slots and all clauses
 * without stopping at the first error while keeping firstResult compatible.
 */
struct CustomBattleRuleAudit
{
    struct CustomBattleRuleResult firstResult;
    u8 slotNgMask[CUSTOM_RULE_AUDIT_MAX_SLOTS];
    u8 slotDupGroup[CUSTOM_RULE_AUDIT_MAX_SLOTS];
    u8 partyNgMask;
    u8 offendingSlotCount;
    u8 issueCount;
    u8 firstOffendingSlot;
    u8 restrictedCount;
    u8 restrictedCap;
    u16 maxTotalCostQuarter;
    enum Move firstBonusMove;
};

/*
 * Battle entry / team-selection rule set evaluated separately from the inventory
 * and team-storage layers. Zero-initialization yields strict Item/Species/Egg
 * clauses with no party-size bounds, no level normalization, and unlimited cost.
 */
struct CustomBattleRules
{
    bool8 allowDuplicateHeldItems:1; /* FALSE enforces Item Clause; TRUE permits duplicates */
    bool8 allowDuplicateSpecies:1;   /* FALSE enforces Species Clause by National Dex number */
    bool8 allowEggs:1;               /* FALSE rejects empty slots, Eggs, and Bad Eggs */
    bool8 useContextCost:1;          /* TRUE evaluates per-rule context cost; FALSE uses default anchor cost */
    bool8 isDoublesRule:1;           /* TRUE for Doubles context when useContextCost is TRUE */
    bool8 isInverseRule:1;           /* TRUE for Inverse Battle context when useContextCost is TRUE */
    bool8 useBaseSpeciesCap:1;       /* TRUE compares maxSpeciesCostQuarter against base anchor cost (ignoring gimmick deltas) */
    u8 reservedFlags:1;
    u8 minPartySize;               /* 0 disables minimum check; e.g. 3 (Singles) or 4 (Doubles) */
    u8 maxPartySize;               /* 0 disables maximum check; e.g. 6 */
    u8 normalizeLevel;             /* 0 keeps original level; e.g. 50 normalizes battle copies to Lv50 */
    u8 restrictedPolicy;           /* enum CustomRestrictedPolicy (0 = unlimited default) */
    u8 allowedGimmickMask;         /* enum Gimmick bitmask when useContextCost is TRUE */
    u16 maxTotalCostQuarter;       /* 0 disables total cost limit; e.g. 40 = 10.0 max (when CUSTOM_SPECIES_RANK) */
    u8 maxSpeciesCostQuarter;      /* 0 disables per-species cost limit; e.g. 26 = S+ max (blocks SS- >= 27) */
};

/* Base rank cap matching S+ max (blocks SS- / SS+ / EX species such as Arceus & Mega Magearna). */
#define CUSTOM_RULE_COST_MAX_BELOW_SS_MINUS 26u

/*
 * Scans a party or selected team slice for duplicate non-empty held items.
 *
 * Params:
 *   party      - Pointer to an array of at least count Pokemon (not mutated).
 *   count      - Number of party entries to inspect.
 *   outDupItem - Optional output receiving the first duplicated enum Item found,
 *                or ITEM_NONE when no duplicates exist (or party is NULL / count <= 1).
 * Returns:
 *   TRUE if two or more entries hold the same non-ITEM_NONE item; FALSE otherwise.
 *   Multiple entries holding ITEM_NONE are never treated as duplicates.
 */
bool32 CustomBattleRules_HasDuplicateHeldItems(const struct Pokemon *party, u8 count, enum Item *outDupItem);

/*
 * Validates a party or selected team against held-item clauses in rules.
 *
 * Params:
 *   party      - Pointer to an array of at least count Pokemon (not mutated).
 *   count      - Number of party entries to inspect.
 *   rules      - Rule configuration; NULL defaults to strict Item Clause
 *                (allowDuplicateHeldItems == FALSE).
 *   outDupItem - Optional output receiving the offending duplicated enum Item when
 *                validation fails, or ITEM_NONE when valid.
 * Returns:
 *   TRUE if the party satisfies the held-item rule; FALSE if a disallowed duplicate
 *   held item is detected.
 */
bool32 CustomBattleRules_ValidatePartyHeldItems(const struct Pokemon *party, u8 count, const struct CustomBattleRules *rules, enum Item *outDupItem);

/*
 * Scans a party or selected team slice for duplicate National Dex species.
 * Different forms sharing a National Dex number (for example Rotom-Wash and
 * Rotom-Heat) are treated as duplicates under competitive Species Clause.
 *
 * Params:
 *   party         - Pointer to an array of at least count Pokemon (not mutated).
 *   count         - Number of party entries to inspect.
 *   outDupSpecies - Optional output receiving the first offending enum Species,
 *                   or SPECIES_NONE when no duplicates exist.
 * Returns:
 *   TRUE if two or more non-egg entries share a National Dex number; FALSE otherwise.
 */
bool32 CustomBattleRules_HasDuplicateSpecies(const struct Pokemon *party, u8 count, enum Species *outDupSpecies);

/*
 * Evaluates full battle-entry rules (party size bounds, empty/egg slots, Species
 * Clause, Item Clause, Restricted/Mythical policy, and optional species/total
 * cost caps when CUSTOM_SPECIES_RANK is enabled) against party[0..count-1]
 * without mutating party.
 *
 * Params:
 *   party     - Pointer to an array of at least count Pokemon.
 *   count     - Number of party entries to validate.
 *   rules     - Rule configuration; NULL defaults to strict Item/Species/Egg clauses
 *               with no size bounds and unlimited cost.
 *   outResult - Optional detailed violation output. Populates totalCostQuarter once
 *               evaluation reaches the cost-check stage with count > 0 under
 *               CUSTOM_SPECIES_RANK, and offendingCostQuarter on
 *               CUSTOM_RULE_ERR_SPECIES_COST_EXCEEDED.
 * Returns:
 *   TRUE iff violation == CUSTOM_RULE_OK; FALSE on the first violated rule.
 */
bool32 CustomBattleRules_ValidateParty(const struct Pokemon *party, u8 count, const struct CustomBattleRules *rules, struct CustomBattleRuleResult *outResult);

/*
 * Evaluates all battle-entry rules across every slot in party[0..count-1] without
 * short-circuiting on the first failure, populating per-slot NG bitmasks,
 * duplicate pair groups, party-wide flags, and firstResult compatibility fields.
 *
 * Params:
 *   party    - Pointer to an array of at least count Pokemon (not mutated).
 *   count    - Number of party entries to inspect (slot masks cover first 6).
 *   rules    - Rule configuration; NULL defaults to strict Item/Species/Egg clauses.
 *   outAudit - Optional full audit output; zeroed and populated when non-NULL.
 * Returns:
 *   TRUE iff every enabled rule passes across all slots; FALSE if any violation exists.
 */
bool32 CustomBattleRules_AuditParty(const struct Pokemon *party, u8 count, const struct CustomBattleRules *rules, struct CustomBattleRuleAudit *outAudit);

/*
 * Reports whether species is flagged as a Restricted Legendary in gSpeciesInfo.
 *
 * Params:
 *   species - Species enum value to inspect.
 * Returns:
 *   TRUE when species is in [1, NUM_SPECIES) and gSpeciesInfo[species].isRestrictedLegendary is set;
 *   FALSE for SPECIES_NONE, out-of-range IDs, or non-restricted species.
 */
bool32 CustomBattleRules_IsRestrictedSpecies(enum Species species);

/*
 * Reports whether species is flagged as a Mythical Pokemon in gSpeciesInfo.
 *
 * Params:
 *   species - Species enum value to inspect.
 * Returns:
 *   TRUE when species is in [1, NUM_SPECIES) and gSpeciesInfo[species].isMythical is set;
 *   FALSE for SPECIES_NONE, out-of-range IDs, or non-mythical species.
 */
bool32 CustomBattleRules_IsMythicalSpecies(enum Species species);

/*
 * Counts how many valid non-egg entries in party[0..count-1] are Restricted Legendaries.
 *
 * Params:
 *   party - Non-mutated pointer to Pokemon array (NULL returns 0).
 *   count - Number of entries to inspect.
 * Returns:
 *   Count of Restricted Legendary slots in [0, count].
 */
u8 CustomBattleRules_CountRestricted(const struct Pokemon *party, u8 count);

/*
 * Counts how many valid non-egg entries in party[0..count-1] are Mythical Pokemon.
 *
 * Params:
 *   party - Non-mutated pointer to Pokemon array (NULL returns 0).
 *   count - Number of entries to inspect.
 * Returns:
 *   Count of Mythical slots in [0, count].
 */
u8 CustomBattleRules_CountMythical(const struct Pokemon *party, u8 count);

/*
 * Normalizes a battle-copy Pokemon to targetLevel (for example Lv50 fixed rules),
 * recalculating stats, restoring HP to new max HP, and clearing primary status.
 * Never call directly on permanent storage data; apply only to battle copies.
 *
 * Params:
 *   mon         - Battle-copy Pokemon to normalize in place.
 *   targetLevel - Target level in [1, MAX_LEVEL]. Values outside range are no-ops.
 * Preconditions:
 *   mon is a valid non-egg Pokemon copy.
 */
void CustomBattleRules_NormalizeMonLevel(struct Pokemon *mon, u8 targetLevel);

/*
 * Reports whether the default-OFF Singles post-KO Switch Assist handicap is enabled.
 *
 * Preconditions:
 *   SaveBlock3 is mapped.
 * Returns:
 *   TRUE only when CustomSave_IsValid() is TRUE and CUSTOM_SAVE_FLAG_SHIFT_ASSIST_ON
 *   (bit 23) is set; FALSE (fail-closed) when uninitialized, corrupt, or clear.
 */
bool32 CustomBattleRules_IsShiftAssistEnabled(void);

/*
 * Enables or disables the persistent Singles post-KO Switch Assist handicap toggle.
 *
 * Params:
 *   enabled - TRUE sets CUSTOM_SAVE_FLAG_SHIFT_ASSIST_ON (bit 23); FALSE clears it.
 * Postconditions:
 *   Initializes CustomSaveData defaults first if the save header was not yet valid,
 *   then updates bit 23 without touching SaveBlock2.optionsBattleStyle.
 */
void CustomBattleRules_SetShiftAssistEnabled(bool32 enabled);

/*
 * Resolves the effective battle style applied at battle start under CUSTOM_SHIFT_ASSIST.
 *
 * Preconditions:
 *   Called from ClearSetBScriptingStruct() at battle initialization.
 * Returns:
 *   OPTIONS_BATTLE_STYLE_SHIFT when CustomBattleRules_IsShiftAssistEnabled() is TRUE;
 *   OPTIONS_BATTLE_STYLE_SET in all other cases (including legacy .sav files where
 *   SaveBlock2.optionsBattleStyle is SHIFT).
 */
u8 CustomBattleRules_GetEffectiveBattleStyle(void);

#endif // GUARD_CUSTOM_BATTLE_RULES_H

#ifndef GUARD_CUSTOM_BATTLE_RULES_H
#define GUARD_CUSTOM_BATTLE_RULES_H

#include "gba/types.h"
#include "constants/items.h"

struct Pokemon;

/*
 * Battle entry / team-selection rule set evaluated separately from the inventory
 * layer. Under infinite owned-item mode, multiple party or box Pokemon may hold
 * identical items freely; duplicate restrictions are enforced only at battle entry
 * or selection time via these rules.
 */
struct CustomBattleRules
{
    bool8 allowDuplicateHeldItems; /* FALSE enforces Item Clause; TRUE permits duplicates */
};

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

#endif // GUARD_CUSTOM_BATTLE_RULES_H

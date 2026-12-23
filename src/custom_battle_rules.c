#include "global.h"
#include "custom/battle_rules.h"
#include "pokemon.h"

static enum Item ReadMonHeldItemConstSafe(const struct Pokemon *mon)
{
    // Copy BoxPokemon to local stack because GetBoxMonData decrypts/re-encrypts in place;
    // this guarantees the caller's const struct Pokemon storage is never mutated.
    struct BoxPokemon boxCopy = mon->box;

    // Return the decrypted held item ID for this party entry.
    return GetBoxMonData(&boxCopy, MON_DATA_HELD_ITEM);
}

bool32 CustomBattleRules_HasDuplicateHeldItems(const struct Pokemon *party, u8 count, enum Item *outDupItem)
{
    u8 i;
    u8 j;

    // Always clear optional output so callers do not read stale item IDs.
    if (outDupItem != NULL)
        *outDupItem = ITEM_NONE;

    // Fewer than two entries (or NULL party) cannot contain duplicates.
    if (party == NULL || count <= 1)
        return FALSE;

    // Pairwise check over non-empty held items; ITEM_NONE is never treated as duplicate.
    for (i = 0; i < count; i++)
    {
        enum Item itemA = ReadMonHeldItemConstSafe(&party[i]);

        if (itemA == ITEM_NONE)
            continue;

        for (j = i + 1; j < count; j++)
        {
            enum Item itemB = ReadMonHeldItemConstSafe(&party[j]);

            if (itemA == itemB)
            {
                if (outDupItem != NULL)
                    *outDupItem = itemA;
                return TRUE;
            }
        }
    }

    // No duplicate held items found across party[0..count-1].
    return FALSE;
}

bool32 CustomBattleRules_ValidatePartyHeldItems(const struct Pokemon *party, u8 count, const struct CustomBattleRules *rules, enum Item *outDupItem)
{
    // Always initialize optional output before rule checks.
    if (outDupItem != NULL)
        *outDupItem = ITEM_NONE;

    // When the active battle rule explicitly allows duplicate held items, skip Item Clause.
    if (rules != NULL && rules->allowDuplicateHeldItems)
        return TRUE;

    // Enforce Item Clause: valid iff no duplicate non-empty held item exists.
    return !CustomBattleRules_HasDuplicateHeldItems(party, count, outDupItem);
}

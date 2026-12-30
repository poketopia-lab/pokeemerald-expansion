#include "global.h"
#include "custom/battle_rules.h"
#include "custom/save_data.h"
#include "pokemon.h"
#if CUSTOM_BALANCE
#include "custom/balance.h"
#endif // CUSTOM_BALANCE
#if CUSTOM_SPECIES_RANK
#include "custom/species_rank.h"
#endif // CUSTOM_SPECIES_RANK

STATIC_ASSERT(sizeof(struct CustomBattleRules) <= 12, CustomBattleRulesEwramBudgetExceeded);

static void InitRuleResult(struct CustomBattleRuleResult *outResult)
{
    if (outResult == NULL)
        return;

    outResult->violation = CUSTOM_RULE_OK;
    outResult->slotA = CUSTOM_RULE_SLOT_NONE;
    outResult->slotB = CUSTOM_RULE_SLOT_NONE;
    outResult->dupItem = ITEM_NONE;
    outResult->dupSpecies = SPECIES_NONE;
    outResult->totalCostQuarter = 0;
    outResult->offendingCostQuarter = 0;
    outResult->offendingMove = MOVE_NONE;
    outResult->offendingMoveSlot = CUSTOM_RULE_SLOT_NONE;
}

static enum Item ReadMonHeldItemConstSafe(const struct Pokemon *mon)
{
    // Copy BoxPokemon to local stack because GetBoxMonData decrypts/re-encrypts in place;
    // this guarantees the caller's const struct Pokemon storage is never mutated.
    struct BoxPokemon boxCopy = mon->box;

    // Return the decrypted held item ID for this party entry.
    return GetBoxMonData(&boxCopy, MON_DATA_HELD_ITEM);
}

static bool32 IsMonEmptyOrEggConstSafe(const struct Pokemon *mon)
{
    struct BoxPokemon boxCopy = mon->box;

    // Empty slots, Eggs, and Bad Eggs are rejected unless allowEggs is explicitly enabled.
    if (!GetBoxMonData(&boxCopy, MON_DATA_SANITY_HAS_SPECIES))
        return TRUE;
    if (GetBoxMonData(&boxCopy, MON_DATA_SANITY_IS_EGG)
     || GetBoxMonData(&boxCopy, MON_DATA_SANITY_IS_BAD_EGG))
        return TRUE;

    return GetBoxMonData(&boxCopy, MON_DATA_SPECIES) == SPECIES_NONE;
}

static enum Species ReadMonSpeciesConstSafe(const struct Pokemon *mon)
{
    struct BoxPokemon boxCopy = mon->box;

    // Treat empty/egg entries as SPECIES_NONE so they do not trigger false Species Clause hits.
    if (!GetBoxMonData(&boxCopy, MON_DATA_SANITY_HAS_SPECIES)
     || GetBoxMonData(&boxCopy, MON_DATA_SANITY_IS_EGG)
     || GetBoxMonData(&boxCopy, MON_DATA_SANITY_IS_BAD_EGG))
        return SPECIES_NONE;

    return GetBoxMonData(&boxCopy, MON_DATA_SPECIES);
}

#if CUSTOM_BALANCE
/*
 * Reads a move ID from a const Pokemon without mutating caller storage.
 *
 * Params:
 *   mon  - Target Pokemon pointer (must be non-NULL).
 *   slot - Move slot index in [0, MAX_MON_MOVES).
 * Returns:
 *   enum Move stored in `slot`, or MOVE_NONE when `slot` is out of range.
 */
static enum Move ReadMonMoveConstSafe(const struct Pokemon *mon, u8 slot)
{
    struct BoxPokemon boxCopy;

    // Guard out-of-range move slots before indexing MON_DATA_MOVE1 + slot.
    if (slot >= MAX_MON_MOVES)
        return MOVE_NONE;

    // Copy BoxPokemon to local stack because GetBoxMonData decrypts/re-encrypts in place.
    boxCopy = mon->box;
    return GetBoxMonData(&boxCopy, MON_DATA_MOVE1 + slot);
}
#endif // CUSTOM_BALANCE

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

bool32 CustomBattleRules_HasDuplicateSpecies(const struct Pokemon *party, u8 count, enum Species *outDupSpecies)
{
    u8 i;
    u8 j;

    // Always clear optional output before scanning.
    if (outDupSpecies != NULL)
        *outDupSpecies = SPECIES_NONE;

    // Fewer than two entries (or NULL party) cannot contain duplicate species.
    if (party == NULL || count <= 1)
        return FALSE;

    // Pairwise check by National Dex number so alternate forms (e.g. Rotom-Wash/Heat) collide.
    for (i = 0; i < count; i++)
    {
        enum Species speciesA = ReadMonSpeciesConstSafe(&party[i]);
        enum NationalDexOrder dexA;

        if (speciesA == SPECIES_NONE)
            continue;

        dexA = SpeciesToNationalPokedexNum(speciesA);
        for (j = i + 1; j < count; j++)
        {
            enum Species speciesB = ReadMonSpeciesConstSafe(&party[j]);

            if (speciesB == SPECIES_NONE)
                continue;

            if (dexA == SpeciesToNationalPokedexNum(speciesB))
            {
                if (outDupSpecies != NULL)
                    *outDupSpecies = speciesA;
                return TRUE;
            }
        }
    }

    // No duplicate National Dex species found.
    return FALSE;
}

bool32 CustomBattleRules_ValidateParty(const struct Pokemon *party, u8 count, const struct CustomBattleRules *rules, struct CustomBattleRuleResult *outResult)
{
    struct CustomBattleRules effectiveRules = { 0 };
    u8 i;
    u8 j;

    InitRuleResult(outResult);
    if (rules != NULL)
        effectiveRules = *rules;

    // Reject NULL pointer whenever any entries are expected or requested.
    if (party == NULL && (count > 0 || effectiveRules.minPartySize > 0))
    {
        if (outResult != NULL)
            outResult->violation = CUSTOM_RULE_ERR_INVALID_PARTY;
        return FALSE;
    }

    // Enforce party size lower bound.
    if (effectiveRules.minPartySize > 0 && count < effectiveRules.minPartySize)
    {
        if (outResult != NULL)
            outResult->violation = CUSTOM_RULE_ERR_TOO_FEW_MONS;
        return FALSE;
    }

    // Enforce party size upper bound.
    if (effectiveRules.maxPartySize > 0 && count > effectiveRules.maxPartySize)
    {
        if (outResult != NULL)
            outResult->violation = CUSTOM_RULE_ERR_TOO_MANY_MONS;
        return FALSE;
    }

    // Enforce non-empty / non-egg slot requirement when allowEggs == FALSE.
    if (!effectiveRules.allowEggs)
    {
        for (i = 0; i < count; i++)
        {
            if (IsMonEmptyOrEggConstSafe(&party[i]))
            {
                if (outResult != NULL)
                {
                    outResult->violation = CUSTOM_RULE_ERR_EMPTY_OR_EGG_SLOT;
                    outResult->slotA = i;
                }
                return FALSE;
            }
        }
    }

    // Enforce Species Clause (National Dex number) when allowDuplicateSpecies == FALSE.
    if (!effectiveRules.allowDuplicateSpecies && count > 1)
    {
        for (i = 0; i < count; i++)
        {
            enum Species speciesA = ReadMonSpeciesConstSafe(&party[i]);
            enum NationalDexOrder dexA;

            if (speciesA == SPECIES_NONE)
                continue;

            dexA = SpeciesToNationalPokedexNum(speciesA);
            for (j = i + 1; j < count; j++)
            {
                enum Species speciesB = ReadMonSpeciesConstSafe(&party[j]);

                if (speciesB == SPECIES_NONE)
                    continue;

                if (dexA == SpeciesToNationalPokedexNum(speciesB))
                {
                    if (outResult != NULL)
                    {
                        outResult->violation = CUSTOM_RULE_ERR_DUPLICATE_SPECIES;
                        outResult->slotA = i;
                        outResult->slotB = j;
                        outResult->dupSpecies = speciesA;
                    }
                    return FALSE;
                }
            }
        }
    }

    // Enforce Item Clause when allowDuplicateHeldItems == FALSE.
    if (!effectiveRules.allowDuplicateHeldItems && count > 1)
    {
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
                    if (outResult != NULL)
                    {
                        outResult->violation = CUSTOM_RULE_ERR_DUPLICATE_ITEM;
                        outResult->slotA = i;
                        outResult->slotB = j;
                        outResult->dupItem = itemA;
                    }
                    return FALSE;
                }
            }
        }
    }

    // Enforce Mythical and Restricted Legendary caps according to restrictedPolicy.
    if (effectiveRules.restrictedPolicy != CUSTOM_RESTRICTED_UNLIMITED && count > 0)
    {
        u8 restrictedCap = 0xFFu;
        u8 restrictedSeen = 0;

        if (effectiveRules.restrictedPolicy == CUSTOM_RESTRICTED_NONE)
            restrictedCap = 0;
        else if (effectiveRules.restrictedPolicy == CUSTOM_RESTRICTED_MAX_2)
            restrictedCap = 2;

        // Reject Mythical species only under explicit NO_MYTHICAL policy; standard/GS cups
        // allow Mythicals and control EX/SS- outliers (e.g. Arceus, Mega Magearna) via rank cap.
        if (effectiveRules.restrictedPolicy == CUSTOM_RESTRICTED_NO_MYTHICAL)
        {
            for (i = 0; i < count; i++)
            {
                enum Species species = ReadMonSpeciesConstSafe(&party[i]);

                if (species == SPECIES_NONE)
                    continue;

                if (CustomBattleRules_IsMythicalSpecies(species))
                {
                    if (outResult != NULL)
                    {
                        outResult->violation = CUSTOM_RULE_ERR_MYTHICAL_DISALLOWED;
                        outResult->slotA = i;
                        outResult->dupSpecies = species;
                    }
                    return FALSE;
                }
            }
        }

        // Enforce maximum Restricted Legendary slots when restrictedCap is bounded.
        if (restrictedCap != 0xFFu)
        {
            for (i = 0; i < count; i++)
            {
                enum Species species = ReadMonSpeciesConstSafe(&party[i]);

                if (species == SPECIES_NONE)
                    continue;

                if (CustomBattleRules_IsRestrictedSpecies(species))
                {
                    restrictedSeen++;
                    if (restrictedSeen > restrictedCap)
                    {
                        if (outResult != NULL)
                        {
                            outResult->violation = CUSTOM_RULE_ERR_RESTRICTED_LIMIT;
                            outResult->slotA = i;
                            outResult->dupSpecies = species;
                        }
                        return FALSE;
                    }
                }
            }
        }
    }

#if CUSTOM_BALANCE
    // Reject non-vanilla bonus moves while BONUS MOVES is OFF without mutating party.
    if (count > 0 && !CustomBalance_IsBonusMovesActive())
    {
        for (i = 0; i < count; i++)
        {
            enum Species species = ReadMonSpeciesConstSafe(&party[i]);
            u8 slot;

            if (species == SPECIES_NONE)
                continue;

            for (slot = 0; slot < MAX_MON_MOVES; slot++)
            {
                enum Move move = ReadMonMoveConstSafe(&party[i], slot);

                if (CustomBalance_IsDisallowedBonusMove(species, move))
                {
                    if (outResult != NULL)
                    {
                        outResult->violation = CUSTOM_RULE_ERR_DISALLOWED_BONUS_MOVE;
                        outResult->slotA = i;
                        outResult->dupSpecies = species;
                        outResult->offendingMove = move;
                        outResult->offendingMoveSlot = slot;
                    }
                    return FALSE;
                }
            }
        }
    }
#endif // CUSTOM_BALANCE

#if CUSTOM_SPECIES_RANK
    // Compute total quarter-point cost once for non-empty parties and enforce optional cost caps.
    if (count > 0)
    {
        u16 totalCost = effectiveRules.useContextCost
            ? CustomSpeciesRank_CalcPartyCostQuarterForContext(
                party, count, effectiveRules.isDoublesRule, effectiveRules.isInverseRule, effectiveRules.allowedGimmickMask)
            : CustomSpeciesRank_CalcPartyCostQuarter(party, count);

        if (outResult != NULL)
            outResult->totalCostQuarter = totalCost;

        // Enforce per-species cost cap before total cap so the offending slot and species are reported.
        if (effectiveRules.maxSpeciesCostQuarter > 0)
        {
            for (i = 0; i < count; i++)
            {
                enum Species species = effectiveRules.useContextCost
                    ? CustomSpeciesRank_ResolveMonCostSpecies(&party[i], effectiveRules.allowedGimmickMask)
                    : ReadMonSpeciesConstSafe(&party[i]);
                u8 cost;

                if (species == SPECIES_NONE)
                    continue;

                cost = (effectiveRules.useContextCost && !effectiveRules.useBaseSpeciesCap)
                    ? CustomSpeciesRank_GetCostQuarterForContext(
                        species, effectiveRules.isDoublesRule, effectiveRules.isInverseRule, effectiveRules.allowedGimmickMask)
                    : CustomSpeciesRank_GetCostQuarter(species);
                if (cost > effectiveRules.maxSpeciesCostQuarter)
                {
                    if (outResult != NULL)
                    {
                        outResult->violation = CUSTOM_RULE_ERR_SPECIES_COST_EXCEEDED;
                        outResult->slotA = i;
                        outResult->dupSpecies = species;
                        outResult->offendingCostQuarter = cost;
                    }
                    return FALSE;
                }
            }
        }

        // Enforce cumulative party cost cap across valid non-egg entries.
        if (effectiveRules.maxTotalCostQuarter > 0 && totalCost > effectiveRules.maxTotalCostQuarter)
        {
            if (outResult != NULL)
                outResult->violation = CUSTOM_RULE_ERR_COST_LIMIT_EXCEEDED;
            return FALSE;
        }
    }
#endif // CUSTOM_SPECIES_RANK

    // All enabled entry clauses passed.
    return TRUE;
}

static void RecordFirstRuleResult(
    struct CustomBattleRuleResult *dst,
    enum CustomBattleRuleViolation violation,
    u8 slotA,
    u8 slotB,
    enum Item dupItem,
    enum Species dupSpecies,
    u8 offendingCostQuarter,
    enum Move offendingMove,
    u8 offendingMoveSlot)
{
    // Keep the highest-priority violation matching CustomBattleRules_ValidateParty() order.
    if (dst == NULL || dst->violation != CUSTOM_RULE_OK)
        return;

    dst->violation = violation;
    dst->slotA = slotA;
    dst->slotB = slotB;
    dst->dupItem = dupItem;
    dst->dupSpecies = dupSpecies;
    dst->offendingCostQuarter = offendingCostQuarter;
    dst->offendingMove = offendingMove;
    dst->offendingMoveSlot = offendingMoveSlot;
}

bool32 CustomBattleRules_AuditParty(const struct Pokemon *party, u8 count, const struct CustomBattleRules *rules, struct CustomBattleRuleAudit *outAudit)
{
    struct CustomBattleRuleAudit localAudit;
    struct CustomBattleRuleAudit *audit = (outAudit != NULL) ? outAudit : &localAudit;
    struct CustomBattleRules effectiveRules = {0};
    u8 scanCount;
    u8 i;
    u8 j;

    // Zero the audit struct and stamp sentinel defaults before scanning clauses.
    memset(audit, 0, sizeof(*audit));
    InitRuleResult(&audit->firstResult);
    audit->firstOffendingSlot = CUSTOM_RULE_SLOT_NONE;
    audit->restrictedCap = 0xFFu;
    audit->firstBonusMove = MOVE_NONE;
    if (rules != NULL)
        effectiveRules = *rules;
    audit->maxTotalCostQuarter = effectiveRules.maxTotalCostQuarter;

    // Guard NULL pointer when any entries are expected or required.
    if (party == NULL && (count > 0 || effectiveRules.minPartySize > 0))
    {
        RecordFirstRuleResult(&audit->firstResult, CUSTOM_RULE_ERR_INVALID_PARTY,
            CUSTOM_RULE_SLOT_NONE, CUSTOM_RULE_SLOT_NONE, ITEM_NONE, SPECIES_NONE, 0, MOVE_NONE, CUSTOM_RULE_SLOT_NONE);
        audit->issueCount = 1u;
        return FALSE;
    }

    // Check party-size bounds without short-circuiting so slot issues also surface.
    if (effectiveRules.minPartySize > 0 && count < effectiveRules.minPartySize)
    {
        audit->partyNgMask |= CUSTOM_PARTY_NG_TOO_FEW_MONS;
        audit->issueCount++;
        RecordFirstRuleResult(&audit->firstResult, CUSTOM_RULE_ERR_TOO_FEW_MONS,
            CUSTOM_RULE_SLOT_NONE, CUSTOM_RULE_SLOT_NONE, ITEM_NONE, SPECIES_NONE, 0, MOVE_NONE, CUSTOM_RULE_SLOT_NONE);
    }
    if (effectiveRules.maxPartySize > 0 && count > effectiveRules.maxPartySize)
    {
        audit->partyNgMask |= CUSTOM_PARTY_NG_TOO_MANY_MONS;
        audit->issueCount++;
        RecordFirstRuleResult(&audit->firstResult, CUSTOM_RULE_ERR_TOO_MANY_MONS,
            CUSTOM_RULE_SLOT_NONE, CUSTOM_RULE_SLOT_NONE, ITEM_NONE, SPECIES_NONE, 0, MOVE_NONE, CUSTOM_RULE_SLOT_NONE);
    }

    scanCount = (count > CUSTOM_RULE_AUDIT_MAX_SLOTS) ? CUSTOM_RULE_AUDIT_MAX_SLOTS : count;

    if (party != NULL && scanCount > 0)
    {
        // 1. Mark every empty or Egg slot when Eggs are disallowed.
        if (!effectiveRules.allowEggs)
        {
            bool32 anyEgg = FALSE;
            for (i = 0; i < scanCount; i++)
            {
                if (IsMonEmptyOrEggConstSafe(&party[i]))
                {
                    audit->slotNgMask[i] |= CUSTOM_SLOT_NG_EGG_OR_EMPTY;
                    if (!anyEgg)
                    {
                        anyEgg = TRUE;
                        audit->issueCount++;
                    }
                    RecordFirstRuleResult(&audit->firstResult, CUSTOM_RULE_ERR_EMPTY_OR_EGG_SLOT,
                        i, CUSTOM_RULE_SLOT_NONE, ITEM_NONE, SPECIES_NONE, 0, MOVE_NONE, CUSTOM_RULE_SLOT_NONE);
                }
            }
        }

        // 2. Mark all duplicate-species groups by National Dex number.
        if (!effectiveRules.allowDuplicateSpecies && scanCount > 1)
        {
            u8 nextSpeciesGroup = 1u;
            for (i = 0; i < scanCount; i++)
            {
                enum Species speciesA;
                enum NationalDexOrder dexA;
                u8 firstMatch = CUSTOM_RULE_SLOT_NONE;

                if ((audit->slotDupGroup[i] & CUSTOM_DUP_GROUP_SPECIES_MASK) != 0)
                    continue;
                speciesA = ReadMonSpeciesConstSafe(&party[i]);
                if (speciesA == SPECIES_NONE)
                    continue;

                dexA = SpeciesToNationalPokedexNum(speciesA);
                for (j = i + 1; j < scanCount; j++)
                {
                    enum Species speciesB = ReadMonSpeciesConstSafe(&party[j]);
                    if (speciesB == SPECIES_NONE)
                        continue;
                    if (dexA == SpeciesToNationalPokedexNum(speciesB))
                    {
                        if (firstMatch == CUSTOM_RULE_SLOT_NONE)
                            firstMatch = j;
                        audit->slotNgMask[j] |= CUSTOM_SLOT_NG_DUPLICATE_SPECIES;
                        audit->slotDupGroup[j] |= (u8)((nextSpeciesGroup & 0x0Fu) << CUSTOM_DUP_GROUP_SPECIES_SHIFT);
                    }
                }
                if (firstMatch != CUSTOM_RULE_SLOT_NONE)
                {
                    audit->slotNgMask[i] |= CUSTOM_SLOT_NG_DUPLICATE_SPECIES;
                    audit->slotDupGroup[i] |= (u8)((nextSpeciesGroup & 0x0Fu) << CUSTOM_DUP_GROUP_SPECIES_SHIFT);
                    audit->issueCount++;
                    RecordFirstRuleResult(&audit->firstResult, CUSTOM_RULE_ERR_DUPLICATE_SPECIES,
                        i, firstMatch, ITEM_NONE, speciesA, 0, MOVE_NONE, CUSTOM_RULE_SLOT_NONE);
                    if (nextSpeciesGroup < 7u)
                        nextSpeciesGroup++;
                }
            }
        }

        // 3. Mark all duplicate non-empty held-item groups.
        if (!effectiveRules.allowDuplicateHeldItems && scanCount > 1)
        {
            u8 nextItemGroup = 1u;
            for (i = 0; i < scanCount; i++)
            {
                enum Item itemA;
                u8 firstMatch = CUSTOM_RULE_SLOT_NONE;

                if ((audit->slotDupGroup[i] & CUSTOM_DUP_GROUP_ITEM_MASK) != 0)
                    continue;
                itemA = ReadMonHeldItemConstSafe(&party[i]);
                if (itemA == ITEM_NONE)
                    continue;

                for (j = i + 1; j < scanCount; j++)
                {
                    if (ReadMonHeldItemConstSafe(&party[j]) == itemA)
                    {
                        if (firstMatch == CUSTOM_RULE_SLOT_NONE)
                            firstMatch = j;
                        audit->slotNgMask[j] |= CUSTOM_SLOT_NG_DUPLICATE_ITEM;
                        audit->slotDupGroup[j] |= (u8)(nextItemGroup & CUSTOM_DUP_GROUP_ITEM_MASK);
                    }
                }
                if (firstMatch != CUSTOM_RULE_SLOT_NONE)
                {
                    audit->slotNgMask[i] |= CUSTOM_SLOT_NG_DUPLICATE_ITEM;
                    audit->slotDupGroup[i] |= (u8)(nextItemGroup & CUSTOM_DUP_GROUP_ITEM_MASK);
                    audit->issueCount++;
                    RecordFirstRuleResult(&audit->firstResult, CUSTOM_RULE_ERR_DUPLICATE_ITEM,
                        i, firstMatch, itemA, SPECIES_NONE, 0, MOVE_NONE, CUSTOM_RULE_SLOT_NONE);
                    if (nextItemGroup < 7u)
                        nextItemGroup++;
                }
            }
        }

        // 4. Mark Mythicals and over-cap Restricted Legendaries.
        if (effectiveRules.restrictedPolicy != CUSTOM_RESTRICTED_UNLIMITED)
        {
            u8 restrictedCap = 0xFFu;
            u8 restrictedCount = 0;
            u8 firstExcessSlot = CUSTOM_RULE_SLOT_NONE;
            enum Species firstExcessSpecies = SPECIES_NONE;
            bool32 anyMythical = FALSE;

            if (effectiveRules.restrictedPolicy == CUSTOM_RESTRICTED_NONE)
                restrictedCap = 0;
            else if (effectiveRules.restrictedPolicy == CUSTOM_RESTRICTED_MAX_2)
                restrictedCap = 2;
            audit->restrictedCap = restrictedCap;

            if (effectiveRules.restrictedPolicy == CUSTOM_RESTRICTED_NO_MYTHICAL)
            {
                for (i = 0; i < scanCount; i++)
                {
                    enum Species species = ReadMonSpeciesConstSafe(&party[i]);
                    if (species == SPECIES_NONE)
                        continue;
                    if (CustomBattleRules_IsMythicalSpecies(species))
                    {
                        audit->slotNgMask[i] |= CUSTOM_SLOT_NG_MYTHICAL;
                        if (!anyMythical)
                        {
                            anyMythical = TRUE;
                            audit->issueCount++;
                        }
                        RecordFirstRuleResult(&audit->firstResult, CUSTOM_RULE_ERR_MYTHICAL_DISALLOWED,
                            i, CUSTOM_RULE_SLOT_NONE, ITEM_NONE, species, 0, MOVE_NONE, CUSTOM_RULE_SLOT_NONE);
                    }
                }
            }

            for (i = 0; i < scanCount; i++)
            {
                enum Species species = ReadMonSpeciesConstSafe(&party[i]);
                if (species == SPECIES_NONE)
                    continue;
                if (CustomBattleRules_IsRestrictedSpecies(species))
                {
                    restrictedCount++;
                    if (restrictedCap != 0xFFu && restrictedCount > restrictedCap && firstExcessSlot == CUSTOM_RULE_SLOT_NONE)
                    {
                        firstExcessSlot = i;
                        firstExcessSpecies = species;
                    }
                }
            }
            audit->restrictedCount = restrictedCount;

            if (restrictedCap != 0xFFu && restrictedCount > restrictedCap)
            {
                // Highlight every Restricted slot so the player sees all candidates to swap out.
                for (i = 0; i < scanCount; i++)
                {
                    enum Species species = ReadMonSpeciesConstSafe(&party[i]);
                    if (species != SPECIES_NONE && CustomBattleRules_IsRestrictedSpecies(species))
                        audit->slotNgMask[i] |= CUSTOM_SLOT_NG_RESTRICTED_LIMIT;
                }
                audit->issueCount++;
                RecordFirstRuleResult(&audit->firstResult, CUSTOM_RULE_ERR_RESTRICTED_LIMIT,
                    firstExcessSlot, CUSTOM_RULE_SLOT_NONE, ITEM_NONE, firstExcessSpecies, 0, MOVE_NONE, CUSTOM_RULE_SLOT_NONE);
            }
        }

#if CUSTOM_BALANCE
        // 5. Mark every slot carrying a disabled Poketopia bonus egg move.
        if (!CustomBalance_IsBonusMovesActive())
        {
            bool32 anyBonusNg = FALSE;
            for (i = 0; i < scanCount; i++)
            {
                enum Species species = ReadMonSpeciesConstSafe(&party[i]);
                u8 slot;

                if (species == SPECIES_NONE)
                    continue;

                for (slot = 0; slot < MAX_MON_MOVES; slot++)
                {
                    enum Move move = ReadMonMoveConstSafe(&party[i], slot);
                    if (CustomBalance_IsDisallowedBonusMove(species, move))
                    {
                        audit->slotNgMask[i] |= CUSTOM_SLOT_NG_BONUS_MOVE;
                        if (audit->firstBonusMove == MOVE_NONE)
                            audit->firstBonusMove = move;
                        if (!anyBonusNg)
                        {
                            anyBonusNg = TRUE;
                            audit->issueCount++;
                        }
                        RecordFirstRuleResult(&audit->firstResult, CUSTOM_RULE_ERR_DISALLOWED_BONUS_MOVE,
                            i, CUSTOM_RULE_SLOT_NONE, ITEM_NONE, species, 0, move, slot);
                        break;
                    }
                }
            }
        }
#endif // CUSTOM_BALANCE

#if CUSTOM_SPECIES_RANK
        // 6. Compute total cost and mark all per-species and cumulative cost exceedances.
        {
            u16 totalCost = effectiveRules.useContextCost
                ? CustomSpeciesRank_CalcPartyCostQuarterForContext(
                    party, count, effectiveRules.isDoublesRule, effectiveRules.isInverseRule, effectiveRules.allowedGimmickMask)
                : CustomSpeciesRank_CalcPartyCostQuarter(party, count);
            audit->firstResult.totalCostQuarter = totalCost;

            if (effectiveRules.maxSpeciesCostQuarter > 0)
            {
                bool32 anySpeciesCostNg = FALSE;
                for (i = 0; i < scanCount; i++)
                {
                    enum Species species = effectiveRules.useContextCost
                        ? CustomSpeciesRank_ResolveMonCostSpecies(&party[i], effectiveRules.allowedGimmickMask)
                        : ReadMonSpeciesConstSafe(&party[i]);
                    u8 cost;

                    if (species == SPECIES_NONE)
                        continue;

                    cost = (effectiveRules.useContextCost && !effectiveRules.useBaseSpeciesCap)
                        ? CustomSpeciesRank_GetCostQuarterForContext(
                            species, effectiveRules.isDoublesRule, effectiveRules.isInverseRule, effectiveRules.allowedGimmickMask)
                        : CustomSpeciesRank_GetCostQuarter(species);
                    if (cost > effectiveRules.maxSpeciesCostQuarter)
                    {
                        audit->slotNgMask[i] |= CUSTOM_SLOT_NG_SPECIES_COST;
                        if (!anySpeciesCostNg)
                        {
                            anySpeciesCostNg = TRUE;
                            audit->issueCount++;
                        }
                        RecordFirstRuleResult(&audit->firstResult, CUSTOM_RULE_ERR_SPECIES_COST_EXCEEDED,
                            i, CUSTOM_RULE_SLOT_NONE, ITEM_NONE, species, cost, MOVE_NONE, CUSTOM_RULE_SLOT_NONE);
                    }
                }
            }

            if (effectiveRules.maxTotalCostQuarter > 0 && totalCost > effectiveRules.maxTotalCostQuarter)
            {
                audit->partyNgMask |= CUSTOM_PARTY_NG_COST_LIMIT;
                audit->issueCount++;
                RecordFirstRuleResult(&audit->firstResult, CUSTOM_RULE_ERR_COST_LIMIT_EXCEEDED,
                    CUSTOM_RULE_SLOT_NONE, CUSTOM_RULE_SLOT_NONE, ITEM_NONE, SPECIES_NONE, 0, MOVE_NONE, CUSTOM_RULE_SLOT_NONE);
            }
        }
#endif // CUSTOM_SPECIES_RANK

        // Summarize offending slot count and lowest offending slot index for UI navigation.
        for (i = 0; i < scanCount; i++)
        {
            if (audit->slotNgMask[i] != CUSTOM_SLOT_NG_NONE)
            {
                audit->offendingSlotCount++;
                if (audit->firstOffendingSlot == CUSTOM_RULE_SLOT_NONE)
                    audit->firstOffendingSlot = i;
            }
        }
    }

    // Valid iff no slot, party-wide, or firstResult violation was recorded.
    return audit->firstResult.violation == CUSTOM_RULE_OK
        && audit->partyNgMask == CUSTOM_PARTY_NG_NONE
        && audit->offendingSlotCount == 0;
}

bool32 CustomBattleRules_IsRestrictedSpecies(enum Species species)
{
    // Guard SPECIES_NONE and out-of-range IDs before indexing gSpeciesInfo.
    if (species == SPECIES_NONE || species >= NUM_SPECIES)
        return FALSE;

    // Return TRUE iff upstream species metadata flags this form as Restricted Legendary.
    return gSpeciesInfo[species].isRestrictedLegendary != 0;
}

bool32 CustomBattleRules_IsMythicalSpecies(enum Species species)
{
    // Guard SPECIES_NONE and out-of-range IDs before indexing gSpeciesInfo.
    if (species == SPECIES_NONE || species >= NUM_SPECIES)
        return FALSE;

    // Return TRUE iff upstream species metadata flags this form as Mythical.
    return gSpeciesInfo[species].isMythical != 0;
}

u8 CustomBattleRules_CountRestricted(const struct Pokemon *party, u8 count)
{
    u8 i;
    u8 restrictedCount = 0;

    // NULL or empty party always contains zero Restricted Legendaries.
    if (party == NULL || count == 0)
        return 0;

    // Scan valid non-egg entries without mutating caller storage.
    for (i = 0; i < count; i++)
    {
        if (CustomBattleRules_IsRestrictedSpecies(ReadMonSpeciesConstSafe(&party[i])))
            restrictedCount++;
    }

    // Total number of Restricted Legendary entries in [0, count].
    return restrictedCount;
}

u8 CustomBattleRules_CountMythical(const struct Pokemon *party, u8 count)
{
    u8 i;
    u8 mythicalCount = 0;

    // NULL or empty party always contains zero Mythical Pokemon.
    if (party == NULL || count == 0)
        return 0;

    // Scan valid non-egg entries without mutating caller storage.
    for (i = 0; i < count; i++)
    {
        if (CustomBattleRules_IsMythicalSpecies(ReadMonSpeciesConstSafe(&party[i])))
            mythicalCount++;
    }

    // Total number of Mythical entries in [0, count].
    return mythicalCount;
}

void CustomBattleRules_NormalizeMonLevel(struct Pokemon *mon, u8 targetLevel)
{
    enum Species species;
    u32 exp;
    u32 maxHp;
    u32 status = STATUS1_NONE;

    // Guard invalid pointer, out-of-range level, or empty/egg battle copies.
    if (mon == NULL || targetLevel == 0 || targetLevel > MAX_LEVEL)
        return;
    if (IsMonEmptyOrEggConstSafe(mon))
        return;

    species = GetMonData(mon, MON_DATA_SPECIES);
    if (species == SPECIES_NONE || species >= NUM_SPECIES)
        return;

    // Set exact experience threshold for targetLevel and recalculate battle-ready stats/HP.
    exp = gExperienceTables[gSpeciesInfo[species].growthRate][targetLevel];
    SetMonData(mon, MON_DATA_EXP, &exp);
    CalculateMonStats(mon);
    maxHp = GetMonData(mon, MON_DATA_MAX_HP);
    SetMonData(mon, MON_DATA_HP, &maxHp);
    SetMonData(mon, MON_DATA_STATUS, &status);
}

bool32 CustomBattleRules_IsShiftAssistEnabled(void)
{
    // Fail closed to SET when CustomSaveData is not initialized or has a corrupt header.
    if (!CustomSave_IsValid())
        return FALSE;

    // Return TRUE only when the player explicitly enabled Switch Assist (bit 23).
    return CustomSave_GetFlag(CUSTOM_SAVE_FLAG_SHIFT_ASSIST_ON);
}

void CustomBattleRules_SetShiftAssistEnabled(bool32 enabled)
{
    // Ensure a valid CustomSaveData header exists before mutating persistent flags.
    if (!CustomSave_IsValid())
        CustomSave_InitDefaults();

    // Update bit 23 directly without modifying legacy SaveBlock2.optionsBattleStyle.
    if (enabled)
        CustomSave_SetFlag(CUSTOM_SAVE_FLAG_SHIFT_ASSIST_ON);
    else
        CustomSave_ClearFlag(CUSTOM_SAVE_FLAG_SHIFT_ASSIST_ON);
}

u8 CustomBattleRules_GetEffectiveBattleStyle(void)
{
    // Allow the post-KO Singles switch prompt only while Switch Assist is explicitly ON.
    if (CustomBattleRules_IsShiftAssistEnabled())
        return OPTIONS_BATTLE_STYLE_SHIFT;

    // Default all battles to Set style (no post-KO switch confirmation).
    return OPTIONS_BATTLE_STYLE_SET;
}

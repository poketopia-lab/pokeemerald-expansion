#include "global.h"
#include "battle.h"
#include "battle_ai_util.h"
#include "battle_util.h"
#include "constants/battle.h"
#include "custom/abilities.h"
#include "custom/balance.h"
#include "custom/passive.h"
#include "custom/save_data.h"
#include "move.h"
#include "pokemon.h"

#if CUSTOM_BALANCE

#include "custom/move_editor.h"
#include "data/custom/generated_balance.h"

STATIC_ASSERT(ARRAY_COUNT(sCustomBalanceSpeciesOverrides) == CUSTOM_BALANCE_SPECIES_OVERRIDE_COUNT,
              CustomBalanceSpeciesOverrideCountMismatch);
STATIC_ASSERT(ARRAY_COUNT(sCustomBalanceItemOverrides) == CUSTOM_BALANCE_ITEM_OVERRIDE_COUNT,
              CustomBalanceItemOverrideCountMismatch);
STATIC_ASSERT(ARRAY_COUNT(sCustomBalanceMoveOverrides) == CUSTOM_BALANCE_MOVE_OVERRIDE_COUNT,
              CustomBalanceMoveOverrideCountMismatch);
STATIC_ASSERT(ARRAY_COUNT(sCustomBalanceChampionsMoveOverrides) == CUSTOM_BALANCE_CHAMPIONS_MOVE_OVERRIDE_COUNT,
              CustomBalanceChampionsMoveOverrideCountMismatch);
STATIC_ASSERT(ARRAY_COUNT(sCustomBalanceBonusMoves) == CUSTOM_BALANCE_BONUS_MOVE_COUNT,
              CustomBalanceBonusMoveCountMismatch);
STATIC_ASSERT(CUSTOM_BALANCE_INHERITED_BONUS_SPECIES_COUNT == 0u
              || ARRAY_COUNT(sCustomBalanceInheritedBonusSpans) == CUSTOM_BALANCE_INHERITED_BONUS_SPECIES_COUNT,
              CustomBalanceInheritedBonusSpanCountMismatch);
STATIC_ASSERT(CUSTOM_BALANCE_INHERITED_BONUS_MAX_PER_SPECIES <= CUSTOM_BALANCE_MAX_INHERITED_BONUS_MOVES,
              CustomBalanceInheritedBonusMaxPerSpeciesOverflow);

/* ROM-const Champions Mode secondary-effect overrides (indices 0..5 match gCustomBalanceChampionsEffectIdx 1..6). */
const struct AdditionalEffect gCustomBalanceChampionsEffects[6] = {
    [0] = {
        .moveEffect = MOVE_EFFECT_FLINCH,
        .chance = 20,
    },
    [1] = {
        .moveEffect = MOVE_EFFECT_FLINCH,
        .chance = 20,
    },
    [2] = {
        .moveEffect = MOVE_EFFECT_STAT_MINUS,
        .spAtk = 1,
        .chance = 10,
    },
    [3] = {
        .moveEffect = MOVE_EFFECT_RANDOM_FROM_LIST,
        .chance = 30,
        .argument.randomMoveEffects = { MOVE_EFFECT_POISON, MOVE_EFFECT_PARALYSIS, MOVE_EFFECT_SLEEP },
    },
    [4] = {
        .moveEffect = STAT_CHANGE_EFFECT_MINUS,
        .speed = 2,
    },
    [5] = {
        .moveEffect = MOVE_EFFECT_STAT_MINUS,
        .spAtk = 2,
        .self = TRUE,
    },
};

/*
 * Finds a species override entry using the O(1) ROM index table.
 *
 * Params:
 *   species - Species enum key.
 * Returns:
 *   Pointer to matching ROM entry, or NULL if absent or out of range.
 */
static const struct CustomBalanceSpeciesOverride *FindSpeciesOverride(enum Species species)
{
    u16 idx;

    // Reject sentinel and out-of-range IDs before indexing ROM.
    if (species == SPECIES_NONE || species >= NUM_SPECIES)
        return NULL;

    // O(1) direct index lookup (0xFFFF marks species without an override row).
    idx = sCustomBalanceSpeciesIndex[species];
    return (idx < CUSTOM_BALANCE_SPECIES_OVERRIDE_COUNT) ? &sCustomBalanceSpeciesOverrides[idx] : NULL;
}

/*
 * Finds an item override entry using binary search on the ID-sorted ROM table.
 *
 * Params:
 *   itemId - Item enum key.
 * Returns:
 *   Pointer to matching ROM entry, or NULL if absent or ITEM_NONE.
 */
static const struct CustomBalanceItemOverride *FindItemOverride(enum Item itemId)
{
    u32 lo = 0;
    u32 hi = CUSTOM_BALANCE_ITEM_OVERRIDE_COUNT;

    // Reject sentinel and out-of-range item IDs before searching to avoid u16 aliasing.
    if (itemId == ITEM_NONE || (u32)itemId >= ITEMS_COUNT)
        return NULL;

    // Half-open [lo, hi) binary search across ascending item IDs without narrowing.
    while (lo < hi)
    {
        u32 mid = lo + ((hi - lo) >> 1);
        u32 key = sCustomBalanceItemOverrides[mid].item;

        if (key == (u32)itemId)
            return &sCustomBalanceItemOverrides[mid];
        if (key < (u32)itemId)
            lo = mid + 1u;
        else
            hi = mid;
    }

    // No override entry exists for itemId.
    return NULL;
}

/*
 * Finds a move override entry using binary search on the ID-sorted ROM table.
 *
 * Params:
 *   moveId - Move enum key.
 * Returns:
 *   Pointer to matching ROM entry, or NULL if absent or MOVE_NONE.
 */
static const struct CustomBalanceMoveOverride *FindMoveOverride(enum Move moveId)
{
    u32 lo = 0;
    u32 hi = CUSTOM_BALANCE_MOVE_OVERRIDE_COUNT;

    // Reject sentinel and out-of-range move IDs before searching to avoid u16 aliasing.
    if (moveId == MOVE_NONE || (u32)moveId >= MOVES_COUNT_ALL)
        return NULL;

    // Half-open [lo, hi) binary search across ascending move IDs without narrowing.
    while (lo < hi)
    {
        u32 mid = lo + ((hi - lo) >> 1);
        u32 key = sCustomBalanceMoveOverrides[mid].move;

        if (key == (u32)moveId)
            return &sCustomBalanceMoveOverrides[mid];
        if (key < (u32)moveId)
            lo = mid + 1u;
        else
            hi = mid;
    }

    // No override entry exists for moveId.
    return NULL;
}

/*
 * Finds a Champions Mode move override entry using binary search on the ID-sorted ROM table.
 *
 * Params:
 *   moveId - Move enum key.
 * Returns:
 *   Pointer to matching ROM entry, or NULL if absent, MOVE_NONE, or out of range.
 */
static const struct CustomBalanceMoveOverride *FindChampionsMoveOverride(enum Move moveId)
{
    u32 lo = 0;
    u32 hi = CUSTOM_BALANCE_CHAMPIONS_MOVE_OVERRIDE_COUNT;

    // Reject sentinel and out-of-range move IDs before searching to avoid u16 aliasing.
    if (moveId == MOVE_NONE || (u32)moveId >= MOVES_COUNT_ALL)
        return NULL;

    // Half-open [lo, hi) binary search across ascending move IDs without narrowing.
    while (lo < hi)
    {
        u32 mid = lo + ((hi - lo) >> 1);
        u32 key = sCustomBalanceChampionsMoveOverrides[mid].move;

        if (key == (u32)moveId)
            return &sCustomBalanceChampionsMoveOverrides[mid];
        if (key < (u32)moveId)
            lo = mid + 1u;
        else
            hi = mid;
    }

    // No Champions move override entry exists for moveId.
    return NULL;
}

/*
 * Finds a species bonus move entry using the O(1) ROM index table.
 *
 * Params:
 *   species - Species enum key.
 * Returns:
 *   Pointer to matching ROM entry, or NULL if absent or out of range.
 */
static const struct CustomBalanceBonusMoveEntry *FindBonusMoves(enum Species species)
{
    u16 idx;

    // Reject sentinel and out-of-range IDs before indexing ROM.
    if (species == SPECIES_NONE || species >= NUM_SPECIES)
        return NULL;

    // O(1) direct index lookup (0xFFFF marks species without bonus moves).
    idx = sCustomBalanceBonusIndex[species];
    return (idx < CUSTOM_BALANCE_BONUS_MOVE_COUNT) ? &sCustomBalanceBonusMoves[idx] : NULL;
}

/*
 * Finds a species pre-evolution inherited bonus move span using the O(1) ROM index table.
 *
 * Params:
 *   species - Species enum key.
 * Returns:
 *   Pointer to matching ROM span, or NULL if absent or out of range.
 */
static const struct CustomBalanceInheritedBonusSpan *FindInheritedBonusMoves(enum Species species)
{
    u16 idx;

    // Reject sentinel and out-of-range IDs before indexing ROM.
    if (species == SPECIES_NONE || species >= NUM_SPECIES)
        return NULL;

    // O(1) direct index lookup (0xFFFF marks species without inherited bonus moves).
    idx = sCustomBalanceInheritedBonusIndex[species];
    return (idx < CUSTOM_BALANCE_INHERITED_BONUS_SPECIES_COUNT)
        ? &sCustomBalanceInheritedBonusSpans[idx]
        : NULL;
}

/*
 * Reads a single SaveBlock3 balance flag, failing closed when save is invalid.
 *
 * Params:
 *   flagId - SaveBlock3 customFlags bit index.
 * Returns:
 *   TRUE only when CustomSave_IsValid() is TRUE and flagId is set.
 */
static bool32 IsSaveFlagActive(u16 flagId)
{
    // Fail closed to vanilla OFF when CustomSaveData is uninitialized or corrupt.
    if (!CustomSave_IsValid())
        return FALSE;

    // Read the requested persistent mode bit directly from SaveBlock3.
    return CustomSave_GetFlag(flagId);
}

bool32 CustomBalance_IsStatsTypesActive(void)
{
    // Bit 24 controls species base stats and type overrides.
    return IsSaveFlagActive(CUSTOM_SAVE_FLAG_BALANCE_STATS_TYPES_ON);
}

bool32 CustomBalance_IsAbilitiesActive(void)
{
    // Bit 25 controls normal and hidden ability slot overrides.
    return IsSaveFlagActive(CUSTOM_SAVE_FLAG_BALANCE_ABILITIES_ON);
}

bool32 CustomBalance_IsItemsActive(void)
{
    // Bit 26 controls held item holdEffect and holdEffectParam overrides.
    return IsSaveFlagActive(CUSTOM_SAVE_FLAG_BALANCE_ITEMS_ON);
}

bool32 CustomBalance_IsMovesActive(void)
{
    // Bit 27 controls move power, accuracy, PP, type, and priority overrides.
    return IsSaveFlagActive(CUSTOM_SAVE_FLAG_BALANCE_MOVES_ON);
}

bool32 CustomBalance_IsBonusMovesActive(void)
{
    // Bit 28 controls runtime unlocking of per-species bonus egg moves.
    return IsSaveFlagActive(CUSTOM_SAVE_FLAG_BONUS_MOVES_ON);
}

bool32 CustomBalance_IsChampionsModeActive(void)
{
    // Fail closed to vanilla OFF when CustomSaveData is uninitialized or corrupt.
    if (!CustomSave_IsValid())
        return FALSE;

    // Bit 31 is inverted (0 = Champions Mode ON by default, 1 = OFF).
    return !CustomSave_GetFlag(CUSTOM_SAVE_FLAG_CHAMPIONS_MODE_OFF);
}

bool32 CustomBalance_IsBalanceModeActive(void)
{
    // Only the four core balance bits (24..27) participate in balance mode.
    return (CustomBalance_GetActiveModeMask() & CUSTOM_BALANCE_MODE_MASK_BALANCE_ALL) != 0;
}

/*
 * Sets or clears one persistent balance/bonus flag bit in SaveBlock3.
 *
 * Params:
 *   flagId  - SaveBlock3 customFlags bit index.
 *   enabled - Non-zero sets flagId; zero clears flagId.
 * Preconditions:
 *   gSaveBlock3Ptr points to writable SaveBlock3 storage.
 * Postconditions:
 *   Initializes CustomSaveData defaults first when the header is invalid.
 */
static void SetSaveFlagState(u16 flagId, bool32 enabled)
{
    // Ensure a valid CustomSaveData header exists before mutating persistent bits.
    if (!CustomSave_IsValid())
        CustomSave_InitDefaults();

    // Update only the requested bit.
    if (enabled)
        CustomSave_SetFlag(flagId);
    else
        CustomSave_ClearFlag(flagId);
}

void CustomBalance_SetBalanceModeEnabled(bool32 enabled)
{
    // Ensure a valid CustomSaveData header exists before mutating persistent bits.
    if (!CustomSave_IsValid())
        CustomSave_InitDefaults();

    // Update all four balance category flags together without touching bits 28..29.
    if (enabled)
    {
        CustomSave_SetFlag(CUSTOM_SAVE_FLAG_BALANCE_STATS_TYPES_ON);
        CustomSave_SetFlag(CUSTOM_SAVE_FLAG_BALANCE_ABILITIES_ON);
        CustomSave_SetFlag(CUSTOM_SAVE_FLAG_BALANCE_ITEMS_ON);
        CustomSave_SetFlag(CUSTOM_SAVE_FLAG_BALANCE_MOVES_ON);
    }
    else
    {
        CustomSave_ClearFlag(CUSTOM_SAVE_FLAG_BALANCE_STATS_TYPES_ON);
        CustomSave_ClearFlag(CUSTOM_SAVE_FLAG_BALANCE_ABILITIES_ON);
        CustomSave_ClearFlag(CUSTOM_SAVE_FLAG_BALANCE_ITEMS_ON);
        CustomSave_ClearFlag(CUSTOM_SAVE_FLAG_BALANCE_MOVES_ON);
    }
}

void CustomBalance_SetStatsTypesEnabled(bool32 enabled)
{
    // Toggle bit 24 (species base stats and type overrides) independently.
    SetSaveFlagState(CUSTOM_SAVE_FLAG_BALANCE_STATS_TYPES_ON, enabled);
}

void CustomBalance_SetAbilitiesEnabled(bool32 enabled)
{
    // Toggle bit 25 (species normal/hidden ability overrides) independently.
    SetSaveFlagState(CUSTOM_SAVE_FLAG_BALANCE_ABILITIES_ON, enabled);
}

void CustomBalance_SetItemsEnabled(bool32 enabled)
{
    // Toggle bit 26 (held item effect/param overrides) independently.
    SetSaveFlagState(CUSTOM_SAVE_FLAG_BALANCE_ITEMS_ON, enabled);
}

void CustomBalance_SetMovesEnabled(bool32 enabled)
{
    // Toggle bit 27 (move power/acc/PP/type/priority overrides) independently.
    SetSaveFlagState(CUSTOM_SAVE_FLAG_BALANCE_MOVES_ON, enabled);
}

void CustomBalance_SetBonusMovesEnabled(bool32 enabled)
{
    // Toggle only bit 28 so core balance flags (24..27) stay independent.
    SetSaveFlagState(CUSTOM_SAVE_FLAG_BONUS_MOVES_ON, enabled);
}

void CustomBalance_SetChampionsModeEnabled(bool32 enabled)
{
    // Bit 31 is inverted: clearing it enables Champions Mode, setting it disables it.
    SetSaveFlagState(CUSTOM_SAVE_FLAG_CHAMPIONS_MODE_OFF, !enabled);
}

u32 CustomBalance_MapChampionsBasePP(u32 vanillaPP)
{
    // Preserve 0 (MOVE_NONE/placeholder) and 1-PP special moves unchanged.
    if (vanillaPP <= 1u)
        return vanillaPP;

    // Map core-series base PP values onto Champions' fixed 8/12/16/20 tiers.
    if (vanillaPP <= 5u)
        return 8u;
    if (vanillaPP <= 10u)
        return 12u;
    if (vanillaPP <= 15u)
        return 16u;
    return 20u;
}

u8 CustomBalance_GetActiveModeMask(void)
{
    u8 mask = 0;

    // Fail closed to 0 when CustomSaveData is uninitialized or corrupt.
    if (!CustomSave_IsValid())
        return 0;

    // Pack SaveBlock3 bits 24..29 into low bits 0..5 and inverted bit 31 into bit 6.
    if (CustomSave_GetFlag(CUSTOM_SAVE_FLAG_BALANCE_STATS_TYPES_ON))
        mask |= CUSTOM_BALANCE_MODE_MASK_STATS_TYPES;
    if (CustomSave_GetFlag(CUSTOM_SAVE_FLAG_BALANCE_ABILITIES_ON))
        mask |= CUSTOM_BALANCE_MODE_MASK_ABILITIES;
    if (CustomSave_GetFlag(CUSTOM_SAVE_FLAG_BALANCE_ITEMS_ON))
        mask |= CUSTOM_BALANCE_MODE_MASK_ITEMS;
    if (CustomSave_GetFlag(CUSTOM_SAVE_FLAG_BALANCE_MOVES_ON))
        mask |= CUSTOM_BALANCE_MODE_MASK_MOVES;
    if (CustomSave_GetFlag(CUSTOM_SAVE_FLAG_BONUS_MOVES_ON))
        mask |= CUSTOM_BALANCE_MODE_MASK_BONUS_MOVES;
    if (CustomSave_GetFlag(CUSTOM_SAVE_FLAG_PASSIVE_ABILITY_ON))
        mask |= CUSTOM_BALANCE_MODE_MASK_PASSIVE;
    if (!CustomSave_GetFlag(CUSTOM_SAVE_FLAG_CHAMPIONS_MODE_OFF))
        mask |= CUSTOM_BALANCE_MODE_MASK_CHAMPIONS;

    // Returns 0..0x7F reflecting active runtime flags.
    return mask;
}

u32 CustomBalance_GetSpeciesBaseStat(enum Species species, u32 statIndex, u32 vanillaVal)
{
    const struct CustomBalanceSpeciesOverride *entry;
    u32 overrideVal = 0;

    // Fast path: preserve vanilla stat when stats/types mode is OFF.
    if (!CustomBalance_IsStatsTypesActive())
        return vanillaVal;

    // Return vanilla when species has no override entry.
    entry = FindSpeciesOverride(species);
    if (entry == NULL)
        return vanillaVal;

    // Select the requested stat field (0 means keep vanilla).
    switch (statIndex)
    {
    case STAT_HP:
        overrideVal = entry->baseHP;
        break;
    case STAT_ATK:
        overrideVal = entry->baseAttack;
        break;
    case STAT_DEF:
        overrideVal = entry->baseDefense;
        break;
    case STAT_SPATK:
        overrideVal = entry->baseSpAttack;
        break;
    case STAT_SPDEF:
        overrideVal = entry->baseSpDefense;
        break;
    case STAT_SPEED:
        overrideVal = entry->baseSpeed;
        break;
    default:
        return vanillaVal;
    }

    // Return override only when explicitly populated (non-zero).
    return (overrideVal != 0u) ? overrideVal : vanillaVal;
}

enum Type CustomBalance_GetSpeciesType(enum Species species, u8 slot, enum Type vanillaType)
{
    const struct CustomBalanceSpeciesOverride *entry;
    u8 overrideType;

    // Fast path: preserve vanilla type when mode is OFF or slot is out of bounds.
    if (!CustomBalance_IsStatsTypesActive() || slot >= 2u)
        return vanillaType;

    // Return vanilla when species has no override entry.
    entry = FindSpeciesOverride(species);
    if (entry == NULL)
        return vanillaType;

    // TYPE_NONE (0) denotes keeping the vanilla type for this slot.
    overrideType = (slot == 0u) ? entry->type1 : entry->type2;
    return (overrideType != TYPE_NONE) ? (enum Type)overrideType : vanillaType;
}

enum Ability CustomBalance_GetSpeciesAbility(enum Species species, u8 slot, enum Ability vanillaAbility)
{
    const struct CustomBalanceSpeciesOverride *entry;
    u16 overrideAbility;

    // Fast path: preserve vanilla ability when mode is OFF or slot is out of bounds.
    if (!CustomBalance_IsAbilitiesActive() || slot >= NUM_ABILITY_SLOTS)
        return vanillaAbility;

    // Return vanilla when species has no override entry.
    entry = FindSpeciesOverride(species);
    if (entry == NULL)
        return vanillaAbility;

    // Only CUSTOM_BALANCE_ABILITY_KEEP (0xFFFF) keeps vanilla; ABILITY_NONE (0) clears.
    overrideAbility = entry->abilities[slot];
    return (overrideAbility != CUSTOM_BALANCE_ABILITY_KEEP) ? (enum Ability)overrideAbility : vanillaAbility;
}

enum HoldEffect CustomBalance_GetItemHoldEffect(enum Item itemId, enum HoldEffect vanillaEffect)
{
    const struct CustomBalanceItemOverride *entry;

    // Fast path: preserve vanilla effect when items mode is OFF.
    if (!CustomBalance_IsItemsActive())
        return vanillaEffect;

    // Return vanilla when item has no override entry or effect flag is unset.
    entry = FindItemOverride(itemId);
    if (entry == NULL || !(entry->flags & CUSTOM_BALANCE_ITEM_FLAG_EFFECT))
        return vanillaEffect;

    // Return the overridden HoldEffect enum value.
    return (enum HoldEffect)entry->holdEffect;
}

u32 CustomBalance_GetItemHoldEffectParam(enum Item itemId, u32 vanillaParam)
{
    const struct CustomBalanceItemOverride *entry;

    // Fast path: preserve vanilla param when items mode is OFF.
    if (!CustomBalance_IsItemsActive())
        return vanillaParam;

    // Return vanilla when item has no override entry or param flag is unset.
    entry = FindItemOverride(itemId);
    if (entry == NULL || !(entry->flags & CUSTOM_BALANCE_ITEM_FLAG_PARAM))
        return vanillaParam;

    // Return the overridden holdEffectParam value.
    return entry->holdEffectParam;
}

enum Type CustomBalance_GetMoveType(enum Move moveId, enum Type vanillaType)
{
    enum Type resolved = vanillaType;
    const struct CustomBalanceMoveOverride *entry;

    // Guard sentinel and out-of-range move IDs before consulting runtime layers.
    if (moveId == MOVE_NONE || (u32)moveId >= MOVES_COUNT_ALL)
        return vanillaType;

    // Layer 1: Champions Mode move type changes (when active).
    if (CustomBalance_IsChampionsModeActive())
    {
        entry = FindChampionsMoveOverride(moveId);
        if (entry != NULL && (entry->flags & CUSTOM_BALANCE_MOVE_FLAG_TYPE))
            resolved = (enum Type)entry->type;
    }

    // Layer 2: Balance Mode move type overrides sit on top of Champions Mode.
    if (CustomBalance_IsMovesActive())
    {
        entry = FindMoveOverride(moveId);
        if (entry != NULL && (entry->flags & CUSTOM_BALANCE_MOVE_FLAG_TYPE))
            resolved = (enum Type)entry->type;
    }

    // Return the layered type (or vanillaType when neither layer overrides it).
    return resolved;
}

u32 CustomBalance_GetMovePower(enum Move moveId, u32 vanillaPower)
{
    u32 resolved = vanillaPower;
    const struct CustomBalanceMoveOverride *entry;

    // Guard sentinel and out-of-range move IDs before consulting runtime layers.
    if (moveId == MOVE_NONE || (u32)moveId >= MOVES_COUNT_ALL)
        return vanillaPower;

    // Layer 1: Champions Mode base power adjustments (when active).
    if (CustomBalance_IsChampionsModeActive())
    {
        entry = FindChampionsMoveOverride(moveId);
        if (entry != NULL && (entry->flags & CUSTOM_BALANCE_MOVE_FLAG_POWER))
            resolved = entry->power;
    }

    // Layer 2: Balance Mode base power overrides sit on top of Champions Mode.
    if (CustomBalance_IsMovesActive())
    {
        entry = FindMoveOverride(moveId);
        if (entry != NULL && (entry->flags & CUSTOM_BALANCE_MOVE_FLAG_POWER))
            resolved = entry->power;
    }

    // Return the layered base power.
    return resolved;
}

u32 CustomBalance_GetMoveAccuracy(enum Move moveId, u32 vanillaAccuracy)
{
    u32 resolved = vanillaAccuracy;
    const struct CustomBalanceMoveOverride *entry;

    // Guard sentinel and out-of-range move IDs before consulting runtime layers.
    if (moveId == MOVE_NONE || (u32)moveId >= MOVES_COUNT_ALL)
        return vanillaAccuracy;

    // Layer 1: Champions Mode accuracy adjustments (including 0 = never misses).
    if (CustomBalance_IsChampionsModeActive())
    {
        entry = FindChampionsMoveOverride(moveId);
        if (entry != NULL && (entry->flags & CUSTOM_BALANCE_MOVE_FLAG_ACCURACY))
            resolved = entry->accuracy;
    }

    // Layer 2: Balance Mode accuracy overrides sit on top of Champions Mode.
    if (CustomBalance_IsMovesActive())
    {
        entry = FindMoveOverride(moveId);
        if (entry != NULL && (entry->flags & CUSTOM_BALANCE_MOVE_FLAG_ACCURACY))
            resolved = entry->accuracy;
    }

    // Return the layered move accuracy.
    return resolved;
}

u32 CustomBalance_GetMovePP(enum Move moveId, u32 vanillaPP)
{
    u32 resolved = vanillaPP;
    const struct CustomBalanceMoveOverride *entry;

    // Guard sentinel, out-of-range IDs, and 0-PP unimplemented placeholders.
    if (moveId == MOVE_NONE || (u32)moveId >= MOVES_COUNT_ALL || vanillaPP == 0u)
        return vanillaPP;

    // Layer 1: Champions Mode maps standard moves to fixed 8/12/16/20 tiers + explicit exceptions.
    if (CustomBalance_IsChampionsModeActive())
    {
        if ((u32)moveId < MOVES_COUNT_GEN9)
            resolved = CustomBalance_MapChampionsBasePP(vanillaPP);
        entry = FindChampionsMoveOverride(moveId);
        if (entry != NULL && (entry->flags & CUSTOM_BALANCE_MOVE_FLAG_PP))
            resolved = entry->pp;
    }

    // Layer 2: Balance Mode 4-tier PP overrides sit on top of Champions Mode.
    if (CustomBalance_IsMovesActive())
    {
        entry = FindMoveOverride(moveId);
        if (entry != NULL && (entry->flags & CUSTOM_BALANCE_MOVE_FLAG_PP))
            resolved = entry->pp;
    }

    // Return the layered base PP (CalculatePPWithBonus skips PP Ups when Champions Mode is ON).
    return resolved;
}

s32 CustomBalance_GetMovePriority(enum Move moveId, s32 vanillaPriority)
{
    s32 resolved = vanillaPriority;
    const struct CustomBalanceMoveOverride *entry;

    // Guard sentinel and out-of-range move IDs before consulting runtime layers.
    if (moveId == MOVE_NONE || (u32)moveId >= MOVES_COUNT_ALL)
        return vanillaPriority;

    // Layer 1: Champions Mode priority overrides (currently empty, reserved for parity).
    if (CustomBalance_IsChampionsModeActive())
    {
        entry = FindChampionsMoveOverride(moveId);
        if (entry != NULL && (entry->flags & CUSTOM_BALANCE_MOVE_FLAG_PRIORITY))
            resolved = entry->priority;
    }

    // Layer 2: Balance Mode priority overrides sit on top of Champions Mode.
    if (CustomBalance_IsMovesActive())
    {
        entry = FindMoveOverride(moveId);
        if (entry != NULL && (entry->flags & CUSTOM_BALANCE_MOVE_FLAG_PRIORITY))
            resolved = entry->priority;
    }

    // Return the layered signed priority.
    return resolved;
}

bool32 CustomBalance_IsMoveBalanceModified(enum Move moveId)
{
    // Guard invalid IDs and Balance Moves OFF state.
    if (!CustomBalance_IsMovesActive() || moveId == MOVE_NONE || (u32)moveId >= MOVES_COUNT_ALL)
        return FALSE;

    // Non-NULL lookup means an explicit Balance Moves table override is active.
    return (FindMoveOverride(moveId) != NULL);
}

bool32 CustomBalance_IsMoveChampionsModified(enum Move moveId)
{
    // Guard invalid IDs and Champions Mode OFF state.
    if (!CustomBalance_IsChampionsModeActive() || moveId == MOVE_NONE || (u32)moveId >= MOVES_COUNT_ALL)
        return FALSE;

    // Explicit numerical Champions move override (power/acc/PP/type/priority).
    if (FindChampionsMoveOverride(moveId) != NULL)
        return TRUE;

    // Explicit Champions target or secondary-effect overrides (excluding universal PP scaling).
    switch (moveId)
    {
    case MOVE_MILK_DRINK:
    case MOVE_FREEZE_DRY:
    case MOVE_ROCK_SLIDE:
    case MOVE_IRON_HEAD:
    case MOVE_MOONBLAST:
    case MOVE_DIRE_CLAW:
    case MOVE_TOXIC_THREAD:
    case MOVE_MAKE_IT_RAIN:
        return TRUE;
    default:
        break;
    }

    // No explicit Champions spec override on this move.
    return FALSE;
}

u32 CustomBalance_GetMoveAdditionalEffectCount(enum Move moveId, u32 vanillaCount)
{
    // Fast path: preserve vanilla additional effect count when Champions Mode is OFF.
    if (!CustomBalance_IsChampionsModeActive())
        return vanillaCount;

    // Freeze-Dry loses its 10% freeze/frostbite secondary effect in Champions.
    if (moveId == MOVE_FREEZE_DRY)
        return 0u;

    // All other moves retain their vanilla additionalEffects array length.
    return vanillaCount;
}

const struct AdditionalEffect *CustomBalance_GetMoveAdditionalEffectById(
    enum Move moveId, u32 effect, const struct AdditionalEffect *vanillaEffect)
{
    // Fast path: preserve vanilla AdditionalEffect pointer when Champions Mode is OFF.
    if (!CustomBalance_IsChampionsModeActive())
        return vanillaEffect;

    // Substitute Champions-tuned secondary chances and stat-drop stages by move and index.
    switch (moveId)
    {
    case MOVE_ROCK_SLIDE:
        if (effect == 0u)
            return &gCustomBalanceChampionsEffects[0];
        break;
    case MOVE_IRON_HEAD:
        if (effect == 0u)
            return &gCustomBalanceChampionsEffects[1];
        break;
    case MOVE_MOONBLAST:
        if (effect == 0u)
            return &gCustomBalanceChampionsEffects[2];
        break;
    case MOVE_DIRE_CLAW:
        if (effect == 0u)
            return &gCustomBalanceChampionsEffects[3];
        break;
    case MOVE_TOXIC_THREAD:
        if (effect == 0u)
            return &gCustomBalanceChampionsEffects[4];
        break;
    case MOVE_MAKE_IT_RAIN:
        if (effect == 1u)
            return &gCustomBalanceChampionsEffects[5];
        break;
    default:
        break;
    }

    // Return vanilla AdditionalEffect for untouched moves or indices.
    return vanillaEffect;
}

u8 CustomBalance_GetSpeciesBonusMoves(enum Species species, u16 *outMoves, u8 maxMoves)
{
    const struct CustomBalanceBonusMoveEntry *entry;
    u8 copyCount;
    u8 i;

    // Data-table query ignores CUSTOM_SAVE_FLAG_BONUS_MOVES_ON; return 0 if absent.
    entry = FindBonusMoves(species);
    if (entry == NULL)
        return 0;

    // Copy at most min(entry->count, maxMoves) when the caller supplied a buffer.
    if (outMoves != NULL)
    {
        copyCount = (entry->count < maxMoves) ? entry->count : maxMoves;
        for (i = 0; i < copyCount; i++)
            outMoves[i] = entry->moves[i];
    }

    // Always report the full ROM bonus move count even if output was truncated.
    return entry->count;
}

bool32 CustomBalance_IsSpeciesBonusMove(enum Species species, enum Move move)
{
    const struct CustomBalanceBonusMoveEntry *entry;
    u8 i;

    // Reject MOVE_NONE and out-of-range move IDs to avoid u16 aliasing.
    if (move == MOVE_NONE || (u32)move >= MOVES_COUNT)
        return FALSE;

    // Look up the species entry independently of the runtime toggle bit.
    entry = FindBonusMoves(species);
    if (entry == NULL)
        return FALSE;

    // Scan the small fixed list (at most 4 moves) using u32 equality to avoid narrowing.
    for (i = 0; i < entry->count; i++)
    {
        if ((u32)entry->moves[i] == (u32)move)
            return TRUE;
    }

    // Move is not in this species' bonus move list.
    return FALSE;
}

u8 CustomBalance_GetSpeciesInheritedBonusMoves(enum Species species, u16 *outMoves, u8 maxMoves)
{
    const struct CustomBalanceInheritedBonusSpan *span;
    u8 copyCount;
    u8 i;

    // Data-table query ignores CUSTOM_SAVE_FLAG_BONUS_MOVES_ON; return 0 if absent.
    span = FindInheritedBonusMoves(species);
    if (span == NULL || span->count == 0u)
        return 0;

    // Copy at most min(span->count, maxMoves) when the caller supplied a buffer.
    if (outMoves != NULL)
    {
        copyCount = (span->count < maxMoves) ? span->count : maxMoves;
        for (i = 0; i < copyCount; i++)
            outMoves[i] = sCustomBalanceInheritedBonusMoves[span->offset + i];
    }

    // Always report the full inherited bonus move count even if output was truncated.
    return span->count;
}

bool32 CustomBalance_IsSpeciesInheritedBonusMove(enum Species species, enum Move move)
{
    const struct CustomBalanceInheritedBonusSpan *span;
    u8 i;

    // Reject MOVE_NONE and out-of-range move IDs to avoid u16 aliasing.
    if (move == MOVE_NONE || (u32)move >= MOVES_COUNT)
        return FALSE;

    // Look up the species' pre-evolution inherited span independently of the toggle bit.
    span = FindInheritedBonusMoves(species);
    if (span == NULL || span->count == 0u)
        return FALSE;

    // Scan the compact pre-evolution inherited move span using u32 equality.
    for (i = 0; i < span->count; i++)
    {
        if ((u32)sCustomBalanceInheritedBonusMoves[span->offset + i] == (u32)move)
            return TRUE;
    }

    // Move is not in this species' inherited bonus move list.
    return FALSE;
}

bool32 CustomBalance_IsDisallowedBonusMoveSlow(enum Species species, enum Move move)
{
    // Guard sentinel and out-of-range move IDs before table and save checks.
    if (move == MOVE_NONE || (u32)move >= MOVES_COUNT)
        return FALSE;

    // Check O(1) ROM own and pre-evolution inherited bonus tables before SaveBlock3 validation.
    if (!CustomBalance_IsSpeciesBonusMove(species, move)
     && !CustomBalance_IsSpeciesInheritedBonusMove(species, move))
        return FALSE;

    // Never lock moves when save header is invalid or BONUS MOVES is ON (both via gSaveBlock3Ptr).
    if (!CustomSave_IsValid() || CustomSave_GetFlag(CUSTOM_SAVE_FLAG_BONUS_MOVES_ON))
        return FALSE;

    // Defense-in-depth: never lock a move reachable via vanilla learnset layers.
    if (CustomMoveEditor_CanSpeciesLearnMoveVanilla(species, move))
        return FALSE;

    // Disallowed non-vanilla bonus move while BONUS MOVES is OFF.
    return TRUE;
}

void CustomBalance_OnModeChanged(void)
{
    u32 i;

    // Refresh stats and clamp downward PP across all active non-egg party slots.
    for (i = 0; i < PARTY_SIZE; i++)
    {
        struct Pokemon *mon = &gParties[B_TRAINER_PLAYER][i];
        u8 ppBonuses;
        u32 slot;

        // Skip empty slots, Eggs, and Bad Eggs.
        if (GetMonData(mon, MON_DATA_SPECIES) == SPECIES_NONE
         || GetMonData(mon, MON_DATA_IS_EGG)
         || GetMonData(mon, MON_DATA_SANITY_IS_BAD_EGG))
            continue;

        // Recalculate stats (preserves fainted 0 HP, clamps hp <= maxHP, keeps full HP full).
        CalculateMonStats(mon);

        // Clamp current PP downward to match any reduced base PP without altering moves or PP Ups.
        ppBonuses = GetMonData(mon, MON_DATA_PP_BONUSES);
        for (slot = 0; slot < MAX_MON_MOVES; slot++)
        {
            enum Move move = GetMonData(mon, MON_DATA_MOVE1 + slot);
            u8 maxPp;
            u8 curPp;

            if (move == MOVE_NONE)
                continue;

            maxPp = CalculatePPWithBonus(move, ppBonuses, slot);
            curPp = GetMonData(mon, MON_DATA_PP1 + slot);
            if (curPp > maxPp)
                SetMonData(mon, MON_DATA_PP1 + slot, &maxPp);
        }
    }
}

bool32 CustomBalance_IsUnownSpecies(enum Species species)
{
    // Match both base Unown A (201) and the contiguous Unown B..Question range.
    return (species == SPECIES_UNOWN
         || (species >= SPECIES_UNOWN_B && species <= SPECIES_UNOWN_QUESTION));
}

u32 CustomBalance_GetUnownHiddenPowerBasePower(enum BattlerId battlerAtk, u32 vanillaPower)
{
    // Keep vanilla base power whenever Balance Moves mode is OFF or battler is invalid.
    if (!CustomBalance_IsMovesActiveFast() || (u32)battlerAtk >= MAX_BATTLERS_COUNT)
        return vanillaPower;

    // Raise Hidden Power base power to 85 exclusively for Unown forms.
    if (CustomBalance_IsUnownSpecies(gBattleMons[battlerAtk].species))
        return 85u;

    return vanillaPower;
}

/*
 * Checks whether a single defender ability grants full immunity or absorption
 * to candidate type `atkType` (used by Unown's adaptive Hidden Power).
 *
 * Params:
 *   ability       - Defender ability to test (normal or active passive).
 *   atkType       - Candidate Hidden Power type.
 *   isGrounded    - TRUE when defender is forced to the ground (Gravity/Iron Ball/etc.).
 *   effMultiplier - Raw type-chart UQ4.12 multiplier for Wonder Guard check.
 * Returns:
 *   TRUE when ability negates damage from `atkType`; FALSE otherwise.
 */
static bool32 DoesAbilityNegateUnownHiddenPower(enum Ability ability,
                                               enum Type atkType,
                                               bool32 isGrounded,
                                               uq4_12_t effMultiplier)
{
    // Wonder Guard blocks all non-super-effective attacks.
    if (ability == ABILITY_WONDER_GUARD && effMultiplier <= UQ_4_12(1.0))
        return TRUE;

    // Type-absorbing and airborne immunities.
    switch (atkType)
    {
    case TYPE_GROUND:
        if (!isGrounded
         && (ability == ABILITY_LEVITATE
          || ability == ABILITY_EELEVATE
          || CustomAbilities_IsAirborne(ability)))
            return TRUE;
        if (ability == ABILITY_EARTH_EATER)
            return TRUE;
        break;
    case TYPE_FIRE:
        if (ability == ABILITY_FLASH_FIRE || ability == ABILITY_WELL_BAKED_BODY)
            return TRUE;
        break;
    case TYPE_WATER:
        if (ability == ABILITY_WATER_ABSORB
         || ability == ABILITY_DRY_SKIN
         || ability == ABILITY_STORM_DRAIN)
            return TRUE;
        break;
    case TYPE_ELECTRIC:
        if (ability == ABILITY_VOLT_ABSORB
         || ability == ABILITY_LIGHTNING_ROD
         || ability == ABILITY_MOTOR_DRIVE)
            return TRUE;
        break;
    case TYPE_GRASS:
        if (ability == ABILITY_SAP_SIPPER)
            return TRUE;
        break;
    case TYPE_POISON:
        if (CustomAbilities_AbsorbsPoison(ability))
            return TRUE;
        break;
    default:
        break;
    }

    return FALSE;
}

void CustomBalance_TrySetUnownHiddenPowerType(enum BattlerId battlerAtk,
                                              enum BattlerId battlerDef,
                                              enum Ability abilityDef,
                                              enum HoldEffect holdEffectDef,
                                              u32 checkPassive)
{
    u32 weather;
    bool32 isGrounded;
    enum Ability passiveDef = ABILITY_NONE;
    enum Type defTypes[3];
    enum Type bestType = TYPE_NONE;
    u32 bestScore = 0;

    // Guard mode, battler range, Unown identity, live target, and Electrify override.
    if (!CustomBalance_IsMovesActiveFast()
     || (u32)battlerAtk >= MAX_BATTLERS_COUNT
     || (u32)battlerDef >= MAX_BATTLERS_COUNT
     || !CustomBalance_IsUnownSpecies(gBattleMons[battlerAtk].species)
     || !IsBattlerAlive(battlerDef)
     || gBattleMons[battlerAtk].volatiles.electrified)
        return;

    // Resolve defender's live types (respecting Terastallization, Soak, Roost, etc.).
    defTypes[0] = gBattleMons[battlerDef].types[0];
    defTypes[1] = gBattleMons[battlerDef].types[1];
    defTypes[2] = gBattleMons[battlerDef].types[2];

    weather = GetWeather();
    isGrounded = (gFieldStatuses & STATUS_FIELD_GRAVITY)
              || gBattleMons[battlerDef].volatiles.smackDown
              || gBattleMons[battlerDef].volatiles.root
              || holdEffectDef == HOLD_EFFECT_IRON_BALL;

#if CUSTOM_PASSIVE_ABILITY
    if (checkPassive != PASSIVE_QUERY_NONE && CUSTOM_PASSIVE_IS_MAYBE_ON())
        passiveDef = CustomPassive_GetQueryPassive(battlerDef, abilityDef, checkPassive);
#else
    (void)checkPassive;
#endif

    // Score all 17 non-Normal attacking types (including Fairy, matching Legends: Arceus).
    for (enum Type atkType = TYPE_FIGHTING; atkType < NUMBER_OF_MON_TYPES; atkType++)
    {
        uq4_12_t eff = UQ_4_12(1.0);
        u32 score;

        if (atkType == TYPE_MYSTERY || atkType == TYPE_STELLAR)
            continue;

        // Primal weather completely negates Fire in Heavy Rain and Water in Harsh Sun.
        if ((atkType == TYPE_FIRE && (weather & B_WEATHER_RAIN_PRIMAL))
         || (atkType == TYPE_WATER && (weather & B_WEATHER_SUN_PRIMAL)))
            continue;

        // Air Balloon grants Ground immunity while ungrounded.
        if (atkType == TYPE_GROUND && !isGrounded && holdEffectDef == HOLD_EFFECT_AIR_BALLOON)
            continue;

        // Accumulate type-chart multipliers across all distinct defender types.
        for (u32 ti = 0; ti < 3u; ti++)
        {
            enum Type dt = defTypes[ti];
            uq4_12_t mod;

            if (dt == TYPE_NONE || dt == TYPE_MYSTERY || dt == TYPE_STELLAR)
                continue;
            if ((ti == 1u && dt == defTypes[0])
             || (ti == 2u && (dt == defTypes[0] || dt == defTypes[1])))
                continue;
            if (dt == TYPE_FLYING && gBattleMons[battlerDef].volatiles.roostActive)
                continue;

            mod = GetTypeModifier(atkType, dt);
            if (mod == UQ_4_12(0.0) && holdEffectDef == HOLD_EFFECT_RING_TARGET)
                mod = UQ_4_12(1.0);
            if (atkType == TYPE_GROUND && dt == TYPE_FLYING && isGrounded)
                mod = UQ_4_12(1.0);

            eff = uq4_12_multiply(eff, mod);
        }

        // Skip types blocked by type immunities or defender normal/passive abilities.
        if (eff == UQ_4_12(0.0))
            continue;
        if (DoesAbilityNegateUnownHiddenPower(abilityDef, atkType, isGrounded, eff))
            continue;
        if (passiveDef != ABILITY_NONE
         && DoesAbilityNegateUnownHiddenPower(passiveDef, atkType, isGrounded, eff))
            continue;

        // Weight STAB by 1.5x (3/2) so 4x non-STAB > 2x STAB > 2x non-STAB > 1x STAB.
        score = (u32)eff * (IS_BATTLER_OF_TYPE(battlerAtk, atkType) ? 3u : 2u);
        if (score > bestScore)
        {
            bestScore = score;
            bestType = atkType;
        }
    }

    // Apply the winning adaptive type; leave IV-based type intact if all types were blocked.
    if (bestType != TYPE_NONE)
        gBattleStruct->dynamicMoveType = bestType;
}

bool32 CustomBalance_IsWeatherCategoryMove(enum Move move)
{
    // Match the 6 weather setters and 9 weather-synergy moves boosted by Forecast.
    switch (move)
    {
    case MOVE_SUNNY_DAY:
    case MOVE_RAIN_DANCE:
    case MOVE_SNOWSCAPE:
    case MOVE_HAIL:
    case MOVE_SANDSTORM:
    case MOVE_CHILLY_RECEPTION:
    case MOVE_WEATHER_BALL:
    case MOVE_AURORA_VEIL:
    case MOVE_MORNING_SUN:
    case MOVE_THUNDER:
    case MOVE_BLEAKWIND_STORM:
    case MOVE_ICY_WIND:
    case MOVE_SPRINGTIDE_STORM:
    case MOVE_SANDSEAR_STORM:
    case MOVE_HURRICANE:
        return TRUE;
    default:
        return FALSE;
    }
}

bool32 CustomBalance_DoesMoveTriggerGulpMissile(enum Move move)
{
    // Guard Balance Abilities mode and empty move slots.
    if (!CustomBalance_IsAbilitiesActiveFast() || move == MOVE_NONE)
        return FALSE;

    // Allow any damaging Water-type move to reload Cramorant's Gulp Missile form.
    return (GetMoveType(move) == TYPE_WATER && GetMoveCategory(move) != DAMAGE_CATEGORY_STATUS);
}

u32 CustomBalance_GetGulpMissileDamageDivisor(void)
{
    // Deal 1/3 max HP in Balance Abilities mode vs vanilla 1/4 max HP.
    return CustomBalance_IsAbilitiesActiveFast() ? 3u : 4u;
}

u32 CustomBalance_GetSlowStartTurns(void)
{
    // Shorten Slow Start from vanilla 5 turns to 4 turns in Balance Abilities mode.
    return CustomBalance_IsAbilitiesActiveFast() ? 4u : B_SLOW_START_TIMER;
}

u32 CustomBalance_GetVictoryStarAccuracyMultiplier(void)
{
    // Raise Victory Star accuracy from vanilla 1.1x to 1.2x in Balance Abilities mode.
    return CustomBalance_IsAbilitiesActiveFast() ? 120u : 110u;
}

s32 CustomBalance_GetVictoryStarCritStageBonus(const struct DamageContext *ctx)
{
    // Guard Balance Abilities mode, null context, and out-of-range attacker slot.
    if (!CustomBalance_IsAbilitiesActiveFast() || ctx == NULL || ctx->battlerAtk >= gBattlersCount)
        return 0;

    // Grant +1 crit stage when the attacker itself has Victory Star (normal or passive).
    if (CustomPassive_HasCalcAbility(ctx, ctx->battlerAtk, ABILITY_VICTORY_STAR))
        return 1;

    // In doubles, also grant +1 crit stage when a living partner has Victory Star (capped at +1).
    if (IsDoubleBattle())
    {
        enum BattlerId partner = GetPartnerBattler(ctx->battlerAtk);

        if (partner < gBattlersCount
         && IsBattlerAlive(partner)
         && CustomPassive_HasCalcAbility(ctx, partner, ABILITY_VICTORY_STAR))
            return 1;
    }

    // No active Victory Star on attacker's side.
    return 0;
}

bool32 CustomBalance_HasVictoryStarAiCritBonus(enum BattlerId battler)
{
    // Guard Balance Abilities mode and invalid battler index.
    if (!CustomBalance_IsAbilitiesActiveFast() || battler >= gBattlersCount)
        return FALSE;

    // Check attacker's own AI-known normal or passive Victory Star.
    if (AI_HasAbility(battler, ABILITY_VICTORY_STAR))
        return TRUE;

    // In doubles, also check a living partner's AI-known normal or passive Victory Star.
    if (IsDoubleBattle())
    {
        enum BattlerId partner = GetPartnerBattler(battler);

        if (partner < gBattlersCount
         && IsBattlerAlive(partner)
         && AI_HasAbility(partner, ABILITY_VICTORY_STAR))
            return TRUE;
    }

    // Neither attacker nor living partner exposes Victory Star to the AI.
    return FALSE;
}

uq4_12_t CustomBalance_GetDeepSeaToothAtkModifier(enum Species species, enum Move move)
{
    u32 boostPercent;

    // Fast path: preserve vanilla Clamperl-only behavior when Balance Items is OFF.
    if (!CustomBalance_IsItemsActiveFast())
        return UQ_4_12(1.0);

    // Only Huntail using physical moves receives the Balance Mode tooth boost.
    if (species != SPECIES_HUNTAIL || !IsBattleMovePhysical(move))
        return UQ_4_12(1.0);

    // Read TSV-configured percentage boost (default 30 -> 1.3x); 0 disables the boost.
    boostPercent = CustomBalance_GetItemHoldEffectParam(ITEM_DEEP_SEA_TOOTH, 0u);
    if (boostPercent == 0u)
        return UQ_4_12(1.0);
    if (boostPercent > 100u)
        boostPercent = 100u;

    // Convert percentage into Q4.12 multiplier rounded to nearest (30 -> 5325 == UQ_4_12(1.3)).
    return (uq4_12_t)(UQ_4_12(1.0) + ((4096u * boostPercent + 50u) / 100u));
}

uq4_12_t CustomBalance_GetDeepSeaScaleDefModifier(enum Species species, bool32 usesDefStat)
{
    u32 boostPercent;

    // Fast path: preserve vanilla Clamperl-only behavior when Balance Items is OFF.
    if (!CustomBalance_IsItemsActiveFast())
        return UQ_4_12(1.0);

    // Only Gorebyss taking Sp. Def-targeted moves receives the Balance Mode scale boost.
    if (species != SPECIES_GOREBYSS || usesDefStat)
        return UQ_4_12(1.0);

    // Read TSV-configured percentage boost (default 50 -> 1.5x); 0 disables the boost.
    boostPercent = CustomBalance_GetItemHoldEffectParam(ITEM_DEEP_SEA_SCALE, 0u);
    if (boostPercent == 0u)
        return UQ_4_12(1.0);
    if (boostPercent > 100u)
        boostPercent = 100u;

    // Convert percentage into Q4.12 multiplier rounded to nearest (50 -> 6144 == UQ_4_12(1.5)).
    return (uq4_12_t)(UQ_4_12(1.0) + ((4096u * boostPercent + 50u) / 100u));
}

#if P_FAMILY_DARUMAKA
/*
 * Balance Abilities form-change table for Standard Darmanitan only.
 * Enters Zen Mode immediately on send-out at any HP (<= 100%) and retains it
 * across healing and switches, reverting cleanly on faint or battle end.
 */
static const struct FormChange sCustomBalanceDarmanitanFormChangeTable[] =
{
    {FORM_CHANGE_BATTLE_HP_PERCENT_SEND_OUT, SPECIES_DARMANITAN_ZEN,      ABILITY_ZEN_MODE, HP_LOWER_EQ_THAN, 100},
    {FORM_CHANGE_FAINT,                      SPECIES_DARMANITAN_STANDARD},
    {FORM_CHANGE_END_BATTLE,                 SPECIES_DARMANITAN_STANDARD},
    {FORM_CHANGE_TERMINATOR},
};
#endif // P_FAMILY_DARUMAKA

const struct FormChange *CustomBalance_GetSpeciesFormChanges(enum Species species,
                                                             const struct FormChange *vanillaFormChanges)
{
    // Fast path: preserve vanilla form-change tables when Balance Abilities is OFF.
    if (!CustomBalance_IsAbilitiesActiveFast())
        return vanillaFormChanges;

#if P_FAMILY_DARUMAKA
    // Standard Darmanitan only; Galarian Darmanitan keeps its vanilla HP <= 50% rule.
    if (species == SPECIES_DARMANITAN_STANDARD || species == SPECIES_DARMANITAN_ZEN)
        return sCustomBalanceDarmanitanFormChangeTable;
#endif

    // Leave all other species' form-change tables untouched.
    return vanillaFormChanges;
}

bool32 CustomBalance_AllowsLightBall(enum Species species)
{
    // Partner Pikachu never receives the Light Ball multiplier.
    if (species == SPECIES_PIKACHU_STARTER)
        return FALSE;

    // Cap Pikachu forms are excluded from Light Ball when Balance Items is ON.
    if (CustomBalance_IsItemsActiveFast()
     && species >= SPECIES_PIKACHU_ORIGINAL
     && species <= SPECIES_PIKACHU_WORLD)
        return FALSE;

    // Regular Pikachu (and G-Max Pikachu from regular Pikachu) keeps Light Ball.
    return TRUE;
}

bool32 CustomBalance_AllowsLightBallForBattler(enum BattlerId battler)
{
    enum Species lightBallSpecies;
    struct PartyState *atkPartyState;

    // Guard out-of-range battler indices defensively.
    if ((u32)battler >= MAX_BATTLERS_COUNT)
        return TRUE;

    // Resolve original species if currently Gigantamaxed so Partner/Cap forms stay excluded.
    lightBallSpecies = gBattleMons[battler].species;
    atkPartyState = GetBattlerPartyState(battler);
    if (lightBallSpecies == SPECIES_PIKACHU_GMAX
     && atkPartyState != NULL
     && atkPartyState->changedSpecies != SPECIES_NONE)
    {
        lightBallSpecies = atkPartyState->changedSpecies;
    }

    return CustomBalance_AllowsLightBall(lightBallSpecies);
}

#else // !CUSTOM_BALANCE

bool32 CustomBalance_IsStatsTypesActive(void)
{
    return FALSE;
}

bool32 CustomBalance_IsAbilitiesActive(void)
{
    return FALSE;
}

bool32 CustomBalance_IsItemsActive(void)
{
    return FALSE;
}

bool32 CustomBalance_IsMovesActive(void)
{
    return FALSE;
}

bool32 CustomBalance_IsBonusMovesActive(void)
{
    return FALSE;
}

bool32 CustomBalance_IsChampionsModeActive(void)
{
    return FALSE;
}

bool32 CustomBalance_IsBalanceModeActive(void)
{
    return FALSE;
}

void CustomBalance_SetBalanceModeEnabled(bool32 enabled)
{
    (void)enabled;
}

void CustomBalance_SetStatsTypesEnabled(bool32 enabled)
{
    (void)enabled;
}

void CustomBalance_SetAbilitiesEnabled(bool32 enabled)
{
    (void)enabled;
}

void CustomBalance_SetItemsEnabled(bool32 enabled)
{
    (void)enabled;
}

void CustomBalance_SetMovesEnabled(bool32 enabled)
{
    (void)enabled;
}

void CustomBalance_SetBonusMovesEnabled(bool32 enabled)
{
    (void)enabled;
}

void CustomBalance_SetChampionsModeEnabled(bool32 enabled)
{
    (void)enabled;
}

u32 CustomBalance_MapChampionsBasePP(u32 vanillaPP)
{
    return vanillaPP;
}

u8 CustomBalance_GetActiveModeMask(void)
{
    return 0;
}

u32 CustomBalance_GetSpeciesBaseStat(enum Species species, u32 statIndex, u32 vanillaVal)
{
    (void)species;
    (void)statIndex;
    return vanillaVal;
}

enum Type CustomBalance_GetSpeciesType(enum Species species, u8 slot, enum Type vanillaType)
{
    (void)species;
    (void)slot;
    return vanillaType;
}

enum Ability CustomBalance_GetSpeciesAbility(enum Species species, u8 slot, enum Ability vanillaAbility)
{
    (void)species;
    (void)slot;
    return vanillaAbility;
}

enum HoldEffect CustomBalance_GetItemHoldEffect(enum Item itemId, enum HoldEffect vanillaEffect)
{
    (void)itemId;
    return vanillaEffect;
}

u32 CustomBalance_GetItemHoldEffectParam(enum Item itemId, u32 vanillaParam)
{
    (void)itemId;
    return vanillaParam;
}

enum Type CustomBalance_GetMoveType(enum Move moveId, enum Type vanillaType)
{
    (void)moveId;
    return vanillaType;
}

u32 CustomBalance_GetMovePower(enum Move moveId, u32 vanillaPower)
{
    (void)moveId;
    return vanillaPower;
}

u32 CustomBalance_GetMoveAccuracy(enum Move moveId, u32 vanillaAccuracy)
{
    (void)moveId;
    return vanillaAccuracy;
}

u32 CustomBalance_GetMovePP(enum Move moveId, u32 vanillaPP)
{
    (void)moveId;
    return vanillaPP;
}

s32 CustomBalance_GetMovePriority(enum Move moveId, s32 vanillaPriority)
{
    (void)moveId;
    return vanillaPriority;
}

bool32 CustomBalance_IsMoveBalanceModified(enum Move moveId)
{
    (void)moveId;
    return FALSE;
}

bool32 CustomBalance_IsMoveChampionsModified(enum Move moveId)
{
    (void)moveId;
    return FALSE;
}

u32 CustomBalance_GetMoveAdditionalEffectCount(enum Move moveId, u32 vanillaCount)
{
    (void)moveId;
    return vanillaCount;
}

const struct AdditionalEffect *CustomBalance_GetMoveAdditionalEffectById(
    enum Move moveId, u32 effect, const struct AdditionalEffect *vanillaEffect)
{
    (void)moveId;
    (void)effect;
    return vanillaEffect;
}

u8 CustomBalance_GetSpeciesBonusMoves(enum Species species, u16 *outMoves, u8 maxMoves)
{
    (void)species;
    (void)outMoves;
    (void)maxMoves;
    return 0;
}

bool32 CustomBalance_IsSpeciesBonusMove(enum Species species, enum Move move)
{
    (void)species;
    (void)move;
    return FALSE;
}

u8 CustomBalance_GetSpeciesInheritedBonusMoves(enum Species species, u16 *outMoves, u8 maxMoves)
{
    (void)species;
    (void)outMoves;
    (void)maxMoves;
    return 0;
}

bool32 CustomBalance_IsSpeciesInheritedBonusMove(enum Species species, enum Move move)
{
    (void)species;
    (void)move;
    return FALSE;
}

bool32 CustomBalance_IsDisallowedBonusMoveSlow(enum Species species, enum Move move)
{
    (void)species;
    (void)move;
    return FALSE;
}

void CustomBalance_OnModeChanged(void)
{
}

bool32 CustomBalance_IsUnownSpecies(enum Species species)
{
    (void)species;
    return FALSE;
}

u32 CustomBalance_GetUnownHiddenPowerBasePower(enum BattlerId battlerAtk, u32 vanillaPower)
{
    (void)battlerAtk;
    return vanillaPower;
}

void CustomBalance_TrySetUnownHiddenPowerType(enum BattlerId battlerAtk,
                                              enum BattlerId battlerDef,
                                              enum Ability abilityDef,
                                              enum HoldEffect holdEffectDef,
                                              u32 checkPassive)
{
    (void)battlerAtk;
    (void)battlerDef;
    (void)abilityDef;
    (void)holdEffectDef;
    (void)checkPassive;
}

bool32 CustomBalance_IsWeatherCategoryMove(enum Move move)
{
    (void)move;
    return FALSE;
}

bool32 CustomBalance_DoesMoveTriggerGulpMissile(enum Move move)
{
    (void)move;
    return FALSE;
}

u32 CustomBalance_GetGulpMissileDamageDivisor(void)
{
    return 4u;
}

u32 CustomBalance_GetSlowStartTurns(void)
{
    return B_SLOW_START_TIMER;
}

u32 CustomBalance_GetVictoryStarAccuracyMultiplier(void)
{
    return 110u;
}

s32 CustomBalance_GetVictoryStarCritStageBonus(const struct DamageContext *ctx)
{
    (void)ctx;
    return 0;
}

bool32 CustomBalance_HasVictoryStarAiCritBonus(enum BattlerId battler)
{
    (void)battler;
    return FALSE;
}

uq4_12_t CustomBalance_GetDeepSeaToothAtkModifier(enum Species species, enum Move move)
{
    (void)species;
    (void)move;
    return UQ_4_12(1.0);
}

uq4_12_t CustomBalance_GetDeepSeaScaleDefModifier(enum Species species, bool32 usesDefStat)
{
    (void)species;
    (void)usesDefStat;
    return UQ_4_12(1.0);
}

const struct FormChange *CustomBalance_GetSpeciesFormChanges(enum Species species,
                                                             const struct FormChange *vanillaFormChanges)
{
    (void)species;
    return vanillaFormChanges;
}

bool32 CustomBalance_AllowsLightBall(enum Species species)
{
    return (species != SPECIES_PIKACHU_STARTER);
}

bool32 CustomBalance_AllowsLightBallForBattler(enum BattlerId battler)
{
    if ((u32)battler >= MAX_BATTLERS_COUNT)
        return TRUE;
    return (gBattleMons[battler].species != SPECIES_PIKACHU_STARTER);
}

#endif // CUSTOM_BALANCE

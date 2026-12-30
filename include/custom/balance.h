#ifndef GUARD_CUSTOM_BALANCE_H
#define GUARD_CUSTOM_BALANCE_H

#include "global.h"
#include "fpmath.h"
#include "constants/abilities.h"
#include "constants/battle.h"
#include "constants/hold_effects.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/pokemon.h"
#include "constants/species.h"
#include "custom/save_data.h"

struct DamageContext;

#define CUSTOM_BALANCE_MAX_BONUS_MOVES            4u
#define CUSTOM_BALANCE_MAX_INHERITED_BONUS_MOVES  16u
#define CUSTOM_BALANCE_BONUS_SPECIES_BITSET_BYTES ((NUM_SPECIES + 7u) / 8u)
#define CUSTOM_BALANCE_MOVE_BITSET_BYTES          ((MOVES_COUNT_GEN9 + 7u) / 8u)
#define CUSTOM_BALANCE_FLAG_BIT_BYTE3(flagId)     (1u << ((flagId) - 24u))

#define CUSTOM_BALANCE_MODE_MASK_STATS_TYPES  (1u << 0)
#define CUSTOM_BALANCE_MODE_MASK_ABILITIES    (1u << 1)
#define CUSTOM_BALANCE_MODE_MASK_ITEMS        (1u << 2)
#define CUSTOM_BALANCE_MODE_MASK_MOVES        (1u << 3)
#define CUSTOM_BALANCE_MODE_MASK_BONUS_MOVES  (1u << 4)
#define CUSTOM_BALANCE_MODE_MASK_PASSIVE      (1u << 5)
#define CUSTOM_BALANCE_MODE_MASK_CHAMPIONS    (1u << 6)
#define CUSTOM_BALANCE_MODE_MASK_BALANCE_ALL  0x0Fu
#define CUSTOM_BALANCE_MODE_MASK_RECALC_ALL   (CUSTOM_BALANCE_MODE_MASK_BALANCE_ALL | CUSTOM_BALANCE_MODE_MASK_CHAMPIONS)
#define CUSTOM_BALANCE_CHAMPIONS_BIT_BYTE3    CUSTOM_BALANCE_FLAG_BIT_BYTE3(CUSTOM_SAVE_FLAG_CHAMPIONS_MODE_OFF)

struct AdditionalEffect;

#if CUSTOM_BALANCE
extern const u8 gCustomBalanceBonusSpeciesBits[CUSTOM_BALANCE_BONUS_SPECIES_BITSET_BYTES];
extern const u8 gCustomBalanceEffectiveBonusSpeciesBits[CUSTOM_BALANCE_BONUS_SPECIES_BITSET_BYTES];
extern const u8 gCustomBalanceBonusMoveBits[CUSTOM_BALANCE_MOVE_BITSET_BYTES];
extern const u8 gCustomBalanceMovePowerBits[CUSTOM_BALANCE_MOVE_BITSET_BYTES];
extern const u8 gCustomBalanceMoveAccuracyBits[CUSTOM_BALANCE_MOVE_BITSET_BYTES];
extern const u8 gCustomBalanceMovePpOverrideBits[CUSTOM_BALANCE_MOVE_BITSET_BYTES];
extern const u8 gCustomBalanceMoveTypeBits[CUSTOM_BALANCE_MOVE_BITSET_BYTES];
extern const u8 gCustomBalanceMovePriorityBits[CUSTOM_BALANCE_MOVE_BITSET_BYTES];
extern const u8 gCustomBalanceChampionsEffectIdx[MOVES_COUNT_GEN9];
extern struct SaveBlock3 gSaveblock3;

/*
 * Ultra-cheap branch hint for hot getters whose slow-path callee validates
 * CustomSave_IsValid() (magic and version) via gSaveBlock3Ptr. Reads
 * gSaveblock3.custom.customFlags[3] directly (gSaveBlock3Ptr is initialized
 * once to &gSaveblock3 and never reassigned) with an unlikely hint so the
 * default OFF path skips pointer indirection, literal-pool magic loads,
 * extra callee-saved registers, and taken jumps in AI loops.
 */
#define CUSTOM_BALANCE_FLAG_BIT_MAYBE_ON(flagId) \
    __builtin_expect((gSaveblock3.custom.customFlags[3] & CUSTOM_BALANCE_FLAG_BIT_BYTE3(flagId)) != 0u, 0)

/*
 * Single-byte branch hint for Champions Mode (bit 31 = sign bit clear) with zero
 * literal-pool magic load; slow-path callees validate CustomSave_IsValid() via gSaveBlock3Ptr.
 */
#define CUSTOM_BALANCE_CHAMPIONS_MAYBE_ON() \
    __builtin_expect(((s8)gSaveblock3.custom.customFlags[3]) >= 0, 0)

/*
 * Single-byte branch hint for any runtime move layer (Champions Mode bit 31 == 0 OR
 * Balance Moves bit 27 == 1). When both are OFF (bit 31 == 1 and bit 27 == 0), exits
 * immediately with zero magic load and zero ROM bitset reads.
 */
#define CUSTOM_BALANCE_MOVE_LAYER_MAYBE_ON() \
    __builtin_expect( \
        (gSaveblock3.custom.customFlags[3] \
         & (CUSTOM_BALANCE_CHAMPIONS_BIT_BYTE3 | CUSTOM_BALANCE_FLAG_BIT_BYTE3(CUSTOM_SAVE_FLAG_BALANCE_MOVES_ON))) \
        != CUSTOM_BALANCE_CHAMPIONS_BIT_BYTE3, \
        0)

/*
 * O(1) inline ROM bitset check skipping out-of-line binary search for 95-99.9% of moves
 * even while Champions Mode or Balance Moves is active.
 */
static inline bool32 CustomBalance_MoveBitSet(const u8 *bits, enum Move moveId)
{
    u32 id = (u32)moveId;
    return id < MOVES_COUNT_GEN9 && ((bits[id >> 3] & (1u << (id & 7u))) != 0u);
}

/*
 * Inline Champions 4-tier base-PP mapping (1->1, 2..5->8, 6..10->12, 11..15->16, >=16->20)
 * used on the GetMovePP hot path for the 98% of moves without an explicit PP exception.
 */
static inline u8 CustomBalance_MapChampionsBasePPInline(u8 basePP)
{
    if (basePP <= 1u)
        return basePP;
    if (basePP <= 5u)
        return 8u;
    if (basePP <= 10u)
        return 12u;
    if (basePP <= 15u)
        return 16u;
    return 20u;
}

/*
 * Fast inline predicate for Champions Mode (bit 31 clear on a valid SaveBlock3 header).
 * Exits immediately on invalid magic so upstream battle tests incur zero cross-TU overhead.
 */
static inline bool32 CustomBalance_IsChampionsModeActiveFast(void)
{
    return gSaveBlock3Ptr != NULL
        && __builtin_expect(gSaveBlock3Ptr->custom.magic == CUSTOM_SAVE_MAGIC, 0)
        && gSaveBlock3Ptr->custom.version == CUSTOM_SAVE_VERSION
        && (gSaveBlock3Ptr->custom.customFlags[3] & CUSTOM_BALANCE_CHAMPIONS_BIT_BYTE3) == 0u;
}

/*
 * Fast inline predicate for a balance/bonus bit inside customFlags[3] (bits 24..31).
 * Checks customFlags[3] before magic/version so the default OFF path exits with zero
 * cross-TU calls.
 */
static inline bool32 CustomBalance_IsByte3FlagActiveFast(u8 bitMask)
{
    return gSaveBlock3Ptr != NULL
        && __builtin_expect((gSaveBlock3Ptr->custom.customFlags[3] & bitMask) != 0u, 0)
        && gSaveBlock3Ptr->custom.magic == CUSTOM_SAVE_MAGIC
        && gSaveBlock3Ptr->custom.version == CUSTOM_SAVE_VERSION;
}

static inline bool32 CustomBalance_IsStatsTypesActiveFast(void)
{
    return CustomBalance_IsByte3FlagActiveFast(CUSTOM_BALANCE_FLAG_BIT_BYTE3(CUSTOM_SAVE_FLAG_BALANCE_STATS_TYPES_ON));
}

static inline bool32 CustomBalance_IsAbilitiesActiveFast(void)
{
    return CustomBalance_IsByte3FlagActiveFast(CUSTOM_BALANCE_FLAG_BIT_BYTE3(CUSTOM_SAVE_FLAG_BALANCE_ABILITIES_ON));
}

static inline bool32 CustomBalance_IsItemsActiveFast(void)
{
    return CustomBalance_IsByte3FlagActiveFast(CUSTOM_BALANCE_FLAG_BIT_BYTE3(CUSTOM_SAVE_FLAG_BALANCE_ITEMS_ON));
}

static inline bool32 CustomBalance_IsMovesActiveFast(void)
{
    return CustomBalance_IsByte3FlagActiveFast(CUSTOM_BALANCE_FLAG_BIT_BYTE3(CUSTOM_SAVE_FLAG_BALANCE_MOVES_ON));
}

static inline bool32 CustomBalance_IsBonusMovesActiveFast(void)
{
    return CustomBalance_IsByte3FlagActiveFast(CUSTOM_BALANCE_FLAG_BIT_BYTE3(CUSTOM_SAVE_FLAG_BONUS_MOVES_ON));
}

/*
 * Maps the 22 upstream GEN_CHAMPIONS battle config tags to bit indices 0..21
 * (32 for all other tags). Evaluated at compile time inside each inline
 * GetConfig_<tag>() getter so non-Champions configs fold to zero overhead.
 */
#define CUSTOM_BALANCE_CHAMPIONS_RULE_BIT(tag) \
    ((tag) == CONFIG_B_PARALYSIS_CHANCE ? 0u : \
     (tag) == CONFIG_B_SLEEP_TURNS ? 1u : \
     (tag) == CONFIG_B_FREEZE_TURNS ? 2u : \
     (tag) == CONFIG_B_MEGA_EVO_SPEED_SWAP ? 3u : \
     (tag) == CONFIG_B_KNOCK_OFF_REMOVAL ? 4u : \
     (tag) == CONFIG_B_FIRST_TURN_MOVE ? 5u : \
     (tag) == CONFIG_B_SALT_CURE_DAMAGE ? 6u : \
     (tag) == CONFIG_B_BELCH_SELECTABLE ? 7u : \
     (tag) == CONFIG_B_STUFF_CHEEKS_SELECTABLE ? 8u : \
     (tag) == CONFIG_B_SPIT_UP_SELECTABLE ? 9u : \
     (tag) == CONFIG_B_MOVES_THAT_REMOVE_TYPE ? 10u : \
     (tag) == CONFIG_B_LAST_RESORT_SELECTABLE ? 11u : \
     (tag) == CONFIG_B_FAINT_MOVE_EFFECT_TIMING ? 12u : \
     (tag) == CONFIG_B_SHEER_FORCE_TIMING ? 13u : \
     (tag) == CONFIG_B_ENCORE_PRIORITY ? 14u : \
     (tag) == CONFIG_B_RAGE_FIST ? 15u : \
     (tag) == CONFIG_B_MOVE_EFFECTS_BEFORE_MOVES ? 16u : \
     (tag) == CONFIG_B_QUEUED_SWITCH_TIMINGS ? 17u : \
     (tag) == CONFIG_B_UNSEEN_FIST_PIERCING_DRILL ? 18u : \
     (tag) == CONFIG_B_RUN_AWAY ? 19u : \
     (tag) == CONFIG_B_EMERGENCY_EXIT ? 20u : \
     (tag) == CONFIG_B_FAINTING_KEEPS_FORM ? 21u : 32u)

#define CUSTOM_BALANCE_IS_CHAMPIONS_RULE_TAG(tag) (CUSTOM_BALANCE_CHAMPIONS_RULE_BIT(tag) < 32u)

/*
 * Resolves a move's target with Champions Mode runtime overrides applied.
 *
 * Params:
 *   moveId        - Move enum to inspect.
 *   vanillaTarget - Fallback vanilla target from gMovesInfo.
 * Returns:
 *   TARGET_USER_OR_ALLY for MOVE_MILK_DRINK when Champions Mode is active;
 *   otherwise vanillaTarget.
 */
static inline enum MoveTarget CustomBalance_GetMoveTarget(enum Move moveId, enum MoveTarget vanillaTarget)
{
    if (__builtin_expect(moveId == MOVE_MILK_DRINK && CustomBalance_IsChampionsModeActiveFast(), 0))
        return TARGET_USER_OR_ALLY;
    return vanillaTarget;
}

/*
 * O(1) inline lookup checking whether species has any entry in the ROM bonus-move bitset.
 * Independent of CUSTOM_SAVE_FLAG_BONUS_MOVES_ON.
 */
static inline bool32 CustomBalance_SpeciesHasBonusMovesFast(enum Species species)
{
    u32 sp = (u32)species;
    if (sp == SPECIES_NONE || sp >= NUM_SPECIES)
        return FALSE;
    return (gCustomBalanceBonusSpeciesBits[sp >> 3] & (1u << (sp & 7u))) != 0u;
}

/*
 * O(1) inline lookup checking whether species has any own or pre-evolution inherited
 * bonus move in the ROM effective bonus-species bitset.
 * Independent of CUSTOM_SAVE_FLAG_BONUS_MOVES_ON.
 */
static inline bool32 CustomBalance_SpeciesHasEffectiveBonusMovesFast(enum Species species)
{
    u32 sp = (u32)species;
    if (sp == SPECIES_NONE || sp >= NUM_SPECIES)
        return FALSE;
    return (gCustomBalanceEffectiveBonusSpeciesBits[sp >> 3] & (1u << (sp & 7u))) != 0u;
}
#else
#define CUSTOM_BALANCE_FLAG_BIT_MAYBE_ON(flagId) 0
#define CUSTOM_BALANCE_CHAMPIONS_MAYBE_ON() 0
#define CUSTOM_BALANCE_MOVE_LAYER_MAYBE_ON() 0
#define CUSTOM_BALANCE_CHAMPIONS_RULE_BIT(tag) 32u
#define CUSTOM_BALANCE_IS_CHAMPIONS_RULE_TAG(tag) 0

static inline enum MoveTarget CustomBalance_GetMoveTarget(enum Move moveId, enum MoveTarget vanillaTarget)
{
    (void)moveId;
    return vanillaTarget;
}

static inline bool32 CustomBalance_IsChampionsModeActiveFast(void)
{
    return FALSE;
}

static inline bool32 CustomBalance_IsByte3FlagActiveFast(u8 bitMask)
{
    (void)bitMask;
    return FALSE;
}

static inline bool32 CustomBalance_IsStatsTypesActiveFast(void)
{
    return FALSE;
}

static inline bool32 CustomBalance_IsAbilitiesActiveFast(void)
{
    return FALSE;
}

static inline bool32 CustomBalance_IsItemsActiveFast(void)
{
    return FALSE;
}

static inline bool32 CustomBalance_IsMovesActiveFast(void)
{
    return FALSE;
}

static inline bool32 CustomBalance_IsBonusMovesActiveFast(void)
{
    return FALSE;
}

static inline bool32 CustomBalance_SpeciesHasBonusMovesFast(enum Species species)
{
    (void)species;
    return FALSE;
}

static inline bool32 CustomBalance_SpeciesHasEffectiveBonusMovesFast(enum Species species)
{
    (void)species;
    return FALSE;
}
#endif

/*
 * Checks whether species base-stat and type overrides are active.
 *
 * Preconditions:
 *   gSaveBlock3Ptr points to initialized SaveBlock3 storage.
 * Returns:
 *   TRUE when CustomSave_IsValid() is TRUE and bit 24 is set; FALSE otherwise
 *   (including when CUSTOM_BALANCE is compiled out or save header is invalid).
 */
bool32 CustomBalance_IsStatsTypesActive(void);

/*
 * Checks whether species normal/hidden ability overrides are active.
 *
 * Preconditions:
 *   gSaveBlock3Ptr points to initialized SaveBlock3 storage.
 * Returns:
 *   TRUE when CustomSave_IsValid() is TRUE and bit 25 is set; FALSE otherwise.
 */
bool32 CustomBalance_IsAbilitiesActive(void);

/*
 * Checks whether held item holdEffect/holdEffectParam overrides are active.
 *
 * Preconditions:
 *   gSaveBlock3Ptr points to initialized SaveBlock3 storage.
 * Returns:
 *   TRUE when CustomSave_IsValid() is TRUE and bit 26 is set; FALSE otherwise.
 */
bool32 CustomBalance_IsItemsActive(void);

/*
 * Checks whether move power/accuracy/PP/type/priority overrides are active.
 *
 * Preconditions:
 *   gSaveBlock3Ptr points to initialized SaveBlock3 storage.
 * Returns:
 *   TRUE when CustomSave_IsValid() is TRUE and bit 27 is set; FALSE otherwise.
 */
bool32 CustomBalance_IsMovesActive(void);

/*
 * Checks whether per-species bonus egg move unlocks are active.
 *
 * Preconditions:
 *   gSaveBlock3Ptr points to initialized SaveBlock3 storage.
 * Returns:
 *   TRUE when CustomSave_IsValid() is TRUE and bit 28 is set; FALSE otherwise.
 */
bool32 CustomBalance_IsBonusMovesActive(void);

/*
 * Checks whether Champions Mode (fixed 8/12/16/20 PP, no PP Ups, Champions move data) is active.
 *
 * Preconditions:
 *   gSaveBlock3Ptr points to initialized SaveBlock3 storage.
 * Returns:
 *   TRUE when CustomSave_IsValid() is TRUE and bit 31 (CHAMPIONS_MODE_OFF) is clear;
 *   FALSE otherwise (including when CUSTOM_BALANCE is compiled out or save header is invalid).
 */
bool32 CustomBalance_IsChampionsModeActive(void);

/*
 * Enables or disables Champions Mode (bit 31 inverted: enabled clears bit 31).
 *
 * Params:
 *   enabled - Non-zero enables Champions Mode (clears bit 31); zero disables it (sets bit 31).
 * Preconditions:
 *   gSaveBlock3Ptr points to writable SaveBlock3 storage.
 * Postconditions:
 *   If CustomSave_IsValid() was FALSE, CustomSave_InitDefaults() runs first.
 *   Other balance, bonus-move, and passive flags remain unchanged.
 */
void CustomBalance_SetChampionsModeEnabled(bool32 enabled);

/*
 * Maps a core-series vanilla base PP onto Champions' fixed 4-tier PP scale.
 *
 * Params:
 *   vanillaPP - Core-series base PP from gMovesInfo.
 * Returns:
 *   0 for 0, 1 for 1, 8 for 2..5, 12 for 6..10, 16 for 11..15, and 20 for >= 16.
 */
u32 CustomBalance_MapChampionsBasePP(u32 vanillaPP);

/*
 * Checks whether any core balance override category (bits 24..27) is active.
 *
 * Preconditions:
 *   gSaveBlock3Ptr points to initialized SaveBlock3 storage.
 * Returns:
 *   TRUE iff CustomSave_IsValid() is TRUE and at least one of bits 24..27 is set.
 *   Bits 28 (bonus moves) and 29 (passive ability) do not affect this result.
 */
bool32 CustomBalance_IsBalanceModeActive(void);

/*
 * Enables or disables all four core balance categories (bits 24..27) together.
 *
 * Params:
 *   enabled - Non-zero sets bits 24..27; zero clears bits 24..27.
 * Preconditions:
 *   gSaveBlock3Ptr points to writable SaveBlock3 storage.
 * Postconditions:
 *   If CustomSave_IsValid() was FALSE, CustomSave_InitDefaults() runs first.
 *   Bits 28 (bonus moves) and 29 (passive ability) remain unchanged.
 *   No-op when CUSTOM_BALANCE is compiled out.
 */
void CustomBalance_SetBalanceModeEnabled(bool32 enabled);

/*
 * Enables or disables species base-stat and type overrides (bit 24) independently.
 *
 * Params:
 *   enabled - Non-zero sets bit 24; zero clears bit 24.
 * Preconditions:
 *   gSaveBlock3Ptr points to writable SaveBlock3 storage.
 * Postconditions:
 *   If CustomSave_IsValid() was FALSE, CustomSave_InitDefaults() runs first.
 *   Other balance, bonus-move, and passive flags remain unchanged.
 */
void CustomBalance_SetStatsTypesEnabled(bool32 enabled);

/*
 * Enables or disables species normal/hidden ability overrides (bit 25) independently.
 *
 * Params:
 *   enabled - Non-zero sets bit 25; zero clears bit 25.
 * Preconditions:
 *   gSaveBlock3Ptr points to writable SaveBlock3 storage.
 * Postconditions:
 *   If CustomSave_IsValid() was FALSE, CustomSave_InitDefaults() runs first.
 *   Other balance, bonus-move, and passive flags remain unchanged.
 */
void CustomBalance_SetAbilitiesEnabled(bool32 enabled);

/*
 * Enables or disables held item effect/param overrides (bit 26) independently.
 *
 * Params:
 *   enabled - Non-zero sets bit 26; zero clears bit 26.
 * Preconditions:
 *   gSaveBlock3Ptr points to writable SaveBlock3 storage.
 * Postconditions:
 *   If CustomSave_IsValid() was FALSE, CustomSave_InitDefaults() runs first.
 *   Other balance, bonus-move, and passive flags remain unchanged.
 */
void CustomBalance_SetItemsEnabled(bool32 enabled);

/*
 * Enables or disables move power/accuracy/PP/type/priority overrides (bit 27) independently.
 *
 * Params:
 *   enabled - Non-zero sets bit 27; zero clears bit 27.
 * Preconditions:
 *   gSaveBlock3Ptr points to writable SaveBlock3 storage.
 * Postconditions:
 *   If CustomSave_IsValid() was FALSE, CustomSave_InitDefaults() runs first.
 *   Other balance, bonus-move, and passive flags remain unchanged.
 */
void CustomBalance_SetMovesEnabled(bool32 enabled);

/*
 * Enables or disables per-species bonus egg moves (bit 28) independently.
 *
 * Params:
 *   enabled - Non-zero sets bit 28; zero clears bit 28.
 * Preconditions:
 *   gSaveBlock3Ptr points to writable SaveBlock3 storage.
 * Postconditions:
 *   If CustomSave_IsValid() was FALSE, CustomSave_InitDefaults() runs first.
 *   Bits 24..27 and bit 29 remain unchanged.
 *   No-op when CUSTOM_BALANCE is compiled out.
 */
void CustomBalance_SetBonusMovesEnabled(bool32 enabled);

/*
 * Packs persistent runtime mode bits 24..29 into bits 0..5 of a u8 bitmask.
 *
 * Preconditions:
 *   gSaveBlock3Ptr points to initialized SaveBlock3 storage.
 * Returns:
 *   Bitmask using CUSTOM_BALANCE_MODE_MASK_*; 0 when CustomSave_IsValid() is
 *   FALSE or CUSTOM_BALANCE is compiled out.
 */
u8 CustomBalance_GetActiveModeMask(void);

/*
 * Resolves a species base stat with optional balance override applied.
 *
 * Params:
 *   species    - Species enum to look up (SPECIES_NONE / >= NUM_SPECIES pass through).
 *   statIndex  - One of STAT_HP, STAT_ATK, STAT_DEF, STAT_SPATK, STAT_SPDEF, STAT_SPEED.
 *   vanillaVal - Fallback vanilla base stat from gSpeciesInfo.
 * Returns:
 *   Overridden base stat when stats/types mode is active and the entry specifies
 *   a non-zero override for statIndex; otherwise vanillaVal.
 */
u32 CustomBalance_GetSpeciesBaseStat(enum Species species, u32 statIndex, u32 vanillaVal);

/*
 * Resolves a species type slot with optional balance override applied.
 *
 * Params:
 *   species     - Species enum to look up.
 *   slot        - Type slot index (0 or 1); any value >= 2 returns vanillaType.
 *   vanillaType - Fallback vanilla type from gSpeciesInfo.
 * Returns:
 *   Overridden type when stats/types mode is active, slot < 2, and the entry's
 *   override type is not TYPE_NONE; otherwise vanillaType.
 */
enum Type CustomBalance_GetSpeciesType(enum Species species, u8 slot, enum Type vanillaType);

/*
 * Resolves a species ability slot with optional balance override applied.
 *
 * Params:
 *   species        - Species enum to look up.
 *   slot           - Ability slot index [0..NUM_ABILITY_SLOTS-1].
 *   vanillaAbility - Fallback vanilla ability from gSpeciesInfo.
 * Returns:
 *   Overridden ability when abilities mode is active, slot < NUM_ABILITY_SLOTS,
 *   and the entry value is not CUSTOM_BALANCE_ABILITY_KEEP (0xFFFF). Note that
 *   ABILITY_NONE (0) is an explicit clear, not a keep sentinel.
 */
enum Ability CustomBalance_GetSpeciesAbility(enum Species species, u8 slot, enum Ability vanillaAbility);

/*
 * Resolves a held item's HoldEffect with optional balance override applied.
 *
 * Params:
 *   itemId        - Item enum to look up.
 *   vanillaEffect - Fallback vanilla holdEffect from gItemsInfo.
 * Returns:
 *   Overridden HoldEffect when items mode is active and CUSTOM_BALANCE_ITEM_FLAG_EFFECT
 *   is set on the item entry; otherwise vanillaEffect.
 */
enum HoldEffect CustomBalance_GetItemHoldEffect(enum Item itemId, enum HoldEffect vanillaEffect);

/*
 * Resolves a held item's holdEffectParam with optional balance override applied.
 *
 * Params:
 *   itemId       - Item enum to look up.
 *   vanillaParam - Fallback vanilla holdEffectParam from gItemsInfo.
 * Returns:
 *   Overridden param when items mode is active and CUSTOM_BALANCE_ITEM_FLAG_PARAM
 *   is set on the item entry; otherwise vanillaParam.
 */
u32 CustomBalance_GetItemHoldEffectParam(enum Item itemId, u32 vanillaParam);

/*
 * Resolves a move's elemental type with optional balance override applied.
 *
 * Params:
 *   moveId      - Move enum to look up.
 *   vanillaType - Fallback vanilla type from gMovesInfo.
 * Returns:
 *   Overridden type when moves mode is active and CUSTOM_BALANCE_MOVE_FLAG_TYPE
 *   is set on the move entry; otherwise vanillaType.
 */
enum Type CustomBalance_GetMoveType(enum Move moveId, enum Type vanillaType);

/*
 * Resolves a move's base power with optional balance override applied.
 *
 * Params:
 *   moveId       - Move enum to look up.
 *   vanillaPower - Fallback vanilla power from gMovesInfo.
 * Returns:
 *   Overridden power when moves mode is active and CUSTOM_BALANCE_MOVE_FLAG_POWER
 *   is set on the move entry; otherwise vanillaPower.
 */
u32 CustomBalance_GetMovePower(enum Move moveId, u32 vanillaPower);

/*
 * Resolves a move's accuracy with optional balance override applied.
 *
 * Params:
 *   moveId          - Move enum to look up.
 *   vanillaAccuracy - Fallback vanilla accuracy from gMovesInfo.
 * Returns:
 *   Overridden accuracy when moves mode is active and CUSTOM_BALANCE_MOVE_FLAG_ACCURACY
 *   is set on the move entry; otherwise vanillaAccuracy.
 */
u32 CustomBalance_GetMoveAccuracy(enum Move moveId, u32 vanillaAccuracy);

/*
 * Resolves a move's base PP with optional balance override applied.
 *
 * Params:
 *   moveId    - Move enum to look up.
 *   vanillaPP - Fallback vanilla PP from gMovesInfo.
 * Returns:
 *   Overridden PP when moves mode is active and CUSTOM_BALANCE_MOVE_FLAG_PP
 *   is set on the move entry; otherwise vanillaPP.
 */
u32 CustomBalance_GetMovePP(enum Move moveId, u32 vanillaPP);

/*
 * Resolves a move's priority with optional Champions and Balance overrides applied.
 *
 * Params:
 *   moveId          - Move enum to look up.
 *   vanillaPriority - Fallback vanilla priority from gMovesInfo.
 * Returns:
 *   Effective signed priority across Vanilla -> Champions -> Balance Moves layers.
 */
s32 CustomBalance_GetMovePriority(enum Move moveId, s32 vanillaPriority);

/*
 * Reports whether `moveId` has an explicit Balance Moves override active right now.
 *
 * Params:
 *   moveId - Move enum to inspect.
 * Returns:
 *   TRUE when Balance Moves mode is ON and `moveId` appears in the balance moves table;
 *   FALSE otherwise.
 */
bool32 CustomBalance_IsMoveBalanceModified(enum Move moveId);

/*
 * Reports whether `moveId` has an explicit Champions Mode move override active right now
 * (excluding universal base-PP tier scaling).
 *
 * Params:
 *   moveId - Move enum to inspect.
 * Returns:
 *   TRUE when Champions Mode is ON and `moveId` has an explicit Champions numerical,
 *   target, or secondary-effect override; FALSE otherwise.
 */
bool32 CustomBalance_IsMoveChampionsModified(enum Move moveId);

/*
 * Resolves a move's additional effect count with Champions Mode applied.
 *
 * Params:
 *   moveId       - Move enum to look up.
 *   vanillaCount - Fallback vanilla numAdditionalEffects from gMovesInfo.
 * Returns:
 *   0 for MOVE_FREEZE_DRY when Champions Mode is active; otherwise vanillaCount.
 */
u32 CustomBalance_GetMoveAdditionalEffectCount(enum Move moveId, u32 vanillaCount);

/*
 * Resolves one AdditionalEffect pointer with Champions Mode secondary-effect tweaks applied.
 *
 * Params:
 *   moveId        - Move enum to look up.
 *   effect        - Zero-based index into the move's additionalEffects array.
 *   vanillaEffect - Fallback vanilla AdditionalEffect pointer from gMovesInfo.
 * Returns:
 *   ROM-const Champions override AdditionalEffect pointer for modified moves/indices
 *   when Champions Mode is active; otherwise vanillaEffect.
 */
const struct AdditionalEffect *CustomBalance_GetMoveAdditionalEffectById(
    enum Move moveId, u32 effect, const struct AdditionalEffect *vanillaEffect);

/*
 * Copies a species' bonus egg moves from the ROM table into outMoves.
 * This is a data-table query independent of CUSTOM_SAVE_FLAG_BONUS_MOVES_ON.
 *
 * Params:
 *   species  - Species enum to look up (returns 0 for SPECIES_NONE / >= NUM_SPECIES).
 *   outMoves - Optional destination array; if NULL, only the count is returned.
 *   maxMoves - Maximum number of move IDs to write into outMoves.
 * Returns:
 *   Full number of bonus moves defined for species (0 if none or invalid species),
 *   even when maxMoves is smaller than that count.
 */
u8 CustomBalance_GetSpeciesBonusMoves(enum Species species, u16 *outMoves, u8 maxMoves);

/*
 * Tests whether a move belongs to a species' bonus egg move list.
 * This is a data-table query independent of CUSTOM_SAVE_FLAG_BONUS_MOVES_ON.
 *
 * Params:
 *   species - Species enum to look up.
 *   move    - Move enum to test (MOVE_NONE always returns FALSE).
 * Returns:
 *   TRUE iff move appears in the species' ROM bonus move entry; FALSE otherwise.
 */
bool32 CustomBalance_IsSpeciesBonusMove(enum Species species, enum Move move);

/*
 * Copies non-vanilla bonus moves inherited by `species` from its pre-evolution
 * chain (excluding moves already in `species`'s own bonus list or vanilla learnset).
 * This is a data-table query independent of CUSTOM_SAVE_FLAG_BONUS_MOVES_ON.
 *
 * Params:
 *   species  - Species enum to look up (returns 0 for SPECIES_NONE / >= NUM_SPECIES).
 *   outMoves - Optional destination array; if NULL, only the count is returned.
 *   maxMoves - Maximum number of move IDs to write into outMoves.
 * Returns:
 *   Full number of inherited pre-evolution bonus moves defined for species (0 if
 *   none or invalid species), even when maxMoves is smaller than that count.
 */
u8 CustomBalance_GetSpeciesInheritedBonusMoves(enum Species species, u16 *outMoves, u8 maxMoves);

/*
 * Tests whether a move belongs to a species' pre-evolution inherited bonus move list.
 * This is a data-table query independent of CUSTOM_SAVE_FLAG_BONUS_MOVES_ON.
 *
 * Params:
 *   species - Species enum to look up.
 *   move    - Move enum to test (MOVE_NONE or >= MOVES_COUNT returns FALSE).
 * Returns:
 *   TRUE iff move appears in the species' ROM inherited bonus move list; FALSE otherwise.
 */
bool32 CustomBalance_IsSpeciesInheritedBonusMove(enum Species species, enum Move move);

/*
 * Out-of-line slow path for CustomBalance_IsDisallowedBonusMove() invoked only
 * when `move` appears somewhere in gCustomBalanceBonusMoveBits[].
 *
 * Params:
 *   species - Species enum to inspect.
 *   move    - Move enum to inspect.
 * Returns:
 *   TRUE only when save is valid, BONUS MOVES is OFF, species/move are in range,
 *   move appears in the species' own or inherited pre-evolution bonus move list,
 *   and the species cannot learn move through vanilla learnset layers.
 */
bool32 CustomBalance_IsDisallowedBonusMoveSlow(enum Species species, enum Move move);

/*
 * Reports whether `move` is a Balance Mode bonus move (own or inherited from a
 * pre-evolution) that is currently disallowed for `species` because BONUS MOVES is OFF.
 *
 * Params:
 *   species - Species enum to inspect.
 *   move    - Move enum to inspect.
 * Returns:
 *   TRUE only when save is valid, BONUS MOVES is OFF, species/move are in range,
 *   move appears in the species' own or inherited pre-evolution bonus move list,
 *   and the species cannot learn move through vanilla learnset layers. Returns FALSE
 *   otherwise (including when CUSTOM_BALANCE is compiled out).
 */
#if CUSTOM_BALANCE
static inline bool32 CustomBalance_IsDisallowedBonusMove(enum Species species, enum Move move)
{
    if (!CustomBalance_MoveBitSet(gCustomBalanceBonusMoveBits, move))
        return FALSE;
    return CustomBalance_IsDisallowedBonusMoveSlow(species, move);
}
#else
static inline bool32 CustomBalance_IsDisallowedBonusMove(enum Species species, enum Move move)
{
    (void)species;
    (void)move;
    return FALSE;
}
#endif

/*
 * Recomputes party stats and clamps stale PP downward after toggling balance flags.
 *
 * Preconditions:
 *   Caller has already updated the desired balance/bonus flags in SaveBlock3.
 * Postconditions:
 *   For every non-empty, non-Egg, non-Bad-Egg member of gParties[B_TRAINER_PLAYER]:
 *   - CalculateMonStats() refreshes maxHP and stats, keeping fainted 0 HP at 0,
 *     clamping hp <= maxHP, and keeping previously full HP full.
 *   - Current PP exceeding CalculatePPWithBonus() for the active mode is clamped
 *     downward; move IDs and PP bonuses are never altered.
 */
void CustomBalance_OnModeChanged(void);

/*
 * Reports whether `species` is any of the 28 Unown forms (SPECIES_UNOWN or
 * SPECIES_UNOWN_B..SPECIES_UNOWN_QUESTION).
 *
 * Params:
 *   species - Species enum to classify.
 * Returns:
 *   TRUE for any Unown form; FALSE otherwise.
 */
bool32 CustomBalance_IsUnownSpecies(enum Species species);

/*
 * Returns the Balance Mode base power for Unown's Hidden Power (85) when
 * Balance Moves mode is active; otherwise returns `vanillaPower` unchanged.
 *
 * Params:
 *   battlerAtk   - Attacking battler slot [0..MAX_BATTLERS_COUNT - 1].
 *   vanillaPower - Base power already computed by vanilla EFFECT_HIDDEN_POWER.
 * Returns:
 *   85u when active for any Unown form; otherwise vanillaPower.
 */
u32 CustomBalance_GetUnownHiddenPowerBasePower(enum BattlerId battlerAtk, u32 vanillaPower);

/*
 * Applies Legends: Arceus-style adaptive typing to Unown's Hidden Power in
 * Balance Moves mode by writing the highest-effectiveness non-immune type
 * against `battlerDef` into gBattleStruct->dynamicMoveType.
 *
 * Params:
 *   battlerAtk    - Attacking battler slot.
 *   battlerDef    - Resolved target battler slot.
 *   abilityDef    - Defender's already Mold-Breaker-sanitized normal ability.
 *   holdEffectDef - Defender's active hold effect (checked for Air Balloon / Iron Ball).
 *   checkPassive  - Passive query policy (PASSIVE_QUERY_LIVE or AI fair-play mode).
 * Postconditions:
 *   Updates gBattleStruct->dynamicMoveType only when Balance Moves mode is active,
 *   battlerAtk is an Unown form, battlerDef is alive, and Electrify is not active.
 *   No-op when CUSTOM_BALANCE is compiled out or guards fail.
 */
void CustomBalance_TrySetUnownHiddenPowerType(enum BattlerId battlerAtk,
                                              enum BattlerId battlerDef,
                                              enum Ability abilityDef,
                                              enum HoldEffect holdEffectDef,
                                              u32 checkPassive);

/*
 * Reports whether `move` belongs to the Balance Mode Weather Move category
 * boosted to +1 priority by Castform's ABILITY_FORECAST.
 *
 * Params:
 *   move - Move enum to classify.
 * Returns:
 *   TRUE for weather setters (Sunny Day, Rain Dance, Snowscape, Hail, Sandstorm,
 *   Chilly Reception) and weather-synergy moves (Weather Ball, Aurora Veil,
 *   Morning Sun, Thunder, Bleakwind Storm, Icy Wind, Springtide Storm,
 *   Sandsear Storm, Hurricane); FALSE otherwise.
 */
bool32 CustomBalance_IsWeatherCategoryMove(enum Move move);

/*
 * Reports whether `move` triggers Cramorant's ABILITY_GULP_MISSILE form reload
 * in Balance Abilities mode (any damaging Water-type move beyond vanilla Surf/Dive).
 *
 * Params:
 *   move - Current move being executed.
 * Returns:
 *   TRUE when Balance Abilities mode is active and `move` is a damaging Water move;
 *   FALSE otherwise.
 */
bool32 CustomBalance_DoesMoveTriggerGulpMissile(enum Move move);

/*
 * Returns the max-HP divisor for Cramorant's Gulp Missile retaliation damage
 * (3 in Balance Abilities mode = 1/3 max HP; 4 in vanilla = 1/4 max HP).
 *
 * Returns:
 *   3u when Balance Abilities mode is active; 4u otherwise.
 */
u32 CustomBalance_GetGulpMissileDamageDivisor(void);

/*
 * Returns the turn duration for ABILITY_SLOW_START (4 turns in Balance Abilities
 * mode; vanilla B_SLOW_START_TIMER = 5 turns otherwise).
 *
 * Returns:
 *   4u when Balance Abilities mode is active; B_SLOW_START_TIMER otherwise.
 */
u32 CustomBalance_GetSlowStartTurns(void);

/*
 * Returns the percentage accuracy multiplier for ABILITY_VICTORY_STAR
 * (120 = 1.2x in Balance Abilities mode; 110 = 1.1x in vanilla).
 *
 * Returns:
 *   120u when Balance Abilities mode is active; 110u otherwise.
 */
u32 CustomBalance_GetVictoryStarAccuracyMultiplier(void);

/*
 * Returns the Balance Abilities critical-hit stage bonus granted by
 * ABILITY_VICTORY_STAR (+1 when the attacker or a living double-battle partner
 * has Victory Star in its normal or active passive slot; capped at +1 even when
 * both allies have it).
 *
 * Preconditions:
 *   `ctx` has `abilities[]` (and AI passive fields when `ctx->aiCalc` is TRUE)
 *   populated for active battlers.
 * Params:
 *   ctx - Active DamageContext being evaluated (NULL safely returns 0).
 * Returns:
 *   1 when Balance Abilities mode is active and Victory Star applies; 0 otherwise.
 */
s32 CustomBalance_GetVictoryStarCritStageBonus(const struct DamageContext *ctx);

/*
 * Reports whether `battler` benefits from Balance Mode ABILITY_VICTORY_STAR's
 * +1 critical-hit stage bonus according to AI-known abilities (self or living
 * double-battle partner, normal or AI-known passive).
 *
 * Preconditions:
 *   `gAiLogicData->abilities[]` is initialized for active battlers.
 * Params:
 *   battler - Attacking battler slot being evaluated by AI setup/item logic.
 * Returns:
 *   TRUE when Balance Abilities mode is active and AI-known Victory Star applies;
 *   FALSE otherwise.
 */
bool32 CustomBalance_HasVictoryStarAiCritBonus(enum BattlerId battler);

/*
 * Returns the Balance Mode offensive stat multiplier for HOLD_EFFECT_DEEP_SEA_TOOTH
 * when held by SPECIES_HUNTAIL using a physical move. Clamperl's vanilla 2.0x
 * Sp. Atk boost is handled directly by the caller so vanilla behavior stays intact.
 *
 * Preconditions:
 *   Caller has already matched HOLD_EFFECT_DEEP_SEA_TOOTH and excluded Clamperl.
 * Params:
 *   species - Active attacking battler species.
 *   move    - Move being evaluated in CalcAttackStat.
 * Returns:
 *   UQ_4_12(1.0 + param/100) (1.3x with default param 30) when Balance Items
 *   mode is active, species is SPECIES_HUNTAIL, move is physical, and item
 *   override param > 0; UQ_4_12(1.0) otherwise.
 */
uq4_12_t CustomBalance_GetDeepSeaToothAtkModifier(enum Species species, enum Move move);

/*
 * Returns the Balance Mode defensive stat multiplier for HOLD_EFFECT_DEEP_SEA_SCALE
 * when held by SPECIES_GOREBYSS defending against a Sp. Def-targeting move.
 * Clamperl's vanilla 2.0x Sp. Def boost is handled directly by the caller.
 *
 * Preconditions:
 *   Caller has already matched HOLD_EFFECT_DEEP_SEA_SCALE and excluded Clamperl.
 * Params:
 *   species     - Active defending battler species.
 *   usesDefStat - TRUE when the move targets Defense (physical or Psyshock-like);
 *                 FALSE when the move targets Sp. Def.
 * Returns:
 *   UQ_4_12(1.0 + param/100) (1.5x with default param 50) when Balance Items
 *   mode is active, species is SPECIES_GOREBYSS, usesDefStat is FALSE, and item
 *   override param > 0; UQ_4_12(1.0) otherwise.
 */
uq4_12_t CustomBalance_GetDeepSeaScaleDefModifier(enum Species species, bool32 usesDefStat);

/*
 * Resolves the active form-change table for `species` with Balance Abilities
 * overrides applied.
 *
 * When Balance Abilities mode is active, Standard Darmanitan
 * (SPECIES_DARMANITAN_STANDARD / SPECIES_DARMANITAN_ZEN) uses an alternate
 * Zen Mode table that transforms immediately on send-out regardless of HP and
 * retains Zen Mode across healing and switches until fainting or battle end.
 * Galarian Darmanitan and all other species keep `vanillaFormChanges`, and
 * Balance Abilities OFF always returns `vanillaFormChanges` unchanged.
 *
 * Preconditions:
 *   `species` is sanitized by the caller (e.g. via SanitizeSpeciesId).
 * Params:
 *   species            - Sanitized species ID whose form-change table is queried.
 *   vanillaFormChanges - Vanilla `gSpeciesInfo[species].formChangeTable` pointer.
 * Returns:
 *   Balance override table for Standard Darmanitan when Balance Abilities mode
 *   is active; `vanillaFormChanges` otherwise.
 */
const struct FormChange *CustomBalance_GetSpeciesFormChanges(enum Species species,
                                                             const struct FormChange *vanillaFormChanges);

/*
 * Reports whether `species` is eligible for the Light Ball 2.0x offensive boost.
 *
 * Partner Pikachu (SPECIES_PIKACHU_STARTER) is always excluded to match Let's Go
 * balance. Cap Pikachu (SPECIES_PIKACHU_ORIGINAL..SPECIES_PIKACHU_WORLD) is
 * excluded whenever Balance Items mode is active, while keeping vanilla Light
 * Ball behavior when Balance Items is OFF (preserving upstream light_ball tests).
 *
 * Params:
 *   species - Active (or pre-Gigantamax original) Pikachu-line species ID.
 * Returns:
 *   TRUE when Light Ball's 2.0x boost should apply; FALSE when excluded.
 */
bool32 CustomBalance_AllowsLightBall(enum Species species);

/*
 * Out-of-line battler-aware wrapper around CustomBalance_AllowsLightBall()
 * that resolves pre-Gigantamax changedSpecies when Pikachu is currently
 * Gigantamaxed, keeping CalcAttackStat's stack frame unchanged.
 *
 * Params:
 *   battler - Active attacking battler slot.
 * Returns:
 *   TRUE when Light Ball's 2.0x boost applies to `battler`; FALSE otherwise.
 */
bool32 CustomBalance_AllowsLightBallForBattler(enum BattlerId battler);

#endif // GUARD_CUSTOM_BALANCE_H

#ifndef GUARD_CUSTOM_BALANCE_H
#define GUARD_CUSTOM_BALANCE_H

#include "global.h"
#include "constants/abilities.h"
#include "constants/hold_effects.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/pokemon.h"
#include "constants/species.h"

#define CUSTOM_BALANCE_MAX_BONUS_MOVES        4u

#define CUSTOM_BALANCE_MODE_MASK_STATS_TYPES  (1u << 0)
#define CUSTOM_BALANCE_MODE_MASK_ABILITIES    (1u << 1)
#define CUSTOM_BALANCE_MODE_MASK_ITEMS        (1u << 2)
#define CUSTOM_BALANCE_MODE_MASK_MOVES        (1u << 3)
#define CUSTOM_BALANCE_MODE_MASK_BONUS_MOVES  (1u << 4)
#define CUSTOM_BALANCE_MODE_MASK_PASSIVE      (1u << 5)
#define CUSTOM_BALANCE_MODE_MASK_BALANCE_ALL  0x0Fu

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
 * Resolves a move's priority with optional balance override applied.
 *
 * Params:
 *   moveId          - Move enum to look up.
 *   vanillaPriority - Fallback vanilla priority from gMovesInfo.
 * Returns:
 *   Overridden signed priority when moves mode is active and
 *   CUSTOM_BALANCE_MOVE_FLAG_PRIORITY is set on the move entry; otherwise vanillaPriority.
 */
s32 CustomBalance_GetMovePriority(enum Move moveId, s32 vanillaPriority);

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
 * Reports whether `move` is a Balance Mode bonus move that is currently
 * disallowed for `species` because BONUS MOVES is OFF.
 *
 * Params:
 *   species - Species enum to inspect.
 *   move    - Move enum to inspect.
 * Returns:
 *   TRUE only when save is valid, BONUS MOVES is OFF, species/move are in range,
 *   move appears in the species' ROM bonus move list, and the species cannot
 *   learn move through vanilla learnset layers. Returns FALSE otherwise
 *   (including when CUSTOM_BALANCE is compiled out).
 */
bool32 CustomBalance_IsDisallowedBonusMove(enum Species species, enum Move move);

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

#endif // GUARD_CUSTOM_BALANCE_H

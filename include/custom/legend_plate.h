#ifndef GUARD_CUSTOM_LEGEND_PLATE_H
#define GUARD_CUSTOM_LEGEND_PLATE_H

#include "global.h"
#include "battle.h"

#if CUSTOM_LEGEND_PLATE

/*
 * Check whether an item ID is ITEM_LEGEND_PLATE.
 *
 * Params:
 *   itemId - Item constant to test.
 *
 * Returns:
 *   TRUE if itemId is ITEM_LEGEND_PLATE; FALSE otherwise.
 */
bool32 CustomLegendPlate_IsLegendPlate(enum Item itemId);

/*
 * Check whether battler is an Arceus form currently holding ITEM_LEGEND_PLATE.
 *
 * Precondition:
 *   Active battle state is initialized (gBattleMons valid).
 *
 * Params:
 *   battler - Battler index to inspect.
 *
 * Returns:
 *   TRUE when battler < MAX_BATTLERS_COUNT, its base species is SPECIES_ARCEUS,
 *   and its raw held item is ITEM_LEGEND_PLATE; FALSE otherwise.
 */
bool32 CustomLegendPlate_IsArceusHoldingLegendPlate(enum BattlerId battler);

/*
 * Check whether itemId must be protected from removal/theft/swap because it is
 * ITEM_LEGEND_PLATE paired with an Arceus form.
 *
 * Params:
 *   fromSpecies  - Species of the battler losing or holding the item.
 *   otherSpecies - Species of the other battler involved in the transfer.
 *   itemId       - Item being checked by CanBattlerGetOrLoseItem.
 *
 * Returns:
 *   TRUE if the item transfer/removal must be blocked; FALSE otherwise.
 */
bool32 CustomLegendPlate_IsUnremovableForSpecies(enum Species fromSpecies, enum Species otherSpecies, enum Item itemId);

/*
 * Map a standard elemental Type to the corresponding SPECIES_ARCEUS_* form.
 *
 * Params:
 *   type - Chosen Type constant.
 *
 * Returns:
 *   Matching SPECIES_ARCEUS_* species, or SPECIES_ARCEUS_NORMAL for TYPE_NORMAL
 *   and any non-standard type (TYPE_NONE, TYPE_MYSTERY, TYPE_STELLAR).
 */
enum Species CustomLegendPlate_GetArceusSpeciesForType(enum Type type);

/*
 * Select the optimal attacking type for Legend Plate Judgment against
 * battlerDef using the official 4-step Legends: Arceus priority order, while
 * excluding types already proven immune via ability against battlerDef's party
 * member during this battle.
 *
 * Selection order:
 *   1. Highest attacking type-chart multiplier against battlerDef's live types
 *      (includes Terastallization, Soak, Roost, Forest's Curse, Trick-or-Treat,
 *      and Inverse Battle via GetTypeModifier).
 *   2. Lowest incoming multiplier from battlerDef's primary type (immunity < 0.5x < 1x < 2x).
 *   3. Lowest incoming multiplier from battlerDef's secondary type (if distinct),
 *      then tertiary added type (if distinct).
 *   4. Random tie-break when allowRandom is TRUE; deterministic first candidate otherwise.
 *
 * Precondition:
 *   battlerDef < MAX_BATTLERS_COUNT and gBattleMons[battlerDef] is populated.
 *
 * Params:
 *   battlerDef  - Target battler whose live types and recorded immunities are read.
 *   allowRandom - TRUE in live battle execution; FALSE for deterministic AI scoring.
 *
 * Returns:
 *   Chosen standard Type (TYPE_NORMAL..TYPE_FAIRY), or TYPE_NORMAL on invalid input.
 */
enum Type CustomLegendPlate_SelectJudgmentType(enum BattlerId battlerDef, bool32 allowRandom);

/*
 * Resolve and store gBattleStruct->dynamicMoveType for Legend Plate Judgment
 * before move execution (and before Lightning Rod / Storm Drain redirection).
 *
 * Precondition:
 *   Called during target resolution (CancelerSetTargets) or AI move evaluation
 *   with gBattleMons populated.
 *
 * Postcondition:
 *   When returning TRUE, gBattleStruct->dynamicMoveType is updated to the
 *   selected optimal type.
 *
 * Params:
 *   battlerAtk    - Attacking battler.
 *   battlerDef    - Target battler.
 *   abilityAtk    - Effective ability of battlerAtk (must be ABILITY_MULTITYPE).
 *   holdEffectAtk - Effective hold effect of battlerAtk (must be HOLD_EFFECT_PLATE,
 *                   respecting Embargo / Magic Room / Klutz).
 *   allowRandom   - TRUE for live battle; FALSE for deterministic AI checks.
 *
 * Returns:
 *   TRUE if dynamicMoveType was set by Legend Plate; FALSE if guards did not match.
 */
bool32 CustomLegendPlate_TrySetJudgmentType(enum BattlerId battlerAtk,
                                            enum BattlerId battlerDef,
                                            enum Ability abilityAtk,
                                            enum HoldEffect holdEffectAtk,
                                            bool32 allowRandom);

/*
 * Transform Arceus's battle species and live types to match moveType right
 * before executing Legend Plate Judgment.
 *
 * Precondition:
 *   Called in CancelerProtean after CustomLegendPlate_TrySetJudgmentType has
 *   determined moveType.
 *
 * Postcondition:
 *   When returning TRUE, gBattleMons[battlerAtk].species, underlying party mon
 *   species, partyState->changedSpecies (if unset), and battler types are updated
 *   so the caller can play BattleScript_LegendPlateFormChange.
 *   Terastallized or Transformed Arceus do not overwrite species/types and
 *   return FALSE (moveType still applies to Judgment).
 *
 * Params:
 *   battlerAtk    - Attacking battler.
 *   abilityAtk    - Effective ability of battlerAtk.
 *   holdEffectAtk - Effective hold effect of battlerAtk.
 *   moveType      - Resolved Judgment move type.
 *
 * Returns:
 *   TRUE if species or battler types actually changed (caller should play the
 *   form-change script); FALSE if no change occurred or guards blocked it.
 */
bool32 CustomLegendPlate_TryTransformBeforeMove(enum BattlerId battlerAtk,
                                                enum Ability abilityAtk,
                                                enum HoldEffect holdEffectAtk,
                                                enum Type moveType);

/*
 * Temporarily apply Legend Plate type change to gBattleMons[battlerAtk].types
 * during AI damage simulation so STAB is scored accurately.
 *
 * Precondition:
 *   Caller has saved battlerAtk's types via AI_StoreBattlerTypes and will
 *   restore them after simulation.
 *
 * Params:
 *   battlerAtk    - Attacking battler being simulated.
 *   abilityAtk    - Effective ability of battlerAtk.
 *   holdEffectAtk - Effective hold effect of battlerAtk.
 *   move          - Move being simulated (must be MOVE_JUDGMENT).
 *   moveType      - Resolved Judgment type.
 */
void CustomLegendPlate_AiTryApplyMoveType(enum BattlerId battlerAtk,
                                          enum Ability abilityAtk,
                                          enum HoldEffect holdEffectAtk,
                                          enum Move move,
                                          enum Type moveType);

/*
 * Check whether Legend Plate grants its 1.2x Plate power boost to move/moveType.
 *
 * Applies to MOVE_JUDGMENT (any dynamically chosen type) and to any other move
 * matching Arceus's current form type (same rule as standard type Plates).
 *
 * Params:
 *   battlerAtk - Attacking battler.
 *   move       - Move being evaluated.
 *   moveType   - Effective type of move.
 *
 * Returns:
 *   TRUE if the 1.2x Plate multiplier should be applied; FALSE otherwise.
 */
bool32 CustomLegendPlate_ShouldBoostMoveType(enum BattlerId battlerAtk, enum Move move, enum Type moveType);

/*
 * Record that battlerDef's party member proved immune to moveType via an
 * ability when targeted by Legend Plate Judgment, persisting across switch-outs
 * for the remainder of the current battle.
 *
 * Precondition:
 *   Called only when an ability actually negated MOVE_JUDGMENT in live battle
 *   (not during AI simulation, and not for item-based blocks such as Air Balloon).
 *
 * Params:
 *   battlerAtk     - Attacking battler.
 *   battlerDef     - Defending battler whose ability blocked Judgment.
 *   move           - Move that was blocked (only MOVE_JUDGMENT is recorded).
 *   moveType       - Effective type of the blocked Judgment.
 *   triggerAbility - Ability that blocked the move.
 */
void CustomLegendPlate_RecordAbilityImmunity(enum BattlerId battlerAtk,
                                             enum BattlerId battlerDef,
                                             enum Move move,
                                             enum Type moveType,
                                             enum Ability triggerAbility);

#endif // CUSTOM_LEGEND_PLATE

#endif // GUARD_CUSTOM_LEGEND_PLATE_H

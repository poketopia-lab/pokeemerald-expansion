#include "global.h"
#include "battle.h"
#include "battle_main.h"
#include "battle_util.h"
#include "pokemon.h"
#include "random.h"
#include "constants/abilities.h"
#include "constants/hold_effects.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/species.h"
#include "custom/abilities.h"
#include "custom/legend_plate.h"

#if CUSTOM_LEGEND_PLATE

/*
 * Standard 18 elemental types evaluated by Legend Plate Judgment.
 * Excludes TYPE_NONE, TYPE_MYSTERY, and TYPE_STELLAR.
 */
static const enum Type sStandardTypes[] =
{
    TYPE_NORMAL,
    TYPE_FIGHTING,
    TYPE_FLYING,
    TYPE_POISON,
    TYPE_GROUND,
    TYPE_ROCK,
    TYPE_BUG,
    TYPE_GHOST,
    TYPE_STEEL,
    TYPE_FIRE,
    TYPE_WATER,
    TYPE_GRASS,
    TYPE_ELECTRIC,
    TYPE_PSYCHIC,
    TYPE_ICE,
    TYPE_DRAGON,
    TYPE_DARK,
    TYPE_FAIRY,
};

static bool32 IsStandardElementalType(enum Type type)
{
    // Exclude sentinel/special types that have no Arceus form or standard chart row.
    if (type <= TYPE_NONE || type >= NUMBER_OF_MON_TYPES)
        return FALSE;
    if (type == TYPE_MYSTERY || type == TYPE_STELLAR)
        return FALSE;
    return TRUE;
}

static bool32 IsTypeBasedImmunityAbility(enum Ability ability)
{
    // Only record abilities that negate a specific elemental type (not Telepathy/Soundproof/etc.).
    switch (ability)
    {
    case ABILITY_LEVITATE:
    case ABILITY_EELEVATE:
    case ABILITY_VOLT_ABSORB:
    case ABILITY_WATER_ABSORB:
    case ABILITY_DRY_SKIN:
    case ABILITY_EARTH_EATER:
    case ABILITY_MOTOR_DRIVE:
    case ABILITY_LIGHTNING_ROD:
    case ABILITY_STORM_DRAIN:
    case ABILITY_SAP_SIPPER:
    case ABILITY_WELL_BAKED_BODY:
    case ABILITY_FLASH_FIRE:
    case ABILITY_WONDER_GUARD:
#if CUSTOM_ABILITIES
    case ABILITY_CUSTOM_VENOM_CLOAK:
#endif
        return TRUE;
    default:
#if CUSTOM_ABILITIES
        if (CustomAbilities_IsAirborne(ability))
            return TRUE;
#endif
        return FALSE;
    }
}

bool32 CustomLegendPlate_IsLegendPlate(enum Item itemId)
{
    return itemId == ITEM_LEGEND_PLATE;
}

bool32 CustomLegendPlate_IsArceusHoldingLegendPlate(enum BattlerId battler)
{
    // Guard out-of-range battler index.
    if ((u32)battler >= MAX_BATTLERS_COUNT)
        return FALSE;

    // Require an Arceus form holding ITEM_LEGEND_PLATE.
    if (GetBaseSpecies(gBattleMons[battler].species) != SPECIES_ARCEUS)
        return FALSE;
    if (gBattleMons[battler].item != ITEM_LEGEND_PLATE)
        return FALSE;

    return TRUE;
}

bool32 CustomLegendPlate_IsUnremovableForSpecies(enum Species fromSpecies, enum Species otherSpecies, enum Item itemId)
{
    // Only protect ITEM_LEGEND_PLATE.
    if (itemId != ITEM_LEGEND_PLATE)
        return FALSE;

    // Match upstream Knock Off / Trick protection for signature form items.
    if (GetBaseSpecies(fromSpecies) == SPECIES_ARCEUS)
        return TRUE;
    if (GetBaseSpecies(otherSpecies) == SPECIES_ARCEUS && GetConfig(B_KNOCK_OFF_REMOVAL) < GEN_CHAMPIONS)
        return TRUE;

    return FALSE;
}

enum Species CustomLegendPlate_GetArceusSpeciesForType(enum Type type)
{
    // Map each standard type to its dedicated SPECIES_ARCEUS_* form.
    switch (type)
    {
    case TYPE_FIGHTING: return SPECIES_ARCEUS_FIGHTING;
    case TYPE_FLYING:   return SPECIES_ARCEUS_FLYING;
    case TYPE_POISON:   return SPECIES_ARCEUS_POISON;
    case TYPE_GROUND:   return SPECIES_ARCEUS_GROUND;
    case TYPE_ROCK:     return SPECIES_ARCEUS_ROCK;
    case TYPE_BUG:      return SPECIES_ARCEUS_BUG;
    case TYPE_GHOST:    return SPECIES_ARCEUS_GHOST;
    case TYPE_STEEL:    return SPECIES_ARCEUS_STEEL;
    case TYPE_FIRE:     return SPECIES_ARCEUS_FIRE;
    case TYPE_WATER:    return SPECIES_ARCEUS_WATER;
    case TYPE_GRASS:    return SPECIES_ARCEUS_GRASS;
    case TYPE_ELECTRIC: return SPECIES_ARCEUS_ELECTRIC;
    case TYPE_PSYCHIC:  return SPECIES_ARCEUS_PSYCHIC;
    case TYPE_ICE:      return SPECIES_ARCEUS_ICE;
    case TYPE_DRAGON:   return SPECIES_ARCEUS_DRAGON;
    case TYPE_DARK:     return SPECIES_ARCEUS_DARK;
    case TYPE_FAIRY:    return SPECIES_ARCEUS_FAIRY;
    case TYPE_NORMAL:
    default:            return SPECIES_ARCEUS_NORMAL;
    }
}

/*
 * Narrow candidates[] in place to those minimizing the incoming type-chart
 * multiplier from defAtkType (immunity 0x < 0.5x < 1x < 2x).
 */
static u32 FilterByDefensiveResistance(enum Type *candidates, u32 count, enum Type defAtkType)
{
    uq4_12_t bestIncoming = UQ_4_12(16.0);
    u32 outCount = 0;

    // Nothing to break ties on if 1 or fewer candidates remain or attacking type is invalid.
    if (count <= 1 || !IsStandardElementalType(defAtkType))
        return count;

    // Find the lowest incoming multiplier from defAtkType across current candidates.
    for (u32 i = 0; i < count; i++)
    {
        uq4_12_t mod = GetTypeModifier(defAtkType, candidates[i]);
        if (mod < bestIncoming)
            bestIncoming = mod;
    }

    // Retain only candidates achieving that best resistance/immunity.
    for (u32 i = 0; i < count; i++)
    {
        if (GetTypeModifier(defAtkType, candidates[i]) == bestIncoming)
            candidates[outCount++] = candidates[i];
    }

    return outCount;
}

enum Type CustomLegendPlate_SelectJudgmentType(enum BattlerId battlerDef, bool32 allowRandom)
{
    enum Type rawTargetTypes[3];
    enum Type targetTypes[3];
    u32 targetTypeCount = 0;
    enum Type candidates[ARRAY_COUNT(sStandardTypes)];
    u32 candCount = 0;
    u32 immuneMask = 0;
    uq4_12_t bestOffense = 0;

    // Guard invalid defender index.
    if ((u32)battlerDef >= MAX_BATTLERS_COUNT)
        return TYPE_NORMAL;

    // Collect defender's distinct live types (reflects Tera, Soak, Roost, Forest's Curse, etc.).
    GetBattlerTypes(battlerDef, FALSE, rawTargetTypes);
    for (u32 i = 0; i < 3; i++)
    {
        enum Type t = rawTargetTypes[i];
        bool32 duplicate = FALSE;

        if (!IsStandardElementalType(t))
            continue;
        for (u32 j = 0; j < targetTypeCount; j++)
        {
            if (targetTypes[j] == t)
            {
                duplicate = TRUE;
                break;
            }
        }
        if (!duplicate)
            targetTypes[targetTypeCount++] = t;
    }

    // Read per-battle remembered ability immunities for defender's party slot.
    struct PartyState *targetPartyState = GetBattlerPartyState(battlerDef);
    if (targetPartyState != NULL)
        immuneMask = targetPartyState->judgmentImmuneTypeMask;

    // Build initial candidate list excluding types proven immune via ability.
    for (u32 i = 0; i < ARRAY_COUNT(sStandardTypes); i++)
    {
        enum Type t = sStandardTypes[i];
        if ((immuneMask & (1u << t)) == 0u)
            candidates[candCount++] = t;
    }
    // Fall back to all standard types if every single type was somehow masked out.
    if (candCount == 0)
    {
        for (u32 i = 0; i < ARRAY_COUNT(sStandardTypes); i++)
            candidates[candCount++] = sStandardTypes[i];
    }

    // Step 1: Maximize offensive type-chart effectiveness (4x > 2x > 1x > 0.5x > 0x).
    for (u32 i = 0; i < candCount; i++)
    {
        uq4_12_t eff = UQ_4_12(1.0);
        for (u32 j = 0; j < targetTypeCount; j++)
            eff = uq4_12_multiply(eff, GetTypeModifier(candidates[i], targetTypes[j]));
        if (eff > bestOffense)
            bestOffense = eff;
    }
    {
        u32 nextCount = 0;
        for (u32 i = 0; i < candCount; i++)
        {
            uq4_12_t eff = UQ_4_12(1.0);
            for (u32 j = 0; j < targetTypeCount; j++)
                eff = uq4_12_multiply(eff, GetTypeModifier(candidates[i], targetTypes[j]));
            if (eff == bestOffense)
                candidates[nextCount++] = candidates[i];
        }
        candCount = nextCount;
    }

    // Steps 2-3: Break ties by best defensive resistance/immunity to target's primary,
    // then secondary (and any added tertiary) type in order.
    for (u32 j = 0; j < targetTypeCount && candCount > 1; j++)
        candCount = FilterByDefensiveResistance(candidates, candCount, targetTypes[j]);

    // Step 4: Choose randomly among remaining equally optimal types (or deterministically for AI).
    if (candCount == 0)
        return TYPE_NORMAL;
    if (candCount == 1 || !allowRandom)
        return candidates[0];

    return candidates[Random() % candCount];
}

bool32 CustomLegendPlate_TrySetJudgmentType(enum BattlerId battlerAtk,
                                            enum BattlerId battlerDef,
                                            enum Ability abilityAtk,
                                            enum HoldEffect holdEffectAtk,
                                            bool32 allowRandom)
{
    // Require Multitype Arceus with an active Plate hold effect (respects Embargo / Magic Room).
    if (abilityAtk != ABILITY_MULTITYPE || holdEffectAtk != HOLD_EFFECT_PLATE)
        return FALSE;
    if (!CustomLegendPlate_IsArceusHoldingLegendPlate(battlerAtk))
        return FALSE;
    // Guard invalid or fainted target, or Electrify overriding move type.
    if ((u32)battlerDef >= MAX_BATTLERS_COUNT || !IsBattlerAlive(battlerDef))
        return FALSE;
    if (gBattleMons[battlerAtk].volatiles.electrified)
        return FALSE;

    // Select optimal type and write it into the active move's dynamic type slot.
    gBattleStruct->dynamicMoveType = CustomLegendPlate_SelectJudgmentType(battlerDef, allowRandom);
    return TRUE;
}

bool32 CustomLegendPlate_TryTransformBeforeMove(enum BattlerId battlerAtk,
                                                enum Ability abilityAtk,
                                                enum HoldEffect holdEffectAtk,
                                                enum Type moveType)
{
    enum Species targetSpecies;
    bool32 speciesChanged;
    bool32 typeChanged;

    // Require Multitype Arceus with active Legend Plate and a valid target elemental type.
    if (abilityAtk != ABILITY_MULTITYPE || holdEffectAtk != HOLD_EFFECT_PLATE)
        return FALSE;
    if (!CustomLegendPlate_IsArceusHoldingLegendPlate(battlerAtk))
        return FALSE;
    if (!IsStandardElementalType(moveType))
        return FALSE;

    // Do not overwrite species/types while Terastallized or Transformed (Judgment's moveType still applies).
    if (GetActiveGimmick(battlerAtk) == GIMMICK_TERA)
        return FALSE;
    if (gBattleMons[battlerAtk].volatiles.transformed)
        return FALSE;

    targetSpecies = CustomLegendPlate_GetArceusSpeciesForType(moveType);
    speciesChanged = (gBattleMons[battlerAtk].species != targetSpecies);
    typeChanged = (gBattleMons[battlerAtk].types[0] != moveType
                || gBattleMons[battlerAtk].types[1] != moveType
                || (gBattleMons[battlerAtk].types[2] != TYPE_MYSTERY && gBattleMons[battlerAtk].types[2] != moveType));

    // Skip redundant animation/message when Arceus is already in the chosen form and type.
    if (!speciesChanged && !typeChanged)
        return FALSE;

    // Record starting species once and switch both BattleMon and party Mon species.
    // All Arceus forms share identical 120 base stats and Multitype, so stats/HP stay intact.
    if (speciesChanged)
    {
        struct Pokemon *mon = GetBattlerMon(battlerAtk);
        struct PartyState *partyState = GetBattlerPartyState(battlerAtk);
        if (partyState != NULL && partyState->changedSpecies == SPECIES_NONE)
            partyState->changedSpecies = gBattleMons[battlerAtk].species;
        SetMonData(mon, MON_DATA_SPECIES, &targetSpecies);
        gBattleMons[battlerAtk].species = targetSpecies;
    }

    SET_BATTLER_TYPE(battlerAtk, moveType);
    return TRUE;
}

void CustomLegendPlate_AiTryApplyMoveType(enum BattlerId battlerAtk,
                                          enum Ability abilityAtk,
                                          enum HoldEffect holdEffectAtk,
                                          enum Move move,
                                          enum Type moveType)
{
    // Mirror TryTransformBeforeMove's guards so AI estimates STAB accurately without touching species.
    if (move != MOVE_JUDGMENT)
        return;
    if (abilityAtk != ABILITY_MULTITYPE || holdEffectAtk != HOLD_EFFECT_PLATE)
        return;
    if (!CustomLegendPlate_IsArceusHoldingLegendPlate(battlerAtk))
        return;
    if (!IsStandardElementalType(moveType))
        return;
    if (GetActiveGimmick(battlerAtk) == GIMMICK_TERA || gBattleMons[battlerAtk].volatiles.transformed)
        return;

    SET_BATTLER_TYPE(battlerAtk, moveType);
}

bool32 CustomLegendPlate_ShouldBoostMoveType(enum BattlerId battlerAtk, enum Move move, enum Type moveType)
{
    // Only boost moves for an Arceus holding ITEM_LEGEND_PLATE.
    if (!CustomLegendPlate_IsArceusHoldingLegendPlate(battlerAtk))
        return FALSE;
    if (!IsStandardElementalType(moveType))
        return FALSE;

    // Judgment always benefits from Legend Plate's 1.2x boost; other moves benefit
    // when they match Arceus's current Plate form type (same rule as standard Plates).
    if (move == MOVE_JUDGMENT)
        return TRUE;

    return GetSpeciesType(gBattleMons[battlerAtk].species, 0) == moveType;
}

void CustomLegendPlate_RecordAbilityImmunity(enum BattlerId battlerAtk,
                                             enum BattlerId battlerDef,
                                             enum Move move,
                                             enum Type moveType,
                                             enum Ability triggerAbility)
{
    struct PartyState *targetPartyState;

    // Record only when Legend Plate Judgment was actually negated by a type-based immunity ability.
    if (move != MOVE_JUDGMENT)
        return;
    if (!CustomLegendPlate_IsArceusHoldingLegendPlate(battlerAtk))
        return;
    if ((u32)battlerDef >= MAX_BATTLERS_COUNT)
        return;
    if (!IsStandardElementalType(moveType))
        return;
    if (!IsTypeBasedImmunityAbility(triggerAbility))
        return;

    // Persist in defender's PartyState so the knowledge survives switch-outs for this battle.
    targetPartyState = GetBattlerPartyState(battlerDef);
    if (targetPartyState != NULL)
        targetPartyState->judgmentImmuneTypeMask |= (1u << moveType);
}

#endif // CUSTOM_LEGEND_PLATE

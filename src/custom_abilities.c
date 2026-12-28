/*
 * Stateless helper implementation for Poketopia original abilities
 * (ABILITY_CUSTOM_FROST_AURA .. ABILITY_CUSTOM_VENOM_CLOAK, IDs 320..327).
 *
 * Invariants:
 *   - Strictly 0 B EWRAM (.sbss = 0, .bss = 0, .data = 0): no mutable static
 *     or global variables may ever be introduced in this translation unit.
 *   - Every helper is pure with respect to live battle state so AI evaluation
 *     paths (PASSIVE_QUERY_AI / AI_CalcDamage) can invoke them without side
 *     effects or hidden-information leaks.
 *   - Compiles cleanly under both -DCUSTOM_ABILITIES=0 and
 *     -DCUSTOM_PASSIVE_ABILITY=0 with -Wall -Werror.
 */
#include "global.h"
#include "battle.h"
#include "battle_util.h"
#include "fpmath.h"
#include "pokemon.h"
#include "constants/abilities.h"
#include "constants/battle.h"
#include "constants/hold_effects.h"
#include "constants/pokemon.h"
#include "custom/abilities.h"
#include "custom/passive.h"

#if CUSTOM_ABILITIES

uq4_12_t CustomAbilities_GetAttackerStatModifier(enum Ability ability,
                                                 enum Type moveType,
                                                 bool32 isSpecial)
{
    // Dispatch attacker-side offensive multipliers for custom Poketopia abilities.
    switch (ability)
    {
    case ABILITY_CUSTOM_FROST_AURA:
        if (moveType == TYPE_ICE)
            return UQ_4_12(1.3);
        break;
    case ABILITY_CUSTOM_IRON_WILL:
        if (moveType == TYPE_STEEL)
            return UQ_4_12(1.3);
        break;
    case ABILITY_CUSTOM_ARCANE_LENS:
        if (isSpecial)
            return UQ_4_12(1.15);
        break;
    default:
        break;
    }

    // Return neutral 1.0x modifier when conditions are not met.
    return UQ_4_12(1.0);
}

uq4_12_t CustomAbilities_GetDefenderStatModifier(enum Ability ability,
                                                 enum Type moveType)
{
    // Tempest Veil halves incoming Flying-type attack stat (mirrors Thick Fat).
    if (ability == ABILITY_CUSTOM_TEMPEST_VEIL && moveType == TYPE_FLYING)
        return UQ_4_12(0.5);

    // Return neutral 1.0x modifier otherwise.
    return UQ_4_12(1.0);
}

uq4_12_t CustomAbilities_GetBasePowerModifier(enum Ability ability,
                                              enum Type moveType,
                                              u32 weather,
                                              enum HoldEffect holdEffect)
{
    // Guard non-Solar Bloom abilities early.
    if (ability != ABILITY_CUSTOM_SOLAR_BLOOM)
        return UQ_4_12(1.0);

    // Utility Umbrella and suppressed weather (Cloud Nine / Air Lock) negate sun boost.
    if (!(weather & B_WEATHER_SUN) || holdEffect == HOLD_EFFECT_UTILITY_UMBRELLA)
        return UQ_4_12(1.0);

    // Boost Grass and Fire move base power by 1.25x in Sun.
    if (moveType == TYPE_GRASS || moveType == TYPE_FIRE)
        return UQ_4_12(1.25);

    return UQ_4_12(1.0);
}

uq4_12_t CustomAbilities_GetDefenderDamageModifier(enum Ability ability,
                                                   enum Type moveType)
{
    // Lunar Guard cuts incoming Dark and Ghost damage to 0.65x.
    if (ability == ABILITY_CUSTOM_LUNAR_GUARD
     && (moveType == TYPE_DARK || moveType == TYPE_GHOST))
        return UQ_4_12(0.65);

    // Return neutral 1.0x modifier otherwise.
    return UQ_4_12(1.0);
}

bool32 CustomAbilities_IsChronoStepActive(enum BattlerId battler)
{
    u32 hp;
    u32 maxHP;

    // Guard out-of-range battler indices.
    if ((u32)battler >= MAX_BATTLERS_COUNT)
        return FALSE;

    // Active strictly when alive and at or below 50% max HP (integer-exact check).
    hp = gBattleMons[battler].hp;
    maxHP = gBattleMons[battler].maxHP;
    if (hp == 0u || maxHP == 0u)
        return FALSE;

    return (hp * 2u <= maxHP);
}

u32 CustomAbilities_ApplyChronoStepSpeed(u32 speed)
{
    // Multiply by UQ_4_12(1.5) with half-down rounding matching Quick Feet / Choice Scarf.
    return uq4_12_multiply_by_int_half_down(UQ_4_12(1.5), speed);
}

u32 CustomAbilities_ApplyAccuracyModifier(enum Ability ability, u32 acc)
{
    // Arcane Lens grants a flat 1.2x accuracy multiplier (matching Compound Eyes scaling).
    if (ability == ABILITY_CUSTOM_ARCANE_LENS)
        return (acc * 120u) / 100u;

    return acc;
}

enum Ability CustomAbilities_GetFlinchBlockAbility(enum BattlerId battler,
                                                   enum Ability normalAbility)
{
    // Prefer normal ability slot first so normal Inner Focus / Iron Will records cleanly.
    if (normalAbility == ABILITY_INNER_FOCUS || normalAbility == ABILITY_CUSTOM_IRON_WILL)
        return normalAbility;

    // Check active passive slot (respects Mold Breaker and Ability Shield automatically).
#if CUSTOM_PASSIVE_ABILITY
    if (CUSTOM_PASSIVE_IS_MAYBE_ON())
    {
        enum Ability passive = CustomPassive_GetBattlerPassive(battler);
        if (passive == ABILITY_INNER_FOCUS || passive == ABILITY_CUSTOM_IRON_WILL)
            return passive;
    }
#else
    (void)battler;
#endif

    // Neither slot blocks flinching.
    return ABILITY_NONE;
}

bool32 CustomAbilities_CanSolarBloomHeal(enum BattlerId battler)
{
    // Guard out-of-range battler indices.
    if ((u32)battler >= MAX_BATTLERS_COUNT)
        return FALSE;

    // Require active Sun (not blocked by Utility Umbrella / Cloud Nine), missing HP, and no Heal Block.
    return IsBattlerWeatherAffected(GetBattlerHoldEffect(battler), GetWeather(), B_WEATHER_SUN)
        && !IsBattlerAtMaxHp(battler)
        && !gBattleMons[battler].volatiles.healBlockTimer;
}

bool32 CustomAbilities_DoesPassiveGrantTypeImmunity(enum Ability passive, u8 atkType)
{
    // Match Tempest Veil (Ground immunity) and Venom Cloak (Poison absorption).
    if (atkType == TYPE_GROUND && passive == ABILITY_CUSTOM_TEMPEST_VEIL)
        return TRUE;
    if (atkType == TYPE_POISON && passive == ABILITY_CUSTOM_VENOM_CLOAK)
        return TRUE;

    return FALSE;
}

uq4_12_t CustomAbilities_GetMysticChorusModifier(enum BattlerId battler)
{
    static const uq4_12_t sMysticChorusMultipliers[] = {
        UQ_4_12(1.0),
        UQ_4_12(1.1),
        UQ_4_12(1.2),
        UQ_4_12(1.3),
        UQ_4_12(1.4),
        UQ_4_12(1.5),
    };
    u32 alive = 0;
    struct Pokemon *party;
    enum PartySlot slotSelf;
    enum PartySlot slotPartner = PARTY_SIZE;

    // Guard out-of-range battler indices.
    if ((u32)battler >= MAX_BATTLERS_COUNT)
        return UQ_4_12(1.0);

    // Count active battlers on this side using live HP rather than stale party HP.
    party = GetBattlerParty(battler);
    slotSelf = gBattlerPartyIndexes[battler];
    if (IsBattlerAlive(battler))
        alive++;

    if (IsDoubleBattle())
    {
        enum BattlerId partner = GetPartnerBattler(battler);
        if (GetBattlerParty(partner) == party)
            slotPartner = gBattlerPartyIndexes[partner];
        if (IsBattlerAlive(partner))
            alive++;
    }

    // Count healthy benched non-egg party members belonging to this battler's trainer.
    for (u32 i = 0; i < PARTY_SIZE; i++)
    {
        if (i == slotSelf || i == slotPartner)
            continue;
        if (GetMonData(&party[i], MON_DATA_SPECIES) != SPECIES_NONE
         && !GetMonData(&party[i], MON_DATA_IS_EGG)
         && !GetMonData(&party[i], MON_DATA_SANITY_IS_BAD_EGG)
         && GetMonData(&party[i], MON_DATA_HP) > 0)
        {
            alive++;
        }
    }

    // Cap multiplier at +50% (5 alive allies) to prevent 6v6 snowballing.
    if (alive > 5u)
        alive = 5u;

    return sMysticChorusMultipliers[alive];
}

s32 CustomAbilities_GetTeamSelectPassiveBonus(enum Ability passive)
{
    // Award balanced ROM fallback team-selection trait bonuses aligned with vanilla passives.
    switch (passive)
    {
    case ABILITY_CUSTOM_TEMPEST_VEIL:
    case ABILITY_CUSTOM_ARCANE_LENS:
    case ABILITY_CUSTOM_MYSTIC_CHORUS:
        return 9;
    case ABILITY_CUSTOM_FROST_AURA:
    case ABILITY_CUSTOM_LUNAR_GUARD:
    case ABILITY_CUSTOM_CHRONO_STEP:
    case ABILITY_CUSTOM_IRON_WILL:
    case ABILITY_CUSTOM_SOLAR_BLOOM:
    case ABILITY_CUSTOM_VENOM_CLOAK:
        return 8;
    default:
        return 0;
    }
}

#endif // CUSTOM_ABILITIES

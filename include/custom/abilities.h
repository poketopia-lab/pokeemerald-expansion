#ifndef GUARD_CUSTOM_ABILITIES_H
#define GUARD_CUSTOM_ABILITIES_H

#include "global.h"
#include "fpmath.h"
#include "constants/abilities.h"
#include "constants/battle.h"
#include "constants/hold_effects.h"
#include "constants/pokemon.h"

#if CUSTOM_ABILITIES

/*
 * Reports whether `ability` lies inside the Poketopia original ability range
 * [ABILITY_CUSTOM_FIRST, ABILITIES_COUNT_CUSTOM).
 *
 * Params:
 *   ability - Ability enum to classify.
 * Returns:
 *   TRUE when ability is a custom Poketopia ability; FALSE otherwise.
 */
static inline bool32 CustomAbilities_IsCustomAbility(enum Ability ability)
{
    return ((u32)ability >= (u32)ABILITY_CUSTOM_FIRST
         && (u32)ability < (u32)ABILITIES_COUNT_CUSTOM);
}

/*
 * Reports whether `ability` grants Levitate-style airborne Ground immunity
 * (subject to Gravity, Iron Ball, Smack Down, Ingrain, and Mold Breaker).
 *
 * Params:
 *   ability - Ability enum to check.
 * Returns:
 *   TRUE for ABILITY_CUSTOM_TEMPEST_VEIL; FALSE otherwise.
 */
static inline bool32 CustomAbilities_IsAirborne(enum Ability ability)
{
    return (ability == ABILITY_CUSTOM_TEMPEST_VEIL);
}

/*
 * Reports whether `ability` grants Freeze and Frostbite immunity (matching
 * ABILITY_MAGMA_ARMOR in status prevention and status-cure checks).
 *
 * Params:
 *   ability - Ability enum to check.
 * Returns:
 *   TRUE for ABILITY_CUSTOM_FROST_AURA; FALSE otherwise.
 */
static inline bool32 CustomAbilities_BlocksFreeze(enum Ability ability)
{
    return (ability == ABILITY_CUSTOM_FROST_AURA);
}

/*
 * Reports whether `ability` grants Poison and Toxic status immunity (matching
 * ABILITY_IMMUNITY in status prevention, Toxic Spikes, and status-cure checks).
 *
 * Params:
 *   ability - Ability enum to check.
 * Returns:
 *   TRUE for ABILITY_CUSTOM_VENOM_CLOAK; FALSE otherwise.
 */
static inline bool32 CustomAbilities_BlocksPoison(enum Ability ability)
{
    return (ability == ABILITY_CUSTOM_VENOM_CLOAK);
}

/*
 * Reports whether `ability` prevents incoming critical hits (matching
 * ABILITY_BATTLE_ARMOR / ABILITY_SHELL_ARMOR).
 *
 * Params:
 *   ability - Ability enum to check.
 * Returns:
 *   TRUE for ABILITY_CUSTOM_LUNAR_GUARD; FALSE otherwise.
 */
static inline bool32 CustomAbilities_BlocksCrit(enum Ability ability)
{
    return (ability == ABILITY_CUSTOM_LUNAR_GUARD);
}

/*
 * Reports whether `ability` blocks flinching (matching ABILITY_INNER_FOCUS).
 *
 * Params:
 *   ability - Ability enum to check.
 * Returns:
 *   TRUE for ABILITY_CUSTOM_IRON_WILL; FALSE otherwise.
 */
static inline bool32 CustomAbilities_BlocksFlinch(enum Ability ability)
{
    return (ability == ABILITY_CUSTOM_IRON_WILL);
}

/*
 * Reports whether `ability` blocks Intimidate Attack drops.
 *
 * Params:
 *   ability - Ability enum to check.
 * Returns:
 *   TRUE for ABILITY_CUSTOM_IRON_WILL; FALSE otherwise.
 */
static inline bool32 CustomAbilities_BlocksIntimidate(enum Ability ability)
{
    return (ability == ABILITY_CUSTOM_IRON_WILL);
}

/*
 * Reports whether `ability` triggers end-of-turn Sun healing (1/16 max HP).
 *
 * Params:
 *   ability - Ability enum to check.
 * Returns:
 *   TRUE for ABILITY_CUSTOM_SOLAR_BLOOM; FALSE otherwise.
 */
static inline bool32 CustomAbilities_IsSunHealAbility(enum Ability ability)
{
    return (ability == ABILITY_CUSTOM_SOLAR_BLOOM);
}

/*
 * Reports whether `ability` benefits from Sun weather for AI weather scoring.
 *
 * Params:
 *   ability - Ability enum to check.
 * Returns:
 *   TRUE for ABILITY_CUSTOM_SOLAR_BLOOM; FALSE otherwise.
 */
static inline bool32 CustomAbilities_IsSunBeneficiary(enum Ability ability)
{
    return (ability == ABILITY_CUSTOM_SOLAR_BLOOM);
}

/*
 * Reports whether `ability` absorbs incoming Poison-type moves to heal 1/4 HP.
 *
 * Params:
 *   ability - Ability enum to check.
 * Returns:
 *   TRUE for ABILITY_CUSTOM_VENOM_CLOAK; FALSE otherwise.
 */
static inline bool32 CustomAbilities_AbsorbsPoison(enum Ability ability)
{
    return (ability == ABILITY_CUSTOM_VENOM_CLOAK);
}

/*
 * Computes the attacker Attack / Sp. Atk UQ4.12 modifier for Poketopia
 * original abilities (Frost Aura 1.3x Ice, Iron Will 1.3x Steel, Arcane Lens
 * 1.15x Special). Pure stateless helper (0 B EWRAM).
 *
 * Params:
 *   ability   - Attacker's evaluated ability (Normal pass 0 or Passive pass 1).
 *   moveType  - Resolved move type for the current damage calculation.
 *   isSpecial - TRUE when move category is DAMAGE_CATEGORY_SPECIAL.
 * Returns:
 *   UQ4.12 multiplier to chain into CalcAttackStat, or UQ_4_12(1.0) if inactive.
 */
uq4_12_t CustomAbilities_GetAttackerStatModifier(enum Ability ability,
                                                 enum Type moveType,
                                                 bool32 isSpecial);

/*
 * Computes the defender-side Attack / Sp. Atk UQ4.12 reduction for Poketopia
 * original abilities (Tempest Veil 0.5x vs Flying). Pure stateless helper.
 *
 * Params:
 *   ability  - Defender's evaluated ability (Normal pass 0 or Passive pass 1).
 *   moveType - Resolved move type for the current damage calculation.
 * Returns:
 *   UQ_4_12(0.5) when Tempest Veil halves a Flying move; UQ_4_12(1.0) otherwise.
 */
uq4_12_t CustomAbilities_GetDefenderStatModifier(enum Ability ability,
                                                 enum Type moveType);

/*
 * Computes the move base-power UQ4.12 modifier for Poketopia original abilities
 * (Solar Bloom 1.25x Grass/Fire under Sun without Utility Umbrella).
 *
 * Params:
 *   ability    - Attacker's evaluated ability (Normal pass 0 or Passive pass 1).
 *   moveType   - Resolved move type for the current damage calculation.
 *   weather    - Sanitized damage-context weather bitmask (respects Cloud Nine).
 *   holdEffect - Attacker's active hold effect (checked for Utility Umbrella).
 * Returns:
 *   UQ_4_12(1.25) when Solar Bloom boosts Grass/Fire in Sun; UQ_4_12(1.0) else.
 */
uq4_12_t CustomAbilities_GetBasePowerModifier(enum Ability ability,
                                              enum Type moveType,
                                              u32 weather,
                                              enum HoldEffect holdEffect);

/*
 * Computes the defender final-damage UQ4.12 modifier for Poketopia original
 * abilities (Lunar Guard 0.65x vs Dark and Ghost).
 *
 * Params:
 *   ability  - Defender's evaluated ability (Normal pass 0 or Passive pass 1).
 *   moveType - Resolved move type for the current damage calculation.
 * Returns:
 *   UQ_4_12(0.65) when Lunar Guard reduces Dark/Ghost damage; UQ_4_12(1.0) else.
 */
uq4_12_t CustomAbilities_GetDefenderDamageModifier(enum Ability ability,
                                                   enum Type moveType);

/*
 * Checks whether Chrono Step's <= 50% HP threshold is satisfied for `battler`
 * (hp > 0 && hp * 2 <= maxHP). Safe in both live battle and AI speed checks.
 *
 * Params:
 *   battler - Battler slot [0..MAX_BATTLERS_COUNT - 1].
 * Returns:
 *   TRUE when battler is alive at or below half max HP; FALSE otherwise.
 */
bool32 CustomAbilities_IsChronoStepActive(enum BattlerId battler);

/*
 * Applies Chrono Step's UQ_4_12(1.5) speed multiplier with exact half-down
 * rounding consistent with Quick Feet and Choice Scarf.
 *
 * Params:
 *   speed - Pre-multiplier speed stat (clamped by caller to 0xFFFFu).
 * Returns:
 *   Speed multiplied by 1.5x (uq4_12_multiply_by_int_half_down).
 */
u32 CustomAbilities_ApplyChronoStepSpeed(u32 speed);

/*
 * Applies Arcane Lens's 1.2x accuracy boost in GetTotalAccuracyInternal().
 *
 * Params:
 *   ability - Attacker's evaluated ability.
 *   acc     - Current scaled accuracy value before ability modifier.
 * Returns:
 *   (acc * 120) / 100 for ABILITY_CUSTOM_ARCANE_LENS; unchanged acc otherwise.
 */
u32 CustomAbilities_ApplyAccuracyModifier(enum Ability ability, u32 acc);

/*
 * Resolves which flinch-blocking ability (Inner Focus or Iron Will) protects
 * `battler` across its normal and active passive slots (respecting Mold Breaker
 * and Ability Shield).
 *
 * Params:
 *   battler       - Effect target battler slot.
 *   normalAbility - Caller's already Mold-Breaker-sanitized normal ability.
 * Returns:
 *   ABILITY_INNER_FOCUS, ABILITY_CUSTOM_IRON_WILL, or ABILITY_NONE.
 */
enum Ability CustomAbilities_GetFlinchBlockAbility(enum BattlerId battler,
                                                   enum Ability normalAbility);

/*
 * Evaluates whether Solar Bloom can heal `battler` at end of turn (Sun active,
 * not holding Utility Umbrella, below max HP, and not Heal Blocked).
 *
 * Params:
 *   battler - Battler slot [0..MAX_BATTLERS_COUNT - 1].
 * Returns:
 *   TRUE when Solar Bloom should heal 1/16 max HP; FALSE otherwise.
 */
bool32 CustomAbilities_CanSolarBloomHeal(enum BattlerId battler);

/*
 * Reports whether a custom Poketopia passive ability grants full type immunity
 * to `atkType` for ROM fallback team-selection scoring.
 *
 * Params:
 *   passive - Effective species passive ability.
 *   atkType - Incoming public opponent STAB type ID.
 * Returns:
 *   TRUE for Tempest Veil vs Ground or Venom Cloak vs Poison; FALSE otherwise.
 */
bool32 CustomAbilities_DoesPassiveGrantTypeImmunity(enum Ability passive, u8 atkType);

/*
 * Computes the Mystic Chorus UQ4.12 multiplier for `battler`'s Sp. Atk, Defense,
 * and Sp. Def based on alive allies on `battler`'s side (self + active ally +
 * healthy benched party members, capped at 5 -> 1.10x..1.50x). Pure stateless
 * helper safe for both live battle and ROM AI evaluation.
 *
 * Params:
 *   battler - Battler slot [0..MAX_BATTLERS_COUNT - 1].
 * Returns:
 *   UQ_4_12(1.0) + PercentToUQ4_12(aliveCount * 10) capped at 1.50x, or
 *   UQ_4_12(1.0) when battler is out of range or no allies are alive.
 */
uq4_12_t CustomAbilities_GetMysticChorusModifier(enum BattlerId battler);

/*
 * Computes the ROM fallback team-selection score bonus for a Poketopia original
 * passive ability in ScoreSelfPassiveTraitBonus().
 *
 * Params:
 *   passive - Effective species passive ability.
 * Returns:
 *   Positive trait score bonus for all custom abilities; 0 otherwise.
 */
s32 CustomAbilities_GetTeamSelectPassiveBonus(enum Ability passive);

#else

static inline bool32 CustomAbilities_IsCustomAbility(enum Ability ability)
{
    (void)ability;
    return FALSE;
}

static inline bool32 CustomAbilities_IsAirborne(enum Ability ability)
{
    (void)ability;
    return FALSE;
}

static inline bool32 CustomAbilities_BlocksFreeze(enum Ability ability)
{
    (void)ability;
    return FALSE;
}

static inline bool32 CustomAbilities_BlocksPoison(enum Ability ability)
{
    (void)ability;
    return FALSE;
}

static inline bool32 CustomAbilities_BlocksCrit(enum Ability ability)
{
    (void)ability;
    return FALSE;
}

static inline bool32 CustomAbilities_BlocksFlinch(enum Ability ability)
{
    (void)ability;
    return FALSE;
}

static inline bool32 CustomAbilities_BlocksIntimidate(enum Ability ability)
{
    (void)ability;
    return FALSE;
}

static inline bool32 CustomAbilities_IsSunHealAbility(enum Ability ability)
{
    (void)ability;
    return FALSE;
}

static inline bool32 CustomAbilities_IsSunBeneficiary(enum Ability ability)
{
    (void)ability;
    return FALSE;
}

static inline bool32 CustomAbilities_AbsorbsPoison(enum Ability ability)
{
    (void)ability;
    return FALSE;
}

static inline uq4_12_t CustomAbilities_GetAttackerStatModifier(enum Ability ability,
                                                               enum Type moveType,
                                                               bool32 isSpecial)
{
    (void)ability;
    (void)moveType;
    (void)isSpecial;
    return UQ_4_12(1.0);
}

static inline uq4_12_t CustomAbilities_GetDefenderStatModifier(enum Ability ability,
                                                               enum Type moveType)
{
    (void)ability;
    (void)moveType;
    return UQ_4_12(1.0);
}

static inline uq4_12_t CustomAbilities_GetBasePowerModifier(enum Ability ability,
                                                            enum Type moveType,
                                                            u32 weather,
                                                            enum HoldEffect holdEffect)
{
    (void)ability;
    (void)moveType;
    (void)weather;
    (void)holdEffect;
    return UQ_4_12(1.0);
}

static inline uq4_12_t CustomAbilities_GetDefenderDamageModifier(enum Ability ability,
                                                                 enum Type moveType)
{
    (void)ability;
    (void)moveType;
    return UQ_4_12(1.0);
}

static inline bool32 CustomAbilities_IsChronoStepActive(enum BattlerId battler)
{
    (void)battler;
    return FALSE;
}

static inline u32 CustomAbilities_ApplyChronoStepSpeed(u32 speed)
{
    return speed;
}

static inline u32 CustomAbilities_ApplyAccuracyModifier(enum Ability ability, u32 acc)
{
    (void)ability;
    return acc;
}

static inline enum Ability CustomAbilities_GetFlinchBlockAbility(enum BattlerId battler,
                                                                 enum Ability normalAbility)
{
    (void)battler;
    (void)normalAbility;
    return ABILITY_NONE;
}

static inline bool32 CustomAbilities_CanSolarBloomHeal(enum BattlerId battler)
{
    (void)battler;
    return FALSE;
}

static inline bool32 CustomAbilities_DoesPassiveGrantTypeImmunity(enum Ability passive, u8 atkType)
{
    (void)passive;
    (void)atkType;
    return FALSE;
}

static inline uq4_12_t CustomAbilities_GetMysticChorusModifier(enum BattlerId battler)
{
    (void)battler;
    return UQ_4_12(1.0);
}

static inline s32 CustomAbilities_GetTeamSelectPassiveBonus(enum Ability passive)
{
    (void)passive;
    return 0;
}

#endif // CUSTOM_ABILITIES

#endif // GUARD_CUSTOM_ABILITIES_H

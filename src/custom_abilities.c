/*
 * Stateless helper implementation for Poketopia original abilities
 * (ABILITY_CUSTOM_FIRST .. ABILITIES_COUNT_CUSTOM - 1).
 *
 * Invariants:
 *   - Strictly 0 B EWRAM (.sbss = 0, .bss = 0, .data = 0): no mutable static
 *     or global variables may ever be introduced in this translation unit.
 *   - Every query helper is pure with respect to live battle state so AI
 *     evaluation paths (PASSIVE_QUERY_AI / AI_CalcDamage) can invoke them
 *     without side effects or hidden-information leaks.
 *   - Compiles cleanly under both -DCUSTOM_ABILITIES=0 and
 *     -DCUSTOM_PASSIVE_ABILITY=0 with -Wall -Werror.
 */
#include "global.h"
#include "battle.h"
#include "battle_hold_effects.h"
#include "battle_scripts.h"
#include "battle_util.h"
#include "fpmath.h"
#include "item.h"
#include "pokemon.h"
#include "random.h"
#include "constants/abilities.h"
#include "constants/battle.h"
#include "constants/hold_effects.h"
#include "constants/items.h"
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

uq4_12_t CustomAbilities_GetPinchAttackerModifier(enum Ability ability,
                                                  enum Type moveType,
                                                  u32 curHp,
                                                  u32 maxHp)
{
    // Last Spark boosts Electric moves by 1.5x when HP is at or below 1/3 maxHP.
    if (ability == ABILITY_CUSTOM_LAST_SPARK
     && moveType == TYPE_ELECTRIC
     && maxHp > 0u
     && curHp <= (maxHp / 3u))
    {
        return UQ_4_12(1.5);
    }

    // Return neutral 1.0x modifier when threshold or type condition is not met.
    return UQ_4_12(1.0);
}

bool32 CustomAbilities_AiHasSturdy(enum BattlerId battler, enum Ability normalAbility)
{
    // Direct normal ability check first (handles both Sturdy and Last Spark).
    if (normalAbility == ABILITY_STURDY || normalAbility == ABILITY_CUSTOM_LAST_SPARK)
        return TRUE;

#if CUSTOM_PASSIVE_ABILITY
    // Single fair-play AI passive lookup avoids duplicating inline checks in AI_CalcDamage.
    if (CUSTOM_PASSIVE_IS_MAYBE_ON())
    {
        enum Ability passive = CustomPassive_AiGetPassive(battler);
        if (passive == ABILITY_STURDY || passive == ABILITY_CUSTOM_LAST_SPARK)
            return TRUE;
    }
#else
    (void)battler;
#endif

    // Neither normal nor AI-visible passive grants Sturdy-equivalent protection.
    return FALSE;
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
    case ABILITY_CUSTOM_LAST_SPARK:
        return 9;
    case ABILITY_CUSTOM_FROST_AURA:
    case ABILITY_CUSTOM_LUNAR_GUARD:
    case ABILITY_CUSTOM_CHRONO_STEP:
    case ABILITY_CUSTOM_IRON_WILL:
    case ABILITY_CUSTOM_SOLAR_BLOOM:
    case ABILITY_CUSTOM_VENOM_CLOAK:
    case ABILITY_CUSTOM_FAST_EATER:
        return 8;
    default:
        return 0;
    }
}

/*
 * Selects a living opposing battler for Fast Eater's proactive Jaboca / Rowap
 * Berry retaliation, mirroring Trace's single/double target selection.
 */
static enum BattlerId FastEater_PickOpposingTarget(enum BattlerId battler)
{
    u32 side = GetBattlerSide(battler) ^ BIT_SIDE;
    enum BattlerId target1 = GetBattlerAtPosition(side);

    // In Single Battles only the primary opposing slot exists.
    if (!IsDoubleBattle())
        return IsBattlerAlive(target1) ? target1 : MAX_BATTLERS_COUNT;

    // In Double Battles pick uniformly among living opposing battlers.
    {
        enum BattlerId target2 = GetBattlerAtPosition(side + BIT_FLANK);
        bool32 alive1 = IsBattlerAlive(target1);
        bool32 alive2 = IsBattlerAlive(target2);

        if (alive1 && alive2)
            return RandomUniform(RNG_RANDOM_TARGET, 0, 1) ? target2 : target1;
        if (alive1)
            return target1;
        if (alive2)
            return target2;
    }

    // No opposing battler is alive on the field.
    return MAX_BATTLERS_COUNT;
}

/*
 * Prepares ability popup state for Fast Eater, honoring passive-slot popup
 * overwrite when Fast Eater triggers from the passive slot.
 */
static void FastEater_PreparePopup(enum BattlerId battler)
{
    gBattleScripting.battler = battler;
    gBattlerAbility = battler;
    gLastUsedAbility = ABILITY_CUSTOM_FAST_EATER;
#if CUSTOM_PASSIVE_ABILITY
    if (CustomPassive_IsPassiveTrigger(battler, ABILITY_CUSTOM_FAST_EATER))
        gBattleScripting.abilityPopupOverwrite = ABILITY_CUSTOM_FAST_EATER;
#endif
}

bool32 CustomAbilities_CanTriggerFastEater(enum BattlerId battler)
{
    enum Item item;
    u8 prevOverride;
    bool32 blockedByUnnerve;

    // Guard out-of-range battler indices and fainted / off-field battlers.
    if ((u32)battler >= MAX_BATTLERS_COUNT || !IsBattlerAlive(battler))
        return FALSE;
    if (gBattleStruct->battlerState[battler].notOnField || gSpecialStatuses[battler].attackerInParty)
        return FALSE;

    // Require a held item belonging to POCKET_BERRIES.
    item = gBattleMons[battler].item;
    if (item == ITEM_NONE || GetItemPocket(item) != POCKET_BERRIES)
        return FALSE;

    // Respect item-suppression effects (Embargo, Magic Room, and Klutz in either slot).
    if (gBattleMons[battler].volatiles.embargoTimer
     || (gFieldStatuses & STATUS_FIELD_MAGIC_ROOM)
     || CustomPassive_HasAbility(battler, GetBattlerAbility(battler), ABILITY_KLUTZ))
        return FALSE;

    // Respect opposing Unnerve / As One regardless of any outer override flag.
    prevOverride = gBattleScripting.overrideBerryRequirements;
    gBattleScripting.overrideBerryRequirements = 0;
    blockedByUnnerve = IsUnnerveBlocked(battler, item);
    gBattleScripting.overrideBerryRequirements = prevOverride;
    if (blockedByUnnerve)
        return FALSE;

    // Eligible Berry may be consumed immediately by Fast Eater.
    return TRUE;
}

bool32 CustomAbilities_TryFastEaterSwitchIn(enum BattlerId battler)
{
    // Bail out without queueing any script when no eligible Berry can be eaten.
    if (!CustomAbilities_CanTriggerFastEater(battler))
        return FALSE;

    // Prepare ability pop-up state and queue the Fast Eater script.
    FastEater_PreparePopup(battler);
    BattleScriptCall(BattleScript_CustomFastEater);
    return TRUE;
}

bool32 CustomAbilities_TryFastEaterOnRecycle(enum BattlerId battler)
{
    // Require active Fast Eater in either normal or passive slot.
    if ((u32)battler >= MAX_BATTLERS_COUNT
     || !CustomPassive_HasAbility(battler, GetBattlerAbility(battler), ABILITY_CUSTOM_FAST_EATER))
        return FALSE;

    // Confirm the recovered item is an eligible unsuppressed Berry.
    if (!CustomAbilities_CanTriggerFastEater(battler))
        return FALSE;

    // Prepare ability pop-up state for BattleScript_CustomFastEaterRecycle.
    FastEater_PreparePopup(battler);
    return TRUE;
}

void BS_CustomFastEaterConsume(void)
{
    const struct __attribute__((packed))
    {
        u8 opcode;
        void (*func)(void);
        const u8 nextInstr[0];
    } *const cmd = (const void *)gBattlescriptCurrInstr;
    enum BattlerId battler = gBattleScripting.battler;
    enum Item item;
    enum HoldEffect holdEffect;
    u8 prevOverride;
    enum ItemEffect effect;

    // Always advance past callnative before pushing any follow-up battle script.
    gBattlescriptCurrInstr = cmd->nextInstr;

    // Re-verify eligibility defensively in case state changed before execution.
    if (!CustomAbilities_CanTriggerFastEater(battler))
        return;

    // Resolve held Berry and its hold effect (including E-Reader Enigma Berry).
    item = gBattleMons[battler].item;
    holdEffect = (item == ITEM_ENIGMA_BERRY_E_READER)
        ? gEnigmaBerries[battler].holdEffect
        : GetItemHoldEffect(item);
    gLastUsedItem = item;
    gBattleScripting.battler = gPotentialItemEffectBattler = battler;

    // Custap Berry: consume now and arm first-in-bracket priority for the next turn.
    if (holdEffect == HOLD_EFFECT_CUSTAP_BERRY)
    {
        gBattleStruct->battlerState[battler].fastEaterCustap = TRUE;
        GetBattlerPartyState(battler)->belchActive = TRUE;
        gSpecialStatuses[battler].ateBerry = TRUE;
        PREPARE_ITEM_BUFFER(gBattleTextBuff1, item);
        BattleScriptCall(BattleScript_CustomFastEaterCustap);
        return;
    }

    // Jaboca / Rowap Berry: proactively damage one opposing battler for 1/8 max HP (1/4 with Ripen).
    if (holdEffect == HOLD_EFFECT_JABOCA_BERRY || holdEffect == HOLD_EFFECT_ROWAP_BERRY)
    {
        enum BattlerId target = FastEater_PickOpposingTarget(battler);

        GetBattlerPartyState(battler)->belchActive = TRUE;
        gSpecialStatuses[battler].ateBerry = TRUE;

        // Magic Guard or absence of a living opponent still wastes the Berry.
        if (target == MAX_BATTLERS_COUNT
         || IsAbilityAndRecord(target, GetBattlerAbility(target), ABILITY_MAGIC_GUARD))
        {
            BattleScriptCall(BattleScript_CustomFastEaterWasteBerry);
            return;
        }

        {
            s32 damage = GetNonDynamaxMaxHP(target) / 8;
            bool32 hasRipen = FALSE;

            if (CustomPassive_HasAbility(battler, GetBattlerAbility(battler), ABILITY_RIPEN))
            {
                damage *= 2;
                gBattlerAbility = battler;
                gLastUsedAbility = ABILITY_RIPEN;
#if CUSTOM_PASSIVE_ABILITY
                if (CustomPassive_IsPassiveTrigger(battler, ABILITY_RIPEN))
                    gBattleScripting.abilityPopupOverwrite = ABILITY_RIPEN;
#endif
                hasRipen = TRUE;
            }
            SetPassiveDamageAmount(target, damage);
            gEffectBattler = target;
            PREPARE_ITEM_BUFFER(gBattleTextBuff1, item);
            BattleScriptCall(hasRipen
                ? BattleScript_CustomFastEaterJabocaRowapRipen
                : BattleScript_CustomFastEaterJabocaRowap);
            return;
        }
    }

    // Pinch-confuse Berries at full HP or under Heal Block skip healing (still confusing on disliked flavor).
    if (holdEffect == HOLD_EFFECT_CONFUSE_FLAVOR
     && (IsBattlerAtMaxHp(battler)
      || (GetConfig(B_HEAL_BLOCKING) >= GEN_5 && gBattleMons[battler].volatiles.healBlockTimer)))
    {
        GetBattlerPartyState(battler)->belchActive = TRUE;
        gSpecialStatuses[battler].ateBerry = TRUE;
        if (GetFlavorRelationByPersonality(gBattleMons[battler].personality, GetItemSecondaryId(item)) < 0)
            BattleScriptCall(BattleScript_CustomFastEaterConfuseOnly);
        else
            BattleScriptCall(BattleScript_CustomFastEaterWasteBerry);
        return;
    }

    // Delegate all remaining Berries through ItemBattleEffects with a scoped override so
    // Cmd_removeitem sees overrideBerryRequirements == 0 and removes the Berry cleanly.
    prevOverride = gBattleScripting.overrideBerryRequirements;
    gBattleScripting.overrideBerryRequirements = 1;
    effect = ItemBattleEffects(battler, 0, holdEffect, IsOnBerryActivation);
    gBattleScripting.overrideBerryRequirements = prevOverride;

    // Any Berry whose effect did not apply (full-HP Sitrus/Oran, healthy Lum, resist/EV Berries)
    // is still eaten and wasted immediately as Fast Eater's signature downside.
    if (effect == ITEM_NO_EFFECT)
    {
        GetBattlerPartyState(battler)->belchActive = TRUE;
        gSpecialStatuses[battler].ateBerry = TRUE;
        BattleScriptCall(BattleScript_CustomFastEaterWasteBerry);
    }
}

#else

void BS_CustomFastEaterConsume(void)
{
    const struct __attribute__((packed))
    {
        u8 opcode;
        void (*func)(void);
        const u8 nextInstr[0];
    } *const cmd = (const void *)gBattlescriptCurrInstr;

    // No-op stub so battle_scripts_1.s links cleanly under -DCUSTOM_ABILITIES=0.
    gBattlescriptCurrInstr = cmd->nextInstr;
}

#endif // CUSTOM_ABILITIES

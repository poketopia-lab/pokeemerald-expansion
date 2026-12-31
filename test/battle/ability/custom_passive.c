#include <string.h>
#include "global.h"
#include "battle.h"
#include "battle_ai_record.h"
#include "battle_main.h"
#include "battle_util.h"
#include "party_menu.h"
#include "constants/abilities.h"
#include "constants/battle.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/species.h"
#include "custom/battle_hud.h"
#include "custom/battle_ui.h"
#include "custom/mgba_ext.h"
#include "custom/party_ui.h"
#include "custom/passive.h"
#include "custom/save_data.h"
#include "test/battle.h"

#if CUSTOM_PASSIVE_ABILITY

/*
 * Computes the BattlerId slot index corresponding to a BattlePokemon pointer
 * inside gBattleMons[].
 *
 * Preconditions:
 *   mon points to an element of gBattleMons[0..MAX_BATTLERS_COUNT - 1].
 * Params:
 *   mon - Active battler pointer provided by battle test runner macros.
 * Returns:
 *   Zero-based enum BattlerId index in [0..MAX_BATTLERS_COUNT - 1].
 */
static enum BattlerId PassiveEngine_BattlerIdFromMon(const struct BattlePokemon *mon)
{
    return (enum BattlerId)(mon - gBattleMons);
}

/*
 * Restores SaveBlock3 custom bit 29 and clears all test-only battle-start
 * passive overrides so no passive test state can leak into subsequent tests.
 *
 * Postconditions:
 *   CustomPassive_IsEnabled() is FALSE and all battle-start test overrides are cleared.
 */
static void PassiveEngine_CleanupToggle(void)
{
    CustomPassive_ClearBattleStartPassiveOverridesForTest();
    CustomPassive_SetAllUnlockedMode(FALSE);
    CustomPassive_SetEnabled(FALSE);
}

/* Engine mechanics tests exercise active 2-ability behavior independently of EXP unlocking. */
static void PassiveEngine_SetEnabledAndAllUnlocked(bool32 enabled)
{
    CustomPassive_SetEnabled(enabled);
    CustomPassive_SetAllUnlockedMode(enabled);
}
#define CustomPassive_SetEnabled(on) PassiveEngine_SetEnabledAndAllUnlocked(on)

/* ============================================================================
 * 1. Vanilla OFF Parity on Curated Species (OFF vs ON)
 * ============================================================================ */

SINGLE_BATTLE_TEST("CustomPassiveEngine vanilla OFF parity for curated Drought (Sunkern) and Electric Surge (Pikachu)")
{
    enum Species species;
    enum Ability normalAb;
    enum Ability expectedPassive;
    bool32 enabled;

    PARAMETRIZE { species = SPECIES_SUNKERN; normalAb = ABILITY_CHLOROPHYLL; expectedPassive = ABILITY_DROUGHT; enabled = FALSE; }
    PARAMETRIZE { species = SPECIES_SUNKERN; normalAb = ABILITY_CHLOROPHYLL; expectedPassive = ABILITY_DROUGHT; enabled = TRUE; }
    PARAMETRIZE { species = SPECIES_PIKACHU; normalAb = ABILITY_STATIC; expectedPassive = ABILITY_ELECTRIC_SURGE; enabled = FALSE; }
    PARAMETRIZE { species = SPECIES_PIKACHU; normalAb = ABILITY_STATIC; expectedPassive = ABILITY_ELECTRIC_SURGE; enabled = TRUE; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_SetEnabled(enabled);
        PLAYER(species) { Ability(normalAb); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); }
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        if (enabled)
            ABILITY_POPUP(player, expectedPassive);
        else
            NOT ABILITY_POPUP(player, expectedPassive);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, player);
    } THEN {
        if (species == SPECIES_SUNKERN)
            EXPECT_EQ((gBattleWeather & B_WEATHER_SUN) != 0u, enabled);
        else
            EXPECT_EQ((u32)gFieldTimers.terrain, enabled ? (u32)B_TERRAIN_ELECTRIC : (u32)B_TERRAIN_NONE);
        PassiveEngine_CleanupToggle();
    }
}

SINGLE_BATTLE_TEST("CustomPassiveEngine vanilla OFF parity for curated Chlorophyll (Cherrim) and Speed Boost (Kricketune)")
{
    bool32 testKricketune;
    bool32 enabled;

    PARAMETRIZE { testKricketune = FALSE; enabled = FALSE; }
    PARAMETRIZE { testKricketune = FALSE; enabled = TRUE; }
    PARAMETRIZE { testKricketune = TRUE; enabled = FALSE; }
    PARAMETRIZE { testKricketune = TRUE; enabled = TRUE; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_SetEnabled(enabled);
        if (!testKricketune)
        {
            PLAYER(SPECIES_CHERRIM_OVERCAST) { Ability(ABILITY_FLOWER_GIFT); Speed(100); }
            OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); Speed(150); }
        }
        else
        {
            PLAYER(SPECIES_KRICKETUNE) { Ability(ABILITY_SWARM); Speed(100); }
            OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); Speed(150); }
        }
    } WHEN {
        if (!testKricketune)
        {
            TURN { MOVE(opponent, MOVE_SUNNY_DAY); MOVE(player, MOVE_CELEBRATE); }
            TURN { MOVE(player, MOVE_CELEBRATE); MOVE(opponent, MOVE_CELEBRATE); }
        }
        else
        {
            TURN { MOVE(player, MOVE_CELEBRATE); MOVE(opponent, MOVE_CELEBRATE); }
        }
    } SCENE {
        if (!testKricketune)
        {
            ANIMATION(ANIM_TYPE_MOVE, MOVE_SUNNY_DAY, opponent);
            ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, player);
            if (enabled)
            {
                // Cherrim's curated Chlorophyll doubles Speed (100 -> 200) to outspeed 150-Speed Wobbuffet.
                ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, player);
                ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, opponent);
            }
            else
            {
                ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, opponent);
                ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, player);
            }
        }
        else
        {
            ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, opponent);
            ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, player);
            if (enabled)
                ABILITY_POPUP(player, ABILITY_SPEED_BOOST);
            else
                NOT ABILITY_POPUP(player, ABILITY_SPEED_BOOST);
        }
    } THEN {
        if (testKricketune)
            EXPECT_EQ(player->statStages[STAT_SPEED], DEFAULT_STAT_STAGE + (enabled ? 1 : 0));
        PassiveEngine_CleanupToggle();
    }
}

SINGLE_BATTLE_TEST("CustomPassiveEngine vanilla OFF parity for curated Levitate (Jirachi)")
{
    bool32 enabled;

    PARAMETRIZE { enabled = FALSE; }
    PARAMETRIZE { enabled = TRUE; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_SetEnabled(enabled);
        PLAYER(SPECIES_JIRACHI) { Ability(ABILITY_SERENE_GRACE); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); }
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); MOVE(opponent, MOVE_EARTHQUAKE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, player);
        if (enabled)
        {
            NONE_OF {
                ANIMATION(ANIM_TYPE_MOVE, MOVE_EARTHQUAKE, opponent);
                HP_BAR(player);
            }
        }
        else
        {
            ANIMATION(ANIM_TYPE_MOVE, MOVE_EARTHQUAKE, opponent);
            HP_BAR(player);
        }
    } THEN {
        if (enabled)
            EXPECT_EQ(player->hp, player->maxHP);
        else
            EXPECT_LT(player->hp, player->maxHP);
        PassiveEngine_CleanupToggle();
    }
}

SINGLE_BATTLE_TEST("CustomPassiveEngine vanilla OFF parity for curated Huge Power (Magikarp)", s16 damage)
{
    bool32 enabled;

    PARAMETRIZE { enabled = FALSE; }
    PARAMETRIZE { enabled = TRUE; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_SetEnabled(enabled);
        PLAYER(SPECIES_MAGIKARP) { Ability(ABILITY_SWIFT_SWIM); Attack(100); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); Defense(100); HP(500); MaxHP(500); }
    } WHEN {
        TURN { MOVE(player, MOVE_TACKLE); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TACKLE, player);
        HP_BAR(opponent, captureDamage: &results[i].damage);
    } THEN {
        PassiveEngine_CleanupToggle();
    } FINALLY {
        EXPECT_MUL_EQ(results[0].damage, Q_4_12(2.0), results[1].damage);
    }
}

/* ============================================================================
 * 2. Dual Switch-In, End-of-Turn, On-Hit, and On-KO 2-Pass
 * ============================================================================ */

SINGLE_BATTLE_TEST("CustomPassiveEngine dual switch-in Normal then Passive order for Intimidate with Drought, Drizzle, and Psychic Surge")
{
    enum Ability passiveAb;

    PARAMETRIZE { passiveAb = ABILITY_DROUGHT; }
    PARAMETRIZE { passiveAb = ABILITY_DRIZZLE; }
    PARAMETRIZE { passiveAb = ABILITY_PSYCHIC_SURGE; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, passiveAb);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); Speed(50); }
        OPPONENT(SPECIES_GYARADOS) { Ability(ABILITY_INTIMIDATE); Speed(100); }
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        // Normal Intimidate must fire FIRST, followed by Passive weather/terrain setter SECOND.
        ABILITY_POPUP(opponent, ABILITY_INTIMIDATE);
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_STATS_CHANGE, player);
        ABILITY_POPUP(opponent, passiveAb);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, opponent);
    } THEN {
        enum BattlerId oppId = PassiveEngine_BattlerIdFromMon(opponent);
        EXPECT_EQ(player->statStages[STAT_ATK], DEFAULT_STAT_STAGE - 1);
        if (passiveAb == ABILITY_DROUGHT)
            EXPECT_NE(gBattleWeather & B_WEATHER_SUN, 0u);
        else if (passiveAb == ABILITY_DRIZZLE)
            EXPECT_NE(gBattleWeather & B_WEATHER_RAIN, 0u);
        else
            EXPECT_EQ((u32)gFieldTimers.terrain, (u32)B_TERRAIN_PSYCHIC);
        // Passive auto-reveals without clobbering opponent's normal Intimidate ledger entry.
        EXPECT_EQ(CustomPassive_IsBattlerRevealed(oppId), TRUE);
        EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(oppId), passiveAb);
        EXPECT_EQ(gBattleHistory->abilities[oppId], ABILITY_INTIMIDATE);
#if CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HUD
        EXPECT_EQ(CustomBattleHud_GetPublicObservedAbility(oppId), ABILITY_INTIMIDATE);
#endif
        PassiveEngine_CleanupToggle();
    }
}

SINGLE_BATTLE_TEST("CustomPassiveEngine end-of-turn 2-pass triggers Rain Dish, Ice Body, Shed Skin, and Speed Boost alongside normal abilities")
{
    u32 scenario;

    PARAMETRIZE { scenario = 0; } // Kyogre: Drizzle (normal) + curated Rain Dish (passive)
    PARAMETRIZE { scenario = 1; } // Dry Skin (normal) + Rain Dish (passive) 2-pass double heal in Rain
    PARAMETRIZE { scenario = 2; } // Abomasnow: Snow Warning (normal) + Ice Body (passive)
    PARAMETRIZE { scenario = 3; } // Shed Skin (normal) + Speed Boost (passive) same end-of-turn
    PARAMETRIZE { scenario = 4; } // Speed Boost (normal) + Shed Skin (passive) same end-of-turn

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        if (scenario == 0)
        {
            PLAYER(SPECIES_KYOGRE) { Ability(ABILITY_DRIZZLE); MaxHP(320); HP(160); }
            OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); }
        }
        else if (scenario == 1)
        {
            CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_RAIN_DISH);
            PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_DRY_SKIN); MaxHP(320); HP(160); }
            OPPONENT(SPECIES_POLITOED) { Ability(ABILITY_DRIZZLE); }
        }
        else if (scenario == 2)
        {
            CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_ICE_BODY);
            PLAYER(SPECIES_ABOMASNOW) { Ability(ABILITY_SNOW_WARNING); MaxHP(320); HP(160); }
            OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); }
        }
        else if (scenario == 3)
        {
            CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_SPEED_BOOST);
            PLAYER(SPECIES_ARBOK) { Ability(ABILITY_SHED_SKIN); Status1(STATUS1_PARALYSIS); }
            OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); }
        }
        else
        {
            CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_SHED_SKIN);
            PLAYER(SPECIES_BLAZIKEN) { Ability(ABILITY_SPEED_BOOST); Status1(STATUS1_PARALYSIS); }
            OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); }
        }
    } WHEN {
        if (scenario >= 3)
            TURN { MOVE(player, MOVE_CELEBRATE, WITH_RNG(RNG_PARALYSIS, FALSE)); MOVE(opponent, MOVE_CELEBRATE, WITH_RNG(RNG_SHED_SKIN, TRUE)); }
        else
            TURN { MOVE(player, MOVE_CELEBRATE); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        if (scenario == 0)
        {
            ABILITY_POPUP(player, ABILITY_DRIZZLE);
            ABILITY_POPUP(player, ABILITY_RAIN_DISH);
            HP_BAR(player, damage: -(320 / 16));
        }
        else if (scenario == 1)
        {
            ABILITY_POPUP(opponent, ABILITY_DRIZZLE);
            ABILITY_POPUP(player, ABILITY_DRY_SKIN);
            HP_BAR(player, damage: -(320 / 8));
            ABILITY_POPUP(player, ABILITY_RAIN_DISH);
            HP_BAR(player, damage: -(320 / 16));
        }
        else if (scenario == 2)
        {
            ABILITY_POPUP(player, ABILITY_SNOW_WARNING);
            ABILITY_POPUP(player, ABILITY_ICE_BODY);
            HP_BAR(player, damage: -(320 / 16));
        }
        else
        {
            // Shed Skin runs in FIRST_EVENT_BLOCK before Speed Boost in THIRD_EVENT_BLOCK.
            ABILITY_POPUP(player, ABILITY_SHED_SKIN);
            STATUS_ICON(player, paralysis: FALSE);
            ABILITY_POPUP(player, ABILITY_SPEED_BOOST);
        }
    } THEN {
        if (scenario == 0 || scenario == 2)
            EXPECT_EQ(player->hp, 160u + 20u);
        else if (scenario == 1)
            EXPECT_EQ(player->hp, 160u + 40u + 20u);
        else
        {
            EXPECT_EQ(player->status1, STATUS1_NONE);
            EXPECT_EQ(player->statStages[STAT_SPEED], DEFAULT_STAT_STAGE + 1);
        }
        PassiveEngine_CleanupToggle();
    }
}

SINGLE_BATTLE_TEST("CustomPassiveEngine on-hit 2-pass MOVE_END runs Normal Rough Skin then Passive Static, Flame Body, or Stamina without ledger corruption")
{
    enum Ability passiveAb;

    PARAMETRIZE { passiveAb = ABILITY_STATIC; }
    PARAMETRIZE { passiveAb = ABILITY_FLAME_BODY; }
    PARAMETRIZE { passiveAb = ABILITY_STAMINA; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, passiveAb);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); MaxHP(400); HP(400); Speed(100); }
        OPPONENT(SPECIES_GARCHOMP) { Ability(ABILITY_ROUGH_SKIN); MaxHP(400); HP(400); Speed(50); }
    } WHEN {
        if (passiveAb == ABILITY_STATIC)
            TURN { MOVE(player, MOVE_TACKLE, WITH_RNG(RNG_STATIC, TRUE)); MOVE(opponent, MOVE_CELEBRATE); }
        else if (passiveAb == ABILITY_FLAME_BODY)
            TURN { MOVE(player, MOVE_TACKLE, WITH_RNG(RNG_FLAME_BODY, TRUE)); MOVE(opponent, MOVE_CELEBRATE); }
        else
            TURN { MOVE(player, MOVE_TACKLE); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TACKLE, player);
        HP_BAR(opponent);
        // Normal Rough Skin fires FIRST, then Passive fires SECOND.
        ABILITY_POPUP(opponent, ABILITY_ROUGH_SKIN);
        HP_BAR(player, damage: 400 / 8);
        ABILITY_POPUP(opponent, passiveAb);
        if (passiveAb == ABILITY_STATIC)
            STATUS_ICON(player, paralysis: TRUE);
        else if (passiveAb == ABILITY_FLAME_BODY)
            STATUS_ICON(player, burn: TRUE);
        else
            ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_STATS_CHANGE, opponent);
    } THEN {
        enum BattlerId oppId = PassiveEngine_BattlerIdFromMon(opponent);
        // Flame Body also inflicts end-of-turn burn damage (400 / 16 = 25) after Rough Skin (400 / 8 = 50).
        u32 expectedHp = (passiveAb == ABILITY_FLAME_BODY) ? (400u - 50u - 25u) : (400u - 50u);
        EXPECT_EQ(player->hp, expectedHp);
        if (passiveAb == ABILITY_STATIC)
            EXPECT_NE(player->status1 & STATUS1_PARALYSIS, 0u);
        else if (passiveAb == ABILITY_FLAME_BODY)
            EXPECT_NE(player->status1 & STATUS1_BURN, 0u);
        else
            EXPECT_EQ(opponent->statStages[STAT_DEF], DEFAULT_STAT_STAGE + 1);
        EXPECT_EQ(gBattleScripting.abilityPopupOverwrite, ABILITY_NONE);
        EXPECT_EQ(CustomPassive_IsBattlerRevealed(oppId), TRUE);
        EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(oppId), passiveAb);
        // Normal ability Rough Skin remains intact in sPublicLedger and gBattleHistory.
        EXPECT_EQ(gBattleHistory->abilities[oppId], ABILITY_ROUGH_SKIN);
#if CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HUD
        EXPECT_EQ(CustomBattleHud_GetPublicObservedAbility(oppId), ABILITY_ROUGH_SKIN);
#endif
        PassiveEngine_CleanupToggle();
    }
}

SINGLE_BATTLE_TEST("CustomPassiveEngine on-hit 2-pass MOVE_END_ATTACKER triggers Normal then Passive Poison Touch and Stench")
{
    bool32 dualAttacker;

    PARAMETRIZE { dualAttacker = FALSE; } // Shadow Tag (normal) + Poison Touch (passive)
    PARAMETRIZE { dualAttacker = TRUE; }  // Poison Touch (normal) + Stench (passive)

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, dualAttacker ? ABILITY_STENCH : ABILITY_POISON_TOUCH);
        PLAYER(SPECIES_WOBBUFFET) { Ability(dualAttacker ? ABILITY_POISON_TOUCH : ABILITY_SHADOW_TAG); Speed(50); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); Speed(100); }
    } WHEN {
        if (dualAttacker)
        {
            // Turn 1: faster foe acts first so Stench cannot interfere; Normal Poison Touch poisons.
            TURN { MOVE(player, MOVE_TACKLE, WITH_RNG(RNG_POISON_TOUCH, TRUE)); MOVE(opponent, MOVE_CELEBRATE); }
            // Turn 2: Quick Attack (+1 priority) acts first so Passive Stench deterministically flinches foe.
            TURN { MOVE(player, MOVE_QUICK_ATTACK, WITH_RNG(RNG_STENCH, TRUE)); MOVE(opponent, MOVE_CELEBRATE); }
        }
        else
        {
            TURN { MOVE(player, MOVE_TACKLE, WITH_RNG(RNG_POISON_TOUCH, TRUE)); MOVE(opponent, MOVE_CELEBRATE); }
        }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, opponent);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TACKLE, player);
        HP_BAR(opponent);
        ABILITY_POPUP(player, ABILITY_POISON_TOUCH);
        STATUS_ICON(opponent, poison: TRUE);
        if (dualAttacker)
        {
            ANIMATION(ANIM_TYPE_MOVE, MOVE_QUICK_ATTACK, player);
            HP_BAR(opponent);
            MESSAGE("The opposing Wobbuffet flinched and couldn't move!");
        }
    } THEN {
        EXPECT_NE(opponent->status1 & STATUS1_POISON, 0u);
        PassiveEngine_CleanupToggle();
    }
}

SINGLE_BATTLE_TEST("CustomPassiveEngine on-KO 2-pass MOVE_END_FOES_FAINTED triggers passive Moxie and Beast Boost")
{
    u32 mode;

    PARAMETRIZE { mode = 0; } // Passive Moxie only
    PARAMETRIZE { mode = 1; } // Passive Beast Boost only
    PARAMETRIZE { mode = 2; } // Normal Moxie + Passive Beast Boost (both passes trigger on one KO!)

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        if (mode == 0)
        {
            CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_MOXIE);
            PLAYER(SPECIES_URSARING) { Ability(ABILITY_GUTS); Attack(150); Speed(100); }
        }
        else if (mode == 1)
        {
            CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_BEAST_BOOST);
            PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); Attack(200); Defense(50); SpAttack(50); SpDefense(50); Speed(100); }
        }
        else
        {
            CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_BEAST_BOOST);
            PLAYER(SPECIES_SALAMENCE) { Ability(ABILITY_MOXIE); Attack(200); Defense(50); SpAttack(50); SpDefense(50); Speed(100); }
        }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); HP(1); Speed(50); }
        OPPONENT(SPECIES_WYNAUT) { Ability(ABILITY_SHADOW_TAG); Speed(50); }
    } WHEN {
        TURN { MOVE(player, MOVE_TACKLE); SEND_OUT(opponent, 1); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TACKLE, player);
        HP_BAR(opponent, hp: 0);
        MESSAGE("The opposing Wobbuffet fainted!");
        if (mode == 0)
        {
            ABILITY_POPUP(player, ABILITY_MOXIE);
            ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_STATS_CHANGE, player);
        }
        else if (mode == 1)
        {
            ABILITY_POPUP(player, ABILITY_BEAST_BOOST);
            ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_STATS_CHANGE, player);
        }
        else
        {
            ABILITY_POPUP(player, ABILITY_MOXIE);
            ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_STATS_CHANGE, player);
            ABILITY_POPUP(player, ABILITY_BEAST_BOOST);
            ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_STATS_CHANGE, player);
        }
    } THEN {
        EXPECT_EQ(player->statStages[STAT_ATK], DEFAULT_STAT_STAGE + (mode == 2 ? 2 : 1));
        PassiveEngine_CleanupToggle();
    }
}

/* ============================================================================
 * 3. Stacked Multipliers & Offensive/Defensive Synergy
 * ============================================================================ */

SINGLE_BATTLE_TEST("CustomPassiveEngine stacked offensive Huge Power plus passive Hustle multiplies deterministically without overflow", s16 damage)
{
    u32 tier;

    PARAMETRIZE { tier = 0; } // Baseline: Shadow Tag only (1.0x)
    PARAMETRIZE { tier = 1; } // Single ability: Huge Power only (2.0x)
    PARAMETRIZE { tier = 2; } // Stacked: Huge Power (normal) + Hustle (passive) (3.0x)

    GIVEN {
        ASSUME(GetMoveCategory(MOVE_AERIAL_ACE) == DAMAGE_CATEGORY_PHYSICAL);
        ASSUME(GetMoveAccuracy(MOVE_AERIAL_ACE) == 0);
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(tier == 2);
        if (tier == 2)
            CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_HUSTLE);
        PLAYER(SPECIES_AZUMARILL) { Ability(tier == 0 ? ABILITY_THICK_FAT : ABILITY_HUGE_POWER); Attack(120); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); Defense(100); HP(600); MaxHP(600); }
    } WHEN {
        TURN { MOVE(player, MOVE_AERIAL_ACE); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_AERIAL_ACE, player);
        HP_BAR(opponent, captureDamage: &results[i].damage);
    } THEN {
        PassiveEngine_CleanupToggle();
    } FINALLY {
        EXPECT_MUL_EQ(results[0].damage, Q_4_12(2.0), results[1].damage);
        EXPECT_MUL_EQ(results[1].damage, Q_4_12(1.5), results[2].damage);
    }
}

SINGLE_BATTLE_TEST("CustomPassiveEngine stacked defensive Multiscale plus passive Filter reduces super-effective hit at full HP", s16 damage)
{
    u32 tier;

    PARAMETRIZE { tier = 0; } // Baseline: Torrent, passive OFF (1.0x)
    PARAMETRIZE { tier = 1; } // Single: Multiscale, passive OFF (0.5x)
    PARAMETRIZE { tier = 2; } // Stacked: Multiscale (normal) + curated Filter (passive) (0.375x)

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_SetEnabled(tier == 2);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); SpAttack(120); }
        OPPONENT(SPECIES_BLASTOISE) { Ability(tier == 0 ? ABILITY_TORRENT : ABILITY_MULTISCALE); SpDefense(100); MaxHP(500); HP(500); }
    } WHEN {
        TURN { MOVE(player, MOVE_THUNDERBOLT); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_THUNDERBOLT, player);
        HP_BAR(opponent, captureDamage: &results[i].damage);
    } THEN {
        PassiveEngine_CleanupToggle();
    } FINALLY {
        EXPECT_MUL_EQ(results[0].damage, Q_4_12(0.5), results[1].damage);
        EXPECT_MUL_EQ(results[1].damage, Q_4_12(0.75), results[2].damage);
    }
}

SINGLE_BATTLE_TEST("CustomPassiveEngine stacked defensive Fur Coat plus passive Marvel Scale stacks Defense when statused", s16 damage)
{
    u32 tier;

    PARAMETRIZE { tier = 0; } // Baseline: Shadow Tag, statused, passive OFF (1.0x Def)
    PARAMETRIZE { tier = 1; } // Single: Fur Coat, statused, passive OFF (2.0x Def -> 0.5x dmg)
    PARAMETRIZE { tier = 2; } // Stacked: Fur Coat (normal) + Marvel Scale (passive), statused (3.0x Def -> 2/3 of tier 1)

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(tier == 2);
        if (tier == 2)
            CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_MARVEL_SCALE);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); Attack(120); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(tier == 0 ? ABILITY_SHADOW_TAG : ABILITY_FUR_COAT); Defense(100); Status1(STATUS1_POISON); MaxHP(500); HP(500); }
    } WHEN {
        TURN { MOVE(player, MOVE_TACKLE); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TACKLE, player);
        HP_BAR(opponent, captureDamage: &results[i].damage);
    } THEN {
        PassiveEngine_CleanupToggle();
    } FINALLY {
        EXPECT_MUL_EQ(results[0].damage, Q_4_12(0.5), results[1].damage);
        EXPECT_MUL_EQ(results[1].damage, UQ_4_12(2.0 / 3.0), results[2].damage);
    }
}

/* ============================================================================
 * 4. Field / Side / Weather / Terrain / Trapping
 * ============================================================================ */

SINGLE_BATTLE_TEST("CustomPassiveEngine passive Cloud Nine suppresses Sun and Rain damage modifiers", s16 damage)
{
    enum Move weatherMove;
    enum Move attackMove;
    bool32 passiveOn;

    PARAMETRIZE { weatherMove = MOVE_SUNNY_DAY; attackMove = MOVE_EMBER; passiveOn = FALSE; }
    PARAMETRIZE { weatherMove = MOVE_SUNNY_DAY; attackMove = MOVE_EMBER; passiveOn = TRUE; }
    PARAMETRIZE { weatherMove = MOVE_RAIN_DANCE; attackMove = MOVE_WATER_GUN; passiveOn = FALSE; }
    PARAMETRIZE { weatherMove = MOVE_RAIN_DANCE; attackMove = MOVE_WATER_GUN; passiveOn = TRUE; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(passiveOn);
        if (passiveOn)
            CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_CLOUD_NINE);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); SpAttack(100); Speed(100); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); SpDefense(100); MaxHP(500); HP(500); Speed(50); }
    } WHEN {
        TURN { MOVE(player, weatherMove); MOVE(opponent, MOVE_CELEBRATE); }
        TURN { MOVE(player, attackMove); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        if (passiveOn)
            ABILITY_POPUP(opponent, ABILITY_CLOUD_NINE);
        ANIMATION(ANIM_TYPE_MOVE, weatherMove, player);
        ANIMATION(ANIM_TYPE_MOVE, attackMove, player);
        HP_BAR(opponent, captureDamage: &results[i].damage);
    } THEN {
        PassiveEngine_CleanupToggle();
    } FINALLY {
        // Without Cloud Nine, weather boosts Fire/Water damage by 1.5x over Cloud Nine baseline.
        EXPECT_MUL_EQ(results[1].damage, Q_4_12(1.5), results[0].damage);
        EXPECT_MUL_EQ(results[3].damage, Q_4_12(1.5), results[2].damage);
    }
}

SINGLE_BATTLE_TEST("CustomPassiveEngine passive Cloud Nine suppresses end-of-turn Rain Dish and Sandstorm damage")
{
    bool32 testSandstorm;

    PARAMETRIZE { testSandstorm = FALSE; }
    PARAMETRIZE { testSandstorm = TRUE; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_CLOUD_NINE);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); MaxHP(320); HP(320); }
        OPPONENT(SPECIES_LUDICOLO) { Ability(ABILITY_RAIN_DISH); MaxHP(320); HP(160); }
    } WHEN {
        TURN { MOVE(player, testSandstorm ? MOVE_SANDSTORM : MOVE_RAIN_DANCE); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ABILITY_POPUP(player, ABILITY_CLOUD_NINE);
        ANIMATION(ANIM_TYPE_MOVE, testSandstorm ? MOVE_SANDSTORM : MOVE_RAIN_DANCE, player);
        NONE_OF {
            ABILITY_POPUP(opponent, ABILITY_RAIN_DISH);
            HP_BAR(player);
            HP_BAR(opponent);
        }
    } THEN {
        EXPECT_EQ(player->hp, 320u);
        EXPECT_EQ(opponent->hp, 160u);
        PassiveEngine_CleanupToggle();
    }
}

SINGLE_BATTLE_TEST("CustomPassiveEngine passive Arena Trap and Magnet Pull prevent grounded and Steel foes from escaping")
{
    enum Ability trapPassive;
    enum Species playerSpecies;
    enum Ability playerAbility;
    bool32 shouldTrap;

    // Passive Arena Trap traps grounded Wobbuffet, but NOT Flying Pidgeot or passive-Levitate Jirachi.
    PARAMETRIZE { trapPassive = ABILITY_ARENA_TRAP; playerSpecies = SPECIES_WOBBUFFET; playerAbility = ABILITY_SHADOW_TAG; shouldTrap = TRUE; }
    PARAMETRIZE { trapPassive = ABILITY_ARENA_TRAP; playerSpecies = SPECIES_PIDGEOT; playerAbility = ABILITY_KEEN_EYE; shouldTrap = FALSE; }
    PARAMETRIZE { trapPassive = ABILITY_ARENA_TRAP; playerSpecies = SPECIES_JIRACHI; playerAbility = ABILITY_SERENE_GRACE; shouldTrap = FALSE; }
    // Passive Magnet Pull traps Steel Magnemite, but NOT non-Steel Wobbuffet.
    PARAMETRIZE { trapPassive = ABILITY_MAGNET_PULL; playerSpecies = SPECIES_MAGNEMITE; playerAbility = ABILITY_STURDY; shouldTrap = TRUE; }
    PARAMETRIZE { trapPassive = ABILITY_MAGNET_PULL; playerSpecies = SPECIES_WOBBUFFET; playerAbility = ABILITY_SHADOW_TAG; shouldTrap = FALSE; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, trapPassive);
        PLAYER(playerSpecies) { Ability(playerAbility); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); }
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, player);
    } THEN {
        enum BattlerId playerId = PassiveEngine_BattlerIdFromMon(player);
        enum BattlerId oppId = PassiveEngine_BattlerIdFromMon(opponent);
        EXPECT_EQ(IsAbilityPreventingEscape(playerId), shouldTrap ? (u32)(oppId + 1) : 0u);
        PassiveEngine_CleanupToggle();
    }
}

SINGLE_BATTLE_TEST("CustomPassiveEngine passive Sand Rush and Slush Rush double speed in Sandstorm and Snow")
{
    enum Ability rushPassive;
    enum Move weatherMove;

    PARAMETRIZE { rushPassive = ABILITY_SAND_RUSH; weatherMove = MOVE_SANDSTORM; }
    PARAMETRIZE { rushPassive = ABILITY_SLUSH_RUSH; weatherMove = MOVE_SNOWSCAPE; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, rushPassive);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); Speed(100); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); Speed(180); }
    } WHEN {
        TURN { MOVE(opponent, MOVE_CELEBRATE); MOVE(player, weatherMove); }
        TURN { MOVE(player, MOVE_CELEBRATE); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, opponent);
        ANIMATION(ANIM_TYPE_MOVE, weatherMove, player);
        // Doubled speed (100 -> 200) moves before 180-Speed opponent on Turn 2.
        ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, player);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, opponent);
    } THEN {
        PassiveEngine_CleanupToggle();
    }
}

SINGLE_BATTLE_TEST("CustomPassiveEngine passive Pixilate converts Normal move to Fairy with boost", s16 damage)
{
    bool32 passiveOn;

    PARAMETRIZE { passiveOn = FALSE; }
    PARAMETRIZE { passiveOn = TRUE; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(passiveOn);
        if (passiveOn)
            CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_PIXILATE);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); Attack(120); }
        OPPONENT(SPECIES_DRATINI) { Ability(ABILITY_SHED_SKIN); Defense(100); MaxHP(500); HP(500); }
    } WHEN {
        TURN { MOVE(player, MOVE_TACKLE); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TACKLE, player);
        HP_BAR(opponent, captureDamage: &results[i].damage);
        if (passiveOn)
            MESSAGE("It's super effective!");
        else
            NOT MESSAGE("It's super effective!");
    } THEN {
        PassiveEngine_CleanupToggle();
    } FINALLY {
        // Non-STAB Normal (1.0x) -> Super-effective Fairy (2.0x) * Pixilate (1.2x) = 2.4x.
        EXPECT_MUL_EQ(results[0].damage, Q_4_12(2.4), results[1].damage);
    }
}

/* ============================================================================
 * 5. All §7.2 Edge Cases End-to-End
 * ============================================================================ */

SINGLE_BATTLE_TEST("CustomPassiveEngine Neutralizing Gas suppresses both Normal and Passive then reactivates both on exit")
{
    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_DROUGHT);
        PLAYER(SPECIES_WEEZING) { Ability(ABILITY_NEUTRALIZING_GAS); Speed(100); }
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); Speed(100); }
        OPPONENT(SPECIES_GYARADOS) { Ability(ABILITY_INTIMIDATE); Speed(50); }
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); MOVE(opponent, MOVE_CELEBRATE); }
        TURN { SWITCH(player, 1); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ABILITY_POPUP(player, ABILITY_NEUTRALIZING_GAS);
        NONE_OF {
            ABILITY_POPUP(opponent, ABILITY_INTIMIDATE);
            ABILITY_POPUP(opponent, ABILITY_DROUGHT);
        }
        ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, player);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, opponent);
        SWITCH_OUT_MESSAGE("Weezing");
        MESSAGE("The effects of the neutralizing gas wore off!");
        // Leaving the field reactivates BOTH Normal Intimidate and Passive Drought cleanly in order.
        ABILITY_POPUP(opponent, ABILITY_INTIMIDATE);
        ABILITY_POPUP(opponent, ABILITY_DROUGHT);
        SEND_IN_MESSAGE("Wobbuffet");
    } THEN {
        enum BattlerId oppId = PassiveEngine_BattlerIdFromMon(opponent);
        EXPECT_NE(gBattleWeather & B_WEATHER_SUN, 0u);
        EXPECT_EQ(CustomPassive_IsBattlerRevealed(oppId), TRUE);
        EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(oppId), ABILITY_DROUGHT);
        EXPECT_EQ(gBattleHistory->abilities[oppId], ABILITY_INTIMIDATE);
        PassiveEngine_CleanupToggle();
    }
}

SINGLE_BATTLE_TEST("CustomPassiveEngine Neutralizing Gas suppresses Normal Levitate and Passive Huge Power in live combat", s16 damage)
{
    enum Ability gasAbility;

    PARAMETRIZE { gasAbility = ABILITY_NEUTRALIZING_GAS; }
    PARAMETRIZE { gasAbility = ABILITY_STENCH; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_HUGE_POWER);
        PLAYER(SPECIES_WEEZING) { Ability(gasAbility); Defense(100); MaxHP(600); HP(600); Speed(100); }
        OPPONENT(SPECIES_WEEZING) { Ability(ABILITY_LEVITATE); Attack(100); MaxHP(600); HP(600); Speed(50); }
    } WHEN {
        TURN { MOVE(player, MOVE_EARTHQUAKE); MOVE(opponent, MOVE_TACKLE); }
    } SCENE {
        if (gasAbility == ABILITY_NEUTRALIZING_GAS)
        {
            ABILITY_POPUP(player, ABILITY_NEUTRALIZING_GAS);
            ANIMATION(ANIM_TYPE_MOVE, MOVE_EARTHQUAKE, player);
            HP_BAR(opponent);
        }
        else
        {
            NONE_OF {
                ANIMATION(ANIM_TYPE_MOVE, MOVE_EARTHQUAKE, player);
                HP_BAR(opponent);
            }
        }
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TACKLE, opponent);
        HP_BAR(player, captureDamage: &results[i].damage);
    } THEN {
        if (gasAbility == ABILITY_NEUTRALIZING_GAS)
            EXPECT_LT(opponent->hp, opponent->maxHP);
        else
            EXPECT_EQ(opponent->hp, opponent->maxHP);
        PassiveEngine_CleanupToggle();
    } FINALLY {
        // Without Neutralizing Gas, opponent's passive Huge Power doubles Tackle damage.
        EXPECT_MUL_EQ(results[0].damage, Q_4_12(2.0), results[1].damage);
    }
}

SINGLE_BATTLE_TEST("CustomPassiveEngine Gastro Acid suppresses both Normal Levitate and Passive Sturdy")
{
    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_STURDY);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); Attack(200); Speed(100); }
        OPPONENT(SPECIES_WEEZING) { Ability(ABILITY_LEVITATE); Defense(50); MaxHP(50); HP(50); Speed(50); }
        OPPONENT(SPECIES_WYNAUT) { Ability(ABILITY_SHADOW_TAG); Speed(50); }
    } WHEN {
        TURN { MOVE(player, MOVE_GASTRO_ACID); MOVE(opponent, MOVE_CELEBRATE); }
        TURN { MOVE(player, MOVE_EARTHQUAKE); SEND_OUT(opponent, 1); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_GASTRO_ACID, player);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_EARTHQUAKE, player);
        HP_BAR(opponent, hp: 0);
        NOT ABILITY_POPUP(opponent, ABILITY_STURDY);
        MESSAGE("The opposing Weezing fainted!");
    } THEN {
        EXPECT_EQ(opponent->species, SPECIES_WYNAUT);
        PassiveEngine_CleanupToggle();
    }
}

SINGLE_BATTLE_TEST("CustomPassiveEngine Gastro Acid suppresses curated Passive Huge Power", s16 damage)
{
    bool32 useGastroAcid;

    PARAMETRIZE { useGastroAcid = TRUE; }
    PARAMETRIZE { useGastroAcid = FALSE; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_SetEnabled(TRUE);
        PLAYER(SPECIES_MAGIKARP) { Ability(ABILITY_SWIFT_SWIM); Attack(100); Speed(50); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); Defense(100); MaxHP(500); HP(500); Speed(100); }
    } WHEN {
        TURN { MOVE(opponent, useGastroAcid ? MOVE_GASTRO_ACID : MOVE_CELEBRATE); MOVE(player, MOVE_TACKLE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TACKLE, player);
        HP_BAR(opponent, captureDamage: &results[i].damage);
    } THEN {
        PassiveEngine_CleanupToggle();
    } FINALLY {
        EXPECT_MUL_EQ(results[0].damage, Q_4_12(2.0), results[1].damage);
    }
}

SINGLE_BATTLE_TEST("CustomPassiveEngine Mold Breaker breaks through both Passive and Normal Levitate and Sturdy")
{
    u32 scenario;

    PARAMETRIZE { scenario = 0; } // Normal Mold Breaker vs Passive Levitate (Raichu)
    PARAMETRIZE { scenario = 1; } // Normal Mold Breaker vs Passive Sturdy
    PARAMETRIZE { scenario = 2; } // Passive Mold Breaker (Primeape) vs Normal Levitate (Weezing)
    PARAMETRIZE { scenario = 3; } // Passive Mold Breaker (Primeape) vs Normal Sturdy

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        if (scenario == 1)
            CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_STURDY);
        if (scenario < 2)
        {
            PLAYER(SPECIES_PINSIR) { Ability(ABILITY_MOLD_BREAKER); Level(100); Speed(100); }
        }
        else
        {
            PLAYER(SPECIES_PRIMEAPE) { Ability(ABILITY_VITAL_SPIRIT); Level(100); Speed(100); }
        }
        if (scenario == 0)
        {
            OPPONENT(SPECIES_JIRACHI) { Ability(ABILITY_SERENE_GRACE); MaxHP(300); HP(300); Speed(50); }
        }
        else if (scenario == 1)
        {
            OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); Level(100); MaxHP(50); HP(50); Speed(50); }
            OPPONENT(SPECIES_WYNAUT) { Ability(ABILITY_SHADOW_TAG); Speed(50); }
        }
        else if (scenario == 2)
        {
            OPPONENT(SPECIES_WEEZING) { Ability(ABILITY_LEVITATE); MaxHP(300); HP(300); Speed(50); }
        }
        else
        {
            OPPONENT(SPECIES_GOLEM) { Ability(ABILITY_STURDY); Level(100); MaxHP(50); HP(50); Speed(50); }
            OPPONENT(SPECIES_WYNAUT) { Ability(ABILITY_SHADOW_TAG); Speed(50); }
        }
    } WHEN {
        if (scenario == 0 || scenario == 2)
            TURN { MOVE(player, MOVE_EARTHQUAKE); MOVE(opponent, MOVE_CELEBRATE); }
        else
            TURN { MOVE(player, MOVE_SEISMIC_TOSS); SEND_OUT(opponent, 1); }
    } SCENE {
        if (scenario == 0 || scenario == 2)
        {
            ANIMATION(ANIM_TYPE_MOVE, MOVE_EARTHQUAKE, player);
            HP_BAR(opponent);
        }
        else
        {
            ANIMATION(ANIM_TYPE_MOVE, MOVE_SEISMIC_TOSS, player);
            HP_BAR(opponent, hp: 0);
            NOT ABILITY_POPUP(opponent, ABILITY_STURDY);
        }
    } THEN {
        if (scenario == 0 || scenario == 2)
            EXPECT_LT(opponent->hp, opponent->maxHP);
        else
            EXPECT_EQ(opponent->species, SPECIES_WYNAUT);
        PassiveEngine_CleanupToggle();
    }
}

SINGLE_BATTLE_TEST("CustomPassiveEngine Ability Shield protects both Normal and Passive from Neutralizing Gas, Gastro Acid, and Mold Breaker")
{
    u32 threat;

    PARAMETRIZE { threat = 0; } // Neutralizing Gas vs Ability Shield (Normal Intimidate + Passive Drought)
    PARAMETRIZE { threat = 1; } // Neutralizing Gas vs Ability Shield (Normal Levitate + Passive Sturdy)
    PARAMETRIZE { threat = 2; } // Gastro Acid vs Ability Shield (Normal Levitate + Passive Sturdy)
    PARAMETRIZE { threat = 3; } // Mold Breaker vs Ability Shield (Normal Levitate + Passive Sturdy)

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        if (threat == 0)
        {
            CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_DROUGHT);
            PLAYER(SPECIES_WEEZING) { Ability(ABILITY_NEUTRALIZING_GAS); Speed(100); }
            OPPONENT(SPECIES_GYARADOS) { Ability(ABILITY_INTIMIDATE); Item(ITEM_ABILITY_SHIELD); Speed(50); }
        }
        else
        {
            CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_STURDY);
            if (threat == 1)
                PLAYER(SPECIES_WEEZING) { Ability(ABILITY_NEUTRALIZING_GAS); Level(100); Speed(100); }
            else if (threat == 2)
                PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); Level(100); Speed(100); }
            else
                PLAYER(SPECIES_PINSIR) { Ability(ABILITY_MOLD_BREAKER); Level(100); Speed(100); }
            OPPONENT(SPECIES_WEEZING) { Ability(ABILITY_LEVITATE); Item(ITEM_ABILITY_SHIELD); Level(100); MaxHP(50); HP(50); Speed(50); }
        }
    } WHEN {
        if (threat == 0)
        {
            TURN { MOVE(player, MOVE_CELEBRATE); MOVE(opponent, MOVE_CELEBRATE); }
        }
        else if (threat == 2)
        {
            TURN { MOVE(player, MOVE_GASTRO_ACID); MOVE(opponent, MOVE_CELEBRATE); }
            TURN { MOVE(player, MOVE_EARTHQUAKE); MOVE(opponent, MOVE_CELEBRATE); }
            TURN { MOVE(player, MOVE_SEISMIC_TOSS); MOVE(opponent, MOVE_CELEBRATE); }
        }
        else
        {
            TURN { MOVE(player, MOVE_EARTHQUAKE); MOVE(opponent, MOVE_CELEBRATE); }
            TURN { MOVE(player, MOVE_SEISMIC_TOSS); MOVE(opponent, MOVE_CELEBRATE); }
        }
    } SCENE {
        if (threat == 0)
        {
            ABILITY_POPUP(player, ABILITY_NEUTRALIZING_GAS);
            ABILITY_POPUP(opponent, ABILITY_INTIMIDATE);
            ABILITY_POPUP(opponent, ABILITY_DROUGHT);
        }
        else
        {
            NONE_OF {
                ANIMATION(ANIM_TYPE_MOVE, MOVE_EARTHQUAKE, player);
            }
            ANIMATION(ANIM_TYPE_MOVE, MOVE_SEISMIC_TOSS, player);
            HP_BAR(opponent, hp: 1);
            ABILITY_POPUP(opponent, ABILITY_STURDY);
        }
    } THEN {
        if (threat == 0)
        {
            EXPECT_EQ(player->statStages[STAT_ATK], DEFAULT_STAT_STAGE - 1);
            EXPECT_NE(gBattleWeather & B_WEATHER_SUN, 0u);
        }
        else
        {
            EXPECT_EQ(opponent->hp, 1u);
        }
        PassiveEngine_CleanupToggle();
    }
}

SINGLE_BATTLE_TEST("CustomPassiveEngine normal-only overwrite and steal leave Passive active and untouched")
{
    u32 mechanism;

    PARAMETRIZE { mechanism = 0; } // Skill Swap
    PARAMETRIZE { mechanism = 1; } // Worry Seed
    PARAMETRIZE { mechanism = 2; } // Simple Beam
    PARAMETRIZE { mechanism = 3; } // Entrainment
    PARAMETRIZE { mechanism = 4; } // Mummy
    PARAMETRIZE { mechanism = 5; } // Trace

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_SetEnabled(TRUE);
        PLAYER(SPECIES_JIRACHI) { Ability(ABILITY_SERENE_GRACE); Speed(100); }
        if (mechanism == 4)
            OPPONENT(SPECIES_YAMASK) { Ability(ABILITY_MUMMY); Speed(50); }
        else if (mechanism == 5)
            OPPONENT(SPECIES_GARDEVOIR) { Ability(ABILITY_TRACE); Speed(50); }
        else
            OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Speed(50); }
    } WHEN {
        if (mechanism == 0)
            TURN { MOVE(player, MOVE_CELEBRATE); MOVE(opponent, MOVE_SKILL_SWAP); }
        else if (mechanism == 1)
            TURN { MOVE(player, MOVE_CELEBRATE); MOVE(opponent, MOVE_WORRY_SEED); }
        else if (mechanism == 2)
            TURN { MOVE(player, MOVE_CELEBRATE); MOVE(opponent, MOVE_SIMPLE_BEAM); }
        else if (mechanism == 3)
            TURN { MOVE(player, MOVE_CELEBRATE); MOVE(opponent, MOVE_ENTRAINMENT); }
        else if (mechanism == 4)
            TURN { MOVE(player, MOVE_THUNDER_PUNCH); MOVE(opponent, MOVE_CELEBRATE); }
        else
            TURN { MOVE(player, MOVE_CELEBRATE); MOVE(opponent, MOVE_CELEBRATE); }
        TURN { MOVE(player, MOVE_CELEBRATE); MOVE(opponent, MOVE_EARTHQUAKE); }
    } SCENE {
        if (mechanism == 4)
            ABILITY_POPUP(opponent, ABILITY_MUMMY);
        else if (mechanism == 5)
            ABILITY_POPUP(opponent, ABILITY_TRACE);
        // Jirachi's curated Passive Levitate remains active and avoids Earthquake on Turn 2.
        NONE_OF {
            ANIMATION(ANIM_TYPE_MOVE, MOVE_EARTHQUAKE, opponent);
            HP_BAR(player);
        }
    } THEN {
        enum BattlerId playerId = PassiveEngine_BattlerIdFromMon(player);
        enum BattlerId oppId = PassiveEngine_BattlerIdFromMon(opponent);
        if (mechanism == 0)
            EXPECT_EQ(player->ability, ABILITY_TELEPATHY);
        else if (mechanism == 1)
            EXPECT_EQ(player->ability, ABILITY_INSOMNIA);
        else if (mechanism == 2)
            EXPECT_EQ(player->ability, ABILITY_SIMPLE);
        else if (mechanism == 3)
            EXPECT_EQ(player->ability, ABILITY_TELEPATHY);
        else if (mechanism == 4)
            EXPECT_EQ(player->ability, ABILITY_MUMMY);
        else
            EXPECT_EQ(opponent->ability, ABILITY_SERENE_GRACE);
        EXPECT_EQ(CustomPassive_GetBattlerPassive(playerId), ABILITY_LEVITATE);
        EXPECT_NE(CustomPassive_GetBattlerPassive(oppId), ABILITY_LEVITATE);
        EXPECT_EQ(player->hp, player->maxHP);
        PassiveEngine_CleanupToggle();
    }
}

SINGLE_BATTLE_TEST("CustomPassiveEngine runtime duplicate suppression prevents double boost when Skill Swap matches Passive", s16 damage)
{
    bool32 skillSwapHugePower;

    PARAMETRIZE { skillSwapHugePower = FALSE; } // Ledian: Swarm (normal) + Huge Power (passive) -> 2x
    PARAMETRIZE { skillSwapHugePower = TRUE; }  // Skill Swap grants Huge Power (normal) == Huge Power (passive) -> still 2x, NOT 4x!

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_SetEnabled(TRUE);
        PLAYER(SPECIES_MAGIKARP) { Ability(ABILITY_SWIFT_SWIM); Attack(100); Speed(50); }
        OPPONENT(SPECIES_AZUMARILL) { Ability(ABILITY_HUGE_POWER); Defense(100); MaxHP(500); HP(500); Speed(100); }
    } WHEN {
        if (skillSwapHugePower)
            TURN { MOVE(opponent, MOVE_SKILL_SWAP); MOVE(player, MOVE_TACKLE); }
        else
            TURN { MOVE(opponent, MOVE_CELEBRATE); MOVE(player, MOVE_TACKLE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TACKLE, player);
        HP_BAR(opponent, captureDamage: &results[i].damage);
    } THEN {
        enum BattlerId playerId = PassiveEngine_BattlerIdFromMon(player);
        if (skillSwapHugePower)
        {
            EXPECT_EQ(player->ability, ABILITY_HUGE_POWER);
            EXPECT_EQ(CustomPassive_GetBattlerPassive(playerId), ABILITY_NONE);
        }
        else
        {
            EXPECT_EQ(CustomPassive_GetBattlerPassive(playerId), ABILITY_HUGE_POWER);
        }
        PassiveEngine_CleanupToggle();
    } FINALLY {
        EXPECT_EQ(results[0].damage, results[1].damage);
    }
}

SINGLE_BATTLE_TEST("CustomPassiveEngine runtime duplicate suppression on Skill Swap Levitate leaves Jirachi passive NONE")
{
    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_SetEnabled(TRUE);
        PLAYER(SPECIES_JIRACHI) { Ability(ABILITY_SERENE_GRACE); Speed(50); }
        OPPONENT(SPECIES_WEEZING) { Ability(ABILITY_LEVITATE); Speed(100); }
    } WHEN {
        TURN { MOVE(opponent, MOVE_SKILL_SWAP); MOVE(player, MOVE_CELEBRATE); }
        TURN { MOVE(opponent, MOVE_EARTHQUAKE); MOVE(player, MOVE_CELEBRATE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_SKILL_SWAP, opponent);
        NONE_OF {
            ANIMATION(ANIM_TYPE_MOVE, MOVE_EARTHQUAKE, opponent);
            HP_BAR(player);
        }
    } THEN {
        enum BattlerId playerId = PassiveEngine_BattlerIdFromMon(player);
        EXPECT_EQ(player->ability, ABILITY_LEVITATE);
        EXPECT_EQ(CustomPassive_GetBattlerPassive(playerId), ABILITY_NONE);
        EXPECT_EQ(player->hp, player->maxHP);
        PassiveEngine_CleanupToggle();
    }
}

SINGLE_BATTLE_TEST("CustomPassiveEngine Mega Evolution updates passive, fires new switch-in passive, and re-redacts opponent disclosure")
{
    bool32 megaY;

    PARAMETRIZE { megaY = TRUE; }  // Charizard-Mega-Y: new switch-in passive Frisk fires alongside Drought
    PARAMETRIZE { megaY = FALSE; } // Charizard-Mega-X: passive Wind Rider -> Stalwart strictly re-redacts disclosure

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_SetEnabled(TRUE);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); Item(ITEM_ORAN_BERRY); Speed(50); }
        OPPONENT(SPECIES_CHARIZARD) { Ability(ABILITY_BLAZE); Item(megaY ? ITEM_CHARIZARDITE_Y : ITEM_CHARIZARDITE_X); Speed(100); }
    } WHEN {
        // Turn 1: Tailwind triggers base Charizard's curated passive Wind Rider, disclosing it publicly.
        TURN { MOVE(opponent, MOVE_TAILWIND); MOVE(player, MOVE_CELEBRATE); }
        // Turn 2: Mega Evolution updates passive to Frisk (Mega Y) or Stalwart (Mega X).
        TURN { MOVE(opponent, MOVE_CELEBRATE, gimmick: GIMMICK_MEGA); MOVE(player, MOVE_CELEBRATE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TAILWIND, opponent);
        ABILITY_POPUP(opponent, ABILITY_WIND_RIDER);
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_MEGA_EVOLUTION, opponent);
        if (megaY)
        {
            ABILITY_POPUP(opponent, ABILITY_DROUGHT);
            ABILITY_POPUP(opponent, ABILITY_UNNERVE);
        }
    } THEN {
        enum BattlerId oppId = PassiveEngine_BattlerIdFromMon(opponent);
        if (megaY)
        {
            EXPECT_EQ(opponent->species, SPECIES_CHARIZARD_MEGA_Y);
            EXPECT_NE(gBattleWeather & B_WEATHER_SUN, 0u);
            EXPECT_EQ(CustomPassive_GetBattlerPassive(oppId), ABILITY_UNNERVE);
            EXPECT_EQ(CustomPassive_IsBattlerRevealed(oppId), TRUE);
            EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(oppId), ABILITY_UNNERVE);
        }
        else
        {
            EXPECT_EQ(opponent->species, SPECIES_CHARIZARD_MEGA_X);
            EXPECT_EQ(CustomPassive_GetBattlerPassive(oppId), ABILITY_STAMINA);
            // Pre-Mega Wind Rider reveal MUST NOT carry over to Mega X's different passive Stamina.
            EXPECT_EQ(CustomPassive_IsBattlerRevealed(oppId), FALSE);
            EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(oppId), ABILITY_NONE);
            EXPECT_EQ(CustomPassive_GetPublicOppPartyPassive(B_TRAINER_OPPONENT_A, 0, SPECIES_CHARIZARD_MEGA_X, ABILITY_TOUGH_CLAWS), ABILITY_NONE);
        }
        PassiveEngine_CleanupToggle();
    }
}

SINGLE_BATTLE_TEST("CustomPassiveEngine Transform and Imposter copy target passive Levitate and avoid Earthquake")
{
    bool32 useImposter;

    PARAMETRIZE { useImposter = FALSE; } // Explicit MOVE_TRANSFORM
    PARAMETRIZE { useImposter = TRUE; }  // Switch-in ABILITY_IMPOSTER

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_SetEnabled(TRUE);
        PLAYER(SPECIES_DITTO) { Ability(useImposter ? ABILITY_IMPOSTER : ABILITY_LIMBER); Speed(100); }
        OPPONENT(SPECIES_JIRACHI) { Ability(ABILITY_SERENE_GRACE); Speed(50); }
    } WHEN {
        if (!useImposter)
            TURN { MOVE(player, MOVE_TRANSFORM); MOVE(opponent, MOVE_EARTHQUAKE); }
        else
            TURN { MOVE(player, MOVE_CELEBRATE); MOVE(opponent, MOVE_EARTHQUAKE); }
    } SCENE {
        if (useImposter)
            ABILITY_POPUP(player, ABILITY_IMPOSTER);
        else
            ANIMATION(ANIM_TYPE_MOVE, MOVE_TRANSFORM, player);
        NONE_OF {
            ANIMATION(ANIM_TYPE_MOVE, MOVE_EARTHQUAKE, opponent);
            HP_BAR(player);
        }
    } THEN {
        enum BattlerId playerId = PassiveEngine_BattlerIdFromMon(player);
        EXPECT_EQ(CustomPassive_GetBattlerPassive(playerId), ABILITY_LEVITATE);
        EXPECT_EQ(player->hp, player->maxHP);
        PassiveEngine_CleanupToggle();
    }
}

SINGLE_BATTLE_TEST("CustomPassiveEngine Imposter Ditto copies target passive Huge Power and boosts physical damage", s16 damage)
{
    bool32 passiveOn;

    PARAMETRIZE { passiveOn = FALSE; }
    PARAMETRIZE { passiveOn = TRUE; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_SetEnabled(passiveOn);
        PLAYER(SPECIES_DITTO) { Ability(ABILITY_IMPOSTER); Speed(100); }
        OPPONENT(SPECIES_MAGIKARP) { Ability(ABILITY_SWIFT_SWIM); Attack(100); Defense(100); MaxHP(500); HP(500); Speed(50); Moves(MOVE_TACKLE, MOVE_CELEBRATE); }
    } WHEN {
        TURN { MOVE(player, MOVE_TACKLE); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ABILITY_POPUP(player, ABILITY_IMPOSTER);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TACKLE, player);
        HP_BAR(opponent, captureDamage: &results[i].damage);
    } THEN {
        enum BattlerId playerId = PassiveEngine_BattlerIdFromMon(player);
        EXPECT_EQ(CustomPassive_GetBattlerPassive(playerId), passiveOn ? ABILITY_HUGE_POWER : ABILITY_NONE);
        PassiveEngine_CleanupToggle();
    } FINALLY {
        EXPECT_MUL_EQ(results[0].damage, Q_4_12(2.0), results[1].damage);
    }
}

SINGLE_BATTLE_TEST("CustomPassiveEngine Illusion executes real species passive live while strictly redacting HPT5, HPT8, and HPT9")
{
    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_LEVITATE);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); Speed(100); }
        OPPONENT(SPECIES_ZOROARK) { Ability(ABILITY_ILLUSION); Speed(50); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); Speed(50); }
    } WHEN {
        TURN { MOVE(player, MOVE_EARTHQUAKE); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        // Real passive Levitate executes live under Illusion disguise, avoiding Earthquake.
        NONE_OF {
            ANIMATION(ANIM_TYPE_MOVE, MOVE_EARTHQUAKE, player);
            HP_BAR(opponent);
            ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_ILLUSION_OFF, opponent);
        }
    } THEN {
        enum BattlerId oppId = PassiveEngine_BattlerIdFromMon(opponent);
        EXPECT_EQ(opponent->hp, opponent->maxHP);
        EXPECT_EQ(gBattleStruct->illusion[oppId].state, ILLUSION_ON);
        EXPECT_EQ(CustomPassive_GetBattlerPassive(oppId), ABILITY_LEVITATE);
        // Strictly redacted in public API and across HPT5 / HPT8 / HPT9 while Illusion is active.
        EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(oppId), ABILITY_NONE);
#if CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HUD
        {
            struct CustomMgbaBattleHudPacket pkt5;
            CustomBattleHud_BuildPacket(&pkt5);
            EXPECT_EQ(pkt5.battlerPassiveAbilities[2], ABILITY_NONE);
        }
#endif
#if CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HD_UI
        {
            struct CustomMgbaBattleUiPacket pkt8;
            CustomBattleUi_BuildPacket(&pkt8, PassiveEngine_BattlerIdFromMon(player), CUSTOM_MGBA_BATTLE_UI_PHASE_ACTION);
            EXPECT_EQ(pkt8.battlerPassiveAbilities[2], ABILITY_NONE);
        }
#endif
#if CUSTOM_MGBA_EXT && CUSTOM_PARTY_HD_UI
        {
            struct CustomMgbaPartyUiPacket pkt9;
            struct CustomPartyUiMenuSnapshot snap;
            u8 savedMenuType = gPartyMenu.menuType;
            u32 savedBattleFlags = gBattleTypeFlags;
            bool8 savedInBattle = gMain.inBattle;
            memset(&snap, 0, sizeof(snap));
            snap.reorderSrcSlot = -1;
            gMain.inBattle = TRUE;
            gPartyMenu.menuType = PARTY_MENU_TYPE_IN_BATTLE;
            gBattleTypeFlags = BATTLE_TYPE_TRAINER;
            CustomPartyUi_ResetBattleTracker();
            CustomPartyUi_ObserveLiveBattle();
            CustomPartyUi_BuildPacket(&pkt9, &snap);
            gMain.inBattle = savedInBattle;
            gPartyMenu.menuType = savedMenuType;
            gBattleTypeFlags = savedBattleFlags;
            EXPECT_EQ(pkt9.mode, CUSTOM_MGBA_PARTY_MODE_IN_BATTLE);
            EXPECT_EQ(pkt9.isWild, 0u);
            EXPECT_GT(pkt9.oppTrackerCount, 0u);
            EXPECT_LT(pkt9.activeOppSlots[0], pkt9.oppTrackerCount);
            EXPECT_EQ(pkt9.oppTracker[pkt9.activeOppSlots[0]].state, CUSTOM_MGBA_PARTY_OPP_STATE_ACTIVE_LEFT);
            EXPECT_EQ(pkt9.oppTracker[0].passiveAbility, ABILITY_NONE);
            EXPECT_EQ(pkt9.oppTracker[1].passiveAbility, ABILITY_NONE);
        }
#endif
        PassiveEngine_CleanupToggle();
    }
}

SINGLE_BATTLE_TEST("CustomPassiveEngine Illusion auto-reveals passive cleanly after breaking without overwriting normal ledger")
{
    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_SetEnabled(TRUE);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); Attack(30); Speed(100); }
        OPPONENT(SPECIES_ZOROARK) { Ability(ABILITY_ILLUSION); Defense(150); MaxHP(300); HP(300); Speed(50); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); Speed(50); }
    } WHEN {
        // Turn 1: Tackle breaks Illusion.
        TURN { MOVE(player, MOVE_TACKLE); MOVE(opponent, MOVE_CELEBRATE); }
        // Turn 2: Growl triggers Zoroark's curated passive Competitive (+2 SpA) after Illusion broke.
        TURN { MOVE(player, MOVE_GROWL); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TACKLE, player);
        HP_BAR(opponent);
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_ILLUSION_OFF, opponent);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_GROWL, player);
        ABILITY_POPUP(opponent, ABILITY_COMPETITIVE);
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_STATS_CHANGE, opponent);
    } THEN {
        enum BattlerId oppId = PassiveEngine_BattlerIdFromMon(opponent);
        EXPECT_EQ(gBattleStruct->illusion[oppId].state, ILLUSION_OFF);
        EXPECT_EQ(opponent->statStages[STAT_SPATK], DEFAULT_STAT_STAGE + 2);
        EXPECT_EQ(CustomPassive_IsBattlerRevealed(oppId), TRUE);
        EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(oppId), ABILITY_COMPETITIVE);
        EXPECT_NE(gBattleHistory->abilities[oppId], ABILITY_COMPETITIVE);
#if CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HUD
        {
            struct CustomMgbaBattleHudPacket pkt5;
            EXPECT_NE(CustomBattleHud_GetPublicObservedAbility(oppId), ABILITY_COMPETITIVE);
            CustomBattleHud_BuildPacket(&pkt5);
            EXPECT_EQ(pkt5.battlerPassiveAbilities[2], ABILITY_COMPETITIVE);
        }
#endif
#if CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HD_UI
        {
            struct CustomMgbaBattleUiPacket pkt8;
            CustomBattleUi_BuildPacket(&pkt8, PassiveEngine_BattlerIdFromMon(player), CUSTOM_MGBA_BATTLE_UI_PHASE_ACTION);
            EXPECT_EQ(pkt8.battlerPassiveAbilities[2], ABILITY_COMPETITIVE);
        }
#endif
#if CUSTOM_MGBA_EXT && CUSTOM_PARTY_HD_UI
        {
            struct CustomMgbaPartyUiPacket pkt9;
            struct CustomPartyUiMenuSnapshot snap;
            u8 savedMenuType = gPartyMenu.menuType;
            u32 savedBattleFlags = gBattleTypeFlags;
            bool8 savedInBattle = gMain.inBattle;
            memset(&snap, 0, sizeof(snap));
            snap.reorderSrcSlot = -1;
            gMain.inBattle = TRUE;
            gPartyMenu.menuType = PARTY_MENU_TYPE_IN_BATTLE;
            gBattleTypeFlags = BATTLE_TYPE_TRAINER;
            CustomPartyUi_ResetBattleTracker();
            CustomPartyUi_ObserveLiveBattle();
            CustomPartyUi_BuildPacket(&pkt9, &snap);
            gMain.inBattle = savedInBattle;
            gPartyMenu.menuType = savedMenuType;
            gBattleTypeFlags = savedBattleFlags;
            EXPECT_EQ(pkt9.mode, CUSTOM_MGBA_PARTY_MODE_IN_BATTLE);
            EXPECT_EQ(pkt9.isWild, 0u);
            EXPECT_GT(pkt9.oppTrackerCount, 0u);
            EXPECT_EQ(pkt9.oppTracker[0].state, CUSTOM_MGBA_PARTY_OPP_STATE_ACTIVE_LEFT);
            EXPECT_EQ(pkt9.oppTracker[0].passiveAbility, ABILITY_COMPETITIVE);
        }
#endif
        PassiveEngine_CleanupToggle();
    }
}

/* ============================================================================
 * 6. Doubles Multi-Battler Synergy, Fair-Play AI Adaptation & Timing Budget
 * ============================================================================ */

DOUBLE_BATTLE_TEST("CustomPassiveEngine Doubles 2-pass multi-battler synergy with ally Earthquake avoidance and dual switch-in")
{
    enum Ability partnerPassive;

    PARAMETRIZE { partnerPassive = ABILITY_TELEPATHY; }
    PARAMETRIZE { partnerPassive = ABILITY_LEVITATE; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        // OpponentLeft (Arcanine): Normal Intimidate + Passive Drought dual switch-in across both player slots.
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_DROUGHT);
        if (partnerPassive == ABILITY_TELEPATHY)
            CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_2, ABILITY_TELEPATHY);
        PLAYER(SPECIES_DONPHAN) { Ability(ABILITY_STURDY); Attack(120); Speed(100); }
        if (partnerPassive == ABILITY_TELEPATHY)
            PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); MaxHP(400); HP(400); Speed(60); }
        else
            // Jirachi's curated passive is Levitate; no override needed on B_BATTLER_2.
            PLAYER(SPECIES_JIRACHI) { Ability(ABILITY_SERENE_GRACE); MaxHP(400); HP(400); Speed(60); }
        OPPONENT(SPECIES_ARCANINE) { Ability(ABILITY_INTIMIDATE); MaxHP(400); HP(400); Speed(150); }
        // Pikachu's curated passive is Electric Surge; fires alongside Arcanine's dual switch-in.
        OPPONENT(SPECIES_PIKACHU) { Ability(ABILITY_STATIC); MaxHP(400); HP(400); Speed(50); }
    } WHEN {
        TURN {
            MOVE(playerLeft, MOVE_EARTHQUAKE);
            MOVE(playerRight, MOVE_CELEBRATE);
            MOVE(opponentLeft, MOVE_CELEBRATE);
            MOVE(opponentRight, MOVE_CELEBRATE);
        }
    } SCENE {
        // Dual switch-in on opponentLeft fires Normal Intimidate first, then Passive Drought; opponentRight fires Passive Electric Surge.
        ABILITY_POPUP(opponentLeft, ABILITY_INTIMIDATE);
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_STATS_CHANGE, playerLeft);
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_STATS_CHANGE, playerRight);
        ABILITY_POPUP(opponentLeft, ABILITY_DROUGHT);
        ABILITY_POPUP(opponentRight, ABILITY_ELECTRIC_SURGE);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_EARTHQUAKE, playerLeft);
        NONE_OF {
            HP_BAR(playerRight);
        }
        HP_BAR(opponentLeft);
        HP_BAR(opponentRight);
    } THEN {
        enum BattlerId oppLeftId = PassiveEngine_BattlerIdFromMon(opponentLeft);
        enum BattlerId oppRightId = PassiveEngine_BattlerIdFromMon(opponentRight);
        // Partner takes 0 damage from ally Earthquake while both grounded opponents take damage.
        EXPECT_EQ(playerRight->hp, playerRight->maxHP);
        EXPECT_LT(opponentLeft->hp, opponentLeft->maxHP);
        EXPECT_LT(opponentRight->hp, opponentRight->maxHP);
        // All switch-in effects (Normal Intimidate + Passive Drought + Passive Electric Surge) applied cleanly.
        EXPECT_EQ(playerLeft->statStages[STAT_ATK], DEFAULT_STAT_STAGE - 1);
        EXPECT_EQ(playerRight->statStages[STAT_ATK], DEFAULT_STAT_STAGE - 1);
        EXPECT_NE(gBattleWeather & B_WEATHER_SUN, 0u);
        EXPECT_EQ((u32)gFieldTimers.terrain, (u32)B_TERRAIN_ELECTRIC);
        // Passive reveal does not clobber opponentLeft's normal Intimidate history.
        EXPECT_EQ(CustomPassive_IsBattlerRevealed(oppLeftId), TRUE);
        EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(oppLeftId), ABILITY_DROUGHT);
        EXPECT_EQ(gBattleHistory->abilities[oppLeftId], ABILITY_INTIMIDATE);
        EXPECT_EQ(CustomPassive_IsBattlerRevealed(oppRightId), TRUE);
        EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(oppRightId), ABILITY_ELECTRIC_SURGE);
        PassiveEngine_CleanupToggle();
    }
}

AI_DOUBLE_BATTLE_TEST("CustomPassiveEngine Doubles AI fair-play honors own and ally passive synergy then adapts after player passive reveal")
{
    GIVEN {
        // Use the full AI_FLAG_SMART_TRAINER heuristic bundle minus AI_FLAG_OMNISCIENT so fair-play disclosure is enforced.
        AI_FLAGS(AI_FLAG_SMART_TRAINER & ~AI_FLAG_OMNISCIENT);
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        // PlayerLeft (Jirachi) has unrevealed curated passive Levitate; PlayerRight (Pidgeot) is visibly Flying.
        PLAYER(SPECIES_JIRACHI) { Ability(ABILITY_SERENE_GRACE); MaxHP(400); HP(400); Defense(100); SpDefense(100); Speed(50); Moves(MOVE_CELEBRATE); }
        PLAYER(SPECIES_PIDGEOT) { Ability(ABILITY_KEEN_EYE); MaxHP(400); HP(400); Defense(100); SpDefense(100); Speed(50); Moves(MOVE_CELEBRATE); }
        // OpponentLeft (Magikarp) has curated passive Huge Power (effective 200 Atk > 120 SpA);
        // OpponentRight (Jirachi) has ally passive Levitate so Earthquake never harms its partner.
        OPPONENT(SPECIES_MAGIKARP) { Ability(ABILITY_SWIFT_SWIM); MaxHP(400); HP(400); Attack(100); SpAttack(120); Speed(100); Moves(MOVE_EARTHQUAKE, MOVE_BODY_SLAM, MOVE_PSYCHIC); }
        OPPONENT(SPECIES_JIRACHI) { Ability(ABILITY_SERENE_GRACE); MaxHP(400); HP(100); Defense(50); Speed(50); Moves(MOVE_CELEBRATE); }
    } WHEN {
        TURN {
            MOVE(playerLeft, MOVE_CELEBRATE);
            MOVE(playerRight, MOVE_CELEBRATE);
            // Turn 1: AI trusts ally passive Levitate and does not telepathically dodge playerLeft's unrevealed passive Levitate.
            EXPECT_MOVE(opponentLeft, MOVE_EARTHQUAKE);
        }
        TURN {
            MOVE(playerLeft, MOVE_CELEBRATE);
            MOVE(playerRight, MOVE_CELEBRATE);
            // Turn 2: Once playerLeft's passive Levitate is revealed, AI drops Earthquake and picks Huge-Power-boosted Body Slam over Psychic.
            SCORE_GT(opponentLeft, MOVE_BODY_SLAM, MOVE_PSYCHIC, target: playerLeft);
            EXPECT_MOVE(opponentLeft, MOVE_BODY_SLAM);
        }
    } SCENE {
        MESSAGE("It doesn't affect Jirachi…");
        ANIMATION(ANIM_TYPE_MOVE, MOVE_BODY_SLAM, opponentLeft);
    } THEN {
        enum BattlerId playerLeftId = PassiveEngine_BattlerIdFromMon(playerLeft);
        EXPECT_EQ(CustomPassive_IsBattlerRevealed(playerLeftId), TRUE);
        EXPECT_EQ(opponentRight->hp, 100u);
        PassiveEngine_CleanupToggle();
    }
}

AI_DOUBLE_BATTLE_TEST("CustomPassiveEngine Doubles smart AI thinking time stays within frame budget with PASSIVE ABILITY ON")
{
    bool32 enabled;

    PARAMETRIZE { enabled = FALSE; }
    PARAMETRIZE { enabled = TRUE; }

    GIVEN {
        // Mirror ai_thinking_time.c (doubles, smart) for OFF vs ON so all 4 active Zigzagoon slots populate passive Intimidate in gCustomPassiveAi when ON.
        AI_FLAGS(AI_FLAG_SMART_TRAINER);
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(enabled);
        PLAYER(SPECIES_ZIGZAGOON) { Moves(MOVE_CELEBRATE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        PLAYER(SPECIES_ZIGZAGOON) { Moves(MOVE_CELEBRATE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        PLAYER(SPECIES_ZIGZAGOON) { Moves(MOVE_DOUBLE_EDGE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        PLAYER(SPECIES_ZIGZAGOON) { Moves(MOVE_DOUBLE_EDGE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        PLAYER(SPECIES_ZIGZAGOON) { Moves(MOVE_DOUBLE_EDGE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        PLAYER(SPECIES_ZIGZAGOON) { Moves(MOVE_DOUBLE_EDGE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        OPPONENT(SPECIES_ZIGZAGOON) { Moves(MOVE_CELEBRATE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        OPPONENT(SPECIES_ZIGZAGOON) { Moves(MOVE_CELEBRATE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        OPPONENT(SPECIES_ZIGZAGOON) { Moves(MOVE_DOUBLE_EDGE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        OPPONENT(SPECIES_ZIGZAGOON) { Moves(MOVE_DOUBLE_EDGE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        OPPONENT(SPECIES_ZIGZAGOON) { Moves(MOVE_DOUBLE_EDGE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        OPPONENT(SPECIES_ZIGZAGOON) { Moves(MOVE_DOUBLE_EDGE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
    } WHEN {
        TURN { }
    } THEN {
        if (enabled)
        {
            EXPECT_EQ(CustomPassive_AiHasActivePassives(), TRUE);
            EXPECT_EQ(gCustomPassiveAi.activeMask, 0xFu);
            // Observed 24 frames with all 4 active + 8 bench Zigzagoons running passive Intimidate 2-ability scoring & switch evaluation.
            EXPECT_LE(gBattleStruct->aiDelayFrames, 26u);
        }
        else
        {
            EXPECT_EQ(CustomPassive_AiHasActivePassives(), FALSE);
            EXPECT_EQ(gCustomPassiveAi.activeMask, 0u);
#if CUSTOM_BALANCE
            // Champions Mode ON (default via CustomSave_InitDefaults) adds <= 1 frame via O(1) ROM bitsets.
            EXPECT_LE(gBattleStruct->aiDelayFrames, 19u);
#else
            EXPECT_LE(gBattleStruct->aiDelayFrames, 18u);
#endif
        }
        PassiveEngine_CleanupToggle();
    }
}

#endif // CUSTOM_PASSIVE_ABILITY

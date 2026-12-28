#include "global.h"
#include "battle.h"
#include "constants/abilities.h"
#include "constants/moves.h"
#include "constants/species.h"
#include "custom/balance.h"
#include "custom/save_data.h"
#include "test/battle.h"

#if CUSTOM_BALANCE

/*
 * Configures SaveBlock3 custom bit 31 (Champions Mode) for a battle test
 * iteration without altering other balance/bonus/passive mode bits.
 *
 * Params:
 *   enabled - TRUE to enable Champions Mode; FALSE for vanilla Gen 9 move data.
 * Postconditions:
 *   CustomBalance_IsChampionsModeActive() == enabled.
 */
static void ChampionsTest_SetEnabled(bool32 enabled)
{
    CustomSave_InitDefaults();
    CustomBalance_SetChampionsModeEnabled(enabled);
}

/*
 * Restores Champions Mode to OFF after a battle test so subsequent upstream
 * battle tests see clean vanilla Gen 9 move/PP expectations.
 *
 * Postconditions:
 *   CustomBalance_IsChampionsModeActive() == FALSE.
 */
static void ChampionsTest_Cleanup(void)
{
    CustomBalance_SetChampionsModeEnabled(FALSE);
}

SINGLE_BATTLE_TEST("CustomChampions Make It Rain drops Sp. Atk by 2 stages when ON vs 1 when OFF")
{
    bool32 championsOn;
    PARAMETRIZE { championsOn = FALSE; }
    PARAMETRIZE { championsOn = TRUE; }

    GIVEN {
        ChampionsTest_SetEnabled(championsOn);
        PLAYER(SPECIES_GHOLDENGO);
        OPPONENT(SPECIES_BLISSEY);
    } WHEN {
        TURN { MOVE(player, MOVE_MAKE_IT_RAIN); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_MAKE_IT_RAIN, player);
        HP_BAR(opponent);
        MESSAGE("Coins were scattered everywhere!");
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_STATS_CHANGE, player);
    } THEN {
        EXPECT_EQ(player->statStages[STAT_SPATK], championsOn ? DEFAULT_STAT_STAGE - 2 : DEFAULT_STAT_STAGE - 1);
        ChampionsTest_Cleanup();
    }
}

SINGLE_BATTLE_TEST("CustomChampions Toxic Thread drops Speed by 2 stages when ON vs 1 when OFF")
{
    bool32 championsOn;
    PARAMETRIZE { championsOn = FALSE; }
    PARAMETRIZE { championsOn = TRUE; }

    GIVEN {
        ChampionsTest_SetEnabled(championsOn);
        PLAYER(SPECIES_ARIADOS);
        OPPONENT(SPECIES_WOBBUFFET);
    } WHEN {
        TURN { MOVE(player, MOVE_TOXIC_THREAD); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TOXIC_THREAD, player);
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_STATS_CHANGE, opponent);
        STATUS_ICON(opponent, poison: TRUE);
    } THEN {
        EXPECT_EQ(opponent->statStages[STAT_SPEED], championsOn ? DEFAULT_STAT_STAGE - 2 : DEFAULT_STAT_STAGE - 1);
        ChampionsTest_Cleanup();
    }
}

SINGLE_BATTLE_TEST("CustomChampions Freeze-Dry loses its secondary freeze effect and Sheer Force boost when ON", s16 damage)
{
    bool32 championsOn;
    enum Ability ability;

    PARAMETRIZE { championsOn = FALSE; ability = ABILITY_INSOMNIA; }
    PARAMETRIZE { championsOn = FALSE; ability = ABILITY_SHEER_FORCE; }
    PARAMETRIZE { championsOn = TRUE;  ability = ABILITY_INSOMNIA; }
    PARAMETRIZE { championsOn = TRUE;  ability = ABILITY_SHEER_FORCE; }

    GIVEN {
        ChampionsTest_SetEnabled(championsOn);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ability); }
        OPPONENT(SPECIES_WOBBUFFET);
    } WHEN {
        TURN { MOVE(player, MOVE_FREEZE_DRY); }
    } SCENE {
        HP_BAR(opponent, captureDamage: &results[i].damage);
    } FINALLY {
        ChampionsTest_Cleanup();
        EXPECT_GT(results[1].damage, results[0].damage);
        EXPECT_EQ(results[3].damage, results[2].damage);
    }
}

SINGLE_BATTLE_TEST("CustomChampions Snap Trap becomes Steel-type and hits Fairy super-effectively when ON", s16 damage)
{
    bool32 championsOn;
    PARAMETRIZE { championsOn = FALSE; }
    PARAMETRIZE { championsOn = TRUE; }

    GIVEN {
        ChampionsTest_SetEnabled(championsOn);
        PLAYER(SPECIES_STUNFISK_GALAR);
        OPPONENT(SPECIES_CLEFABLE);
    } WHEN {
        TURN { MOVE(player, MOVE_SNAP_TRAP); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_SNAP_TRAP, player);
        HP_BAR(opponent, captureDamage: &results[i].damage);
        if (championsOn)
            MESSAGE("It's super effective!");
        else
            NOT MESSAGE("It's super effective!");
    } FINALLY {
        ChampionsTest_Cleanup();
        EXPECT_GT(results[1].damage, results[0].damage);
    }
}

SINGLE_BATTLE_TEST("CustomChampions Protect starts battle with fixed 8 PP when ON vs 10 PP when OFF")
{
    bool32 championsOn;
    PARAMETRIZE { championsOn = FALSE; }
    PARAMETRIZE { championsOn = TRUE; }

    GIVEN {
        ChampionsTest_SetEnabled(championsOn);
        PLAYER(SPECIES_WOBBUFFET) { Moves(MOVE_PROTECT); }
        OPPONENT(SPECIES_WOBBUFFET) { Moves(MOVE_SPLASH); }
    } WHEN {
        TURN { MOVE(player, MOVE_PROTECT); MOVE(opponent, MOVE_SPLASH); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_PROTECT, player);
    } THEN {
        EXPECT_EQ(player->pp[0], championsOn ? 7u : 9u);
        ChampionsTest_Cleanup();
    }
}

SINGLE_BATTLE_TEST("CustomChampions Salt Cure deals 1/16 max HP (1/8 to Water) when ON vs 1/8 (1/4) when OFF")
{
    bool32 championsOn;
    enum Species target;
    s16 expectedDot;

    PARAMETRIZE { championsOn = FALSE; target = SPECIES_WOBBUFFET; expectedDot = 20; }
    PARAMETRIZE { championsOn = TRUE;  target = SPECIES_WOBBUFFET; expectedDot = 10; }
    PARAMETRIZE { championsOn = FALSE; target = SPECIES_BLASTOISE; expectedDot = 40; }
    PARAMETRIZE { championsOn = TRUE;  target = SPECIES_BLASTOISE; expectedDot = 20; }

    GIVEN {
        ChampionsTest_SetEnabled(championsOn);
        PLAYER(SPECIES_GARGANACL);
        OPPONENT(target) { HP(160); MaxHP(160); }
    } WHEN {
        TURN { MOVE(player, MOVE_SALT_CURE); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_SALT_CURE, player);
        HP_BAR(opponent);
        if (target == SPECIES_WOBBUFFET)
            MESSAGE("The opposing Wobbuffet is being salt cured!");
        else
            MESSAGE("The opposing Blastoise is being salt cured!");
        ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, opponent);
        HP_BAR(opponent, damage: expectedDot);
    } THEN {
        ChampionsTest_Cleanup();
    }
}

SINGLE_BATTLE_TEST("CustomChampions Rage Fist resets hit counter on switch-out when ON vs preserves when OFF")
{
    bool32 championsOn;
    s16 hitDamage[2];

    PARAMETRIZE { championsOn = FALSE; }
    PARAMETRIZE { championsOn = TRUE; }

    GIVEN {
        ChampionsTest_SetEnabled(championsOn);
        PLAYER(SPECIES_WOBBUFFET);
        PLAYER(SPECIES_WYNAUT);
        OPPONENT(SPECIES_REGIROCK);
    } WHEN {
        TURN { MOVE(player, MOVE_RAGE_FIST); MOVE(opponent, MOVE_SCRATCH); }
        TURN { SWITCH(player, 1); MOVE(opponent, MOVE_SCRATCH); }
        TURN { SWITCH(player, 0); MOVE(opponent, MOVE_CELEBRATE); }
        TURN { MOVE(player, MOVE_RAGE_FIST); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_RAGE_FIST, player);
        HP_BAR(opponent, captureDamage: &hitDamage[0]);
        SWITCH_OUT_MESSAGE("Wobbuffet");
        ANIMATION(ANIM_TYPE_MOVE, MOVE_SCRATCH, opponent);
        SWITCH_OUT_MESSAGE("Wynaut");
        ANIMATION(ANIM_TYPE_MOVE, MOVE_RAGE_FIST, player);
        HP_BAR(opponent, captureDamage: &hitDamage[1]);
    } THEN {
        if (championsOn)
            EXPECT_EQ(hitDamage[1], hitDamage[0]);
        else
            EXPECT_MUL_EQ(hitDamage[0], Q_4_12(2.0), hitDamage[1]);
        ChampionsTest_Cleanup();
    }
}

SINGLE_BATTLE_TEST("CustomChampions Dragon Claw receives Sharpness 1.5x boost when ON vs unboosted when OFF", s16 damage)
{
    bool32 championsOn;

    PARAMETRIZE { championsOn = FALSE; }
    PARAMETRIZE { championsOn = TRUE; }

    GIVEN {
        ChampionsTest_SetEnabled(championsOn);
        PLAYER(SPECIES_GALLADE) { Ability(ABILITY_SHARPNESS); }
        OPPONENT(SPECIES_WOBBUFFET);
    } WHEN {
        TURN { MOVE(player, MOVE_DRAGON_CLAW); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_DRAGON_CLAW, player);
        HP_BAR(opponent, captureDamage: &results[i].damage);
    } FINALLY {
        ChampionsTest_Cleanup();
        EXPECT_MUL_EQ(results[0].damage, Q_4_12(1.5), results[1].damage);
    }
}

SINGLE_BATTLE_TEST("CustomChampions Double Shock receives Iron Fist 1.2x boost when ON vs unboosted when OFF", s16 damage)
{
    bool32 championsOn;

    PARAMETRIZE { championsOn = FALSE; }
    PARAMETRIZE { championsOn = TRUE; }

    GIVEN {
        ChampionsTest_SetEnabled(championsOn);
        PLAYER(SPECIES_PAWMOT) { Ability(ABILITY_IRON_FIST); }
        OPPONENT(SPECIES_WOBBUFFET);
    } WHEN {
        TURN { MOVE(player, MOVE_DOUBLE_SHOCK); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_DOUBLE_SHOCK, player);
        HP_BAR(opponent, captureDamage: &results[i].damage);
    } FINALLY {
        ChampionsTest_Cleanup();
        EXPECT_MUL_EQ(results[0].damage, Q_4_12(1.2), results[1].damage);
    }
}

DOUBLE_BATTLE_TEST("CustomChampions Dragon Cheer is blocked by Soundproof ally when ON vs succeeds when OFF")
{
    bool32 championsOn;

    PARAMETRIZE { championsOn = FALSE; }
    PARAMETRIZE { championsOn = TRUE; }

    GIVEN {
        ChampionsTest_SetEnabled(championsOn);
        PLAYER(SPECIES_WOBBUFFET);
        PLAYER(SPECIES_ELECTRODE) { Ability(ABILITY_SOUNDPROOF); }
        OPPONENT(SPECIES_WOBBUFFET);
        OPPONENT(SPECIES_WOBBUFFET);
    } WHEN {
        TURN { MOVE(playerLeft, MOVE_DRAGON_CHEER, target: playerRight); }
    } SCENE {
        if (championsOn)
        {
            ABILITY_POPUP(playerRight, ABILITY_SOUNDPROOF);
            NOT ANIMATION(ANIM_TYPE_MOVE, MOVE_DRAGON_CHEER, playerLeft);
        }
        else
        {
            ANIMATION(ANIM_TYPE_MOVE, MOVE_DRAGON_CHEER, playerLeft);
            MESSAGE("Electrode is getting pumped!");
        }
    } THEN {
        EXPECT_EQ((u32)playerRight->volatiles.criticalHitBoost, championsOn ? CRIT_BOOST_NONE : CRIT_BOOST_ONE_STAGE);
        ChampionsTest_Cleanup();
    }
}

DOUBLE_BATTLE_TEST("CustomChampions Howl boosts ally behind Substitute when ON vs blocked when OFF")
{
    bool32 championsOn;

    PARAMETRIZE { championsOn = FALSE; }
    PARAMETRIZE { championsOn = TRUE; }

    GIVEN {
        ChampionsTest_SetEnabled(championsOn);
        PLAYER(SPECIES_WOBBUFFET) { Speed(50); }
        PLAYER(SPECIES_WOBBUFFET) { Speed(100); }
        OPPONENT(SPECIES_WOBBUFFET) { Speed(10); }
        OPPONENT(SPECIES_WOBBUFFET) { Speed(10); }
    } WHEN {
        TURN { MOVE(playerRight, MOVE_SUBSTITUTE); MOVE(playerLeft, MOVE_HOWL); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_SUBSTITUTE, playerRight);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_HOWL, playerLeft);
    } THEN {
        EXPECT_EQ(playerLeft->statStages[STAT_ATK], DEFAULT_STAT_STAGE + 1);
        EXPECT_EQ(playerRight->statStages[STAT_ATK], championsOn ? DEFAULT_STAT_STAGE + 1 : DEFAULT_STAT_STAGE);
        ChampionsTest_Cleanup();
    }
}

SINGLE_BATTLE_TEST("CustomChampions Unseen Fist deals 25% damage through Protect when ON vs 100% when OFF", s16 damage)
{
    bool32 championsOn;

    PARAMETRIZE { championsOn = FALSE; }
    PARAMETRIZE { championsOn = TRUE; }

    GIVEN {
        ChampionsTest_SetEnabled(championsOn);
        PLAYER(SPECIES_URSHIFU) { Ability(ABILITY_UNSEEN_FIST); }
        OPPONENT(SPECIES_WOBBUFFET);
    } WHEN {
        TURN { MOVE(opponent, MOVE_PROTECT); MOVE(player, MOVE_TACKLE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_PROTECT, opponent);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TACKLE, player);
        HP_BAR(opponent, captureDamage: &results[i].damage);
    } FINALLY {
        ChampionsTest_Cleanup();
        EXPECT_MUL_EQ(results[0].damage, Q_4_12(0.25), results[1].damage);
    }
}

SINGLE_BATTLE_TEST("CustomChampions Sheer Force still triggers Red Card when ON vs suppresses it when OFF")
{
    bool32 championsOn;

    PARAMETRIZE { championsOn = FALSE; }
    PARAMETRIZE { championsOn = TRUE; }

    GIVEN {
        ChampionsTest_SetEnabled(championsOn);
        PLAYER(SPECIES_WOBBUFFET) { Item(ITEM_RED_CARD); }
        OPPONENT(SPECIES_TAUROS) { Ability(ABILITY_SHEER_FORCE); }
        OPPONENT(SPECIES_WYNAUT);
    } WHEN {
        TURN { MOVE(opponent, MOVE_STOMP); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_STOMP, opponent);
        if (championsOn)
        {
            ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_HELD_ITEM_EFFECT, player);
            MESSAGE("Wobbuffet held up its Red Card against the opposing Tauros!");
        }
        else
        {
            NONE_OF {
                ITEM_POPUP(player, ITEM_RED_CARD);
                ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_HELD_ITEM_EFFECT, player);
            }
        }
    } THEN {
        ChampionsTest_Cleanup();
    }
}

SINGLE_BATTLE_TEST("CustomChampions Run Away escapes Shadow Tag when ON")
{
    GIVEN {
        ChampionsTest_SetEnabled(TRUE);
        PLAYER(SPECIES_EEVEE) { Ability(ABILITY_RUN_AWAY); }
        PLAYER(SPECIES_WYNAUT);
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); }
    } WHEN {
        TURN { SWITCH(player, 1); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        SWITCH_OUT_MESSAGE("Eevee");
        SEND_IN_MESSAGE("Wynaut");
    } THEN {
        ChampionsTest_Cleanup();
    }
}

#endif // CUSTOM_BALANCE

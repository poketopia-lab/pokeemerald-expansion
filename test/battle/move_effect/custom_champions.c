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

#endif // CUSTOM_BALANCE

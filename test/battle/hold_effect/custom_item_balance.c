#include "global.h"
#include "battle.h"
#include "constants/abilities.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/species.h"
#include "custom/balance.h"
#include "custom/save_data.h"
#include "test/battle.h"

#if CUSTOM_BALANCE

/*
 * Configures SaveBlock3 custom bit 26 (held item balance overrides) for a
 * battle test iteration without modifying other balance/bonus/passive flags.
 *
 * Params:
 *   enabled - TRUE to enable item balance overrides; FALSE for vanilla parity.
 * Postconditions:
 *   CustomBalance_IsItemsActive() == enabled.
 */
static void ItemBalanceTest_SetItemsEnabled(bool32 enabled)
{
    CustomSave_InitDefaults();
    CustomBalance_SetItemsEnabled(enabled);
}

/*
 * Resets SaveBlock3 held item balance bit back to vanilla OFF after a test so
 * subsequent upstream battle tests never inherit dirty item-balance state.
 *
 * Postconditions:
 *   CustomBalance_IsItemsActive() == FALSE.
 */
static void ItemBalanceTest_Cleanup(void)
{
    CustomBalance_SetItemsEnabled(FALSE);
}

SINGLE_BATTLE_TEST("CustomBalanceItem Soul Dew and Sinnoh orbs boost signature types from 1.2x to 1.3x", s16 damage)
{
    bool32 balanceOn;
    enum Species species;
    enum Item item;
    enum Move move;

    PARAMETRIZE { balanceOn = FALSE; species = SPECIES_LATIOS;   item = ITEM_SOUL_DEW;      move = MOVE_PSYCHIC; }
    PARAMETRIZE { balanceOn = TRUE;  species = SPECIES_LATIOS;   item = ITEM_SOUL_DEW;      move = MOVE_PSYCHIC; }
    PARAMETRIZE { balanceOn = FALSE; species = SPECIES_DIALGA;   item = ITEM_ADAMANT_ORB;   move = MOVE_FLASH_CANNON; }
    PARAMETRIZE { balanceOn = TRUE;  species = SPECIES_DIALGA;   item = ITEM_ADAMANT_ORB;   move = MOVE_FLASH_CANNON; }
    PARAMETRIZE { balanceOn = FALSE; species = SPECIES_PALKIA;   item = ITEM_LUSTROUS_ORB;  move = MOVE_WATER_PULSE; }
    PARAMETRIZE { balanceOn = TRUE;  species = SPECIES_PALKIA;   item = ITEM_LUSTROUS_ORB;  move = MOVE_WATER_PULSE; }
    PARAMETRIZE { balanceOn = FALSE; species = SPECIES_GIRATINA; item = ITEM_GRISEOUS_ORB;  move = MOVE_SHADOW_BALL; }
    PARAMETRIZE { balanceOn = TRUE;  species = SPECIES_GIRATINA; item = ITEM_GRISEOUS_ORB;  move = MOVE_SHADOW_BALL; }

    GIVEN {
        ItemBalanceTest_SetItemsEnabled(balanceOn);
        PLAYER(species) { Item(item); }
        OPPONENT(SPECIES_WOBBUFFET);
    } WHEN {
        TURN { MOVE(player, move); }
    } SCENE {
        HP_BAR(opponent, captureDamage: &results[i].damage);
    } FINALLY {
        ItemBalanceTest_Cleanup();
        EXPECT_MUL_EQ(results[0].damage, Q_4_12(13.0 / 12.0), results[1].damage);
        EXPECT_MUL_EQ(results[2].damage, Q_4_12(13.0 / 12.0), results[3].damage);
        EXPECT_MUL_EQ(results[4].damage, Q_4_12(13.0 / 12.0), results[5].damage);
        EXPECT_MUL_EQ(results[6].damage, Q_4_12(13.0 / 12.0), results[7].damage);
    }
}

SINGLE_BATTLE_TEST("CustomBalanceItem Big Root boosts draining recovery from 1.3x to 1.5x", s16 healed)
{
    bool32 balanceOn;
    PARAMETRIZE { balanceOn = FALSE; }
    PARAMETRIZE { balanceOn = TRUE; }

    GIVEN {
        ItemBalanceTest_SetItemsEnabled(balanceOn);
        PLAYER(SPECIES_VENUSAUR) { HP(100); MaxHP(300); Item(ITEM_BIG_ROOT); }
        OPPONENT(SPECIES_BLISSEY);
    } WHEN {
        TURN { MOVE(player, MOVE_GIGA_DRAIN); }
    } SCENE {
        HP_BAR(opponent);
        HP_BAR(player, captureDamage: &results[i].healed);
    } FINALLY {
        ItemBalanceTest_Cleanup();
        /* Negative damage represents HP recovered; ON must heal strictly more (~15/13x). */
        EXPECT_LT(results[1].healed, results[0].healed);
        EXPECT_MUL_EQ(-results[0].healed, Q_4_12(15.0 / 13.0), -results[1].healed);
    }
}

SINGLE_BATTLE_TEST("CustomBalanceItem Float Stone grants a 1.1x Speed boost when item balance is ON")
{
    bool32 balanceOn;
    PARAMETRIZE { balanceOn = FALSE; }
    PARAMETRIZE { balanceOn = TRUE; }

    GIVEN {
        ItemBalanceTest_SetItemsEnabled(balanceOn);
        PLAYER(SPECIES_WOBBUFFET) { Speed(100); Item(ITEM_FLOAT_STONE); }
        OPPONENT(SPECIES_WOBBUFFET) { Speed(105); }
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        if (balanceOn)
        {
            ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, player);
            ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, opponent);
        }
        else
        {
            ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, opponent);
            ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, player);
        }
    } FINALLY {
        ItemBalanceTest_Cleanup();
    }
}

SINGLE_BATTLE_TEST("CustomBalanceItem Ring Target lets attacker pierce Ghost and Flying type immunities without bypassing Levitate")
{
    bool32 balanceOn;
    enum Species defSpecies;
    enum Ability defAbility;
    enum Move move;
    bool32 shouldHit;

    PARAMETRIZE { balanceOn = FALSE; defSpecies = SPECIES_DUSKULL; defAbility = ABILITY_PRESSURE; move = MOVE_BRICK_BREAK; shouldHit = FALSE; }
    PARAMETRIZE { balanceOn = TRUE;  defSpecies = SPECIES_DUSKULL; defAbility = ABILITY_PRESSURE; move = MOVE_BRICK_BREAK; shouldHit = TRUE; }
    PARAMETRIZE { balanceOn = FALSE; defSpecies = SPECIES_PIDGEOT; defAbility = ABILITY_KEEN_EYE; move = MOVE_EARTHQUAKE;  shouldHit = FALSE; }
    PARAMETRIZE { balanceOn = TRUE;  defSpecies = SPECIES_PIDGEOT; defAbility = ABILITY_KEEN_EYE; move = MOVE_EARTHQUAKE;  shouldHit = TRUE; }
    PARAMETRIZE { balanceOn = TRUE;  defSpecies = SPECIES_KOFFING; defAbility = ABILITY_LEVITATE; move = MOVE_EARTHQUAKE;  shouldHit = FALSE; }

    GIVEN {
        ItemBalanceTest_SetItemsEnabled(balanceOn);
        PLAYER(SPECIES_WOBBUFFET) { Item(ITEM_RING_TARGET); }
        OPPONENT(defSpecies) { Ability(defAbility); }
    } WHEN {
        TURN { MOVE(player, move); }
    } SCENE {
        if (shouldHit)
        {
            ANIMATION(ANIM_TYPE_MOVE, move, player);
            HP_BAR(opponent);
        }
        else
        {
            NONE_OF {
                ANIMATION(ANIM_TYPE_MOVE, move, player);
                HP_BAR(opponent);
            }
        }
    } FINALLY {
        ItemBalanceTest_Cleanup();
    }
}

SINGLE_BATTLE_TEST("CustomBalanceItem Punching Glove (1.15x), Protective Pads (1.1x contact), and Binding Band (1.2x wrap)", s16 damage)
{
    bool32 balanceOn;
    enum Item item;
    enum Move move;

    PARAMETRIZE { balanceOn = FALSE; item = ITEM_PUNCHING_GLOVE;  move = MOVE_MEGA_PUNCH; }
    PARAMETRIZE { balanceOn = TRUE;  item = ITEM_PUNCHING_GLOVE;  move = MOVE_MEGA_PUNCH; }
    PARAMETRIZE { balanceOn = FALSE; item = ITEM_PROTECTIVE_PADS; move = MOVE_TACKLE; }
    PARAMETRIZE { balanceOn = TRUE;  item = ITEM_PROTECTIVE_PADS; move = MOVE_TACKLE; }
    PARAMETRIZE { balanceOn = FALSE; item = ITEM_PROTECTIVE_PADS; move = MOVE_SWIFT; }
    PARAMETRIZE { balanceOn = TRUE;  item = ITEM_PROTECTIVE_PADS; move = MOVE_SWIFT; }
    PARAMETRIZE { balanceOn = FALSE; item = ITEM_BINDING_BAND;    move = MOVE_WHIRLPOOL; }
    PARAMETRIZE { balanceOn = TRUE;  item = ITEM_BINDING_BAND;    move = MOVE_WHIRLPOOL; }

    GIVEN {
        ItemBalanceTest_SetItemsEnabled(balanceOn);
        PLAYER(SPECIES_WOBBUFFET) { Item(item); }
        OPPONENT(SPECIES_WOBBUFFET);
    } WHEN {
        TURN { MOVE(player, move); }
    } SCENE {
        HP_BAR(opponent, captureDamage: &results[i].damage);
    } FINALLY {
        ItemBalanceTest_Cleanup();
        EXPECT_MUL_EQ(results[0].damage, Q_4_12(1.15 / 1.10), results[1].damage);
        EXPECT_MUL_EQ(results[2].damage, Q_4_12(1.10), results[3].damage);
        EXPECT_EQ(results[4].damage, results[5].damage);
        EXPECT_MUL_EQ(results[6].damage, Q_4_12(1.20), results[7].damage);
    }
}

SINGLE_BATTLE_TEST("CustomBalanceItem Grip Claw boosts trapping move accuracy by 1.2x (Magma Storm 75 -> 90%)")
{
    bool32 balanceOn;
    PARAMETRIZE { balanceOn = FALSE; }
    PARAMETRIZE { balanceOn = TRUE; }

    PASSES_RANDOMLY(balanceOn ? 90 : 75, 100, RNG_ACCURACY);
    GIVEN {
        ItemBalanceTest_SetItemsEnabled(balanceOn);
        PLAYER(SPECIES_WOBBUFFET) { Item(ITEM_GRIP_CLAW); }
        OPPONENT(SPECIES_WOBBUFFET);
    } WHEN {
        TURN { MOVE(player, MOVE_MAGMA_STORM); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_MAGMA_STORM, player);
        HP_BAR(opponent);
    } FINALLY {
        ItemBalanceTest_Cleanup();
    }
}

SINGLE_BATTLE_TEST("CustomBalanceItem Absorb Bulb, Cell Battery, Luminous Moss, and Snowball grant +2 stages when ON")
{
    bool32 balanceOn;
    enum Item item;
    enum Move move;
    enum Stat stat;

    PARAMETRIZE { balanceOn = FALSE; item = ITEM_ABSORB_BULB;   move = MOVE_WATER_GUN;    stat = STAT_SPATK; }
    PARAMETRIZE { balanceOn = TRUE;  item = ITEM_ABSORB_BULB;   move = MOVE_WATER_GUN;    stat = STAT_SPATK; }
    PARAMETRIZE { balanceOn = FALSE; item = ITEM_CELL_BATTERY;  move = MOVE_THUNDER_SHOCK; stat = STAT_ATK; }
    PARAMETRIZE { balanceOn = TRUE;  item = ITEM_CELL_BATTERY;  move = MOVE_THUNDER_SHOCK; stat = STAT_ATK; }
    PARAMETRIZE { balanceOn = FALSE; item = ITEM_LUMINOUS_MOSS; move = MOVE_WATER_GUN;    stat = STAT_SPDEF; }
    PARAMETRIZE { balanceOn = TRUE;  item = ITEM_LUMINOUS_MOSS; move = MOVE_WATER_GUN;    stat = STAT_SPDEF; }
    PARAMETRIZE { balanceOn = FALSE; item = ITEM_SNOWBALL;      move = MOVE_POWDER_SNOW;  stat = STAT_ATK; }
    PARAMETRIZE { balanceOn = TRUE;  item = ITEM_SNOWBALL;      move = MOVE_POWDER_SNOW;  stat = STAT_ATK; }

    GIVEN {
        ItemBalanceTest_SetItemsEnabled(balanceOn);
        PLAYER(SPECIES_WOBBUFFET) { Item(item); }
        OPPONENT(SPECIES_WOBBUFFET);
    } WHEN {
        TURN { MOVE(opponent, move); }
    } SCENE {
        HP_BAR(player);
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_HELD_ITEM_EFFECT, player);
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_STATS_CHANGE, player);
    } THEN {
        EXPECT_EQ(player->statStages[stat], DEFAULT_STAT_STAGE + (balanceOn ? 2 : 1));
        EXPECT_EQ(player->item, ITEM_NONE);
        ItemBalanceTest_Cleanup();
    }
}

SINGLE_BATTLE_TEST("CustomBalanceItem Adrenaline Orb blocks Intimidate Atk drop while granting +1 Speed when ON")
{
    bool32 balanceOn;
    PARAMETRIZE { balanceOn = FALSE; }
    PARAMETRIZE { balanceOn = TRUE; }

    GIVEN {
        ItemBalanceTest_SetItemsEnabled(balanceOn);
        PLAYER(SPECIES_WOBBUFFET) { Item(ITEM_ADRENALINE_ORB); }
        OPPONENT(SPECIES_EKANS) { Ability(ABILITY_INTIMIDATE); }
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ABILITY_POPUP(opponent, ABILITY_INTIMIDATE);
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_HELD_ITEM_EFFECT, player);
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_STATS_CHANGE, player);
    } THEN {
        EXPECT_EQ(player->statStages[STAT_ATK], DEFAULT_STAT_STAGE + (balanceOn ? 0 : -1));
        EXPECT_EQ(player->statStages[STAT_SPEED], DEFAULT_STAT_STAGE + 1);
        EXPECT_EQ(player->item, ITEM_NONE);
        ItemBalanceTest_Cleanup();
    }
}

SINGLE_BATTLE_TEST("CustomBalanceItem Berserk Gene softens permanent confusion to standard 2-5 turn confusion when ON")
{
    bool32 balanceOn;
    PARAMETRIZE { balanceOn = FALSE; }
    PARAMETRIZE { balanceOn = TRUE; }

    GIVEN {
        ItemBalanceTest_SetItemsEnabled(balanceOn);
        PLAYER(SPECIES_WOBBUFFET) { Item(ITEM_BERSERK_GENE); }
        OPPONENT(SPECIES_WOBBUFFET);
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE, WITH_RNG(RNG_CONFUSION, FALSE)); }
    } SCENE {
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_STATS_CHANGE, player);
        ANIMATION(ANIM_TYPE_STATUS, B_ANIM_STATUS_CONFUSION, player);
    } THEN {
        u32 timer = player->volatiles.confusionTimer;

        EXPECT_EQ(player->statStages[STAT_ATK], DEFAULT_STAT_STAGE + 2);
        EXPECT_EQ(player->item, ITEM_NONE);
        if (balanceOn)
        {
            EXPECT_NE(timer, (u32)PERMANENT_VOLATILE);
            EXPECT_LE(timer, (u32)B_CONFUSION_TURNS);
        }
        else
        {
            EXPECT_EQ(timer, (u32)PERMANENT_VOLATILE);
        }
        ItemBalanceTest_Cleanup();
    }
}

SINGLE_BATTLE_TEST("CustomBalanceItem Deep Sea Tooth boosts Huntail physical moves by 1.3x only when ON", s16 damage)
{
    bool32 balanceOn;
    PARAMETRIZE { balanceOn = FALSE; }
    PARAMETRIZE { balanceOn = TRUE; }

    GIVEN {
        ASSUME(GetMoveCategory(MOVE_SCRATCH) == DAMAGE_CATEGORY_PHYSICAL);
        ItemBalanceTest_SetItemsEnabled(balanceOn);
        PLAYER(SPECIES_HUNTAIL) { Ability(ABILITY_SWIFT_SWIM); Attack(100); Item(ITEM_DEEP_SEA_TOOTH); Moves(MOVE_SCRATCH); }
        OPPONENT(SPECIES_WOBBUFFET) { Defense(200); }
    } WHEN {
        TURN { MOVE(player, MOVE_SCRATCH); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_SCRATCH, player);
        HP_BAR(opponent, captureDamage: &results[i].damage);
    } FINALLY {
        ItemBalanceTest_Cleanup();
        EXPECT_MUL_EQ(results[0].damage, Q_4_12(1.3), results[1].damage);
    }
}

SINGLE_BATTLE_TEST("CustomBalanceItem Deep Sea Tooth keeps Clamperl 2x SpA and ignores Huntail special or non-holders", s16 damage)
{
    enum Species species;
    enum Item item;
    enum Move move;

    PARAMETRIZE { species = SPECIES_CLAMPERL; item = ITEM_NONE;           move = MOVE_WATER_GUN; }
    PARAMETRIZE { species = SPECIES_CLAMPERL; item = ITEM_DEEP_SEA_TOOTH; move = MOVE_WATER_GUN; }
    PARAMETRIZE { species = SPECIES_HUNTAIL;  item = ITEM_NONE;           move = MOVE_WATER_GUN; }
    PARAMETRIZE { species = SPECIES_HUNTAIL;  item = ITEM_DEEP_SEA_TOOTH; move = MOVE_WATER_GUN; }
    PARAMETRIZE { species = SPECIES_GOREBYSS; item = ITEM_NONE;           move = MOVE_SCRATCH; }
    PARAMETRIZE { species = SPECIES_GOREBYSS; item = ITEM_DEEP_SEA_TOOTH; move = MOVE_SCRATCH; }

    GIVEN {
        ASSUME(GetMoveCategory(MOVE_WATER_GUN) == DAMAGE_CATEGORY_SPECIAL);
        ASSUME(GetMoveCategory(MOVE_SCRATCH) == DAMAGE_CATEGORY_PHYSICAL);
        ItemBalanceTest_SetItemsEnabled(TRUE);
        PLAYER(species) { Attack(100); SpAttack(100); Item(item); Moves(move); }
        OPPONENT(SPECIES_WOBBUFFET) { Defense(200); SpDefense(200); }
    } WHEN {
        TURN { MOVE(player, move); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, move, player);
        HP_BAR(opponent, captureDamage: &results[i].damage);
    } FINALLY {
        ItemBalanceTest_Cleanup();
        EXPECT_MUL_EQ(results[0].damage, Q_4_12(2.0), results[1].damage);
        EXPECT_EQ(results[2].damage, results[3].damage);
        EXPECT_EQ(results[4].damage, results[5].damage);
    }
}

SINGLE_BATTLE_TEST("CustomBalanceItem Deep Sea Scale boosts Gorebyss Sp. Def by 1.5x only when ON", s16 damage)
{
    bool32 balanceOn;
    PARAMETRIZE { balanceOn = FALSE; }
    PARAMETRIZE { balanceOn = TRUE; }

    GIVEN {
        ASSUME(GetMoveCategory(MOVE_DRAGON_PULSE) == DAMAGE_CATEGORY_SPECIAL);
        ASSUME(GetMoveEffect(MOVE_DRAGON_PULSE) == EFFECT_HIT);
        ItemBalanceTest_SetItemsEnabled(balanceOn);
        PLAYER(SPECIES_WOBBUFFET) { SpAttack(200); Moves(MOVE_DRAGON_PULSE); }
        OPPONENT(SPECIES_GOREBYSS) { Ability(ABILITY_SWIFT_SWIM); SpDefense(100); Item(ITEM_DEEP_SEA_SCALE); }
    } WHEN {
        TURN { MOVE(player, MOVE_DRAGON_PULSE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_DRAGON_PULSE, player);
        HP_BAR(opponent, captureDamage: &results[i].damage);
    } FINALLY {
        ItemBalanceTest_Cleanup();
        EXPECT_MUL_EQ(results[1].damage, Q_4_12(1.5), results[0].damage);
    }
}

SINGLE_BATTLE_TEST("CustomBalanceItem Deep Sea Scale keeps Clamperl 2x SpD and ignores physical, Psyshock, or non-holders", s16 damage)
{
    enum Species species;
    enum Item item;
    enum Move move;

    PARAMETRIZE { species = SPECIES_CLAMPERL; item = ITEM_NONE;           move = MOVE_DRAGON_PULSE; }
    PARAMETRIZE { species = SPECIES_CLAMPERL; item = ITEM_DEEP_SEA_SCALE; move = MOVE_DRAGON_PULSE; }
    PARAMETRIZE { species = SPECIES_GOREBYSS; item = ITEM_NONE;           move = MOVE_SCRATCH; }
    PARAMETRIZE { species = SPECIES_GOREBYSS; item = ITEM_DEEP_SEA_SCALE; move = MOVE_SCRATCH; }
    PARAMETRIZE { species = SPECIES_GOREBYSS; item = ITEM_NONE;           move = MOVE_PSYSHOCK; }
    PARAMETRIZE { species = SPECIES_GOREBYSS; item = ITEM_DEEP_SEA_SCALE; move = MOVE_PSYSHOCK; }
    PARAMETRIZE { species = SPECIES_HUNTAIL;  item = ITEM_NONE;           move = MOVE_DRAGON_PULSE; }
    PARAMETRIZE { species = SPECIES_HUNTAIL;  item = ITEM_DEEP_SEA_SCALE; move = MOVE_DRAGON_PULSE; }

    GIVEN {
        ASSUME(GetMoveCategory(MOVE_DRAGON_PULSE) == DAMAGE_CATEGORY_SPECIAL);
        ASSUME(GetMoveEffect(MOVE_DRAGON_PULSE) == EFFECT_HIT);
        ASSUME(GetMoveCategory(MOVE_SCRATCH) == DAMAGE_CATEGORY_PHYSICAL);
        ASSUME(GetMoveEffect(MOVE_PSYSHOCK) == EFFECT_PSYSHOCK);
        ItemBalanceTest_SetItemsEnabled(TRUE);
        PLAYER(SPECIES_WOBBUFFET) { Attack(100); SpAttack(200); Moves(move); }
        OPPONENT(species) { Defense(200); SpDefense(100); Item(item); }
    } WHEN {
        TURN { MOVE(player, move); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, move, player);
        HP_BAR(opponent, captureDamage: &results[i].damage);
    } FINALLY {
        ItemBalanceTest_Cleanup();
        EXPECT_EQ(results[2].damage, results[3].damage);
        EXPECT_EQ(results[4].damage, results[5].damage);
        EXPECT_EQ(results[6].damage, results[7].damage);
        EXPECT_MUL_EQ(results[1].damage, Q_4_12(2.0), results[0].damage);
    }
}

SINGLE_BATTLE_TEST("CustomBalanceItem Light Ball boosts regular Pikachu but excludes Partner Pikachu and Cap Pikachu when ON", s16 damage)
{
    enum Species species;
    enum Item item;
    bool32 balanceItems;

    PARAMETRIZE { species = SPECIES_PIKACHU;          item = ITEM_NONE;       balanceItems = TRUE; }
    PARAMETRIZE { species = SPECIES_PIKACHU;          item = ITEM_LIGHT_BALL; balanceItems = TRUE; }
    PARAMETRIZE { species = SPECIES_PIKACHU_STARTER;  item = ITEM_NONE;       balanceItems = TRUE; }
    PARAMETRIZE { species = SPECIES_PIKACHU_STARTER;  item = ITEM_LIGHT_BALL; balanceItems = TRUE; }
    PARAMETRIZE { species = SPECIES_PIKACHU_ORIGINAL; item = ITEM_NONE;       balanceItems = TRUE; }
    PARAMETRIZE { species = SPECIES_PIKACHU_ORIGINAL; item = ITEM_LIGHT_BALL; balanceItems = TRUE; }
    PARAMETRIZE { species = SPECIES_PIKACHU_ORIGINAL; item = ITEM_NONE;       balanceItems = FALSE; }
    PARAMETRIZE { species = SPECIES_PIKACHU_ORIGINAL; item = ITEM_LIGHT_BALL; balanceItems = FALSE; }

    GIVEN {
        ItemBalanceTest_SetItemsEnabled(balanceItems);
        PLAYER(species) { Item(item); Moves(MOVE_THUNDERSHOCK); }
        OPPONENT(SPECIES_WOBBUFFET) { MaxHP(400); HP(400); }
    } WHEN {
        TURN { MOVE(player, MOVE_THUNDERSHOCK); }
    } SCENE {
        HP_BAR(opponent, captureDamage: &results[i].damage);
    } FINALLY {
        ItemBalanceTest_Cleanup();
        EXPECT_MUL_EQ(results[0].damage, Q_4_12(2.0), results[1].damage);
        EXPECT_EQ(results[2].damage, results[3].damage);
        EXPECT_EQ(results[4].damage, results[5].damage);
        EXPECT_MUL_EQ(results[6].damage, Q_4_12(2.0), results[7].damage);
    }
}

#endif // CUSTOM_BALANCE

#include "global.h"
#include "test/battle.h"
#include "battle_util.h"
#include "custom/legend_plate.h"

SINGLE_BATTLE_TEST("Legend Plate Judgment selects 4x Fighting against Tyranitar and transforms Arceus")
{
    GIVEN {
        PLAYER(SPECIES_ARCEUS_NORMAL) { Item(ITEM_LEGEND_PLATE); }
        OPPONENT(SPECIES_TYRANITAR);
    } WHEN {
        TURN { MOVE(player, MOVE_JUDGMENT); }
    } SCENE {
        MESSAGE("Arceus used Judgment!");
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_FORM_CHANGE, player);
        MESSAGE("Arceus transformed into the Fighting type!");
        ANIMATION(ANIM_TYPE_MOVE, MOVE_JUDGMENT, player);
        EFFECTIVENESS_SE(opponent, SE_SUPER_EFFECTIVE);
        HP_BAR(opponent);
    } THEN {
        EXPECT_EQ(player->species, SPECIES_ARCEUS_FIGHTING);
        EXPECT_EQ(player->types[0], TYPE_FIGHTING);
        EXPECT_EQ(player->types[1], TYPE_FIGHTING);
    }
}

SINGLE_BATTLE_TEST("Legend Plate Judgment breaks ties by resistance to target primary type (Palkia -> Dragon, Giratina -> Dark)")
{
    enum Species oppSpecies;
    enum Species expectedForm;
    enum Type expectedType;

    PARAMETRIZE { oppSpecies = SPECIES_PALKIA;   expectedForm = SPECIES_ARCEUS_DRAGON; expectedType = TYPE_DRAGON; }
    PARAMETRIZE { oppSpecies = SPECIES_GIRATINA; expectedForm = SPECIES_ARCEUS_DARK;   expectedType = TYPE_DARK; }

    GIVEN {
        PLAYER(SPECIES_ARCEUS_NORMAL) { Item(ITEM_LEGEND_PLATE); }
        OPPONENT(oppSpecies);
    } WHEN {
        TURN { MOVE(player, MOVE_JUDGMENT); }
    } SCENE {
        MESSAGE("Arceus used Judgment!");
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_FORM_CHANGE, player);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_JUDGMENT, player);
        EFFECTIVENESS_SE(opponent, SE_SUPER_EFFECTIVE);
        HP_BAR(opponent);
    } THEN {
        EXPECT_EQ(player->species, expectedForm);
        EXPECT_EQ(player->types[0], expectedType);
    }
}

SINGLE_BATTLE_TEST("Legend Plate Judgment breaks remaining ties by resistance to target secondary type (Togekiss -> Steel)")
{
    GIVEN {
        // Togekiss (Fairy/Flying): weaknesses are Poison, Rock, Steel, Electric, Ice.
        // Primary type Fairy is resisted by Poison and Steel; secondary type Flying is resisted by Steel only.
        PLAYER(SPECIES_ARCEUS_NORMAL) { Item(ITEM_LEGEND_PLATE); }
        OPPONENT(SPECIES_TOGEKISS);
    } WHEN {
        TURN { MOVE(player, MOVE_JUDGMENT); }
    } SCENE {
        MESSAGE("Arceus used Judgment!");
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_FORM_CHANGE, player);
        MESSAGE("Arceus transformed into the Steel type!");
        ANIMATION(ANIM_TYPE_MOVE, MOVE_JUDGMENT, player);
        EFFECTIVENESS_SE(opponent, SE_SUPER_EFFECTIVE);
        HP_BAR(opponent);
    } THEN {
        EXPECT_EQ(player->species, SPECIES_ARCEUS_STEEL);
        EXPECT_EQ(player->types[0], TYPE_STEEL);
    }
}

SINGLE_BATTLE_TEST("Legend Plate Judgment chooses randomly when multiple types tie on offense and defense (Flareon -> Water or Rock)")
{
    // Flareon (Fire): weaknesses Water/Ground/Rock; Fire-resisting ties are Water and Rock.
    PASSES_RANDOMLY(1, 2, RNG_NONE);
    GIVEN {
        PLAYER(SPECIES_ARCEUS_NORMAL) { Item(ITEM_LEGEND_PLATE); }
        OPPONENT(SPECIES_FLAREON);
    } WHEN {
        TURN { MOVE(player, MOVE_JUDGMENT); }
    } SCENE {
        MESSAGE("Arceus used Judgment!");
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_FORM_CHANGE, player);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_JUDGMENT, player);
        EFFECTIVENESS_SE(opponent, SE_SUPER_EFFECTIVE);
        HP_BAR(opponent);
    } THEN {
        EXPECT(player->types[0] == TYPE_WATER || player->types[0] == TYPE_ROCK);
        EXPECT_EQ(player->types[0], TYPE_WATER);
    }
}

SINGLE_BATTLE_TEST("Legend Plate Judgment deals identical STAB 1.5x + Plate 1.2x damage as a standard type Plate", s16 damage)
{
    enum Species arceusSpecies;
    enum Item heldItem;

    PARAMETRIZE { arceusSpecies = SPECIES_ARCEUS_FIGHTING; heldItem = ITEM_FIST_PLATE; }
    PARAMETRIZE { arceusSpecies = SPECIES_ARCEUS_NORMAL;   heldItem = ITEM_LEGEND_PLATE; }

    GIVEN {
        PLAYER(arceusSpecies) { Item(heldItem); }
        OPPONENT(SPECIES_BLISSEY) { HP(700); MaxHP(700); }
    } WHEN {
        TURN { MOVE(player, MOVE_JUDGMENT); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_JUDGMENT, player);
        HP_BAR(opponent, captureDamage: &results[i].damage);
    } FINALLY {
        EXPECT_EQ(results[0].damage, results[1].damage);
    }
}

SINGLE_BATTLE_TEST("Legend Plate applies 1.2x Plate boost to other moves matching Arceus's transformed type", s16 damage)
{
    enum Item heldItem;

    PARAMETRIZE { heldItem = ITEM_NONE; }
    PARAMETRIZE { heldItem = ITEM_LEGEND_PLATE; }

    GIVEN {
        PLAYER(SPECIES_ARCEUS_NORMAL) { Item(heldItem); }
        OPPONENT(SPECIES_BLISSEY) { HP(700); MaxHP(700); }
    } WHEN {
        TURN { MOVE(player, MOVE_HYPER_VOICE, WITH_RNG(RNG_DAMAGE_MODIFIER, 0)); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_HYPER_VOICE, player);
        HP_BAR(opponent, captureDamage: &results[i].damage);
    } FINALLY {
        EXPECT_MUL_EQ(results[0].damage, UQ_4_12(1.2), results[1].damage);
    }
}

SINGLE_BATTLE_TEST("Legend Plate boosts subsequent matching-type moves after transforming in battle", s16 damage)
{
    enum Species startSpecies;
    enum Item heldItem;

    PARAMETRIZE { startSpecies = SPECIES_ARCEUS_FIGHTING; heldItem = ITEM_NONE; }
    PARAMETRIZE { startSpecies = SPECIES_ARCEUS_NORMAL;   heldItem = ITEM_LEGEND_PLATE; }

    GIVEN {
        PLAYER(startSpecies) { Item(heldItem); }
        OPPONENT(SPECIES_BLISSEY) { HP(700); MaxHP(700); }
    } WHEN {
        TURN { MOVE(player, MOVE_JUDGMENT, WITH_RNG(RNG_DAMAGE_MODIFIER, 0)); }
        TURN { MOVE(player, MOVE_AURA_SPHERE, WITH_RNG(RNG_DAMAGE_MODIFIER, 0)); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_JUDGMENT, player);
        HP_BAR(opponent);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_AURA_SPHERE, player);
        HP_BAR(opponent, captureDamage: &results[i].damage);
    } FINALLY {
        EXPECT_MUL_EQ(results[0].damage, UQ_4_12(1.2), results[1].damage);
    }
}

SINGLE_BATTLE_TEST("Legend Plate hits Levitate on the first Judgment, then avoids Ground on subsequent turns and after opponent switches back")
{
    GIVEN {
        PLAYER(SPECIES_ARCEUS_NORMAL) { Item(ITEM_LEGEND_PLATE); }
        OPPONENT(SPECIES_EELEKTROSS) { Ability(ABILITY_LEVITATE); }
        OPPONENT(SPECIES_WOBBUFFET);
    } WHEN {
        TURN { MOVE(player, MOVE_JUDGMENT); }
        TURN { SWITCH(opponent, 1); MOVE(player, MOVE_RECOVER); }
        TURN { SWITCH(opponent, 0); MOVE(player, MOVE_RECOVER); }
        TURN { MOVE(player, MOVE_JUDGMENT); }
    } SCENE {
        // Turn 1: Unaware of Levitate -> picks Ground -> negated by Levitate.
        MESSAGE("Arceus used Judgment!");
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_FORM_CHANGE, player);
        MESSAGE("Arceus transformed into the Ground type!");
        ABILITY_POPUP(opponent, ABILITY_LEVITATE);
        NONE_OF { HP_BAR(opponent); }
        // Turn 2-3: Opponent switches out and back in; Arceus remembers Ground immunity.
        MESSAGE("2 sent out Wobbuffet!");
        MESSAGE("2 sent out Eelektross!");
        // Turn 4: Picks an Electric-resisting non-Ground type (Grass, Electric, or Dragon) and deals damage.
        MESSAGE("Arceus used Judgment!");
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_FORM_CHANGE, player);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_JUDGMENT, player);
        HP_BAR(opponent);
    } THEN {
        EXPECT_NE(player->types[0], TYPE_GROUND);
        EXPECT(player->types[0] == TYPE_GRASS || player->types[0] == TYPE_ELECTRIC || player->types[0] == TYPE_DRAGON);
    }
}

SINGLE_BATTLE_TEST("Legend Plate hits Flash Fire on the first Judgment, then avoids Fire on the next turn")
{
    GIVEN {
        PLAYER(SPECIES_ARCEUS_NORMAL) { Item(ITEM_LEGEND_PLATE); }
        OPPONENT(SPECIES_SCIZOR) { Ability(ABILITY_FLASH_FIRE); }
    } WHEN {
        TURN { MOVE(player, MOVE_JUDGMENT); }
        TURN { MOVE(player, MOVE_JUDGMENT); }
    } SCENE {
        // Turn 1: Picks 4x Fire -> absorbed by Flash Fire.
        MESSAGE("Arceus used Judgment!");
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_FORM_CHANGE, player);
        MESSAGE("Arceus transformed into the Fire type!");
        ABILITY_POPUP(opponent, ABILITY_FLASH_FIRE);
        NONE_OF { HP_BAR(opponent); }
        // Turn 2: Remembers Fire immunity -> avoids Fire and deals damage.
        MESSAGE("Arceus used Judgment!");
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_FORM_CHANGE, player);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_JUDGMENT, player);
        HP_BAR(opponent);
    } THEN {
        EXPECT_NE(player->types[0], TYPE_FIRE);
    }
}

SINGLE_BATTLE_TEST("Legend Plate respects target type changes from Soak")
{
    GIVEN {
        PLAYER(SPECIES_ARCEUS_NORMAL) { Item(ITEM_LEGEND_PLATE); }
        OPPONENT(SPECIES_TYRANITAR);
    } WHEN {
        TURN { MOVE(player, MOVE_SOAK); }
        TURN { MOVE(player, MOVE_JUDGMENT); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_SOAK, player);
        MESSAGE("Arceus used Judgment!");
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_FORM_CHANGE, player);
        MESSAGE("Arceus transformed into the Grass type!");
        ANIMATION(ANIM_TYPE_MOVE, MOVE_JUDGMENT, player);
        EFFECTIVENESS_SE(opponent, SE_SUPER_EFFECTIVE);
        HP_BAR(opponent);
    } THEN {
        EXPECT_EQ(player->species, SPECIES_ARCEUS_GRASS);
        EXPECT_EQ(player->types[0], TYPE_GRASS);
    }
}

SINGLE_BATTLE_TEST("Legend Plate respects opponent Terastallization and does not overwrite Arceus's own Tera type")
{
    GIVEN {
        PLAYER(SPECIES_ARCEUS_NORMAL) { Item(ITEM_LEGEND_PLATE); TeraType(TYPE_GHOST); }
        OPPONENT(SPECIES_TYRANITAR) { TeraType(TYPE_WATER); }
    } WHEN {
        TURN { MOVE(player, MOVE_JUDGMENT, gimmick: GIMMICK_TERA); MOVE(opponent, MOVE_CELEBRATE, gimmick: GIMMICK_TERA); }
    } SCENE {
        // Opponent Terastallized to Water -> Judgment becomes Grass (super-effective against Water).
        // Arceus is Terastallized to Ghost -> species & defensive type stay Ghost/Normal form (no form change animation).
        MESSAGE("Arceus used Judgment!");
        NONE_OF { ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_FORM_CHANGE, player); }
        ANIMATION(ANIM_TYPE_MOVE, MOVE_JUDGMENT, player);
        EFFECTIVENESS_SE(opponent, SE_SUPER_EFFECTIVE);
        HP_BAR(opponent);
    } THEN {
        EXPECT_EQ(player->species, SPECIES_ARCEUS_NORMAL);
        EXPECT_EQ(GetBattlerTeraType(B_BATTLER_0), TYPE_GHOST);
    }
}

DOUBLE_BATTLE_TEST("Legend Plate targets the selected opponent and respects Follow Me redirection in Doubles")
{
    GIVEN {
        PLAYER(SPECIES_ARCEUS_NORMAL) { Item(ITEM_LEGEND_PLATE); }
        PLAYER(SPECIES_WOBBUFFET);
        OPPONENT(SPECIES_TYRANITAR);
        OPPONENT(SPECIES_TOGEKISS);
    } WHEN {
        TURN { MOVE(opponentRight, MOVE_FOLLOW_ME); MOVE(playerLeft, MOVE_JUDGMENT, target: opponentLeft); }
        TURN { MOVE(playerLeft, MOVE_JUDGMENT, target: opponentLeft); }
    } SCENE {
        // Turn 1: Redirected by Follow Me to Togekiss -> becomes Steel.
        ANIMATION(ANIM_TYPE_MOVE, MOVE_FOLLOW_ME, opponentRight);
        MESSAGE("Arceus used Judgment!");
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_FORM_CHANGE, playerLeft);
        MESSAGE("Arceus transformed into the Steel type!");
        ANIMATION(ANIM_TYPE_MOVE, MOVE_JUDGMENT, playerLeft);
        EFFECTIVENESS_SE(opponentRight, SE_SUPER_EFFECTIVE);
        HP_BAR(opponentRight);
        // Turn 2: Targets Tyranitar directly -> becomes Fighting.
        MESSAGE("Arceus used Judgment!");
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_FORM_CHANGE, playerLeft);
        MESSAGE("Arceus transformed into the Fighting type!");
        ANIMATION(ANIM_TYPE_MOVE, MOVE_JUDGMENT, playerLeft);
        EFFECTIVENESS_SE(opponentLeft, SE_SUPER_EFFECTIVE);
        HP_BAR(opponentLeft);
    } THEN {
        EXPECT_EQ(playerLeft->species, SPECIES_ARCEUS_FIGHTING);
    }
}

DOUBLE_BATTLE_TEST("Legend Plate Electric Judgment is redirected by Lightning Rod in Doubles")
{
    GIVEN {
        PLAYER(SPECIES_ARCEUS_NORMAL) { Item(ITEM_LEGEND_PLATE); }
        PLAYER(SPECIES_WOBBUFFET);
        OPPONENT(SPECIES_GYARADOS);
        OPPONENT(SPECIES_RAICHU) { Ability(ABILITY_LIGHTNING_ROD); }
    } WHEN {
        TURN { MOVE(playerLeft, MOVE_JUDGMENT, target: opponentLeft); }
    } SCENE {
        // Targets Gyarados -> selects 4x Electric -> Lightning Rod redirects to Raichu and absorbs it.
        MESSAGE("Arceus used Judgment!");
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_FORM_CHANGE, playerLeft);
        MESSAGE("Arceus transformed into the Electric type!");
        ABILITY_POPUP(opponentRight, ABILITY_LIGHTNING_ROD);
        NONE_OF { HP_BAR(opponentLeft); HP_BAR(opponentRight); }
    } THEN {
        EXPECT_EQ(playerLeft->species, SPECIES_ARCEUS_ELECTRIC);
        EXPECT_NE(GetBattlerPartyState(B_BATTLER_3)->judgmentImmuneTypeMask & (1u << TYPE_ELECTRIC), 0u);
    }
}

SINGLE_BATTLE_TEST("Legend Plate cannot be removed by Knock Off or swapped by Trick on Arceus")
{
    GIVEN {
        PLAYER(SPECIES_ARCEUS_NORMAL) { Item(ITEM_LEGEND_PLATE); }
        OPPONENT(SPECIES_WOBBUFFET) { Item(ITEM_POTION); }
    } WHEN {
        TURN { MOVE(opponent, MOVE_KNOCK_OFF); }
        TURN { MOVE(opponent, MOVE_TRICK); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_KNOCK_OFF, opponent);
        NONE_OF { MESSAGE("The opposing Wobbuffet knocked off Arceus's Legend Plate!"); }
        MESSAGE("The opposing Wobbuffet used Trick!");
        MESSAGE("But it failed!");
    } THEN {
        EXPECT_EQ(player->item, ITEM_LEGEND_PLATE);
    }
}

SINGLE_BATTLE_TEST("Legend Plate does not activate for non-Arceus Pokemon or under Embargo")
{
    GIVEN {
        PLAYER(SPECIES_WOBBUFFET) { Item(ITEM_LEGEND_PLATE); }
        OPPONENT(SPECIES_TYRANITAR);
    } WHEN {
        TURN { MOVE(player, MOVE_JUDGMENT); }
    } SCENE {
        MESSAGE("Wobbuffet used Judgment!");
        NONE_OF { ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_FORM_CHANGE, player); }
        ANIMATION(ANIM_TYPE_MOVE, MOVE_JUDGMENT, player);
        EFFECTIVENESS_SE(opponent, SE_NOT_EFFECTIVE);
        HP_BAR(opponent);
    } THEN {
        EXPECT_EQ(player->species, SPECIES_WOBBUFFET);
    }
}

SINGLE_BATTLE_TEST("Embargo disables Legend Plate type selection and form change")
{
    GIVEN {
        PLAYER(SPECIES_ARCEUS_NORMAL) { Item(ITEM_LEGEND_PLATE); }
        OPPONENT(SPECIES_TYRANITAR);
    } WHEN {
        TURN { MOVE(opponent, MOVE_EMBARGO); MOVE(player, MOVE_JUDGMENT); }
    } SCENE {
        MESSAGE("The opposing Tyranitar used Embargo!");
        MESSAGE("Arceus used Judgment!");
        NONE_OF { ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_FORM_CHANGE, player); }
        ANIMATION(ANIM_TYPE_MOVE, MOVE_JUDGMENT, player);
        EFFECTIVENESS_SE(opponent, SE_NOT_EFFECTIVE);
        HP_BAR(opponent);
    } THEN {
        EXPECT_EQ(player->species, SPECIES_ARCEUS_NORMAL);
    }
}

SINGLE_BATTLE_TEST("Legend Plate Arceus reverts to Normal form at end of battle while standard Plate Arceus keeps its form")
{
    GIVEN {
        PLAYER(SPECIES_ARCEUS_NORMAL) { Item(ITEM_LEGEND_PLATE); }
        PLAYER(SPECIES_ARCEUS_FAIRY) { Item(ITEM_PIXIE_PLATE); }
        OPPONENT(SPECIES_TYRANITAR);
    } WHEN {
        TURN { MOVE(player, MOVE_JUDGMENT); }
    } SCENE {
        MESSAGE("Arceus used Judgment!");
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_FORM_CHANGE, player);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_JUDGMENT, player);
        HP_BAR(opponent);
    } THEN {
        // In-battle BattlerMon stayed Fighting; battle end already ran TryRevertPartyMonFormChange on gParties.
        EXPECT_EQ(player->species, SPECIES_ARCEUS_FIGHTING);
        EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_SPECIES), SPECIES_ARCEUS_NORMAL);
        EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][1], MON_DATA_SPECIES), SPECIES_ARCEUS_FAIRY);
    }
}

SINGLE_BATTLE_TEST("Legend Plate respects Inverse Battle type matchups")
{
    GIVEN {
        FLAG_SET(B_FLAG_INVERSE_BATTLE);
        PLAYER(SPECIES_ARCEUS_NORMAL) { Item(ITEM_LEGEND_PLATE); }
        OPPONENT(SPECIES_BLISSEY);
    } WHEN {
        TURN { MOVE(player, MOVE_JUDGMENT); }
    } SCENE {
        // In Inverse Battle, Ghost is the only type super-effective against mono-Normal Blissey.
        MESSAGE("Arceus used Judgment!");
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_FORM_CHANGE, player);
        MESSAGE("Arceus transformed into the Ghost type!");
        ANIMATION(ANIM_TYPE_MOVE, MOVE_JUDGMENT, player);
        EFFECTIVENESS_SE(opponent, SE_SUPER_EFFECTIVE);
        HP_BAR(opponent);
    } THEN {
        EXPECT_EQ(player->species, SPECIES_ARCEUS_GHOST);
        EXPECT_EQ(player->types[0], TYPE_GHOST);
    }
}

AI_SINGLE_BATTLE_TEST("AI scores Legend Plate Judgment as super-effective with STAB against Tyranitar")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT);
        PLAYER(SPECIES_TYRANITAR);
        OPPONENT(SPECIES_ARCEUS_NORMAL) { Item(ITEM_LEGEND_PLATE); Moves(MOVE_JUDGMENT, MOVE_TACKLE); }
    } WHEN {
        TURN { EXPECT_MOVE(opponent, MOVE_JUDGMENT); }
    } SCENE {
        MESSAGE("The opposing Arceus used Judgment!");
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_FORM_CHANGE, opponent);
        MESSAGE("The opposing Arceus transformed into the Fighting type!");
        ANIMATION(ANIM_TYPE_MOVE, MOVE_JUDGMENT, opponent);
        EFFECTIVENESS_SE(player, SE_SUPER_EFFECTIVE);
        HP_BAR(player);
    } THEN {
        EXPECT_EQ(opponent->species, SPECIES_ARCEUS_FIGHTING);
    }
}

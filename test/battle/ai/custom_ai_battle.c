#include "global.h"
#include "test/battle.h"
#include "battle_ai_util.h"

AI_DOUBLE_BATTLE_TEST("CustomAiBattle: Doubles smart Tera holds Tera on Turn 1 for a passive support mon")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT | AI_FLAG_SMART_TERA);
        PLAYER(SPECIES_WOBBUFFET) { HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        PLAYER(SPECIES_WOBBUFFET) { HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_WHIMSICOTT) { Speed(100); Moves(MOVE_TAILWIND, MOVE_HELPING_HAND, MOVE_PROTECT, MOVE_MOONBLAST); TeraType(TYPE_GHOST); }
        OPPONENT(SPECIES_RILLABOOM) { Speed(80); Moves(MOVE_WOOD_HAMMER, MOVE_SCRATCH); TeraType(TYPE_FIRE); }
    } WHEN {
        TURN {
            MOVE(playerLeft, MOVE_CELEBRATE);
            MOVE(playerRight, MOVE_CELEBRATE);
        }
    } SCENE {
        NOT MESSAGE("The opposing Whimsicott terastallized into the Ghost type!");
    }
}

AI_DOUBLE_BATTLE_TEST("CustomAiBattle: Doubles smart Tera activates when it unlocks a KO")
{
    GIVEN {
        ASSUME(GetMovePower(MOVE_SEED_BOMB) == 80);
        ASSUME(GetMovePower(MOVE_AQUA_TAIL) == 90);
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT | AI_FLAG_SMART_TERA);
        PLAYER(SPECIES_WOBBUFFET) { HP(47); Speed(100); Moves(MOVE_CELEBRATE); }
        PLAYER(SPECIES_WOBBUFFET) { HP(400); Speed(100); Moves(MOVE_CELEBRATE); }
        PLAYER(SPECIES_WOBBUFFET) { Speed(100); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_WOBBUFFET) { Speed(1); Moves(MOVE_AQUA_TAIL, MOVE_SEED_BOMB); TeraType(TYPE_GRASS); }
        OPPONENT(SPECIES_WOBBUFFET) { Speed(1); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_WOBBUFFET) { HP(1); Speed(100); TeraType(TYPE_FIRE); }
    } WHEN {
        TURN {
            EXPECT_MOVE(opponentLeft, MOVE_SEED_BOMB, target: playerLeft, gimmick: GIMMICK_TERA);
            SEND_OUT(playerLeft, 2);
        }
    } SCENE {
        MESSAGE("The opposing Wobbuffet terastallized into the Grass type!");
        MESSAGE("Wobbuffet fainted!");
    }
}

AI_DOUBLE_BATTLE_TEST("CustomAiBattle: Doubles smart Tera conserves Tera when neither KO nor survival flip applies")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT | AI_FLAG_SMART_TERA);
        PLAYER(SPECIES_WOBBUFFET) { HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        PLAYER(SPECIES_WOBBUFFET) { HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_WOBBUFFET) { HP(400); Speed(100); Moves(MOVE_SCRATCH, MOVE_TACKLE); TeraType(TYPE_GRASS); }
        OPPONENT(SPECIES_WOBBUFFET) { HP(400); Speed(100); Moves(MOVE_SCRATCH, MOVE_TACKLE); TeraType(TYPE_FIRE); }
    } WHEN {
        TURN {
            MOVE(playerLeft, MOVE_CELEBRATE);
            MOVE(playerRight, MOVE_CELEBRATE);
        }
    } SCENE {
        NOT MESSAGE("The opposing Wobbuffet terastallized into the Grass type!");
    }
}

AI_DOUBLE_BATTLE_TEST("CustomAiBattle: single-target Ice Shard triggers ally Weakness Policy")
{
    GIVEN {
        ASSUME(GetItemHoldEffect(ITEM_WEAKNESS_POLICY) == HOLD_EFFECT_WEAKNESS_POLICY);
        ASSUME(GetMoveType(MOVE_ICE_SHARD) == TYPE_ICE);
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT);
        PLAYER(SPECIES_WOBBUFFET) { Level(100); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        PLAYER(SPECIES_WOBBUFFET) { Level(100); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_SNEASEL) { Level(1); Attack(5); Speed(200); Moves(MOVE_ICE_SHARD, MOVE_SCRATCH); }
        OPPONENT(SPECIES_RHYPERIOR) { Level(100); HP(400); Defense(300); Speed(50); Ability(ABILITY_SOLID_ROCK); Item(ITEM_WEAKNESS_POLICY); Moves(MOVE_EARTHQUAKE); }
    } WHEN {
        TURN {
            EXPECT_MOVE(opponentLeft, MOVE_ICE_SHARD, target: opponentRight);
        }
    }
}

AI_DOUBLE_BATTLE_TEST("CustomAiBattle: single-target Aqua Jet triggers ally Steam Engine")
{
    GIVEN {
        ASSUME(GetMoveType(MOVE_AQUA_JET) == TYPE_WATER);
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT);
        PLAYER(SPECIES_WOBBUFFET) { Level(100); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        PLAYER(SPECIES_WOBBUFFET) { Level(100); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_FLOATZEL) { Level(1); Attack(5); Speed(200); Moves(MOVE_AQUA_JET, MOVE_WATER_GUN); }
        OPPONENT(SPECIES_COALOSSAL) { Level(100); HP(400); Defense(300); Speed(50); Ability(ABILITY_STEAM_ENGINE); Moves(MOVE_FLAMETHROWER); }
    } WHEN {
        TURN {
            EXPECT_MOVE(opponentLeft, MOVE_AQUA_JET, target: opponentRight);
        }
    }
}

AI_DOUBLE_BATTLE_TEST("CustomAiBattle: Beat Up targets ally with Stamina")
{
    GIVEN {
        ASSUME(GetMoveEffect(MOVE_BEAT_UP) == EFFECT_BEAT_UP);
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT);
        PLAYER(SPECIES_WOBBUFFET) { Level(100); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        PLAYER(SPECIES_WOBBUFFET) { Level(100); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_WEAVILE) { Level(10); Attack(10); Speed(200); Moves(MOVE_BEAT_UP, MOVE_SCRATCH); }
        OPPONENT(SPECIES_MUDSDALE) { Level(100); HP(400); Defense(300); Speed(50); Ability(ABILITY_STAMINA); Moves(MOVE_BODY_PRESS); }
    } WHEN {
        TURN {
            EXPECT_MOVE(opponentLeft, MOVE_BEAT_UP, target: opponentRight);
        }
    }
}

AI_DOUBLE_BATTLE_TEST("CustomAiBattle: Simple Beam targets setup sweeper ally")
{
    GIVEN {
        ASSUME(GetMoveEffect(MOVE_SIMPLE_BEAM) == EFFECT_OVERWRITE_ABILITY);
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT);
        PLAYER(SPECIES_WOBBUFFET) { Level(100); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        PLAYER(SPECIES_WOBBUFFET) { Level(100); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_AUDINO) { Level(50); Speed(150); Moves(MOVE_SIMPLE_BEAM, MOVE_POUND); }
        OPPONENT(SPECIES_ESPEON) { Level(50); Speed(100); Ability(ABILITY_SYNCHRONIZE); Moves(MOVE_CALM_MIND, MOVE_STORED_POWER); }
    } WHEN {
        TURN {
            EXPECT_MOVE(opponentLeft, MOVE_SIMPLE_BEAM, target: opponentRight);
        }
    }
}

AI_DOUBLE_BATTLE_TEST("CustomAiBattle: Simple Beam does not overwrite ally Huge Power")
{
    GIVEN {
        ASSUME(GetMoveEffect(MOVE_SIMPLE_BEAM) == EFFECT_OVERWRITE_ABILITY);
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT);
        PLAYER(SPECIES_WOBBUFFET) { Level(100); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        PLAYER(SPECIES_WOBBUFFET) { Level(100); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_AUDINO) { Level(50); Speed(150); Moves(MOVE_SIMPLE_BEAM, MOVE_POUND); }
        OPPONENT(SPECIES_AZUMARILL) { Level(50); Speed(100); Ability(ABILITY_HUGE_POWER); Moves(MOVE_BELLY_DRUM, MOVE_AQUA_JET); }
    } WHEN {
        TURN {
            SCORE_LT_VAL(opponentLeft, MOVE_SIMPLE_BEAM, AI_SCORE_DEFAULT, target: opponentRight);
        }
    }
}

AI_DOUBLE_BATTLE_TEST("CustomAiBattle: AI switches in Commander Tatsugiri next to Dondozo")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT | AI_FLAG_SMART_SWITCHING | AI_FLAG_SMART_MON_CHOICES);
        PLAYER(SPECIES_WOBBUFFET) { Level(100); Moves(MOVE_SEISMIC_TOSS); }
        PLAYER(SPECIES_WOBBUFFET) { Level(100); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_DONDOZO) { Level(50); Moves(MOVE_WATER_GUN); }
        OPPONENT(SPECIES_ZIGZAGOON) { Level(50); HP(1); Moves(MOVE_SCRATCH); }
        OPPONENT(SPECIES_SNORLAX) { Level(100); Moves(MOVE_BODY_SLAM); }
        OPPONENT(SPECIES_TATSUGIRI) { Level(50); Ability(ABILITY_COMMANDER); Moves(MOVE_WATER_GUN); }
    } WHEN {
        TURN {
            MOVE(playerLeft, MOVE_SEISMIC_TOSS, target: opponentRight);
            MOVE(playerRight, MOVE_CELEBRATE);
            EXPECT_SEND_OUT(opponentRight, 3);
        }
    } SCENE {
        MESSAGE(AI_TRAINER_NAME " sent out Tatsugiri!");
    }
}

AI_DOUBLE_BATTLE_TEST("CustomAiBattle: AI deterministically switches out on final Perish Song turn when foe is trapped")
{
    PASSES_RANDOMLY(100, 100, RNG_AI_SWITCH_PERISH_SONG);
    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT);
        PLAYER(SPECIES_CLEFABLE) { Level(100); HP(400); Moves(MOVE_PERISH_SONG, MOVE_CELEBRATE); }
        PLAYER(SPECIES_SNORLAX) { Level(100); HP(400); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_WOBBUFFET) { Level(100); HP(400); Ability(ABILITY_SHADOW_TAG); Moves(MOVE_SCRATCH); }
        OPPONENT(SPECIES_EXPLOUD) { Level(100); HP(400); Ability(ABILITY_SOUNDPROOF); Moves(MOVE_SCRATCH); }
        OPPONENT(SPECIES_CROBAT) { Level(100); HP(400); Moves(MOVE_SCRATCH); }
    } WHEN {
        TURN { MOVE(playerLeft, MOVE_PERISH_SONG); MOVE(playerRight, MOVE_CELEBRATE); }
        TURN { MOVE(playerLeft, MOVE_CELEBRATE); MOVE(playerRight, MOVE_CELEBRATE); }
        TURN { MOVE(playerLeft, MOVE_CELEBRATE); MOVE(playerRight, MOVE_CELEBRATE); }
        TURN {
            MOVE(playerLeft, MOVE_CELEBRATE);
            MOVE(playerRight, MOVE_CELEBRATE);
            EXPECT_SWITCH(opponentLeft, 2);
        }
    } SCENE {
        MESSAGE(AI_TRAINER_NAME " sent out Crobat!");
    }
}

AI_DOUBLE_BATTLE_TEST("CustomAiBattle: Doubles smart Tera activates Fire Tera against Will-O-Wisp on a physical ace")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT | AI_FLAG_SMART_TERA);
        PLAYER(SPECIES_SABLEYE) { Level(50); HP(200); Speed(80); Moves(MOVE_WILL_O_WISP, MOVE_CELEBRATE); }
        PLAYER(SPECIES_WOBBUFFET) { Level(50); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_GARCHOMP) { Level(50); HP(200); Attack(180); SpAttack(80); Speed(100); Moves(MOVE_EARTHQUAKE, MOVE_DRAGON_CLAW); TeraType(TYPE_FIRE); }
        OPPONENT(SPECIES_WOBBUFFET) { Level(50); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
    } WHEN {
        TURN {
            MOVE(playerLeft, MOVE_WILL_O_WISP, target: opponentLeft);
            MOVE(playerRight, MOVE_CELEBRATE);
        }
    } SCENE {
        MESSAGE("The opposing Garchomp terastallized into the Fire type!");
    }
}

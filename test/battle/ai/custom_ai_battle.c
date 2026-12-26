#include "global.h"
#include "test/battle.h"
#include "battle_ai_util.h"
#include "item.h"
#include "pokemon.h"
#include "custom/ai_team_select.h"
#include "custom/colosseum.h"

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

AI_DOUBLE_BATTLE_TEST("CustomAiBattle: Beat Up targets ally with Stamina across a 4-mon party")
{
    GIVEN {
        ASSUME(GetMoveEffect(MOVE_BEAT_UP) == EFFECT_BEAT_UP);
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT);
        PLAYER(SPECIES_WOBBUFFET) { Level(100); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        PLAYER(SPECIES_WOBBUFFET) { Level(100); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_WEAVILE) { Level(10); Attack(10); Speed(200); Moves(MOVE_BEAT_UP, MOVE_SCRATCH); }
        OPPONENT(SPECIES_MUDSDALE) { Level(100); HP(400); Defense(300); Speed(50); Ability(ABILITY_STAMINA); Moves(MOVE_BODY_PRESS); }
        OPPONENT(SPECIES_SNORLAX) { Level(50); HP(300); Speed(30); Moves(MOVE_BODY_SLAM); }
        OPPONENT(SPECIES_TYRANITAR) { Level(50); HP(300); Speed(40); Moves(MOVE_ROCK_SLIDE); }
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

AI_DOUBLE_BATTLE_TEST("CustomAiBattle: Doubles smart Tera does not waste Tera Fire on an already-Fire physical mon vs Will-O-Wisp")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT | AI_FLAG_SMART_TERA);
        PLAYER(SPECIES_SABLEYE) { Level(50); HP(200); Speed(80); Moves(MOVE_WILL_O_WISP, MOVE_CELEBRATE); }
        PLAYER(SPECIES_WOBBUFFET) { Level(50); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_ARCANINE) { Level(50); HP(200); Attack(160); SpAttack(80); Speed(100); Moves(MOVE_FLARE_BLITZ, MOVE_EXTREME_SPEED); TeraType(TYPE_FIRE); }
        OPPONENT(SPECIES_WOBBUFFET) { Level(50); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
    } WHEN {
        TURN {
            MOVE(playerLeft, MOVE_WILL_O_WISP, target: opponentLeft);
            MOVE(playerRight, MOVE_CELEBRATE);
        }
    } SCENE {
        NOT MESSAGE("The opposing Arcanine terastallized into the Fire type!");
    }
}

AI_DOUBLE_BATTLE_TEST("CustomAiBattle: Simple Beam does not target a setup ally behind Substitute")
{
    GIVEN {
        ASSUME(GetMoveEffect(MOVE_SIMPLE_BEAM) == EFFECT_OVERWRITE_ABILITY);
        ASSUME(GetMoveEffect(MOVE_SHED_TAIL) == EFFECT_SHED_TAIL);
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT);
        PLAYER(SPECIES_WOBBUFFET) { Level(100); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        PLAYER(SPECIES_WOBBUFFET) { Level(100); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_AUDINO) { Level(50); Speed(10); Moves(MOVE_SIMPLE_BEAM, MOVE_POUND); }
        OPPONENT(SPECIES_CYCLIZAR) { Level(50); HP(400); Speed(150); Moves(MOVE_SHED_TAIL); }
        OPPONENT(SPECIES_ESPEON) { Level(50); HP(400); Speed(100); Ability(ABILITY_SYNCHRONIZE); Moves(MOVE_CALM_MIND, MOVE_STORED_POWER); }
    } WHEN {
        TURN {
            MOVE(playerLeft, MOVE_CELEBRATE);
            MOVE(playerRight, MOVE_CELEBRATE);
            EXPECT_MOVE(opponentRight, MOVE_SHED_TAIL);
            EXPECT_SEND_OUT(opponentRight, 2);
        }
        TURN {
            MOVE(playerLeft, MOVE_CELEBRATE);
            MOVE(playerRight, MOVE_CELEBRATE);
            SCORE_LT_VAL(opponentLeft, MOVE_SIMPLE_BEAM, AI_SCORE_DEFAULT, target: opponentRight);
        }
    }
}

AI_DOUBLE_BATTLE_TEST("CustomAiBattle: Doubles smart Tera activates when a priority KO-unlock move outspeeds a faster OHKO")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT | AI_FLAG_SMART_TERA);
        PLAYER(SPECIES_WOBBUFFET) { Level(50); HP(24); Defense(100); Speed(100); Moves(MOVE_EARTHQUAKE); }
        PLAYER(SPECIES_WOBBUFFET) { Level(50); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        PLAYER(SPECIES_WOBBUFFET) { Level(50); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_WOBBUFFET) { Level(50); HP(10); Attack(100); Speed(1); Moves(MOVE_ICE_SHARD, MOVE_SCRATCH); TeraType(TYPE_ICE); }
        OPPONENT(SPECIES_WOBBUFFET) { Level(50); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
    } WHEN {
        TURN {
            EXPECT_MOVE(opponentLeft, MOVE_ICE_SHARD, target: playerLeft, gimmick: GIMMICK_TERA);
            SEND_OUT(playerLeft, 2);
        }
    } SCENE {
        MESSAGE("The opposing Wobbuffet terastallized into the Ice type!");
        MESSAGE("Wobbuffet fainted!");
    }
}

AI_SINGLE_BATTLE_TEST("CustomAiBattle: Singles Part B Tera cancel refreshes incoming non-Tera damage cache")
{
    PASSES_RANDOMLY(100, 100, RNG_AI_CONSERVE_TERA);
    struct Pokemon selfParty[2];
    struct Pokemon oppParty[1];
    u8 outIndices[PARTY_SIZE];
    u8 teraNormal = TYPE_NORMAL;
    bool32 hadOmniRing = CheckBagHasItem(ITEM_OMNI_RING, 1);

    GIVEN {
        ASSUME(GetMoveType(MOVE_SLUDGE_BOMB) == TYPE_POISON);
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT | AI_FLAG_SMART_TERA | AI_FLAG_OMNISCIENT);
        CustomColosseum_AbortRun();
        if (!hadOmniRing)
            AddBagItem(ITEM_OMNI_RING, 1);
        memset(selfParty, 0, sizeof(selfParty));
        memset(oppParty, 0, sizeof(oppParty));
        CreateMonWithIVs(&selfParty[0], SPECIES_CLEFAIRY, 50, 0x12345678u, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
        SetMonMoveSlot(&selfParty[0], MOVE_MOONBLAST, 0);
        SetMonMoveSlot(&selfParty[0], MOVE_PROTECT, 1);
        SetMonMoveSlot(&selfParty[0], MOVE_HELPING_HAND, 2);
        SetMonMoveSlot(&selfParty[0], MOVE_SING, 3);
        CalculateMonStats(&selfParty[0]);
        CreateMonWithIVs(&selfParty[1], SPECIES_DRAGONITE, 50, 0x12345678u, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
        SetMonMoveSlot(&selfParty[1], MOVE_EXTREME_SPEED, 0);
        SetMonMoveSlot(&selfParty[1], MOVE_OUTRAGE, 1);
        SetMonMoveSlot(&selfParty[1], MOVE_EARTHQUAKE, 2);
        SetMonMoveSlot(&selfParty[1], MOVE_FIRE_PUNCH, 3);
        SetMonData(&selfParty[1], MON_DATA_TERA_TYPE, &teraNormal);
        CalculateMonStats(&selfParty[1]);
        CreateMonWithIVs(&oppParty[0], SPECIES_WOBBUFFET, 50, 0x12345678u, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
        SetMonMoveSlot(&oppParty[0], MOVE_SLUDGE_BOMB, 0);
        CalculateMonStats(&oppParty[0]);
        EXPECT_EQ(CustomAiTeamSelect_ChooseIndices(selfParty, 2, oppParty, 1, FALSE, 2, 0u, TRUE, outIndices, PARTY_SIZE, NULL), 2u);
        EXPECT_EQ(CustomAiTeamSelect_GetBattlePlan()->valid, TRUE);
        EXPECT_EQ(CustomAiTeamSelect_GetBattlePlan()->recTeraSlot, 1u);

        PLAYER(SPECIES_WOBBUFFET) { Level(50); HP(200); Speed(100); Moves(MOVE_SLUDGE_BOMB, MOVE_CELEBRATE); }
        OPPONENT(SPECIES_CLEFAIRY) { Level(50); HP(40); Speed(100); Moves(MOVE_MOONBLAST, MOVE_PROTECT, MOVE_HELPING_HAND, MOVE_SING); TeraType(TYPE_STEEL); }
        OPPONENT(SPECIES_DRAGONITE) { Level(50); HP(200); Speed(100); Moves(MOVE_EXTREME_SPEED, MOVE_OUTRAGE, MOVE_EARTHQUAKE, MOVE_FIRE_PUNCH); TeraType(TYPE_NORMAL); }
    } WHEN {
        TURN {
            MOVE(player, MOVE_CELEBRATE);
        }
    } SCENE {
        NOT MESSAGE("The opposing Clefairy terastallized into the Steel type!");
    } THEN {
        EXPECT_EQ(gAiLogicData->effectiveness[B_POSITION_PLAYER_LEFT][B_POSITION_OPPONENT_LEFT][0], UQ_4_12(2.0));
        EXPECT(gAiLogicData->simulatedDmg[B_POSITION_PLAYER_LEFT][B_POSITION_OPPONENT_LEFT][0].median > 0);
        CustomAiTeamSelect_ResetBattlePlan();
        if (!hadOmniRing)
            RemoveBagItem(ITEM_OMNI_RING, 1);
    }
}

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
    // Keep struct Pokemon buffers off BattleTestData.stack (1024 B) so
    // CustomAiTeamSelect_ChooseIndices cannot overflow into BattleTestRunnerState.
    static struct Pokemon sSelfParty[2];
    static struct Pokemon sOppParty[1];
    static u8 sOutIndices[PARTY_SIZE];
    u8 teraNormal = TYPE_NORMAL;

    GIVEN {
        bool32 hadOmniRing = CheckBagHasItem(ITEM_OMNI_RING, 1);
        ASSUME(GetMoveType(MOVE_SLUDGE_BOMB) == TYPE_POISON);
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT | AI_FLAG_SMART_TERA | AI_FLAG_OMNISCIENT);
        CustomColosseum_AbortRun();
        if (!hadOmniRing)
            AddBagItem(ITEM_OMNI_RING, 1);
        memset(sSelfParty, 0, sizeof(sSelfParty));
        memset(sOppParty, 0, sizeof(sOppParty));
        CreateMonWithIVs(&sSelfParty[0], SPECIES_CLEFAIRY, 50, 0x12345678u, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
        SetMonMoveSlot(&sSelfParty[0], MOVE_MOONBLAST, 0);
        SetMonMoveSlot(&sSelfParty[0], MOVE_PROTECT, 1);
        SetMonMoveSlot(&sSelfParty[0], MOVE_HELPING_HAND, 2);
        SetMonMoveSlot(&sSelfParty[0], MOVE_SING, 3);
        CalculateMonStats(&sSelfParty[0]);
        CreateMonWithIVs(&sSelfParty[1], SPECIES_DRAGONITE, 50, 0x12345678u, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
        SetMonMoveSlot(&sSelfParty[1], MOVE_EXTREME_SPEED, 0);
        SetMonMoveSlot(&sSelfParty[1], MOVE_OUTRAGE, 1);
        SetMonMoveSlot(&sSelfParty[1], MOVE_EARTHQUAKE, 2);
        SetMonMoveSlot(&sSelfParty[1], MOVE_FIRE_PUNCH, 3);
        SetMonData(&sSelfParty[1], MON_DATA_TERA_TYPE, &teraNormal);
        CalculateMonStats(&sSelfParty[1]);
        CreateMonWithIVs(&sOppParty[0], SPECIES_WOBBUFFET, 50, 0x12345678u, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
        SetMonMoveSlot(&sOppParty[0], MOVE_SLUDGE_BOMB, 0);
        CalculateMonStats(&sOppParty[0]);
        EXPECT_EQ(CustomAiTeamSelect_ChooseIndices(sSelfParty, 2, sOppParty, 1, FALSE, 2, 0u, TRUE, sOutIndices, PARTY_SIZE, NULL), 2u);
        EXPECT_EQ(CustomAiTeamSelect_GetBattlePlan()->valid, TRUE);
        EXPECT_EQ(CustomAiTeamSelect_GetBattlePlan()->recTeraSlot, 1u);
        if (!hadOmniRing)
            RemoveBagItem(ITEM_OMNI_RING, 1);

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
        if (gBattleTestRunnerState->runTrial + 1 >= gBattleTestRunnerState->trials)
            CustomAiTeamSelect_ResetBattlePlan();
    }
}

AI_DOUBLE_BATTLE_TEST("CustomAiBattle: Doubles switches out of fast OHKO bad matchup into 2-foe-safe resist")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT | AI_FLAG_SMART_SWITCHING | AI_FLAG_SMART_MON_CHOICES | AI_FLAG_OMNISCIENT);
        PLAYER(SPECIES_URSHIFU_RAPID_STRIKE) { Level(50); Speed(163); Moves(MOVE_SURGING_STRIKES); }
        PLAYER(SPECIES_SNORLAX) { Level(50); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_EXCADRILL) { Level(50); Speed(140); Moves(MOVE_IRON_HEAD, MOVE_HIGH_HORSEPOWER); }
        OPPONENT(SPECIES_SNORLAX) { Level(50); HP(400); Speed(50); Moves(MOVE_BODY_SLAM); }
        OPPONENT(SPECIES_VAPOREON) { Level(50); Ability(ABILITY_WATER_ABSORB); Speed(60); Moves(MOVE_PSYCHIC, MOVE_ICE_BEAM); }
    } WHEN {
        TURN {
            MOVE(playerLeft, MOVE_SURGING_STRIKES, target: opponentLeft);
            MOVE(playerRight, MOVE_CELEBRATE);
            EXPECT_SWITCH(opponentLeft, 2);
        }
    }
}

AI_DOUBLE_BATTLE_TEST("CustomAiBattle: Doubles refuses voluntary switch when bench mon is OHKOd by second foe")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT | AI_FLAG_SMART_SWITCHING | AI_FLAG_SMART_MON_CHOICES | AI_FLAG_OMNISCIENT);
        PLAYER(SPECIES_URSHIFU_RAPID_STRIKE) { Level(50); Speed(163); Moves(MOVE_SURGING_STRIKES); }
        PLAYER(SPECIES_RILLABOOM) { Level(50); Ability(ABILITY_GRASSY_SURGE); Speed(130); Moves(MOVE_WOOD_HAMMER); }
        OPPONENT(SPECIES_EXCADRILL) { Level(50); Speed(140); Moves(MOVE_IRON_HEAD); }
        OPPONENT(SPECIES_SNORLAX) { Level(50); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_GASTRODON) { Level(50); Ability(ABILITY_STORM_DRAIN); Speed(60); Moves(MOVE_EARTH_POWER); }
    } WHEN {
        TURN {
            MOVE(playerLeft, MOVE_CELEBRATE);
            MOVE(playerRight, MOVE_CELEBRATE);
            EXPECT_MOVE(opponentLeft, MOVE_IRON_HEAD);
        }
    }
}

AI_DOUBLE_BATTLE_TEST("CustomAiBattle: Doubles avoids simultaneous double-switching both slots")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT | AI_FLAG_SMART_SWITCHING | AI_FLAG_SMART_MON_CHOICES | AI_FLAG_OMNISCIENT);
        PLAYER(SPECIES_URSHIFU_RAPID_STRIKE) { Level(50); Speed(163); Moves(MOVE_SURGING_STRIKES, MOVE_CLOSE_COMBAT); }
        PLAYER(SPECIES_CHI_YU) { Level(50); Speed(167); Moves(MOVE_HEAT_WAVE); }
        OPPONENT(SPECIES_EXCADRILL) { Level(50); Speed(140); Moves(MOVE_IRON_HEAD); }
        OPPONENT(SPECIES_FERROTHORN) { Level(50); Speed(40); Moves(MOVE_GYRO_BALL); }
        OPPONENT(SPECIES_TOXAPEX) { Level(50); Speed(35); Moves(MOVE_SCALD, MOVE_RECOVER); }
        OPPONENT(SPECIES_GYARADOS) { Level(50); Ability(ABILITY_INTIMIDATE); Speed(100); Moves(MOVE_WATERFALL, MOVE_EARTHQUAKE); }
    } WHEN {
        TURN {
            MOVE(playerLeft, MOVE_CELEBRATE);
            MOVE(playerRight, MOVE_CELEBRATE);
            EXPECT_SWITCH(opponentRight, 3);
            EXPECT_MOVE(opponentLeft, MOVE_IRON_HEAD);
        }
    }
}

AI_DOUBLE_BATTLE_TEST("CustomAiBattle: Doubles stays in with Protect when partner threatens KO on threatening foe")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT | AI_FLAG_SMART_SWITCHING | AI_FLAG_SMART_MON_CHOICES | AI_FLAG_OMNISCIENT);
        PLAYER(SPECIES_URSHIFU_RAPID_STRIKE) { Level(50); HP(100); Speed(163); Moves(MOVE_SURGING_STRIKES); }
        PLAYER(SPECIES_SNORLAX) { Level(50); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_EXCADRILL) { Level(50); Speed(140); Moves(MOVE_PROTECT, MOVE_IRON_HEAD); }
        OPPONENT(SPECIES_REGIELEKI) { Level(50); Speed(250); Moves(MOVE_THUNDERBOLT); }
        OPPONENT(SPECIES_GASTRODON) { Level(50); Ability(ABILITY_STORM_DRAIN); Speed(60); Moves(MOVE_EARTH_POWER); }
    } WHEN {
        TURN {
            MOVE(playerLeft, MOVE_CELEBRATE);
            MOVE(playerRight, MOVE_CELEBRATE);
        }
    } THEN {
        EXPECT_EQ(gBattleMons[B_POSITION_OPPONENT_LEFT].species, SPECIES_EXCADRILL);
    }
}

AI_DOUBLE_BATTLE_TEST("CustomAiBattle: Doubles does not switch out a stat-boosted mon")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT | AI_FLAG_SMART_SWITCHING | AI_FLAG_SMART_MON_CHOICES | AI_FLAG_OMNISCIENT);
        PLAYER(SPECIES_INCINEROAR) { Level(50); Ability(ABILITY_INTIMIDATE); Speed(160); Moves(MOVE_FLARE_BLITZ); }
        PLAYER(SPECIES_SNORLAX) { Level(50); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_KINGAMBIT) { Level(50); Ability(ABILITY_DEFIANT); Speed(70); Moves(MOVE_IRON_HEAD); }
        OPPONENT(SPECIES_SNORLAX) { Level(50); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_GASTRODON) { Level(50); Ability(ABILITY_STORM_DRAIN); Speed(60); Moves(MOVE_EARTH_POWER, MOVE_SCALD); }
    } WHEN {
        TURN {
            MOVE(playerLeft, MOVE_CELEBRATE);
            MOVE(playerRight, MOVE_CELEBRATE);
            EXPECT_MOVE(opponentLeft, MOVE_IRON_HEAD);
        }
    }
}

AI_DOUBLE_BATTLE_TEST("CustomAiBattle: Doubles SWITCH_AFTER_KO evaluates both opposing foes")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT | AI_FLAG_SMART_MON_CHOICES | AI_FLAG_OMNISCIENT);
        PLAYER(SPECIES_CHARIZARD) { Level(50); Speed(150); Moves(MOVE_FLAMETHROWER); }
        PLAYER(SPECIES_RILLABOOM) { Level(50); Ability(ABILITY_GRASSY_SURGE); Speed(130); Moves(MOVE_WOOD_HAMMER); }
        OPPONENT(SPECIES_CATERPIE) { Level(50); HP(1); MaxHP(100); Speed(1); Moves(MOVE_TACKLE); }
        OPPONENT(SPECIES_SNORLAX) { Level(50); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_GASTRODON) { Level(50); Ability(ABILITY_STORM_DRAIN); Speed(60); Moves(MOVE_SCALD, MOVE_EARTH_POWER); }
        OPPONENT(SPECIES_DRAGONITE) { Level(50); Ability(ABILITY_MULTISCALE); Speed(100); Moves(MOVE_WING_ATTACK, MOVE_DRAGON_CLAW); }
    } WHEN {
        TURN {
            MOVE(playerLeft, MOVE_FLAMETHROWER, target: opponentLeft);
            MOVE(playerRight, MOVE_CELEBRATE);
            EXPECT_SEND_OUT(opponentLeft, 3);
        }
    }
}

AI_DOUBLE_BATTLE_TEST("CustomAiBattle: Doubles forced switch from high party slot never re-selects active slot")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT | AI_FLAG_SMART_SWITCHING | AI_FLAG_SMART_MON_CHOICES | AI_FLAG_OMNISCIENT);
        PLAYER(SPECIES_URSHIFU_RAPID_STRIKE) { Level(50); Speed(163); Moves(MOVE_SURGING_STRIKES, MOVE_CELEBRATE); }
        PLAYER(SPECIES_SNORLAX) { Level(50); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_EXCADRILL) { Level(50); Speed(140); Moves(MOVE_IRON_HEAD); }
        OPPONENT(SPECIES_SNORLAX) { Level(50); HP(400); Speed(50); Moves(MOVE_BODY_SLAM); }
        OPPONENT(SPECIES_CATERPIE) { Level(50); Speed(10); Moves(MOVE_TACKLE); }
        OPPONENT(SPECIES_GYARADOS) { Level(50); Ability(ABILITY_INTIMIDATE); Speed(100); Moves(MOVE_U_TURN); }
    } WHEN {
        TURN {
            MOVE(playerLeft, MOVE_CELEBRATE);
            MOVE(playerRight, MOVE_CELEBRATE);
            EXPECT_SWITCH(opponentLeft, 3);
        }
        TURN {
            MOVE(playerLeft, MOVE_CELEBRATE);
            MOVE(playerRight, MOVE_CELEBRATE);
            EXPECT_MOVE(opponentLeft, MOVE_U_TURN);
            EXPECT_SEND_OUT(opponentLeft, 0);
        }
    }
}

AI_DOUBLE_BATTLE_TEST("CustomAiBattle: Doubles Wide Guard blocks heavy spread threat from second foe")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT | AI_FLAG_OMNISCIENT);
        PLAYER(SPECIES_SNORLAX) { Level(50); HP(400); Speed(50); Moves(MOVE_BODY_SLAM); }
        PLAYER(SPECIES_KYOGRE) { Level(50); Ability(ABILITY_DRIZZLE); Speed(150); Moves(MOVE_WATER_SPOUT); }
        OPPONENT(SPECIES_PELIPPER) { Level(50); Ability(ABILITY_KEEN_EYE); Speed(90); Moves(MOVE_WIDE_GUARD, MOVE_AIR_SLASH); }
        OPPONENT(SPECIES_EXCADRILL) { Level(50); Speed(140); Moves(MOVE_IRON_HEAD); }
    } WHEN {
        TURN {
            MOVE(playerLeft, MOVE_CELEBRATE);
            MOVE(playerRight, MOVE_WATER_SPOUT);
            EXPECT_MOVE(opponentLeft, MOVE_WIDE_GUARD);
        }
    }
}

AI_DOUBLE_BATTLE_TEST("CustomAiBattle: Doubles Quick Guard blocks Turn 1 Fake Out for Trick Room partner")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT | AI_FLAG_OMNISCIENT);
        PLAYER(SPECIES_INCINEROAR) { Level(50); Ability(ABILITY_BLAZE); Speed(80); Moves(MOVE_FAKE_OUT, MOVE_FLARE_BLITZ); }
        PLAYER(SPECIES_SNORLAX) { Level(50); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_MIENSHAO) { Level(50); Ability(ABILITY_INNER_FOCUS); Speed(170); Moves(MOVE_QUICK_GUARD, MOVE_POUND); }
        OPPONENT(SPECIES_HATTERENE) { Level(50); Speed(30); Moves(MOVE_TRICK_ROOM, MOVE_DAZZLING_GLEAM); }
    } WHEN {
        TURN {
            MOVE(playerLeft, MOVE_FAKE_OUT, target: opponentRight);
            MOVE(playerRight, MOVE_CELEBRATE);
            EXPECT_MOVE(opponentLeft, MOVE_QUICK_GUARD);
        }
    }
}

AI_DOUBLE_BATTLE_TEST("CustomAiBattle: Doubles Follow Me protects Trick Room partner on Turn 1")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT | AI_FLAG_OMNISCIENT);
        PLAYER(SPECIES_GARCHOMP) { Level(50); Speed(160); Moves(MOVE_IRON_HEAD); }
        PLAYER(SPECIES_SNORLAX) { Level(50); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_CLEFAIRY) { Level(50); Speed(40); Moves(MOVE_FOLLOW_ME, MOVE_POUND); }
        OPPONENT(SPECIES_HATTERENE) { Level(50); Speed(30); Moves(MOVE_TRICK_ROOM, MOVE_DAZZLING_GLEAM); }
    } WHEN {
        TURN {
            MOVE(playerLeft, MOVE_IRON_HEAD, target: opponentRight);
            MOVE(playerRight, MOVE_CELEBRATE);
            EXPECT_MOVE(opponentLeft, MOVE_FOLLOW_ME);
        }
    }
}

AI_DOUBLE_BATTLE_TEST("CustomAiBattle: Doubles avoids accidental Double Protect")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT | AI_FLAG_OMNISCIENT);
        PLAYER(SPECIES_INCINEROAR) { Level(50); Ability(ABILITY_BLAZE); Speed(80); Moves(MOVE_FAKE_OUT, MOVE_SCRATCH); }
        PLAYER(SPECIES_SNORLAX) { Level(50); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_ARCANINE) { Level(50); Ability(ABILITY_FLASH_FIRE); Speed(140); Moves(MOVE_PROTECT, MOVE_FLAMETHROWER); }
        OPPONENT(SPECIES_WOBBUFFET) { Level(50); HP(400); Speed(50); Moves(MOVE_PROTECT); }
    } WHEN {
        TURN {
            MOVE(playerLeft, MOVE_CELEBRATE);
            MOVE(playerRight, MOVE_CELEBRATE);
            EXPECT_MOVE(opponentRight, MOVE_PROTECT);
            EXPECT_MOVE(opponentLeft, MOVE_FLAMETHROWER);
        }
    }
}

AI_DOUBLE_BATTLE_TEST("CustomAiBattle: Doubles switches in Armor Tail Farigiraf to blank Turn 1 Fake Out for Trick Room partner")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT | AI_FLAG_SMART_SWITCHING | AI_FLAG_SMART_MON_CHOICES | AI_FLAG_OMNISCIENT);
        PLAYER(SPECIES_INCINEROAR) { Level(50); Ability(ABILITY_BLAZE); Speed(80); Moves(MOVE_FAKE_OUT, MOVE_SCRATCH); }
        PLAYER(SPECIES_SNORLAX) { Level(50); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_SNORLAX) { Level(50); HP(400); Speed(50); Moves(MOVE_BODY_SLAM); }
        OPPONENT(SPECIES_HATTERENE) { Level(50); Speed(30); Moves(MOVE_TRICK_ROOM, MOVE_DAZZLING_GLEAM); }
        OPPONENT(SPECIES_FARIGIRAF) { Level(50); Ability(ABILITY_ARMOR_TAIL); Speed(60); Moves(MOVE_PSYCHIC, MOVE_HYPER_VOICE); }
    } WHEN {
        TURN {
            MOVE(playerLeft, MOVE_FAKE_OUT, target: opponentRight);
            MOVE(playerRight, MOVE_CELEBRATE);
            EXPECT_SWITCH(opponentLeft, 2);
        }
    } SCENE {
        ABILITY_POPUP(opponentLeft, ABILITY_ARMOR_TAIL);
        MESSAGE("Incineroar cannot use Fake Out!");
    }
}

AI_DOUBLE_BATTLE_TEST("CustomAiBattle: Doubles skips Psychic Surge switch-in when partner relies on priority")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT | AI_FLAG_SMART_SWITCHING | AI_FLAG_SMART_MON_CHOICES | AI_FLAG_OMNISCIENT);
        PLAYER(SPECIES_INCINEROAR) { Level(50); Ability(ABILITY_BLAZE); Speed(80); Moves(MOVE_FAKE_OUT, MOVE_SCRATCH); }
        PLAYER(SPECIES_SNORLAX) { Level(50); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_SNORLAX) { Level(50); HP(400); Speed(50); Moves(MOVE_BODY_SLAM); }
        OPPONENT(SPECIES_DRAGONITE) { Level(50); Ability(ABILITY_INNER_FOCUS); Speed(110); Moves(MOVE_EXTREME_SPEED); }
        OPPONENT(SPECIES_INDEEDEE_F) { Level(50); Ability(ABILITY_PSYCHIC_SURGE); Speed(90); Moves(MOVE_PSYCHIC); }
    } WHEN {
        TURN {
            MOVE(playerLeft, MOVE_CELEBRATE);
            MOVE(playerRight, MOVE_CELEBRATE);
            EXPECT_MOVE(opponentLeft, MOVE_BODY_SLAM);
        }
    }
}

AI_DOUBLE_BATTLE_TEST("CustomAiBattle: Doubles switches in Drought Torkoal to overwrite Rain against Pelipper Surf")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT | AI_FLAG_SMART_SWITCHING | AI_FLAG_SMART_MON_CHOICES | AI_FLAG_OMNISCIENT);
        PLAYER(SPECIES_PELIPPER) { Level(50); Ability(ABILITY_DRIZZLE); Speed(110); Moves(MOVE_SURF); }
        PLAYER(SPECIES_SNORLAX) { Level(50); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_SNORLAX) { Level(50); HP(400); Speed(50); Moves(MOVE_BODY_SLAM); }
        OPPONENT(SPECIES_VENUSAUR) { Level(50); Ability(ABILITY_CHLOROPHYLL); Speed(90); Moves(MOVE_ENERGY_BALL); }
        OPPONENT(SPECIES_TORKOAL) { Level(50); Ability(ABILITY_DROUGHT); Speed(20); Moves(MOVE_HEAT_WAVE, MOVE_SOLAR_BEAM); }
    } WHEN {
        TURN {
            MOVE(playerLeft, MOVE_SURF);
            MOVE(playerRight, MOVE_CELEBRATE);
            EXPECT_SWITCH(opponentLeft, 2);
        }
    } SCENE {
        ABILITY_POPUP(opponentLeft, ABILITY_DROUGHT);
    }
}

AI_DOUBLE_BATTLE_TEST("CustomAiBattle: Doubles switches in Grassy Surge Rillaboom to overwrite Psychic Terrain")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT | AI_FLAG_SMART_SWITCHING | AI_FLAG_SMART_MON_CHOICES | AI_FLAG_OMNISCIENT);
        PLAYER(SPECIES_INDEEDEE_F) { Level(50); Ability(ABILITY_PSYCHIC_SURGE); Speed(90); Moves(MOVE_EXPANDING_FORCE); }
        PLAYER(SPECIES_SNORLAX) { Level(50); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_SNORLAX) { Level(50); HP(400); Speed(50); Moves(MOVE_BODY_SLAM); }
        OPPONENT(SPECIES_INCINEROAR) { Level(50); Ability(ABILITY_BLAZE); Speed(80); Moves(MOVE_FLARE_BLITZ); }
        OPPONENT(SPECIES_RILLABOOM) { Level(50); Ability(ABILITY_GRASSY_SURGE); Speed(110); Moves(MOVE_WOOD_HAMMER, MOVE_GRASSY_GLIDE); }
    } WHEN {
        TURN {
            MOVE(playerLeft, MOVE_EXPANDING_FORCE);
            MOVE(playerRight, MOVE_CELEBRATE);
            EXPECT_SWITCH(opponentLeft, 2);
        }
    } SCENE {
        ABILITY_POPUP(opponentLeft, ABILITY_GRASSY_SURGE);
    }
}

AI_DOUBLE_BATTLE_TEST("CustomAiBattle: Doubles switches partner into Storm Drain Gastrodon to save ally from Water OHKO")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT | AI_FLAG_SMART_SWITCHING | AI_FLAG_SMART_MON_CHOICES | AI_FLAG_OMNISCIENT);
        PLAYER(SPECIES_URSHIFU_RAPID_STRIKE) { Level(50); Speed(163); Moves(MOVE_SURGING_STRIKES); }
        PLAYER(SPECIES_SNORLAX) { Level(50); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_EXCADRILL) { Level(50); Speed(140); Moves(MOVE_IRON_HEAD, MOVE_HIGH_HORSEPOWER); }
        OPPONENT(SPECIES_SNORLAX) { Level(50); HP(400); Speed(50); Moves(MOVE_BODY_SLAM); }
        OPPONENT(SPECIES_GASTRODON) { Level(50); Ability(ABILITY_STORM_DRAIN); Speed(60); Moves(MOVE_EARTH_POWER, MOVE_ICE_BEAM); }
    } WHEN {
        TURN {
            MOVE(playerLeft, MOVE_SURGING_STRIKES, target: opponentLeft);
            MOVE(playerRight, MOVE_CELEBRATE);
            EXPECT_SWITCH(opponentRight, 2);
        }
    } SCENE {
        ABILITY_POPUP(opponentRight, ABILITY_STORM_DRAIN);
    }
}

AI_DOUBLE_BATTLE_TEST("CustomAiBattle: Doubles slow Parting Shot reloads Intimidate Incineroar")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT | AI_FLAG_SMART_SWITCHING | AI_FLAG_SMART_MON_CHOICES | AI_FLAG_OMNISCIENT);
        PLAYER(SPECIES_GARCHOMP) { Level(50); HP(400); Speed(150); Moves(MOVE_DRAGON_CLAW); }
        PLAYER(SPECIES_SNORLAX) { Level(50); HP(400); Speed(150); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_INCINEROAR) { Level(50); Ability(ABILITY_INTIMIDATE); Speed(60); Moves(MOVE_PARTING_SHOT, MOVE_FLARE_BLITZ); }
        OPPONENT(SPECIES_SNORLAX) { Level(50); HP(400); Speed(50); Moves(MOVE_BODY_SLAM); }
        OPPONENT(SPECIES_RILLABOOM) { Level(50); Ability(ABILITY_GRASSY_SURGE); Speed(110); Moves(MOVE_WOOD_HAMMER); }
    } WHEN {
        TURN {
            MOVE(playerLeft, MOVE_CELEBRATE);
            MOVE(playerRight, MOVE_CELEBRATE);
            EXPECT_MOVE(opponentLeft, MOVE_PARTING_SHOT);
            EXPECT_SEND_OUT(opponentLeft, 2);
        }
    }
}

AI_DOUBLE_BATTLE_TEST("CustomAiBattle: Doubles Feint breaks Protect for partner KO")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT | AI_FLAG_OMNISCIENT);
        PLAYER(SPECIES_WOBBUFFET) { Level(50); HP(50); Speed(50); Moves(MOVE_PROTECT, MOVE_CELEBRATE); }
        PLAYER(SPECIES_SNORLAX) { Level(50); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_HARIYAMA) { Level(50); Attack(60); Speed(60); Moves(MOVE_FEINT, MOVE_TACKLE); }
        OPPONENT(SPECIES_TYRANITAR) { Level(50); Speed(160); Moves(MOVE_CRUNCH); }
    } WHEN {
        TURN {
            MOVE(playerLeft, MOVE_PROTECT);
            MOVE(playerRight, MOVE_CELEBRATE);
            EXPECT_MOVE(opponentLeft, MOVE_FEINT, target: playerLeft);
        }
    }
}

AI_DOUBLE_BATTLE_TEST("CustomAiBattle: Doubles fast Taunt shuts down Trick Room setter")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT | AI_FLAG_OMNISCIENT);
        PLAYER(SPECIES_HATTERENE) { Level(50); Ability(ABILITY_HEALER); HP(400); Speed(30); Moves(MOVE_TRICK_ROOM, MOVE_DAZZLING_GLEAM); }
        PLAYER(SPECIES_SNORLAX) { Level(50); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_TORNADUS) { Level(50); Ability(ABILITY_PRANKSTER); Speed(170); Moves(MOVE_TAUNT, MOVE_AIR_SLASH); }
        OPPONENT(SPECIES_SNORLAX) { Level(50); HP(400); Speed(50); Moves(MOVE_BODY_SLAM); }
    } WHEN {
        TURN {
            MOVE(playerLeft, MOVE_TRICK_ROOM);
            MOVE(playerRight, MOVE_CELEBRATE);
            EXPECT_MOVE(opponentLeft, MOVE_TAUNT, target: playerLeft);
        }
    }
}

AI_DOUBLE_BATTLE_TEST("CustomAiBattle: Doubles Choice attacker avoids single-target Water move into opponent bench Storm Drain")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT | AI_FLAG_OMNISCIENT);
        PLAYER(SPECIES_SNORLAX) { Level(50); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        PLAYER(SPECIES_WOBBUFFET) { Level(50); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        PLAYER(SPECIES_GASTRODON) { Level(50); Ability(ABILITY_STORM_DRAIN); Speed(50); Moves(MOVE_EARTH_POWER); }
        OPPONENT(SPECIES_MILOTIC) { Level(50); Item(ITEM_CHOICE_SPECS); Speed(100); Moves(MOVE_SCALD, MOVE_ICE_BEAM); }
        OPPONENT(SPECIES_SNORLAX) { Level(50); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
    } WHEN {
        TURN {
            MOVE(playerLeft, MOVE_CELEBRATE);
            MOVE(playerRight, MOVE_CELEBRATE);
            EXPECT_MOVE(opponentLeft, MOVE_ICE_BEAM);
        }
    }
}

AI_DOUBLE_BATTLE_TEST("CustomAiBattle: Doubles avoids overkill double-target when partner already KOs foe")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT | AI_FLAG_OMNISCIENT);
        PLAYER(SPECIES_CATERPIE) { Level(50); HP(20); Speed(10); Moves(MOVE_CELEBRATE); }
        PLAYER(SPECIES_SNORLAX) { Level(50); HP(150); Speed(10); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_DRAGONITE) { Level(50); Speed(150); Moves(MOVE_DRAGON_CLAW, MOVE_IRON_HEAD); }
        OPPONENT(SPECIES_TYRANITAR) { Level(50); Speed(140); Moves(MOVE_CRUNCH); }
    } WHEN {
        TURN {
            MOVE(playerLeft, MOVE_CELEBRATE);
            MOVE(playerRight, MOVE_CELEBRATE);
            EXPECT_MOVE(opponentRight, MOVE_CRUNCH, target: playerLeft);
            EXPECT_MOVE(opponentLeft, MOVE_DRAGON_CLAW, target: playerRight);
        }
    }
}

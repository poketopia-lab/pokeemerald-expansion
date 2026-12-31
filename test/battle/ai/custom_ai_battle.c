#include "global.h"
#include "test/battle.h"
#include "battle_ai_util.h"
#include "item.h"
#include "pokemon.h"
#include "custom/ai_team_select.h"
#include "custom/colosseum.h"
#include "custom/passive.h"
#include "custom/save_data.h"

/*
 * Returns the battler slot index for a battle test mon pointer within gBattleMons.
 */
static inline enum BattlerId BattlerIdFromMon(const struct BattlePokemon *mon)
{
    return (enum BattlerId)(mon - gBattleMons);
}

#if CUSTOM_PASSIVE_ABILITY
static void AiBattleTest_SetPassiveEnabled(bool32 enabled)
{
    CustomPassive_SetEnabled(enabled);
    CustomPassive_SetAllUnlockedMode(enabled);
}
#define CustomPassive_SetEnabled(on) AiBattleTest_SetPassiveEnabled(on)
#endif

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

AI_SINGLE_BATTLE_TEST("CustomPassive AI: avoids Water move after player passive Water Absorb is revealed")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT);
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_WATER_ABSORB);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_TELEPATHY);
        PLAYER(SPECIES_MAGCARGO) { Ability(ABILITY_FLAME_BODY); MaxHP(400); HP(300); Speed(50); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); SpAttack(100); Speed(100); Moves(MOVE_WATER_GUN, MOVE_SHADOW_BALL); }
    } WHEN {
        TURN {
            MOVE(player, MOVE_CELEBRATE);
            EXPECT_MOVE(opponent, MOVE_WATER_GUN);
        }
        TURN {
            MOVE(player, MOVE_CELEBRATE);
            EXPECT_MOVE(opponent, MOVE_SHADOW_BALL);
        }
    } SCENE {
        ABILITY_POPUP(player, ABILITY_WATER_ABSORB);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_SHADOW_BALL, opponent);
    } THEN {
        EXPECT_EQ(CustomPassive_IsBattlerRevealed(BattlerIdFromMon(player)), TRUE);
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

AI_SINGLE_BATTLE_TEST("CustomPassive AI: avoids Stealth Rock against revealed passive Magic Bounce")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT);
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_MAGIC_BOUNCE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_TELEPATHY);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); MaxHP(400); HP(400); Defense(300); Speed(50); Moves(MOVE_CELEBRATE); }
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); MaxHP(400); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Attack(20); Speed(100); Moves(MOVE_STEALTH_ROCK, MOVE_SCRATCH); }
    } WHEN {
        TURN {
            MOVE(player, MOVE_CELEBRATE);
            EXPECT_MOVE(opponent, MOVE_STEALTH_ROCK);
        }
        TURN {
            MOVE(player, MOVE_CELEBRATE);
            EXPECT_MOVE(opponent, MOVE_SCRATCH);
        }
    } SCENE {
        ABILITY_POPUP(player, ABILITY_MAGIC_BOUNCE);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_SCRATCH, opponent);
    } THEN {
        EXPECT_EQ(CustomPassive_IsBattlerRevealed(BattlerIdFromMon(player)), TRUE);
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

AI_SINGLE_BATTLE_TEST("CustomPassive AI: avoids Hyper Voice against revealed passive Soundproof")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT);
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_SOUNDPROOF);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_TELEPATHY);
        PLAYER(SPECIES_STARMIE) { Ability(ABILITY_NATURAL_CURE); MaxHP(400); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); SpAttack(100); Speed(100); Moves(MOVE_HYPER_VOICE, MOVE_SWIFT); }
    } WHEN {
        TURN {
            MOVE(player, MOVE_CELEBRATE);
            EXPECT_MOVE(opponent, MOVE_HYPER_VOICE);
        }
        TURN {
            MOVE(player, MOVE_CELEBRATE);
            EXPECT_MOVE(opponent, MOVE_SWIFT);
        }
    } SCENE {
        ABILITY_POPUP(player, ABILITY_SOUNDPROOF);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_SWIFT, opponent);
    } THEN {
        EXPECT_EQ(CustomPassive_IsBattlerRevealed(BattlerIdFromMon(player)), TRUE);
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

AI_SINGLE_BATTLE_TEST("CustomPassive AI: non-omniscient AI does not telepathically dodge unrevealed player passive Levitate")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT);
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_TELEPATHY);
        PLAYER(SPECIES_MAGNETON) { Ability(ABILITY_MAGNET_PULL); MaxHP(400); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Attack(100); Speed(100); Moves(MOVE_EARTHQUAKE, MOVE_BODY_SLAM); }
    } WHEN {
        TURN {
            MOVE(player, MOVE_CELEBRATE);
            EXPECT_MOVE(opponent, MOVE_EARTHQUAKE);
        }
        TURN {
            MOVE(player, MOVE_CELEBRATE);
            EXPECT_MOVE(opponent, MOVE_BODY_SLAM);
        }
    } SCENE {
        MESSAGE("It doesn't affect Magneton…");
        ANIMATION(ANIM_TYPE_MOVE, MOVE_BODY_SLAM, opponent);
    } THEN {
        EXPECT_EQ(CustomPassive_IsBattlerRevealed(BattlerIdFromMon(player)), TRUE);
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

AI_SINGLE_BATTLE_TEST("CustomPassive AI: exploits own passive Contrary with Superpower and Leaf Storm")
{
    bool32 contraryOn;

    PARAMETRIZE { contraryOn = FALSE; }
    PARAMETRIZE { contraryOn = TRUE; }

    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT);
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_TELEPATHY);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, contraryOn ? ABILITY_CONTRARY : ABILITY_TELEPATHY);
        PLAYER(SPECIES_ARCANINE) { Ability(ABILITY_FLASH_FIRE); MaxHP(500); HP(500); Defense(200); SpDefense(200); Speed(50); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Attack(100); SpAttack(100); Speed(100); Moves(MOVE_SUPERPOWER, MOVE_MULTI_ATTACK, MOVE_LEAF_STORM); }
    } WHEN {
        if (contraryOn)
        {
            TURN {
                MOVE(player, MOVE_CELEBRATE);
                SCORE_GT(opponent, MOVE_SUPERPOWER, MOVE_MULTI_ATTACK);
                EXPECT_MOVE(opponent, MOVE_SUPERPOWER);
            }
        }
        else
        {
            TURN {
                MOVE(player, MOVE_CELEBRATE);
                SCORE_GT(opponent, MOVE_MULTI_ATTACK, MOVE_SUPERPOWER);
                EXPECT_MOVE(opponent, MOVE_MULTI_ATTACK);
            }
        }
    } THEN {
        if (contraryOn)
            EXPECT_EQ(opponent->statStages[STAT_ATK], DEFAULT_STAT_STAGE + 1);
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

AI_SINGLE_BATTLE_TEST("CustomPassive AI: exploits own passive Pixilate against Dragon target")
{
    bool32 pixilateOn;

    PARAMETRIZE { pixilateOn = FALSE; }
    PARAMETRIZE { pixilateOn = TRUE; }

    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT);
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_TELEPATHY);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, pixilateOn ? ABILITY_PIXILATE : ABILITY_TELEPATHY);
        PLAYER(SPECIES_DRATINI) { Ability(ABILITY_SHED_SKIN); MaxHP(400); HP(400); SpDefense(150); Speed(50); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); SpAttack(100); Speed(100); Moves(MOVE_HYPER_VOICE, MOVE_PSYCHIC); }
    } WHEN {
        if (pixilateOn)
        {
            TURN {
                MOVE(player, MOVE_CELEBRATE);
                EXPECT_MOVE(opponent, MOVE_HYPER_VOICE);
            }
        }
        else
        {
            TURN {
                MOVE(player, MOVE_CELEBRATE);
                EXPECT_MOVE(opponent, MOVE_PSYCHIC);
            }
        }
    } THEN {
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

AI_SINGLE_BATTLE_TEST("CustomPassive AI: exploits own passive Prankster Dark immunity")
{
    bool32 pranksterOn;

    PARAMETRIZE { pranksterOn = FALSE; }
    PARAMETRIZE { pranksterOn = TRUE; }

    GIVEN {
        WITH_CONFIG(B_PRANKSTER_DARK_TYPES, GEN_7);
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT);
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_TELEPATHY);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, pranksterOn ? ABILITY_PRANKSTER : ABILITY_TELEPATHY);
        PLAYER(SPECIES_UMBREON) { Ability(ABILITY_INNER_FOCUS); MaxHP(400); HP(400); Attack(100); Defense(300); Speed(150); Moves(MOVE_TACKLE); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); MaxHP(400); HP(400); Attack(10); Speed(50); Moves(MOVE_TOXIC, MOVE_SCRATCH); }
    } WHEN {
        if (pranksterOn)
        {
            TURN {
                MOVE(player, MOVE_TACKLE);
                EXPECT_MOVE(opponent, MOVE_SCRATCH);
            }
        }
        else
        {
            TURN {
                MOVE(player, MOVE_TACKLE);
                EXPECT_MOVE(opponent, MOVE_TOXIC);
            }
        }
    } THEN {
        enum BattlerId playerId = BattlerIdFromMon(player);
        enum BattlerId oppId = BattlerIdFromMon(opponent);
        SetAiLogicDataForTurn(gAiLogicData);
        if (pranksterOn)
            EXPECT_EQ(AI_WhoStrikesFirst(oppId, playerId, MOVE_TOXIC, MOVE_TACKLE, CONSIDER_PRIORITY), AI_IS_FASTER);
        else
            EXPECT_EQ(AI_WhoStrikesFirst(oppId, playerId, MOVE_TOXIC, MOVE_TACKLE, CONSIDER_PRIORITY), AI_IS_SLOWER);
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

AI_SINGLE_BATTLE_TEST("CustomPassive AI: exploits own passive Prankster priority for fast Destiny Bond")
{
    bool32 pranksterOn;

    PARAMETRIZE { pranksterOn = FALSE; }
    PARAMETRIZE { pranksterOn = TRUE; }

    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT | AI_FLAG_OMNISCIENT);
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_TELEPATHY);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, pranksterOn ? ABILITY_PRANKSTER : ABILITY_TELEPATHY);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); MaxHP(400); HP(400); Attack(200); Defense(200); Speed(150); Moves(MOVE_CRUNCH); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); MaxHP(400); HP(10); Attack(20); Defense(50); Speed(50); Moves(MOVE_DESTINY_BOND, MOVE_SCRATCH); }
    } WHEN {
        if (pranksterOn)
        {
            TURN {
                MOVE(player, MOVE_CRUNCH);
                EXPECT_MOVE(opponent, MOVE_DESTINY_BOND);
            }
        }
        else
        {
            TURN {
                MOVE(player, MOVE_CRUNCH);
                EXPECT_MOVE(opponent, MOVE_SCRATCH);
            }
        }
    } THEN {
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

AI_SINGLE_BATTLE_TEST("CustomPassive AI: switches into benched passive Water Absorb mon via FindMonThatAbsorbsOpponentsMove")
{
    PASSES_RANDOMLY(SHOULD_SWITCH_ABSORBS_MOVE_PERCENTAGE, 100, RNG_AI_SWITCH_ABSORBING);
    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT | AI_FLAG_OMNISCIENT | AI_FLAG_SMART_SWITCHING | AI_FLAG_SMART_MON_CHOICES);
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_TELEPATHY);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_TELEPATHY);
        PLAYER(SPECIES_BLASTOISE) { Ability(ABILITY_TORRENT); SpAttack(100); Speed(150); Moves(MOVE_SURF); }
        OPPONENT(SPECIES_ARCANINE) { Ability(ABILITY_FLASH_FIRE); MaxHP(400); HP(400); SpDefense(250); Speed(50); Moves(MOVE_TACKLE); }
        OPPONENT(SPECIES_WAILORD) { Ability(ABILITY_WATER_VEIL); MaxHP(400); HP(400); Speed(50); Moves(MOVE_BODY_SLAM); }
    } WHEN {
        TURN {
            MOVE(player, MOVE_SURF);
            EXPECT_MOVE(opponent, MOVE_TACKLE);
        }
        TURN {
            MOVE(player, MOVE_SURF);
            EXPECT_SWITCH(opponent, 1);
        }
    } SCENE {
        ABILITY_POPUP(opponent, ABILITY_WATER_ABSORB);
    } THEN {
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

AI_SINGLE_BATTLE_TEST("CustomPassive AI: cannot switch out when player has unrevealed passive Arena Trap")
{
    bool32 trapPassive;

    PARAMETRIZE { trapPassive = FALSE; }
    PARAMETRIZE { trapPassive = TRUE; }

    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT | AI_FLAG_SMART_SWITCHING | AI_FLAG_SMART_MON_CHOICES);
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, trapPassive ? ABILITY_ARENA_TRAP : ABILITY_TELEPATHY);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_TELEPATHY);
        PLAYER(SPECIES_DUGTRIO) { Ability(ABILITY_SAND_VEIL); MaxHP(400); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_PIKACHU) { Ability(ABILITY_STATIC); MaxHP(300); HP(300); Speed(100); Moves(MOVE_THUNDERBOLT); }
        OPPONENT(SPECIES_PELIPPER) { Ability(ABILITY_KEEN_EYE); MaxHP(300); HP(300); Speed(100); Moves(MOVE_SURF); }
    } WHEN {
        if (trapPassive)
        {
            TURN {
                MOVE(player, MOVE_CELEBRATE);
                EXPECT_MOVE(opponent, MOVE_THUNDERBOLT);
            }
        }
        else
        {
            TURN {
                MOVE(player, MOVE_CELEBRATE);
                EXPECT_SWITCH(opponent, 1);
            }
        }
    } THEN {
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

AI_DOUBLE_BATTLE_TEST("CustomPassive AI: Doubles Beat Up targets ally with passive Stamina")
{
    GIVEN {
        ASSUME(GetMoveEffect(MOVE_BEAT_UP) == EFFECT_BEAT_UP);
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT);
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_TELEPATHY);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_2, ABILITY_TELEPATHY);
        PLAYER(SPECIES_WOBBUFFET) { Level(100); Ability(ABILITY_TELEPATHY); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        PLAYER(SPECIES_WOBBUFFET) { Level(100); Ability(ABILITY_TELEPATHY); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_WEAVILE) { Level(10); Attack(10); Speed(200); Moves(MOVE_BEAT_UP, MOVE_SCRATCH); }
        OPPONENT(SPECIES_CORVIKNIGHT) { Level(100); HP(400); Defense(300); Speed(50); Ability(ABILITY_GUTS); Moves(MOVE_BODY_PRESS); }
        OPPONENT(SPECIES_SNORLAX) { Level(50); HP(300); Speed(30); Moves(MOVE_BODY_SLAM); }
        OPPONENT(SPECIES_TYRANITAR) { Level(50); HP(300); Speed(40); Moves(MOVE_ROCK_SLIDE); }
    } WHEN {
        TURN {
            EXPECT_MOVE(opponentLeft, MOVE_BEAT_UP, target: opponentRight);
        }
    } SCENE {
        ABILITY_POPUP(opponentRight, ABILITY_STAMINA);
    } THEN {
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

AI_DOUBLE_BATTLE_TEST("CustomPassive AI: Doubles switches partner into benched passive Storm Drain mon to save ally from Water OHKO")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT | AI_FLAG_SMART_SWITCHING | AI_FLAG_SMART_MON_CHOICES | AI_FLAG_OMNISCIENT);
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_TELEPATHY);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_TELEPATHY);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_2, ABILITY_TELEPATHY);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_3, ABILITY_TELEPATHY);
        PLAYER(SPECIES_URSHIFU_RAPID_STRIKE) { Level(50); Speed(163); Moves(MOVE_SURGING_STRIKES); }
        PLAYER(SPECIES_SNORLAX) { Level(50); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_EXCADRILL) { Level(50); Speed(140); Moves(MOVE_IRON_HEAD, MOVE_HIGH_HORSEPOWER); }
        OPPONENT(SPECIES_SNORLAX) { Level(50); HP(400); Speed(50); Moves(MOVE_BODY_SLAM); }
        OPPONENT(SPECIES_WHISCASH) { Level(50); Ability(ABILITY_OBLIVIOUS); Speed(60); Moves(MOVE_EARTH_POWER, MOVE_ICE_BEAM); }
    } WHEN {
        TURN {
            MOVE(playerLeft, MOVE_SURGING_STRIKES, target: opponentLeft);
            MOVE(playerRight, MOVE_CELEBRATE);
            EXPECT_SWITCH(opponentRight, 2);
        }
    } SCENE {
        ABILITY_POPUP(opponentRight, ABILITY_STORM_DRAIN);
    } THEN {
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

AI_DOUBLE_BATTLE_TEST("CustomPassive AI: Doubles avoids priority move into revealed passive Dazzling")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT);
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_TELEPATHY);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_2, ABILITY_TELEPATHY);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_3, ABILITY_TELEPATHY);
        PLAYER(SPECIES_GARDEVOIR) { Level(50); Ability(ABILITY_TELEPATHY); MaxHP(400); HP(400); Speed(30); Moves(MOVE_CELEBRATE); }
        PLAYER(SPECIES_WOBBUFFET) { Level(50); Ability(ABILITY_TELEPATHY); MaxHP(400); HP(400); Speed(30); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_WOBBUFFET) { Level(50); Ability(ABILITY_TELEPATHY); Attack(100); Speed(100); Moves(MOVE_EXTREME_SPEED, MOVE_TACKLE); }
        OPPONENT(SPECIES_WOBBUFFET) { Level(50); Ability(ABILITY_TELEPATHY); MaxHP(400); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
    } WHEN {
        TURN {
            MOVE(playerLeft, MOVE_CELEBRATE);
            MOVE(playerRight, MOVE_CELEBRATE);
            EXPECT_MOVE(opponentLeft, MOVE_EXTREME_SPEED);
        }
        TURN {
            MOVE(playerLeft, MOVE_CELEBRATE);
            MOVE(playerRight, MOVE_CELEBRATE);
            EXPECT_MOVE(opponentLeft, MOVE_TACKLE);
        }
    } SCENE {
        ABILITY_POPUP(playerLeft, ABILITY_DAZZLING);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TACKLE, opponentLeft);
    } THEN {
        EXPECT_EQ(CustomPassive_IsBattlerRevealed(BattlerIdFromMon(playerLeft)), TRUE);
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

AI_SINGLE_BATTLE_TEST("CustomPassive AI: PpStallReduction detects bench passive Levitate when activeMask is zero")
{
    PASSES_RANDOMLY(PP_STALL_DISREGARD_MOVE_PERCENTAGE, 100, RNG_AI_PP_STALL_DISREGARD_MOVE);
    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT | AI_FLAG_PP_STALL_PREVENTION);
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_REGENERATOR); MaxHP(400); HP(400); Defense(250); Speed(50); Moves(MOVE_CELEBRATE); }
        PLAYER(SPECIES_JIRACHI) { Ability(ABILITY_SERENE_GRACE); MaxHP(400); HP(400); Defense(250); Speed(50); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_REGENERATOR); MaxHP(400); HP(400); Attack(100); Speed(100); Moves(MOVE_EARTHQUAKE, MOVE_BODY_SLAM); }
    } WHEN {
        TURN {
            SWITCH(player, 1);
            EXPECT_MOVE(opponent, MOVE_EARTHQUAKE);
        }
        TURN {
            SWITCH(player, 0);
            EXPECT_MOVE(opponent, MOVE_BODY_SLAM);
        }
        TURN {
            MOVE(player, MOVE_CELEBRATE);
            EXPECT_MOVE(opponent, MOVE_BODY_SLAM);
        }
    } THEN {
        EXPECT_EQ(CustomPassive_AiHasActivePassives(), FALSE);
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

AI_DOUBLE_BATTLE_TEST("CustomPassive AI: PpStallReduction does not leak B_BATTLER_0 passive Levitate onto grounded bench stall mon")
{
    GIVEN {
        WITH_CONFIG(AI_REVERSE_BATTLER_LOGIC_ORDER_CHANCE, 0);
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT | AI_FLAG_OMNISCIENT | AI_FLAG_PP_STALL_PREVENTION);
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_TELEPATHY);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_TELEPATHY);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_2, ABILITY_TELEPATHY);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_3, ABILITY_TELEPATHY);
        PLAYER(SPECIES_METANG) { Ability(ABILITY_CLEAR_BODY); MaxHP(200); HP(200); Defense(300); SpDefense(50); Speed(50); Moves(MOVE_CELEBRATE); }
        PLAYER(SPECIES_ARCANINE) { Ability(ABILITY_FLASH_FIRE); MaxHP(400); HP(160); Defense(100); SpDefense(300); Speed(120); Moves(MOVE_PROTECT, MOVE_SOFT_BOILED, MOVE_CELEBRATE); }
        PLAYER(SPECIES_SNORLAX) { Ability(ABILITY_IMMUNITY); MaxHP(400); HP(400); Defense(300); SpDefense(300); Speed(50); Moves(MOVE_CELEBRATE); }
        PLAYER(SPECIES_JIRACHI) { Ability(ABILITY_SERENE_GRACE); MaxHP(400); HP(400); Defense(300); SpDefense(300); Speed(50); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); MaxHP(400); HP(400); Attack(120); Speed(90); Moves(MOVE_HIGH_HORSEPOWER, MOVE_STRENGTH); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); MaxHP(400); HP(400); SpAttack(200); Speed(110); Moves(MOVE_SHADOW_BALL); }
    } WHEN {
        TURN {
            // Turn 1: playerLeft (Metang) switches into grounded Snorlax (slot 2) to absorb Shadow Ball and record playerStallMons[2] > 0,
            // while playerRight protects against opponentLeft's High Horsepower KO attempt.
            SWITCH(playerLeft, 2);
            MOVE(playerRight, MOVE_PROTECT);
            EXPECT_MOVE(opponentLeft, MOVE_HIGH_HORSEPOWER, target: playerRight);
            EXPECT_MOVE(opponentRight, MOVE_SHADOW_BALL, target: playerLeft);
        }
        TURN {
            // Turn 2: playerLeft switches cleanly to Raichu (slot 3, passive Levitate) untouched (playerStallMons[3] stays 0),
            // while faster Arcanine heals with Soft-Boiled before absorbing High Horsepower.
            SWITCH(playerLeft, 3);
            MOVE(playerRight, MOVE_SOFT_BOILED);
            EXPECT_MOVE(opponentLeft, MOVE_HIGH_HORSEPOWER, target: playerRight);
        }
        TURN {
            // Turn 3: B_BATTLER_0 has passive Levitate and bench Snorlax (slot 2) has stall credit;
            // PpStallReduction must NOT leak B_BATTLER_0 Levitate onto grounded Snorlax when scoring High Horsepower vs playerRight.
            MOVE(playerLeft, MOVE_CELEBRATE);
            MOVE(playerRight, MOVE_PROTECT);
            SCORE_GT(opponentLeft, MOVE_HIGH_HORSEPOWER, MOVE_STRENGTH, target: playerRight);
            EXPECT_MOVE(opponentLeft, MOVE_HIGH_HORSEPOWER, target: playerRight);
        }
    } SCENE {
        MESSAGE("It doesn't affect Snorlax…");
        ANIMATION(ANIM_TYPE_MOVE, MOVE_HIGH_HORSEPOWER, opponentLeft);
    } THEN {
        EXPECT_GT(gAiBattleData->playerStallMons[PARTY_SLOT_2], 0u);
        EXPECT_EQ(gAiBattleData->playerStallMons[PARTY_SLOT_3], 0u);
        EXPECT_EQ(CustomPassive_AiGetPassive(BattlerIdFromMon(playerLeft)), ABILITY_LEVITATE);
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

AI_SINGLE_BATTLE_TEST("CustomPassive AI: simulated bench lookup on player battler hides unrevealed passive and raw Ability Shield")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT | AI_FLAG_SMART_SWITCHING | AI_FLAG_SMART_MON_CHOICES | AI_FLAG_PREDICT_SWITCH);
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_TELEPATHY);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_TELEPATHY);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Moves(MOVE_CELEBRATE); }
        PLAYER(SPECIES_RAICHU) { Ability(ABILITY_STATIC); Item(ITEM_ABILITY_SHIELD); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Moves(MOVE_CELEBRATE); }
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); }
    } THEN {
        enum BattlerId playerId = BattlerIdFromMon(player);
        enum BattlerId oppId = BattlerIdFromMon(opponent);
        struct BattlePokemon savedMon = gBattleMons[playerId];
        enum PartySlot savedSlot = gBattlerPartyIndexes[playerId];

        SetAiLogicDataForTurn(gAiLogicData);

        // Stage benched player Raichu in simulated mode (as during AI_FLAG_PREDICT_SWITCH).
        PokemonToBattleMon(&gParties[B_TRAINER_PLAYER][PARTY_SLOT_1], &gBattleMons[playerId]);
        gBattlerPartyIndexes[playerId] = PARTY_SLOT_1;
        CustomPassive_AiSetSimulatedMode(playerId, TRUE);

        // Unrevealed player bench passive must stay strictly hidden.
        EXPECT_EQ(AI_DecideKnownPassiveForTurn(playerId, ABILITY_STATIC), ABILITY_NONE);
        EXPECT_EQ(AI_ResolveBenchPassive(playerId, PARTY_SLOT_1, SPECIES_RAICHU, ABILITY_STATIC, &gParties[B_TRAINER_PLAYER][PARTY_SLOT_1]), ABILITY_NONE);

        // Once publicly observed on slot 1, simulated mode returns Motor Drive without Neutralizing Gas.
        CustomPassive_SyncBattler(playerId, SPECIES_RAICHU);
        CustomPassive_MarkBattlerRevealed(playerId);
        EXPECT_EQ(AI_DecideKnownPassiveForTurn(playerId, ABILITY_STATIC), ABILITY_MOTOR_DRIVE);

        // Under field Neutralizing Gas, unrecorded raw player Ability Shield must NOT bypass suppression.
        gBattleMons[oppId].ability = ABILITY_NEUTRALIZING_GAS;
        gAiLogicData->abilities[oppId] = ABILITY_NEUTRALIZING_GAS;
        gAiPartyData->mons[B_SIDE_PLAYER][PARTY_SLOT_1].holdEffect = HOLD_EFFECT_NONE;
        EXPECT_EQ(AI_DecideKnownPassiveForTurn(playerId, ABILITY_STATIC), ABILITY_NONE);
        EXPECT_EQ(AI_ResolveBenchPassive(playerId, PARTY_SLOT_1, SPECIES_RAICHU, ABILITY_STATIC, &gParties[B_TRAINER_PLAYER][PARTY_SLOT_1]), ABILITY_NONE);

        // Once Ability Shield is recorded in AI party memory, Neutralizing Gas no longer suppresses Motor Drive.
        gAiPartyData->mons[B_SIDE_PLAYER][PARTY_SLOT_1].holdEffect = HOLD_EFFECT_ABILITY_SHIELD;
        EXPECT_EQ(AI_DecideKnownPassiveForTurn(playerId, ABILITY_STATIC), ABILITY_MOTOR_DRIVE);

        CustomPassive_AiSetSimulatedMode(playerId, FALSE);
        gBattlerPartyIndexes[playerId] = savedSlot;
        gBattleMons[playerId] = savedMon;
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

AI_SINGLE_BATTLE_TEST("CustomPassive AI: BattleAI_DoAIProcessing_PredictedSwitchin does not carry outgoing active passive onto incoming mon")
{
    PASSES_RANDOMLY(5, 10, RNG_AI_PREDICT_SWITCH);
    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_TRY_TO_FAINT | AI_FLAG_CHECK_VIABILITY | AI_FLAG_OMNISCIENT | AI_FLAG_SMART_SWITCHING | AI_FLAG_SMART_MON_CHOICES | AI_FLAG_PREDICT_SWITCH | AI_FLAG_PREDICT_INCOMING_MON);
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_WATER_ABSORB);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_TELEPATHY);
        PLAYER(SPECIES_CLEFABLE) { Ability(ABILITY_CUTE_CHARM); MaxHP(400); HP(400); Defense(300); Speed(50); Moves(MOVE_PSYCHIC); }
        PLAYER(SPECIES_CONKELDURR) { Ability(ABILITY_GUTS); MaxHP(400); HP(400); Defense(200); Attack(200); Speed(150); Moves(MOVE_HAMMER_ARM); }
        OPPONENT(SPECIES_SHARPEDO) { Ability(ABILITY_ROUGH_SKIN); MaxHP(120); HP(120); Attack(150); Defense(50); Speed(100); Moves(MOVE_PURSUIT, MOVE_WATERFALL, MOVE_STRENGTH); }
    } WHEN {
        TURN {
            SWITCH(player, 1);
            SCORE_GT(opponent, MOVE_WATERFALL, MOVE_STRENGTH);
            EXPECT_MOVE(opponent, MOVE_WATERFALL);
        }
    } THEN {
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

AI_DOUBLE_BATTLE_TEST("CustomPassive AI: Doubles disruption B2 respects partner Water offense for passive Drought setter")
{
    bool32 partnerHasWaterMove;

    PARAMETRIZE { partnerHasWaterMove = FALSE; }
    PARAMETRIZE { partnerHasWaterMove = TRUE; }

    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT | AI_FLAG_SMART_SWITCHING | AI_FLAG_SMART_MON_CHOICES | AI_FLAG_OMNISCIENT);
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_TELEPATHY);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_TELEPATHY);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_2, ABILITY_TELEPATHY);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_3, ABILITY_TELEPATHY);
        PLAYER(SPECIES_PELIPPER) { Level(50); Ability(ABILITY_DRIZZLE); Speed(110); Moves(MOVE_SURF); }
        PLAYER(SPECIES_SNORLAX) { Level(50); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_SNORLAX) { Level(50); HP(400); Speed(50); Moves(MOVE_BODY_SLAM); }
        if (partnerHasWaterMove)
            OPPONENT(SPECIES_MILOTIC) { Level(50); Ability(ABILITY_MARVEL_SCALE); HP(400); Speed(90); Moves(MOVE_SCALD); }
        else
            OPPONENT(SPECIES_VENUSAUR) { Level(50); Ability(ABILITY_CHLOROPHYLL); HP(400); Speed(90); Moves(MOVE_ENERGY_BALL); }
        OPPONENT(SPECIES_SUNKERN) { Level(50); Ability(ABILITY_FLAME_BODY); HP(300); SpDefense(250); Speed(50); Moves(MOVE_FLAMETHROWER, MOVE_SOLAR_BEAM); }
    } WHEN {
        if (partnerHasWaterMove)
        {
            TURN {
                MOVE(playerLeft, MOVE_SURF);
                MOVE(playerRight, MOVE_CELEBRATE);
                EXPECT_MOVE(opponentLeft, MOVE_BODY_SLAM);
            }
        }
        else
        {
            TURN {
                MOVE(playerLeft, MOVE_SURF);
                MOVE(playerRight, MOVE_CELEBRATE);
                EXPECT_SWITCH(opponentLeft, 2);
            }
        }
    } SCENE {
        if (!partnerHasWaterMove)
            ABILITY_POPUP(opponentLeft, ABILITY_DROUGHT);
        else
            NOT ABILITY_POPUP(opponentLeft, ABILITY_DROUGHT);
    } THEN {
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

AI_DOUBLE_BATTLE_TEST("CustomPassive AI: Doubles disruption B3 respects partner priority conflict for passive Psychic Surge setter")
{
    bool32 partnerReliesOnPriority;

    PARAMETRIZE { partnerReliesOnPriority = FALSE; }
    PARAMETRIZE { partnerReliesOnPriority = TRUE; }

    GIVEN {
        WITH_CONFIG(AI_REVERSE_BATTLER_LOGIC_ORDER_CHANCE, 0);
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT | AI_FLAG_SMART_SWITCHING | AI_FLAG_SMART_MON_CHOICES | AI_FLAG_OMNISCIENT);
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_TELEPATHY);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_TELEPATHY);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_2, ABILITY_TELEPATHY);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_3, ABILITY_TELEPATHY);
        PLAYER(SPECIES_RILLABOOM) { Level(50); Ability(ABILITY_GRASSY_SURGE); Speed(110); Moves(MOVE_GRASSY_GLIDE); }
        PLAYER(SPECIES_SNORLAX) { Level(50); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_SNORLAX) { Level(50); HP(400); Speed(50); Moves(MOVE_BODY_SLAM); }
        if (partnerReliesOnPriority)
            OPPONENT(SPECIES_INCINEROAR) { Level(50); Ability(ABILITY_BLAZE); HP(399); Speed(80); Moves(MOVE_FAKE_OUT, MOVE_FLARE_BLITZ); }
        else
            OPPONENT(SPECIES_INCINEROAR) { Level(50); Ability(ABILITY_BLAZE); HP(400); Speed(80); Moves(MOVE_FLARE_BLITZ); }
        OPPONENT(SPECIES_SLOWBRO_GALAR) { Level(50); Ability(ABILITY_QUICK_DRAW); HP(300); Defense(250); Speed(95); Moves(MOVE_PSYCHIC); }
    } WHEN {
        if (partnerReliesOnPriority)
        {
            TURN {
                MOVE(playerLeft, MOVE_GRASSY_GLIDE);
                MOVE(playerRight, MOVE_CELEBRATE);
                EXPECT_MOVE(opponentLeft, MOVE_BODY_SLAM);
            }
        }
        else
        {
            TURN {
                MOVE(playerLeft, MOVE_GRASSY_GLIDE);
                MOVE(playerRight, MOVE_CELEBRATE);
                EXPECT_SWITCH(opponentLeft, 2);
            }
        }
    } SCENE {
        if (!partnerReliesOnPriority)
            ABILITY_POPUP(opponentLeft, ABILITY_PSYCHIC_SURGE);
        else
            NOT ABILITY_POPUP(opponentLeft, ABILITY_PSYCHIC_SURGE);
    } THEN {
        EXPECT_EQ((u32)gFieldTimers.terrain, partnerReliesOnPriority ? B_TERRAIN_GRASSY : B_TERRAIN_PSYCHIC);
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

AI_DOUBLE_BATTLE_TEST("CustomPassive AI: Doubles EstimateFoeThreatPct treats passive Wind Rider as immune to Springtide Storm")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT | AI_FLAG_SMART_SWITCHING | AI_FLAG_SMART_MON_CHOICES | AI_FLAG_OMNISCIENT);
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_TELEPATHY);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_TELEPATHY);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_2, ABILITY_TELEPATHY);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_3, ABILITY_TELEPATHY);
        PLAYER(SPECIES_ENAMORUS) { Level(50); Ability(ABILITY_CUTE_CHARM); SpAttack(200); Speed(160); Moves(MOVE_SPRINGTIDE_STORM); }
        PLAYER(SPECIES_SNORLAX) { Level(50); HP(400); Speed(50); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_MACHAMP) { Level(50); Ability(ABILITY_GUTS); HP(140); SpDefense(60); Speed(50); Moves(MOVE_TACKLE); }
        OPPONENT(SPECIES_SNORLAX) { Level(50); HP(400); Speed(50); Moves(MOVE_BODY_SLAM); }
        OPPONENT(SPECIES_DRAGONITE) { Level(50); Ability(ABILITY_INNER_FOCUS); Speed(80); Moves(MOVE_IRON_HEAD); }
    } WHEN {
        TURN {
            MOVE(playerLeft, MOVE_SPRINGTIDE_STORM);
            MOVE(playerRight, MOVE_CELEBRATE);
            EXPECT_SWITCH(opponentLeft, 2);
        }
    } SCENE {
        ABILITY_POPUP(opponentLeft, ABILITY_WIND_RIDER);
    } THEN {
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

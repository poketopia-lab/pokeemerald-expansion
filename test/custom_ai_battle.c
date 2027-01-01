#include "global.h"
#include "battle.h"
#include "battle_ai_record.h"
#include "battle_controllers.h"
#include "battle_gimmick.h"
#include "battle_interface.h"
#include "malloc.h"
#include "pokemon.h"
#include "constants/abilities.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/pokemon.h"
#include "constants/species.h"
#include "custom/ai_battle.h"
#include "custom/balance.h"
#include "custom/colosseum.h"
#include "custom/mgba_ext.h"
#include "custom/passive.h"
#include "custom/save_data.h"
#include "test/test.h"

#if CUSTOM_MGBA_EXT

static bool32 RangesOverlap(uintptr_t aStart, size_t aSize, uintptr_t bStart, size_t bSize)
{
    uintptr_t aEnd = aStart + aSize;
    uintptr_t bEnd = bStart + bSize;
    return (aStart < bEnd) && (bStart < aEnd);
}

TEST("CustomAiBattle: HPTL constants and 464 B ABI layout")
{
    EXPECT_EQ(CUSTOM_MGBA_CMD_AI_BATTLE_V1, 0x0016u);
    EXPECT_EQ(CUSTOM_MGBA_AI_BATTLE_MAGIC, 0x4C545048u);
    EXPECT_EQ(CUSTOM_MGBA_EXT_CAP_HEADLESS_SYNC, (1u << 0));

    EXPECT_EQ(CUSTOM_MGBA_AIB_OP_INIT, 0u);
    EXPECT_EQ(CUSTOM_MGBA_AIB_OP_SYNC_SELF, 1u);
    EXPECT_EQ(CUSTOM_MGBA_AIB_OP_OBSERVE_EVENTS, 2u);
    EXPECT_EQ(CUSTOM_MGBA_AIB_OP_THINK_START, 3u);
    EXPECT_EQ(CUSTOM_MGBA_AIB_OP_THINK_POLL, 4u);

    EXPECT_EQ(CUSTOM_MGBA_AIB_REQ_ASYNC, 0u);
    EXPECT_EQ(CUSTOM_MGBA_AIB_REQ_SYNC_BLOCKING, 1u);

    EXPECT_EQ(CUSTOM_MGBA_AIB_STATUS_PENDING, 0u);
    EXPECT_EQ(CUSTOM_MGBA_AIB_STATUS_OK, 1u);
    EXPECT_EQ(CUSTOM_MGBA_AIB_STATUS_TIMEOUT_BEST, 2u);
    EXPECT_EQ(CUSTOM_MGBA_AIB_STATUS_ERR_INVALID, 3u);
    EXPECT_EQ(CUSTOM_MGBA_AIB_STATUS_ERR_NO_DB, 4u);

    EXPECT_EQ(CUSTOM_MGBA_AIB_INIT_FLAG_FAST_HEADLESS, (1u << 0));

    EXPECT_EQ(sizeof(struct CustomMgbaAiBattleSelfMon), 44u);
    EXPECT_EQ(sizeof(struct CustomMgbaAiBattleEvent), 16u);
    EXPECT_EQ(sizeof(struct CustomMgbaAiBattleActiveSlot), 48u);
    EXPECT_EQ(sizeof(struct CustomMgbaAiBattleDecision), 8u);
    EXPECT_EQ(sizeof(((struct CustomMgbaAiBattlePacket *)0)->payload), 400u);
    EXPECT_EQ(sizeof(struct CustomMgbaAiBattlePacket), 464u);

    EXPECT_EQ(offsetof(struct CustomMgbaAiBattlePacket, payload), 0x010u);
    EXPECT_EQ(offsetof(struct CustomMgbaAiBattlePacket, outDecisions), 0x1A0u);
    EXPECT_EQ(offsetof(struct CustomMgbaAiBattlePacket, outBestScore), 0x1B0u);
    EXPECT_EQ(offsetof(struct CustomMgbaAiBattlePacket, outNodesEvaluated), 0x1B4u);
    EXPECT_EQ(offsetof(struct CustomMgbaAiBattlePacket, outElapsedMs), 0x1B8u);
    EXPECT_EQ(offsetof(struct CustomMgbaAiBattlePacket, outSearchDepth), 0x1BAu);
    EXPECT_EQ(offsetof(struct CustomMgbaAiBattlePacket, outFallbackUsed), 0x1BBu);
    EXPECT_EQ(offsetof(struct CustomMgbaAiBattlePacket, outResultReserved), 0x1BCu);
}

TEST("CustomAiBattle: independent EWRAM buffer does not overlap modal or HUD buffers")
{
    struct CustomMgbaAiBattlePacket *aiBuf = CustomMgbaExt_GetAiBattleBuf();
    uintptr_t aiAddr = (uintptr_t)aiBuf;
    size_t aiSize = sizeof(*aiBuf);

    EXPECT_NE(aiBuf, NULL);
    EXPECT_EQ(CustomMgbaExt_GetAiBattleBuf(), aiBuf);

    /* Must not share memory with sCustomMgbaModalBuf (HPT2/HPTB/HPTK). */
    EXPECT_EQ(RangesOverlap(aiAddr, aiSize,
        (uintptr_t)CustomMgbaExt_GetLastEditorPacket(),
        sizeof(struct CustomMgbaTeamEditorPacket)), FALSE);
    EXPECT_EQ(RangesOverlap(aiAddr, aiSize,
        (uintptr_t)CustomMgbaExt_GetLastAiSelectPacket(),
        sizeof(struct CustomMgbaAiSelectPacket)), FALSE);
    EXPECT_EQ(RangesOverlap(aiAddr, aiSize,
        (uintptr_t)CustomMgbaExt_GetLastPokedexPacket(),
        sizeof(struct CustomMgbaPokedexPacket)), FALSE);

    /* Must also remain disjoint from persistent preview/battle HUD/message buffers. */
    EXPECT_EQ(RangesOverlap(aiAddr, aiSize,
        (uintptr_t)CustomMgbaExt_GetLastPacket(),
        sizeof(struct CustomMgbaExtPacket)), FALSE);
    EXPECT_EQ(RangesOverlap(aiAddr, aiSize,
        (uintptr_t)CustomMgbaExt_GetLastBattleHudPacket(),
        sizeof(struct CustomMgbaBattleHudPacket)), FALSE);
    EXPECT_EQ(RangesOverlap(aiAddr, aiSize,
        (uintptr_t)CustomMgbaExt_GetLastBattleUiPacket(),
        sizeof(struct CustomMgbaBattleUiPacket)), FALSE);
    EXPECT_EQ(RangesOverlap(aiAddr, aiSize,
        (uintptr_t)CustomMgbaExt_GetLastBattleMsgPacket(),
        sizeof(struct CustomMgbaBattleMsgPacket)), FALSE);
}

TEST("CustomAiBattle: safe stock mGBA defaults for headless sync and RPC")
{
    struct CustomMgbaAiBattlePacket *aiBuf = CustomMgbaExt_GetAiBattleBuf();
    struct CustomMgbaAiBattlePacket local;
    u32 seq1;

    /* Stock mgba-rom-test has no Poketopia MMIO extension. */
    EXPECT_EQ(CustomMgbaExt_IsHeadlessSyncMode(), FALSE);
    EXPECT_EQ(CustomMgbaExt_SendAiBattleRpc(NULL), FALSE);

    memset(aiBuf, 0, sizeof(*aiBuf));
    aiBuf->opCode = CUSTOM_MGBA_AIB_OP_INIT;
    aiBuf->reqMode = CUSTOM_MGBA_AIB_REQ_ASYNC;
    aiBuf->outStatus = 0x7Fu;
    aiBuf->outBestScore = 1234;

    EXPECT_EQ(CustomMgbaExt_SendAiBattleRpc(aiBuf), FALSE);
    EXPECT_EQ(aiBuf->magic, CUSTOM_MGBA_AI_BATTLE_MAGIC);
    EXPECT_EQ(aiBuf->version, CUSTOM_MGBA_EXT_ABI_VERSION);
    EXPECT_EQ(aiBuf->commandId, CUSTOM_MGBA_CMD_AI_BATTLE_V1);
    EXPECT_NE(aiBuf->sequence, 0u);
    EXPECT_EQ(aiBuf->outStatus, CUSTOM_MGBA_AIB_STATUS_PENDING);
    EXPECT_EQ(aiBuf->outBestScore, 0);
    seq1 = aiBuf->sequence;

    memset(&local, 0, sizeof(local));
    local.opCode = CUSTOM_MGBA_AIB_OP_THINK_START;
    local.reqMode = CUSTOM_MGBA_AIB_REQ_SYNC_BLOCKING;
    EXPECT_EQ(CustomMgbaExt_SendAiBattleRpc(&local), FALSE);
    EXPECT_EQ(local.magic, CUSTOM_MGBA_AI_BATTLE_MAGIC);
    EXPECT_EQ(local.version, CUSTOM_MGBA_EXT_ABI_VERSION);
    EXPECT_EQ(local.commandId, CUSTOM_MGBA_CMD_AI_BATTLE_V1);
    EXPECT_EQ(local.sequence, seq1 + 1u);
    EXPECT_EQ(local.outStatus, CUSTOM_MGBA_AIB_STATUS_PENDING);
}

struct AiBattleTestFixture
{
    struct CustomSaveData savedCustom;
    struct BattleStruct *savedBattleStruct;
    struct BattleStruct *testBattleStruct;
    struct Pokemon savedPlayerParty[PARTY_SIZE];
    struct Pokemon savedOpponentParty[PARTY_SIZE];
    struct BattlePokemon savedBattleMons[MAX_BATTLERS_COUNT];
    u32 savedBattleTypeFlags;
    u16 savedBattleWeather;
    struct FieldTimer savedFieldTimers;
    struct SideTimer savedSideTimers[NUM_BATTLE_SIDES];
    u8 savedBattlersCount;
    u8 savedPlayerCount;
    u8 savedOpponentCount;
    u8 savedPositions[MAX_BATTLERS_COUNT];
    enum PartySlot savedPartyIndexes[MAX_BATTLERS_COUNT];
    u16 savedTurnCounter;
    u8 savedAbsentFlags;
};

static struct AiBattleTestFixture *SetupAiBattleFixture(void)
{
    struct AiBattleTestFixture *fx = AllocZeroed(sizeof(*fx));
    u8 level = 50u;
    u16 itemScarf = ITEM_CHOICE_SCARF;
    u16 hp173 = 173u;
    u16 maxHp200 = 200u;
    u16 hp120 = 120u;
    u16 maxHp150 = 150u;
    u16 moveEq = MOVE_EARTHQUAKE;
    u16 moveTb = MOVE_THUNDERBOLT;
    u8 pp10 = 10u;
    u8 abilityIdx0 = 0u;

    fx->savedCustom = gSaveBlock3Ptr->custom;
    fx->testBattleStruct = AllocZeroed(sizeof(*fx->testBattleStruct));
    fx->savedBattleStruct = gBattleStruct;
    fx->savedBattleTypeFlags = gBattleTypeFlags;
    fx->savedBattleWeather = gBattleWeather;
    fx->savedFieldTimers = gFieldTimers;
    memcpy(fx->savedSideTimers, gSideTimers, sizeof(fx->savedSideTimers));
    fx->savedBattlersCount = gBattlersCount;
    fx->savedPlayerCount = gPartiesCount[B_TRAINER_PLAYER];
    fx->savedOpponentCount = gPartiesCount[B_TRAINER_OPPONENT_A];
    memcpy(fx->savedPlayerParty, gParties[B_TRAINER_PLAYER], sizeof(fx->savedPlayerParty));
    memcpy(fx->savedOpponentParty, gParties[B_TRAINER_OPPONENT_A], sizeof(fx->savedOpponentParty));
    memcpy(fx->savedBattleMons, gBattleMons, sizeof(fx->savedBattleMons));
    memcpy(fx->savedPositions, gBattlerPositions, sizeof(fx->savedPositions));
    memcpy(fx->savedPartyIndexes, gBattlerPartyIndexes, sizeof(fx->savedPartyIndexes));
    fx->savedTurnCounter = gBattleTurnCounter;
    fx->savedAbsentFlags = gAbsentBattlerFlags;

    gBattleStruct = fx->testBattleStruct;
    gBattleTypeFlags = BATTLE_TYPE_TRAINER;
    gBattleWeather = B_WEATHER_NONE;
    memset(&gFieldTimers, 0, sizeof(gFieldTimers));
    memset(gSideTimers, 0, sizeof(gSideTimers));
    gBattlersCount = 2u;
    gBattlerPositions[B_BATTLER_0] = B_POSITION_PLAYER_LEFT;
    gBattlerPositions[B_BATTLER_1] = B_POSITION_OPPONENT_LEFT;
    gBattlerPartyIndexes[B_BATTLER_0] = 0u;
    gBattlerPartyIndexes[B_BATTLER_1] = 0u;
    gBattleTurnCounter = 1u;
    gAbsentBattlerFlags = 0u;

    memset(gParties[B_TRAINER_PLAYER], 0, sizeof(fx->savedPlayerParty));
    memset(gParties[B_TRAINER_OPPONENT_A], 0, sizeof(fx->savedOpponentParty));
    memset(gBattleMons, 0, sizeof(fx->savedBattleMons));

    CreateMonWithIVs(&gParties[B_TRAINER_PLAYER][0], SPECIES_GARCHOMP, level, 0x12345678u, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
    SetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_HELD_ITEM, &itemScarf);
    SetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_MOVE1, &moveEq);
    SetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_PP1, &pp10);
    SetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_HP, &hp173);
    SetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_MAX_HP, &maxHp200);
    SetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_ABILITY_NUM, &abilityIdx0);

    CreateMonWithIVs(&gParties[B_TRAINER_PLAYER][1], SPECIES_ARCEUS_FIRE, level, 0x12345678u, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
    CreateMonWithIVs(&gParties[B_TRAINER_PLAYER][2], SPECIES_SILVALLY_WATER, level, 0x12345678u, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
    gPartiesCount[B_TRAINER_PLAYER] = 3u;

    CreateMonWithIVs(&gParties[B_TRAINER_OPPONENT_A][0], SPECIES_PIKACHU, level, 0x12345678u, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
    SetMonData(&gParties[B_TRAINER_OPPONENT_A][0], MON_DATA_HP, &hp120);
    SetMonData(&gParties[B_TRAINER_OPPONENT_A][0], MON_DATA_MAX_HP, &maxHp150);
    SetMonData(&gParties[B_TRAINER_OPPONENT_A][0], MON_DATA_MOVE2, &moveTb);
    SetMonData(&gParties[B_TRAINER_OPPONENT_A][0], MON_DATA_PP2, &pp10);
    CreateMonWithIVs(&gParties[B_TRAINER_OPPONENT_A][1], SPECIES_CHARIZARD, level, 0x12345678u, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
    SetMonData(&gParties[B_TRAINER_OPPONENT_A][1], MON_DATA_HP, &hp120);
    SetMonData(&gParties[B_TRAINER_OPPONENT_A][1], MON_DATA_MAX_HP, &maxHp150);
    gPartiesCount[B_TRAINER_OPPONENT_A] = 2u;

    gBattleMons[B_BATTLER_0].species = SPECIES_GARCHOMP;
    gBattleMons[B_BATTLER_0].level = level;
    gBattleMons[B_BATTLER_0].ability = ABILITY_INTIMIDATE;
    gBattleMons[B_BATTLER_0].item = ITEM_CHOICE_SCARF;
    gBattleMons[B_BATTLER_0].moves[0] = MOVE_EARTHQUAKE;
    gBattleMons[B_BATTLER_0].hp = 173u;
    gBattleMons[B_BATTLER_0].maxHP = 200u;
    gBattleMons[B_BATTLER_0].volatiles.substitute = 1u;
    gBattleMons[B_BATTLER_0].volatiles.substituteHP = 50u;
    gBattleStruct->choicedMove[B_BATTLER_0] = MOVE_EARTHQUAKE;

    gBattleMons[B_BATTLER_1].species = SPECIES_PIKACHU;
    gBattleMons[B_BATTLER_1].level = level;
    gBattleMons[B_BATTLER_1].ability = ABILITY_STATIC;
    gBattleMons[B_BATTLER_1].item = ITEM_LIGHT_BALL;
    gBattleMons[B_BATTLER_1].moves[1] = MOVE_THUNDERBOLT;
    gBattleMons[B_BATTLER_1].pp[1] = 10u;
    gBattleMons[B_BATTLER_1].hp = 120u;
    gBattleMons[B_BATTLER_1].maxHP = 150u;

    CustomAiBattle_ResetHostBridgeForTest();
#if CUSTOM_PASSIVE_ABILITY
    CustomPassive_ResetBattleState();
    CustomPassive_ClearBattleOppEligibleMask();
    CustomPassive_ClearBattleStartPassiveOverridesForTest();
#endif
    return fx;
}

static void TeardownAiBattleFixture(struct AiBattleTestFixture *fx)
{
    CustomAiBattle_ResetHostBridgeForTest();
#if CUSTOM_PASSIVE_ABILITY
    CustomPassive_ResetBattleState();
    CustomPassive_ClearBattleOppEligibleMask();
    CustomPassive_ClearBattleStartPassiveOverridesForTest();
#endif
    gSaveBlock3Ptr->custom = fx->savedCustom;
    gBattleStruct = fx->savedBattleStruct;
    gBattleTypeFlags = fx->savedBattleTypeFlags;
    gBattleWeather = fx->savedBattleWeather;
    gFieldTimers = fx->savedFieldTimers;
    memcpy(gSideTimers, fx->savedSideTimers, sizeof(fx->savedSideTimers));
    gBattlersCount = fx->savedBattlersCount;
    gPartiesCount[B_TRAINER_PLAYER] = fx->savedPlayerCount;
    gPartiesCount[B_TRAINER_OPPONENT_A] = fx->savedOpponentCount;
    memcpy(gParties[B_TRAINER_PLAYER], fx->savedPlayerParty, sizeof(fx->savedPlayerParty));
    memcpy(gParties[B_TRAINER_OPPONENT_A], fx->savedOpponentParty, sizeof(fx->savedOpponentParty));
    memcpy(gBattleMons, fx->savedBattleMons, sizeof(fx->savedBattleMons));
    memcpy(gBattlerPositions, fx->savedPositions, sizeof(fx->savedPositions));
    memcpy(gBattlerPartyIndexes, fx->savedPartyIndexes, sizeof(fx->savedPartyIndexes));
    gBattleTurnCounter = fx->savedTurnCounter;
    gAbsentBattlerFlags = fx->savedAbsentFlags;
    Free(fx->testBattleStruct);
    Free(fx);
}

TEST("CustomAiBattle: non-peeking OP_INIT and OP_THINK_START redact player secrets and exact HP")
{
    struct AiBattleTestFixture *fx = SetupAiBattleFixture();
    struct CustomMgbaAiBattlePacket initPkt;
    struct CustomMgbaAiBattlePacket thinkPkt;

    CustomAiBattle_BuildInitPacketForTest(&initPkt);
    EXPECT_EQ(initPkt.opCode, CUSTOM_MGBA_AIB_OP_INIT);
    EXPECT_EQ(initPkt.payload.init.oppCount, 3u);
    EXPECT_EQ(initPkt.payload.init.selfCount, 2u);
    EXPECT_EQ(initPkt.payload.init.oppSpecies[0], SPECIES_GARCHOMP);
    EXPECT_EQ(initPkt.payload.init.oppLevel[0], 50u);
    EXPECT_EQ(initPkt.payload.init.oppPublicPassive[0], 0u);
    EXPECT_EQ(initPkt.payload.init.oppRevealPolicy[1], TYPE_DISPLAY_HIDDEN);
    EXPECT_EQ(initPkt.payload.init.oppSpecies[1], GetBaseSpecies(SPECIES_ARCEUS_FIRE));
    EXPECT_EQ(initPkt.payload.init.oppType1[1], TYPE_NONE);
    EXPECT_EQ(initPkt.payload.init.oppType2[1], TYPE_NONE);
    EXPECT_EQ(initPkt.payload.init.oppPublicPassive[1], 0u);
    EXPECT_EQ(initPkt.payload.init.oppRevealPolicy[2], TYPE_DISPLAY_BASE_ONLY);
    EXPECT_EQ(initPkt.payload.init.oppSpecies[2], GetBaseSpecies(SPECIES_SILVALLY_WATER));
    EXPECT_EQ(initPkt.payload.init.oppType1[2], TYPE_NORMAL);
    EXPECT_EQ(initPkt.payload.init.oppType2[2], TYPE_NORMAL);
    EXPECT_EQ(initPkt.payload.init.oppPublicPassive[2], 0u);

    CustomAiBattle_BuildThinkPacketForTest(&thinkPkt, B_BATTLER_1, CUSTOM_AIB_PROMPT_ACTION);
    EXPECT_EQ(thinkPkt.opCode, CUSTOM_MGBA_AIB_OP_THINK_START);
    EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_PLAYER_LEFT].species, SPECIES_GARCHOMP);
    EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_PLAYER_LEFT].ability_or_0, 0u);
    EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_PLAYER_LEFT].item_or_0, 0u);
    EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_PLAYER_LEFT].passive_or_0, 0u);
    EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_PLAYER_LEFT].choicedMove_or_0, 0u);
    EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_PLAYER_LEFT].hpPct, 86u);
    EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_PLAYER_LEFT].curHp, 86u);
    EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_PLAYER_LEFT].maxHp, 100u);
    EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_PLAYER_LEFT].hpScaled, 1u);
    EXPECT_NE(thinkPkt.payload.think.active[B_POSITION_PLAYER_LEFT].curHp, 173u);
    EXPECT_NE(thinkPkt.payload.think.active[B_POSITION_PLAYER_LEFT].maxHp, 200u);
    EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_PLAYER_LEFT].substituteHp, 1u);
    EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_PLAYER_LEFT].teraType, TYPE_NONE);

    /* AI's own slot retains exact HP/ability/item. */
    EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_OPPONENT_LEFT].curHp, 120u);
    EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_OPPONENT_LEFT].maxHp, 150u);
    EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_OPPONENT_LEFT].hpScaled, 0u);
    EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_OPPONENT_LEFT].ability_or_0, ABILITY_STATIC);
    EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_OPPONENT_LEFT].item_or_0, ITEM_LIGHT_BALL);

    TeardownAiBattleFixture(fx);
}

TEST("CustomAiBattle: public reveals propagate to think packet and ITEM_LOST clears item")
{
    struct AiBattleTestFixture *fx = SetupAiBattleFixture();
    struct CustomMgbaAiBattlePacket thinkPkt;

    CustomAiBattle_RecordPublicEvent(CUSTOM_AIB_EVT_ABILITY_REVEALED, B_BATTLER_0, 0u, ABILITY_INTIMIDATE, 0u, 0u);
    CustomAiBattle_RecordPublicEvent(CUSTOM_AIB_EVT_ABILITY_REVEALED, B_BATTLER_0, 0u, ABILITY_TECHNICIAN, 1u, 0u);
    CustomAiBattle_RecordPublicEvent(CUSTOM_AIB_EVT_ITEM_REVEALED, B_BATTLER_0, 0u, ITEM_SITRUS_BERRY, 0u, 0u);
    EXPECT_EQ(CustomAiBattle_GetPendingEventCountForTest(), 3u);

    CustomAiBattle_BuildThinkPacketForTest(&thinkPkt, B_BATTLER_1, CUSTOM_AIB_PROMPT_ACTION);
    EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_PLAYER_LEFT].ability_or_0, ABILITY_INTIMIDATE);
    EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_PLAYER_LEFT].passive_or_0, ABILITY_TECHNICIAN);
    EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_PLAYER_LEFT].item_or_0, ITEM_SITRUS_BERRY);

    CustomAiBattle_RecordPublicEvent(CUSTOM_AIB_EVT_ITEM_LOST, B_BATTLER_0, 0u, 0u, 0u, 0u);
    EXPECT_EQ(CustomAiBattle_GetPendingEventCountForTest(), 4u);

    CustomAiBattle_BuildThinkPacketForTest(&thinkPkt, B_BATTLER_1, CUSTOM_AIB_PROMPT_ACTION);
    EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_PLAYER_LEFT].ability_or_0, ABILITY_INTIMIDATE);
    EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_PLAYER_LEFT].passive_or_0, ABILITY_TECHNICIAN);
    EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_PLAYER_LEFT].item_or_0, 0u);

    CustomAiBattle_OnBattleStart();
    EXPECT_EQ(CustomAiBattle_GetPendingEventCountForTest(), 0u);
    CustomAiBattle_BuildThinkPacketForTest(&thinkPkt, B_BATTLER_1, CUSTOM_AIB_PROMPT_ACTION);
    EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_PLAYER_LEFT].ability_or_0, 0u);
    EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_PLAYER_LEFT].passive_or_0, 0u);
    EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_PLAYER_LEFT].item_or_0, 0u);

    TeardownAiBattleFixture(fx);
}

TEST("CustomAiBattle: Illusion hides real player species and party slot until ILLUSION_BREAK")
{
    struct AiBattleTestFixture *fx = SetupAiBattleFixture();
    struct CustomMgbaAiBattlePacket thinkPkt;
    u8 level = 50u;

    CreateMonWithIVs(&gParties[B_TRAINER_PLAYER][1], SPECIES_BULBASAUR, level, 0x12345678u, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
    gBattleMons[B_BATTLER_0].species = SPECIES_ZOROARK;
    gBattleMons[B_BATTLER_0].ability = ABILITY_ILLUSION;
    gBattleStruct->illusion[B_BATTLER_0].state = ILLUSION_ON;
    gBattleStruct->illusion[B_BATTLER_0].mon = &gParties[B_TRAINER_PLAYER][1];

    CustomAiBattle_BuildThinkPacketForTest(&thinkPkt, B_BATTLER_1, CUSTOM_AIB_PROMPT_ACTION);
    EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_PLAYER_LEFT].species, SPECIES_BULBASAUR);
    EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_PLAYER_LEFT].partySlot, 1u);
    EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_PLAYER_LEFT].ability_or_0, 0u);
    EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_PLAYER_LEFT].item_or_0, 0u);

    CustomAiBattle_RecordPublicEvent(CUSTOM_AIB_EVT_ILLUSION_BREAK, B_BATTLER_0, 0u, SPECIES_ZOROARK, 0u, 0u);
    gBattleStruct->illusion[B_BATTLER_0].state = ILLUSION_OFF;
    CustomAiBattle_BuildThinkPacketForTest(&thinkPkt, B_BATTLER_1, CUSTOM_AIB_PROMPT_ACTION);
    EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_PLAYER_LEFT].species, SPECIES_ZOROARK);
    EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_PLAYER_LEFT].partySlot, 0u);

    TeardownAiBattleFixture(fx);
}

TEST("CustomAiBattle: 55s deadline expiry triggers legal move and switch fallbacks")
{
    struct AiBattleTestFixture *fx = SetupAiBattleFixture();
    struct CustomMgbaAiBattleDecision dec;
    u16 zeroHp = 0u;

    SetMonData(&gParties[B_TRAINER_OPPONENT_A][0], MON_DATA_HP, &zeroHp);

    CustomAiBattle_SetPollDeadlineExpiredForTest(TRUE);
    memset(&dec, 0xAA, sizeof(dec));
    EXPECT_EQ(CustomAiBattle_StepOpponentPoll(B_BATTLER_1, CUSTOM_AIB_PROMPT_ACTION, &dec), TRUE);
    EXPECT_EQ(dec.actionType, 0u);
    EXPECT_EQ(dec.moveSlot, 1u);

    memset(&dec, 0xAA, sizeof(dec));
    EXPECT_EQ(CustomAiBattle_BuildFallbackDecision(B_BATTLER_1, CUSTOM_AIB_PROMPT_FORCED_SWITCH, &dec), TRUE);
    EXPECT_EQ(dec.actionType, 1u);
    EXPECT_EQ(dec.switchPartySlot, 1u);

    TeardownAiBattleFixture(fx);
}

TEST("CustomAiBattle: pending event ring buffer caps at 24 without overflow")
{
    struct AiBattleTestFixture *fx = SetupAiBattleFixture();

    for (u32 i = 0; i < 30u; i++)
        CustomAiBattle_RecordPublicEvent(CUSTOM_AIB_EVT_MOVE_USED, B_BATTLER_0, 0u, MOVE_TACKLE, 0u, 0u);
    EXPECT_EQ(CustomAiBattle_GetPendingEventCountForTest(), 24u);

    TeardownAiBattleFixture(fx);
}

TEST("CustomAiBattle: active player Illusion suppresses secret events and real partySlot")
{
    struct AiBattleTestFixture *fx = SetupAiBattleFixture();
    struct CustomMgbaAiBattlePacket thinkPkt;
    u8 level = 50u;

    /* Reveal Sitrus Berry before Illusion turns on so we can confirm ITEM_LOST under Illusion does not mark slot 0 lost. */
    CustomAiBattle_RecordPublicEvent(CUSTOM_AIB_EVT_ITEM_REVEALED, B_BATTLER_0, 0u, ITEM_SITRUS_BERRY, 0u, 0u);
    CreateMonWithIVs(&gParties[B_TRAINER_PLAYER][1], SPECIES_BULBASAUR, level, 0x12345678u, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
    gBattleMons[B_BATTLER_0].species = SPECIES_ZOROARK;
    gBattleMons[B_BATTLER_0].ability = ABILITY_ILLUSION;
    gBattleStruct->illusion[B_BATTLER_0].state = ILLUSION_ON;
    gBattleStruct->illusion[B_BATTLER_0].mon = &gParties[B_TRAINER_PLAYER][1];

    /* All 5 secret events must be suppressed from the ring and local reveal masks while Illusion is active. */
    CustomAiBattle_RecordPublicEvent(CUSTOM_AIB_EVT_MOVE_USED, B_BATTLER_0, 0u, MOVE_NIGHT_DAZE, 0u, 0u);
    CustomAiBattle_RecordPublicEvent(CUSTOM_AIB_EVT_ABILITY_REVEALED, B_BATTLER_0, 0u, ABILITY_ILLUSION, 0u, 0u);
    CustomAiBattle_RecordPublicEvent(CUSTOM_AIB_EVT_ITEM_REVEALED, B_BATTLER_0, 0u, ITEM_FOCUS_SASH, 0u, 0u);
    CustomAiBattle_RecordPublicEvent(CUSTOM_AIB_EVT_ITEM_LOST, B_BATTLER_0, 0u, 0u, 0u, 0u);
    CustomAiBattle_RecordPublicEvent(CUSTOM_AIB_EVT_GIMMICK_USED, B_BATTLER_0, 0u, GIMMICK_TERA, 0u, 0u);
    EXPECT_EQ(CustomAiBattle_GetPendingEventCountForTest(), 1u);

    CustomAiBattle_RecordPublicEvent(CUSTOM_AIB_EVT_ILLUSION_BREAK, B_BATTLER_0, 0u, SPECIES_ZOROARK, 0u, 0u);
    gBattleStruct->illusion[B_BATTLER_0].state = ILLUSION_OFF;
    CustomAiBattle_BuildThinkPacketForTest(&thinkPkt, B_BATTLER_1, CUSTOM_AIB_PROMPT_ACTION);
    EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_PLAYER_LEFT].ability_or_0, 0u);
    EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_PLAYER_LEFT].item_or_0, ITEM_SITRUS_BERRY);
    EXPECT_EQ(thinkPkt.payload.think.oppGimmickUsedMask, 0u);

    TeardownAiBattleFixture(fx);
}

TEST("CustomAiBattle: player extended weather, terrain, and screens are masked to <= 5 turns")
{
    struct AiBattleTestFixture *fx = SetupAiBattleFixture();
    struct CustomMgbaAiBattlePacket thinkPkt;

    gBattleWeather = B_WEATHER_SUN_NORMAL;
    gBattleStruct->weatherSide = B_SIDE_PLAYER;
    gBattleStruct->weatherDuration = 8u;
    gBattleStruct->weatherDurationTotal = 8u;

    gFieldTimers.terrain = B_TERRAIN_GRASSY;
    gFieldTimers.terrainSide = B_SIDE_PLAYER;
    gFieldTimers.terrainTimer = 8u;
    gFieldTimers.terrainTimerTotal = 8u;

    gSideTimers[B_SIDE_PLAYER].reflectTimer = 8u;
    gSideTimers[B_SIDE_PLAYER].reflectTimerTotal = 8u;
    gSideTimers[B_SIDE_PLAYER].lightscreenTimer = 7u;
    gSideTimers[B_SIDE_PLAYER].lightscreenTimerTotal = 8u;
    gSideTimers[B_SIDE_PLAYER].auroraVeilTimer = 6u;
    gSideTimers[B_SIDE_PLAYER].auroraVeilTimerTotal = 8u;

    gSideTimers[B_SIDE_OPPONENT].reflectTimer = 8u;
    gSideTimers[B_SIDE_OPPONENT].reflectTimerTotal = 8u;

    CustomAiBattle_BuildThinkPacketForTest(&thinkPkt, B_BATTLER_1, CUSTOM_AIB_PROMPT_ACTION);
    EXPECT_EQ(thinkPkt.payload.think.weatherTurns, 5u);
    EXPECT_EQ(thinkPkt.payload.think.terrainTurns, 5u);
    EXPECT_EQ(thinkPkt.payload.think.sideScreens[B_SIDE_PLAYER][0], 5u);
    EXPECT_EQ(thinkPkt.payload.think.sideScreens[B_SIDE_PLAYER][1], 4u);
    EXPECT_EQ(thinkPkt.payload.think.sideScreens[B_SIDE_PLAYER][2], 3u);
    EXPECT_EQ(thinkPkt.payload.think.sideScreens[B_SIDE_OPPONENT][0], 8u);

    /* Once remaining drops to <= (extended - base), exact remaining turns are disclosed. */
    gBattleStruct->weatherDuration = 3u;
    gFieldTimers.terrainTimer = 3u;
    gSideTimers[B_SIDE_PLAYER].reflectTimer = 3u;
    CustomAiBattle_BuildThinkPacketForTest(&thinkPkt, B_BATTLER_1, CUSTOM_AIB_PROMPT_ACTION);
    EXPECT_EQ(thinkPkt.payload.think.weatherTurns, 3u);
    EXPECT_EQ(thinkPkt.payload.think.terrainTurns, 3u);
    EXPECT_EQ(thinkPkt.payload.think.sideScreens[B_SIDE_PLAYER][0], 3u);

    TeardownAiBattleFixture(fx);
}

TEST("CustomAiBattle: OP_INIT preserves raw party indices with empty leading slot")
{
    struct AiBattleTestFixture *fx = SetupAiBattleFixture();
    struct CustomMgbaAiBattlePacket initPkt;

    memset(&gParties[B_TRAINER_PLAYER][0], 0, sizeof(struct Pokemon));
    CustomAiBattle_BuildInitPacketForTest(&initPkt);
    EXPECT_EQ(initPkt.payload.init.oppSpecies[0], SPECIES_NONE);
    EXPECT_EQ(initPkt.payload.init.oppSpecies[1], GetBaseSpecies(SPECIES_ARCEUS_FIRE));
    EXPECT_EQ(initPkt.payload.init.oppSpecies[2], GetBaseSpecies(SPECIES_SILVALLY_WATER));
    EXPECT_EQ(initPkt.payload.init.oppCount, 3u);

    TeardownAiBattleFixture(fx);
}

TEST("CustomAiBattle: turn counter > 255 does not wrap cached turn")
{
    struct AiBattleTestFixture *fx = SetupAiBattleFixture();
    struct CustomMgbaAiBattlePacket thinkPkt;

    gBattleTurnCounter = 256u;
    CustomAiBattle_BuildThinkPacketForTest(&thinkPkt, B_BATTLER_1, CUSTOM_AIB_PROMPT_ACTION);
    EXPECT_EQ(thinkPkt.payload.think.turnNumber, 256u);

    TeardownAiBattleFixture(fx);
}

#if CUSTOM_PASSIVE_ABILITY
TEST("CustomAiBattle: passive popup reveal emits HPTL flag, persists across switch, and suppresses Illusion/Gastro Acid/Transform")
{
    struct AiBattleTestFixture *fx = SetupAiBattleFixture();
    struct CustomMgbaAiBattlePacket initPkt;
    struct CustomMgbaAiBattlePacket thinkPkt;
    struct CustomMgbaAiBattleEvent ev;

    CustomSave_InitDefaults();
    CustomPassive_SetEnabled(TRUE);
    CustomPassive_SetAllUnlockedMode(TRUE);
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_0);
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_1);

    /* Unrevealed player passives must stay 0 in INIT and THINK. */
    CustomAiBattle_BuildInitPacketForTest(&initPkt);
    EXPECT_EQ(initPkt.payload.init.oppPublicPassive[0], 0u);
    EXPECT_EQ(initPkt.payload.init.oppPublicPassive[1], 0u);
    EXPECT_EQ(initPkt.payload.init.oppPublicPassive[2], 0u);
    CustomAiBattle_BuildThinkPacketForTest(&thinkPkt, B_BATTLER_1, CUSTOM_AIB_PROMPT_ACTION);
    EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_PLAYER_LEFT].passive_or_0, 0u);
    EXPECT_EQ(CustomAiBattle_GetPendingEventCountForTest(), 0u);

    /* Direct passive popup reveal without RecordAbilityBattle must emit CUSTOM_AIB_EVT_ABILITY_REVEALED + passive flag. */
    CreateAbilityPopUp(B_BATTLER_0, ABILITY_SAND_FORCE, FALSE);
    EXPECT_EQ(CustomAiBattle_GetPendingEventCountForTest(), 1u);
    EXPECT_EQ(CustomAiBattle_GetPendingEventForTest(0u, &ev), TRUE);
    EXPECT_EQ(ev.eventType, CUSTOM_AIB_EVT_ABILITY_REVEALED);
    EXPECT_EQ(ev.battler, B_BATTLER_0);
    EXPECT_EQ(ev.partySlot, 0u);
    EXPECT_EQ((ev.flags & CUSTOM_AIB_EVENT_FLAG_PASSIVE) != 0u, TRUE);
    EXPECT_EQ(ev.arg0, ABILITY_SAND_FORCE);

    CustomAiBattle_BuildThinkPacketForTest(&thinkPkt, B_BATTLER_1, CUSTOM_AIB_PROMPT_ACTION);
    EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_PLAYER_LEFT].passive_or_0, ABILITY_SAND_FORCE);

    /* Switching out to unrevealed slot 1 clears active passive; switching slot 0 back in restores persisted passive. */
    gBattlerPartyIndexes[B_BATTLER_0] = 1u;
    gBattleMons[B_BATTLER_0].species = SPECIES_ARCEUS_FIRE;
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_0);
    CustomAiBattle_RecordPublicEvent(CUSTOM_AIB_EVT_SWITCH_IN, B_BATTLER_0, 1u, SPECIES_ARCEUS_FIRE, 0u, 0u);
    CustomAiBattle_BuildThinkPacketForTest(&thinkPkt, B_BATTLER_1, CUSTOM_AIB_PROMPT_ACTION);
    EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_PLAYER_LEFT].passive_or_0, 0u);

    gBattlerPartyIndexes[B_BATTLER_0] = 0u;
    gBattleMons[B_BATTLER_0].species = SPECIES_GARCHOMP;
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_0);
    CustomAiBattle_RecordPublicEvent(CUSTOM_AIB_EVT_SWITCH_IN, B_BATTLER_0, 0u, SPECIES_GARCHOMP, 0u, 0u);
    CustomAiBattle_BuildThinkPacketForTest(&thinkPkt, B_BATTLER_1, CUSTOM_AIB_PROMPT_ACTION);
    EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_PLAYER_LEFT].passive_or_0, ABILITY_SAND_FORCE);

    /* Active player Illusion must suppress emission, THINK exposure, and partySlot persistence. */
    CustomAiBattle_ResetHostBridgeForTest();
    CustomPassive_ResetBattleState();
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_0);
    gBattleStruct->illusion[B_BATTLER_0].state = ILLUSION_ON;
    gBattleStruct->illusion[B_BATTLER_0].mon = &gParties[B_TRAINER_PLAYER][1];
    CustomPassive_MarkBattlerRevealed(B_BATTLER_0);
    EXPECT_EQ(CustomAiBattle_GetPendingEventCountForTest(), 0u);
    CustomAiBattle_BuildThinkPacketForTest(&thinkPkt, B_BATTLER_1, CUSTOM_AIB_PROMPT_ACTION);
    EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_PLAYER_LEFT].passive_or_0, 0u);
    gBattleStruct->illusion[B_BATTLER_0].state = ILLUSION_OFF;
    gBattleStruct->illusion[B_BATTLER_0].mon = NULL;
    CustomAiBattle_BuildThinkPacketForTest(&thinkPkt, B_BATTLER_1, CUSTOM_AIB_PROMPT_ACTION);
    EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_PLAYER_LEFT].passive_or_0, 0u);

    /* Gastro Acid suppresses suppressible passives, while unsuppressable Comatose still reveals. */
    CustomAiBattle_ResetHostBridgeForTest();
    CustomPassive_ResetBattleState();
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_0);
    gBattleMons[B_BATTLER_0].volatiles.gastroAcid = TRUE;
    CustomPassive_MarkBattlerRevealed(B_BATTLER_0);
    EXPECT_EQ(CustomAiBattle_GetPendingEventCountForTest(), 0u);
    CustomAiBattle_BuildThinkPacketForTest(&thinkPkt, B_BATTLER_1, CUSTOM_AIB_PROMPT_ACTION);
    EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_PLAYER_LEFT].passive_or_0, 0u);

    CustomPassive_SetBattlerPassiveForTest(B_BATTLER_0, ABILITY_COMATOSE);
    CustomPassive_MarkBattlerRevealed(B_BATTLER_0);
    EXPECT_EQ(CustomAiBattle_GetPendingEventCountForTest(), 1u);
    EXPECT_EQ(CustomAiBattle_GetPendingEventForTest(0u, &ev), TRUE);
    EXPECT_EQ((ev.flags & CUSTOM_AIB_EVENT_FLAG_PASSIVE) != 0u, TRUE);
    EXPECT_EQ(ev.arg0, ABILITY_COMATOSE);
    CustomAiBattle_BuildThinkPacketForTest(&thinkPkt, B_BATTLER_1, CUSTOM_AIB_PROMPT_ACTION);
    EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_PLAYER_LEFT].passive_or_0, ABILITY_COMATOSE);
    gBattleMons[B_BATTLER_0].volatiles.gastroAcid = FALSE;

    /* Transformed reveal updates active passive without enqueuing HPTL OBSERVE or corrupting oppRevealedPassive[partySlot]. */
    CustomAiBattle_ResetHostBridgeForTest();
    CustomPassive_ResetBattleState();
    gBattleMons[B_BATTLER_0].volatiles.transformed = TRUE;
    CustomPassive_SetBattlerPassiveForTest(B_BATTLER_0, ABILITY_DROUGHT);
    CustomPassive_MarkBattlerRevealed(B_BATTLER_0);
    EXPECT_EQ(CustomAiBattle_GetPendingEventCountForTest(), 0u);
    CustomAiBattle_BuildThinkPacketForTest(&thinkPkt, B_BATTLER_1, CUSTOM_AIB_PROMPT_ACTION);
    EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_PLAYER_LEFT].passive_or_0, ABILITY_DROUGHT);

    gBattleMons[B_BATTLER_0].volatiles.transformed = FALSE;
    gBattlerPartyIndexes[B_BATTLER_0] = 1u;
    gBattleMons[B_BATTLER_0].species = SPECIES_ARCEUS_FIRE;
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_0);
    CustomAiBattle_RecordPublicEvent(CUSTOM_AIB_EVT_SWITCH_IN, B_BATTLER_0, 1u, SPECIES_ARCEUS_FIRE, 0u, 0u);
    CustomAiBattle_BuildThinkPacketForTest(&thinkPkt, B_BATTLER_1, CUSTOM_AIB_PROMPT_ACTION);

    gBattlerPartyIndexes[B_BATTLER_0] = 0u;
    gBattleMons[B_BATTLER_0].species = SPECIES_GARCHOMP;
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_0);
    CustomAiBattle_RecordPublicEvent(CUSTOM_AIB_EVT_SWITCH_IN, B_BATTLER_0, 0u, SPECIES_GARCHOMP, 0u, 0u);
    CustomAiBattle_BuildThinkPacketForTest(&thinkPkt, B_BATTLER_1, CUSTOM_AIB_PROMPT_ACTION);
    EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_PLAYER_LEFT].passive_or_0, 0u);

    TeardownAiBattleFixture(fx);
}

TEST("CustomAiBattle: RecordAbilityBattle passive trigger does not double-enqueue when MarkBattlerRevealed runs")
{
    struct AiBattleTestFixture *fx = SetupAiBattleFixture();
    struct CustomMgbaAiBattlePacket thinkPkt;
    struct CustomMgbaAiBattleEvent ev;

    CustomSave_InitDefaults();
    CustomPassive_SetEnabled(TRUE);
    CustomPassive_SetAllUnlockedMode(TRUE);
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_0);
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_1);

    /* RecordAbilityBattle followed by passive popup must produce exactly 1 event. */
    RecordAbilityBattle(B_BATTLER_0, ABILITY_SAND_FORCE);
    EXPECT_EQ(CustomAiBattle_GetPendingEventCountForTest(), 1u);
    CreateAbilityPopUp(B_BATTLER_0, ABILITY_SAND_FORCE, FALSE);
    EXPECT_EQ(CustomAiBattle_GetPendingEventCountForTest(), 1u);
    EXPECT_EQ(CustomAiBattle_GetPendingEventForTest(0u, &ev), TRUE);
    EXPECT_EQ(ev.eventType, CUSTOM_AIB_EVT_ABILITY_REVEALED);
    EXPECT_EQ((ev.flags & CUSTOM_AIB_EVENT_FLAG_PASSIVE) != 0u, TRUE);
    EXPECT_EQ(ev.arg0, ABILITY_SAND_FORCE);
    CustomAiBattle_BuildThinkPacketForTest(&thinkPkt, B_BATTLER_1, CUSTOM_AIB_PROMPT_ACTION);
    EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_PLAYER_LEFT].passive_or_0, ABILITY_SAND_FORCE);

    /* Reverse order (popup first, then RecordAbilityBattle) must also produce exactly 1 event. */
    CustomAiBattle_ResetHostBridgeForTest();
    CustomPassive_ResetBattleState();
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_0);
    CreateAbilityPopUp(B_BATTLER_0, ABILITY_SAND_FORCE, FALSE);
    EXPECT_EQ(CustomAiBattle_GetPendingEventCountForTest(), 1u);
    RecordAbilityBattle(B_BATTLER_0, ABILITY_SAND_FORCE);
    EXPECT_EQ(CustomAiBattle_GetPendingEventCountForTest(), 1u);

    TeardownAiBattleFixture(fx);
}

TEST("CustomAiBattle: INIT, SYNC_SELF, and THINK snapshot Balance 0..4 + Passive + Champions (0x7F)")
{
    struct AiBattleTestFixture *fx = SetupAiBattleFixture();
    struct CustomMgbaAiBattlePacket initPkt;
    struct CustomMgbaAiBattlePacket syncPkt;
    struct CustomMgbaAiBattlePacket thinkPkt;

    CustomSave_InitDefaults();
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_BALANCE_STATS_TYPES_ON);
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_BALANCE_ABILITIES_ON);
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_BALANCE_ITEMS_ON);
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_BALANCE_MOVES_ON);
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_BONUS_MOVES_ON);
    CustomSave_ClearFlag(CUSTOM_SAVE_FLAG_CHAMPIONS_MODE_OFF);
    CustomPassive_SetEnabled(TRUE);
    CustomPassive_SetAllUnlockedMode(TRUE);
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_0);
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_1);

    CustomAiBattle_BuildInitPacketForTest(&initPkt);
    EXPECT_EQ(initPkt.payload.init.balanceModeMask, 0x7Fu);
    EXPECT_EQ(initPkt.payload.init.oppPublicPassive[0], 0u);
    EXPECT_EQ(initPkt.payload.init.oppPublicPassive[1], 0u);
    EXPECT_EQ(initPkt.payload.init.oppPublicPassive[2], 0u);

    CustomAiBattle_BuildSyncSelfPacketForTest(&syncPkt);
    EXPECT_EQ(syncPkt.opCode, CUSTOM_MGBA_AIB_OP_SYNC_SELF);
    EXPECT_EQ(syncPkt.payload.syncSelf.mons[0].passiveAbility, ABILITY_ELECTRIC_SURGE);
    EXPECT_EQ(syncPkt.payload.syncSelf.mons[1].passiveAbility, ABILITY_WIND_RIDER);

    CustomAiBattle_BuildThinkPacketForTest(&thinkPkt, B_BATTLER_1, CUSTOM_AIB_PROMPT_ACTION);
    EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_OPPONENT_LEFT].passive_or_0, ABILITY_ELECTRIC_SURGE);
    EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_PLAYER_LEFT].passive_or_0, 0u);

    /* Duplicate of normal ability suppresses AI's own passive in both SYNC_SELF helper and THINK. */
    gBattleMons[B_BATTLER_1].ability = ABILITY_ELECTRIC_SURGE;
    CustomAiBattle_BuildThinkPacketForTest(&thinkPkt, B_BATTLER_1, CUSTOM_AIB_PROMPT_ACTION);
    EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_OPPONENT_LEFT].passive_or_0, 0u);
    EXPECT_EQ(CustomPassive_GetPartySlotPassive(B_BATTLER_1, 0u, SPECIES_PIKACHU, ABILITY_ELECTRIC_SURGE), ABILITY_NONE);

    /* Disabling Passive Mode clears bit 5 in INIT and zeroes AI passives in SYNC_SELF and THINK. */
    gBattleMons[B_BATTLER_1].ability = ABILITY_STATIC;
    CustomPassive_SetEnabled(FALSE);
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_1);

    CustomAiBattle_BuildInitPacketForTest(&initPkt);
    EXPECT_EQ(initPkt.payload.init.balanceModeMask, (u8)(0x7Fu & ~CUSTOM_BALANCE_MODE_MASK_PASSIVE));

    CustomAiBattle_BuildSyncSelfPacketForTest(&syncPkt);
    EXPECT_EQ(syncPkt.payload.syncSelf.mons[0].passiveAbility, 0u);
    EXPECT_EQ(syncPkt.payload.syncSelf.mons[1].passiveAbility, 0u);

    CustomAiBattle_BuildThinkPacketForTest(&thinkPkt, B_BATTLER_1, CUSTOM_AIB_PROMPT_ACTION);
    EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_OPPONENT_LEFT].passive_or_0, 0u);

    TeardownAiBattleFixture(fx);
}
#endif // CUSTOM_PASSIVE_ABILITY

TEST("CustomAiBattle: transient player ability reveals (Transform/overwritten/Gastro Acid) skip HPTL enqueue and party persistence")
{
    struct AiBattleTestFixture *fx = SetupAiBattleFixture();
    struct CustomMgbaAiBattlePacket thinkPkt;
    enum Ability transientAbilities[] = { ABILITY_DROUGHT, ABILITY_MUMMY, ABILITY_STATIC };
    u32 caseIdx;

    for (caseIdx = 0u; caseIdx < 3u; caseIdx++)
    {
        CustomAiBattle_ResetHostBridgeForTest();
        gBattleMons[B_BATTLER_0].volatiles.transformed = (caseIdx == 0u);
        gBattleMons[B_BATTLER_0].volatiles.overwrittenAbility = (caseIdx == 1u) ? ABILITY_MUMMY : ABILITY_NONE;
        gBattleMons[B_BATTLER_0].volatiles.gastroAcid = (caseIdx == 2u);

        CustomAiBattle_RecordPublicEvent(CUSTOM_AIB_EVT_ABILITY_REVEALED, B_BATTLER_0, 0u, transientAbilities[caseIdx], 0u, 0u);
        EXPECT_EQ(CustomAiBattle_GetPendingEventCountForTest(), 0u);
        CustomAiBattle_BuildThinkPacketForTest(&thinkPkt, B_BATTLER_1, CUSTOM_AIB_PROMPT_ACTION);
        EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_PLAYER_LEFT].ability_or_0, transientAbilities[caseIdx]);

        gBattleMons[B_BATTLER_0].volatiles.transformed = FALSE;
        gBattleMons[B_BATTLER_0].volatiles.overwrittenAbility = ABILITY_NONE;
        gBattleMons[B_BATTLER_0].volatiles.gastroAcid = FALSE;

        gBattlerPartyIndexes[B_BATTLER_0] = 1u;
        gBattleMons[B_BATTLER_0].species = SPECIES_ARCEUS_FIRE;
        CustomAiBattle_RecordPublicEvent(CUSTOM_AIB_EVT_SWITCH_IN, B_BATTLER_0, 1u, SPECIES_ARCEUS_FIRE, 0u, 0u);
        CustomAiBattle_BuildThinkPacketForTest(&thinkPkt, B_BATTLER_1, CUSTOM_AIB_PROMPT_ACTION);
        EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_PLAYER_LEFT].ability_or_0, 0u);

        gBattlerPartyIndexes[B_BATTLER_0] = 0u;
        gBattleMons[B_BATTLER_0].species = SPECIES_GARCHOMP;
        CustomAiBattle_RecordPublicEvent(CUSTOM_AIB_EVT_SWITCH_IN, B_BATTLER_0, 0u, SPECIES_GARCHOMP, 0u, 0u);
        CustomAiBattle_BuildThinkPacketForTest(&thinkPkt, B_BATTLER_1, CUSTOM_AIB_PROMPT_ACTION);
        EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_PLAYER_LEFT].ability_or_0, 0u);
    }

    /* ABILITY_NONE must never enqueue a bogus empty ABILITY_REVEALED event on either side. */
    CustomAiBattle_ResetHostBridgeForTest();
    CustomAiBattle_RecordPublicEvent(CUSTOM_AIB_EVT_ABILITY_REVEALED, B_BATTLER_0, 0u, ABILITY_NONE, 0u, 0u);
    CustomAiBattle_RecordPublicEvent(CUSTOM_AIB_EVT_ABILITY_REVEALED, B_BATTLER_1, 0u, ABILITY_NONE, 0u, 0u);
    EXPECT_EQ(CustomAiBattle_GetPendingEventCountForTest(), 0u);
    CustomAiBattle_BuildThinkPacketForTest(&thinkPkt, B_BATTLER_1, CUSTOM_AIB_PROMPT_ACTION);
    EXPECT_EQ(thinkPkt.payload.think.active[B_POSITION_PLAYER_LEFT].ability_or_0, 0u);

    TeardownAiBattleFixture(fx);
}

TEST("CustomAiBattle: OP_INIT forwards HPTL policyTier, aiStyleHint, and non-peeking policyFlags")
{
    struct AiBattleTestFixture *fx = SetupAiBattleFixture();
    struct CustomMgbaAiBattlePacket initPkt;

    EXPECT_EQ(offsetof(struct CustomMgbaAiBattlePacket, payload.init.difficultyTier), 0x01Au);
    EXPECT_EQ(offsetof(struct CustomMgbaAiBattlePacket, payload.init.aiStyleHint), 0x051u);
    EXPECT_EQ(offsetof(struct CustomMgbaAiBattlePacket, payload.init.policyFlags), 0x052u);

    /* Outside Colosseum -> AUTO_MAX policy, balanced style, strict non-peeking (0). */
    CustomAiBattle_BuildInitPacketForTest(&initPkt);
    EXPECT_EQ(initPkt.payload.init.difficultyTier, CUSTOM_MGBA_AIB_POLICY_AUTO_MAX);
    EXPECT_EQ(initPkt.payload.init.aiStyleHint, CUSTOM_COLOSSEUM_AI_BALANCED);
    EXPECT_EQ(initPkt.payload.init.policyFlags, CUSTOM_MGBA_AIB_POLICY_FLAG_NONE);

    /* Opening Exhibition -> OPENING policy tier so host scales down strength. */
    EXPECT_EQ(CustomColosseum_StartOpeningExhibition(), CUSTOM_COLOSSEUM_OK);
    CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    CustomColosseum_BeginBattleContext();
    CustomAiBattle_BuildInitPacketForTest(&initPkt);
    EXPECT_EQ(initPkt.payload.init.difficultyTier, CUSTOM_MGBA_AIB_POLICY_OPENING);
    EXPECT_EQ(initPkt.payload.init.policyFlags, CUSTOM_MGBA_AIB_POLICY_FLAG_NONE);
    CustomColosseum_EndBattleContext();
    CustomColosseum_AbortRun();

    /* Self sync forwards Gigantamax Factor via monFlags bit 0 without growing 44 B struct. */
    {
        struct CustomMgbaAiBattlePacket syncPkt;
        bool32 gmaxOn = TRUE;
        SetMonData(&gParties[B_TRAINER_OPPONENT_A][1], MON_DATA_GIGANTAMAX_FACTOR, &gmaxOn);
        CustomAiBattle_BuildSyncSelfPacketForTest(&syncPkt);
        EXPECT_EQ(syncPkt.payload.syncSelf.mons[0].monFlags, 0u);
        EXPECT_EQ(syncPkt.payload.syncSelf.mons[1].monFlags, CUSTOM_MGBA_AIB_SELF_FLAG_GMAX_FACTOR);
    }

    /* Standard Colosseum battle -> OPTIMAL policy tier + opponent style hint. */
    EXPECT_EQ(CustomColosseum_StartRun(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_DOUBLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_RENTAL, 0, NULL), CUSTOM_COLOSSEUM_OK);
    CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    CustomColosseum_BeginBattleContext();
    CustomAiBattle_BuildInitPacketForTest(&initPkt);
    EXPECT_EQ(initPkt.payload.init.difficultyTier, CUSTOM_MGBA_AIB_POLICY_OPTIMAL);
    EXPECT_EQ(initPkt.payload.init.aiStyleHint, CustomColosseum_GetActiveAiStyle());
    EXPECT_EQ(initPkt.payload.init.policyFlags, CUSTOM_MGBA_AIB_POLICY_FLAG_NONE);
    CustomColosseum_EndBattleContext();
    CustomColosseum_AbortRun();

    TeardownAiBattleFixture(fx);
}

TEST("CustomAiBattle: ROM AI turn deferral gates strictly on HPTL eligibility and resets on battle start")
{
    struct AiBattleTestFixture *fx = SetupAiBattleFixture();
    u8 savedControllers[MAX_BATTLERS_COUNT];

    memcpy(savedControllers, gBattlerBattleController, sizeof(savedControllers));
    gBattlersCount = 4u;
    gBattlerPositions[B_BATTLER_0] = B_POSITION_PLAYER_LEFT;
    gBattlerPositions[B_BATTLER_1] = B_POSITION_OPPONENT_LEFT;
    gBattlerPositions[B_BATTLER_2] = B_POSITION_PLAYER_RIGHT;
    gBattlerPositions[B_BATTLER_3] = B_POSITION_OPPONENT_RIGHT;
    gBattlerBattleController[B_BATTLER_0] = BATTLE_CONTROLLER_PLAYER;
    gBattlerBattleController[B_BATTLER_1] = BATTLE_CONTROLLER_OPPONENT;
    gBattlerBattleController[B_BATTLER_2] = BATTLE_CONTROLLER_PLAYER;
    gBattlerBattleController[B_BATTLER_3] = BATTLE_CONTROLLER_OPPONENT;

    /* Without Poketopia mGBA (stock test runner), deferral stays strictly OFF. */
    gBattleTypeFlags = BATTLE_TYPE_TRAINER | BATTLE_TYPE_DOUBLE;
    EXPECT_EQ(CustomAiBattle_ShouldDeferTurnAi(), FALSE);
    EXPECT_EQ(CustomAiBattle_ShouldDeferRomAi(B_BATTLER_1), FALSE);

    /* Eligibility helper accepts single/double trainer opponent controllers only. */
    EXPECT_EQ(CustomAiBattle_IsBattleEligibleForHostDeferForTest(B_BATTLER_1), TRUE);
    EXPECT_EQ(CustomAiBattle_IsBattleEligibleForHostDeferForTest(B_BATTLER_3), TRUE);
    EXPECT_EQ(CustomAiBattle_IsBattleEligibleForHostDeferForTest(B_BATTLER_0), FALSE);
    EXPECT_EQ(CustomAiBattle_IsBattleEligibleForHostDeferForTest(B_BATTLER_2), FALSE);

    /* Non-opponent controllers and unsupported battle modes must never defer ROM AI. */
    gBattlerBattleController[B_BATTLER_1] = BATTLE_CONTROLLER_LINK_OPPONENT;
    EXPECT_EQ(CustomAiBattle_IsBattleEligibleForHostDeferForTest(B_BATTLER_1), FALSE);
    gBattlerBattleController[B_BATTLER_1] = BATTLE_CONTROLLER_OPPONENT;

    gBattleTypeFlags = BATTLE_TYPE_TRAINER | BATTLE_TYPE_PALACE;
    EXPECT_EQ(CustomAiBattle_IsBattleEligibleForHostDeferForTest(B_BATTLER_1), FALSE);
    gBattleTypeFlags = BATTLE_TYPE_TRAINER | BATTLE_TYPE_MULTI;
    EXPECT_EQ(CustomAiBattle_IsBattleEligibleForHostDeferForTest(B_BATTLER_1), FALSE);
    gBattleTypeFlags = BATTLE_TYPE_TRAINER | BATTLE_TYPE_TWO_OPPONENTS;
    EXPECT_EQ(CustomAiBattle_IsBattleEligibleForHostDeferForTest(B_BATTLER_1), FALSE);
    gBattleTypeFlags = BATTLE_TYPE_TRAINER | BATTLE_TYPE_INGAME_PARTNER;
    EXPECT_EQ(CustomAiBattle_IsBattleEligibleForHostDeferForTest(B_BATTLER_1), FALSE);
    gBattleTypeFlags = BATTLE_TYPE_DOUBLE;
    EXPECT_EQ(CustomAiBattle_IsBattleEligibleForHostDeferForTest(B_BATTLER_1), FALSE);

    /* Deferred flag toggles cleanly and clears on battle start reset. */
    CustomAiBattle_MarkTurnAiDeferred(TRUE);
    EXPECT_EQ(CustomAiBattle_IsTurnAiDeferredForTest(), TRUE);
    CustomAiBattle_OnBattleStart();
    EXPECT_EQ(CustomAiBattle_IsTurnAiDeferredForTest(), FALSE);

    memcpy(gBattlerBattleController, savedControllers, sizeof(savedControllers));
    TeardownAiBattleFixture(fx);
}

TEST("CustomAiBattle HPTL INIT populates symmetric Open Team Sheet oppOts[6], Arceus Plate type, and BO3 carryover flag")
{
    struct AiBattleTestFixture *fx = SetupAiBattleFixture();
    struct CustomMgbaAiBattlePacket initPkt;
    u16 move0 = MOVE_JUDGMENT;
    u16 move1 = MOVE_PROTECT;
    u16 move2 = MOVE_EARTH_POWER;
    u16 move3 = MOVE_RECOVER;
    u16 plate = ITEM_ZAP_PLATE;
    u8 mintTimid = NATURE_TIMID;
    u8 teraSteel = TYPE_STEEL;

    /* Put Arceus @ Zap Plate in Player slot 0 so AI inspects player as opponent. */
    CreateMonWithIVs(&gParties[B_TRAINER_PLAYER][0], SPECIES_ARCEUS_NORMAL, 50, 0x22222222u, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
    SetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_HELD_ITEM, &plate);
    SetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_MOVE1, &move0);
    SetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_MOVE2, &move1);
    SetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_MOVE3, &move2);
    SetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_MOVE4, &move3);
    SetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_HIDDEN_NATURE, &mintTimid);
    SetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_TERA_TYPE, &teraSteel);
    CalculateMonStats(&gParties[B_TRAINER_PLAYER][0]);
    gPartiesCount[B_TRAINER_PLAYER] = 3u;

    /* 1. CLOSED sheet: INIT_FLAG_OPEN_SHEET clear, oppOts[0] zeroed, Arceus policy HIDDEN. */
    EXPECT_EQ(CustomColosseum_StartRunWithRules(
        CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_DOUBLES, CUSTOM_COLOSSEUM_RANK_STANDARD,
        CUSTOM_COLOSSEUM_ENTRY_RENTAL, 0, 4u,
        CUSTOM_COLOSSEUM_SHEET_CLOSED, CUSTOM_COLOSSEUM_MATCH_BO1, NULL), CUSTOM_COLOSSEUM_OK);
    CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    CustomColosseum_BeginBattleContext();
    CustomAiBattle_BuildInitPacketForTest(&initPkt);
    EXPECT_EQ(initPkt.payload.init.initFlags & CUSTOM_MGBA_AIB_INIT_FLAG_OPEN_SHEET, 0u);
    EXPECT_EQ(initPkt.payload.init.initFlags & CUSTOM_MGBA_AIB_INIT_FLAG_BO3_CARRYOVER, 0u);
    EXPECT_EQ(initPkt.payload.init.oppOts[0].flags, 0u);
    EXPECT_EQ(initPkt.payload.init.oppOts[0].item, ITEM_NONE);
    EXPECT_EQ(initPkt.payload.init.oppRevealPolicy[0], TYPE_DISPLAY_HIDDEN);
    CustomColosseum_EndBattleContext();
    CustomColosseum_AbortRun();

    /* 2. OPEN + FULL_BO3 Game 2 (mid-series after Game 1 win): both OPEN_SHEET and BO3_CARRYOVER set,
     * oppOts[0] populated with Zap Plate, Multitype, 4 moves, Steel Tera, Timid nature, Electric real type. */
    EXPECT_EQ(CustomColosseum_StartRunWithRules(
        CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_DOUBLES, CUSTOM_COLOSSEUM_RANK_STANDARD,
        CUSTOM_COLOSSEUM_ENTRY_RENTAL, 0, 4u,
        CUSTOM_COLOSSEUM_SHEET_OPEN, CUSTOM_COLOSSEUM_MATCH_FULL_BO3, NULL), CUSTOM_COLOSSEUM_OK);
    CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK); /* Game 1 -> 1-0 */
    CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    CustomColosseum_BeginBattleContext();
    CustomAiBattle_BuildInitPacketForTest(&initPkt);
    EXPECT_NE(initPkt.payload.init.initFlags & CUSTOM_MGBA_AIB_INIT_FLAG_OPEN_SHEET, 0u);
    EXPECT_NE(initPkt.payload.init.initFlags & CUSTOM_MGBA_AIB_INIT_FLAG_BO3_CARRYOVER, 0u);
    EXPECT_NE(initPkt.payload.init.oppOts[0].flags & CUSTOM_MGBA_AI_SELECT_OTS_FLAG_VALID, 0u);
    EXPECT_EQ(initPkt.payload.init.oppOts[0].item, ITEM_ZAP_PLATE);
    EXPECT_EQ(initPkt.payload.init.oppOts[0].ability, ABILITY_MULTITYPE);
    EXPECT_EQ(initPkt.payload.init.oppOts[0].moves[0], MOVE_JUDGMENT);
    EXPECT_EQ(initPkt.payload.init.oppOts[0].moves[1], MOVE_PROTECT);
    EXPECT_EQ(initPkt.payload.init.oppOts[0].teraType, TYPE_STEEL);
    EXPECT_EQ(initPkt.payload.init.oppOts[0].nature, NATURE_TIMID);
    EXPECT_EQ(initPkt.payload.init.oppRevealPolicy[0], TYPE_DISPLAY_PUBLIC);
    EXPECT_EQ(initPkt.payload.init.oppType1[0], TYPE_ELECTRIC);
    EXPECT_EQ(initPkt.payload.init.oppType2[0], TYPE_ELECTRIC);
    CustomColosseum_EndBattleContext();
    CustomColosseum_AbortRun();

    TeardownAiBattleFixture(fx);
}

#endif // CUSTOM_MGBA_EXT

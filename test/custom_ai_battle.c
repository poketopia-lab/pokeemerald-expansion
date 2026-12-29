#include "global.h"
#include "custom/mgba_ext.h"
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

#endif // CUSTOM_MGBA_EXT

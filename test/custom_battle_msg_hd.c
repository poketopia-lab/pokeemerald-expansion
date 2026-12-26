#include "global.h"
#include "battle.h"
#include "battle_message.h"
#include "battle_setup.h"
#include "main.h"
#include "malloc.h"
#include "pokemon.h"
#include "string_util.h"
#include "constants/abilities.h"
#include "constants/battle.h"
#include "constants/battle_string_ids.h"
#include "constants/characters.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/species.h"
#include "custom/battle_msg_hd.h"
#include "custom/mgba_ext.h"
#include "test/test.h"

#if CUSTOM_MGBA_EXT

struct BattleMsgTestFixture
{
    struct BattleStruct battleStruct;
    struct BattleStruct *savedBattleStruct;
    struct BattleMsgData *battleMsgDataPtr;
    u32 battleTypeFlags;
    u8 battlersCount;
    u8 battlerPositions[MAX_BATTLERS_COUNT];
    enum PartySlot battlerPartyIndexes[MAX_BATTLERS_COUNT];
    struct SpecialStatus specialStatuses[MAX_BATTLERS_COUNT];
    enum BattlerId attacker;
    enum BattlerId target;
    enum BattlerId effect;
    enum BattlerId scrBattler;
    u16 currentMove;
    u16 lastItem;
    u16 lastAbility;
    u16 opponentA;
    u16 opponentB;
    bool8 inBattle;
    u8 buff1[TEXT_BUFF_ARRAY_COUNT];
    u8 buff2[TEXT_BUFF_ARRAY_COUNT];
    u8 buff3[TEXT_BUFF_ARRAY_COUNT];
    u8 displayed[425];
};

static struct BattleMsgTestFixture *sMsgFixture = NULL;

static void BeginBattleMsgFixture(bool32 isDoubles, bool32 isWild)
{
    sMsgFixture = AllocZeroed(sizeof(*sMsgFixture));
    sMsgFixture->savedBattleStruct = gBattleStruct;
    sMsgFixture->battleMsgDataPtr = gBattleMsgDataPtr;
    sMsgFixture->battleTypeFlags = gBattleTypeFlags;
    sMsgFixture->battlersCount = gBattlersCount;
    memcpy(sMsgFixture->battlerPositions, gBattlerPositions, sizeof(gBattlerPositions));
    memcpy(sMsgFixture->battlerPartyIndexes, gBattlerPartyIndexes, sizeof(gBattlerPartyIndexes));
    memcpy(sMsgFixture->specialStatuses, gSpecialStatuses, sizeof(gSpecialStatuses));
    sMsgFixture->attacker = gBattlerAttacker;
    sMsgFixture->target = gBattlerTarget;
    sMsgFixture->effect = gEffectBattler;
    sMsgFixture->scrBattler = gBattleScripting.battler;
    sMsgFixture->currentMove = gCurrentMove;
    sMsgFixture->lastItem = gLastUsedItem;
    sMsgFixture->lastAbility = gLastUsedAbility;
    sMsgFixture->opponentA = TRAINER_BATTLE_PARAM.opponentA;
    sMsgFixture->opponentB = TRAINER_BATTLE_PARAM.opponentB;
    sMsgFixture->inBattle = gMain.inBattle;
    memcpy(sMsgFixture->buff1, gBattleTextBuff1, sizeof(gBattleTextBuff1));
    memcpy(sMsgFixture->buff2, gBattleTextBuff2, sizeof(gBattleTextBuff2));
    memcpy(sMsgFixture->buff3, gBattleTextBuff3, sizeof(gBattleTextBuff3));
    memcpy(sMsgFixture->displayed, gDisplayedStringBattle, sizeof(gDisplayedStringBattle));

    gBattleStruct = &sMsgFixture->battleStruct;
    gBattleMsgDataPtr = NULL;
    gBattleTypeFlags = (isWild ? 0u : BATTLE_TYPE_TRAINER) | (isDoubles ? BATTLE_TYPE_DOUBLE : 0u);
    gBattlersCount = isDoubles ? 4u : 2u;
    gBattlerPositions[0] = B_POSITION_PLAYER_LEFT;
    gBattlerPositions[1] = B_POSITION_OPPONENT_LEFT;
    gBattlerPositions[2] = B_POSITION_PLAYER_RIGHT;
    gBattlerPositions[3] = B_POSITION_OPPONENT_RIGHT;
    gBattlerPartyIndexes[0] = 0;
    gBattlerPartyIndexes[1] = 0;
    gBattlerPartyIndexes[2] = 1;
    gBattlerPartyIndexes[3] = 1;
    memset(gSpecialStatuses, 0, sizeof(gSpecialStatuses));
    gBattlerAttacker = 0;
    gBattlerTarget = 1;
    gEffectBattler = 1;
    gBattleScripting.battler = 1;
    gCurrentMove = MOVE_THUNDERBOLT;
    gLastUsedItem = ITEM_NONE;
    gLastUsedAbility = ABILITY_NONE;
    TRAINER_BATTLE_PARAM.opponentA = TRAINER_NONE;
    TRAINER_BATTLE_PARAM.opponentB = TRAINER_NONE;
    gMain.inBattle = TRUE;
    memset(gBattleTextBuff1, EOS, sizeof(gBattleTextBuff1));
    memset(gBattleTextBuff2, EOS, sizeof(gBattleTextBuff2));
    memset(gBattleTextBuff3, EOS, sizeof(gBattleTextBuff3));
    gDisplayedStringBattle[0] = EOS;
    ZeroPlayerPartyMons();
    ZeroEnemyPartyMons();
}

static void EndBattleMsgFixture(void)
{
    gBattleStruct = sMsgFixture->savedBattleStruct;
    gBattleMsgDataPtr = sMsgFixture->battleMsgDataPtr;
    gBattleTypeFlags = sMsgFixture->battleTypeFlags;
    gBattlersCount = sMsgFixture->battlersCount;
    memcpy(gBattlerPositions, sMsgFixture->battlerPositions, sizeof(gBattlerPositions));
    memcpy(gBattlerPartyIndexes, sMsgFixture->battlerPartyIndexes, sizeof(gBattlerPartyIndexes));
    memcpy(gSpecialStatuses, sMsgFixture->specialStatuses, sizeof(gSpecialStatuses));
    gBattlerAttacker = sMsgFixture->attacker;
    gBattlerTarget = sMsgFixture->target;
    gEffectBattler = sMsgFixture->effect;
    gBattleScripting.battler = sMsgFixture->scrBattler;
    gCurrentMove = sMsgFixture->currentMove;
    gLastUsedItem = sMsgFixture->lastItem;
    gLastUsedAbility = sMsgFixture->lastAbility;
    TRAINER_BATTLE_PARAM.opponentA = sMsgFixture->opponentA;
    TRAINER_BATTLE_PARAM.opponentB = sMsgFixture->opponentB;
    gMain.inBattle = sMsgFixture->inBattle;
    memcpy(gBattleTextBuff1, sMsgFixture->buff1, sizeof(gBattleTextBuff1));
    memcpy(gBattleTextBuff2, sMsgFixture->buff2, sizeof(gBattleTextBuff2));
    memcpy(gBattleTextBuff3, sMsgFixture->buff3, sizeof(gBattleTextBuff3));
    memcpy(gDisplayedStringBattle, sMsgFixture->displayed, sizeof(gDisplayedStringBattle));
    Free(sMsgFixture);
    sMsgFixture = NULL;
}

TEST("CustomBattleMsgHd: HPTG packet enforces 464B ABI and Champions 4x/0.25x effectiveness tiers")
{
    struct CustomMgbaBattleMsgPacket pkt;

    EXPECT_EQ(sizeof(struct CustomMgbaBattleMsgMon), 24u);
    EXPECT_EQ(sizeof(struct CustomMgbaBattleMsgBuff), 32u);
    EXPECT_EQ(sizeof(struct CustomMgbaBattleMsgPacket), 464u);

    BeginBattleMsgFixture(FALSE, FALSE);
    CreateMonWithIVs(&gParties[B_TRAINER_PLAYER][0], SPECIES_RAICHU, 50, 0, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
    CreateMonWithIVs(&gParties[B_TRAINER_OPPONENT_A][0], SPECIES_GYARADOS, 50, 0, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);

    // 4x super effective -> Champions SUPER_4X ("超ばつぐん")
    gSpecialStatuses[1].storedTypeEffectiveness = UQ_4_12(4.0);
    CustomBattleMsgHd_BuildPacket(STRINGID_SUPEREFFECTIVE, 0, &pkt);
    EXPECT_EQ(pkt.magic, CUSTOM_MGBA_EXT_BATTLE_MSG_MAGIC);
    EXPECT_EQ(pkt.screenId, CUSTOM_MGBA_CMD_BATTLE_MSG_V1);
    EXPECT_EQ(pkt.effTier, CUSTOM_MGBA_BMSG_EFF_SUPER_4X);
    EXPECT_EQ(pkt.battlers[0].species, SPECIES_RAICHU);
    EXPECT_EQ(pkt.battlers[2].species, SPECIES_GYARADOS);
    EXPECT_EQ(pkt.battlers[0].nickUtf8[0], '\0');

    // 2x super effective -> SUPER_2X ("ばつぐん")
    gSpecialStatuses[1].storedTypeEffectiveness = UQ_4_12(2.0);
    CustomBattleMsgHd_BuildPacket(STRINGID_SUPEREFFECTIVE, 0, &pkt);
    EXPECT_EQ(pkt.effTier, CUSTOM_MGBA_BMSG_EFF_SUPER_2X);

    // 0.5x not very effective -> NVE_HALF ("いまひとつ")
    gSpecialStatuses[1].storedTypeEffectiveness = UQ_4_12(0.5);
    CustomBattleMsgHd_BuildPacket(STRINGID_NOTVERYEFFECTIVE, 0, &pkt);
    EXPECT_EQ(pkt.effTier, CUSTOM_MGBA_BMSG_EFF_NVE_HALF);

    // 0.25x doubly resisted -> Champions NVE_QUARTER ("かなり いまひとつ")
    gSpecialStatuses[1].storedTypeEffectiveness = UQ_4_12(0.25);
    CustomBattleMsgHd_BuildPacket(STRINGID_NOTVERYEFFECTIVE, 0, &pkt);
    EXPECT_EQ(pkt.effTier, CUSTOM_MGBA_BMSG_EFF_NVE_QUARTER);

    EndBattleMsgFixture();
}

TEST("CustomBattleMsgHd: decodes typed B_BUFF payloads and special switch subVariants")
{
    struct CustomMgbaBattleMsgPacket pkt;

    BeginBattleMsgFixture(FALSE, FALSE);
    CreateMonWithIVs(&gParties[B_TRAINER_PLAYER][0], SPECIES_CHARIZARD, 50, 0, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
    CreateMonWithIVs(&gParties[B_TRAINER_OPPONENT_A][0], SPECIES_RAPIDASH, 50, 0, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);

    // Stat rose sharply: buff1 = STAT_ATK, buff2 = B_BUFF_STRING(STRINGID_STATSHARPLY), buff3 = NUMBER(1234)
    gBattleTextBuff1[0] = B_BUFF_PLACEHOLDER_BEGIN;
    gBattleTextBuff1[1] = B_BUFF_STAT;
    gBattleTextBuff1[2] = STAT_ATK;
    gBattleTextBuff1[3] = B_BUFF_EOS;

    gBattleTextBuff2[0] = B_BUFF_PLACEHOLDER_BEGIN;
    gBattleTextBuff2[1] = B_BUFF_STRING;
    gBattleTextBuff2[2] = (u8)(STRINGID_STATSHARPLY & 0xFFu);
    gBattleTextBuff2[3] = (u8)(STRINGID_STATSHARPLY >> 8);
    gBattleTextBuff2[4] = B_BUFF_EOS;

    gBattleTextBuff3[0] = B_BUFF_PLACEHOLDER_BEGIN;
    gBattleTextBuff3[1] = B_BUFF_NUMBER;
    gBattleTextBuff3[2] = 2u;
    gBattleTextBuff3[3] = 4u;
    gBattleTextBuff3[4] = (u8)(1234u & 0xFFu);
    gBattleTextBuff3[5] = (u8)(1234u >> 8);
    gBattleTextBuff3[6] = B_BUFF_EOS;

    CustomBattleMsgHd_BuildPacket(STRINGID_STATROSE, 0, &pkt);
    EXPECT_EQ(pkt.buffs[0].kind, CUSTOM_MGBA_BMSG_BUFF_STAT);
    EXPECT_EQ(pkt.buffs[0].val0, STAT_ATK);
    EXPECT_EQ(pkt.buffs[1].kind, CUSTOM_MGBA_BMSG_BUFF_STRING);
    EXPECT_EQ(pkt.buffs[1].val0, STRINGID_STATSHARPLY);
    EXPECT_EQ(pkt.buffs[2].kind, CUSTOM_MGBA_BMSG_BUFF_NUMBER);
    EXPECT_EQ(pkt.buffs[2].numVal, 1234);

    // Special subVariants: INTROMSG (trainer), INTROSENDOUT (player), USEDMOVE
    CustomBattleMsgHd_BuildPacket(STRINGID_INTROMSG, 0, &pkt);
    EXPECT_EQ(pkt.subVariant, CUSTOM_MGBA_BMSG_SUB_INTRO_TRAINER1_WANTS);

    CustomBattleMsgHd_BuildPacket(STRINGID_INTROSENDOUT, 0, &pkt);
    EXPECT_EQ(pkt.subVariant, CUSTOM_MGBA_BMSG_SUB_SENDOUT_PLAYER_ONE);

    CustomBattleMsgHd_BuildPacket(STRINGID_INTROSENDOUT, 1, &pkt);
    EXPECT_EQ(pkt.subVariant, CUSTOM_MGBA_BMSG_SUB_SENDOUT_TRAINER1_ONE);

    gCurrentMove = MOVE_HEAT_WAVE;
    CustomBattleMsgHd_BuildPacket(STRINGID_USEDMOVE, 0, &pkt);
    EXPECT_EQ(pkt.subVariant, CUSTOM_MGBA_BMSG_SUB_USED_MOVE);
    EXPECT_EQ(pkt.currentMove, MOVE_HEAT_WAVE);

    // Publish helper stamps sequence and preserves magic/screenId cleanly.
    u32 prevSeq = CustomMgbaExt_GetLastBattleMsgPacket()->sequence;
    CustomMgbaExt_PublishBattleMsg(&pkt);
    EXPECT_EQ(CustomMgbaExt_GetLastBattleMsgPacket()->sequence, prevSeq + 1u);
    EXPECT_EQ(CustomMgbaExt_GetLastBattleMsgPacket()->magic, CUSTOM_MGBA_EXT_BATTLE_MSG_MAGIC);

    // Stock mGBA (Probe() == FALSE in headless runner) bypasses OnBufferString / OnPutMsgText safely.
    u32 seqAfter = CustomMgbaExt_GetLastBattleMsgPacket()->sequence;
    CustomBattleMsgHd_OnBufferString(STRINGID_SUPEREFFECTIVE, 0);
    CustomBattleMsgHd_OnPutMsgText(gDisplayedStringBattle);
    EXPECT_EQ(CustomMgbaExt_GetLastBattleMsgPacket()->sequence, seqAfter);

    EndBattleMsgFixture();
}

TEST("CustomBattleMsgHd: redacts Illusion disguise species and preserves custom nicknames")
{
    struct CustomMgbaBattleMsgPacket pkt;
    static const u8 sCustomNick[] = _("PIKA");

    BeginBattleMsgFixture(FALSE, FALSE);
    CreateMonWithIVs(&gParties[B_TRAINER_PLAYER][0], SPECIES_PIKACHU, 50, 0, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
    SetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_NICKNAME, sCustomNick);
    CreateMonWithIVs(&gParties[B_TRAINER_OPPONENT_A][0], SPECIES_ZOROARK, 50, 0, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
    CreateMonWithIVs(&gParties[B_TRAINER_OPPONENT_A][1], SPECIES_GENGAR, 50, 0, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);

    // Disguise opponent Zoroark (battler 1) as Gengar via gBattleStruct->illusion[1].mon.
    gBattleStruct->illusion[1].state = ILLUSION_ON;
    gBattleStruct->illusion[1].mon = &gParties[B_TRAINER_OPPONENT_A][1];

    CustomBattleMsgHd_BuildPacket(STRINGID_USEDMOVE, 1, &pkt);
    // Player custom nickname preserved as ASCII; opponent Illusion reports Gengar, NEVER Zoroark!
    EXPECT_EQ(pkt.battlers[0].species, SPECIES_PIKACHU);
    EXPECT_NE(pkt.battlers[0].sideFlags & CUSTOM_MGBA_BMSG_MON_HAS_CUSTOM_NICK, 0u);
    EXPECT_EQ(pkt.battlers[0].nickUtf8[0], 'P');
    EXPECT_EQ(pkt.battlers[0].nickUtf8[1], 'I');
    EXPECT_EQ(pkt.battlers[2].species, SPECIES_GENGAR);
    EXPECT_EQ(pkt.battlers[2].nickUtf8[0], '\0');

    EndBattleMsgFixture();
}

TEST("CustomBattleMsgHd: fast waitmessage pacing, replaceable battle windows, and IN_BATTLE flag")
{
    struct CustomMgbaBattleMsgPacket pkt;

    BeginBattleMsgFixture(FALSE, FALSE);
    CreateMonWithIVs(&gParties[B_TRAINER_PLAYER][0], SPECIES_RAICHU, 50, 0, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
    CreateMonWithIVs(&gParties[B_TRAINER_OPPONENT_A][0], SPECIES_GYARADOS, 50, 0, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);

    // Headless printer stays strictly disabled under test runner / stock mGBA.
    EXPECT(!CustomBattleMsgHd_ShouldUseHeadlessPrinter());
    EXPECT(!CustomBattleMsgHd_ShouldSkipVanillaBattleWindow(B_WIN_MSG));
    EXPECT_EQ(CustomBattleMsgHd_ResolveWaitMessageFrames(64u, 10u, A_BUTTON, A_BUTTON), 64u);

    // Pure waitmessage pacing: cap >36 -> 36, keep <=36, honor 8-frame floor, allow A/B skip >= 8.
    EXPECT_EQ(CustomBattleMsgHd_ComputeFastWaitFrames(64u, 0u, 0u, 0u), 36u);
    EXPECT_EQ(CustomBattleMsgHd_ComputeFastWaitFrames(32u, 0u, 0u, 0u), 32u);
    EXPECT_EQ(CustomBattleMsgHd_ComputeFastWaitFrames(16u, 0u, 0u, 0u), 16u);
    EXPECT_EQ(CustomBattleMsgHd_ComputeFastWaitFrames(64u, 4u, A_BUTTON, A_BUTTON), 36u);
    EXPECT_EQ(CustomBattleMsgHd_ComputeFastWaitFrames(64u, 8u, A_BUTTON, 0u), 9u);
    EXPECT_EQ(CustomBattleMsgHd_ComputeFastWaitFrames(64u, 12u, 0u, B_BUTTON), 13u);

    // Replaceable window classifier covers bottom HUD/msg/move-desc windows, keeps YESNO & LEVEL_UP intact.
    EXPECT(CustomBattleMsgHd_IsReplaceableBattleWindow(B_WIN_MSG));
    EXPECT(CustomBattleMsgHd_IsReplaceableBattleWindow(B_WIN_ACTION_PROMPT));
    EXPECT(CustomBattleMsgHd_IsReplaceableBattleWindow(B_WIN_ACTION_MENU));
    EXPECT(CustomBattleMsgHd_IsReplaceableBattleWindow(B_WIN_MOVE_NAME_1));
    EXPECT(CustomBattleMsgHd_IsReplaceableBattleWindow(B_WIN_MOVE_NAME_4));
    EXPECT(CustomBattleMsgHd_IsReplaceableBattleWindow(B_WIN_PP));
    EXPECT(CustomBattleMsgHd_IsReplaceableBattleWindow(B_WIN_PP_REMAINING));
    EXPECT(CustomBattleMsgHd_IsReplaceableBattleWindow(B_WIN_MOVE_TYPE));
    EXPECT(CustomBattleMsgHd_IsReplaceableBattleWindow(B_WIN_SWITCH_PROMPT));
    EXPECT(CustomBattleMsgHd_IsReplaceableBattleWindow(B_WIN_MOVE_DESCRIPTION));
    EXPECT(!CustomBattleMsgHd_IsReplaceableBattleWindow(B_WIN_YESNO));
    EXPECT(!CustomBattleMsgHd_IsReplaceableBattleWindow(B_WIN_LEVEL_UP_BOX));
    EXPECT(!CustomBattleMsgHd_IsReplaceableBattleWindow(B_WIN_VS_PLAYER));
    EXPECT(!CustomBattleMsgHd_IsReplaceableBattleWindow(B_WIN_OAK_OLD_MAN));

    // In-battle packets stamp CUSTOM_MGBA_BMSG_FLAG_IN_BATTLE for sticky bottom Stadium tray.
    CustomBattleMsgHd_BuildPacket(STRINGID_USEDMOVE, 0, &pkt);
    EXPECT_NE(pkt.flags & CUSTOM_MGBA_BMSG_FLAG_IN_BATTLE, 0u);

    EndBattleMsgFixture();
}

#endif // CUSTOM_MGBA_EXT

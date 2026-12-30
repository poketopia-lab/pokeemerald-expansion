#include "global.h"
#include "battle.h"
#include "battle_gimmick.h"
#include "battle_terastal.h"
#include "main.h"
#include "pokemon.h"
#include "constants/abilities.h"
#include "constants/battle.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/pokemon.h"
#include "constants/songs.h"
#include "constants/species.h"
#include "custom/battle_hud.h"
#include "custom/battle_ui.h"
#include "custom/colosseum.h"
#include "custom/mgba_ext.h"
#include "custom/save_data.h"
#if CUSTOM_BALANCE
#include "custom/balance.h"
#endif
#include "test/test.h"

#if CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HD_UI

static EWRAM_DATA struct BattleStruct sTestUiBattleStruct = {0};

struct BattleUiTestSavedGlobals
{
    struct BattleStruct *battleStruct;
    u32 battleTypeFlags;
    u8 battlersCount;
    u8 absentBattlerFlags;
    u16 battleWeather;
    u32 fieldStatuses;
    struct FieldTimer fieldTimers;
    u32 sideStatuses[NUM_BATTLE_SIDES];
    struct SideTimer sideTimers[NUM_BATTLE_SIDES];
    bool8 doingBattleAnim;
    u8 battlerPositions[MAX_BATTLERS_COUNT];
    enum PartySlot battlerPartyIndexes[MAX_BATTLERS_COUNT];
    struct BattlePokemon battleMons[MAX_BATTLERS_COUNT];
    u8 actionCursor[MAX_BATTLERS_COUNT];
    enum MoveSlot moveCursor[MAX_BATTLERS_COUNT];
    u8 battleTurnCounter;
};

static EWRAM_DATA struct BattleUiTestSavedGlobals sSavedUiGlobals = {0};

static void BeginBattleUiFixture(bool32 isDoubles, bool32 isWild)
{
    u32 i;

    sSavedUiGlobals.battleStruct = gBattleStruct;
    sSavedUiGlobals.battleTypeFlags = gBattleTypeFlags;
    sSavedUiGlobals.battlersCount = gBattlersCount;
    sSavedUiGlobals.absentBattlerFlags = gAbsentBattlerFlags;
    sSavedUiGlobals.battleWeather = gBattleWeather;
    sSavedUiGlobals.fieldStatuses = gFieldStatuses;
    sSavedUiGlobals.fieldTimers = gFieldTimers;
    memcpy(sSavedUiGlobals.sideStatuses, gSideStatuses, sizeof(gSideStatuses));
    memcpy(sSavedUiGlobals.sideTimers, gSideTimers, sizeof(gSideTimers));
    sSavedUiGlobals.doingBattleAnim = gDoingBattleAnim;
    memcpy(sSavedUiGlobals.battlerPositions, gBattlerPositions, sizeof(gBattlerPositions));
    memcpy(sSavedUiGlobals.battlerPartyIndexes, gBattlerPartyIndexes, sizeof(gBattlerPartyIndexes));
    memcpy(sSavedUiGlobals.battleMons, gBattleMons, sizeof(gBattleMons));
    memcpy(sSavedUiGlobals.actionCursor, gActionSelectionCursor, sizeof(gActionSelectionCursor));
    memcpy(sSavedUiGlobals.moveCursor, gMoveSelectionCursor, sizeof(gMoveSelectionCursor));
    sSavedUiGlobals.battleTurnCounter = gBattleResults.battleTurnCounter;

    memset(&sTestUiBattleStruct, 0, sizeof(sTestUiBattleStruct));
    gBattleStruct = &sTestUiBattleStruct;
    gBattleTypeFlags = (isWild ? 0u : BATTLE_TYPE_TRAINER) | (isDoubles ? BATTLE_TYPE_DOUBLE : 0u);
    gBattlersCount = isDoubles ? 4u : 2u;
    gAbsentBattlerFlags = 0;
    gBattleWeather = B_WEATHER_NONE;
    gFieldStatuses = 0;
    memset(&gFieldTimers, 0, sizeof(gFieldTimers));
    memset(gSideStatuses, 0, sizeof(gSideStatuses));
    memset(gSideTimers, 0, sizeof(gSideTimers));
    gDoingBattleAnim = FALSE;
    memset(gBattleMons, 0, sizeof(gBattleMons));
    memset(gActionSelectionCursor, 0, sizeof(gActionSelectionCursor));
    memset(gMoveSelectionCursor, 0, sizeof(gMoveSelectionCursor));
    gBattleResults.battleTurnCounter = 0;
    ZeroPlayerPartyMons();
    ZeroEnemyPartyMons();

    gBattlerPositions[B_BATTLER_0] = B_POSITION_PLAYER_LEFT;
    gBattlerPositions[B_BATTLER_1] = B_POSITION_OPPONENT_LEFT;
    gBattlerPositions[B_BATTLER_2] = B_POSITION_PLAYER_RIGHT;
    gBattlerPositions[B_BATTLER_3] = B_POSITION_OPPONENT_RIGHT;
    for (i = 0; i < MAX_BATTLERS_COUNT; i++)
        gBattlerPartyIndexes[i] = (enum PartySlot)(i / 2u);

    CustomSave_InitDefaults();
    CustomBattleHud_Reset();
    CustomBattleUi_Reset();
    CustomColosseum_AbortRun();
}

static void EndBattleUiFixture(void)
{
    CustomBattleUi_Reset();
    CustomBattleHud_Reset();
    CustomSave_InitDefaults();
    gBattleStruct = sSavedUiGlobals.battleStruct;
    gBattleTypeFlags = sSavedUiGlobals.battleTypeFlags;
    gBattlersCount = sSavedUiGlobals.battlersCount;
    gAbsentBattlerFlags = sSavedUiGlobals.absentBattlerFlags;
    gBattleWeather = sSavedUiGlobals.battleWeather;
    gFieldStatuses = sSavedUiGlobals.fieldStatuses;
    gFieldTimers = sSavedUiGlobals.fieldTimers;
    memcpy(gSideStatuses, sSavedUiGlobals.sideStatuses, sizeof(gSideStatuses));
    memcpy(gSideTimers, sSavedUiGlobals.sideTimers, sizeof(gSideTimers));
    gDoingBattleAnim = sSavedUiGlobals.doingBattleAnim;
    memcpy(gBattlerPositions, sSavedUiGlobals.battlerPositions, sizeof(gBattlerPositions));
    memcpy(gBattlerPartyIndexes, sSavedUiGlobals.battlerPartyIndexes, sizeof(gBattlerPartyIndexes));
    memcpy(gBattleMons, sSavedUiGlobals.battleMons, sizeof(gBattleMons));
    memcpy(gActionSelectionCursor, sSavedUiGlobals.actionCursor, sizeof(gActionSelectionCursor));
    memcpy(gMoveSelectionCursor, sSavedUiGlobals.moveCursor, sizeof(gMoveSelectionCursor));
    gBattleResults.battleTurnCounter = sSavedUiGlobals.battleTurnCounter;
}

static void SeedUiBattleMon(enum BattlerId battler, enum BattleTrainer trainer, enum PartySlot partySlot, enum Species species, u16 hp, u16 maxHp, enum Ability ability, enum Item item, enum Type teraType, const enum Move moves[4])
{
    struct Pokemon *partyMon = &gParties[trainer][partySlot];
    struct BattlePokemon *bmon = &gBattleMons[battler];
    u32 i;

    CreateMonWithIVs(partyMon, species, 50, 0x2468ACE0u + battler, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
    SetMonData(partyMon, MON_DATA_TERA_TYPE, &teraType);
    SetMonData(partyMon, MON_DATA_HELD_ITEM, &item);
    SetMonData(partyMon, MON_DATA_HP, &hp);
    for (i = 0; i < MAX_MON_MOVES; i++)
        SetMonMoveSlot(partyMon, moves[i], i);

    gBattlerPartyIndexes[battler] = partySlot;
    memset(bmon, 0, sizeof(*bmon));
    bmon->species = species;
    bmon->level = 50;
    bmon->hp = hp;
    bmon->maxHP = maxHp;
    bmon->ability = ability;
    bmon->item = item;
    bmon->types[0] = gSpeciesInfo[species].types[0];
    bmon->types[1] = gSpeciesInfo[species].types[1];
    bmon->types[2] = TYPE_MYSTERY;
    for (i = 0; i < NUM_BATTLE_STATS; i++)
        bmon->statStages[i] = DEFAULT_STAT_STAGE;
    for (i = 0; i < MAX_MON_MOVES; i++)
    {
        bmon->moves[i] = moves[i];
        bmon->pp[i] = (moves[i] != MOVE_NONE) ? GetMovePP(moves[i]) : 0u;
    }
}

TEST("CustomBattleUi: HPT8 ABI is 464 B and SaveBlock3 matches 1352 B v8")
{
    EXPECT_EQ(sizeof(struct CustomMgbaBattleUiSlot), 20u);
    EXPECT_EQ(sizeof(struct CustomMgbaBattleUiMove), 16u);
    EXPECT_EQ(sizeof(struct CustomMgbaBattleUiPacket), 464u);
    EXPECT_EQ(sizeof(struct CustomSaveData), 1348u);
    EXPECT_EQ(sizeof(struct SaveBlock3), 1352u);
    EXPECT_EQ(CUSTOM_SAVE_VERSION, 8u);
    EXPECT_EQ(CUSTOM_MGBA_VKEY_SURRENDER, (1u << 4));
}

TEST("CustomBattleUi: Battle Mode default hides Bag; Normal Mode reveals Bag and wild-only Run")
{
    u8 cursor = 0;

    CustomSave_InitDefaults();
    EXPECT_EQ(CustomBattleUi_IsBattleBagEnabled(), FALSE);
    EXPECT_EQ(CustomBattleUi_GetSurrenderMode(), CUSTOM_SURRENDER_MODE_DIALOG);

    // Battle Mode (bagEnabled=FALSE): [Ctr-Bot: POKEMON (2)] [Right: FIGHT (0)].
    // Both DOWN/LEFT move to POKEMON and UP/RIGHT return to FIGHT.
    EXPECT(CustomBattleUi_StepActionCursor(&cursor, DPAD_DOWN, FALSE, FALSE));
    EXPECT_EQ(cursor, 2u); /* POKEMON */
    EXPECT(!CustomBattleUi_StepActionCursor(&cursor, DPAD_DOWN, FALSE, FALSE));
    EXPECT_EQ(cursor, 2u); /* Cannot reach BAG (1) or RUN (3) */
    EXPECT(!CustomBattleUi_StepActionCursor(&cursor, DPAD_LEFT, FALSE, FALSE));
    EXPECT_EQ(cursor, 2u);
    EXPECT(CustomBattleUi_StepActionCursor(&cursor, DPAD_UP, FALSE, FALSE));
    EXPECT_EQ(cursor, 0u); /* FIGHT */
    EXPECT(CustomBattleUi_StepActionCursor(&cursor, DPAD_LEFT, FALSE, FALSE));
    EXPECT_EQ(cursor, 2u); /* POKEMON via LEFT */
    EXPECT(CustomBattleUi_StepActionCursor(&cursor, DPAD_RIGHT, FALSE, FALSE));
    EXPECT_EQ(cursor, 0u); /* FIGHT via RIGHT */

    // Invalid stale cursor (BAG=1 or RUN=3) snaps cleanly back to FIGHT (0) in Battle Mode.
    cursor = 1u;
    EXPECT(CustomBattleUi_StepActionCursor(&cursor, 0, FALSE, TRUE));
    EXPECT_EQ(cursor, 0u);
    cursor = 3u;
    EXPECT(CustomBattleUi_StepActionCursor(&cursor, 0, FALSE, TRUE));
    EXPECT_EQ(cursor, 0u);

    // Normal Mode Trainer (bagEnabled=TRUE, isWild=FALSE):
    //   [Top-Left: Context] [Ctr-Top: BAG (1)]     [Right: FIGHT (0)]
    //   [Bot-Left: Cancel]  [Ctr-Bot: POKEMON (2)] [Right: FIGHT (0)]; RUN (3) unreachable.
    CustomBattleUi_SetBattleBagEnabled(TRUE);
    EXPECT_EQ(CustomBattleUi_IsBattleBagEnabled(), TRUE);
    cursor = 0u;
    EXPECT(CustomBattleUi_StepActionCursor(&cursor, DPAD_DOWN, TRUE, FALSE));
    EXPECT_EQ(cursor, 2u); /* FIGHT -> DOWN -> POKEMON */
    EXPECT(!CustomBattleUi_StepActionCursor(&cursor, DPAD_LEFT, TRUE, FALSE));
    EXPECT_EQ(cursor, 2u); /* RUN forbidden in Trainer main dock */
    EXPECT(CustomBattleUi_StepActionCursor(&cursor, DPAD_UP, TRUE, FALSE));
    EXPECT_EQ(cursor, 1u); /* POKEMON -> UP -> BAG */
    EXPECT(CustomBattleUi_StepActionCursor(&cursor, DPAD_DOWN, TRUE, FALSE));
    EXPECT_EQ(cursor, 2u); /* BAG -> DOWN -> POKEMON */
    EXPECT(CustomBattleUi_StepActionCursor(&cursor, DPAD_RIGHT, TRUE, FALSE));
    EXPECT_EQ(cursor, 0u); /* POKEMON -> RIGHT -> FIGHT */
    EXPECT(CustomBattleUi_StepActionCursor(&cursor, DPAD_LEFT, TRUE, FALSE));
    EXPECT_EQ(cursor, 1u); /* FIGHT -> LEFT -> BAG */
    EXPECT(CustomBattleUi_StepActionCursor(&cursor, DPAD_RIGHT, TRUE, FALSE));
    EXPECT_EQ(cursor, 0u); /* BAG -> RIGHT -> FIGHT */
    cursor = 3u;
    EXPECT(CustomBattleUi_StepActionCursor(&cursor, 0, TRUE, FALSE));
    EXPECT_EQ(cursor, 0u);

    // Normal Mode Wild (bagEnabled=TRUE, isWild=TRUE):
    //   [Top-Left: Context] [Ctr-Top: BAG (1)]     [Right: FIGHT (0)]
    //   [Bot-Left: RUN (3)] [Ctr-Bot: POKEMON (2)] [Right: FIGHT (0)]
    cursor = 0u;
    EXPECT(CustomBattleUi_StepActionCursor(&cursor, DPAD_DOWN, TRUE, TRUE));
    EXPECT_EQ(cursor, 2u); /* FIGHT -> DOWN -> POKEMON */
    EXPECT(CustomBattleUi_StepActionCursor(&cursor, DPAD_LEFT, TRUE, TRUE));
    EXPECT_EQ(cursor, 3u); /* POKEMON -> LEFT -> RUN */
    EXPECT(CustomBattleUi_StepActionCursor(&cursor, DPAD_RIGHT, TRUE, TRUE));
    EXPECT_EQ(cursor, 2u); /* RUN -> RIGHT -> POKEMON */
    EXPECT(CustomBattleUi_StepActionCursor(&cursor, DPAD_LEFT, TRUE, TRUE));
    EXPECT_EQ(cursor, 3u); /* RUN */
    EXPECT(CustomBattleUi_StepActionCursor(&cursor, DPAD_UP, TRUE, TRUE));
    EXPECT_EQ(cursor, 1u); /* RUN -> UP -> BAG */
    EXPECT(CustomBattleUi_StepActionCursor(&cursor, DPAD_LEFT, TRUE, TRUE));
    EXPECT_EQ(cursor, 3u); /* BAG -> LEFT -> RUN */
    EXPECT(CustomBattleUi_StepActionCursor(&cursor, DPAD_UP, TRUE, TRUE));
    EXPECT_EQ(cursor, 1u); /* BAG */
    EXPECT(CustomBattleUi_StepActionCursor(&cursor, DPAD_RIGHT, TRUE, TRUE));
    EXPECT_EQ(cursor, 0u); /* BAG -> RIGHT -> FIGHT */
    EXPECT(CustomBattleUi_StepActionCursor(&cursor, DPAD_LEFT, TRUE, TRUE));
    EXPECT_EQ(cursor, 1u); /* FIGHT -> LEFT -> BAG */
    EXPECT(CustomBattleUi_StepActionCursor(&cursor, DPAD_DOWN, TRUE, TRUE));
    EXPECT_EQ(cursor, 2u); /* BAG -> DOWN -> POKEMON */
    EXPECT(CustomBattleUi_StepActionCursor(&cursor, DPAD_RIGHT, TRUE, TRUE));
    EXPECT_EQ(cursor, 0u); /* POKEMON -> RIGHT -> FIGHT */

    CustomSave_InitDefaults();
}

TEST("CustomBattleUi: Surrender dialog starts at unselected 0, ignores A on 0, Left=YES, Right=NO, B cancels with SE")
{
    bool32 confirmed = FALSE;
    u16 seId = 0;

    CustomSave_InitDefaults();
    CustomBattleUi_Reset();
    CustomBattleUi_SetSurrenderMode(CUSTOM_SURRENDER_MODE_DIALOG);

    // Single rising edge of SURRENDER opens dialog at cursor 0 (unselected).
    EXPECT(CustomBattleUi_StepSurrenderInput(0, CUSTOM_MGBA_VKEY_SURRENDER, &confirmed, &seId));
    EXPECT(CustomBattleUi_IsSurrenderDialogOpen());
    EXPECT_EQ(CustomBattleUi_GetSurrenderCursor(), CUSTOM_SURRENDER_CURSOR_NONE);
    EXPECT(!confirmed);
    EXPECT_EQ(seId, SE_SELECT);

    // Pressing A while unselected (0) MUST neither confirm nor cancel, and plays SE_BOO.
    EXPECT(CustomBattleUi_StepSurrenderInput(A_BUTTON, 0, &confirmed, &seId));
    EXPECT(CustomBattleUi_IsSurrenderDialogOpen());
    EXPECT_EQ(CustomBattleUi_GetSurrenderCursor(), CUSTOM_SURRENDER_CURSOR_NONE);
    EXPECT(!confirmed);
    EXPECT_EQ(seId, SE_BOO);

    // First DPAD_RIGHT selects NO (2) with SE_SELECT; pressing A cancels without surrender.
    EXPECT(CustomBattleUi_StepSurrenderInput(DPAD_RIGHT, 0, &confirmed, &seId));
    EXPECT_EQ(CustomBattleUi_GetSurrenderCursor(), CUSTOM_SURRENDER_CURSOR_NO);
    EXPECT_EQ(seId, SE_SELECT);
    EXPECT(CustomBattleUi_StepSurrenderInput(A_BUTTON, 0, &confirmed, &seId));
    EXPECT(!CustomBattleUi_IsSurrenderDialogOpen());
    EXPECT(!confirmed);
    EXPECT_EQ(seId, SE_SELECT);

    // Re-open -> B cancels directly from unselected (0).
    EXPECT(CustomBattleUi_StepSurrenderInput(0, CUSTOM_MGBA_VKEY_SURRENDER, &confirmed, &seId));
    EXPECT_EQ(CustomBattleUi_GetSurrenderCursor(), CUSTOM_SURRENDER_CURSOR_NONE);
    EXPECT(CustomBattleUi_StepSurrenderInput(B_BUTTON, 0, &confirmed, &seId));
    EXPECT(!CustomBattleUi_IsSurrenderDialogOpen());
    EXPECT(!confirmed);
    EXPECT_EQ(seId, SE_SELECT);

    // Re-open -> DPAD_LEFT selects YES (1) -> B still cancels without surrender.
    EXPECT(CustomBattleUi_StepSurrenderInput(0, CUSTOM_MGBA_VKEY_SURRENDER, &confirmed, &seId));
    EXPECT(CustomBattleUi_StepSurrenderInput(DPAD_LEFT, 0, &confirmed, &seId));
    EXPECT_EQ(CustomBattleUi_GetSurrenderCursor(), CUSTOM_SURRENDER_CURSOR_YES);
    EXPECT_EQ(seId, SE_SELECT);
    EXPECT(CustomBattleUi_StepSurrenderInput(B_BUTTON, 0, &confirmed, &seId));
    EXPECT(!CustomBattleUi_IsSurrenderDialogOpen());
    EXPECT(!confirmed);

    // Re-open -> DPAD_LEFT selects YES (1) -> A confirms surrender with SE_SELECT.
    EXPECT(CustomBattleUi_StepSurrenderInput(0, CUSTOM_MGBA_VKEY_SURRENDER, &confirmed, &seId));
    EXPECT(CustomBattleUi_StepSurrenderInput(DPAD_LEFT, 0, &confirmed, &seId));
    EXPECT(CustomBattleUi_StepSurrenderInput(A_BUTTON, 0, &confirmed, &seId));
    EXPECT(!CustomBattleUi_IsSurrenderDialogOpen());
    EXPECT(confirmed);
    EXPECT_EQ(seId, SE_SELECT);

    CustomBattleUi_Reset();
}

TEST("CustomBattleUi: Surrender modes 1 (HOLD) and 2 (HOLD+DIALOG) enforce hold gauge and release reset")
{
    bool32 confirmed = FALSE;
    u16 seId = 0;
    u32 f;

    CustomSave_InitDefaults();
    CustomBattleUi_Reset();

    // Mode 1 (HOLD): early release resets gauge to 0 without surrendering.
    CustomBattleUi_SetSurrenderMode(CUSTOM_SURRENDER_MODE_HOLD);
    EXPECT_EQ(CustomBattleUi_GetSurrenderMode(), CUSTOM_SURRENDER_MODE_HOLD);
    for (f = 0; f < 12u; f++)
    {
        EXPECT(CustomBattleUi_StepSurrenderInput(0, CUSTOM_MGBA_VKEY_SURRENDER, &confirmed, &seId));
        EXPECT(!confirmed);
        EXPECT(!CustomBattleUi_IsSurrenderDialogOpen());
    }
    EXPECT_GT(CustomBattleUi_GetSurrenderHoldPercent(), 0u);
    EXPECT_LT(CustomBattleUi_GetSurrenderHoldPercent(), 100u);

    // Release clears gauge cleanly.
    EXPECT(!CustomBattleUi_StepSurrenderInput(0, 0, &confirmed, &seId));
    EXPECT_EQ(CustomBattleUi_GetSurrenderHoldPercent(), 0u);

    // Hold full duration completes surrender directly (no dialog).
    for (f = 0; f < CUSTOM_SURRENDER_HOLD_FRAMES; f++)
        EXPECT(CustomBattleUi_StepSurrenderInput(0, CUSTOM_MGBA_VKEY_SURRENDER, &confirmed, &seId));
    EXPECT(confirmed);
    EXPECT(!CustomBattleUi_IsSurrenderDialogOpen());
    EXPECT_EQ(seId, SE_SELECT);

    // Release key before testing Mode 2 (HOLD + DIALOG).
    EXPECT(!CustomBattleUi_StepSurrenderInput(0, 0, &confirmed, &seId));
    CustomBattleUi_SetSurrenderMode(CUSTOM_SURRENDER_MODE_HOLD_DIALOG);
    EXPECT_EQ(CustomBattleUi_GetSurrenderMode(), CUSTOM_SURRENDER_MODE_HOLD_DIALOG);

    for (f = 0; f < CUSTOM_SURRENDER_HOLD_FRAMES; f++)
        EXPECT(CustomBattleUi_StepSurrenderInput(0, CUSTOM_MGBA_VKEY_SURRENDER, &confirmed, &seId));
    EXPECT(!confirmed);
    EXPECT(CustomBattleUi_IsSurrenderDialogOpen());
    EXPECT_EQ(CustomBattleUi_GetSurrenderCursor(), CUSTOM_SURRENDER_CURSOR_NONE);
    EXPECT_EQ(seId, SE_SELECT);

    // Selecting Left (YES) + A confirms surrender from HOLD+DIALOG.
    EXPECT(CustomBattleUi_StepSurrenderInput(DPAD_LEFT, 0, &confirmed, &seId));
    EXPECT(CustomBattleUi_StepSurrenderInput(A_BUTTON, 0, &confirmed, &seId));
    EXPECT(confirmed);
    EXPECT(!CustomBattleUi_IsSurrenderDialogOpen());

    CustomBattleUi_Reset();
    CustomSave_InitDefaults();
}

TEST("CustomBattleUi: HPT8 redacts opponent secrets and exposes player moves & multi-gimmicks")
{
    static const enum Move sP0Moves[4] = { MOVE_COLLISION_COURSE, MOVE_FREEZE_DRY, MOVE_FLARE_BLITZ, MOVE_PROTECT };
    static const enum Move sO0Moves[4] = { MOVE_JUDGMENT, MOVE_RECOVER, MOVE_EXTREME_SPEED, MOVE_PROTECT };
    static const enum Move sO1Moves[4] = { MOVE_MOONBLAST, MOVE_SHADOW_BALL, MOVE_PROTECT, MOVE_NONE };
    struct CustomMgbaBattleUiPacket pkt;

    BeginBattleUiFixture(TRUE, FALSE);
    SeedUiBattleMon(B_BATTLER_0, B_TRAINER_PLAYER, 0, SPECIES_KORAIDON, 132, 176, ABILITY_ORICHALCUM_PULSE, ITEM_CLEAR_AMULET, TYPE_FIRE, sP0Moves);
    SeedUiBattleMon(B_BATTLER_2, B_TRAINER_PLAYER, 1, SPECIES_INCINEROAR, 202, 202, ABILITY_INTIMIDATE, ITEM_SITRUS_BERRY, TYPE_GRASS, sP0Moves);
    SeedUiBattleMon(B_BATTLER_1, B_TRAINER_OPPONENT_A, 0, SPECIES_ARCEUS_FAIRY, 113, 227, ABILITY_MULTITYPE, ITEM_PIXIE_PLATE, TYPE_FAIRY, sO0Moves);
    SeedUiBattleMon(B_BATTLER_3, B_TRAINER_OPPONENT_A, 1, SPECIES_ZOROARK, 90, 120, ABILITY_ILLUSION, ITEM_FOCUS_SASH, TYPE_GHOST, sO1Moves);

    // Disguise opponent Zoroark as Swampert via Illusion.
    CreateMonWithIVs(&gParties[B_TRAINER_OPPONENT_A][2], SPECIES_SWAMPERT, 50, 77, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
    gBattleStruct->illusion[B_BATTLER_3].state = ILLUSION_ON;
    gBattleStruct->illusion[B_BATTLER_3].mon = &gParties[B_TRAINER_OPPONENT_A][2];

    // Seed two simultaneous usable gimmicks (Mega + Tera) on Player 0.
    gBattleStruct->gimmick.usableGimmick[B_BATTLER_0] = GIMMICK_TERA;
#if CUSTOM_GIMMICK_SELECT
    gBattleStruct->gimmick.usableGimmickMask[B_BATTLER_0] = (1u << GIMMICK_MEGA) | (1u << GIMMICK_TERA);
#endif
    gBattleStruct->gimmick.playerSelect = TRUE;

    CustomBattleUi_BuildPacket(&pkt, B_BATTLER_0, CUSTOM_MGBA_BATTLE_UI_PHASE_MOVE);

    EXPECT_EQ(pkt.magic, CUSTOM_MGBA_EXT_BATTLE_UI_MAGIC);
    EXPECT_EQ(pkt.screenId, CUSTOM_MGBA_CMD_BATTLE_UI_V1);
    EXPECT_EQ(pkt.active, 1u);
    EXPECT_EQ(pkt.phase, CUSTOM_MGBA_BATTLE_UI_PHASE_MOVE);
    EXPECT_EQ(pkt.bagEnabled, 0u);
    EXPECT_EQ(pkt.selectedGimmick, GIMMICK_TERA);
    EXPECT_EQ(pkt.gimmickArmed, 1u);
#if CUSTOM_GIMMICK_SELECT
    EXPECT_EQ(pkt.usableGimmickMask, (1u << GIMMICK_MEGA) | (1u << GIMMICK_TERA));
#endif

    // Player slot 0 discloses exact HP & held item.
    EXPECT_EQ(pkt.battlers[0].species, SPECIES_KORAIDON);
    EXPECT_EQ(pkt.battlers[0].hp, 132u);
    EXPECT_EQ(pkt.battlers[0].maxHp, 176u);
    EXPECT_EQ(pkt.battlers[0].heldItem, ITEM_CLEAR_AMULET);

    // Opponent slot 2 (Arceus-Fairy): strictly zeroed HP/item/unrevealed Tera and hidden Plate type.
    EXPECT_EQ(pkt.battlers[2].hp, 0u);
    EXPECT_EQ(pkt.battlers[2].maxHp, 0u);
    EXPECT_EQ(pkt.battlers[2].heldItem, 0u);
    EXPECT_EQ(pkt.battlers[2].hpPercent, 49u);
    EXPECT_EQ(pkt.battlers[2].teraType, TYPE_NONE);
    EXPECT_EQ(pkt.battlers[2].typeDisplayPolicy, TYPE_DISPLAY_HIDDEN);
    EXPECT_EQ(pkt.battlers[2].type1, TYPE_MYSTERY);

    // Opponent slot 3 (Illusion Zoroark disguised as Swampert): shows Swampert Water/Ground, zero raw HP/item.
    EXPECT_EQ(pkt.battlers[3].species, SPECIES_SWAMPERT);
    EXPECT_EQ(pkt.battlers[3].hp, 0u);
    EXPECT_EQ(pkt.battlers[3].maxHp, 0u);
    EXPECT_EQ(pkt.battlers[3].heldItem, 0u);
    EXPECT_EQ(pkt.battlers[3].type1, TYPE_WATER);
    EXPECT_EQ(pkt.battlers[3].type2, TYPE_GROUND);

    // Player Freeze-Dry (move index 1): hidden vs Arceus (NONE), 4x vs Illusion Swampert (QUAD).
    EXPECT_EQ(pkt.moves[1].move, MOVE_FREEZE_DRY);
    EXPECT_EQ(pkt.moves[1].effVsOpp0, CUSTOM_MGBA_EFF_NONE);
    EXPECT_EQ(pkt.moves[1].effVsOpp1, CUSTOM_MGBA_EFF_QUAD);

    EndBattleUiFixture();
}

TEST("CustomBattleUi: Stock mGBA (Probe() == FALSE) bypasses all battle hooks cleanly")
{
    bool8 prevInBattle = gMain.inBattle;

    BeginBattleUiFixture(FALSE, FALSE);
    gMain.inBattle = TRUE;

    EXPECT_EQ(CustomMgbaExt_Probe(), FALSE);
    EXPECT_EQ(CustomBattleUi_ShouldHideVanillaHud(), FALSE);
    EXPECT_EQ(CustomBattleUi_CanUseBagInCurrentBattle(), TRUE);
    EXPECT_EQ(CustomBattleUi_TryHandleActionInput(B_BATTLER_0), FALSE);
    EXPECT_EQ(CustomBattleUi_TryHandleMoveOrTargetInput(B_BATTLER_0, CUSTOM_MGBA_BATTLE_UI_PHASE_MOVE), FALSE);
    EXPECT_EQ(CustomBattleUi_IsSurrenderDialogOpen(), FALSE);

    gMain.inBattle = prevInBattle;
    EndBattleUiFixture();
}

TEST("CustomBattleUi: Direct [Y] and [X] Action shortcuts respect Battle/Normal mode and edge latching")
{
    u8 action = B_ACTION_NONE;

    CustomSave_InitDefaults();
    CustomBattleUi_Reset();

    // Battle Mode (bagEnabled=FALSE): [Y] opens Switch; [X] is strictly ignored.
    EXPECT(!CustomBattleUi_StepActionShortcut(CUSTOM_MGBA_VKEY_X, FALSE, &action));
    EXPECT_EQ(action, B_ACTION_NONE);
    EXPECT(!CustomBattleUi_StepActionShortcut(0, FALSE, &action));

    EXPECT(CustomBattleUi_StepActionShortcut(CUSTOM_MGBA_VKEY_Y, FALSE, &action));
    EXPECT_EQ(action, B_ACTION_SWITCH);
    // Holding [Y] must not double-fire.
    EXPECT(!CustomBattleUi_StepActionShortcut(CUSTOM_MGBA_VKEY_Y, FALSE, &action));
    EXPECT_EQ(action, B_ACTION_NONE);
    EXPECT(!CustomBattleUi_StepActionShortcut(0, FALSE, &action));

    // Normal Mode (bagEnabled=TRUE): [X] opens Bag and [Y] opens Switch.
    EXPECT(CustomBattleUi_StepActionShortcut(CUSTOM_MGBA_VKEY_X, TRUE, &action));
    EXPECT_EQ(action, B_ACTION_USE_ITEM);
    EXPECT(!CustomBattleUi_StepActionShortcut(CUSTOM_MGBA_VKEY_X, TRUE, &action));
    EXPECT(!CustomBattleUi_StepActionShortcut(0, TRUE, &action));

    // Latching held keys across HPT5/hide prevents a false rising edge on resume.
    CustomBattleUi_CancelSurrenderHoldAndLatchKeys(CUSTOM_MGBA_VKEY_Y | CUSTOM_MGBA_VKEY_X);
    EXPECT(!CustomBattleUi_StepActionShortcut(CUSTOM_MGBA_VKEY_Y | CUSTOM_MGBA_VKEY_X, TRUE, &action));
    EXPECT_EQ(action, B_ACTION_NONE);
    EXPECT(!CustomBattleUi_StepActionShortcut(0, TRUE, &action));
    EXPECT(CustomBattleUi_StepActionShortcut(CUSTOM_MGBA_VKEY_Y, TRUE, &action));
    EXPECT_EQ(action, B_ACTION_SWITCH);

    CustomBattleUi_Reset();
}

TEST("CustomBattleUi: LIVE phase reports healthbars, stat stages, acting ability, and masks opponent extenders")
{
    static const enum Move sP0Moves[4] = { MOVE_COLLISION_COURSE, MOVE_FLARE_BLITZ, MOVE_PROTECT, MOVE_NONE };
    static const enum Move sO0Moves[4] = { MOVE_JUDGMENT, MOVE_RECOVER, MOVE_PROTECT, MOVE_NONE };
    struct CustomMgbaBattleUiPacket pkt;

    BeginBattleUiFixture(TRUE, FALSE);
    SeedUiBattleMon(B_BATTLER_0, B_TRAINER_PLAYER, 0, SPECIES_KORAIDON, 132, 176, ABILITY_ORICHALCUM_PULSE, ITEM_CLEAR_AMULET, TYPE_FIRE, sP0Moves);
    SeedUiBattleMon(B_BATTLER_2, B_TRAINER_PLAYER, 1, SPECIES_INCINEROAR, 202, 202, ABILITY_INTIMIDATE, ITEM_SITRUS_BERRY, TYPE_GRASS, sP0Moves);
    SeedUiBattleMon(B_BATTLER_1, B_TRAINER_OPPONENT_A, 0, SPECIES_ARCEUS_FAIRY, 113, 227, ABILITY_MULTITYPE, ITEM_PIXIE_PLATE, TYPE_FAIRY, sO0Moves);
    SeedUiBattleMon(B_BATTLER_3, B_TRAINER_OPPONENT_A, 1, SPECIES_GARCHOMP, 183, 183, ABILITY_ROUGH_SKIN, ITEM_FOCUS_SASH, TYPE_STEEL, sO0Moves);

    // Seed stat stages, opponent Heat Rock Sun (8t -> masked 5t), Light Clay Reflect (P=8t, O=8t -> masked 5t), Trick Room, Tailwind, Hazards.
    gBattleMons[B_BATTLER_0].statStages[STAT_ATK] = DEFAULT_STAT_STAGE + 2;
    gBattleMons[B_BATTLER_3].statStages[STAT_SPEED] = DEFAULT_STAT_STAGE - 1;
    gBattleWeather = B_WEATHER_SUN;
    gBattleStruct->weatherSide = B_SIDE_OPPONENT;
    gBattleStruct->weatherDuration = 8;
    gBattleStruct->weatherDurationTotal = 8;
    gFieldStatuses = STATUS_FIELD_TRICK_ROOM;
    gFieldTimers.trickRoomTimer = 4;
    gSideStatuses[B_SIDE_PLAYER] = SIDE_STATUS_REFLECT | SIDE_STATUS_TAILWIND;
    gSideTimers[B_SIDE_PLAYER].reflectTimer = 8;
    gSideTimers[B_SIDE_PLAYER].reflectTimerTotal = 8;
    gSideTimers[B_SIDE_PLAYER].tailwindTimer = 3;
    gSideStatuses[B_SIDE_OPPONENT] = SIDE_STATUS_REFLECT;
    gSideTimers[B_SIDE_OPPONENT].reflectTimer = 8;
    gSideTimers[B_SIDE_OPPONENT].reflectTimerTotal = 8;
    gBattleStruct->hazardsQueue[B_SIDE_OPPONENT][0] = HAZARDS_STEALTH_ROCK;
    gBattleStruct->hazardsQueue[B_SIDE_OPPONENT][1] = HAZARDS_SPIKES;
    gSideTimers[B_SIDE_OPPONENT].spikesAmount = 2;
    gDoingBattleAnim = TRUE;

    // Logical visibility for slots 0, 2, 3 (leaving slot 1 hidden).
    CustomBattleUi_NotifyHealthboxVisibility(B_BATTLER_0, TRUE);
    CustomBattleUi_NotifyHealthboxVisibility(B_BATTLER_1, TRUE);
    CustomBattleUi_NotifyHealthboxVisibility(B_BATTLER_3, TRUE);
    EXPECT_EQ(CustomBattleUi_GetLogicalHealthboxMask(), (u8)((1u << 0) | (1u << 2) | (1u << 3)));

    CustomBattleUi_BuildPacket(&pkt, B_BATTLER_0, CUSTOM_MGBA_BATTLE_UI_PHASE_LIVE);
    EXPECT_EQ(pkt.active, 1u);
    EXPECT_EQ(pkt.phase, CUSTOM_MGBA_BATTLE_UI_PHASE_LIVE);
    EXPECT_EQ(pkt.actingSlot, 0xFFu);
    EXPECT_EQ(pkt.actingAbility, 0u);
    EXPECT_EQ((pkt.uiFlags & CUSTOM_MGBA_BATTLE_UI_FLAG_DOING_ANIM), CUSTOM_MGBA_BATTLE_UI_FLAG_DOING_ANIM);
    EXPECT_EQ(pkt.slotHudVisibleMask, (u8)((1u << 0) | (1u << 2) | (1u << 3)));
    EXPECT_EQ(pkt.statStages[0][0], 2);
    EXPECT_EQ(pkt.statStages[3][4], -1);
    EXPECT_EQ(pkt.slotHpFrac[0], 191u);
    EXPECT_EQ(pkt.slotHpFrac[2], 126u);
    EXPECT_EQ(pkt.battlers[2].hp, 0u);
    EXPECT_EQ(pkt.battlers[2].maxHp, 0u);
    EXPECT_EQ(pkt.battlers[2].heldItem, 0u);
    EXPECT_EQ(pkt.weatherTurns, 5u);
    EXPECT_EQ(pkt.trickRoomTurns, 4u);
    EXPECT_EQ(pkt.sideReflectTurns[B_SIDE_PLAYER], 8u);
    EXPECT_EQ(pkt.sideReflectTurns[B_SIDE_OPPONENT], 5u);
    EXPECT_EQ(pkt.sideTailwindTurns[B_SIDE_PLAYER], 3u);
    EXPECT_EQ((pkt.sideHazardFlags[B_SIDE_OPPONENT] & CUSTOM_MGBA_BATTLE_HAZARD_STEALTH_ROCK), CUSTOM_MGBA_BATTLE_HAZARD_STEALTH_ROCK);
    EXPECT_EQ(pkt.sideSpikes[B_SIDE_OPPONENT], 2u);

    // Command phase on Doubles Player Right (B_BATTLER_2) reports actingAbility and slot 0 action-done cue.
    gDoingBattleAnim = FALSE;
    CustomBattleUi_BuildPacket(&pkt, B_BATTLER_2, CUSTOM_MGBA_BATTLE_UI_PHASE_ACTION);
    EXPECT_EQ(pkt.actingSlot, 1u);
    EXPECT_EQ(pkt.actingAbility, ABILITY_INTIMIDATE);
    EXPECT_EQ(pkt.canCancelPartner, 1u);
    EXPECT_EQ(pkt.slotActionDoneMask, (u8)(1u << 0));

    // Closing battle screen clears logical healthbox mask cleanly.
    CustomBattleUi_OnCloseBattleScreen();
    EXPECT_EQ(CustomBattleUi_GetLogicalHealthboxMask(), 0u);

    EndBattleUiFixture();
}

TEST("CustomBattleUi: Non-forfeitable battle (!CAN_FORFEIT) blocks DIALOG, HOLD, and HOLD+DIALOG")
{
    struct CustomMgbaBattleUiPacket pkt;
    bool32 confirmed = FALSE;
    u16 seId = 0;
    u32 f;

    BeginBattleUiFixture(FALSE, FALSE);
    // Secret Base trainer battle matches BATTLE_TYPE_RECORDED_INVALID -> CanPlayerForfeitNormalTrainerBattle() == FALSE.
    gBattleTypeFlags = BATTLE_TYPE_TRAINER | BATTLE_TYPE_SECRET_BASE;
    EXPECT_EQ(CustomBattleUi_CanForfeitInCurrentBattle(), FALSE);

    CustomBattleUi_BuildPacket(&pkt, B_BATTLER_0, CUSTOM_MGBA_BATTLE_UI_PHASE_ACTION);
    EXPECT_EQ((pkt.uiFlags & CUSTOM_MGBA_BATTLE_UI_FLAG_CAN_FORFEIT), 0u);

    // Mode 0 (DIALOG): rising edge does not open dialog or play SE.
    CustomBattleUi_SetSurrenderMode(CUSTOM_SURRENDER_MODE_DIALOG);
    EXPECT(!CustomBattleUi_StepSurrenderInput(0, CUSTOM_MGBA_VKEY_SURRENDER, &confirmed, &seId));
    EXPECT(!CustomBattleUi_IsSurrenderDialogOpen());
    EXPECT(!confirmed);
    EXPECT_EQ(seId, 0u);
    EXPECT(!CustomBattleUi_StepSurrenderInput(0, 0, &confirmed, &seId));

    // Mode 1 (HOLD): full hold never charges gauge or confirms surrender.
    CustomBattleUi_SetSurrenderMode(CUSTOM_SURRENDER_MODE_HOLD);
    for (f = 0; f < CUSTOM_SURRENDER_HOLD_FRAMES + 4u; f++)
    {
        EXPECT(!CustomBattleUi_StepSurrenderInput(0, CUSTOM_MGBA_VKEY_SURRENDER, &confirmed, &seId));
        EXPECT(!confirmed);
        EXPECT_EQ(seId, 0u);
        EXPECT_EQ(CustomBattleUi_GetSurrenderHoldPercent(), 0u);
    }
    EXPECT(!CustomBattleUi_StepSurrenderInput(0, 0, &confirmed, &seId));

    // Mode 2 (HOLD + DIALOG): full hold never charges gauge or opens dialog.
    CustomBattleUi_SetSurrenderMode(CUSTOM_SURRENDER_MODE_HOLD_DIALOG);
    for (f = 0; f < CUSTOM_SURRENDER_HOLD_FRAMES + 4u; f++)
    {
        EXPECT(!CustomBattleUi_StepSurrenderInput(0, CUSTOM_MGBA_VKEY_SURRENDER, &confirmed, &seId));
        EXPECT(!confirmed);
        EXPECT(!CustomBattleUi_IsSurrenderDialogOpen());
        EXPECT_EQ(CustomBattleUi_GetSurrenderHoldPercent(), 0u);
    }

    EndBattleUiFixture();
}

TEST("CustomBattleUi: HPT5 / hide interruption resets HOLD gauge and blocks DIALOG rising-edge misfire")
{
    bool32 confirmed = FALSE;
    u16 seId = 0;
    u32 f;

    BeginBattleUiFixture(FALSE, TRUE); /* Wild battle: CAN_FORFEIT == TRUE */

    // Mode 1 (HOLD): partial charge interrupted by HPT5/hide while still held must reset to 0 and require release.
    CustomBattleUi_SetSurrenderMode(CUSTOM_SURRENDER_MODE_HOLD);
    for (f = 0; f < 20u; f++)
        EXPECT(CustomBattleUi_StepSurrenderInput(0, CUSTOM_MGBA_VKEY_SURRENDER, &confirmed, &seId));
    EXPECT_GT(CustomBattleUi_GetSurrenderHoldPercent(), 0u);

    // Simulate HPT5 opening / !shouldShow while key remains held.
    CustomBattleUi_CancelSurrenderHoldAndLatchKeys(CUSTOM_MGBA_VKEY_SURRENDER);
    EXPECT_EQ(CustomBattleUi_GetSurrenderHoldPercent(), 0u);

    // Continuing to hold without releasing must NEVER trigger or accumulate.
    for (f = 0; f < CUSTOM_SURRENDER_HOLD_FRAMES + 4u; f++)
    {
        EXPECT(!CustomBattleUi_StepSurrenderInput(0, CUSTOM_MGBA_VKEY_SURRENDER, &confirmed, &seId));
        EXPECT(!confirmed);
        EXPECT_EQ(CustomBattleUi_GetSurrenderHoldPercent(), 0u);
    }

    // Release unlocks fresh press, which must recount from 0 (20 frames alone must NOT complete!).
    EXPECT(!CustomBattleUi_StepSurrenderInput(0, 0, &confirmed, &seId));
    for (f = 0; f < 20u; f++)
    {
        EXPECT(CustomBattleUi_StepSurrenderInput(0, CUSTOM_MGBA_VKEY_SURRENDER, &confirmed, &seId));
        EXPECT(!confirmed);
    }
    EXPECT_LT(CustomBattleUi_GetSurrenderHoldPercent(), 100u);
    for (f = 20u; f < CUSTOM_SURRENDER_HOLD_FRAMES; f++)
        EXPECT(CustomBattleUi_StepSurrenderInput(0, CUSTOM_MGBA_VKEY_SURRENDER, &confirmed, &seId));
    EXPECT(confirmed);

    // Mode 2 (HOLD + DIALOG): partial charge + interruption while released also restarts from 0.
    EXPECT(!CustomBattleUi_StepSurrenderInput(0, 0, &confirmed, &seId));
    CustomBattleUi_SetSurrenderMode(CUSTOM_SURRENDER_MODE_HOLD_DIALOG);
    for (f = 0; f < 20u; f++)
        EXPECT(CustomBattleUi_StepSurrenderInput(0, CUSTOM_MGBA_VKEY_SURRENDER, &confirmed, &seId));
    CustomBattleUi_CancelSurrenderHoldAndLatchKeys(0);
    EXPECT_EQ(CustomBattleUi_GetSurrenderHoldPercent(), 0u);
    for (f = 0; f < 20u; f++)
    {
        EXPECT(CustomBattleUi_StepSurrenderInput(0, CUSTOM_MGBA_VKEY_SURRENDER, &confirmed, &seId));
        EXPECT(!CustomBattleUi_IsSurrenderDialogOpen());
    }
    for (f = 20u; f < CUSTOM_SURRENDER_HOLD_FRAMES; f++)
        EXPECT(CustomBattleUi_StepSurrenderInput(0, CUSTOM_MGBA_VKEY_SURRENDER, &confirmed, &seId));
    EXPECT(CustomBattleUi_IsSurrenderDialogOpen());
    EXPECT_EQ(CustomBattleUi_GetSurrenderCursor(), CUSTOM_SURRENDER_CURSOR_NONE);

    // Mode 0 (DIALOG): holding VKEY_SURRENDER through HPT5 close must NOT fire a false rising edge.
    CustomBattleUi_SetSurrenderMode(CUSTOM_SURRENDER_MODE_DIALOG);
    CustomBattleUi_CancelSurrenderHoldAndLatchKeys(CUSTOM_MGBA_VKEY_SURRENDER);
    EXPECT(!CustomBattleUi_StepSurrenderInput(0, CUSTOM_MGBA_VKEY_SURRENDER, &confirmed, &seId));
    EXPECT(!CustomBattleUi_IsSurrenderDialogOpen());
    EXPECT_EQ(seId, 0u);

    // Releasing then pressing fresh opens the dialog cleanly at cursor 0.
    EXPECT(!CustomBattleUi_StepSurrenderInput(0, 0, &confirmed, &seId));
    EXPECT(CustomBattleUi_StepSurrenderInput(0, CUSTOM_MGBA_VKEY_SURRENDER, &confirmed, &seId));
    EXPECT(CustomBattleUi_IsSurrenderDialogOpen());
    EXPECT_EQ(CustomBattleUi_GetSurrenderCursor(), CUSTOM_SURRENDER_CURSOR_NONE);
    EXPECT_EQ(seId, SE_SELECT);

    EndBattleUiFixture();
}

TEST("CustomBattleUi: Party ball states report alive, status, fainted, empty, and hide opponent in wild battles")
{
    static const enum Move sMoves[4] = { MOVE_PROTECT, MOVE_NONE, MOVE_NONE, MOVE_NONE };
    struct CustomMgbaBattleUiPacket pkt;
    u32 burn = STATUS1_BURN;
    u32 para = STATUS1_PARALYSIS;
    u16 zeroHp = 0;

    // 1. Trainer battle: 4 player mons (alive, active status, bench status, fainted, 2 empty)
    //    and 3 opponent mons (alive, fainted, bench status, 3 empty).
    BeginBattleUiFixture(TRUE, FALSE);
    SeedUiBattleMon(B_BATTLER_0, B_TRAINER_PLAYER, 0, SPECIES_KORAIDON, 176, 176, ABILITY_ORICHALCUM_PULSE, ITEM_CLEAR_AMULET, TYPE_FIRE, sMoves);
    SeedUiBattleMon(B_BATTLER_2, B_TRAINER_PLAYER, 1, SPECIES_INCINEROAR, 180, 202, ABILITY_INTIMIDATE, ITEM_SITRUS_BERRY, TYPE_GRASS, sMoves);
    gBattleMons[B_BATTLER_2].status1 = STATUS1_BURN; /* Live field status on active mon */

    CreateMonWithIVs(&gParties[B_TRAINER_PLAYER][2], SPECIES_RILLABOOM, 50, 111, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
    SetMonData(&gParties[B_TRAINER_PLAYER][2], MON_DATA_STATUS, &para); /* Bench status */
    CreateMonWithIVs(&gParties[B_TRAINER_PLAYER][3], SPECIES_FLUTTER_MANE, 50, 222, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
    SetMonData(&gParties[B_TRAINER_PLAYER][3], MON_DATA_HP, &zeroHp); /* Bench fainted */

    SeedUiBattleMon(B_BATTLER_1, B_TRAINER_OPPONENT_A, 0, SPECIES_ARCEUS, 200, 227, ABILITY_MULTITYPE, ITEM_NONE, TYPE_NORMAL, sMoves);
    SeedUiBattleMon(B_BATTLER_3, B_TRAINER_OPPONENT_A, 1, SPECIES_GARCHOMP, 0, 183, ABILITY_ROUGH_SKIN, ITEM_NONE, TYPE_GROUND, sMoves);
    CreateMonWithIVs(&gParties[B_TRAINER_OPPONENT_A][2], SPECIES_SWAMPERT, 50, 333, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
    SetMonData(&gParties[B_TRAINER_OPPONENT_A][2], MON_DATA_STATUS, &burn);

    CustomBattleUi_BuildPacket(&pkt, B_BATTLER_0, CUSTOM_MGBA_BATTLE_UI_PHASE_ACTION);

    EXPECT_EQ(pkt.playerTotalCount, 4u);
    EXPECT_EQ(pkt.playerAliveCount, 3u);
    EXPECT_EQ(pkt.playerBallState[0], CUSTOM_MGBA_BALL_ALIVE);
    EXPECT_EQ(pkt.playerBallState[1], CUSTOM_MGBA_BALL_STATUS);
    EXPECT_EQ(pkt.playerBallState[2], CUSTOM_MGBA_BALL_STATUS);
    EXPECT_EQ(pkt.playerBallState[3], CUSTOM_MGBA_BALL_FAINTED);
    EXPECT_EQ(pkt.playerBallState[4], CUSTOM_MGBA_BALL_EMPTY);
    EXPECT_EQ(pkt.playerBallState[5], CUSTOM_MGBA_BALL_EMPTY);

    EXPECT_EQ(pkt.oppTotalCount, 3u);
    EXPECT_EQ(pkt.oppAliveCount, 2u);
    EXPECT_EQ(pkt.oppBallState[0], CUSTOM_MGBA_BALL_ALIVE);
    EXPECT_EQ(pkt.oppBallState[1], CUSTOM_MGBA_BALL_FAINTED);
    EXPECT_EQ(pkt.oppBallState[2], CUSTOM_MGBA_BALL_STATUS);
    EXPECT_EQ(pkt.oppBallState[3], CUSTOM_MGBA_BALL_EMPTY);
    EXPECT_EQ(pkt.oppBallState[4], CUSTOM_MGBA_BALL_EMPTY);
    EXPECT_EQ(pkt.oppBallState[5], CUSTOM_MGBA_BALL_EMPTY);
    EndBattleUiFixture();

    // 2. Wild battle: player ball states remain populated; all 6 opponent ball states are hidden (EMPTY).
    BeginBattleUiFixture(FALSE, TRUE);
    SeedUiBattleMon(B_BATTLER_0, B_TRAINER_PLAYER, 0, SPECIES_TREECKO, 31, 35, ABILITY_OVERGROW, ITEM_ORAN_BERRY, TYPE_GRASS, sMoves);
    CreateMonWithIVs(&gParties[B_TRAINER_PLAYER][1], SPECIES_ZIGZAGOON, 5, 444, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
    SetMonData(&gParties[B_TRAINER_PLAYER][1], MON_DATA_STATUS, &para);
    SeedUiBattleMon(B_BATTLER_1, B_TRAINER_OPPONENT_A, 0, SPECIES_POOCHYENA, 20, 20, ABILITY_RUN_AWAY, ITEM_NONE, TYPE_DARK, sMoves);

    CustomBattleUi_BuildPacket(&pkt, B_BATTLER_0, CUSTOM_MGBA_BATTLE_UI_PHASE_ACTION);

    EXPECT_EQ(pkt.isWild, 1u);
    EXPECT_EQ(pkt.playerBallState[0], CUSTOM_MGBA_BALL_ALIVE);
    EXPECT_EQ(pkt.playerBallState[1], CUSTOM_MGBA_BALL_STATUS);
    EXPECT_EQ(pkt.playerBallState[2], CUSTOM_MGBA_BALL_EMPTY);
    EXPECT_EQ(pkt.oppBallState[0], CUSTOM_MGBA_BALL_EMPTY);
    EXPECT_EQ(pkt.oppBallState[1], CUSTOM_MGBA_BALL_EMPTY);
    EXPECT_EQ(pkt.oppBallState[2], CUSTOM_MGBA_BALL_EMPTY);
    EXPECT_EQ(pkt.oppBallState[3], CUSTOM_MGBA_BALL_EMPTY);
    EXPECT_EQ(pkt.oppBallState[4], CUSTOM_MGBA_BALL_EMPTY);
    EXPECT_EQ(pkt.oppBallState[5], CUSTOM_MGBA_BALL_EMPTY);
    EndBattleUiFixture();
}

TEST("CustomBattleUi: Public effectiveness honors revealed abilities, unpopped Air Balloon, 3-type 8x/1/8x, and ally eff")
{
    static const enum Move sAtkMoves[4] = { MOVE_FLAMETHROWER, MOVE_EARTHQUAKE, MOVE_THOUSAND_ARROWS, MOVE_ENERGY_BALL };
    static const enum Move sIdleMoves[4] = { MOVE_PROTECT, MOVE_NONE, MOVE_NONE, MOVE_NONE };
    struct CustomMgbaBattleUiPacket pkt;
    struct CustomMgbaBattleHudPacket hudPkt;

    // 1. Unrevealed opponent Flash Fire & Levitate must NOT leak; Air Balloon IS public until popped.
    BeginBattleUiFixture(TRUE, FALSE);
    SeedUiBattleMon(B_BATTLER_0, B_TRAINER_PLAYER, 0, SPECIES_CHARIZARD, 153, 153, ABILITY_BLAZE, ITEM_NONE, TYPE_FIRE, sAtkMoves);
    SeedUiBattleMon(B_BATTLER_2, B_TRAINER_PLAYER, 1, SPECIES_HEATRAN, 198, 198, ABILITY_FLASH_FIRE, ITEM_NONE, TYPE_GRASS, sIdleMoves);
    SeedUiBattleMon(B_BATTLER_1, B_TRAINER_OPPONENT_A, 0, SPECIES_HEATRAN, 198, 198, ABILITY_FLASH_FIRE, ITEM_AIR_BALLOON, TYPE_GRASS, sIdleMoves);
    SeedUiBattleMon(B_BATTLER_3, B_TRAINER_OPPONENT_A, 1, SPECIES_ROTOM, 125, 125, ABILITY_LEVITATE, ITEM_NONE, TYPE_ELECTRIC, sIdleMoves);

    CustomBattleUi_BuildPacket(&pkt, B_BATTLER_0, CUSTOM_MGBA_BATTLE_UI_PHASE_TARGET_SINGLE);

    // Opponent Heatran before Flash Fire reveal: Fire=1x (no leak), Ground=0x (unpopped Air Balloon), Thousand Arrows=4x.
    EXPECT_EQ(pkt.moves[0].effVsOpp0, CUSTOM_MGBA_EFF_NEUTRAL);
    EXPECT_EQ(pkt.moves[1].effVsOpp0, CUSTOM_MGBA_EFF_IMMUNE);
    EXPECT_EQ(pkt.moves[2].effVsOpp0, CUSTOM_MGBA_EFF_QUAD);
    // Opponent Rotom before Levitate reveal: Ground=2x (no leak).
    EXPECT_EQ(pkt.moves[1].effVsOpp1, CUSTOM_MGBA_EFF_SUPER);
    // Player's own ally Heatran: ability is always known -> Fire=0x (Flash Fire), Ground=4x (no Air Balloon).
    EXPECT_EQ(pkt.moves[0].effVsAlly, CUSTOM_MGBA_EFF_IMMUNE);
    EXPECT_EQ(pkt.moves[1].effVsAlly, CUSTOM_MGBA_EFF_QUAD);

    // 2. Once opponent Flash Fire and Levitate are publicly observed, matchups switch to IMMUNE.
    CustomBattleHud_RecordPublicAbility(B_BATTLER_1, ABILITY_FLASH_FIRE);
    CustomBattleHud_RecordPublicAbility(B_BATTLER_3, ABILITY_LEVITATE);
    CustomBattleUi_BuildPacket(&pkt, B_BATTLER_0, CUSTOM_MGBA_BATTLE_UI_PHASE_TARGET_SINGLE);
    EXPECT_EQ(pkt.moves[0].effVsOpp0, CUSTOM_MGBA_EFF_IMMUNE);
    EXPECT_EQ(pkt.moves[1].effVsOpp1, CUSTOM_MGBA_EFF_IMMUNE);

    // 3. Gravity grounds Air Balloon + Levitate; popping Air Balloon restores 4x Ground without Gravity.
    gFieldStatuses |= STATUS_FIELD_GRAVITY;
    CustomBattleUi_BuildPacket(&pkt, B_BATTLER_0, CUSTOM_MGBA_BATTLE_UI_PHASE_TARGET_SINGLE);
    EXPECT_EQ(pkt.moves[1].effVsOpp0, CUSTOM_MGBA_EFF_QUAD);
    EXPECT_EQ(pkt.moves[1].effVsOpp1, CUSTOM_MGBA_EFF_SUPER);

    gFieldStatuses &= ~STATUS_FIELD_GRAVITY;
    gBattleMons[B_BATTLER_1].item = ITEM_NONE; /* Air Balloon popped */
    CustomBattleUi_BuildPacket(&pkt, B_BATTLER_0, CUSTOM_MGBA_BATTLE_UI_PHASE_TARGET_SINGLE);
    EXPECT_EQ(pkt.moves[1].effVsOpp0, CUSTOM_MGBA_EFF_QUAD);

    // 4. Mold Breaker on attacker bypasses revealed Flash Fire and Levitate.
    gBattleMons[B_BATTLER_0].ability = ABILITY_MOLD_BREAKER;
    CustomBattleUi_BuildPacket(&pkt, B_BATTLER_0, CUSTOM_MGBA_BATTLE_UI_PHASE_TARGET_SINGLE);
    EXPECT_EQ(pkt.moves[0].effVsOpp0, CUSTOM_MGBA_EFF_NEUTRAL);
    EXPECT_EQ(pkt.moves[1].effVsOpp1, CUSTOM_MGBA_EFF_SUPER);
    gBattleMons[B_BATTLER_0].ability = ABILITY_BLAZE;

    // 5. 3rd type (Forest's Curse / Trick-or-Treat) reaches 8x (OCTUPLE) and 1/8x (EIGHTH), mirrored in HPT5.
    SeedUiBattleMon(B_BATTLER_1, B_TRAINER_OPPONENT_A, 0, SPECIES_SCIZOR, 177, 177, ABILITY_TECHNICIAN, ITEM_NONE, TYPE_STEEL, sIdleMoves);
    gBattleMons[B_BATTLER_1].types[2] = TYPE_GRASS; /* Bug / Steel + Grass (Forest's Curse) -> Fire 8x */
    SeedUiBattleMon(B_BATTLER_3, B_TRAINER_OPPONENT_A, 1, SPECIES_HEATRAN, 198, 198, ABILITY_FLAME_BODY, ITEM_NONE, TYPE_FIRE, sIdleMoves);
    gBattleMons[B_BATTLER_3].types[2] = TYPE_GRASS; /* Fire / Steel + Grass -> Grass 1/8x */
    CustomBattleHud_Reset();

    CustomBattleUi_BuildPacket(&pkt, B_BATTLER_0, CUSTOM_MGBA_BATTLE_UI_PHASE_TARGET_SINGLE);
    EXPECT_EQ(pkt.moves[0].effVsOpp0, CUSTOM_MGBA_EFF_OCTUPLE);
    EXPECT_EQ(pkt.moves[3].effVsOpp1, CUSTOM_MGBA_EFF_EIGHTH);

    // Trick-or-Treat (Ghost 3rd type) + Tar Shot on Grass/Psychic also stacks to 8x; Telepathy ally is IMMUNE.
    SeedUiBattleMon(B_BATTLER_2, B_TRAINER_PLAYER, 1, SPECIES_GARDEVOIR, 143, 143, ABILITY_TELEPATHY, ITEM_NONE, TYPE_FAIRY, sIdleMoves);
    SeedUiBattleMon(B_BATTLER_1, B_TRAINER_OPPONENT_A, 0, SPECIES_EXEGGUTOR, 202, 202, ABILITY_CHLOROPHYLL, ITEM_NONE, TYPE_GRASS, sIdleMoves);
    gBattleMons[B_BATTLER_1].types[2] = TYPE_GHOST; /* Trick-or-Treat */
    gBattleMons[B_BATTLER_1].volatiles.tarShot = TRUE; /* +2x Fire on Bug/Grass -> let's test Parasect Bug/Grass + Tar Shot */
    SeedUiBattleMon(B_BATTLER_1, B_TRAINER_OPPONENT_A, 0, SPECIES_PARASECT, 167, 167, ABILITY_EFFECT_SPORE, ITEM_NONE, TYPE_BUG, sIdleMoves);
    gBattleMons[B_BATTLER_1].types[2] = TYPE_GHOST; /* Trick-or-Treat */
    gBattleMons[B_BATTLER_1].volatiles.tarShot = TRUE; /* Fire vs Bug/Grass + Tar Shot = 8x */
    CustomBattleUi_BuildPacket(&pkt, B_BATTLER_0, CUSTOM_MGBA_BATTLE_UI_PHASE_TARGET_SINGLE);
    EXPECT_EQ(pkt.moves[0].effVsOpp0, CUSTOM_MGBA_EFF_OCTUPLE);
    EXPECT_EQ(pkt.moves[1].effVsAlly, CUSTOM_MGBA_EFF_IMMUNE);

    // Verify HPT5 4-bit packed matchup agrees on 8x (7) and 1/8x (8).
    CustomBattleHud_BuildPacket(&hudPkt);
    EXPECT_EQ((hudPkt.playerMoveEffVsOpp[0][0] & 0x0Fu), CUSTOM_MGBA_EFF_OCTUPLE);
    EXPECT_EQ(((hudPkt.playerMoveEffVsOpp[0][3] >> 4) & 0x0Fu), CUSTOM_MGBA_EFF_EIGHTH);

    EndBattleUiFixture();
}

TEST("CustomBattleUi: HPT8 emits Phase C Reverse/Survival/Neon and Cauldron banner flags")
{
    static const enum Move sMoves[4] = { MOVE_PROTECT, MOVE_NONE, MOVE_NONE, MOVE_NONE };
    struct CustomMgbaBattleUiPacket pkt;

    BeginBattleUiFixture(FALSE, FALSE);
    CustomColosseum_AbortRun();
    CustomSave_InitDefaults();
    CustomColosseum_SetSandboxUnlocked(TRUE);
    SeedUiBattleMon(B_BATTLER_0, B_TRAINER_PLAYER, 0, SPECIES_CHARIZARD, 153, 153, ABILITY_BLAZE, ITEM_NONE, TYPE_FIRE, sMoves);
    SeedUiBattleMon(B_BATTLER_1, B_TRAINER_OPPONENT_A, 0, SPECIES_BLASTOISE, 154, 154, ABILITY_TORRENT, ITEM_NONE, TYPE_WATER, sMoves);

    CustomColosseum_BuildRentalTeam(0, CUSTOM_COLOSSEUM_GIMMICKS_TERA_ONLY, gParties[B_TRAINER_PLAYER]);
    CalculatePlayerPartyCount();

    /* Reverse Colosseum + Cauldron Lv.3 emits REVERSE | CAULDRON and cauldronLevel == 3. */
    EXPECT_EQ(CustomColosseum_StartRunWithCauldron(CUSTOM_COLOSSEUM_REVERSE, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, 3, NULL), CUSTOM_COLOSSEUM_OK);
    CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    CustomColosseum_BeginBattleContext();
    CustomBattleUi_BuildPacket(&pkt, B_BATTLER_0, CUSTOM_MGBA_BATTLE_UI_PHASE_ACTION);
    EXPECT_NE(pkt.battleBannerFlags & CUSTOM_MGBA_BATTLE_BANNER_REVERSE, 0u);
    EXPECT_NE(pkt.battleBannerFlags & CUSTOM_MGBA_BATTLE_BANNER_CAULDRON, 0u);
    EXPECT_EQ(pkt.cauldronLevel, 3u);
    CustomColosseum_EndBattleContext();

    /* Survival Colosseum (Lv.0) emits SURVIVAL without CAULDRON. */
    EXPECT_EQ(CustomColosseum_StartRunWithCauldron(CUSTOM_COLOSSEUM_SURVIVAL, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, 0, NULL), CUSTOM_COLOSSEUM_OK);
    CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    CustomColosseum_BeginBattleContext();
    CustomBattleUi_BuildPacket(&pkt, B_BATTLER_0, CUSTOM_MGBA_BATTLE_UI_PHASE_ACTION);
    EXPECT_NE(pkt.battleBannerFlags & CUSTOM_MGBA_BATTLE_BANNER_SURVIVAL, 0u);
    EXPECT_EQ(pkt.battleBannerFlags & CUSTOM_MGBA_BATTLE_BANNER_CAULDRON, 0u);
    EXPECT_EQ(pkt.cauldronLevel, 0u);
    CustomColosseum_EndBattleContext();

    /* Neon Colosseum + Cauldron Lv.4 emits NEON | CAULDRON and cauldronLevel == 4. */
    EXPECT_EQ(CustomColosseum_StartRunWithCauldron(CUSTOM_COLOSSEUM_NEON, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, 4, NULL), CUSTOM_COLOSSEUM_OK);
    CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    CustomColosseum_BeginBattleContext();
    CustomBattleUi_BuildPacket(&pkt, B_BATTLER_0, CUSTOM_MGBA_BATTLE_UI_PHASE_ACTION);
    EXPECT_NE(pkt.battleBannerFlags & CUSTOM_MGBA_BATTLE_BANNER_NEON, 0u);
    EXPECT_NE(pkt.battleBannerFlags & CUSTOM_MGBA_BATTLE_BANNER_CAULDRON, 0u);
    EXPECT_EQ(pkt.cauldronLevel, 4u);
    CustomColosseum_AbortRun();

    EndBattleUiFixture();
}

TEST("CustomBattleUi: HD Ability/Item popups track slide-in, SE, live update, fixedPopup hold, and destroy")
{
    static const enum Move sMoves[4] = { MOVE_PROTECT, MOVE_NONE, MOVE_NONE, MOVE_NONE };
    struct CustomMgbaBattleUiPacket pkt;
    u16 seId = 0;
    u32 f;

    EXPECT_EQ(sizeof(struct CustomMgbaBattlePopupSlot), 8u);
    EXPECT_EQ(sizeof(struct CustomMgbaBattleUiPacket), 464u);

    BeginBattleUiFixture(TRUE, FALSE);
    SeedUiBattleMon(B_BATTLER_0, B_TRAINER_PLAYER, 0, SPECIES_INCINEROAR, 202, 202, ABILITY_INTIMIDATE, ITEM_SITRUS_BERRY, TYPE_FIRE, sMoves);
    SeedUiBattleMon(B_BATTLER_2, B_TRAINER_PLAYER, 1, SPECIES_PORYGON2, 192, 192, ABILITY_TRACE, ITEM_EVIOLITE, TYPE_NORMAL, sMoves);
    SeedUiBattleMon(B_BATTLER_1, B_TRAINER_OPPONENT_A, 0, SPECIES_HEATRAN, 198, 198, ABILITY_FLASH_FIRE, ITEM_AIR_BALLOON, TYPE_FIRE, sMoves);
    SeedUiBattleMon(B_BATTLER_3, B_TRAINER_OPPONENT_A, 1, SPECIES_TORKOAL, 177, 177, ABILITY_DROUGHT, ITEM_HEAT_ROCK, TYPE_FIRE, sMoves);

    // Stock mGBA (Probe() == FALSE) must bypass live popup & party-summary hooks.
    EXPECT(!CustomBattleUi_ShouldSkipVanillaPartySummary());
    EXPECT(!CustomBattleUi_StartAbilityPopUp(B_BATTLER_0, ABILITY_INTIMIDATE));
    EXPECT(!CustomBattleUi_StartItemPopUp(B_BATTLER_1, ITEM_AIR_BALLOON));

    // Simultaneous Ability popup (Player Right, Trace) and Item popup (Opponent Left, Air Balloon).
    EXPECT(CustomBattleUi_BeginPopupSlot(B_BATTLER_2, CUSTOM_MGBA_BATTLE_POPUP_ABILITY, ABILITY_TRACE));
    EXPECT(CustomBattleUi_BeginPopupSlot(B_BATTLER_1, CUSTOM_MGBA_BATTLE_POPUP_ITEM, ITEM_AIR_BALLOON));
    EXPECT(CustomBattleUi_HasActivePopups());
    EXPECT(gBattleStruct->battlerState[B_BATTLER_2].activeAbilityPopUps);
    EXPECT(gBattleStruct->battlerState[B_BATTLER_1].activeAbilityPopUps);

    CustomBattleUi_BuildPacket(&pkt, B_BATTLER_0, CUSTOM_MGBA_BATTLE_UI_PHASE_LIVE);
    EXPECT_EQ(pkt.popups[1].kind, CUSTOM_MGBA_BATTLE_POPUP_ABILITY);
    EXPECT_EQ(pkt.popups[1].state, CUSTOM_MGBA_BATTLE_POPUP_STATE_SLIDE_IN);
    EXPECT_EQ(pkt.popups[1].entryId, ABILITY_TRACE);
    EXPECT_EQ(pkt.popups[2].kind, CUSTOM_MGBA_BATTLE_POPUP_ITEM);
    EXPECT_EQ(pkt.popups[2].state, CUSTOM_MGBA_BATTLE_POPUP_STATE_SLIDE_IN);
    EXPECT_EQ(pkt.popups[2].entryId, ITEM_AIR_BALLOON);

    // Tick 12 frames: SE_BALL_TRAY_ENTER fires once during slide-in and both enter IDLE at progress=100.
    {
        bool32 sawSe = FALSE;
        for (f = 0; f < 12u; f++)
        {
            seId = 0;
            CustomBattleUi_TickPopups(TRUE, &seId);
            if (seId == SE_BALL_TRAY_ENTER)
                sawSe = TRUE;
        }
        EXPECT(sawSe);
    }

    // Trace live update replaces ability and stamps UPDATED flag.
    EXPECT(CustomBattleUi_UpdatePopupSlot(B_BATTLER_2, ABILITY_DROUGHT));
    CustomBattleUi_BuildPacket(&pkt, B_BATTLER_0, CUSTOM_MGBA_BATTLE_UI_PHASE_LIVE);
    EXPECT_EQ(pkt.popups[1].state, CUSTOM_MGBA_BATTLE_POPUP_STATE_IDLE);
    EXPECT_EQ(pkt.popups[1].progress, 100u);
    EXPECT_EQ(pkt.popups[1].entryId, ABILITY_DROUGHT);
    EXPECT_NE(pkt.popups[1].flags & CUSTOM_MGBA_BATTLE_POPUP_FLAG_UPDATED, 0u);

    // While fixedPopup == TRUE, ticking 50 frames must keep popups alive in IDLE.
    for (f = 0; f < 50u; f++)
        CustomBattleUi_TickPopups(TRUE, NULL);
    EXPECT(CustomBattleUi_HasActivePopups());
    EXPECT(gBattleStruct->battlerState[B_BATTLER_2].activeAbilityPopUps);

    // Destroying B_BATTLER_2 transitions it to SLIDE_OUT and clears activeAbilityPopUps after 10 frames.
    EXPECT(CustomBattleUi_RequestDestroyPopupSlot(B_BATTLER_2));
    for (f = 0; f < 12u; f++)
        CustomBattleUi_TickPopups(TRUE, NULL);
    EXPECT(!gBattleStruct->battlerState[B_BATTLER_2].activeAbilityPopUps);
    EXPECT(gBattleStruct->battlerState[B_BATTLER_1].activeAbilityPopUps);

    // Releasing fixedPopup lets B_BATTLER_1 finish naturally (84f idle + 10f slide-out) and clears HasActivePopups.
    for (f = 0; f < 110u; f++)
        CustomBattleUi_TickPopups(FALSE, NULL);
    EXPECT(!gBattleStruct->battlerState[B_BATTLER_1].activeAbilityPopUps);
    EXPECT(!CustomBattleUi_HasActivePopups());

    // [L] Move Detail flag propagates strictly during PHASE_MOVE when descriptionSubmenu is active.
    gBattleStruct->descriptionSubmenu = TRUE;
    CustomBattleUi_BuildPacket(&pkt, B_BATTLER_0, CUSTOM_MGBA_BATTLE_UI_PHASE_MOVE);
    EXPECT_EQ(pkt.moveDetailOpen, 1u);
    CustomBattleUi_BuildPacket(&pkt, B_BATTLER_0, CUSTOM_MGBA_BATTLE_UI_PHASE_ACTION);
    EXPECT_EQ(pkt.moveDetailOpen, 0u);
    gBattleStruct->descriptionSubmenu = FALSE;
    CustomBattleUi_BuildPacket(&pkt, B_BATTLER_0, CUSTOM_MGBA_BATTLE_UI_PHASE_MOVE);
    EXPECT_EQ(pkt.moveDetailOpen, 0u);

    EndBattleUiFixture();
}

#if CUSTOM_BALANCE
TEST("CustomBattleUi HPT8 syncs balanceModeMask for OFF, 0x0F, and 0x1F")
{
    static const enum Move sMoves[4] = { MOVE_PROTECT, MOVE_NONE, MOVE_NONE, MOVE_NONE };
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;
    struct CustomMgbaBattleUiPacket pkt;

    BeginBattleUiFixture(FALSE, FALSE);
    CustomSave_InitDefaults();
    SeedUiBattleMon(B_BATTLER_0, B_TRAINER_PLAYER, 0, SPECIES_CHARIZARD, 153, 153, ABILITY_BLAZE, ITEM_NONE, TYPE_FIRE, sMoves);
    SeedUiBattleMon(B_BATTLER_1, B_TRAINER_OPPONENT_A, 0, SPECIES_BLASTOISE, 154, 154, ABILITY_TORRENT, ITEM_NONE, TYPE_WATER, sMoves);

    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomBalance_SetBonusMovesEnabled(FALSE);
    CustomBattleUi_BuildPacket(&pkt, B_BATTLER_0, CUSTOM_MGBA_BATTLE_UI_PHASE_MOVE);
    EXPECT_EQ(pkt.balanceModeMask, CUSTOM_BALANCE_MODE_MASK_CHAMPIONS);

    CustomBalance_SetChampionsModeEnabled(FALSE);
    CustomBattleUi_BuildPacket(&pkt, B_BATTLER_0, CUSTOM_MGBA_BATTLE_UI_PHASE_MOVE);
    EXPECT_EQ(pkt.balanceModeMask, 0u);

    CustomBalance_SetBalanceModeEnabled(TRUE);
    CustomBattleUi_BuildPacket(&pkt, B_BATTLER_0, CUSTOM_MGBA_BATTLE_UI_PHASE_MOVE);
    EXPECT_EQ(pkt.balanceModeMask, 0x0Fu);

    CustomBalance_SetBonusMovesEnabled(TRUE);
    CustomBattleUi_BuildPacket(&pkt, B_BATTLER_0, CUSTOM_MGBA_BATTLE_UI_PHASE_MOVE);
    EXPECT_EQ(pkt.balanceModeMask, 0x1Fu);

    gSaveBlock3Ptr->custom = savedCustom;
    EndBattleUiFixture();
}
#endif // CUSTOM_BALANCE

TEST("CustomBattleUi_GetDefaultDoublesTarget defaults to screen-left foe (B_POSITION_OPPONENT_RIGHT) before falling back")
{
    static const enum Move sMoves[4] = { MOVE_TACKLE, MOVE_NONE, MOVE_NONE, MOVE_NONE };

    BeginBattleUiFixture(TRUE, FALSE);
    SeedUiBattleMon(B_BATTLER_0, B_TRAINER_PLAYER, 0, SPECIES_CHARIZARD, 150, 150, ABILITY_BLAZE, ITEM_NONE, TYPE_FIRE, sMoves);
    SeedUiBattleMon(B_BATTLER_2, B_TRAINER_PLAYER, 1, SPECIES_BLASTOISE, 150, 150, ABILITY_TORRENT, ITEM_NONE, TYPE_WATER, sMoves);
    SeedUiBattleMon(B_BATTLER_1, B_TRAINER_OPPONENT_A, 0, SPECIES_PIKACHU, 120, 120, ABILITY_STATIC, ITEM_NONE, TYPE_ELECTRIC, sMoves);
    SeedUiBattleMon(B_BATTLER_3, B_TRAINER_OPPONENT_A, 1, SPECIES_RAICHU, 120, 120, ABILITY_LIGHTNING_ROD, ITEM_NONE, TYPE_ELECTRIC, sMoves);

    /* Self target stays on acting battler; enemy target defaults to screen-left (B_POSITION_OPPONENT_RIGHT = battler 3). */
    EXPECT_EQ(CustomBattleUi_GetDefaultDoublesTarget(B_BATTLER_0, TARGET_USER), B_BATTLER_0);
    EXPECT_EQ(CustomBattleUi_GetDefaultDoublesTarget(B_BATTLER_0, TARGET_SELECTED), GetBattlerAtPosition(B_POSITION_OPPONENT_RIGHT));

    /* If screen-left foe faints, fall back cleanly to screen-right foe (B_POSITION_OPPONENT_LEFT = battler 1). */
    gBattleMons[GetBattlerAtPosition(B_POSITION_OPPONENT_RIGHT)].hp = 0;
    EXPECT_EQ(CustomBattleUi_GetDefaultDoublesTarget(B_BATTLER_0, TARGET_SELECTED), GetBattlerAtPosition(B_POSITION_OPPONENT_LEFT));

    EndBattleUiFixture();
}

#endif // CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HD_UI

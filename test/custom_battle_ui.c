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
#include "custom/battle_ui.h"
#include "custom/mgba_ext.h"
#include "custom/save_data.h"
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
    struct FieldTimer fieldTimers;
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
    sSavedUiGlobals.fieldTimers = gFieldTimers;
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
    memset(&gFieldTimers, 0, sizeof(gFieldTimers));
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
    CustomBattleUi_Reset();
}

static void EndBattleUiFixture(void)
{
    CustomBattleUi_Reset();
    CustomSave_InitDefaults();
    gBattleStruct = sSavedUiGlobals.battleStruct;
    gBattleTypeFlags = sSavedUiGlobals.battleTypeFlags;
    gBattlersCount = sSavedUiGlobals.battlersCount;
    gAbsentBattlerFlags = sSavedUiGlobals.absentBattlerFlags;
    gBattleWeather = sSavedUiGlobals.battleWeather;
    gFieldTimers = sSavedUiGlobals.fieldTimers;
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

TEST("CustomBattleUi: HPT8 ABI is 464 B and SaveBlock3 remains unchanged at 404 B v5")
{
    EXPECT_EQ(sizeof(struct CustomMgbaBattleUiSlot), 20u);
    EXPECT_EQ(sizeof(struct CustomMgbaBattleUiMove), 16u);
    EXPECT_EQ(sizeof(struct CustomMgbaBattleUiPacket), 464u);
    EXPECT_EQ(sizeof(struct CustomSaveData), 400u);
    EXPECT_EQ(sizeof(struct SaveBlock3), 404u);
    EXPECT_EQ(CUSTOM_SAVE_VERSION, 5u);
    EXPECT_EQ(CUSTOM_MGBA_VKEY_SURRENDER, (1u << 4));
}

TEST("CustomBattleUi: Battle Mode default hides Bag; Normal Mode reveals Bag and wild-only Run")
{
    u8 cursor = 0;

    CustomSave_InitDefaults();
    EXPECT_EQ(CustomBattleUi_IsBattleBagEnabled(), FALSE);
    EXPECT_EQ(CustomBattleUi_GetSurrenderMode(), CUSTOM_SURRENDER_MODE_DIALOG);

    // Battle Mode (bagEnabled=FALSE): only FIGHT (0) and POKEMON (2) reachable.
    EXPECT(CustomBattleUi_StepActionCursor(&cursor, DPAD_RIGHT, FALSE, FALSE));
    EXPECT_EQ(cursor, 2u); /* POKEMON */
    EXPECT(!CustomBattleUi_StepActionCursor(&cursor, DPAD_RIGHT, FALSE, FALSE));
    EXPECT_EQ(cursor, 2u); /* Cannot reach BAG (1) or RUN (3) */
    EXPECT(CustomBattleUi_StepActionCursor(&cursor, DPAD_LEFT, FALSE, FALSE));
    EXPECT_EQ(cursor, 0u); /* FIGHT */

    // Invalid stale cursor (BAG=1 or RUN=3) snaps cleanly back to FIGHT (0) in Battle Mode.
    cursor = 1u;
    EXPECT(CustomBattleUi_StepActionCursor(&cursor, 0, FALSE, TRUE));
    EXPECT_EQ(cursor, 0u);
    cursor = 3u;
    EXPECT(CustomBattleUi_StepActionCursor(&cursor, 0, FALSE, TRUE));
    EXPECT_EQ(cursor, 0u);

    // Normal Mode Trainer (bagEnabled=TRUE, isWild=FALSE): FIGHT (0) <-> POKEMON (2) <-> BAG (1); RUN (3) unreachable.
    CustomBattleUi_SetBattleBagEnabled(TRUE);
    EXPECT_EQ(CustomBattleUi_IsBattleBagEnabled(), TRUE);
    cursor = 0u;
    EXPECT(CustomBattleUi_StepActionCursor(&cursor, DPAD_RIGHT, TRUE, FALSE));
    EXPECT_EQ(cursor, 2u);
    EXPECT(CustomBattleUi_StepActionCursor(&cursor, DPAD_RIGHT, TRUE, FALSE));
    EXPECT_EQ(cursor, 1u); /* BAG */
    EXPECT(!CustomBattleUi_StepActionCursor(&cursor, DPAD_DOWN, TRUE, FALSE));
    EXPECT_EQ(cursor, 1u); /* RUN forbidden in Trainer main dock */
    cursor = 3u;
    EXPECT(CustomBattleUi_StepActionCursor(&cursor, 0, TRUE, FALSE));
    EXPECT_EQ(cursor, 0u);

    // Normal Mode Wild (bagEnabled=TRUE, isWild=TRUE): BAG (1) -> DOWN reaches RUN (3).
    cursor = 1u;
    EXPECT(CustomBattleUi_StepActionCursor(&cursor, DPAD_DOWN, TRUE, TRUE));
    EXPECT_EQ(cursor, 3u); /* RUN */
    EXPECT(CustomBattleUi_StepActionCursor(&cursor, DPAD_LEFT, TRUE, TRUE));
    EXPECT_EQ(cursor, 2u); /* POKEMON */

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
    BeginBattleUiFixture(FALSE, FALSE);

    EXPECT_EQ(CustomMgbaExt_Probe(), FALSE);
    EXPECT_EQ(CustomBattleUi_CanUseBagInCurrentBattle(), TRUE);
    EXPECT_EQ(CustomBattleUi_TryHandleActionInput(B_BATTLER_0), FALSE);
    EXPECT_EQ(CustomBattleUi_TryHandleMoveOrTargetInput(B_BATTLER_0, CUSTOM_MGBA_BATTLE_UI_PHASE_MOVE), FALSE);
    EXPECT_EQ(CustomBattleUi_IsSurrenderDialogOpen(), FALSE);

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

#endif // CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HD_UI

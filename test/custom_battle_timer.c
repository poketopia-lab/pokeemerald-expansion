#include "global.h"
#include "battle.h"
#include "battle_controllers.h"
#include "main.h"
#include "palette.h"
#include "party_menu.h"
#include "pokemon.h"
#include "task.h"
#include "constants/battle.h"
#include "constants/moves.h"
#include "constants/party_menu.h"
#include "constants/pokemon.h"
#include "constants/species.h"
#include "custom/battle_timer.h"
#include "custom/battle_ui.h"
#include "custom/mgba_ext.h"
#include "custom/party_ui.h"
#include "custom/save_data.h"
#include "test/test.h"

static void ResetTimerTestState(void)
{
    gBattleOutcome = 0u;
    gBattleTypeFlags = 0u;
    gBattlersCount = 0u;
    gAbsentBattlerFlags = 0u;
    memset(gBattlerPositions, 0, sizeof(gBattlerPositions));
    memset(gBattlerPartyIndexes, 0, sizeof(gBattlerPartyIndexes));
    memset(gBattleMons, 0, sizeof(gBattleMons));
    memset(gParties[B_TRAINER_PLAYER], 0, sizeof(gParties[B_TRAINER_PLAYER]));
    CustomSave_InitDefaults();
    CustomBattleTimer_InitBattle(TRUE);
}

static void SetupDoublesBattleFixture(u16 foeLeftHp, u16 foeRightHp)
{
    u32 i;

    gBattleTypeFlags = BATTLE_TYPE_TRAINER | BATTLE_TYPE_DOUBLE;
    gBattlersCount = 4u;
    gAbsentBattlerFlags = 0u;
    gBattlerPositions[0] = B_POSITION_PLAYER_LEFT;
    gBattlerPositions[1] = B_POSITION_OPPONENT_LEFT;
    gBattlerPositions[2] = B_POSITION_PLAYER_RIGHT;
    gBattlerPositions[3] = B_POSITION_OPPONENT_RIGHT;

    for (i = 0; i < MAX_BATTLERS_COUNT; i++)
    {
        memset(&gBattleMons[i], 0, sizeof(gBattleMons[i]));
        gBattleMons[i].species = SPECIES_PIKACHU;
        gBattleMons[i].maxHP = 100u;
        gBattleMons[i].hp = 100u;
    }

    gBattleMons[1].hp = foeLeftHp;
    gBattleMons[3].hp = foeRightHp;
    gBattlerPartyIndexes[0] = PARTY_SLOT_0;
    gBattlerPartyIndexes[2] = PARTY_SLOT_1;
}

TEST("CustomBattleTimer: SelectTopUsableMoveSlot skips empty, 0-PP, and locked moves")
{
    const u16 moves[MAX_MON_MOVES] = { MOVE_THUNDERBOLT, MOVE_NONE, MOVE_PROTECT, MOVE_FLAMETHROWER };
    const u8 ppZeroFirst[MAX_MON_MOVES] = { 0, 10, 10, 10 };
    const u8 ppAllAlive[MAX_MON_MOVES] = { 15, 0, 10, 10 };
    const u8 ppAllZero[MAX_MON_MOVES] = { 0, 0, 0, 0 };

    // Slot 0 has 0 PP, slot 1 is MOVE_NONE -> selects slot 2.
    EXPECT_EQ(CustomBattleTimer_SelectTopUsableMoveSlot(B_BATTLER_0, moves, ppZeroFirst, 0u), 2u);

    // Slot 0 blocked by unusableMask (e.g. Encore/Choice/Imprison), slot 1 is MOVE_NONE, slot 2 blocked (Taunt) -> slot 3.
    EXPECT_EQ(CustomBattleTimer_SelectTopUsableMoveSlot(B_BATTLER_0, moves, ppAllAlive, (1u << 0) | (1u << 2)), 3u);

    // Slot 0 usable and unlocked -> selects slot 0.
    EXPECT_EQ(CustomBattleTimer_SelectTopUsableMoveSlot(B_BATTLER_0, moves, ppAllAlive, 0u), 0u);

    // All 4 slots unusable (all PP 0 or all masked) -> fallback slot 0 for Struggle.
    EXPECT_EQ(CustomBattleTimer_SelectTopUsableMoveSlot(B_BATTLER_0, moves, ppAllZero, 0u), 0u);
    EXPECT_EQ(CustomBattleTimer_SelectTopUsableMoveSlot(B_BATTLER_0, moves, ppAllAlive, 0x0Fu), 0u);

    // NULL safety.
    EXPECT_EQ(CustomBattleTimer_SelectTopUsableMoveSlot(B_BATTLER_0, NULL, ppAllAlive, 0u), 0u);
    EXPECT_EQ(CustomBattleTimer_SelectTopUsableMoveSlot(B_BATTLER_0, moves, NULL, (1u << 0)), 2u);
}

TEST("CustomBattleTimer: PickRandomLivingFoeTarget only picks living foes in Doubles")
{
    u32 seed;
    u32 hitLeft = 0;
    u32 hitRight = 0;
    enum BattlerId playerLeft;
    enum BattlerId playerRight;

    ResetTimerTestState();
    SetupDoublesBattleFixture(100u, 100u);
    playerLeft = GetBattlerAtPosition(B_POSITION_PLAYER_LEFT);
    playerRight = GetBattlerAtPosition(B_POSITION_PLAYER_RIGHT);

    // Both foes alive: never hit player/ally, distribute across both foes.
    for (seed = 0; seed < 32u; seed++)
    {
        enum BattlerId target = CustomBattleTimer_PickRandomLivingFoeTarget(playerLeft, seed);
        EXPECT_NE(target, playerLeft);
        EXPECT_NE(target, playerRight);
        if (target == GetBattlerAtPosition(B_POSITION_OPPONENT_LEFT))
            hitLeft++;
        else if (target == GetBattlerAtPosition(B_POSITION_OPPONENT_RIGHT))
            hitRight++;
        else
            EXPECT(FALSE);
    }
    EXPECT_GT(hitLeft, 0u);
    EXPECT_GT(hitRight, 0u);

    // Left foe fainted: all 32 seeds must choose living right foe.
    SetupDoublesBattleFixture(0u, 80u);
    for (seed = 0; seed < 32u; seed++)
    {
        enum BattlerId target = CustomBattleTimer_PickRandomLivingFoeTarget(playerLeft, seed);
        EXPECT_EQ(target, GetBattlerAtPosition(B_POSITION_OPPONENT_RIGHT));
    }

    // Both foes fainted: fallback still never targets player side.
    SetupDoublesBattleFixture(0u, 0u);
    {
        enum BattlerId target = CustomBattleTimer_PickRandomLivingFoeTarget(playerLeft, 7u);
        EXPECT_NE(target, playerLeft);
        EXPECT_NE(target, playerRight);
    }

    ResetTimerTestState();
}

TEST("CustomBattleTimer: PickFirstSwitchPartySlot skips active, fainted, eggs, and reserved slots")
{
    u16 hp;
    bool8 isEgg;

    ResetTimerTestState();
    SetupDoublesBattleFixture(100u, 100u);
    memset(gParties[B_TRAINER_PLAYER], 0, sizeof(gParties[B_TRAINER_PLAYER]));

    // Slot 0: active player left.
    CreateMonWithIVs(&gParties[B_TRAINER_PLAYER][0], SPECIES_PIKACHU, 50, 0x1001u, OTID_STRUCT_PLAYER_ID, 31);
    // Slot 1: active player right.
    CreateMonWithIVs(&gParties[B_TRAINER_PLAYER][1], SPECIES_CHARIZARD, 50, 0x1002u, OTID_STRUCT_PLAYER_ID, 31);
    // Slot 2: fainted bench mon.
    CreateMonWithIVs(&gParties[B_TRAINER_PLAYER][2], SPECIES_BLASTOISE, 50, 0x1003u, OTID_STRUCT_PLAYER_ID, 31);
    hp = 0;
    SetMonData(&gParties[B_TRAINER_PLAYER][2], MON_DATA_HP, &hp);
    // Slot 3: egg.
    CreateMonWithIVs(&gParties[B_TRAINER_PLAYER][3], SPECIES_VENUSAUR, 50, 0x1004u, OTID_STRUCT_PLAYER_ID, 31);
    isEgg = TRUE;
    SetMonData(&gParties[B_TRAINER_PLAYER][3], MON_DATA_IS_EGG, &isEgg);
    // Slot 4: legal living bench mon.
    CreateMonWithIVs(&gParties[B_TRAINER_PLAYER][4], SPECIES_GENGAR, 50, 0x1005u, OTID_STRUCT_PLAYER_ID, 31);
    // Slot 5: legal living bench mon (fallback if slot 4 already chosen by partner).
    CreateMonWithIVs(&gParties[B_TRAINER_PLAYER][5], SPECIES_ALAKAZAM, 50, 0x1006u, OTID_STRUCT_PLAYER_ID, 31);

    EXPECT_EQ(CustomBattleTimer_PickFirstSwitchPartySlot(B_BATTLER_0, 0u), 4u);
    EXPECT_EQ(CustomBattleTimer_PickFirstSwitchPartySlot(B_BATTLER_2, (1u << 4)), 5u);
    EXPECT_EQ(CustomBattleTimer_PickFirstSwitchPartySlot(B_BATTLER_2, (1u << 4) | (1u << 5)), PARTY_SLOT_NONE);

    // Slot 0 fainted & absent, no bench mon left when 4 & 5 masked -> PARTY_SLOT_NONE.
    gAbsentBattlerFlags = (1u << 0);
    hp = 0;
    SetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_HP, &hp);
    EXPECT_EQ(CustomBattleTimer_PickFirstSwitchPartySlot(B_BATTLER_0, (1u << 4) | (1u << 5)), PARTY_SLOT_NONE);

    ResetTimerTestState();
}

TEST("CustomBattleTimer: PickFirstSwitchPartySlot ignores AI partner party index in multi tag battle")
{
    ResetTimerTestState();
    SetupDoublesBattleFixture(100u, 100u);
    gBattleTypeFlags = BATTLE_TYPE_TRAINER | BATTLE_TYPE_DOUBLE | BATTLE_TYPE_MULTI | BATTLE_TYPE_INGAME_PARTNER;
    gBattlerPartyIndexes[0] = PARTY_SLOT_0; /* player active slot 0 */
    gBattlerPartyIndexes[2] = PARTY_SLOT_1; /* AI partner active slot 1 (separate party) */

    memset(gParties[B_TRAINER_PLAYER], 0, sizeof(gParties[B_TRAINER_PLAYER]));
    CreateMonWithIVs(&gParties[B_TRAINER_PLAYER][0], SPECIES_PIKACHU, 50, 0x2001u, OTID_STRUCT_PLAYER_ID, 31);
    CreateMonWithIVs(&gParties[B_TRAINER_PLAYER][1], SPECIES_CHARIZARD, 50, 0x2002u, OTID_STRUCT_PLAYER_ID, 31);

    /* Sanity check: partner battler indexes B_TRAINER_PARTNER, not B_TRAINER_PLAYER. */
    EXPECT(GetBattlerParty(B_BATTLER_0) == gParties[B_TRAINER_PLAYER]);
    EXPECT(GetBattlerParty(B_BATTLER_2) != gParties[B_TRAINER_PLAYER]);

    /* Player slot 0 is active, while player slot 1 is a legal living bench mon despite partner using index 1. */
    EXPECT_EQ(CustomBattleTimer_PickFirstSwitchPartySlot(B_BATTLER_0, 0u), 1u);

    ResetTimerTestState();
}

TEST("CustomBattleTimer: turn/total countdown, Doubles shared turn, warnings, pause, and forfeit")
{
    u32 i;
    u16 turnTenths = 0;
    u16 totalSeconds = 0;
    u8 flags = 0;

    ResetTimerTestState();
    CustomSave_ClearFlag(CUSTOM_SAVE_FLAG_BATTLE_TIMER_OFF);

#if TESTING
    EXPECT_EQ(CustomBattleTimer_IsBattleTypeSupported(), FALSE);
#endif

    CustomBattleTimer_InitBattle(FALSE);
    CustomBattleTimer_GetHudSnapshot(&turnTenths, &totalSeconds, &flags);
    EXPECT_EQ(turnTenths, 600u);
    EXPECT_EQ(totalSeconds, 900u);
    EXPECT_EQ(flags, CUSTOM_BTIMER_HUD_ENABLED);

    // Start turn 1 and consume 3599 frames (0.1s remaining, TURN_WARN active).
    CustomBattleTimer_BeginTurnInput(1u);
    for (i = 0; i < CUSTOM_BTIMER_TURN_MAX_FRAMES - 1u; i++)
        EXPECT_EQ(CustomBattleTimer_StepInputFrame(CUSTOM_BTIMER_PHASE_ACTION, B_BATTLER_0), CUSTOM_BTIMER_EVT_NONE);

    CustomBattleTimer_GetHudSnapshot(&turnTenths, &totalSeconds, &flags);
    EXPECT_EQ(turnTenths, 1u);
    EXPECT_EQ(totalSeconds, 841u);
    EXPECT((flags & CUSTOM_BTIMER_HUD_ENABLED) != 0u);
    EXPECT((flags & CUSTOM_BTIMER_HUD_ACTIVE) != 0u);
    EXPECT((flags & CUSTOM_BTIMER_HUD_TURN_WARN) != 0u);
    EXPECT((flags & CUSTOM_BTIMER_HUD_TOTAL_WARN) == 0u);
    EXPECT((flags & CUSTOM_BTIMER_HUD_EXPIRED_TURN) == 0u);

    // Doubles: calling BeginTurnInput(1) again for right partner must NOT refresh turn budget.
    CustomBattleTimer_BeginTurnInput(1u);
    EXPECT_EQ(CustomBattleTimer_StepInputFrame(CUSTOM_BTIMER_PHASE_MOVE, B_BATTLER_2), CUSTOM_BTIMER_EVT_TURN_EXPIRED);
    CustomBattleTimer_GetHudSnapshot(&turnTenths, &totalSeconds, &flags);
    EXPECT_EQ(turnTenths, 0u);
    EXPECT_EQ(totalSeconds, 840u);
    EXPECT((flags & CUSTOM_BTIMER_HUD_EXPIRED_TURN) != 0u);

    // PauseLivePhase clears HUD_ACTIVE without decrementing remaining time.
    CustomBattleTimer_PauseLivePhase();
    CustomBattleTimer_GetHudSnapshot(&turnTenths, &totalSeconds, &flags);
    EXPECT_EQ(turnTenths, 0u);
    EXPECT_EQ(totalSeconds, 840u);
    EXPECT((flags & CUSTOM_BTIMER_HUD_ACTIVE) == 0u);

    // Turn 2 refreshes turn budget to 60s while preserving total remaining time.
    CustomBattleTimer_BeginTurnInput(2u);
    CustomBattleTimer_GetHudSnapshot(&turnTenths, &totalSeconds, &flags);
    EXPECT_EQ(turnTenths, 600u);
    EXPECT_EQ(totalSeconds, 840u);
    EXPECT((flags & CUSTOM_BTIMER_HUD_TURN_WARN) == 0u);
    EXPECT((flags & CUSTOM_BTIMER_HUD_EXPIRED_TURN) == 0u);

    // Verify exact TURN_WARN boundary (901 clear, 900 set).
    CustomBattleTimer_SetRemainingTurnFramesForTest(901u);
    CustomBattleTimer_GetHudSnapshot(&turnTenths, &totalSeconds, &flags);
    EXPECT((flags & CUSTOM_BTIMER_HUD_TURN_WARN) == 0u);
    CustomBattleTimer_SetRemainingTurnFramesForTest(900u);
    CustomBattleTimer_GetHudSnapshot(&turnTenths, &totalSeconds, &flags);
    EXPECT((flags & CUSTOM_BTIMER_HUD_TURN_WARN) != 0u);

    // Verify exact TOTAL_WARN boundary (7201 clear, 7200 set).
    CustomBattleTimer_SetRemainingTotalFramesForTest(7201u);
    CustomBattleTimer_GetHudSnapshot(&turnTenths, &totalSeconds, &flags);
    EXPECT((flags & CUSTOM_BTIMER_HUD_TOTAL_WARN) == 0u);
    CustomBattleTimer_SetRemainingTotalFramesForTest(7200u);
    CustomBattleTimer_GetHudSnapshot(&turnTenths, &totalSeconds, &flags);
    EXPECT((flags & CUSTOM_BTIMER_HUD_TOTAL_WARN) != 0u);

    // Simultaneous total + turn expiry prioritizes TOTAL_EXPIRED and arms one-shot forfeit consume.
    CustomBattleTimer_SetRemainingTotalFramesForTest(1u);
    CustomBattleTimer_SetRemainingTurnFramesForTest(1u);
    EXPECT_EQ(CustomBattleTimer_StepInputFrame(CUSTOM_BTIMER_PHASE_SWITCH, B_BATTLER_0), CUSTOM_BTIMER_EVT_TOTAL_EXPIRED);
    CustomBattleTimer_GetHudSnapshot(&turnTenths, &totalSeconds, &flags);
    EXPECT_EQ(totalSeconds, 0u);
    EXPECT((flags & CUSTOM_BTIMER_HUD_EXPIRED_TOTAL) != 0u);
    EXPECT_EQ(CustomBattleTimer_ConsumeTotalExpiredForfeit(), TRUE);
    EXPECT_EQ(CustomBattleTimer_ConsumeTotalExpiredForfeit(), FALSE);

    ResetTimerTestState();
}

TEST("CustomBattleTimer: option OFF disables ticking and clears HUD_ENABLED")
{
    u16 turnTenths = 0;
    u16 totalSeconds = 0;
    u8 flags = 0xFFu;

    ResetTimerTestState();
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_BATTLE_TIMER_OFF);

    CustomBattleTimer_InitBattle(FALSE);
    CustomBattleTimer_BeginTurnInput(1u);
    EXPECT_EQ(CustomBattleTimer_StepInputFrame(CUSTOM_BTIMER_PHASE_ACTION, B_BATTLER_0), CUSTOM_BTIMER_EVT_NONE);
    CustomBattleTimer_GetHudSnapshot(&turnTenths, &totalSeconds, &flags);
    EXPECT_EQ(turnTenths, 600u);
    EXPECT_EQ(totalSeconds, 900u);
    EXPECT_EQ(flags, 0u);
    EXPECT_EQ(CustomBattleTimer_ConsumeTotalExpiredForfeit(), FALSE);

    ResetTimerTestState();
}

#if CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HD_UI && CUSTOM_PARTY_HD_UI
TEST("CustomBattleTimer: HPT8 and HPT9 expose exact 464 B timer offsets and snapshot state")
{
    struct CustomMgbaBattleUiPacket buiPkt;
    struct CustomMgbaPartyUiPacket partyPkt;
    struct PartyMenu savedPartyMenu = gPartyMenu;
    u32 i;

    EXPECT_EQ(sizeof(struct CustomMgbaBattleUiPacket), 464u);
    EXPECT_EQ(offsetof(struct CustomMgbaBattleUiPacket, timerTurnTenths), 0x178u);
    EXPECT_EQ(offsetof(struct CustomMgbaBattleUiPacket, timerTotalSeconds), 0x17Au);
    EXPECT_EQ(offsetof(struct CustomMgbaBattleUiPacket, timerFlags), 0x17Cu);
    EXPECT_EQ(offsetof(struct CustomMgbaBattleUiPacket, timerReserved), 0x17Du);
    EXPECT_EQ(offsetof(struct CustomMgbaBattleUiPacket, reserved), 0x180u);
    EXPECT_EQ(sizeof(buiPkt.reserved), 80u);

    EXPECT_EQ(sizeof(struct CustomMgbaPartyUiPacket), 464u);
    EXPECT_EQ(offsetof(struct CustomMgbaPartyUiPacket, timerTurnTenths), 0x16Au);
    EXPECT_EQ(offsetof(struct CustomMgbaPartyUiPacket, timerTotalSeconds), 0x16Cu);
    EXPECT_EQ(offsetof(struct CustomMgbaPartyUiPacket, timerFlags), 0x16Eu);
    EXPECT_EQ(offsetof(struct CustomMgbaPartyUiPacket, timerReserved), 0x16Fu);
    EXPECT_EQ(offsetof(struct CustomMgbaPartyUiPacket, reserved), 0x172u);
    EXPECT_EQ(sizeof(partyPkt.reserved), 94u);

    ResetTimerTestState();
    SetupDoublesBattleFixture(100u, 100u);
    CustomSave_ClearFlag(CUSTOM_SAVE_FLAG_BATTLE_TIMER_OFF);
    CustomBattleTimer_InitBattle(FALSE);
    CustomBattleTimer_BeginTurnInput(1u);
    for (i = 0; i < 60u; i++)
        CustomBattleTimer_StepInputFrame(CUSTOM_BTIMER_PHASE_ACTION, B_BATTLER_0);

    // Active timer snapshot populates both HPT8 ACTION and HPT9 IN_BATTLE.
    CustomBattleUi_BuildPacket(&buiPkt, B_BATTLER_0, CUSTOM_MGBA_BATTLE_UI_PHASE_ACTION);
    EXPECT_EQ(buiPkt.timerTurnTenths, 590u);
    EXPECT_EQ(buiPkt.timerTotalSeconds, 899u);
    EXPECT_EQ(buiPkt.timerFlags, (u8)(CUSTOM_BTIMER_HUD_ENABLED | CUSTOM_BTIMER_HUD_ACTIVE));

    gPartyMenu.menuType = PARTY_MENU_TYPE_IN_BATTLE;
    gPartyMenu.layout = PARTY_LAYOUT_DOUBLE;
    CustomPartyUi_BuildPacket(&partyPkt, NULL);
    EXPECT_EQ(partyPkt.mode, CUSTOM_MGBA_PARTY_MODE_IN_BATTLE);
    EXPECT_EQ(partyPkt.timerTurnTenths, 590u);
    EXPECT_EQ(partyPkt.timerTotalSeconds, 899u);
    EXPECT_EQ(partyPkt.timerFlags, (u8)(CUSTOM_BTIMER_HUD_ENABLED | CUSTOM_BTIMER_HUD_ACTIVE));

    // Field party menu never exposes battle timer fields (all zeroed).
    gPartyMenu.menuType = PARTY_MENU_TYPE_FIELD;
    gPartyMenu.layout = PARTY_LAYOUT_SINGLE;
    CustomPartyUi_BuildPacket(&partyPkt, NULL);
    EXPECT_EQ(partyPkt.mode, CUSTOM_MGBA_PARTY_MODE_FIELD);
    EXPECT_EQ(partyPkt.timerTurnTenths, 0u);
    EXPECT_EQ(partyPkt.timerTotalSeconds, 0u);
    EXPECT_EQ(partyPkt.timerFlags, 0u);

    // LIVE phase after PauseLivePhase keeps ENABLED set while clearing ACTIVE.
    CustomBattleTimer_PauseLivePhase();
    CustomBattleUi_BuildPacket(&buiPkt, B_BATTLER_0, CUSTOM_MGBA_BATTLE_UI_PHASE_LIVE);
    EXPECT_EQ(buiPkt.timerTurnTenths, 590u);
    EXPECT_EQ(buiPkt.timerTotalSeconds, 899u);
    EXPECT_EQ(buiPkt.timerFlags, (u8)CUSTOM_BTIMER_HUD_ENABLED);

    // Warning thresholds propagate to HPT8 flags.
    CustomBattleTimer_SetRemainingTurnFramesForTest(900u);
    CustomBattleTimer_SetRemainingTotalFramesForTest(7200u);
    CustomBattleUi_BuildPacket(&buiPkt, B_BATTLER_0, CUSTOM_MGBA_BATTLE_UI_PHASE_ACTION);
    EXPECT_EQ(buiPkt.timerTurnTenths, 150u);
    EXPECT_EQ(buiPkt.timerTotalSeconds, 120u);
    EXPECT((buiPkt.timerFlags & CUSTOM_BTIMER_HUD_TURN_WARN) != 0u);
    EXPECT((buiPkt.timerFlags & CUSTOM_BTIMER_HUD_TOTAL_WARN) != 0u);

    // Timer option OFF clears timerFlags in both HPT8 and HPT9 IN_BATTLE.
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_BATTLE_TIMER_OFF);
    CustomBattleTimer_InitBattle(FALSE);
    CustomBattleUi_BuildPacket(&buiPkt, B_BATTLER_0, CUSTOM_MGBA_BATTLE_UI_PHASE_ACTION);
    EXPECT_EQ(buiPkt.timerFlags, 0u);
    gPartyMenu.menuType = PARTY_MENU_TYPE_IN_BATTLE;
    gPartyMenu.layout = PARTY_LAYOUT_DOUBLE;
    CustomPartyUi_BuildPacket(&partyPkt, NULL);
    EXPECT_EQ(partyPkt.timerFlags, 0u);

    gPartyMenu = savedPartyMenu;
    ResetTimerTestState();
}
#endif // CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HD_UI && CUSTOM_PARTY_HD_UI

TEST("CustomBattleTimer: HandleBattleSwitchTimerInPartyMenu is no-op post-close and FreePartyPointers nulls pointers")
{
    struct PartyMenu savedPartyMenu = gPartyMenu;
    MainCallback savedCallback2 = gMain.callback2;
    u8 savedBattlerInMenuId = gBattlerInMenuId;
    bool8 savedUseExitCallback = gPartyMenuUseExitCallback;
    bool8 savedFadeActive = gPaletteFade.active;
    u16 turnTenths = 0;
    u16 totalSeconds = 0;
    u8 flags = 0;

    ResetTimerTestState();
    SetupDoublesBattleFixture(100u, 100u);
    CustomSave_ClearFlag(CUSTOM_SAVE_FLAG_BATTLE_TIMER_OFF);
    CustomBattleTimer_InitBattle(FALSE);
    CustomBattleTimer_BeginTurnInput(1u);
    CustomBattleTimer_SetRemainingTotalFramesForTest(120u);
    CustomBattleTimer_SetRemainingTurnFramesForTest(1u);

    ResetTasks();
    gPaletteFade.active = FALSE;
    gPartyMenu.menuType = PARTY_MENU_TYPE_IN_BATTLE;
    gPartyMenu.action = PARTY_ACTION_CANT_SWITCH;
    gPartyMenu.slotId = 3u;
    gPartyMenuUseExitCallback = TRUE;
    gBattlerInMenuId = B_BATTLER_0;
    // Simulate post-Task_ClosePartyMenuAndSetCB2 state in the same frame after callback2 switched away.
    gMain.callback2 = CB2_SetUpReshowBattleScreenAfterMenu;

    Test_HandleBattleSwitchTimerInPartyMenu();

    EXPECT_EQ(Test_HasActiveClosePartyMenuTask(), FALSE);
    EXPECT_EQ(gPartyMenu.slotId, 3u);
    EXPECT_EQ(gPartyMenuUseExitCallback, TRUE);
    CustomBattleTimer_GetHudSnapshot(&turnTenths, &totalSeconds, &flags);
    EXPECT_EQ(turnTenths, 1u);

    EXPECT_EQ(Test_FreePartyPointersClearsInternal(), TRUE);

    ResetTasks();
    gPaletteFade.active = savedFadeActive;
    gMain.callback2 = savedCallback2;
    gBattlerInMenuId = savedBattlerInMenuId;
    gPartyMenuUseExitCallback = savedUseExitCallback;
    gPartyMenu = savedPartyMenu;
    ResetTimerTestState();
}

TEST("CustomBattleTimer: GetTimerExpiryMove uses active battle move over stale party move")
{
    u16 partyMove = MOVE_TACKLE;

    ResetTimerTestState();
    SetupDoublesBattleFixture(100u, 100u);
    CreateMonWithIVs(&gParties[B_TRAINER_PLAYER][0], SPECIES_PIKACHU, 50, 0x3001u, OTID_STRUCT_PLAYER_ID, 31);
    SetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_MOVE1, &partyMove);
    gBattlerPartyIndexes[B_BATTLER_0] = PARTY_SLOT_0;
    // Simulate Transform / Mimic where active move differs from party mon's move slot.
    gBattleMons[B_BATTLER_0].moves[0] = MOVE_FLAMETHROWER;

    EXPECT_EQ(Test_GetTimerExpiryMove(B_BATTLER_0, 0u), MOVE_FLAMETHROWER);
    EXPECT_EQ(Test_GetTimerExpiryMove(B_BATTLER_0, MAX_MON_MOVES), MOVE_NONE);

    ResetTimerTestState();
}

TEST("CustomBattleTimer: StepTotalFrame ticks total 15m clock during animations without ticking 60s turn clock and deduplicates per VBlank")
{
    u16 turnTenths = 0;
    u16 totalSeconds = 0;
    u8 flags = 0;
    u32 savedVblank = gMain.vblankCounter1;

    ResetTimerTestState();
    CustomSave_ClearFlag(CUSTOM_SAVE_FLAG_BATTLE_TIMER_OFF);
    gBattleOutcome = 0;
    gMain.vblankCounter1 = 0u;
    CustomBattleTimer_InitBattle(FALSE);
    CustomBattleTimer_BeginTurnInput(1u);

    // During animation/live frames, StepTotalFrame decrements totalFrames only (60s turn clock stays intact).
    gMain.vblankCounter1 = 100u;
    EXPECT_EQ(CustomBattleTimer_StepTotalFrame(), CUSTOM_BTIMER_EVT_NONE);
    // Calling StepTotalFrame or StepInputFrame again within the same VBlank must NOT double-decrement totalFrames.
    EXPECT_EQ(CustomBattleTimer_StepTotalFrame(), CUSTOM_BTIMER_EVT_NONE);
    EXPECT_EQ(CustomBattleTimer_StepInputFrame(CUSTOM_BTIMER_PHASE_ACTION, B_BATTLER_0), CUSTOM_BTIMER_EVT_NONE);

    // Advance 59 more distinct VBlanks in live animation phase -> total reaches exactly 899s (60 total ticks), turn stays at 3599 frames (60.0s).
    for (u32 f = 1u; f < 60u; f++)
    {
        gMain.vblankCounter1 = 100u + f;
        EXPECT_EQ(CustomBattleTimer_StepTotalFrame(), CUSTOM_BTIMER_EVT_NONE);
    }
    CustomBattleTimer_GetHudSnapshot(&turnTenths, &totalSeconds, &flags);
    EXPECT_EQ(totalSeconds, 899u);
    EXPECT_EQ(turnTenths, 600u);

    // Once gBattleOutcome != 0, StepTotalFrame stops decrementing.
    CustomBattleTimer_SetRemainingTotalFramesForTest(1u);
    gBattleOutcome = B_OUTCOME_WON;
    gMain.vblankCounter1 = 200u;
    EXPECT_EQ(CustomBattleTimer_StepTotalFrame(), CUSTOM_BTIMER_EVT_NONE);
    CustomBattleTimer_GetHudSnapshot(&turnTenths, &totalSeconds, &flags);
    EXPECT_EQ(totalSeconds, 1u);

    gBattleOutcome = 0;
    gMain.vblankCounter1 = savedVblank;
    ResetTimerTestState();
}

TEST("CustomBattleTimer: 15m expiry respects Draw vs TOD option and evaluates alive -> HP% -> raw HP -> Draw with live field HP")
{
    u8 outcome = 0;
    u16 hp;
    u16 maxHp;

    ResetTimerTestState();
    CustomSave_ClearFlag(CUSTOM_SAVE_FLAG_BATTLE_TIMER_OFF);
    gBattleOutcome = 0;
    gBattleTypeFlags = BATTLE_TYPE_TRAINER;
    gBattlersCount = 2;
    gBattlerPositions[B_BATTLER_0] = B_POSITION_PLAYER_LEFT;
    gBattlerPositions[B_BATTLER_1] = B_POSITION_OPPONENT_LEFT;
    gAbsentBattlerFlags = 0;
    ZeroPlayerPartyMons();
    ZeroEnemyPartyMons();
    memset(gBattleMons, 0, sizeof(gBattleMons));

    // Seed 2v2 active parties: Player has 2 alive, Opponent has 1 alive + 1 fainted.
    CreateMonWithIVs(&gParties[B_TRAINER_PLAYER][0], SPECIES_CHARIZARD, 50, 0x4001u, OTID_STRUCT_PLAYER_ID, 31);
    CreateMonWithIVs(&gParties[B_TRAINER_PLAYER][1], SPECIES_BLASTOISE, 50, 0x4002u, OTID_STRUCT_PLAYER_ID, 31);
    CreateMonWithIVs(&gParties[B_TRAINER_OPPONENT_A][0], SPECIES_VENUSAUR, 50, 0x4003u, OTID_STRUCT_PLAYER_ID, 31);
    CreateMonWithIVs(&gParties[B_TRAINER_OPPONENT_A][1], SPECIES_SNORLAX, 50, 0x4004u, OTID_STRUCT_PLAYER_ID, 31);
    hp = 0;
    SetMonData(&gParties[B_TRAINER_OPPONENT_A][1], MON_DATA_HP, &hp);

    gBattlerPartyIndexes[B_BATTLER_0] = PARTY_SLOT_0;
    gBattlerPartyIndexes[B_BATTLER_1] = PARTY_SLOT_0;
    gBattleMons[B_BATTLER_0].species = SPECIES_CHARIZARD;
    gBattleMons[B_BATTLER_0].maxHP = 150;
    gBattleMons[B_BATTLER_0].hp = 150;
    gBattleMons[B_BATTLER_1].species = SPECIES_VENUSAUR;
    gBattleMons[B_BATTLER_1].maxHP = 150;
    gBattleMons[B_BATTLER_1].hp = 150;

    // Default expiry mode is DRAW (bit 37 clear) -> always resolves to B_OUTCOME_DREW and arms no-whiteout marker.
    EXPECT_EQ(CustomBattleTimer_GetExpiryMode(), CUSTOM_BTIMER_EXPIRY_DRAW);
    CustomBattleTimer_InitBattle(FALSE);
    CustomBattleTimer_SetRemainingTotalFramesForTest(1u);
    EXPECT_EQ(CustomBattleTimer_StepTotalFrame(), CUSTOM_BTIMER_EVT_TOTAL_EXPIRED);
    EXPECT_EQ(CustomBattleTimer_ConsumeTotalExpiredOutcome(&outcome), TRUE);
    EXPECT_EQ(outcome, B_OUTCOME_DREW);
    EXPECT_EQ(CustomBattleTimer_ConsumeDrawNoWhiteout(), TRUE);
    EXPECT_EQ(CustomBattleTimer_ConsumeDrawNoWhiteout(), FALSE);

    // Switch option to TOD: Player 2 alive vs Opponent 1 alive -> B_OUTCOME_WON.
    CustomBattleTimer_SetExpiryMode(CUSTOM_BTIMER_EXPIRY_TOD);
    EXPECT_EQ(CustomBattleTimer_GetExpiryMode(), CUSTOM_BTIMER_EXPIRY_TOD);
    EXPECT_EQ(CustomBattleTimer_ResolveTotalExpiredOutcome(), B_OUTCOME_WON);

    // Equalize alive count (1 vs 1) and verify live gBattleMons[] HP overrides stale party HP for HP% comparison.
    hp = 0;
    SetMonData(&gParties[B_TRAINER_PLAYER][1], MON_DATA_HP, &hp);
    gBattleMons[B_BATTLER_0].hp = 50;  /* 33.33% */
    gBattleMons[B_BATTLER_1].hp = 120; /* 80.00% */
    EXPECT_EQ(CustomBattleTimer_EvaluateTodOutcome(), B_OUTCOME_LOST);

    // Same HP% (50% each), higher raw HP wins (200/400 vs 75/150 -> Player wins).
    gBattleMons[B_BATTLER_0].maxHP = 400;
    gBattleMons[B_BATTLER_0].hp = 200;
    gBattleMons[B_BATTLER_1].maxHP = 150;
    gBattleMons[B_BATTLER_1].hp = 75;
    EXPECT_EQ(CustomBattleTimer_EvaluateTodOutcome(), B_OUTCOME_WON);

    // Exact tie on alive count, HP%, and raw HP -> B_OUTCOME_DREW.
    maxHp = 150;
    gBattleMons[B_BATTLER_0].maxHP = maxHp;
    gBattleMons[B_BATTLER_0].hp = 75;
    gBattleMons[B_BATTLER_1].maxHP = maxHp;
    gBattleMons[B_BATTLER_1].hp = 75;
    EXPECT_EQ(CustomBattleTimer_EvaluateTodOutcome(), B_OUTCOME_DREW);

    CustomBattleTimer_SetExpiryMode(CUSTOM_BTIMER_EXPIRY_DRAW);
    ResetTimerTestState();
}

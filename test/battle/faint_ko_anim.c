#include "global.h"
#include "battle.h"
#include "battle_controllers.h"
#include "battle_interface.h"
#include "main.h"
#include "malloc.h"
#include "palette.h"
#include "pokemon.h"
#include "reshow_battle_screen.h"
#include "sprite.h"
#include "task.h"
#include "constants/battle.h"
#include "constants/species.h"
#include "test/test.h"

struct FaintKoAnimFixture
{
    struct BattleStruct *battleStruct;
    struct BattleStruct *allocBattleStruct;
    struct BattleSpriteData *battleSpritesDataPtr;
    u32 battleTypeFlags;
    u8 battlersCount;
    u8 battlerPositions[MAX_BATTLERS_COUNT];
    u8 battlerBattleController[MAX_BATTLERS_COUNT];
    enum PartySlot battlerPartyIndexes[MAX_BATTLERS_COUNT];
    u8 battlerSpriteIds[MAX_BATTLERS_COUNT];
    u8 healthboxSpriteIds[MAX_BATTLERS_COUNT];
    void (*battlerControllerFuncs[MAX_BATTLERS_COUNT])(enum BattlerId battler);
    struct BattlePokemon battleMons[2];
    struct Pokemon playerMon0;
    struct Pokemon oppMon0;
    MainCallback callback2;
    MainCallback vblankCallback;
    MainCallback hblankCallback;
    u8 bufferTransferDisabled;
    u8 reshowMainState;
    u8 reshowHelperState;
    struct BattleSpriteData spritesData;
    struct BattleSpriteInfo battlerData[2];
    struct BattleHealthboxInfo healthBoxesData[2];
};

static EWRAM_DATA struct FaintKoAnimFixture *sSaved = NULL;

static void BeginFaintKoAnimFixture(void)
{
    sSaved = AllocZeroed(sizeof(*sSaved));
    sSaved->battleStruct = gBattleStruct;
    sSaved->allocBattleStruct = AllocZeroed(sizeof(struct BattleStruct));
    sSaved->battleSpritesDataPtr = gBattleSpritesDataPtr;
    sSaved->battleTypeFlags = gBattleTypeFlags;
    sSaved->battlersCount = gBattlersCount;
    memcpy(sSaved->battlerPositions, gBattlerPositions, sizeof(sSaved->battlerPositions));
    memcpy(sSaved->battlerBattleController, gBattlerBattleController, sizeof(sSaved->battlerBattleController));
    memcpy(sSaved->battlerPartyIndexes, gBattlerPartyIndexes, sizeof(sSaved->battlerPartyIndexes));
    memcpy(sSaved->battlerSpriteIds, gBattlerSpriteIds, sizeof(sSaved->battlerSpriteIds));
    memcpy(sSaved->healthboxSpriteIds, gHealthboxSpriteIds, sizeof(sSaved->healthboxSpriteIds));
    memcpy(sSaved->battlerControllerFuncs, gBattlerControllerFuncs, sizeof(sSaved->battlerControllerFuncs));
    memcpy(sSaved->battleMons, gBattleMons, sizeof(sSaved->battleMons));
    sSaved->playerMon0 = gParties[B_TRAINER_PLAYER][0];
    sSaved->oppMon0 = gParties[B_TRAINER_OPPONENT_A][0];
    sSaved->callback2 = gMain.callback2;
    sSaved->vblankCallback = gMain.vblankCallback;
    sSaved->hblankCallback = gMain.hblankCallback;
    sSaved->bufferTransferDisabled = gPaletteFade.bufferTransferDisabled;
    sSaved->reshowMainState = gBattleScripting.reshowMainState;
    sSaved->reshowHelperState = gBattleScripting.reshowHelperState;

    sSaved->spritesData.battlerData = sSaved->battlerData;
    sSaved->spritesData.healthBoxesData = sSaved->healthBoxesData;

    gBattleStruct = sSaved->allocBattleStruct;
    gBattleSpritesDataPtr = &sSaved->spritesData;
    gBattleTypeFlags = BATTLE_TYPE_TRAINER;
    gBattlersCount = 2;
    gBattlerPositions[B_BATTLER_0] = B_POSITION_PLAYER_LEFT;
    gBattlerPositions[B_BATTLER_1] = B_POSITION_OPPONENT_LEFT;
    gBattlerBattleController[B_BATTLER_0] = BATTLE_CONTROLLER_PLAYER;
    gBattlerBattleController[B_BATTLER_1] = BATTLE_CONTROLLER_OPPONENT;
    gBattlerPartyIndexes[B_BATTLER_0] = 0;
    gBattlerPartyIndexes[B_BATTLER_1] = 0;
    gBattlerSpriteIds[B_BATTLER_0] = 0;
    gBattlerSpriteIds[B_BATTLER_1] = 1;
    gHealthboxSpriteIds[B_BATTLER_0] = 2;
    gHealthboxSpriteIds[B_BATTLER_1] = 3;
    gBattlerControllerFuncs[B_BATTLER_0] = BtlController_HandleFaintAnimation;
    gBattlerControllerFuncs[B_BATTLER_1] = NULL;

    memset(gBattleMons, 0, sizeof(sSaved->battleMons));
    gBattleMons[B_BATTLER_0].species = SPECIES_CHARIZARD;
    gBattleMons[B_BATTLER_0].hp = 0;
    gBattleMons[B_BATTLER_0].maxHP = 100;
    gBattleMons[B_BATTLER_1].species = SPECIES_GENGAR;
    gBattleMons[B_BATTLER_1].hp = 100;
    gBattleMons[B_BATTLER_1].maxHP = 100;

    CreateMon(&gParties[B_TRAINER_PLAYER][0], SPECIES_CHARIZARD, 50, 0, OTID_STRUCT_PLAYER_ID);
    CreateMon(&gParties[B_TRAINER_OPPONENT_A][0], SPECIES_GENGAR, 50, 0, OTID_STRUCT_PLAYER_ID);
    u16 zeroHp = 0;
    SetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_HP, &zeroHp);

    ResetSpriteData();
    ResetTasks();
    gSprites[gHealthboxSpriteIds[B_BATTLER_0]].data[5] = 4; // hMain_HealthBarSpriteId
    gSprites[gHealthboxSpriteIds[B_BATTLER_0]].data[6] = B_BATTLER_0; // hMain_Battler
    gSprites[gHealthboxSpriteIds[B_BATTLER_0]].oam.affineParam = 5;
}

static void EndFaintKoAnimFixture(void)
{
    ResetTasks();
    ResetSpriteData();

    gBattleStruct = sSaved->battleStruct;
    gBattleSpritesDataPtr = sSaved->battleSpritesDataPtr;
    gBattleTypeFlags = sSaved->battleTypeFlags;
    gBattlersCount = sSaved->battlersCount;
    memcpy(gBattlerPositions, sSaved->battlerPositions, sizeof(sSaved->battlerPositions));
    memcpy(gBattlerBattleController, sSaved->battlerBattleController, sizeof(sSaved->battlerBattleController));
    memcpy(gBattlerPartyIndexes, sSaved->battlerPartyIndexes, sizeof(sSaved->battlerPartyIndexes));
    memcpy(gBattlerSpriteIds, sSaved->battlerSpriteIds, sizeof(sSaved->battlerSpriteIds));
    memcpy(gHealthboxSpriteIds, sSaved->healthboxSpriteIds, sizeof(sSaved->healthboxSpriteIds));
    memcpy(gBattlerControllerFuncs, sSaved->battlerControllerFuncs, sizeof(sSaved->battlerControllerFuncs));
    memcpy(gBattleMons, sSaved->battleMons, sizeof(sSaved->battleMons));
    gParties[B_TRAINER_PLAYER][0] = sSaved->playerMon0;
    gParties[B_TRAINER_OPPONENT_A][0] = sSaved->oppMon0;
    gMain.callback2 = sSaved->callback2;
    gMain.vblankCallback = sSaved->vblankCallback;
    gMain.hblankCallback = sSaved->hblankCallback;
    gPaletteFade.bufferTransferDisabled = sSaved->bufferTransferDisabled;
    gBattleScripting.reshowMainState = sSaved->reshowMainState;
    gBattleScripting.reshowHelperState = sSaved->reshowHelperState;

    Free(sSaved->allocBattleStruct);
    Free(sSaved);
    sSaved = NULL;
}

TEST("FaintKOAnim: BtlController_HandleFaintAnimation launches KO anim once per normal faint")
{
    BeginFaintKoAnimFixture();

    BtlController_HandleFaintAnimation(B_BATTLER_0);
    EXPECT_EQ((u32)gBattleStruct->battlerKOAnimsRunning, 0u);
    EXPECT_EQ((u32)gBattleSpritesDataPtr->healthBoxesData[B_BATTLER_0].animationState, 1u);

    BtlController_HandleFaintAnimation(B_BATTLER_0);
    EXPECT_EQ((u32)gBattleStruct->battlerKOAnimsRunning, 1u);
    EXPECT_NE(gBattlerControllerFuncs[B_BATTLER_0], BtlController_HandleFaintAnimation);

    EndFaintKoAnimFixture();
}

TEST("FaintKOAnim: BtlController_HandleFaintAnimation waits for substitute special anim before launching KO anim")
{
    u32 i;

    BeginFaintKoAnimFixture();
    // Skip InitAndLaunchSpecialAnimation inside frame 0 by starting directly in the wait state.
    gBattleSpritesDataPtr->healthBoxesData[B_BATTLER_0].animationState = 1;
    gBattleSpritesDataPtr->healthBoxesData[B_BATTLER_0].specialAnimActive = 1;

    for (i = 0; i < 10u; i++)
    {
        BtlController_HandleFaintAnimation(B_BATTLER_0);
        EXPECT_EQ((u32)gBattleStruct->battlerKOAnimsRunning, 0u);
    }

    gBattleSpritesDataPtr->healthBoxesData[B_BATTLER_0].specialAnimActive = 0;
    BtlController_HandleFaintAnimation(B_BATTLER_0);
    EXPECT_EQ((u32)gBattleStruct->battlerKOAnimsRunning, 1u);
    EXPECT_NE(gBattlerControllerFuncs[B_BATTLER_0], BtlController_HandleFaintAnimation);

    EndFaintKoAnimFixture();
}

TEST("FaintKOAnim: ReshowBattleScreenAfterMenu clears stranded battlerKOAnimsRunning")
{
    BeginFaintKoAnimFixture();

    gBattleStruct->battlerKOAnimsRunning = 2;
    ReshowBattleScreenAfterMenu();
    EXPECT_EQ((u32)gBattleStruct->battlerKOAnimsRunning, 0u);

    EndFaintKoAnimFixture();
}

TEST("FaintKOAnim: ReshowBlankBattleScreenAfterMenu clears stranded battlerKOAnimsRunning")
{
    BeginFaintKoAnimFixture();

    gBattleStruct->battlerKOAnimsRunning = 2;
    ReshowBlankBattleScreenAfterMenu();
    EXPECT_EQ((u32)gBattleStruct->battlerKOAnimsRunning, 0u);

    EndFaintKoAnimFixture();
}

#include "global.h"
#include "battle.h"
#include "battle_gimmick.h"
#include "battle_interface.h"
#include "battle_z_move.h"
#include "event_data.h"
#include "item.h"
#include "palette.h"
#include "pokemon.h"
#include "sprite.h"
#include "constants/battle.h"
#include "constants/flags.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/pokemon.h"
#include "constants/rgb.h"
#include "constants/species.h"
#include "custom/gimmick_select.h"
#include "test/battle.h"
#include "test/test.h"

#if CUSTOM_GIMMICK_SELECT

static EWRAM_DATA struct BattleStruct sTestBattleStruct = {0};

struct GimmickSelectSavedGlobals
{
    struct BattleStruct *battleStruct;
    u32 battleTypeFlags;
    u8 battlersCount;
    u8 battlerPositions[MAX_BATTLERS_COUNT];
    enum PartySlot battlerPartyIndexes[MAX_BATTLERS_COUNT];
    struct BattlePokemon battleMons[MAX_BATTLERS_COUNT];
    u8 moveCursor[MAX_BATTLERS_COUNT];
};

static EWRAM_DATA struct GimmickSelectSavedGlobals sSaved = {0};

static void BeginSyntheticGimmickFixture(void)
{
    sSaved.battleStruct = gBattleStruct;
    sSaved.battleTypeFlags = gBattleTypeFlags;
    sSaved.battlersCount = gBattlersCount;
    memcpy(sSaved.battlerPositions, gBattlerPositions, sizeof(gBattlerPositions));
    memcpy(sSaved.battlerPartyIndexes, gBattlerPartyIndexes, sizeof(gBattlerPartyIndexes));
    memcpy(sSaved.battleMons, gBattleMons, sizeof(gBattleMons));
    memcpy(sSaved.moveCursor, gMoveSelectionCursor, sizeof(gMoveSelectionCursor));

    memset(&sTestBattleStruct, 0, sizeof(sTestBattleStruct));
    sTestBattleStruct.gimmick.triggerSpriteId = 0xFF;
    gBattleStruct = &sTestBattleStruct;
    gBattleTypeFlags = BATTLE_TYPE_TRAINER;
    gBattlersCount = 2;
    gBattlerPositions[0] = B_POSITION_PLAYER_LEFT;
    gBattlerPositions[1] = B_POSITION_OPPONENT_LEFT;
    gBattlerPartyIndexes[0] = 0;
    gBattlerPartyIndexes[1] = 0;
    gMoveSelectionCursor[0] = 0;
    memset(gBattleMons, 0, sizeof(gBattleMons));
}

static void EndSyntheticGimmickFixture(void)
{
    CustomGimmickSelect_DestroyTriggerSprites();
    gBattleStruct = sSaved.battleStruct;
    gBattleTypeFlags = sSaved.battleTypeFlags;
    gBattlersCount = sSaved.battlersCount;
    memcpy(gBattlerPositions, sSaved.battlerPositions, sizeof(gBattlerPositions));
    memcpy(gBattlerPartyIndexes, sSaved.battlerPartyIndexes, sizeof(gBattlerPartyIndexes));
    memcpy(gBattleMons, sSaved.battleMons, sizeof(gBattleMons));
    memcpy(gMoveSelectionCursor, sSaved.moveCursor, sizeof(gMoveSelectionCursor));
}

TEST("CustomGimmickSelect handles NULL gBattleStruct and out-of-range battler")
{
    struct BattleStruct *saved = gBattleStruct;
    bool32 needsReload = TRUE;

    gBattleStruct = NULL;
    EXPECT_EQ(CustomGimmickSelect_GetMask(0), 0);
    EXPECT_EQ(CustomGimmickSelect_GetCandidateCount(0), 0);
    EXPECT_EQ(CustomGimmickSelect_HasMultiple(0), FALSE);
    EXPECT_EQ(CustomGimmickSelect_GetCandidateAt(0, 0), GIMMICK_NONE);
    EXPECT_EQ(CustomGimmickSelect_SetSelected(0, GIMMICK_TERA, NULL, &needsReload), FALSE);
    EXPECT_EQ(needsReload, FALSE);
    EXPECT_EQ(CustomGimmickSelect_Cycle(0, NULL, 1, &needsReload), FALSE);

    gBattleStruct = saved;
    EXPECT_EQ(CustomGimmickSelect_GetMask(MAX_BATTLERS_COUNT), 0);
    EXPECT_EQ(CustomGimmickSelect_GetCandidateCount(MAX_BATTLERS_COUNT), 0);
}

TEST("CustomGimmickSelect tracks Dynamax + Tera and cycles cleanly both ways")
{
    bool32 needsReload = TRUE;

    BeginSyntheticGimmickFixture();
    gBattleStruct->gimmick.usableGimmickMask[0] = (u8)((1u << GIMMICK_DYNAMAX) | (1u << GIMMICK_TERA));
    gBattleStruct->gimmick.usableGimmick[0] = GIMMICK_DYNAMAX;
    gBattleStruct->gimmick.playerSelect = TRUE;

    EXPECT_EQ(CustomGimmickSelect_GetCandidateCount(0), 2);
    EXPECT_EQ(CustomGimmickSelect_HasMultiple(0), TRUE);
    EXPECT_EQ(CustomGimmickSelect_GetCandidateAt(0, 0), GIMMICK_DYNAMAX);
    EXPECT_EQ(CustomGimmickSelect_GetCandidateAt(0, 1), GIMMICK_TERA);
    EXPECT_EQ(CustomGimmickSelect_GetCandidateAt(0, 2), GIMMICK_NONE);

    // Cycling forward switches DYNAMAX -> TERA and disarms playerSelect.
    EXPECT_EQ(CustomGimmickSelect_Cycle(0, NULL, 1, &needsReload), TRUE);
    EXPECT_EQ(gBattleStruct->gimmick.usableGimmick[0], GIMMICK_TERA);
    EXPECT_EQ(gBattleStruct->gimmick.playerSelect, FALSE);
    EXPECT_EQ(needsReload, FALSE);

    // Cycling forward again wraps TERA -> DYNAMAX.
    EXPECT_EQ(CustomGimmickSelect_Cycle(0, NULL, 1, &needsReload), TRUE);
    EXPECT_EQ(gBattleStruct->gimmick.usableGimmick[0], GIMMICK_DYNAMAX);

    // Cycling backward wraps DYNAMAX -> TERA.
    EXPECT_EQ(CustomGimmickSelect_Cycle(0, NULL, -1, &needsReload), TRUE);
    EXPECT_EQ(gBattleStruct->gimmick.usableGimmick[0], GIMMICK_TERA);

    // Reject disallowed gimmicks and no-op re-selection.
    EXPECT_EQ(CustomGimmickSelect_SetSelected(0, GIMMICK_MEGA, NULL, &needsReload), FALSE);
    EXPECT_EQ(CustomGimmickSelect_SetSelected(0, GIMMICK_TERA, NULL, &needsReload), FALSE);
    EXPECT_EQ(CustomGimmickSelect_SetSelected(0, GIMMICK_NONE, NULL, &needsReload), FALSE);
    EXPECT_EQ(CustomGimmickSelect_SetSelected(0, GIMMICKS_COUNT, NULL, &needsReload), FALSE);

    EndSyntheticGimmickFixture();
}

TEST("CustomGimmickSelect supports 3 simultaneous candidates (Mega + Dynamax + Tera)")
{
    BeginSyntheticGimmickFixture();
    gBattleStruct->gimmick.usableGimmickMask[0] = (u8)((1u << GIMMICK_MEGA) | (1u << GIMMICK_DYNAMAX) | (1u << GIMMICK_TERA));
    gBattleStruct->gimmick.usableGimmick[0] = GIMMICK_MEGA;

    EXPECT_EQ(CustomGimmickSelect_GetCandidateCount(0), 3);
    EXPECT_EQ(CustomGimmickSelect_GetCandidateAt(0, 0), GIMMICK_MEGA);
    EXPECT_EQ(CustomGimmickSelect_GetCandidateAt(0, 1), GIMMICK_DYNAMAX);
    EXPECT_EQ(CustomGimmickSelect_GetCandidateAt(0, 2), GIMMICK_TERA);

    EXPECT_EQ(CustomGimmickSelect_Cycle(0, NULL, 1, NULL), TRUE);
    EXPECT_EQ(gBattleStruct->gimmick.usableGimmick[0], GIMMICK_DYNAMAX);
    EXPECT_EQ(CustomGimmickSelect_Cycle(0, NULL, 1, NULL), TRUE);
    EXPECT_EQ(gBattleStruct->gimmick.usableGimmick[0], GIMMICK_TERA);
    EXPECT_EQ(CustomGimmickSelect_Cycle(0, NULL, 1, NULL), TRUE);
    EXPECT_EQ(gBattleStruct->gimmick.usableGimmick[0], GIMMICK_MEGA);
    EXPECT_EQ(CustomGimmickSelect_Cycle(0, NULL, -1, NULL), TRUE);
    EXPECT_EQ(gBattleStruct->gimmick.usableGimmick[0], GIMMICK_TERA);

    EndSyntheticGimmickFixture();
}

TEST("CustomGimmickSelect leaves single-gimmick battlers unchanged")
{
    BeginSyntheticGimmickFixture();
    gBattleStruct->gimmick.usableGimmickMask[0] = (u8)(1u << GIMMICK_MEGA);
    gBattleStruct->gimmick.usableGimmick[0] = GIMMICK_MEGA;
    gBattleStruct->gimmick.playerSelect = TRUE;

    EXPECT_EQ(CustomGimmickSelect_GetCandidateCount(0), 1);
    EXPECT_EQ(CustomGimmickSelect_HasMultiple(0), FALSE);
    EXPECT_EQ(CustomGimmickSelect_Cycle(0, NULL, 1, NULL), FALSE);
    EXPECT_EQ(gBattleStruct->gimmick.usableGimmick[0], GIMMICK_MEGA);
    EXPECT_EQ(gBattleStruct->gimmick.playerSelect, TRUE);

    // Single-gimmick battlers must fall back to vanilla trigger sprite handling.
    EXPECT_EQ(CustomGimmickSelect_CreateTriggerSprites(0), FALSE);
    EXPECT_EQ(CustomGimmickSelect_AreTriggerSpritesActive(), FALSE);

    EndSyntheticGimmickFixture();
}

TEST("CustomGimmickSelect recalculates Z-Move viability and clears preview on switch")
{
    enum Move moves[MAX_MON_MOVES] = { MOVE_PHOTON_GEYSER, MOVE_PROTECT, MOVE_NONE, MOVE_NONE };
    bool32 needsReload = FALSE;

    BeginSyntheticGimmickFixture();
    // Signature Z-Move Light That Burns the Sky requires SPECIES_NECROZMA_ULTRA.
    gBattleMons[0].species = SPECIES_NECROZMA_ULTRA;
    gBattleMons[0].item = ITEM_ULTRANECROZIUM_Z;
    gBattleMons[0].moves[0] = MOVE_PHOTON_GEYSER;
    gBattleMons[0].pp[0] = 5;
    gBattleMons[0].moves[1] = MOVE_PROTECT;
    gBattleMons[0].pp[1] = 10;
    gMoveSelectionCursor[0] = 0;

    gBattleStruct->gimmick.usableGimmickMask[0] = (u8)((1u << GIMMICK_ULTRA_BURST) | (1u << GIMMICK_Z_MOVE));
    gBattleStruct->gimmick.usableGimmick[0] = GIMMICK_ULTRA_BURST;

    // Ensure player holds Z-Power Ring so IsViableZMove passes unlock check.
    bool32 hadZRing = CheckBagHasItem(ITEM_Z_POWER_RING, 1);
    if (!hadZRing)
        AddBagItem(ITEM_Z_POWER_RING, 1);

    // Switching onto Z-Move must recompute possibleZMoves and viable for slot 0.
    EXPECT_EQ(CustomGimmickSelect_SetSelected(0, GIMMICK_Z_MOVE, moves, &needsReload), TRUE);
    EXPECT_EQ(gBattleStruct->gimmick.usableGimmick[0], GIMMICK_Z_MOVE);
    EXPECT_EQ(needsReload, FALSE);
    EXPECT_NE(gBattleStruct->zmove.possibleZMoves[0] & 1u, 0u);
    EXPECT_EQ((bool32)gBattleStruct->zmove.viable, TRUE);

    // Leaving Z-Move while previewing must clear viewing/viable and signal reload.
    gBattleStruct->zmove.viewing = TRUE;
    EXPECT_EQ(CustomGimmickSelect_Cycle(0, moves, 1, &needsReload), TRUE);
    EXPECT_EQ(gBattleStruct->gimmick.usableGimmick[0], GIMMICK_ULTRA_BURST);
    EXPECT_EQ((bool32)gBattleStruct->zmove.viewing, FALSE);
    EXPECT_EQ((bool32)gBattleStruct->zmove.viable, FALSE);
    EXPECT_EQ(needsReload, TRUE);

    if (!hadZRing)
        RemoveBagItem(ITEM_Z_POWER_RING, 1);

    EndSyntheticGimmickFixture();
}

SINGLE_BATTLE_TEST("AssignUsableGimmicks records both Ultra Burst and Z-Move on Dusk Mane Necrozma")
{
    GIVEN {
        PLAYER(SPECIES_NECROZMA_DUSK_MANE) { Item(ITEM_ULTRANECROZIUM_Z); Moves(MOVE_PHOTON_GEYSER, MOVE_TACKLE); }
        OPPONENT(SPECIES_WOBBUFFET);
    } WHEN {
        // Do not activate either gimmick so AssignUsableGimmicks keeps both usable on Turn 2.
        TURN { MOVE(player, MOVE_TACKLE); }
    } SCENE {
        MESSAGE("Necrozma used Tackle!");
    } THEN {
        EXPECT_NE(gBattleStruct->gimmick.usableGimmickMask[0] & (1u << GIMMICK_ULTRA_BURST), 0u);
        EXPECT_NE(gBattleStruct->gimmick.usableGimmickMask[0] & (1u << GIMMICK_Z_MOVE), 0u);
        EXPECT_EQ(CustomGimmickSelect_GetCandidateCount(0), 2);
        EXPECT_EQ(gBattleStruct->gimmick.usableGimmick[0], GIMMICK_ULTRA_BURST);
    }
}

SINGLE_BATTLE_TEST("AssignUsableGimmicks records both Mega and Tera on Wish-Mega Rayquaza")
{
    GIVEN {
        PLAYER(SPECIES_RAYQUAZA) { Moves(MOVE_DRAGON_ASCENT, MOVE_TACKLE); TeraType(TYPE_DRAGON); }
        OPPONENT(SPECIES_WOBBUFFET);
    } WHEN {
        TURN { MOVE(player, MOVE_TACKLE); }
    } SCENE {
        MESSAGE("Rayquaza used Tackle!");
    } THEN {
        EXPECT_NE(gBattleStruct->gimmick.usableGimmickMask[0] & (1u << GIMMICK_MEGA), 0u);
        EXPECT_NE(gBattleStruct->gimmick.usableGimmickMask[0] & (1u << GIMMICK_TERA), 0u);
        EXPECT_EQ(CustomGimmickSelect_GetCandidateCount(0), 2);
    }
}

#endif // CUSTOM_GIMMICK_SELECT

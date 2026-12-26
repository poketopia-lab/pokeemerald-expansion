#include "global.h"
#include "config/battle.h"
#include "config/overworld.h"
#include "config/pokemon.h"
#include "custom/field_moves.h"
#include "event_data.h"
#include "field_move.h"
#include "item.h"
#include "overworld.h"
#include "pokemon.h"
#include "constants/flags.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "test/test.h"

static void ClearAllFieldMoveTestFlags(void)
{
    ClearBag();
    FlagClear(FLAG_BADGE01_GET);
    FlagClear(FLAG_BADGE02_GET);
    FlagClear(FLAG_BADGE03_GET);
    FlagClear(FLAG_BADGE04_GET);
    FlagClear(FLAG_BADGE05_GET);
    FlagClear(FLAG_BADGE06_GET);
    FlagClear(FLAG_BADGE07_GET);
    FlagClear(FLAG_BADGE08_GET);
    FlagClear(FLAG_RECEIVED_HM_CUT);
    FlagClear(FLAG_RECEIVED_HM_FLASH);
    FlagClear(FLAG_RECEIVED_HM_ROCK_SMASH);
    FlagClear(FLAG_RECEIVED_HM_STRENGTH);
    FlagClear(FLAG_RECEIVED_HM_SURF);
    FlagClear(FLAG_RECEIVED_HM_FLY);
    FlagClear(FLAG_RECEIVED_HM_DIVE);
    FlagClear(FLAG_RECEIVED_HM_WATERFALL);
    FlagClear(FLAG_SYS_USE_FLASH);
}

TEST("CustomFieldMoves identifies all 8 HMs and hides them in party menu")
{
    EXPECT_EQ(CustomFieldMove_IsHM(FIELD_MOVE_CUT), TRUE);
    EXPECT_EQ(CustomFieldMove_IsHM(FIELD_MOVE_FLASH), TRUE);
    EXPECT_EQ(CustomFieldMove_IsHM(FIELD_MOVE_ROCK_SMASH), TRUE);
    EXPECT_EQ(CustomFieldMove_IsHM(FIELD_MOVE_STRENGTH), TRUE);
    EXPECT_EQ(CustomFieldMove_IsHM(FIELD_MOVE_SURF), TRUE);
    EXPECT_EQ(CustomFieldMove_IsHM(FIELD_MOVE_FLY), TRUE);
    EXPECT_EQ(CustomFieldMove_IsHM(FIELD_MOVE_DIVE), TRUE);
    EXPECT_EQ(CustomFieldMove_IsHM(FIELD_MOVE_WATERFALL), TRUE);
    EXPECT_EQ(CustomFieldMove_IsHM(FIELD_MOVE_TELEPORT), FALSE);
    EXPECT_EQ(CustomFieldMove_IsHM(FIELD_MOVE_DIG), FALSE);

    EXPECT_EQ(CustomFieldMove_ShouldHideInPartyMenu(FIELD_MOVE_SURF), TRUE);
    EXPECT_EQ(CustomFieldMove_ShouldHideInPartyMenu(FIELD_MOVE_FLY), TRUE);
    EXPECT_EQ(CustomFieldMove_ShouldHideInPartyMenu(FIELD_MOVE_DIG), FALSE);
    EXPECT_EQ(CustomFieldMove_ShouldHideInPartyMenu(FIELD_MOVE_TELEPORT), FALSE);
}

TEST("CustomFieldMoves unlocks via Field Kit + capability flag only, ignoring Badges and HM items")
{
    ClearAllFieldMoveTestFlags();

    EXPECT_EQ(CUSTOM_FIELD_MOVE_UNLOCK_MODE, CUSTOM_FIELD_MOVE_UNLOCK_KIT_FLAG_ONLY);

    /* Owning the HM item alone must NOT unlock the field move */
    AddBagItem(ITEM_HM_CUT, 1);
    AddBagItem(ITEM_HM_SURF, 1);
    EXPECT_EQ(CustomFieldMove_IsUnlocked(FIELD_MOVE_CUT), FALSE);
    EXPECT_EQ(CustomFieldMove_IsUnlocked(FIELD_MOVE_SURF), FALSE);

    /* Field Kit alone without capability flag must NOT unlock */
    AddBagItem(ITEM_FIELD_KIT, 1);
    EXPECT_EQ(CustomFieldMove_IsUnlocked(FIELD_MOVE_CUT), FALSE);

    /* Capability flag alone without Field Kit must NOT unlock */
    RemoveBagItem(ITEM_FIELD_KIT, 1);
    FlagSet(FLAG_RECEIVED_HM_CUT);
    EXPECT_EQ(CustomFieldMove_IsUnlocked(FIELD_MOVE_CUT), FALSE);

    /* Field Kit + capability flag unlocks even with 0 badges */
    AddBagItem(ITEM_FIELD_KIT, 1);
    EXPECT_EQ(CustomFieldMove_IsUnlocked(FIELD_MOVE_CUT), TRUE);
    EXPECT_EQ(CustomFieldMove_IsUnlocked(FIELD_MOVE_SURF), FALSE);

    /* All 8 Gym Badges alone must NOT unlock any HM field move */
    ClearAllFieldMoveTestFlags();
    FlagSet(FLAG_BADGE01_GET);
    FlagSet(FLAG_BADGE02_GET);
    FlagSet(FLAG_BADGE03_GET);
    FlagSet(FLAG_BADGE04_GET);
    FlagSet(FLAG_BADGE05_GET);
    FlagSet(FLAG_BADGE06_GET);
    FlagSet(FLAG_BADGE07_GET);
    FlagSet(FLAG_BADGE08_GET);
    EXPECT_EQ(CustomFieldMove_GetBadgeCount(), 8u);
    EXPECT_EQ(CustomFieldMove_IsUnlocked(FIELD_MOVE_CUT), FALSE);
    EXPECT_EQ(CustomFieldMove_IsUnlocked(FIELD_MOVE_FLASH), FALSE);
    EXPECT_EQ(CustomFieldMove_IsUnlocked(FIELD_MOVE_SURF), FALSE);
    EXPECT_EQ(CustomFieldMove_IsUnlocked(FIELD_MOVE_FLY), FALSE);
    EXPECT_EQ(CustomFieldMove_IsUnlocked(FIELD_MOVE_WATERFALL), FALSE);
}

TEST("CustomFieldMoves auto-enables Flash in caves once unlocked via Field Kit")
{
    bool32 savedCave = gMapHeader.cave;

    ClearAllFieldMoveTestFlags();
    gMapHeader.cave = TRUE;

    /* Locked: cave stays dark */
    CustomFieldMove_TryAutoFlashOnMapLoad();
    EXPECT_EQ(FlagGet(FLAG_SYS_USE_FLASH), FALSE);

    /* Gym Badges alone must NOT auto-enable Flash in caves */
    FlagSet(FLAG_BADGE01_GET);
    FlagSet(FLAG_BADGE02_GET);
    FlagSet(FLAG_BADGE03_GET);
    FlagSet(FLAG_BADGE06_GET);
    CustomFieldMove_TryAutoFlashOnMapLoad();
    EXPECT_EQ(FlagGet(FLAG_SYS_USE_FLASH), FALSE);

    /* Unlocked via Field Kit + FLAG_RECEIVED_HM_FLASH (0 badges): cave lights up */
    ClearAllFieldMoveTestFlags();
    AddBagItem(ITEM_FIELD_KIT, 1);
    FlagSet(FLAG_RECEIVED_HM_FLASH);
    CustomFieldMove_TryAutoFlashOnMapLoad();
    EXPECT_EQ(FlagGet(FLAG_SYS_USE_FLASH), TRUE);

    /* Non-cave map: does not touch FLAG_SYS_USE_FLASH */
    ClearAllFieldMoveTestFlags();
    gMapHeader.cave = FALSE;
    AddBagItem(ITEM_FIELD_KIT, 1);
    FlagSet(FLAG_RECEIVED_HM_FLASH);
    CustomFieldMove_TryAutoFlashOnMapLoad();
    EXPECT_EQ(FlagGet(FLAG_SYS_USE_FLASH), FALSE);

    gMapHeader.cave = savedCave;
}

TEST("CustomFieldMoves lifts HM forget and catch-swap restrictions")
{
    EXPECT_EQ(P_CAN_FORGET_HIDDEN_MOVE, TRUE);
    EXPECT_EQ(B_CATCH_SWAP_CHECK_HMS, FALSE);
    EXPECT_EQ(CannotForgetMove(MOVE_CUT), FALSE);
    EXPECT_EQ(CannotForgetMove(MOVE_SURF), FALSE);
    EXPECT_EQ(CannotForgetMove(MOVE_FLY), FALSE);
}

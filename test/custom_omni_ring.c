#include "global.h"
#include "battle.h"
#include "battle_dynamax.h"
#include "battle_gimmick.h"
#include "battle_terastal.h"
#include "config/battle.h"
#include "graphics.h"
#include "item.h"
#include "item_icon.h"
#include "constants/characters.h"
#include "constants/items.h"
#include "custom/colosseum.h"
#include "custom/omni_ring.h"
#include "test/test.h"

#if CUSTOM_OMNI_RING

/* Shared across sequential custom unit tests to avoid duplicate 1.3 KiB EWRAM BattleStructs in pokeemerald-test.elf. */
EWRAM_DATA struct BattleStruct gCustomTestBattleStruct = {0};

TEST("CustomOmniRing unlocks all 5 battle gimmicks and guards invalid inputs")
{
    // Start with clean Key Items pocket.
    RemoveBagItem(ITEM_OMNI_RING, 1);
    RemoveBagItem(ITEM_MEGA_RING, 1);
    RemoveBagItem(ITEM_Z_POWER_RING, 1);
    RemoveBagItem(ITEM_DYNAMAX_BAND, 1);
    RemoveBagItem(ITEM_TERA_ORB, 1);

    EXPECT_EQ(CustomOmniRing_HasRing(), FALSE);
    EXPECT_EQ(CustomOmniRing_IsGimmickUnlocked(GIMMICK_MEGA), FALSE);
    EXPECT_EQ(CustomOmniRing_IsGimmickUnlocked(GIMMICK_ULTRA_BURST), FALSE);
    EXPECT_EQ(CustomOmniRing_IsGimmickUnlocked(GIMMICK_Z_MOVE), FALSE);
    EXPECT_EQ(CustomOmniRing_IsGimmickUnlocked(GIMMICK_DYNAMAX), FALSE);
    EXPECT_EQ(CustomOmniRing_IsGimmickUnlocked(GIMMICK_TERA), FALSE);
    EXPECT_EQ(HasPlayerUnlockedGimmick(GIMMICK_MEGA), FALSE);
    EXPECT_EQ(HasPlayerUnlockedGimmick(GIMMICK_ULTRA_BURST), FALSE);
    EXPECT_EQ(HasPlayerUnlockedGimmick(GIMMICK_Z_MOVE), FALSE);
    EXPECT_EQ(HasPlayerUnlockedGimmick(GIMMICK_DYNAMAX), FALSE);
    EXPECT_EQ(HasPlayerUnlockedGimmick(GIMMICK_TERA), FALSE);

    // Grant Omni Ring and confirm all 5 gimmicks unlock in one Key Item.
    EXPECT(AddBagItem(ITEM_OMNI_RING, 1));
    EXPECT_EQ(CustomOmniRing_HasRing(), TRUE);
    EXPECT_EQ(CustomOmniRing_IsGimmickUnlocked(GIMMICK_MEGA), TRUE);
    EXPECT_EQ(CustomOmniRing_IsGimmickUnlocked(GIMMICK_ULTRA_BURST), TRUE);
    EXPECT_EQ(CustomOmniRing_IsGimmickUnlocked(GIMMICK_Z_MOVE), TRUE);
    EXPECT_EQ(CustomOmniRing_IsGimmickUnlocked(GIMMICK_DYNAMAX), TRUE);
    EXPECT_EQ(CustomOmniRing_IsGimmickUnlocked(GIMMICK_TERA), TRUE);
    EXPECT_EQ(HasPlayerUnlockedGimmick(GIMMICK_MEGA), TRUE);
    EXPECT_EQ(HasPlayerUnlockedGimmick(GIMMICK_ULTRA_BURST), TRUE);
    EXPECT_EQ(HasPlayerUnlockedGimmick(GIMMICK_Z_MOVE), TRUE);
    EXPECT_EQ(HasPlayerUnlockedGimmick(GIMMICK_DYNAMAX), TRUE);
    EXPECT_EQ(HasPlayerUnlockedGimmick(GIMMICK_TERA), TRUE);

    // Reject GIMMICK_NONE and out-of-range enum values.
    EXPECT_EQ(CustomOmniRing_IsGimmickUnlocked(GIMMICK_NONE), FALSE);
    EXPECT_EQ(CustomOmniRing_IsGimmickUnlocked(GIMMICKS_COUNT), FALSE);
    EXPECT_EQ(CustomOmniRing_IsGimmickUnlocked((enum Gimmick)99), FALSE);

    RemoveBagItem(ITEM_OMNI_RING, 1);
}

TEST("CustomOmniRing keeps item metadata valid in Key Items pocket")
{
    EXPECT_EQ(GetItemPocket(ITEM_OMNI_RING), POCKET_KEY_ITEMS);
    EXPECT_EQ(GetItemImportance(ITEM_OMNI_RING), 1);
    EXPECT_EQ(GetItemIconPic(ITEM_OMNI_RING), gItemIcon_OmniRing);
    EXPECT_EQ(GetItemIconPalette(ITEM_OMNI_RING), gItemIconPalette_OmniRing);
    EXPECT(GetItemName(ITEM_OMNI_RING)[0] != EOS);
}

TEST("CustomOmniRing pairs with always-charged Tera and once-per-battle Dynamax/Tera")
{
    struct BattleStruct *savedBattleStruct = gBattleStruct;
    u32 savedBattleTypeFlags = gBattleTypeFlags;
    u8 savedBattlersCount = gBattlersCount;
    u8 savedPositions[MAX_BATTLERS_COUNT];

    memcpy(savedPositions, gBattlerPositions, sizeof(gBattlerPositions));

    // Confirm config overrides are active.
    EXPECT_EQ(B_TERA_ORB_ALWAYS_CHARGED, TRUE);
    EXPECT_EQ(CUSTOM_DYNAMAX_ALWAYS_ENABLED, TRUE);
    EXPECT_EQ(IsTeraOrbCharged(), TRUE);

    // Simulate battle 1: both Tera and Dynamax start available.
    memset(&gCustomTestBattleStruct, 0, sizeof(gCustomTestBattleStruct));
    gBattleStruct = &gCustomTestBattleStruct;
    gBattleTypeFlags = BATTLE_TYPE_TRAINER;
    gBattlersCount = 2;
    gBattlerPositions[0] = B_POSITION_PLAYER_LEFT;
    gBattlerPositions[1] = B_POSITION_OPPONENT_LEFT;

    EXPECT_EQ(HasTrainerUsedGimmick(0, GIMMICK_TERA), FALSE);
    EXPECT_EQ(HasTrainerUsedGimmick(0, GIMMICK_DYNAMAX), FALSE);

    // Consuming each gimmick locks it for the rest of battle 1 while keeping Tera Orb charged.
    SetGimmickAsActivated(0, GIMMICK_TERA);
    EXPECT_EQ(HasTrainerUsedGimmick(0, GIMMICK_TERA), TRUE);
    EXPECT_EQ(IsTeraOrbCharged(), TRUE);

    SetGimmickAsActivated(0, GIMMICK_DYNAMAX);
    EXPECT_EQ(HasTrainerUsedGimmick(0, GIMMICK_DYNAMAX), TRUE);

    // Simulate battle 2 (fresh BattleStruct): both gimmicks are usable once again without healing.
    memset(&gCustomTestBattleStruct, 0, sizeof(gCustomTestBattleStruct));
    EXPECT_EQ(HasTrainerUsedGimmick(0, GIMMICK_TERA), FALSE);
    EXPECT_EQ(HasTrainerUsedGimmick(0, GIMMICK_DYNAMAX), FALSE);
    EXPECT_EQ(IsTeraOrbCharged(), TRUE);

    gBattleStruct = savedBattleStruct;
    gBattleTypeFlags = savedBattleTypeFlags;
    gBattlersCount = savedBattlersCount;
    memcpy(gBattlerPositions, savedPositions, sizeof(gBattlerPositions));
}

#if CUSTOM_COLOSSEUM
TEST("CustomOmniRing respects Colosseum facility gimmick rules when active")
{
    EXPECT(AddBagItem(ITEM_OMNI_RING, 1));
    CustomColosseum_SetSandboxUnlocked(TRUE);

    // Sunset Colosseum (no gimmicks, own-party) must still block all gimmicks even with Omni Ring in bag.
    CustomColosseum_BuildRentalTeam(0, CUSTOM_COLOSSEUM_GIMMICKS_NONE, gParties[B_TRAINER_PLAYER]);
    CalculatePlayerPartyCount();
    EXPECT_EQ(CustomColosseum_StartRun(CUSTOM_COLOSSEUM_SUNSET, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, NULL), CUSTOM_COLOSSEUM_OK);
    CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    CustomColosseum_BeginBattleContext();
    EXPECT_EQ(HasPlayerUnlockedGimmick(GIMMICK_TERA), FALSE);
    EXPECT_EQ(HasPlayerUnlockedGimmick(GIMMICK_MEGA), FALSE);
    EXPECT_EQ(HasPlayerUnlockedGimmick(GIMMICK_DYNAMAX), FALSE);
    EXPECT_EQ(HasPlayerUnlockedGimmick(GIMMICK_Z_MOVE), FALSE);
    CustomColosseum_EndBattleContext();

    // Outside Colosseum, Omni Ring unlocks all 5 gimmicks again.
    EXPECT_EQ(HasPlayerUnlockedGimmick(GIMMICK_MEGA), TRUE);
    EXPECT_EQ(HasPlayerUnlockedGimmick(GIMMICK_DYNAMAX), TRUE);
    EXPECT_EQ(HasPlayerUnlockedGimmick(GIMMICK_TERA), TRUE);

    RemoveBagItem(ITEM_OMNI_RING, 1);
}
#endif // CUSTOM_COLOSSEUM

#endif // CUSTOM_OMNI_RING

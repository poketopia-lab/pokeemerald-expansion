#include "global.h"
#include "battle.h"
#include "event_data.h"
#include "item.h"
#include "money.h"
#include "pokemon.h"
#include "pokemon_storage_system.h"
#include "constants/items.h"
#include "constants/species.h"
#include "custom/battle_teams.h"
#include "custom/colosseum.h"
#include "custom/debug.h"
#include "custom/economy.h"
#include "custom/owned_items.h"
#include "custom/poketopia_home.h"
#include "custom/quest.h"
#include "custom/save_data.h"
#include "test/test.h"

#if CUSTOM_COLOSSEUM && CUSTOM_POKETOPIA_HOME && CUSTOM_MGBA_EXT

static void ResetDebugTestEnv(void)
{
    CustomColosseum_AbortRun();
    CustomSave_InitDefaults();
    SetBagItemsPointers();
    ZeroPlayerPartyMons();
    ClearBag();
    SetMoney(&gSaveBlock1Ptr->money, 0);
    memset(gPokemonStoragePtr, 0, sizeof(*gPokemonStoragePtr));
}

TEST("CustomDebug ResetItemsAndPacks clears packs, owned items, and non-key bag while keeping quests, cups, passes, key items, and Mail")
{
    u32 expectedPassBits = CUSTOM_COLOSSEUM_UNLOCK_RENTAL_3 | CUSTOM_COLOSSEUM_UNLOCK_PASS_CASTLE;
    u32 beforeMoney = 45000u;
    u16 beforeBp;
    u32 beforeLifetimeBp;

    ResetDebugTestEnv();
    SetMoney(&gSaveBlock1Ptr->money, beforeMoney);
    CustomColosseum_AddBp(250u);
    gSaveBlock3Ptr->custom.colosseum.unlockFlags |= expectedPassBits;
    gSaveBlock3Ptr->custom.colosseum.cups[CUSTOM_COLOSSEUM_GATE].singlesClearRank = 2;
    gSaveBlock3Ptr->custom.quest.completedBits[0] = 0x05u;
    gSaveBlock3Ptr->custom.quest.totalCompleted = 2u;

    // Purchase an individual battle item and also seed a legacy pack bit to verify reset clears both.
    EXPECT_EQ(CustomColosseum_PurchaseBattleItem(ITEM_STICKY_BARB), CUSTOM_COLOSSEUM_OK);
    gSaveBlock3Ptr->custom.colosseum.unlockFlags |= CUSTOM_COLOSSEUM_UNLOCK_PACK_ITEM_1;
    EXPECT_GT(CustomSave_CountOwnedItems(), 0u);
    EXPECT_NE(gSaveBlock3Ptr->custom.colosseum.unlockFlags & CUSTOM_COLOSSEUM_UNLOCK_ALL_PACKS_MASK, 0u);

    // Populate vanilla bag pockets with Key Item, Mail, and non-Key items.
    AddBagItem(ITEM_OMNI_RING, 1);
    AddBagItem(ITEM_ORANGE_MAIL, 1);
    AddBagItem(ITEM_POTION, 5);
    AddBagItem(ITEM_ULTRA_BALL, 3);
    AddBagItem(ITEM_SITRUS_BERRY, 2);

    beforeBp = CustomColosseum_GetBp();
    beforeLifetimeBp = CustomColosseum_GetLifetimeBp();

    CustomDebug_ScriptResetItemsAndPacks();

    // Pack bits (4..15) and owned items are cleared; backfill sync must not re-grant packs.
    EXPECT_EQ(gSaveBlock3Ptr->custom.colosseum.unlockFlags & CUSTOM_COLOSSEUM_UNLOCK_ALL_PACKS_MASK, 0u);
    EXPECT_EQ(CustomSave_CountOwnedItems(), 0u);
    CustomColosseum_SyncUnlockedItemPacks();
    EXPECT_EQ(CustomSave_CountOwnedItems(), 0u);

    // Rental/pass unlocks (bits 0..3), cups, quests, Money, BP, Key Items, and Mail stay intact.
    EXPECT_EQ(gSaveBlock3Ptr->custom.colosseum.unlockFlags & expectedPassBits, expectedPassBits);
    EXPECT_EQ(gSaveBlock3Ptr->custom.colosseum.cups[CUSTOM_COLOSSEUM_GATE].singlesClearRank, 2);
    EXPECT_EQ(gSaveBlock3Ptr->custom.quest.completedBits[0], 0x05u);
    EXPECT_EQ(CustomEconomy_GetMoney(), beforeMoney);
    EXPECT_EQ(CustomColosseum_GetBp(), beforeBp);
    EXPECT_EQ(CustomColosseum_GetLifetimeBp(), beforeLifetimeBp);
    EXPECT_EQ(CheckBagHasItem(ITEM_OMNI_RING, 1), TRUE);
    EXPECT_EQ(CheckBagHasItem(ITEM_ORANGE_MAIL, 1), TRUE);
    EXPECT_EQ(CheckBagHasItem(ITEM_POTION, 1), FALSE);
    EXPECT_EQ(CheckBagHasItem(ITEM_ULTRA_BALL, 1), FALSE);
    EXPECT_EQ(CheckBagHasItem(ITEM_SITRUS_BERRY, 1), FALSE);

    // Mode OFF must still clear stored ownedItemFlags when explicitly reset.
    CustomOwnedItems_GrantItem(ITEM_LEFTOVERS);
    CustomSave_SetOwnedItemsMode(CUSTOM_OWNED_ITEMS_MODE_OFF);
    EXPECT_EQ(CustomSave_CountOwnedItems(), 1u);
    CustomDebug_ScriptResetItemsAndPacks();
    EXPECT_EQ(CustomSave_CountOwnedItems(), 0u);
}

TEST("CustomDebug ClearPartyHeldItems strips non-Mail held items while preserving party and Mail")
{
    u16 leftovers = ITEM_LEFTOVERS;
    u16 mail = ITEM_ORANGE_MAIL;
    u16 scarf = ITEM_CHOICE_SCARF;

    ResetDebugTestEnv();
    CreateMon(&gParties[B_TRAINER_PLAYER][0], SPECIES_PIKACHU, 50, 0, OTID_STRUCT_PLAYER_ID);
    CreateMon(&gParties[B_TRAINER_PLAYER][1], SPECIES_CHARIZARD, 50, 0, OTID_STRUCT_PLAYER_ID);
    CreateMon(&gParties[B_TRAINER_PLAYER][2], SPECIES_GENGAR, 50, 0, OTID_STRUCT_PLAYER_ID);
    SetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_HELD_ITEM, &leftovers);
    SetMonData(&gParties[B_TRAINER_PLAYER][1], MON_DATA_HELD_ITEM, &mail);
    SetMonData(&gParties[B_TRAINER_PLAYER][2], MON_DATA_HELD_ITEM, &scarf);
    CalculatePlayerPartyCount();

    CustomDebug_ScriptClearPartyHeldItems();

    EXPECT_EQ(CalculatePlayerPartyCount(), 3);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_SPECIES), SPECIES_PIKACHU);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_HELD_ITEM), ITEM_NONE);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][1], MON_DATA_HELD_ITEM), ITEM_ORANGE_MAIL);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][2], MON_DATA_HELD_ITEM), ITEM_NONE);
}

TEST("CustomDebug SoftResetKeepQuest restores starter state while keeping quests, cups, passes, lifetimeBp, and PC storage")
{
    struct Pokemon boxMon;
    struct CustomBattleTeamSlot teamSlot;
    u16 sash = ITEM_FOCUS_SASH;
    u32 beforeLifetimeBp;
    u8 beforeQuestBits0;

    ResetDebugTestEnv();
    SetMoney(&gSaveBlock1Ptr->money, 99999u);
    CustomColosseum_AddBp(300u);
    gSaveBlock3Ptr->custom.colosseum.unlockFlags |= CUSTOM_COLOSSEUM_UNLOCK_PASS_CASTLE;
    gSaveBlock3Ptr->custom.colosseum.cups[CUSTOM_COLOSSEUM_GATE].singlesClearRank = 2;
    gSaveBlock3Ptr->custom.quest.completedBits[0] = 0x0Fu;
    gSaveBlock3Ptr->custom.quest.totalCompleted = 4u;

    // Purchase an individual battle item, grant an extra owned item, and register a PC Box Pokemon with heldItemOverride.
    EXPECT_EQ(CustomColosseum_PurchaseBattleItem(ITEM_STICKY_BARB), CUSTOM_COLOSSEUM_OK);
    CustomOwnedItems_GrantItem(ITEM_LEFTOVERS);
    CreateMon(&boxMon, SPECIES_PIKACHU, 50, 0, OTID_STRUCT_PLAYER_ID);
    gPokemonStoragePtr->boxes[0][0] = boxMon.box;
    EXPECT_EQ(CustomBattleTeams_TryRegister(0, 0, 0, 0), TRUE);
    EXPECT_EQ(CustomBattleTeams_TrySetHeldItemOverride(0, 0, ITEM_LEFTOVERS), TRUE);

    // Put a single temporary party Pokemon and omit Omni Ring to verify restoration.
    CreateMon(&gParties[B_TRAINER_PLAYER][0], SPECIES_MAGIKARP, 5, 0, OTID_STRUCT_PLAYER_ID);
    SetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_HELD_ITEM, &sash);
    CalculatePlayerPartyCount();
    beforeLifetimeBp = CustomColosseum_GetLifetimeBp();
    beforeQuestBits0 = gSaveBlock3Ptr->custom.quest.completedBits[0];
    EXPECT_EQ(beforeQuestBits0 & 0x0Fu, 0x0Fu);

    CustomDebug_ScriptSoftResetKeepQuest();

    // Packs, owned items, and Battle Team heldItemOverrides are cleared without backfill.
    EXPECT_EQ(gSaveBlock3Ptr->custom.colosseum.unlockFlags & CUSTOM_COLOSSEUM_UNLOCK_ALL_PACKS_MASK, 0u);
    EXPECT_EQ(CustomSave_CountOwnedItems(), 0u);
    CustomColosseum_SyncUnlockedItemPacks();
    EXPECT_EQ(CustomSave_CountOwnedItems(), 0u);

    // Currencies, Omni Ring, and 6 Kanto starters are restored cleanly.
    EXPECT_EQ(CustomEconomy_GetMoney(), CUSTOM_HOME_STARTING_MONEY);
    EXPECT_EQ(CustomColosseum_GetBp(), CUSTOM_HOME_STARTING_BP);
    EXPECT_EQ(CustomColosseum_GetLifetimeBp(), beforeLifetimeBp);
    EXPECT_EQ(CheckBagHasItem(ITEM_OMNI_RING, 1), TRUE);
    EXPECT_EQ(CalculatePlayerPartyCount(), CUSTOM_HOME_STARTER_COUNT);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_SPECIES), SPECIES_RAICHU);

    // Battle Team preserves Box registration while clearing heldItemOverride; PC Storage & quests stay intact.
    EXPECT_EQ(CustomBattleTeams_TryGetMember(0, 0, &teamSlot), TRUE);
    EXPECT_EQ(teamSlot.boxId, 0);
    EXPECT_EQ(teamSlot.boxPosition, 0);
    EXPECT_EQ(teamSlot.heldItemOverride, ITEM_NONE);
    EXPECT_EQ(GetBoxMonData(&gPokemonStoragePtr->boxes[0][0], MON_DATA_SPECIES), SPECIES_PIKACHU);
    EXPECT_EQ(gSaveBlock3Ptr->custom.colosseum.unlockFlags & CUSTOM_COLOSSEUM_UNLOCK_PASS_CASTLE, CUSTOM_COLOSSEUM_UNLOCK_PASS_CASTLE);
    EXPECT_EQ(gSaveBlock3Ptr->custom.colosseum.cups[CUSTOM_COLOSSEUM_GATE].singlesClearRank, 2);
    EXPECT_EQ(gSaveBlock3Ptr->custom.quest.completedBits[0], beforeQuestBits0);
}

TEST("CustomDebug ToggleSandboxUnlock and ToggleItemPackFree flip flags and report VAR_RESULT")
{
    ResetDebugTestEnv();

    EXPECT_EQ(CustomColosseum_IsSandboxUnlocked(), FALSE);
    CustomDebug_ScriptToggleSandboxUnlock();
    EXPECT_EQ(gSpecialVar_Result, TRUE);
    EXPECT_EQ(CustomColosseum_IsSandboxUnlocked(), TRUE);
    CustomDebug_ScriptToggleSandboxUnlock();
    EXPECT_EQ(gSpecialVar_Result, FALSE);
    EXPECT_EQ(CustomColosseum_IsSandboxUnlocked(), FALSE);

    EXPECT_EQ(CustomEconomy_GetCategoryFreeFlag(CUSTOM_ECON_CAT_ITEM_PACK), FALSE);
    CustomDebug_ScriptToggleItemPackFree();
    EXPECT_EQ(gSpecialVar_Result, TRUE);
    EXPECT_EQ(CustomEconomy_GetCategoryFreeFlag(CUSTOM_ECON_CAT_ITEM_PACK), TRUE);
    CustomDebug_ScriptToggleItemPackFree();
    EXPECT_EQ(gSpecialVar_Result, FALSE);
    EXPECT_EQ(CustomEconomy_GetCategoryFreeFlag(CUSTOM_ECON_CAT_ITEM_PACK), FALSE);
}

#endif // CUSTOM_COLOSSEUM && CUSTOM_POKETOPIA_HOME && CUSTOM_MGBA_EXT

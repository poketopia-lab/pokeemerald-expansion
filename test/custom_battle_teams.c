#include "global.h"
#include "custom/battle_rules.h"
#include "custom/battle_teams.h"
#include "custom/owned_items.h"
#include "item.h"
#include "pokemon.h"
#include "pokemon_storage_system.h"
#include "test/test.h"

static void PutTestBoxMon(u8 boxId, u8 boxPos, enum Species species, u8 level, enum Item heldItem)
{
    struct Pokemon mon;

    CreateMon(&mon, species, level, 0, OTID_STRUCT_PLAYER_ID);
    SetMonData(&mon, MON_DATA_HELD_ITEM, &heldItem);
    gPokemonStoragePtr->boxes[boxId][boxPos] = mon.box;
}

TEST("CustomBattleTeams register, swap, clear, masks, and stale-box pruning work across 6 teams")
{
    struct CustomBattleTeamSlot slot;
    u8 masks[IN_BOX_COUNT];

    CustomSave_InitDefaults();
    ResetPokemonStorageSystem();

    EXPECT_EQ(CustomBattleTeams_GetRegisteredCount(0), 0);
    EXPECT_EQ(CustomBattleTeams_GetFirstInvalidPosition(0), 0);
    EXPECT_EQ(CustomBattleTeams_CanRegisterBoxSlot(0, 0), FALSE);
    EXPECT_EQ(CustomBattleTeams_TryRegister(0, 0, 0, 0), FALSE);

    // Populate Box 0 slots 0, 1, 2 and Box 2 slot 5.
    PutTestBoxMon(0, 0, SPECIES_PIKACHU, 25, ITEM_LIGHT_BALL);
    PutTestBoxMon(0, 1, SPECIES_GARCHOMP, 70, ITEM_LEFTOVERS);
    PutTestBoxMon(0, 2, SPECIES_ROTOM_WASH, 50, ITEM_SITRUS_BERRY);
    PutTestBoxMon(2, 5, SPECIES_FLUTTER_MANE, 80, ITEM_BOOSTER_ENERGY);

    EXPECT_EQ(CustomBattleTeams_CanRegisterBoxSlot(0, 0), TRUE);
    EXPECT_EQ(CustomBattleTeams_TryRegister(0, 0, 0, 0), TRUE);
    EXPECT_EQ(CustomBattleTeams_TryRegister(0, 1, 0, 1), TRUE);
    EXPECT_EQ(CustomBattleTeams_TryRegister(0, 2, 0, 2), TRUE);
    // Reject registering the same box slot twice inside the same team.
    EXPECT_EQ(CustomBattleTeams_TryRegister(0, 3, 0, 0), FALSE);
    // Allow registering the same box slot in another team (team 5 = 6th team).
    EXPECT_EQ(CustomBattleTeams_TryRegister(5, 0, 0, 0), TRUE);
    EXPECT_EQ(CustomBattleTeams_TryRegister(5, 1, 2, 5), TRUE);

    EXPECT_EQ(CustomBattleTeams_GetRegisteredCount(0), 3);
    EXPECT_EQ(CustomBattleTeams_GetRegisteredCount(5), 2);
    EXPECT_EQ(CustomBattleTeams_GetFirstInvalidPosition(0), 3);
    EXPECT_EQ(CustomBattleTeams_GetLastViewedTeam(), 5);
    EXPECT_EQ(CustomBattleTeams_IsBoxSlotRegistered(0, 0), TRUE);
    EXPECT_EQ(CustomBattleTeams_GetBoxSlotTeamMask(0, 0), (1u << 0) | (1u << 5));
    EXPECT_EQ(CustomBattleTeams_GetBoxSlotTeamMask(0, 1), (1u << 0));
    EXPECT_EQ(CustomBattleTeams_GetBoxSlotTeamMask(2, 5), (1u << 5));

    CustomBattleTeams_BuildBoxSlotTeamMasks(0, masks);
    EXPECT_EQ(masks[0], (1u << 0) | (1u << 5));
    EXPECT_EQ(masks[1], (1u << 0));
    EXPECT_EQ(masks[2], (1u << 0));
    EXPECT_EQ(masks[3], 0);

    // Swap slots 0 and 2 in team 0.
    CustomBattleTeams_SwapSlots(0, 0, 2);
    EXPECT_EQ(CustomBattleTeams_TryGetMember(0, 0, &slot), TRUE);
    EXPECT_EQ(slot.boxId, 0);
    EXPECT_EQ(slot.boxPosition, 2);
    EXPECT_EQ(CustomBattleTeams_FindSourcePosition(0, 0, 0), 2);

    // Deleting the Box mon at (0, 2) must auto-prune the stale slot on read.
    ZeroBoxMonAt(0, 2);
    EXPECT_EQ(CustomBattleTeams_TryGetMember(0, 0, &slot), FALSE);
    EXPECT_EQ(CustomBattleTeams_GetRegisteredCount(0), 2);
    EXPECT_EQ(CustomBattleTeams_GetFirstInvalidPosition(0), 0);

    // ClearTeam empties all members of team 0 without touching team 5.
    CustomBattleTeams_ClearTeam(0);
    EXPECT_EQ(CustomBattleTeams_GetRegisteredCount(0), 0);
    EXPECT_EQ(CustomBattleTeams_GetRegisteredCount(5), 2);
}

TEST("CustomBattleTeams heldItemOverride works across teams with infinite items without mutating Box")
{
    struct Pokemon team0Party[6];
    struct Pokemon team1Party[6];
    struct CustomBattleTeamSlot slot;

    CustomSave_InitDefaults();
    ResetPokemonStorageSystem();
    ClearBag();

    // Box mon holds ITEM_LEFTOVERS; unlock Choice Specs and Booster Energy in ownedItemFlags.
    PutTestBoxMon(0, 0, SPECIES_FLUTTER_MANE, 35, ITEM_LEFTOVERS);
    CustomOwnedItems_GrantItem(ITEM_CHOICE_SPECS);
    CustomOwnedItems_GrantItem(ITEM_BOOSTER_ENERGY);

    EXPECT_EQ(CustomBattleTeams_TryRegister(0, 0, 0, 0), TRUE);
    EXPECT_EQ(CustomBattleTeams_TryRegister(1, 0, 0, 0), TRUE);

    // Reject unowned managed item override.
    EXPECT_EQ(CustomBattleTeams_TrySetHeldItemOverride(0, 0, ITEM_FOCUS_SASH), FALSE);
    // Reject Key Item / Mail override.
    EXPECT_EQ(CustomBattleTeams_TrySetHeldItemOverride(0, 0, ITEM_MACH_BIKE), FALSE);
    EXPECT_EQ(CustomBattleTeams_TrySetHeldItemOverride(0, 0, ITEM_ORANGE_MAIL), FALSE);

    // Assign different owned overrides for the same Box Pokemon in Team 0 vs Team 1.
    EXPECT_EQ(CustomBattleTeams_TrySetHeldItemOverride(0, 0, ITEM_CHOICE_SPECS), TRUE);
    EXPECT_EQ(CustomBattleTeams_TrySetHeldItemOverride(1, 0, ITEM_BOOSTER_ENERGY), TRUE);

    EXPECT_EQ(CustomBattleTeams_TryGetMember(0, 0, &slot), TRUE);
    EXPECT_EQ(slot.heldItemOverride, ITEM_CHOICE_SPECS);
    EXPECT_EQ(CustomBattleTeams_TryGetMember(1, 0, &slot), TRUE);
    EXPECT_EQ(slot.heldItemOverride, ITEM_BOOSTER_ENERGY);

    // Materialize both teams and confirm each gets its override while BoxPokemon keeps Leftovers.
    EXPECT_EQ(CustomBattleTeams_BuildParty(0, team0Party, 6, NULL), 1);
    EXPECT_EQ(CustomBattleTeams_BuildParty(1, team1Party, 6, NULL), 1);
    EXPECT_EQ(GetMonData(&team0Party[0], MON_DATA_HELD_ITEM), ITEM_CHOICE_SPECS);
    EXPECT_EQ(GetMonData(&team1Party[0], MON_DATA_HELD_ITEM), ITEM_BOOSTER_ENERGY);
    EXPECT_EQ(GetBoxMonData(&gPokemonStoragePtr->boxes[0][0], MON_DATA_HELD_ITEM), ITEM_LEFTOVERS);
    EXPECT_EQ(CountTotalItemQuantityInBag(ITEM_CHOICE_SPECS), 0);
    EXPECT_EQ(CountTotalItemQuantityInBag(ITEM_BOOSTER_ENERGY), 0);

    // Clearing override falls back to BoxPokemon's held item.
    EXPECT_EQ(CustomBattleTeams_TrySetHeldItemOverride(0, 0, ITEM_NONE), TRUE);
    EXPECT_EQ(CustomBattleTeams_BuildParty(0, team0Party, 6, NULL), 1);
    EXPECT_EQ(GetMonData(&team0Party[0], MON_DATA_HELD_ITEM), ITEM_LEFTOVERS);
}

TEST("CustomBattleTeams ValidateAndBuildEntryParty enforces Item/Species/Size clauses and Lv50 normalization")
{
    struct Pokemon entryParty[6];
    struct CustomBattleRuleResult res;
    struct CustomBattleRules rules = {
        .allowDuplicateHeldItems = FALSE,
        .allowDuplicateSpecies = FALSE,
        .allowEggs = FALSE,
        .minPartySize = 3,
        .maxPartySize = 6,
        .normalizeLevel = 50,
    };
    u8 builtCount = 0;

    CustomSave_InitDefaults();
    ResetPokemonStorageSystem();
    ClearBag();

    CustomOwnedItems_GrantItem(ITEM_LEFTOVERS);
    CustomOwnedItems_GrantItem(ITEM_CHOICE_SCARF);
    CustomOwnedItems_GrantItem(ITEM_SITRUS_BERRY);

    PutTestBoxMon(0, 0, SPECIES_ROTOM_WASH, 20, ITEM_LEFTOVERS);
    PutTestBoxMon(0, 1, SPECIES_GARCHOMP, 88, ITEM_CHOICE_SCARF);
    PutTestBoxMon(0, 2, SPECIES_ROTOM_HEAT, 65, ITEM_SITRUS_BERRY);
    PutTestBoxMon(0, 3, SPECIES_FLUTTER_MANE, 100, ITEM_LEFTOVERS);

    // Only 2 members registered -> fails minPartySize = 3.
    EXPECT_EQ(CustomBattleTeams_TryRegister(0, 0, 0, 0), TRUE);
    EXPECT_EQ(CustomBattleTeams_TryRegister(0, 1, 0, 1), TRUE);
    EXPECT_EQ(CustomBattleTeams_ValidateAndBuildEntryParty(0, &rules, entryParty, 6, &builtCount, &res), FALSE);
    EXPECT_EQ(builtCount, 2);
    EXPECT_EQ(res.violation, CUSTOM_RULE_ERR_TOO_FEW_MONS);

    // Add Rotom-Heat (same National Dex #479 as Rotom-Wash) -> fails Species Clause!
    EXPECT_EQ(CustomBattleTeams_TryRegister(0, 2, 0, 2), TRUE);
    EXPECT_EQ(CustomBattleTeams_ValidateAndBuildEntryParty(0, &rules, entryParty, 6, &builtCount, &res), FALSE);
    EXPECT_EQ(res.violation, CUSTOM_RULE_ERR_DUPLICATE_SPECIES);
    EXPECT_EQ(res.slotA, 0);
    EXPECT_EQ(res.slotB, 2);

    // Replace slot 2 with Flutter Mane holding Leftovers (duplicate with Rotom-Wash) -> fails Item Clause!
    EXPECT_EQ(CustomBattleTeams_TryRegister(0, 2, 0, 3), TRUE);
    EXPECT_EQ(CustomBattleTeams_ValidateAndBuildEntryParty(0, &rules, entryParty, 6, &builtCount, &res), FALSE);
    EXPECT_EQ(res.violation, CUSTOM_RULE_ERR_DUPLICATE_ITEM);
    EXPECT_EQ(res.dupItem, ITEM_LEFTOVERS);
    EXPECT_EQ(res.slotA, 0);
    EXPECT_EQ(res.slotB, 2);

    // Override Flutter Mane's item in Team 0 to Sitrus Berry -> passes all clauses AND normalizes to Lv50!
    EXPECT_EQ(CustomBattleTeams_TrySetHeldItemOverride(0, 2, ITEM_SITRUS_BERRY), TRUE);
    EXPECT_EQ(CustomBattleTeams_ValidateAndBuildEntryParty(0, &rules, entryParty, 6, &builtCount, &res), TRUE);
    EXPECT_EQ(builtCount, 3);
    EXPECT_EQ(res.violation, CUSTOM_RULE_OK);

    // Verify Lv50 normalization applied to battle copies with full HP, while Box mons stay Lv20/88/100!
    EXPECT_EQ(GetMonData(&entryParty[0], MON_DATA_LEVEL), 50);
    EXPECT_EQ(GetMonData(&entryParty[1], MON_DATA_LEVEL), 50);
    EXPECT_EQ(GetMonData(&entryParty[2], MON_DATA_LEVEL), 50);
    EXPECT_EQ(GetMonData(&entryParty[0], MON_DATA_HP), GetMonData(&entryParty[0], MON_DATA_MAX_HP));
    EXPECT_EQ(GetMonData(&entryParty[1], MON_DATA_HP), GetMonData(&entryParty[1], MON_DATA_MAX_HP));
    EXPECT_EQ(GetMonData(&entryParty[2], MON_DATA_HP), GetMonData(&entryParty[2], MON_DATA_MAX_HP));
    EXPECT_EQ(GetMonData(&entryParty[2], MON_DATA_HELD_ITEM), ITEM_SITRUS_BERRY);

    // Original BoxPokemon levels & held items must remain untouched.
    {
        struct Pokemon check0, check1, check3;
        BoxMonToMon(&gPokemonStoragePtr->boxes[0][0], &check0);
        BoxMonToMon(&gPokemonStoragePtr->boxes[0][1], &check1);
        BoxMonToMon(&gPokemonStoragePtr->boxes[0][3], &check3);
        EXPECT_EQ(GetMonData(&check0, MON_DATA_LEVEL), 20);
        EXPECT_EQ(GetMonData(&check1, MON_DATA_LEVEL), 88);
        EXPECT_EQ(GetMonData(&check3, MON_DATA_LEVEL), 100);
        EXPECT_EQ(GetMonData(&check3, MON_DATA_HELD_ITEM), ITEM_LEFTOVERS);
    }

    // Allowing duplicate items lets the un-overridden duplicate Leftovers team pass.
    EXPECT_EQ(CustomBattleTeams_TrySetHeldItemOverride(0, 2, ITEM_NONE), TRUE);
    rules.allowDuplicateHeldItems = TRUE;
    EXPECT_EQ(CustomBattleTeams_ValidateAndBuildEntryParty(0, &rules, entryParty, 6, &builtCount, &res), TRUE);
    EXPECT_EQ(res.violation, CUSTOM_RULE_OK);
}

TEST("CustomBattleRules ValidateParty rejects eggs and empty slots when allowEggs is FALSE")
{
    struct Pokemon party[2];
    struct CustomBattleRuleResult res;
    struct CustomBattleRules strict = { 0 };
    bool8 isEgg = TRUE;

    CreateMon(&party[0], SPECIES_PIKACHU, 50, 0, OTID_STRUCT_PLAYER_ID);
    CreateMon(&party[1], SPECIES_EEVEE, 50, 0, OTID_STRUCT_PLAYER_ID);
    SetMonData(&party[1], MON_DATA_IS_EGG, &isEgg);

    EXPECT_EQ(CustomBattleRules_ValidateParty(party, 2, &strict, &res), FALSE);
    EXPECT_EQ(res.violation, CUSTOM_RULE_ERR_EMPTY_OR_EGG_SLOT);
    EXPECT_EQ(res.slotA, 1);

    // Empty zeroed slot also rejected.
    memset(&party[1], 0, sizeof(party[1]));
    EXPECT_EQ(CustomBattleRules_ValidateParty(party, 2, &strict, &res), FALSE);
    EXPECT_EQ(res.violation, CUSTOM_RULE_ERR_EMPTY_OR_EGG_SLOT);
    EXPECT_EQ(res.slotA, 1);
}

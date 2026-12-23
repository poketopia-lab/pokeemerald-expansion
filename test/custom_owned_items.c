#include "global.h"
#include "custom/battle_rules.h"
#include "custom/owned_items.h"
#include "item.h"
#include "mail.h"
#include "pokemon.h"
#include "test/battle.h"
#include "test/test.h"

TEST("CustomOwnedItems mapping covers all non-Key non-Mail Emerald items without duplicates")
{
    static u8 seen[(CUSTOM_SAVE_OWNED_ITEM_COUNT + 7) / 8];
    u32 eligibleCount = 0;
    u32 keyItemCount = 0;
    u32 mailItemCount = 0;
    u32 i;

    memset(seen, 0, sizeof(seen));
    EXPECT_LE(ITEMS_COUNT, CUSTOM_SAVE_OWNED_ITEM_COUNT);
    EXPECT_EQ(CustomOwnedItems_IsEligibleItem(ITEM_NONE), FALSE);
    EXPECT_EQ(CustomOwnedItems_ItemToOwnedId(ITEM_NONE), CUSTOM_OWNED_ITEM_ID_INVALID);
    EXPECT_EQ(CustomOwnedItems_IsEligibleItem(ITEMS_COUNT), FALSE);
    EXPECT_EQ(CustomOwnedItems_ItemToOwnedId(ITEMS_COUNT), CUSTOM_OWNED_ITEM_ID_INVALID);
    EXPECT_EQ(CustomOwnedItems_OwnedIdToItem(0), ITEM_NONE);
    EXPECT_EQ(CustomOwnedItems_OwnedIdToItem(ITEMS_COUNT), ITEM_NONE);
    EXPECT_EQ(CustomOwnedItems_OwnedIdToItem(CUSTOM_SAVE_OWNED_ITEM_COUNT), ITEM_NONE);

    for (i = 1; i < ITEMS_COUNT; i++)
    {
        enum Item item = (enum Item)i;
        bool32 isKey = GetItemPocket(item) == POCKET_KEY_ITEMS;
        bool32 isMail = ItemIsMail(item);
        bool32 eligible = CustomOwnedItems_IsEligibleItem(item);

        if (isKey)
        {
            keyItemCount++;
            EXPECT_EQ(eligible, FALSE);
            EXPECT_EQ(CustomOwnedItems_ItemToOwnedId(item), CUSTOM_OWNED_ITEM_ID_INVALID);
        }
        else if (isMail)
        {
            mailItemCount++;
            EXPECT_EQ(eligible, FALSE);
            EXPECT_EQ(CustomOwnedItems_ItemToOwnedId(item), CUSTOM_OWNED_ITEM_ID_INVALID);
        }
        else
        {
            u16 ownedId = CustomOwnedItems_ItemToOwnedId(item);
            EXPECT_EQ(eligible, TRUE);
            EXPECT_LT(ownedId, CUSTOM_SAVE_OWNED_ITEM_COUNT);
            EXPECT_EQ((seen[ownedId >> 3] & (1u << (ownedId & 7u))), 0);
            seen[ownedId >> 3] |= (u8)(1u << (ownedId & 7u));
            EXPECT_EQ(CustomOwnedItems_OwnedIdToItem(ownedId), item);
            eligibleCount++;
        }
    }

    EXPECT_EQ(keyItemCount, 74);
    EXPECT_EQ(mailItemCount, 12);
    EXPECT_EQ(eligibleCount, ITEMS_COUNT - 1 - keyItemCount - mailItemCount);

    // Spot-check representative competitive held items, berries, TMs, and high-ID Gen 9 items (> 512).
    EXPECT_EQ(CustomOwnedItems_IsEligibleItem(ITEM_LEFTOVERS), TRUE);
    EXPECT_EQ(CustomOwnedItems_IsEligibleItem(ITEM_FOCUS_SASH), TRUE);
    EXPECT_EQ(CustomOwnedItems_IsEligibleItem(ITEM_SITRUS_BERRY), TRUE);
    EXPECT_EQ(CustomOwnedItems_IsEligibleItem(ITEM_TM01), TRUE);
    EXPECT_EQ(CustomOwnedItems_IsEligibleItem(ITEM_HM01), TRUE);
    EXPECT_EQ(CustomOwnedItems_IsEligibleItem(ITEM_BOOSTER_ENERGY), TRUE);
    EXPECT_EQ(CustomOwnedItems_IsEligibleItem(ITEM_WELLSPRING_MASK), TRUE);
    EXPECT_EQ(CustomOwnedItems_IsEligibleItem(ITEM_MACH_BIKE), FALSE);
    EXPECT_EQ(CustomOwnedItems_IsEligibleItem(ITEM_ORANGE_MAIL), FALSE);
}

TEST("CustomOwnedItems mode OFF preserves vanilla SaveBlock1.bag equip and take behavior")
{
    struct Pokemon mon1;
    struct Pokemon mon2;
    enum Item taken = ITEM_NONE;

    CustomSave_InitDefaults();
    CustomSave_SetOwnedItemsMode(CUSTOM_OWNED_ITEMS_MODE_OFF);
    ClearBag();

    EXPECT_EQ(CustomOwnedItems_IsManagedItem(ITEM_LEFTOVERS), FALSE);
    EXPECT_EQ(CustomOwnedItems_ShouldRestoreBerries(), FALSE);

    CreateMon(&mon1, SPECIES_PIKACHU, 50, 0, OTID_STRUCT_PLAYER_ID);
    CreateMon(&mon2, SPECIES_EEVEE, 50, 0, OTID_STRUCT_PLAYER_ID);

    // Adding 1 Leftovers in OFF mode stores it in SaveBlock1.bag only, not ownedItemFlags.
    EXPECT_EQ(AddBagItem(ITEM_LEFTOVERS, 1), TRUE);
    EXPECT_EQ(CountTotalItemQuantityInBag(ITEM_LEFTOVERS), 1);
    EXPECT_EQ(CustomOwnedItems_HasItem(ITEM_LEFTOVERS), FALSE);

    // Equipping consumes the single bag copy so a second Pokemon cannot also equip it.
    EXPECT_EQ(CustomOwnedItems_TryEquipToMon(&mon1, ITEM_LEFTOVERS), TRUE);
    EXPECT_EQ(GetMonData(&mon1, MON_DATA_HELD_ITEM), ITEM_LEFTOVERS);
    EXPECT_EQ(CountTotalItemQuantityInBag(ITEM_LEFTOVERS), 0);
    EXPECT_EQ(CustomOwnedItems_TryEquipToMon(&mon2, ITEM_LEFTOVERS), FALSE);
    EXPECT_EQ(GetMonData(&mon2, MON_DATA_HELD_ITEM), ITEM_NONE);

    // Taking returns the item to SaveBlock1.bag in OFF mode.
    EXPECT_EQ(CustomOwnedItems_TryTakeFromMon(&mon1, &taken), TRUE);
    EXPECT_EQ(taken, ITEM_LEFTOVERS);
    EXPECT_EQ(GetMonData(&mon1, MON_DATA_HELD_ITEM), ITEM_NONE);
    EXPECT_EQ(CountTotalItemQuantityInBag(ITEM_LEFTOVERS), 1);
}

TEST("CustomOwnedItems mode ON allows multi-mon simultaneous equip without bag duplication")
{
    struct Pokemon mon1;
    struct Pokemon mon2;
    enum Item taken = ITEM_NONE;

    CustomSave_InitDefaults();
    EXPECT_EQ(CustomSave_GetOwnedItemsMode(), CUSTOM_OWNED_ITEMS_MODE_ON);
    ClearBag();

    CreateMon(&mon1, SPECIES_PIKACHU, 50, 0, OTID_STRUCT_PLAYER_ID);
    CreateMon(&mon2, SPECIES_EEVEE, 50, 0, OTID_STRUCT_PLAYER_ID);

    // Unowned item cannot be equipped.
    EXPECT_EQ(CustomOwnedItems_IsManagedItem(ITEM_LEFTOVERS), TRUE);
    EXPECT_EQ(CustomOwnedItems_HasItem(ITEM_LEFTOVERS), FALSE);
    EXPECT_EQ(CheckBagHasItem(ITEM_LEFTOVERS, 1), FALSE);
    EXPECT_EQ(CustomOwnedItems_TryEquipToMon(&mon1, ITEM_LEFTOVERS), FALSE);

    // Unlocking via AddBagItem sets ownedItemFlags without inserting into SaveBlock1.bag.
    EXPECT_EQ(AddBagItem(ITEM_LEFTOVERS, 1), TRUE);
    EXPECT_EQ(CustomOwnedItems_HasItem(ITEM_LEFTOVERS), TRUE);
    EXPECT_EQ(CheckBagHasItem(ITEM_LEFTOVERS, 1), TRUE);
    EXPECT_EQ(CountTotalItemQuantityInBag(ITEM_LEFTOVERS), 0);

    // Same unlocked item can be equipped to 2+ Pokemon simultaneously without decrement.
    EXPECT_EQ(CustomOwnedItems_TryEquipToMon(&mon1, ITEM_LEFTOVERS), TRUE);
    EXPECT_EQ(CustomOwnedItems_TryEquipToMon(&mon2, ITEM_LEFTOVERS), TRUE);
    EXPECT_EQ(GetMonData(&mon1, MON_DATA_HELD_ITEM), ITEM_LEFTOVERS);
    EXPECT_EQ(GetMonData(&mon2, MON_DATA_HELD_ITEM), ITEM_LEFTOVERS);
    EXPECT_EQ(CustomOwnedItems_HasItem(ITEM_LEFTOVERS), TRUE);
    EXPECT_EQ(CountTotalItemQuantityInBag(ITEM_LEFTOVERS), 0);

    // Removing from bag API also does not revoke or touch SaveBlock1.bag.
    EXPECT_EQ(RemoveBagItem(ITEM_LEFTOVERS, 1), TRUE);
    EXPECT_EQ(CustomOwnedItems_HasItem(ITEM_LEFTOVERS), TRUE);

    // Taking off both Pokemon must not duplicate into SaveBlock1.bag.
    EXPECT_EQ(CustomOwnedItems_TryTakeFromMon(&mon1, &taken), TRUE);
    EXPECT_EQ(taken, ITEM_LEFTOVERS);
    EXPECT_EQ(CustomOwnedItems_TryTakeFromMon(&mon2, &taken), TRUE);
    EXPECT_EQ(taken, ITEM_LEFTOVERS);
    EXPECT_EQ(GetMonData(&mon1, MON_DATA_HELD_ITEM), ITEM_NONE);
    EXPECT_EQ(GetMonData(&mon2, MON_DATA_HELD_ITEM), ITEM_NONE);
    EXPECT_EQ(CountTotalItemQuantityInBag(ITEM_LEFTOVERS), 0);
    EXPECT_EQ(CustomOwnedItems_HasItem(ITEM_LEFTOVERS), TRUE);

    // High-ID items (> 512) such as Booster Energy work identically in v3 896-bit bitset.
    CustomOwnedItems_GrantItem(ITEM_BOOSTER_ENERGY);
    EXPECT_EQ(CustomOwnedItems_HasItem(ITEM_BOOSTER_ENERGY), TRUE);
    EXPECT_EQ(CustomOwnedItems_TryEquipToMon(&mon1, ITEM_BOOSTER_ENERGY), TRUE);
    EXPECT_EQ(CustomOwnedItems_TryEquipToMon(&mon2, ITEM_BOOSTER_ENERGY), TRUE);
    EXPECT_EQ(CountTotalItemQuantityInBag(ITEM_BOOSTER_ENERGY), 0);

    // Swapping between two managed items does not duplicate either into SaveBlock1.bag.
    EXPECT_EQ(CustomOwnedItems_TryEquipToMon(&mon1, ITEM_LEFTOVERS), TRUE);
    EXPECT_EQ(GetMonData(&mon1, MON_DATA_HELD_ITEM), ITEM_LEFTOVERS);
    EXPECT_EQ(CountTotalItemQuantityInBag(ITEM_BOOSTER_ENERGY), 0);
    EXPECT_EQ(CountTotalItemQuantityInBag(ITEM_LEFTOVERS), 0);

    // Pocket non-empty and bag-space checks honor managed items without physical bag slots.
    EXPECT_EQ(IsBagPocketNonEmpty(POCKET_ITEMS), TRUE);
    EXPECT_EQ(IsBagPocketNonEmpty(POCKET_BERRIES), FALSE);
    CustomOwnedItems_GrantItem(ITEM_SITRUS_BERRY);
    EXPECT_EQ(IsBagPocketNonEmpty(POCKET_BERRIES), TRUE);
    EXPECT_EQ(CheckBagHasSpace(ITEM_SITRUS_BERRY, 999), TRUE);

    // Key Items remain unmanaged in SaveBlock1.bag even when mode is ON.
    EXPECT_EQ(CustomOwnedItems_IsManagedItem(ITEM_MACH_BIKE), FALSE);
    EXPECT_EQ(AddBagItem(ITEM_MACH_BIKE, 1), TRUE);
    EXPECT_EQ(CountTotalItemQuantityInBag(ITEM_MACH_BIKE), 1);
    EXPECT_EQ(CustomOwnedItems_HasItem(ITEM_MACH_BIKE), FALSE);

    // ClearBag preserves ownedItemFlags in OFF mode, and clears them in ON mode.
    CustomSave_SetOwnedItemsMode(CUSTOM_OWNED_ITEMS_MODE_OFF);
    ClearBag();
    EXPECT_EQ(CustomOwnedItems_HasItem(ITEM_LEFTOVERS), TRUE);
    CustomSave_SetOwnedItemsMode(CUSTOM_OWNED_ITEMS_MODE_ON);
    ClearBag();
    EXPECT_EQ(CustomOwnedItems_HasItem(ITEM_LEFTOVERS), FALSE);
}

TEST("CustomBattleRules enforces Item Clause separately from ownership layer")
{
    struct Pokemon party[4];
    enum Item dupItem = ITEM_LEFTOVERS;
    enum Item item;
    struct CustomBattleRules strictRules = { .allowDuplicateHeldItems = FALSE };
    struct CustomBattleRules openRules = { .allowDuplicateHeldItems = TRUE };
    u32 i;

    for (i = 0; i < ARRAY_COUNT(party); i++)
        CreateMon(&party[i], SPECIES_PIKACHU + i, 50, 0, OTID_STRUCT_PLAYER_ID);

    // Multiple ITEM_NONE entries must pass without triggering duplicate detection.
    EXPECT_EQ(CustomBattleRules_HasDuplicateHeldItems(party, 4, &dupItem), FALSE);
    EXPECT_EQ(dupItem, ITEM_NONE);
    EXPECT_EQ(CustomBattleRules_ValidatePartyHeldItems(party, 4, &strictRules, &dupItem), TRUE);
    EXPECT_EQ(dupItem, ITEM_NONE);

    // Distinct held items + multiple ITEM_NONE pass.
    item = ITEM_LEFTOVERS;
    SetMonData(&party[0], MON_DATA_HELD_ITEM, &item);
    item = ITEM_CHOICE_SCARF;
    SetMonData(&party[1], MON_DATA_HELD_ITEM, &item);
    EXPECT_EQ(CustomBattleRules_HasDuplicateHeldItems(party, 4, &dupItem), FALSE);
    EXPECT_EQ(dupItem, ITEM_NONE);
    EXPECT_EQ(CustomBattleRules_ValidatePartyHeldItems(party, 4, &strictRules, &dupItem), TRUE);

    // Duplicate held item across 2 party members is detected under strict rules and NULL rules.
    item = ITEM_LEFTOVERS;
    SetMonData(&party[3], MON_DATA_HELD_ITEM, &item);
    EXPECT_EQ(CustomBattleRules_HasDuplicateHeldItems(party, 4, &dupItem), TRUE);
    EXPECT_EQ(dupItem, ITEM_LEFTOVERS);
    EXPECT_EQ(CustomBattleRules_ValidatePartyHeldItems(party, 4, &strictRules, &dupItem), FALSE);
    EXPECT_EQ(dupItem, ITEM_LEFTOVERS);
    EXPECT_EQ(CustomBattleRules_ValidatePartyHeldItems(party, 4, NULL, &dupItem), FALSE);
    EXPECT_EQ(dupItem, ITEM_LEFTOVERS);

    // Same duplicate party passes when allowDuplicateHeldItems == TRUE.
    EXPECT_EQ(CustomBattleRules_ValidatePartyHeldItems(party, 4, &openRules, &dupItem), TRUE);
    EXPECT_EQ(dupItem, ITEM_NONE);

    // Count slice excluding index 3 passes.
    EXPECT_EQ(CustomBattleRules_HasDuplicateHeldItems(party, 3, &dupItem), FALSE);
    EXPECT_EQ(dupItem, ITEM_NONE);

    // Edge cases: NULL party and count <= 1.
    EXPECT_EQ(CustomBattleRules_HasDuplicateHeldItems(NULL, 4, &dupItem), FALSE);
    EXPECT_EQ(CustomBattleRules_HasDuplicateHeldItems(party, 1, &dupItem), FALSE);
}

SINGLE_BATTLE_TEST("CustomOwnedItems restores consumed Sitrus Berry after battle only when mode is ON")
{
    enum CustomOwnedItemsMode mode;
    PARAMETRIZE { mode = CUSTOM_OWNED_ITEMS_MODE_OFF; }
    PARAMETRIZE { mode = CUSTOM_OWNED_ITEMS_MODE_ON; }
    GIVEN {
        CustomSave_SetOwnedItemsMode(mode);
        ASSUME(GetItemPocket(ITEM_SITRUS_BERRY) == POCKET_BERRIES);
        ASSUME(GetItemHoldEffect(ITEM_SITRUS_BERRY) == HOLD_EFFECT_RESTORE_PCT_HP);
        PLAYER(SPECIES_WOBBUFFET) { MaxHP(100); HP(60); Item(ITEM_SITRUS_BERRY); }
        OPPONENT(SPECIES_WOBBUFFET) { MaxHP(100); HP(100); }
    } WHEN {
        TURN { MOVE(opponent, MOVE_SONIC_BOOM); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_SONIC_BOOM, opponent);
        HP_BAR(player, damage: 20);
        ITEM_POPUP(player, ITEM_SITRUS_BERRY);
        HP_BAR(player, damage: -25);
    } THEN {
        EXPECT_EQ(player->item, ITEM_NONE);
        if (mode == CUSTOM_OWNED_ITEMS_MODE_ON)
            EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_HELD_ITEM), ITEM_SITRUS_BERRY);
        else
            EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_HELD_ITEM), ITEM_NONE);
    }
}

SINGLE_BATTLE_TEST("CustomOwnedItems restores consumed Focus Sash after battle when mode is ON")
{
    GIVEN {
        CustomSave_SetOwnedItemsMode(CUSTOM_OWNED_ITEMS_MODE_ON);
        ASSUME(GetItemHoldEffect(ITEM_FOCUS_SASH) == HOLD_EFFECT_FOCUS_SASH);
        PLAYER(SPECIES_WOBBUFFET) { MaxHP(10); HP(10); Item(ITEM_FOCUS_SASH); }
        OPPONENT(SPECIES_WOBBUFFET);
    } WHEN {
        TURN { MOVE(opponent, MOVE_DRAGON_RAGE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_DRAGON_RAGE, opponent);
        HP_BAR(player, hp: 1);
        ITEM_POPUP(player, ITEM_FOCUS_SASH);
    } THEN {
        EXPECT_EQ(player->item, ITEM_NONE);
        EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_HELD_ITEM), ITEM_FOCUS_SASH);
    }
}

WILD_BATTLE_TEST("CustomOwnedItems restores caught wild Pokemon berry only when mode is ON")
{
    enum CustomOwnedItemsMode mode;
    PARAMETRIZE { mode = CUSTOM_OWNED_ITEMS_MODE_OFF; }
    PARAMETRIZE { mode = CUSTOM_OWNED_ITEMS_MODE_ON; }
    GIVEN {
        CustomSave_SetOwnedItemsMode(mode);
        ASSUME(GetItemPocket(ITEM_SITRUS_BERRY) == POCKET_BERRIES);
        ASSUME(GetItemHoldEffect(ITEM_SITRUS_BERRY) == HOLD_EFFECT_RESTORE_PCT_HP);
        PLAYER(SPECIES_WOBBUFFET);
        OPPONENT(SPECIES_WOBBUFFET) { MaxHP(100); HP(60); Item(ITEM_SITRUS_BERRY); }
    } WHEN {
        TURN { MOVE(player, MOVE_SONIC_BOOM); }
        TURN { USE_ITEM(player, ITEM_MASTER_BALL); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_SONIC_BOOM, player);
        HP_BAR(opponent, damage: 20);
        ITEM_POPUP(opponent, ITEM_SITRUS_BERRY);
        HP_BAR(opponent, damage: -25);
    } THEN {
        EXPECT_EQ(opponent->item, ITEM_NONE);
        if (mode == CUSTOM_OWNED_ITEMS_MODE_ON)
            EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][1], MON_DATA_HELD_ITEM), ITEM_SITRUS_BERRY);
        else
            EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][1], MON_DATA_HELD_ITEM), ITEM_NONE);
    }
}

TEST("CustomOwnedItems_IsHeldItemCandidate filters All, Battle, and Berries across ON/OFF modes")
{
    ClearBag();
    CustomSave_InitDefaults();
    CustomSave_SetOwnedItemsMode(CUSTOM_OWNED_ITEMS_MODE_ON);

    /* Grant a battle item, Rusted Sword (holdEffect == NONE), berry, medicine, and ball */
    CustomOwnedItems_GrantItem(ITEM_CLEAR_AMULET);
    CustomOwnedItems_GrantItem(ITEM_RUSTED_SWORD);
    CustomOwnedItems_GrantItem(ITEM_SITRUS_BERRY);
    CustomOwnedItems_GrantItem(ITEM_POTION);
    CustomOwnedItems_GrantItem(ITEM_POKE_BALL);

    /* ALL includes POCKET_ITEMS + POCKET_BERRIES, excludes Poke Balls and unowned items */
    EXPECT_EQ(CustomOwnedItems_IsHeldItemCandidate(ITEM_CLEAR_AMULET, CUSTOM_HELD_ITEM_CAT_ALL), TRUE);
    EXPECT_EQ(CustomOwnedItems_IsHeldItemCandidate(ITEM_RUSTED_SWORD, CUSTOM_HELD_ITEM_CAT_ALL), TRUE);
    EXPECT_EQ(CustomOwnedItems_IsHeldItemCandidate(ITEM_SITRUS_BERRY, CUSTOM_HELD_ITEM_CAT_ALL), TRUE);
    EXPECT_EQ(CustomOwnedItems_IsHeldItemCandidate(ITEM_POTION, CUSTOM_HELD_ITEM_CAT_ALL), TRUE);
    EXPECT_EQ(CustomOwnedItems_IsHeldItemCandidate(ITEM_POKE_BALL, CUSTOM_HELD_ITEM_CAT_ALL), FALSE);
    EXPECT_EQ(CustomOwnedItems_IsHeldItemCandidate(ITEM_LIFE_ORB, CUSTOM_HELD_ITEM_CAT_ALL), FALSE);

    /* BATTLE includes battle hold-effect items + Rusted Sword, excludes Potion & Berries */
    EXPECT_EQ(CustomOwnedItems_IsHeldItemCandidate(ITEM_CLEAR_AMULET, CUSTOM_HELD_ITEM_CAT_BATTLE), TRUE);
    EXPECT_EQ(CustomOwnedItems_IsHeldItemCandidate(ITEM_RUSTED_SWORD, CUSTOM_HELD_ITEM_CAT_BATTLE), TRUE);
    EXPECT_EQ(CustomOwnedItems_IsHeldItemCandidate(ITEM_POTION, CUSTOM_HELD_ITEM_CAT_BATTLE), FALSE);
    EXPECT_EQ(CustomOwnedItems_IsHeldItemCandidate(ITEM_SITRUS_BERRY, CUSTOM_HELD_ITEM_CAT_BATTLE), FALSE);

    /* BERRIES includes only POCKET_BERRIES */
    EXPECT_EQ(CustomOwnedItems_IsHeldItemCandidate(ITEM_SITRUS_BERRY, CUSTOM_HELD_ITEM_CAT_BERRIES), TRUE);
    EXPECT_EQ(CustomOwnedItems_IsHeldItemCandidate(ITEM_CLEAR_AMULET, CUSTOM_HELD_ITEM_CAT_BERRIES), FALSE);

    /* Mode OFF reads vanilla SaveBlock1.bag instead of ownedItemFlags */
    CustomSave_SetOwnedItemsMode(CUSTOM_OWNED_ITEMS_MODE_OFF);
    EXPECT_EQ(CustomOwnedItems_IsHeldItemCandidate(ITEM_CLEAR_AMULET, CUSTOM_HELD_ITEM_CAT_BATTLE), FALSE);
    EXPECT_EQ(AddBagItem(ITEM_LIFE_ORB, 1), TRUE);
    EXPECT_EQ(CustomOwnedItems_IsHeldItemCandidate(ITEM_LIFE_ORB, CUSTOM_HELD_ITEM_CAT_BATTLE), TRUE);
}

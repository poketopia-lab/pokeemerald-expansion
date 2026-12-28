#include "global.h"
#include "custom/owned_items.h"
#include "constants/hold_effects.h"
#include "item.h"
#include "mail.h"
#include "pokemon.h"

/* Compile-time guarantee that every enum Item fits into v3 ownedItemFlags[112] (896 bits). */
STATIC_ASSERT(ITEMS_COUNT <= CUSTOM_SAVE_OWNED_ITEM_COUNT, CustomOwnedItemsCapacity);

bool32 CustomOwnedItems_IsEligibleItem(enum Item item)
{
    // Reject sentinel ITEM_NONE and out-of-range item IDs before table indexing.
    if (item == ITEM_NONE || item >= ITEMS_COUNT)
        return FALSE;

    // Exclude invalid pockets and Key Items so progression and registeredItem remain vanilla.
    if (GetItemPocket(item) >= POCKETS_COUNT || GetItemPocket(item) == POCKET_KEY_ITEMS)
        return FALSE;

    // Exclude Mail because each held mail owns a per-message slot in SaveBlock1.mail[].
    if (ItemIsMail(item))
        return FALSE;

    // All remaining non-Key, non-Mail Emerald items (788 items) are eligible.
    return TRUE;
}

u16 CustomOwnedItems_ItemToOwnedId(enum Item item)
{
    // Reject ineligible items with explicit invalid sentinel.
    if (!CustomOwnedItems_IsEligibleItem(item))
        return CUSTOM_OWNED_ITEM_ID_INVALID;

    // v3 maps each eligible enum Item 1:1 to its numeric bit index in [1, ITEMS_COUNT).
    return (u16)item;
}

enum Item CustomOwnedItems_OwnedIdToItem(u16 ownedItemId)
{
    // Guard against IDs outside valid enum Item bounds.
    if (ownedItemId == ITEM_NONE || ownedItemId >= ITEMS_COUNT)
        return ITEM_NONE;

    // Only eligible items have a valid reverse mapping.
    if (!CustomOwnedItems_IsEligibleItem((enum Item)ownedItemId))
        return ITEM_NONE;

    // Direct 1:1 reverse mapping for eligible IDs.
    return (enum Item)ownedItemId;
}

bool32 CustomOwnedItems_IsManagedItem(enum Item item)
{
    // Mode OFF disables infinite ownership management globally (vanilla SaveBlock1.bag).
    if (CustomSave_GetOwnedItemsMode() != CUSTOM_OWNED_ITEMS_MODE_ON)
        return FALSE;

    // Mode ON manages every eligible item.
    return CustomOwnedItems_IsEligibleItem(item);
}

bool32 CustomOwnedItems_HasItem(enum Item item)
{
    u16 ownedId = CustomOwnedItems_ItemToOwnedId(item);

    // Ineligible items are never stored in ownedItemFlags.
    if (ownedId == CUSTOM_OWNED_ITEM_ID_INVALID)
        return FALSE;

    // Read persistent ownership bit from CustomSaveData.
    return CustomSave_HasOwnedItem(ownedId);
}

void CustomOwnedItems_GrantItem(enum Item item)
{
    u16 ownedId = CustomOwnedItems_ItemToOwnedId(item);

    // Ignore ineligible items safely without mutating ownedItemFlags.
    if (ownedId == CUSTOM_OWNED_ITEM_ID_INVALID)
        return;

    // Mark item unlocked in SaveBlock3 without touching SaveBlock1.bag.
    CustomSave_GrantOwnedItem(ownedId);
}

void CustomOwnedItems_RevokeItem(enum Item item)
{
    u16 ownedId = CustomOwnedItems_ItemToOwnedId(item);

    // Ignore ineligible items safely without mutating ownedItemFlags.
    if (ownedId == CUSTOM_OWNED_ITEM_ID_INVALID)
        return;

    // Clear ownership bit in SaveBlock3 without touching SaveBlock1.bag.
    CustomSave_RevokeOwnedItem(ownedId);
}

bool32 CustomOwnedItems_HasAnyInPocket(enum Pocket pocketId)
{
    const u8 *bytes;
    u32 byteIdx;

    // Only active when mode is ON and pocketId is a valid non-Key pocket.
    if (CustomSave_GetOwnedItemsMode() != CUSTOM_OWNED_ITEMS_MODE_ON)
        return FALSE;
    if (pocketId >= POCKETS_COUNT || pocketId == POCKET_KEY_ITEMS)
        return FALSE;

    // Scan set bytes first so empty bitsets return quickly without full gItemsInfo lookup.
    bytes = gSaveBlock3Ptr->custom.ownedItemFlags;
    for (byteIdx = 0; byteIdx < CUSTOM_SAVE_OWNED_ITEM_BYTES; byteIdx++)
    {
        u8 mask = bytes[byteIdx];
        u32 bit;

        if (mask == 0)
            continue;

        for (bit = 0; bit < 8u; bit++)
        {
            u16 ownedId;
            enum Item item;

            if ((mask & (u8)(1u << bit)) == 0)
                continue;

            ownedId = (u16)((byteIdx << 3) | bit);
            item = CustomOwnedItems_OwnedIdToItem(ownedId);
            if (item != ITEM_NONE && GetItemPocket(item) == pocketId)
                return TRUE;
        }
    }

    // No owned managed item belongs to pocketId.
    return FALSE;
}

bool32 CustomOwnedItems_TryEquipToMon(struct Pokemon *mon, enum Item item)
{
    enum Item prevItem;

    // Guard invalid target pointer, empty/out-of-range item, unholdable important items, and Mail.
    if (mon == NULL || item == ITEM_NONE || item >= ITEMS_COUNT)
        return FALSE;
    if (GetItemImportance(item) != 0 || ItemIsMail(item))
        return FALSE;

    prevItem = GetMonData(mon, MON_DATA_HELD_ITEM);

    // Already holding the requested item: idempotent no-op when ownership requirements hold.
    if (prevItem == item)
    {
        if (CustomOwnedItems_IsManagedItem(item))
            return CustomOwnedItems_HasItem(item);
        return TRUE;
    }

    // Managed path (mode ON + eligible): verify ownership bit only, never touch SaveBlock1.bag.
    if (CustomOwnedItems_IsManagedItem(item))
    {
        if (!CustomOwnedItems_HasItem(item))
            return FALSE;

        // Only return a previous unmanaged item to SaveBlock1.bag; managed items never add to bag.
        if (prevItem != ITEM_NONE && !CustomOwnedItems_IsManagedItem(prevItem))
        {
            if (!AddBagItem(prevItem, 1))
                return FALSE;
        }

        SetMonData(mon, MON_DATA_HELD_ITEM, &item);
        return TRUE;
    }

    // Vanilla path (mode OFF or unmanaged item): require and decrement 1 copy from SaveBlock1.bag.
    if (!CheckBagHasItem(item, 1) || !RemoveBagItem(item, 1))
        return FALSE;

    // Return previous unmanaged item to SaveBlock1.bag; roll back if bag has no space.
    if (prevItem != ITEM_NONE && !CustomOwnedItems_IsManagedItem(prevItem))
    {
        if (!AddBagItem(prevItem, 1))
        {
            AddBagItem(item, 1);
            return FALSE;
        }
    }

    SetMonData(mon, MON_DATA_HELD_ITEM, &item);
    return TRUE;
}

bool32 CustomOwnedItems_TryTakeFromMon(struct Pokemon *mon, enum Item *outItem)
{
    enum Item held;
    enum Item none = ITEM_NONE;

    // Always initialize optional output so callers never observe stale values on failure.
    if (outItem != NULL)
        *outItem = ITEM_NONE;

    // Guard NULL target.
    if (mon == NULL)
        return FALSE;

    held = GetMonData(mon, MON_DATA_HELD_ITEM);
    // Nothing to take when the Pokemon holds no item.
    if (held == ITEM_NONE)
        return FALSE;

    // Only return unmanaged items to SaveBlock1.bag; managed items never duplicate into bag.
    if (!CustomOwnedItems_IsManagedItem(held))
    {
        if (!AddBagItem(held, 1))
            return FALSE;
    }

    SetMonData(mon, MON_DATA_HELD_ITEM, &none);
    if (outItem != NULL)
        *outItem = held;

    // Item removed cleanly from mon.
    return TRUE;
}

bool32 CustomOwnedItems_ShouldRestoreBerries(void)
{
    // Berries are restored after battle and on wild capture iff infinite mode is ON.
    return CustomSave_GetOwnedItemsMode() == CUSTOM_OWNED_ITEMS_MODE_ON;
}

bool32 CustomOwnedItems_IsHeldItemCandidate(enum Item item, enum CustomHeldItemCategory category)
{
    enum Pocket pocket;

    // Reject empty/out-of-range IDs, Key/important items, and Mail.
    if (item == ITEM_NONE || item >= ITEMS_COUNT)
        return FALSE;
    if (GetItemImportance(item) != 0 || ItemIsMail(item))
        return FALSE;

    // Limit held-item pickers to Items and Berries pockets so TMs and Poke Balls never clutter selection.
    pocket = GetItemPocket(item);
    if (pocket != POCKET_ITEMS && pocket != POCKET_BERRIES)
        return FALSE;

    // Apply requested category filter (Battle covers all non-berry hold-effect items plus Rusted Sword/Shield).
    if (category == CUSTOM_HELD_ITEM_CAT_BATTLE)
    {
        if (pocket != POCKET_ITEMS)
            return FALSE;
        if (GetItemHoldEffect(item) == HOLD_EFFECT_NONE
         && item != ITEM_RUSTED_SWORD
         && item != ITEM_RUSTED_SHIELD)
            return FALSE;
    }
    else if (category == CUSTOM_HELD_ITEM_CAT_BERRIES)
    {
        if (pocket != POCKET_BERRIES)
            return FALSE;
    }

    // Check active ownership source (infinite 1-bit pool when ON, vanilla SaveBlock1.bag when OFF).
    if (CustomOwnedItems_IsManagedItem(item))
        return CustomOwnedItems_HasItem(item);

    return CheckBagHasItem(item, 1);
}

void CustomOwnedItems_OnClearBag(void)
{
    // Keep stored ownedItemFlags intact when mode is OFF; clear alongside ClearBag() in ON mode.
    if (CustomSave_GetOwnedItemsMode() == CUSTOM_OWNED_ITEMS_MODE_ON)
        CustomSave_ClearAllOwnedItems();
}

void CustomOwnedItems_ResetItemsAndBagNonKey(void)
{
    static const enum Pocket sFullClearPockets[] =
    {
        POCKET_POKE_BALLS,
        POCKET_TM_HM,
        POCKET_BERRIES,
    };
    u32 p;
    u32 i;

    // Clear 1-bit infinite pool unconditionally so mode OFF saves also reset cleanly.
    CustomSave_ClearAllOwnedItems();

    // Ensure gBagPockets pointers are wired before mutating slots (safe in unit tests too).
    if (gBagPockets[POCKET_ITEMS].itemSlots == NULL)
        SetBagItemsPointers();

    // Clear non-Key, non-Mail pockets completely while leaving POCKET_KEY_ITEMS untouched.
    for (p = 0; p < ARRAY_COUNT(sFullClearPockets); p++)
    {
        struct BagPocket *pocket = &gBagPockets[sFullClearPockets[p]];
        for (i = 0; i < pocket->capacity; i++)
            BagPocket_SetSlotItemIdAndCount(pocket, i, ITEM_NONE, 0);
    }

    // In POCKET_ITEMS, keep Mail slots intact because Mail owns SaveBlock1.mail[] entries.
    {
        struct BagPocket *itemsPocket = &gBagPockets[POCKET_ITEMS];
        for (i = 0; i < itemsPocket->capacity; i++)
        {
            enum Item itemId = BagPocket_GetSlotData(itemsPocket, i).itemId;
            if (itemId != ITEM_NONE && !ItemIsMail(itemId))
                BagPocket_SetSlotItemIdAndCount(itemsPocket, i, ITEM_NONE, 0);
        }
        CompactItemsInBagPocket(POCKET_ITEMS);
    }
}

#ifndef GUARD_CUSTOM_OWNED_ITEMS_H
#define GUARD_CUSTOM_OWNED_ITEMS_H

#include "gba/types.h"
#include "constants/item.h"
#include "constants/items.h"

struct Pokemon;

/*
 * Sentinel returned by CustomOwnedItems_ItemToOwnedId() when an item is not
 * eligible for 1-bit infinite ownership management (for example ITEM_NONE,
 * out-of-range IDs, Key Items, or Mail).
 */
#define CUSTOM_OWNED_ITEM_ID_INVALID 0xFFFFu

/*
 * Stable-contract note (CustomSaveData v3):
 * - ownedItemFlags[112] provides 896 bits, which is >= ITEMS_COUNT (874).
 * - Each eligible enum Item maps 1:1 to ownedItemId == (u16)item in [1, ITEMS_COUNT).
 * - Key Items (POCKET_KEY_ITEMS) and Mail (ItemIsMail) remain unmanaged in vanilla
 *   SaveBlock1.bag because Key Items drive registered-item/progression behavior and
 *   Mail owns per-message slots in SaveBlock1.mail[].
 * - If a future upstream upgrade renumbers enum Item, bump CUSTOM_SAVE_VERSION and
 *   remap ownedItemFlags during CustomSave_OnLoad().
 */

/*
 * Checks whether an item belongs to the infinite-ownership item set regardless of
 * the current runtime ON/OFF mode.
 *
 * Params:
 *   item - Upstream enum Item ID to classify.
 * Returns:
 *   TRUE if item is in [1, ITEMS_COUNT), has a valid bag pocket other than
 *   POCKET_KEY_ITEMS, and is not Mail; FALSE otherwise.
 */
bool32 CustomOwnedItems_IsEligibleItem(enum Item item);

/*
 * Converts an eligible enum Item to its ownedItemFlags bit index.
 *
 * Params:
 *   item - Upstream enum Item ID to map.
 * Returns:
 *   Bit index in [1, ITEMS_COUNT) when CustomOwnedItems_IsEligibleItem(item) is TRUE;
 *   CUSTOM_OWNED_ITEM_ID_INVALID otherwise.
 */
u16 CustomOwnedItems_ItemToOwnedId(enum Item item);

/*
 * Converts an ownedItemFlags bit index back to its enum Item.
 *
 * Params:
 *   ownedItemId - Bit index in [0, CUSTOM_SAVE_OWNED_ITEM_COUNT).
 * Returns:
 *   Corresponding enum Item when ownedItemId maps to an eligible item;
 *   ITEM_NONE if out of range or ineligible.
 */
enum Item CustomOwnedItems_OwnedIdToItem(u16 ownedItemId);

/*
 * Single runtime gate determining whether infinite 1-bit ownership rules currently
 * apply to item.
 *
 * Params:
 *   item - Upstream enum Item ID to test.
 * Returns:
 *   TRUE iff CustomSave_GetOwnedItemsMode() == CUSTOM_OWNED_ITEMS_MODE_ON and
 *   CustomOwnedItems_IsEligibleItem(item) is TRUE; FALSE otherwise.
 * Preconditions:
 *   CustomSaveData has been initialized via CustomSave_InitDefaults() or CustomSave_OnLoad().
 */
bool32 CustomOwnedItems_IsManagedItem(enum Item item);

/*
 * Checks whether an eligible item is unlocked in ownedItemFlags.
 *
 * Params:
 *   item - Upstream enum Item ID to query.
 * Returns:
 *   TRUE if item is eligible and its ownership bit is set; FALSE if unowned or ineligible.
 * Preconditions:
 *   CustomSaveData has been initialized.
 */
bool32 CustomOwnedItems_HasItem(enum Item item);

/*
 * Marks an eligible item as unlocked in ownedItemFlags without modifying SaveBlock1.bag.
 *
 * Params:
 *   item - Upstream enum Item ID to unlock. Ineligible items are ignored safely.
 * Preconditions:
 *   CustomSaveData has been initialized.
 * Postconditions:
 *   If CustomOwnedItems_IsEligibleItem(item) is TRUE, CustomOwnedItems_HasItem(item) == TRUE.
 */
void CustomOwnedItems_GrantItem(enum Item item);

/*
 * Clears an eligible item's ownership bit in ownedItemFlags without modifying SaveBlock1.bag.
 *
 * Params:
 *   item - Upstream enum Item ID to revoke. Ineligible items are ignored safely.
 * Preconditions:
 *   CustomSaveData has been initialized.
 * Postconditions:
 *   CustomOwnedItems_HasItem(item) == FALSE.
 */
void CustomOwnedItems_RevokeItem(enum Item item);

/*
 * Checks whether at least one managed item belonging to pocketId is currently owned.
 * Used as a fallback hook in IsBagPocketNonEmpty() when infinite mode is active.
 *
 * Params:
 *   pocketId - Bag pocket to scan.
 * Returns:
 *   TRUE if mode is ON and at least one eligible item in pocketId is unlocked;
 *   FALSE if mode is OFF, pocketId >= POCKETS_COUNT, or none are owned.
 * Preconditions:
 *   CustomSaveData has been initialized.
 */
bool32 CustomOwnedItems_HasAnyInPocket(enum Pocket pocketId);

/*
 * Equips item onto mon while preventing SaveBlock1.bag duplication/decrement when
 * infinite mode is active.
 *
 * Behavior:
 *   - Rejects NULL mon, ITEM_NONE, out-of-range IDs, Key/important items, and Mail.
 *   - When CustomOwnedItems_IsManagedItem(item) is TRUE: requires
 *     CustomOwnedItems_HasItem(item) == TRUE and equips without decrementing
 *     SaveBlock1.bag. If mon already holds a different unmanaged item, returns that
 *     item to SaveBlock1.bag (failing cleanly without mutating mon if the bag is full);
 *     if mon holds a managed item, does not add to SaveBlock1.bag.
 *   - When unmanaged (mode OFF or ineligible): uses vanilla SaveBlock1.bag remove/return
 *     semantics and rolls back on bag-full failure.
 * Params:
 *   mon  - Target Pokemon receiving the held item.
 *   item - Item to equip.
 * Returns:
 *   TRUE if mon now holds item; FALSE if rejected (invalid, unowned, or no bag space).
 * Preconditions:
 *   CustomSaveData and gBagPockets are initialized.
 */
bool32 CustomOwnedItems_TryEquipToMon(struct Pokemon *mon, enum Item item);

/*
 * Removes the held item from mon while preventing SaveBlock1.bag duplication when
 * infinite mode is active.
 *
 * Behavior:
 *   - When mon holds a managed item: clears MON_DATA_HELD_ITEM without adding to
 *     SaveBlock1.bag or mutating ownedItemFlags.
 *   - When mon holds an unmanaged item (mode OFF or ineligible): returns 1 copy via
 *     AddBagItem(); if the bag is full, leaves mon unchanged and returns FALSE.
 * Params:
 *   mon     - Target Pokemon to take the held item from.
 *   outItem - Optional output receiving the taken item (or ITEM_NONE on failure).
 * Returns:
 *   TRUE if an item was removed from mon; FALSE if mon is NULL, holds ITEM_NONE,
 *   or an unmanaged item could not fit into SaveBlock1.bag.
 * Preconditions:
 *   CustomSaveData and gBagPockets are initialized.
 */
bool32 CustomOwnedItems_TryTakeFromMon(struct Pokemon *mon, enum Item *outItem);

/*
 * Returns whether consumed berries should be restored after battle and on wild capture.
 *
 * Returns:
 *   TRUE when CustomSave_GetOwnedItemsMode() == CUSTOM_OWNED_ITEMS_MODE_ON;
 *   FALSE when mode is OFF (vanilla Gen 9+ behavior where berries stay consumed).
 * Preconditions:
 *   CustomSaveData has been initialized.
 */
bool32 CustomOwnedItems_ShouldRestoreBerries(void);

/*
 * Category filter values for held-item pickers (shared by HPT2 and HPT3).
 */
enum CustomHeldItemCategory
{
    CUSTOM_HELD_ITEM_CAT_ALL = 0,     /* All owned eligible POCKET_ITEMS + POCKET_BERRIES */
    CUSTOM_HELD_ITEM_CAT_BATTLE = 1,  /* Battle / form held items in POCKET_ITEMS */
    CUSTOM_HELD_ITEM_CAT_BERRIES = 2, /* Owned berries in POCKET_BERRIES */
    CUSTOM_HELD_ITEM_CAT_COUNT = 3,
};

/*
 * Checks whether an item is an owned, holdable candidate matching `category`
 * under the active Owned Items mode (infinite bitset ON vs vanilla bag OFF).
 *
 * Params:
 *   item     - Candidate enum Item ID.
 *   category - enum CustomHeldItemCategory filter (0=ALL, 1=BATTLE, 2=BERRIES).
 * Returns:
 *   TRUE if item can be offered in HPT2/HPT3 held-item pickers under category;
 *   FALSE otherwise.
 * Preconditions:
 *   CustomSaveData and gBagPockets are initialized.
 */
bool32 CustomOwnedItems_IsHeldItemCandidate(enum Item item, enum CustomHeldItemCategory category);

/*
 * Synchronizes ownedItemFlags when ClearBag() is invoked (for example New Game,
 * debug bag clear, or test runner inventory reset).
 *
 * Behavior:
 *   Clears ownedItemFlags only when mode is ON; leaves ownedItemFlags untouched in
 *   OFF mode so stored bits survive mode toggling.
 * Preconditions:
 *   CustomSaveData has been initialized.
 */
void CustomOwnedItems_OnClearBag(void);

/*
 * Unconditionally clears all 1-bit ownedItemFlags (regardless of ON/OFF mode) and
 * empties non-Key, non-Mail items from SaveBlock1.bag while preserving Key Items
 * (such as ITEM_OMNI_RING) and Mail slots.
 *
 * Preconditions:
 *   gSaveBlock1Ptr and gSaveBlock3Ptr point to valid save storage.
 * Postconditions:
 *   CustomSave_CountOwnedItems() == 0; POCKET_POKE_BALLS, POCKET_TM_HM, and
 *   POCKET_BERRIES are empty; POCKET_ITEMS contains only Mail (if any), compacted;
 *   POCKET_KEY_ITEMS is untouched.
 */
void CustomOwnedItems_ResetItemsAndBagNonKey(void);

#endif // GUARD_CUSTOM_OWNED_ITEMS_H

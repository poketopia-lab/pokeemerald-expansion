#ifndef GUARD_CUSTOM_SAVE_DATA_H
#define GUARD_CUSTOM_SAVE_DATA_H

#include "gba/types.h"

/*
 * Persistent custom save container embedded at the tail of struct SaveBlock3.
 *
 * Layout and migration contract:
 * - magic ("PTC1") and version sit at offsets 0x00 and 0x04 so future builds
 *   can validate and migrate older saves without shifting upstream blocks.
 * - SaveBlock3 is persisted in 116-byte chunks across sectors 0..13, which
 *   HandleWriteSector zero-fills and excludes from sector data checksums.
 *   Appending new fields at the tail of struct CustomSaveData and incrementing
 *   CUSTOM_SAVE_VERSION preserves prior saves cleanly instead of requiring a
 *   large speculative reserved array in EWRAM.
 * - v3 expands ownedItemFlags from 64 B (512 bits) to 112 B (896 bits) so every
 *   Emerald item (ITEMS_COUNT = 874) maps 1:1 by enum Item index without capacity
 *   exhaustion. SaveBlock3 grows from 92 B to 140 B (sectors 0..1), remaining
 *   well inside SAVE_LINK's 5-sector budget (580 B) and total SaveBlock3 (1,624 B).
 * - Because v3 uses direct enum Item bit indexing, any future upstream upgrade
 *   that renumbers enum Item must bump CUSTOM_SAVE_VERSION and remap bits inside
 *   CustomSave_OnLoad().
 */
#define CUSTOM_SAVE_MAGIC               0x31435450u /* "PTC1" in little-endian */
#define CUSTOM_SAVE_VERSION             3u

#define CUSTOM_SAVE_FLAG_BYTES          16u
#define CUSTOM_SAVE_FLAG_COUNT          (CUSTOM_SAVE_FLAG_BYTES * 8u)

#define CUSTOM_SAVE_OWNED_ITEM_V2_BYTES 64u
#define CUSTOM_SAVE_OWNED_ITEM_BYTES    112u
#define CUSTOM_SAVE_OWNED_ITEM_COUNT    (CUSTOM_SAVE_OWNED_ITEM_BYTES * 8u)

/* Reserved bit index inside customFlags[] storing enum CustomOwnedItemsMode. */
#define CUSTOM_SAVE_FLAG_OWNED_ITEMS_MODE 0u

/*
 * Runtime toggle controlling whether infinite owned-item behavior is active.
 * Kept as a runtime enum (backed by customFlags bit 0) while ownedItemFlags[]
 * always stays in struct CustomSaveData so toggling OFF <-> ON never changes
 * SaveBlock3 layout or breaks .sav compatibility.
 * New Game and v1 migrations default to CUSTOM_OWNED_ITEMS_MODE_ON; v2 -> v3
 * migrations preserve the previously saved mode bit.
 */
enum CustomOwnedItemsMode
{
    CUSTOM_OWNED_ITEMS_MODE_OFF = 0, /* Vanilla item behavior */
    CUSTOM_OWNED_ITEMS_MODE_ON = 1,  /* Infinite 1-bit ownership mode (default) */
};

struct CustomSaveData
{
    /*0x00*/ u32 magic;                                         /* CUSTOM_SAVE_MAGIC ("PTC1") */
    /*0x04*/ u16 version;                                       /* CUSTOM_SAVE_VERSION */
    /*0x06*/ u16 reserved;                                      /* Explicit header padding (0 in v1..v3) */
    /*0x08*/ u8 customFlags[CUSTOM_SAVE_FLAG_BYTES];            /* 128 persistent C-owned custom bit flags */
    /*0x18*/ u8 ownedItemFlags[CUSTOM_SAVE_OWNED_ITEM_BYTES];   /* 896 persistent 1-bit infinite-item ownership flags (v2: 512, v3: 896) */
};

#ifdef STATIC_ASSERT
STATIC_ASSERT(sizeof(struct CustomSaveData) == 136, CustomSaveDataAbiSize);
STATIC_ASSERT((sizeof(struct CustomSaveData) % 4) == 0, CustomSaveDataAlign4);
#endif

/*
 * Resets gSaveBlock3Ptr->custom to clean defaults for CUSTOM_SAVE_VERSION.
 *
 * Preconditions:
 *   gSaveBlock3Ptr points to valid SaveBlock3 storage (initialized in EWRAM/IWRAM).
 * Postconditions:
 *   All bytes of gSaveBlock3Ptr->custom are zeroed except magic == CUSTOM_SAVE_MAGIC,
 *   version == CUSTOM_SAVE_VERSION, and CustomSave_GetOwnedItemsMode() == CUSTOM_OWNED_ITEMS_MODE_ON.
 */
void CustomSave_InitDefaults(void);

/*
 * Validates and migrates gSaveBlock3Ptr->custom immediately after loading a save slot.
 *
 * Behavior:
 *   - Keeps loaded fields intact when magic == CUSTOM_SAVE_MAGIC and
 *     version == CUSTOM_SAVE_VERSION.
 *   - Migrates v1 saves in place through v2 -> v3: preserves customFlags bits 1..127,
 *     enables default CUSTOM_OWNED_ITEMS_MODE_ON on bit 0, zeroes ownedItemFlags[0..111],
 *     and sets version = 3.
 *   - Migrates v2 saves in place to v3: preserves customFlags[0..15] (including saved
 *     mode toggle) and ownedItemFlags[0..63], zeroes appended ownedItemFlags[64..111],
 *     and sets version = 3.
 *   - Resets to clean defaults via CustomSave_InitDefaults() when magic does not
 *     match (including pre-CustomSaveData saves whose SaveBlock3 tail is zeroed),
 *     when version == 0, or when version exceeds CUSTOM_SAVE_VERSION.
 * Preconditions:
 *   SaveBlock3 bytes from a valid save slot have been copied into gSaveblock3.
 * Postconditions:
 *   CustomSave_IsValid() is TRUE.
 */
void CustomSave_OnLoad(void);

/*
 * Checks whether gSaveBlock3Ptr->custom holds the expected magic and current version.
 *
 * Returns:
 *   TRUE if magic == CUSTOM_SAVE_MAGIC and version == CUSTOM_SAVE_VERSION;
 *   FALSE otherwise (uninitialized, legacy unmigrated, or corrupted header).
 */
bool32 CustomSave_IsValid(void);

/*
 * Reads a persistent custom bit flag stored in gSaveBlock3Ptr->custom.customFlags.
 *
 * Params:
 *   flagId - Zero-based flag index in [0, CUSTOM_SAVE_FLAG_COUNT).
 * Returns:
 *   TRUE if flagId is in range and its bit is set; FALSE if unset or out of range.
 * Preconditions:
 *   CustomSave_InitDefaults() or CustomSave_OnLoad() has initialized custom data.
 */
bool32 CustomSave_GetFlag(u16 flagId);

/*
 * Sets a persistent custom bit flag in gSaveBlock3Ptr->custom.customFlags.
 *
 * Params:
 *   flagId - Zero-based flag index in [0, CUSTOM_SAVE_FLAG_COUNT).
 *   Out-of-range indices are ignored safely without writing memory.
 * Preconditions:
 *   CustomSave_InitDefaults() or CustomSave_OnLoad() has initialized custom data.
 * Postconditions:
 *   If flagId < CUSTOM_SAVE_FLAG_COUNT, CustomSave_GetFlag(flagId) == TRUE.
 */
void CustomSave_SetFlag(u16 flagId);

/*
 * Clears a persistent custom bit flag in gSaveBlock3Ptr->custom.customFlags.
 *
 * Params:
 *   flagId - Zero-based flag index in [0, CUSTOM_SAVE_FLAG_COUNT).
 *   Out-of-range indices are ignored safely without writing memory.
 * Preconditions:
 *   CustomSave_InitDefaults() or CustomSave_OnLoad() has initialized custom data.
 * Postconditions:
 *   If flagId < CUSTOM_SAVE_FLAG_COUNT, CustomSave_GetFlag(flagId) == FALSE.
 */
void CustomSave_ClearFlag(u16 flagId);

/*
 * Checks whether an infinite/non-consumable item slot is owned.
 *
 * Params:
 *   ownedItemId - Bit index in [0, CUSTOM_SAVE_OWNED_ITEM_COUNT).
 * Returns:
 *   TRUE if ownedItemId is in range and marked owned; FALSE if unowned or out of range.
 * Preconditions:
 *   CustomSave_InitDefaults() or CustomSave_OnLoad() has initialized custom data.
 */
bool32 CustomSave_HasOwnedItem(u16 ownedItemId);

/*
 * Marks an infinite/non-consumable item slot as owned.
 *
 * Params:
 *   ownedItemId - Bit index in [0, CUSTOM_SAVE_OWNED_ITEM_COUNT).
 *   Out-of-range indices are ignored safely without writing memory.
 * Preconditions:
 *   CustomSave_InitDefaults() or CustomSave_OnLoad() has initialized custom data.
 * Postconditions:
 *   If ownedItemId < CUSTOM_SAVE_OWNED_ITEM_COUNT, CustomSave_HasOwnedItem(ownedItemId) == TRUE.
 */
void CustomSave_GrantOwnedItem(u16 ownedItemId);

/*
 * Clears ownership for an infinite/non-consumable item slot.
 *
 * Params:
 *   ownedItemId - Bit index in [0, CUSTOM_SAVE_OWNED_ITEM_COUNT).
 *   Out-of-range indices are ignored safely without writing memory.
 * Preconditions:
 *   CustomSave_InitDefaults() or CustomSave_OnLoad() has initialized custom data.
 * Postconditions:
 *   If ownedItemId < CUSTOM_SAVE_OWNED_ITEM_COUNT, CustomSave_HasOwnedItem(ownedItemId) == FALSE.
 */
void CustomSave_RevokeOwnedItem(u16 ownedItemId);

/*
 * Clears every bit in gSaveBlock3Ptr->custom.ownedItemFlags without touching customFlags.
 *
 * Preconditions:
 *   CustomSave_InitDefaults() or CustomSave_OnLoad() has initialized custom data.
 * Postconditions:
 *   CustomSave_CountOwnedItems() == 0; magic, version, and customFlags are unchanged.
 */
void CustomSave_ClearAllOwnedItems(void);

/*
 * Counts how many infinite/non-consumable item slots are currently marked owned.
 *
 * Returns:
 *   Number of set bits across gSaveBlock3Ptr->custom.ownedItemFlags in [0, CUSTOM_SAVE_OWNED_ITEM_COUNT].
 * Preconditions:
 *   CustomSave_InitDefaults() or CustomSave_OnLoad() has initialized custom data.
 */
u16 CustomSave_CountOwnedItems(void);

/*
 * Returns the runtime infinite-item mode stored in customFlags bit 0.
 *
 * Returns:
 *   CUSTOM_OWNED_ITEMS_MODE_ON if enabled; CUSTOM_OWNED_ITEMS_MODE_OFF otherwise.
 * Preconditions:
 *   CustomSave_InitDefaults() or CustomSave_OnLoad() has initialized custom data.
 */
enum CustomOwnedItemsMode CustomSave_GetOwnedItemsMode(void);

/*
 * Sets the runtime infinite-item mode in customFlags bit 0 without altering
 * ownedItemFlags[] contents or SaveBlock3 layout.
 *
 * Params:
 *   mode - CUSTOM_OWNED_ITEMS_MODE_OFF (0) or CUSTOM_OWNED_ITEMS_MODE_ON (1).
 *          Any non-zero value enables the mode; 0 disables it.
 * Preconditions:
 *   CustomSave_InitDefaults() or CustomSave_OnLoad() has initialized custom data.
 * Postconditions:
 *   CustomSave_GetOwnedItemsMode() reflects the requested mode while preserving
 *   all bits inside ownedItemFlags[].
 */
void CustomSave_SetOwnedItemsMode(enum CustomOwnedItemsMode mode);

#endif // GUARD_CUSTOM_SAVE_DATA_H

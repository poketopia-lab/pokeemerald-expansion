#include "global.h"

static bool32 GetBit(const u8 *bitset, u16 bitCount, u16 index)
{
    // Guard out-of-range indices so callers never read past the bitset buffer.
    if (index >= bitCount)
        return FALSE;

    // Return TRUE iff the bit for index is set.
    return (bitset[index >> 3] & (u8)(1u << (index & 7u))) != 0;
}

static void SetBit(u8 *bitset, u16 bitCount, u16 index)
{
    // Guard out-of-range indices so callers never write past the bitset buffer.
    if (index >= bitCount)
        return;

    // Set the target bit inside the caller-supplied bitset.
    bitset[index >> 3] |= (u8)(1u << (index & 7u));
}

static void ClearBit(u8 *bitset, u16 bitCount, u16 index)
{
    // Guard out-of-range indices so callers never write past the bitset buffer.
    if (index >= bitCount)
        return;

    // Clear the target bit inside the caller-supplied bitset.
    bitset[index >> 3] &= (u8)(~(1u << (index & 7u)));
}

void CustomSave_InitDefaults(void)
{
    struct CustomSaveData *data = &gSaveBlock3Ptr->custom;

    // Zero the entire custom payload before stamping header and enabling default ON mode.
    memset(data, 0, sizeof(*data));
    data->magic = CUSTOM_SAVE_MAGIC;
    data->version = CUSTOM_SAVE_VERSION;
    CustomSave_SetOwnedItemsMode(CUSTOM_OWNED_ITEMS_MODE_ON);
}

void CustomSave_OnLoad(void)
{
    struct CustomSaveData *data = &gSaveBlock3Ptr->custom;

    // Unrecognized magic means either a pre-CustomSaveData .sav (zero-filled tail)
    // or corrupted SaveBlock3 chunk bytes; reset safely to current defaults.
    if (data->magic != CUSTOM_SAVE_MAGIC)
    {
        CustomSave_InitDefaults();
        return;
    }

    // Dispatch by saved schema version using stepwise [[fallthrough]] migrations.
    switch (data->version)
    {
    case 1:
        // v1 -> v2: zero the initial 64-byte ownership range and apply default ON mode
        // (bit 0 was unallocated in v1) while preserving customFlags bits 1..127.
        memset(data->ownedItemFlags, 0, CUSTOM_SAVE_OWNED_ITEM_V2_BYTES);
        CustomSave_SetOwnedItemsMode(CUSTOM_OWNED_ITEMS_MODE_ON);
        data->version = 2u;
        [[fallthrough]];
    case 2:
        // v2 -> v3: preserve customFlags (including saved mode toggle) and v2
        // ownedItemFlags[0..63], while explicitly zeroing newly appended [64..111].
        memset(&data->ownedItemFlags[CUSTOM_SAVE_OWNED_ITEM_V2_BYTES],
               0,
               CUSTOM_SAVE_OWNED_ITEM_BYTES - CUSTOM_SAVE_OWNED_ITEM_V2_BYTES);
        data->version = 3u;
        [[fallthrough]];
    case CUSTOM_SAVE_VERSION:
        // Current schema version (v3); preserve all loaded custom fields intact.
        break;
    case 0:
    default:
        // Reject uninitialized (0), unsupported, or newer-than-build schema versions.
        CustomSave_InitDefaults();
        break;
    }
}

bool32 CustomSave_IsValid(void)
{
    const struct CustomSaveData *data = &gSaveBlock3Ptr->custom;

    // Valid only when both magic and current schema version match.
    return data->magic == CUSTOM_SAVE_MAGIC && data->version == CUSTOM_SAVE_VERSION;
}

bool32 CustomSave_GetFlag(u16 flagId)
{
    // Read flagId from customFlags (returns FALSE if out of range).
    return GetBit(gSaveBlock3Ptr->custom.customFlags, CUSTOM_SAVE_FLAG_COUNT, flagId);
}

void CustomSave_SetFlag(u16 flagId)
{
    // Set flagId in customFlags (no-op if out of range).
    SetBit(gSaveBlock3Ptr->custom.customFlags, CUSTOM_SAVE_FLAG_COUNT, flagId);
}

void CustomSave_ClearFlag(u16 flagId)
{
    // Clear flagId in customFlags (no-op if out of range).
    ClearBit(gSaveBlock3Ptr->custom.customFlags, CUSTOM_SAVE_FLAG_COUNT, flagId);
}

bool32 CustomSave_HasOwnedItem(u16 ownedItemId)
{
    // Read ownedItemId from ownedItemFlags (returns FALSE if out of range).
    return GetBit(gSaveBlock3Ptr->custom.ownedItemFlags, CUSTOM_SAVE_OWNED_ITEM_COUNT, ownedItemId);
}

void CustomSave_GrantOwnedItem(u16 ownedItemId)
{
    // Mark ownedItemId as owned in ownedItemFlags (no-op if out of range).
    SetBit(gSaveBlock3Ptr->custom.ownedItemFlags, CUSTOM_SAVE_OWNED_ITEM_COUNT, ownedItemId);
}

void CustomSave_RevokeOwnedItem(u16 ownedItemId)
{
    // Clear ownedItemId ownership in ownedItemFlags (no-op if out of range).
    ClearBit(gSaveBlock3Ptr->custom.ownedItemFlags, CUSTOM_SAVE_OWNED_ITEM_COUNT, ownedItemId);
}

void CustomSave_ClearAllOwnedItems(void)
{
    // Clear only ownedItemFlags so customFlags and header remain intact.
    memset(gSaveBlock3Ptr->custom.ownedItemFlags, 0, sizeof(gSaveBlock3Ptr->custom.ownedItemFlags));
}

u16 CustomSave_CountOwnedItems(void)
{
    const u8 *bytes = gSaveBlock3Ptr->custom.ownedItemFlags;
    u16 count = 0;
    u32 i;

    // Count set bits byte by byte across ownedItemFlags.
    for (i = 0; i < CUSTOM_SAVE_OWNED_ITEM_BYTES; i++)
    {
        u8 v = bytes[i];
        while (v != 0)
        {
            v &= (u8)(v - 1u);
            count++;
        }
    }

    // Total number of owned items in [0, CUSTOM_SAVE_OWNED_ITEM_COUNT].
    return count;
}

enum CustomOwnedItemsMode CustomSave_GetOwnedItemsMode(void)
{
    // Stored as bit 0 of customFlags so toggling never changes SaveBlock3 layout.
    if (CustomSave_GetFlag(CUSTOM_SAVE_FLAG_OWNED_ITEMS_MODE))
        return CUSTOM_OWNED_ITEMS_MODE_ON;

    return CUSTOM_OWNED_ITEMS_MODE_OFF;
}

void CustomSave_SetOwnedItemsMode(enum CustomOwnedItemsMode mode)
{
    // Toggle only the mode bit; ownedItemFlags[] is preserved across OFF <-> ON switches.
    if (mode != CUSTOM_OWNED_ITEMS_MODE_OFF)
        CustomSave_SetFlag(CUSTOM_SAVE_FLAG_OWNED_ITEMS_MODE);
    else
        CustomSave_ClearFlag(CUSTOM_SAVE_FLAG_OWNED_ITEMS_MODE);
}

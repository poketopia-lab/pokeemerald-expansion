#include "global.h"

void CustomSave_InitDefaults(void)
{
    struct CustomSaveData *data = &gSaveBlock3Ptr->custom;

    // Zero the entire custom payload (including reserved bytes and customFlags) before stamping the header.
    memset(data, 0, sizeof(*data));
    data->magic = CUSTOM_SAVE_MAGIC;
    data->version = CUSTOM_SAVE_VERSION;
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

    // Dispatch by saved schema version. Future schema upgrades add sequential
    // `case 1:` -> `case 2:` migration steps with [[fallthrough]] before
    // reaching CUSTOM_SAVE_VERSION.
    switch (data->version)
    {
    case CUSTOM_SAVE_VERSION:
        // Current schema version; preserve all loaded custom fields intact.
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
    u32 byteIdx;
    u8 bitMask;

    // Guard out-of-range flag IDs so callers never read past customFlags.
    if (flagId >= CUSTOM_SAVE_FLAG_COUNT)
        return FALSE;

    // Locate the byte and bit corresponding to flagId.
    byteIdx = flagId >> 3;
    bitMask = (u8)(1u << (flagId & 7u));

    // Return TRUE iff the target bit is set; FALSE when unset (or out of range above).
    return (gSaveBlock3Ptr->custom.customFlags[byteIdx] & bitMask) != 0;
}

void CustomSave_SetFlag(u16 flagId)
{
    u32 byteIdx;
    u8 bitMask;

    // Guard out-of-range flag IDs so callers never write past customFlags.
    if (flagId >= CUSTOM_SAVE_FLAG_COUNT)
        return;

    // Set the target bit inside customFlags.
    byteIdx = flagId >> 3;
    bitMask = (u8)(1u << (flagId & 7u));
    gSaveBlock3Ptr->custom.customFlags[byteIdx] |= bitMask;
}

void CustomSave_ClearFlag(u16 flagId)
{
    u32 byteIdx;
    u8 bitMask;

    // Guard out-of-range flag IDs so callers never write past customFlags.
    if (flagId >= CUSTOM_SAVE_FLAG_COUNT)
        return;

    // Clear the target bit inside customFlags.
    byteIdx = flagId >> 3;
    bitMask = (u8)(1u << (flagId & 7u));
    gSaveBlock3Ptr->custom.customFlags[byteIdx] &= (u8)(~bitMask);
}

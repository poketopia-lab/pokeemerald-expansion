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
 *   CUSTOM_SAVE_VERSION therefore preserves prior saves cleanly instead of
 *   requiring a large speculative reserved array in EWRAM today.
 * - Keep v1 within sector 0 (SaveBlock3 <= 116 bytes) so both SAVE_NORMAL and
 *   SAVE_LINK (sectors 0..4) persist the full container.
 */
#define CUSTOM_SAVE_MAGIC       0x31435450u /* "PTC1" in little-endian */
#define CUSTOM_SAVE_VERSION     1u

#define CUSTOM_SAVE_FLAG_BYTES  16u
#define CUSTOM_SAVE_FLAG_COUNT  (CUSTOM_SAVE_FLAG_BYTES * 8u)

struct CustomSaveData
{
    /*0x00*/ u32 magic;                              /* CUSTOM_SAVE_MAGIC ("PTC1") */
    /*0x04*/ u16 version;                            /* CUSTOM_SAVE_VERSION */
    /*0x06*/ u16 reserved;                           /* Explicit header padding (0 in v1) */
    /*0x08*/ u8 customFlags[CUSTOM_SAVE_FLAG_BYTES]; /* 128 persistent C-owned custom bit flags */
};

#ifdef STATIC_ASSERT
STATIC_ASSERT(sizeof(struct CustomSaveData) == 24, CustomSaveDataAbiSize);
STATIC_ASSERT((sizeof(struct CustomSaveData) % 4) == 0, CustomSaveDataAlign4);
#endif

/*
 * Resets gSaveBlock3Ptr->custom to clean defaults for CUSTOM_SAVE_VERSION.
 *
 * Preconditions:
 *   gSaveBlock3Ptr points to valid SaveBlock3 storage (initialized in EWRAM/IWRAM).
 * Postconditions:
 *   All bytes of gSaveBlock3Ptr->custom are zeroed, magic == CUSTOM_SAVE_MAGIC,
 *   and version == CUSTOM_SAVE_VERSION.
 */
void CustomSave_InitDefaults(void);

/*
 * Validates and migrates gSaveBlock3Ptr->custom immediately after loading a save slot.
 *
 * Behavior:
 *   - Keeps loaded fields intact when magic == CUSTOM_SAVE_MAGIC and
 *     version == CUSTOM_SAVE_VERSION.
 *   - Runs stepwise migration in switch(data->version) for supported older versions.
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

#endif // GUARD_CUSTOM_SAVE_DATA_H

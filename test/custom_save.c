#include "global.h"
#include "load_save.h"
#include "save.h"
#include "test/test.h"

TEST("CustomSaveData layout matches ABI and fits SaveBlock3")
{
    EXPECT_EQ(sizeof(struct CustomSaveData), 24);
    EXPECT_EQ(sizeof(struct CustomSaveData) % 4, 0);
    EXPECT_EQ(offsetof(struct CustomSaveData, magic), 0);
    EXPECT_EQ(offsetof(struct CustomSaveData, version), 4);
    EXPECT_EQ(offsetof(struct CustomSaveData, reserved), 6);
    EXPECT_EQ(offsetof(struct CustomSaveData, customFlags), 8);

    // SaveBlock3 must fit within 14 * 116-byte flash chunks and keep even/4-byte alignment for CpuFill16.
    EXPECT_LE(sizeof(struct SaveBlock3), SAVE_BLOCK_3_CHUNK_SIZE * NUM_SECTORS_PER_SLOT);
    EXPECT_EQ(sizeof(struct SaveBlock3) % 2, 0);
    EXPECT_EQ(sizeof(struct SaveBlock3) % 4, 0);
}

TEST("CustomSave_InitDefaults and ClearSav3 initialize v1 header and clear flags")
{
    u16 i;

    memset(&gSaveBlock3Ptr->custom, 0xFF, sizeof(gSaveBlock3Ptr->custom));
    EXPECT_EQ(CustomSave_IsValid(), FALSE);

    CustomSave_InitDefaults();
    EXPECT_EQ(gSaveBlock3Ptr->custom.magic, CUSTOM_SAVE_MAGIC);
    EXPECT_EQ(gSaveBlock3Ptr->custom.version, CUSTOM_SAVE_VERSION);
    EXPECT_EQ(gSaveBlock3Ptr->custom.reserved, 0);
    EXPECT_EQ(CustomSave_IsValid(), TRUE);
    for (i = 0; i < CUSTOM_SAVE_FLAG_COUNT; i++)
        EXPECT_EQ(CustomSave_GetFlag(i), FALSE);

    // ClearSav3 must clear upstream SaveBlock3 fields and re-stamp CustomSaveData defaults.
    gSaveBlock3Ptr->dexNavChain = 42;
    memset(&gSaveBlock3Ptr->custom, 0xAA, sizeof(gSaveBlock3Ptr->custom));
    ClearSav3();
    EXPECT_EQ(gSaveBlock3Ptr->dexNavChain, 0);
    EXPECT_EQ(gSaveBlock3Ptr->custom.magic, CUSTOM_SAVE_MAGIC);
    EXPECT_EQ(gSaveBlock3Ptr->custom.version, CUSTOM_SAVE_VERSION);
    EXPECT_EQ(gSaveBlock3Ptr->custom.reserved, 0);
    EXPECT_EQ(CustomSave_IsValid(), TRUE);
    for (i = 0; i < CUSTOM_SAVE_FLAG_COUNT; i++)
        EXPECT_EQ(CustomSave_GetFlag(i), FALSE);
}

TEST("CustomSave_OnLoad preserves valid v1 data")
{
    CustomSave_InitDefaults();
    CustomSave_SetFlag(0);
    CustomSave_SetFlag(7);
    CustomSave_SetFlag(8);
    CustomSave_SetFlag(63);
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_COUNT - 1);

    CustomSave_OnLoad();

    EXPECT_EQ(CustomSave_IsValid(), TRUE);
    EXPECT_EQ(gSaveBlock3Ptr->custom.magic, CUSTOM_SAVE_MAGIC);
    EXPECT_EQ(gSaveBlock3Ptr->custom.version, CUSTOM_SAVE_VERSION);
    EXPECT_EQ(CustomSave_GetFlag(0), TRUE);
    EXPECT_EQ(CustomSave_GetFlag(1), FALSE);
    EXPECT_EQ(CustomSave_GetFlag(6), FALSE);
    EXPECT_EQ(CustomSave_GetFlag(7), TRUE);
    EXPECT_EQ(CustomSave_GetFlag(8), TRUE);
    EXPECT_EQ(CustomSave_GetFlag(9), FALSE);
    EXPECT_EQ(CustomSave_GetFlag(63), TRUE);
    EXPECT_EQ(CustomSave_GetFlag(64), FALSE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_COUNT - 2), FALSE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_COUNT - 1), TRUE);
}

TEST("CustomSave_OnLoad safely reinitializes zeroed, corrupt magic, zero version, and future version data")
{
    // Case 1: All-zero SaveBlock3 tail (matches pre-CustomSaveData saves from savepoint/06 and earlier).
    memset(&gSaveBlock3Ptr->custom, 0, sizeof(gSaveBlock3Ptr->custom));
    EXPECT_EQ(CustomSave_IsValid(), FALSE);
    CustomSave_OnLoad();
    EXPECT_EQ(CustomSave_IsValid(), TRUE);
    EXPECT_EQ(gSaveBlock3Ptr->custom.magic, CUSTOM_SAVE_MAGIC);
    EXPECT_EQ(gSaveBlock3Ptr->custom.version, CUSTOM_SAVE_VERSION);
    EXPECT_EQ(gSaveBlock3Ptr->custom.reserved, 0);

    // Case 2: Corrupted magic with dirty payload bytes.
    CustomSave_SetFlag(12);
    gSaveBlock3Ptr->custom.reserved = 0x1234;
    gSaveBlock3Ptr->custom.magic = 0xDEADBEEFu;
    EXPECT_EQ(CustomSave_IsValid(), FALSE);
    CustomSave_OnLoad();
    EXPECT_EQ(CustomSave_IsValid(), TRUE);
    EXPECT_EQ(gSaveBlock3Ptr->custom.magic, CUSTOM_SAVE_MAGIC);
    EXPECT_EQ(gSaveBlock3Ptr->custom.version, CUSTOM_SAVE_VERSION);
    EXPECT_EQ(gSaveBlock3Ptr->custom.reserved, 0);
    EXPECT_EQ(CustomSave_GetFlag(12), FALSE);

    // Case 3: Valid magic with uninitialized version 0.
    CustomSave_SetFlag(33);
    gSaveBlock3Ptr->custom.version = 0;
    EXPECT_EQ(CustomSave_IsValid(), FALSE);
    CustomSave_OnLoad();
    EXPECT_EQ(CustomSave_IsValid(), TRUE);
    EXPECT_EQ(gSaveBlock3Ptr->custom.version, CUSTOM_SAVE_VERSION);
    EXPECT_EQ(CustomSave_GetFlag(33), FALSE);

    // Case 4: Valid magic with unsupported future schema version.
    CustomSave_SetFlag(99);
    gSaveBlock3Ptr->custom.version = CUSTOM_SAVE_VERSION + 1;
    EXPECT_EQ(CustomSave_IsValid(), FALSE);
    CustomSave_OnLoad();
    EXPECT_EQ(CustomSave_IsValid(), TRUE);
    EXPECT_EQ(gSaveBlock3Ptr->custom.version, CUSTOM_SAVE_VERSION);
    EXPECT_EQ(CustomSave_GetFlag(99), FALSE);
}

TEST("CustomSave flag API sets, clears, reads in-range bits and guards out-of-range IDs")
{
    u16 i;

    CustomSave_InitDefaults();

    // Set every valid flag and verify all bits read TRUE.
    for (i = 0; i < CUSTOM_SAVE_FLAG_COUNT; i++)
        CustomSave_SetFlag(i);
    for (i = 0; i < CUSTOM_SAVE_FLAG_COUNT; i++)
        EXPECT_EQ(CustomSave_GetFlag(i), TRUE);

    // Clear even flags and confirm odd flags stay unaffected across byte boundaries.
    for (i = 0; i < CUSTOM_SAVE_FLAG_COUNT; i += 2)
        CustomSave_ClearFlag(i);
    for (i = 0; i < CUSTOM_SAVE_FLAG_COUNT; i++)
        EXPECT_EQ(CustomSave_GetFlag(i), (i & 1u) != 0);

    // Clear remaining odd flags.
    for (i = 1; i < CUSTOM_SAVE_FLAG_COUNT; i += 2)
        CustomSave_ClearFlag(i);
    for (i = 0; i < CUSTOM_SAVE_FLAG_COUNT; i++)
        EXPECT_EQ(CustomSave_GetFlag(i), FALSE);

    // Out-of-range IDs must be harmless no-ops and always read FALSE.
    CustomSave_SetFlag(0);
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_COUNT);
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_COUNT + 1);
    CustomSave_SetFlag(0xFFFFu);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_COUNT), FALSE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_COUNT + 1), FALSE);
    EXPECT_EQ(CustomSave_GetFlag(0xFFFFu), FALSE);

    CustomSave_ClearFlag(CUSTOM_SAVE_FLAG_COUNT);
    CustomSave_ClearFlag(0xFFFFu);
    EXPECT_EQ(CustomSave_IsValid(), TRUE);
    EXPECT_EQ(CustomSave_GetFlag(0), TRUE);
}

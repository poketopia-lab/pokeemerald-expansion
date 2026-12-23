#include "global.h"
#include "load_save.h"
#include "save.h"
#include "test/test.h"

TEST("CustomSaveData v3 layout matches ABI and fits SAVE_LINK sectors of SaveBlock3")
{
    EXPECT_EQ(sizeof(struct CustomSaveData), 136);
    EXPECT_EQ(sizeof(struct CustomSaveData) % 4, 0);
    EXPECT_EQ(offsetof(struct CustomSaveData, magic), 0);
    EXPECT_EQ(offsetof(struct CustomSaveData, version), 4);
    EXPECT_EQ(offsetof(struct CustomSaveData, reserved), 6);
    EXPECT_EQ(offsetof(struct CustomSaveData, customFlags), 8);
    EXPECT_EQ(offsetof(struct CustomSaveData, ownedItemFlags), 24);

    // SaveBlock3 must fit within 14 * 116-byte chunks, stay within SAVE_LINK sectors 0..4
    // (580 B) for full link/frontier persistence, and keep even/4-byte alignment for CpuFill16.
    EXPECT_LE(sizeof(struct SaveBlock3), SAVE_BLOCK_3_CHUNK_SIZE * NUM_SECTORS_PER_SLOT);
    EXPECT_LE(sizeof(struct SaveBlock3), SAVE_BLOCK_3_CHUNK_SIZE * 5);
    EXPECT_EQ(sizeof(struct SaveBlock3) % 2, 0);
    EXPECT_EQ(sizeof(struct SaveBlock3) % 4, 0);
}

TEST("CustomSave_InitDefaults and ClearSav3 initialize v3 header, default ON mode, and clear bitsets")
{
    u16 i;

    memset(&gSaveBlock3Ptr->custom, 0xFF, sizeof(gSaveBlock3Ptr->custom));
    EXPECT_EQ(CustomSave_IsValid(), FALSE);

    CustomSave_InitDefaults();
    EXPECT_EQ(gSaveBlock3Ptr->custom.magic, CUSTOM_SAVE_MAGIC);
    EXPECT_EQ(gSaveBlock3Ptr->custom.version, CUSTOM_SAVE_VERSION);
    EXPECT_EQ(gSaveBlock3Ptr->custom.reserved, 0);
    EXPECT_EQ(CustomSave_IsValid(), TRUE);
    EXPECT_EQ(CustomSave_GetOwnedItemsMode(), CUSTOM_OWNED_ITEMS_MODE_ON);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_OWNED_ITEMS_MODE), TRUE);
    EXPECT_EQ(CustomSave_CountOwnedItems(), 0);
    for (i = 1; i < CUSTOM_SAVE_FLAG_COUNT; i++)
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
    EXPECT_EQ(CustomSave_GetOwnedItemsMode(), CUSTOM_OWNED_ITEMS_MODE_ON);
    EXPECT_EQ(CustomSave_CountOwnedItems(), 0);
    for (i = 1; i < CUSTOM_SAVE_FLAG_COUNT; i++)
        EXPECT_EQ(CustomSave_GetFlag(i), FALSE);
}

TEST("CustomSave_OnLoad preserves valid v3 data across full 896-bit range")
{
    CustomSave_InitDefaults();
    CustomSave_SetFlag(0);
    CustomSave_SetFlag(7);
    CustomSave_SetFlag(8);
    CustomSave_SetFlag(63);
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_COUNT - 1);

    CustomSave_GrantOwnedItem(0);
    CustomSave_GrantOwnedItem(7);
    CustomSave_GrantOwnedItem(255);
    CustomSave_GrantOwnedItem(511);
    CustomSave_GrantOwnedItem(512);
    CustomSave_GrantOwnedItem(CUSTOM_SAVE_OWNED_ITEM_COUNT - 1);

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

    EXPECT_EQ(CustomSave_CountOwnedItems(), 6);
    EXPECT_EQ(CustomSave_HasOwnedItem(0), TRUE);
    EXPECT_EQ(CustomSave_HasOwnedItem(1), FALSE);
    EXPECT_EQ(CustomSave_HasOwnedItem(7), TRUE);
    EXPECT_EQ(CustomSave_HasOwnedItem(255), TRUE);
    EXPECT_EQ(CustomSave_HasOwnedItem(511), TRUE);
    EXPECT_EQ(CustomSave_HasOwnedItem(512), TRUE);
    EXPECT_EQ(CustomSave_HasOwnedItem(513), FALSE);
    EXPECT_EQ(CustomSave_HasOwnedItem(CUSTOM_SAVE_OWNED_ITEM_COUNT - 2), FALSE);
    EXPECT_EQ(CustomSave_HasOwnedItem(CUSTOM_SAVE_OWNED_ITEM_COUNT - 1), TRUE);
}

TEST("CustomSave_OnLoad migrates v1 saves to v3 enabling default ON mode and clearing ownedItemFlags")
{
    u16 i;

    CustomSave_InitDefaults();
    // Simulate a v1 save (bit 0 unset, flags 42 & 127 set) with dirty bytes beyond 24-byte v1 struct.
    gSaveBlock3Ptr->custom.version = 1;
    CustomSave_ClearFlag(0);
    CustomSave_SetFlag(42);
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_COUNT - 1);
    memset(gSaveBlock3Ptr->custom.ownedItemFlags, 0xFF, sizeof(gSaveBlock3Ptr->custom.ownedItemFlags));

    EXPECT_EQ(CustomSave_IsValid(), FALSE);
    CustomSave_OnLoad();

    EXPECT_EQ(CustomSave_IsValid(), TRUE);
    EXPECT_EQ(gSaveBlock3Ptr->custom.magic, CUSTOM_SAVE_MAGIC);
    EXPECT_EQ(gSaveBlock3Ptr->custom.version, CUSTOM_SAVE_VERSION);
    EXPECT_EQ(CustomSave_GetOwnedItemsMode(), CUSTOM_OWNED_ITEMS_MODE_ON);
    EXPECT_EQ(CustomSave_GetFlag(42), TRUE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_COUNT - 1), TRUE);
    EXPECT_EQ(CustomSave_GetFlag(1), FALSE);
    EXPECT_EQ(CustomSave_CountOwnedItems(), 0);
    for (i = 0; i < CUSTOM_SAVE_OWNED_ITEM_COUNT; i++)
        EXPECT_EQ(CustomSave_HasOwnedItem(i), FALSE);
}

TEST("CustomSave_OnLoad migrates v2 saves to v3 preserving mode and v2 bits while zeroing tail")
{
    u16 i;

    CustomSave_InitDefaults();
    // Simulate a v2 save with explicit OFF mode, v2 owned bits set, and dirty tail [64..111].
    gSaveBlock3Ptr->custom.version = 2;
    CustomSave_SetOwnedItemsMode(CUSTOM_OWNED_ITEMS_MODE_OFF);
    CustomSave_SetFlag(17);
    CustomSave_GrantOwnedItem(3);
    CustomSave_GrantOwnedItem(511);
    memset(&gSaveBlock3Ptr->custom.ownedItemFlags[CUSTOM_SAVE_OWNED_ITEM_V2_BYTES],
           0xFF,
           CUSTOM_SAVE_OWNED_ITEM_BYTES - CUSTOM_SAVE_OWNED_ITEM_V2_BYTES);

    EXPECT_EQ(CustomSave_IsValid(), FALSE);
    CustomSave_OnLoad();

    EXPECT_EQ(CustomSave_IsValid(), TRUE);
    EXPECT_EQ(gSaveBlock3Ptr->custom.magic, CUSTOM_SAVE_MAGIC);
    EXPECT_EQ(gSaveBlock3Ptr->custom.version, CUSTOM_SAVE_VERSION);
    EXPECT_EQ(CustomSave_GetOwnedItemsMode(), CUSTOM_OWNED_ITEMS_MODE_OFF);
    EXPECT_EQ(CustomSave_GetFlag(17), TRUE);
    EXPECT_EQ(CustomSave_HasOwnedItem(3), TRUE);
    EXPECT_EQ(CustomSave_HasOwnedItem(511), TRUE);
    EXPECT_EQ(CustomSave_CountOwnedItems(), 2);
    for (i = CUSTOM_SAVE_OWNED_ITEM_V2_BYTES * 8u; i < CUSTOM_SAVE_OWNED_ITEM_COUNT; i++)
        EXPECT_EQ(CustomSave_HasOwnedItem(i), FALSE);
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
    EXPECT_EQ(CustomSave_GetOwnedItemsMode(), CUSTOM_OWNED_ITEMS_MODE_ON);
    EXPECT_EQ(CustomSave_CountOwnedItems(), 0);

    // Case 2: Corrupted magic with dirty payload bytes.
    CustomSave_SetFlag(12);
    CustomSave_GrantOwnedItem(55);
    gSaveBlock3Ptr->custom.reserved = 0x1234;
    gSaveBlock3Ptr->custom.magic = 0xDEADBEEFu;
    EXPECT_EQ(CustomSave_IsValid(), FALSE);
    CustomSave_OnLoad();
    EXPECT_EQ(CustomSave_IsValid(), TRUE);
    EXPECT_EQ(gSaveBlock3Ptr->custom.magic, CUSTOM_SAVE_MAGIC);
    EXPECT_EQ(gSaveBlock3Ptr->custom.version, CUSTOM_SAVE_VERSION);
    EXPECT_EQ(gSaveBlock3Ptr->custom.reserved, 0);
    EXPECT_EQ(CustomSave_GetFlag(12), FALSE);
    EXPECT_EQ(CustomSave_GetOwnedItemsMode(), CUSTOM_OWNED_ITEMS_MODE_ON);
    EXPECT_EQ(CustomSave_CountOwnedItems(), 0);

    // Case 3: Valid magic with uninitialized version 0.
    CustomSave_SetFlag(33);
    CustomSave_GrantOwnedItem(120);
    gSaveBlock3Ptr->custom.version = 0;
    EXPECT_EQ(CustomSave_IsValid(), FALSE);
    CustomSave_OnLoad();
    EXPECT_EQ(CustomSave_IsValid(), TRUE);
    EXPECT_EQ(gSaveBlock3Ptr->custom.version, CUSTOM_SAVE_VERSION);
    EXPECT_EQ(CustomSave_GetFlag(33), FALSE);
    EXPECT_EQ(CustomSave_GetOwnedItemsMode(), CUSTOM_OWNED_ITEMS_MODE_ON);
    EXPECT_EQ(CustomSave_CountOwnedItems(), 0);

    // Case 4: Valid magic with unsupported future schema version.
    CustomSave_SetFlag(99);
    CustomSave_GrantOwnedItem(700);
    gSaveBlock3Ptr->custom.version = CUSTOM_SAVE_VERSION + 1;
    EXPECT_EQ(CustomSave_IsValid(), FALSE);
    CustomSave_OnLoad();
    EXPECT_EQ(CustomSave_IsValid(), TRUE);
    EXPECT_EQ(gSaveBlock3Ptr->custom.version, CUSTOM_SAVE_VERSION);
    EXPECT_EQ(CustomSave_GetFlag(99), FALSE);
    EXPECT_EQ(CustomSave_GetOwnedItemsMode(), CUSTOM_OWNED_ITEMS_MODE_ON);
    EXPECT_EQ(CustomSave_CountOwnedItems(), 0);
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

    // Out-of-range IDs must be harmless no-ops and never spill into ownedItemFlags.
    CustomSave_SetFlag(0);
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_COUNT);
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_COUNT + 1);
    CustomSave_SetFlag(0xFFFFu);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_COUNT), FALSE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_COUNT + 1), FALSE);
    EXPECT_EQ(CustomSave_GetFlag(0xFFFFu), FALSE);
    EXPECT_EQ(CustomSave_CountOwnedItems(), 0);

    CustomSave_ClearFlag(CUSTOM_SAVE_FLAG_COUNT);
    CustomSave_ClearFlag(0xFFFFu);
    EXPECT_EQ(CustomSave_IsValid(), TRUE);
    EXPECT_EQ(CustomSave_GetFlag(0), TRUE);
}

TEST("CustomSave owned-item API handles full 896-bit range, isolation, count, and bounds")
{
    u16 i;

    CustomSave_InitDefaults();
    CustomSave_SetFlag(5);

    // Grant all 896 slots and confirm count equals CUSTOM_SAVE_OWNED_ITEM_COUNT.
    for (i = 0; i < CUSTOM_SAVE_OWNED_ITEM_COUNT; i++)
        CustomSave_GrantOwnedItem(i);
    EXPECT_EQ(CustomSave_CountOwnedItems(), CUSTOM_SAVE_OWNED_ITEM_COUNT);
    for (i = 0; i < CUSTOM_SAVE_OWNED_ITEM_COUNT; i++)
        EXPECT_EQ(CustomSave_HasOwnedItem(i), TRUE);

    // Revoke even slots and confirm odd slots stay owned across every byte boundary.
    for (i = 0; i < CUSTOM_SAVE_OWNED_ITEM_COUNT; i += 2)
        CustomSave_RevokeOwnedItem(i);
    EXPECT_EQ(CustomSave_CountOwnedItems(), CUSTOM_SAVE_OWNED_ITEM_COUNT / 2);
    for (i = 0; i < CUSTOM_SAVE_OWNED_ITEM_COUNT; i++)
        EXPECT_EQ(CustomSave_HasOwnedItem(i), (i & 1u) != 0);

    // ClearAllOwnedItems must zero only ownedItemFlags, preserving customFlags and header.
    CustomSave_ClearAllOwnedItems();
    EXPECT_EQ(CustomSave_CountOwnedItems(), 0);
    EXPECT_EQ(CustomSave_IsValid(), TRUE);
    EXPECT_EQ(CustomSave_GetFlag(5), TRUE);

    // Granting/revoking out-of-range IDs must be harmless no-ops.
    CustomSave_GrantOwnedItem(3);
    CustomSave_GrantOwnedItem(CUSTOM_SAVE_OWNED_ITEM_COUNT);
    CustomSave_GrantOwnedItem(CUSTOM_SAVE_OWNED_ITEM_COUNT + 1);
    CustomSave_GrantOwnedItem(0xFFFFu);
    EXPECT_EQ(CustomSave_CountOwnedItems(), 1);
    EXPECT_EQ(CustomSave_HasOwnedItem(CUSTOM_SAVE_OWNED_ITEM_COUNT), FALSE);
    EXPECT_EQ(CustomSave_HasOwnedItem(CUSTOM_SAVE_OWNED_ITEM_COUNT + 1), FALSE);
    EXPECT_EQ(CustomSave_HasOwnedItem(0xFFFFu), FALSE);

    CustomSave_RevokeOwnedItem(CUSTOM_SAVE_OWNED_ITEM_COUNT);
    CustomSave_RevokeOwnedItem(0xFFFFu);
    EXPECT_EQ(CustomSave_HasOwnedItem(3), TRUE);
    EXPECT_EQ(CustomSave_CountOwnedItems(), 1);
}

TEST("CustomSave owned-item runtime mode toggles cleanly without losing ownedItemFlags")
{
    CustomSave_InitDefaults();
    EXPECT_EQ(CustomSave_GetOwnedItemsMode(), CUSTOM_OWNED_ITEMS_MODE_ON);

    CustomSave_GrantOwnedItem(10);
    CustomSave_GrantOwnedItem(764);
    EXPECT_EQ(CustomSave_CountOwnedItems(), 2);

    // Turning the mode OFF must preserve all recorded ownership bits.
    CustomSave_SetOwnedItemsMode(CUSTOM_OWNED_ITEMS_MODE_OFF);
    EXPECT_EQ(CustomSave_GetOwnedItemsMode(), CUSTOM_OWNED_ITEMS_MODE_OFF);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_OWNED_ITEMS_MODE), FALSE);
    EXPECT_EQ(CustomSave_CountOwnedItems(), 2);
    EXPECT_EQ(CustomSave_HasOwnedItem(10), TRUE);
    EXPECT_EQ(CustomSave_HasOwnedItem(764), TRUE);

    // Turning the mode back ON restores ON behavior with bits still intact.
    CustomSave_SetOwnedItemsMode(CUSTOM_OWNED_ITEMS_MODE_ON);
    EXPECT_EQ(CustomSave_GetOwnedItemsMode(), CUSTOM_OWNED_ITEMS_MODE_ON);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_OWNED_ITEMS_MODE), TRUE);
    EXPECT_EQ(CustomSave_CountOwnedItems(), 2);
    EXPECT_EQ(CustomSave_HasOwnedItem(10), TRUE);
    EXPECT_EQ(CustomSave_HasOwnedItem(764), TRUE);
}

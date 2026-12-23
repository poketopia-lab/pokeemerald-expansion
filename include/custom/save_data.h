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
 * - v3 expanded ownedItemFlags to 112 B (896 bits, 1:1 by enum Item).
 * - v4 appends struct CustomBattleTeamRegistry (148 B: 6 teams x 6 slots with
 *   boxId, boxPosition, and per-team heldItemOverride). CustomSaveData grows
 *   from 136 B to 284 B and SaveBlock3 from 140 B to 288 B (sectors 0..2),
 *   staying well inside SAVE_LINK's 5-sector budget (580 B) and total
 *   SaveBlock3 capacity (1,624 B).
 * - Because v3/v4 uses direct enum Item bit indexing, any future upstream upgrade
 *   that renumbers enum Item must bump CUSTOM_SAVE_VERSION and remap bits inside
 *   CustomSave_OnLoad().
 */
#define CUSTOM_SAVE_MAGIC               0x31435450u /* "PTC1" in little-endian */
#define CUSTOM_SAVE_VERSION             4u

#define CUSTOM_SAVE_FLAG_BYTES          16u
#define CUSTOM_SAVE_FLAG_COUNT          (CUSTOM_SAVE_FLAG_BYTES * 8u)

#define CUSTOM_SAVE_OWNED_ITEM_V2_BYTES 64u
#define CUSTOM_SAVE_OWNED_ITEM_BYTES    112u
#define CUSTOM_SAVE_OWNED_ITEM_COUNT    (CUSTOM_SAVE_OWNED_ITEM_BYTES * 8u)

/* Reserved bit indices inside customFlags[]. */
#define CUSTOM_SAVE_FLAG_OWNED_ITEMS_MODE        0u
#define CUSTOM_SAVE_FLAG_TRAINER_AFTERCARE_OFF   1u
#define CUSTOM_SAVE_FLAG_BATTLE_TEAM_PREVIEW_OFF 2u
/* Bits 8..10 (byte 1): State-editor & Champions stat rules (0 = default ON, 1 = OFF/unlocked). */
#define CUSTOM_SAVE_FLAG_VANILLA_EV_MODE         8u
#define CUSTOM_SAVE_FLAG_IV_UNLOCKED             9u
#define CUSTOM_SAVE_FLAG_LEVEL_UNLOCKED          10u

#define CUSTOM_BATTLE_TEAM_COUNT          6u
#define CUSTOM_BATTLE_TEAM_MEMBER_COUNT   6u
#define CUSTOM_BATTLE_TEAM_SLOT_NONE      0xFFu

/*
 * Runtime toggle controlling whether infinite owned-item behavior is active.
 * Kept as a runtime enum (backed by customFlags bit 0) while ownedItemFlags[]
 * always stays in struct CustomSaveData so toggling OFF <-> ON never changes
 * SaveBlock3 layout or breaks .sav compatibility.
 * New Game and v1 migrations default to CUSTOM_OWNED_ITEMS_MODE_ON; v2+
 * migrations preserve the previously saved mode bit.
 */
enum CustomOwnedItemsMode
{
    CUSTOM_OWNED_ITEMS_MODE_OFF = 0, /* Vanilla item behavior */
    CUSTOM_OWNED_ITEMS_MODE_ON = 1,  /* Infinite 1-bit ownership mode (default) */
};

/*
 * Single member reference inside a persistent Battle Team preset.
 * Empty slots use boxId == CUSTOM_BATTLE_TEAM_SLOT_NONE and
 * boxPosition == CUSTOM_BATTLE_TEAM_SLOT_NONE because (0, 0) is a valid Box 1 slot.
 */
struct CustomBattleTeamSlot
{
    /*0x00*/ u8 boxId;
    /*0x01*/ u8 boxPosition;
    /*0x02*/ u16 heldItemOverride; /* ITEM_NONE (0) uses box mon's item; else override enum Item */
};

/*
 * Persistent 6-team battle preset registry embedded in CustomSaveData (v4+).
 */
struct CustomBattleTeamRegistry
{
    /*0x00*/ u8 lastViewedTeam;
    /*0x01*/ u8 reserved[3];
    /*0x04*/ struct CustomBattleTeamSlot teams[CUSTOM_BATTLE_TEAM_COUNT][CUSTOM_BATTLE_TEAM_MEMBER_COUNT];
};

struct CustomSaveData
{
    /*0x00*/ u32 magic;                                         /* CUSTOM_SAVE_MAGIC ("PTC1") */
    /*0x04*/ u16 version;                                       /* CUSTOM_SAVE_VERSION */
    /*0x06*/ u16 reserved;                                      /* Explicit header padding (0 in v1..v4) */
    /*0x08*/ u8 customFlags[CUSTOM_SAVE_FLAG_BYTES];            /* 128 persistent C-owned custom bit flags */
    /*0x18*/ u8 ownedItemFlags[CUSTOM_SAVE_OWNED_ITEM_BYTES];   /* 896 persistent 1-bit infinite-item ownership flags (v2: 512, v3+: 896) */
    /*0x88*/ struct CustomBattleTeamRegistry battleTeams;       /* 6x6 persistent battle team presets with held-item overrides (v4+) */
};

#ifdef STATIC_ASSERT
STATIC_ASSERT(sizeof(struct CustomBattleTeamSlot) == 4, CustomBattleTeamSlotAbiSize);
STATIC_ASSERT(sizeof(struct CustomBattleTeamRegistry) == 148, CustomBattleTeamRegistryAbiSize);
STATIC_ASSERT(sizeof(struct CustomSaveData) == 284, CustomSaveDataAbiSize);
STATIC_ASSERT((sizeof(struct CustomSaveData) % 4) == 0, CustomSaveDataAlign4);
#endif

/*
 * Resets gSaveBlock3Ptr->custom to clean defaults for CUSTOM_SAVE_VERSION.
 *
 * Preconditions:
 *   gSaveBlock3Ptr points to valid SaveBlock3 storage (initialized in EWRAM/IWRAM).
 * Postconditions:
 *   magic == CUSTOM_SAVE_MAGIC, version == CUSTOM_SAVE_VERSION,
 *   CustomSave_GetOwnedItemsMode() == CUSTOM_OWNED_ITEMS_MODE_ON,
 *   ownedItemFlags[] zeroed, and all battleTeams slots initialized to empty (0xFF).
 */
void CustomSave_InitDefaults(void);

/*
 * Validates and migrates gSaveBlock3Ptr->custom immediately after loading a save slot.
 *
 * Behavior:
 *   - Keeps loaded fields intact when magic == CUSTOM_SAVE_MAGIC and
 *     version == CUSTOM_SAVE_VERSION (clamping out-of-range lastViewedTeam to 0).
 *   - Migrates v1 -> v2 -> v3 -> v4, v2 -> v3 -> v4, and v3 -> v4 in place:
 *     v3 -> v4 preserves customFlags[0..15] and ownedItemFlags[0..111] while
 *     initializing appended battleTeams to clean empty (0xFF) slots.
 *   - Resets to clean defaults via CustomSave_InitDefaults() when magic does not
 *     match, when version == 0, or when version exceeds CUSTOM_SAVE_VERSION.
 * Preconditions:
 *   SaveBlock3 bytes from a valid save slot have been copied into gSaveblock3.
 * Postconditions:
 *   CustomSave_IsValid() is TRUE.
 */
void CustomSave_OnLoad(void);

bool32 CustomSave_IsValid(void);
bool32 CustomSave_GetFlag(u16 flagId);
void CustomSave_SetFlag(u16 flagId);
void CustomSave_ClearFlag(u16 flagId);
bool32 CustomSave_HasOwnedItem(u16 ownedItemId);
void CustomSave_GrantOwnedItem(u16 ownedItemId);
void CustomSave_RevokeOwnedItem(u16 ownedItemId);
void CustomSave_ClearAllOwnedItems(void);
u16 CustomSave_CountOwnedItems(void);
enum CustomOwnedItemsMode CustomSave_GetOwnedItemsMode(void);
void CustomSave_SetOwnedItemsMode(enum CustomOwnedItemsMode mode);

#endif // GUARD_CUSTOM_SAVE_DATA_H

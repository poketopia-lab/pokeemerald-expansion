#ifndef GUARD_CUSTOM_ITEM_UI_H
#define GUARD_CUSTOM_ITEM_UI_H

#include "global.h"
#include "custom/mgba_ext.h"

#if CUSTOM_MGBA_EXT && CUSTOM_COLOSSEUM

struct Pokemon;

/* Category counts and indices for SHOP mode (0..5) and EQUIP/TEAM_OVR mode (0..5). */
#define CUSTOM_ITEM_UI_SHOP_CAT_GENERAL     0u
#define CUSTOM_ITEM_UI_SHOP_CAT_BERRY       1u
#define CUSTOM_ITEM_UI_SHOP_CAT_MEGA        2u
#define CUSTOM_ITEM_UI_SHOP_CAT_Z_CRYSTAL   3u
#define CUSTOM_ITEM_UI_SHOP_CAT_LEGEND      4u
#define CUSTOM_ITEM_UI_SHOP_CAT_SPECIAL     5u /* Rentals + Cup Passes */
#define CUSTOM_ITEM_UI_SHOP_CAT_COUNT       6u

#define CUSTOM_ITEM_UI_EQUIP_CAT_ALL        0u
#define CUSTOM_ITEM_UI_EQUIP_CAT_GENERAL    1u
#define CUSTOM_ITEM_UI_EQUIP_CAT_BERRY      2u
#define CUSTOM_ITEM_UI_EQUIP_CAT_MEGA       3u
#define CUSTOM_ITEM_UI_EQUIP_CAT_Z_CRYSTAL  4u
#define CUSTOM_ITEM_UI_EQUIP_CAT_LEGEND     5u
#define CUSTOM_ITEM_UI_EQUIP_CAT_COUNT      6u

/* Filter cycle modes in SHOP mode. */
#define CUSTOM_ITEM_UI_SHOP_FILTER_ALL      0u
#define CUSTOM_ITEM_UI_SHOP_FILTER_BUYABLE  1u
#define CUSTOM_ITEM_UI_SHOP_FILTER_UNOWNED  2u
#define CUSTOM_ITEM_UI_SHOP_FILTER_OWNED    3u
#define CUSTOM_ITEM_UI_SHOP_FILTER_COUNT    4u

/* Filter cycle modes in EQUIP / TEAM_OVR mode. */
#define CUSTOM_ITEM_UI_EQUIP_FILTER_OWNED   0u /* Owned items only (default) */
#define CUSTOM_ITEM_UI_EQUIP_FILTER_BUYABLE 1u /* Owned + unlocked buyable items */
#define CUSTOM_ITEM_UI_EQUIP_FILTER_ALL     2u /* All 353 competitive items (including locked) */
#define CUSTOM_ITEM_UI_EQUIP_FILTER_COUNT   3u

/* Sort modes shared across SHOP / EQUIP / TEAM_OVR in unified [Y] Filter & Sort modal. */
#define CUSTOM_ITEM_UI_SORT_GROUP           0u /* Effect-similarity sub-group order (default) */
#define CUSTOM_ITEM_UI_SORT_ID              1u /* enum Item ascending ID order */
#define CUSTOM_ITEM_UI_SORT_RANK            2u /* Competitive rank tier descending (EX -> D) */
#define CUSTOM_ITEM_UI_SORT_COUNT           3u

/* Row indices inside unified [Y] Filter & Sort modal. */
#define CUSTOM_ITEM_UI_SF_ROW_FILTER        0u
#define CUSTOM_ITEM_UI_SF_ROW_SORT          1u
#define CUSTOM_ITEM_UI_SF_ROW_RESET         2u
#define CUSTOM_ITEM_UI_SF_ROW_CLOSE         3u
#define CUSTOM_ITEM_UI_SF_ROW_COUNT         4u

/* High-level action returned by CustomItemUi_StepInput() to the host container. */
enum CustomItemUiAction
{
    CUSTOM_ITEM_UI_ACTION_STAY = 0,         /* Remain in HPTM (check state->dirty to republish) */
    CUSTOM_ITEM_UI_ACTION_EXIT = 1,         /* User pressed [B] to leave HPTM */
    CUSTOM_ITEM_UI_ACTION_EQUIP = 2,        /* User confirmed equip/unequip (read ChosenItem) */
    CUSTOM_ITEM_UI_ACTION_PURCHASED = 3,    /* User bought an item/rental/pass in SHOP mode */
    CUSTOM_ITEM_UI_ACTION_SWITCH_STATE = 4, /* User pressed [ZL] in EQUIP mode -> HPT3 */
    CUSTOM_ITEM_UI_ACTION_SWITCH_MOVES = 5, /* User pressed [ZR] in EQUIP mode -> HPT4 */
    CUSTOM_ITEM_UI_ACTION_OPEN_POKEDEX = 6, /* User pressed [START] in EQUIP mode -> HPTK */
};

struct CustomItemUiState
{
    u8 mode;
    u8 category;
    u8 filterMode;
    u8 sortMode;
    u8 sortFilterCursor;
    u8 teamIndex;
    u16 cursor;
    u16 scrollOffset;
    u16 filteredCount;
    u16 targetSpecies;
    u16 currentHeldItem;
    u16 chosenItem;
    u16 confirmItemId;
    u16 confirmCostBp;
    u16 editorPendingBp;
    u8 targetLevel;
    u8 targetType1;
    u8 targetType2;
    bool8 standalone;
    bool8 returnToPicker;
    bool8 detailOpen;
    bool8 confirmOpen;
    bool8 sortFilterOpen;
    bool8 confirmYes;
    bool8 confirmIsNonItem;
    bool8 confirmEquipAfter;
    bool8 draftDirty;
    bool8 allowInlineBuy;
    bool8 active;
    bool8 dirty;
    u8 statusUtf8[96];
    u8 targetNickUtf8[24];
};

/*
 * Initializes HPTM in BP Exchange mode (353 individual competitive battle items
 * across 5 categories plus 4 Rentals/Cup Passes in category 5).
 *
 * Params:
 *   initialCategory   - Initial category [0..5].
 *   focusSpecialShopId- Optional non-item shopId [0..3] to focus when jumping
 *                       directly from HPTJ [Y] (pass 0xFF for default top row).
 *   standalone        - TRUE when opened directly from Home Hub / Lobby counter.
 *   returnToPicker    - TRUE when opened via HPTJ [Y] Rental jump.
 * Postconditions:
 *   CustomItemUi_GetState()->active == TRUE and filtered list is populated.
 */
void CustomItemUi_InitShop(u8 initialCategory, u8 focusSpecialShopId, bool32 standalone, bool32 returnToPicker);

/*
 * Initializes HPTM in Training Editor [道具] tab mode or Team Editor
 * held-item override mode.
 *
 * Params:
 *   mode            - CUSTOM_MGBA_ITEM_UI_MODE_EQUIP or CUSTOM_MGBA_ITEM_UI_MODE_TEAM_OVR.
 *   mon             - Target Pokemon (used for sprite, types, level, and nickname).
 *   currentHeldItem - Currently held item or active team override (ITEM_NONE if none).
 *   teamIndex       - Team index [0..5] in TEAM_OVR mode, or 0xFF otherwise.
 *   draftDirty      - TRUE when shared training editor draft has unsaved changes.
 *   editorPendingBp - Shared training editor pending BP total (0 in TEAM_OVR).
 *   allowInlineBuy  - TRUE to allow toggling [Y] to buy unlocked unowned items inline.
 * Postconditions:
 *   CustomItemUi_GetState()->active == TRUE and cursor pre-selects currentHeldItem if visible.
 */
void CustomItemUi_InitEquip(
    u8 mode,
    const struct Pokemon *mon,
    u16 currentHeldItem,
    u8 teamIndex,
    bool32 draftDirty,
    u16 editorPendingBp,
    bool32 allowInlineBuy);

/*
 * Updates target held item, draft dirty state, and pending BP while staying open
 * (e.g. after the caller applies an equip/unequip action).
 */
void CustomItemUi_SyncEquipTarget(u16 currentHeldItem, bool32 draftDirty, u16 editorPendingBp);

/*
 * Sets a transient UTF-8 feedback toast on the HPTM screen and marks state dirty.
 */
void CustomItemUi_SetStatusText(const char *utf8);

/*
 * Advances the HPTM state machine by one frame of newly pressed GBA keys and
 * edge-triggered virtual keys (X/Y/ZL/ZR/POKEDEX).
 *
 * Returns:
 *   enum CustomItemUiAction describing whether the caller should stay, apply an
 *   equip choice, switch training tabs, open Pokedex, or exit HPTM.
 */
enum CustomItemUiAction CustomItemUi_StepInput(u16 gbaNewKeys, u16 newVkeys);

/*
 * Serializes current HPTM UI state and 9 visible rows into a 464-byte packet.
 */
void CustomItemUi_BuildPacket(struct CustomMgbaItemUiPacket *outPkt);

/*
 * Builds and publishes the current HPTM packet through CustomMgbaExt_PublishItemUi().
 */
void CustomItemUi_Publish(void);

/*
 * Returns a read-only pointer to the active HPTM UI state.
 */
const struct CustomItemUiState *CustomItemUi_GetState(void);

/*
 * Returns the enum Item ID confirmed by CUSTOM_ITEM_UI_ACTION_EQUIP (ITEM_NONE = unequip).
 */
u16 CustomItemUi_GetChosenItem(void);

#endif // CUSTOM_MGBA_EXT && CUSTOM_COLOSSEUM

#endif // GUARD_CUSTOM_ITEM_UI_H

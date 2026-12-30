#include "global.h"
#include "item.h"
#include "pokemon.h"
#include "constants/battle.h"
#include "constants/items.h"
#include "constants/species.h"
#include "custom/colosseum.h"
#include "custom/economy.h"
#include "custom/item_ui.h"
#include "custom/mgba_ext.h"
#include "custom/owned_items.h"
#include "custom/save_data.h"
#include "test/test.h"

#if CUSTOM_MGBA_EXT && CUSTOM_COLOSSEUM

static void ResetItemUiTestEnv(void)
{
    CustomColosseum_AbortRun();
    CustomSave_InitDefaults();
    ZeroPlayerPartyMons();
    ClearBag();
    CreateMonWithIVs(&gParties[B_TRAINER_PLAYER][0], SPECIES_GARCHOMP, 50, 0x11111111u, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
}

TEST("CustomItemUi SHOP enforces 3-state lock, safe NO-default confirm, and individual BP purchases")
{
    struct CustomMgbaItemUiPacket pkt;
    u16 lockedIdx = 0xFFFFu;
    u16 i;

    ResetItemUiTestEnv();
    CustomColosseum_AddBp(20);

    CustomItemUi_InitShop(CUSTOM_ITEM_UI_SHOP_CAT_GENERAL, 0xFFu, TRUE, FALSE);
    CustomItemUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.magic, CUSTOM_MGBA_EXT_ITEM_UI_MAGIC);
    EXPECT_EQ(pkt.version, CUSTOM_MGBA_EXT_ABI_VERSION);
    EXPECT_EQ(pkt.screenId, CUSTOM_MGBA_CMD_ITEM_UI_V1);
    EXPECT_EQ(pkt.mode, CUSTOM_MGBA_ITEM_UI_MODE_SHOP);
    EXPECT_EQ(pkt.totalBattleCount, CustomColosseum_GetBattleItemCount());
    EXPECT_EQ(pkt.ownedBattleCount, 0u);
    EXPECT_GT(pkt.rowCount, 0u);

    /* Default 分類順 puts CORE_STAPLE (A-tier, gate CLEAR_2) at Row 0 -> locked on 0-clear save. */
    EXPECT_EQ(pkt.rowSubGroups[0], CUSTOM_ITEM_SUB_CORE_STAPLE);
    EXPECT_EQ(pkt.rows[0].flags & CUSTOM_MGBA_ITEM_ROW_FLAG_UNLOCKED, 0u);
    EXPECT_EQ(CustomItemUi_StepInput(A_BUTTON, 0), CUSTOM_ITEM_UI_ACTION_STAY);
    EXPECT_EQ(CustomItemUi_GetState()->confirmOpen, FALSE);

    /* Open [Y] unified Filter/Sort modal -> step Filter to BUYABLE -> close -> Row 0 is unlocked gate-0 item. */
    EXPECT_EQ(CustomItemUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), CUSTOM_ITEM_UI_ACTION_STAY);
    EXPECT_EQ(CustomItemUi_GetState()->sortFilterOpen, TRUE);
    EXPECT_EQ(CustomItemUi_StepInput(DPAD_RIGHT, 0), CUSTOM_ITEM_UI_ACTION_STAY);
    EXPECT_EQ(CustomItemUi_GetState()->filterMode, CUSTOM_ITEM_UI_SHOP_FILTER_BUYABLE);
    EXPECT_EQ(CustomItemUi_StepInput(B_BUTTON, 0), CUSTOM_ITEM_UI_ACTION_STAY);
    CustomItemUi_BuildPacket(&pkt);
    EXPECT_GT(pkt.rowCount, 0u);
    EXPECT_NE(pkt.rows[0].flags & CUSTOM_MGBA_ITEM_ROW_FLAG_UNLOCKED, 0u);
    EXPECT_EQ(pkt.rows[0].flags & CUSTOM_MGBA_ITEM_ROW_FLAG_OWNED, 0u);
    {
        u16 itemCost = pkt.rows[0].costBp;

        EXPECT_GT(itemCost, 0u);
        EXPECT_EQ(CustomItemUi_StepInput(A_BUTTON, 0), CUSTOM_ITEM_UI_ACTION_STAY);
        EXPECT_EQ(CustomItemUi_GetState()->confirmOpen, TRUE);
        EXPECT_EQ(CustomItemUi_GetState()->confirmYes, FALSE);

        /* Pressing [A] on default NO cancels safely without spending BP. */
        EXPECT_EQ(CustomItemUi_StepInput(A_BUTTON, 0), CUSTOM_ITEM_UI_ACTION_STAY);
        EXPECT_EQ(CustomItemUi_GetState()->confirmOpen, FALSE);
        EXPECT_EQ(CustomColosseum_GetBp(), 20u);
        EXPECT_EQ(CustomColosseum_CountOwnedBattleItems(), 0u);

        /* Open confirm -> toggle to YES -> [A] buys single item and records ownership. */
        EXPECT_EQ(CustomItemUi_StepInput(A_BUTTON, 0), CUSTOM_ITEM_UI_ACTION_STAY);
        EXPECT_EQ(CustomItemUi_StepInput(DPAD_RIGHT, 0), CUSTOM_ITEM_UI_ACTION_STAY);
        EXPECT_EQ(CustomItemUi_GetState()->confirmYes, TRUE);
        EXPECT_EQ(CustomItemUi_StepInput(A_BUTTON, 0), CUSTOM_ITEM_UI_ACTION_PURCHASED);
        EXPECT_EQ(CustomColosseum_GetBp(), (u16)(20u - itemCost));
        EXPECT_EQ(CustomColosseum_CountOwnedBattleItems(), 1u);

        /* Reset filter to ALL -> re-verify duplicate buy rejection on an owned item (first owned in OWNED filter). */
        EXPECT_EQ(CustomItemUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), CUSTOM_ITEM_UI_ACTION_STAY);
        EXPECT_EQ(CustomItemUi_StepInput(DPAD_RIGHT, 0), CUSTOM_ITEM_UI_ACTION_STAY); /* UNOWNED */
        EXPECT_EQ(CustomItemUi_StepInput(DPAD_RIGHT, 0), CUSTOM_ITEM_UI_ACTION_STAY); /* OWNED */
        EXPECT_EQ(CustomItemUi_StepInput(B_BUTTON, 0), CUSTOM_ITEM_UI_ACTION_STAY);
        EXPECT_EQ(CustomItemUi_GetState()->filteredCount, 1u);
        EXPECT_EQ(CustomItemUi_StepInput(A_BUTTON, 0), CUSTOM_ITEM_UI_ACTION_STAY);
        EXPECT_EQ(CustomItemUi_GetState()->confirmOpen, FALSE);
        EXPECT_EQ(CustomColosseum_GetBp(), (u16)(20u - itemCost));
    }

    /* Switch to LEGEND category (gate == CASTLE_CLEAR): locked item must refuse [A] confirm. */
    CustomItemUi_InitShop(CUSTOM_ITEM_UI_SHOP_CAT_LEGEND, 0xFFu, TRUE, FALSE);
    CustomItemUi_BuildPacket(&pkt);
    EXPECT_GT(pkt.rowCount, 0u);
    EXPECT_EQ(pkt.rows[0].flags & CUSTOM_MGBA_ITEM_ROW_FLAG_UNLOCKED, 0u);
    EXPECT_EQ(CustomItemUi_StepInput(A_BUTTON, 0), CUSTOM_ITEM_UI_ACTION_STAY);
    EXPECT_EQ(CustomItemUi_GetState()->confirmOpen, FALSE);

    /* [Y] opens unified Filter/Sort modal; stepping Row 0 to BUYABLE excludes locked LEGEND items until Castle is cleared. */
    EXPECT_EQ(CustomItemUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), CUSTOM_ITEM_UI_ACTION_STAY);
    EXPECT_EQ(CustomItemUi_GetState()->sortFilterOpen, TRUE);
    EXPECT_EQ(CustomItemUi_GetState()->sortFilterCursor, CUSTOM_ITEM_UI_SF_ROW_FILTER);
    EXPECT_EQ(CustomItemUi_StepInput(DPAD_RIGHT, 0), CUSTOM_ITEM_UI_ACTION_STAY);
    EXPECT_EQ(CustomItemUi_GetState()->filterMode, CUSTOM_ITEM_UI_SHOP_FILTER_BUYABLE);
    EXPECT_EQ(CustomItemUi_GetState()->filteredCount, 0u);
    EXPECT_EQ(CustomItemUi_StepInput(B_BUTTON, 0), CUSTOM_ITEM_UI_ACTION_STAY);
    EXPECT_EQ(CustomItemUi_GetState()->sortFilterOpen, FALSE);

    /* Special category (5) holds the 4 non-item Rentals/Cup Passes and focuses requested shopId. */
    CustomItemUi_InitShop(CUSTOM_ITEM_UI_SHOP_CAT_SPECIAL, 2u, TRUE, TRUE);
    CustomItemUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.totalCount, CUSTOM_COLOSSEUM_SHOP_COUNT);
    EXPECT_EQ(pkt.cursor, 2u);
    EXPECT_NE(pkt.uiFlags & CUSTOM_MGBA_ITEM_UI_FLAG_RETURN_TO_PICKER, 0u);
    EXPECT_NE(pkt.rows[2].flags & CUSTOM_MGBA_ITEM_ROW_FLAG_NON_ITEM, 0u);
    EXPECT_EQ(pkt.rows[2].itemOrShopId, 2u);

    (void)lockedIdx;
    (void)i;
    ResetItemUiTestEnv();
}

TEST("CustomItemUi EQUIP mode honors Option 3 keys, inline BP purchase, and unequip flow")
{
    struct CustomMgbaItemUiPacket pkt;

    ResetItemUiTestEnv();
    CustomColosseum_AddBp(25);
    /* Grant one owned item so EQUIP default filter (OWNED) shows "なし" + owned item. */
    CustomOwnedItems_GrantItem(ITEM_MUSCLE_BAND);

    CustomItemUi_InitEquip(
        CUSTOM_MGBA_ITEM_UI_MODE_EQUIP,
        &gParties[B_TRAINER_PLAYER][0],
        ITEM_NONE,
        0xFFu,
        TRUE,
        4u,
        TRUE);
    CustomItemUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.mode, CUSTOM_MGBA_ITEM_UI_MODE_EQUIP);
    EXPECT_EQ(pkt.targetSpecies, SPECIES_GARCHOMP);
    EXPECT_EQ(pkt.editorPendingBp, 4u);
    EXPECT_NE(pkt.uiFlags & CUSTOM_MGBA_ITEM_UI_FLAG_DRAFT_DIRTY, 0u);
    EXPECT_EQ(pkt.totalCount, 2u); /* "なし" + ITEM_MUSCLE_BAND */

    /* Option 3 training shortcuts: [ZL]=能力, [ZR]=技, [START]=図鑑 */
    EXPECT_EQ(CustomItemUi_StepInput(0, CUSTOM_MGBA_VKEY_ZL), CUSTOM_ITEM_UI_ACTION_SWITCH_STATE);
    EXPECT_EQ(CustomItemUi_StepInput(0, CUSTOM_MGBA_VKEY_ZR), CUSTOM_ITEM_UI_ACTION_SWITCH_MOVES);
    EXPECT_EQ(CustomItemUi_StepInput(START_BUTTON, 0), CUSTOM_ITEM_UI_ACTION_OPEN_POKEDEX);

    /* Move down to owned ITEM_MUSCLE_BAND -> [A] returns EQUIP immediately for 0 BP. */
    EXPECT_EQ(CustomItemUi_StepInput(DPAD_DOWN, 0), CUSTOM_ITEM_UI_ACTION_STAY);
    EXPECT_EQ(CustomItemUi_StepInput(A_BUTTON, 0), CUSTOM_ITEM_UI_ACTION_EQUIP);
    EXPECT_EQ(CustomItemUi_GetChosenItem(), ITEM_MUSCLE_BAND);
    EXPECT_EQ(CustomColosseum_GetBp(), 25u);

    /* Return cursor to Row 0 ("なし"), then open [Y] modal to verify Row 0 stays pinned across sorts. */
    EXPECT_EQ(CustomItemUi_StepInput(DPAD_UP, 0), CUSTOM_ITEM_UI_ACTION_STAY);
    EXPECT_EQ(CustomItemUi_GetState()->cursor, 0u);
    EXPECT_EQ(CustomItemUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), CUSTOM_ITEM_UI_ACTION_STAY);
    EXPECT_EQ(CustomItemUi_GetState()->sortFilterOpen, TRUE);
    EXPECT_EQ(CustomItemUi_StepInput(DPAD_RIGHT, 0), CUSTOM_ITEM_UI_ACTION_STAY);
    EXPECT_EQ(CustomItemUi_GetState()->filterMode, CUSTOM_ITEM_UI_EQUIP_FILTER_BUYABLE);
    EXPECT_GT(CustomItemUi_GetState()->filteredCount, 2u);
    /* Step Row 1 (Sort) through GROUP -> ID -> RANK and verify HPTM packet fields. */
    EXPECT_EQ(CustomItemUi_StepInput(DPAD_DOWN, 0), CUSTOM_ITEM_UI_ACTION_STAY);
    EXPECT_EQ(CustomItemUi_StepInput(DPAD_RIGHT, 0), CUSTOM_ITEM_UI_ACTION_STAY);
    EXPECT_EQ(CustomItemUi_GetState()->sortMode, CUSTOM_ITEM_UI_SORT_ID);
    CustomItemUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.sortMode, CUSTOM_ITEM_UI_SORT_ID);
    EXPECT_EQ(pkt.sortFilterOpen, 1u);
    EXPECT_EQ(pkt.scrollOffset, 0u);
    EXPECT_EQ(pkt.rows[0].itemOrShopId, ITEM_NONE); /* Row 0 stays pinned */
    EXPECT_LT(pkt.rows[1].itemOrShopId, pkt.rows[2].itemOrShopId);
    EXPECT_EQ(CustomItemUi_StepInput(DPAD_RIGHT, 0), CUSTOM_ITEM_UI_ACTION_STAY);
    EXPECT_EQ(CustomItemUi_GetState()->sortMode, CUSTOM_ITEM_UI_SORT_RANK);
    CustomItemUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.rows[0].itemOrShopId, ITEM_NONE);
    EXPECT_GE(pkt.rows[1].rankTier, pkt.rows[2].rankTier);
    EXPECT_EQ(CustomItemUi_StepInput(B_BUTTON, 0), CUSTOM_ITEM_UI_ACTION_STAY);
    EXPECT_EQ(CustomItemUi_GetState()->sortFilterOpen, FALSE);

    /* Focus an unowned unlocked item via BUYABLE filter and buy+equip inline. */
    CustomItemUi_InitEquip(
        CUSTOM_MGBA_ITEM_UI_MODE_EQUIP,
        &gParties[B_TRAINER_PLAYER][0],
        ITEM_MUSCLE_BAND,
        0xFFu,
        FALSE,
        0u,
        TRUE);
    /* Open [Y] Filter/Sort modal -> BUYABLE -> close with B -> move to index 1 (unowned unlocked item) */
    EXPECT_EQ(CustomItemUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), CUSTOM_ITEM_UI_ACTION_STAY);
    EXPECT_EQ(CustomItemUi_StepInput(DPAD_RIGHT, 0), CUSTOM_ITEM_UI_ACTION_STAY);
    EXPECT_EQ(CustomItemUi_StepInput(B_BUTTON, 0), CUSTOM_ITEM_UI_ACTION_STAY);
    /* Jump to index 1 by pressing UP until top ("なし") then DOWN once */
    while (CustomItemUi_GetState()->cursor > 0u)
        CustomItemUi_StepInput(DPAD_UP, 0);
    EXPECT_EQ(CustomItemUi_StepInput(DPAD_DOWN, 0), CUSTOM_ITEM_UI_ACTION_STAY);
    /* Confirm modal opens with equipAfter == TRUE */
    EXPECT_EQ(CustomItemUi_StepInput(A_BUTTON, 0), CUSTOM_ITEM_UI_ACTION_STAY);
    EXPECT_EQ(CustomItemUi_GetState()->confirmOpen, TRUE);
    EXPECT_EQ(CustomItemUi_GetState()->confirmEquipAfter, TRUE);
    EXPECT_EQ(CustomItemUi_StepInput(DPAD_RIGHT, 0), CUSTOM_ITEM_UI_ACTION_STAY);
    EXPECT_EQ(CustomItemUi_StepInput(A_BUTTON, 0), CUSTOM_ITEM_UI_ACTION_EQUIP);
    EXPECT_NE(CustomItemUi_GetChosenItem(), ITEM_NONE);
    EXPECT_LT(CustomColosseum_GetBp(), 25u);
    EXPECT_EQ(CustomSave_IsAutosaveDirty(), TRUE);

    ResetItemUiTestEnv();
}

#endif // CUSTOM_MGBA_EXT && CUSTOM_COLOSSEUM

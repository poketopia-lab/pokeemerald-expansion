#include "global.h"
#include "item.h"
#include "pokemon.h"
#include "sound.h"
#include "string_util.h"
#include "constants/characters.h"
#include "constants/items.h"
#include "constants/songs.h"
#include "custom/balance.h"
#include "custom/colosseum.h"
#include "custom/economy.h"
#include "custom/item_ui.h"
#include "custom/mgba_ext.h"
#include "custom/owned_items.h"
#include "custom/save_data.h"

#if CUSTOM_MGBA_EXT && CUSTOM_COLOSSEUM

/*
 * Maximum filtered list entries:
 * - Row 0 "なし" (EQUIP/TEAM_OVR) + 353 catalog items + up to 32 extra non-ranked owned items.
 */
#define CUSTOM_ITEM_UI_MAX_FILTERED   400u
#define CUSTOM_ITEM_UI_ROW_SPECIAL_BIT 0x8000u /* Encodes non-item shopId [0..3] inside sFilteredIds[] */
#define CUSTOM_ITEM_UI_FAST_PAGE_STEP  9u

static EWRAM_DATA struct CustomItemUiState sItemUi = {0};
static EWRAM_DATA u16 sFilteredIds[CUSTOM_ITEM_UI_MAX_FILTERED] = {0};

static void CopyUtf8Capped(u8 *dst, u32 dstSize, const char *src)
{
    u32 i = 0u;

    if (dst == NULL || dstSize == 0u)
        return;
    if (src == NULL)
    {
        dst[0] = 0u;
        return;
    }
    while (i + 1u < dstSize && src[i] != '\0')
    {
        dst[i] = (u8)src[i];
        i++;
    }
    dst[i] = 0u;
}

static void CopyMonNickAscii(const struct Pokemon *mon, u8 *dst, u32 dstSize)
{
    u8 nickBuf[POKEMON_NAME_BUFFER_SIZE];
    enum Species sp;
    u32 i;
    u32 out = 0u;

    if (dst == NULL || dstSize == 0u)
        return;
    dst[0] = 0u;
    if (mon == NULL)
        return;

    sp = (enum Species)GetMonData((struct Pokemon *)mon, MON_DATA_SPECIES);
    memset(nickBuf, EOS, sizeof(nickBuf));
    GetMonData((struct Pokemon *)mon, MON_DATA_NICKNAME, nickBuf);
    if (StringCompare(nickBuf, GetSpeciesName(sp)) == 0)
        return;

    for (i = 0u; i < POKEMON_NAME_LENGTH && out + 1u < dstSize; i++)
    {
        u8 ch = nickBuf[i];
        char ascii = 0;

        if (ch == EOS)
            break;
        if (ch >= CHAR_A && ch <= CHAR_Z)
            ascii = (char)('A' + (ch - CHAR_A));
        else if (ch >= CHAR_a && ch <= CHAR_z)
            ascii = (char)('a' + (ch - CHAR_a));
        else if (ch >= CHAR_0 && ch <= CHAR_9)
            ascii = (char)('0' + (ch - CHAR_0));
        else if (ch == CHAR_SPACE)
            ascii = ' ';
        else if (ch == CHAR_HYPHEN)
            ascii = '-';
        if (ascii != 0)
            dst[out++] = (u8)ascii;
    }
    dst[out] = 0u;
}

static const char *DescribeGateRequirement(enum CustomColosseumShopGate gate)
{
    switch (gate)
    {
    case CUSTOM_COLOSSEUM_SHOP_GATE_CLEAR_1:
        return "未解放: 基本コロシアム1施設制覇で解放されます";
    case CUSTOM_COLOSSEUM_SHOP_GATE_CLEAR_2:
        return "未解放: 基本コロシアム2施設制覇で解放されます";
    case CUSTOM_COLOSSEUM_SHOP_GATE_CASTLE_OR_3:
        return "未解放: キャッスルまたは基本3施設制覇で解放されます";
    case CUSTOM_COLOSSEUM_SHOP_GATE_CASTLE_CLEAR:
        return "未解放: キャッスルコロシアム制覇で解放されます";
    case CUSTOM_COLOSSEUM_SHOP_GATE_NONE:
    default:
        return "購入条件を満たしていません";
    }
}

static void ClampScrollOffset(void)
{
    u16 vis = CUSTOM_MGBA_ITEM_UI_VISIBLE_ROWS;
    u16 maxScroll;

    if (sItemUi.filteredCount == 0u)
    {
        sItemUi.cursor = 0u;
        sItemUi.scrollOffset = 0u;
        return;
    }
    if (sItemUi.cursor >= sItemUi.filteredCount)
        sItemUi.cursor = (u16)(sItemUi.filteredCount - 1u);

    if (sItemUi.filteredCount <= vis)
    {
        sItemUi.scrollOffset = 0u;
        return;
    }
    maxScroll = (u16)(sItemUi.filteredCount - vis);
    if (sItemUi.cursor < sItemUi.scrollOffset)
        sItemUi.scrollOffset = sItemUi.cursor;
    else if (sItemUi.cursor >= (u16)(sItemUi.scrollOffset + vis))
        sItemUi.scrollOffset = (u16)(sItemUi.cursor - vis + 1u);
    if (sItemUi.scrollOffset > maxScroll)
        sItemUi.scrollOffset = maxScroll;
}

static bool32 PassesShopFilter(bool32 owned, bool32 unlocked)
{
    switch (sItemUi.filterMode)
    {
    case CUSTOM_ITEM_UI_SHOP_FILTER_BUYABLE:
        return (!owned && unlocked);
    case CUSTOM_ITEM_UI_SHOP_FILTER_UNOWNED:
        return !owned;
    case CUSTOM_ITEM_UI_SHOP_FILTER_OWNED:
        return owned;
    case CUSTOM_ITEM_UI_SHOP_FILTER_ALL:
    default:
        return TRUE;
    }
}

static bool32 IsBattleItemOwnedForUi(enum Item item)
{
    if (sItemUi.mode != CUSTOM_MGBA_ITEM_UI_MODE_SHOP
     && CustomSave_GetOwnedItemsMode() != CUSTOM_OWNED_ITEMS_MODE_ON)
        return (CheckBagHasItem(item, 1) || sItemUi.currentHeldItem == (u16)item);
    return CustomColosseum_IsBattleItemOwned(item);
}

static bool32 PassesEquipFilter(bool32 owned, bool32 unlocked)
{
    if (!sItemUi.allowInlineBuy)
        return owned;

    switch (sItemUi.filterMode)
    {
    case CUSTOM_ITEM_UI_EQUIP_FILTER_OWNED:
        return owned;
    case CUSTOM_ITEM_UI_EQUIP_FILTER_BUYABLE:
        return (owned || unlocked);
    case CUSTOM_ITEM_UI_EQUIP_FILTER_ALL:
    default:
        return TRUE;
    }
}

/*
 * Compares two encoded battle-item IDs according to the active sortMode
 * (0=effect sub-group, 1=item ID ascending, 2=rank tier descending).
 * Non-ranked fallback items sort after ranked catalog entries under GROUP/RANK.
 */
static s32 CompareBattleItemIds(u16 a, u16 b, u8 sortMode)
{
    const struct CustomColosseumBattleItemEntry *ea;
    const struct CustomColosseumBattleItemEntry *eb;
    u8 catA, catB, subA, subB, rankA, rankB;

    if (a == b)
        return 0;

    if (sortMode == CUSTOM_ITEM_UI_SORT_ID)
        return (a < b) ? -1 : 1;

    ea = CustomColosseum_FindBattleItem((enum Item)a);
    eb = CustomColosseum_FindBattleItem((enum Item)b);
    catA = (ea != NULL) ? ea->category : CUSTOM_BATTLE_ITEM_CAT_COUNT;
    catB = (eb != NULL) ? eb->category : CUSTOM_BATTLE_ITEM_CAT_COUNT;
    subA = (ea != NULL) ? ea->subGroup : 0xFFu;
    subB = (eb != NULL) ? eb->subGroup : 0xFFu;
    rankA = (ea != NULL) ? ea->rankTier : 0u;
    rankB = (eb != NULL) ? eb->rankTier : 0u;

    if (sortMode == CUSTOM_ITEM_UI_SORT_RANK)
    {
        if (rankA != rankB)
            return (rankA > rankB) ? -1 : 1;
        if (catA != catB)
            return (catA < catB) ? -1 : 1;
        if (subA != subB)
            return (subA < subB) ? -1 : 1;
        return (a < b) ? -1 : 1;
    }

    /* Default CUSTOM_ITEM_UI_SORT_GROUP: category -> effect sub-group -> rank desc -> item ID asc. */
    if (catA != catB)
        return (catA < catB) ? -1 : 1;
    if (subA != subB)
        return (subA < subB) ? -1 : 1;
    if (rankA != rankB)
        return (rankA > rankB) ? -1 : 1;
    return (a < b) ? -1 : 1;
}

/*
 * Sorts sFilteredIds[startIdx..count-1] in place using insertion sort (O(1) stack)
 * so Row 0 "なし" in EQUIP/TEAM_OVR stays pinned at index 0.
 */
static void SortFilteredSlice(u16 startIdx, u16 count, u8 sortMode)
{
    u16 i;

    for (i = (u16)(startIdx + 1u); i < count; i++)
    {
        u16 key = sFilteredIds[i];
        u16 j = i;

        while (j > startIdx && CompareBattleItemIds(sFilteredIds[j - 1u], key, sortMode) > 0)
        {
            sFilteredIds[j] = sFilteredIds[j - 1u];
            j--;
        }
        sFilteredIds[j] = key;
    }
}

/*
 * Rebuilds sFilteredIds[] for the current mode, category, filterMode, and sortMode,
 * keeping focus on `preferEncodedId` when still present in the filtered list.
 */
static void RebuildFilteredList(u16 preferEncodedId, bool32 usePreferId)
{
    u16 count = 0u;
    u16 sortStart = 0u;
    u16 selectedIdx = 0u;
    bool32 foundPrefer = FALSE;
    bool32 shouldSort = TRUE;
    u16 i;

    if (sItemUi.mode == CUSTOM_MGBA_ITEM_UI_MODE_SHOP)
    {
        if (sItemUi.category == CUSTOM_ITEM_UI_SHOP_CAT_SPECIAL)
        {
            shouldSort = FALSE;
            for (i = 0u; i < CUSTOM_COLOSSEUM_SHOP_COUNT && count < CUSTOM_ITEM_UI_MAX_FILTERED; i++)
            {
                bool32 owned = CustomColosseum_IsShopItemPurchased((u8)i);
                bool32 unlocked = CustomColosseum_IsShopItemUnlocked((u8)i);
                u16 encoded = (u16)(CUSTOM_ITEM_UI_ROW_SPECIAL_BIT | i);

                if (!PassesShopFilter(owned, unlocked))
                    continue;
                sFilteredIds[count++] = encoded;
            }
        }
        else
        {
            u16 total = CustomColosseum_GetBattleItemCount();

            for (i = 0u; i < total && count < CUSTOM_ITEM_UI_MAX_FILTERED; i++)
            {
                const struct CustomColosseumBattleItemEntry *ent = CustomColosseum_GetBattleItemByIndex(i);
                bool32 owned;
                bool32 unlocked;

                if (ent == NULL || ent->category != sItemUi.category)
                    continue;
                owned = CustomColosseum_IsBattleItemOwned((enum Item)ent->item);
                unlocked = CustomColosseum_IsBattleItemUnlocked((enum Item)ent->item);
                if (!PassesShopFilter(owned, unlocked))
                    continue;
                sFilteredIds[count++] = ent->item;
            }
        }
    }
    else
    {
        u16 total = CustomColosseum_GetBattleItemCount();

        // Row 0 in EQUIP / TEAM_OVR always removes the held item (or clears team override).
        sFilteredIds[count++] = ITEM_NONE;
        sortStart = 1u;

        // First list matching competitive battle items from the 353-item catalog.
        for (i = 0u; i < total && count < CUSTOM_ITEM_UI_MAX_FILTERED; i++)
        {
            const struct CustomColosseumBattleItemEntry *ent = CustomColosseum_GetBattleItemByIndex(i);
            bool32 owned;
            bool32 unlocked;

            if (ent == NULL)
                continue;
            if (sItemUi.category != CUSTOM_ITEM_UI_EQUIP_CAT_ALL
             && (u8)(ent->category + 1u) != sItemUi.category)
                continue;

            owned = IsBattleItemOwnedForUi((enum Item)ent->item);
            unlocked = CustomColosseum_IsBattleItemUnlocked((enum Item)ent->item);
            if (!PassesEquipFilter(owned, unlocked))
                continue;
            sFilteredIds[count++] = ent->item;
        }

        // In ALL category, also include any owned holdable non-ranked item (e.g. Everstone)
        // so players never lose access to non-battle items already in their save.
        if (sItemUi.category == CUSTOM_ITEM_UI_EQUIP_CAT_ALL)
        {
            for (i = 1u; i < ITEMS_COUNT && count < CUSTOM_ITEM_UI_MAX_FILTERED; i++)
            {
                enum Item it = (enum Item)i;

                if (CustomColosseum_FindBattleItem(it) != NULL)
                    continue;
                if (!CustomOwnedItems_IsHeldItemCandidate(it, CUSTOM_HELD_ITEM_CAT_ALL))
                    continue;
                sFilteredIds[count++] = i;
            }
        }
    }

    if (shouldSort && count > (u16)(sortStart + 1u))
        SortFilteredSlice(sortStart, count, sItemUi.sortMode);

    if (usePreferId)
    {
        for (i = 0u; i < count; i++)
        {
            if (sFilteredIds[i] == preferEncodedId)
            {
                selectedIdx = i;
                foundPrefer = TRUE;
                break;
            }
        }
    }

    sItemUi.filteredCount = count;
    if (foundPrefer)
        sItemUi.cursor = selectedIdx;
    else if (sItemUi.cursor >= count)
        sItemUi.cursor = (count > 0u) ? (u16)(count - 1u) : 0u;

    ClampScrollOffset();
}

static u16 GetFocusedEncodedId(void)
{
    if (sItemUi.filteredCount == 0u || sItemUi.cursor >= sItemUi.filteredCount)
        return ITEM_NONE;
    return sFilteredIds[sItemUi.cursor];
}

void CustomItemUi_InitShop(u8 initialCategory, u8 focusSpecialShopId, bool32 standalone, bool32 returnToPicker)
{
    u16 preferId = 0u;
    bool32 usePrefer = FALSE;

    memset(&sItemUi, 0, sizeof(sItemUi));
    sItemUi.mode = CUSTOM_MGBA_ITEM_UI_MODE_SHOP;
    sItemUi.category = (initialCategory < CUSTOM_ITEM_UI_SHOP_CAT_COUNT)
        ? initialCategory
        : CUSTOM_ITEM_UI_SHOP_CAT_GENERAL;
    sItemUi.filterMode = CUSTOM_ITEM_UI_SHOP_FILTER_ALL;
    sItemUi.teamIndex = 0xFFu;
    sItemUi.standalone = standalone ? TRUE : FALSE;
    sItemUi.returnToPicker = returnToPicker ? TRUE : FALSE;
    sItemUi.active = TRUE;
    sItemUi.dirty = TRUE;

    if (focusSpecialShopId < CUSTOM_COLOSSEUM_SHOP_COUNT)
    {
        sItemUi.category = CUSTOM_ITEM_UI_SHOP_CAT_SPECIAL;
        preferId = (u16)(CUSTOM_ITEM_UI_ROW_SPECIAL_BIT | focusSpecialShopId);
        usePrefer = TRUE;
        CopyUtf8Capped(sItemUi.statusUtf8, sizeof(sItemUi.statusUtf8),
            "BPで購入すると解放されます（Bでパーティ一覧へ）");
    }
    else
    {
        CopyUtf8Capped(sItemUi.statusUtf8, sizeof(sItemUi.statusUtf8),
            "解放済みの道具をBPで購入できます（Xで詳細確認）");
    }

    RebuildFilteredList(preferId, usePrefer);
}

void CustomItemUi_InitEquip(
    u8 mode,
    const struct Pokemon *mon,
    u16 currentHeldItem,
    u8 teamIndex,
    bool32 draftDirty,
    u16 editorPendingBp,
    bool32 allowInlineBuy)
{
    memset(&sItemUi, 0, sizeof(sItemUi));
    sItemUi.mode = (mode == CUSTOM_MGBA_ITEM_UI_MODE_TEAM_OVR)
        ? CUSTOM_MGBA_ITEM_UI_MODE_TEAM_OVR
        : CUSTOM_MGBA_ITEM_UI_MODE_EQUIP;
    sItemUi.category = CUSTOM_ITEM_UI_EQUIP_CAT_ALL;
    sItemUi.filterMode = CUSTOM_ITEM_UI_EQUIP_FILTER_OWNED;
    sItemUi.teamIndex = (sItemUi.mode == CUSTOM_MGBA_ITEM_UI_MODE_TEAM_OVR) ? teamIndex : 0xFFu;
    sItemUi.currentHeldItem = currentHeldItem;
    sItemUi.draftDirty = draftDirty ? TRUE : FALSE;
    sItemUi.editorPendingBp = editorPendingBp;
    sItemUi.allowInlineBuy = (allowInlineBuy && CustomSave_GetOwnedItemsMode() == CUSTOM_OWNED_ITEMS_MODE_ON)
        ? TRUE
        : FALSE;
    sItemUi.active = TRUE;
    sItemUi.dirty = TRUE;

    if (mon != NULL)
    {
        enum Species sp = (enum Species)GetMonData((struct Pokemon *)mon, MON_DATA_SPECIES);
        sItemUi.targetSpecies = (u16)sp;
        sItemUi.targetLevel = (u8)GetMonData((struct Pokemon *)mon, MON_DATA_LEVEL);
        sItemUi.targetType1 = GetSpeciesType(sp, 0);
        sItemUi.targetType2 = GetSpeciesType(sp, 1);
        CopyMonNickAscii(mon, sItemUi.targetNickUtf8, sizeof(sItemUi.targetNickUtf8));
    }

    RebuildFilteredList(currentHeldItem, TRUE);
}

void CustomItemUi_SyncEquipTarget(u16 currentHeldItem, bool32 draftDirty, u16 editorPendingBp)
{
    u16 focusId = GetFocusedEncodedId();

    sItemUi.currentHeldItem = currentHeldItem;
    sItemUi.draftDirty = draftDirty ? TRUE : FALSE;
    sItemUi.editorPendingBp = editorPendingBp;
    RebuildFilteredList(focusId, sItemUi.filteredCount > 0u);
    sItemUi.dirty = TRUE;
}

void CustomItemUi_SetStatusText(const char *utf8)
{
    CopyUtf8Capped(sItemUi.statusUtf8, sizeof(sItemUi.statusUtf8), utf8);
    sItemUi.dirty = TRUE;
}

static enum CustomItemUiAction HandleConfirmModalInput(u16 gbaNewKeys)
{
    if (gbaNewKeys & (DPAD_LEFT | DPAD_RIGHT | DPAD_UP | DPAD_DOWN))
    {
        sItemUi.confirmYes = !sItemUi.confirmYes;
        PlaySE(SE_SELECT);
        sItemUi.dirty = TRUE;
        return CUSTOM_ITEM_UI_ACTION_STAY;
    }

    if (gbaNewKeys & B_BUTTON)
    {
        sItemUi.confirmOpen = FALSE;
        sItemUi.confirmYes = FALSE;
        PlaySE(SE_SELECT);
        sItemUi.dirty = TRUE;
        return CUSTOM_ITEM_UI_ACTION_STAY;
    }

    if (gbaNewKeys & A_BUTTON)
    {
        enum CustomColosseumResult res;
        u16 boughtId = sItemUi.confirmItemId;
        bool32 isNonItem = sItemUi.confirmIsNonItem;
        bool32 equipAfter = sItemUi.confirmEquipAfter;

        if (!sItemUi.confirmYes)
        {
            sItemUi.confirmOpen = FALSE;
            PlaySE(SE_SELECT);
            sItemUi.dirty = TRUE;
            return CUSTOM_ITEM_UI_ACTION_STAY;
        }

        sItemUi.confirmOpen = FALSE;
        sItemUi.confirmYes = FALSE;

        if (isNonItem)
            res = CustomColosseum_PurchaseShopItem((u8)boughtId);
        else
            res = CustomColosseum_PurchaseBattleItem((enum Item)boughtId);

        if (res == CUSTOM_COLOSSEUM_OK)
        {
            u16 encoded = isNonItem ? (u16)(CUSTOM_ITEM_UI_ROW_SPECIAL_BIT | boughtId) : boughtId;

            // Mark batched Auto-Save dirty so BP purchases persist once on shop/training exit.
            CustomSave_MarkAutosaveDirty();
            PlaySE(SE_SHOP);
            RebuildFilteredList(encoded, TRUE);
            if (equipAfter && !isNonItem)
            {
                sItemUi.chosenItem = boughtId;
                CopyUtf8Capped(sItemUi.statusUtf8, sizeof(sItemUi.statusUtf8),
                    "BPで購入して持たせました！");
                sItemUi.dirty = TRUE;
                return CUSTOM_ITEM_UI_ACTION_EQUIP;
            }
            CopyUtf8Capped(sItemUi.statusUtf8, sizeof(sItemUi.statusUtf8),
                "BP購入が完了しました！");
            sItemUi.dirty = TRUE;
            return CUSTOM_ITEM_UI_ACTION_PURCHASED;
        }

        if (res == CUSTOM_COLOSSEUM_ERR_INSUFFICIENT_BP)
            CopyUtf8Capped(sItemUi.statusUtf8, sizeof(sItemUi.statusUtf8), "BPが不足しています");
        else if (res == CUSTOM_COLOSSEUM_ERR_ALREADY_UNLOCKED)
            CopyUtf8Capped(sItemUi.statusUtf8, sizeof(sItemUi.statusUtf8), "すでに所持しています");
        else
            CopyUtf8Capped(sItemUi.statusUtf8, sizeof(sItemUi.statusUtf8), "解放条件を満たしていません");
        PlaySE(SE_FAILURE);
        sItemUi.dirty = TRUE;
        return CUSTOM_ITEM_UI_ACTION_STAY;
    }

    return CUSTOM_ITEM_UI_ACTION_STAY;
}

static enum CustomItemUiAction HandleConfirmPressOnFocusedRow(void)
{
    u16 encoded;
    u16 playerBp;

    if (sItemUi.filteredCount == 0u || sItemUi.cursor >= sItemUi.filteredCount)
    {
        PlaySE(SE_BOO);
        return CUSTOM_ITEM_UI_ACTION_STAY;
    }

    encoded = sFilteredIds[sItemUi.cursor];
    playerBp = CustomColosseum_GetBp();

    /* Non-item BP shop entry (Rental / Cup Pass) */
    if ((encoded & CUSTOM_ITEM_UI_ROW_SPECIAL_BIT) != 0u)
    {
        u8 shopId = (u8)(encoded & 0x7FFFu);
        const struct CustomColosseumShopDef *shop = CustomColosseum_GetShopDef(shopId);
        u16 costBp;

        if (shop == NULL)
            return CUSTOM_ITEM_UI_ACTION_STAY;
        if (CustomColosseum_IsShopItemPurchased(shopId))
        {
            CopyUtf8Capped(sItemUi.statusUtf8, sizeof(sItemUi.statusUtf8), "すでに購入済みです");
            PlaySE(SE_BOO);
            sItemUi.dirty = TRUE;
            return CUSTOM_ITEM_UI_ACTION_STAY;
        }
        if (!CustomColosseum_IsShopItemUnlocked(shopId))
        {
            CopyUtf8Capped(sItemUi.statusUtf8, sizeof(sItemUi.statusUtf8),
                DescribeGateRequirement(shop->progressionGate));
            PlaySE(SE_FAILURE);
            sItemUi.dirty = TRUE;
            return CUSTOM_ITEM_UI_ACTION_STAY;
        }
        costBp = CustomColosseum_GetShopEffectiveCostBp(shopId);
        if (playerBp < costBp)
        {
            CopyUtf8Capped(sItemUi.statusUtf8, sizeof(sItemUi.statusUtf8), "BPが不足しています");
            PlaySE(SE_FAILURE);
            sItemUi.dirty = TRUE;
            return CUSTOM_ITEM_UI_ACTION_STAY;
        }

        // Open purchase confirmation modal with safe default "いいえ" (confirmYes = FALSE).
        sItemUi.confirmOpen = TRUE;
        sItemUi.confirmYes = FALSE;
        sItemUi.confirmItemId = shopId;
        sItemUi.confirmCostBp = costBp;
        sItemUi.confirmIsNonItem = TRUE;
        sItemUi.confirmEquipAfter = FALSE;
        PlaySE(SE_SELECT);
        sItemUi.dirty = TRUE;
        return CUSTOM_ITEM_UI_ACTION_STAY;
    }

    /* Row 0: "なし（外す）" in EQUIP / TEAM_OVR modes */
    if (encoded == ITEM_NONE)
    {
        sItemUi.chosenItem = ITEM_NONE;
        sItemUi.dirty = TRUE;
        return CUSTOM_ITEM_UI_ACTION_EQUIP;
    }

    /* Battle item (or non-ranked owned item in EQUIP mode) */
    {
        enum Item item = (enum Item)encoded;
        const struct CustomColosseumBattleItemEntry *ent = CustomColosseum_FindBattleItem(item);
        bool32 owned = (ent != NULL)
            ? IsBattleItemOwnedForUi(item)
            : CustomOwnedItems_IsHeldItemCandidate(item, CUSTOM_HELD_ITEM_CAT_ALL);

        if (sItemUi.mode != CUSTOM_MGBA_ITEM_UI_MODE_SHOP && owned)
        {
            sItemUi.chosenItem = encoded;
            sItemUi.dirty = TRUE;
            return CUSTOM_ITEM_UI_ACTION_EQUIP;
        }

        if (owned)
        {
            CopyUtf8Capped(sItemUi.statusUtf8, sizeof(sItemUi.statusUtf8), "すでに所持しています");
            PlaySE(SE_BOO);
            sItemUi.dirty = TRUE;
            return CUSTOM_ITEM_UI_ACTION_STAY;
        }

        if (ent == NULL)
        {
            PlaySE(SE_BOO);
            return CUSTOM_ITEM_UI_ACTION_STAY;
        }

        if (!CustomColosseum_IsBattleItemUnlocked(item))
        {
            CopyUtf8Capped(sItemUi.statusUtf8, sizeof(sItemUi.statusUtf8),
                DescribeGateRequirement((enum CustomColosseumShopGate)ent->gate));
            PlaySE(SE_FAILURE);
            sItemUi.dirty = TRUE;
            return CUSTOM_ITEM_UI_ACTION_STAY;
        }

        {
            u16 costBp = CustomColosseum_GetBattleItemEffectiveCostBp(item);
            if (playerBp < costBp)
            {
                CopyUtf8Capped(sItemUi.statusUtf8, sizeof(sItemUi.statusUtf8), "BPが不足しています");
                PlaySE(SE_FAILURE);
                sItemUi.dirty = TRUE;
                return CUSTOM_ITEM_UI_ACTION_STAY;
            }

            // Open purchase confirmation modal with safe default "いいえ" (confirmYes = FALSE).
            sItemUi.confirmOpen = TRUE;
            sItemUi.confirmYes = FALSE;
            sItemUi.confirmItemId = (u16)item;
            sItemUi.confirmCostBp = costBp;
            sItemUi.confirmIsNonItem = FALSE;
            sItemUi.confirmEquipAfter = (sItemUi.mode != CUSTOM_MGBA_ITEM_UI_MODE_SHOP) ? TRUE : FALSE;
            PlaySE(SE_SELECT);
            sItemUi.dirty = TRUE;
            return CUSTOM_ITEM_UI_ACTION_STAY;
        }
    }
}

/*
 * Handles input inside the unified [Y] Filter & Sort modal (matching HPTD ergonomics):
 *   Row 0: Filter (SHOP: すべて/購入可能/未所持/所持済; EQUIP: 所持済/購入可含む/全表示)
 *   Row 1: Sort   (分類順 / ID順 / ランク順)
 *   Row 2: Reset filter & sort to mode defaults
 *   Row 3: Apply & close ([B] or [Y] also closes while preserving active settings)
 */
static enum CustomItemUiAction HandleSortFilterModalInput(u16 gbaNewKeys, u16 newVkeys)
{
    bool32 canEditFilter = (sItemUi.mode == CUSTOM_MGBA_ITEM_UI_MODE_SHOP) || sItemUi.allowInlineBuy;
    u16 focusId = GetFocusedEncodedId();

    if ((gbaNewKeys & B_BUTTON) || (newVkeys & CUSTOM_MGBA_VKEY_Y))
    {
        sItemUi.sortFilterOpen = FALSE;
        PlaySE(SE_SELECT);
        sItemUi.dirty = TRUE;
        return CUSTOM_ITEM_UI_ACTION_STAY;
    }

    if (gbaNewKeys & DPAD_UP)
    {
        sItemUi.sortFilterCursor = (sItemUi.sortFilterCursor == 0u)
            ? (CUSTOM_ITEM_UI_SF_ROW_COUNT - 1u)
            : (u8)(sItemUi.sortFilterCursor - 1u);
        PlaySE(SE_SELECT);
        sItemUi.dirty = TRUE;
        return CUSTOM_ITEM_UI_ACTION_STAY;
    }

    if (gbaNewKeys & DPAD_DOWN)
    {
        sItemUi.sortFilterCursor = (u8)((sItemUi.sortFilterCursor + 1u) % CUSTOM_ITEM_UI_SF_ROW_COUNT);
        PlaySE(SE_SELECT);
        sItemUi.dirty = TRUE;
        return CUSTOM_ITEM_UI_ACTION_STAY;
    }

    if (gbaNewKeys & (DPAD_LEFT | DPAD_RIGHT | A_BUTTON))
    {
        s8 delta = (gbaNewKeys & DPAD_LEFT) ? -1 : 1;

        switch (sItemUi.sortFilterCursor)
        {
        case CUSTOM_ITEM_UI_SF_ROW_FILTER:
            if (!canEditFilter)
            {
                PlaySE(SE_BOO);
                return CUSTOM_ITEM_UI_ACTION_STAY;
            }
            if (sItemUi.mode == CUSTOM_MGBA_ITEM_UI_MODE_SHOP)
                sItemUi.filterMode = (u8)((sItemUi.filterMode + CUSTOM_ITEM_UI_SHOP_FILTER_COUNT + delta) % CUSTOM_ITEM_UI_SHOP_FILTER_COUNT);
            else
                sItemUi.filterMode = (u8)((sItemUi.filterMode + CUSTOM_ITEM_UI_EQUIP_FILTER_COUNT + delta) % CUSTOM_ITEM_UI_EQUIP_FILTER_COUNT);
            RebuildFilteredList(focusId, sItemUi.filteredCount > 0u);
            sItemUi.statusUtf8[0] = 0u;
            PlaySE(SE_SELECT);
            sItemUi.dirty = TRUE;
            return CUSTOM_ITEM_UI_ACTION_STAY;

        case CUSTOM_ITEM_UI_SF_ROW_SORT:
            sItemUi.sortMode = (u8)((sItemUi.sortMode + CUSTOM_ITEM_UI_SORT_COUNT + delta) % CUSTOM_ITEM_UI_SORT_COUNT);
            RebuildFilteredList(focusId, sItemUi.filteredCount > 0u);
            sItemUi.statusUtf8[0] = 0u;
            PlaySE(SE_SELECT);
            sItemUi.dirty = TRUE;
            return CUSTOM_ITEM_UI_ACTION_STAY;

        case CUSTOM_ITEM_UI_SF_ROW_RESET:
            if (gbaNewKeys & A_BUTTON)
            {
                sItemUi.filterMode = (sItemUi.mode == CUSTOM_MGBA_ITEM_UI_MODE_SHOP)
                    ? CUSTOM_ITEM_UI_SHOP_FILTER_ALL
                    : CUSTOM_ITEM_UI_EQUIP_FILTER_OWNED;
                sItemUi.sortMode = CUSTOM_ITEM_UI_SORT_GROUP;
                RebuildFilteredList(focusId, sItemUi.filteredCount > 0u);
                sItemUi.sortFilterOpen = FALSE;
                CopyUtf8Capped(sItemUi.statusUtf8, sizeof(sItemUi.statusUtf8), "絞込・並替を初期設定に戻しました");
                PlaySE(SE_SELECT);
                sItemUi.dirty = TRUE;
            }
            return CUSTOM_ITEM_UI_ACTION_STAY;

        case CUSTOM_ITEM_UI_SF_ROW_CLOSE:
        default:
            if (gbaNewKeys & A_BUTTON)
            {
                sItemUi.sortFilterOpen = FALSE;
                PlaySE(SE_SELECT);
                sItemUi.dirty = TRUE;
            }
            return CUSTOM_ITEM_UI_ACTION_STAY;
        }
    }

    return CUSTOM_ITEM_UI_ACTION_STAY;
}

enum CustomItemUiAction CustomItemUi_StepInput(u16 gbaNewKeys, u16 newVkeys)
{
    if (!sItemUi.active)
        return CUSTOM_ITEM_UI_ACTION_EXIT;

    // Purchase confirmation modal intercepts all input above list and detail views.
    if (sItemUi.confirmOpen)
        return HandleConfirmModalInput(gbaNewKeys);

    // Unified [Y] Filter & Sort modal intercepts input above list.
    if (sItemUi.sortFilterOpen)
        return HandleSortFilterModalInput(gbaNewKeys, newVkeys);

    // Detail modal closes on [X] or [B] cleanly without modifying cursor.
    if (sItemUi.detailOpen)
    {
        if ((gbaNewKeys & (B_BUTTON | A_BUTTON)) || (newVkeys & CUSTOM_MGBA_VKEY_X))
        {
            sItemUi.detailOpen = FALSE;
            PlaySE(SE_SELECT);
            sItemUi.dirty = TRUE;
        }
        return CUSTOM_ITEM_UI_ACTION_STAY;
    }

    // [B] exits HPTM cleanly back to caller.
    if (gbaNewKeys & B_BUTTON)
        return CUSTOM_ITEM_UI_ACTION_EXIT;

    // Mode-specific Option 3 button contract:
    // - EQUIP mode (training-capable): [ZL]=能力, [ZR]=技, [START]=図鑑
    // - TEAM_OVR mode: [SELECT] dismisses back to Team Editor
    // - SHOP mode (non-training): [ZL]/[ZR]=fast page jump (-9/+9)
    if (sItemUi.mode == CUSTOM_MGBA_ITEM_UI_MODE_EQUIP)
    {
        if (newVkeys & CUSTOM_MGBA_VKEY_ZL)
            return CUSTOM_ITEM_UI_ACTION_SWITCH_STATE;
        if (newVkeys & CUSTOM_MGBA_VKEY_ZR)
            return CUSTOM_ITEM_UI_ACTION_SWITCH_MOVES;
        if ((gbaNewKeys & START_BUTTON) || (newVkeys & CUSTOM_MGBA_VKEY_POKEDEX))
            return CUSTOM_ITEM_UI_ACTION_OPEN_POKEDEX;
    }
    else if (sItemUi.mode == CUSTOM_MGBA_ITEM_UI_MODE_TEAM_OVR)
    {
        if (gbaNewKeys & SELECT_BUTTON)
            return CUSTOM_ITEM_UI_ACTION_EXIT;
    }
    else /* CUSTOM_MGBA_ITEM_UI_MODE_SHOP */
    {
        if ((newVkeys & CUSTOM_MGBA_VKEY_ZL) && sItemUi.filteredCount > 1u)
        {
            sItemUi.cursor = (sItemUi.cursor >= CUSTOM_ITEM_UI_FAST_PAGE_STEP)
                ? (u16)(sItemUi.cursor - CUSTOM_ITEM_UI_FAST_PAGE_STEP)
                : 0u;
            ClampScrollOffset();
            sItemUi.statusUtf8[0] = 0u;
            PlaySE(SE_SELECT);
            sItemUi.dirty = TRUE;
            return CUSTOM_ITEM_UI_ACTION_STAY;
        }
        if ((newVkeys & CUSTOM_MGBA_VKEY_ZR) && sItemUi.filteredCount > 1u)
        {
            u16 next = (u16)(sItemUi.cursor + CUSTOM_ITEM_UI_FAST_PAGE_STEP);
            sItemUi.cursor = (next < sItemUi.filteredCount) ? next : (u16)(sItemUi.filteredCount - 1u);
            ClampScrollOffset();
            sItemUi.statusUtf8[0] = 0u;
            PlaySE(SE_SELECT);
            sItemUi.dirty = TRUE;
            return CUSTOM_ITEM_UI_ACTION_STAY;
        }
    }

    // [X] opens item detail modal for the focused item (when not "なし" and list non-empty).
    if (newVkeys & CUSTOM_MGBA_VKEY_X)
    {
        if (sItemUi.filteredCount > 0u && GetFocusedEncodedId() != ITEM_NONE)
        {
            sItemUi.detailOpen = TRUE;
            PlaySE(SE_SELECT);
            sItemUi.dirty = TRUE;
        }
        else
        {
            PlaySE(SE_BOO);
        }
        return CUSTOM_ITEM_UI_ACTION_STAY;
    }

    // [L]/[R] switch category tabs.
    if (gbaNewKeys & (L_BUTTON | R_BUTTON))
    {
        u8 catCount = (sItemUi.mode == CUSTOM_MGBA_ITEM_UI_MODE_SHOP)
            ? CUSTOM_ITEM_UI_SHOP_CAT_COUNT
            : CUSTOM_ITEM_UI_EQUIP_CAT_COUNT;
        if (gbaNewKeys & L_BUTTON)
            sItemUi.category = (u8)((sItemUi.category + catCount - 1u) % catCount);
        else
            sItemUi.category = (u8)((sItemUi.category + 1u) % catCount);
        sItemUi.cursor = 0u;
        sItemUi.scrollOffset = 0u;
        sItemUi.statusUtf8[0] = 0u;
        RebuildFilteredList(0u, FALSE);
        PlaySE(SE_SELECT);
        sItemUi.dirty = TRUE;
        return CUSTOM_ITEM_UI_ACTION_STAY;
    }

    // [Y] opens unified Filter & Sort modal (絞込 + 分類順/ID順/ランク順).
    if (newVkeys & CUSTOM_MGBA_VKEY_Y)
    {
        sItemUi.sortFilterOpen = TRUE;
        sItemUi.sortFilterCursor = (sItemUi.mode == CUSTOM_MGBA_ITEM_UI_MODE_SHOP || sItemUi.allowInlineBuy)
            ? CUSTOM_ITEM_UI_SF_ROW_FILTER
            : CUSTOM_ITEM_UI_SF_ROW_SORT;
        sItemUi.statusUtf8[0] = 0u;
        PlaySE(SE_SELECT);
        sItemUi.dirty = TRUE;
        return CUSTOM_ITEM_UI_ACTION_STAY;
    }

    // D-Pad vertical navigation (wraps around list ends).
    if ((gbaNewKeys & DPAD_UP) && sItemUi.filteredCount > 1u)
    {
        sItemUi.cursor = (sItemUi.cursor == 0u)
            ? (u16)(sItemUi.filteredCount - 1u)
            : (u16)(sItemUi.cursor - 1u);
        ClampScrollOffset();
        sItemUi.statusUtf8[0] = 0u;
        PlaySE(SE_SELECT);
        sItemUi.dirty = TRUE;
        return CUSTOM_ITEM_UI_ACTION_STAY;
    }
    if ((gbaNewKeys & DPAD_DOWN) && sItemUi.filteredCount > 1u)
    {
        sItemUi.cursor = (u16)((sItemUi.cursor + 1u) % sItemUi.filteredCount);
        ClampScrollOffset();
        sItemUi.statusUtf8[0] = 0u;
        PlaySE(SE_SELECT);
        sItemUi.dirty = TRUE;
        return CUSTOM_ITEM_UI_ACTION_STAY;
    }

    // D-Pad LEFT/RIGHT also jumps 1 page inside list for keyboard/D-Pad ergonomics.
    if ((gbaNewKeys & DPAD_LEFT) && sItemUi.filteredCount > 1u)
    {
        sItemUi.cursor = (sItemUi.cursor >= CUSTOM_ITEM_UI_FAST_PAGE_STEP)
            ? (u16)(sItemUi.cursor - CUSTOM_ITEM_UI_FAST_PAGE_STEP)
            : 0u;
        ClampScrollOffset();
        sItemUi.statusUtf8[0] = 0u;
        PlaySE(SE_SELECT);
        sItemUi.dirty = TRUE;
        return CUSTOM_ITEM_UI_ACTION_STAY;
    }
    if ((gbaNewKeys & DPAD_RIGHT) && sItemUi.filteredCount > 1u)
    {
        u16 next = (u16)(sItemUi.cursor + CUSTOM_ITEM_UI_FAST_PAGE_STEP);
        sItemUi.cursor = (next < sItemUi.filteredCount) ? next : (u16)(sItemUi.filteredCount - 1u);
        ClampScrollOffset();
        sItemUi.statusUtf8[0] = 0u;
        PlaySE(SE_SELECT);
        sItemUi.dirty = TRUE;
        return CUSTOM_ITEM_UI_ACTION_STAY;
    }

    // [A] equips an owned item or opens BP purchase confirmation for an unlocked unowned item.
    if (gbaNewKeys & A_BUTTON)
        return HandleConfirmPressOnFocusedRow();

    return CUSTOM_ITEM_UI_ACTION_STAY;
}

void CustomItemUi_BuildPacket(struct CustomMgbaItemUiPacket *outPkt)
{
    u8 uiFlags = 0u;
    u32 r;

    if (outPkt == NULL)
        return;

    memset(outPkt, 0, sizeof(*outPkt));
    outPkt->magic = CUSTOM_MGBA_EXT_ITEM_UI_MAGIC;
    outPkt->version = CUSTOM_MGBA_EXT_ABI_VERSION;
    outPkt->screenId = CUSTOM_MGBA_CMD_ITEM_UI_V1;

    outPkt->mode = sItemUi.mode;
    outPkt->category = sItemUi.category;
    outPkt->filterMode = sItemUi.filterMode;
    outPkt->cursor = sItemUi.cursor;
    outPkt->scrollOffset = sItemUi.scrollOffset;
    outPkt->totalCount = sItemUi.filteredCount;
    outPkt->battlePoints = CustomColosseum_GetBp();
    outPkt->ownedBattleCount = CustomColosseum_CountOwnedBattleItems();
    outPkt->totalBattleCount = CustomColosseum_GetBattleItemCount();
    outPkt->targetSpecies = sItemUi.targetSpecies;
    outPkt->currentHeldItem = sItemUi.currentHeldItem;
    outPkt->targetLevel = sItemUi.targetLevel;
    outPkt->targetType1 = sItemUi.targetType1;
    outPkt->targetType2 = sItemUi.targetType2;
#if CUSTOM_BALANCE
    outPkt->balanceModeMask = CustomBalance_GetActiveModeMask();
#endif
    outPkt->clearedBaseCups = CustomColosseum_CountClearedBaseCups();
    outPkt->castleCleared = CustomColosseum_IsCastleCleared() ? 1u : 0u;
    outPkt->teamIndex = sItemUi.teamIndex;
    outPkt->confirmItemId = sItemUi.confirmItemId;
    outPkt->confirmCostBp = sItemUi.confirmCostBp;
    outPkt->confirmIsNonItem = sItemUi.confirmIsNonItem ? 1u : 0u;
    outPkt->confirmEquipAfter = sItemUi.confirmEquipAfter ? 1u : 0u;
    outPkt->editorPendingBp = sItemUi.editorPendingBp;
    outPkt->sortMode = sItemUi.sortMode;
    outPkt->sortFilterOpen = sItemUi.sortFilterOpen ? 1u : 0u;
    outPkt->sortFilterCursor = sItemUi.sortFilterCursor;

    if (sItemUi.standalone)
        uiFlags |= CUSTOM_MGBA_ITEM_UI_FLAG_STANDALONE;
    if (sItemUi.returnToPicker)
        uiFlags |= CUSTOM_MGBA_ITEM_UI_FLAG_RETURN_TO_PICKER;
    if (CustomColosseum_IsSandboxUnlocked())
        uiFlags |= CUSTOM_MGBA_ITEM_UI_FLAG_SANDBOX;
#if CUSTOM_ECONOMY
    if (CustomEconomy_IsCategoryFree(CUSTOM_ECON_CAT_ITEM_PACK))
        uiFlags |= CUSTOM_MGBA_ITEM_UI_FLAG_ITEM_FREE;
#endif
    if (sItemUi.detailOpen)
        uiFlags |= CUSTOM_MGBA_ITEM_UI_FLAG_DETAIL_OPEN;
    if (sItemUi.confirmOpen)
        uiFlags |= CUSTOM_MGBA_ITEM_UI_FLAG_CONFIRM_OPEN;
    if (sItemUi.confirmYes)
        uiFlags |= CUSTOM_MGBA_ITEM_UI_FLAG_CONFIRM_YES;
    if (sItemUi.draftDirty)
        uiFlags |= CUSTOM_MGBA_ITEM_UI_FLAG_DRAFT_DIRTY;
    outPkt->uiFlags = uiFlags;

    for (r = 0u; r < CUSTOM_MGBA_ITEM_UI_VISIBLE_ROWS; r++)
    {
        u16 idx = (u16)(sItemUi.scrollOffset + r);
        u16 encoded;
        struct CustomMgbaItemUiRow *dst;

        if (idx >= sItemUi.filteredCount)
            break;

        encoded = sFilteredIds[idx];
        dst = &outPkt->rows[r];

        if ((encoded & CUSTOM_ITEM_UI_ROW_SPECIAL_BIT) != 0u)
        {
            u8 shopId = (u8)(encoded & 0x7FFFu);
            const struct CustomColosseumShopDef *shop = CustomColosseum_GetShopDef(shopId);
            bool32 owned = CustomColosseum_IsShopItemPurchased(shopId);
            bool32 unlocked = CustomColosseum_IsShopItemUnlocked(shopId);
            u16 cost = CustomColosseum_GetShopEffectiveCostBp(shopId);
            u8 rf = CUSTOM_MGBA_ITEM_ROW_FLAG_NON_ITEM;

            dst->itemOrShopId = shopId;
            dst->costBp = owned ? 0u : cost;
            dst->rankTier = CUSTOM_ITEM_RANK_NONE;
            dst->gate = (shop != NULL) ? (u8)shop->progressionGate : 0u;
            dst->category = CUSTOM_ITEM_UI_SHOP_CAT_SPECIAL;
            if (owned)
                rf |= CUSTOM_MGBA_ITEM_ROW_FLAG_OWNED;
            if (unlocked)
                rf |= CUSTOM_MGBA_ITEM_ROW_FLAG_UNLOCKED;
            if (!owned && cost == 0u)
                rf |= CUSTOM_MGBA_ITEM_ROW_FLAG_FREE;
            dst->flags = rf;
        }
        else if (encoded == ITEM_NONE)
        {
            dst->itemOrShopId = ITEM_NONE;
            dst->costBp = 0u;
            dst->rankTier = CUSTOM_ITEM_RANK_NONE;
            dst->gate = CUSTOM_COLOSSEUM_SHOP_GATE_NONE;
            dst->category = 0u;
            dst->flags = (u8)(CUSTOM_MGBA_ITEM_ROW_FLAG_NONE
                            | CUSTOM_MGBA_ITEM_ROW_FLAG_OWNED
                            | CUSTOM_MGBA_ITEM_ROW_FLAG_UNLOCKED
                            | ((sItemUi.currentHeldItem == ITEM_NONE) ? CUSTOM_MGBA_ITEM_ROW_FLAG_EQUIPPED : 0u));
        }
        else
        {
            enum Item item = (enum Item)encoded;
            const struct CustomColosseumBattleItemEntry *ent = CustomColosseum_FindBattleItem(item);
            bool32 owned = (ent != NULL)
                ? IsBattleItemOwnedForUi(item)
                : CustomOwnedItems_IsHeldItemCandidate(item, CUSTOM_HELD_ITEM_CAT_ALL);
            bool32 unlocked = (ent != NULL) ? CustomColosseum_IsBattleItemUnlocked(item) : TRUE;
            u16 cost = (ent != NULL && !owned) ? CustomColosseum_GetBattleItemEffectiveCostBp(item) : 0u;
            u8 rf = 0u;

            dst->itemOrShopId = (u16)item;
            dst->costBp = cost;
            dst->rankTier = (ent != NULL) ? ent->rankTier : CUSTOM_ITEM_RANK_NONE;
            dst->gate = (ent != NULL) ? ent->gate : CUSTOM_COLOSSEUM_SHOP_GATE_NONE;
            dst->category = (ent != NULL) ? ent->category : CUSTOM_BATTLE_ITEM_CAT_GENERAL;
            outPkt->rowSubGroups[r] = (ent != NULL) ? ent->subGroup : CUSTOM_ITEM_SUB_NONE;
            if (owned)
                rf |= CUSTOM_MGBA_ITEM_ROW_FLAG_OWNED;
            if (unlocked)
                rf |= CUSTOM_MGBA_ITEM_ROW_FLAG_UNLOCKED;
            if (sItemUi.mode != CUSTOM_MGBA_ITEM_UI_MODE_SHOP && sItemUi.currentHeldItem == (u16)item)
                rf |= CUSTOM_MGBA_ITEM_ROW_FLAG_EQUIPPED;
            if (!owned && cost == 0u && ent != NULL)
                rf |= CUSTOM_MGBA_ITEM_ROW_FLAG_FREE;
            dst->flags = rf;
        }
        outPkt->rowCount++;
    }

    memcpy(outPkt->statusUtf8, sItemUi.statusUtf8, sizeof(outPkt->statusUtf8));
    memcpy(outPkt->targetNickUtf8, sItemUi.targetNickUtf8, sizeof(outPkt->targetNickUtf8));
}

void CustomItemUi_Publish(void)
{
    struct CustomMgbaItemUiPacket pkt;

    CustomItemUi_BuildPacket(&pkt);
    CustomMgbaExt_PublishItemUi(&pkt);
    sItemUi.dirty = FALSE;
}

const struct CustomItemUiState *CustomItemUi_GetState(void)
{
    return &sItemUi;
}

u16 CustomItemUi_GetChosenItem(void)
{
    return sItemUi.chosenItem;
}

#endif // CUSTOM_MGBA_EXT && CUSTOM_COLOSSEUM

#include "global.h"
#include "event_data.h"
#include "event_object_movement.h"
#include "field_control_avatar.h"
#include "field_player_avatar.h"
#include "field_screen_effect.h"
#include "main.h"
#include "overworld.h"
#include "palette.h"
#include "pokemon.h"
#include "pokemon_summary_screen.h"
#include "script.h"
#include "sound.h"
#include "task.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/pokemon.h"
#include "constants/rgb.h"
#include "constants/songs.h"
#include "constants/species.h"
#include "custom/economy.h"
#include "custom/mgba_ext.h"
#include "custom/poketopia_home.h"
#include "custom/save_data.h"
#include "custom/scout.h"
#include "custom/scout_ui.h"

#if CUSTOM_MGBA_EXT && CUSTOM_SCOUT

#define CUSTOM_SCOUT_MAX_CATALOG_SORT 128u

static EWRAM_DATA struct CustomScoutUiState sScoutUi = {0};
static EWRAM_DATA u16 sDirectSortedOrder[CUSTOM_SCOUT_MAX_CATALOG_SORT] = {0};
static EWRAM_DATA u16 sDirectSortedCount = 0;

static void Task_CustomScoutUi(u8 taskId);

static void CopyUtf8(u8 *dst, const char *src, u32 maxBytes)
{
    u32 i;

    if (dst == NULL || maxBytes == 0)
        return;
    if (src == NULL)
    {
        dst[0] = 0;
        return;
    }

    for (i = 0; i + 1u < maxBytes && src[i] != '\0'; i++)
        dst[i] = (u8)src[i];
    dst[i] = 0;
}

static void SetStatus(enum CustomScoutResult code, const char *utf8)
{
    sScoutUi.statusCode = (u8)code;
    CopyUtf8(sScoutUi.statusUtf8, utf8, sizeof(sScoutUi.statusUtf8));
}

static const char *GetSortToast(u8 sortMode)
{
    switch (sortMode)
    {
    case CUSTOM_MGBA_SCOUT_SORT_TYPE:
        return "並替：タイプ順";
    case CUSTOM_MGBA_SCOUT_SORT_PRICE_ASC:
        return "並替：価格が安い順";
    case CUSTOM_MGBA_SCOUT_SORT_PRICE_DESC:
        return "並替：価格が高い順";
    default:
        return "並替：ティア順";
    }
}

static s32 CompareDirectCatalogIndices(u16 idxA, u16 idxB, u8 sortMode)
{
    const struct CustomScoutEntry *a = CustomScout_GetCatalogEntry(idxA);
    const struct CustomScoutEntry *b = CustomScout_GetCatalogEntry(idxB);

    if (a == NULL || b == NULL)
        return (idxA < idxB) ? -1 : ((idxA > idxB) ? 1 : 0);

    if (sortMode == CUSTOM_MGBA_SCOUT_SORT_TYPE)
    {
        u8 ta = gSpeciesInfo[a->species].types[0];
        u8 tb = gSpeciesInfo[b->species].types[0];
        if (ta != tb)
            return (ta < tb) ? -1 : 1;
        if (a->rarity != b->rarity)
            return (a->rarity < b->rarity) ? -1 : 1;
    }
    else if (sortMode == CUSTOM_MGBA_SCOUT_SORT_PRICE_ASC)
    {
        u32 pa = CustomScout_GetDirectBaseCost(idxA);
        u32 pb = CustomScout_GetDirectBaseCost(idxB);
        if (pa != pb)
            return (pa < pb) ? -1 : 1;
    }
    else if (sortMode == CUSTOM_MGBA_SCOUT_SORT_PRICE_DESC)
    {
        u32 pa = CustomScout_GetDirectBaseCost(idxA);
        u32 pb = CustomScout_GetDirectBaseCost(idxB);
        if (pa != pb)
            return (pa > pb) ? -1 : 1;
    }
    else
    {
        /* Default: Tier / rarity ascending, then deterministic catalog order. */
        if (a->requiredTier != b->requiredTier)
            return (a->requiredTier < b->requiredTier) ? -1 : 1;
        if (a->rarity != b->rarity)
            return (a->rarity < b->rarity) ? -1 : 1;
    }

    if (idxA == idxB)
        return 0;
    return (idxA < idxB) ? -1 : 1;
}

static void NormalizeDirectScroll(void)
{
    u16 vis = CUSTOM_MGBA_SCOUT_DIRECT_VISIBLE;

    if (sDirectSortedCount == 0)
    {
        sScoutUi.directCursor = 0;
        sScoutUi.directScroll = 0;
        return;
    }

    if (sScoutUi.directCursor >= sDirectSortedCount)
        sScoutUi.directCursor = (u16)(sDirectSortedCount - 1u);

    if (sScoutUi.directCursor < sScoutUi.directScroll)
        sScoutUi.directScroll = sScoutUi.directCursor;
    else if (sScoutUi.directCursor >= sScoutUi.directScroll + vis)
        sScoutUi.directScroll = (u16)(sScoutUi.directCursor - vis + 1u);

    if (sDirectSortedCount <= vis)
        sScoutUi.directScroll = 0;
    else if (sScoutUi.directScroll > (u16)(sDirectSortedCount - vis))
        sScoutUi.directScroll = (u16)(sDirectSortedCount - vis);
}

static void RebuildDirectCatalogOrder(void)
{
    static const u16 sGaps[] = { 57, 23, 10, 4, 1 };
    u16 count = CustomScout_GetCatalogCount();
    u16 i;
    u32 g;

    if (count > CUSTOM_SCOUT_MAX_CATALOG_SORT)
        count = CUSTOM_SCOUT_MAX_CATALOG_SORT;

    for (i = 0; i < count; i++)
        sDirectSortedOrder[i] = i;
    sDirectSortedCount = count;

    // Non-recursive Shell sort keeps stack tiny on ARM7TDMI.
    for (g = 0; g < ARRAY_COUNT(sGaps); g++)
    {
        u16 gap = sGaps[g];
        if (gap >= count)
            continue;
        for (i = gap; i < count; i++)
        {
            u16 temp = sDirectSortedOrder[i];
            u16 j = i;
            while (j >= gap && CompareDirectCatalogIndices(temp, sDirectSortedOrder[j - gap], sScoutUi.directSortMode) < 0)
            {
                sDirectSortedOrder[j] = sDirectSortedOrder[j - gap];
                j = (u16)(j - gap);
            }
            sDirectSortedOrder[j] = temp;
        }
    }

    NormalizeDirectScroll();
}

static u16 GetFocusedDirectCatalogIndex(void)
{
    if (sDirectSortedCount == 0 || sScoutUi.directCursor >= sDirectSortedCount)
        return 0;

    return sDirectSortedOrder[sScoutUi.directCursor];
}

static const char *GetTierLockMessage(u8 requiredTier)
{
    const struct CustomScoutTierDef *def = CustomScout_GetTierDef(requiredTier);

    if (def != NULL && def->unlockHintUtf8 != NULL)
        return def->unlockHintUtf8;

    return "未解放のティアです";
}

static const char *DescribeScoutError(enum CustomScoutResult err, u8 requiredTier)
{
    switch (err)
    {
    case CUSTOM_SCOUT_ERR_TIER_LOCKED:
        return GetTierLockMessage(requiredTier);
    case CUSTOM_SCOUT_ERR_INSUFFICIENT_MONEY:
        return "お金が足りません";
    case CUSTOM_SCOUT_ERR_STORAGE_FULL:
        return "手持ちとPCが満杯のため受け取れません";
    case CUSTOM_SCOUT_ERR_ALREADY_CLAIMED:
        return "すでに受け取り済みです";
    default:
        return "スカウトを実行できませんでした";
    }
}

static u16 ResolveEntryDefaultAbility(const struct CustomScoutEntry *entry)
{
    const struct SpeciesInfo *info;

    if (entry == NULL || entry->species == SPECIES_NONE || entry->species >= NUM_SPECIES)
        return 0;

    info = &gSpeciesInfo[entry->species];
    if (entry->abilitySlot < NUM_ABILITY_SLOTS && info->abilities[entry->abilitySlot] != ABILITY_NONE)
        return (u16)info->abilities[entry->abilitySlot];
    return (u16)info->abilities[0];
}

static void FillCardFromSession(struct CustomMgbaScoutCard *outCard, u8 idx)
{
    const struct CustomScoutSession *session = CustomScout_GetSession();
    struct Pokemon mon;
    enum Species species;
    const struct CustomScoutEntry *entry;

    memset(outCard, 0, sizeof(*outCard));
    if (session == NULL || !session->active || idx >= CUSTOM_SCOUT_GACHA_CANDIDATE_COUNT)
        return;

    mon = session->candidates[idx];
    species = GetMonData(&mon, MON_DATA_SPECIES);
    if (species == SPECIES_NONE || species >= NUM_SPECIES)
        return;

    entry = CustomScout_GetCatalogEntry(session->catalogIndices[idx]);
    outCard->species = (u16)species;
    outCard->ability = (u16)GetMonAbility(&mon);
    outCard->heldItem = (u16)GetMonData(&mon, MON_DATA_HELD_ITEM);
    outCard->move0 = (u16)GetMonData(&mon, MON_DATA_MOVE1);
    outCard->level = (u8)GetMonData(&mon, MON_DATA_LEVEL);
    outCard->rarity = session->rarities[idx];
    outCard->type1 = gSpeciesInfo[species].types[0];
    outCard->type2 = gSpeciesInfo[species].types[1];
    outCard->teraType = (u8)GetMonData(&mon, MON_DATA_TERA_TYPE);
    outCard->nature = (u8)GetMonData(&mon, MON_DATA_HIDDEN_NATURE);
    outCard->isShiny = GetMonData(&mon, MON_DATA_IS_SHINY) ? 1u : 0u;
    outCard->flags = 0;
    if (session->claimed && session->claimedIndex == idx)
        outCard->flags |= (1u << 0);
    if (entry != NULL && entry->ivSpeedZero)
        outCard->flags |= (1u << 1);
}

static void FillDirectRow(struct CustomMgbaScoutCatalogRow *outRow, u16 catalogIndex)
{
    const struct CustomScoutEntry *entry = CustomScout_GetCatalogEntry(catalogIndex);

    memset(outRow, 0, sizeof(*outRow));
    if (entry == NULL)
        return;

    outRow->price = CustomScout_GetDirectCost(catalogIndex);
    outRow->species = (u16)entry->species;
    outRow->ability = ResolveEntryDefaultAbility(entry);
    outRow->catalogIndex = catalogIndex;
    outRow->rarity = entry->rarity;
    outRow->requiredTier = entry->requiredTier;
    outRow->type1 = gSpeciesInfo[entry->species].types[0];
    outRow->type2 = gSpeciesInfo[entry->species].types[1];
    outRow->unlocked = CustomScout_IsEntryUnlocked(catalogIndex) ? 1u : 0u;
    outRow->nature = entry->nature;
}

/* =========================================================================
 * Public initialization, packet serialization, and state machine
 * ========================================================================= */

void CustomScoutUi_Init(void)
{
    u8 unlockedTier;

    if (!CustomSave_IsValid())
        CustomSave_InitDefaults();

    memset(&sScoutUi, 0, sizeof(sScoutUi));
    unlockedTier = CustomScout_GetUnlockedTier();
    sScoutUi.active = TRUE;
    sScoutUi.mode = CUSTOM_MGBA_SCOUT_MODE_GACHA;
    sScoutUi.phase = CUSTOM_MGBA_SCOUT_PHASE_SETUP;
    sScoutUi.selectedTier = unlockedTier;
    sScoutUi.gachaCursor = 0;
    sScoutUi.confirmCursor = 0;
    sScoutUi.directSortMode = CUSTOM_MGBA_SCOUT_SORT_TIER;
    sScoutUi.resultBoxId = 0xFFu;
    sScoutUi.resultBoxPos = 0xFFu;

    // Resume an in-progress unclaimed Gacha session if one is still active in EWRAM.
    if (CustomScout_GetSession()->active && !CustomScout_GetSession()->claimed)
    {
        sScoutUi.phase = CUSTOM_MGBA_SCOUT_PHASE_PICK9;
        sScoutUi.selectedTier = CustomScout_GetSession()->tier;
        sScoutUi.gachaCursor = CustomScout_GetSession()->cursor;
    }

    RebuildDirectCatalogOrder();
    SetStatus(CUSTOM_SCOUT_OK, "ティアを選んで9候補を抽選できます");
}

void CustomScoutUi_BuildPacket(struct CustomMgbaScoutPacket *outPkt)
{
    const struct CustomScoutTierDef *tierDef;
    const u8 *weights;
    u32 i;
    u8 masterMask = 0;
    u8 visCount = 0;

    if (outPkt == NULL)
        return;

    memset(outPkt, 0, sizeof(*outPkt));
    outPkt->magic = CUSTOM_MGBA_EXT_SCOUT_MAGIC;
    outPkt->version = CUSTOM_MGBA_EXT_ABI_VERSION;
    outPkt->screenId = CUSTOM_MGBA_CMD_SCOUT_V1;

    outPkt->playerMoney = CustomEconomy_GetMoney();
    outPkt->playerBp = CustomEconomy_GetBp();
    outPkt->freeSlots = CustomScout_CountAvailableStorageSlots();
    outPkt->directTotal = sDirectSortedCount;
    outPkt->directCursor = sScoutUi.directCursor;
    outPkt->directScroll = sScoutUi.directScroll;
    outPkt->resultSpecies = sScoutUi.resultSpecies;

    outPkt->mode = sScoutUi.mode;
    outPkt->phase = sScoutUi.phase;
    outPkt->unlockedTier = CustomScout_GetUnlockedTier();
    outPkt->selectedTier = sScoutUi.selectedTier;

    for (i = 0; i < CUSTOM_SCOUT_TIER_COUNT; i++)
    {
        if (CustomScout_HasMasterBonusForTier((u8)i))
            masterMask |= (u8)(1u << i);
    }
    outPkt->masterBonusMask = masterMask;
    outPkt->freeFlags = CustomEconomy_GetEffectiveFreeMask();
    outPkt->sandboxUnlocked = CustomEconomy_IsSandboxAllFree() ? 1u : 0u;
    outPkt->gachaCursor = sScoutUi.gachaCursor;
    outPkt->confirmCursor = sScoutUi.confirmCursor;
    outPkt->directSortMode = sScoutUi.directSortMode;
    outPkt->resultRarity = sScoutUi.resultRarity;
    outPkt->resultDest = sScoutUi.resultDest;
    outPkt->resultBoxId = sScoutUi.resultBoxId;
    outPkt->resultBoxPos = sScoutUi.resultBoxPos;
    outPkt->statusCode = sScoutUi.statusCode;

    if (sScoutUi.mode == CUSTOM_MGBA_SCOUT_MODE_GACHA)
    {
        outPkt->activeCost = CustomScout_GetGachaCost(sScoutUi.selectedTier);
        outPkt->baseCost = CustomScout_GetGachaBaseCost(sScoutUi.selectedTier);
    }
    else
    {
        u16 catIdx = GetFocusedDirectCatalogIndex();
        outPkt->activeCost = CustomScout_GetDirectCost(catIdx);
        outPkt->baseCost = CustomScout_GetDirectBaseCost(catIdx);
    }

    tierDef = CustomScout_GetTierDef(sScoutUi.selectedTier);
    if (tierDef != NULL)
    {
        weights = CustomScout_HasMasterBonusForTier(sScoutUi.selectedTier)
            ? tierDef->masterWeights
            : tierDef->weights;
        for (i = 0; i < CUSTOM_SCOUT_RARITY_COUNT; i++)
            outPkt->activeWeights[i] = weights[i];
    }

    if (CustomScout_GetSession()->active)
    {
        for (i = 0; i < CUSTOM_MGBA_SCOUT_CANDIDATE_COUNT; i++)
            FillCardFromSession(&outPkt->candidates[i], (u8)i);
    }

    for (i = 0; i < CUSTOM_MGBA_SCOUT_DIRECT_VISIBLE; i++)
    {
        u32 idx = (u32)sScoutUi.directScroll + i;
        if (idx >= sDirectSortedCount)
            break;
        FillDirectRow(&outPkt->directRows[i], sDirectSortedOrder[idx]);
        visCount++;
    }
    outPkt->directVisibleCount = visCount;

    CopyUtf8(outPkt->statusUtf8, (const char *)sScoutUi.statusUtf8, sizeof(outPkt->statusUtf8));
}

void CustomScoutUi_Publish(void)
{
    struct CustomMgbaScoutPacket pkt;

    CustomScoutUi_BuildPacket(&pkt);
    CustomMgbaExt_PublishScout(&pkt);
}

const struct CustomScoutUiState *CustomScoutUi_GetState(void)
{
    return &sScoutUi;
}

void CustomScoutUi_AckPendingSummary(void)
{
    sScoutUi.pendingSummary = FALSE;
}

static bool32 HandleGachaSetupInput(u16 newKeys)
{
    // B closes Scout UI cleanly.
    if (newKeys & B_BUTTON)
    {
        sScoutUi.active = FALSE;
        CustomMgbaExt_HideOverlay();
        return FALSE;
    }

    // L/R switches between Gacha and Direct Scout tabs.
    if (newKeys & (L_BUTTON | R_BUTTON))
    {
        sScoutUi.mode = CUSTOM_MGBA_SCOUT_MODE_DIRECT;
        sScoutUi.phase = CUSTOM_MGBA_SCOUT_PHASE_SETUP;
        SetStatus(CUSTOM_SCOUT_OK, "欲しいポケモンを指名してスカウトできます");
        PlaySE(SE_SELECT);
        CustomScoutUi_Publish();
        return TRUE;
    }

    // Up/Down/Left/Right selects target Gacha tier [0..3] (including locked preview).
    if (newKeys & (DPAD_UP | DPAD_LEFT))
    {
        sScoutUi.selectedTier = (sScoutUi.selectedTier == 0)
            ? (u8)(CUSTOM_SCOUT_TIER_COUNT - 1u)
            : (u8)(sScoutUi.selectedTier - 1u);
        SetStatus(CUSTOM_SCOUT_OK, NULL);
        PlaySE(SE_SELECT);
        CustomScoutUi_Publish();
        return TRUE;
    }
    if (newKeys & (DPAD_DOWN | DPAD_RIGHT))
    {
        sScoutUi.selectedTier = (u8)((sScoutUi.selectedTier + 1u) % CUSTOM_SCOUT_TIER_COUNT);
        SetStatus(CUSTOM_SCOUT_OK, NULL);
        PlaySE(SE_SELECT);
        CustomScoutUi_Publish();
        return TRUE;
    }

    // A or START rolls 9 unique candidates for selectedTier.
    if (newKeys & (A_BUTTON | START_BUTTON))
    {
        enum CustomScoutResult res = CustomScout_StartGacha(sScoutUi.selectedTier);
        if (res == CUSTOM_SCOUT_OK)
        {
            sScoutUi.phase = CUSTOM_MGBA_SCOUT_PHASE_PICK9;
            sScoutUi.gachaCursor = 0;
            CustomScout_SetSessionCursor(0);
            SetStatus(CUSTOM_SCOUT_OK, "9候補を抽選しました！ 1匹選んでください");
            PlaySE(SE_SELECT);
        }
        else
        {
            SetStatus(res, DescribeScoutError(res, sScoutUi.selectedTier));
            PlaySE(SE_BOO);
        }
        CustomScoutUi_Publish();
        return TRUE;
    }

    return TRUE;
}

static bool32 HandleGachaPick9Input(u16 newKeys)
{
    u8 row = (u8)(sScoutUi.gachaCursor / 3u);
    u8 col = (u8)(sScoutUi.gachaCursor % 3u);

    // B opens uncollected leave confirmation dialog defaulting safely to NO (0).
    if (newKeys & B_BUTTON)
    {
        sScoutUi.phase = CUSTOM_MGBA_SCOUT_PHASE_EXIT_CONFIRM;
        sScoutUi.confirmCursor = 0;
        SetStatus(CUSTOM_SCOUT_OK, "未受け取りのまま終了しますか？（返金なし）");
        PlaySE(SE_SELECT);
        CustomScoutUi_Publish();
        return TRUE;
    }

    // SELECT opens standard GBA Pokemon Summary Screen for the 9 EWRAM candidates.
    if (newKeys & SELECT_BUTTON)
    {
        CustomScout_SetSessionCursor(sScoutUi.gachaCursor);
        sScoutUi.pendingSummary = TRUE;
        PlaySE(SE_SELECT);
        return TRUE;
    }

    // 3x3 D-Pad cursor navigation with wrap-around.
    if (newKeys & DPAD_LEFT)
    {
        col = (col == 0) ? 2u : (u8)(col - 1u);
        sScoutUi.gachaCursor = (u8)(row * 3u + col);
        CustomScout_SetSessionCursor(sScoutUi.gachaCursor);
        SetStatus(CUSTOM_SCOUT_OK, NULL);
        PlaySE(SE_SELECT);
        CustomScoutUi_Publish();
        return TRUE;
    }
    if (newKeys & DPAD_RIGHT)
    {
        col = (u8)((col + 1u) % 3u);
        sScoutUi.gachaCursor = (u8)(row * 3u + col);
        CustomScout_SetSessionCursor(sScoutUi.gachaCursor);
        SetStatus(CUSTOM_SCOUT_OK, NULL);
        PlaySE(SE_SELECT);
        CustomScoutUi_Publish();
        return TRUE;
    }
    if (newKeys & DPAD_UP)
    {
        row = (row == 0) ? 2u : (u8)(row - 1u);
        sScoutUi.gachaCursor = (u8)(row * 3u + col);
        CustomScout_SetSessionCursor(sScoutUi.gachaCursor);
        SetStatus(CUSTOM_SCOUT_OK, NULL);
        PlaySE(SE_SELECT);
        CustomScoutUi_Publish();
        return TRUE;
    }
    if (newKeys & DPAD_DOWN)
    {
        row = (u8)((row + 1u) % 3u);
        sScoutUi.gachaCursor = (u8)(row * 3u + col);
        CustomScout_SetSessionCursor(sScoutUi.gachaCursor);
        SetStatus(CUSTOM_SCOUT_OK, NULL);
        PlaySE(SE_SELECT);
        CustomScoutUi_Publish();
        return TRUE;
    }

    // A or START opens claim confirmation dialog for the focused candidate.
    if (newKeys & (A_BUTTON | START_BUTTON))
    {
        sScoutUi.phase = CUSTOM_MGBA_SCOUT_PHASE_CONFIRM;
        sScoutUi.confirmCursor = 1u;
        SetStatus(CUSTOM_SCOUT_OK, "このポケモンを受け取りますか？");
        PlaySE(SE_SELECT);
        CustomScoutUi_Publish();
        return TRUE;
    }

    return TRUE;
}

static bool32 HandleDirectSetupInput(u16 newKeys, u16 newlyPressedVkeys)
{
    u16 pageStep = CUSTOM_MGBA_SCOUT_DIRECT_VISIBLE;

    // B closes Scout UI cleanly.
    if (newKeys & B_BUTTON)
    {
        sScoutUi.active = FALSE;
        CustomMgbaExt_HideOverlay();
        return FALSE;
    }

    // L/R switches back to Gacha tab.
    if (newKeys & (L_BUTTON | R_BUTTON))
    {
        sScoutUi.mode = CUSTOM_MGBA_SCOUT_MODE_GACHA;
        sScoutUi.phase = CUSTOM_MGBA_SCOUT_PHASE_SETUP;
        SetStatus(CUSTOM_SCOUT_OK, "ティアを選んで9候補を抽選できます");
        PlaySE(SE_SELECT);
        CustomScoutUi_Publish();
        return TRUE;
    }

    // Virtual [Y] or SELECT cycles catalog sort order (Tier / Type / Price asc / Price desc).
    if ((newlyPressedVkeys & CUSTOM_MGBA_VKEY_Y) || (newKeys & SELECT_BUTTON))
    {
        sScoutUi.directSortMode = (u8)((sScoutUi.directSortMode + 1u) % CUSTOM_MGBA_SCOUT_SORT_COUNT);
        sScoutUi.directCursor = 0;
        sScoutUi.directScroll = 0;
        RebuildDirectCatalogOrder();
        SetStatus(CUSTOM_SCOUT_OK, GetSortToast(sScoutUi.directSortMode));
        PlaySE(SE_SELECT);
        CustomScoutUi_Publish();
        return TRUE;
    }

    if (sDirectSortedCount == 0)
        return TRUE;

    // Up/Down steps single row; Left/Right jumps by one 8-row page.
    if (newKeys & DPAD_UP)
    {
        sScoutUi.directCursor = (sScoutUi.directCursor == 0)
            ? (u16)(sDirectSortedCount - 1u)
            : (u16)(sScoutUi.directCursor - 1u);
        NormalizeDirectScroll();
        SetStatus(CUSTOM_SCOUT_OK, NULL);
        PlaySE(SE_SELECT);
        CustomScoutUi_Publish();
        return TRUE;
    }
    if (newKeys & DPAD_DOWN)
    {
        sScoutUi.directCursor = (u16)((sScoutUi.directCursor + 1u) % sDirectSortedCount);
        NormalizeDirectScroll();
        SetStatus(CUSTOM_SCOUT_OK, NULL);
        PlaySE(SE_SELECT);
        CustomScoutUi_Publish();
        return TRUE;
    }
    if (newKeys & DPAD_LEFT)
    {
        if (sScoutUi.directCursor >= pageStep)
            sScoutUi.directCursor = (u16)(sScoutUi.directCursor - pageStep);
        else
            sScoutUi.directCursor = 0;
        NormalizeDirectScroll();
        SetStatus(CUSTOM_SCOUT_OK, NULL);
        PlaySE(SE_SELECT);
        CustomScoutUi_Publish();
        return TRUE;
    }
    if (newKeys & DPAD_RIGHT)
    {
        if (sScoutUi.directCursor + pageStep < sDirectSortedCount)
            sScoutUi.directCursor = (u16)(sScoutUi.directCursor + pageStep);
        else
            sScoutUi.directCursor = (u16)(sDirectSortedCount - 1u);
        NormalizeDirectScroll();
        SetStatus(CUSTOM_SCOUT_OK, NULL);
        PlaySE(SE_SELECT);
        CustomScoutUi_Publish();
        return TRUE;
    }

    // A or START pre-checks unlock, storage, and Money before opening Direct Confirm modal.
    if (newKeys & (A_BUTTON | START_BUTTON))
    {
        u16 catIdx = GetFocusedDirectCatalogIndex();
        const struct CustomScoutEntry *entry = CustomScout_GetCatalogEntry(catIdx);
        u32 baseCost;

        if (entry == NULL)
            return TRUE;

        if (!CustomScout_IsEntryUnlocked(catIdx))
        {
            SetStatus(CUSTOM_SCOUT_ERR_TIER_LOCKED, GetTierLockMessage(entry->requiredTier));
            PlaySE(SE_BOO);
            CustomScoutUi_Publish();
            return TRUE;
        }
        if (!CustomScout_HasAvailableStorageSlot())
        {
            SetStatus(CUSTOM_SCOUT_ERR_STORAGE_FULL, DescribeScoutError(CUSTOM_SCOUT_ERR_STORAGE_FULL, 0));
            PlaySE(SE_BOO);
            CustomScoutUi_Publish();
            return TRUE;
        }
        baseCost = CustomScout_GetDirectBaseCost(catIdx);
        if (!CustomEconomy_CanAffordMoney(CUSTOM_ECON_CAT_SCOUT, baseCost))
        {
            SetStatus(CUSTOM_SCOUT_ERR_INSUFFICIENT_MONEY, DescribeScoutError(CUSTOM_SCOUT_ERR_INSUFFICIENT_MONEY, 0));
            PlaySE(SE_BOO);
            CustomScoutUi_Publish();
            return TRUE;
        }

        sScoutUi.phase = CUSTOM_MGBA_SCOUT_PHASE_CONFIRM;
        sScoutUi.confirmCursor = 1u;
        SetStatus(CUSTOM_SCOUT_OK, "このポケモンを指名スカウトしますか？");
        PlaySE(SE_SELECT);
        CustomScoutUi_Publish();
        return TRUE;
    }

    return TRUE;
}

static bool32 HandleConfirmInput(u16 newKeys)
{
    // Left/Right toggles YES (1) <-> NO (0).
    if (newKeys & (DPAD_LEFT | DPAD_RIGHT))
    {
        sScoutUi.confirmCursor = (sScoutUi.confirmCursor == 0) ? 1u : 0u;
        PlaySE(SE_SELECT);
        CustomScoutUi_Publish();
        return TRUE;
    }

    // B or confirming NO returns to PICK9 (Gacha) or SETUP (Direct).
    if ((newKeys & B_BUTTON) || ((newKeys & A_BUTTON) && sScoutUi.confirmCursor == 0))
    {
        sScoutUi.phase = (sScoutUi.mode == CUSTOM_MGBA_SCOUT_MODE_GACHA)
            ? CUSTOM_MGBA_SCOUT_PHASE_PICK9
            : CUSTOM_MGBA_SCOUT_PHASE_SETUP;
        SetStatus(CUSTOM_SCOUT_OK, NULL);
        PlaySE(SE_SELECT);
        CustomScoutUi_Publish();
        return TRUE;
    }

    // A on YES executes the claim or Direct Scout purchase.
    if (newKeys & A_BUTTON)
    {
        enum CustomScoutGrantDest dest = CUSTOM_SCOUT_DEST_NONE;
        u8 boxId = 0xFFu;
        u8 boxPos = 0xFFu;
        enum CustomScoutResult res;

        if (sScoutUi.mode == CUSTOM_MGBA_SCOUT_MODE_GACHA)
        {
            const struct CustomScoutSession *session = CustomScout_GetSession();
            u16 species = 0;
            u8 rarity = 0;

            if (session->active && sScoutUi.gachaCursor < CUSTOM_SCOUT_GACHA_CANDIDATE_COUNT)
            {
                struct Pokemon copy = session->candidates[sScoutUi.gachaCursor];
                species = (u16)GetMonData(&copy, MON_DATA_SPECIES);
                rarity = session->rarities[sScoutUi.gachaCursor];
            }

            res = CustomScout_ClaimGachaCandidate(sScoutUi.gachaCursor, &dest, &boxId, &boxPos);
            if (res == CUSTOM_SCOUT_OK)
            {
                sScoutUi.resultSpecies = species;
                sScoutUi.resultRarity = rarity;
                sScoutUi.resultDest = (u8)dest;
                sScoutUi.resultBoxId = boxId;
                sScoutUi.resultBoxPos = boxPos;
                sScoutUi.phase = CUSTOM_MGBA_SCOUT_PHASE_RESULT;
                SetStatus(CUSTOM_SCOUT_OK, (dest == CUSTOM_SCOUT_DEST_PARTY)
                    ? "スカウト完了！ 手持ちに加わりました"
                    : "スカウト完了！ PCボックスに送りました");
                PlaySE(SE_SELECT);
            }
            else
            {
                sScoutUi.phase = CUSTOM_MGBA_SCOUT_PHASE_PICK9;
                SetStatus(res, DescribeScoutError(res, sScoutUi.selectedTier));
                PlaySE(SE_BOO);
            }
        }
        else
        {
            u16 catIdx = GetFocusedDirectCatalogIndex();
            const struct CustomScoutEntry *entry = CustomScout_GetCatalogEntry(catIdx);
            u32 paid = 0;

            res = CustomScout_PurchaseDirect(catIdx, &dest, &boxId, &boxPos, &paid);
            if (res == CUSTOM_SCOUT_OK && entry != NULL)
            {
                sScoutUi.resultSpecies = (u16)entry->species;
                sScoutUi.resultRarity = entry->rarity;
                sScoutUi.resultDest = (u8)dest;
                sScoutUi.resultBoxId = boxId;
                sScoutUi.resultBoxPos = boxPos;
                sScoutUi.phase = CUSTOM_MGBA_SCOUT_PHASE_RESULT;
                SetStatus(CUSTOM_SCOUT_OK, (dest == CUSTOM_SCOUT_DEST_PARTY)
                    ? "指名スカウト完了！ 手持ちに加わりました"
                    : "指名スカウト完了！ PCボックスに送りました");
                PlaySE(SE_SELECT);
            }
            else
            {
                sScoutUi.phase = CUSTOM_MGBA_SCOUT_PHASE_SETUP;
                SetStatus(res, DescribeScoutError(res, (entry != NULL) ? entry->requiredTier : 0));
                PlaySE(SE_BOO);
            }
        }
        CustomScoutUi_Publish();
        return TRUE;
    }

    return TRUE;
}

static bool32 HandleExitConfirmInput(u16 newKeys)
{
    // Left/Right toggles NO (0, safe default) <-> YES (1, discard without refund).
    if (newKeys & (DPAD_LEFT | DPAD_RIGHT))
    {
        sScoutUi.confirmCursor = (sScoutUi.confirmCursor == 0) ? 1u : 0u;
        PlaySE(SE_SELECT);
        CustomScoutUi_Publish();
        return TRUE;
    }

    // B or selecting NO returns safely to PICK9 with all 9 candidates intact.
    if ((newKeys & B_BUTTON) || ((newKeys & A_BUTTON) && sScoutUi.confirmCursor == 0))
    {
        sScoutUi.phase = CUSTOM_MGBA_SCOUT_PHASE_PICK9;
        SetStatus(CUSTOM_SCOUT_OK, "9候補から1匹選んで受け取ってください");
        PlaySE(SE_SELECT);
        CustomScoutUi_Publish();
        return TRUE;
    }

    // Confirming YES discards unclaimed Gacha candidates without refund and returns to SETUP.
    if (newKeys & A_BUTTON)
    {
        CustomScout_DiscardSession();
        sScoutUi.phase = CUSTOM_MGBA_SCOUT_PHASE_SETUP;
        sScoutUi.gachaCursor = 0;
        SetStatus(CUSTOM_SCOUT_OK, "未受け取りの候補を破棄しました（返金なし）");
        PlaySE(SE_SELECT);
        CustomScoutUi_Publish();
        return TRUE;
    }

    return TRUE;
}

static bool32 HandleResultInput(u16 newKeys)
{
    // Any confirm/cancel press finishes the result card and returns to SETUP.
    if (newKeys & (A_BUTTON | B_BUTTON | START_BUTTON))
    {
        if (sScoutUi.mode == CUSTOM_MGBA_SCOUT_MODE_GACHA)
            CustomScout_DiscardSession();
        sScoutUi.phase = CUSTOM_MGBA_SCOUT_PHASE_SETUP;
        sScoutUi.resultSpecies = SPECIES_NONE;
        SetStatus(CUSTOM_SCOUT_OK, (sScoutUi.mode == CUSTOM_MGBA_SCOUT_MODE_GACHA)
            ? "続けて抽選するか、Bボタンで終了できます"
            : "続けて指名するか、Bボタンで終了できます");
        PlaySE(SE_SELECT);
        CustomScoutUi_Publish();
        return TRUE;
    }

    return TRUE;
}

bool32 CustomScoutUi_StepInput(u16 newKeys, u16 vkeys)
{
    u16 newlyPressedVkeys;

    if (!sScoutUi.active)
        return FALSE;

    newlyPressedVkeys = (u16)(vkeys & (u16)(~sScoutUi.prevVkeys));
    sScoutUi.prevVkeys = vkeys;

    switch (sScoutUi.phase)
    {
    case CUSTOM_MGBA_SCOUT_PHASE_SETUP:
        if (sScoutUi.mode == CUSTOM_MGBA_SCOUT_MODE_DIRECT)
            return HandleDirectSetupInput(newKeys, newlyPressedVkeys);
        return HandleGachaSetupInput(newKeys);
    case CUSTOM_MGBA_SCOUT_PHASE_PICK9:
        return HandleGachaPick9Input(newKeys);
    case CUSTOM_MGBA_SCOUT_PHASE_CONFIRM:
        return HandleConfirmInput(newKeys);
    case CUSTOM_MGBA_SCOUT_PHASE_EXIT_CONFIRM:
        return HandleExitConfirmInput(newKeys);
    case CUSTOM_MGBA_SCOUT_PHASE_RESULT:
        return HandleResultInput(newKeys);
    default:
        sScoutUi.phase = CUSTOM_MGBA_SCOUT_PHASE_SETUP;
        CustomScoutUi_Publish();
        return TRUE;
    }
}

/* =========================================================================
 * Overworld Task loop & standard GBA Summary Screen round-trip
 * ========================================================================= */

static void FieldCB_ResumeScoutUi(void)
{
    u8 taskId;

    FadeInFromBlack();
    LockPlayerFieldControls();
    FreezeObjectEvents();
    StopPlayerAvatar();
    CustomScoutUi_Publish();
    taskId = CreateTask(Task_CustomScoutUi, 8);
    gTasks[taskId].data[0] = 1;
}

static void CB2_ReturnFromScoutSummary(void)
{
    if (sScoutUi.fromHomeHub)
    {
        CB2_PoketopiaHome_ResumeScout();
        return;
    }
    gFieldCallback = FieldCB_ResumeScoutUi;
    CB2_ReturnToField();
}

static void Task_ScoutOpenSummary(u8 taskId)
{
    struct Pokemon *candidates;

    if (gPaletteFade.active)
        return;

    DestroyTask(taskId);
    candidates = CustomScout_GetSessionCandidatesMutable();
    if (candidates == NULL)
    {
        if (sScoutUi.fromHomeHub)
            CustomScoutUi_ResumeInHome();
        else
            FieldCB_ResumeScoutUi();
        return;
    }

    if (!sScoutUi.fromHomeHub)
        CleanupOverworldWindowsAndTilemaps();
    ShowPokemonSummaryScreen(
        SUMMARY_MODE_LOCK_MOVES,
        candidates,
        sScoutUi.gachaCursor,
        CUSTOM_SCOUT_GACHA_CANDIDATE_COUNT - 1u,
        CB2_ReturnFromScoutSummary);
}

static void Task_CustomScoutUi(u8 taskId)
{
    u16 vkeys = CustomMgbaExt_ReadVirtualKeys();
    u16 inputKeys;

    // Debounce first frame so launch/Summary-exit button presses do not bleed through.
    if (gTasks[taskId].data[0] != 0)
    {
        gTasks[taskId].data[0] = 0;
        sScoutUi.prevVkeys = vkeys;
        return;
    }

    inputKeys = (u16)(gMain.newKeys | (gMain.newAndRepeatedKeys & DPAD_ANY));
    if (!CustomScoutUi_StepInput(inputKeys, vkeys))
    {
        bool8 fromHome = sScoutUi.fromHomeHub;

        PlaySE(SE_PC_OFF);
        sScoutUi.fromHomeHub = FALSE;
        DestroyTask(taskId);
        if (fromHome)
        {
            CustomHome_OnSubOverlayClosed();
            return;
        }
        gSpecialVar_Result = TRUE;
        UnfreezeObjectEvents();
        UnlockPlayerFieldControls();
        ScriptContext_Enable();
        return;
    }

    if (sScoutUi.pendingSummary)
    {
        sScoutUi.pendingSummary = FALSE;
        CustomMgbaExt_HideOverlay();
        BeginNormalPaletteFade(PALETTES_ALL, 0, 0, 16, RGB_BLACK);
        gTasks[taskId].func = Task_ScoutOpenSummary;
    }
}

void CustomScoutUi_ScriptLaunch(struct ScriptContext *ctx)
{
    u8 taskId;

    // Safely bypass on stock mGBA / real GBA hardware where HD overlay I/O is absent.
    if (!CustomMgbaExt_Probe())
    {
        gSpecialVar_Result = FALSE;
        return;
    }

    CustomScoutUi_Init();
    CustomScoutUi_Publish();

    ScriptContext_Stop();
    if (ctx != NULL)
        ctx->waitAfterCallNative = TRUE;
    LockPlayerFieldControls();
    FreezeObjectEvents();
    StopPlayerAvatar();

    gSpecialVar_Result = TRUE;
    taskId = CreateTask(Task_CustomScoutUi, 8);
    gTasks[taskId].data[0] = 1;
}

void CustomScoutUi_StartFromHome(void)
{
    u8 taskId;

    CustomScoutUi_Init();
    sScoutUi.fromHomeHub = TRUE;
    CustomScoutUi_Publish();

    taskId = CreateTask(Task_CustomScoutUi, 8);
    gTasks[taskId].data[0] = 1;
}

void CustomScoutUi_ResumeInHome(void)
{
    u8 taskId;

    sScoutUi.fromHomeHub = TRUE;
    CustomScoutUi_Publish();

    taskId = CreateTask(Task_CustomScoutUi, 8);
    gTasks[taskId].data[0] = 1;
}

#else

void CustomScoutUi_Init(void) {}
bool32 CustomScoutUi_StepInput(u16 newKeys, u16 vkeys) { (void)newKeys; (void)vkeys; return FALSE; }
void CustomScoutUi_BuildPacket(struct CustomMgbaScoutPacket *outPkt) { (void)outPkt; }
void CustomScoutUi_Publish(void) {}
const struct CustomScoutUiState *CustomScoutUi_GetState(void) { return NULL; }
void CustomScoutUi_AckPendingSummary(void) {}
void CustomScoutUi_ScriptLaunch(struct ScriptContext *ctx) { (void)ctx; gSpecialVar_Result = FALSE; }
void CustomScoutUi_StartFromHome(void) {}
void CustomScoutUi_ResumeInHome(void) {}

#endif // CUSTOM_MGBA_EXT && CUSTOM_SCOUT

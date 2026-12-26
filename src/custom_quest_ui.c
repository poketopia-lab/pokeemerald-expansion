#include "global.h"
#include "event_object_lock.h"
#include "main.h"
#include "sound.h"
#include "task.h"
#include "constants/songs.h"
#include "custom/colosseum.h"
#include "custom/economy.h"
#include "custom/mgba_ext.h"
#include "custom/poketopia_home.h"
#include "custom/quest.h"
#include "custom/quest_ui.h"
#include "custom/save_data.h"

#if CUSTOM_QUEST && CUSTOM_MGBA_EXT

static EWRAM_DATA struct CustomQuestUiState sQuestUi = {0};

static void CopyUtf8(u8 *dst, const char *src, u32 maxBytes)
{
    u32 i = 0;

    if (dst == NULL || maxBytes == 0)
        return;

    if (src != NULL)
    {
        for (; i + 1u < maxBytes && src[i] != '\0'; i++)
            dst[i] = (u8)src[i];
    }
    dst[i] = 0;
}

static void SetStatus(u8 code, const char *utf8)
{
    sQuestUi.statusCode = code;
    CopyUtf8(sQuestUi.statusUtf8, utf8, sizeof(sQuestUi.statusUtf8));
}

static void ClearStatus(void)
{
    sQuestUi.statusCode = CUSTOM_QUEST_UI_STATUS_NONE;
    sQuestUi.statusUtf8[0] = 0;
}

static u32 AppendStr(u8 *dst, u32 pos, u32 maxBytes, const char *s)
{
    u32 i;

    for (i = 0; s[i] != '\0' && pos + 1u < maxBytes; i++)
        dst[pos++] = (u8)s[i];
    dst[pos] = 0;
    return pos;
}

static u32 AppendU32(u8 *dst, u32 pos, u32 maxBytes, u32 val)
{
    char rev[12];
    u32 len = 0;

    if (val == 0)
    {
        if (pos + 1u < maxBytes)
            dst[pos++] = '0';
        dst[pos] = 0;
        return pos;
    }

    while (val > 0 && len < sizeof(rev))
    {
        rev[len++] = (char)('0' + (val % 10u));
        val /= 10u;
    }
    while (len > 0 && pos + 1u < maxBytes)
        dst[pos++] = (u8)rev[--len];
    dst[pos] = 0;
    return pos;
}

static u32 AppendMoneyCommas(u8 *dst, u32 pos, u32 maxBytes, u32 val)
{
    char rev[16];
    u32 len = 0;
    u32 digits = 0;

    if (val == 0)
    {
        if (pos + 1u < maxBytes)
            dst[pos++] = '0';
        dst[pos] = 0;
        return pos;
    }

    while (val > 0 && len + 1u < sizeof(rev))
    {
        if (digits > 0 && (digits % 3u) == 0)
            rev[len++] = ',';
        rev[len++] = (char)('0' + (val % 10u));
        val /= 10u;
        digits++;
    }
    while (len > 0 && pos + 1u < maxBytes)
        dst[pos++] = (u8)rev[--len];
    dst[pos] = 0;
    return pos;
}

static void FormatClaimToast(const struct CustomQuestClaimSummary *summary, bool32 isBulk)
{
    u32 pos = 0;

    sQuestUi.statusCode = CUSTOM_QUEST_UI_STATUS_CLAIM;
    sQuestUi.statusUtf8[0] = 0;

    if (isBulk)
    {
        pos = AppendStr(sQuestUi.statusUtf8, pos, sizeof(sQuestUi.statusUtf8), "まとめて受取 ");
        pos = AppendU32(sQuestUi.statusUtf8, pos, sizeof(sQuestUi.statusUtf8), summary->claimedCount);
        pos = AppendStr(sQuestUi.statusUtf8, pos, sizeof(sQuestUi.statusUtf8), "件！ +¥");
    }
    else
    {
        pos = AppendStr(sQuestUi.statusUtf8, pos, sizeof(sQuestUi.statusUtf8), "報酬受取！ +¥");
    }

    pos = AppendMoneyCommas(sQuestUi.statusUtf8, pos, sizeof(sQuestUi.statusUtf8), summary->totalMoney);
    pos = AppendStr(sQuestUi.statusUtf8, pos, sizeof(sQuestUi.statusUtf8), " / +");
    pos = AppendU32(sQuestUi.statusUtf8, pos, sizeof(sQuestUi.statusUtf8), summary->totalBp);
    pos = AppendStr(sQuestUi.statusUtf8, pos, sizeof(sQuestUi.statusUtf8), " BP");
    if (summary->unlockMask != 0)
        AppendStr(sQuestUi.statusUtf8, pos, sizeof(sQuestUi.statusUtf8), " +特典解放!");
}

static bool32 QuestMatchesTab(const struct CustomQuestDef *def, u8 tab)
{
    if (def == NULL)
        return FALSE;

    switch (tab)
    {
    case CUSTOM_QUEST_TAB_CLAIMABLE:
        return CustomQuest_GetState(def->questId) == CUSTOM_QUEST_STATE_CLAIMABLE;
    case CUSTOM_QUEST_TAB_ALL:
        return TRUE;
    case CUSTOM_QUEST_TAB_MAIN:
        return def->category == CUSTOM_QUEST_CAT_MAIN;
    case CUSTOM_QUEST_TAB_FACILITY:
        return def->category == CUSTOM_QUEST_CAT_FACILITY;
    case CUSTOM_QUEST_TAB_TRAINING:
        return def->category == CUSTOM_QUEST_CAT_TRAINING;
    case CUSTOM_QUEST_TAB_CHALLENGE:
        return def->category == CUSTOM_QUEST_CAT_CHALLENGE;
    case CUSTOM_QUEST_TAB_MILESTONE:
        return def->category == CUSTOM_QUEST_CAT_MILESTONE;
    default:
        return FALSE;
    }
}

/*
 * Rebuilds sQuestUi.filteredIds[] ordered by actionability:
 * CLAIMABLE -> ACTIVE -> LOCKED -> COMPLETED, preserving catalog order within each bucket.
 */
static void RebuildFilteredList(bool32 preserveSelection)
{
    static const u8 sStateOrder[4] = {
        CUSTOM_QUEST_STATE_CLAIMABLE,
        CUSTOM_QUEST_STATE_ACTIVE,
        CUSTOM_QUEST_STATE_LOCKED,
        CUSTOM_QUEST_STATE_COMPLETED,
    };
    u8 prevSelectedId = CUSTOM_QUEST_ID_NONE;
    u16 total = CustomQuest_GetCount();
    u8 outCount = 0;
    u32 bucket;
    u16 i;

    if (preserveSelection && sQuestUi.cursor < sQuestUi.filteredTotal)
        prevSelectedId = sQuestUi.filteredIds[sQuestUi.cursor];

    for (bucket = 0; bucket < ARRAY_COUNT(sStateOrder); bucket++)
    {
        for (i = 0; i < total && outCount < CUSTOM_QUEST_ACTIVE_COUNT; i++)
        {
            const struct CustomQuestDef *def = CustomQuest_GetDefByIndex(i);
            if (def == NULL || !QuestMatchesTab(def, sQuestUi.tab))
                continue;
            if ((u8)CustomQuest_GetState(def->questId) != sStateOrder[bucket])
                continue;
            sQuestUi.filteredIds[outCount++] = def->questId;
        }
    }

    sQuestUi.filteredTotal = outCount;

    if (outCount == 0)
    {
        sQuestUi.cursor = 0;
        sQuestUi.scrollOffset = 0;
        return;
    }

    if (preserveSelection && prevSelectedId != CUSTOM_QUEST_ID_NONE)
    {
        for (i = 0; i < outCount; i++)
        {
            if (sQuestUi.filteredIds[i] == prevSelectedId)
            {
                sQuestUi.cursor = (u8)i;
                break;
            }
        }
    }

    if (sQuestUi.cursor >= outCount)
        sQuestUi.cursor = (u8)(outCount - 1u);

    // Clamp scrollOffset so cursor is always inside the 7-row viewport.
    if (sQuestUi.cursor < sQuestUi.scrollOffset)
        sQuestUi.scrollOffset = sQuestUi.cursor;
    if (sQuestUi.cursor >= sQuestUi.scrollOffset + CUSTOM_MGBA_QUEST_UI_VISIBLE_ROWS)
        sQuestUi.scrollOffset = (u8)(sQuestUi.cursor - (CUSTOM_MGBA_QUEST_UI_VISIBLE_ROWS - 1u));
    if (outCount <= CUSTOM_MGBA_QUEST_UI_VISIBLE_ROWS)
        sQuestUi.scrollOffset = 0;
    else if (sQuestUi.scrollOffset > outCount - CUSTOM_MGBA_QUEST_UI_VISIBLE_ROWS)
        sQuestUi.scrollOffset = (u8)(outCount - CUSTOM_MGBA_QUEST_UI_VISIBLE_ROWS);
}

static u8 CountTabMatches(u8 tab)
{
    u16 total = CustomQuest_GetCount();
    u8 count = 0;
    u16 i;

    for (i = 0; i < total; i++)
    {
        const struct CustomQuestDef *def = CustomQuest_GetDefByIndex(i);
        if (QuestMatchesTab(def, tab))
            count++;
    }
    return count;
}

/* =========================================================================
 * Public state machine & HPTE packet builder
 * ========================================================================= */

void CustomQuestUi_Init(void)
{
    memset(&sQuestUi, 0, sizeof(sQuestUi));
    sQuestUi.active = TRUE;

    // Open directly to Claimable tab when rewards are waiting; otherwise open All.
    if (CustomQuest_CountClaimable() > 0)
        sQuestUi.tab = CUSTOM_QUEST_TAB_CLAIMABLE;
    else
        sQuestUi.tab = CUSTOM_QUEST_TAB_ALL;

    RebuildFilteredList(FALSE);
}

void CustomQuestUi_SyncInitialVkeys(u16 vkeys)
{
    sQuestUi.prevVkeys = vkeys;
}

const struct CustomQuestUiState *CustomQuestUi_GetState(void)
{
    return &sQuestUi;
}

bool32 CustomQuestUi_StepInput(u16 newKeys, u16 vkeys)
{
    u16 newVkeys = (u16)(vkeys & ~sQuestUi.prevVkeys);
    bool32 dirty = FALSE;

    sQuestUi.prevVkeys = vkeys;

    if (!sQuestUi.active)
        return FALSE;

    if (newKeys & B_BUTTON)
    {
        sQuestUi.active = FALSE;
        PlaySE(SE_PC_OFF);
        return FALSE;
    }

    if (newKeys & L_BUTTON)
    {
        sQuestUi.tab = (sQuestUi.tab == 0)
            ? (CUSTOM_MGBA_QUEST_UI_TAB_COUNT - 1u)
            : (u8)(sQuestUi.tab - 1u);
        sQuestUi.cursor = 0;
        sQuestUi.scrollOffset = 0;
        ClearStatus();
        RebuildFilteredList(FALSE);
        PlaySE(SE_SELECT);
        dirty = TRUE;
    }
    else if (newKeys & R_BUTTON)
    {
        sQuestUi.tab = (u8)((sQuestUi.tab + 1u) % CUSTOM_MGBA_QUEST_UI_TAB_COUNT);
        sQuestUi.cursor = 0;
        sQuestUi.scrollOffset = 0;
        ClearStatus();
        RebuildFilteredList(FALSE);
        PlaySE(SE_SELECT);
        dirty = TRUE;
    }
    else if (newKeys & DPAD_UP)
    {
        if (sQuestUi.filteredTotal > 1u)
        {
            sQuestUi.cursor = (sQuestUi.cursor == 0)
                ? (u8)(sQuestUi.filteredTotal - 1u)
                : (u8)(sQuestUi.cursor - 1u);
            RebuildFilteredList(FALSE);
            ClearStatus();
            PlaySE(SE_SELECT);
            dirty = TRUE;
        }
    }
    else if (newKeys & DPAD_DOWN)
    {
        if (sQuestUi.filteredTotal > 1u)
        {
            sQuestUi.cursor = (u8)((sQuestUi.cursor + 1u) % sQuestUi.filteredTotal);
            RebuildFilteredList(FALSE);
            ClearStatus();
            PlaySE(SE_SELECT);
            dirty = TRUE;
        }
    }
    else if ((newVkeys & CUSTOM_MGBA_VKEY_X) || (newKeys & START_BUTTON))
    {
        // Claim all currently claimable quest rewards in one atomic burst.
        struct CustomQuestClaimSummary summary;
        u8 claimed = CustomQuest_ClaimAll(&summary);

        if (claimed > 0)
        {
            sQuestUi.lastClaimedCount = summary.claimedCount;
            sQuestUi.lastClaimedBp = summary.totalBp;
            sQuestUi.lastClaimedMoney = summary.totalMoney;
            FormatClaimToast(&summary, TRUE);
            RebuildFilteredList(FALSE);
            PlaySE(SE_EXP_MAX);
        }
        else
        {
            SetStatus(CUSTOM_QUEST_UI_STATUS_ERR, "未受取のクエスト報酬はありません");
            PlaySE(SE_BOO);
        }
        dirty = TRUE;
    }
    else if ((newVkeys & CUSTOM_MGBA_VKEY_Y) || (newKeys & SELECT_BUTTON))
    {
        // Toggle Home goal-strip pin on the currently focused quest.
        if (sQuestUi.filteredTotal > 0 && sQuestUi.cursor < sQuestUi.filteredTotal)
        {
            u8 qid = sQuestUi.filteredIds[sQuestUi.cursor];
            if (CustomQuest_GetPinnedQuestId() == qid)
            {
                CustomQuest_SetPinnedQuestId(CUSTOM_QUEST_ID_NONE);
                SetStatus(CUSTOM_QUEST_UI_STATUS_OK, "ホーム目標帯のピン留めを解除しました");
            }
            else
            {
                CustomQuest_SetPinnedQuestId(qid);
                SetStatus(CUSTOM_QUEST_UI_STATUS_OK, "ホーム目標帯にピン留めしました！");
            }
            PlaySE(SE_SELECT);
            dirty = TRUE;
        }
    }
    else if (newKeys & A_BUTTON)
    {
        if (sQuestUi.filteredTotal > 0 && sQuestUi.cursor < sQuestUi.filteredTotal)
        {
            u8 qid = sQuestUi.filteredIds[sQuestUi.cursor];
            enum CustomQuestState st = CustomQuest_GetState(qid);

            if (st == CUSTOM_QUEST_STATE_CLAIMABLE)
            {
                struct CustomQuestClaimSummary summary;
                if (CustomQuest_ClaimOne(qid, &summary))
                {
                    sQuestUi.lastClaimedCount = 1u;
                    sQuestUi.lastClaimedBp = summary.totalBp;
                    sQuestUi.lastClaimedMoney = summary.totalMoney;
                    FormatClaimToast(&summary, FALSE);
                    RebuildFilteredList(FALSE);
                    PlaySE(SE_RG_SHOP);
                }
            }
            else if (st == CUSTOM_QUEST_STATE_COMPLETED)
            {
                SetStatus(CUSTOM_QUEST_UI_STATUS_OK, "このクエストは報酬受取済みです");
                PlaySE(SE_BOO);
            }
            else if (st == CUSTOM_QUEST_STATE_LOCKED)
            {
                SetStatus(CUSTOM_QUEST_UI_STATUS_ERR, "前提クエストを達成すると解放されます");
                PlaySE(SE_BOO);
            }
            else
            {
                SetStatus(CUSTOM_QUEST_UI_STATUS_OK, "達成条件を満たすと自動で達成＆受取可能になります");
                PlaySE(SE_SELECT);
            }
            dirty = TRUE;
        }
    }

    if (dirty)
        CustomQuestUi_Publish();

    return TRUE;
}

void CustomQuestUi_BuildPacket(struct CustomMgbaQuestUiPacket *outPkt)
{
    u8 pinnedId;
    u8 visible = 0;
    u32 i;

    if (outPkt == NULL)
        return;

    memset(outPkt, 0, sizeof(*outPkt));
    outPkt->magic = CUSTOM_MGBA_EXT_QUEST_UI_MAGIC;
    outPkt->version = CUSTOM_MGBA_EXT_ABI_VERSION;
    outPkt->screenId = CUSTOM_MGBA_CMD_QUEST_UI_V1;

    outPkt->playerMoney = CustomEconomy_GetMoney();
    outPkt->playerBp = CustomColosseum_GetBp();
    if (CustomSave_IsValid())
    {
        outPkt->lifetimeQuestBp = gSaveBlock3Ptr->custom.quest.lifetimeQuestBp;
        outPkt->lifetimeQuestMoney = gSaveBlock3Ptr->custom.quest.lifetimeQuestMoney;
    }

    outPkt->lastClaimedCount = sQuestUi.lastClaimedCount;
    outPkt->lastClaimedBp = sQuestUi.lastClaimedBp;
    outPkt->lastClaimedMoney = sQuestUi.lastClaimedMoney;

    outPkt->tab = sQuestUi.tab;
    outPkt->cursor = sQuestUi.cursor;
    outPkt->scrollOffset = sQuestUi.scrollOffset;
    outPkt->filteredTotal = sQuestUi.filteredTotal;
    outPkt->totalActiveQuests = (u8)CustomQuest_GetCount();
    outPkt->totalCompleted = (u8)CustomQuest_CountCompleted();
    outPkt->totalClaimable = (u8)CustomQuest_CountClaimable();
    outPkt->completionPercent = CustomQuest_GetCompletionPercent();
    pinnedId = CustomQuest_GetPinnedQuestId();
    outPkt->pinnedQuestId = pinnedId;
    outPkt->statusCode = sQuestUi.statusCode;

    for (i = 0; i < CUSTOM_MGBA_QUEST_UI_TAB_COUNT; i++)
        outPkt->tabCounts[i] = CountTabMatches((u8)i);

    // Populate up to 7 visible list rows.
    for (i = 0; i < CUSTOM_MGBA_QUEST_UI_VISIBLE_ROWS; i++)
    {
        u8 idx = (u8)(sQuestUi.scrollOffset + i);
        const struct CustomQuestDef *def;
        struct CustomQuestProgress prog;

        if (idx >= sQuestUi.filteredTotal)
            break;

        def = CustomQuest_GetDefById(sQuestUi.filteredIds[idx]);
        if (def == NULL)
            continue;

        CustomQuest_GetProgress(def->questId, &prog);
        outPkt->rows[visible].questId = def->questId;
        outPkt->rows[visible].category = def->category;
        outPkt->rows[visible].state = prog.state;
        outPkt->rows[visible].percent = prog.percent;
        outPkt->rows[visible].currentValue = prog.currentValue;
        outPkt->rows[visible].targetValue = prog.targetValue;
        outPkt->rows[visible].rewardBp = def->rewardBp;
        outPkt->rows[visible].isPinned = (pinnedId == def->questId) ? 1u : 0u;
        outPkt->rows[visible].hasUnlock = (def->rewardUnlockBit != 0) ? 1u : 0u;
        visible++;
    }
    outPkt->visibleCount = visible;

    // Populate focused quest detail panel.
    outPkt->focused.questId = CUSTOM_QUEST_ID_NONE;
    outPkt->focused.prereqQuestId = CUSTOM_QUEST_ID_NONE;
    if (sQuestUi.filteredTotal > 0 && sQuestUi.cursor < sQuestUi.filteredTotal)
    {
        u8 qid = sQuestUi.filteredIds[sQuestUi.cursor];
        const struct CustomQuestDef *def = CustomQuest_GetDefById(qid);
        struct CustomQuestProgress prog;

        if (def != NULL && CustomQuest_GetProgress(qid, &prog))
        {
            outPkt->focused.questId = def->questId;
            outPkt->focused.category = def->category;
            outPkt->focused.state = prog.state;
            outPkt->focused.percent = prog.percent;
            outPkt->focused.prereqQuestId = def->prereqQuestId;
            outPkt->focused.prereqCompleted = (def->prereqQuestId == CUSTOM_QUEST_ID_NONE
                || CustomQuest_IsCompleted(def->prereqQuestId)) ? 1u : 0u;
            outPkt->focused.isPinned = (pinnedId == def->questId) ? 1u : 0u;
            outPkt->focused.hasUnlockReward = (def->rewardUnlockBit != 0) ? 1u : 0u;
            outPkt->focused.currentValue = prog.currentValue;
            outPkt->focused.targetValue = prog.targetValue;
            outPkt->focused.rewardBp = def->rewardBp;
            outPkt->focused.rewardMoneyHundred = def->rewardMoneyHundred;
            outPkt->focused.rewardUnlockBit = def->rewardUnlockBit;
        }
    }

    CopyUtf8(outPkt->statusUtf8, (const char *)sQuestUi.statusUtf8, sizeof(outPkt->statusUtf8));
}

void CustomQuestUi_Publish(void)
{
    struct CustomMgbaQuestUiPacket pkt;

    CustomQuestUi_BuildPacket(&pkt);
    CustomMgbaExt_PublishQuestUi(&pkt);
}

/* =========================================================================
 * Runtime Task & Launch Entry Points
 * ========================================================================= */

static void Task_CustomQuestUi(u8 taskId)
{
    u16 vkeys = CustomMgbaExt_ReadVirtualKeys();

    // Debounce opening frame so keys held from Home Hub never trigger immediately.
    if (gTasks[taskId].data[0] != 0)
    {
        gTasks[taskId].data[0] = 0;
        sQuestUi.prevVkeys = vkeys;
        return;
    }

    if (!CustomQuestUi_StepInput(gMain.newKeys, vkeys))
    {
        bool32 returnHome = sQuestUi.fromHomeHub;

        DestroyTask(taskId);
        if (returnHome)
        {
            CustomHome_OnSubOverlayClosed();
        }
        else
        {
            CustomMgbaExt_HideOverlay();
            UnlockPlayerFieldControls();
        }
    }
}

bool32 CustomQuestUi_StartFromHome(void)
{
    u8 taskId;

    if (!CustomMgbaExt_Probe())
        return FALSE;

    CustomQuestUi_Init();
    sQuestUi.fromHomeHub = TRUE;
    CustomQuestUi_SyncInitialVkeys(CustomMgbaExt_ReadVirtualKeys());
    CustomQuestUi_Publish();

    taskId = CreateTask(Task_CustomQuestUi, 8);
    gTasks[taskId].data[0] = 1;
    return TRUE;
}

bool32 CustomQuestUi_StartFromOverworld(void)
{
    u8 taskId;

    if (!CustomMgbaExt_Probe())
        return FALSE;

    LockPlayerFieldControls();
    CustomQuestUi_Init();
    sQuestUi.fromHomeHub = FALSE;
    CustomQuestUi_SyncInitialVkeys(CustomMgbaExt_ReadVirtualKeys());
    CustomQuestUi_Publish();

    taskId = CreateTask(Task_CustomQuestUi, 8);
    gTasks[taskId].data[0] = 1;
    return TRUE;
}

#endif // CUSTOM_QUEST && CUSTOM_MGBA_EXT

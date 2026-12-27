#include "global.h"
#include "event_data.h"
#include "event_object_lock.h"
#include "event_object_movement.h"
#include "field_player_avatar.h"
#include "item.h"
#include "mail.h"
#include "main.h"
#include "overworld.h"
#include "pokemon.h"
#include "pokemon_storage_system.h"
#include "random.h"
#include "script.h"
#include "sound.h"
#include "task.h"
#include "constants/abilities.h"
#include "constants/characters.h"
#include "constants/item.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/pokemon.h"
#include "constants/songs.h"
#if CUSTOM_QUEST
#include "custom/quest.h"
#endif
#include "constants/species.h"
#include "custom/battle_rules.h"
#include "custom/battle_teams.h"
#if CUSTOM_COLOSSEUM
#include "custom/colosseum.h"
#endif
#include "custom/mgba_ext.h"
#include "custom/move_editor_ui.h"
#include "custom/owned_items.h"
#include "custom/poketopia_home.h"
#include "custom/save_data.h"
#include "custom/state_editor_ui.h"
#include "custom/team_editor.h"

#if CUSTOM_MGBA_EXT

/* Rule wire codes matching mgba-poketopia RenderTeamEditorOverlay */
#define EDITOR_WIRE_RULE_OK           0u
#define EDITOR_WIRE_RULE_DUP_ITEM     1u
#define EDITOR_WIRE_RULE_DUP_SPECIES  2u
#define EDITOR_WIRE_RULE_EGG          3u
#define EDITOR_WIRE_RULE_INCOMPLETE   4u

/* Compact UTF-8 Japanese status toasts (<= 48 B including NUL). */
static const u8 sMsgRegistered[] = {
    0xE3, 0x83, 0x81, 0xE3, 0x83, 0xBC, 0xE3, 0x83, 0xA0, 0xE6, 0x9E, 0xA0, 0xE3, 0x81, 0xB8, 0xE7,
    0x99, 0xBB, 0xE9, 0x8C, 0xB2, 0xE3, 0x81, 0x97, 0xE3, 0x81, 0xBE, 0xE3, 0x81, 0x97, 0xE3, 0x81,
    0x9F, 0x00
};
static const u8 sMsgDuplicateBox[] = {
    0xE5, 0x90, 0x8C, 0xE3, 0x83, 0x81, 0xE3, 0x83, 0xBC, 0xE3, 0x83, 0xA0, 0xE3, 0x81, 0xAB, 0xE6,
    0x97, 0xA2, 0xE3, 0x81, 0xAB, 0xE7, 0x99, 0xBB, 0xE9, 0x8C, 0xB2, 0xE6, 0xB8, 0x88, 0xE3, 0x81,
    0xBF, 0xE3, 0x81, 0xA7, 0xE3, 0x81, 0x99, 0x00
};
static const u8 sMsgInvalidBoxSlot[] = {
    0xE7, 0xA9, 0xBA, 0xE6, 0x9E, 0xA0, 0xE3, 0x83, 0xBB, 0xE3, 0x82, 0xBF, 0xE3, 0x83, 0x9E, 0xE3,
    0x82, 0xB4, 0xE3, 0x81, 0xAF, 0xE7, 0x99, 0xBB, 0xE9, 0x8C, 0xB2, 0xE4, 0xB8, 0x8D, 0xE5, 0x8F,
    0xAF, 0xE3, 0x81, 0xA7, 0xE3, 0x81, 0x99, 0x00
};
static const u8 sMsgRemoved[] = {
    0xE3, 0x83, 0x81, 0xE3, 0x83, 0xBC, 0xE3, 0x83, 0xA0, 0xE6, 0x9E, 0xA0, 0xE3, 0x81, 0x8B, 0xE3,
    0x82, 0x89, 0xE5, 0xA4, 0x96, 0xE3, 0x81, 0x97, 0xE3, 0x81, 0xBE, 0xE3, 0x81, 0x97, 0xE3, 0x81,
    0x9F, 0x00
};
static const u8 sMsgSwapped[] = {
    0xE3, 0x82, 0xB9, 0xE3, 0x83, 0xAD, 0xE3, 0x83, 0x83, 0xE3, 0x83, 0x88, 0xE9, 0xA0, 0x86, 0xE3,
    0x82, 0x92, 0xE5, 0x85, 0xA5, 0xE3, 0x82, 0x8C, 0xE6, 0x9B, 0xBF, 0xE3, 0x81, 0x88, 0xE3, 0x81,
    0xBE, 0xE3, 0x81, 0x97, 0xE3, 0x81, 0x9F, 0x00
};
static const u8 sMsgSwapPickTarget[] = {
    0xE5, 0x85, 0xA5, 0xE6, 0x9B, 0xBF, 0xE5, 0x85, 0x88, 0xE3, 0x82, 0x92, 0xE9, 0x81, 0xB8, 0xE3,
    0x82, 0x93, 0xE3, 0x81, 0xA7, 0x41, 0x2F, 0x59, 0xE3, 0x81, 0xA7, 0xE7, 0xA2, 0xBA, 0xE5, 0xAE,
    0x9A, 0x00
};
static const u8 sMsgOverrideSet[] = {
    0xE6, 0x8C, 0x81, 0xE3, 0x81, 0xA1, 0xE7, 0x89, 0xA9, 0xE3, 0x81, 0xAE, 0xE4, 0xB8, 0x8A, 0xE6,
    0x9B, 0xB8, 0xE3, 0x81, 0x8D, 0xE3, 0x82, 0x92, 0xE8, 0xA8, 0xAD, 0xE5, 0xAE, 0x9A, 0xE3, 0x81,
    0x97, 0xE3, 0x81, 0xBE, 0xE3, 0x81, 0x97, 0xE3, 0x81, 0x9F, 0x00
};
static const u8 sMsgOverrideCleared[] = {
    0xE4, 0xB8, 0x8A, 0xE6, 0x9B, 0xB8, 0xE3, 0x81, 0x8D, 0xE8, 0xA7, 0xA3, 0xE9, 0x99, 0xA4, 0xEF,
    0xBC, 0x88, 0xE5, 0x8E, 0x9F, 0xE6, 0x9C, 0xAC, 0xE3, 0x82, 0x92, 0xE4, 0xBD, 0xBF, 0xE7, 0x94,
    0xA8, 0xEF, 0xBC, 0x89, 0x00
};
static const u8 sMsgNoOwnedItems[] = {
    0xE4, 0xB8, 0x8A, 0xE6, 0x9B, 0xB8, 0xE3, 0x81, 0x8D, 0xE3, 0x81, 0xA7, 0xE3, 0x81, 0x8D, 0xE3,
    0x82, 0x8B, 0xE6, 0x89, 0x80, 0xE6, 0x8C, 0x81, 0xE5, 0x93, 0x81, 0xE3, 0x81, 0xAA, 0xE3, 0x81,
    0x97, 0x00
};
static const u8 sMsgEmptySlotAction[] = {
    0xE5, 0x85, 0x88, 0xE3, 0x81, 0xAB, 0xE3, 0x83, 0x9D, 0xE3, 0x82, 0xB1, 0xE3, 0x83, 0xA2, 0xE3,
    0x83, 0xB3, 0xE3, 0x82, 0x92, 0xE7, 0x99, 0xBB, 0xE9, 0x8C, 0xB2, 0xE3, 0x81, 0x97, 0xE3, 0x81,
    0xA6, 0xE3, 0x81, 0x8F, 0xE3, 0x81, 0xA0, 0xE3, 0x81, 0x95, 0xE3, 0x81, 0x84, 0x00
};
/* ステータス編集を反映しました (43 B) */
static const u8 sMsgStatusUpdated[] = {
    0xE3, 0x82, 0xB9, 0xE3, 0x83, 0x86, 0xE3, 0x83, 0xBC, 0xE3, 0x82, 0xBF, 0xE3, 0x82, 0xB9, 0xE7,
    0xB7, 0xA8, 0xE9, 0x9B, 0x86, 0xE3, 0x82, 0x92, 0xE5, 0x8F, 0x8D, 0xE6, 0x98, 0xA0, 0xE3, 0x81,
    0x97, 0xE3, 0x81, 0xBE, 0xE3, 0x81, 0x97, 0xE3, 0x81, 0x9F, 0x00
};
/* 編集できるポケモンがいません (43 B) */
static const u8 sMsgEditInvalidSlot[] = {
    0xE7, 0xB7, 0xA8, 0xE9, 0x9B, 0x86, 0xE3, 0x81, 0xA7, 0xE3, 0x81, 0x8D, 0xE3, 0x82, 0x8B, 0xE3,
    0x83, 0x9D, 0xE3, 0x82, 0xB1, 0xE3, 0x83, 0xA2, 0xE3, 0x83, 0xB3, 0xE3, 0x81, 0x8C, 0xE3, 0x81,
    0x84, 0xE3, 0x81, 0xBE, 0xE3, 0x81, 0x9B, 0xE3, 0x82, 0x93, 0x00
};
/* 技編集を反映しました (31 B) */
static const u8 sMsgMovesUpdated[] = {
    0xE6, 0x8A, 0x80, 0xE7, 0xB7, 0xA8, 0xE9, 0x9B, 0x86, 0xE3, 0x82, 0x92, 0xE5, 0x8F, 0x8D, 0xE6,
    0x98, 0xA0, 0xE3, 0x81, 0x97, 0xE3, 0x81, 0xBE, 0xE3, 0x81, 0x97, 0xE3, 0x81, 0x9F, 0x00
};
/* 分類: すべて (18 B) */
static const u8 sMsgCatAll[] = { 0xE5, 0x88, 0x86, 0xE9, 0xA1, 0x9E, 0x3A, 0x20, 0xE3, 0x81, 0x99, 0xE3, 0x81, 0xB9, 0xE3, 0x81, 0xA6, 0x00 };
/* 分類: 対戦道具 (21 B) */
static const u8 sMsgCatBattle[] = { 0xE5, 0x88, 0x86, 0xE9, 0xA1, 0x9E, 0x3A, 0x20, 0xE5, 0xAF, 0xBE, 0xE6, 0x88, 0xA6, 0xE9, 0x81, 0x93, 0xE5, 0x85, 0xB7, 0x00 };
/* 分類: きのみ (18 B) */
static const u8 sMsgCatBerries[] = { 0xE5, 0x88, 0x86, 0xE9, 0xA1, 0x9E, 0x3A, 0x20, 0xE3, 0x81, 0x8D, 0xE3, 0x81, 0xAE, 0xE3, 0x81, 0xBF, 0x00 };

static const u8 *const sItemCatMessages[CUSTOM_MGBA_ITEM_CAT_COUNT] =
{
    [CUSTOM_MGBA_ITEM_CAT_ALL]     = sMsgCatAll,
    [CUSTOM_MGBA_ITEM_CAT_BATTLE]  = sMsgCatBattle,
    [CUSTOM_MGBA_ITEM_CAT_BERRIES] = sMsgCatBerries,
};

STATIC_ASSERT((u32)CUSTOM_MGBA_ITEM_CAT_COUNT == (u32)CUSTOM_HELD_ITEM_CAT_COUNT, TeamEditorItemCatMatch);

struct CustomTeamEditorState
{
    u8 activeTeam;
    enum CustomMgbaEditorPane pane;
    u8 teamCursor;
    u8 boxId;
    u8 boxCursor;
    u8 swapSourceSlot;
    u8 itemCategory;
    u16 prevVkeys;
    u16 itemCount;
    u16 itemCursor;
    u16 itemScrollOffset;
    u16 itemCandidates[CUSTOM_TEAM_EDITOR_MAX_ITEMS];
    u8 statusUtf8[48];
    bool8 launchedFromScript;
    bool8 launchedFromHome;
    bool8 editingStatus;
    bool8 editingMoves;
};

static EWRAM_DATA struct CustomTeamEditorState sEditorState = {0};

static void SetStatusMessage(const u8 *utf8)
{
    u32 i;

    if (utf8 == NULL)
    {
        sEditorState.statusUtf8[0] = 0;
        return;
    }

    for (i = 0; i + 1 < sizeof(sEditorState.statusUtf8) && utf8[i] != 0; i++)
        sEditorState.statusUtf8[i] = utf8[i];
    sEditorState.statusUtf8[i] = 0;
}

static void DecodeGbaBoxNameToAscii(const u8 *gbaStr, u8 *outAscii, u32 maxBytes)
{
    u32 i = 0;
    u32 o = 0;

    if (maxBytes == 0)
        return;

    if (gbaStr != NULL)
    {
        while (gbaStr[i] != EOS && o + 1 < maxBytes)
        {
            u8 ch = gbaStr[i++];
            if (ch >= CHAR_A && ch <= CHAR_Z)
                outAscii[o++] = (u8)('A' + (ch - CHAR_A));
            else if (ch >= CHAR_a && ch <= CHAR_z)
                outAscii[o++] = (u8)('a' + (ch - CHAR_a));
            else if (ch >= CHAR_0 && ch <= CHAR_9)
                outAscii[o++] = (u8)('0' + (ch - CHAR_0));
            else if (ch == CHAR_SPACE)
                outAscii[o++] = ' ';
            else if (ch == CHAR_HYPHEN)
                outAscii[o++] = '-';
            else if (ch == CHAR_PERIOD)
                outAscii[o++] = '.';
            else if (ch == CHAR_EXCL_MARK)
                outAscii[o++] = '!';
            else if (ch == CHAR_QUESTION_MARK)
                outAscii[o++] = '?';
            else if (ch == CHAR_SLASH)
                outAscii[o++] = '/';
            else
                outAscii[o++] = '_';
        }
    }

    if (o == 0 && maxBytes >= 4)
    {
        outAscii[0] = 'B';
        outAscii[1] = 'O';
        outAscii[2] = 'X';
        o = 3;
    }
    outAscii[o] = 0;
}

static bool32 IsEligibleHeldOverrideCandidate(enum Item item)
{
    // Delegate to the shared owned-items held-item category predicate used by HPT2 and HPT3.
    return CustomOwnedItems_IsHeldItemCandidate(item, (enum CustomHeldItemCategory)sEditorState.itemCategory);
}

static void RebuildItemCandidates(enum Item currentOverride)
{
    enum Item item;
    u16 count = 0;
    u16 selectedIdx = 0;

    // Index 0 always clears the override and reverts to the Box Pokemon's held item.
#if CUSTOM_COLOSSEUM
    CustomColosseum_SyncUnlockedItemPacks();
#endif
    sEditorState.itemCandidates[count++] = ITEM_NONE;

    for (item = ITEM_NONE + 1; item < ITEMS_COUNT && count < CUSTOM_TEAM_EDITOR_MAX_ITEMS; item++)
    {
        if (!IsEligibleHeldOverrideCandidate(item))
            continue;
        if (item == currentOverride)
            selectedIdx = count;
        sEditorState.itemCandidates[count++] = (u16)item;
    }

    sEditorState.itemCount = count;
    sEditorState.itemCursor = selectedIdx;
    sEditorState.itemScrollOffset = (selectedIdx >= CUSTOM_MGBA_EDITOR_ITEM_VISIBLE)
        ? (u16)(selectedIdx - (selectedIdx % CUSTOM_MGBA_EDITOR_ITEM_VISIBLE))
        : 0u;
}

static void NormalizeItemScroll(void)
{
    u16 visible = CUSTOM_MGBA_EDITOR_ITEM_VISIBLE;
    u16 cur = sEditorState.itemCursor;
    u16 scroll = sEditorState.itemScrollOffset;

    if (sEditorState.itemCount <= visible)
    {
        sEditorState.itemScrollOffset = 0;
        return;
    }

    if (cur < scroll)
        scroll = (u16)(cur - (cur % 2u));
    else if (cur >= scroll + visible)
        scroll = (u16)((cur - visible + 2u) & ~1u);

    if (scroll + visible > sEditorState.itemCount)
    {
        u16 maxScroll = (u16)(sEditorState.itemCount - visible);
        if (scroll > maxScroll)
            scroll = maxScroll;
    }

    sEditorState.itemScrollOffset = scroll;
}

static void BuildFocusedMonDetail(struct CustomMgbaPreviewMon *outMon)
{
    struct Pokemon mon;

    memset(outMon, 0, sizeof(*outMon));
    if (gPokemonStoragePtr == NULL)
        return;

    if (sEditorState.pane == CUSTOM_MGBA_EDITOR_PANE_BOX)
    {
        const struct BoxPokemon *boxMon;
        if (sEditorState.boxId >= TOTAL_BOXES_COUNT || sEditorState.boxCursor >= IN_BOX_COUNT)
            return;
        if (!CustomBattleTeams_CanRegisterBoxSlot(sEditorState.boxId, sEditorState.boxCursor))
            return;
        boxMon = &gPokemonStoragePtr->boxes[sEditorState.boxId][sEditorState.boxCursor];
        BoxMonToMon(boxMon, &mon);
        CustomMgbaExt_FillPreviewMonFromPokemon(outMon, &mon, FALSE, 0);
        return;
    }

    // TEAM or ITEM_PICKER pane: show the active team slot with its effective held item override applied.
    {
        struct CustomBattleTeamSlot slot;
        const struct BoxPokemon *boxMon;
        if (!CustomBattleTeams_TryGetMember(sEditorState.activeTeam, sEditorState.teamCursor, &slot))
            return;
        boxMon = &gPokemonStoragePtr->boxes[slot.boxId][slot.boxPosition];
        BoxMonToMon(boxMon, &mon);
        if (slot.heldItemOverride != ITEM_NONE)
        {
            u16 ov = slot.heldItemOverride;
            SetMonData(&mon, MON_DATA_HELD_ITEM, &ov);
        }
        CustomMgbaExt_FillPreviewMonFromPokemon(outMon, &mon, FALSE, (u8)(sEditorState.teamCursor + 1u));
    }
}

void CustomTeamEditor_Init(u8 initialTeamId)
{
    u8 teamId;

    if (!CustomSave_IsValid())
        CustomSave_InitDefaults();

    teamId = (initialTeamId < CUSTOM_BATTLE_TEAM_COUNT)
        ? initialTeamId
        : CustomBattleTeams_GetLastViewedTeam();
    if (teamId >= CUSTOM_BATTLE_TEAM_COUNT)
        teamId = 0;

    memset(&sEditorState, 0, sizeof(sEditorState));
    sEditorState.activeTeam = teamId;
    sEditorState.pane = CUSTOM_MGBA_EDITOR_PANE_TEAM;
    sEditorState.teamCursor = 0;
    sEditorState.boxId = 0;
    sEditorState.boxCursor = 0;
    sEditorState.swapSourceSlot = CUSTOM_TEAM_EDITOR_SWAP_NONE;
    CustomBattleTeams_SetLastViewedTeam(teamId);
}

void CustomTeamEditor_BuildPacket(struct CustomMgbaTeamEditorPacket *outPkt)
{
    u32 i;
    u8 teamMasks[IN_BOX_COUNT];
    u8 packedToTeamSlot[CUSTOM_BATTLE_TEAM_MEMBER_COUNT];
    struct Pokemon materialized[CUSTOM_BATTLE_TEAM_MEMBER_COUNT];
    u8 matCount = 0;
    struct CustomBattleRules rules;
    struct CustomBattleRuleResult ruleResult;

    if (outPkt == NULL)
        return;

    memset(outPkt, 0, sizeof(*outPkt));
    outPkt->magic = CUSTOM_MGBA_EXT_EDITOR_PKT_MAGIC;
    outPkt->version = CUSTOM_MGBA_EXT_ABI_VERSION;
    outPkt->screenId = CUSTOM_MGBA_CMD_TEAM_EDITOR_V1;
    outPkt->activeTeam = sEditorState.activeTeam;
    outPkt->pane = (u8)sEditorState.pane;
    outPkt->teamCursor = sEditorState.teamCursor;
    outPkt->boxId = sEditorState.boxId;
    outPkt->boxCursor = sEditorState.boxCursor;
    outPkt->swapSourceSlot = sEditorState.swapSourceSlot;
    outPkt->ruleSlotA = CUSTOM_RULE_SLOT_NONE;
    outPkt->ruleSlotB = CUSTOM_RULE_SLOT_NONE;
    outPkt->boxCount = TOTAL_BOXES_COUNT;

    // Populate member counts for all 6 team tabs.
    for (i = 0; i < CUSTOM_BATTLE_TEAM_COUNT; i++)
        outPkt->teamCounts[i] = CustomBattleTeams_GetRegisteredCount((u8)i);

    // Populate the active team's 6 slots and build a sparse->dense map for exact rule-slot highlights.
    for (i = 0; i < CUSTOM_BATTLE_TEAM_MEMBER_COUNT; i++)
    {
        struct CustomBattleTeamSlot slot;
        struct CustomMgbaEditorTeamSlot *dst = &outPkt->teamSlots[i];

        dst->boxId = CUSTOM_BATTLE_TEAM_SLOT_NONE;
        dst->boxPos = CUSTOM_BATTLE_TEAM_SLOT_NONE;

        if (!CustomBattleTeams_TryGetMember(sEditorState.activeTeam, (u8)i, &slot)
         || gPokemonStoragePtr == NULL)
            continue;

        {
            struct Pokemon mon;
            const struct BoxPokemon *boxMon = &gPokemonStoragePtr->boxes[slot.boxId][slot.boxPosition];
            enum Species species;
            u16 boxItem;
            u16 effItem;

            BoxMonToMon(boxMon, &mon);
            species = GetMonData(&mon, MON_DATA_SPECIES);
            boxItem = (u16)GetMonData(&mon, MON_DATA_HELD_ITEM);
            effItem = (slot.heldItemOverride != ITEM_NONE) ? slot.heldItemOverride : boxItem;

            dst->species = (u16)species;
            dst->effectiveItem = effItem;
            dst->overrideItem = slot.heldItemOverride;
            dst->level = (u8)GetMonData(&mon, MON_DATA_LEVEL);
            dst->boxId = slot.boxId;
            dst->boxPos = slot.boxPosition;
            dst->teraType = (u8)GetMonData(&mon, MON_DATA_TERA_TYPE);
            dst->type1 = GetSpeciesType(species, 0);
            dst->type2 = GetSpeciesType(species, 1);

            if (slot.heldItemOverride != ITEM_NONE)
                SetMonData(&mon, MON_DATA_HELD_ITEM, &effItem);
            packedToTeamSlot[matCount] = (u8)i;
            materialized[matCount++] = mon;
        }
    }

    // Evaluate competitive Species & Item clauses (requiring >= 4 members for "Rule OK").
    memset(&rules, 0, sizeof(rules));
    rules.allowDuplicateHeldItems = FALSE;
    rules.allowDuplicateSpecies = FALSE;
    rules.allowEggs = FALSE;
    rules.minPartySize = 4;
    rules.maxPartySize = CUSTOM_BATTLE_TEAM_MEMBER_COUNT;
    rules.normalizeLevel = 0;

    if (CustomBattleRules_ValidateParty(materialized, matCount, &rules, &ruleResult))
    {
        outPkt->ruleCode = EDITOR_WIRE_RULE_OK;
    }
    else
    {
        switch (ruleResult.violation)
        {
        case CUSTOM_RULE_ERR_DUPLICATE_ITEM:
            outPkt->ruleCode = EDITOR_WIRE_RULE_DUP_ITEM;
            break;
        case CUSTOM_RULE_ERR_DUPLICATE_SPECIES:
            outPkt->ruleCode = EDITOR_WIRE_RULE_DUP_SPECIES;
            break;
        case CUSTOM_RULE_ERR_EMPTY_OR_EGG_SLOT:
            outPkt->ruleCode = EDITOR_WIRE_RULE_EGG;
            break;
        default:
            outPkt->ruleCode = EDITOR_WIRE_RULE_INCOMPLETE;
            break;
        }
        if (ruleResult.slotA < matCount)
            outPkt->ruleSlotA = packedToTeamSlot[ruleResult.slotA];
        if (ruleResult.slotB < matCount)
            outPkt->ruleSlotB = packedToTeamSlot[ruleResult.slotB];
    }

    // Populate active PC Box 30-cell grid and box name.
    if (gPokemonStoragePtr != NULL && sEditorState.boxId < TOTAL_BOXES_COUNT)
    {
        u8 occupied = 0;
        u8 activeTeamBit = (u8)(1u << sEditorState.activeTeam);

        DecodeGbaBoxNameToAscii(GetBoxNamePtr(sEditorState.boxId), outPkt->boxNameUtf8, sizeof(outPkt->boxNameUtf8));
        CustomBattleTeams_BuildBoxSlotTeamMasks(sEditorState.boxId, teamMasks);

        for (i = 0; i < IN_BOX_COUNT && i < CUSTOM_MGBA_EDITOR_BOX_SLOTS; i++)
        {
            struct BoxPokemon *boxMon = &gPokemonStoragePtr->boxes[sEditorState.boxId][i];
            enum Species species = GetBoxMonData(boxMon, MON_DATA_SPECIES);
            bool32 isEgg = GetBoxMonData(boxMon, MON_DATA_IS_EGG);
            struct CustomMgbaEditorBoxCell *cell = &outPkt->boxCells[i];

            if (species == SPECIES_NONE || species >= NUM_SPECIES)
                continue;

            occupied++;
            cell->species = (u16)species;
            cell->heldItem = (u16)GetBoxMonData(boxMon, MON_DATA_HELD_ITEM);
            cell->teamMask = teamMasks[i];
            cell->flags = (u8)((isEgg ? 1u : 0u) | ((teamMasks[i] & activeTeamBit) ? 2u : 0u));
        }
        outPkt->boxOccupiedCount = occupied;
    }

    // Populate Item Override Picker visible slice when active.
    if (sEditorState.pane == CUSTOM_MGBA_EDITOR_PANE_ITEM_PICKER)
    {
        u8 vis = 0;
        outPkt->itemCategory = sEditorState.itemCategory;
        outPkt->itemTotalCount = sEditorState.itemCount;
        outPkt->itemCursor = sEditorState.itemCursor;
        outPkt->itemScrollOffset = sEditorState.itemScrollOffset;
        for (i = 0; i < CUSTOM_MGBA_EDITOR_ITEM_VISIBLE; i++)
        {
            u16 idx = (u16)(sEditorState.itemScrollOffset + i);
            if (idx >= sEditorState.itemCount)
                break;
            outPkt->visibleItems[vis++] = sEditorState.itemCandidates[idx];
        }
        outPkt->itemVisibleCount = vis;
    }

    memcpy(outPkt->statusUtf8, sEditorState.statusUtf8, sizeof(outPkt->statusUtf8));
    BuildFocusedMonDetail(&outPkt->focusedMon);
}

void CustomTeamEditor_Publish(void)
{
    struct CustomMgbaTeamEditorPacket pkt;

    CustomTeamEditor_BuildPacket(&pkt);
    CustomMgbaExt_PublishTeamEditor(&pkt);
}

static bool32 TryLaunchStatusEditorForBox(u8 boxId, u8 boxPos, u16 rawVkeys)
{
    if (!CustomStateEditorUi_InitForBox(boxId, boxPos))
    {
        SetStatusMessage(sMsgEditInvalidSlot);
        PlaySE(SE_BOO);
        CustomTeamEditor_Publish();
        return FALSE;
    }

    sEditorState.editingStatus = TRUE;
    sEditorState.swapSourceSlot = CUSTOM_TEAM_EDITOR_SWAP_NONE;
    CustomStateEditorUi_SyncInitialVkeys(rawVkeys);
    PlaySE(SE_SELECT);
    CustomStateEditorUi_Publish();
    return TRUE;
}

#if CUSTOM_MOVE_EDITOR
static bool32 TryLaunchMoveEditorForBox(u8 boxId, u8 boxPos, u16 rawVkeys)
{
    // Reject empty/Egg Box slots with clear feedback before switching screens.
    if (!CustomMoveEditorUi_InitForBox(boxId, boxPos))
    {
        SetStatusMessage(sMsgEditInvalidSlot);
        PlaySE(SE_BOO);
        CustomTeamEditor_Publish();
        return FALSE;
    }

    // Enter embedded HPT4 Move Editor directly on the focused Box Pokemon.
    sEditorState.editingMoves = TRUE;
    sEditorState.swapSourceSlot = CUSTOM_TEAM_EDITOR_SWAP_NONE;
    CustomMoveEditorUi_SyncInitialVkeys(rawVkeys);
    PlaySE(SE_SELECT);
    CustomMoveEditorUi_Publish();
    return TRUE;
}
#endif

static bool32 HandleTeamPaneInput(u16 newKeys, u16 newlyPressedVkeys, u16 rawVkeys)
{
    // B cancels swap mode if active; otherwise saves (already live in SaveBlock3) and closes editor.
    if (newKeys & B_BUTTON)
    {
        if (sEditorState.swapSourceSlot != CUSTOM_TEAM_EDITOR_SWAP_NONE)
        {
            sEditorState.swapSourceSlot = CUSTOM_TEAM_EDITOR_SWAP_NONE;
            SetStatusMessage(NULL);
            PlaySE(SE_SELECT);
            CustomTeamEditor_Publish();
            return TRUE;
        }
        CustomMgbaExt_HideOverlay();
        return FALSE;
    }

    // Vertical navigation across the 6 team slots (stale toasts clear unless a swap prompt is active).
    if (newKeys & DPAD_UP)
    {
        sEditorState.teamCursor = (sEditorState.teamCursor == 0) ? 5 : (u8)(sEditorState.teamCursor - 1);
        if (sEditorState.swapSourceSlot == CUSTOM_TEAM_EDITOR_SWAP_NONE)
            SetStatusMessage(NULL);
        PlaySE(SE_SELECT);
        CustomTeamEditor_Publish();
        return TRUE;
    }
    if (newKeys & DPAD_DOWN)
    {
        sEditorState.teamCursor = (sEditorState.teamCursor >= 5) ? 0 : (u8)(sEditorState.teamCursor + 1);
        if (sEditorState.swapSourceSlot == CUSTOM_TEAM_EDITOR_SWAP_NONE)
            SetStatusMessage(NULL);
        PlaySE(SE_SELECT);
        CustomTeamEditor_Publish();
        return TRUE;
    }

    // ZL opens HPT3 Status Editor; ZR opens HPT4 Move Editor directly on the focused member.
    if (newlyPressedVkeys & CUSTOM_MGBA_VKEY_ZL)
    {
        struct CustomBattleTeamSlot slot;
        if (!CustomBattleTeams_TryGetMember(sEditorState.activeTeam, sEditorState.teamCursor, &slot))
        {
            SetStatusMessage(sMsgEditInvalidSlot);
            PlaySE(SE_BOO);
            CustomTeamEditor_Publish();
            return TRUE;
        }
        TryLaunchStatusEditorForBox(slot.boxId, slot.boxPosition, rawVkeys);
        return TRUE;
    }
#if CUSTOM_MOVE_EDITOR
    if (newlyPressedVkeys & CUSTOM_MGBA_VKEY_ZR)
    {
        struct CustomBattleTeamSlot slot;
        if (!CustomBattleTeams_TryGetMember(sEditorState.activeTeam, sEditorState.teamCursor, &slot))
        {
            SetStatusMessage(sMsgEditInvalidSlot);
            PlaySE(SE_BOO);
            CustomTeamEditor_Publish();
            return TRUE;
        }
        TryLaunchMoveEditorForBox(slot.boxId, slot.boxPosition, rawVkeys);
        return TRUE;
    }
#endif
    if (newKeys & L_BUTTON)
    {
        sEditorState.activeTeam = (sEditorState.activeTeam == 0) ? (CUSTOM_BATTLE_TEAM_COUNT - 1) : (u8)(sEditorState.activeTeam - 1);
        sEditorState.swapSourceSlot = CUSTOM_TEAM_EDITOR_SWAP_NONE;
        CustomBattleTeams_SetLastViewedTeam(sEditorState.activeTeam);
        SetStatusMessage(NULL);
        PlaySE(SE_SELECT);
        CustomTeamEditor_Publish();
        return TRUE;
    }
    if (newKeys & R_BUTTON)
    {
        sEditorState.activeTeam = (u8)((sEditorState.activeTeam + 1) % CUSTOM_BATTLE_TEAM_COUNT);
        sEditorState.swapSourceSlot = CUSTOM_TEAM_EDITOR_SWAP_NONE;
        CustomBattleTeams_SetLastViewedTeam(sEditorState.activeTeam);
        SetStatusMessage(NULL);
        PlaySE(SE_SELECT);
        CustomTeamEditor_Publish();
        return TRUE;
    }

    // Virtual [Y] begins or confirms slot reordering.
    if (newlyPressedVkeys & CUSTOM_MGBA_VKEY_Y)
    {
        if (sEditorState.swapSourceSlot == CUSTOM_TEAM_EDITOR_SWAP_NONE)
        {
            sEditorState.swapSourceSlot = sEditorState.teamCursor;
            SetStatusMessage(sMsgSwapPickTarget);
            PlaySE(SE_SELECT);
        }
        else
        {
            if (sEditorState.swapSourceSlot != sEditorState.teamCursor)
            {
                CustomBattleTeams_SwapSlots(sEditorState.activeTeam, sEditorState.swapSourceSlot, sEditorState.teamCursor);
                SetStatusMessage(sMsgSwapped);
            }
            else
            {
                SetStatusMessage(NULL);
            }
            sEditorState.swapSourceSlot = CUSTOM_TEAM_EDITOR_SWAP_NONE;
            PlaySE(SE_SELECT);
        }
        CustomTeamEditor_Publish();
        return TRUE;
    }

    // SELECT removes the member from the focused team slot.
    if (newKeys & SELECT_BUTTON)
    {
        if (CustomBattleTeams_TryGetMember(sEditorState.activeTeam, sEditorState.teamCursor, NULL))
        {
            CustomBattleTeams_ClearSlot(sEditorState.activeTeam, sEditorState.teamCursor);
            sEditorState.swapSourceSlot = CUSTOM_TEAM_EDITOR_SWAP_NONE;
            SetStatusMessage(sMsgRemoved);
            PlaySE(SE_SELECT);
        }
        else
        {
            SetStatusMessage(sMsgEmptySlotAction);
            PlaySE(SE_BOO);
        }
        CustomTeamEditor_Publish();
        return TRUE;
    }

    // Virtual [X] or START opens the per-team Held Item Override Picker for an occupied slot.
    if ((newlyPressedVkeys & CUSTOM_MGBA_VKEY_X) || (newKeys & START_BUTTON))
    {
        struct CustomBattleTeamSlot slot;
        if (!CustomBattleTeams_TryGetMember(sEditorState.activeTeam, sEditorState.teamCursor, &slot))
        {
            SetStatusMessage(sMsgEmptySlotAction);
            PlaySE(SE_BOO);
            CustomTeamEditor_Publish();
            return TRUE;
        }
        sEditorState.itemCategory = CUSTOM_MGBA_ITEM_CAT_ALL;
        RebuildItemCandidates(slot.heldItemOverride);
        if (sEditorState.itemCount <= 1 && slot.heldItemOverride == ITEM_NONE)
        {
            SetStatusMessage(sMsgNoOwnedItems);
            PlaySE(SE_BOO);
            CustomTeamEditor_Publish();
            return TRUE;
        }
        sEditorState.swapSourceSlot = CUSTOM_TEAM_EDITOR_SWAP_NONE;
        sEditorState.pane = CUSTOM_MGBA_EDITOR_PANE_ITEM_PICKER;
        SetStatusMessage(NULL);
        PlaySE(SE_SELECT);
        CustomTeamEditor_Publish();
        return TRUE;
    }

    // A (or DPAD_RIGHT when not swapping) enters Box selection or confirms a pending swap.
    if ((newKeys & A_BUTTON) || ((newKeys & DPAD_RIGHT) && sEditorState.swapSourceSlot == CUSTOM_TEAM_EDITOR_SWAP_NONE))
    {
        if (sEditorState.swapSourceSlot != CUSTOM_TEAM_EDITOR_SWAP_NONE)
        {
            if (sEditorState.swapSourceSlot != sEditorState.teamCursor)
            {
                CustomBattleTeams_SwapSlots(sEditorState.activeTeam, sEditorState.swapSourceSlot, sEditorState.teamCursor);
                SetStatusMessage(sMsgSwapped);
            }
            else
            {
                SetStatusMessage(NULL);
            }
            sEditorState.swapSourceSlot = CUSTOM_TEAM_EDITOR_SWAP_NONE;
            PlaySE(SE_SELECT);
            CustomTeamEditor_Publish();
            return TRUE;
        }

        // If slot already points to a Box mon, open directly on its box & slot for quick context.
        {
            struct CustomBattleTeamSlot slot;
            if (CustomBattleTeams_TryGetMember(sEditorState.activeTeam, sEditorState.teamCursor, &slot))
            {
                sEditorState.boxId = slot.boxId;
                sEditorState.boxCursor = slot.boxPosition;
            }
        }
        sEditorState.pane = CUSTOM_MGBA_EDITOR_PANE_BOX;
        SetStatusMessage(NULL);
        PlaySE(SE_SELECT);
        CustomTeamEditor_Publish();
        return TRUE;
    }

    return TRUE;
}

static bool32 HandleBoxPaneInput(u16 newKeys, u16 newlyPressedVkeys, u16 rawVkeys)
{
    u8 row = (u8)(sEditorState.boxCursor / 6u);
    u8 col = (u8)(sEditorState.boxCursor % 6u);

    if (newKeys & B_BUTTON)
    {
        sEditorState.pane = CUSTOM_MGBA_EDITOR_PANE_TEAM;
        SetStatusMessage(NULL);
        PlaySE(SE_SELECT);
        CustomTeamEditor_Publish();
        return TRUE;
    }

    if (newKeys & DPAD_UP)
    {
        row = (row == 0) ? 4 : (u8)(row - 1);
        sEditorState.boxCursor = (u8)(row * 6u + col);
        SetStatusMessage(NULL);
        PlaySE(SE_SELECT);
        CustomTeamEditor_Publish();
        return TRUE;
    }
    if (newKeys & DPAD_DOWN)
    {
        row = (row >= 4) ? 0 : (u8)(row + 1);
        sEditorState.boxCursor = (u8)(row * 6u + col);
        SetStatusMessage(NULL);
        PlaySE(SE_SELECT);
        CustomTeamEditor_Publish();
        return TRUE;
    }
    if (newKeys & DPAD_LEFT)
    {
        if (col == 0)
        {
            // Pressing Left from column 0 smoothly returns focus to the Team pane.
            sEditorState.pane = CUSTOM_MGBA_EDITOR_PANE_TEAM;
        }
        else
        {
            sEditorState.boxCursor = (u8)(row * 6u + (col - 1u));
        }
        SetStatusMessage(NULL);
        PlaySE(SE_SELECT);
        CustomTeamEditor_Publish();
        return TRUE;
    }
    if (newKeys & DPAD_RIGHT)
    {
        col = (col >= 5) ? 0 : (u8)(col + 1);
        sEditorState.boxCursor = (u8)(row * 6u + col);
        SetStatusMessage(NULL);
        PlaySE(SE_SELECT);
        CustomTeamEditor_Publish();
        return TRUE;
    }

    // ZL, X, or START opens HPT3 Status Editor; ZR opens HPT4 Move Editor directly on the focused Box Pokemon.
    if ((newlyPressedVkeys & (CUSTOM_MGBA_VKEY_ZL | CUSTOM_MGBA_VKEY_X)) || (newKeys & START_BUTTON))
    {
        TryLaunchStatusEditorForBox(sEditorState.boxId, sEditorState.boxCursor, rawVkeys);
        return TRUE;
    }
#if CUSTOM_MOVE_EDITOR
    if (newlyPressedVkeys & CUSTOM_MGBA_VKEY_ZR)
    {
        TryLaunchMoveEditorForBox(sEditorState.boxId, sEditorState.boxCursor, rawVkeys);
        return TRUE;
    }
#endif

    // L/R switch PC Box (1..14).
    if (newKeys & L_BUTTON)
    {
        sEditorState.boxId = (sEditorState.boxId == 0) ? (TOTAL_BOXES_COUNT - 1) : (u8)(sEditorState.boxId - 1);
        SetStatusMessage(NULL);
        PlaySE(SE_SELECT);
        CustomTeamEditor_Publish();
        return TRUE;
    }
    if (newKeys & R_BUTTON)
    {
        sEditorState.boxId = (u8)((sEditorState.boxId + 1) % TOTAL_BOXES_COUNT);
        SetStatusMessage(NULL);
        PlaySE(SE_SELECT);
        CustomTeamEditor_Publish();
        return TRUE;
    }

    // A registers the highlighted Box Pokemon into the focused team slot.
    if (newKeys & A_BUTTON)
    {
        if (!CustomBattleTeams_CanRegisterBoxSlot(sEditorState.boxId, sEditorState.boxCursor))
        {
            SetStatusMessage(sMsgInvalidBoxSlot);
            PlaySE(SE_BOO);
            CustomTeamEditor_Publish();
            return TRUE;
        }
        if (!CustomBattleTeams_TryRegister(sEditorState.activeTeam, sEditorState.teamCursor, sEditorState.boxId, sEditorState.boxCursor))
        {
            SetStatusMessage(sMsgDuplicateBox);
            PlaySE(SE_BOO);
            CustomTeamEditor_Publish();
            return TRUE;
        }

        SetStatusMessage(sMsgRegistered);
        // Advance teamCursor to the next empty slot for fast consecutive registration, staying on Team pane.
        {
            u8 nextEmpty = CustomBattleTeams_GetFirstInvalidPosition(sEditorState.activeTeam);
            if (nextEmpty < CUSTOM_BATTLE_TEAM_MEMBER_COUNT)
                sEditorState.teamCursor = nextEmpty;
        }
        sEditorState.pane = CUSTOM_MGBA_EDITOR_PANE_TEAM;
        PlaySE(SE_SELECT);
#if CUSTOM_QUEST
        CustomQuest_EvaluateAndNotify();
#endif
        CustomTeamEditor_Publish();
        return TRUE;
    }

    return TRUE;
}

static bool32 HandleItemPickerInput(u16 newKeys, u16 newlyPressedVkeys)
{
    if (newKeys & B_BUTTON)
    {
        sEditorState.pane = CUSTOM_MGBA_EDITOR_PANE_TEAM;
        SetStatusMessage(NULL);
        PlaySE(SE_SELECT);
        CustomTeamEditor_Publish();
        return TRUE;
    }

    // [X] or START cycles the shared item category filter (All -> Battle -> Berries).
    if ((newlyPressedVkeys & CUSTOM_MGBA_VKEY_X) || (newKeys & START_BUTTON))
    {
        struct CustomBattleTeamSlot slot;
        enum Item curOverride = ITEM_NONE;

        if (CustomBattleTeams_TryGetMember(sEditorState.activeTeam, sEditorState.teamCursor, &slot))
            curOverride = slot.heldItemOverride;
        sEditorState.itemCategory = (u8)((sEditorState.itemCategory + 1u) % CUSTOM_MGBA_ITEM_CAT_COUNT);
        RebuildItemCandidates(curOverride);
        SetStatusMessage(sItemCatMessages[sEditorState.itemCategory]);
        PlaySE(SE_SELECT);
        CustomTeamEditor_Publish();
        return TRUE;
    }

    // SELECT resets category to All and jumps directly to index 0 (Clear Override).
    if (newKeys & SELECT_BUTTON)
    {
        sEditorState.itemCategory = CUSTOM_MGBA_ITEM_CAT_ALL;
        RebuildItemCandidates(ITEM_NONE);
        SetStatusMessage(sMsgCatAll);
        PlaySE(SE_SELECT);
        CustomTeamEditor_Publish();
        return TRUE;
    }

    if (sEditorState.itemCount == 0)
        return TRUE;

    if (newKeys & DPAD_UP)
    {
        if (sEditorState.itemCursor >= 2)
            sEditorState.itemCursor -= 2;
        else
            sEditorState.itemCursor = (u16)(sEditorState.itemCount - 1);
        NormalizeItemScroll();
        PlaySE(SE_SELECT);
        CustomTeamEditor_Publish();
        return TRUE;
    }
    if (newKeys & DPAD_DOWN)
    {
        if (sEditorState.itemCursor + 2 < sEditorState.itemCount)
            sEditorState.itemCursor += 2;
        else
            sEditorState.itemCursor = 0;
        NormalizeItemScroll();
        PlaySE(SE_SELECT);
        CustomTeamEditor_Publish();
        return TRUE;
    }
    if (newKeys & DPAD_LEFT)
    {
        if (sEditorState.itemCursor > 0)
            sEditorState.itemCursor--;
        else
            sEditorState.itemCursor = (u16)(sEditorState.itemCount - 1);
        NormalizeItemScroll();
        PlaySE(SE_SELECT);
        CustomTeamEditor_Publish();
        return TRUE;
    }
    if (newKeys & DPAD_RIGHT)
    {
        sEditorState.itemCursor = (u16)((sEditorState.itemCursor + 1) % sEditorState.itemCount);
        NormalizeItemScroll();
        PlaySE(SE_SELECT);
        CustomTeamEditor_Publish();
        return TRUE;
    }
    if (newKeys & L_BUTTON)
    {
        if (sEditorState.itemCursor >= CUSTOM_MGBA_EDITOR_ITEM_VISIBLE)
            sEditorState.itemCursor -= CUSTOM_MGBA_EDITOR_ITEM_VISIBLE;
        else
            sEditorState.itemCursor = 0;
        NormalizeItemScroll();
        PlaySE(SE_SELECT);
        CustomTeamEditor_Publish();
        return TRUE;
    }
    if (newKeys & R_BUTTON)
    {
        if (sEditorState.itemCursor + CUSTOM_MGBA_EDITOR_ITEM_VISIBLE < sEditorState.itemCount)
            sEditorState.itemCursor += CUSTOM_MGBA_EDITOR_ITEM_VISIBLE;
        else
            sEditorState.itemCursor = (u16)(sEditorState.itemCount - 1);
        NormalizeItemScroll();
        PlaySE(SE_SELECT);
        CustomTeamEditor_Publish();
        return TRUE;
    }

    if (newKeys & A_BUTTON)
    {
        enum Item chosen = (enum Item)sEditorState.itemCandidates[sEditorState.itemCursor];
        if (CustomBattleTeams_TrySetHeldItemOverride(sEditorState.activeTeam, sEditorState.teamCursor, chosen))
        {
            SetStatusMessage(chosen == ITEM_NONE ? sMsgOverrideCleared : sMsgOverrideSet);
            PlaySE(SE_SELECT);
        }
        else
        {
            PlaySE(SE_BOO);
        }
        sEditorState.pane = CUSTOM_MGBA_EDITOR_PANE_TEAM;
        CustomTeamEditor_Publish();
        return TRUE;
    }

    return TRUE;
}

bool32 CustomTeamEditor_IsEditingStatus(void)
{
    return sEditorState.editingStatus != FALSE;
}

bool32 CustomTeamEditor_IsEditingMoves(void)
{
    // Report whether embedded HPT4 Move Editor owns input focus inside HPT2.
    return sEditorState.editingMoves != FALSE;
}

bool32 CustomTeamEditor_StepInput(u16 newKeys, u16 vkeys)
{
    u16 newlyPressedVkeys;

    // Route all input to embedded HPT3 Status Editor until the player exits with B.
    if (sEditorState.editingStatus)
    {
        if (!CustomStateEditorUi_StepInput(newKeys, vkeys))
        {
            sEditorState.editingStatus = FALSE;
            sEditorState.prevVkeys = vkeys;
            SetStatusMessage(sMsgStatusUpdated);
            PlaySE(SE_SELECT);
            CustomTeamEditor_Publish();
        }
        return TRUE;
    }

#if CUSTOM_MOVE_EDITOR
    // Route all input to embedded HPT4 Move Editor until the player exits with B.
    if (sEditorState.editingMoves)
    {
        if (!CustomMoveEditorUi_StepInput(newKeys, vkeys))
        {
            sEditorState.editingMoves = FALSE;
            sEditorState.prevVkeys = vkeys;
            SetStatusMessage(sMsgMovesUpdated);
            PlaySE(SE_SELECT);
            CustomTeamEditor_Publish();
        }
        return TRUE;
    }
#endif

    newlyPressedVkeys = (u16)(vkeys & (u16)(~sEditorState.prevVkeys));
    sEditorState.prevVkeys = vkeys;

    switch (sEditorState.pane)
    {
    case CUSTOM_MGBA_EDITOR_PANE_BOX:
        return HandleBoxPaneInput(newKeys, newlyPressedVkeys, vkeys);
    case CUSTOM_MGBA_EDITOR_PANE_ITEM_PICKER:
        return HandleItemPickerInput(newKeys, newlyPressedVkeys);
    case CUSTOM_MGBA_EDITOR_PANE_TEAM:
    default:
        return HandleTeamPaneInput(newKeys, newlyPressedVkeys, vkeys);
    }
}

static void Task_CustomTeamEditor(u8 taskId)
{
    u16 vkeys = CustomMgbaExt_ReadVirtualKeys();
    u16 inputKeys;

    // Debounce opening frame so the A press that opened the menu does not immediately trigger Box pane.
    if (gTasks[taskId].data[0] != 0)
    {
        gTasks[taskId].data[0] = 0;
        sEditorState.prevVkeys = vkeys;
        return;
    }

    inputKeys = (sEditorState.editingStatus || sEditorState.editingMoves
              || sEditorState.pane == CUSTOM_MGBA_EDITOR_PANE_ITEM_PICKER)
        ? (u16)(gMain.newKeys | (gMain.newAndRepeatedKeys & DPAD_ANY))
        : gMain.newKeys;

    if (!CustomTeamEditor_StepInput(inputKeys, vkeys))
    {
        bool8 fromScript = sEditorState.launchedFromScript;
        bool8 fromHome = sEditorState.launchedFromHome;

        sEditorState.launchedFromHome = FALSE;
        PlaySE(SE_PC_OFF);
        DestroyTask(taskId);
        if (fromHome)
        {
            CustomHome_OnSubOverlayClosed();
        }
        else if (fromScript)
        {
            ScriptContext_Enable();
        }
        else
        {
            UnlockPlayerFieldControls();
            UnfreezeObjectEvents();
        }
    }
}

bool32 CustomTeamEditor_StartFromOverworld(void)
{
    u8 taskId;

    if (!CustomMgbaExt_Probe())
        return FALSE;

    LockPlayerFieldControls();
    FreezeObjectEvents();
    StopPlayerAvatar();

    CustomTeamEditor_Init(0xFFu);
    sEditorState.launchedFromScript = FALSE;
    CustomTeamEditor_Publish();

    taskId = CreateTask(Task_CustomTeamEditor, 8);
    gTasks[taskId].data[0] = 1;
    return TRUE;
}

static void SeedSandboxBoxAndItemsIfEmpty(void)
{
    static const struct
    {
        enum Species species;
        u8 level;
        u8 abilityNum;
        enum Item item;
        enum Type teraType;
        enum Move moves[4];
    } sSeedMons[8] = {
        { SPECIES_KORAIDON, 50, 0, ITEM_CLEAR_AMULET, TYPE_FIRE, { MOVE_COLLISION_COURSE, MOVE_FLARE_BLITZ, MOVE_CLOSE_COMBAT, MOVE_PROTECT } },
        { SPECIES_FLUTTER_MANE, 50, 0, ITEM_FOCUS_SASH, TYPE_FAIRY, { MOVE_MOONBLAST, MOVE_SHADOW_BALL, MOVE_DAZZLING_GLEAM, MOVE_PROTECT } },
        { SPECIES_INCINEROAR, 50, 2, ITEM_SITRUS_BERRY, TYPE_GRASS, { MOVE_FAKE_OUT, MOVE_FLARE_BLITZ, MOVE_PARTING_SHOT, MOVE_PROTECT } },
        { SPECIES_RILLABOOM, 50, 2, ITEM_ASSAULT_VEST, TYPE_FIRE, { MOVE_FAKE_OUT, MOVE_GRASSY_GLIDE, MOVE_WOOD_HAMMER, MOVE_U_TURN } },
        { SPECIES_URSHIFU_RAPID_STRIKE, 50, 0, ITEM_CHOICE_SCARF, TYPE_WATER, { MOVE_SURGING_STRIKES, MOVE_CLOSE_COMBAT, MOVE_AQUA_JET, MOVE_U_TURN } },
        { SPECIES_AMOONGUSS, 50, 2, ITEM_ROCKY_HELMET, TYPE_WATER, { MOVE_SPORE, MOVE_RAGE_POWDER, MOVE_POLLEN_PUFF, MOVE_PROTECT } },
        { SPECIES_CHIEN_PAO, 50, 0, ITEM_LIFE_ORB, TYPE_GHOST, { MOVE_ICICLE_CRASH, MOVE_SUCKER_PUNCH, MOVE_SACRED_SWORD, MOVE_PROTECT } },
        { SPECIES_MIRAIDON, 50, 0, ITEM_CHOICE_SPECS, TYPE_ELECTRIC, { MOVE_ELECTRO_DRIFT, MOVE_DRACO_METEOR, MOVE_VOLT_SWITCH, MOVE_DAZZLING_GLEAM } },
    };
    static const enum Item sSeedItems[] = {
        ITEM_CLEAR_AMULET,
        ITEM_FOCUS_SASH,
        ITEM_SITRUS_BERRY,
        ITEM_ASSAULT_VEST,
        ITEM_CHOICE_SCARF,
        ITEM_ROCKY_HELMET,
        ITEM_CHOICE_BAND,
        ITEM_CHOICE_SPECS,
        ITEM_LIFE_ORB,
        ITEM_LEFTOVERS,
        ITEM_LUM_BERRY,
        ITEM_COVERT_CLOAK,
    };
    u32 i;
    bool32 hasAnyBoxMon = FALSE;

    if (gPokemonStoragePtr == NULL)
        return;

    for (i = 0; i < IN_BOX_COUNT; i++)
    {
        if (CustomBattleTeams_CanRegisterBoxSlot(0, (u8)i))
        {
            hasAnyBoxMon = TRUE;
            break;
        }
    }

    if (!hasAnyBoxMon)
    {
        for (i = 0; i < ARRAY_COUNT(sSeedMons); i++)
        {
            struct Pokemon mon;
            u8 abNum = sSeedMons[i].abilityNum;
            u8 tera = (u8)sSeedMons[i].teraType;
            u32 m;

            CreateMonWithIVs(&mon, sSeedMons[i].species, sSeedMons[i].level, Random32(), OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
            SetMonData(&mon, MON_DATA_ABILITY_NUM, &abNum);
            SetMonData(&mon, MON_DATA_HELD_ITEM, &sSeedMons[i].item);
            SetMonData(&mon, MON_DATA_TERA_TYPE, &tera);
            for (m = 0; m < MAX_MON_MOVES; m++)
                SetMonMoveSlot(&mon, sSeedMons[i].moves[m], m);
            CalculateMonStats(&mon);
            gPokemonStoragePtr->boxes[0][i] = mon.box;
        }
    }

    // Unlock core competitive held items into the infinite owned-items pool for instant override testing.
    for (i = 0; i < ARRAY_COUNT(sSeedItems); i++)
        CustomOwnedItems_GrantItem(sSeedItems[i]);
}

static void LaunchTeamEditorFromScript(struct ScriptContext *ctx, bool32 seedIfEmpty)
{
    u8 taskId;

    if (!CustomMgbaExt_Probe())
    {
        gSpecialVar_Result = FALSE;
        return;
    }

    if (!CustomSave_IsValid())
        CustomSave_InitDefaults();

    // Only the debug sandbox entry injects starter box Pokemon; lobby NPCs preserve real saves.
    if (seedIfEmpty)
        SeedSandboxBoxAndItemsIfEmpty();
    CustomTeamEditor_Init(0xFFu);
    sEditorState.launchedFromScript = TRUE;
    CustomTeamEditor_Publish();

    ScriptContext_Stop();
    if (ctx != NULL)
        ctx->waitAfterCallNative = TRUE;

    gSpecialVar_Result = TRUE;
    taskId = CreateTask(Task_CustomTeamEditor, 8);
    gTasks[taskId].data[0] = 1;
}

void CustomTeamEditor_ScriptLaunch(struct ScriptContext *ctx)
{
    LaunchTeamEditorFromScript(ctx, TRUE);
}

void CustomTeamEditor_ScriptLaunchNoSeed(struct ScriptContext *ctx)
{
    LaunchTeamEditorFromScript(ctx, FALSE);
}

bool32 CustomTeamEditor_StartFromHomeOnTeam(u8 initialTeamId)
{
    u8 taskId;

    // Require Poketopia-extended mGBA before launching the 720x480 HD overlay.
    if (!CustomMgbaExt_Probe())
        return FALSE;

    // Ensure SaveBlock3 battle-team storage is valid before initializing the editor.
    if (!CustomSave_IsValid())
        CustomSave_InitDefaults();

    // Open directly on the requested team tab without altering overworld locks.
    CustomTeamEditor_Init(initialTeamId);
    sEditorState.launchedFromScript = FALSE;
    sEditorState.launchedFromHome = TRUE;
    CustomTeamEditor_Publish();

    taskId = CreateTask(Task_CustomTeamEditor, 8);
    gTasks[taskId].data[0] = 1;
    // Task created and first HPT2 frame published; caller yields control to child task.
    return TRUE;
}

bool32 CustomTeamEditor_StartFromHome(void)
{
    // Default Home Hub launch preserves the player's last viewed team slot.
    return CustomTeamEditor_StartFromHomeOnTeam(0xFFu);
}

#else

void CustomTeamEditor_Init(u8 initialTeamId) { (void)initialTeamId; }
bool32 CustomTeamEditor_StepInput(u16 newKeys, u16 vkeys) { (void)newKeys; (void)vkeys; return FALSE; }
bool32 CustomTeamEditor_IsEditingStatus(void) { return FALSE; }
bool32 CustomTeamEditor_IsEditingMoves(void) { return FALSE; }
bool32 CustomTeamEditor_StartFromOverworld(void) { return FALSE; }
void CustomTeamEditor_ScriptLaunch(struct ScriptContext *ctx) { (void)ctx; gSpecialVar_Result = FALSE; }
void CustomTeamEditor_ScriptLaunchNoSeed(struct ScriptContext *ctx) { (void)ctx; gSpecialVar_Result = FALSE; }
bool32 CustomTeamEditor_StartFromHome(void) { return FALSE; }
bool32 CustomTeamEditor_StartFromHomeOnTeam(u8 initialTeamId) { (void)initialTeamId; return FALSE; }

#endif // CUSTOM_MGBA_EXT

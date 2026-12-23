#include "global.h"
#include "event_data.h"
#include "event_object_lock.h"
#include "main.h"
#include "pokemon.h"
#include "pokemon_storage_system.h"
#include "script.h"
#include "sound.h"
#include "task.h"
#include "constants/abilities.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/pokemon.h"
#include "constants/songs.h"
#include "constants/species.h"
#include "custom/owned_items.h"
#include "custom/team_preview.h"

static EWRAM_DATA struct CustomTeamPreviewState sPreviewState = {0};

static void SyncSelectionOrder(void)
{
    u32 i;

    memset(sPreviewState.selectionOrder, 0, sizeof(sPreviewState.selectionOrder));
    for (i = 0; i < sPreviewState.selectedCount && i < PARTY_SIZE; i++)
    {
        u8 slot = sPreviewState.selectedSlots[i];
        if (slot < PARTY_SIZE)
            sPreviewState.selectionOrder[slot] = (u8)(i + 1);
    }
}

static u8 ClampSideCount(u8 side)
{
    u8 count = (side == 0) ? sPreviewState.playerCount : sPreviewState.opponentCount;
    return (count > 0 && count <= PARTY_SIZE) ? count : 1;
}

bool32 CustomTeamPreview_InitFromParties(const struct Pokemon *playerParty, u8 playerCount, const struct Pokemon *opponentParty, u8 opponentCount, u8 pickCount, const struct CustomBattleRules *rules)
{
    u32 i;

    memset(&sPreviewState, 0, sizeof(sPreviewState));
    if (playerParty == NULL || playerCount == 0)
        return FALSE;

    if (playerCount > PARTY_SIZE)
        playerCount = PARTY_SIZE;
    if (opponentCount > PARTY_SIZE)
        opponentCount = PARTY_SIZE;
    if (pickCount == 0)
        pickCount = 4;
    if (pickCount > playerCount)
        pickCount = playerCount;

    for (i = 0; i < playerCount; i++)
        sPreviewState.playerParty[i] = playerParty[i];
    if (opponentParty != NULL)
    {
        for (i = 0; i < opponentCount; i++)
            sPreviewState.opponentParty[i] = opponentParty[i];
    }

    if (rules != NULL)
    {
        sPreviewState.rules = *rules;
    }
    else
    {
        sPreviewState.rules.allowDuplicateHeldItems = FALSE;
        sPreviewState.rules.allowDuplicateSpecies = FALSE;
        sPreviewState.rules.allowEggs = FALSE;
        sPreviewState.rules.minPartySize = pickCount;
        sPreviewState.rules.maxPartySize = pickCount;
        sPreviewState.rules.normalizeLevel = 50;
    }

    sPreviewState.playerCount = playerCount;
    sPreviewState.opponentCount = opponentCount;
    sPreviewState.pickCount = pickCount;
    sPreviewState.focusSide = 0;
    sPreviewState.focusSlot = 0;
    sPreviewState.detailTab = CUSTOM_MGBA_TAB_MOVES;
    sPreviewState.teamId = CUSTOM_TEAM_PREVIEW_TEAM_NONE;
    sPreviewState.active = TRUE;
    sPreviewState.dirty = TRUE;
    return TRUE;
}

bool32 CustomTeamPreview_InitFromBattleTeam(u8 teamId, const struct CustomBattleRules *rules, const struct Pokemon *opponentParty, u8 opponentCount, u8 pickCount, struct CustomBattleRuleResult *outEntryResult)
{
    struct Pokemon materialized[PARTY_SIZE];
    struct CustomBattleRules teamRules;
    struct CustomBattleRuleResult localResult;
    u8 builtCount = 0;

    if (rules != NULL)
    {
        teamRules = *rules;
    }
    else
    {
        memset(&teamRules, 0, sizeof(teamRules));
        teamRules.minPartySize = (pickCount > 0) ? pickCount : 4;
        teamRules.maxPartySize = PARTY_SIZE;
        teamRules.normalizeLevel = 50;
    }

    if (!CustomBattleTeams_ValidateAndBuildEntryParty(teamId, &teamRules, materialized, PARTY_SIZE, &builtCount, &localResult))
    {
        if (outEntryResult != NULL)
            *outEntryResult = localResult;
        return FALSE;
    }

    if (outEntryResult != NULL)
        *outEntryResult = localResult;

    /* Selection validation enforces exact pickCount on the chosen slice. */
    teamRules.minPartySize = (pickCount > 0 && pickCount <= builtCount) ? pickCount : builtCount;
    teamRules.maxPartySize = teamRules.minPartySize;

    if (!CustomTeamPreview_InitFromParties(materialized, builtCount, opponentParty, opponentCount, pickCount, &teamRules))
        return FALSE;

    sPreviewState.teamId = teamId;
    return TRUE;
}

bool32 CustomTeamPreview_TogglePick(u8 playerSlot)
{
    u32 i;

    if (!sPreviewState.active || playerSlot >= sPreviewState.playerCount)
        return FALSE;

    /* Unselect if already picked, compacting remaining pick order. */
    for (i = 0; i < sPreviewState.selectedCount; i++)
    {
        if (sPreviewState.selectedSlots[i] == playerSlot)
        {
            u32 j;
            for (j = i; j + 1 < sPreviewState.selectedCount; j++)
                sPreviewState.selectedSlots[j] = sPreviewState.selectedSlots[j + 1];
            sPreviewState.selectedCount--;
            sPreviewState.selectedSlots[sPreviewState.selectedCount] = 0;
            SyncSelectionOrder();
            sPreviewState.dirty = TRUE;
            return TRUE;
        }
    }

    /* Select if room remains up to pickCount. */
    if (sPreviewState.selectedCount >= sPreviewState.pickCount)
        return FALSE;

    sPreviewState.selectedSlots[sPreviewState.selectedCount++] = playerSlot;
    SyncSelectionOrder();
    sPreviewState.dirty = TRUE;
    return TRUE;
}

bool32 CustomTeamPreview_ReorderFocusedPickWithY(void)
{
    u32 i;

    if (!sPreviewState.active)
        return FALSE;

    if (sPreviewState.focusSide != 0)
    {
        sPreviewState.focusSide = 0;
        if (sPreviewState.focusSlot >= sPreviewState.playerCount)
            sPreviewState.focusSlot = sPreviewState.playerCount - 1;
        sPreviewState.dirty = TRUE;
        return TRUE;
    }

    if (sPreviewState.selectedCount < 2)
        return FALSE;

    for (i = 0; i < sPreviewState.selectedCount; i++)
    {
        if (sPreviewState.selectedSlots[i] == sPreviewState.focusSlot)
        {
            u32 target = (i == 0) ? (u32)(sPreviewState.selectedCount - 1) : (i - 1);
            u8 tmp = sPreviewState.selectedSlots[i];
            sPreviewState.selectedSlots[i] = sPreviewState.selectedSlots[target];
            sPreviewState.selectedSlots[target] = tmp;
            SyncSelectionOrder();
            sPreviewState.dirty = TRUE;
            return TRUE;
        }
    }
    return FALSE;
}

bool32 CustomTeamPreview_BuildSelectedParty(struct Pokemon *outParty, u8 maxOutCount, u8 *outCount, struct CustomBattleRuleResult *outResult)
{
    struct CustomBattleRuleResult localResult;
    u8 count = sPreviewState.selectedCount;
    u32 i;

    if (outCount != NULL)
        *outCount = 0;
    if (outParty == NULL || count == 0 || count > maxOutCount)
    {
        if (outResult != NULL)
        {
            outResult->violation = CUSTOM_RULE_ERR_INVALID_PARTY;
            outResult->slotA = CUSTOM_RULE_SLOT_NONE;
            outResult->slotB = CUSTOM_RULE_SLOT_NONE;
            outResult->dupItem = ITEM_NONE;
            outResult->dupSpecies = SPECIES_NONE;
        }
        return FALSE;
    }

    for (i = 0; i < count; i++)
    {
        u8 srcIdx = sPreviewState.selectedSlots[i];
        outParty[i] = sPreviewState.playerParty[srcIdx];
    }

    if (!CustomBattleRules_ValidateParty(outParty, count, &sPreviewState.rules, &localResult))
    {
        if (outResult != NULL)
            *outResult = localResult;
        return FALSE;
    }

    if (outCount != NULL)
        *outCount = count;
    if (outResult != NULL)
        *outResult = localResult;
    return TRUE;
}

void CustomTeamPreview_Publish(void)
{
#if CUSTOM_MGBA_EXT
    CustomMgbaExt_PublishTeamPreviewFromParties(
        sPreviewState.playerParty,
        sPreviewState.playerCount,
        sPreviewState.opponentParty,
        sPreviewState.opponentCount,
        sPreviewState.selectionOrder,
        sPreviewState.focusSide,
        sPreviewState.focusSlot,
        (enum CustomMgbaDetailTab)sPreviewState.detailTab,
        sPreviewState.pickCount,
        NULL);
#endif
    sPreviewState.dirty = FALSE;
}

bool32 CustomTeamPreview_StepInput(u16 gbaNewKeys, u16 vkeysNow)
{
    u16 newVkeys;
    u8 sideCount;

    if (!sPreviewState.active)
        return FALSE;

    newVkeys = (u16)(vkeysNow & (u16)(~sPreviewState.prevVkeys));
    sPreviewState.prevVkeys = vkeysNow;

    /* Cursor navigation */
    if (gbaNewKeys & (DPAD_LEFT | DPAD_RIGHT))
    {
        if (sPreviewState.opponentCount > 0)
        {
            sPreviewState.focusSide ^= 1;
            sideCount = ClampSideCount(sPreviewState.focusSide);
            if (sPreviewState.focusSlot >= sideCount)
                sPreviewState.focusSlot = (u8)(sideCount - 1);
            sPreviewState.dirty = TRUE;
        }
    }
    if (gbaNewKeys & DPAD_UP)
    {
        sideCount = ClampSideCount(sPreviewState.focusSide);
        sPreviewState.focusSlot = (sPreviewState.focusSlot == 0) ? (u8)(sideCount - 1) : (u8)(sPreviewState.focusSlot - 1);
        sPreviewState.dirty = TRUE;
    }
    else if (gbaNewKeys & DPAD_DOWN)
    {
        sideCount = ClampSideCount(sPreviewState.focusSide);
        sPreviewState.focusSlot = (u8)((sPreviewState.focusSlot + 1) % sideCount);
        sPreviewState.dirty = TRUE;
    }

    /* Detail tab switching via GBA L/R or modified-mGBA virtual [X] */
    if (gbaNewKeys & L_BUTTON)
    {
        if (sPreviewState.detailTab != CUSTOM_MGBA_TAB_MOVES)
        {
            sPreviewState.detailTab = CUSTOM_MGBA_TAB_MOVES;
            sPreviewState.dirty = TRUE;
        }
    }
    else if (gbaNewKeys & R_BUTTON)
    {
        if (sPreviewState.detailTab != CUSTOM_MGBA_TAB_STATS)
        {
            sPreviewState.detailTab = CUSTOM_MGBA_TAB_STATS;
            sPreviewState.dirty = TRUE;
        }
    }
    else if (newVkeys & CUSTOM_MGBA_VKEY_X)
    {
        sPreviewState.detailTab = (sPreviewState.detailTab == CUSTOM_MGBA_TAB_MOVES)
            ? CUSTOM_MGBA_TAB_STATS
            : CUSTOM_MGBA_TAB_MOVES;
        sPreviewState.dirty = TRUE;
    }

    /* Virtual [Y] reorders focused selected slot toward lead */
    if (newVkeys & CUSTOM_MGBA_VKEY_Y)
        CustomTeamPreview_ReorderFocusedPickWithY();

    /* [A] picks or unpicks the focused player slot */
    if (gbaNewKeys & A_BUTTON)
    {
        if (sPreviewState.focusSide == 0)
            CustomTeamPreview_TogglePick(sPreviewState.focusSlot);
    }

    /* [B] pops last pick, or cancels preview when 0 picked */
    if (gbaNewKeys & B_BUTTON)
    {
        if (sPreviewState.selectedCount > 0)
        {
            sPreviewState.selectedCount--;
            sPreviewState.selectedSlots[sPreviewState.selectedCount] = 0;
            SyncSelectionOrder();
            sPreviewState.dirty = TRUE;
        }
        else
        {
            sPreviewState.cancelled = TRUE;
            sPreviewState.active = FALSE;
#if CUSTOM_MGBA_EXT
            CustomMgbaExt_HideOverlay();
#endif
            return FALSE;
        }
    }

    /* [START] confirms once pickCount slots are selected */
    if (gbaNewKeys & START_BUTTON)
    {
        if (sPreviewState.selectedCount == sPreviewState.pickCount)
        {
            if (CustomTeamPreview_BuildSelectedParty(
                    sPreviewState.builtEntryParty,
                    PARTY_SIZE,
                    &sPreviewState.builtEntryCount,
                    &sPreviewState.lastRuleResult))
            {
                sPreviewState.confirmed = TRUE;
                sPreviewState.active = FALSE;
#if CUSTOM_MGBA_EXT
                CustomMgbaExt_HideOverlay();
#endif
                return FALSE;
            }
        }
    }

    if (sPreviewState.dirty)
        CustomTeamPreview_Publish();

    return TRUE;
}

const struct CustomTeamPreviewState *CustomTeamPreview_GetState(void)
{
    return &sPreviewState;
}

/* ---------- Overworld interactive runner & seeded 6v4 demo entry ---------- */

struct DemoMonSpec
{
    enum Species species;
    u8 boxLevel;
    u8 abilityNum;
    enum Item item;
    enum Type teraType;
    enum Move moves[4];
};

static void CreateSpecMon(struct Pokemon *outMon, const struct DemoMonSpec *spec)
{
    u32 i;
    u8 tera = (u8)spec->teraType;
    u8 abNum = spec->abilityNum;

    CreateMon(outMon, spec->species, spec->boxLevel, 31, OTID_STRUCT_PLAYER_ID);
    SetMonData(outMon, MON_DATA_ABILITY_NUM, &abNum);
    SetMonData(outMon, MON_DATA_HELD_ITEM, &spec->item);
    SetMonData(outMon, MON_DATA_TERA_TYPE, &tera);
    for (i = 0; i < MAX_MON_MOVES; i++)
        SetMonMoveSlot(outMon, spec->moves[i], i);
    CalculateMonStats(outMon);
}

static void SeedDemoTeam0AndOpponents(struct Pokemon *outOpponents)
{
    static const struct DemoMonSpec sPlayerSpecs[6] = {
        { SPECIES_KORAIDON, 72, 0, ITEM_CLEAR_AMULET, TYPE_FIRE, { MOVE_COLLISION_COURSE, MOVE_FLARE_BLITZ, MOVE_CLOSE_COMBAT, MOVE_PROTECT } },
        { SPECIES_FLUTTER_MANE, 60, 0, ITEM_FOCUS_SASH, TYPE_FAIRY, { MOVE_MOONBLAST, MOVE_SHADOW_BALL, MOVE_PROTECT, MOVE_NONE } },
        { SPECIES_INCINEROAR, 65, 2, ITEM_SITRUS_BERRY, TYPE_GRASS, { MOVE_FAKE_OUT, MOVE_FLARE_BLITZ, MOVE_PARTING_SHOT, MOVE_PROTECT } },
        { SPECIES_RILLABOOM, 58, 2, ITEM_ASSAULT_VEST, TYPE_FIRE, { MOVE_FAKE_OUT, MOVE_CLOSE_COMBAT, MOVE_PROTECT, MOVE_NONE } },
        { SPECIES_URSHIFU_RAPID_STRIKE, 70, 0, ITEM_CHOICE_SCARF, TYPE_WATER, { MOVE_SURGING_STRIKES, MOVE_CLOSE_COMBAT, MOVE_PROTECT, MOVE_NONE } },
        { SPECIES_AMOONGUSS, 55, 2, ITEM_ROCKY_HELMET, TYPE_WATER, { MOVE_PROTECT, MOVE_NONE, MOVE_NONE, MOVE_NONE } },
    };
    static const struct DemoMonSpec sOpponentSpecs[6] = {
        { SPECIES_ARCEUS_FAIRY, 50, 0, ITEM_PIXIE_PLATE, TYPE_FAIRY, { MOVE_JUDGMENT, MOVE_EXTREME_SPEED, MOVE_PROTECT, MOVE_NONE } },
        { SPECIES_URSHIFU_RAPID_STRIKE, 50, 0, ITEM_CHOICE_BAND, TYPE_WATER, { MOVE_SURGING_STRIKES, MOVE_CLOSE_COMBAT, MOVE_NONE, MOVE_NONE } },
        { SPECIES_URSHIFU_SINGLE_STRIKE, 50, 0, ITEM_FOCUS_SASH, TYPE_DARK, { MOVE_WICKED_BLOW, MOVE_CLOSE_COMBAT, MOVE_NONE, MOVE_NONE } },
        { SPECIES_MIRAIDON, 50, 0, ITEM_CHOICE_SPECS, TYPE_ELECTRIC, { MOVE_PROTECT, MOVE_NONE, MOVE_NONE, MOVE_NONE } },
        { SPECIES_SILVALLY_FAIRY, 50, 0, ITEM_FAIRY_MEMORY, TYPE_NORMAL, { MOVE_PROTECT, MOVE_NONE, MOVE_NONE, MOVE_NONE } },
        { SPECIES_CHIEN_PAO, 50, 0, ITEM_FOCUS_SASH, TYPE_ICE, { MOVE_PROTECT, MOVE_NONE, MOVE_NONE, MOVE_NONE } },
    };
    u32 i;

    if (CustomBattleTeams_GetRegisteredCount(0) < 4)
    {
        CustomBattleTeams_ClearTeam(0);
        for (i = 0; i < 6; i++)
        {
            struct Pokemon mon;
            CreateSpecMon(&mon, &sPlayerSpecs[i]);
            gPokemonStoragePtr->boxes[0][i] = mon.box;
            CustomOwnedItems_GrantItem(sPlayerSpecs[i].item);
            CustomBattleTeams_TryRegister(0, (u8)i, 0, (u8)i);
            CustomBattleTeams_TrySetHeldItemOverride(0, (u8)i, sPlayerSpecs[i].item);
        }
    }

    for (i = 0; i < 6; i++)
        CreateSpecMon(&outOpponents[i], &sOpponentSpecs[i]);
}

static void Task_CustomTeamPreview(u8 taskId)
{
    u16 vkeys = 0;
#if CUSTOM_MGBA_EXT
    vkeys = CustomMgbaExt_ReadVirtualKeys();
#endif
    if (!CustomTeamPreview_StepInput(gMain.newKeys, vkeys))
    {
        if (sPreviewState.confirmed)
        {
            u32 i;
            ZeroPlayerPartyMons();
            for (i = 0; i < sPreviewState.builtEntryCount && i < PARTY_SIZE; i++)
                gParties[B_TRAINER_PLAYER][i] = sPreviewState.builtEntryParty[i];
            gPartiesCount[B_TRAINER_PLAYER] = sPreviewState.builtEntryCount;
            gSpecialVar_Result = TRUE;
            gSpecialVar_0x8004 = sPreviewState.builtEntryCount;
            PlaySE(SE_SELECT);
        }
        else
        {
            gSpecialVar_Result = FALSE;
            gSpecialVar_0x8004 = 0;
            PlaySE(SE_PC_OFF);
        }
        DestroyTask(taskId);
        ScriptContext_Enable();
    }
}

void CustomTeamPreview_ScriptLaunchDemo6v4(struct ScriptContext *ctx)
{
    struct Pokemon opponents[PARTY_SIZE];
    struct CustomBattleRules rules;
    struct CustomBattleRuleResult result;

    memset(&rules, 0, sizeof(rules));
    rules.allowDuplicateHeldItems = FALSE;
    rules.allowDuplicateSpecies = FALSE;
    rules.allowEggs = FALSE;
    rules.minPartySize = 4;
    rules.maxPartySize = PARTY_SIZE;
    rules.normalizeLevel = 50;

    SeedDemoTeam0AndOpponents(opponents);
    if (!CustomTeamPreview_InitFromBattleTeam(0, &rules, opponents, PARTY_SIZE, 4, &result))
    {
        gSpecialVar_Result = FALSE;
        gSpecialVar_0x8004 = 0;
        return;
    }

    CustomTeamPreview_Publish();
    ScriptContext_Stop();
    if (ctx != NULL)
        ctx->waitAfterCallNative = TRUE;
    CreateTask(Task_CustomTeamPreview, 8);
}

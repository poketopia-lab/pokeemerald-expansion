#include "global.h"
#include "battle.h"
#include "battle_main.h"
#include "battle_pyramid.h"
#include "battle_setup.h"
#include "battle_transition.h"
#include "config/battle.h"
#include "event_data.h"
#include "event_object_lock.h"
#include "event_object_movement.h"
#include "field_control_avatar.h"
#include "field_player_avatar.h"
#include "fldeff_misc.h"
#include "follower_npc.h"
#include "m4a.h"
#include "main.h"
#include "mirage_tower.h"
#include "overworld.h"
#include "pokemon.h"
#include "pokemon_storage_system.h"
#include "random.h"
#include "script.h"
#include "sound.h"
#include "task.h"
#include "trainer_hill.h"
#include "wild_encounter_ow.h"
#include "constants/abilities.h"
#include "constants/battle.h"
#include "constants/battle_frontier.h"
#include "constants/flags.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/opponents.h"
#include "constants/pokemon.h"
#include "constants/songs.h"
#include "constants/species.h"
#include "custom/ai_team_select.h"
#if CUSTOM_COLOSSEUM
#include "custom/colosseum.h"
#endif
#include "custom/owned_items.h"
#if CUSTOM_POKEDEX_HD_UI
#include "custom/pokedex_ui.h"
#endif
#include "custom/save_data.h"
#include "custom/team_preview.h"

#define CUSTOM_TRAINER_VARIETY_SLOTS     32u
#define CUSTOM_TRAINER_VARIETY_FLAG_LOST (1u << 0)
#define CUSTOM_TRAINER_VARIETY_FLAG_WON  (1u << 1)
#define CUSTOM_TRAINER_KEY_NONE          0xFFFFu
#define CUSTOM_TRAINER_KEY_FACILITY_BASE 0x8000u

struct CustomTrainerVarietyEntry
{
    u16 trainerKey;
    u8 attempts;
    u8 flags;
};

struct CustomTeamPreviewBattleSession
{
    struct Pokemon savedParty[PARTY_SIZE];
    u8 savedPartyCount;
    u8 originalSlotMap[PARTY_SIZE];      /* Preview player slot -> original hand party slot, or 0xFF */
    u8 enteredOriginalSlots[PARTY_SIZE]; /* Active battle slot -> original hand party slot, or 0xFF */
    u8 enteredCount;
    bool8 active;                        /* TRUE while pre-battle snapshot awaits post-battle restore */
    bool8 pendingBattleLaunch;           /* TRUE while preview task will launch a live battle on confirm */
    bool8 retainBattleChanges;           /* TRUE writes participating deltas back to savedParty on restore */
    bool8 trimOpponentToPickCount;       /* TRUE for scripted 6v4 battles that send top pickCount opponents */
    bool8 isFacility;                    /* TRUE for Battle Frontier facility battles */
    u8 transition;
    u16 song;
    u16 trackedTrainerKey;               /* Trainer ID or 0x8000 | facility for selection variety tracking */
    MainCallback postBattleCallback;
};

static EWRAM_DATA struct CustomTeamPreviewState sPreviewState = {0};
static EWRAM_DATA struct CustomTeamPreviewBattleSession sBattleSession = {0};
static EWRAM_DATA struct CustomTrainerVarietyEntry sTrainerVarietyTable[CUSTOM_TRAINER_VARIETY_SLOTS] = {0};
static EWRAM_DATA u8 sTrainerVarietyNextSlot = 0u;
static EWRAM_DATA u32 sTrainerVarietySeq = 0u;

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

static bool32 IsMonValidNonEgg(const struct Pokemon *mon)
{
    struct Pokemon copy;
    enum Species species;

    // Null pointer cannot represent a valid Pokemon.
    if (mon == NULL)
        return FALSE;

    copy = *mon;
    species = GetMonData(&copy, MON_DATA_SPECIES_OR_EGG);
    if (species == SPECIES_NONE || species == SPECIES_EGG || species >= NUM_SPECIES)
        return FALSE;

    return TRUE;
}

static bool32 IsMonAliveNonEgg(const struct Pokemon *mon)
{
    struct Pokemon copy;

    // Exclude empty slots and Eggs before checking current HP.
    if (!IsMonValidNonEgg(mon))
        return FALSE;

    copy = *mon;
    return (GetMonData(&copy, MON_DATA_HP) > 0);
}

static u8 CollectAlivePlayerParty(struct Pokemon *outMons, u8 *outOrigSlotMap)
{
    u32 i;
    u8 count = 0;

    for (i = 0; i < PARTY_SIZE; i++)
    {
        if (!IsMonAliveNonEgg(&gParties[B_TRAINER_PLAYER][i]))
            continue;
        if (outMons != NULL)
            outMons[count] = gParties[B_TRAINER_PLAYER][i];
        if (outOrigSlotMap != NULL)
            outOrigSlotMap[count] = (u8)i;
        count++;
    }

    return count;
}

static u8 CollectOpponentParty(struct Pokemon *outMons)
{
    u32 i;
    u8 count = 0;

    // Collect valid non-egg mons from Opponent A first.
    for (i = 0; i < PARTY_SIZE && count < PARTY_SIZE; i++)
    {
        if (!IsMonValidNonEgg(&gParties[B_TRAINER_OPPONENT_A][i]))
            continue;
        if (outMons != NULL)
            outMons[count] = gParties[B_TRAINER_OPPONENT_A][i];
        count++;
    }

    // Append Opponent B mons for 2-trainer double battles (ignoring 0xFFFF/TRAINER_NONE sentinel).
    if ((gBattleTypeFlags & BATTLE_TYPE_TWO_OPPONENTS)
        && TRAINER_BATTLE_PARAM.opponentB != TRAINER_NONE
        && TRAINER_BATTLE_PARAM.opponentB != 0xFFFF)
    {
        for (i = 0; i < PARTY_SIZE && count < PARTY_SIZE; i++)
        {
            if (!IsMonValidNonEgg(&gParties[B_TRAINER_OPPONENT_B][i]))
                continue;
            if (outMons != NULL)
                outMons[count] = gParties[B_TRAINER_OPPONENT_B][i];
            count++;
        }
    }

    return count;
}

static void SnapshotCurrentPlayerPartyToSession(void)
{
    u32 i;
    u8 count = 0;

    for (i = 0; i < PARTY_SIZE; i++)
    {
        sBattleSession.savedParty[i] = gParties[B_TRAINER_PLAYER][i];
        if (GetMonData(&sBattleSession.savedParty[i], MON_DATA_SPECIES_OR_EGG) != SPECIES_NONE)
            count = (u8)(i + 1);
    }

    if (gPartiesCount[B_TRAINER_PLAYER] > count && gPartiesCount[B_TRAINER_PLAYER] <= PARTY_SIZE)
        count = gPartiesCount[B_TRAINER_PLAYER];
    sBattleSession.savedPartyCount = count;
}

bool32 CustomTeamPreview_InitFromParties(const struct Pokemon *playerParty, u8 playerCount, const struct Pokemon *opponentParty, u8 opponentCount, u8 pickCount, const struct CustomBattleRules *rules)
{
    u32 i;

    memset(&sPreviewState, 0, sizeof(sPreviewState));
    // Reject empty player input so preview never enters an unselectable state.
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
    sPreviewState.timerFrames = CUSTOM_TEAM_PREVIEW_TIMER_MAX_FRAMES;
    sPreviewState.lastPublishedTenths = (u16)(CUSTOM_TEAM_PREVIEW_TIMER_MAX_FRAMES / 6u);
    sPreviewState.timerEnabled = FALSE;
    sPreviewState.timerPauseAllowed = CustomTeamPreview_IsTimerPauseAllowed() ? TRUE : FALSE;
    sPreviewState.timerPaused = FALSE;
    sPreviewState.allowCancel = TRUE;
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

    // Validate and materialize non-mutating copies from PC Box storage.
    if (!CustomBattleTeams_ValidateAndBuildEntryParty(teamId, &teamRules, materialized, PARTY_SIZE, &builtCount, &localResult))
    {
        if (outEntryResult != NULL)
            *outEntryResult = localResult;
        return FALSE;
    }

    if (outEntryResult != NULL)
        *outEntryResult = localResult;

    // Selection validation enforces exact pickCount on the chosen slice.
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

    // Unselect if already picked, compacting remaining pick order.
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

    // Select if room remains up to pickCount.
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
    // Reject invalid output buffers or pick counts and zero-initialize cost fields.
    if (outParty == NULL || count == 0 || count > maxOutCount)
    {
        if (outResult != NULL)
        {
            memset(outResult, 0, sizeof(*outResult));
            outResult->violation = CUSTOM_RULE_ERR_INVALID_PARTY;
            outResult->slotA = CUSTOM_RULE_SLOT_NONE;
            outResult->slotB = CUSTOM_RULE_SLOT_NONE;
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

static u16 ComputeTimerTenthsRoundedUp(u16 frames)
{
    u16 tenths = (u16)((frames + 5u) / 6u);

    if (tenths > 1200u)
        tenths = 1200u;
    return tenths;
}

/*
 * Records and triggers a sound effect for interactive Team Preview feedback.
 * Kept out of TogglePick() so timeout auto-fill does not stack multiple SE calls.
 * Stops SE1 before starting SE1-bound cues so higher-priority SE_PC_OFF (pri=5)
 * never blocks immediate follow-up SE_SUCCESS / SE_BOO / SE_FAILURE (pri=4).
 */
static void PlayPreviewSe(u16 seId)
{
    sPreviewState.lastSePlayed = seId;
    if (seId != SE_SELECT)
        m4aMPlayStop(&gMPlayInfo_SE1);
    PlaySE(seId);
}

static bool32 TryConfirmSelectedPartyInternal(bool32 playFailureSe)
{
    if (sPreviewState.selectedCount == sPreviewState.pickCount
     && CustomTeamPreview_BuildSelectedParty(
            sPreviewState.builtEntryParty,
            PARTY_SIZE,
            &sPreviewState.builtEntryCount,
            &sPreviewState.lastRuleResult))
    {
#if CUSTOM_MGBA_EXT
        u16 s0 = (sPreviewState.builtEntryCount > 0) ? (sPreviewState.selectedSlots[0] & 7u) : 7u;
        u16 s1 = (sPreviewState.builtEntryCount > 1) ? (sPreviewState.selectedSlots[1] & 7u) : 7u;
        u16 s2 = (sPreviewState.builtEntryCount > 2) ? (sPreviewState.selectedSlots[2] & 7u) : 7u;
        u16 s3 = (sPreviewState.builtEntryCount > 3) ? (sPreviewState.selectedSlots[3] & 7u) : 7u;
        u16 packed = (u16)(s0 | (s1 << 3) | (s2 << 6) | (s3 << 9)
                         | ((sPreviewState.rules.restrictedPolicy & 0xFu) << 12));
        CustomMgbaExt_EmitDiagEvent(CUSTOM_MGBA_DIAG_PREVIEW_CONFIRMED, sPreviewState.builtEntryCount, packed);
#endif
        sPreviewState.timerPaused = FALSE;
        sPreviewState.confirmed = TRUE;
        sPreviewState.active = FALSE;
        // Distinct confirmation cue (SE_SUCCESS on SE1) separates final confirm from per-mon SE_SELECT.
        PlayPreviewSe(SE_SUCCESS);
#if CUSTOM_MGBA_EXT
        CustomMgbaExt_HideOverlay();
#endif
        return TRUE;
    }

#if CUSTOM_MGBA_EXT
    {
        u8 reason = (sPreviewState.selectedCount != sPreviewState.pickCount)
            ? 0xFFu
            : (u8)sPreviewState.lastRuleResult.violation;
        u16 packed = (u16)((sPreviewState.selectedCount & 0xFu)
                         | ((sPreviewState.pickCount & 0xFu) << 4)
                         | ((sPreviewState.rules.restrictedPolicy & 0xFu) << 8));
        CustomMgbaExt_EmitDiagEvent(CUSTOM_MGBA_DIAG_PREVIEW_START_REJECTED, reason, packed);
    }
#endif
    if (playFailureSe)
        PlayPreviewSe(SE_FAILURE);
    return FALSE;
}

static void AutoFillRemainingPicksOnTimeout(void)
{
    u32 i;

    for (i = 0; i < sPreviewState.playerCount && sPreviewState.selectedCount < sPreviewState.pickCount; i++)
    {
        if (sPreviewState.selectionOrder[i] == 0u)
            CustomTeamPreview_TogglePick((u8)i);
    }
}

#if CUSTOM_MGBA_EXT && CUSTOM_POKEDEX_HD_UI
static enum Species SanitizePreviewOpponentPokedexSpecies(enum Species species)
{
    u16 natDex;

    if (species == SPECIES_NONE || species >= NUM_SPECIES)
        return SPECIES_NONE;

    // Conceal Arceus Plate and Silvally Memory forms during Team Preview even when holding nothing.
    natDex = SpeciesToNationalPokedexNum(species);
    if (natDex == NATIONAL_DEX_ARCEUS)
        return SPECIES_ARCEUS_NORMAL;
    if (natDex == NATIONAL_DEX_SILVALLY)
        return SPECIES_SILVALLY_NORMAL;

    return species;
}

static bool32 TryOpenPokedexFromTeamPreview(u16 rawVkeys)
{
    struct CustomPokedexBattleEntry entries[CUSTOM_POKEDEX_MAX_BATTLE_ENTRIES];
    u8 count = 0u;
    u8 initialIdx = 0u;
    u32 i;

    for (i = 0; i < sPreviewState.playerCount && count < CUSTOM_POKEDEX_MAX_BATTLE_ENTRIES; i++)
    {
        struct Pokemon copy = sPreviewState.playerParty[i];
        enum Species sp = (enum Species)GetMonData(&copy, MON_DATA_SPECIES);

        if (sp == SPECIES_NONE || sp >= NUM_SPECIES || GetMonData(&copy, MON_DATA_IS_EGG))
            continue;
        if (sPreviewState.focusSide == 0u && sPreviewState.focusSlot == i)
            initialIdx = count;
        entries[count].species = (u16)sp;
        entries[count].isOpponent = FALSE;
        entries[count].allowForms = TRUE;
        count++;
    }

    for (i = 0; i < sPreviewState.opponentCount && count < CUSTOM_POKEDEX_MAX_BATTLE_ENTRIES; i++)
    {
        struct Pokemon copy = sPreviewState.opponentParty[i];
        enum Species rawSp = (enum Species)GetMonData(&copy, MON_DATA_SPECIES);
        bool32 openSheet = FALSE;
        enum Species sp;
#if CUSTOM_COLOSSEUM
        openSheet = CustomColosseum_IsCurrentRoundOpenSheet();
#endif
        sp = openSheet ? rawSp : SanitizePreviewOpponentPokedexSpecies(rawSp);

        if (sp == SPECIES_NONE || sp >= NUM_SPECIES || GetMonData(&copy, MON_DATA_IS_EGG))
            continue;
        if (sPreviewState.focusSide == 1u && sPreviewState.focusSlot == i)
            initialIdx = count;
        entries[count].species = (u16)sp;
        entries[count].isOpponent = TRUE;
        entries[count].allowForms = openSheet ? TRUE : FALSE;
        count++;
    }

    if (count == 0u)
        return FALSE;

    if (CustomPokedexUi_OpenBattleRestricted(entries, count, initialIdx, rawVkeys))
    {
        PlayPreviewSe(SE_SELECT);
        return TRUE;
    }

    return FALSE;
}
#endif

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
    sPreviewState.lastPublishedTenths = ComputeTimerTenthsRoundedUp(sPreviewState.timerFrames);
    sPreviewState.dirty = FALSE;
}

bool32 CustomTeamPreview_StepTimerFrame(void)
{
    u16 tenths;
    bool32 shouldRefresh = FALSE;

    if (!sPreviewState.active)
        return FALSE;
    if (!sPreviewState.timerEnabled || sPreviewState.timerPaused)
        return TRUE;

    if (sPreviewState.timerFrames > 0u)
        sPreviewState.timerFrames--;

    if (sPreviewState.timerFrames == 0u)
    {
#if CUSTOM_MGBA_EXT && CUSTOM_POKEDEX_HD_UI
        if (CustomPokedexUi_IsOpen())
            CustomPokedexUi_CloseImmediate();
#endif
        AutoFillRemainingPicksOnTimeout();
        if (TryConfirmSelectedPartyInternal(FALSE))
            return FALSE;
        return TRUE;
    }

    tenths = ComputeTimerTenthsRoundedUp(sPreviewState.timerFrames);
    if (sPreviewState.timerFrames <= CUSTOM_TEAM_PREVIEW_TIMER_WARN_FRAMES)
        shouldRefresh = (tenths != sPreviewState.lastPublishedTenths);
    else
        shouldRefresh = ((tenths / 10u) != (sPreviewState.lastPublishedTenths / 10u));

    if (shouldRefresh)
    {
#if CUSTOM_MGBA_EXT && CUSTOM_POKEDEX_HD_UI
        if (!CustomPokedexUi_IsOpen())
#endif
            sPreviewState.dirty = TRUE;
    }

    return TRUE;
}

bool32 CustomTeamPreview_StepInput(u16 gbaNewKeys, u16 vkeysNow)
{
    u16 newVkeys;
    u8 sideCount;
    bool32 pausePressed;

    if (!sPreviewState.active)
        return FALSE;

    // Reset per-frame SE trace so callers/tests inspect only audio triggered by this step.
    sPreviewState.lastSePlayed = 0u;
    newVkeys = (u16)(vkeysNow & (u16)(~sPreviewState.prevVkeys));
    sPreviewState.prevVkeys = vkeysNow;

#if CUSTOM_MGBA_EXT && CUSTOM_POKEDEX_HD_UI
    if (CustomPokedexUi_IsOpen())
    {
        if (!CustomTeamPreview_StepTimerFrame())
            return FALSE;
        if (!CustomPokedexUi_StepInput(gbaNewKeys, vkeysNow))
        {
            sPreviewState.dirty = TRUE;
            CustomTeamPreview_Publish();
        }
        return TRUE;
    }
#endif

    // Pause toggle ([ZL] or simultaneous L+R) hides the preview board while stopping the clock.
    pausePressed = ((newVkeys & CUSTOM_MGBA_VKEY_ZL) != 0u)
        || (((gbaNewKeys & (L_BUTTON | R_BUTTON)) != 0u)
            && ((gMain.heldKeys & (L_BUTTON | R_BUTTON)) == (L_BUTTON | R_BUTTON)));

    if (sPreviewState.timerPaused)
    {
        if (pausePressed || (gbaNewKeys & START_BUTTON))
        {
            sPreviewState.timerPaused = FALSE;
            sPreviewState.dirty = TRUE;
            PlayPreviewSe(SE_SELECT);
            CustomTeamPreview_Publish();
        }
        return TRUE;
    }

    if (sPreviewState.timerEnabled && sPreviewState.timerPauseAllowed && pausePressed)
    {
        sPreviewState.timerPaused = TRUE;
        sPreviewState.dirty = TRUE;
        PlayPreviewSe(SE_SELECT);
        CustomTeamPreview_Publish();
        return TRUE;
    }

    if (!CustomTeamPreview_StepTimerFrame())
        return FALSE;

#if CUSTOM_MGBA_EXT && CUSTOM_POKEDEX_HD_UI
    if ((gbaNewKeys & SELECT_BUTTON)
     || (newVkeys & (CUSTOM_MGBA_VKEY_ZR | CUSTOM_MGBA_VKEY_POKEDEX)))
    {
        if (TryOpenPokedexFromTeamPreview(vkeysNow))
            return TRUE;
    }
#endif

    // Cursor navigation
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

    // Detail tab switching via GBA L/R or modified-mGBA virtual [X]
    if (gbaNewKeys & L_BUTTON)
    {
        if (sPreviewState.detailTab != CUSTOM_MGBA_TAB_MOVES)
        {
            sPreviewState.detailTab = CUSTOM_MGBA_TAB_MOVES;
            sPreviewState.dirty = TRUE;
            PlayPreviewSe(SE_SELECT);
        }
    }
    else if (gbaNewKeys & R_BUTTON)
    {
        if (sPreviewState.detailTab != CUSTOM_MGBA_TAB_STATS)
        {
            sPreviewState.detailTab = CUSTOM_MGBA_TAB_STATS;
            sPreviewState.dirty = TRUE;
            PlayPreviewSe(SE_SELECT);
        }
    }
    else if (newVkeys & CUSTOM_MGBA_VKEY_X)
    {
        sPreviewState.detailTab = (sPreviewState.detailTab == CUSTOM_MGBA_TAB_MOVES)
            ? CUSTOM_MGBA_TAB_STATS
            : CUSTOM_MGBA_TAB_MOVES;
        sPreviewState.dirty = TRUE;
        PlayPreviewSe(SE_SELECT);
    }

    // Virtual [Y] reorders focused selected slot toward lead
    if (newVkeys & CUSTOM_MGBA_VKEY_Y)
    {
        if (CustomTeamPreview_ReorderFocusedPickWithY())
            PlayPreviewSe(SE_SELECT);
    }

    // [A] picks or unpicks the focused player slot with distinct pick/unpick/full feedback
    if (gbaNewKeys & A_BUTTON)
    {
        if (sPreviewState.focusSide == 0)
        {
            u8 prevCount = sPreviewState.selectedCount;
            if (CustomTeamPreview_TogglePick(sPreviewState.focusSlot))
            {
                if (sPreviewState.selectedCount > prevCount)
                    PlayPreviewSe(SE_SELECT);
                else
                    PlayPreviewSe(SE_PC_OFF);
            }
            else
            {
                PlayPreviewSe(SE_BOO);
            }
        }
    }

    // [B] pops last pick, or cancels preview when 0 picked and cancel is allowed
    if (gbaNewKeys & B_BUTTON)
    {
        if (sPreviewState.selectedCount > 0)
        {
            sPreviewState.selectedCount--;
            sPreviewState.selectedSlots[sPreviewState.selectedCount] = 0;
            SyncSelectionOrder();
            sPreviewState.dirty = TRUE;
            PlayPreviewSe(SE_PC_OFF);
        }
        else if (sPreviewState.allowCancel)
        {
            sPreviewState.cancelled = TRUE;
            sPreviewState.active = FALSE;
            PlayPreviewSe(SE_PC_OFF);
#if CUSTOM_MGBA_EXT
            CustomMgbaExt_HideOverlay();
#endif
            return FALSE;
        }
        else
        {
            // Mandatory battle cannot be cancelled; give audible rejection feedback.
            PlayPreviewSe(SE_BOO);
        }
    }

    // [START] confirms once pickCount slots are selected
    if (gbaNewKeys & START_BUTTON)
    {
        if (TryConfirmSelectedPartyInternal(TRUE))
            return FALSE;
    }

    if (sPreviewState.dirty)
        CustomTeamPreview_Publish();

    return TRUE;
}

const struct CustomTeamPreviewState *CustomTeamPreview_GetState(void)
{
    return &sPreviewState;
}

/* ---------- Runtime auto-preview toggle & live battle session ---------- */

bool32 CustomTeamPreview_IsBattleAutoEnabled(void)
{
#if CUSTOM_MGBA_EXT && CUSTOM_BATTLE_TEAM_PREVIEW
    return !CustomSave_GetFlag(CUSTOM_SAVE_FLAG_BATTLE_TEAM_PREVIEW_OFF);
#else
    return FALSE;
#endif
}

void CustomTeamPreview_SetBattleAutoEnabled(bool32 enabled)
{
#if CUSTOM_MGBA_EXT && CUSTOM_BATTLE_TEAM_PREVIEW
    if (enabled)
        CustomSave_ClearFlag(CUSTOM_SAVE_FLAG_BATTLE_TEAM_PREVIEW_OFF);
    else
        CustomSave_SetFlag(CUSTOM_SAVE_FLAG_BATTLE_TEAM_PREVIEW_OFF);
#else
    (void)enabled;
#endif
}

bool32 CustomTeamPreview_ToggleBattleAutoEnabled(void)
{
    bool32 next = !CustomTeamPreview_IsBattleAutoEnabled();
    CustomTeamPreview_SetBattleAutoEnabled(next);
    return next;
}

bool32 CustomTeamPreview_IsTimerEnabled(void)
{
    if (!CustomSave_IsValid())
        return TRUE;

    return CustomSave_GetFlag(CUSTOM_SAVE_FLAG_PREVIEW_TIMER_OFF) ? FALSE : TRUE;
}

void CustomTeamPreview_SetTimerEnabled(bool32 enabled)
{
    if (!CustomSave_IsValid())
        CustomSave_InitDefaults();

    if (enabled)
        CustomSave_ClearFlag(CUSTOM_SAVE_FLAG_PREVIEW_TIMER_OFF);
    else
        CustomSave_SetFlag(CUSTOM_SAVE_FLAG_PREVIEW_TIMER_OFF);
}

bool32 CustomTeamPreview_IsTimerPauseAllowed(void)
{
    if (!CustomSave_IsValid())
        return TRUE;

    return CustomSave_GetFlag(CUSTOM_SAVE_FLAG_PREVIEW_TIMER_NO_PAUSE) ? FALSE : TRUE;
}

void CustomTeamPreview_SetTimerPauseAllowed(bool32 allowed)
{
    if (!CustomSave_IsValid())
        CustomSave_InitDefaults();

    if (allowed)
        CustomSave_ClearFlag(CUSTOM_SAVE_FLAG_PREVIEW_TIMER_NO_PAUSE);
    else
        CustomSave_SetFlag(CUSTOM_SAVE_FLAG_PREVIEW_TIMER_NO_PAUSE);
}

void CustomTeamPreview_GetTimerHudSnapshot(u16 *outTenths, u8 *outFlags)
{
    u16 tenths = ComputeTimerTenthsRoundedUp(sPreviewState.timerFrames);
    u8 flags = 0u;

    if (sPreviewState.timerEnabled)
    {
        flags |= CUSTOM_MGBA_PREVIEW_TIMER_ENABLED;
        if (sPreviewState.timerPaused)
            flags |= CUSTOM_MGBA_PREVIEW_TIMER_PAUSED;
        if (sPreviewState.timerFrames <= CUSTOM_TEAM_PREVIEW_TIMER_WARN_FRAMES)
            flags |= CUSTOM_MGBA_PREVIEW_TIMER_WARN;
        if (sPreviewState.timerPauseAllowed)
            flags |= CUSTOM_MGBA_PREVIEW_TIMER_PAUSE_ALLOWED;
    }

    if (outTenths != NULL)
        *outTenths = tenths;
    if (outFlags != NULL)
        *outFlags = flags;
}

void CustomTeamPreview_SetTimerConfigForTest(bool32 enabled, bool32 pauseAllowed, u16 remainingFrames)
{
    sPreviewState.timerEnabled = enabled ? TRUE : FALSE;
    sPreviewState.timerPauseAllowed = pauseAllowed ? TRUE : FALSE;
    sPreviewState.timerPaused = FALSE;
    sPreviewState.timerFrames = (remainingFrames > CUSTOM_TEAM_PREVIEW_TIMER_MAX_FRAMES)
        ? CUSTOM_TEAM_PREVIEW_TIMER_MAX_FRAMES
        : remainingFrames;
    sPreviewState.lastPublishedTenths = ComputeTimerTenthsRoundedUp(sPreviewState.timerFrames);
}

void CustomTeamPreview_ApplyConfiguredTimer(void)
{
#if !TESTING
    sPreviewState.timerEnabled = CustomTeamPreview_IsTimerEnabled() ? TRUE : FALSE;
#else
    sPreviewState.timerEnabled = FALSE;
#endif
    sPreviewState.timerPauseAllowed = CustomTeamPreview_IsTimerPauseAllowed() ? TRUE : FALSE;
    sPreviewState.timerPaused = FALSE;
    sPreviewState.timerFrames = CUSTOM_TEAM_PREVIEW_TIMER_MAX_FRAMES;
    sPreviewState.lastPublishedTenths = ComputeTimerTenthsRoundedUp(sPreviewState.timerFrames);
}

bool32 CustomTeamPreview_CanInterceptCurrentBattle(bool32 isFacility, bool32 requireHostProbe)
{
#if !CUSTOM_MGBA_EXT || !CUSTOM_BATTLE_TEAM_PREVIEW
    (void)isFacility;
    (void)requireHostProbe;
    return FALSE;
#else
    static const u32 sAlwaysExcludedFlags = BATTLE_TYPE_LINK
        | BATTLE_TYPE_RECORDED
        | BATTLE_TYPE_RECORDED_LINK
        | BATTLE_TYPE_MULTI
        | BATTLE_TYPE_INGAME_PARTNER
        | BATTLE_TYPE_FIRST_BATTLE
        | BATTLE_TYPE_SAFARI
        | BATTLE_TYPE_CATCH_TUTORIAL
        | BATTLE_TYPE_EREADER_TRAINER
        | BATTLE_TYPE_PYRAMID
        | BATTLE_TYPE_TRAINER_HILL
        | BATTLE_TYPE_SECRET_BASE
        | BATTLE_TYPE_GHOST
        | BATTLE_TYPE_POKEDUDE
        | BATTLE_TYPE_RAID
        | BATTLE_TYPE_DOME;

    // Never hijack standard mGBA or hardware where the 720x480 HPT1 overlay is invisible.
    if (requireHostProbe && !CustomMgbaExt_Probe())
        return FALSE;

    // Respect persistent runtime toggle in CustomSaveData.customFlags.
    if (!CustomTeamPreview_IsBattleAutoEnabled())
        return FALSE;

    // Guard against re-entering while a preview or live battle session is already active.
    if (sBattleSession.active || sBattleSession.pendingBattleLaunch)
        return FALSE;

    // Only intercept trainer battles, excluding special/link/multi/tutorial/dome/pyramid modes.
    if (!(gBattleTypeFlags & BATTLE_TYPE_TRAINER))
        return FALSE;
    if (gBattleTypeFlags & sAlwaysExcludedFlags)
        return FALSE;

    if (!isFacility)
    {
        // Standard overworld trainer path excludes Frontier, early rival, Secret Base, Follower, and BXPY/Sky variants.
        if (gBattleTypeFlags & BATTLE_TYPE_FRONTIER)
            return FALSE;
        if (TRAINER_BATTLE_PARAM.earlyRival)
            return FALSE;
        if (TRAINER_BATTLE_PARAM.opponentA == TRAINER_SECRET_BASE)
            return FALSE;
        if (CurrentBattlePyramidLocation() != PYRAMID_LOCATION_NONE || InTrainerHillChallenge())
            return FALSE;
        if (FollowerNPCIsBattlePartner())
            return FALSE;
        if ((B_FLAG_BXPY != 0 && FlagGet(B_FLAG_BXPY))
            || (B_FLAG_SKY_BATTLE != 0 && FlagGet(B_FLAG_SKY_BATTLE)))
            return FALSE;
    }

    // Require at least 1 alive player mon and 1 opponent mon (Doubles with 1 alive mon runs as 1v2).
    if (CollectAlivePlayerParty(NULL, NULL) < 1)
        return FALSE;
    if (CollectOpponentParty(NULL) < 1)
        return FALSE;

    return TRUE;
#endif
}

bool32 CustomTeamPreview_PrepareLiveBattleSession(bool32 isFacility, bool32 retainBattleChanges, bool32 allowCancel)
{
    struct Pokemon playerMons[PARTY_SIZE];
    struct Pokemon opponentMons[PARTY_SIZE];
    struct CustomBattleRules rules;
    u8 origSlotMap[PARTY_SIZE];
    u8 playerCount;
    u8 opponentCount;
    u8 targetPick;
    u8 pickCount;

    memset(&sBattleSession, 0, sizeof(sBattleSession));
    memset(origSlotMap, CUSTOM_TEAM_PREVIEW_TEAM_NONE, sizeof(origSlotMap));

    playerCount = CollectAlivePlayerParty(playerMons, origSlotMap);
    opponentCount = CollectOpponentParty(opponentMons);
    if (playerCount < 1 || opponentCount < 1)
        return FALSE;

    // Singles default to 3 picks, Doubles default to 4 picks (clamped to available alive party).
    targetPick = (gBattleTypeFlags & BATTLE_TYPE_DOUBLE) ? 4 : 3;
    pickCount = (playerCount < targetPick) ? playerCount : targetPick;

    // Live hand-party / already-admitted facility parties must never softlock on story duplicates.
    memset(&rules, 0, sizeof(rules));
    rules.allowDuplicateHeldItems = TRUE;
    rules.allowDuplicateSpecies = TRUE;
    rules.allowEggs = FALSE;
    rules.minPartySize = pickCount;
    rules.maxPartySize = pickCount;
    rules.normalizeLevel = 0;

    if (!CustomTeamPreview_InitFromParties(playerMons, playerCount, opponentMons, opponentCount, pickCount, &rules))
        return FALSE;

    sPreviewState.allowCancel = allowCancel ? TRUE : FALSE;
    CustomTeamPreview_ApplyConfiguredTimer();
    SnapshotCurrentPlayerPartyToSession();
    memcpy(sBattleSession.originalSlotMap, origSlotMap, sizeof(origSlotMap));
    sBattleSession.retainBattleChanges = retainBattleChanges ? TRUE : FALSE;
    sBattleSession.isFacility = isFacility ? TRUE : FALSE;
    sBattleSession.trackedTrainerKey = CUSTOM_TRAINER_KEY_NONE;
    if (!isFacility
     && TRAINER_BATTLE_PARAM.opponentA != TRAINER_NONE
     && TRAINER_BATTLE_PARAM.opponentA != CUSTOM_TRAINER_KEY_NONE)
        sBattleSession.trackedTrainerKey = TRAINER_BATTLE_PARAM.opponentA;
    return TRUE;
}

bool32 CustomTeamPreview_CommitConfirmedPartyForBattle(void)
{
    u32 i;

    // Require confirmed preview output before replacing live gParties[B_TRAINER_PLAYER].
    if (!sPreviewState.confirmed || sPreviewState.builtEntryCount == 0 || sPreviewState.builtEntryCount > PARTY_SIZE)
        return FALSE;

    memset(sBattleSession.enteredOriginalSlots, CUSTOM_TEAM_PREVIEW_TEAM_NONE, sizeof(sBattleSession.enteredOriginalSlots));
    ZeroPlayerPartyMons();
    for (i = 0; i < sPreviewState.builtEntryCount; i++)
    {
        u8 previewIdx = sPreviewState.selectedSlots[i];
        gParties[B_TRAINER_PLAYER][i] = sPreviewState.builtEntryParty[i];
        if (previewIdx < PARTY_SIZE)
            sBattleSession.enteredOriginalSlots[i] = sBattleSession.originalSlotMap[previewIdx];
    }
    gPartiesCount[B_TRAINER_PLAYER] = sPreviewState.builtEntryCount;
    sBattleSession.enteredCount = sPreviewState.builtEntryCount;
    sBattleSession.active = TRUE;
    sBattleSession.pendingBattleLaunch = FALSE;
    return TRUE;
}

static struct CustomTrainerVarietyEntry *FindTrainerVarietyEntry(u16 trainerKey)
{
    u32 i;

    // Ignore unset or sentinel keys.
    if (trainerKey == TRAINER_NONE || trainerKey == CUSTOM_TRAINER_KEY_NONE)
        return NULL;

    for (i = 0; i < CUSTOM_TRAINER_VARIETY_SLOTS; i++)
    {
        if (sTrainerVarietyTable[i].trainerKey == trainerKey)
            return &sTrainerVarietyTable[i];
    }
    return NULL;
}

void CustomTeamPreview_ResolveTrainerSelectionVariety(u16 trainerKey, bool32 checkVanillaFought, u8 *outContext, u32 *outSeed)
{
    const struct CustomTrainerVarietyEntry *entry;
    u8 ctx = CUSTOM_MGBA_AI_SELECT_CTX_FIRST_MEETING;
    u8 attempts = 0u;
    u32 seed;

    // Without a valid trainer key, keep deterministic rank-1 behavior.
    if (trainerKey == TRAINER_NONE || trainerKey == CUSTOM_TRAINER_KEY_NONE)
    {
        if (outContext != NULL)
            *outContext = CUSTOM_MGBA_AI_SELECT_CTX_DETERMINISTIC;
        if (outSeed != NULL)
            *outSeed = 0u;
        return;
    }

    entry = FindTrainerVarietyEntry(trainerKey);
    if (entry != NULL)
    {
        attempts = entry->attempts;
        if ((entry->flags & CUSTOM_TRAINER_VARIETY_FLAG_WON) != 0u)
            ctx = CUSTOM_MGBA_AI_SELECT_CTX_REMATCH_VARIETY;
        else if ((entry->flags & CUSTOM_TRAINER_VARIETY_FLAG_LOST) != 0u || attempts > 0u)
            ctx = CUSTOM_MGBA_AI_SELECT_CTX_LOSS_RETRY;
    }

    // Overworld story trainers already beaten in the save file stay REMATCH_VARIETY across EWRAM resets.
    if (ctx != CUSTOM_MGBA_AI_SELECT_CTX_REMATCH_VARIETY
     && checkVanillaFought
     && trainerKey < TRAINERS_COUNT
     && HasTrainerBeenFought(trainerKey))
    {
        ctx = CUSTOM_MGBA_AI_SELECT_CTX_REMATCH_VARIETY;
    }

    sTrainerVarietySeq++;
    seed = (((u32)Random() << 16) ^ (u32)Random())
         ^ ((u32)trainerKey << 16)
         ^ ((u32)attempts << 8)
         ^ sTrainerVarietySeq;
    if (seed == 0u)
        seed = 1u;

    if (outContext != NULL)
        *outContext = ctx;
    if (outSeed != NULL)
        *outSeed = seed;
}

void CustomTeamPreview_RecordTrainerBattleOutcome(u16 trainerKey, u8 battleOutcome)
{
    struct CustomTrainerVarietyEntry *entry;
    u32 i;

    // Ignore unset or sentinel keys.
    if (trainerKey == TRAINER_NONE || trainerKey == CUSTOM_TRAINER_KEY_NONE)
        return;

    entry = FindTrainerVarietyEntry(trainerKey);
    if (entry == NULL)
    {
        // Prefer an unused slot before rotating the oldest ring entry.
        for (i = 0; i < CUSTOM_TRAINER_VARIETY_SLOTS; i++)
        {
            if (sTrainerVarietyTable[i].trainerKey == TRAINER_NONE)
            {
                entry = &sTrainerVarietyTable[i];
                break;
            }
        }
        if (entry == NULL)
        {
            entry = &sTrainerVarietyTable[sTrainerVarietyNextSlot];
            sTrainerVarietyNextSlot = (u8)((sTrainerVarietyNextSlot + 1u) % CUSTOM_TRAINER_VARIETY_SLOTS);
        }
        entry->trainerKey = trainerKey;
        entry->attempts = 0u;
        entry->flags = 0u;
    }

    if (entry->attempts < 0xFFu)
        entry->attempts++;

    if (battleOutcome == B_OUTCOME_WON)
    {
        entry->flags |= CUSTOM_TRAINER_VARIETY_FLAG_WON;
        entry->flags &= (u8)(~CUSTOM_TRAINER_VARIETY_FLAG_LOST);
    }
    else
    {
        entry->flags |= CUSTOM_TRAINER_VARIETY_FLAG_LOST;
    }
}

void CustomTeamPreview_ResetTrainerVarietyHistory(void)
{
    memset(sTrainerVarietyTable, 0, sizeof(sTrainerVarietyTable));
    sTrainerVarietyNextSlot = 0u;
    sTrainerVarietySeq = 0u;
}

u8 CustomTeamPreview_CommitOpponentSelectionForBattle(void)
{
    u8 selected[PARTY_SIZE];
    u8 oppCount;
    u8 oppPick;
    u8 outCount;
    u8 selCtx = CUSTOM_MGBA_AI_SELECT_CTX_DETERMINISTIC;
    u32 selSeed = 0u;
    u16 trainerKey;
    bool32 checkVanillaFought;
    bool32 isDoubles;
    u32 i;

    // Require an initialized opponent roster and never scramble 2-opponent tag-team arrays.
    oppCount = sPreviewState.opponentCount;
    if (oppCount == 0 || oppCount > PARTY_SIZE || sPreviewState.playerCount == 0)
        return 0;
    if ((gBattleTypeFlags & BATTLE_TYPE_TWO_OPPONENTS) != 0 && !sBattleSession.trimOpponentToPickCount)
        return 0;

    isDoubles = sBattleSession.trimOpponentToPickCount
        ? TRUE
        : ((gBattleTypeFlags & BATTLE_TYPE_DOUBLE) != 0);

    if (sBattleSession.trimOpponentToPickCount)
    {
        // Scripted 6v4 preview battles always select up to preview pickCount (4).
        oppPick = (oppCount < sPreviewState.pickCount) ? oppCount : sPreviewState.pickCount;
    }
    else
    {
        // Standard trainer / facility battles trim opponent teams with >= 4 mons to 3 (Singles) or 4 (Doubles),
        // while keeping 1..3-mon teams intact and optimizing lead + bench order.
        oppPick = CustomAiTeamSelect_ComputeTargetPickCount(oppCount, isDoubles, TRUE);
    }

    trainerKey = sBattleSession.trackedTrainerKey;
    if (trainerKey == CUSTOM_TRAINER_KEY_NONE
     && TRAINER_BATTLE_PARAM.opponentA != TRAINER_NONE
     && TRAINER_BATTLE_PARAM.opponentA != CUSTOM_TRAINER_KEY_NONE)
        trainerKey = TRAINER_BATTLE_PARAM.opponentA;

    checkVanillaFought = (!sBattleSession.isFacility && !sBattleSession.trimOpponentToPickCount);
    CustomTeamPreview_ResolveTrainerSelectionVariety(trainerKey, checkVanillaFought, &selCtx, &selSeed);

    // Select using ONLY the player's pre-selection public roster (never builtEntryParty).
    outCount = CustomAiTeamSelect_ChooseIndicesWithVariety(
        sPreviewState.opponentParty,
        oppCount,
        sPreviewState.playerParty,
        sPreviewState.playerCount,
        isDoubles,
        oppPick,
        0u,
        FALSE,
        selCtx,
        selSeed,
        selected,
        PARTY_SIZE,
        NULL);
    if (outCount == 0)
        return 0;

    // Write selected battle slice without mutating sPreviewState.opponentParty (keeps HPT9 tracker intact).
    ZeroEnemyPartyMons();
    for (i = 0; i < outCount && i < PARTY_SIZE; i++)
        gParties[B_TRAINER_OPPONENT_A][i] = sPreviewState.opponentParty[selected[i]];
    gPartiesCount[B_TRAINER_OPPONENT_A] = outCount;
    CalculateEnemyPartyCount();

    return outCount;
}

void CustomTeamPreview_RestorePartyAfterBattle(void)
{
    u32 i;

    // No-op when no battle session holds a saved pre-battle party snapshot.
    if (!sBattleSession.active)
        return;

    // For standard story trainer battles, preserve participating slots' EXP/EV/HP/evolution changes.
    if (sBattleSession.retainBattleChanges)
    {
        for (i = 0; i < sBattleSession.enteredCount && i < PARTY_SIZE; i++)
        {
            u8 origSlot = sBattleSession.enteredOriginalSlots[i];
            if (origSlot < sBattleSession.savedPartyCount && origSlot < PARTY_SIZE)
                sBattleSession.savedParty[origSlot] = gParties[B_TRAINER_PLAYER][i];
        }
    }

    // Restore every original party slot (including unpicked, fainted, or Egg slots) in original order.
    ZeroPlayerPartyMons();
    for (i = 0; i < sBattleSession.savedPartyCount && i < PARTY_SIZE; i++)
        gParties[B_TRAINER_PLAYER][i] = sBattleSession.savedParty[i];
    gPartiesCount[B_TRAINER_PLAYER] = sBattleSession.savedPartyCount;

    memset(&sBattleSession, 0, sizeof(sBattleSession));
}

bool32 CustomTeamPreview_IsBattleSessionActive(void)
{
    return sBattleSession.active;
}

static void CB2_CustomTeamPreview_EndBattle(void)
{
    MainCallback next = sBattleSession.postBattleCallback;
    u16 trackedKey = sBattleSession.trackedTrainerKey;
    bool8 wasActive = sBattleSession.active;

    if (wasActive && trackedKey != CUSTOM_TRAINER_KEY_NONE)
        CustomTeamPreview_RecordTrainerBattleOutcome(trackedKey, gBattleOutcome);

    sBattleSession.postBattleCallback = NULL;
    CustomTeamPreview_RestorePartyAfterBattle();
    if (next != NULL)
        SetMainCallback2(next);
    else
        SetMainCallback2(CB2_ReturnToFieldContinueScriptPlayMapMusic);
}

static void CB2_CustomTeamPreview_EndScriptedBattle(void)
{
    gSpecialVar_Result = gBattleOutcome;
    SetMainCallback2(CB2_ReturnToFieldContinueScriptPlayMapMusic);
}

#define tStartState      data[0]
#define tStartTransition data[1]

static void Task_CustomTeamPreviewBattleStart(u8 taskId)
{
    s16 *data = gTasks[taskId].data;

    switch (tStartState)
    {
    case 0:
        if (sBattleSession.isFacility || !FldEffPoison_IsActive())
        {
            BattleTransition_StartOnField((u8)tStartTransition);
            if (!sBattleSession.isFacility)
                ClearMirageTowerPulseBlendEffect();
            tStartState++;
        }
        break;
    case 1:
        if (IsBattleTransitionDone() == TRUE)
        {
            if (!sBattleSession.isFacility)
            {
                CleanupOverworldWindowsAndTilemaps();
                RestartWildEncounterImmunitySteps();
                ClearPoisonStepCounter();
                DespawnOWEOnBattleStart();
            }
            gMain.savedCallback = CB2_CustomTeamPreview_EndBattle;
            SetMainCallback2(CB2_InitBattle);
            DestroyTask(taskId);
        }
        break;
    }
}

#undef tStartState
#undef tStartTransition

static void StartConfirmedBattleTransition(void)
{
    u8 startTaskId = CreateTask(Task_CustomTeamPreviewBattleStart, 1);

    gTasks[startTaskId].data[0] = 0;
    gTasks[startTaskId].data[1] = sBattleSession.transition;
    PlayMapChosenOrBattleBGM(sBattleSession.song);
}

/* ---------- Overworld interactive runner & seeded 6v4 demo/battle entries ---------- */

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

    // Seed with fixed 31 IVs so the demo matches the default IV 31 LOCK mode shown in HPT3.
    CreateMonWithIVs(outMon, spec->species, spec->boxLevel, Random32(), OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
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

    // Ignore lingering keys on the launch frame (e.g. A pressed to dismiss trainer intro text).
    if (gTasks[taskId].data[0] != 0)
    {
        gTasks[taskId].data[0] = 0;
        sPreviewState.prevVkeys = vkeys;
        if (sBattleSession.pendingBattleLaunch)
        {
            ScriptContext_Stop();
            LockPlayerFieldControls();
            FreezeObjectEvents();
            StopPlayerAvatar();
        }
        return;
    }

    {
        u16 stepKeys = gMain.newKeys;
#if CUSTOM_MGBA_EXT && CUSTOM_POKEDEX_HD_UI
        if (CustomPokedexUi_IsOpen())
            stepKeys = CustomPokedexUi_FilterLiveKeys(gMain.newKeys, gMain.heldKeys);
#endif
        if (!CustomTeamPreview_StepInput(stepKeys, vkeys))
        {
        if (sBattleSession.pendingBattleLaunch)
        {
            if (sPreviewState.confirmed)
            {
                if (sBattleSession.trimOpponentToPickCount)
                {
                    InitTrainerBattleParameter();
                    TRAINER_BATTLE_PARAM.opponentA = TRAINER_STEVEN;
                    TRAINER_BATTLE_PARAM.opponentB = 0xFFFF;
                    sBattleSession.trackedTrainerKey = TRAINER_STEVEN;
                    gBattleTypeFlags = BATTLE_TYPE_TRAINER | BATTLE_TYPE_DOUBLE;
                    CustomTeamPreview_CommitOpponentSelectionForBattle();
                    sBattleSession.transition = GetTrainerBattleTransition();
                }
                else
                {
                    CustomTeamPreview_CommitOpponentSelectionForBattle();
                }

                // Confirmation SE (SE_SUCCESS) is already played inside CustomTeamPreview_StepInput().
                CustomTeamPreview_CommitConfirmedPartyForBattle();
                DestroyTask(taskId);
                StartConfirmedBattleTransition();
                return;
            }

            // Cancelled before entering a scripted opt-in battle (SE_PC_OFF already played in StepInput).
            memset(&sBattleSession, 0, sizeof(sBattleSession));
            gSpecialVar_Result = 0;
            DestroyTask(taskId);
            ScriptContext_Enable();
            return;
        }

        // Standalone Script 7 demo path (no battle transition; SE already played in StepInput).
        if (sPreviewState.confirmed)
        {
            u32 i;
            ZeroPlayerPartyMons();
            for (i = 0; i < sPreviewState.builtEntryCount && i < PARTY_SIZE; i++)
                gParties[B_TRAINER_PLAYER][i] = sPreviewState.builtEntryParty[i];
            gPartiesCount[B_TRAINER_PLAYER] = sPreviewState.builtEntryCount;
            gSpecialVar_Result = TRUE;
            gSpecialVar_0x8004 = sPreviewState.builtEntryCount;
        }
        else
        {
            gSpecialVar_Result = FALSE;
            gSpecialVar_0x8004 = 0;
        }
        DestroyTask(taskId);
        ScriptContext_Enable();
        }
    }
}

bool32 CustomTeamPreview_TryStartTrainerBattle(u8 transition, u16 song)
{
    u8 taskId;

    if (!CustomTeamPreview_CanInterceptCurrentBattle(FALSE, TRUE))
        return FALSE;

    if (!CustomTeamPreview_PrepareLiveBattleSession(FALSE, TRUE, FALSE))
        return FALSE;

    sBattleSession.transition = transition;
    sBattleSession.song = song;
    sBattleSession.postBattleCallback = gMain.savedCallback;
    sBattleSession.pendingBattleLaunch = TRUE;
    sBattleSession.trimOpponentToPickCount = FALSE;

    CustomTeamPreview_Publish();
    taskId = CreateTask(Task_CustomTeamPreview, 8);
    gTasks[taskId].data[0] = 1;
    return TRUE;
}

bool32 CustomTeamPreview_TryStartFacilityBattle(u8 facility, u8 transition, u16 song, MainCallback postBattleCallback)
{
    u8 taskId;

    // Limit interception to facilities whose player party can be ordered/selected without breaking custom rules.
    switch (facility)
    {
    case FACILITY_BATTLE_TOWER:
    case FACILITY_BATTLE_PALACE:
    case FACILITY_BATTLE_ARENA:
    case FACILITY_BATTLE_FACTORY:
    case FACILITY_BATTLE_PIKE_SINGLE:
        break;
    default:
        return FALSE;
    }

    if (!CustomTeamPreview_CanInterceptCurrentBattle(TRUE, TRUE))
        return FALSE;

    if (!CustomTeamPreview_PrepareLiveBattleSession(TRUE, FALSE, FALSE))
        return FALSE;

    sBattleSession.transition = transition;
    sBattleSession.song = song;
    sBattleSession.trackedTrainerKey = (u16)(CUSTOM_TRAINER_KEY_FACILITY_BASE | facility);
    sBattleSession.postBattleCallback = postBattleCallback;
    sBattleSession.pendingBattleLaunch = TRUE;
    sBattleSession.trimOpponentToPickCount = FALSE;

    CustomTeamPreview_Publish();
    taskId = CreateTask(Task_CustomTeamPreview, 8);
    gTasks[taskId].data[0] = 1;
    return TRUE;
}

void CustomTeamPreview_ScriptLaunchDemo6v4(struct ScriptContext *ctx)
{
    struct Pokemon opponents[PARTY_SIZE];
    struct CustomBattleRules rules;
    struct CustomBattleRuleResult result;
    u8 taskId;

    memset(&rules, 0, sizeof(rules));
    rules.allowDuplicateHeldItems = FALSE;
    rules.allowDuplicateSpecies = FALSE;
    rules.allowEggs = FALSE;
    rules.minPartySize = 4;
    rules.maxPartySize = PARTY_SIZE;
    rules.normalizeLevel = 50;

    u8 teamId = CustomBattleTeams_GetLastViewedTeam();

    SeedDemoTeam0AndOpponents(opponents);
    if (CustomBattleTeams_GetRegisteredCount(teamId) < 4)
        teamId = 0;
    if (!CustomTeamPreview_InitFromBattleTeam(teamId, &rules, opponents, PARTY_SIZE, 4, &result))
    {
        gSpecialVar_Result = FALSE;
        gSpecialVar_0x8004 = 0;
        return;
    }

    sBattleSession.pendingBattleLaunch = FALSE;
    CustomTeamPreview_Publish();
    ScriptContext_Stop();
    if (ctx != NULL)
        ctx->waitAfterCallNative = TRUE;
    taskId = CreateTask(Task_CustomTeamPreview, 8);
    gTasks[taskId].data[0] = 1;
}

void CustomTeamPreview_ScriptLaunchBattle6v4(struct ScriptContext *ctx)
{
    struct Pokemon opponents[PARTY_SIZE];
    struct CustomBattleRules rules;
    struct CustomBattleRuleResult result;
    u8 taskId;

    memset(&rules, 0, sizeof(rules));
    rules.allowDuplicateHeldItems = FALSE;
    rules.allowDuplicateSpecies = FALSE;
    rules.allowEggs = FALSE;
    rules.minPartySize = 4;
    rules.maxPartySize = PARTY_SIZE;
    rules.normalizeLevel = 50;

    u8 teamId = CustomBattleTeams_GetLastViewedTeam();

    SeedDemoTeam0AndOpponents(opponents);
    if (CustomBattleTeams_GetRegisteredCount(teamId) < 4)
        teamId = 0;
    if (!CustomTeamPreview_InitFromBattleTeam(teamId, &rules, opponents, PARTY_SIZE, 4, &result))
    {
        gSpecialVar_Result = 0;
        return;
    }

    memset(&sBattleSession, 0, sizeof(sBattleSession));
    memset(sBattleSession.originalSlotMap, CUSTOM_TEAM_PREVIEW_TEAM_NONE, sizeof(sBattleSession.originalSlotMap));
    SnapshotCurrentPlayerPartyToSession();
    sBattleSession.pendingBattleLaunch = TRUE;
    sBattleSession.retainBattleChanges = FALSE;
    sBattleSession.trimOpponentToPickCount = TRUE;
    sBattleSession.isFacility = FALSE;
    sBattleSession.song = 0;
    sBattleSession.postBattleCallback = CB2_CustomTeamPreview_EndScriptedBattle;

    CustomTeamPreview_Publish();
    ScriptContext_Stop();
    if (ctx != NULL)
        ctx->waitAfterCallNative = TRUE;
    taskId = CreateTask(Task_CustomTeamPreview, 8);
    gTasks[taskId].data[0] = 1;
}

void CustomTeamPreview_ScriptToggleBattleAuto(void)
{
    gSpecialVar_Result = CustomTeamPreview_ToggleBattleAutoEnabled();
}

#ifndef GUARD_CUSTOM_TEAM_PREVIEW_H
#define GUARD_CUSTOM_TEAM_PREVIEW_H

#include "global.h"
#include "pokemon.h"
#include "custom/battle_rules.h"
#include "custom/battle_teams.h"
#include "custom/mgba_ext.h"

#define CUSTOM_TEAM_PREVIEW_TEAM_NONE 0xFFu

/*
 * Interactive Team Preview (6->4 / 6->3) state driving HPT1 packets on modified
 * mGBA and validating/building the confirmed battle entry party via
 * CustomBattleTeams + CustomBattleRules.
 */
struct CustomTeamPreviewState
{
    struct Pokemon playerParty[PARTY_SIZE];
    struct Pokemon opponentParty[PARTY_SIZE];
    struct Pokemon builtEntryParty[PARTY_SIZE];
    struct CustomBattleRules rules;
    struct CustomBattleRuleResult lastRuleResult;
    u8 playerCount;
    u8 opponentCount;
    u8 pickCount;
    u8 selectedSlots[PARTY_SIZE];  /* Ordered player slot indices [0..selectedCount-1] */
    u8 selectedCount;
    u8 selectionOrder[PARTY_SIZE]; /* 0 = unselected, 1..pickCount = pick order */
    u8 builtEntryCount;
    u8 focusSide;                  /* 0 = player, 1 = opponent */
    u8 focusSlot;                  /* 0..5 */
    u8 detailTab;                  /* enum CustomMgbaDetailTab */
    u8 teamId;                     /* 0..5 or CUSTOM_TEAM_PREVIEW_TEAM_NONE */
    u16 prevVkeys;
    bool8 active;
    bool8 confirmed;
    bool8 cancelled;
    bool8 dirty;
};

/*
 * Initializes preview state directly from materialized player/opponent parties.
 */
bool32 CustomTeamPreview_InitFromParties(const struct Pokemon *playerParty, u8 playerCount, const struct Pokemon *opponentParty, u8 opponentCount, u8 pickCount, const struct CustomBattleRules *rules);

/*
 * Materializes and validates battle team teamId via
 * CustomBattleTeams_ValidateAndBuildEntryParty(), then initializes Team Preview.
 *
 * Returns:
 *   TRUE if teamId passes rules and preview state is initialized; FALSE otherwise.
 */
bool32 CustomTeamPreview_InitFromBattleTeam(u8 teamId, const struct CustomBattleRules *rules, const struct Pokemon *opponentParty, u8 opponentCount, u8 pickCount, struct CustomBattleRuleResult *outEntryResult);

/*
 * Toggles selection of playerSlot (adding next order 1..pickCount, or removing
 * and compacting remaining pick order numbers).
 */
bool32 CustomTeamPreview_TogglePick(u8 playerSlot);

/*
 * Handles virtual [Y] reorder action: rotates the focused picked player slot
 * toward the lead (order k -> k-1, wrapping 1 -> selectedCount).
 */
bool32 CustomTeamPreview_ReorderFocusedPickWithY(void);

/*
 * Processes one frame of GBA keys (JOY_NEW mask) and modified-mGBA virtual keys
 * (0x04FFF808 bitmask). Updates cursor, detail tab, picks, reorder, undo/cancel,
 * and START confirmation. Returns TRUE if the preview remains active.
 */
bool32 CustomTeamPreview_StepInput(u16 gbaNewKeys, u16 vkeysNow);

/*
 * Materializes the picked player slots in exact 1..selectedCount order into
 * outParty and validates the resulting entry slice against the stored rules.
 */
bool32 CustomTeamPreview_BuildSelectedParty(struct Pokemon *outParty, u8 maxOutCount, u8 *outCount, struct CustomBattleRuleResult *outResult);

/*
 * Commits the current Team Preview state to the mGBA host as an HPT1 v1 packet.
 */
void CustomTeamPreview_Publish(void);

/*
 * Returns a read-only pointer to the active EWRAM Team Preview state.
 */
const struct CustomTeamPreviewState *CustomTeamPreview_GetState(void);

struct ScriptContext;

/*
 * Overworld script callnative entry point: seeds Box 0 / Battle Team 0 if empty,
 * runs CustomBattleTeams_ValidateAndBuildEntryParty(), opens the interactive
 * 6->4 HPT1 Team Preview task, and resumes script on confirm/cancel with:
 *   VAR_RESULT = TRUE if confirmed, FALSE if cancelled or validation failed
 *   VAR_0x8004 = confirmed entry party size (0 on cancel/failure)
 */
void CustomTeamPreview_ScriptLaunchDemo6v4(struct ScriptContext *ctx);

#endif // GUARD_CUSTOM_TEAM_PREVIEW_H

#ifndef GUARD_CUSTOM_TEAM_PREVIEW_H
#define GUARD_CUSTOM_TEAM_PREVIEW_H

#include "global.h"
#include "main.h"
#include "pokemon.h"
#include "custom/battle_rules.h"
#include "custom/battle_teams.h"
#include "custom/mgba_ext.h"

#define CUSTOM_TEAM_PREVIEW_TEAM_NONE        0xFFu
#define CUSTOM_TEAM_PREVIEW_TIMER_MAX_FRAMES (120u * 60u) /* 2 minutes at 60 fps */
#define CUSTOM_TEAM_PREVIEW_TIMER_WARN_FRAMES (15u * 60u) /* 15 seconds warning threshold */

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
    u16 timerFrames;               /* Remaining Team Preview timer frames [0..7200] */
    u16 lastPublishedTenths;       /* Cached 0.1s value to throttle timer HUD publishes */
    u16 lastSePlayed;              /* Most recent SE_* triggered during StepInput (0 = none) */
    bool8 timerEnabled;            /* TRUE when live 120s Team Preview countdown is active */
    bool8 timerPauseAllowed;       /* TRUE when [ZL]/[L+R] pause with hidden screen is permitted */
    bool8 timerPaused;             /* TRUE while timer is paused and preview board is hidden */
    bool8 allowCancel;             /* TRUE allows B at 0 picks to cancel; FALSE locks mandatory battles */
    bool8 active;
    bool8 confirmed;
    bool8 cancelled;
    bool8 dirty;
};

/*
 * Initializes preview state directly from materialized player/opponent parties.
 *
 * Params:
 *   playerParty   - Non-null array of at least playerCount player Pokemon.
 *   playerCount   - Number of valid player slots in [1, PARTY_SIZE].
 *   opponentParty - Optional array of opponent Pokemon (may be NULL if opponentCount == 0).
 *   opponentCount - Number of valid opponent slots in [0, PARTY_SIZE].
 *   pickCount     - Required pick count (0 defaults to 4; clamped to playerCount).
 *   rules         - Optional validation rules (NULL enforces strict Item/Species/Egg + Lv50).
 * Returns:
 *   TRUE when state is initialized and marked active; FALSE when playerParty is NULL or empty.
 * Postconditions:
 *   allowCancel defaults to TRUE; callers launching mandatory battles should clear it or use
 *   CustomTeamPreview_PrepareLiveBattleSession().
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

/*
 * Runtime toggle controlling automatic Team Preview before qualifying trainer
 * and Battle Frontier facility battles on Poketopia-extended mGBA.
 * Backed by inverted bit CUSTOM_SAVE_FLAG_BATTLE_TEAM_PREVIEW_OFF in
 * CustomSaveData.customFlags (0 = ON default, 1 = OFF) to preserve v4 .sav layout.
 */
bool32 CustomTeamPreview_IsBattleAutoEnabled(void);
void CustomTeamPreview_SetBattleAutoEnabled(bool32 enabled);
bool32 CustomTeamPreview_ToggleBattleAutoEnabled(void);

/*
 * Runtime toggle controlling the 120-second Team Preview countdown clock
 * (backed by inverted bit CUSTOM_SAVE_FLAG_PREVIEW_TIMER_OFF, default ON).
 */
bool32 CustomTeamPreview_IsTimerEnabled(void);
void CustomTeamPreview_SetTimerEnabled(bool32 enabled);

/*
 * Runtime toggle controlling whether pausing the Team Preview timer with a
 * hidden board screen is permitted (backed by inverted bit
 * CUSTOM_SAVE_FLAG_PREVIEW_TIMER_NO_PAUSE, default TRUE).
 */
bool32 CustomTeamPreview_IsTimerPauseAllowed(void);
void CustomTeamPreview_SetTimerPauseAllowed(bool32 allowed);

/*
 * Captures the Team Preview timer HUD snapshot for HPT1 serialization.
 *
 * Params:
 *   outTenths - Receives remaining time in 0.1s [0..1200] rounded up.
 *   outFlags  - Receives CUSTOM_MGBA_PREVIEW_TIMER_* bitmask.
 */
void CustomTeamPreview_GetTimerHudSnapshot(u16 *outTenths, u8 *outFlags);

/*
 * Advances the active Team Preview timer by one frame and auto-completes
 * remaining picks if the 120s budget reaches 0. Returns TRUE while preview stays open.
 */
bool32 CustomTeamPreview_StepTimerFrame(void);

/* Test helpers to exercise Team Preview timer expiry and pause directly. */
void CustomTeamPreview_SetTimerConfigForTest(bool32 enabled, bool32 pauseAllowed, u16 remainingFrames);

/*
 * Applies the persistent Team Preview timer & pause options (SaveBlock3 flags)
 * to the active preview session (disabled automatically under TESTING=1).
 *
 * Preconditions:
 *   CustomTeamPreview_InitFromParties() (or InitFromBattleTeam) has initialized
 *   sPreviewState for the current live battle / Colosseum round.
 * Postconditions:
 *   sPreviewState.timerEnabled, timerPauseAllowed, timerPaused, timerFrames, and
 *   lastPublishedTenths match the configured 120s Team Preview clock settings.
 */
void CustomTeamPreview_ApplyConfiguredTimer(void);

/*
 * Evaluates whether the currently configured gBattleTypeFlags / party state is
 * eligible for automatic pre-battle Team Preview interception.
 *
 * Params:
 *   isFacility       - TRUE for Battle Frontier facility hooks, FALSE for overworld trainers.
 *   requireHostProbe - TRUE in live gameplay so vanilla mGBA/hardware bypass safely;
 *                      FALSE allowed in unit tests that exercise rule/filter behavior.
 * Returns:
 *   TRUE when battle type, runtime toggle, party size (>= 1 alive non-egg mon;
 *   Doubles with 1 alive mon runs as 1v2), and opponent party (>= 1 valid non-egg mon)
 *   all qualify; FALSE otherwise.
 */
bool32 CustomTeamPreview_CanInterceptCurrentBattle(bool32 isFacility, bool32 requireHostProbe);

/*
 * Prepares an interactive live-battle Team Preview session directly from the
 * current gParties[B_TRAINER_PLAYER] and generated enemy party buffers without
 * overwriting gSaveBlock1Ptr->playerParty.
 *
 * Params:
 *   isFacility          - TRUE for facility battles, FALSE for standard trainer battles.
 *   retainBattleChanges - TRUE writes participating slots' EXP/HP/form deltas back into
 *                         their original hand-party indices at battle end; FALSE restores
 *                         the saved pre-battle party verbatim.
 *   allowCancel         - FALSE for mandatory trainer/facility battles, TRUE for opt-in scripts.
 * Returns:
 *   TRUE when preview state and backup session are prepared; FALSE if party/enemy counts
 *   are insufficient.
 */
bool32 CustomTeamPreview_PrepareLiveBattleSession(bool32 isFacility, bool32 retainBattleChanges, bool32 allowCancel);

/*
 * Commits the confirmed Team Preview entry party into gParties[B_TRAINER_PLAYER]
 * while preserving the pre-battle party snapshot in EWRAM for post-battle restore.
 *
 * Preconditions:
 *   sPreviewState.confirmed == TRUE and builtEntryCount in [1, PARTY_SIZE].
 * Returns:
 *   TRUE if gParties[B_TRAINER_PLAYER] was swapped and session marked active; FALSE otherwise.
 */
bool32 CustomTeamPreview_CommitConfirmedPartyForBattle(void);

/*
 * Resolves the AI selection variety context (FIRST_MEETING / LOSS_RETRY /
 * REMATCH_VARIETY) and a non-zero RNG seed for an overworld trainer or facility
 * battle using EWRAM retry history and optional vanilla HasTrainerBeenFought().
 *
 * Params:
 *   trainerKey         - Trainer ID or 0x8000 | facilityId sentinel.
 *   checkVanillaFought - TRUE for story overworld trainers so post-save rematches
 *                        resolve as REMATCH_VARIETY even after EWRAM reset.
 */
void CustomTeamPreview_ResolveTrainerSelectionVariety(u16 trainerKey, bool32 checkVanillaFought, u8 *outContext, u32 *outSeed);

/*
 * Records a completed overworld/facility trainer battle outcome into the EWRAM
 * selection-variety history table (no-op for trainerKey == 0 or 0xFFFF).
 */
void CustomTeamPreview_RecordTrainerBattleOutcome(u16 trainerKey, u8 battleOutcome);

/*
 * Clears the EWRAM trainer selection-variety history table (used by unit tests).
 */
void CustomTeamPreview_ResetTrainerVarietyHistory(void);

/*
 * Applies AI opponent team selection onto gParties[B_TRAINER_OPPONENT_A] for the
 * active Team Preview session using strictly the player's pre-selection public
 * roster (sPreviewState.playerParty), never the player's confirmed pick slice.
 *
 * Rule:
 *   - Skips 2-opponent tag battles (BATTLE_TYPE_TWO_OPPONENTS) so split trainer
 *     arrays stay intact.
 *   - Trims opponent rosters with >= 4 mons down to 3 (Singles) or 4 (Doubles),
 *     while preserving all mons and optimizing lead/bench order for 2..3-mon teams.
 *   - Keeps sPreviewState.opponentParty untouched so HPT9's 6-slot tracker stays intact.
 *
 * Returns:
 *   Final opponent battle party count written to B_TRAINER_OPPONENT_A, or 0 if skipped.
 */
u8 CustomTeamPreview_CommitOpponentSelectionForBattle(void);

/*
 * Restores gParties[B_TRAINER_PLAYER] and gPartiesCount[B_TRAINER_PLAYER] from the
 * EWRAM battle-session backup after a Team Preview battle ends.
 * Safe to call when no session is active (no-op).
 */
void CustomTeamPreview_RestorePartyAfterBattle(void);

/*
 * Returns TRUE while a Team Preview battle session currently holds an active
 * pre-battle party snapshot awaiting post-battle restoration.
 */
bool32 CustomTeamPreview_IsBattleSessionActive(void);

/*
 * Overworld trainer battle hook (called from DoTrainerBattle / BattleSetup_StartTrainerBattle_Debug
 * after opponent parties are generated and gMain.savedCallback is set).
 *
 * Returns:
 *   TRUE if Team Preview intercepted battle startup (caller must NOT start battle transition);
 *   FALSE to fall through to vanilla immediate battle transition.
 */
bool32 CustomTeamPreview_TryStartTrainerBattle(u8 transition, u16 song);

/*
 * Battle Frontier facility hook (called from DoFacilityTrainerBattleInternal after
 * FillFrontierTrainerParty populates enemy slots).
 *
 * Params:
 *   facility           - FACILITY_BATTLE_* identifier.
 *   transition         - Battle transition ID selected for this facility.
 *   song               - Battle BGM ID (0 uses default map/battle BGM).
 *   postBattleCallback - Original facility post-battle callback (HandleFacilityTrainerBattleEnd).
 * Returns:
 *   TRUE if Team Preview intercepted battle startup; FALSE to fall through to vanilla startup.
 */
bool32 CustomTeamPreview_TryStartFacilityBattle(u8 facility, u8 transition, u16 song, MainCallback postBattleCallback);

struct ScriptContext;

/*
 * Overworld script callnative entry point (Script 7): seeds Box 0 / Battle Team 0
 * if empty, opens interactive 6->4 HPT1 Team Preview, and loads confirmed Lv50
 * entry party into gParties[B_TRAINER_PLAYER] for inspection:
 *   VAR_RESULT = TRUE if confirmed, FALSE if cancelled or validation failed
 *   VAR_0x8004 = confirmed entry party size (0 on cancel/failure)
 */
void CustomTeamPreview_ScriptLaunchDemo6v4(struct ScriptContext *ctx);

/*
 * Overworld script callnative entry point (Script 8): seeds Box 0 / Battle Team 0
 * if empty, opens interactive 6->4 HPT1 Team Preview (allowCancel = TRUE), and on
 * START confirmation enters a real 6->4 Doubles battle with the chosen 4 Lv50 mons
 * against 4 opponent battlers, restoring the exact original player party on exit:
 *   VAR_RESULT = 0 if cancelled / invalid, else gBattleOutcome (B_OUTCOME_*)
 */
void CustomTeamPreview_ScriptLaunchBattle6v4(struct ScriptContext *ctx);

/*
 * Script callnative wrapper toggling automatic pre-battle Team Preview and writing
 * the resulting state (TRUE/FALSE) to VAR_RESULT.
 */
void CustomTeamPreview_ScriptToggleBattleAuto(void);

#endif // GUARD_CUSTOM_TEAM_PREVIEW_H

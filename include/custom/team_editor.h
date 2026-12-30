#ifndef GUARD_CUSTOM_TEAM_EDITOR_H
#define GUARD_CUSTOM_TEAM_EDITOR_H

#include "global.h"
#include "custom/mgba_ext.h"

struct ScriptContext;

/*
 * 720x480 HD Battle Team Preset Editor (HPT2) backed directly by
 * CustomBattleTeams (SaveBlock3 v4) and CustomOwnedItems (infinite 1-bit pool).
 *
 * Design notes:
 * - Edits all 6 persistent battle teams x 6 member slots without mutating source
 *   BoxPokemon or SaveBlock1.bag.
 * - Supports registering/replacing members from any PC Box (1..14), reordering
 *   slots via [Y], removing slots via [SELECT], overriding held items per team
 *   via [X] or [START] (clearing override restores the Box mon's item), and live
 *   Species/Item Clause validation highlighting exact offending team slots.
 * - Pure state machine entry points (Init / StepInput / BuildPacket) are exposed
 *   so automated unit tests can exercise every action without running a task loop.
 */

#define CUSTOM_TEAM_EDITOR_MAX_ITEMS 512u
#define CUSTOM_TEAM_EDITOR_SWAP_NONE 0xFFu

/*
 * Initializes the interactive Battle Team Editor state on `initialTeamId`
 * (clamped to [0, CUSTOM_BATTLE_TEAM_COUNT); passing 0xFF uses lastViewedTeam).
 *
 * Preconditions:
 *   gPokemonStoragePtr and gSaveBlock3Ptr are initialized.
 * Postconditions:
 *   Editor starts in CUSTOM_MGBA_EDITOR_PANE_TEAM with clean swap/status state.
 */
void CustomTeamEditor_Init(u8 initialTeamId);

/*
 * Advances the Battle Team Editor state machine by one input step.
 *
 * Params:
 *   newKeys - Newly pressed GBA buttons (gMain.newKeys).
 *   vkeys   - Live modified-mGBA virtual key bitmask (REG_CUSTOM_MGBA_EXT_VKEYS).
 * Returns:
 *   TRUE while the editor remains open; FALSE when the user exits via B from
 *   the top-level Team pane (after dismissing the HPT2 overlay).
 */
bool32 CustomTeamEditor_StepInput(u16 newKeys, u16 vkeys);

/*
 * Serializes the current editor state, active team slots, active PC Box grid,
 * visible item-override candidates, live rule validation result, and focused
 * Pokemon detail into `outPkt` (HPT2 v1, 404 B).
 *
 * Preconditions:
 *   outPkt is non-NULL; CustomTeamEditor_Init() was called.
 */
void CustomTeamEditor_BuildPacket(struct CustomMgbaTeamEditorPacket *outPkt);

/*
 * Rebuilds the HPT2 packet from live state and publishes it to the mGBA host.
 */
void CustomTeamEditor_Publish(void);

/*
 * Starts the interactive 720x480 Battle Team Editor from the Overworld Start
 * Menu (locks field controls while active and restores them upon exit).
 *
 * Returns:
 *   TRUE if the editor task started; FALSE if modified-mGBA HD UI is unavailable.
 */
bool32 CustomTeamEditor_StartFromOverworld(void);

/*
 * Reports whether the embedded HPT3 Status Editor sub-screen is currently active
 * inside the Battle Team Editor session.
 *
 * Returns:
 *   TRUE while inputs are routed to HPT3; FALSE when HPT2 panes have focus.
 */
bool32 CustomTeamEditor_IsEditingStatus(void);

/*
 * Reports whether the embedded HPT4 Move Editor sub-screen (launched directly
 * via [ZR] from HPT2 Team or Box pane) is currently active.
 *
 * Returns:
 *   TRUE while inputs are routed to HPT4; FALSE when HPT2 panes have focus.
 */
bool32 CustomTeamEditor_IsEditingMoves(void);

/*
 * Reports whether the shared HPTM Held-Item Override picker (MODE_TEAM_OVR)
 * currently owns input focus inside HPT2.
 */
bool32 CustomTeamEditor_IsEditingItemOvr(void);

/*
 * Debug script entry point (Debug -> Scripts... -> Team Editor HD):
 * Ensures Box 0 contains sample competitive Pokemon and unlocked battle items
 * when Box 0 is completely empty, then launches the interactive HPT2 editor
 * and waits for exit before resuming script execution.
 */
void CustomTeamEditor_ScriptLaunch(struct ScriptContext *ctx);

/*
 * Lobby NPC script entry point: launches the interactive HPT2 editor against
 * the player's real boxes and teams without injecting sandbox seed Pokemon.
 */
void CustomTeamEditor_ScriptLaunchNoSeed(struct ScriptContext *ctx);

/*
 * Launches HPT2 Battle Team Editor as a child task inside CB2_PoketopiaHome
 * against real boxes/teams (no seed, no overworld locks, notifies
 * CustomHome_OnSubOverlayClosed on exit).
 *
 * Returns:
 *   TRUE when launched; FALSE if host extension is unavailable.
 */
bool32 CustomTeamEditor_StartFromHome(void);

/*
 * Launches HPT2 Battle Team Editor inside CB2_PoketopiaHome opened directly on
 * `initialTeamId` ([0..CUSTOM_BATTLE_TEAM_COUNT-1], or 0xFF for lastViewedTeam).
 *
 * Params:
 *   initialTeamId - Target team slot to display immediately on launch.
 * Returns:
 *   TRUE when launched; FALSE if host extension is unavailable.
 * Preconditions:
 *   CB2_PoketopiaHome is active; gPokemonStoragePtr and gSaveBlock3Ptr are ready.
 * Postconditions:
 *   Task_CustomTeamEditor runs as child task and calls CustomHome_OnSubOverlayClosed on exit.
 */
bool32 CustomTeamEditor_StartFromHomeOnTeam(u8 initialTeamId);

#endif // GUARD_CUSTOM_TEAM_EDITOR_H

#ifndef GUARD_CUSTOM_POKETOPIA_HOME_H
#define GUARD_CUSTOM_POKETOPIA_HOME_H

#include "global.h"
#include "custom/mgba_ext.h"

/*
 * Standalone CB2_PoketopiaHome dashboard (HPTC v1, command 0x000C) and
 * direct New Game / Continue bootstrap for Poketopia-extended mGBA.
 *
 * Architecture & invariants:
 * - Runs completely independent of CB2_Overworld (no map load, no field flicker)
 *   while preserving valid SaveBlock1.location (MAP_POKETOPIA_LOBBY) and
 *   dynamicWarp (MAP_LITTLEROOT_TOWN) so any Flash .sav stays 100% loadable
 *   on stock mGBA or real GBA hardware.
 * - SaveBlock3 stays at 404 B / CUSTOM_SAVE_VERSION = 5u using customFlags bit 20
 *   (CUSTOM_SAVE_FLAG_POKETOPIA_HOME_ACTIVE).
 * - Stock mGBA / real GBA (CustomMgbaExt_Probe() == FALSE) bypasses all Home
 *   Hub boot and menu hooks transparently.
 */

#define CUSTOM_HOME_STARTING_MONEY   12000u
#define CUSTOM_HOME_STARTING_BP      15u
#define CUSTOM_HOME_STARTER_COUNT    6u
#define CUSTOM_HOME_OPENING_WIN_MONEY   3000u
#define CUSTOM_HOME_OPENING_WIN_BP      10u
#define CUSTOM_HOME_OPENING_LOSE_MONEY  1000u
#define CUSTOM_HOME_OPENING_LOSE_BP     5u

/*
 * Deferred runtime action queued by CustomHome_StepInput() for execution by
 * Task_PoketopiaHomeMain().
 */
enum CustomHomePendingAction
{
    CUSTOM_HOME_ACTION_NONE = 0,
    CUSTOM_HOME_ACTION_COLOSSEUM_CUPS,
    CUSTOM_HOME_ACTION_COLOSSEUM_SHOP,
    CUSTOM_HOME_ACTION_COLOSSEUM_RECORDS,
    CUSTOM_HOME_ACTION_SCOUT,
    CUSTOM_HOME_ACTION_TRAINING,
    CUSTOM_HOME_ACTION_TEAMS,
    CUSTOM_HOME_ACTION_BOX_HPTD,
    CUSTOM_HOME_ACTION_PARTY_HPT9,
    CUSTOM_HOME_ACTION_PC_STORAGE,
    CUSTOM_HOME_ACTION_OPTIONS,
    CUSTOM_HOME_ACTION_SAVE,
    CUSTOM_HOME_ACTION_ENTER_FIELD,
    CUSTOM_HOME_ACTION_OPENING_EXHIBITION,
    CUSTOM_HOME_ACTION_QUESTS,
    CUSTOM_HOME_ACTION_POKEDEX,
};

/*
 * Compact EWRAM state driving the HPTC Home Hub dashboard and its sub-overlay
 * return routing.
 */
struct CustomHomeState
{
    bool8 active;
    bool8 subOverlayActive;
    bool8 returningFromStorage;
    bool8 returnToColosseumSetup;
    u8 cursor;         /* enum CustomMgbaHomeTopSlot (0..3); preserved across sub-pages */
    u8 pageMode;       /* enum CustomMgbaHomePageMode (0=TOP, 1=PREP, 2=OTHER) */
    u8 subCursor;      /* Cursor index inside PREP (0..4) or OTHER (0..3) */
    u8 modalKind;      /* enum CustomMgbaHomeModal (0..3) */
    u8 modalCursor;    /* 0 or 1 */
    u8 previewSource;  /* 0 = Party, 1..6 = Battle Team 1..6 */
    bool8 trainingPickActive; /* TRUE when selecting a Pokemon on PREP right-pane 2x3 grid */
    bool8 pendingBatchedAutosave; /* TRUE when Home Hub should flush deferred Auto-Save once */
    u8 trainingPickCursor;    /* Focused slot [0..5] inside the 2x3 preview grid */
    u8 trainingTargetKind;    /* enum CustomMgbaStatusSourceKind resolved on [A] confirm, or 0xFF auto */
    u8 trainingTargetBoxId;   /* Box index when trainingTargetKind == BOX, else 0xFF */
    u8 trainingTargetSlot;    /* Party [0..5] or Box [0..29] target slot */
    u8 statusCode;     /* enum CustomMgbaHomeStatusCode */
    u8 pendingAction;  /* enum CustomHomePendingAction */
    u8 animHintFlags;  /* One-shot visual feedback bits for HPTC host */
    u16 prevVkeys;
    u8 statusUtf8[64];
};

#if CUSTOM_POKETOPIA_HOME && CUSTOM_MGBA_EXT

/*
 * Initializes a brand-new Poketopia save in RAM without entering Birch speech
 * or the truck sequence: runs NewGameInitData(), sets default trainer metadata
 * ("POKE" / MALE), configures PoketopiaLobby + Littleroot dynamicWarp, grants
 * 12,000 yen, 15 BP, ITEM_OMNI_RING, and the 6 Lv50 6V Kanto starter Pokemon
 * (Raichu, Charizard, Venusaur, Blastoise, Snorlax, Lapras), and sets
 * CUSTOM_SAVE_FLAG_POKETOPIA_HOME_ACTIVE.
 *
 * Postconditions:
 *   CalculatePlayerPartyCount() == 6, CustomSave_IsValid() == TRUE,
 *   CustomSave_GetFlag(CUSTOM_SAVE_FLAG_POKETOPIA_HOME_ACTIVE) == TRUE.
 */
void CustomHome_InitNewGameData(void);

/*
 * Main-menu NEW GAME hook: bypasses Birch speech and boots straight into
 * CB2_PoketopiaHome when a Poketopia-extended mGBA host is detected.
 *
 * Returns:
 *   TRUE when Home Hub New Game was started; FALSE on stock mGBA / real GBA
 *   (caller must fall through to vanilla Task_NewGameBirchSpeech_Init).
 */
bool32 CustomHome_TryStartNewGame(void);

/*
 * Main-menu CONTINUE hook: boots straight into CB2_PoketopiaHome without
 * loading the overworld when Poketopia-extended mGBA is active and the save
 * has CUSTOM_SAVE_FLAG_POKETOPIA_HOME_ACTIVE set.
 *
 * Returns:
 *   TRUE when Home Hub Continue was started; FALSE otherwise (caller falls
 *   through to vanilla CB2_ContinueSavedGame).
 */
bool32 CustomHome_TryContinueSavedGame(void);

/*
 * Overworld Start Menu hook ("HOME"): switches cleanly from any non-restricted
 * field map into CB2_PoketopiaHome, setting HOME_ACTIVE and preserving a valid
 * return warp.
 *
 * Returns:
 *   TRUE when transition to CB2_PoketopiaHome was queued; FALSE if host
 *   extension is absent or current map cannot safely exit to Home.
 */
bool32 CustomHome_StartFromOverworld(void);

/*
 * Standalone GBA MainCallback2 initializing and driving the 720x480 Poketopia
 * Home Hub (HPTC) completely independent of CB2_Overworld.
 */
void CB2_PoketopiaHome(void);

/*
 * Standalone return callback invoked by HPT7 Colosseum after a battle finishes
 * when launched from CB2_PoketopiaHome. Restores Home CB2/BGM and reopens HPT7
 * Intermission/Result without touching CB2_Overworld.
 */
void CB2_PoketopiaHome_ResumeColosseum(void);

/*
 * Standalone return callback invoked by HPTA Scout after standard GBA Summary
 * Screen exits when launched from CB2_PoketopiaHome. Restores Home CB2 and
 * reopens HPTA with exact preserved 9 candidates and cursor.
 */
void CB2_PoketopiaHome_ResumeScout(void);

/*
 * Sub-overlay completion hook called by HPT7/HPTA/HPT2/HPT3 child tasks when
 * closing back into CB2_PoketopiaHome. Republishes HPTC immediately with zero
 * fade and re-arms Task_PoketopiaHomeMain.
 */
void CustomHome_OnSubOverlayClosed(void);

/*
 * PC Storage exit hook called at the top of CB2_ExitPokeStorage().
 *
 * Returns:
 *   TRUE after transitioning back to CB2_PoketopiaHome when Storage was opened
 *   from Home Hub; FALSE for normal overworld PC usage.
 */
bool32 CustomHome_TryResumeFromStorage(void);

/*
 * Direct CB2 entry points implemented in src/party_menu.c and
 * src/pokemon_storage_system.c for Home Hub Phase A Organize modal.
 */
void CustomHome_EnterPartyMenuDirect(void);
void CustomHome_EnterPokeStorageDirect(void);

/*
 * Opens HPTD Box Organizer from HPT7 defeat retry inside Home Hub; exiting
 * HPTD returns directly to HPT7 Setup tab so the player can re-enter quickly.
 */
void CustomHome_LaunchBoxForColosseumRetry(void);

/*
 * Opens HPT2 Battle Team Editor on `teamId` from HPT7/HPTJ Party Picker inside
 * Home Hub; exiting HPT2 returns directly to HPT7 Setup tab with refreshed state.
 *
 * Params:
 *   teamId - Zero-based Battle Team slot [0..CUSTOM_BATTLE_TEAM_COUNT-1].
 */
void CustomHome_LaunchTeamEditorForColosseumSetup(u8 teamId);

/*
 * Opens HPT3 Training (Status/Held Item/Move Editor) directly on the requested
 * Party or Box slot from HPT7 Colosseum Setup inside Home Hub; exiting HPT3
 * returns directly to HPT7 Setup with refreshed eligibility.
 *
 * Params:
 *   sourceKind  - CUSTOM_MGBA_STATUS_SOURCE_PARTY or CUSTOM_MGBA_STATUS_SOURCE_BOX
 *                 (0xFF falls back to auto-selected first editable Pokemon).
 *   sourceBoxId - PC Box index when sourceKind == BOX; ignored for PARTY.
 *   sourceSlot  - Party slot [0..5] or Box slot [0..29].
 */
void CustomHome_LaunchTrainingForColosseumSetup(u8 sourceKind, u8 sourceBoxId, u8 sourceSlot);

/*
 * Executes a full 128 KiB GBA Flash save cleanly from any Poketopia overlay.
 *
 * Params:
 *   markPoketopiaHomeActive - TRUE when called from standalone CB2_PoketopiaHome
 *                             (sets POKETOPIA_HOME_ACTIVE and anchors Lobby warp);
 *                             FALSE when called from overworld script context so
 *                             existing overworld coordinates remain untouched.
 * Returns:
 *   TRUE when TrySavingData() returned SAVE_STATUS_OK; FALSE on Flash write error.
 */
bool32 CustomHome_ExecuteSafeSave(bool32 markPoketopiaHomeActive);

/*
 * Executes a full 128 KiB Flash save like CustomHome_ExecuteSafeSave() while
 * also tagging the mGBA host Report indicator as Auto-Save vs Manual Report.
 *
 * Params:
 *   markPoketopiaHomeActive - TRUE when called from standalone Home Hub so reload
 *                             resumes directly in Home Hub; FALSE in overworld.
 *   isAutosave              - TRUE for Auto-Save triggers; FALSE for manual Report.
 * Returns:
 *   TRUE when TrySavingData() returned SAVE_STATUS_OK; FALSE on Flash write error.
 */
bool32 CustomHome_ExecuteSafeSaveKind(bool32 markPoketopiaHomeActive, bool32 isAutosave);

/*
 * Restores standalone Home Hub CB2 and re-opens HPTD on its preserved Box and
 * cursor immediately after a zero-stakes Sparring test battle completes.
 */
void CB2_PoketopiaHome_ResumeBoxSparring(void);

/*
 * Computes current staged Home Hub progression tier (1..3), unlocked item
 * bitmask (bits 0..9), 6-item Clear-Getter mask, next recommended goal ID,
 * and monotonic additive Poketopia Rating + Rank tier (0..6).
 *
 * Preconditions:
 *   SaveBlock3 / SaveBlock1 are initialized; any out pointer may be NULL.
 * Postconditions:
 *   Rating never decreases on battle losses; existing saves with wins/losses/BP
 *   or HOME_ALL_UNLOCKED / SANDBOX_UNLOCK automatically promote cleanly.
 */
u8 CustomHome_ComputeProgression(u16 *outUnlockedMask,
                                 u8 *outGoalMask,
                                 u8 *outNextGoalId,
                                 u16 *outRating,
                                 u8 *outRankTier);

/*
 * Reports whether the Opening Exhibition battle should trigger on this save
 * (TRUE only when ONBOARDING_DONE is clear and the save has no prior Colosseum
 * history or veteran full-menu override).
 */
bool32 CustomHome_ShouldStartOpeningExhibition(void);

/*
 * Marks Opening Exhibition completed/skipped and optionally flashes an
 * opening-reward notification banner on the next HPTC publish.
 */
void CustomHome_NotifyOpeningComplete(bool32 earnedReward, const char *toastUtf8);

/*
 * Pure state-machine API exposed for deterministic unit tests and runtime task.
 */
void CustomHome_Init(void);
bool32 CustomHome_StepInput(u16 newKeys, u16 vkeys);
void CustomHome_BuildPacket(struct CustomMgbaHomePacket *outPkt);
void CustomHome_Publish(void);
/*
 * Transitions the Report Sheet modal from SAVE_WRITING to SAVE_DONE or
 * SAVE_ERROR with corresponding SE/status updates.
 *
 * Params:
 *   saveOk - TRUE when TrySavingData() returned SAVE_STATUS_OK; FALSE on Flash error.
 * Preconditions:
 *   CustomHome_Init() has initialized sHomeState.
 * Postconditions:
 *   sHomeState.modalKind is SAVE_DONE (on TRUE) or SAVE_ERROR (on FALSE) and
 *   sHomeState.modalCursor is reset to 0.
 */
void CustomHome_ApplySaveResult(bool32 saveOk);
const struct CustomHomeState *CustomHome_GetState(void);
u8 CustomHome_ConsumePendingAction(void);

/*
 * Replaces the current player party with the 6 Lv50 6V Kanto starter Pokemon
 * (sKantoStarterSpecs) and updates Pokedex seen/caught flags accordingly.
 *
 * Postconditions:
 *   CalculatePlayerPartyCount() == CUSTOM_HOME_STARTER_COUNT (6); PC Storage is untouched.
 */
void CustomHome_ResetPartyToStarters(void);

/*
 * Removes non-Mail held items from every Pokemon currently in the player party
 * without modifying party species, stats, moves, or PC Storage.
 */
void CustomHome_ClearPartyHeldItems(void);

/*
 * Performs a Poketopia "Soft Reset (Keep Quest)" / NG+ booster reset:
 * - Clears item-pack unlock bits (4..15), ownedItemFlags, non-Key/non-Mail bag items,
 *   and Battle Team heldItemOverrides.
 * - Restores Money to CUSTOM_HOME_STARTING_MONEY, spendable BP to CUSTOM_HOME_STARTING_BP,
 *   ensures ITEM_OMNI_RING is in Key Items, and resets the party to the 6 Kanto starters.
 * - Preserves Quest progress (CustomQuestSaveData), Colosseum cup records, lifetimeBp,
 *   rental/pass unlock bits (0..3), PC Storage Pokemon, Pokedex, and Key Items.
 */
void CustomHome_SoftResetKeepQuest(void);

#else

static inline void CustomHome_InitNewGameData(void) {}
static inline bool32 CustomHome_TryStartNewGame(void) { return FALSE; }
static inline bool32 CustomHome_TryContinueSavedGame(void) { return FALSE; }
static inline bool32 CustomHome_StartFromOverworld(void) { return FALSE; }
static inline void CB2_PoketopiaHome(void) {}
static inline void CB2_PoketopiaHome_ResumeColosseum(void) {}
static inline void CB2_PoketopiaHome_ResumeScout(void) {}
static inline void CustomHome_OnSubOverlayClosed(void) {}
static inline bool32 CustomHome_TryResumeFromStorage(void) { return FALSE; }
static inline void CustomHome_ResetPartyToStarters(void) {}
static inline void CustomHome_ClearPartyHeldItems(void) {}
static inline void CustomHome_SoftResetKeepQuest(void) {}

#endif // CUSTOM_POKETOPIA_HOME && CUSTOM_MGBA_EXT

#endif // GUARD_CUSTOM_POKETOPIA_HOME_H

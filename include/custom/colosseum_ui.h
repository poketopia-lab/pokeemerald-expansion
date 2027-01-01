#ifndef GUARD_CUSTOM_COLOSSEUM_UI_H
#define GUARD_CUSTOM_COLOSSEUM_UI_H

#include "global.h"
#include "custom/colosseum.h"
#include "custom/mgba_ext.h"

struct ScriptContext;

#define CUSTOM_COLOSSEUM_SETUP_ROW_FORMAT   0u
#define CUSTOM_COLOSSEUM_SETUP_ROW_RANK     1u
#define CUSTOM_COLOSSEUM_SETUP_ROW_SHEET    2u
#define CUSTOM_COLOSSEUM_SETUP_ROW_MATCH    3u
#define CUSTOM_COLOSSEUM_SETUP_ROW_PARTY    4u
#define CUSTOM_COLOSSEUM_SETUP_ROW_CAULDRON 5u
#define CUSTOM_COLOSSEUM_SETUP_ROW_START    6u
#define CUSTOM_COLOSSEUM_SETUP_ROW_COUNT    7u

/*
 * Interactive EWRAM state driving the 720x480 HD Poketopia Colosseum UI (HPT7)
 * across Lobby (Cups / Setup / BP Shop / Records), 7-battle Intermission,
 * HPT1 Team Preview handoff, real battle execution, and Cup Result screens.
 */
/*
 * Deferred jump action requested by HPT7 Result retry bar for Home Hub runner.
 */
enum CustomColosseumUiExitAction
{
    CUSTOM_COLOSSEUM_EXIT_NORMAL = 0,
    CUSTOM_COLOSSEUM_EXIT_TO_BOX_RETRY,
    CUSTOM_COLOSSEUM_EXIT_TO_BOX_SETUP,
    CUSTOM_COLOSSEUM_EXIT_TO_TEAM_EDITOR,
    CUSTOM_COLOSSEUM_EXIT_TO_TRAINING,
};

struct CustomColosseumUiState
{
    bool8 active;
    bool8 fromHomeHub;
    bool8 dirty;
    bool8 pendingBattlePreview;
    bool8 pendingDirectBattle;
    bool8 inTeamPreview;
    bool8 inPartyPicker;
    bool8 inItemShop;
    bool8 inSummaryInspect;
    bool8 summaryReturnToPicker;
    bool8 standaloneTabMode; /* TRUE when opened directly on BP Shop or Records (no L/R, [B] exits) */
    bool8 shopReturnToPicker;/* TRUE when BP Shop opened from HPTJ [Y] (no L/R, [B] returns to HPTJ) */
    bool8 faqOpen;
    bool8 faqFirstTime;
    bool8 retireConfirm;
    bool8 hadMasterBeforeRun;
    bool8 hadCastleBeforeRun;
    bool8 hadStarviewBeforeRun;
    bool8 hadReverseBeforeRun;
    bool8 hadSurvivalBeforeRun;
    bool8 hadNeonBeforeRun;
    bool8 hadPrismBeforeRun;
    bool8 lastRunClawedBackCauldron;
    u8 screenMode;           /* enum CustomMgbaColosseumMode */
    u8 activeTab;            /* enum CustomMgbaColosseumTab */
    u8 shopReturnTab;        /* HPT7 Lobby tab restored behind HPTJ after JUMP_SHOP */
    u8 selectedCup;          /* enum CustomColosseumId (0..8) */
    u8 selectedFormat;       /* enum CustomColosseumFormat (0..1) */
    u8 selectedRank;         /* enum CustomColosseumRank (0..1) */
    u8 selectedSheetMode;    /* enum CustomColosseumSheetMode (0=Open, 1=Closed, 2=Hybrid) */
    u8 selectedMatchFormat;  /* enum CustomColosseumMatchFormat (0=BO1, 1=LeaderBO3, 2=FullBO3) */
    u8 recordFilterCombo;    /* 0..8 = specific (sheet*3+match), 0xFF = All */
    u8 entrySource;          /* enum CustomColosseumEntrySource (0..2) */
    u8 entryIndex;           /* BattleTeam [0..5] or Rental [0..7] */
    u8 ownEntrySource;       /* Remembered Party/BT source across Factory switches */
    u8 ownEntryIndex;        /* Remembered BT index [0..5] across Factory switches */
    u8 rentalEntryIndex;     /* Remembered Factory Rental index [0..7] */
    bool8 autoSwitchedToFactoryRental; /* TRUE when Factory auto-forced Rental over own Party/BT */
    bool8 intensityConfirmed;          /* TRUE after player acknowledged opponent rank band on Setup */
    bool8 cauldronSpilled;             /* TRUE after defeat spilled Cauldron down 2 steps (-50%) */
    u8 cauldronSpilledFrom;            /* Pre-defeat step [0..14], or CUSTOM_COLOSSEUM_CAULDRON_NONE */
    u8 cauldronLevel;        /* Fiend's Cauldron 25% intensity step [0..14] (0%..350%) */
    u8 setupCursor;          /* 0..4 */
    u8 shopCursor;           /* 0..8 */
    u8 intermissionSubMode;  /* enum CustomMgbaColosseumIntermissionSubMode (0..3) */
    u8 intermissionSubCursor;/* Supply [0..2] or Neon Trade slot [0..5] */
    u8 tradeOppPickedSlot;   /* Selected opponent slot [0..5], or 0xFF */
    u8 previewSlotMap[PARTY_SIZE]; /* Alive-only Team Preview slot -> playerRoster slot */
    u8 specialBattleKind;    /* enum CustomMgbaColosseumSpecialKind */
    u8 resultActionCursor;   /* Selected action [0..3] on Defeat / Opening Result */
    u8 resultActionCount;    /* 0=standard OK, 2=Opening loss, 4=Cup defeat retry */
    u8 resultFlags;          /* CUSTOM_MGBA_COLOSSEUM_RESFLAG_* */
    u8 exitAction;           /* enum CustomColosseumUiExitAction */
    u8 exitTeamId;           /* Target Battle Team ID when EXIT_TO_TEAM_EDITOR */
    u8 exitTrainingKind;     /* Target sourceKind (PARTY/BOX/0xFF) when EXIT_TO_TRAINING */
    u8 exitTrainingBoxId;    /* Target boxId when EXIT_TO_TRAINING */
    u8 exitTrainingSlot;     /* Target slot when EXIT_TO_TRAINING */
    u8 lobbyModalKind;       /* enum CustomMgbaColosseumLobbyModal */
    u8 lobbyModalCursor;     /* Active modal choice [0..2] */
    bool8 pendingPreStartSave;     /* TRUE while deferred Flash save before cup start is armed */
    bool8 pendingPostRunAutosave;  /* TRUE while deferred post-run Flash autosave is armed */
    bool8 btHasItemOverride;       /* TRUE when offending Battle Team slot uses a per-team item override */
    u8 lobbySlotNgMask[PARTY_SIZE];   /* Multi-slot CUSTOM_SLOT_NG_* bitmask */
    u8 lobbySlotDupGroup[PARTY_SIZE]; /* Multi-slot packed dup groups (lo4=item, hi4=species) */
    u8 lobbyPartyNgMask;              /* CUSTOM_PARTY_NG_* bitmask */
    u8 lobbyNgIssueCount;             /* Distinct NG issue count */
    u8 firstOffendingSlot;            /* Lowest offending slot index [0..5], or 0xFF */
    u8 restrictedCount;               /* Restricted Legendary count in preview party */
    u8 restrictedCap;                 /* Restricted cap (0, 2, or 0xFF=unlimited) */
    u16 lobbyOffendingMove;           /* First disallowed bonus move ID, or MOVE_NONE */
    u8 previewRawSlotMap[PARTY_SIZE]; /* Compact previewTeam index -> raw party/BT slot index */
    u8 newlyUnlockedMask;    /* CUSTOM_MGBA_COLOSSEUM_NEW_* */
    u8 entryValid;           /* 1 = current entry passes cup rules */
    u8 entryViolation;       /* enum CustomBattleRuleViolation or 0xFF */
    u8 previewCount;         /* Valid entries in previewTeam[0..5] */
    u8 oppPreviewCount;      /* Valid entries in oppPreview[0..5] */
    u8 opponentIsLeader;     /* 1 = current/next opponent is Colosseum Leader */
    u16 bonusMoneyAwarded;   /* Opening win (+3000) / participation (+1000) yen */
    u16 bonusBpAwarded;      /* Opening win (+10) / participation (+5) BP */
    u16 prevVkeys;
    struct CustomMgbaColosseumMonSlot previewTeam[6];
    struct CustomMgbaColosseumMonSlot oppPreview[6];
    u8 opponentNameUtf8[20];
    u8 opponentThemeUtf8[64];
    u8 teamLabelUtf8[48];
    u8 statusUtf8[92];
};

#if CUSTOM_MGBA_EXT && CUSTOM_COLOSSEUM

/*
 * Initializes the Colosseum HD UI state in Lobby mode from persistent SaveBlock3
 * preferences and evaluates initial team preview and eligibility.
 *
 * Postconditions:
 *   sUiState.active == TRUE, screenMode == CUSTOM_MGBA_COLOSSEUM_MODE_LOBBY.
 */
void CustomColosseumUi_Init(void);

/*
 * Processes one frame of GBA keys (JOY_NEW mask) and modified-mGBA virtual keys
 * (0x04FFF808 bitmask). Updates tabs, setup options, BP Exchange purchases,
 * 7-battle challenge startup, Intermission battle launch/retire, and Result exit.
 *
 * Params:
 *   gbaNewKeys - Newly pressed GBA key bitmask (gMain.newKeys).
 *   vkeysNow   - Live virtual button bitmask from REG_CUSTOM_MGBA_EXT_VKEYS.
 * Returns:
 *   TRUE while the Colosseum UI remains open; FALSE when dismissed via B on Lobby
 *   (after sending CUSTOM_MGBA_CMD_HIDE).
 */
bool32 CustomColosseumUi_StepInput(u16 gbaNewKeys, u16 vkeysNow);

/*
 * Serializes current Colosseum UI, SaveBlock3 progression, live preview roster,
 * and active run progress into a 464-byte HPT7 v1 packet.
 *
 * Params:
 *   outPkt - Destination packet buffer (no-op if NULL).
 */
void CustomColosseumUi_BuildPacket(struct CustomMgbaColosseumPacket *outPkt);

/*
 * Builds and commits the current HPT7 v1 packet to the modified mGBA host.
 */
void CustomColosseumUi_Publish(void);

/*
 * Launches HPT1 Team Preview when sUiState.pendingBattlePreview is TRUE
 * (invoked by Task_CustomColosseumUi and automated UI integration tests).
 *
 * Preconditions:
 *   An active Colosseum run is in Intermission and pendingBattlePreview was set.
 * Postconditions:
 *   Clears pendingBattlePreview; on success sets inTeamPreview == TRUE and
 *   publishes HPT1. On failure leaves inTeamPreview == FALSE and republishes HPT7.
 * Returns:
 *   TRUE when Team Preview started; FALSE if no preview was pending or init failed.
 */
bool32 CustomColosseumUi_BeginPendingTeamPreview(void);

/*
 * Records a completed battle outcome (B_OUTCOME_WON vs defeat/forfeit) into
 * CustomColosseum_RecordBattleOutcome() and transitions the UI cleanly to either
 * the next round's Intermission screen or the Cup Result screen with newly
 * unlocked milestone flags computed.
 *
 * Params:
 *   battleOutcome - gBattleOutcome value from the concluded GBA battle.
 */
void CustomColosseumUi_OnBattleFinished(u8 battleOutcome);

/*
 * Returns a read-only pointer to the EWRAM Colosseum UI state for inspection
 * and automated unit testing.
 */
const struct CustomColosseumUiState *CustomColosseumUi_GetState(void);

/*
 * Initializes the Colosseum UI on a specific Lobby tab (0=Cups, 1=Setup,
 * 2=BP Shop, 3=Records). Out-of-range tab indices fall back to Cups (0).
 * Direct launches on BP Shop (2) or Records (3) enable standaloneTabMode so
 * [L]/[R] tab switching is disabled and [B] exits directly to the caller.
 *
 * Params:
 *   initialTab - Target CUSTOM_MGBA_COLOSSEUM_TAB_* index.
 */
void CustomColosseumUi_InitOnTab(u8 initialTab);

/*
 * Overworld script callnative entry point (Debug Script 13 and lobby NPC):
 * probes modified mGBA, opens HPT7 Colosseum UI on Tab 0 (Cups), drives
 * interactive HPT1 Team Preview + real 7-battle Colosseum loop with verbatim
 * party backup/restore, and resumes the calling script on Lobby exit.
 *
 * Sets VAR_RESULT = TRUE when opened on Poketopia mGBA; FALSE on stock mGBA / GBA.
 */
void CustomColosseumUi_ScriptLaunch(struct ScriptContext *ctx);

/*
 * Lobby counter callnative entry point: opens HPT7 Colosseum UI directly on
 * the tab specified in VAR_0x8004 (0=Cups, 1=Setup, 2=BP Shop, 3=Records).
 *
 * Sets VAR_RESULT = TRUE when opened on Poketopia mGBA; FALSE on stock mGBA / GBA.
 */
void CustomColosseumUi_ScriptLaunchTab(struct ScriptContext *ctx);

/*
 * Launches HPT7 Colosseum UI on initialTab as a child task inside
 * CB2_PoketopiaHome (no overworld locks, direct battle fade, direct return
 * via CB2_PoketopiaHome_ResumeColosseum / CustomHome_OnSubOverlayClosed).
 *
 * Params:
 *   initialTab - Target CUSTOM_MGBA_COLOSSEUM_TAB_* index (0=Cups, 2=Shop, 3=Records).
 */
void CustomColosseumUi_StartFromHome(u8 initialTab);

/*
 * Initializes the HPT7 UI in Opening Exhibition intro state (unit-testable).
 * Pressing A launches the 3v3 beginner battle directly; START or X skips
 * cleanly to Home Hub with ONBOARDING_DONE set.
 */
bool32 CustomColosseumUi_InitOpeningExhibition(bool32 fromHomeHub);

/*
 * Launches HPT7 in Opening Exhibition intro state inside CB2_PoketopiaHome.
 */
void CustomColosseumUi_StartOpeningFromHome(void);

/*
 * Launches a 1-battle zero-stakes Sparring test match directly from HPTD
 * (skipping Team Preview) and returns cleanly to HPTD upon battle completion.
 *
 * Returns:
 *   TRUE when battle transition was started; FALSE if party lacks enough mons.
 */
bool32 CustomColosseumUi_StartSparringFromBox(enum CustomColosseumFormat format, bool32 fromHomeHub);

/*
 * Resumes HPT7 Intermission/Result inside CB2_PoketopiaHome immediately after
 * a Colosseum battle returns via CB2_PoketopiaHome_ResumeColosseum().
 */
void CustomColosseumUi_ResumeInHome(void);

/*
 * Reports whether a pre-entry Flash save (manual or autosave) is waiting for
 * Task_CustomColosseumUi (or a unit test harness) to execute and report back.
 */
bool32 CustomColosseumUi_HasPendingPreStartSave(void);

/*
 * Completes a pending pre-entry Flash save requested from Lobby Setup/Cups.
 *
 * Params:
 *   saveOk - TRUE when TrySavingData() returned SAVE_STATUS_OK; FALSE on Flash error.
 * Postconditions:
 *   - Autosave ON + saveOk TRUE: clears modal and immediately starts the 7-battle run.
 *   - Autosave OFF + saveOk TRUE: enters MODAL_SAVE_DONE so [A] starts the run.
 *   - saveOk FALSE: enters MODAL_SAVE_ERROR with Proceed / Back choices.
 */
void CustomColosseumUi_ApplyPreStartSaveResult(bool32 saveOk);

/*
 * Reports whether a post-run Result autosave is pending execution.
 */
bool32 CustomColosseumUi_HasPendingPostRunAutosave(void);

/*
 * Completes a pending post-run Result autosave and updates HPT7 resultFlags
 * (RESFLAG_AUTOSAVED on TRUE, RESFLAG_AUTOSAVE_ERR on FALSE).
 */
void CustomColosseumUi_ApplyPostRunSaveResult(bool32 saveOk);

#endif // CUSTOM_MGBA_EXT && CUSTOM_COLOSSEUM

#endif // GUARD_CUSTOM_COLOSSEUM_UI_H

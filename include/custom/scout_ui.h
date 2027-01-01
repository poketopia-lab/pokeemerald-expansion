#ifndef GUARD_CUSTOM_SCOUT_UI_H
#define GUARD_CUSTOM_SCOUT_UI_H

#include "global.h"
#include "custom/mgba_ext.h"

struct ScriptContext;

/*
 * 720x480 HD Poketopia Scout UI (HPTA v1, command 0x000A) ROM state machine.
 *
 * Design contract:
 * - Delegates all economy checks, tier unlock checks, 9-candidate gacha draws,
 *   Direct Scout catalog purchases, and Party/PC grants strictly to
 *   include/custom/scout.h and include/custom/economy.h.
 * - Supports Gacha (SETUP -> PICK9 3x3 -> CONFIRM -> RESULT, with [X]/[SELECT]
 *   opening Pokemon Summary Screen, [START]/POKEDEX opening inline HPTK HD
 *   Pokedex while preserving the 9 candidates and cursor, and [B] opening a
 *   safe-default EXIT_CONFIRM no-refund dialog) and Direct Scout (L/R tab
 *   switch, [X]/[START]/POKEDEX inline HPTK Pokedex, [SELECT] rank filter,
 *   [Y] sort cycling, [ZL/ZR] 5-page jump, locked-tier rejection, CONFIRM -> RESULT).
 * - Safely bypasses on stock mGBA / real GBA hardware when CustomMgbaExt_Probe()
 *   returns FALSE (sets gSpecialVar_Result = FALSE so callers show fallback text).
 */

struct CustomScoutUiState
{
    bool8 active;
    bool8 fromHomeHub;
    bool8 pendingSummary;
    bool8 viewingPokedex;
    bool8 pendingAutosave;
    u8 mode;           /* enum CustomMgbaScoutMode */
    u8 phase;          /* enum CustomMgbaScoutPhase */
    u8 selectedTier;   /* 0..3 */
    u8 gachaCursor;    /* 0..8 */
    u8 confirmCursor;  /* 0 = NO, 1 = YES */
    u8 directSortMode;   /* enum CustomMgbaScoutDirectSort */
    u8 directRankFilter; /* 0 = ALL, 1..9 = CUSTOM_SPECIES_TIER_F..EX + 1 */
    u16 directCursor;  /* 0..directTotal-1 */
    u16 directScroll;  /* first visible row index */
    u16 resultSpecies;
    u8 resultRarity;
    u8 resultDest;     /* enum CustomScoutGrantDest */
    u8 resultBoxId;
    u8 resultBoxPos;
    u8 statusCode;         /* enum CustomScoutResult */
    u8 directFilterPacked; /* bits 0..1 ownedFilter, bit 2 [Y] modal open, bits 3..5 cursor, bits 6..7 evoFilter */
    u16 prevVkeys;
    u8 statusUtf8[64];
};

/*
 * Initializes the HPTA Scout UI state machine to Gacha SETUP on the player's
 * highest currently unlocked tier, rebuilding the Direct Scout sort order table.
 */
void CustomScoutUi_Init(void);

/*
 * Advances the HPTA Scout UI state machine by one input step.
 *
 * Params:
 *   newKeys - Newly pressed (or D-Pad repeated) GBA buttons.
 *   vkeys   - Live modified-mGBA virtual button bitmask (REG_CUSTOM_MGBA_EXT_VKEYS).
 * Returns:
 *   TRUE while the Scout UI remains open (including when pendingSummary is set);
 *   FALSE when the player exits cleanly (after sending CUSTOM_MGBA_CMD_HIDE).
 */
bool32 CustomScoutUi_StepInput(u16 newKeys, u16 vkeys);

/*
 * Serializes live Scout UI, economy balances, Gacha 9-card grid, and Direct
 * Scout page slice into a 464-byte HPTA packet.
 *
 * Params:
 *   outPkt - Destination packet buffer (no-op if NULL).
 */
void CustomScoutUi_BuildPacket(struct CustomMgbaScoutPacket *outPkt);

/*
 * Rebuilds the HPTA packet from live state and publishes it via EWRAM doorbell.
 */
void CustomScoutUi_Publish(void);

/*
 * Returns a read-only pointer to the EWRAM Scout UI state (for unit tests).
 */
const struct CustomScoutUiState *CustomScoutUi_GetState(void);

/*
 * Clears pendingSummary after the runtime Task handles the Summary Screen
 * transition (exposed for unit tests inspecting Summary round-trip state).
 */
void CustomScoutUi_AckPendingSummary(void);

/*
 * Reports whether a Scout completion Auto-Save is pending execution.
 */
bool32 CustomScoutUi_HasPendingAutosave(void);

/*
 * Completes a pending Scout Auto-Save and updates the Result toast message.
 *
 * Params:
 *   saveOk - TRUE when TrySavingData() succeeded; FALSE on Flash error.
 */
void CustomScoutUi_ApplyAutosaveResult(bool32 saveOk);

/*
 * Script callnative entry point used by PoketopiaLobby Scout Reception NPC and
 * Debug Script 15 (Scout HD).
 *
 * Behavior:
 *   - On stock mGBA / real GBA (CustomMgbaExt_Probe() == FALSE), sets
 *     gSpecialVar_Result = FALSE and returns immediately without side effects.
 *   - On Poketopia-extended mGBA, locks field controls, publishes HPTA, sets
 *     gSpecialVar_Result = TRUE, and resumes script execution on clean exit.
 */
void CustomScoutUi_ScriptLaunch(struct ScriptContext *ctx);

/*
 * Launches HPTA Scout UI as a child task inside CB2_PoketopiaHome (no
 * overworld locks; Summary Screen returns via CB2_PoketopiaHome_ResumeScout
 * and clean exit notifies CustomHome_OnSubOverlayClosed).
 */
void CustomScoutUi_StartFromHome(void);

/*
 * Resumes HPTA Scout UI inside CB2_PoketopiaHome after standard GBA Summary
 * Screen exits, preserving all 9 gacha candidates and cursor position.
 */
void CustomScoutUi_ResumeInHome(void);

#endif // GUARD_CUSTOM_SCOUT_UI_H

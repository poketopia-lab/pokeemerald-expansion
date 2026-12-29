#ifndef GUARD_CUSTOM_POKEDEX_UI_H
#define GUARD_CUSTOM_POKEDEX_UI_H

#include "global.h"
#include "constants/species.h"
#include "custom/mgba_ext.h"

/*
 * 720x480 Unified HD Poketopia Pokedex UI (HPTK v1, command 0x0015).
 *
 * Design overview: docs/custom/2026-12-29-pokedex-hd-ui-design.md
 *
 * Architecture & invariants:
 * - Single unified 2-pane state machine shared by all 3 launch modes:
 *     1. CUSTOM_POKEDEX_MODE_FULL (Home Hub / Box UI)
 *     2. CUSTOM_POKEDEX_MODE_TRAINING_JUMP (HPT3 / HPT4 with live CustomEditorSession)
 *     3. CUSTOM_POKEDEX_MODE_BATTLE_RESTRICTED (HPT9 in-battle public roster only)
 * - Read-only reference screen: never mutates Pokemon, Party, PC Boxes, SaveBlock3,
 *   or battle state. When the user confirms "Return to Home" in TRAINING_JUMP,
 *   this module sets exitResult = CUSTOM_POKEDEX_EXIT_HOME so the owning editor
 *   ends CustomEditorSession cleanly and returns to HPTC.
 * - Fair-play guarantee: in BATTLE_RESTRICTED mode, only caller-supplied public
 *   entries are listed, evolution jumps are disabled, opponent form switching is
 *   locked to the observed species, and private battler data is never queried.
 */

#define CUSTOM_POKEDEX_MAX_BATTLE_ENTRIES  12u
#define CUSTOM_POKEDEX_EVO_HISTORY_MAX     8u

/*
 * Result code reported when CustomPokedexUi_StepInput() returns FALSE (closed).
 */
enum CustomPokedexExitResult
{
    CUSTOM_POKEDEX_EXIT_NONE = 0, /* Still open or never opened */
    CUSTOM_POKEDEX_EXIT_BACK = 1, /* Normal B close: return to direct caller */
    CUSTOM_POKEDEX_EXIT_HOME = 2, /* Confirmed START exit in TRAINING_JUMP: unwind to Home */
};

/*
 * Public roster entry passed by HPT9 when launching BATTLE_RESTRICTED mode.
 */
struct CustomPokedexBattleEntry
{
    u16 species;       /* Publicly observed species (never hidden Illusion species) */
    bool8 isOpponent;  /* TRUE for opponent tracker slot, FALSE for player party */
    bool8 allowForms;  /* FALSE for opponents to prevent unrevealed Mega/G-Max leaks */
};

#if CUSTOM_POKEDEX_HD_UI && CUSTOM_MGBA_EXT

/*
 * Opens HPTK in standalone FULL mode launched from Poketopia Home Hub (HPTC),
 * spawning Task_CustomPokedexUi which returns via CustomHome_OnSubOverlayClosed().
 *
 * Returns:
 *   TRUE when opened on Poketopia-extended mGBA; FALSE on stock mGBA / real GBA.
 * Postconditions:
 *   HPTK is active and published; caller task may destroy itself.
 */
bool32 CustomPokedexUi_StartFromHome(void);

/*
 * Opens HPTK in headless / embedded FULL or TRAINING_JUMP mode owned by a host
 * screen (HPT3, HPT4, HPTD, or unit tests). Does not spawn its own task.
 *
 * Params:
 *   mode           - CUSTOM_POKEDEX_MODE_FULL or CUSTOM_POKEDEX_MODE_TRAINING_JUMP.
 *   initialSpecies - Species to pre-select (0 selects entry 0); alternate forms
 *                    automatically resolve to their base NatDex row + formIndex.
 *   draftDirty     - TRUE when training editor has unsaved changes (enables Home
 *                    discard confirmation dialog on START).
 *   canReturnHome  - TRUE when host allows direct unwind to Home Hub via START.
 *   initialVkeys   - Current virtual key snapshot to prevent opening-edge retrigger.
 * Returns:
 *   TRUE when initialized and published; FALSE if mode is invalid or list empty.
 * Postconditions:
 *   CustomPokedexUi_IsOpen() == TRUE, exitResult == CUSTOM_POKEDEX_EXIT_NONE.
 */
bool32 CustomPokedexUi_OpenEmbedded(enum CustomMgbaPokedexMode mode,
                                    enum Species initialSpecies,
                                    bool32 draftDirty,
                                    bool32 canReturnHome,
                                    u16 initialVkeys);

/*
 * Opens HPTK in embedded BATTLE_RESTRICTED mode showing strictly the supplied
 * public entries (player party + revealed/previewed opponent tracker slots).
 *
 * Params:
 *   entries        - Array of publicly visible entries (NULL or count 0 fails).
 *   entryCount     - Number of entries in `entries` (clamped to CUSTOM_POKEDEX_MAX_BATTLE_ENTRIES).
 *   initialIndex   - Initial cursor index in `entries` (clamped to valid range).
 *   initialVkeys   - Current virtual key snapshot for edge debounce.
 * Returns:
 *   TRUE when at least one valid species entry was loaded; FALSE otherwise.
 * Postconditions:
 *   CustomPokedexUi_IsOpen() == TRUE; free scroll, sort, evo jump, and Home exit disabled.
 */
bool32 CustomPokedexUi_OpenBattleRestricted(const struct CustomPokedexBattleEntry *entries,
                                            u8 entryCount,
                                            u8 initialIndex,
                                            u16 initialVkeys);

/*
 * Steps one frame of user input while HPTK is active (both standalone and embedded).
 * Applies tuned D-Pad repeat throttling when called with raw held keys or direct
 * single-step keys in headless unit tests.
 *
 * Params:
 *   newKeys - Rising-edge GBA button bitmask (gMain.newKeys in live tasks).
 *   vkeys   - Current raw virtual button bitmask (CustomMgbaExt_ReadVirtualKeys()).
 * Returns:
 *   TRUE while HPTK remains open; FALSE once closed via B or confirmed START->Home.
 * Preconditions:
 *   CustomPokedexUi_IsOpen() == TRUE (returns FALSE immediately if inactive).
 * Postconditions:
 *   When returning FALSE, CustomPokedexUi_GetExitResult() holds BACK or HOME.
 */
bool32 CustomPokedexUi_StepInput(u16 newKeys, u16 vkeys);

/*
 * Steps one live frame using both rising-edge keys and held D-Pad state so HPTK
 * applies its dedicated smooth repeat throttle (18-frame initial delay, 8-frame step)
 * instead of vanilla 5-frame high-speed scrolling.
 *
 * Params:
 *   newKeys  - gMain.newKeys rising-edge bits.
 *   heldKeys - gMain.heldKeys current level bits.
 *   vkeys    - Current raw virtual key bits.
 * Returns:
 *   TRUE while HPTK remains open; FALSE on exit.
 */
bool32 CustomPokedexUi_StepLiveFrame(u16 newKeys, u16 heldKeys, u16 vkeys);

/*
 * Computes throttled D-Pad + rising-edge action keys for live host tasks that
 * forward into CustomPokedexUi_StepInput() (18-frame initial delay, 8-frame step).
 */
u16 CustomPokedexUi_FilterLiveKeys(u16 newKeys, u16 heldKeys);

/*
 * Reports whether HPTK is currently open.
 */
bool32 CustomPokedexUi_IsOpen(void);

/*
 * Returns the exit reason from the most recent close (BACK or HOME).
 */
enum CustomPokedexExitResult CustomPokedexUi_GetExitResult(void);

/*
 * Convenience predicate returning TRUE iff the most recent close requested unwind to Home.
 */
bool32 CustomPokedexUi_DidRequestHome(void);

/*
 * Force-closes HPTK state without mutating caller state (used for test teardown).
 */
void CustomPokedexUi_CloseImmediate(void);

/*
 * Builds a complete 464-byte HPTK packet from the active Pokedex state.
 *
 * Params:
 *   outPkt - Destination packet buffer (no-op if NULL).
 * Preconditions:
 *   outPkt != NULL.
 * Postconditions:
 *   outPkt is fully populated with magic, version, screenId, active species data,
 *   list window, and active tab payload.
 */
void CustomPokedexUi_BuildPacket(struct CustomMgbaPokedexPacket *outPkt);

/*
 * Builds and publishes the current HPTK packet to the Poketopia mGBA host.
 */
void CustomPokedexUi_Publish(void);

#else

static inline bool32 CustomPokedexUi_StartFromHome(void) { return FALSE; }
static inline bool32 CustomPokedexUi_OpenEmbedded(enum CustomMgbaPokedexMode mode,
                                                  enum Species initialSpecies,
                                                  bool32 draftDirty,
                                                  bool32 canReturnHome,
                                                  u16 initialVkeys)
{
    (void)mode; (void)initialSpecies; (void)draftDirty; (void)canReturnHome; (void)initialVkeys;
    return FALSE;
}
static inline bool32 CustomPokedexUi_OpenBattleRestricted(const struct CustomPokedexBattleEntry *entries,
                                                          u8 entryCount,
                                                          u8 initialIndex,
                                                          u16 initialVkeys)
{
    (void)entries; (void)entryCount; (void)initialIndex; (void)initialVkeys;
    return FALSE;
}
static inline bool32 CustomPokedexUi_StepInput(u16 newKeys, u16 vkeys)
{
    (void)newKeys; (void)vkeys;
    return FALSE;
}
static inline bool32 CustomPokedexUi_StepLiveFrame(u16 newKeys, u16 heldKeys, u16 vkeys)
{
    (void)newKeys; (void)heldKeys; (void)vkeys;
    return FALSE;
}
static inline u16 CustomPokedexUi_FilterLiveKeys(u16 newKeys, u16 heldKeys)
{
    (void)heldKeys;
    return newKeys;
}
static inline bool32 CustomPokedexUi_IsOpen(void) { return FALSE; }
static inline enum CustomPokedexExitResult CustomPokedexUi_GetExitResult(void) { return CUSTOM_POKEDEX_EXIT_NONE; }
static inline bool32 CustomPokedexUi_DidRequestHome(void) { return FALSE; }
static inline void CustomPokedexUi_CloseImmediate(void) {}
static inline void CustomPokedexUi_BuildPacket(struct CustomMgbaPokedexPacket *outPkt) { (void)outPkt; }
static inline void CustomPokedexUi_Publish(void) {}

#endif // CUSTOM_POKEDEX_HD_UI && CUSTOM_MGBA_EXT

#endif // GUARD_CUSTOM_POKEDEX_UI_H

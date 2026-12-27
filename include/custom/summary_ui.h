#ifndef GUARD_CUSTOM_SUMMARY_UI_H
#define GUARD_CUSTOM_SUMMARY_UI_H

#include "global.h"
#include "pokemon_summary_screen.h"
#include "custom/mgba_ext.h"

#if CUSTOM_MGBA_EXT && CUSTOM_SUMMARY_HD_UI

/*
 * 720x480 HD Japanese Pokemon Summary Screen (HPTI, 0x0012).
 *
 * Design goals:
 * - Intercepts player-facing ShowPokemonSummaryScreen() invocations (Field Party,
 *   In-Battle Party, Scout Candidate preview, and PC Box Summary) on
 *   Poketopia-extended mGBA without mutating vanilla 240x160 stock-mGBA flow.
 * - Exposes two pages:
 *     Page 0 (INFO):  Basic profile, Japanese Ability + description, Mint-aware
 *                     effective nature (plus birth nature when minted), Held Item,
 *                     Hex Stat Radar, and Real Stats / Ability Points / IVs.
 *     Page 1 (MOVES): All 4 known moves with full Japanese moves_detail.tsv info
 *                     and interactive move-slot reordering when not locked.
 * - Keeps state transitions and HPTI packet serialization pure and headless-testable.
 */

struct CustomSummaryUiState
{
    void *mons;
    void (*exitCallback)(void);
    u8 mode;
    u8 page;
    u8 monIndex;
    u8 maxMonIndex;
    u8 moveCursor;
    u8 swapSrcSlot;
    bool8 isBoxMon;
    bool8 lockMoves;
    bool8 active;
};

/*
 * Returns TRUE if `mode` is supported by the 720x480 HPTI Summary overlay
 * (NORMAL, LOCK_MOVES, BOX, BOX_CURSOR). Move-learn / Relearner / BXPY modes
 * return FALSE so vanilla flows execute untouched.
 */
bool32 CustomSummaryUi_IsSupportedMode(u8 mode);

/*
 * Attempts to launch the 720x480 HPTI Summary Screen from ShowPokemonSummaryScreen().
 *
 * Preconditions:
 *   mons (or PC_MON_CHOSEN) points to valid Pokemon/BoxPokemon storage.
 * Returns:
 *   TRUE when Poketopia mGBA is active, mode is supported, and a valid target
 *   mon exists (taking over MainCallback2 cleanly); FALSE otherwise so caller
 *   continues into vanilla CB2_InitSummaryScreen.
 */
bool32 CustomSummaryUi_TryStart(u8 mode, void *mons, u8 monIndex, u8 maxMonIndex, void (*callback)(void));

/*
 * Initializes the headless Summary UI state machine for unit testing or launch.
 * Returns FALSE if mode is unsupported, mons is NULL, or no valid mon exists.
 */
bool32 CustomSummaryUi_InitState(u8 mode, void *mons, u8 monIndex, u8 maxMonIndex, void (*callback)(void));

/*
 * Returns a read-only pointer to the active Summary UI state.
 */
const struct CustomSummaryUiState *CustomSummaryUi_GetState(void);

/*
 * Serializes the currently focused Pokemon/BoxPokemon and UI cursor state into
 * a 464-byte HPTI v1 packet. No-op if outPkt is NULL or state is inactive.
 */
void CustomSummaryUi_BuildPacket(struct CustomMgbaSummaryPacket *outPkt);

/*
 * Advances the Summary UI state machine by one frame of newly pressed GBA keys.
 *
 * Returns:
 *   TRUE while the screen remains open; FALSE once the user confirms exit ([B]
 *   with no active move swap), updating gLastViewedMonIndex before returning.
 */
bool32 CustomSummaryUi_StepInput(u16 newKeys);

#endif // CUSTOM_MGBA_EXT && CUSTOM_SUMMARY_HD_UI

#endif // GUARD_CUSTOM_SUMMARY_UI_H

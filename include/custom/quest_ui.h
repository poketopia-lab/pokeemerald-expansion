#ifndef GUARD_CUSTOM_QUEST_UI_H
#define GUARD_CUSTOM_QUEST_UI_H

#include "global.h"
#include "custom/mgba_ext.h"
#include "custom/quest.h"

/*
 * 720x480 HD Poketopia Quest Board UI (HPTE v1, command 0x000E).
 *
 * Architecture & invariants:
 * - Pure ROM state machine driving category tabs, sorted quest rows
 *   (CLAIMABLE -> ACTIVE -> LOCKED -> COMPLETED), individual [A] and
 *   claim-all [X/START] payouts, and [Y/SELECT] Home goal-strip pinning.
 * - All quest logic and reward mutations delegate strictly to custom/quest.h.
 * - Requires Poketopia-extended mGBA (CustomMgbaExt_Probe() == TRUE);
 *   safely returns FALSE on stock mGBA / real GBA without locking controls.
 */

struct CustomQuestUiState
{
    bool8 active;
    bool8 fromHomeHub;
    u8 tab;
    u8 cursor;
    u8 scrollOffset;
    u8 filteredTotal;
    u8 statusCode;
    u8 lastClaimedCount;
    u16 lastClaimedBp;
    u32 lastClaimedMoney;
    u16 prevVkeys;
    u8 filteredIds[CUSTOM_QUEST_ACTIVE_COUNT];
    u8 statusUtf8[64];
};

#if CUSTOM_QUEST && CUSTOM_MGBA_EXT

/*
 * Initializes the Quest Board state machine: selects CLAIMABLE tab when at
 * least one reward is ready to collect, otherwise opens ALL tab focused on
 * the first ACTIVE quest.
 */
void CustomQuestUi_Init(void);

/*
 * Launches the 720x480 HPTE Quest Board as a child overlay of CB2_PoketopiaHome.
 *
 * Returns:
 *   TRUE when launched; FALSE when Poketopia mGBA extension is absent.
 */
bool32 CustomQuestUi_StartFromHome(void);

/*
 * Launches the 720x480 HPTE Quest Board from Field Mode (overworld), locking
 * player controls until closed via B.
 *
 * Returns:
 *   TRUE when launched; FALSE when Poketopia mGBA extension is absent.
 */
bool32 CustomQuestUi_StartFromOverworld(void);

/*
 * Processes one frame of D-Pad / L / R / A / B / START / SELECT and virtual
 * [X] / [Y] inputs.
 *
 * Returns:
 *   TRUE while the Quest Board remains open; FALSE once closed via B.
 */
bool32 CustomQuestUi_StepInput(u16 newKeys, u16 vkeys);

/*
 * Serializes current Quest Board state, tab counts, 7 visible rows, and
 * focused quest detail into a 464-byte HPTE packet. No-op if outPkt is NULL.
 */
void CustomQuestUi_BuildPacket(struct CustomMgbaQuestUiPacket *outPkt);

/*
 * Builds and publishes the current HPTE packet over CustomMgbaExt_PublishQuestUi().
 */
void CustomQuestUi_Publish(void);

/*
 * Latches initial held virtual keys on screen entry so keys held from the
 * parent screen do not trigger false edge presses on frame 1.
 */
void CustomQuestUi_SyncInitialVkeys(u16 vkeys);

/*
 * Returns read-only state pointer for diagnostics and deterministic unit tests.
 */
const struct CustomQuestUiState *CustomQuestUi_GetState(void);

#else

static inline bool32 CustomQuestUi_StartFromHome(void) { return FALSE; }
static inline bool32 CustomQuestUi_StartFromOverworld(void) { return FALSE; }

#endif // CUSTOM_QUEST && CUSTOM_MGBA_EXT

#endif // GUARD_CUSTOM_QUEST_UI_H

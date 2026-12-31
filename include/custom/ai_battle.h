#ifndef GUARD_CUSTOM_AI_BATTLE_H
#define GUARD_CUSTOM_AI_BATTLE_H

#include "global.h"
#include "battle.h"
#include "battle_ai_switch.h"

/*
 * Coordinates Doubles/Singles gimmick usage (Smart Tera, Dynamax/G-Max,
 * Mega, Z-Move) after upstream DecideTerastal(battler).
 * Respects CustomAiTeamSelect_GetBattlePlan() recommended slots when valid
 * (opponent side only) and evaluates 2v2 defensive/offensive/burn-immunity
 * Tera value in Doubles.
 */
void CustomAiBattle_DecideGimmick(enum BattlerId battler);

/*
 * Adjusts move score when battlerAtk is targeting its own Doubles partner
 * (battlerDef): single-target ally Weakness Policy / Steam Engine / Water
 * Compaction triggers, Beat Up -> Stamina / Rattled / Weak Armor, and
 * Simple Beam -> ally setup / Stored Power sweepers.
 */
s32 CustomAiBattle_AdjustPartnerMoveScore(enum BattlerId battlerAtk, enum BattlerId battlerDef, enum Move move, s32 score);

/*
 * Adjusts tactical move score against foes/self (e.g. Perish Trap Protect /
 * Fake Out / Pivot stall turns while an opposing battler is trapped on
 * Perish Song).
 */
s32 CustomAiBattle_AdjustTacticalMoveScore(enum BattlerId battlerAtk, enum BattlerId battlerDef, enum Move move, s32 score);

/*
 * Returns TRUE when tactical state demands switching battler out
 * (e.g. own Perish Song is on its final turn before fainting while an
 * opposing battler is Perish-trapped and a healthy bench mon is available).
 */
bool32 CustomAiBattle_ShouldSwitchForTactics(enum BattlerId battler);

/*
 * Returns a high-priority party slot to switch into (or PARTY_SLOT_NONE to
 * fall through to standard upstream scoring), e.g. switching Tatsugiri
 * (ABILITY_COMMANDER) in next to a living un-commandered Dondozo.
 */
enum PartySlot CustomAiBattle_GetPrioritySwitchIn(enum BattlerId battler, enum SwitchType switchType);

#if CUSTOM_MGBA_EXT
#include "custom/mgba_ext.h"

/* Maximum VBlank frames (55s at 60 fps) to poll an async host AI decision before fallback. */
#define CUSTOM_AIB_POLL_DEADLINE_FRAMES 3300u

/* Event flags stored in struct CustomMgbaAiBattleEvent.flags. */
#define CUSTOM_AIB_EVENT_FLAG_PASSIVE   (1u << 0)

/*
 * Public battle observation event IDs pushed to the host HPTL belief tracker.
 * Only genuinely disclosed battle facts may be recorded with these types.
 */
enum CustomAiBattleEventType
{
    CUSTOM_AIB_EVT_SWITCH_IN = 1,
    CUSTOM_AIB_EVT_MOVE_USED = 2,
    CUSTOM_AIB_EVT_ABILITY_REVEALED = 3,
    CUSTOM_AIB_EVT_ITEM_REVEALED = 4,
    CUSTOM_AIB_EVT_ITEM_LOST = 5,
    CUSTOM_AIB_EVT_GIMMICK_USED = 6,
    CUSTOM_AIB_EVT_ILLUSION_BREAK = 7,
    CUSTOM_AIB_EVT_FAINTED = 8,
};

/*
 * Host AI decision prompt categories matching HPTL think.promptType.
 */
enum CustomAiBattlePromptType
{
    CUSTOM_AIB_PROMPT_ACTION = 0,
    CUSTOM_AIB_PROMPT_FORCED_SWITCH = 1,
    CUSTOM_AIB_PROMPT_POST_KO_SWITCH = 2,
};

/*
 * Clears host-AI reveal state, cached Doubles decisions, pending events, and
 * poll timers at the start of a battle. OP_INIT is sent lazily on first think.
 */
void CustomAiBattle_OnBattleStart(void);

/*
 * Appends a genuinely public battle event to the 24-entry ring buffer and
 * updates the local non-peeking reveal ledger for player-side slots.
 *
 * Params:
 *   eventType - enum CustomAiBattleEventType value (ignored if 0).
 *   battler   - Acting or affected battler (ignored if >= MAX_BATTLERS_COUNT).
 *   partySlot - Backing party slot (or PARTY_SLOT_NONE if unavailable).
 *   arg0      - Event-specific payload (ability, item, move, gimmick, species).
 *   arg1      - For ABILITY_REVEALED, bit 0 indicates a passive ability reveal.
 *   arg2      - Reserved event payload.
 */
void CustomAiBattle_RecordPublicEvent(u8 eventType, enum BattlerId battler, u8 partySlot, u16 arg0, u16 arg1, u16 arg2);

/*
 * Attempts to drive OpponentHandleChooseAction via the host HPTL engine.
 * In headless sync mode completes immediately; in async mode enters polling.
 *
 * Returns:
 *   TRUE if the action was emitted synchronously or async polling started;
 *   FALSE when the host extension is absent, disabled, returned ERR_NO_DB /
 *   ERR_INVALID, or produced an illegal decision (caller falls back to ROM AI).
 */
bool32 CustomAiBattle_TryStartOpponentAction(enum BattlerId battler);

/*
 * Attempts to drive OpponentHandleChoosePokemon (non-Revival-Blessing switch)
 * via the host HPTL engine.
 *
 * Returns:
 *   TRUE if the switch was emitted synchronously or async polling started;
 *   FALSE to fall back cleanly to standard ROM switch selection.
 */
bool32 CustomAiBattle_TryStartOpponentSwitch(enum BattlerId battler, u8 promptType);

/*
 * Advances an active async HPTL poll by one VBlank frame.
 * Stops polling and builds a legal fallback decision on RPC error, illegal
 * host output, or once 3300 frames (55s) elapse.
 *
 * Returns:
 *   FALSE while still waiting for the host (PENDING within deadline);
 *   TRUE once a final decision is written to *outDec (or polling stopped).
 */
bool32 CustomAiBattle_StepOpponentPoll(enum BattlerId battler, u8 promptType, struct CustomMgbaAiBattleDecision *outDec);

/*
 * Computes a deterministic legal fallback move or switch decision for battler
 * without consulting the host engine.
 *
 * Returns:
 *   TRUE if *outDec holds a legal move/switch choice; FALSE if none exists.
 */
bool32 CustomAiBattle_BuildFallbackDecision(enum BattlerId battler, u8 promptType, struct CustomMgbaAiBattleDecision *outDec);

/*
 * Returns TRUE while battler has an in-flight async HPTL poll awaiting VBlanks.
 */
bool32 CustomAiBattle_IsPollPending(enum BattlerId battler);

/*
 * Applies a previously polled/computed decision for battler and emits the
 * matching controller return values. Returns FALSE if the decision is illegal.
 */
bool32 CustomAiBattle_ApplyOpponentDecision(enum BattlerId battler, u8 promptType, const struct CustomMgbaAiBattleDecision *dec);

/*
 * Returns TRUE when host HPTL owns all opponent AI decisions for the current
 * battle so SetAiLogicDataForTurn's heavy damage/prediction matrix can be
 * deferred lazily until an actual ROM-AI fallback path needs it.
 * Always returns FALSE on stock mGBA / real GBA (CustomMgbaExt_Probe() == FALSE).
 */
bool32 CustomAiBattle_ShouldDeferTurnAi(void);

/*
 * Returns TRUE when turn-start ComputeAiBattlerDecisions(battler) can be
 * deferred because OpponentHandleChooseAction will delegate battler to HPTL.
 */
bool32 CustomAiBattle_ShouldDeferRomAi(enum BattlerId battler);

/*
 * Records whether SetAiLogicDataForTurn deferred its heavy computation pass
 * for the current turn.
 */
void CustomAiBattle_MarkTurnAiDeferred(bool32 deferred);

/*
 * Populates gAiLogicData via BattleAI_PopulateLogicDataForTurn() once if the
 * current turn deferred it (preserving turn-start flags such as ejectButtonSwitch).
 */
void CustomAiBattle_EnsureTurnAiLogicPopulated(void);

/*
 * Ensures both turn AI logic data and ComputeAiBattlerDecisions(battler) have
 * run before a fallback call to AI_TrySwitchOrUseItem(battler).
 */
void CustomAiBattle_EnsureRomAiDecisionComputed(enum BattlerId battler);

/*
 * Clears per-battle EWRAM caches (Doubles board-context cache and voluntary
 * switch anti-ping-pong cooldowns) at battle start and teardown so consecutive
 * Turn-0 battles with matching lead pairs never inherit stale bench scan data.
 */
void CustomAiBattle_ResetBattleState(void);

/* Unit-test hooks for verifying non-peeking serialization, deferral, and deadline fallback. */
void CustomAiBattle_ResetHostBridgeForTest(void);
void CustomAiBattle_BuildInitPacketForTest(struct CustomMgbaAiBattlePacket *outPkt);
void CustomAiBattle_BuildSyncSelfPacketForTest(struct CustomMgbaAiBattlePacket *outPkt);
void CustomAiBattle_BuildThinkPacketForTest(struct CustomMgbaAiBattlePacket *outPkt, enum BattlerId actingBattler, u8 promptType);
u8 CustomAiBattle_GetPendingEventCountForTest(void);
bool32 CustomAiBattle_GetPendingEventForTest(u8 index, struct CustomMgbaAiBattleEvent *outEvent);
void CustomAiBattle_SetPollDeadlineExpiredForTest(bool32 expired);
bool32 CustomAiBattle_IsBattleEligibleForHostDeferForTest(enum BattlerId battler);
bool32 CustomAiBattle_IsTurnAiDeferredForTest(void);

#endif // CUSTOM_MGBA_EXT

#endif // GUARD_CUSTOM_AI_BATTLE_H

#ifndef GUARD_CUSTOM_AI_TEAM_SELECT_H
#define GUARD_CUSTOM_AI_TEAM_SELECT_H

#include "global.h"
#include "pokemon.h"
#include "custom/mgba_ext.h"

/*
 * Shared AI Team-Preview Selection facade for Poketopia Colosseum, scripted 6v4
 * battles, and live overworld/facility trainer battles.
 *
 * Flow overview:
 *   1. Build a 464-byte HPTB v1 request with AI's full party and strictly public
 *      opponent preview metadata (species + disclosed types only).
 *   2. When running under Poketopia-extended mGBA, execute synchronous host RPC
 *      (CUSTOM_MGBA_CMD_AI_SELECT_V1) and validate all returned indices on ROM.
 *   3. On stock mGBA, real hardware, or RPC rejection, fall back transparently
 *      to the deterministic ROM matchup + format heuristic selector.
 */

struct CustomAiTeamSelectDiag
{
    bool8 usedHostRpc;
    u8 selectedCount;
    u8 selectedRank;
    u8 variantCount;
    u16 plansEvaluated;
    u32 detectedSelfCombo;
    u32 detectedOppCombo;
    s32 bestScore;
    s32 worstScore;
};

struct CustomAiBattlePlan
{
    bool8 valid;
    u8 recMegaSlot;        /* 0..pickCount-1 in final AI party, or 0xFF */
    u8 recDmaxSlot;        /* 0..pickCount-1 in final AI party, or 0xFF */
    u8 recTeraSlot;        /* 0..pickCount-1 in final AI party, or 0xFF */
    u8 recZSlot;           /* 0..pickCount-1 in final AI party, or 0xFF */
    u8 recTeraIntent;      /* 0=auto, 1=defensive, 2=offensive, 3=status */
    u8 allowedGimmickMask; /* Explicit HPTB v1.1 gimmick mask */
    u32 activeComboMask;   /* HPTB outDetectedSelfCombo (or 0 on ROM fallback) */
};

/*
 * Returns a read-only pointer to the persistent AI battle gimmick plan populated
 * by the most recent CustomAiTeamSelect_ChooseIndices() / ApplyToParty() call.
 * Check plan->valid before consuming slot indices; unset slots use 0xFF.
 */
const struct CustomAiBattlePlan *CustomAiTeamSelect_GetBattlePlan(void);

/*
 * Clears the persistent AI battle plan back to invalid state (valid == FALSE,
 * all recommended gimmick slots set to 0xFF).
 */
void CustomAiTeamSelect_ResetBattlePlan(void);

/*
 * Computes the opponent's target pick count for a battle.
 *
 * Rule:
 *   - When trimAtFourOrMore is TRUE and oppCount >= 4, trims to 3 in Singles
 *     or 4 in Doubles (symmetric with the player's Team Preview pick count).
 *   - When oppCount < 4 (e.g. 2 or 3 mons), preserves all opponent mons and
 *     optimizes lead + bench ordering without dropping members.
 *
 * Returns:
 *   Target pick count clamped to [0, min(oppCount, PARTY_SIZE)].
 */
u8 CustomAiTeamSelect_ComputeTargetPickCount(u8 oppCount, bool32 isDoubles, bool32 trimAtFourOrMore);

/*
 * Validates that indices[0..count-1] contains exactCount distinct slot indices
 * strictly within [0, rosterCount).
 *
 * Returns:
 *   TRUE if valid; FALSE on NULL buffer, count mismatch, out-of-range, or duplicate.
 */
bool32 CustomAiTeamSelect_ValidateIndices(const u8 *indices, u8 count, u8 exactCount, u8 rosterCount);

#if CUSTOM_MGBA_EXT
/*
 * Populates an HPTB v1 request packet from AI's full roster and opponent's
 * strictly public preview roster (enforcing TypeDisplayPolicy redaction for
 * Arceus / Silvally so hidden types never leave the ROM).
 *
 * Returns:
 *   TRUE when outPkt was populated with >= 1 valid AI mon; FALSE on invalid args.
 */
bool32 CustomAiTeamSelect_BuildPacket(
    const struct Pokemon *selfRoster,
    u8 selfCount,
    const struct Pokemon *oppRoster,
    u8 oppCount,
    bool32 isDoubles,
    u8 pickCount,
    u8 hintCoreMask,
    bool32 aceReserveLast,
    struct CustomMgbaAiSelectPacket *outPkt);

/*
 * Populates an HPTB v1 request packet with explicit close-margin selection variety
 * context (CUSTOM_MGBA_AI_SELECT_CTX_*) and RNG seed (0 = strict rank-1).
 *
 * Returns:
 *   TRUE when outPkt was populated with >= 1 valid AI mon; FALSE on invalid args.
 */
bool32 CustomAiTeamSelect_BuildPacketWithVariety(
    const struct Pokemon *selfRoster,
    u8 selfCount,
    const struct Pokemon *oppRoster,
    u8 oppCount,
    bool32 isDoubles,
    u8 pickCount,
    u8 hintCoreMask,
    bool32 aceReserveLast,
    u8 selectionContext,
    u32 selectionSeed,
    struct CustomMgbaAiSelectPacket *outPkt);
#endif

/*
 * Selects up to pickCount distinct indices from selfRoster[0..selfCount-1]
 * against opponent's public preview roster oppRoster[0..oppCount-1].
 *
 * Args:
 *   selfRoster, selfCount - AI trainer's own party (full runtime data).
 *   oppRoster, oppCount   - Player's pre-selection public roster (never pass the
 *                           player's already-picked slice!).
 *   isDoubles             - TRUE for Doubles, FALSE for Singles.
 *   pickCount             - Desired number of picks (clamped to selfCount and maxOutCount).
 *   hintCoreMask          - Optional soft bitmask for fixed Colosseum opening pairs (0 if none).
 *   aceReserveLast        - TRUE in Singles to reserve highest-value closer last.
 *   outIndices            - Caller buffer receiving chosen indices (must be non-NULL).
 *   maxOutCount           - Capacity of outIndices[].
 *   outDiag               - Optional diagnostic output (may be NULL).
 *
 * Returns:
 *   Number of indices written to outIndices[], or 0 on invalid arguments.
 */
u8 CustomAiTeamSelect_ChooseIndices(
    const struct Pokemon *selfRoster,
    u8 selfCount,
    const struct Pokemon *oppRoster,
    u8 oppCount,
    bool32 isDoubles,
    u8 pickCount,
    u8 hintCoreMask,
    bool32 aceReserveLast,
    u8 *outIndices,
    u8 maxOutCount,
    struct CustomAiTeamSelectDiag *outDiag);

/*
 * Selects up to pickCount distinct indices using close-margin weighted top-3
 * variety when selectionSeed != 0 and selectionContext >= LOSS_RETRY.
 * Passing selectionContext == DETERMINISTIC or selectionSeed == 0 preserves
 * strict rank-1 determinism across both HPTB host RPC and ROM fallback.
 *
 * Returns:
 *   Number of indices written to outIndices[], or 0 on invalid arguments.
 */
u8 CustomAiTeamSelect_ChooseIndicesWithVariety(
    const struct Pokemon *selfRoster,
    u8 selfCount,
    const struct Pokemon *oppRoster,
    u8 oppCount,
    bool32 isDoubles,
    u8 pickCount,
    u8 hintCoreMask,
    bool32 aceReserveLast,
    u8 selectionContext,
    u32 selectionSeed,
    u8 *outIndices,
    u8 maxOutCount,
    struct CustomAiTeamSelectDiag *outDiag);

/*
 * Reorders and trims selfParty[0..selfCount-1] in place according to
 * CustomAiTeamSelect_ChooseIndices(), clearing trailing unused slots with ZeroMonData().
 *
 * Returns:
 *   Final party count placed into selfParty[0..return-1], or 0 on invalid arguments.
 */
u8 CustomAiTeamSelect_ApplyToParty(
    struct Pokemon *selfParty,
    u8 selfCount,
    const struct Pokemon *oppRoster,
    u8 oppCount,
    bool32 isDoubles,
    u8 pickCount,
    u8 hintCoreMask,
    bool32 aceReserveLast,
    struct CustomAiTeamSelectDiag *outDiag);

#endif // GUARD_CUSTOM_AI_TEAM_SELECT_H

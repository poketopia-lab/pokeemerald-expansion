#ifndef GUARD_CUSTOM_PASSIVE_H
#define GUARD_CUSTOM_PASSIVE_H

#include "global.h"
#include "fpmath.h"
#include "constants/abilities.h"
#include "constants/battle.h"
#include "constants/hold_effects.h"
#include "constants/species.h"
#include "custom/save_data.h"

struct Pokemon;

/*
 * Independent 2-pass state-machine slots tracking Normal (pass 0) -> Passive
 * (pass 1) execution across battle lifecycle hooks. CUSTOM_PASSIVE_PASS_SCRIPT
 * stores a per-handler bitmask so nested BattleScript calls never clobber one
 * another.
 */
enum CustomPassivePassSlot
{
    CUSTOM_PASSIVE_PASS_SWITCHIN = 0,
    CUSTOM_PASSIVE_PASS_ENDTURN,
    CUSTOM_PASSIVE_PASS_MOVEEND,
    CUSTOM_PASSIVE_PASS_SCRIPT,
    CUSTOM_PASSIVE_PASS_COUNT,
};

/*
 * 3-state passive query mode shared by live combat and AI *Internal() helpers.
 * Numeric values 0 and 1 match legacy FALSE and TRUE call sites verbatim so
 * existing callers remain source- and ABI-compatible.
 */
enum CustomPassiveQuery
{
    PASSIVE_QUERY_NONE = 0, // Disabled / vanilla-only (matches legacy FALSE)
    PASSIVE_QUERY_LIVE = 1, // Live battle execution (matches legacy TRUE)
    PASSIVE_QUERY_AI   = 2, // O(1) fair-play AI passive cache lookup
};

#if CUSTOM_PASSIVE_ABILITY
/*
 * Compact 18 B battle-turn AI passive cache stored in EWRAM alongside
 * sPassiveBattle (combined custom_passive.o .sbss <= 96 B). Populated once per
 * battler in SetBattlerAiData() and cleared in SetAiLogicDataForTurn() and
 * CustomPassive_ResetBattleState().
 */
struct CustomPassiveAiState
{
    enum Ability passives[MAX_BATTLERS_COUNT];      /* 8 B: O(1) AI-known passive per battler */
    enum Ability savedPassives[MAX_BATTLERS_COUNT]; /* 8 B: Saved/restored by SaveBattlerData/RestoreBattlerData */
    u8 activeMask;                                  /* 1 B: bit b = 1 iff passives[b] != ABILITY_NONE */
    u8 flags;                                       /* 1 B: bits 0..3 = savedValidMask, bits 4..7 = simulatedMask */
};

extern struct SaveBlock3 gSaveblock3;
extern struct CustomPassiveAiState gCustomPassiveAi;

/*
 * Cheap inline branch hint for hot battle lifecycle hooks so the default OFF
 * state exits without cross-TU calls, pointer indirection, or SaveBlock header
 * reads. Callees always verify CustomSave_IsValid() via CustomPassive_IsEnabled().
 */
#define CUSTOM_PASSIVE_IS_MAYBE_ON() \
    (__builtin_expect((gSaveblock3.custom.customFlags[3] & (1u << (CUSTOM_SAVE_FLAG_PASSIVE_ABILITY_ON - 24u))) != 0u, 0))

/*
 * Fast 1-byte query-mode selector for AI call sites: passes PASSIVE_QUERY_NONE
 * (0) whenever no AI-known passives are cached (always true when bit 29 is OFF)
 * so shared *Internal() helpers take their vanilla zero-cost fast path.
 */
#define CUSTOM_PASSIVE_AI_QUERY() \
    (__builtin_expect(gCustomPassiveAi.activeMask != 0u, 0) ? PASSIVE_QUERY_AI : PASSIVE_QUERY_NONE)

/*
 * Checks whether the Passive Ability mode toggle (SaveBlock3 customFlags bit 29)
 * is currently active.
 *
 * Preconditions:
 *   gSaveBlock3Ptr points to SaveBlock3 storage (returns FALSE if NULL).
 * Returns:
 *   TRUE when CustomSave_IsValid() is TRUE and bit 29 is set; FALSE otherwise.
 */
bool32 CustomPassive_IsEnabled(void);

/*
 * Enables or disables the Passive Ability mode toggle (SaveBlock3 customFlags
 * bit 29) without altering any other customFlags bits.
 *
 * Params:
 *   enabled - Non-zero sets bit 29; zero clears bit 29.
 * Preconditions:
 *   gSaveBlock3Ptr points to writable SaveBlock3 storage.
 * Postconditions:
 *   Initializes CustomSaveData defaults first if CustomSave_IsValid() is FALSE.
 */
void CustomPassive_SetEnabled(bool32 enabled);

/*
 * Reports whether all species passives are treated as unlocked (Option Menu
 * PASSIVE ALL UNLOCKED bit 32 OR Colosseum SANDBOX UNLOCK bit 11).
 *
 * Returns:
 *   TRUE when CustomSave_IsValid() is TRUE and either bit 32 or bit 11 is set.
 */
bool32 CustomPassive_IsAllUnlockedMode(void);

/*
 * Sets or clears the Option Menu PASSIVE ALL UNLOCKED flag (customFlags bit 32)
 * without mutating SANDBOX UNLOCK (bit 11) or stored per-species EXP values.
 *
 * Params:
 *   enabled - Non-zero sets bit 32; zero clears bit 32.
 */
void CustomPassive_SetAllUnlockedMode(bool32 enabled);

/*
 * Returns the EXP threshold required to unlock a species' passive ability based
 * on its default anchor rank macro tier (F:4, E:8, D:12, C:16, B:22, A:30,
 * S:40, SS:50, EX:60).
 *
 * Params:
 *   species - Species enum to inspect.
 * Returns:
 *   Required EXP in [4..60], or 0 when species is invalid or has no rank cost.
 */
u8 CustomPassive_GetRequiredExp(enum Species species);

/*
 * Reads the persisted 6-bit passive unlock EXP [0..63] for a species' National
 * Dex number from SaveBlock3 v7 regardless of all-unlocked override state.
 *
 * Params:
 *   species - Species enum whose National Dex slot is read.
 * Returns:
 *   Stored EXP in [0..63], or 0 when invalid/uninitialized/out of National Dex range.
 */
u8 CustomPassive_GetSpeciesExp(enum Species species);

/*
 * Writes a clamped 6-bit passive unlock EXP [0..63] for a species' National Dex
 * number into SaveBlock3 v7.
 *
 * Params:
 *   species - Species enum whose National Dex slot is updated.
 *   exp     - New EXP value (clamped to CUSTOM_PASSIVE_EXP_MAX = 63).
 */
void CustomPassive_SetSpeciesExp(enum Species species, u8 exp);

/*
 * Reports whether the player has unlocked a species' passive ability, either via
 * accumulated EXP >= CustomPassive_GetRequiredExp(species) or all-unlocked mode.
 *
 * Params:
 *   species - Species enum to check.
 * Returns:
 *   TRUE when species is valid, has a non-zero passive, and is unlocked; FALSE otherwise.
 */
bool32 CustomPassive_IsSpeciesUnlocked(enum Species species);

/*
 * Adds `delta` EXP to a species' National Dex slot (saturating at 63) and reports
 * previous/new EXP plus whether this addition crossed the unlock threshold.
 *
 * Params:
 *   species         - Species enum receiving EXP.
 *   delta           - Non-negative EXP amount to add.
 *   outPrevExp      - Optional output receiving pre-addition EXP.
 *   outNewExp       - Optional output receiving post-addition EXP.
 *   outJustUnlocked - Optional output set TRUE iff prev < req && new >= req.
 * Returns:
 *   TRUE if the species slot was valid and writable; FALSE otherwise.
 */
bool32 CustomPassive_AddSpeciesExp(enum Species species,
                                   u8 delta,
                                   u8 *outPrevExp,
                                   u8 *outNewExp,
                                   bool32 *outJustUnlocked);

/*
 * Resolves a player-side species' effective passive ability under both bit 29
 * (PASSIVE ABILITY ON), species unlock state (EXP or all-unlocked mode), and
 * duplicate-suppression against `normalAbility`.
 *
 * Params:
 *   species       - Player species enum (own party or rental).
 *   normalAbility - Pokemon's active normal/hidden ability slot.
 * Returns:
 *   Effective passive enum Ability, or ABILITY_NONE when OFF, locked, or duplicate.
 */
enum Ability CustomPassive_GetPlayerEffectiveSpeciesPassive(enum Species species, enum Ability normalAbility);

/*
 * Computes the 5x-scaled 80:20 effective party cost: (sumQ * 4) / valid + maxQ.
 * Unit: 5 == 1 quarter-point (cost 0.25), 20 == cost 1.00. Skips eggs, empty slots,
 * and species with costQuarter == 0.
 *
 * Params:
 *   party      - Array of Pokemon structs.
 *   partyCount - Number of slots to scan (clamped to PARTY_SIZE).
 * Returns:
 *   Effective 5x quarter-point cost, or 0 if no valid priced members exist.
 */
u16 CustomPassive_CalcPartyEffCostX5(const struct Pokemon *party, u8 partyCount);

/*
 * Computes per-win passive unlock EXP from player vs opponent 80:20 effective
 * costs and Fiend's Cauldron quarter-multiplier ({4, 5, 6, 8, 10}).
 *
 * Params:
 *   myEffX5       - Player 6-mon effective cost (5x quarter-points).
 *   oppEffX5      - Opponent 6-mon effective cost (5x quarter-points).
 *   cauldronMultQ - Cauldron multiplier in quarters (4=1.0x .. 10=2.5x).
 * Returns:
 *   EXP awarded for the win (0 when diff_x5 <= -60, else scaled integer >= 1).
 */
u8 CustomPassive_CalcExpGain(u16 myEffX5, u16 oppEffX5, u8 cauldronMultQ);

/*
 * Computes the 6-bit mask of opponent roster slots eligible to activate passive
 * abilities under bit 29, Fiend's Cauldron level, and leader/Starview Master rules.
 *
 * Rules (bit 29 == ON; returns 0x00 when bit 29 == OFF):
 *   - Starview Master Leader (all Cauldron Lv.0..4) or Cauldron Lv.4: all valid slots.
 *   - Cauldron Lv.1/2/3: costQ*5 <= oppEffX5 + {-20, 0, +20} (min 1 cheapest slot).
 *   - Cauldron Lv.0 Standard Leader: 1 cheapest valid slot.
 *   - Cauldron Lv.0 Master Leader (other 7 cups): costQ*5 <= oppEffX5 (min 1 cheapest).
 *   - Leaders always take bitwise OR of Cauldron mask and Leader floor so raising
 *     Cauldron never reduces opponent passive count.
 *
 * Params:
 *   oppParty      - Opponent 6-mon roster.
 *   oppCount      - Valid count in oppParty (clamped to PARTY_SIZE).
 *   cauldronLevel - Fiend's Cauldron level [0..4].
 *   isLeader      - TRUE on Battle 7 (Colosseum Leader / Master Leader).
 *   isMaster      - TRUE on Master Rank (or Cauldron Lv.3+ Master Leader).
 *   isStarview    - TRUE in Starview Colosseum.
 * Returns:
 *   6-bit mask (bit i == 1 means oppParty[i] is passive-eligible).
 */
u8 CustomPassive_ComputeOppEligibleMask(const struct Pokemon *oppParty,
                                        u8 oppCount,
                                        u8 cauldronLevel,
                                        bool32 isLeader,
                                        bool32 isMaster,
                                        bool32 isStarview);

/*
 * Computes the 6-bit mask of player roster slots whose passive ability will be
 * active under bit 29, unlock state, and non-duplicate normal ability.
 *
 * Params:
 *   party - Player roster array.
 *   count - Valid count in party (clamped to PARTY_SIZE).
 * Returns:
 *   6-bit mask (bit i == 1 means party[i] has an active effective passive).
 */
u8 CustomPassive_ComputePlayerEligibleMask(const struct Pokemon *party, u8 count);

/*
 * Configures the active battle's remapped opponent party-slot passive eligibility
 * mask (persists across CustomPassive_ResetBattleState() until cleared at battle end).
 *
 * Params:
 *   mask     - Bit i == 1 means gEnemyParty[i] is eligible to activate its passive.
 *   enforced - TRUE inside Colosseum battles so opponent eligibility follows `mask`.
 */
void CustomPassive_SetBattleOppEligibleMask(u8 mask, bool32 enforced);

/*
 * Clears the battle-scoped opponent eligibility override back to unenforced (0).
 */
void CustomPassive_ClearBattleOppEligibleMask(void);

/*
 * Returns the active battle's remapped opponent eligibility mask.
 */
u8 CustomPassive_GetBattleOppEligibleMask(void);

/*
 * Reports whether battle-scoped opponent passive mask enforcement is active.
 */
bool32 CustomPassive_IsBattleOppMaskEnforced(void);

/*
 * Reports whether opponent party slot `partySlot` is eligible for passive activation
 * in the current battle (honors enforced mask in Colosseum, else all-unlocked mode).
 */
bool32 CustomPassive_IsOppPartySlotEligible(u8 partySlot);

/*
 * Reports whether an on-field battler is eligible to have a passive ability in the
 * current battle (used by HPT5/HPT8 to distinguish ineligible "—" from unrevealed).
 */
bool32 CustomPassive_IsBattlerPassiveEligible(enum BattlerId battler);

/*
 * Looks up a species' static passive ability from the ROM table independently
 * of the runtime toggle (used for previews, builders, and table invariant tests).
 *
 * Params:
 *   species - Species enum to query.
 * Returns:
 *   Assigned passive enum Ability, or ABILITY_NONE when species is SPECIES_NONE,
 *   SPECIES_EGG, >= NUM_SPECIES, or unassigned.
 */
enum Ability CustomPassive_GetSpeciesPassive(enum Species species);

/*
 * Resolves a species' effective passive ability under the active runtime toggle
 * and duplicate-suppression rule.
 *
 * Params:
 *   species       - Species enum to query.
 *   normalAbility - Pokemon's active normal/hidden ability slot.
 * Returns:
 *   Assigned passive ability when CustomPassive_IsEnabled() is TRUE and the
 *   passive is non-zero and distinct from normalAbility; otherwise ABILITY_NONE.
 */
enum Ability CustomPassive_GetEffectiveSpeciesPassive(enum Species species, enum Ability normalAbility);

/*
 * Resolves a party slot's effective passive ability honoring bit 29, side
 * eligibility (player per-species unlock vs opponent Colosseum Cauldron mask),
 * and duplicate suppression against normalAbility.
 *
 * Params:
 *   sideBattler   - Any battler belonging to the queried party's side.
 *   partyIndex    - Party slot index [0..PARTY_SIZE - 1].
 *   species       - Species in that party slot.
 *   normalAbility - Normal/hidden ability in that party slot.
 * Returns:
 *   Effective passive ability when enabled and eligible; otherwise ABILITY_NONE.
 */
enum Ability CustomPassive_GetPartySlotPassive(enum BattlerId sideBattler,
                                               u8 partyIndex,
                                               enum Species species,
                                               enum Ability normalAbility);

/*
 * Clears all battle-scoped active passive slots, opponent reveal records,
 * normal-only switch-in flags, and 2-pass state-machine counters.
 *
 * Postconditions:
 *   All activePassive[] slots are ABILITY_NONE and activeRevealedMask,
 *   partyRevealedPassive[][], normalOnlySwitchInMask, and passState[] are zeroed.
 */
void CustomPassive_ResetBattleState(void);

/*
 * Synchronizes a field battler slot's active passive from an explicit species
 * and resets that slot's per-field reveal flag.
 *
 * Params:
 *   battler - Target battler slot [0..MAX_BATTLERS_COUNT - 1].
 *   species - Species now occupying battler.
 * Postconditions:
 *   Out-of-range battler is a no-op. activeRevealedMask and
 *   normalOnlySwitchInMask bits for battler are cleared (partyRevealedPassive[]
 *   is preserved so matching passives stay revealed while form changes with a
 *   new passive ID strictly re-redact). activePassive stores
 *   CustomPassive_GetSpeciesPassive(species) when enabled, else ABILITY_NONE.
 */
void CustomPassive_SyncBattler(enum BattlerId battler, enum Species species);

/*
 * Synchronizes a field battler slot's active passive from gBattleMons[battler].species.
 *
 * Params:
 *   battler - Target battler slot [0..MAX_BATTLERS_COUNT - 1] (out-of-range is a no-op).
 * Preconditions:
 *   gBattleMons[battler].species reflects the active species on the field.
 */
void CustomPassive_SyncBattlerFromBattleMon(enum BattlerId battler);

/*
 * Copies an active battler's passive onto another battler (Transform / Imposter)
 * while clearing the destination's active reveal flag so opponent Transform
 * never prematurely discloses a copied passive.
 *
 * Params:
 *   dstBattler - Transforming battler slot.
 *   srcBattler - Target battler slot being copied.
 * Postconditions:
 *   Out-of-range indices are no-ops. activePassive[dstBattler] mirrors
 *   activePassive[srcBattler] and dstBattler's activeRevealedMask and
 *   normalOnlySwitchInMask bits are cleared.
 */
void CustomPassive_CopyBattler(enum BattlerId dstBattler, enum BattlerId srcBattler);

/*
 * Clears a battler's active passive slot and active reveal bit when leaving
 * the field (switch-out or faint), preserving partyRevealedPassive[][] history.
 *
 * Params:
 *   battler - Departing battler slot [0..MAX_BATTLERS_COUNT - 1].
 */
void CustomPassive_ClearBattler(enum BattlerId battler);

/*
 * Records a live public observation of battler's active passive ability.
 *
 * Params:
 *   battler - Observed battler slot [0..MAX_BATTLERS_COUNT - 1].
 * Postconditions:
 *   No-op when battler is out of range or activePassive[battler] is ABILITY_NONE.
 *   Sets activeRevealedMask bit for battler. When battler has a valid species,
 *   is not transformed, and is not disguised by opponent Illusion, stores the
 *   exact activePassive[battler] ID in partyRevealedPassive[trainer][partySlot]
 *   so bench recall preserves disclosure while form changes re-redact.
 */
void CustomPassive_MarkBattlerRevealed(enum BattlerId battler);

/*
 * Reports whether battler's passive ability is publicly disclosed to the player.
 *
 * Params:
 *   battler - Battler slot to inspect.
 * Returns:
 *   FALSE for out-of-range battlers. Player side returns TRUE whenever active.
 *   Opponent side returns FALSE while Illusion is active; otherwise TRUE if
 *   activeRevealedMask is set or (when untransformed and activePassive != NONE)
 *   partyRevealedPassive[trainer][partySlot] matches activePassive[battler].
 */
bool32 CustomPassive_IsBattlerRevealed(enum BattlerId battler);

/*
 * Resolves a battler's live combat passive ability, mirroring upstream
 * GetBattlerAbilityInternal() suppression, Mold Breaker, and Ability Shield rules.
 *
 * Params:
 *   battler           - Battler slot to query.
 *   ignoreMoldBreaker - TRUE to bypass attacker's moldBreakerActive check.
 *   noAbilityShield   - TRUE to ignore defender's HOLD_EFFECT_ABILITY_SHIELD.
 * Returns:
 *   Active passive enum Ability, or ABILITY_NONE when disabled, out of range,
 *   not on field, duplicate of gBattleMons[battler].ability, or suppressed by
 *   Gastro Acid / Neutralizing Gas / Mold Breaker.
 */
enum Ability CustomPassive_GetBattlerPassiveInternal(enum BattlerId battler,
                                                     bool32 ignoreMoldBreaker,
                                                     bool32 noAbilityShield);

/*
 * Convenience wrapper for CustomPassive_GetBattlerPassiveInternal(battler, FALSE, FALSE).
 *
 * Params:
 *   battler - Battler slot to query.
 * Returns:
 *   Active passive enum Ability or ABILITY_NONE.
 */
enum Ability CustomPassive_GetBattlerPassive(enum BattlerId battler);

/*
 * Checks whether battler currently possesses `ability` in either its normal
 * ability slot or its active passive slot (respecting Mold Breaker).
 *
 * Params:
 *   battler - Battler slot to query.
 *   ability - Ability to match (ABILITY_NONE always returns FALSE).
 * Returns:
 *   TRUE if GetBattlerAbility(battler) == ability or
 *   CustomPassive_GetBattlerPassive(battler) == ability; FALSE otherwise.
 */
bool32 CustomPassive_HasBattlerAbility(enum BattlerId battler, enum Ability ability);

/*
 * Checks whether battler currently possesses `ability` in either its normal
 * ability slot or its active passive slot, ignoring Mold Breaker.
 *
 * Params:
 *   battler - Battler slot to query.
 *   ability - Ability to match (ABILITY_NONE always returns FALSE).
 * Returns:
 *   TRUE if GetBattlerAbilityIgnoreMoldBreaker(battler) == ability or
 *   CustomPassive_GetBattlerPassiveInternal(battler, TRUE, FALSE) == ability.
 */
bool32 CustomPassive_HasBattlerAbilityIgnoreMoldBreaker(enum BattlerId battler, enum Ability ability);

/*
 * Returns the fair-play publicly visible passive ability of an on-field battler
 * for HD UI packets (HPT5, HPT8, HPT9).
 *
 * Params:
 *   battler - Battler slot to inspect.
 * Returns:
 *   Effective non-Mold-Breaker-broken passive for player battlers; for opponent
 *   battlers returns ABILITY_NONE unless revealed and not under Illusion.
 *   Always returns ABILITY_NONE when disabled or species is invalid.
 */
enum Ability CustomPassive_GetPublicBattlerPassive(enum BattlerId battler);

/*
 * Returns the fair-play observed passive ability of an on-field battler for
 * non-AI-aware AI queries (e.g. AI inspecting a player-side battler). Unlike
 * CustomPassive_GetPublicBattlerPassive() which always discloses the player's
 * own side for the player HUD, this strictly requires live observation on BOTH
 * sides and conceals active Illusion disguises and unrevealed form changes.
 *
 * Params:
 *   battler - Battler slot to inspect.
 * Returns:
 *   Effective unsuppressed passive when observed and not under Illusion;
 *   otherwise ABILITY_NONE.
 */
enum Ability CustomPassive_GetObservedBattlerPassive(enum BattlerId battler);

/*
 * Clears all AI per-turn passive cache slots, saved passives, activeMask, and
 * simulated-mode flags without mutating live battle passive state.
 *
 * Postconditions:
 *   gCustomPassiveAi is zero-initialized.
 */
void CustomPassive_AiResetTurn(void);

/*
 * Stores an AI-known passive ability for `battler` in the O(1) per-turn cache
 * and keeps gCustomPassiveAi.activeMask synchronized.
 *
 * Params:
 *   battler - Target battler slot [0..MAX_BATTLERS_COUNT - 1] (out-of-range is a no-op).
 *   passive - AI-known passive ability (ABILITY_NONE or invalid clears the slot).
 */
void CustomPassive_AiSetBattlerPassive(enum BattlerId battler, enum Ability passive);

/*
 * Marks or clears simulated switch-in evaluation mode for `battler` so
 * AI_DecideKnownPassiveForTurn() resolves passives from candidate species/item
 * without mutating live sPassiveBattle.
 *
 * Params:
 *   battler   - Target battler slot [0..MAX_BATTLERS_COUNT - 1] (out-of-range is a no-op).
 *   simulated - Non-zero enters simulated mode; zero restores normal mode.
 */
void CustomPassive_AiSetSimulatedMode(enum BattlerId battler, bool32 simulated);

/*
 * Resolves a simulated switch-in candidate's effective passive from its species,
 * normal ability, and held item while respecting Neutralizing Gas on any OTHER
 * alive battler unless protected by Ability Shield or cantBeSuppressed.
 *
 * Params:
 *   battler       - Field slot being simulated (skipped in Neutralizing Gas scan).
 *   species       - Candidate Pokemon species.
 *   normalAbility - Candidate Pokemon's normal ability for duplicate suppression.
 *   holdEffect    - Candidate Pokemon's held-item effect (checked for Ability Shield).
 * Returns:
 *   Resolved passive enum Ability, or ABILITY_NONE when disabled, duplicate, or suppressed.
 */
enum Ability CustomPassive_AiResolveSimulatedPassive(enum BattlerId battler,
                                                     enum Species species,
                                                     enum Ability normalAbility,
                                                     enum HoldEffect holdEffect);

/*
 * Snapshots `battler`'s cached AI passive before speculative battler mutation
 * (mirroring SaveBattlerData idempotency via savedValidMask).
 *
 * Params:
 *   battler - Battler slot [0..MAX_BATTLERS_COUNT - 1] (out-of-range is a no-op).
 */
void CustomPassive_AiSaveBattler(enum BattlerId battler);

/*
 * Restores `battler`'s cached AI passive saved by CustomPassive_AiSaveBattler()
 * and clears its savedValidMask bit (mirroring RestoreBattlerData).
 *
 * Params:
 *   battler - Battler slot [0..MAX_BATTLERS_COUNT - 1] (out-of-range is a no-op).
 */
void CustomPassive_AiRestoreBattler(enum BattlerId battler);

/*
 * Returns the fair-play publicly visible passive ability of a benched or fainted
 * opponent party slot for HPT9's opponent tracker.
 *
 * Params:
 *   trainer       - Opponent BattleTrainer index [0..MAX_BATTLE_TRAINERS - 1].
 *   partySlot     - Party slot index [0..PARTY_SIZE - 1].
 *   species       - Publicly observed species for that slot.
 *   normalAbility - Backing party mon's normal ability for duplicate suppression.
 * Returns:
 *   Effective passive ONLY when enabled, effective != ABILITY_NONE, and
 *   partyRevealedPassive[trainer][partySlot] matches effective (so form changes
 *   with a different passive remain redacted); otherwise ABILITY_NONE.
 */
enum Ability CustomPassive_GetPublicOppPartyPassive(enum BattleTrainer trainer,
                                                    u8 partySlot,
                                                    enum Species species,
                                                    enum Ability normalAbility);

/*
 * Reports whether `ability` represents a live passive-slot trigger for `battler`
 * rather than its normal ability slot (used by auto-reveal and popup guards so
 * passive activations reveal the passive without corrupting normal-ability ledgers).
 *
 * Params:
 *   battler - Battler slot whose ability triggered.
 *   ability - Ability ID being recorded or displayed.
 * Returns:
 *   TRUE iff toggle is active, battler is in range, ability != ABILITY_NONE,
 *   ability != gBattleMons[battler].ability, and ability matches
 *   CustomPassive_GetBattlerPassiveInternal(battler, TRUE, FALSE).
 */
bool32 CustomPassive_IsPassiveTrigger(enum BattlerId battler, enum Ability ability);

/*
 * Reads the current 2-pass state counter or bitmask for `slot`.
 *
 * Params:
 *   slot - State-machine slot [0..CUSTOM_PASSIVE_PASS_COUNT - 1].
 * Returns:
 *   Stored u8 pass state, or 0 when slot is out of range.
 */
u8 CustomPassive_GetPassState(enum CustomPassivePassSlot slot);

/*
 * Writes the 2-pass state counter or bitmask for `slot`.
 *
 * Params:
 *   slot  - State-machine slot [0..CUSTOM_PASSIVE_PASS_COUNT - 1].
 *   state - New pass counter/bitmask value (out-of-range slot is a no-op).
 */
void CustomPassive_SetPassState(enum CustomPassivePassSlot slot, u8 state);

/*
 * Resets all 2-pass state-machine counters and per-battler script pass masks
 * back to 0.
 *
 * Postconditions:
 *   All entries in passState[] and per-battler switchIn/weather/terrain pass
 *   masks are zeroed.
 */
void CustomPassive_ClearPassStates(void);

/*
 * Reports whether `battler` has a pending Pass 1 (passive) step in
 * BS_SwitchinAbilities, isolated per battler so nested switch-in scripts on
 * other battlers (e.g. weather -> Forecast -> form change) never collide.
 *
 * Params:
 *   battler - Battler slot [0..MAX_BATTLERS_COUNT - 1].
 * Returns:
 *   TRUE when battler's switch-in Pass 1 bit is set; FALSE when unset or out of range.
 */
bool32 CustomPassive_IsSwitchInPassPending(enum BattlerId battler);

/*
 * Sets or clears `battler`'s pending Pass 1 bit for BS_SwitchinAbilities.
 *
 * Params:
 *   battler - Battler slot [0..MAX_BATTLERS_COUNT - 1] (out-of-range is a no-op).
 *   pending - Non-zero sets bit; zero clears bit.
 */
void CustomPassive_SetSwitchInPassPending(enum BattlerId battler, bool32 pending);

/*
 * Atomically checks and clears `battler`'s direct Pass 1 pending bit for
 * BS_SwitchinAbilities (used when BS_JumpIfAbilityCantBeReactivated skips a
 * non-reactivatable normal ability while allowing a reactivatable passive).
 *
 * Params:
 *   battler - Battler slot [0..MAX_BATTLERS_COUNT - 1].
 * Returns:
 *   TRUE if battler's direct Pass 1 bit was set (and has now been cleared); FALSE otherwise.
 */
bool32 CustomPassive_ConsumeSwitchInPassPending(enum BattlerId battler);

/*
 * Pushes an active BS_SwitchinAbilities Pass 0 frame onto the battle-scoped
 * LIFO stack so nested BS_SwitchinAbilities calls (e.g. Drought -> Forecast ->
 * form change) cannot clobber the outer battler's identity or pass state even
 * when gBattleScripting.battler (BS_SCRIPTING) is overwritten by inner scripts.
 *
 * Params:
 *   battler         - Owning battler slot [0..MAX_BATTLERS_COUNT - 1].
 *   scriptStackSize - gBattleResources->battleScriptsStack->size at entry.
 * Returns:
 *   TRUE if pushed; FALSE if battler is out of range or the LIFO stack is full.
 */
bool32 CustomPassive_PushSwitchInPassFrame(enum BattlerId battler, u8 scriptStackSize);

/*
 * Pops the top BS_SwitchinAbilities LIFO frame iff its saved scriptStackSize
 * matches `scriptStackSize`, returning the owning battler to resume Pass 1.
 *
 * Params:
 *   scriptStackSize - Current gBattleResources->battleScriptsStack->size.
 *   outBattler      - Receives the owning battler ID when returning TRUE (may be NULL).
 * Returns:
 *   TRUE if the top frame matched and was popped; FALSE otherwise.
 */
bool32 CustomPassive_PopSwitchInPassFrame(u8 scriptStackSize, enum BattlerId *outBattler);

/*
 * Reports whether `battler` has a pending Pass 1 (passive) step in
 * BS_ActivateWeatherChangeAbilities, isolated per battler against nested calls.
 *
 * Params:
 *   battler - Battler slot [0..MAX_BATTLERS_COUNT - 1].
 * Returns:
 *   TRUE when battler's weather-change Pass 1 bit is set; FALSE otherwise.
 */
bool32 CustomPassive_IsWeatherPassPending(enum BattlerId battler);

/*
 * Sets or clears `battler`'s pending Pass 1 bit for BS_ActivateWeatherChangeAbilities.
 *
 * Params:
 *   battler - Battler slot [0..MAX_BATTLERS_COUNT - 1] (out-of-range is a no-op).
 *   pending - Non-zero sets bit; zero clears bit.
 */
void CustomPassive_SetWeatherPassPending(enum BattlerId battler, bool32 pending);

/*
 * Reports whether `battler` has a pending Pass 1 (passive) step in
 * BS_ActivateTerrainChangeAbilities, isolated per battler against nested calls.
 *
 * Params:
 *   battler - Battler slot [0..MAX_BATTLERS_COUNT - 1].
 * Returns:
 *   TRUE when battler's terrain-change Pass 1 bit is set; FALSE otherwise.
 */
bool32 CustomPassive_IsTerrainPassPending(enum BattlerId battler);

/*
 * Sets or clears `battler`'s pending Pass 1 bit for BS_ActivateTerrainChangeAbilities.
 *
 * Params:
 *   battler - Battler slot [0..MAX_BATTLERS_COUNT - 1] (out-of-range is a no-op).
 *   pending - Non-zero sets bit; zero clears bit.
 */
void CustomPassive_SetTerrainPassPending(enum BattlerId battler, bool32 pending);

/*
 * Marks `battler` so its next BS_SwitchinAbilities call runs normal-only
 * (used after normal-only ability overwrites such as Trace, Skill Swap, Worry
 * Seed, Simple Beam, Entrainment, Role Play, Receiver, or Wandering Spirit).
 *
 * Params:
 *   battler - Battler whose normal ability was just overwritten.
 */
void CustomPassive_MarkNormalOnlySwitchIn(enum BattlerId battler);

/*
 * Clears the normal-only switch-in marker for a single battler (e.g. on form
 * change, switch-in, Transform, or Ability Shield reactivation).
 *
 * Params:
 *   battler - Battler slot to clear.
 */
void CustomPassive_ClearNormalOnlySwitchIn(enum BattlerId battler);

/*
 * Atomically checks and clears `battler`'s normal-only switch-in marker.
 *
 * Params:
 *   battler - Battler slot entering BS_SwitchinAbilities.
 * Returns:
 *   TRUE if normal-only mode was pending (and has now been cleared); FALSE
 *   when BS_SwitchinAbilities should run full 2-pass (Normal -> Passive).
 */
bool32 CustomPassive_ConsumeNormalOnlySwitchIn(enum BattlerId battler);

#if TESTING
/*
 * Overrides a battler's active passive slot for deterministic unit and live
 * battle tests of ability combinations without altering ROM species tables.
 *
 * Params:
 *   battler - Target battler slot [0..MAX_BATTLERS_COUNT - 1] (out-of-range is a no-op).
 *   ability - Passive ability to assign (ABILITY_NONE clears the slot).
 * Postconditions:
 *   activePassive[battler] is set to ability and activeRevealedMask bit is cleared.
 */
void CustomPassive_SetBattlerPassiveForTest(enum BattlerId battler, enum Ability ability);

/*
 * Configures a test-only battle-start passive override applied once when
 * CustomPassive_SyncBattler() runs for `battler` while Passive Ability mode is ON.
 * Compiled only under TESTING=1 (0 B production EWRAM).
 */
void CustomPassive_SetBattleStartPassiveOverrideForTest(enum BattlerId battler, enum Ability ability);

/*
 * Clears all test-only battle-start passive overrides configured by
 * CustomPassive_SetBattleStartPassiveOverrideForTest().
 */
void CustomPassive_ClearBattleStartPassiveOverridesForTest(void);
#endif

/*
 * Checks whether `battler` possesses `targetAbility` in either its pre-resolved
 * `normalAbility` value or its live combat passive slot (respecting Mold Breaker).
 *
 * Params:
 *   battler       - Battler slot to query.
 *   normalAbility - Caller's already-resolved normal ability for battler.
 *   targetAbility - Ability to match (ABILITY_NONE always returns FALSE).
 * Returns:
 *   TRUE when normalAbility == targetAbility or passive == targetAbility; FALSE otherwise.
 */
static inline bool32 CustomPassive_HasAbility(enum BattlerId battler,
                                              enum Ability normalAbility,
                                              enum Ability targetAbility)
{
    // Never match ABILITY_NONE.
    if (targetAbility == ABILITY_NONE)
        return FALSE;

    // Short-circuit on normal ability hit without touching passive state.
    if (normalAbility == targetAbility)
        return TRUE;

    // Fast-exit when Passive Ability mode toggle is OFF.
    if (!CUSTOM_PASSIVE_IS_MAYBE_ON())
        return FALSE;

    // Check live combat passive ability.
    return CustomPassive_GetBattlerPassive(battler) == targetAbility;
}

/*
 * Checks whether `battler` possesses `targetAbility` in either `normalAbility`
 * or its live passive slot while ignoring Mold Breaker.
 *
 * Params:
 *   battler       - Battler slot to query.
 *   normalAbility - Caller's already-resolved normal ability for battler.
 *   targetAbility - Ability to match (ABILITY_NONE always returns FALSE).
 * Returns:
 *   TRUE when normalAbility == targetAbility or Mold-Breaker-ignored passive matches.
 */
static inline bool32 CustomPassive_HasAbilityIgnoreMoldBreaker(enum BattlerId battler,
                                                               enum Ability normalAbility,
                                                               enum Ability targetAbility)
{
    // Never match ABILITY_NONE.
    if (targetAbility == ABILITY_NONE)
        return FALSE;

    // Short-circuit on normal ability hit without touching passive state.
    if (normalAbility == targetAbility)
        return TRUE;

    // Fast-exit when Passive Ability mode toggle is OFF.
    if (!CUSTOM_PASSIVE_IS_MAYBE_ON())
        return FALSE;

    // Check passive ability while ignoring Mold Breaker.
    return CustomPassive_GetBattlerPassiveInternal(battler, TRUE, FALSE) == targetAbility;
}

/*
 * Returns `battler`'s active passive ability when distinct from `normalAbility`,
 * or ABILITY_NONE when the toggle is OFF, suppressed, absent, or duplicate.
 *
 * Params:
 *   battler       - Battler slot to query.
 *   normalAbility - Normal ability value already evaluated on pass 0.
 * Returns:
 *   Distinct live passive enum Ability for pass 1, or ABILITY_NONE.
 */
static inline enum Ability CustomPassive_GetSecondAbility(enum BattlerId battler,
                                                          enum Ability normalAbility)
{
    enum Ability passive;

    // Fast-exit when Passive Ability mode toggle is OFF.
    if (!CUSTOM_PASSIVE_IS_MAYBE_ON())
        return ABILITY_NONE;

    // Resolve live passive and suppress exact duplicates of normalAbility.
    passive = CustomPassive_GetBattlerPassive(battler);
    return (passive != normalAbility) ? passive : ABILITY_NONE;
}

/*
 * Returns `battler`'s second ability for damage/modifier calculations while
 * short-circuiting to ABILITY_NONE during AI scoring loops (`aiCalc == TRUE`)
 * to preserve AI thinking-time parity.
 *
 * Params:
 *   battler       - Battler slot to query.
 *   normalAbility - Normal ability value already evaluated on pass 0.
 *   aiCalc        - TRUE during AI speculative damage calculation.
 * Returns:
 *   Distinct live passive enum Ability in live combat, or ABILITY_NONE.
 */
static inline enum Ability CustomPassive_GetSecondAbilityForCalc(enum BattlerId battler,
                                                                 enum Ability normalAbility,
                                                                 bool32 aiCalc)
{
    // Skip passive lookup during AI scoring loops or when toggle is OFF.
    if (aiCalc || !CUSTOM_PASSIVE_IS_MAYBE_ON())
        return ABILITY_NONE;

    return CustomPassive_GetSecondAbility(battler, normalAbility);
}

/*
 * Reads `battler`'s O(1) AI-known passive ability from gCustomPassiveAi.
 * Leaf inline with zero cross-TU calls to avoid Thumb-1 spills in AI hot loops.
 *
 * Params:
 *   battler - Battler slot to query.
 * Returns:
 *   Cached AI passive enum Ability, or ABILITY_NONE when toggle is OFF,
 *   battler is out of range, or battler's activeMask bit is 0.
 */
static inline enum Ability CustomPassive_AiGetPassive(enum BattlerId battler)
{
    u32 idx = (u32)battler;

    // Single-byte fast exit: activeMask is invariantly 0 when bit 29 is OFF or no passives are cached.
    if (__builtin_expect(gCustomPassiveAi.activeMask == 0u, 1))
        return ABILITY_NONE;

    if (idx < MAX_BATTLERS_COUNT && (gCustomPassiveAi.activeMask & (1u << idx)) != 0u)
        return gCustomPassiveAi.passives[idx];

    return ABILITY_NONE;
}

/*
 * Reports whether any battler currently has a cached AI-known passive ability.
 *
 * Returns:
 *   TRUE when gCustomPassiveAi.activeMask is non-zero.
 */
static inline bool32 CustomPassive_AiHasActivePassives(void)
{
    return __builtin_expect(gCustomPassiveAi.activeMask != 0u, 0);
}

/*
 * Reports whether `battler` is currently in AI simulated switch-in mode.
 *
 * Params:
 *   battler - Battler slot to inspect.
 * Returns:
 *   TRUE when battler is in range and its simulatedMask bit (4 + battler) is set.
 */
static inline bool32 CustomPassive_AiIsSimulatedMode(enum BattlerId battler)
{
    if ((u32)battler >= MAX_BATTLERS_COUNT)
        return FALSE;

    return (gCustomPassiveAi.flags & (1u << (4u + battler))) != 0u;
}

/*
 * Out-of-line slow paths for 3-state CustomPassive_*Query*() helpers so hot
 * battle functions avoid Thumb-1 code bloat and register spills when queryMode
 * is PASSIVE_QUERY_NONE.
 */
enum Ability CustomPassive_GetQueryPassiveSlow(enum BattlerId battler,
                                               enum Ability normalAbility,
                                               u32 queryMode);
enum Ability CustomPassive_GetQueryPassiveIgnoreMoldBreakerSlow(enum BattlerId battler,
                                                                enum Ability normalAbility,
                                                                u32 queryMode);
bool32 CustomPassive_HasQueryAbilitySlow(enum BattlerId battler,
                                         enum Ability normalAbility,
                                         enum Ability targetAbility,
                                         u32 queryMode);

/*
 * Leaf AI-only ability match checking normalAbility then gCustomPassiveAi
 * without live-combat branches or function calls.
 *
 * Params:
 *   battler       - Battler slot to query.
 *   normalAbility - AI's already-resolved normal ability for battler.
 *   targetAbility - Ability to match (ABILITY_NONE always returns FALSE).
 * Returns:
 *   TRUE when normalAbility or AI-cached passive matches targetAbility.
 */
static inline bool32 CustomPassive_AiHasAbility(enum BattlerId battler,
                                                enum Ability normalAbility,
                                                enum Ability targetAbility)
{
    if (normalAbility == targetAbility)
        return targetAbility != ABILITY_NONE;

    if (__builtin_expect(gCustomPassiveAi.activeMask == 0u, 1))
        return FALSE;

    if (targetAbility == ABILITY_NONE)
        return FALSE;

    return CustomPassive_AiGetPassive(battler) == targetAbility;
}

/*
 * Resolves `battler`'s distinct passive ability according to 3-state `queryMode`.
 *
 * Params:
 *   battler       - Battler slot to query.
 *   normalAbility - Already-resolved normal ability for duplicate suppression.
 *   queryMode     - PASSIVE_QUERY_NONE (0), PASSIVE_QUERY_LIVE (1), or PASSIVE_QUERY_AI (2).
 * Returns:
 *   Distinct passive enum Ability for the requested mode, or ABILITY_NONE.
 */
static inline enum Ability CustomPassive_GetQueryPassive(enum BattlerId battler,
                                                         enum Ability normalAbility,
                                                         u32 queryMode)
{
    // Fast-exit when passive queries are disabled.
    if (__builtin_expect(queryMode == PASSIVE_QUERY_NONE, 1))
        return ABILITY_NONE;

    return CustomPassive_GetQueryPassiveSlow(battler, normalAbility, queryMode);
}

/*
 * Resolves `battler`'s distinct passive ability according to `queryMode` while
 * ignoring transient Mold Breaker in live mode.
 *
 * Params:
 *   battler       - Battler slot to query.
 *   normalAbility - Already-resolved normal ability for duplicate suppression.
 *   queryMode     - PASSIVE_QUERY_NONE (0), PASSIVE_QUERY_LIVE (1), or PASSIVE_QUERY_AI (2).
 * Returns:
 *   Distinct passive enum Ability, or ABILITY_NONE.
 */
static inline enum Ability CustomPassive_GetQueryPassiveIgnoreMoldBreaker(enum BattlerId battler,
                                                                          enum Ability normalAbility,
                                                                          u32 queryMode)
{
    // Fast-exit when passive queries are disabled.
    if (__builtin_expect(queryMode == PASSIVE_QUERY_NONE, 1))
        return ABILITY_NONE;

    return CustomPassive_GetQueryPassiveIgnoreMoldBreakerSlow(battler, normalAbility, queryMode);
}

/*
 * Checks whether `battler` has `targetAbility` in either `normalAbility` or its
 * passive slot under `queryMode` (0 = NONE, 1 = LIVE, 2 = AI).
 *
 * Params:
 *   battler       - Battler slot to query.
 *   normalAbility - Caller's already-resolved normal ability for battler.
 *   targetAbility - Ability to match (ABILITY_NONE always returns FALSE).
 *   queryMode     - PASSIVE_QUERY_NONE, PASSIVE_QUERY_LIVE, or PASSIVE_QUERY_AI.
 * Returns:
 *   TRUE when normalAbility matches or queryMode passive matches; FALSE otherwise.
 */
static inline bool32 CustomPassive_HasQueryAbility(enum BattlerId battler,
                                                   enum Ability normalAbility,
                                                   enum Ability targetAbility,
                                                   u32 queryMode)
{
    // Short-circuit on normal ability hit without touching passive state.
    if (normalAbility == targetAbility)
        return targetAbility != ABILITY_NONE;

    // Fast-exit when passive queries are disabled.
    if (__builtin_expect(queryMode == PASSIVE_QUERY_NONE, 1))
        return FALSE;

    return CustomPassive_HasQueryAbilitySlow(battler, normalAbility, targetAbility, queryMode);
}

/*
 * Multiplies two UQ4.12 fixed-point modifiers with the exact half-up rounding
 * of uq4_12_multiply() while clamping saturated products cleanly to 0xFFFFu so
 * stacked normal + passive multipliers never wrap around.
 *
 * Preconditions:
 *   a, b <= 0xFFFFu (max UQ4.12 value ~15.99975x; 0xFFFFu * 0xFFFFu + 0x800u =
 *   0xFFFE0801u fits in u32 without 64-bit arithmetic on ARM7TDMI).
 * Params:
 *   a - First UQ4.12 modifier.
 *   b - Second UQ4.12 modifier.
 * Returns:
 *   Rounded UQ4.12 product clamped to [0..0xFFFFu].
 */
static inline uq4_12_t CustomPassive_SafeUq412Multiply(uq4_12_t a, uq4_12_t b)
{
    u32 product = ((u32)a * (u32)b + UQ_4_12_ROUND) >> UQ_4_12_SHIFT;

    // Clamp overflow above max 16-bit UQ4.12 range (~15.99975x).
    return (product > 0xFFFFu) ? 0xFFFFu : product;
}

/*
 * Multiplies two UQ4.12 fixed-point modifiers with the exact half-down rounding
 * of uq4_12_multiply_half_down() while clamping saturated products cleanly to
 * 0xFFFFu so stacked normal + passive multipliers never wrap around.
 *
 * Preconditions:
 *   a, b <= 0xFFFFu (0xFFFFu * 0xFFFFu + 0x7FFu fits in u32 on ARM7TDMI).
 * Params:
 *   a - First UQ4.12 modifier.
 *   b - Second UQ4.12 modifier.
 * Returns:
 *   Half-down rounded UQ4.12 product clamped to [0..0xFFFFu].
 */
static inline uq4_12_t CustomPassive_SafeUq412MultiplyHalfDown(uq4_12_t a, uq4_12_t b)
{
    u32 product = ((u32)a * (u32)b + UQ_4_12_ROUND - 1u) >> UQ_4_12_SHIFT;

    // Clamp overflow above max 16-bit UQ4.12 range (~15.99975x).
    return (product > 0xFFFFu) ? 0xFFFFu : product;
}

#else

#define CUSTOM_PASSIVE_IS_MAYBE_ON() (FALSE)
#define CUSTOM_PASSIVE_AI_QUERY() (PASSIVE_QUERY_NONE)

static inline bool32 CustomPassive_IsEnabled(void)
{
    return FALSE;
}

static inline void CustomPassive_SetEnabled(bool32 enabled)
{
    (void)enabled;
}

static inline bool32 CustomPassive_IsAllUnlockedMode(void)
{
    return FALSE;
}

static inline void CustomPassive_SetAllUnlockedMode(bool32 enabled)
{
    (void)enabled;
}

static inline u8 CustomPassive_GetRequiredExp(enum Species species)
{
    (void)species;
    return 0;
}

static inline u8 CustomPassive_GetSpeciesExp(enum Species species)
{
    (void)species;
    return 0;
}

static inline void CustomPassive_SetSpeciesExp(enum Species species, u8 exp)
{
    (void)species;
    (void)exp;
}

static inline bool32 CustomPassive_IsSpeciesUnlocked(enum Species species)
{
    (void)species;
    return FALSE;
}

static inline bool32 CustomPassive_AddSpeciesExp(enum Species species,
                                                 u8 delta,
                                                 u8 *outPrevExp,
                                                 u8 *outNewExp,
                                                 bool32 *outJustUnlocked)
{
    (void)species;
    (void)delta;
    if (outPrevExp != NULL)
        *outPrevExp = 0;
    if (outNewExp != NULL)
        *outNewExp = 0;
    if (outJustUnlocked != NULL)
        *outJustUnlocked = FALSE;
    return FALSE;
}

static inline enum Ability CustomPassive_GetPlayerEffectiveSpeciesPassive(enum Species species, enum Ability normalAbility)
{
    (void)species;
    (void)normalAbility;
    return ABILITY_NONE;
}

static inline u16 CustomPassive_CalcPartyEffCostX5(const struct Pokemon *party, u8 partyCount)
{
    (void)party;
    (void)partyCount;
    return 0;
}

static inline u8 CustomPassive_CalcExpGain(u16 myEffX5, u16 oppEffX5, u8 cauldronMultQ)
{
    (void)myEffX5;
    (void)oppEffX5;
    (void)cauldronMultQ;
    return 0;
}

static inline u8 CustomPassive_ComputeOppEligibleMask(const struct Pokemon *oppParty,
                                                      u8 oppCount,
                                                      u8 cauldronLevel,
                                                      bool32 isLeader,
                                                      bool32 isMaster,
                                                      bool32 isStarview)
{
    (void)oppParty;
    (void)oppCount;
    (void)cauldronLevel;
    (void)isLeader;
    (void)isMaster;
    (void)isStarview;
    return 0;
}

static inline u8 CustomPassive_ComputePlayerEligibleMask(const struct Pokemon *party, u8 count)
{
    (void)party;
    (void)count;
    return 0;
}

static inline void CustomPassive_SetBattleOppEligibleMask(u8 mask, bool32 enforced)
{
    (void)mask;
    (void)enforced;
}

static inline void CustomPassive_ClearBattleOppEligibleMask(void)
{
}

static inline u8 CustomPassive_GetBattleOppEligibleMask(void)
{
    return 0;
}

static inline bool32 CustomPassive_IsBattleOppMaskEnforced(void)
{
    return FALSE;
}

static inline bool32 CustomPassive_IsOppPartySlotEligible(u8 partySlot)
{
    (void)partySlot;
    return FALSE;
}

static inline bool32 CustomPassive_IsBattlerPassiveEligible(enum BattlerId battler)
{
    (void)battler;
    return FALSE;
}

static inline enum Ability CustomPassive_GetSpeciesPassive(enum Species species)
{
    (void)species;
    return ABILITY_NONE;
}

static inline enum Ability CustomPassive_GetEffectiveSpeciesPassive(enum Species species, enum Ability normalAbility)
{
    (void)species;
    (void)normalAbility;
    return ABILITY_NONE;
}

static inline void CustomPassive_ResetBattleState(void)
{
}

static inline void CustomPassive_SyncBattler(enum BattlerId battler, enum Species species)
{
    (void)battler;
    (void)species;
}

static inline void CustomPassive_SyncBattlerFromBattleMon(enum BattlerId battler)
{
    (void)battler;
}

static inline void CustomPassive_CopyBattler(enum BattlerId dstBattler, enum BattlerId srcBattler)
{
    (void)dstBattler;
    (void)srcBattler;
}

static inline void CustomPassive_ClearBattler(enum BattlerId battler)
{
    (void)battler;
}

static inline void CustomPassive_MarkBattlerRevealed(enum BattlerId battler)
{
    (void)battler;
}

static inline bool32 CustomPassive_IsBattlerRevealed(enum BattlerId battler)
{
    (void)battler;
    return FALSE;
}

static inline enum Ability CustomPassive_GetBattlerPassiveInternal(enum BattlerId battler,
                                                                   bool32 ignoreMoldBreaker,
                                                                   bool32 noAbilityShield)
{
    (void)battler;
    (void)ignoreMoldBreaker;
    (void)noAbilityShield;
    return ABILITY_NONE;
}

static inline enum Ability CustomPassive_GetBattlerPassive(enum BattlerId battler)
{
    (void)battler;
    return ABILITY_NONE;
}

static inline bool32 CustomPassive_HasBattlerAbility(enum BattlerId battler, enum Ability ability)
{
    (void)battler;
    (void)ability;
    return FALSE;
}

static inline bool32 CustomPassive_HasBattlerAbilityIgnoreMoldBreaker(enum BattlerId battler, enum Ability ability)
{
    (void)battler;
    (void)ability;
    return FALSE;
}

static inline enum Ability CustomPassive_GetPublicBattlerPassive(enum BattlerId battler)
{
    (void)battler;
    return ABILITY_NONE;
}

static inline enum Ability CustomPassive_GetObservedBattlerPassive(enum BattlerId battler)
{
    (void)battler;
    return ABILITY_NONE;
}

static inline void CustomPassive_AiResetTurn(void)
{
}

static inline enum Ability CustomPassive_AiGetPassive(enum BattlerId battler)
{
    (void)battler;
    return ABILITY_NONE;
}

static inline bool32 CustomPassive_AiHasActivePassives(void)
{
    return FALSE;
}

static inline void CustomPassive_AiSetBattlerPassive(enum BattlerId battler, enum Ability passive)
{
    (void)battler;
    (void)passive;
}

static inline void CustomPassive_AiSetSimulatedMode(enum BattlerId battler, bool32 simulated)
{
    (void)battler;
    (void)simulated;
}

static inline bool32 CustomPassive_AiIsSimulatedMode(enum BattlerId battler)
{
    (void)battler;
    return FALSE;
}

static inline enum Ability CustomPassive_AiResolveSimulatedPassive(enum BattlerId battler,
                                                                   enum Species species,
                                                                   enum Ability normalAbility,
                                                                   enum HoldEffect holdEffect)
{
    (void)battler;
    (void)species;
    (void)normalAbility;
    (void)holdEffect;
    return ABILITY_NONE;
}

static inline void CustomPassive_AiSaveBattler(enum BattlerId battler)
{
    (void)battler;
}

static inline void CustomPassive_AiRestoreBattler(enum BattlerId battler)
{
    (void)battler;
}

static inline enum Ability CustomPassive_GetPublicOppPartyPassive(enum BattleTrainer trainer,
                                                                  u8 partySlot,
                                                                  enum Species species,
                                                                  enum Ability normalAbility)
{
    (void)trainer;
    (void)partySlot;
    (void)species;
    (void)normalAbility;
    return ABILITY_NONE;
}

static inline enum Ability CustomPassive_GetPartySlotPassive(enum BattlerId sideBattler,
                                                             u8 partyIndex,
                                                             enum Species species,
                                                             enum Ability normalAbility)
{
    (void)sideBattler;
    (void)partyIndex;
    (void)species;
    (void)normalAbility;
    return ABILITY_NONE;
}

static inline bool32 CustomPassive_IsPassiveTrigger(enum BattlerId battler, enum Ability ability)
{
    (void)battler;
    (void)ability;
    return FALSE;
}

static inline u8 CustomPassive_GetPassState(enum CustomPassivePassSlot slot)
{
    (void)slot;
    return 0;
}

static inline void CustomPassive_SetPassState(enum CustomPassivePassSlot slot, u8 state)
{
    (void)slot;
    (void)state;
}

static inline void CustomPassive_ClearPassStates(void)
{
}

static inline bool32 CustomPassive_IsSwitchInPassPending(enum BattlerId battler)
{
    (void)battler;
    return FALSE;
}

static inline void CustomPassive_SetSwitchInPassPending(enum BattlerId battler, bool32 pending)
{
    (void)battler;
    (void)pending;
}

static inline bool32 CustomPassive_ConsumeSwitchInPassPending(enum BattlerId battler)
{
    (void)battler;
    return FALSE;
}

static inline bool32 CustomPassive_PushSwitchInPassFrame(enum BattlerId battler, u8 scriptStackSize)
{
    (void)battler;
    (void)scriptStackSize;
    return FALSE;
}

static inline bool32 CustomPassive_PopSwitchInPassFrame(u8 scriptStackSize, enum BattlerId *outBattler)
{
    (void)scriptStackSize;
    (void)outBattler;
    return FALSE;
}

static inline bool32 CustomPassive_IsWeatherPassPending(enum BattlerId battler)
{
    (void)battler;
    return FALSE;
}

static inline void CustomPassive_SetWeatherPassPending(enum BattlerId battler, bool32 pending)
{
    (void)battler;
    (void)pending;
}

static inline bool32 CustomPassive_IsTerrainPassPending(enum BattlerId battler)
{
    (void)battler;
    return FALSE;
}

static inline void CustomPassive_SetTerrainPassPending(enum BattlerId battler, bool32 pending)
{
    (void)battler;
    (void)pending;
}

static inline void CustomPassive_MarkNormalOnlySwitchIn(enum BattlerId battler)
{
    (void)battler;
}

static inline void CustomPassive_ClearNormalOnlySwitchIn(enum BattlerId battler)
{
    (void)battler;
}

static inline bool32 CustomPassive_ConsumeNormalOnlySwitchIn(enum BattlerId battler)
{
    (void)battler;
    return FALSE;
}

#if TESTING
static inline void CustomPassive_SetBattlerPassiveForTest(enum BattlerId battler, enum Ability ability)
{
    (void)battler;
    (void)ability;
}

static inline void CustomPassive_SetBattleStartPassiveOverrideForTest(enum BattlerId battler, enum Ability ability)
{
    (void)battler;
    (void)ability;
}

static inline void CustomPassive_ClearBattleStartPassiveOverridesForTest(void)
{
}
#endif

static inline bool32 CustomPassive_HasAbility(enum BattlerId battler,
                                              enum Ability normalAbility,
                                              enum Ability targetAbility)
{
    (void)battler;
    return targetAbility != ABILITY_NONE && normalAbility == targetAbility;
}

static inline bool32 CustomPassive_HasAbilityIgnoreMoldBreaker(enum BattlerId battler,
                                                               enum Ability normalAbility,
                                                               enum Ability targetAbility)
{
    (void)battler;
    return targetAbility != ABILITY_NONE && normalAbility == targetAbility;
}

static inline enum Ability CustomPassive_GetSecondAbility(enum BattlerId battler,
                                                          enum Ability normalAbility)
{
    (void)battler;
    (void)normalAbility;
    return ABILITY_NONE;
}

static inline enum Ability CustomPassive_GetSecondAbilityForCalc(enum BattlerId battler,
                                                                 enum Ability normalAbility,
                                                                 bool32 aiCalc)
{
    (void)battler;
    (void)normalAbility;
    (void)aiCalc;
    return ABILITY_NONE;
}

static inline enum Ability CustomPassive_GetQueryPassive(enum BattlerId battler,
                                                         enum Ability normalAbility,
                                                         u32 queryMode)
{
    (void)battler;
    (void)normalAbility;
    (void)queryMode;
    return ABILITY_NONE;
}

static inline enum Ability CustomPassive_GetQueryPassiveIgnoreMoldBreaker(enum BattlerId battler,
                                                                          enum Ability normalAbility,
                                                                          u32 queryMode)
{
    (void)battler;
    (void)normalAbility;
    (void)queryMode;
    return ABILITY_NONE;
}

static inline bool32 CustomPassive_HasQueryAbility(enum BattlerId battler,
                                                   enum Ability normalAbility,
                                                   enum Ability targetAbility,
                                                   u32 queryMode)
{
    (void)battler;
    (void)queryMode;
    return targetAbility != ABILITY_NONE && normalAbility == targetAbility;
}

static inline bool32 CustomPassive_AiHasAbility(enum BattlerId battler,
                                                enum Ability normalAbility,
                                                enum Ability targetAbility)
{
    (void)battler;
    return targetAbility != ABILITY_NONE && normalAbility == targetAbility;
}

static inline uq4_12_t CustomPassive_SafeUq412Multiply(uq4_12_t a, uq4_12_t b)
{
    u32 product = ((u32)a * (u32)b + UQ_4_12_ROUND) >> UQ_4_12_SHIFT;
    return (product > 0xFFFFu) ? 0xFFFFu : product;
}

static inline uq4_12_t CustomPassive_SafeUq412MultiplyHalfDown(uq4_12_t a, uq4_12_t b)
{
    u32 product = ((u32)a * (u32)b + UQ_4_12_ROUND - 1u) >> UQ_4_12_SHIFT;
    return (product > 0xFFFFu) ? 0xFFFFu : product;
}

#endif // CUSTOM_PASSIVE_ABILITY

#endif // GUARD_CUSTOM_PASSIVE_H

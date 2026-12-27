#ifndef GUARD_CUSTOM_PASSIVE_H
#define GUARD_CUSTOM_PASSIVE_H

#include "global.h"
#include "fpmath.h"
#include "constants/abilities.h"
#include "constants/battle.h"
#include "constants/species.h"
#include "custom/save_data.h"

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

#if CUSTOM_PASSIVE_ABILITY
extern struct SaveBlock3 gSaveblock3;

/*
 * Cheap inline branch hint for hot battle lifecycle hooks so the default OFF
 * state exits without cross-TU calls, pointer indirection, or SaveBlock header
 * reads. Callees always verify CustomSave_IsValid() via CustomPassive_IsEnabled().
 */
#define CUSTOM_PASSIVE_IS_MAYBE_ON() \
    (__builtin_expect((gSaveblock3.custom.customFlags[3] & (1u << (CUSTOM_SAVE_FLAG_PASSIVE_ABILITY_ON - 24u))) != 0u, 0))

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

static inline bool32 CustomPassive_IsEnabled(void)
{
    return FALSE;
}

static inline void CustomPassive_SetEnabled(bool32 enabled)
{
    (void)enabled;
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

#ifndef GUARD_CUSTOM_PASSIVE_H
#define GUARD_CUSTOM_PASSIVE_H

#include "global.h"
#include "constants/abilities.h"
#include "constants/battle.h"
#include "constants/species.h"
#include "custom/save_data.h"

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
 * Clears all battle-scoped active passive slots and opponent reveal bitmasks.
 *
 * Postconditions:
 *   All activePassive[] slots are ABILITY_NONE and both activeRevealedMask and
 *   partyRevealedMask[] are zeroed.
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
 *   Out-of-range battler is a no-op. activeRevealedMask bit for battler is
 *   cleared (partyRevealedMask[] is preserved for bench recall). activePassive
 *   stores CustomPassive_GetSpeciesPassive(species) when enabled, else ABILITY_NONE.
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
 *   activePassive[srcBattler] and dstBattler's activeRevealedMask bit is cleared.
 */
void CustomPassive_CopyBattler(enum BattlerId dstBattler, enum BattlerId srcBattler);

/*
 * Clears a battler's active passive slot and active reveal bit when leaving
 * the field (switch-out or faint), preserving partyRevealedMask[] history.
 *
 * Params:
 *   battler - Departing battler slot [0..MAX_BATTLERS_COUNT - 1].
 */
void CustomPassive_ClearBattler(enum BattlerId battler);

/*
 * Records a live public observation of battler's passive ability.
 *
 * Params:
 *   battler - Observed battler slot [0..MAX_BATTLERS_COUNT - 1].
 * Postconditions:
 *   Sets activeRevealedMask bit for battler. When battler has a valid species,
 *   is not transformed, and is not disguised by opponent Illusion, also persists
 *   the reveal bit into partyRevealedMask[trainer] for bench recall.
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
 *   activeRevealedMask is set or (when untransformed) partyRevealedMask is set.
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
 *   Effective passive ONLY when enabled and partyRevealedMask[trainer] has bit
 *   partySlot set; otherwise ABILITY_NONE.
 */
enum Ability CustomPassive_GetPublicOppPartyPassive(enum BattleTrainer trainer,
                                                    u8 partySlot,
                                                    enum Species species,
                                                    enum Ability normalAbility);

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

#endif // CUSTOM_PASSIVE_ABILITY

#endif // GUARD_CUSTOM_PASSIVE_H

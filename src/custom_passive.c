#include "global.h"
#include "battle.h"
#include "battle_controllers.h"
#include "battle_util.h"
#include "item.h"
#include "constants/abilities.h"
#include "constants/battle.h"
#include "constants/hold_effects.h"
#include "constants/species.h"
#include "custom/passive.h"
#include "custom/save_data.h"

#if CUSTOM_PASSIVE_ABILITY

#include "data/custom/generated_passive.h"

/*
 * Compact battle-scoped passive ability state kept strictly <= 24 B in EWRAM
 * (14 B on ARM7TDMI: 8 B active slots + 1 B active reveal mask + 4 B party masks + 1 B pad).
 * Static per-species passive assignments live exclusively in .rodata (0 B EWRAM).
 */
struct CustomPassiveBattleState
{
    u16 activePassive[MAX_BATTLERS_COUNT];     /* Active passive per field slot (ABILITY_NONE when empty) */
    u8 activeRevealedMask;                     /* Bit b == 1 when battler b's passive was observed on field */
    u8 partyRevealedMask[MAX_BATTLE_TRAINERS]; /* Bit s == 1 when trainer's party slot s passive was observed */
};

STATIC_ASSERT(sizeof(struct CustomPassiveBattleState) <= 24, CustomPassiveBattleStateEwramBudget);

static EWRAM_DATA struct CustomPassiveBattleState sPassiveBattle = {0};

/*
 * Checks whether an opponent battler is currently disguised by Illusion without
 * dereferencing a NULL gBattleStruct in synthetic unit tests.
 *
 * Params:
 *   battler - Battler slot to inspect.
 * Returns:
 *   TRUE only when battler is on B_SIDE_OPPONENT and Illusion is active.
 */
static bool32 IsOpponentIllusionActive(enum BattlerId battler)
{
    // Guard out-of-range battler, missing battle struct, or player-side battler.
    if (gBattleStruct == NULL || (u32)battler >= MAX_BATTLERS_COUNT)
        return FALSE;
    if (GetBattlerSide(battler) != B_SIDE_OPPONENT)
        return FALSE;

    // Fast path when Illusion state has already been resolved by battle intro/switch-in.
    if (gBattleStruct->illusion[battler].state == ILLUSION_ON)
        return gBattleStruct->illusion[battler].mon != NULL;
    if (gBattleStruct->illusion[battler].state == ILLUSION_OFF)
        return FALSE;

    // Resolve lazy ILLUSION_NOT_SET only when party indices are in range.
    if (gBattlerPartyIndexes[battler] < PARTY_SIZE && GetBattlerTrainer(battler) < MAX_BATTLE_TRAINERS)
        return GetIllusionMonPtr(battler) != NULL;

    return FALSE;
}

/*
 * Evaluates whether the attacker's Mold Breaker state can break through a
 * defender's passive ability, checking gAbilitiesInfo[passive].breakable on the
 * passive itself rather than gBattleMons[battlerDef].ability.
 *
 * Params:
 *   battlerAtk        - Acting attacker battler.
 *   battlerDef        - Defender battler whose passive is being queried.
 *   passive           - Valid passive ability ID on battlerDef.
 *   hasAbilityShield  - TRUE if battlerDef is protected by Ability Shield.
 *   ignoreMoldBreaker - TRUE if caller explicitly bypasses Mold Breaker.
 * Returns:
 *   TRUE iff Mold Breaker is active and passive is marked breakable.
 */
static bool32 CanBreakThroughPassive(enum BattlerId battlerAtk,
                                     enum BattlerId battlerDef,
                                     enum Ability passive,
                                     bool32 hasAbilityShield,
                                     bool32 ignoreMoldBreaker)
{
    // Ability Shield, explicit bypass, self-targeting, or absent battle struct cannot be broken.
    if (hasAbilityShield || ignoreMoldBreaker || battlerDef == battlerAtk || gBattleStruct == NULL)
        return FALSE;

    // Mirror upstream CanBreakThroughAbility() using the passive's own breakable flag.
    return gBattleStruct->moldBreakerActive && gAbilitiesInfo[passive].breakable;
}

/*
 * Checks whether battler currently benefits from HOLD_EFFECT_ABILITY_SHIELD,
 * falling back cleanly to direct held-item inspection when gBattleStruct == NULL.
 *
 * Params:
 *   battler         - Battler slot to inspect.
 *   noAbilityShield - TRUE to bypass Ability Shield completely.
 * Returns:
 *   TRUE when Ability Shield is active and not suppressed by Embargo/Magic Room.
 */
static bool32 BattlerHasAbilityShield(enum BattlerId battler, bool32 noAbilityShield)
{
    // Skip item check when caller requests Ability Shield bypass.
    if (noAbilityShield)
        return FALSE;

    // Use upstream hold-effect helper whenever battle struct is allocated.
    if (gBattleStruct != NULL)
        return GetBattlerHoldEffectIgnoreAbility(battler) == HOLD_EFFECT_ABILITY_SHIELD;

    // Synthetic unit-test fallback without gBattleStruct: still honor Embargo and Magic Room.
    if (gBattleMons[battler].volatiles.embargoTimer || (gFieldStatuses & STATUS_FIELD_MAGIC_ROOM))
        return FALSE;

    return GetItemHoldEffect(gBattleMons[battler].item) == HOLD_EFFECT_ABILITY_SHIELD;
}

bool32 CustomPassive_IsEnabled(void)
{
    // Fail closed when SaveBlock3 pointer or custom header is invalid.
    if (gSaveBlock3Ptr == NULL || !CustomSave_IsValid())
        return FALSE;

    // Return persistent SaveBlock3 customFlags bit 29 state.
    return CustomSave_GetFlag(CUSTOM_SAVE_FLAG_PASSIVE_ABILITY_ON);
}

void CustomPassive_SetEnabled(bool32 enabled)
{
    // Guard against uninitialized SaveBlock3 pointer.
    if (gSaveBlock3Ptr == NULL)
        return;

    // Ensure a valid CustomSaveData header exists before mutating bit 29.
    if (!CustomSave_IsValid())
        CustomSave_InitDefaults();

    // Mutate only bit 29 so balance bits 24..28 and other flags remain untouched.
    if (enabled)
        CustomSave_SetFlag(CUSTOM_SAVE_FLAG_PASSIVE_ABILITY_ON);
    else
        CustomSave_ClearFlag(CUSTOM_SAVE_FLAG_PASSIVE_ABILITY_ON);
}

enum Ability CustomPassive_GetSpeciesPassive(enum Species species)
{
    // Reject sentinel and out-of-range species IDs (including SPECIES_EGG == NUM_SPECIES).
    if (species == SPECIES_NONE || (u32)species >= NUM_SPECIES)
        return ABILITY_NONE;

    // Read directly from .rodata table regardless of runtime toggle.
    return (enum Ability)gCustomSpeciesPassiveAbility[species];
}

enum Ability CustomPassive_GetEffectiveSpeciesPassive(enum Species species, enum Ability normalAbility)
{
    enum Ability passive;

    // Short-circuit to ABILITY_NONE when runtime toggle is OFF.
    if (!CustomPassive_IsEnabled())
        return ABILITY_NONE;

    // Resolve ROM passive and suppress exact duplicates of the normal ability slot.
    passive = CustomPassive_GetSpeciesPassive(species);
    if (passive == ABILITY_NONE || passive == normalAbility)
        return ABILITY_NONE;

    return passive;
}

void CustomPassive_ResetBattleState(void)
{
    // Zero all active passive slots and active/party reveal bitmasks.
    memset(&sPassiveBattle, 0, sizeof(sPassiveBattle));
}

void CustomPassive_SyncBattler(enum BattlerId battler, enum Species species)
{
    // Reject out-of-range battler indices.
    if ((u32)battler >= MAX_BATTLERS_COUNT)
        return;

    // Reset per-field reveal state while preserving partyRevealedMask for bench recall.
    sPassiveBattle.activeRevealedMask &= (u8)~(1u << battler);

    // Populate active passive only when the runtime toggle is enabled.
    sPassiveBattle.activePassive[battler] = CustomPassive_IsEnabled()
        ? (u16)CustomPassive_GetSpeciesPassive(species)
        : (u16)ABILITY_NONE;
}

void CustomPassive_SyncBattlerFromBattleMon(enum BattlerId battler)
{
    // Reject out-of-range battler indices before reading gBattleMons[].
    if ((u32)battler >= MAX_BATTLERS_COUNT)
        return;

    CustomPassive_SyncBattler(battler, gBattleMons[battler].species);
}

void CustomPassive_CopyBattler(enum BattlerId dstBattler, enum BattlerId srcBattler)
{
    // Reject out-of-range source or destination battler indices.
    if ((u32)dstBattler >= MAX_BATTLERS_COUNT || (u32)srcBattler >= MAX_BATTLERS_COUNT)
        return;

    // Mirror target's active passive and clear destination's active reveal flag.
    sPassiveBattle.activePassive[dstBattler] = sPassiveBattle.activePassive[srcBattler];
    sPassiveBattle.activeRevealedMask &= (u8)~(1u << dstBattler);
}

void CustomPassive_ClearBattler(enum BattlerId battler)
{
    // Reject out-of-range battler indices.
    if ((u32)battler >= MAX_BATTLERS_COUNT)
        return;

    // Clear active field slot and reveal flag while preserving partyRevealedMask[].
    sPassiveBattle.activePassive[battler] = ABILITY_NONE;
    sPassiveBattle.activeRevealedMask &= (u8)~(1u << battler);
}

void CustomPassive_MarkBattlerRevealed(enum BattlerId battler)
{
    enum BattleTrainer trainer;
    enum PartySlot partySlot;

    // Reject out-of-range battler indices.
    if ((u32)battler >= MAX_BATTLERS_COUNT)
        return;

    // Mark active field slot observed.
    sPassiveBattle.activeRevealedMask |= (u8)(1u << battler);

    // Never persist party-slot history for empty, transformed, or Illusion-disguised battlers.
    if (gBattleMons[battler].species == SPECIES_NONE
     || gBattleMons[battler].species >= NUM_SPECIES
     || gBattleMons[battler].volatiles.transformed
     || IsOpponentIllusionActive(battler))
        return;

    // Persist reveal bit for this trainer's party slot so bench/switch-in recalls disclosure.
    trainer = GetBattlerTrainer(battler);
    partySlot = gBattlerPartyIndexes[battler];
    if ((u32)trainer < MAX_BATTLE_TRAINERS && (u32)partySlot < PARTY_SIZE)
        sPassiveBattle.partyRevealedMask[trainer] |= (u8)(1u << partySlot);
}

bool32 CustomPassive_IsBattlerRevealed(enum BattlerId battler)
{
    enum BattleTrainer trainer;
    enum PartySlot partySlot;

    // Reject out-of-range battler indices.
    if ((u32)battler >= MAX_BATTLERS_COUNT)
        return FALSE;

    // Player-side battlers are always disclosed when active.
    if (GetBattlerSide(battler) == B_SIDE_PLAYER)
        return (gBattleMons[battler].species != SPECIES_NONE && gBattleMons[battler].species < NUM_SPECIES)
            || sPassiveBattle.activePassive[battler] != ABILITY_NONE;

    // Opponent battlers disguised by Illusion are strictly concealed.
    if (IsOpponentIllusionActive(battler))
        return FALSE;

    // Check live field-slot observation first.
    if ((sPassiveBattle.activeRevealedMask & (1u << battler)) != 0u)
        return TRUE;

    // Fall back to persistent opponent party-slot reveal history when untransformed.
    if (!gBattleMons[battler].volatiles.transformed)
    {
        trainer = GetBattlerTrainer(battler);
        partySlot = gBattlerPartyIndexes[battler];
        if ((u32)trainer < MAX_BATTLE_TRAINERS
         && (u32)partySlot < PARTY_SIZE
         && (sPassiveBattle.partyRevealedMask[trainer] & (1u << partySlot)) != 0u)
            return TRUE;
    }

    return FALSE;
}

enum Ability CustomPassive_GetBattlerPassiveInternal(enum BattlerId battler,
                                                     bool32 ignoreMoldBreaker,
                                                     bool32 noAbilityShield)
{
    enum Ability passive;
    bool32 hasAbilityShield;
    bool32 cantBeSuppressed;

    // Fail closed when toggle is OFF or battler index is out of range.
    if (!CustomPassive_IsEnabled() || (u32)battler >= MAX_BATTLERS_COUNT)
        return ABILITY_NONE;

    // Battlers currently off-field or acting from party have no active field passive.
    if ((gBattleStruct != NULL && gBattleStruct->battlerState[battler].notOnField)
     || gSpecialStatuses[battler].attackerInParty)
        return ABILITY_NONE;

    // Validate stored passive ability ID.
    passive = (enum Ability)sPassiveBattle.activePassive[battler];
    if (passive == ABILITY_NONE || (u32)passive >= ABILITIES_COUNT)
        return ABILITY_NONE;

    // Duplicate suppression: a passive matching the active normal ability does not double-stack.
    if (passive == gBattleMons[battler].ability)
        return ABILITY_NONE;

    hasAbilityShield = BattlerHasAbilityShield(battler, noAbilityShield);
    cantBeSuppressed = gAbilitiesInfo[passive].cantBeSuppressed;

    // Unsuppressable abilities still respect transformed Comatose + Gastro Acid and Mold Breaker.
    if (cantBeSuppressed)
    {
        if (gBattleMons[battler].volatiles.transformed
         && gBattleMons[battler].volatiles.gastroAcid
         && passive == ABILITY_COMATOSE)
            return ABILITY_NONE;

        if (CanBreakThroughPassive(gBattlerAttacker, battler, passive, hasAbilityShield, ignoreMoldBreaker))
            return ABILITY_NONE;

        return passive;
    }

    // Gastro Acid suppresses passive abilities identically to normal abilities.
    if (gBattleMons[battler].volatiles.gastroAcid)
        return ABILITY_NONE;

    // Neutralizing Gas suppresses passive unless shielded by Ability Shield (or is itself Neutralizing Gas).
    if (!hasAbilityShield
     && gBattleStruct != NULL
     && IsNeutralizingGasOnField()
     && (passive != ABILITY_NEUTRALIZING_GAS || gBattleMons[battler].volatiles.gastroAcid))
        return ABILITY_NONE;

    // Mold Breaker / Teravolt / Turboblaze / Mycelium Might breaks breakable passives unless shielded.
    if (CanBreakThroughPassive(gBattlerAttacker, battler, passive, hasAbilityShield, ignoreMoldBreaker))
        return ABILITY_NONE;

    // All suppression and protection checks passed; passive is active.
    return passive;
}

enum Ability CustomPassive_GetBattlerPassive(enum BattlerId battler)
{
    return CustomPassive_GetBattlerPassiveInternal(battler, FALSE, FALSE);
}

bool32 CustomPassive_HasBattlerAbility(enum BattlerId battler, enum Ability ability)
{
    enum Ability normalAbility;

    // Never match ABILITY_NONE or out-of-range battlers.
    if (ability == ABILITY_NONE || (u32)battler >= MAX_BATTLERS_COUNT)
        return FALSE;

    // Query normal ability safely (falling back cleanly if gBattleStruct is NULL).
    if (gBattleStruct != NULL)
        normalAbility = GetBattlerAbility(battler);
    else
        normalAbility = gBattleMons[battler].volatiles.gastroAcid ? ABILITY_NONE : gBattleMons[battler].ability;

    if (normalAbility == ability)
        return TRUE;

    // Check active passive slot when normal ability did not match.
    return CustomPassive_GetBattlerPassive(battler) == ability;
}

bool32 CustomPassive_HasBattlerAbilityIgnoreMoldBreaker(enum BattlerId battler, enum Ability ability)
{
    enum Ability normalAbility;

    // Never match ABILITY_NONE or out-of-range battlers.
    if (ability == ABILITY_NONE || (u32)battler >= MAX_BATTLERS_COUNT)
        return FALSE;

    // Query normal ability ignoring Mold Breaker (with safe NULL gBattleStruct fallback).
    if (gBattleStruct != NULL)
        normalAbility = GetBattlerAbilityIgnoreMoldBreaker(battler);
    else
        normalAbility = gBattleMons[battler].volatiles.gastroAcid ? ABILITY_NONE : gBattleMons[battler].ability;

    if (normalAbility == ability)
        return TRUE;

    // Check active passive slot ignoring Mold Breaker.
    return CustomPassive_GetBattlerPassiveInternal(battler, TRUE, FALSE) == ability;
}

enum Ability CustomPassive_GetPublicBattlerPassive(enum BattlerId battler)
{
    enum Ability passive;

    // Reject disabled toggle, out-of-range battler, or absent species.
    if (!CustomPassive_IsEnabled() || (u32)battler >= MAX_BATTLERS_COUNT)
        return ABILITY_NONE;
    if (gBattleMons[battler].species == SPECIES_NONE || gBattleMons[battler].species >= NUM_SPECIES)
        return ABILITY_NONE;

    // Compute live unsuppressed passive (ignoring transient Mold Breaker during UI inspection).
    passive = CustomPassive_GetBattlerPassiveInternal(battler, TRUE, FALSE);
    if (passive == ABILITY_NONE)
        return ABILITY_NONE;

    // Player-side battlers always disclose their effective passive.
    if (GetBattlerSide(battler) == B_SIDE_PLAYER)
        return passive;

    // Opponent-side battlers stay strictly concealed while disguised or unrevealed.
    if (IsOpponentIllusionActive(battler) || !CustomPassive_IsBattlerRevealed(battler))
        return ABILITY_NONE;

    return passive;
}

enum Ability CustomPassive_GetPublicOppPartyPassive(enum BattleTrainer trainer,
                                                    u8 partySlot,
                                                    enum Species species,
                                                    enum Ability normalAbility)
{
    // Reject disabled toggle or out-of-range trainer/party indices.
    if (!CustomPassive_IsEnabled()
     || (u32)trainer >= MAX_BATTLE_TRAINERS
     || partySlot >= PARTY_SIZE)
        return ABILITY_NONE;

    // Only disclose benched/fainted opponent slots previously observed in battle.
    if ((sPassiveBattle.partyRevealedMask[trainer] & (1u << partySlot)) == 0u)
        return ABILITY_NONE;

    return CustomPassive_GetEffectiveSpeciesPassive(species, normalAbility);
}

#endif // CUSTOM_PASSIVE_ABILITY

#include "global.h"
#include "battle.h"
#include "battle_controllers.h"
#include "battle_util.h"
#include "item.h"
#include "pokemon.h"
#include "constants/abilities.h"
#include "constants/battle.h"
#include "constants/hold_effects.h"
#include "constants/species.h"
#include "custom/passive.h"
#include "custom/save_data.h"
#include "custom/species_rank.h"
#if CUSTOM_COLOSSEUM
#include "custom/colosseum.h"
#endif
#if CUSTOM_MGBA_EXT
#include "custom/ai_battle.h"
#endif

#if CUSTOM_PASSIVE_ABILITY

#include "data/custom/generated_passive.h"

/*
 * Compact battle-scoped passive ability state kept strictly <= 96 B in EWRAM
 * (74 B on ARM7TDMI: 8 B active slots + 48 B exact-ID party reveal table +
 * 1 B active reveal mask + 1 B normal-only switch-in mask + 3 B per-battler
 * script pass masks + 9 B LIFO BS_SwitchinAbilities frame stack + 4 B pass states).
 * Static per-species passive assignments live exclusively in .rodata (0 B EWRAM).
 */
struct CustomPassiveBattleState
{
    u16 activePassive[MAX_BATTLERS_COUNT];                     /* Active passive per field slot (ABILITY_NONE when empty) */
    u16 partyRevealedPassive[MAX_BATTLE_TRAINERS][PARTY_SIZE]; /* Exact revealed passive ID per trainer party slot (re-redacts on form change) */
    u8 activeRevealedMask;                                     /* Bit b == 1 when battler b's active passive was observed on field */
    u8 normalOnlySwitchInMask;                                 /* Bit b == 1 when battler b just had a normal-only ability overwrite */
    u8 switchInPassMask;                                       /* Bit b == 1 when battler b should enter BS_SwitchinAbilities on Pass 1 directly */
    u8 weatherPassMask;                                        /* Bit b == 1 when battler b has Pass 1 pending in BS_ActivateWeatherChangeAbilities */
    u8 terrainPassMask;                                        /* Bit b == 1 when battler b has Pass 1 pending in BS_ActivateTerrainChangeAbilities */
    u8 switchInPassBattler[MAX_BATTLERS_COUNT];                /* LIFO owning battler per nested BS_SwitchinAbilities frame */
    u8 switchInPassStackSize[MAX_BATTLERS_COUNT];              /* LIFO battleScriptsStack->size per nested BS_SwitchinAbilities frame */
    u8 switchInPassDepth;                                      /* Active LIFO depth [0..MAX_BATTLERS_COUNT] */
    u8 passState[CUSTOM_PASSIVE_PASS_COUNT];                   /* 2-pass state-machine counters (Normal -> Passive) */
};

STATIC_ASSERT(sizeof(struct CustomPassiveBattleState) <= 96, CustomPassiveBattleStateEwramBudget);
STATIC_ASSERT(sizeof(struct CustomPassiveAiState) <= 20, CustomPassiveAiStateSize);
STATIC_ASSERT(sizeof(struct CustomPassiveBattleState) + sizeof(struct CustomPassiveAiState) <= 96, CustomPassiveTotalEwramBudget);

static EWRAM_DATA struct CustomPassiveBattleState sPassiveBattle = {0};
EWRAM_DATA struct CustomPassiveAiState gCustomPassiveAi = {0};
/*
 * Battle-scoped opponent party-slot eligibility mask kept outside sPassiveBattle
 * so CustomPassive_ResetBattleState() inside battle_main.c does not wipe the
 * mask staged by CustomColosseum_BeginBattleContext() right before battle start.
 */
static EWRAM_DATA u8 sBattleOppPassiveMask = 0u;
static EWRAM_DATA bool8 sBattleOppPassiveMaskEnforced = FALSE;

static const u8 sMacroTierRequiredExp[CUSTOM_SPECIES_MACRO_COUNT] =
{
    [CUSTOM_SPECIES_MACRO_F]  = 4u,
    [CUSTOM_SPECIES_MACRO_E]  = 8u,
    [CUSTOM_SPECIES_MACRO_D]  = 12u,
    [CUSTOM_SPECIES_MACRO_C]  = 16u,
    [CUSTOM_SPECIES_MACRO_B]  = 22u,
    [CUSTOM_SPECIES_MACRO_A]  = 30u,
    [CUSTOM_SPECIES_MACRO_S]  = 40u,
    [CUSTOM_SPECIES_MACRO_SS] = 50u,
    [CUSTOM_SPECIES_MACRO_EX] = 60u,
};

#if TESTING
static EWRAM_DATA u16 sTestBattleStartPassiveOverride[MAX_BATTLERS_COUNT] = {0};
#endif

/*
 * Checks whether any battler (player or opponent side) is currently disguised
 * by Illusion without dereferencing a NULL gBattleStruct in synthetic tests.
 *
 * Params:
 *   battler - Battler slot to inspect.
 * Returns:
 *   TRUE when Illusion is actively disguising battler; FALSE otherwise.
 */
static bool32 IsBattlerIllusionActive(enum BattlerId battler)
{
    // Guard out-of-range battler or missing battle struct.
    if (gBattleStruct == NULL || (u32)battler >= MAX_BATTLERS_COUNT)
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
    // Guard non-opponent battlers for player-HUD visibility checks.
    if (gBattleStruct == NULL || (u32)battler >= MAX_BATTLERS_COUNT)
        return FALSE;
    if (GetBattlerSide(battler) != B_SIDE_OPPONENT)
        return FALSE;

    return IsBattlerIllusionActive(battler);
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
    {
        CustomSave_SetFlag(CUSTOM_SAVE_FLAG_PASSIVE_ABILITY_ON);
    }
    else
    {
        CustomSave_ClearFlag(CUSTOM_SAVE_FLAG_PASSIVE_ABILITY_ON);
        CustomPassive_AiResetTurn();
#if TESTING
        memset(sTestBattleStartPassiveOverride, 0, sizeof(sTestBattleStartPassiveOverride));
#endif
    }
}

bool32 CustomPassive_IsAllUnlockedMode(void)
{
    // Fail closed when SaveBlock3 pointer or custom header is invalid.
    if (gSaveBlock3Ptr == NULL || !CustomSave_IsValid())
        return FALSE;

    // Both explicit PASSIVE ALL UNLOCKED (bit 32) and Colosseum SANDBOX UNLOCK (bit 11) grant full unlock.
    return CustomSave_GetFlag(CUSTOM_SAVE_FLAG_PASSIVE_ALL_UNLOCKED)
        || CustomSave_GetFlag(CUSTOM_SAVE_FLAG_COLOSSEUM_SANDBOX_UNLOCK);
}

void CustomPassive_SetAllUnlockedMode(bool32 enabled)
{
    // Guard against uninitialized SaveBlock3 pointer.
    if (gSaveBlock3Ptr == NULL)
        return;

    // Ensure a valid CustomSaveData header exists before mutating bit 32.
    if (!CustomSave_IsValid())
        CustomSave_InitDefaults();

    // Mutate only bit 32 so SANDBOX UNLOCK (bit 11) and stored EXP remain intact.
    if (enabled)
        CustomSave_SetFlag(CUSTOM_SAVE_FLAG_PASSIVE_ALL_UNLOCKED);
    else
        CustomSave_ClearFlag(CUSTOM_SAVE_FLAG_PASSIVE_ALL_UNLOCKED);
}

u8 CustomPassive_GetRequiredExp(enum Species species)
{
    u8 costQuarter;
    enum CustomSpeciesMacroTier macroTier;

    // Reject invalid sentinel/egg species or species without a rank cost.
    if (species == SPECIES_NONE || (u32)species >= NUM_SPECIES)
        return 0;

    costQuarter = CustomSpeciesRank_GetCostQuarter(species);
    if (costQuarter == 0)
        return 0;

    // Map anchor rank macro tier to its fixed unlock EXP requirement.
    macroTier = CustomSpeciesRank_GetMacroTierFromCost(costQuarter);
    if ((u32)macroTier >= CUSTOM_SPECIES_MACRO_COUNT)
        return 0;

    return sMacroTierRequiredExp[macroTier];
}

u8 CustomPassive_GetSpeciesExp(enum Species species)
{
    u16 dex;
    u32 bitOffset;
    u32 byteIdx;
    u32 shift;
    u16 raw;
    const u8 *buf;

    // Fail closed on invalid SaveBlock3 state or out-of-range species.
    if (gSaveBlock3Ptr == NULL || !CustomSave_IsValid())
        return 0;
    if (species == SPECIES_NONE || (u32)species >= NUM_SPECIES)
        return 0;

    // Resolve National Dex slot [1..CUSTOM_PASSIVE_DEX_COUNT] shared across forms.
    dex = gSpeciesInfo[species].natDexNum;
    if (dex == 0u || dex > CUSTOM_PASSIVE_DEX_COUNT)
        return 0;

    // Unpack 6-bit EXP spanning at most 2 adjacent bytes (trailing pad guarantees byteIdx + 1 in bounds).
    bitOffset = (u32)(dex - 1u) * CUSTOM_PASSIVE_EXP_BITS;
    byteIdx = bitOffset >> 3;
    shift = bitOffset & 7u;
    buf = gSaveBlock3Ptr->custom.passiveUnlock.packedExp;
    raw = (u16)buf[byteIdx] | ((u16)buf[byteIdx + 1u] << 8);
    return (u8)((raw >> shift) & CUSTOM_PASSIVE_EXP_MAX);
}

void CustomPassive_SetSpeciesExp(enum Species species, u8 exp)
{
    u16 dex;
    u32 bitOffset;
    u32 byteIdx;
    u32 shift;
    u16 mask;
    u16 raw;
    u8 *buf;

    // Guard invalid SaveBlock3 pointer or out-of-range species.
    if (gSaveBlock3Ptr == NULL || species == SPECIES_NONE || (u32)species >= NUM_SPECIES)
        return;

    if (!CustomSave_IsValid())
        CustomSave_InitDefaults();

    // Resolve National Dex slot [1..CUSTOM_PASSIVE_DEX_COUNT].
    dex = gSpeciesInfo[species].natDexNum;
    if (dex == 0u || dex > CUSTOM_PASSIVE_DEX_COUNT)
        return;

    // Saturate EXP to 6-bit ceiling before packing into the 2-byte window.
    if (exp > CUSTOM_PASSIVE_EXP_MAX)
        exp = CUSTOM_PASSIVE_EXP_MAX;

    bitOffset = (u32)(dex - 1u) * CUSTOM_PASSIVE_EXP_BITS;
    byteIdx = bitOffset >> 3;
    shift = bitOffset & 7u;
    mask = (u16)(CUSTOM_PASSIVE_EXP_MAX << shift);
    buf = gSaveBlock3Ptr->custom.passiveUnlock.packedExp;
    raw = (u16)buf[byteIdx] | ((u16)buf[byteIdx + 1u] << 8);
    raw = (u16)((raw & (u16)~mask) | (((u16)exp << shift) & mask));
    buf[byteIdx] = (u8)(raw & 0xFFu);
    buf[byteIdx + 1u] = (u8)(raw >> 8);
}

bool32 CustomPassive_IsSpeciesUnlocked(enum Species species)
{
    u8 req;

    // Invalid species or species with no ROM passive are never unlocked.
    if (CustomPassive_GetSpeciesPassive(species) == ABILITY_NONE)
        return FALSE;

    // Option Menu all-unlocked boost or Sandbox Unlock immediately unlocks all valid species.
    if (CustomPassive_IsAllUnlockedMode())
        return TRUE;

    // Otherwise compare stored National Dex EXP against the species' macro-tier requirement.
    req = CustomPassive_GetRequiredExp(species);
    if (req == 0)
        return FALSE;

    return CustomPassive_GetSpeciesExp(species) >= req;
}

bool32 CustomPassive_AddSpeciesExp(enum Species species,
                                   u8 delta,
                                   u8 *outPrevExp,
                                   u8 *outNewExp,
                                   bool32 *outJustUnlocked)
{
    u8 prev;
    u8 next;
    u8 req;
    u16 sum;

    if (outPrevExp != NULL)
        *outPrevExp = 0;
    if (outNewExp != NULL)
        *outNewExp = 0;
    if (outJustUnlocked != NULL)
        *outJustUnlocked = FALSE;

    // Guard uninitialized save or invalid/unmapped species.
    if (gSaveBlock3Ptr == NULL || species == SPECIES_NONE || (u32)species >= NUM_SPECIES)
        return FALSE;
    if (gSpeciesInfo[species].natDexNum == 0u || gSpeciesInfo[species].natDexNum > CUSTOM_PASSIVE_DEX_COUNT)
        return FALSE;

    if (!CustomSave_IsValid())
        CustomSave_InitDefaults();

    // Saturate at 6-bit maximum and detect first threshold crossing.
    prev = CustomPassive_GetSpeciesExp(species);
    sum = (u16)prev + (u16)delta;
    next = (sum > CUSTOM_PASSIVE_EXP_MAX) ? (u8)CUSTOM_PASSIVE_EXP_MAX : (u8)sum;
    if (next != prev)
        CustomPassive_SetSpeciesExp(species, next);

    req = CustomPassive_GetRequiredExp(species);
    if (outPrevExp != NULL)
        *outPrevExp = prev;
    if (outNewExp != NULL)
        *outNewExp = next;
    if (outJustUnlocked != NULL)
        *outJustUnlocked = (req > 0 && prev < req && next >= req) ? TRUE : FALSE;

    return TRUE;
}

enum Ability CustomPassive_GetPlayerEffectiveSpeciesPassive(enum Species species, enum Ability normalAbility)
{
    // Gate player-side passive on both bit 29 (enabled) and species unlock state.
    if (!CustomPassive_IsSpeciesUnlocked(species))
        return ABILITY_NONE;

    return CustomPassive_GetEffectiveSpeciesPassive(species, normalAbility);
}

u16 CustomPassive_CalcPartyEffCostX5(const struct Pokemon *party, u8 partyCount)
{
    u32 sumQ = 0;
    u32 maxQ = 0;
    u32 valid = 0;
    u8 i;

    // Reject NULL or empty party slices cleanly.
    if (party == NULL || partyCount == 0)
        return 0;
    if (partyCount > PARTY_SIZE)
        partyCount = PARTY_SIZE;

    // Accumulate anchor quarter-point costs across valid priced non-egg members.
    for (i = 0; i < partyCount; i++)
    {
        struct Pokemon monCopy = party[i];
        enum Species sp = (enum Species)GetMonData(&monCopy, MON_DATA_SPECIES_OR_EGG);
        u8 q;

        if (sp == SPECIES_NONE || sp == SPECIES_EGG || (u32)sp >= NUM_SPECIES)
            continue;
        q = CustomSpeciesRank_GetCostQuarter(sp);
        if (q == 0)
            continue;
        sumQ += q;
        if (q > maxQ)
            maxQ = q;
        valid++;
    }

    if (valid == 0)
        return 0;

    // Exact 5x scaled integer formula for (0.8 * avg + 0.2 * max): (sumQ * 4) / valid + maxQ.
    return (u16)((sumQ * 4u) / valid + maxQ);
}

u8 CustomPassive_CalcExpGain(u16 myEffX5, u16 oppEffX5, u8 cauldronMultQ)
{
    s32 diffX5;
    u32 raw;

    // Guard zero multiplier (caller must pass 4=1.0x .. 10=2.5x).
    if (cauldronMultQ == 0)
        return 0;

    // Fallback to neutral base EXP when either side lacks valid rank costs.
    if (myEffX5 == 0 || oppEffX5 == 0)
    {
        raw = 2u;
    }
    else
    {
        diffX5 = (s32)oppEffX5 - (s32)myEffX5;
        if (diffX5 <= -60)
            raw = 0u; /* >= 3.0 cost weaker opponent: block low-tier farming */
        else if (diffX5 <= -20)
            raw = 1u;
        else if (diffX5 <= 19)
            raw = 2u;
        else if (diffX5 <= 39)
            raw = 3u;
        else if (diffX5 <= 79)
            raw = 4u;
        else
            raw = 6u; /* >= 4.0 cost stronger opponent */
    }

    return (u8)((raw * cauldronMultQ) / 4u);
}

static u8 BuildThresholdMask(const u8 costs[PARTY_SIZE], u8 count, u32 thresholdX5, u8 cheapestSlot)
{
    u8 mask = 0u;
    u8 i;

    for (i = 0; i < count; i++)
    {
        if (costs[i] > 0 && ((u32)costs[i] * 5u) <= thresholdX5)
            mask |= (u8)(1u << i);
    }

    // Guarantee at least the cheapest valid slot activates when threshold yields 0 hits.
    if (mask == 0u && cheapestSlot < count)
        mask = (u8)(1u << cheapestSlot);

    return mask;
}

u8 CustomPassive_ComputeOppEligibleMask(const struct Pokemon *oppParty,
                                        u8 oppCount,
                                        u8 cauldronLevel,
                                        bool32 isLeader,
                                        bool32 isMaster,
                                        bool32 isStarview)
{
    u8 costs[PARTY_SIZE] = {0};
    u8 validMask = 0u;
    u8 cheapestSlot = PARTY_SIZE;
    u8 cheapestCost = 0xFFu;
    u32 sumQ = 0;
    u32 maxQ = 0;
    u32 valid = 0;
    u32 oppEffX5;
    u8 cauldronMask = 0u;
    u8 leaderMask = 0u;
    u8 i;

    // Master precondition: PASSIVE ABILITY (bit 29) OFF disables all enemy passives, including Starview Master.
    if (!CustomPassive_IsEnabled() || oppParty == NULL || oppCount == 0)
        return 0u;
    if (oppCount > PARTY_SIZE)
        oppCount = PARTY_SIZE;

    // Collect valid priced slots and locate the cheapest slot for min-1 floor guarantees.
    for (i = 0; i < oppCount; i++)
    {
        struct Pokemon monCopy = oppParty[i];
        enum Species sp = (enum Species)GetMonData(&monCopy, MON_DATA_SPECIES_OR_EGG);
        u8 q;

        if (sp == SPECIES_NONE || sp == SPECIES_EGG || (u32)sp >= NUM_SPECIES)
            continue;
        q = CustomSpeciesRank_GetCostQuarter(sp);
        if (q == 0)
            continue;

        costs[i] = q;
        validMask |= (u8)(1u << i);
        sumQ += q;
        if (q > maxQ)
            maxQ = q;
        if (q < cheapestCost)
        {
            cheapestCost = q;
            cheapestSlot = i;
        }
        valid++;
    }

    if (valid == 0)
        return 0u;

    // Starview Master Leader (all intensities) and >= 275% (step 11..14) activate all valid slots.
    if ((isStarview && isMaster && isLeader) || cauldronLevel >= 11u)
        return validMask;

    oppEffX5 = (sumQ * 4u) / valid + maxQ;

    // Compute Cauldron intensity eligibility mask across 25% steps [0..14]:
    // 0..100% (0..4)=none, 125..150% (5..6)=-1.0, 175..200% (7..8)=0.0, 225..250% (9..10)=+1.0.
    if (cauldronLevel >= 9u)
    {
        cauldronMask = BuildThresholdMask(costs, oppCount, oppEffX5 + 20u, cheapestSlot);
    }
    else if (cauldronLevel >= 7u)
    {
        cauldronMask = BuildThresholdMask(costs, oppCount, oppEffX5, cheapestSlot);
    }
    else if (cauldronLevel >= 5u)
    {
        u32 thresh = (oppEffX5 >= 20u) ? (oppEffX5 - 20u) : 0u;
        cauldronMask = BuildThresholdMask(costs, oppCount, thresh, cheapestSlot);
    }

    // Compute Leader floor mask (Standard Leader: 1 cheapest slot; Master Leader: <= oppEffX5).
    if (isLeader)
    {
        if (isMaster)
            leaderMask = BuildThresholdMask(costs, oppCount, oppEffX5, cheapestSlot);
        else if (cheapestSlot < oppCount)
            leaderMask = (u8)(1u << cheapestSlot);
    }

    // Monotonic union ensures raising Cauldron never lowers a Leader's passive coverage.
    return (u8)((cauldronMask | leaderMask) & validMask);
}

u8 CustomPassive_ComputePlayerEligibleMask(const struct Pokemon *party, u8 count)
{
    u8 mask = 0u;
    u8 i;

    // Fast-exit when bit 29 is OFF or roster is empty.
    if (!CustomPassive_IsEnabled() || party == NULL || count == 0)
        return 0u;
    if (count > PARTY_SIZE)
        count = PARTY_SIZE;

    // Flag each player slot whose passive is unlocked and distinct from its normal ability.
    for (i = 0; i < count; i++)
    {
        struct Pokemon monCopy = party[i];
        enum Species sp = (enum Species)GetMonData(&monCopy, MON_DATA_SPECIES_OR_EGG);
        enum Ability normalAb;

        if (sp == SPECIES_NONE || sp == SPECIES_EGG || (u32)sp >= NUM_SPECIES)
            continue;
        normalAb = GetMonAbility(&monCopy);
        if (CustomPassive_GetPlayerEffectiveSpeciesPassive(sp, normalAb) != ABILITY_NONE)
            mask |= (u8)(1u << i);
    }

    return mask;
}

void CustomPassive_SetBattleOppEligibleMask(u8 mask, bool32 enforced)
{
    // Store remapped gEnemyParty[] eligibility mask outside sPassiveBattle.
    sBattleOppPassiveMask = (u8)(mask & 0x3Fu);
    sBattleOppPassiveMaskEnforced = enforced ? TRUE : FALSE;
}

void CustomPassive_ClearBattleOppEligibleMask(void)
{
    sBattleOppPassiveMask = 0u;
    sBattleOppPassiveMaskEnforced = FALSE;
}

u8 CustomPassive_GetBattleOppEligibleMask(void)
{
    return sBattleOppPassiveMask;
}

bool32 CustomPassive_IsBattleOppMaskEnforced(void)
{
    return sBattleOppPassiveMaskEnforced;
}

bool32 CustomPassive_IsOppPartySlotEligible(u8 partySlot)
{
    // Reject disabled toggle or out-of-range party slot.
    if (!CustomPassive_IsEnabled() || partySlot >= PARTY_SIZE)
        return FALSE;

    // In Colosseum battles, strictly honor the Cauldron/Leader remapped eligibility mask.
    if (sBattleOppPassiveMaskEnforced)
        return (sBattleOppPassiveMask & (1u << partySlot)) != 0u;

    // Outside Colosseum, opponent passives follow the global all-unlocked boost mode.
    return CustomPassive_IsAllUnlockedMode();
}

static bool32 IsBattlerAllowedForPassive(enum BattlerId battler, enum Species species)
{
    // Player side always checks per-species unlock (EXP or all-unlocked boost), even for rentals.
    if (GetBattlerSide(battler) == B_SIDE_PLAYER)
        return CustomPassive_IsSpeciesUnlocked(species);

    // Opponent side checks the active battle's Colosseum mask (or all-unlocked outside Colosseum).
    return CustomPassive_IsOppPartySlotEligible(gBattlerPartyIndexes[battler]);
}

bool32 CustomPassive_IsBattlerPassiveEligible(enum BattlerId battler)
{
    enum Species sp;

    // Fail closed when toggle is OFF, battler is out of range, or slot has no active species.
    if (!CustomPassive_IsEnabled() || (u32)battler >= MAX_BATTLERS_COUNT)
        return FALSE;
    sp = gBattleMons[battler].species;
    if (sp == SPECIES_NONE || (u32)sp >= NUM_SPECIES)
        return FALSE;

    // Active test override or regular side-specific eligibility both count as eligible (excluding exact duplicates).
    if (sPassiveBattle.activePassive[battler] != ABILITY_NONE)
        return sPassiveBattle.activePassive[battler] != (u16)gBattleMons[battler].ability;

    return IsBattlerAllowedForPassive(battler, sp)
        && CustomPassive_GetEffectiveSpeciesPassive(sp, gBattleMons[battler].ability) != ABILITY_NONE;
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

enum Ability CustomPassive_GetPartySlotPassive(enum BattlerId sideBattler,
                                               u8 partyIndex,
                                               enum Species species,
                                               enum Ability normalAbility)
{
    // Guard disabled toggle, out-of-range battler, or out-of-range party index.
    if (!CustomPassive_IsEnabled()
     || (u32)sideBattler >= MAX_BATTLERS_COUNT
     || partyIndex >= PARTY_SIZE)
        return ABILITY_NONE;

    // Enforce side-specific eligibility (player per-species unlock vs opponent Cauldron mask).
    if (GetBattlerSide(sideBattler) == B_SIDE_PLAYER)
    {
        if (!CustomPassive_IsSpeciesUnlocked(species))
            return ABILITY_NONE;
    }
    else if (!CustomPassive_IsOppPartySlotEligible(partyIndex))
    {
        return ABILITY_NONE;
    }

    return CustomPassive_GetEffectiveSpeciesPassive(species, normalAbility);
}

void CustomPassive_ResetBattleState(void)
{
    // Zero all active passive slots, reveal records, switch-in masks, and pass counters.
    memset(&sPassiveBattle, 0, sizeof(sPassiveBattle));
    // Also reset per-turn AI passive cache so stale entries never cross battles.
    CustomPassive_AiResetTurn();
}

void CustomPassive_SyncBattler(enum BattlerId battler, enum Species species)
{
    // Reject out-of-range battler indices.
    if ((u32)battler >= MAX_BATTLERS_COUNT)
        return;

    // Reset per-field reveal and overwrite flags while preserving partyRevealedPassive[][] for exact-ID recall.
    sPassiveBattle.activeRevealedMask &= (u8)~(1u << battler);
    sPassiveBattle.normalOnlySwitchInMask &= (u8)~(1u << battler);

    // Populate active passive only when the runtime toggle is enabled.
    if (!CustomPassive_IsEnabled())
    {
#if TESTING
        sTestBattleStartPassiveOverride[battler] = (u16)ABILITY_NONE;
#endif
        sPassiveBattle.activePassive[battler] = (u16)ABILITY_NONE;
        return;
    }
#if TESTING
    if (sTestBattleStartPassiveOverride[battler] != ABILITY_NONE)
    {
        sPassiveBattle.activePassive[battler] = sTestBattleStartPassiveOverride[battler];
        sTestBattleStartPassiveOverride[battler] = (u16)ABILITY_NONE;
        return;
    }
#endif
    // Gate active passive by player unlock status or Colosseum opponent Cauldron/Leader mask.
    if (!IsBattlerAllowedForPassive(battler, species))
    {
        sPassiveBattle.activePassive[battler] = (u16)ABILITY_NONE;
        return;
    }
    sPassiveBattle.activePassive[battler] = (u16)CustomPassive_GetSpeciesPassive(species);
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

    // Mirror target's active passive and clear destination's active reveal and overwrite flags.
    sPassiveBattle.activePassive[dstBattler] = sPassiveBattle.activePassive[srcBattler];
    sPassiveBattle.activeRevealedMask &= (u8)~(1u << dstBattler);
    sPassiveBattle.normalOnlySwitchInMask &= (u8)~(1u << dstBattler);
}

void CustomPassive_ClearBattler(enum BattlerId battler)
{
    u8 clearMask;

    // Reject out-of-range battler indices.
    if ((u32)battler >= MAX_BATTLERS_COUNT)
        return;

    // Clear active field slot and per-battler transient flags while preserving partyRevealedPassive[][] history.
    clearMask = (u8)~(1u << battler);
    sPassiveBattle.activePassive[battler] = ABILITY_NONE;
    sPassiveBattle.activeRevealedMask &= clearMask;
    sPassiveBattle.normalOnlySwitchInMask &= clearMask;
    sPassiveBattle.switchInPassMask &= clearMask;
    sPassiveBattle.weatherPassMask &= clearMask;
    sPassiveBattle.terrainPassMask &= clearMask;
}

void CustomPassive_MarkBattlerRevealed(enum BattlerId battler)
{
    enum BattleTrainer trainer;
    enum PartySlot partySlot;
    enum Ability passive;
#if CUSTOM_MGBA_EXT
    bool32 wasRevealedOnField;
#endif

    // Reject out-of-range battler indices, Illusion disguises, or empty/suppressed passive slots.
    if ((u32)battler >= MAX_BATTLERS_COUNT || IsBattlerIllusionActive(battler))
        return;
    passive = CustomPassive_GetBattlerPassiveInternal(battler, TRUE, FALSE);
    if (passive == ABILITY_NONE)
        return;

    // Mark active field slot observed and emit public HPTL event once per active reveal.
#if CUSTOM_MGBA_EXT
    wasRevealedOnField = (sPassiveBattle.activeRevealedMask & (1u << battler)) != 0u;
#endif
    sPassiveBattle.activeRevealedMask |= (u8)(1u << battler);
#if CUSTOM_MGBA_EXT
    if (!wasRevealedOnField)
        CustomAiBattle_RecordPublicEvent(CUSTOM_AIB_EVT_ABILITY_REVEALED, battler, gBattlerPartyIndexes[battler], passive, 1u, 0u);
#endif

    // Never persist party-slot history for empty or transformed battlers.
    if (gBattleMons[battler].species == SPECIES_NONE
     || gBattleMons[battler].species >= NUM_SPECIES
     || gBattleMons[battler].volatiles.transformed)
        return;

    // Persist exact passive ID for this trainer's party slot so form changes re-redact cleanly.
    trainer = GetBattlerTrainer(battler);
    partySlot = gBattlerPartyIndexes[battler];
    if ((u32)trainer < MAX_BATTLE_TRAINERS && (u32)partySlot < PARTY_SIZE)
        sPassiveBattle.partyRevealedPassive[trainer][partySlot] = (u16)passive;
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

    // Fall back to persistent opponent party-slot history only when the exact passive ID matches.
    if (!gBattleMons[battler].volatiles.transformed && sPassiveBattle.activePassive[battler] != ABILITY_NONE)
    {
        trainer = GetBattlerTrainer(battler);
        partySlot = gBattlerPartyIndexes[battler];
        if ((u32)trainer < MAX_BATTLE_TRAINERS
         && (u32)partySlot < PARTY_SIZE
         && sPassiveBattle.partyRevealedPassive[trainer][partySlot] == sPassiveBattle.activePassive[battler])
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

    // Opponent-side battlers stay strictly concealed while disguised, or unrevealed in Closed Sheet.
    {
        bool32 openSheet = FALSE;
#if CUSTOM_COLOSSEUM
        openSheet = CustomColosseum_IsActiveBattleOpenSheet() && !gBattleMons[battler].volatiles.transformed;
#endif
        if (IsOpponentIllusionActive(battler) || (!openSheet && !CustomPassive_IsBattlerRevealed(battler)))
            return ABILITY_NONE;
    }

    return passive;
}

enum Ability CustomPassive_GetObservedBattlerPassive(enum BattlerId battler)
{
    enum Ability passive;
    enum BattleTrainer trainer;
    enum PartySlot partySlot;

    // Reject disabled toggle, out-of-range battler, or absent species.
    if (!CustomPassive_IsEnabled() || (u32)battler >= MAX_BATTLERS_COUNT)
        return ABILITY_NONE;
    if (gBattleMons[battler].species == SPECIES_NONE || gBattleMons[battler].species >= NUM_SPECIES)
        return ABILITY_NONE;

    // Compute live unsuppressed passive (ignoring transient Mold Breaker).
    passive = CustomPassive_GetBattlerPassiveInternal(battler, TRUE, FALSE);
    if (passive == ABILITY_NONE)
        return ABILITY_NONE;

    // Active Illusion disguises strictly conceal passive identity from opposing observers.
    if (IsBattlerIllusionActive(battler))
        return ABILITY_NONE;

    // Return passive if observed on-field during the current switch-in.
    if ((sPassiveBattle.activeRevealedMask & (1u << battler)) != 0u)
        return passive;

    // Fall back to persistent exact-ID party history (untransformed only; re-redacts on form change).
    if (!gBattleMons[battler].volatiles.transformed)
    {
        trainer = GetBattlerTrainer(battler);
        partySlot = gBattlerPartyIndexes[battler];
        if ((u32)trainer < MAX_BATTLE_TRAINERS
         && (u32)partySlot < PARTY_SIZE
         && sPassiveBattle.partyRevealedPassive[trainer][partySlot] == (u16)passive)
            return passive;
    }

    // Passive has not yet been publicly observed for this form.
    return ABILITY_NONE;
}

void CustomPassive_AiResetTurn(void)
{
    // Clear cached passives, saved passives, activeMask, and simulated flags.
    memset(&gCustomPassiveAi, 0, sizeof(gCustomPassiveAi));
}

void CustomPassive_AiSetBattlerPassive(enum BattlerId battler, enum Ability passive)
{
    // Guard out-of-range battler indices.
    if ((u32)battler >= MAX_BATTLERS_COUNT)
        return;

    // Sanitize out-of-range ability IDs to ABILITY_NONE.
    if ((u32)passive >= ABILITIES_COUNT)
        passive = ABILITY_NONE;

    // Update cached passive and activeMask bit atomically.
    gCustomPassiveAi.passives[battler] = passive;
    if (passive != ABILITY_NONE)
        gCustomPassiveAi.activeMask |= (u8)(1u << battler);
    else
        gCustomPassiveAi.activeMask &= (u8)~(1u << battler);
}

void CustomPassive_AiSetSimulatedMode(enum BattlerId battler, bool32 simulated)
{
    // Guard out-of-range battler indices.
    if ((u32)battler >= MAX_BATTLERS_COUNT)
        return;

    // Store simulated-mode flag in upper nibble (bits 4..7) of flags.
    if (simulated)
        gCustomPassiveAi.flags |= (u8)(1u << (4u + battler));
    else
        gCustomPassiveAi.flags &= (u8)~(1u << (4u + battler));
}

enum Ability CustomPassive_AiResolveSimulatedPassive(enum BattlerId battler,
                                                     enum Species species,
                                                     enum Ability normalAbility,
                                                     enum HoldEffect holdEffect)
{
    enum Ability passive;
    enum BattlerId other;

    // Fast-exit when Passive Ability mode toggle is OFF or battler is out of range.
    if (!CUSTOM_PASSIVE_IS_MAYBE_ON() || (u32)battler >= MAX_BATTLERS_COUNT)
        return ABILITY_NONE;

    // Player-side simulated switch-ins require per-species unlock.
    if (GetBattlerSide(battler) == B_SIDE_PLAYER && !CustomPassive_IsSpeciesUnlocked(species))
        return ABILITY_NONE;

    // Resolve candidate species passive with duplicate suppression against normalAbility.
    passive = CustomPassive_GetEffectiveSpeciesPassive(species, normalAbility);
    if (passive == ABILITY_NONE || (u32)passive >= ABILITIES_COUNT)
        return ABILITY_NONE;

    // Ability Shield, unsuppressable passives, and Neutralizing Gas itself ignore field Neutralizing Gas.
    if (holdEffect == HOLD_EFFECT_ABILITY_SHIELD
     || gAbilitiesInfo[passive].cantBeSuppressed
     || passive == ABILITY_NEUTRALIZING_GAS)
        return passive;

    // Suppress simulated switch-in passive if any OTHER alive battler brings Neutralizing Gas.
    for (other = B_BATTLER_0; other < gBattlersCount; other++)
    {
        if (other == battler || !IsBattlerAlive(other))
            continue;

        if (gAiLogicData != NULL)
        {
            // During active AI turns, rely exclusively on AI-known normal and passive state.
            if (gAiLogicData->abilities[other] == ABILITY_NEUTRALIZING_GAS
             || CustomPassive_AiGetPassive(other) == ABILITY_NEUTRALIZING_GAS)
                return ABILITY_NONE;
        }
        else if (gBattleStruct != NULL)
        {
            // Fallback outside active AI turns: check live field normal and passive Neutralizing Gas.
            if (GetBattlerAbilityIgnoreMoldBreaker(other) == ABILITY_NEUTRALIZING_GAS
             || CustomPassive_GetBattlerPassiveInternal(other, TRUE, FALSE) == ABILITY_NEUTRALIZING_GAS)
                return ABILITY_NONE;
        }
        else if (!gBattleMons[other].volatiles.gastroAcid
              && (gBattleMons[other].ability == ABILITY_NEUTRALIZING_GAS
               || CustomPassive_GetBattlerPassiveInternal(other, TRUE, FALSE) == ABILITY_NEUTRALIZING_GAS))
        {
            return ABILITY_NONE;
        }
    }

    // No suppressing Neutralizing Gas found on any other alive battler.
    return passive;
}

void CustomPassive_AiSaveBattler(enum BattlerId battler)
{
    u8 bit;

    // Guard out-of-range battler indices.
    if ((u32)battler >= MAX_BATTLERS_COUNT)
        return;

    // Mirror SaveBattlerData idempotency: save only when savedValidMask bit is unset.
    bit = (u8)(1u << battler);
    if ((gCustomPassiveAi.flags & bit) != 0u)
        return;

    gCustomPassiveAi.flags |= bit;
    gCustomPassiveAi.savedPassives[battler] = ((gCustomPassiveAi.activeMask & bit) != 0u)
        ? gCustomPassiveAi.passives[battler]
        : ABILITY_NONE;
}

void CustomPassive_AiRestoreBattler(enum BattlerId battler)
{
    u8 bit;

    // Guard out-of-range battler indices.
    if ((u32)battler >= MAX_BATTLERS_COUNT)
        return;

    // Restore only if CustomPassive_AiSaveBattler() saved a snapshot for this battler.
    bit = (u8)(1u << battler);
    if ((gCustomPassiveAi.flags & bit) == 0u)
        return;

    gCustomPassiveAi.flags &= (u8)~bit;
    CustomPassive_AiSetBattlerPassive(battler, gCustomPassiveAi.savedPassives[battler]);
}

/*
 * Out-of-line slow path for CustomPassive_GetQueryPassive() when queryMode is
 * PASSIVE_QUERY_AI or PASSIVE_QUERY_LIVE.
 */
NOINLINE enum Ability CustomPassive_GetQueryPassiveSlow(enum BattlerId battler,
                                                        enum Ability normalAbility,
                                                        u32 queryMode)
{
    enum Ability passive;

    // O(1) cache lookup for AI evaluation paths.
    if (queryMode == PASSIVE_QUERY_AI)
    {
        passive = CustomPassive_AiGetPassive(battler);
        return (passive != normalAbility) ? passive : ABILITY_NONE;
    }

    if (!CUSTOM_PASSIVE_IS_MAYBE_ON())
        return ABILITY_NONE;

    return CustomPassive_GetSecondAbility(battler, normalAbility);
}

/*
 * Out-of-line slow path for CustomPassive_GetQueryPassiveIgnoreMoldBreaker()
 * when queryMode is PASSIVE_QUERY_AI or PASSIVE_QUERY_LIVE.
 */
NOINLINE enum Ability CustomPassive_GetQueryPassiveIgnoreMoldBreakerSlow(enum BattlerId battler,
                                                                         enum Ability normalAbility,
                                                                         u32 queryMode)
{
    enum Ability passive;

    // O(1) cache lookup for AI evaluation paths.
    if (queryMode == PASSIVE_QUERY_AI)
    {
        passive = CustomPassive_AiGetPassive(battler);
        return (passive != normalAbility) ? passive : ABILITY_NONE;
    }

    if (!CUSTOM_PASSIVE_IS_MAYBE_ON())
        return ABILITY_NONE;

    passive = CustomPassive_GetBattlerPassiveInternal(battler, TRUE, FALSE);
    return (passive != normalAbility) ? passive : ABILITY_NONE;
}

/*
 * Out-of-line slow path for CustomPassive_HasQueryAbility() after normal
 * ability and PASSIVE_QUERY_NONE fast-exit checks miss.
 */
NOINLINE bool32 CustomPassive_HasQueryAbilitySlow(enum BattlerId battler,
                                                  enum Ability normalAbility,
                                                  enum Ability targetAbility,
                                                  u32 queryMode)
{
    if (targetAbility == ABILITY_NONE)
        return FALSE;

    if (queryMode == PASSIVE_QUERY_AI)
        return CustomPassive_AiGetPassive(battler) == targetAbility;

    if (!CUSTOM_PASSIVE_IS_MAYBE_ON())
        return FALSE;

    return CustomPassive_GetSecondAbility(battler, normalAbility) == targetAbility;
}

enum Ability CustomPassive_GetPublicOppPartyPassive(enum BattleTrainer trainer,
                                                    u8 partySlot,
                                                    enum Species species,
                                                    enum Ability normalAbility)
{
    enum Ability effective;

    // Reject disabled toggle or out-of-range trainer/party indices.
    if (!CustomPassive_IsEnabled()
     || (u32)trainer >= MAX_BATTLE_TRAINERS
     || partySlot >= PARTY_SIZE)
        return ABILITY_NONE;

    // Honor side-specific eligibility: opponent slots follow Cauldron/Leader mask; player slots follow species unlock.
    if (trainer == B_TRAINER_OPPONENT_A || trainer == B_TRAINER_OPPONENT_B)
    {
        if (!CustomPassive_IsOppPartySlotEligible(partySlot))
            return ABILITY_NONE;
    }
    else if (!CustomPassive_IsSpeciesUnlocked(species))
    {
        return ABILITY_NONE;
    }

    // Disclose only when the resolved species passive matches the exact previously observed ID.
    effective = CustomPassive_GetEffectiveSpeciesPassive(species, normalAbility);
    if (effective == ABILITY_NONE || sPassiveBattle.partyRevealedPassive[trainer][partySlot] != (u16)effective)
        return ABILITY_NONE;

    return effective;
}

bool32 CustomPassive_IsPassiveTrigger(enum BattlerId battler, enum Ability ability)
{
    // Fast-exit when OFF, battler out of range, ABILITY_NONE, or matching normal ability slot.
    if (!CUSTOM_PASSIVE_IS_MAYBE_ON()
     || (u32)battler >= MAX_BATTLERS_COUNT
     || ability == ABILITY_NONE
     || ability == gBattleMons[battler].ability)
        return FALSE;

    // Match against unsuppressed active passive (honoring Ability Shield under Neutralizing Gas).
    return ability == CustomPassive_GetBattlerPassiveInternal(battler, TRUE, FALSE);
}

u8 CustomPassive_GetPassState(enum CustomPassivePassSlot slot)
{
    // Guard out-of-range slot enum values.
    if ((u32)slot >= CUSTOM_PASSIVE_PASS_COUNT)
        return 0;

    // Return stored 2-pass counter or bitmask.
    return sPassiveBattle.passState[slot];
}

void CustomPassive_SetPassState(enum CustomPassivePassSlot slot, u8 state)
{
    // Guard out-of-range slot enum values.
    if ((u32)slot >= CUSTOM_PASSIVE_PASS_COUNT)
        return;

    // Store updated 2-pass counter or bitmask.
    sPassiveBattle.passState[slot] = state;
}

void CustomPassive_ClearPassStates(void)
{
    // Zero all 2-pass state-machine counters, per-battler masks, and nested frame stack.
    memset(sPassiveBattle.passState, 0, sizeof(sPassiveBattle.passState));
    sPassiveBattle.switchInPassMask = 0;
    sPassiveBattle.weatherPassMask = 0;
    sPassiveBattle.terrainPassMask = 0;
    sPassiveBattle.switchInPassDepth = 0;
}

bool32 CustomPassive_IsSwitchInPassPending(enum BattlerId battler)
{
    // Reject out-of-range battler indices.
    if ((u32)battler >= MAX_BATTLERS_COUNT)
        return FALSE;

    // Return per-battler direct Pass 1 pending bit for BS_SwitchinAbilities.
    return (sPassiveBattle.switchInPassMask & (1u << battler)) != 0u;
}

void CustomPassive_SetSwitchInPassPending(enum BattlerId battler, bool32 pending)
{
    // Reject out-of-range battler indices.
    if ((u32)battler >= MAX_BATTLERS_COUNT)
        return;

    // Set or clear per-battler direct Pass 1 pending bit for BS_SwitchinAbilities.
    if (pending)
        sPassiveBattle.switchInPassMask |= (u8)(1u << battler);
    else
        sPassiveBattle.switchInPassMask &= (u8)~(1u << battler);
}

bool32 CustomPassive_ConsumeSwitchInPassPending(enum BattlerId battler)
{
    u8 bit;

    // Reject out-of-range battler indices.
    if ((u32)battler >= MAX_BATTLERS_COUNT)
        return FALSE;

    // Atomically read and clear battler's direct Pass 1 pending bit.
    bit = (u8)(1u << battler);
    if ((sPassiveBattle.switchInPassMask & bit) == 0u)
        return FALSE;

    sPassiveBattle.switchInPassMask &= (u8)~bit;
    return TRUE;
}

bool32 CustomPassive_PushSwitchInPassFrame(enum BattlerId battler, u8 scriptStackSize)
{
    u8 depth;

    // Guard out-of-range battler or full LIFO nesting stack.
    if ((u32)battler >= MAX_BATTLERS_COUNT || sPassiveBattle.switchInPassDepth >= MAX_BATTLERS_COUNT)
        return FALSE;

    // Push owning battler and BattleScript stack depth so nested calls never clobber outer BS_SCRIPTING.
    depth = sPassiveBattle.switchInPassDepth++;
    sPassiveBattle.switchInPassBattler[depth] = (u8)battler;
    sPassiveBattle.switchInPassStackSize[depth] = scriptStackSize;
    return TRUE;
}

bool32 CustomPassive_PopSwitchInPassFrame(u8 scriptStackSize, enum BattlerId *outBattler)
{
    u8 top;

    // Empty stack or mismatched BattleScript stack depth means this is not the resuming frame.
    if (sPassiveBattle.switchInPassDepth == 0)
        return FALSE;
    top = (u8)(sPassiveBattle.switchInPassDepth - 1u);
    if (sPassiveBattle.switchInPassStackSize[top] != scriptStackSize)
        return FALSE;

    // Pop matching LIFO frame and return its saved owning battler.
    sPassiveBattle.switchInPassDepth = top;
    if (outBattler != NULL)
        *outBattler = (enum BattlerId)sPassiveBattle.switchInPassBattler[top];
    return TRUE;
}

bool32 CustomPassive_IsWeatherPassPending(enum BattlerId battler)
{
    // Reject out-of-range battler indices.
    if ((u32)battler >= MAX_BATTLERS_COUNT)
        return FALSE;

    // Return per-battler Pass 1 pending bit for BS_ActivateWeatherChangeAbilities.
    return (sPassiveBattle.weatherPassMask & (1u << battler)) != 0u;
}

void CustomPassive_SetWeatherPassPending(enum BattlerId battler, bool32 pending)
{
    // Reject out-of-range battler indices.
    if ((u32)battler >= MAX_BATTLERS_COUNT)
        return;

    // Set or clear per-battler Pass 1 pending bit for BS_ActivateWeatherChangeAbilities.
    if (pending)
        sPassiveBattle.weatherPassMask |= (u8)(1u << battler);
    else
        sPassiveBattle.weatherPassMask &= (u8)~(1u << battler);
}

bool32 CustomPassive_IsTerrainPassPending(enum BattlerId battler)
{
    // Reject out-of-range battler indices.
    if ((u32)battler >= MAX_BATTLERS_COUNT)
        return FALSE;

    // Return per-battler Pass 1 pending bit for BS_ActivateTerrainChangeAbilities.
    return (sPassiveBattle.terrainPassMask & (1u << battler)) != 0u;
}

void CustomPassive_SetTerrainPassPending(enum BattlerId battler, bool32 pending)
{
    // Reject out-of-range battler indices.
    if ((u32)battler >= MAX_BATTLERS_COUNT)
        return;

    // Set or clear per-battler Pass 1 pending bit for BS_ActivateTerrainChangeAbilities.
    if (pending)
        sPassiveBattle.terrainPassMask |= (u8)(1u << battler);
    else
        sPassiveBattle.terrainPassMask &= (u8)~(1u << battler);
}

void CustomPassive_MarkNormalOnlySwitchIn(enum BattlerId battler)
{
    // Reject out-of-range battler indices.
    if ((u32)battler >= MAX_BATTLERS_COUNT)
        return;

    // Flag battler so BS_SwitchinAbilities skips re-triggering its unchanged passive.
    sPassiveBattle.normalOnlySwitchInMask |= (u8)(1u << battler);
}

void CustomPassive_ClearNormalOnlySwitchIn(enum BattlerId battler)
{
    // Reject out-of-range battler indices.
    if ((u32)battler >= MAX_BATTLERS_COUNT)
        return;

    // Allow battler's next BS_SwitchinAbilities to run full 2-pass (Normal -> Passive).
    sPassiveBattle.normalOnlySwitchInMask &= (u8)~(1u << battler);
}

bool32 CustomPassive_ConsumeNormalOnlySwitchIn(enum BattlerId battler)
{
    u8 bit;

    // Reject out-of-range battler indices.
    if ((u32)battler >= MAX_BATTLERS_COUNT)
        return FALSE;

    // Atomically read and clear the battler's normal-only switch-in flag.
    bit = (u8)(1u << battler);
    if ((sPassiveBattle.normalOnlySwitchInMask & bit) == 0u)
        return FALSE;

    sPassiveBattle.normalOnlySwitchInMask &= (u8)~bit;
    return TRUE;
}

#if TESTING
void CustomPassive_SetBattlerPassiveForTest(enum BattlerId battler, enum Ability ability)
{
    // Reject out-of-range battler indices.
    if ((u32)battler >= MAX_BATTLERS_COUNT)
        return;

    // Inject deterministic passive ability and clear live field reveal bit.
    sPassiveBattle.activePassive[battler] = (u16)ability;
    sPassiveBattle.activeRevealedMask &= (u8)~(1u << battler);
}

void CustomPassive_SetBattleStartPassiveOverrideForTest(enum BattlerId battler, enum Ability ability)
{
    // Reject out-of-range battler indices.
    if ((u32)battler >= MAX_BATTLERS_COUNT)
        return;

    // Persist battle-start override across CustomPassive_ResetBattleState() for live battle tests.
    sTestBattleStartPassiveOverride[battler] = (u16)ability;
}

void CustomPassive_ClearBattleStartPassiveOverridesForTest(void)
{
    // Reset all test-only battle-start passive overrides.
    memset(sTestBattleStartPassiveOverride, 0, sizeof(sTestBattleStartPassiveOverride));
}
#endif

#endif // CUSTOM_PASSIVE_ABILITY

#include "global.h"
#include "battle.h"
#include "battle_gimmick.h"
#include "battle_main.h"
#include "item.h"
#include "pokemon.h"
#include "constants/abilities.h"
#include "constants/hold_effects.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/pokemon.h"
#include "constants/species.h"
#include "custom/abilities.h"
#include "custom/ai_team_select.h"
#include "custom/colosseum.h"
#include "custom/passive.h"
#if CUSTOM_BALANCE
#include "custom/balance.h"
#endif

static EWRAM_DATA struct CustomAiBattlePlan sActiveBattlePlan = {0};
static EWRAM_DATA struct Pokemon sApplySnapshot[PARTY_SIZE] = {0};
#if CUSTOM_MGBA_EXT
static EWRAM_DATA struct CustomMgbaAiSelectPacket sAiSelectReqPkt = {0};
#endif

/*
 * Computes the explicit HPTB v1.1 allowed gimmick bitmask for the active context.
 * Uses Colosseum run->activeGimmickMask whenever a run is active (including Team
 * Preview before BeginBattleContext() sets battleContextActive).
 */
static u8 ComputeActiveAllowedGimmickMask(void)
{
    u8 mask = CUSTOM_MGBA_AI_GIMMICK_MASK_EXPLICIT;
    u32 g;

#if CUSTOM_COLOSSEUM
    const struct CustomColosseumRunState *run = CustomColosseum_GetRunState();
    if (run != NULL && run->runActive)
    {
        for (g = GIMMICK_MEGA; g <= GIMMICK_TERA; g++)
        {
            if ((run->activeGimmickMask & (u8)(1u << g)) != 0)
                mask |= (u8)(1u << g);
        }
        return mask;
    }
#endif

    // Overworld / Frontier: mirror gimmicks unlocked on the player side.
    for (g = GIMMICK_MEGA; g <= GIMMICK_TERA; g++)
    {
        if (HasPlayerUnlockedGimmick((enum Gimmick)g))
            mask |= (u8)(1u << g);
    }
    return mask;
}

/*
 * Returns the effective Base Stat Total for species, respecting Balance Mode
 * base-stat overrides when ON and exact vanilla BST when OFF.
 *
 * Params:
 *   species - Species enum ID to query.
 * Returns:
 *   Sum of all six effective base stats, or 0 for SPECIES_NONE / out of range.
 */
static u32 GetSpeciesBst(enum Species species)
{
    // Reject sentinel and out-of-range species IDs before delegating.
    if (species == SPECIES_NONE || species >= NUM_SPECIES)
        return 0;

    // Delegate to the balance-aware BST helper so fallback AI matches active stats.
    return GetSpeciesBaseStatTotal(species);
}

/*
 * Checks whether a mon carries a Mega Stone, Primal Orb, or Rayquaza's Dragon
 * Ascent so fallback scoring and gimmick plans align on Mega/Primal eligibility.
 */
static bool32 MonCanMegaOrPrimal(struct Pokemon *mon)
{
    enum Species species;
    enum Item item;
    enum HoldEffect holdEffect;
    u32 m;

    if (mon == NULL)
        return FALSE;

    species = GetMonData(mon, MON_DATA_SPECIES);
    item = (enum Item)GetMonData(mon, MON_DATA_HELD_ITEM);
    holdEffect = (item != ITEM_NONE) ? GetItemHoldEffect(item) : HOLD_EFFECT_NONE;
    if (holdEffect == HOLD_EFFECT_MEGA_STONE || holdEffect == HOLD_EFFECT_PRIMAL_ORB)
        return TRUE;

    if (species == SPECIES_RAYQUAZA)
    {
        for (m = 0; m < MAX_MON_MOVES; m++)
        {
            if (GetMonData(mon, MON_DATA_MOVE1 + m) == MOVE_DRAGON_ASCENT)
                return TRUE;
        }
    }

    return FALSE;
}

static bool32 TypesInclude(u8 type1, u8 type2, u8 target)
{
    return (type1 == target || type2 == target);
}

/*
 * Populates a lightweight ROM fallback gimmick plan over the final selected
 * slice outIndices[0..outCount-1] when host HPTB RPC is unavailable or rejected.
 */
static void PopulateFallbackBattlePlan(
    const struct Pokemon *selfRoster,
    const u8 *outIndices,
    u8 outCount,
    u8 allowedGimmickMask)
{
    u8 i;
    u8 dmaxFallbackSlot = CUSTOM_MGBA_AI_SLOT_NONE;
    u32 dmaxFallbackBst = 0;
    u32 bestTeraBst = 0;
    bool32 allowMega = (allowedGimmickMask & (1u << GIMMICK_MEGA)) != 0;
    bool32 allowDmax = (allowedGimmickMask & (1u << GIMMICK_DYNAMAX)) != 0;
    bool32 allowZ = (allowedGimmickMask & ((1u << GIMMICK_ULTRA_BURST) | (1u << GIMMICK_Z_MOVE))) != 0;
    bool32 allowTera = (allowedGimmickMask & (1u << GIMMICK_TERA)) != 0;

    CustomAiTeamSelect_ResetBattlePlan();
    sActiveBattlePlan.valid = TRUE;
    sActiveBattlePlan.allowedGimmickMask = allowedGimmickMask;
    sActiveBattlePlan.activeComboMask = 0u;
    sActiveBattlePlan.recTeraIntent = CUSTOM_MGBA_AI_TERA_INTENT_AUTO;

    if (selfRoster == NULL || outIndices == NULL)
        return;

    for (i = 0; i < outCount; i++)
    {
        struct Pokemon copy = selfRoster[outIndices[i]];
        enum Species species = GetMonData(&copy, MON_DATA_SPECIES);
        enum Item item;
        enum HoldEffect holdEffect;
        u32 bst;
        bool32 isMegaCandidate;

        if (species == SPECIES_NONE || species >= NUM_SPECIES || GetMonData(&copy, MON_DATA_IS_EGG))
            continue;

        item = (enum Item)GetMonData(&copy, MON_DATA_HELD_ITEM);
        holdEffect = (item != ITEM_NONE) ? GetItemHoldEffect(item) : HOLD_EFFECT_NONE;
        bst = GetSpeciesBst(species);
        isMegaCandidate = MonCanMegaOrPrimal(&copy);

        if (allowMega && sActiveBattlePlan.recMegaSlot == CUSTOM_MGBA_AI_SLOT_NONE && isMegaCandidate)
            sActiveBattlePlan.recMegaSlot = i;

        if (allowZ && sActiveBattlePlan.recZSlot == CUSTOM_MGBA_AI_SLOT_NONE && holdEffect == HOLD_EFFECT_Z_CRYSTAL)
            sActiveBattlePlan.recZSlot = i;

        // Match CanDynamax(): Mega/Primal/Z-Crystal holders and BLOCK_AI_DYNAMAX cannot Dynamax/G-Max.
        if (allowDmax
         && !isMegaCandidate
         && holdEffect != HOLD_EFFECT_Z_CRYSTAL
         && GetMonData(&copy, MON_DATA_DYNAMAX_LEVEL) != BLOCK_AI_DYNAMAX)
        {
            if (sActiveBattlePlan.recDmaxSlot == CUSTOM_MGBA_AI_SLOT_NONE
             && GetMonData(&copy, MON_DATA_GIGANTAMAX_FACTOR) != 0)
            {
                sActiveBattlePlan.recDmaxSlot = i;
            }
            else if (dmaxFallbackSlot == CUSTOM_MGBA_AI_SLOT_NONE || bst > dmaxFallbackBst)
            {
                dmaxFallbackSlot = i;
                dmaxFallbackBst = bst;
            }
        }

        if (allowTera && !isMegaCandidate)
        {
            u8 teraType = (u8)GetMonData(&copy, MON_DATA_TERA_TYPE);
            if (teraType != TYPE_NONE && teraType != TYPE_MYSTERY && teraType < NUMBER_OF_MON_TYPES)
            {
                if (sActiveBattlePlan.recTeraSlot == CUSTOM_MGBA_AI_SLOT_NONE || bst > bestTeraBst)
                {
                    sActiveBattlePlan.recTeraSlot = i;
                    bestTeraBst = bst;
                }
            }
        }
    }

    if (allowDmax && sActiveBattlePlan.recDmaxSlot == CUSTOM_MGBA_AI_SLOT_NONE)
        sActiveBattlePlan.recDmaxSlot = dmaxFallbackSlot;
}

const struct CustomAiBattlePlan *CustomAiTeamSelect_GetBattlePlan(void)
{
    return &sActiveBattlePlan;
}

void CustomAiTeamSelect_ResetBattlePlan(void)
{
    memset(&sActiveBattlePlan, 0, sizeof(sActiveBattlePlan));
    sActiveBattlePlan.recMegaSlot = CUSTOM_MGBA_AI_SLOT_NONE;
    sActiveBattlePlan.recDmaxSlot = CUSTOM_MGBA_AI_SLOT_NONE;
    sActiveBattlePlan.recTeraSlot = CUSTOM_MGBA_AI_SLOT_NONE;
    sActiveBattlePlan.recZSlot = CUSTOM_MGBA_AI_SLOT_NONE;
}

/*
 * Computes defensive type effectiveness of atkType against a public species
 * using the ROM's gTypeEffectivenessTable (UQ_4_12 scale: 1.0 == 4096).
 */
static u32 ComputeTypeEffAgainstTypes(u8 atkType, u8 defType1, u8 defType2)
{
    u32 eff;

    // Treat unknown or hidden defender types as neutral 1.0x.
    if (atkType == TYPE_NONE || atkType >= NUMBER_OF_MON_TYPES
     || defType1 == TYPE_NONE || defType1 == TYPE_MYSTERY || defType1 >= NUMBER_OF_MON_TYPES)
        return UQ_4_12(1.0);

    eff = gTypeEffectivenessTable[atkType][defType1];
    if (defType2 != TYPE_NONE && defType2 != defType1 && defType2 != TYPE_MYSTERY && defType2 < NUMBER_OF_MON_TYPES)
        eff = uq4_12_multiply(eff, gTypeEffectivenessTable[atkType][defType2]);

    return eff;
}

/*
 * Extracts strictly public species/type information from an opponent Pokemon
 * without leaking Plate/Memory types when TypeDisplayPolicy hides them.
 */
static void ExtractPublicOppInfo(const struct Pokemon *mon, u16 *outSpecies, u8 *outType1, u8 *outType2, u8 *outPolicy, u8 *outLevel)
{
    struct Pokemon copy;
    enum Species species;
    u8 policy = TYPE_DISPLAY_PUBLIC;

    *outSpecies = SPECIES_NONE;
    *outType1 = TYPE_NONE;
    *outType2 = TYPE_NONE;
    *outPolicy = TYPE_DISPLAY_PUBLIC;
    *outLevel = 50u;

    if (mon == NULL)
        return;

    copy = *mon;
    species = GetMonData(&copy, MON_DATA_SPECIES);
    if (species == SPECIES_NONE || species >= NUM_SPECIES || GetMonData(&copy, MON_DATA_IS_EGG))
        return;

    *outLevel = (u8)GetMonData(&copy, MON_DATA_LEVEL);
#if CUSTOM_MGBA_EXT
    policy = (u8)CustomMgbaExt_GetTypeDisplayPolicy(species);
#endif
    *outPolicy = policy;

    if (policy == TYPE_DISPLAY_HIDDEN)
    {
        // Conceal Plate/Memory identity completely: collapse to base species and neutral TYPE_NONE.
        *outSpecies = (u16)GetBaseSpecies(species);
        *outType1 = TYPE_NONE;
        *outType2 = TYPE_NONE;
    }
    else if (policy == TYPE_DISPLAY_BASE_ONLY)
    {
        enum Species baseSpecies = GetBaseSpecies(species);
        *outSpecies = (u16)baseSpecies;
        // Use balance-aware type getters so host/fallback previews match battle types.
        *outType1 = GetSpeciesType(baseSpecies, 0);
        *outType2 = GetSpeciesType(baseSpecies, 1);
    }
    else
    {
        *outSpecies = (u16)species;
        *outType1 = GetSpeciesType(species, 0);
        *outType2 = GetSpeciesType(species, 1);
    }
}

/*
 * Reports whether an effective passive ability grants defensive immunity to
 * attacks of `atkType` for stock-mGBA ROM fallback candidate scoring.
 *
 * Params:
 *   passive - Effective species passive ability (ABILITY_NONE returns FALSE).
 *   atkType - Incoming public opponent STAB type ID.
 * Returns:
 *   TRUE when passive nullifies or absorbs atkType; FALSE otherwise.
 */
static bool32 DoesPassiveGrantTypeImmunity(enum Ability passive, u8 atkType)
{
    if (CustomAbilities_DoesPassiveGrantTypeImmunity(passive, atkType))
        return TRUE;

    switch (atkType)
    {
    case TYPE_GROUND:
        return (passive == ABILITY_LEVITATE || passive == ABILITY_EARTH_EATER || passive == ABILITY_EELEVATE);
    case TYPE_FIRE:
        return (passive == ABILITY_FLASH_FIRE || passive == ABILITY_WELL_BAKED_BODY);
    case TYPE_WATER:
        return (passive == ABILITY_WATER_ABSORB || passive == ABILITY_STORM_DRAIN || passive == ABILITY_DRY_SKIN);
    case TYPE_ELECTRIC:
        return (passive == ABILITY_VOLT_ABSORB || passive == ABILITY_LIGHTNING_ROD || passive == ABILITY_MOTOR_DRIVE);
    case TYPE_GRASS:
        return (passive == ABILITY_SAP_SIPPER);
    default:
        return FALSE;
    }
}

/*
 * Computes an additive ROM fallback score bonus for an active passive ability's
 * offensive multipliers, defensive bulk traits, and weather/terrain setting.
 *
 * Params:
 *   passive - Effective species passive ability (distinct from normal ability).
 * Returns:
 *   Signed score delta (0 when passive is ABILITY_NONE or untracked).
 */
static s32 ScoreSelfPassiveTraitBonus(enum Ability passive)
{
    switch (passive)
    {
    case ABILITY_HUGE_POWER:
    case ABILITY_PURE_POWER:
        return 14;
    case ABILITY_ADAPTABILITY:
    case ABILITY_TOUGH_CLAWS:
    case ABILITY_TECHNICIAN:
    case ABILITY_SHEER_FORCE:
        return 8;
    case ABILITY_MULTISCALE:
    case ABILITY_FUR_COAT:
    case ABILITY_ICE_SCALES:
        return 9;
    case ABILITY_FILTER:
    case ABILITY_SOLID_ROCK:
    case ABILITY_STURDY:
#if CUSTOM_ABILITIES
    case ABILITY_CUSTOM_LAST_SPARK:
#endif
        return 6;
    case ABILITY_DROUGHT:
    case ABILITY_DRIZZLE:
    case ABILITY_SAND_STREAM:
    case ABILITY_SNOW_WARNING:
    case ABILITY_ORICHALCUM_PULSE:
    case ABILITY_PRIMORDIAL_SEA:
    case ABILITY_DESOLATE_LAND:
    case ABILITY_DELTA_STREAM:
        return 10;
    case ABILITY_ELECTRIC_SURGE:
    case ABILITY_GRASSY_SURGE:
    case ABILITY_PSYCHIC_SURGE:
    case ABILITY_MISTY_SURGE:
    case ABILITY_HADRON_ENGINE:
        return 8;
    default:
        return CustomAbilities_GetTeamSelectPassiveBonus(passive);
    }
}

/*
 * Resolves 6-bit passive eligibility masks for AI's own roster (`selfMask`) and
 * the player's public roster (`oppMask`) under bit 29, Colosseum Cauldron/Leader
 * rules, and player per-species unlock state.
 */
static void ResolveSelectionPassiveMasks(const struct Pokemon *oppRoster,
                                         u8 oppCount,
                                         u8 *outSelfMask,
                                         u8 *outOppMask)
{
    u8 selfMask = 0u;
    u8 oppMask = 0u;

    if (CustomPassive_IsEnabled())
    {
        const struct CustomColosseumRunState *run = CustomColosseum_GetRunState();

        // In active Colosseum runs use the exact Cauldron/Leader opponent mask; outside follow all-unlocked mode.
        if (run != NULL && run->runActive)
            selfMask = run->oppPassiveEligibleMask;
        else if (CustomPassive_IsAllUnlockedMode())
            selfMask = 0x3Fu;

        if (oppRoster != NULL && oppCount > 0u)
            oppMask = CustomPassive_ComputePlayerEligibleMask(oppRoster, oppCount);
    }

    if (outSelfMask != NULL)
        *outSelfMask = selfMask;
    if (outOppMask != NULL)
        *outOppMask = oppMask;
}

/*
 * Resolves the 6-bit bluff/decoy slot mask for the active Colosseum opponent
 * roster (0 outside an active 3-layer synthesized Colosseum battle).
 */
static u8 ResolveSelectionDecoyMask(void)
{
    return (u8)(CustomColosseum_GetActiveDecoyMask() & 0x3Fu);
}

/*
 * Scores one AI candidate on ROM using strictly public opponent preview types
 * (fallback path when running on stock mGBA or real GBA hardware).
 */
static s32 ScoreSelfCandidateFallback(
    const struct Pokemon *selfMon,
    u8 selfSlot,
    const struct Pokemon *oppRoster,
    u8 oppCount,
    bool32 isDoubles,
    u8 allowedGimmickMask,
    bool32 selfPassiveEligible,
    bool32 selfDecoy)
{
    struct Pokemon selfCopy;
    enum Species selfSpecies;
    enum Species baseSpecies;
    enum Item heldItem;
    enum HoldEffect holdEffect;
    enum Ability selfPassive = ABILITY_NONE;
    u8 selfType1;
    u8 selfType2;
    enum Move moves[MAX_MON_MOVES];
    u8 moveTypes[MAX_MON_MOVES];
    u32 bst;
    u32 damagingMoves = 0;
    s32 score = 0;
    u32 p;
    u32 m;

    if (selfMon == NULL)
        return -10000;

    selfCopy = *selfMon;
    selfSpecies = GetMonData(&selfCopy, MON_DATA_SPECIES);
    if (selfSpecies == SPECIES_NONE || selfSpecies >= NUM_SPECIES || GetMonData(&selfCopy, MON_DATA_IS_EGG))
        return -10000;

    baseSpecies = GetBaseSpecies(selfSpecies);
    heldItem = (enum Item)GetMonData(&selfCopy, MON_DATA_HELD_ITEM);
    holdEffect = (heldItem != ITEM_NONE) ? GetItemHoldEffect(heldItem) : HOLD_EFFECT_NONE;
    // Resolve active balance-aware species types for matchup scoring.
    selfType1 = GetSpeciesType(selfSpecies, 0);
    selfType2 = GetSpeciesType(selfSpecies, 1);

    // Factor effective species passive only when Passive Ability mode is ON AND this slot is eligible.
    if (CustomPassive_IsEnabled() && selfPassiveEligible)
    {
        selfPassive = CustomPassive_GetEffectiveSpeciesPassive(selfSpecies, GetMonAbility(&selfCopy));
        if (selfPassive != ABILITY_NONE)
            score += ScoreSelfPassiveTraitBonus(selfPassive);
    }

    // Modest BST tier bonus (+0..25) above 520 BST.
    bst = GetSpeciesBst(selfSpecies);
    if (bst > 520u)
    {
        s32 bstBonus = (s32)((bst - 520u) / 8u);
        score += (bstBonus > 25) ? 25 : bstBonus;
    }

    // Bonus for allowed gimmick carriers in the active ruleset.
    if ((allowedGimmickMask & (1u << GIMMICK_MEGA)) != 0 && MonCanMegaOrPrimal(&selfCopy))
        score += 18;
    if ((allowedGimmickMask & ((1u << GIMMICK_ULTRA_BURST) | (1u << GIMMICK_Z_MOVE))) != 0
     && holdEffect == HOLD_EFFECT_Z_CRYSTAL)
        score += 16;
    if ((allowedGimmickMask & (1u << GIMMICK_DYNAMAX)) != 0
     && GetMonData(&selfCopy, MON_DATA_DYNAMAX_LEVEL) != BLOCK_AI_DYNAMAX
     && GetMonData(&selfCopy, MON_DATA_GIGANTAMAX_FACTOR) != 0)
    {
        score += 16;
        if (baseSpecies == SPECIES_LAPRAS || baseSpecies == SPECIES_CHARIZARD)
            score += 10;
    }

    for (m = 0; m < MAX_MON_MOVES; m++)
    {
        moves[m] = GetMonData(&selfCopy, MON_DATA_MOVE1 + m);
        moveTypes[m] = (moves[m] != MOVE_NONE) ? GetMoveType(moves[m]) : TYPE_NONE;
        if (moves[m] != MOVE_NONE && GetMoveCategory(moves[m]) != DAMAGE_CATEGORY_STATUS)
            damagingMoves++;
    }

    // Score offensive and defensive type matchups against each visible opponent species.
    for (p = 0; p < oppCount && p < PARTY_SIZE; p++)
    {
        u16 oppSpecies;
        u8 oppType1;
        u8 oppType2;
        u8 oppPolicy;
        u8 oppLevel;
        u32 bestOffEff = 0;
        u32 defEff;

        ExtractPublicOppInfo(&oppRoster[p], &oppSpecies, &oppType1, &oppType2, &oppPolicy, &oppLevel);
        if (oppSpecies == SPECIES_NONE)
            continue;

        for (m = 0; m < MAX_MON_MOVES; m++)
        {
            if (moves[m] == MOVE_NONE || GetMoveCategory(moves[m]) == DAMAGE_CATEGORY_STATUS)
                continue;
            {
                u32 eff = ComputeTypeEffAgainstTypes(moveTypes[m], oppType1, oppType2);
                if (eff > bestOffEff)
                    bestOffEff = eff;
            }
        }

        if (bestOffEff >= UQ_4_12(4.0))
            score += 20;
        else if (bestOffEff >= UQ_4_12(2.0))
            score += 10;
        else if (bestOffEff == 0)
            score -= 6;
        else if (bestOffEff < UQ_4_12(1.0))
            score -= 3;

        if (oppPolicy != TYPE_DISPLAY_HIDDEN && oppType1 != TYPE_NONE)
        {
            if (selfPassive != ABILITY_NONE && DoesPassiveGrantTypeImmunity(selfPassive, oppType1))
                defEff = 0;
            else
                defEff = ComputeTypeEffAgainstTypes(oppType1, GetSpeciesType(selfSpecies, 0), GetSpeciesType(selfSpecies, 1));
            if (oppType2 != oppType1 && oppType2 != TYPE_NONE)
            {
                u32 defEff2 = (selfPassive != ABILITY_NONE && DoesPassiveGrantTypeImmunity(selfPassive, oppType2))
                    ? 0
                    : ComputeTypeEffAgainstTypes(oppType2, GetSpeciesType(selfSpecies, 0), GetSpeciesType(selfSpecies, 1));
                if (defEff2 > defEff)
                    defEff = defEff2;
            }

            if (defEff >= UQ_4_12(4.0))
                score -= 18;
            else if (defEff >= UQ_4_12(2.0))
                score -= 8;
            else if (defEff == 0)
                score += 10;
            else if (defEff <= UQ_4_12(0.25))
                score += 8;
            else if (defEff < UQ_4_12(1.0))
                score += 5;

            if (selfPassive == ABILITY_WIND_RIDER && TypesInclude(oppType1, oppType2, TYPE_FLYING))
                score += 4;

            // Lightweight type-intrinsic bonuses against visible opponent threats.
            if (TypesInclude(selfType1, selfType2, TYPE_GHOST)
             && (TypesInclude(oppType1, oppType2, TYPE_FIGHTING) || TypesInclude(oppType1, oppType2, TYPE_NORMAL)))
                score += 4;
            if (TypesInclude(selfType1, selfType2, TYPE_GRASS)
             && (TypesInclude(oppType1, oppType2, TYPE_GRASS) || TypesInclude(oppType1, oppType2, TYPE_POISON)))
                score += 4;
            if (TypesInclude(selfType1, selfType2, TYPE_DARK)
             && (TypesInclude(oppType1, oppType2, TYPE_PSYCHIC) || TypesInclude(oppType1, oppType2, TYPE_GHOST)))
                score += 4;
        }
    }

    // Format-specific adjustments: avoid dead Doubles support in Singles, value utility in Doubles.
    if (!isDoubles)
    {
        if (damagingMoves <= 1u)
            score -= 20;

        if (selfSpecies == SPECIES_TATSUGIRI
         || selfSpecies == SPECIES_TATSUGIRI_DROOPY
         || selfSpecies == SPECIES_TATSUGIRI_STRETCHY)
            score -= 80;

        for (m = 0; m < MAX_MON_MOVES; m++)
        {
            if (moves[m] == MOVE_FOLLOW_ME
             || moves[m] == MOVE_RAGE_POWDER
             || moves[m] == MOVE_HELPING_HAND
             || moves[m] == MOVE_WIDE_GUARD)
                score -= 18;
        }

        if (selfSlot == 0)
            score += 6;
    }
    else
    {
        for (m = 0; m < MAX_MON_MOVES; m++)
        {
            if (moves[m] == MOVE_FAKE_OUT
             || moves[m] == MOVE_TAILWIND
             || moves[m] == MOVE_TRICK_ROOM
             || moves[m] == MOVE_FOLLOW_ME
             || moves[m] == MOVE_RAGE_POWDER
             || moves[m] == MOVE_WIDE_GUARD)
                score += 4;
        }
    }

    // Soft bluff/decoy penalty: bench decoy slots on neutral matchups while still allowing extreme counters.
    if (selfDecoy)
        score -= 28;

    return score;
}

/*
 * Applies SplitMix32 finalizer avalanche matching host poketopia_ai_select.c
 * so sequential counters or GBA RNG states spread cleanly across weight buckets.
 */
static u32 MixSelectionSeedRom(u32 seed)
{
    u32 x = seed + 0x9E3779B9u;
    x = (x ^ (x >> 16)) * 0x85EBCA6Bu;
    x = (x ^ (x >> 13)) * 0xC2B2AE35u;
    x ^= (x >> 16);
    return x;
}

/*
 * Selects up to pickCount distinct indices using the lightweight ROM heuristic
 * fallback (stock mGBA / hardware path). Applies close-margin quadratic-decay
 * lead variety across up to 3 candidates when selectionSeed != 0 and
 * selectionContext >= LOSS_RETRY while preserving strict rank-1 determinism
 * when selectionSeed == 0 or FIRST_MEETING / DETERMINISTIC.
 */
static u8 SelectIndicesFallbackRom(
    const struct Pokemon *selfRoster,
    u8 selfCount,
    const struct Pokemon *oppRoster,
    u8 oppCount,
    bool32 isDoubles,
    u8 pickCount,
    u8 hintCoreMask,
    bool32 aceReserveLast,
    u8 allowedGimmickMask,
    u8 selfPassiveMask,
    u8 selfDecoyMask,
    u8 selectionContext,
    u32 selectionSeed,
    u8 *outIndices,
    u8 *outSelectedRank,
    u8 *outVariantCount)
{
    s32 scores[PARTY_SIZE];
    bool8 picked[PARTY_SIZE];
    u8 outCount = 0;
    u8 i;

    if (outSelectedRank != NULL)
        *outSelectedRank = 0u;
    if (outVariantCount != NULL)
        *outVariantCount = 1u;

    // Without visible opponent preview data, keep original deterministic roster order.
    if (oppRoster == NULL || oppCount == 0)
    {
        for (i = 0; i < pickCount; i++)
            outIndices[i] = i;
        return pickCount;
    }

    memset(picked, 0, sizeof(picked));
    for (i = 0; i < selfCount; i++)
        scores[i] = ScoreSelfCandidateFallback(&selfRoster[i], i, oppRoster, oppCount, isDoubles, allowedGimmickMask,
            (selfPassiveMask & (1u << i)) != 0u, (selfDecoyMask & (1u << i)) != 0u);

    // Preserve explicit opening core hints in Doubles when running on stock mGBA fallback.
    if (isDoubles && hintCoreMask != 0u)
    {
        for (i = 0; i < selfCount && outCount < pickCount && outCount < 2u; i++)
        {
            if (hintCoreMask & (1u << i))
            {
                outIndices[outCount++] = i;
                picked[i] = TRUE;
            }
        }
    }

    // Apply close-margin top-3 quadratic-decay variety on the first unpicked slot (typically lead).
    if (outCount < pickCount)
    {
        u8 ranked[PARTY_SIZE];
        u8 rankedCount = 0u;
        u8 j;

        // Collect and deterministically sort unpicked candidates by descending score.
        for (i = 0; i < selfCount; i++)
        {
            if (!picked[i])
                ranked[rankedCount++] = i;
        }
        for (i = 0; i < rankedCount; i++)
        {
            for (j = (u8)(i + 1u); j < rankedCount; j++)
            {
                if (scores[ranked[j]] > scores[ranked[i]]
                 || (scores[ranked[j]] == scores[ranked[i]] && ranked[j] < ranked[i]))
                {
                    u8 tmp = ranked[i];
                    ranked[i] = ranked[j];
                    ranked[j] = tmp;
                }
            }
        }

        if (rankedCount > 0u)
        {
            s32 bestScore = scores[ranked[0]];
            s32 absTop = (bestScore >= 0) ? bestScore : -bestScore;
            s32 maxGap = (absTop * 10) / 100;
            u8 candCount = 1u;
            u8 chosenRank = 0u;
            s32 ctxFactor = 0;

            if (maxGap < 10)
                maxGap = 10;
            else if (maxGap > 24)
                maxGap = 24;

            for (i = 1u; i < rankedCount && candCount < 3u; i++)
            {
                if (bestScore - scores[ranked[i]] < maxGap)
                    candCount++;
                else
                    break;
            }

            if (outVariantCount != NULL)
                *outVariantCount = candCount;

            if (selectionSeed != 0u)
            {
                if (selectionContext == CUSTOM_MGBA_AI_SELECT_CTX_LOSS_RETRY)
                    ctxFactor = 600;
                else if (selectionContext == CUSTOM_MGBA_AI_SELECT_CTX_REMATCH_VARIETY)
                    ctxFactor = 1000;
            }

            if (ctxFactor > 0 && candCount >= 2u)
            {
                u32 weights[3] = { 1000u, 0u, 0u };
                u32 totalW = weights[0];
                s32 denom = maxGap * maxGap;

                for (i = 1u; i < candCount; i++)
                {
                    s32 rem = maxGap - (bestScore - scores[ranked[i]]);
                    if (rem > 0)
                    {
                        s32 baseW = (1000 * rem * rem) / denom;
                        s32 effW = (baseW * ctxFactor) / 1000;
                        if (effW > 0)
                        {
                            weights[i] = (u32)effW;
                            totalW += weights[i];
                        }
                    }
                }

                if (totalW > weights[0])
                {
                    u32 roll = MixSelectionSeedRom(selectionSeed) % totalW;
                    u32 accum = 0u;
                    for (i = 0u; i < candCount; i++)
                    {
                        accum += weights[i];
                        if (roll < accum)
                        {
                            chosenRank = i;
                            break;
                        }
                    }
                }
            }

            if (outSelectedRank != NULL)
                *outSelectedRank = chosenRank;

            outIndices[outCount++] = ranked[chosenRank];
            picked[ranked[chosenRank]] = TRUE;
        }
    }

    // Greedily fill remaining slots by descending matchup score with deterministic tie-break.
    while (outCount < pickCount)
    {
        u8 bestIdx = PARTY_SIZE;
        s32 bestScore = -100000;

        for (i = 0; i < selfCount; i++)
        {
            if (picked[i])
                continue;
            if (bestIdx == PARTY_SIZE || scores[i] > bestScore)
            {
                bestIdx = i;
                bestScore = scores[i];
            }
        }
        if (bestIdx >= selfCount)
            break;

        outIndices[outCount++] = bestIdx;
        picked[bestIdx] = TRUE;
    }

    // In Singles with Ace ordering enabled, reserve the top counter in the final slot.
    if (!isDoubles && aceReserveLast && outCount >= 2u)
    {
        u8 ace = outIndices[0];
        for (i = 0; i + 1u < outCount; i++)
            outIndices[i] = outIndices[i + 1u];
        outIndices[outCount - 1u] = ace;
    }

    return outCount;
}

u8 CustomAiTeamSelect_ComputeTargetPickCount(u8 oppCount, bool32 isDoubles, bool32 trimAtFourOrMore)
{
    u8 clamped = (oppCount > PARTY_SIZE) ? PARTY_SIZE : oppCount;
    u8 formatCap;

    // Guard against empty rosters.
    if (clamped == 0)
        return 0;

    // Only trim rosters with 4+ mons when trimming is enabled (user rule: >=4 trims to 3/4).
    if (!trimAtFourOrMore || clamped < 4u)
        return clamped;

    formatCap = isDoubles ? 4u : 3u;
    return (clamped < formatCap) ? clamped : formatCap;
}

bool32 CustomAiTeamSelect_ValidateIndices(const u8 *indices, u8 count, u8 exactCount, u8 rosterCount)
{
    bool8 seen[PARTY_SIZE];
    u8 i;

    // Reject NULL buffers, mismatched counts, or out-of-range roster sizes.
    if (indices == NULL || count == 0 || count != exactCount || rosterCount == 0 || rosterCount > PARTY_SIZE)
        return FALSE;

    memset(seen, 0, sizeof(seen));
    for (i = 0; i < count; i++)
    {
        u8 idx = indices[i];
        if (idx >= rosterCount || seen[idx])
            return FALSE;
        seen[idx] = TRUE;
    }

    // Every index is unique and within [0, rosterCount).
    return TRUE;
}

#if CUSTOM_MGBA_EXT
/*
 * Builds a 464-byte HPTB v1.1 AI team-selection RPC request packet with
 * balance-aware species types and active balanceModeMask.
 *
 * Params:
 *   selfRoster     - AI-side candidate party array (must be non-NULL).
 *   selfCount      - Number of entries in selfRoster (clamped to PARTY_SIZE).
 *   oppRoster      - Optional opponent Team Preview roster (public fields only).
 *   oppCount       - Number of entries in oppRoster (clamped to PARTY_SIZE).
 *   isDoubles      - Non-zero for Doubles format, zero for Singles.
 *   pickCount      - Desired selection count (clamped to [1..clampedSelf]).
 *   hintCoreMask   - Soft core hint bitmask for Doubles openings.
 *   aceReserveLast - Non-zero to reserve the top Singles closer last.
 *   outPkt         - Destination 464-byte packet buffer (must be non-NULL).
 * Returns:
 *   TRUE when outPkt is populated; FALSE on NULL pointers or selfCount == 0.
 * Preconditions:
 *   SaveBlock3 pointers are initialized when reading balance mode flags.
 * Postconditions:
 *   outPkt carries zeroed tail padding, active balanceModeMask, balance-aware
 *   self/opponent types, and strictly public opponent preview metadata.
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
    struct CustomMgbaAiSelectPacket *outPkt)
{
    u8 i;
    u8 clampedSelf;
    u8 clampedOpp;

    // Guard invalid arguments or empty AI roster.
    if (selfRoster == NULL || selfCount == 0 || outPkt == NULL)
        return FALSE;

    clampedSelf = (selfCount > PARTY_SIZE) ? PARTY_SIZE : selfCount;
    clampedOpp = (oppRoster != NULL) ? ((oppCount > PARTY_SIZE) ? PARTY_SIZE : oppCount) : 0u;
    if (pickCount == 0 || pickCount > clampedSelf)
        pickCount = clampedSelf;

    memset(outPkt, 0, sizeof(*outPkt));
    outPkt->magic = CUSTOM_MGBA_EXT_AI_SELECT_MAGIC;
    outPkt->version = CUSTOM_MGBA_EXT_ABI_VERSION;
    outPkt->commandId = CUSTOM_MGBA_CMD_AI_SELECT_V1;
    outPkt->format = isDoubles ? 1u : 0u;
    outPkt->selfCount = clampedSelf;
    outPkt->oppCount = clampedOpp;
    outPkt->pickCount = pickCount;
    outPkt->hintCoreMask = hintCoreMask;
    outPkt->aceReserveLast = aceReserveLast ? 1u : 0u;
    outPkt->allowedGimmickMask = ComputeActiveAllowedGimmickMask();
#if CUSTOM_BALANCE
    outPkt->balanceModeMask = CustomBalance_GetActiveModeMask();
#elif CUSTOM_PASSIVE_ABILITY
    if (CustomPassive_IsEnabled())
        outPkt->balanceModeMask |= (1u << 5);
#endif
    {
        u8 selfPassiveMask = 0u;
        u8 oppPassiveMask = 0u;
        u8 selfDecoyMask = ResolveSelectionDecoyMask();
        ResolveSelectionPassiveMasks(oppRoster, clampedOpp, &selfPassiveMask, &oppPassiveMask);
        outPkt->selfPassiveEligibleMask = (u8)(CUSTOM_MGBA_AI_PASSIVE_MASK_EXPLICIT | (selfPassiveMask & 0x3Fu));
        outPkt->oppPassiveEligibleMask = (u8)(CUSTOM_MGBA_AI_PASSIVE_MASK_EXPLICIT | (oppPassiveMask & 0x3Fu));
        outPkt->selfDecoyMask = (u8)(CUSTOM_MGBA_AI_DECOY_MASK_EXPLICIT | (selfDecoyMask & 0x3Fu));
    }

    // Serialize AI's own full roster (runtime moves, ability, item, Tera, stats).
    for (i = 0; i < clampedSelf; i++)
    {
        struct Pokemon copy = selfRoster[i];
        enum Species species = GetMonData(&copy, MON_DATA_SPECIES);
        struct CustomMgbaAiSelectSelfMon *dst = &outPkt->selfParty[i];
        u8 gflags = 0;

        if (species == SPECIES_NONE || species >= NUM_SPECIES || GetMonData(&copy, MON_DATA_IS_EGG))
            continue;

        dst->species = (u16)species;
        dst->item = (u16)GetMonData(&copy, MON_DATA_HELD_ITEM);
        dst->ability = (u16)GetMonAbility(&copy);
        dst->moves[0] = (u16)GetMonData(&copy, MON_DATA_MOVE1);
        dst->moves[1] = (u16)GetMonData(&copy, MON_DATA_MOVE2);
        dst->moves[2] = (u16)GetMonData(&copy, MON_DATA_MOVE3);
        dst->moves[3] = (u16)GetMonData(&copy, MON_DATA_MOVE4);
        dst->teraType = (u8)GetMonData(&copy, MON_DATA_TERA_TYPE);
        dst->level = (u8)GetMonData(&copy, MON_DATA_LEVEL);
        dst->type1 = GetSpeciesType(species, 0);
        dst->type2 = GetSpeciesType(species, 1);
        dst->stats[0] = (u16)GetMonData(&copy, MON_DATA_MAX_HP);
        dst->stats[1] = (u16)GetMonData(&copy, MON_DATA_ATK);
        dst->stats[2] = (u16)GetMonData(&copy, MON_DATA_DEF);
        dst->stats[3] = (u16)GetMonData(&copy, MON_DATA_SPATK);
        dst->stats[4] = (u16)GetMonData(&copy, MON_DATA_SPDEF);
        dst->stats[5] = (u16)GetMonData(&copy, MON_DATA_SPEED);

        if (GetMonData(&copy, MON_DATA_GIGANTAMAX_FACTOR))
            gflags |= CUSTOM_MGBA_AI_SELF_GFLAG_GIGANTAMAX;
        if ((outPkt->allowedGimmickMask & (1u << GIMMICK_DYNAMAX)) != 0
         && GetMonData(&copy, MON_DATA_DYNAMAX_LEVEL) != BLOCK_AI_DYNAMAX)
            gflags |= CUSTOM_MGBA_AI_SELF_GFLAG_CAN_DYNAMAX;
        dst->gimmickFlags = gflags;
    }

    // Serialize opponent's public Team Preview info. Under Open Team Sheet, also populate
    // symmetric OTS fields (item/ability/moves/Tera/nature, strictly NO EV/IV stats) and
    // BO3 prior-game public pick/lead masks.
    {
        bool32 openSheet = FALSE;
        bool32 isBo3 = FALSE;
#if CUSTOM_COLOSSEUM
        const struct CustomColosseumRunState *run = CustomColosseum_GetRunState();
        if (run != NULL && run->runActive && run->specialBattleKind == CUSTOM_MGBA_COLOSSEUM_SPECIAL_NONE)
        {
            openSheet = CustomColosseum_IsCurrentRoundOpenSheet();
            isBo3 = CustomColosseum_IsCurrentRoundBo3();
            if (openSheet)
                outPkt->sheetFlags |= CUSTOM_MGBA_AI_SELECT_SHEET_OPEN;
            if (isBo3)
            {
                outPkt->sheetFlags |= (u8)(CUSTOM_MGBA_AI_SELECT_SHEET_BO3
                                         | ((run->bo3GameIndex & 0x03u) << CUSTOM_MGBA_AI_SELECT_SHEET_GAME_SHIFT));
                outPkt->bo3PrevOppPickedMask = (u8)(run->bo3PrevPlayerPickedMask & 0x3Fu);
                outPkt->bo3PrevOppLeadMask = (u8)(run->bo3PrevPlayerLeadMask & 0x3Fu);
            }
        }
#endif
        for (i = 0; i < clampedOpp; i++)
        {
            struct CustomMgbaAiSelectOppMon *dst = &outPkt->oppParty[i];
            if (openSheet)
            {
                struct Pokemon copy = oppRoster[i];
                enum Species sp = GetMonData(&copy, MON_DATA_SPECIES);
                if (sp != SPECIES_NONE && sp < NUM_SPECIES && !GetMonData(&copy, MON_DATA_IS_EGG))
                {
                    enum Item item = (enum Item)GetMonData(&copy, MON_DATA_HELD_ITEM);
                    struct CustomMgbaAiOppOtsMon *ots = &outPkt->oppOts[i];
                    u8 gflags = 0u;

                    dst->species = (u16)sp;
                    dst->level = (u8)GetMonData(&copy, MON_DATA_LEVEL);
                    dst->typeDisplayPolicy = (u8)TYPE_DISPLAY_PUBLIC;
                    CustomMgbaExt_ResolveOpenSheetTypes(sp, item, &dst->type1, &dst->type2);

                    ots->item = (u16)item;
                    ots->ability = (u16)GetMonAbility(&copy);
                    ots->moves[0] = (u16)GetMonData(&copy, MON_DATA_MOVE1);
                    ots->moves[1] = (u16)GetMonData(&copy, MON_DATA_MOVE2);
                    ots->moves[2] = (u16)GetMonData(&copy, MON_DATA_MOVE3);
                    ots->moves[3] = (u16)GetMonData(&copy, MON_DATA_MOVE4);
                    ots->teraType = (u8)GetMonData(&copy, MON_DATA_TERA_TYPE);
                    ots->nature = (u8)GetMonData(&copy, MON_DATA_HIDDEN_NATURE);
                    if (GetMonData(&copy, MON_DATA_GIGANTAMAX_FACTOR))
                        gflags |= CUSTOM_MGBA_AI_SELF_GFLAG_GIGANTAMAX;
                    if ((outPkt->allowedGimmickMask & (1u << GIMMICK_DYNAMAX)) != 0
                     && GetMonData(&copy, MON_DATA_DYNAMAX_LEVEL) != BLOCK_AI_DYNAMAX)
                        gflags |= CUSTOM_MGBA_AI_SELF_GFLAG_CAN_DYNAMAX;
                    ots->gimmickFlags = gflags;
                    ots->flags = CUSTOM_MGBA_AI_SELECT_OTS_FLAG_VALID;
                }
            }
            else
            {
                ExtractPublicOppInfo(&oppRoster[i],
                                     &dst->species,
                                     &dst->type1,
                                     &dst->type2,
                                     &dst->typeDisplayPolicy,
                                     &dst->level);
            }
        }
        (void)isBo3;
    }

    return TRUE;
}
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
    struct CustomMgbaAiSelectPacket *outPkt)
{
    if (!CustomAiTeamSelect_BuildPacket(
            selfRoster, selfCount, oppRoster, oppCount,
            isDoubles, pickCount, hintCoreMask, aceReserveLast, outPkt))
        return FALSE;

    outPkt->selectionContext = selectionContext;
    outPkt->selectionSeed = selectionSeed;
    return TRUE;
}
#endif

/*
 * Guarantees at least 1 passive-eligible AI mon enters the selected battle slice
 * whenever selfPassiveMask != 0, replacing only the trailing bench slot with the
 * highest-scoring eligible candidate so opening lead/core pairs stay intact.
 */
static bool32 EnforceMinOneEligiblePassive(
    const struct Pokemon *selfRoster,
    u8 selfCount,
    const struct Pokemon *oppRoster,
    u8 oppCount,
    bool32 isDoubles,
    u8 allowedGimmickMask,
    u8 selfPassiveMask,
    u8 *outIndices,
    u8 pickCount)
{
    u8 i;
    u8 bestSlot = PARTY_SIZE;
    s32 bestScore = -100000;

    if (selfPassiveMask == 0u || outIndices == NULL || pickCount == 0u)
        return FALSE;

    // Already satisfied if any selected index carries an eligible passive.
    for (i = 0; i < pickCount; i++)
    {
        if (outIndices[i] < selfCount && (selfPassiveMask & (1u << outIndices[i])) != 0u)
            return FALSE;
    }

    // Pick the highest-scoring eligible candidate not yet selected.
    for (i = 0; i < selfCount; i++)
    {
        s32 score;

        if ((selfPassiveMask & (1u << i)) == 0u)
            continue;
        score = ScoreSelfCandidateFallback(&selfRoster[i], i, oppRoster, oppCount, isDoubles, allowedGimmickMask,
            TRUE, (ResolveSelectionDecoyMask() & (1u << i)) != 0u);
        if (bestSlot == PARTY_SIZE || score > bestScore)
        {
            bestSlot = i;
            bestScore = score;
        }
    }

    if (bestSlot < selfCount)
    {
        outIndices[pickCount - 1u] = bestSlot;
        return TRUE;
    }
    return FALSE;
}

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
    struct CustomAiTeamSelectDiag *outDiag)
{
    u8 clampedSelf;
    u8 targetPick;
    u8 fallbackCount;
    u8 fallbackRank = 0u;
    u8 fallbackVariants = 1u;
    u8 allowedGimmickMask;
    u8 selfPassiveMask = 0u;
    u8 oppPassiveMask = 0u;
    u8 selfDecoyMask = 0u;

    if (outDiag != NULL)
        memset(outDiag, 0, sizeof(*outDiag));
    CustomAiTeamSelect_ResetBattlePlan();

    // Guard invalid pointers or empty capacity.
    if (selfRoster == NULL || selfCount == 0 || outIndices == NULL || maxOutCount == 0)
        return 0;

    allowedGimmickMask = ComputeActiveAllowedGimmickMask();
    clampedSelf = (selfCount > PARTY_SIZE) ? PARTY_SIZE : selfCount;
    ResolveSelectionPassiveMasks(oppRoster, (oppCount > PARTY_SIZE) ? PARTY_SIZE : oppCount, &selfPassiveMask, &oppPassiveMask);
    selfDecoyMask = ResolveSelectionDecoyMask();
    targetPick = (pickCount > 0u) ? pickCount : (isDoubles ? 4u : 3u);
    if (targetPick > clampedSelf)
        targetPick = clampedSelf;
    if (targetPick > maxOutCount)
        targetPick = maxOutCount;

    // Single-mon pick from a 1-mon roster needs no RPC round-trip.
    if (clampedSelf == 1u)
    {
        outIndices[0] = 0u;
        PopulateFallbackBattlePlan(selfRoster, outIndices, 1u, allowedGimmickMask);
        if (outDiag != NULL)
        {
            outDiag->selectedCount = 1u;
            outDiag->selectedRank = 0u;
            outDiag->variantCount = 1u;
        }
        return 1u;
    }

#if CUSTOM_MGBA_EXT
    // Attempt synchronous host RPC when Poketopia-extended mGBA is attached and opponent info exists.
    if (oppRoster != NULL && oppCount > 0 && CustomMgbaExt_Probe())
    {
        if (CustomAiTeamSelect_BuildPacketWithVariety(
                selfRoster, clampedSelf, oppRoster, oppCount,
                isDoubles, targetPick, hintCoreMask, aceReserveLast,
                selectionContext, selectionSeed, &sAiSelectReqPkt)
         && CustomMgbaExt_RequestAiTeamSelect(&sAiSelectReqPkt, NULL))
        {
            const struct CustomMgbaAiSelectPacket *resp = CustomMgbaExt_GetLastAiSelectPacket();
            if (resp != NULL
             && CustomAiTeamSelect_ValidateIndices(resp->outIndices, resp->outCount, targetPick, clampedSelf))
            {
                bool32 swappedPassive;
                memcpy(outIndices, resp->outIndices, targetPick);
                swappedPassive = EnforceMinOneEligiblePassive(selfRoster, clampedSelf, oppRoster, oppCount,
                    isDoubles, allowedGimmickMask, selfPassiveMask, outIndices, targetPick);
                if (swappedPassive)
                {
                    PopulateFallbackBattlePlan(selfRoster, outIndices, targetPick, allowedGimmickMask);
                    sActiveBattlePlan.activeComboMask = resp->outDetectedSelfCombo;
                }
                else
                {
                    sActiveBattlePlan.valid = TRUE;
                    sActiveBattlePlan.allowedGimmickMask = sAiSelectReqPkt.allowedGimmickMask;
                    sActiveBattlePlan.activeComboMask = resp->outDetectedSelfCombo;
                    if (resp->outExtFlags & CUSTOM_MGBA_AI_EXT_FLAG_GIMMICK_PLAN)
                    {
                        sActiveBattlePlan.recMegaSlot = resp->outGimmickPlan.recMegaSlot;
                        sActiveBattlePlan.recDmaxSlot = resp->outGimmickPlan.recDmaxSlot;
                        sActiveBattlePlan.recTeraSlot = resp->outGimmickPlan.recTeraSlot;
                        sActiveBattlePlan.recZSlot = resp->outGimmickPlan.recZSlot;
                        sActiveBattlePlan.recTeraIntent = resp->outGimmickPlan.recTeraIntent;
                    }
                }
                if (outDiag != NULL)
                {
                    outDiag->usedHostRpc = TRUE;
                    outDiag->selectedCount = targetPick;
                    outDiag->selectedRank = resp->outSelectedRank;
                    outDiag->variantCount = resp->outVariantCount;
                    outDiag->plansEvaluated = resp->outPlansEvaluated;
                    outDiag->detectedSelfCombo = resp->outDetectedSelfCombo;
                    outDiag->detectedOppCombo = resp->outDetectedOppCombo;
                    outDiag->bestScore = resp->outBestScore;
                    outDiag->worstScore = resp->outWorstScore;
                }
                return targetPick;
            }
        }
    }
#endif

    // Transparent fallback for stock mGBA, real GBA hardware, or missing host TSVs.
    fallbackCount = SelectIndicesFallbackRom(
        selfRoster, clampedSelf, oppRoster, oppCount,
        isDoubles, targetPick, hintCoreMask, aceReserveLast,
        allowedGimmickMask, selfPassiveMask, selfDecoyMask, selectionContext, selectionSeed,
        outIndices, &fallbackRank, &fallbackVariants);
    EnforceMinOneEligiblePassive(selfRoster, clampedSelf, oppRoster, oppCount,
        isDoubles, allowedGimmickMask, selfPassiveMask, outIndices, fallbackCount);
    PopulateFallbackBattlePlan(selfRoster, outIndices, fallbackCount, allowedGimmickMask);
    if (outDiag != NULL)
    {
        outDiag->selectedCount = fallbackCount;
        outDiag->selectedRank = fallbackRank;
        outDiag->variantCount = fallbackVariants;
    }
    return fallbackCount;
}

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
    struct CustomAiTeamSelectDiag *outDiag)
{
    return CustomAiTeamSelect_ChooseIndicesWithVariety(
        selfRoster, selfCount, oppRoster, oppCount,
        isDoubles, pickCount, hintCoreMask, aceReserveLast,
        CUSTOM_MGBA_AI_SELECT_CTX_DETERMINISTIC, 0u,
        outIndices, maxOutCount, outDiag);
}

u8 CustomAiTeamSelect_ApplyToParty(
    struct Pokemon *selfParty,
    u8 selfCount,
    const struct Pokemon *oppRoster,
    u8 oppCount,
    bool32 isDoubles,
    u8 pickCount,
    u8 hintCoreMask,
    bool32 aceReserveLast,
    struct CustomAiTeamSelectDiag *outDiag)
{
    u8 selected[PARTY_SIZE];
    u8 clampedSelf;
    u8 outCount;
    u8 i;

    // Guard NULL party or zero count.
    if (selfParty == NULL || selfCount == 0)
        return 0;

    clampedSelf = (selfCount > PARTY_SIZE) ? PARTY_SIZE : selfCount;
    for (i = 0; i < clampedSelf; i++)
        sApplySnapshot[i] = selfParty[i];

    outCount = CustomAiTeamSelect_ChooseIndices(
        sApplySnapshot, clampedSelf, oppRoster, oppCount,
        isDoubles, pickCount, hintCoreMask, aceReserveLast,
        selected, PARTY_SIZE, outDiag);
    if (outCount == 0)
        return 0;

    // Materialize chosen order in front and clear any trimmed trailing slots.
    for (i = 0; i < outCount; i++)
        selfParty[i] = sApplySnapshot[selected[i]];
    for (i = outCount; i < PARTY_SIZE; i++)
        ZeroMonData(&selfParty[i]);

    return outCount;
}

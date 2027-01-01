#include "global.h"
#include "event_data.h"
#include "pokemon.h"
#include "pokemon_storage_system.h"
#include "random.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/pokemon.h"
#include "constants/species.h"
#include "custom/colosseum.h"
#include "custom/economy.h"
#include "custom/mgba_ext.h"
#include "custom/save_data.h"
#include "custom/scout.h"
#include "custom/species_rank.h"
#include "custom/state_editor.h"
#if CUSTOM_QUEST
#include "custom/quest.h"
#endif

#if CUSTOM_SCOUT

/* =========================================================================
 * Static ROM tier descriptors & rarity weight tables (provisional values)
 * ========================================================================= */

static const struct CustomScoutTierDef sTierDefs[CUSTOM_SCOUT_TIER_COUNT] =
{
    [0] = {
        .tier = 0,
        .nameUtf8 = "ティア1：ベーシック",
        .unlockHintUtf8 = "初期解放",
        .weights       = { 75, 25,  0,  0 },
        .masterWeights = { 75, 25,  0,  0 },
    },
    [1] = {
        .tier = 1,
        .nameUtf8 = "ティア2：スタンダード",
        .unlockHintUtf8 = "ゲートコロシアム制覇で解放",
        .weights       = { 55, 35, 10,  0 },
        .masterWeights = { 45, 40, 15,  0 },
    },
    [2] = {
        .tier = 2,
        .nameUtf8 = "ティア3：エリート",
        .unlockHintUtf8 = "サンセット/ファクトリー/中級施設制覇で解放",
        .weights       = { 35, 40, 20,  5 },
        .masterWeights = { 25, 40, 25, 10 },
    },
    [3] = {
        .tier = 3,
        .nameUtf8 = "ティア4：マスター",
        .unlockHintUtf8 = "キャッスルまたはスタービュー制覇で解放",
        .weights       = { 20, 35, 30, 15 },
        .masterWeights = { 10, 30, 35, 25 },
    },
};

/* =========================================================================
 * Generated ROM Scout Catalog & Direct Sort Tables (675 eligible species)
 *
 * Generated from Phase A-1 species ranks, curated_scout_sets.tsv,
 * moves_info.h, porymoves JSONs, and level_up_learnsets/gen_9.h.
 *   - N  (255 entries, Tier 0): F (3), E (16), D (27), C (209)
 *   - R  (266 entries, Tier 1): B (266)
 *   - SR (125 entries, Tier 2): A (98), S (27)
 *   - UR ( 29 entries, Tier 3): SS (24), EX (5)
 *
 * Held items are intentionally omitted (ITEM_NONE) so Scout never bypasses
 * BP Item Packs; form-changing items (Rusted Sword/Shield, Masks, Plates)
 * are obtained via BP Exchange.
 * ========================================================================= */

#include "data/custom/generated_scout_catalog.h"

static EWRAM_DATA struct CustomScoutSession sScoutSession = {0};

/* =========================================================================
 * Internal helpers
 * ========================================================================= */

static void ConvertChampionsPointsToVanillaEvs(const u8 points[6], u8 outEvs[6])
{
    u32 i;
    u16 remaining = MAX_TOTAL_EVS;

    // Convert Champions ability points [0..32] (sum <= 66) into legal Vanilla EVs.
    for (i = 0; i < 6; i++)
    {
        u16 ev;
        u8 pt = points[i];

        if (pt > CUSTOM_STATE_EDITOR_MAX_STAT_POINTS)
            pt = CUSTOM_STATE_EDITOR_MAX_STAT_POINTS;

        if (pt == 0)
            ev = 0;
        else if (pt == 1)
            ev = 4;
        else
            ev = (u16)(pt * 8u - 4u);

        if (ev > MAX_PER_STAT_EVS)
            ev = MAX_PER_STAT_EVS;
        if (ev > remaining)
            ev = remaining;

        outEvs[i] = (u8)ev;
        remaining = (u16)(remaining - ev);
    }
}

static bool32 HasCupClearAtLeast(enum CustomColosseumId cupId, u8 minRank)
{
    const struct CustomColosseumCupRecord *rec;

    if (!CustomSave_IsValid() || cupId >= CUSTOM_COLOSSEUM_COUNT)
        return FALSE;

    rec = CustomSave_GetColosseumCupRecordConst(&gSaveBlock3Ptr->custom, cupId);
    if (rec == NULL)
        return FALSE;
    return (rec->singlesClearRank >= minRank || rec->doublesClearRank >= minRank) ? TRUE : FALSE;
}

static bool32 HasMidTierCupClearAtLeast(u8 minRank)
{
    // Include all 6 non-Gate, non-Castle/Starview facilities (base Sunset/Factory + Phase C/Prism).
    return HasCupClearAtLeast(CUSTOM_COLOSSEUM_SUNSET, minRank)
        || HasCupClearAtLeast(CUSTOM_COLOSSEUM_FACTORY, minRank)
        || HasCupClearAtLeast(CUSTOM_COLOSSEUM_REVERSE, minRank)
        || HasCupClearAtLeast(CUSTOM_COLOSSEUM_SURVIVAL, minRank)
        || HasCupClearAtLeast(CUSTOM_COLOSSEUM_NEON, minRank)
        || HasCupClearAtLeast(CUSTOM_COLOSSEUM_PRISM, minRank);
}

static bool32 HasTopTierCupClearAtLeast(u8 minRank)
{
    return HasCupClearAtLeast(CUSTOM_COLOSSEUM_CASTLE, minRank)
        || HasCupClearAtLeast(CUSTOM_COLOSSEUM_STARVIEW, minRank);
}

static u8 RollWeightedRarity(const u8 weights[CUSTOM_SCOUT_RARITY_COUNT])
{
    u32 total = 0;
    u32 i;
    u32 roll;
    u32 acc = 0;

    for (i = 0; i < CUSTOM_SCOUT_RARITY_COUNT; i++)
        total += weights[i];

    // Guard zero-weight tables by defaulting to Rarity N.
    if (total == 0)
        return CUSTOM_SCOUT_RARITY_N;

    roll = Random() % total;
    for (i = 0; i < CUSTOM_SCOUT_RARITY_COUNT; i++)
    {
        acc += weights[i];
        if (roll < acc)
            return (u8)i;
    }

    return CUSTOM_SCOUT_RARITY_N;
}

static bool32 IsDexAlreadyPicked(const u16 *pickedDex, u8 pickedCount, u16 dexNum)
{
    u32 i;

    for (i = 0; i < pickedCount; i++)
    {
        if (pickedDex[i] == dexNum)
            return TRUE;
    }

    return FALSE;
}

/*
 * Internal sub-band selector for tier-balanced Gacha draws.
 * SUBBAND_ANY disables rank-tier filtering (used for uniform table draws).
 */
enum CustomScoutSubBand
{
    CUSTOM_SCOUT_SUBBAND_ANY = 0,
    CUSTOM_SCOUT_SUBBAND_N_LOW,   /* Tiers F / E / D */
    CUSTOM_SCOUT_SUBBAND_N_CORE,  /* Tier C */
    CUSTOM_SCOUT_SUBBAND_SR_A,    /* Tier A */
    CUSTOM_SCOUT_SUBBAND_SR_S,    /* Tier S */
    CUSTOM_SCOUT_SUBBAND_UR_SS,   /* Tier SS */
    CUSTOM_SCOUT_SUBBAND_UR_EX,   /* Tier EX */
};

/*
 * Reports whether `species` belongs to the requested Gacha sub-band.
 *
 * Params:
 *   species - Species enum to inspect.
 *   subBand - Target sub-band filter.
 * Returns:
 *   TRUE if `species` matches `subBand` (always TRUE for SUBBAND_ANY).
 */
static bool32 MatchesRaritySubBand(enum Species species, enum CustomScoutSubBand subBand)
{
    enum CustomSpeciesMacroTier tier;

    // Wildcard sub-band accepts every species within the rarity pool.
    if (subBand == CUSTOM_SCOUT_SUBBAND_ANY)
        return TRUE;

    tier = CustomSpeciesRank_GetMacroTier(species);
    switch (subBand)
    {
    case CUSTOM_SCOUT_SUBBAND_N_LOW:
        return (tier <= CUSTOM_SPECIES_MACRO_D) ? TRUE : FALSE;
    case CUSTOM_SCOUT_SUBBAND_N_CORE:
        return (tier == CUSTOM_SPECIES_MACRO_C) ? TRUE : FALSE;
    case CUSTOM_SCOUT_SUBBAND_SR_A:
        return (tier == CUSTOM_SPECIES_MACRO_A) ? TRUE : FALSE;
    case CUSTOM_SCOUT_SUBBAND_SR_S:
        return (tier == CUSTOM_SPECIES_MACRO_S) ? TRUE : FALSE;
    case CUSTOM_SCOUT_SUBBAND_UR_SS:
        return (tier == CUSTOM_SPECIES_MACRO_SS) ? TRUE : FALSE;
    case CUSTOM_SCOUT_SUBBAND_UR_EX:
        return (tier == CUSTOM_SPECIES_MACRO_EX) ? TRUE : FALSE;
    default:
        return TRUE;
    }
}

/*
 * Selects one unused catalog entry uniformly from `targetRarity` and `subBand`
 * using a two-pass scan (zero stack array overhead on ARM7TDMI).
 *
 * Params:
 *   table                - Candidate catalog array.
 *   tableCount           - Number of entries in `table`.
 *   targetRarity         - Required rarity bucket.
 *   subBand              - Optional rank sub-band filter within `targetRarity`.
 *   restrictToFinalOrExc - When TRUE, skips non-exception pre-evolutions.
 *   pickedDex            - Already chosen National Dex numbers.
 *   pickedCount          - Count of entries in `pickedDex`.
 *   outCatalogIndex      - Output index into `table` when TRUE is returned.
 * Returns:
 *   TRUE when an eligible unused entry was selected; FALSE when exhausted.
 */
static bool32 PickUnusedFromRarityInSubBand(
    const struct CustomScoutEntry *table,
    u16 tableCount,
    u8 targetRarity,
    enum CustomScoutSubBand subBand,
    bool32 restrictToFinalOrExc,
    const u16 *pickedDex,
    u8 pickedCount,
    u16 *outCatalogIndex)
{
    u16 eligibleCount = 0;
    u16 i;
    u16 targetOrdinal;
    u16 seen = 0;
    u32 probe;

    // Guard empty table.
    if (tableCount == 0)
        return FALSE;

    // Fast path: uniform rejection sampling (exact 1/|eligible| distribution) avoids
    // scanning 1,100+ ROM entries twice per Gacha candidate on ARM7TDMI.
    for (probe = 0; probe < 32u; probe++)
    {
        u16 cand = (u16)(Random() % tableCount);
        u16 dexNum;

        if (table[cand].rarity != targetRarity)
            continue;
        if (restrictToFinalOrExc && !CustomScout_IsSpeciesFinalOrException(table[cand].species))
            continue;
        if (!MatchesRaritySubBand(table[cand].species, subBand))
            continue;
        dexNum = SpeciesToNationalPokedexNum(table[cand].species);
        if (IsDexAlreadyPicked(pickedDex, pickedCount, dexNum))
            continue;
        *outCatalogIndex = cand;
        return TRUE;
    }

    // Fallback Pass 1: count distinct-dex entries matching rarity, pool policy, and sub-band.
    for (i = 0; i < tableCount; i++)
    {
        u16 dexNum;
        if (table[i].rarity != targetRarity)
            continue;
        if (restrictToFinalOrExc && !CustomScout_IsSpeciesFinalOrException(table[i].species))
            continue;
        if (!MatchesRaritySubBand(table[i].species, subBand))
            continue;
        dexNum = SpeciesToNationalPokedexNum(table[i].species);
        if (IsDexAlreadyPicked(pickedDex, pickedCount, dexNum))
            continue;
        eligibleCount++;
    }

    // Guard: signal exhaustion when no matching unused entries remain.
    if (eligibleCount == 0)
        return FALSE;

    // Pass 2: pick one matching entry uniformly at random.
    targetOrdinal = (u16)(Random() % eligibleCount);
    for (i = 0; i < tableCount; i++)
    {
        u16 dexNum;
        if (table[i].rarity != targetRarity)
            continue;
        if (restrictToFinalOrExc && !CustomScout_IsSpeciesFinalOrException(table[i].species))
            continue;
        if (!MatchesRaritySubBand(table[i].species, subBand))
            continue;
        dexNum = SpeciesToNationalPokedexNum(table[i].species);
        if (IsDexAlreadyPicked(pickedDex, pickedCount, dexNum))
            continue;
        if (seen == targetOrdinal)
        {
            *outCatalogIndex = i;
            return TRUE;
        }
        seen++;
    }

    return FALSE;
}

/*
 * Selects one unused entry from `targetRarity`, applying tier-specific sub-band
 * odds when `gachaTier < CUSTOM_SCOUT_TIER_COUNT` and falling back to the
 * alternate sub-band (or full rarity pool) if the preferred sub-band is empty.
 *
 * Params:
 *   table                - Candidate catalog array.
 *   tableCount           - Number of entries in `table`.
 *   targetRarity         - Required rarity bucket.
 *   gachaTier            - Gacha tier [0..3], or 0xFFu for uniform rarity sampling.
 *   restrictToFinalOrExc - When TRUE, skips non-exception pre-evolutions.
 *   pickedDex            - Already chosen National Dex numbers.
 *   pickedCount          - Count of entries in `pickedDex`.
 *   outCatalogIndex      - Output index into `table` when TRUE is returned.
 * Returns:
 *   TRUE when an eligible unused entry was selected; FALSE when exhausted.
 */
static bool32 PickUnusedFromRarityForTier(
    const struct CustomScoutEntry *table,
    u16 tableCount,
    u8 targetRarity,
    u8 gachaTier,
    bool32 restrictToFinalOrExc,
    const u16 *pickedDex,
    u8 pickedCount,
    u16 *outCatalogIndex)
{
    enum CustomScoutSubBand firstBand = CUSTOM_SCOUT_SUBBAND_ANY;
    enum CustomScoutSubBand fallbackBand = CUSTOM_SCOUT_SUBBAND_ANY;

    // Apply rank-balanced sub-bands only for real tiered Gacha draws (0xFF stays uniform).
    if (gachaTier < CUSTOM_SCOUT_TIER_COUNT)
    {
        if (targetRarity == CUSTOM_SCOUT_RARITY_N)
        {
            u32 lowPct = (gachaTier == 0u) ? 15u : ((gachaTier == 1u) ? 5u : 0u);
            if (lowPct > 0u && (Random() % 100u) < lowPct)
            {
                firstBand = CUSTOM_SCOUT_SUBBAND_N_LOW;
                fallbackBand = CUSTOM_SCOUT_SUBBAND_N_CORE;
            }
            else
            {
                firstBand = CUSTOM_SCOUT_SUBBAND_N_CORE;
                fallbackBand = CUSTOM_SCOUT_SUBBAND_N_LOW;
            }
        }
        else if (gachaTier == 3u && targetRarity == CUSTOM_SCOUT_RARITY_SR)
        {
            if ((Random() % 100u) < 50u)
            {
                firstBand = CUSTOM_SCOUT_SUBBAND_SR_S;
                fallbackBand = CUSTOM_SCOUT_SUBBAND_SR_A;
            }
            else
            {
                firstBand = CUSTOM_SCOUT_SUBBAND_SR_A;
                fallbackBand = CUSTOM_SCOUT_SUBBAND_SR_S;
            }
        }
        else if (gachaTier == 3u && targetRarity == CUSTOM_SCOUT_RARITY_UR)
        {
            if ((Random() % 100u) < 35u)
            {
                firstBand = CUSTOM_SCOUT_SUBBAND_UR_EX;
                fallbackBand = CUSTOM_SCOUT_SUBBAND_UR_SS;
            }
            else
            {
                firstBand = CUSTOM_SCOUT_SUBBAND_UR_SS;
                fallbackBand = CUSTOM_SCOUT_SUBBAND_UR_EX;
            }
        }
    }

    if (firstBand != CUSTOM_SCOUT_SUBBAND_ANY)
    {
        if (PickUnusedFromRarityInSubBand(table, tableCount, targetRarity, firstBand, restrictToFinalOrExc, pickedDex, pickedCount, outCatalogIndex))
            return TRUE;
        if (PickUnusedFromRarityInSubBand(table, tableCount, targetRarity, fallbackBand, restrictToFinalOrExc, pickedDex, pickedCount, outCatalogIndex))
            return TRUE;
    }

    // Uniform fallback handles gachaTier == 0xFFu, R-tier, SR/UR at tiers < 3, and synthetic pools.
    return PickUnusedFromRarityInSubBand(
        table, tableCount, targetRarity, CUSTOM_SCOUT_SUBBAND_ANY, restrictToFinalOrExc, pickedDex, pickedCount, outCatalogIndex);
}

static enum CustomScoutGrantDest TranslateGiveResult(u32 giveResult, u8 *outBoxId, u8 *outBoxPos)
{
    if (outBoxId != NULL)
        *outBoxId = 0xFFu;
    if (outBoxPos != NULL)
        *outBoxPos = 0xFFu;

    if (giveResult == MON_GIVEN_TO_PARTY)
        return CUSTOM_SCOUT_DEST_PARTY;

    if (giveResult == MON_GIVEN_TO_PC)
    {
        if (outBoxId != NULL)
            *outBoxId = (u8)gSpecialVar_MonBoxId;
        if (outBoxPos != NULL)
            *outBoxPos = (u8)gSpecialVar_MonBoxPos;
        return CUSTOM_SCOUT_DEST_PC;
    }

    return CUSTOM_SCOUT_DEST_NONE;
}

/* =========================================================================
 * Storage capacity & progression queries
 * ========================================================================= */

u16 CustomScout_CountAvailableStorageSlots(void)
{
    u32 i;
    u32 j;
    u16 count = 0;

    // Count empty Party slots first.
    for (i = 0; i < PARTY_SIZE; i++)
    {
        if (GetMonData(&gParties[B_TRAINER_PLAYER][i], MON_DATA_SPECIES) == SPECIES_NONE)
            count++;
    }

    // Count empty PC Box slots across all boxes when PC storage is available.
    if (gPokemonStoragePtr != NULL)
    {
        for (i = 0; i < TOTAL_BOXES_COUNT; i++)
        {
            for (j = 0; j < IN_BOX_COUNT; j++)
            {
                if (GetBoxMonData(&gPokemonStoragePtr->boxes[i][j], MON_DATA_SPECIES) == SPECIES_NONE)
                    count++;
            }
        }
    }

    return count;
}

bool32 CustomScout_HasAvailableStorageSlot(void)
{
    return (CustomScout_CountAvailableStorageSlots() > 0) ? TRUE : FALSE;
}

u16 CustomScout_CountOwnedSpecies(enum Species species)
{
    u32 i;
    u32 j;
    u16 count = 0u;

    // Guard sentinel, Egg, and out-of-range species IDs.
    if (species == SPECIES_NONE || (u32)species >= NUM_SPECIES)
        return 0u;

    // Count exact non-Egg matches in Party (MON_DATA_SPECIES_OR_EGG filters out Eggs).
    for (i = 0; i < PARTY_SIZE; i++)
    {
        if (GetMonData(&gParties[B_TRAINER_PLAYER][i], MON_DATA_SPECIES_OR_EGG) == (u32)species)
            count++;
    }

    // Count exact non-Egg matches across all PC Boxes when PC storage is active.
    if (gPokemonStoragePtr != NULL)
    {
        for (i = 0; i < TOTAL_BOXES_COUNT; i++)
        {
            for (j = 0; j < IN_BOX_COUNT; j++)
            {
                if (GetBoxMonData(&gPokemonStoragePtr->boxes[i][j], MON_DATA_SPECIES_OR_EGG) == (u32)species)
                    count++;
            }
        }
    }

    // Exact species+form count across Party and PC (0..426).
    return count;
}

void CustomScout_FillOwnedSpeciesBitset(u8 *outBitset, u32 bitsetBytes)
{
    u32 i;
    u32 j;
    u32 maxBits;

    // Guard NULL buffer or empty capacity.
    if (outBitset == NULL || bitsetBytes == 0u)
        return;

    memset(outBitset, 0, bitsetBytes);
    maxBits = bitsetBytes * 8u;

    // Mark every non-Egg species owned in Party.
    for (i = 0; i < PARTY_SIZE; i++)
    {
        u32 sp = GetMonData(&gParties[B_TRAINER_PLAYER][i], MON_DATA_SPECIES_OR_EGG);
        if (sp != SPECIES_NONE && sp < NUM_SPECIES && sp < maxBits)
            outBitset[sp >> 3] |= (u8)(1u << (sp & 7u));
    }

    // Mark every non-Egg species owned in PC Boxes in one forward scan.
    if (gPokemonStoragePtr != NULL)
    {
        for (i = 0; i < TOTAL_BOXES_COUNT; i++)
        {
            for (j = 0; j < IN_BOX_COUNT; j++)
            {
                u32 sp = GetBoxMonData(&gPokemonStoragePtr->boxes[i][j], MON_DATA_SPECIES_OR_EGG);
                if (sp != SPECIES_NONE && sp < NUM_SPECIES && sp < maxBits)
                    outBitset[sp >> 3] |= (u8)(1u << (sp & 7u));
            }
        }
    }
}

void CustomScout_CountOwnedSpeciesBatch(const u16 *speciesList, u16 *outCounts, u32 count)
{
    u32 i;
    u32 j;
    u32 k;
    bool32 anyValid = FALSE;

    // Guard invalid output buffer or zero-length batch.
    if (outCounts == NULL || count == 0u)
        return;

    for (k = 0; k < count; k++)
    {
        outCounts[k] = 0u;
        if (speciesList != NULL && speciesList[k] != SPECIES_NONE && speciesList[k] < NUM_SPECIES)
            anyValid = TRUE;
    }

    // Skip storage scan completely when no valid species were requested.
    if (!anyValid)
        return;

    // Accumulate exact non-Egg matches from Party.
    for (i = 0; i < PARTY_SIZE; i++)
    {
        u32 sp = GetMonData(&gParties[B_TRAINER_PLAYER][i], MON_DATA_SPECIES_OR_EGG);
        if (sp == SPECIES_NONE || sp >= NUM_SPECIES)
            continue;
        for (k = 0; k < count; k++)
        {
            if (speciesList[k] == (u16)sp)
                outCounts[k]++;
        }
    }

    // Accumulate exact non-Egg matches from all PC Boxes in one single pass.
    if (gPokemonStoragePtr != NULL)
    {
        for (i = 0; i < TOTAL_BOXES_COUNT; i++)
        {
            for (j = 0; j < IN_BOX_COUNT; j++)
            {
                u32 sp = GetBoxMonData(&gPokemonStoragePtr->boxes[i][j], MON_DATA_SPECIES_OR_EGG);
                if (sp == SPECIES_NONE || sp >= NUM_SPECIES)
                    continue;
                for (k = 0; k < count; k++)
                {
                    if (speciesList[k] == (u16)sp)
                        outCounts[k]++;
                }
            }
        }
    }
}

bool32 CustomScout_IsIncludePreEvoEnabled(void)
{
    return CustomSave_GetFlag(CUSTOM_SAVE_FLAG_SCOUT_INCLUDE_PRE_EVO) ? TRUE : FALSE;
}

bool32 CustomScout_IsSpeciesFinalOrException(enum Species species)
{
    u8 flags;

    // Guard invalid or empty species IDs.
    if (species == SPECIES_NONE || (u32)species >= NUM_SPECIES)
        return FALSE;

    flags = CustomSpeciesRank_GetFlags(species);
    return ((flags & (CUSTOM_SPECIES_RANK_FLAG_FINAL_STAGE | CUSTOM_SPECIES_RANK_FLAG_PRE_EVO_EXCEPTION)) != 0u)
        ? TRUE
        : FALSE;
}

bool32 CustomScout_IsSpeciesInActivePool(enum Species species)
{
    if (species == SPECIES_NONE || (u32)species >= NUM_SPECIES)
        return FALSE;
    if (CustomScout_IsIncludePreEvoEnabled())
        return TRUE;
    return CustomScout_IsSpeciesFinalOrException(species);
}

u8 CustomScout_GetUnlockedTier(void)
{
    // Sandbox Unlock (bit 11) opens every Scout tier immediately.
    if (CustomEconomy_IsSandboxAllFree())
        return CUSTOM_SCOUT_TIER_COUNT - 1u;

    // Evaluate highest Colosseum progression tier across all 9 facilities.
    if (HasTopTierCupClearAtLeast(1u))
        return 3u;

    if (HasMidTierCupClearAtLeast(1u))
        return 2u;

    if (HasCupClearAtLeast(CUSTOM_COLOSSEUM_GATE, 1u))
        return 1u;

    return 0u;
}

bool32 CustomScout_IsTierUnlocked(u8 tier)
{
    if (tier >= CUSTOM_SCOUT_TIER_COUNT)
        return FALSE;

    return (tier <= CustomScout_GetUnlockedTier()) ? TRUE : FALSE;
}

bool32 CustomScout_HasMasterBonusForTier(u8 tier)
{
    if (tier == 0 || tier >= CUSTOM_SCOUT_TIER_COUNT)
        return FALSE;

    if (CustomEconomy_IsSandboxAllFree())
        return TRUE;

    if (tier == 1u)
    {
        return HasCupClearAtLeast(CUSTOM_COLOSSEUM_GATE, 2u)
            || HasMidTierCupClearAtLeast(2u)
            || HasTopTierCupClearAtLeast(2u);
    }

    if (tier == 2u)
        return HasMidTierCupClearAtLeast(2u) || HasTopTierCupClearAtLeast(2u);

    return HasTopTierCupClearAtLeast(2u);
}

const struct CustomScoutTierDef *CustomScout_GetTierDef(u8 tier)
{
    if (tier >= CUSTOM_SCOUT_TIER_COUNT)
        return NULL;

    return &sTierDefs[tier];
}

u32 CustomScout_GetGachaBaseCost(u8 tier)
{
    if (tier >= CUSTOM_SCOUT_TIER_COUNT)
        return 0;

    return CustomEconomy_GetPrices()->gachaCostByTier[tier];
}

u32 CustomScout_GetGachaCost(u8 tier)
{
    if (tier >= CUSTOM_SCOUT_TIER_COUNT)
        return 0;

    return CustomEconomy_GetEffectiveMoneyCost(CUSTOM_ECON_CAT_SCOUT, CustomScout_GetGachaBaseCost(tier));
}

/* =========================================================================
 * Catalog queries & Pokemon materialization
 * ========================================================================= */

u16 CustomScout_GetCatalogCount(void)
{
    return (u16)ARRAY_COUNT(sScoutCatalog);
}

const struct CustomScoutEntry *CustomScout_GetCatalogEntry(u16 catalogIndex)
{
    if (catalogIndex >= ARRAY_COUNT(sScoutCatalog))
        return NULL;

    return &sScoutCatalog[catalogIndex];
}

const u16 *CustomScout_GetDirectSortOrder(u8 sortMode)
{
    // Out-of-range sort modes fall back safely to Tier ascending (0).
    u8 idx = (sortMode < CUSTOM_MGBA_SCOUT_SORT_COUNT) ? sortMode : 0u;
    return sScoutDirectSortOrder[idx];
}

bool32 CustomScout_IsEntryUnlocked(u16 catalogIndex)
{
    const struct CustomScoutEntry *entry = CustomScout_GetCatalogEntry(catalogIndex);

    if (entry == NULL)
        return FALSE;

    return CustomScout_IsTierUnlocked(entry->requiredTier);
}

u32 CustomScout_GetDirectBaseCost(u16 catalogIndex)
{
    const struct CustomScoutEntry *entry = CustomScout_GetCatalogEntry(catalogIndex);

    if (entry == NULL || entry->rarity >= CUSTOM_SCOUT_RARITY_COUNT)
        return 0;

    return CustomEconomy_GetPrices()->directCostByRarity[entry->rarity];
}

u32 CustomScout_GetDirectCost(u16 catalogIndex)
{
    u32 baseCost = CustomScout_GetDirectBaseCost(catalogIndex);

    if (baseCost == 0)
        return 0;

    return CustomEconomy_GetEffectiveMoneyCost(CUSTOM_ECON_CAT_SCOUT, baseCost);
}

bool32 CustomScout_FindCatalogIndexBySpecies(enum Species species, u16 *outCatalogIndex)
{
    u16 i;

    if (species == SPECIES_NONE || species >= NUM_SPECIES)
        return FALSE;

    for (i = 0; i < ARRAY_COUNT(sScoutCatalog); i++)
    {
        if (sScoutCatalog[i].species == species)
        {
            if (outCatalogIndex != NULL)
                *outCatalogIndex = i;
            return TRUE;
        }
    }

    return FALSE;
}

void CustomScout_BuildMonFromEntry(struct Pokemon *outMon, const struct CustomScoutEntry *entry)
{
    u32 i;
    u8 evs[6];
    u8 val;
    u8 speedIv;
    u8 abilitySlot;
    u8 nature;
    u8 teraType;
    u8 friendship = MAX_FRIENDSHIP;
    u8 ppBonuses = 0;
    u16 heldItem = ITEM_NONE;
    u32 maxHp;

    // Guard invalid output pointer or species specification.
    if (outMon == NULL || entry == NULL || entry->species == SPECIES_NONE || entry->species >= NUM_SPECIES)
        return;

    // Resolve nature first so personality % NUM_NATURES and hiddenNature both match
    // (standard GBA Summary Screen Trainer Memo displays birth nature from personality).
    abilitySlot = (entry->abilitySlot <= 2u) ? entry->abilitySlot : 0u;
    nature = (entry->nature < NUM_NATURES) ? entry->nature : NATURE_HARDY;
    teraType = (entry->teraType < NUMBER_OF_MON_TYPES) ? entry->teraType : TYPE_NONE;

    // Build Lv50 6V base Pokemon with fresh random personality matching the target nature.
    CreateMonWithIVs(
        outMon,
        entry->species,
        50u,
        (((Random32() & 0x7FFFFFFFu) / NUM_NATURES) * NUM_NATURES) + nature,
        OTID_STRUCT_PLAYER_ID,
        MAX_PER_STAT_IVS);
    if (entry->ivSpeedZero)
    {
        speedIv = 0;
        SetMonData(outMon, MON_DATA_SPEED_IV, &speedIv);
    }

    // Apply ability slot, hidden nature, Tera type, friendship, and ITEM_NONE (no free BP items).
    SetMonData(outMon, MON_DATA_ABILITY_NUM, &abilitySlot);
    SetMonData(outMon, MON_DATA_HIDDEN_NATURE, &nature);
    SetMonData(outMon, MON_DATA_TERA_TYPE, &teraType);
    SetMonData(outMon, MON_DATA_HELD_ITEM, &heldItem);
    SetMonData(outMon, MON_DATA_FRIENDSHIP, &friendship);

    // Populate EVs/ability points matching active Champions vs Vanilla stat rules.
    if (CustomStateEditor_IsChampionsEvMode())
    {
        u16 total = 0;
        for (i = 0; i < 6; i++)
        {
            u8 pt = entry->points[i];
            if (pt > CUSTOM_STATE_EDITOR_MAX_STAT_POINTS)
                pt = CUSTOM_STATE_EDITOR_MAX_STAT_POINTS;
            if (total + pt > CUSTOM_STATE_EDITOR_MAX_TOTAL_POINTS)
                pt = (u8)(CUSTOM_STATE_EDITOR_MAX_TOTAL_POINTS - total);
            evs[i] = pt;
            total = (u16)(total + pt);
        }
    }
    else
    {
        ConvertChampionsPointsToVanillaEvs(entry->points, evs);
    }

    // Write EVs in UI order [HP, Atk, Def, SpA, SpD, Spe] onto engine stat fields.
    val = evs[0]; SetMonData(outMon, MON_DATA_HP_EV, &val);
    val = evs[1]; SetMonData(outMon, MON_DATA_ATK_EV, &val);
    val = evs[2]; SetMonData(outMon, MON_DATA_DEF_EV, &val);
    val = evs[3]; SetMonData(outMon, MON_DATA_SPATK_EV, &val);
    val = evs[4]; SetMonData(outMon, MON_DATA_SPDEF_EV, &val);
    val = evs[5]; SetMonData(outMon, MON_DATA_SPEED_EV, &val);

    // Assign moves with base PP (ppBonuses == 0 so HPT4 PP Max upgrades retain BP value).
    SetMonData(outMon, MON_DATA_PP_BONUSES, &ppBonuses);
    for (i = 0; i < MAX_MON_MOVES; i++)
    {
        enum Move move = entry->moves[i];
        SetMonMoveSlot(outMon, move, i);
    }

    // Recalculate Lv50 stats and set HP to full.
    CalculateMonStats(outMon);
    maxHp = GetMonData(outMon, MON_DATA_MAX_HP);
    SetMonData(outMon, MON_DATA_HP, &maxHp);
}

/*
 * Internal weighted draw driver supporting optional tier-specific sub-band balancing.
 * Pass `gachaTier = 0xFFu` for uniform sampling within each rarity bucket.
 */
static u8 DrawCandidatesInternal(
    const struct CustomScoutEntry *table,
    u16 tableCount,
    const u8 weights[CUSTOM_SCOUT_RARITY_COUNT],
    u8 gachaTier,
    bool32 restrictToFinalOrExc,
    u8 requestedCount,
    u16 *outCatalogIndices,
    u8 *outRarities)
{
    u16 pickedDex[CUSTOM_SCOUT_GACHA_CANDIDATE_COUNT];
    u8 drawn = 0;

    // Guard invalid inputs and clamp draw count to supported maximum.
    if (table == NULL || tableCount == 0 || weights == NULL || outCatalogIndices == NULL || requestedCount == 0)
        return 0;
    if (requestedCount > CUSTOM_SCOUT_GACHA_CANDIDATE_COUNT)
        requestedCount = CUSTOM_SCOUT_GACHA_CANDIDATE_COUNT;

    // Draw distinct-dex candidates one by one with 1-tier-down rarity fallback.
    while (drawn < requestedCount)
    {
        u8 rolledRarity = RollWeightedRarity(weights);
        u16 chosenIdx = 0;
        bool32 found = FALSE;
        s32 r;

        // First try rolled rarity, then fall back 1 rarity tier down toward N.
        for (r = (s32)rolledRarity; r >= 0; r--)
        {
            if (PickUnusedFromRarityForTier(table, tableCount, (u8)r, gachaTier, restrictToFinalOrExc, pickedDex, drawn, &chosenIdx))
            {
                found = TRUE;
                break;
            }
        }

        // Defensive upward fallback only if all rarities <= rolledRarity were exhausted.
        if (!found)
        {
            for (r = (s32)rolledRarity + 1; r < (s32)CUSTOM_SCOUT_RARITY_COUNT; r++)
            {
                if (PickUnusedFromRarityForTier(table, tableCount, (u8)r, gachaTier, restrictToFinalOrExc, pickedDex, drawn, &chosenIdx))
                {
                    found = TRUE;
                    break;
                }
            }
        }

        if (!found)
            break;

        pickedDex[drawn] = SpeciesToNationalPokedexNum(table[chosenIdx].species);
        outCatalogIndices[drawn] = chosenIdx;
        if (outRarities != NULL)
            outRarities[drawn] = table[chosenIdx].rarity;
        drawn++;
    }

    // Return count of unique candidates populated in output buffers.
    return drawn;
}

u8 CustomScout_DrawCandidatesFromTable(
    const struct CustomScoutEntry *table,
    u16 tableCount,
    const u8 weights[CUSTOM_SCOUT_RARITY_COUNT],
    u8 requestedCount,
    u16 *outCatalogIndices,
    u8 *outRarities)
{
    // Public table helper stays strictly uniform within each rarity (0xFFu, no pre-evo restriction).
    return DrawCandidatesInternal(table, tableCount, weights, 0xFFu, FALSE, requestedCount, outCatalogIndices, outRarities);
}

/* =========================================================================
 * Gacha session lifecycle & Direct Scout purchase
 * ========================================================================= */

enum CustomScoutResult CustomScout_StartGacha(u8 tier)
{
    const struct CustomScoutTierDef *tierDef;
    const u8 *activeWeights;
    u16 drawnIndices[CUSTOM_SCOUT_GACHA_CANDIDATE_COUNT];
    u8 drawnRarities[CUSTOM_SCOUT_GACHA_CANDIDATE_COUNT];
    u32 baseCost;
    u32 paidMoney = 0;
    u8 drawn;
    u32 i;

    // Validate tier index and progression unlock.
    tierDef = CustomScout_GetTierDef(tier);
    if (tierDef == NULL)
        return CUSTOM_SCOUT_ERR_INVALID_ARG;
    if (!CustomScout_IsTierUnlocked(tier))
        return CUSTOM_SCOUT_ERR_TIER_LOCKED;

    // Safety guard: refuse before charging Money when Party + PC storage is full.
    if (!CustomScout_HasAvailableStorageSlot())
        return CUSTOM_SCOUT_ERR_STORAGE_FULL;

    // Pre-draw candidates before charging Money so a pool failure never consumes currency.
    // Default pool excludes non-exception pre-evolutions unless Option bit 38 is ON.
    activeWeights = CustomScout_HasMasterBonusForTier(tier) ? tierDef->masterWeights : tierDef->weights;
    drawn = DrawCandidatesInternal(
        sScoutCatalog,
        (u16)ARRAY_COUNT(sScoutCatalog),
        activeWeights,
        tier,
        !CustomScout_IsIncludePreEvoEnabled(),
        CUSTOM_SCOUT_GACHA_CANDIDATE_COUNT,
        drawnIndices,
        drawnRarities);
    if (drawn < CUSTOM_SCOUT_GACHA_CANDIDATE_COUNT)
        return CUSTOM_SCOUT_ERR_POOL_EMPTY;

    // Charge Money atomically (respects Scout free flag & Sandbox Unlock).
    baseCost = CustomScout_GetGachaBaseCost(tier);
    if (!CustomEconomy_TrySpendMoney(CUSTOM_ECON_CAT_SCOUT, baseCost, &paidMoney))
        return CUSTOM_SCOUT_ERR_INSUFFICIENT_MONEY;

    // Populate persistent static EWRAM session with all 9 materialized Lv50 Pokemon.
    memset(&sScoutSession, 0, sizeof(sScoutSession));
    sScoutSession.active = TRUE;
    sScoutSession.claimed = FALSE;
    sScoutSession.tier = tier;
    sScoutSession.cursor = 0;
    sScoutSession.claimedIndex = 0xFFu;
    sScoutSession.grantDest = CUSTOM_SCOUT_DEST_NONE;
    sScoutSession.grantBoxId = 0xFFu;
    sScoutSession.grantBoxPos = 0xFFu;
    sScoutSession.paidMoney = paidMoney;

    for (i = 0; i < CUSTOM_SCOUT_GACHA_CANDIDATE_COUNT; i++)
    {
        sScoutSession.catalogIndices[i] = drawnIndices[i];
        sScoutSession.rarities[i] = drawnRarities[i];
        CustomScout_BuildMonFromEntry(&sScoutSession.candidates[i], &sScoutCatalog[drawnIndices[i]]);
    }

    return CUSTOM_SCOUT_OK;
}

const struct CustomScoutSession *CustomScout_GetSession(void)
{
    return &sScoutSession;
}

struct Pokemon *CustomScout_GetSessionCandidatesMutable(void)
{
    if (!sScoutSession.active)
        return NULL;

    return sScoutSession.candidates;
}

void CustomScout_SetSessionCursor(u8 cursor)
{
    if (!sScoutSession.active || cursor >= CUSTOM_SCOUT_GACHA_CANDIDATE_COUNT)
        return;

    sScoutSession.cursor = cursor;
}

enum CustomScoutResult CustomScout_ClaimGachaCandidate(
    u8 candidateIndex,
    enum CustomScoutGrantDest *outDest,
    u8 *outBoxId,
    u8 *outBoxPos)
{
    struct Pokemon monCopy;
    u32 giveResult;
    enum CustomScoutGrantDest dest;
    u8 boxId = 0xFFu;
    u8 boxPos = 0xFFu;

    if (outDest != NULL)
        *outDest = CUSTOM_SCOUT_DEST_NONE;
    if (outBoxId != NULL)
        *outBoxId = 0xFFu;
    if (outBoxPos != NULL)
        *outBoxPos = 0xFFu;

    // Validate session state and chosen slot index.
    if (!sScoutSession.active)
        return CUSTOM_SCOUT_ERR_NO_SESSION;
    if (sScoutSession.claimed)
        return CUSTOM_SCOUT_ERR_ALREADY_CLAIMED;
    if (candidateIndex >= CUSTOM_SCOUT_GACHA_CANDIDATE_COUNT)
        return CUSTOM_SCOUT_ERR_INVALID_ARG;

    // Re-check Party + PC availability right before granting.
    if (!CustomScout_HasAvailableStorageSlot())
        return CUSTOM_SCOUT_ERR_STORAGE_FULL;

    // Grant chosen candidate to Party (or PC if Party is full) and update Pokedex.
    monCopy = sScoutSession.candidates[candidateIndex];
    giveResult = GiveScriptedMonToPlayer(&monCopy, PARTY_SIZE);
    dest = TranslateGiveResult(giveResult, &boxId, &boxPos);
    if (dest == CUSTOM_SCOUT_DEST_NONE)
        return CUSTOM_SCOUT_ERR_STORAGE_FULL;

    sScoutSession.claimed = TRUE;
    sScoutSession.claimedIndex = candidateIndex;
    sScoutSession.grantDest = (u8)dest;
    sScoutSession.grantBoxId = boxId;
    sScoutSession.grantBoxPos = boxPos;

    if (outDest != NULL)
        *outDest = dest;
    if (outBoxId != NULL)
        *outBoxId = boxId;
    if (outBoxPos != NULL)
        *outBoxPos = boxPos;

#if CUSTOM_QUEST
    CustomQuest_IncrementCounter(CUSTOM_QUEST_CTR_SCOUT_COUNT, 1);
    CustomQuest_EvaluateAndNotify();
#endif

    return CUSTOM_SCOUT_OK;
}

void CustomScout_DiscardSession(void)
{
    memset(&sScoutSession, 0, sizeof(sScoutSession));
}

enum CustomScoutResult CustomScout_PurchaseDirect(
    u16 catalogIndex,
    enum CustomScoutGrantDest *outDest,
    u8 *outBoxId,
    u8 *outBoxPos,
    u32 *outPaid)
{
    const struct CustomScoutEntry *entry;
    struct Pokemon mon;
    u32 baseCost;
    u32 paidMoney = 0;
    u32 giveResult;
    enum CustomScoutGrantDest dest;
    u8 boxId = 0xFFu;
    u8 boxPos = 0xFFu;

    if (outDest != NULL)
        *outDest = CUSTOM_SCOUT_DEST_NONE;
    if (outBoxId != NULL)
        *outBoxId = 0xFFu;
    if (outBoxPos != NULL)
        *outBoxPos = 0xFFu;
    if (outPaid != NULL)
        *outPaid = 0;

    // Validate catalog index, active pre-evo pool policy, and progression unlock.
    entry = CustomScout_GetCatalogEntry(catalogIndex);
    if (entry == NULL)
        return CUSTOM_SCOUT_ERR_INVALID_ARG;
    if (!CustomScout_IsSpeciesInActivePool(entry->species))
        return CUSTOM_SCOUT_ERR_INVALID_ARG;
    if (!CustomScout_IsEntryUnlocked(catalogIndex))
        return CUSTOM_SCOUT_ERR_TIER_LOCKED;

    // Safety guard: refuse before charging Money when Party + PC storage is full.
    if (!CustomScout_HasAvailableStorageSlot())
        return CUSTOM_SCOUT_ERR_STORAGE_FULL;

    // Charge Money atomically (respects Scout free flag & Sandbox Unlock).
    baseCost = CustomScout_GetDirectBaseCost(catalogIndex);
    if (!CustomEconomy_TrySpendMoney(CUSTOM_ECON_CAT_SCOUT, baseCost, &paidMoney))
        return CUSTOM_SCOUT_ERR_INSUFFICIENT_MONEY;

    // Materialize and grant the Lv50 Pokemon; refund defensively on unexpected failure.
    CustomScout_BuildMonFromEntry(&mon, entry);
    giveResult = GiveScriptedMonToPlayer(&mon, PARTY_SIZE);
    dest = TranslateGiveResult(giveResult, &boxId, &boxPos);
    if (dest == CUSTOM_SCOUT_DEST_NONE)
    {
        if (paidMoney > 0)
            CustomEconomy_AddMoney(paidMoney);
        return CUSTOM_SCOUT_ERR_STORAGE_FULL;
    }

    if (outDest != NULL)
        *outDest = dest;
    if (outBoxId != NULL)
        *outBoxId = boxId;
    if (outBoxPos != NULL)
        *outBoxPos = boxPos;
    if (outPaid != NULL)
        *outPaid = paidMoney;

#if CUSTOM_QUEST
    CustomQuest_IncrementCounter(CUSTOM_QUEST_CTR_SCOUT_COUNT, 1);
    CustomQuest_EvaluateAndNotify();
#endif

    return CUSTOM_SCOUT_OK;
}

#endif // CUSTOM_SCOUT

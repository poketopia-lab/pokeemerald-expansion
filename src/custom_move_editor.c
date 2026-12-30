#include "global.h"
#include "move.h"
#include "pokemon.h"
#include "constants/moves.h"
#include "constants/pokemon.h"
#include "constants/species.h"
#include "custom/move_editor.h"
#if CUSTOM_BALANCE
#include "custom/balance.h"
#endif

#include "data/custom/generated_learnables.h"

#define CUSTOM_MOVE_PRE_EVO_MAX_HOPS    4u
#define CUSTOM_MOVE_PP_BONUS_BITS       2u
#define CUSTOM_MOVE_PP_BONUS_MASK       0x03u

struct CustomFormSpecialMoveEntry
{
    u16 species;
    u16 move;
};

/*
 * Form-specific and fusion signature moves that are granted through form-change
 * logic or special scripts rather than appearing in every porymoves JSON snapshot.
 */
static const struct CustomFormSpecialMoveEntry sCustomFormSpecialMoves[] =
{
    { SPECIES_ROTOM_HEAT,          MOVE_OVERHEAT },
    { SPECIES_ROTOM_WASH,          MOVE_HYDRO_PUMP },
    { SPECIES_ROTOM_FROST,         MOVE_BLIZZARD },
    { SPECIES_ROTOM_FAN,           MOVE_AIR_SLASH },
    { SPECIES_ROTOM_MOW,           MOVE_LEAF_STORM },
    { SPECIES_NECROZMA_DUSK_MANE,  MOVE_SUNSTEEL_STRIKE },
    { SPECIES_NECROZMA_DAWN_WINGS, MOVE_MOONGEIST_BEAM },
    { SPECIES_KYUREM_WHITE,        MOVE_FUSION_FLARE },
    { SPECIES_KYUREM_WHITE,        MOVE_ICE_BURN },
    { SPECIES_KYUREM_BLACK,        MOVE_FUSION_BOLT },
    { SPECIES_KYUREM_BLACK,        MOVE_FREEZE_SHOCK },
    { SPECIES_CALYREX_ICE,         MOVE_GLACIAL_LANCE },
    { SPECIES_CALYREX_SHADOW,      MOVE_ASTRAL_BARRAGE },
    { SPECIES_KELDEO_ORDINARY,     MOVE_SECRET_SWORD },
    { SPECIES_KELDEO_RESOLUTE,     MOVE_SECRET_SWORD },
    { SPECIES_MELOETTA_ARIA,       MOVE_RELIC_SONG },
    { SPECIES_MELOETTA_PIROUETTE,  MOVE_RELIC_SONG },
    { SPECIES_RAYQUAZA,            MOVE_DRAGON_ASCENT },
    { SPECIES_RAYQUAZA_MEGA,       MOVE_DRAGON_ASCENT },
    { SPECIES_ZACIAN_CROWNED,      MOVE_BEHEMOTH_BLADE },
    { SPECIES_ZAMAZENTA_CROWNED,   MOVE_BEHEMOTH_BASH },
    { SPECIES_PIKACHU_ROCK_STAR,   MOVE_METEOR_MASH },
    { SPECIES_PIKACHU_BELLE,       MOVE_ICICLE_CRASH },
    { SPECIES_PIKACHU_POP_STAR,    MOVE_DRAINING_KISS },
    { SPECIES_PIKACHU_PHD,         MOVE_ELECTRIC_TERRAIN },
    { SPECIES_PIKACHU_LIBRE,       MOVE_FLYING_PRESS },
    { SPECIES_PIKACHU_STARTER,     MOVE_ZIPPY_ZAP },
    { SPECIES_PIKACHU_STARTER,     MOVE_SPLISHY_SPLASH },
    { SPECIES_PIKACHU_STARTER,     MOVE_FLOATY_FALL },
    { SPECIES_PIKACHU_STARTER,     MOVE_PIKA_PAPOW },
    { SPECIES_PIKACHU_STARTER,     MOVE_METEOR_MASH },
    { SPECIES_PIKACHU_STARTER,     MOVE_ICICLE_CRASH },
    { SPECIES_PIKACHU_STARTER,     MOVE_DRAINING_KISS },
    { SPECIES_PIKACHU_STARTER,     MOVE_ELECTRIC_TERRAIN },
    { SPECIES_PIKACHU_STARTER,     MOVE_FLYING_PRESS },
    { SPECIES_EEVEE_STARTER,       MOVE_BOUNCY_BUBBLE },
    { SPECIES_EEVEE_STARTER,       MOVE_BUZZY_BUZZ },
    { SPECIES_EEVEE_STARTER,       MOVE_SIZZLY_SLIDE },
    { SPECIES_EEVEE_STARTER,       MOVE_GLITZY_GLOW },
    { SPECIES_EEVEE_STARTER,       MOVE_BADDY_BAD },
    { SPECIES_EEVEE_STARTER,       MOVE_SAPPY_SEED },
    { SPECIES_EEVEE_STARTER,       MOVE_FREEZY_FROST },
    { SPECIES_EEVEE_STARTER,       MOVE_SPARKLY_SWIRL },
    { SPECIES_EEVEE_STARTER,       MOVE_VEEVEE_VOLLEY },
};

/*
 * Static EWRAM scratch map indexed by enum Move [0..MOVES_COUNT-1] used during
 * candidate collection so GBA IWRAM stack usage remains tiny.
 */
static EWRAM_DATA u8 sMoveSourceScratch[MOVES_COUNT];

/*
 * Validates that a BoxPokemon pointer refers to a live, non-egg, non-bad-egg
 * Pokemon with a valid species ID.
 *
 * Params:
 *   boxMon - Candidate BoxPokemon pointer.
 * Returns:
 *   TRUE when boxMon is safe to inspect and edit; FALSE otherwise.
 */
static bool32 IsEditableBoxMon(struct BoxPokemon *boxMon)
{
    u16 species;

    /* Guard: reject NULL pointers before reading encrypted fields. */
    if (boxMon == NULL)
        return FALSE;

    /* Guard: reject Eggs and Bad Eggs so invalid storage data is never mutated. */
    if (GetBoxMonData(boxMon, MON_DATA_IS_EGG) || GetBoxMonData(boxMon, MON_DATA_SANITY_IS_BAD_EGG))
        return FALSE;

    species = GetBoxMonData(boxMon, MON_DATA_SPECIES);
    if (GetBoxMonData(boxMon, MON_DATA_SANITY_IS_BAD_EGG)
     || species == SPECIES_NONE
     || species >= NUM_SPECIES)
        return FALSE;

    /* Valid editable BoxPokemon confirmed. */
    return TRUE;
}

/*
 * Resolves the generated-table span for `species`, falling back to its primary
 * base form (formSpeciesIdTable[0]) when a cosmetic or mask form shares learnsets.
 *
 * Params:
 *   species - Validated species ID in [1, NUM_SPECIES - 1].
 * Returns:
 *   Pointer to the resolved span, or NULL when neither species nor base form has entries.
 */
static const struct CustomLearnableSpan *ResolveGeneratedSpan(enum Species species)
{
    const u16 *formTable;

    /* Guard: reject out-of-range species IDs. */
    if (species == SPECIES_NONE || species >= NUM_SPECIES)
        return NULL;

    /* Direct match in the generated all-generation pool takes priority. */
    if (sCustomLearnableSpans[species].count > 0)
        return &sCustomLearnableSpans[species];

    /* Fallback to the base form entry (e.g. Ogerpon masks, Necrozma forms, Megas). */
    formTable = gSpeciesInfo[species].formSpeciesIdTable;
    if (formTable != NULL && formTable[0] != SPECIES_NONE && formTable[0] < NUM_SPECIES)
    {
        if (sCustomLearnableSpans[formTable[0]].count > 0)
            return &sCustomLearnableSpans[formTable[0]];
    }

    /* No generated span exists for this species or its form table base. */
    return NULL;
}

/*
 * Merges a generated pool span into sMoveSourceScratch[], optionally overriding
 * the source bits with a fixed tag (such as CUSTOM_MOVE_SRC_PRE_EVO).
 *
 * Params:
 *   span         - Generated learnable span (NULL is a no-op).
 *   overrideMask - When non-zero, OR this mask instead of the packed 5-bit mask.
 */
static void MergeGeneratedSpan(const struct CustomLearnableSpan *span, u8 overrideMask)
{
    u32 i;
    u32 start;
    u32 end;

    /* Guard: skip NULL or empty spans cleanly. */
    if (span == NULL || span->count == 0)
        return;

    start = span->offset;
    end = start + span->count;
    if (end > CUSTOM_LEARNABLE_POOL_COUNT)
        end = CUSTOM_LEARNABLE_POOL_COUNT;

    /* Unpack each 16-bit (sourceMask5 << 11 | moveId) entry into the scratch table. */
    for (i = start; i < end; i++)
    {
        u16 packed = sCustomLearnablePool[i];
        u16 move = packed & CUSTOM_LEARNABLE_MOVE_MASK;
        u8 src = (overrideMask != 0)
            ? overrideMask
            : (u8)((packed >> CUSTOM_LEARNABLE_SRC_SHIFT) & 0x1Fu);

        if (move > MOVE_NONE && move < MOVES_COUNT && GetMovePP(move) > 0)
            sMoveSourceScratch[move] |= src;
    }
}

/*
 * Merges a runtime level-up learnset across all levels (Lv0..Lv100) into
 * sMoveSourceScratch[].
 *
 * Params:
 *   species - Species whose levelUpLearnset should be merged.
 *   srcBit  - CUSTOM_MOVE_SRC_LEVEL or CUSTOM_MOVE_SRC_PRE_EVO.
 */
static void MergeRuntimeLevelUpLearnset(enum Species species, u8 srcBit)
{
    const struct LevelUpMove *learnset;
    u32 i;

    /* Guard: skip invalid species IDs. */
    if (species == SPECIES_NONE || species >= NUM_SPECIES)
        return;

    learnset = GetSpeciesLevelUpLearnset(species);
    if (learnset == NULL)
        return;

    /* Walk every level-up entry regardless of current level (Lv50-unified rule). */
    for (i = 0; learnset[i].move != LEVEL_UP_MOVE_END; i++)
    {
        u16 move = learnset[i].move;
        if (move > MOVE_NONE && move < MOVES_COUNT && GetMovePP(move) > 0)
            sMoveSourceScratch[move] |= srcBit;
    }
}

/*
 * Merges runtime teachable learnset (TM/HM/tutor/signature teachables) and
 * base-evolution Egg moves into sMoveSourceScratch[].
 *
 * Params:
 *   species - Species ID to inspect.
 */
static void MergeRuntimeTeachableAndEggLearnsets(enum Species species)
{
    const u16 *teachables;
    const u16 *eggMoves;
    enum Species eggSpecies;
    u32 i;
    u32 hops;

    /* Guard: skip invalid species IDs. */
    if (species == SPECIES_NONE || species >= NUM_SPECIES)
        return;

    /* Merge runtime teachableLearnset (also covers signatureTeachables). */
    teachables = GetSpeciesTeachableLearnset(species);
    if (teachables != NULL)
    {
        for (i = 0; teachables[i] != MOVE_UNAVAILABLE; i++)
        {
            u16 move = teachables[i];
            if (move > MOVE_NONE && move < MOVES_COUNT && GetMovePP(move) > 0)
                sMoveSourceScratch[move] |= CUSTOM_MOVE_SRC_TM;
        }
    }

    /* Walk down to the lowest pre-evolution to read its Egg move table. */
    eggSpecies = species;
    for (hops = 0; hops < CUSTOM_MOVE_PRE_EVO_MAX_HOPS; hops++)
    {
        enum Species prev = GetSpeciesPreEvolution(eggSpecies);
        if (prev == SPECIES_NONE || prev == eggSpecies || prev >= NUM_SPECIES)
            break;
        eggSpecies = prev;
    }

    eggMoves = GetSpeciesEggMoves(eggSpecies);
    if (eggMoves != NULL)
    {
        for (i = 0; eggMoves[i] != MOVE_UNAVAILABLE; i++)
        {
            u16 move = eggMoves[i];
            if (move > MOVE_NONE && move < MOVES_COUNT && GetMovePP(move) > 0)
                sMoveSourceScratch[move] |= CUSTOM_MOVE_SRC_EGG;
        }
    }
}

/*
 * Merges form-specific and fusion signature moves for `species` into
 * sMoveSourceScratch[].
 *
 * Params:
 *   species - Species ID to match against sCustomFormSpecialMoves[].
 */
static void MergeFormSpecialMoves(enum Species species)
{
    u32 i;

    for (i = 0; i < ARRAY_COUNT(sCustomFormSpecialMoves); i++)
    {
        if (sCustomFormSpecialMoves[i].species == species)
        {
            u16 move = sCustomFormSpecialMoves[i].move;
            if (move > MOVE_NONE && move < MOVES_COUNT && GetMovePP(move) > 0)
                sMoveSourceScratch[move] |= CUSTOM_MOVE_SRC_SPECIAL;
        }
    }
}

/*
 * Populates sMoveSourceScratch[0..MOVES_COUNT-1] with the complete learnable
 * move source bitmask for `species`.
 *
 * Params:
 *   species      - Species ID to evaluate.
 *   includeBonus - When TRUE and BONUS MOVES is active, also merges Layer 6
 *                  (CUSTOM_MOVE_SRC_BONUS). Pass FALSE for pure vanilla checks.
 */
static void PopulateSpeciesMoveScratch(enum Species species, bool32 includeBonus)
{
    enum Species cur;
    u32 hops;

    /* Reset scratch buffer before merging all learnset layers. */
    memset(sMoveSourceScratch, 0, sizeof(sMoveSourceScratch));

    /* Guard: leave scratch all-zero for invalid species IDs. */
    if (species == SPECIES_NONE || species >= NUM_SPECIES)
        return;

    /* Layer 1: generated all-generation historical pool for species (or base form). */
    MergeGeneratedSpan(ResolveGeneratedSpan(species), 0);

    /* Layer 2: live ROM runtime level-up, teachable, and Egg move tables. */
    MergeRuntimeLevelUpLearnset(species, CUSTOM_MOVE_SRC_LEVEL);
    MergeRuntimeTeachableAndEggLearnsets(species);

    /* Layer 3: pre-evolution chain (both generated historical moves and runtime level-up). */
    cur = species;
    for (hops = 0; hops < CUSTOM_MOVE_PRE_EVO_MAX_HOPS; hops++)
    {
        enum Species prev = GetSpeciesPreEvolution(cur);
        if (prev == SPECIES_NONE || prev == cur || prev >= NUM_SPECIES)
            break;

        MergeGeneratedSpan(ResolveGeneratedSpan(prev), CUSTOM_MOVE_SRC_PRE_EVO);
        MergeRuntimeLevelUpLearnset(prev, CUSTOM_MOVE_SRC_PRE_EVO);
        cur = prev;
    }

    /* Layer 4: form-specific and fusion signature moves. */
    MergeFormSpecialMoves(species);

    /* Layer 5: Smeargle can additionally learn every Sketch-eligible move. */
    if (species == SPECIES_SMEARGLE)
    {
        u32 move;
        for (move = 1; move < MOVES_COUNT; move++)
        {
            if (CustomMoveEditor_IsMoveSketchable((enum Move)move))
                sMoveSourceScratch[move] |= CUSTOM_MOVE_SRC_SKETCH;
        }
    }

    /* Layer 6: active Balance Mode bonus moves (own + pre-evolution inherited; omitted for vanilla checks). */
#if CUSTOM_BALANCE
    if (includeBonus && CustomBalance_IsBonusMovesActive())
    {
        u16 bonusMoves[CUSTOM_BALANCE_MAX_BONUS_MOVES];
        u8 bonusCount = CustomBalance_GetSpeciesBonusMoves(species, bonusMoves, CUSTOM_BALANCE_MAX_BONUS_MOVES);
        u16 inheritedMoves[CUSTOM_BALANCE_MAX_INHERITED_BONUS_MOVES];
        u8 inheritedCount = CustomBalance_GetSpeciesInheritedBonusMoves(
            species, inheritedMoves, CUSTOM_BALANCE_MAX_INHERITED_BONUS_MOVES);
        u8 i;

        for (i = 0; i < bonusCount && i < CUSTOM_BALANCE_MAX_BONUS_MOVES; i++)
        {
            u16 move = bonusMoves[i];
            if (move > MOVE_NONE && move < MOVES_COUNT && GetMovePP(move) > 0)
                sMoveSourceScratch[move] |= CUSTOM_MOVE_SRC_BONUS;
        }

        /* Merge pre-evolution bonus moves only when absent from vanilla and own-bonus layers. */
        for (i = 0; i < inheritedCount && i < CUSTOM_BALANCE_MAX_INHERITED_BONUS_MOVES; i++)
        {
            u16 move = inheritedMoves[i];
            if (move > MOVE_NONE && move < MOVES_COUNT && GetMovePP(move) > 0 && sMoveSourceScratch[move] == 0u)
                sMoveSourceScratch[move] |= (CUSTOM_MOVE_SRC_BONUS | CUSTOM_MOVE_SRC_PRE_EVO);
        }
    }
#else
    (void)includeBonus;
#endif
}

/*
 * Finds the move slot [0..MAX_MON_MOVES-1] where `boxMon` currently knows `move`,
 * or CUSTOM_MOVE_SLOT_NONE (0xFF) if not known.
 *
 * Params:
 *   boxMon - Validated BoxPokemon.
 *   move   - Move ID to search for.
 * Returns:
 *   Slot index in [0, MAX_MON_MOVES - 1] or CUSTOM_MOVE_SLOT_NONE.
 */
static u8 FindBoxMoveSlot(struct BoxPokemon *boxMon, enum Move move)
{
    u8 slot;

    /* Guard: MOVE_NONE is never matched as a known move. */
    if (move == MOVE_NONE)
        return CUSTOM_MOVE_SLOT_NONE;

    for (slot = 0; slot < MAX_MON_MOVES; slot++)
    {
        if (GetBoxMonData(boxMon, MON_DATA_MOVE1 + slot) == move)
            return slot;
    }

    /* Move is not present in any of the 4 slots. */
    return CUSTOM_MOVE_SLOT_NONE;
}

/*
 * Updates the 2-bit PP Up bonus for a single move slot inside a packed
 * MON_DATA_PP_BONUSES byte without disturbing the other 3 slots.
 *
 * Params:
 *   ppBonuses - Existing 8-bit packed PP bonus byte.
 *   slot      - Slot index in [0, MAX_MON_MOVES).
 *   bonus     - New 2-bit bonus value in [0, 3].
 * Returns:
 *   Updated 8-bit packed PP bonus byte.
 */
static u8 PackSlotPpBonus(u8 ppBonuses, u8 slot, u8 bonus)
{
    u8 shift = (u8)(slot * CUSTOM_MOVE_PP_BONUS_BITS);
    u8 clearMask = (u8)~(CUSTOM_MOVE_PP_BONUS_MASK << shift);
    u8 valueBits = (u8)((bonus & CUSTOM_MOVE_PP_BONUS_MASK) << shift);

    /* Replace only the 2 bits belonging to `slot`. */
    return (u8)((ppBonuses & clearMask) | valueBits);
}

/*
 * Extracts the 2-bit PP Up bonus [0..3] for `slot` from a packed PP bonus byte.
 *
 * Params:
 *   ppBonuses - Packed 8-bit PP bonus byte.
 *   slot      - Slot index in [0, MAX_MON_MOVES).
 * Returns:
 *   Unpacked bonus in [0, 3].
 */
static u8 UnpackSlotPpBonus(u8 ppBonuses, u8 slot)
{
    return (u8)((ppBonuses >> (slot * CUSTOM_MOVE_PP_BONUS_BITS)) & CUSTOM_MOVE_PP_BONUS_MASK);
}

/* -------------------------------------------------------------------------
 * Public API: Eligibility & Candidate Enumeration
 * ------------------------------------------------------------------------- */

u8 CustomMoveEditor_GetFilterMask(enum CustomMoveFilter filter)
{
    switch (filter)
    {
    case CUSTOM_MOVE_FILTER_LEVEL:
        return CUSTOM_MOVE_SRC_LEVEL | CUSTOM_MOVE_SRC_PRE_EVO | CUSTOM_MOVE_SRC_SPECIAL;
    case CUSTOM_MOVE_FILTER_TM_TUTOR:
        return CUSTOM_MOVE_SRC_TM | CUSTOM_MOVE_SRC_TUTOR | CUSTOM_MOVE_SRC_SKETCH;
    case CUSTOM_MOVE_FILTER_EGG:
        return CUSTOM_MOVE_SRC_EGG | CUSTOM_MOVE_SRC_BONUS;
    case CUSTOM_MOVE_FILTER_ALL:
    default:
        return CUSTOM_MOVE_SRC_ALL;
    }
}

bool32 CustomMoveEditor_IsMoveSketchable(enum Move move)
{
    /* Guard: restrict strictly to standard Gen 1..9 moves (excludes MOVE_NONE, Z, Max). */
    if (move == MOVE_NONE || move >= MOVES_COUNT)
        return FALSE;

    /* Guard: match HandleSetEffectSketch() ban list (Struggle, Sketch, Chatter, etc.). */
    if (IsMoveSketchBanned(move))
        return FALSE;

    /* Guard: reject placeholder entries with 0 base PP. */
    if (GetMovePP(move) == 0)
        return FALSE;

    /* Move is eligible for Smeargle Sketch. */
    return TRUE;
}

u8 CustomMoveEditor_GetSpeciesMoveSourceMask(enum Species species, enum Move move)
{
    /* Guard: reject invalid species or out-of-range moves before scanning tables. */
    if (species == SPECIES_NONE || species >= NUM_SPECIES)
        return 0;
    if (move == MOVE_NONE || move >= MOVES_COUNT)
        return 0;

    PopulateSpeciesMoveScratch(species, TRUE);

    /* Return merged source bitmask (0 means not learnable). */
    return sMoveSourceScratch[move];
}

bool32 CustomMoveEditor_CanSpeciesLearnMove(enum Species species, enum Move move)
{
    return CustomMoveEditor_GetSpeciesMoveSourceMask(species, move) != 0;
}

bool32 CustomMoveEditor_CanSpeciesLearnMoveVanilla(enum Species species, enum Move move)
{
    /* Guard: reject invalid species or out-of-range moves before scanning tables. */
    if (species == SPECIES_NONE || species >= NUM_SPECIES)
        return FALSE;
    if (move == MOVE_NONE || move >= MOVES_COUNT)
        return FALSE;

    /* Evaluate Layers 1..5 only so bonus moves never masquerade as vanilla learnables. */
    PopulateSpeciesMoveScratch(species, FALSE);

    /* Return TRUE iff any non-bonus learnset layer grants this move. */
    return sMoveSourceScratch[move] != 0;
}

u16 CustomMoveEditor_CollectSpeciesCandidates(enum Species species,
                                              u8 sourceFilterMask,
                                              struct CustomMoveCandidate *outCandidates,
                                              u16 maxCandidates)
{
    u16 totalCount = 0;
    u32 move;

    /* Guard: reject sentinel or out-of-range species IDs before table scans. */
    if (species == SPECIES_NONE || species >= NUM_SPECIES)
        return 0;

    if (sourceFilterMask == 0)
        sourceFilterMask = CUSTOM_MOVE_SRC_ALL;

    /* Populate shared scratch with all learnset layers including active bonus moves. */
    PopulateSpeciesMoveScratch(species, TRUE);

    /* Collect matching candidates in deterministic ascending move-ID order. */
    for (move = 1; move < MOVES_COUNT; move++)
    {
        u8 srcMask = sMoveSourceScratch[move];
        if ((srcMask & sourceFilterMask) == 0)
            continue;

        if (outCandidates != NULL && totalCount < maxCandidates)
        {
            outCandidates[totalCount].move = (u16)move;
            outCandidates[totalCount].sourceMask = srcMask;
            outCandidates[totalCount].knownSlot = CUSTOM_MOVE_SLOT_NONE;
        }
        totalCount++;
    }

    /* Return full matching count even when truncated to maxCandidates. */
    return totalCount;
}

u16 CustomMoveEditor_CollectSpeciesCandidatesWindow(enum Species species,
                                                    u8 sourceFilterMask,
                                                    bool32 bonusFirst,
                                                    u16 windowStart,
                                                    struct CustomMoveCandidate *outWindow,
                                                    u16 windowCap,
                                                    u16 *outWindowCount)
{
    u16 typeCounts[NUMBER_OF_MON_TYPES];
    u16 totalCount = 0;
    u16 written = 0;
    u16 minMove = MOVES_COUNT;
    u16 maxMove = 0;
    u32 move, t;

    if (outWindowCount != NULL)
        *outWindowCount = 0;

    /* Guard: reject sentinel or out-of-range species IDs before table scans. */
    if (species == SPECIES_NONE || species >= NUM_SPECIES)
        return 0;

    if (sourceFilterMask == 0)
        sourceFilterMask = CUSTOM_MOVE_SRC_ALL;

    PopulateSpeciesMoveScratch(species, TRUE);

    if (bonusFirst)
    {
        /* Legacy two-pass ID order (bonus first) when explicitly requested. */
        u32 pass;
        for (pass = 0; pass < 2u; pass++)
        {
            for (move = 1; move < MOVES_COUNT; move++)
            {
                u8 srcMask = sMoveSourceScratch[move];
                bool32 isBonus;

                if ((srcMask & sourceFilterMask) == 0)
                    continue;
                isBonus = ((srcMask & CUSTOM_MOVE_SRC_BONUS) != 0u);
                if ((pass == 0u && !isBonus) || (pass == 1u && isBonus))
                    continue;
                if (outWindow != NULL && totalCount >= windowStart && written < windowCap)
                {
                    outWindow[written].move = (u16)move;
                    outWindow[written].sourceMask = srcMask;
                    outWindow[written].knownSlot = CUSTOM_MOVE_SLOT_NONE;
                    written++;
                }
                totalCount++;
            }
        }
        if (outWindowCount != NULL)
            *outWindowCount = written;
        return totalCount;
    }

    /*
     * HPT4-identical Type sort (type asc -> effective power desc -> move ID asc)
     * with O(1) stack and 0 B extra EWRAM/heap: count moves per type once, skip
     * non-overlapping type buckets, and select only the moves overlapping [windowStart, windowStart + windowCap).
     */
    memset(typeCounts, 0, sizeof(typeCounts));
    for (move = 1; move < MOVES_COUNT; move++)
    {
        enum Type mType;

        if ((sMoveSourceScratch[move] & sourceFilterMask) == 0)
            continue;
        mType = GetMoveType((enum Move)move);
        if ((u32)mType < NUMBER_OF_MON_TYPES)
            typeCounts[mType]++;
        if (move < minMove)
            minMove = (u16)move;
        if (move > maxMove)
            maxMove = (u16)move;
        totalCount++;
    }

    if (outWindow == NULL || windowCap == 0 || totalCount == 0 || windowStart >= totalCount)
        return totalCount;

    {
        u16 runningOffset = 0;
        u16 windowEnd = (u16)(windowStart + windowCap);

        for (t = 0; t < NUMBER_OF_MON_TYPES && written < windowCap; t++)
        {
            u16 cnt = typeCounts[t];
            u16 typeEnd;
            u16 needCount;
            u32 prevPow = 0xFFFFu;
            u16 prevMove = 0u;
            u16 idx;

            if (cnt == 0)
                continue;
            typeEnd = (u16)(runningOffset + cnt);
            if (typeEnd <= windowStart)
            {
                runningOffset = typeEnd;
                continue;
            }
            if (runningOffset >= windowEnd)
                break;

            needCount = (typeEnd < windowEnd) ? cnt : (u16)(windowEnd - runningOffset);
            for (idx = 0; idx < needCount && written < windowCap; idx++)
            {
                bool32 bestFound = FALSE;
                u32 bestPow = 0;
                u16 bestMove = 0;

                for (move = minMove; move <= maxMove; move++)
                {
                    u32 pow;

                    if ((sMoveSourceScratch[move] & sourceFilterMask) == 0)
                        continue;
                    if ((u32)GetMoveType((enum Move)move) != t)
                        continue;

                    pow = GetMovePower((enum Move)move);
                    if (pow > prevPow || (pow == prevPow && move <= prevMove))
                        continue;

                    if (!bestFound || pow > bestPow || (pow == bestPow && move < bestMove))
                    {
                        bestFound = TRUE;
                        bestPow = pow;
                        bestMove = (u16)move;
                    }
                }

                if (!bestFound)
                    break;

                prevPow = bestPow;
                prevMove = bestMove;
                if ((u16)(runningOffset + idx) >= windowStart)
                {
                    outWindow[written].move = bestMove;
                    outWindow[written].sourceMask = sMoveSourceScratch[bestMove];
                    outWindow[written].knownSlot = CUSTOM_MOVE_SLOT_NONE;
                    written++;
                }
            }
            runningOffset = typeEnd;
        }
    }

    if (outWindowCount != NULL)
        *outWindowCount = written;

    return totalCount;
}

u16 CustomMoveEditor_CollectBoxCandidates(struct BoxPokemon *boxMon,
                                          u8 sourceFilterMask,
                                          struct CustomMoveCandidate *outCandidates,
                                          u16 maxCandidates)
{
    enum Species species;
    u16 knownMoves[MAX_MON_MOVES];
    u16 totalCount = 0;
    u32 move;
    u8 slot;

    /* Guard: return 0 for NULL, empty, Egg, or Bad Egg BoxPokemon. */
    if (!IsEditableBoxMon(boxMon))
        return 0;

    if (sourceFilterMask == 0)
        sourceFilterMask = CUSTOM_MOVE_SRC_ALL;

    species = GetBoxMonData(boxMon, MON_DATA_SPECIES);
    PopulateSpeciesMoveScratch(species, TRUE);

    /* Cache current 4 moves once to avoid repeated BoxMon decryption inside the loop. */
    for (slot = 0; slot < MAX_MON_MOVES; slot++)
        knownMoves[slot] = GetBoxMonData(boxMon, MON_DATA_MOVE1 + slot);

    /* Collect matching candidates in deterministic ascending move-ID order. */
    for (move = 1; move < MOVES_COUNT; move++)
    {
        u8 srcMask = sMoveSourceScratch[move];
        if ((srcMask & sourceFilterMask) == 0)
            continue;

        if (outCandidates != NULL && totalCount < maxCandidates)
        {
            u8 knownSlot = CUSTOM_MOVE_SLOT_NONE;
            for (slot = 0; slot < MAX_MON_MOVES; slot++)
            {
                if (knownMoves[slot] == move)
                {
                    knownSlot = slot;
                    break;
                }
            }

            outCandidates[totalCount].move = (u16)move;
            outCandidates[totalCount].sourceMask = srcMask;
            outCandidates[totalCount].knownSlot = knownSlot;
        }
        totalCount++;
    }

    /* Return full match count (including any entries beyond maxCandidates). */
    return totalCount;
}

u16 CustomMoveEditor_CollectCandidates(struct Pokemon *mon,
                                       u8 sourceFilterMask,
                                       struct CustomMoveCandidate *outCandidates,
                                       u16 maxCandidates)
{
    /* Guard: reject NULL Party Pokemon pointers. */
    if (mon == NULL)
        return 0;

    /* Delegate to the BoxPokemon implementation on mon->box. */
    return CustomMoveEditor_CollectBoxCandidates(&mon->box,
                                                 sourceFilterMask,
                                                 outCandidates,
                                                 maxCandidates);
}

/* -------------------------------------------------------------------------
 * Public API: Slot Inspection Helpers
 * ------------------------------------------------------------------------- */

u8 CustomMoveEditor_CountBoxMoves(struct BoxPokemon *boxMon)
{
    u8 count = 0;
    u8 slot;

    /* Guard: return 0 for invalid BoxPokemon. */
    if (!IsEditableBoxMon(boxMon))
        return 0;

    for (slot = 0; slot < MAX_MON_MOVES; slot++)
    {
        if (GetBoxMonData(boxMon, MON_DATA_MOVE1 + slot) != MOVE_NONE)
            count++;
    }

    /* Return number of occupied move slots [0..4]. */
    return count;
}

u8 CustomMoveEditor_CountMoves(struct Pokemon *mon)
{
    if (mon == NULL)
        return 0;

    return CustomMoveEditor_CountBoxMoves(&mon->box);
}

u8 CustomMoveEditor_GetBoxSlotPpBonus(struct BoxPokemon *boxMon, u8 slot)
{
    u8 ppBonuses;

    /* Guard: reject invalid BoxPokemon or out-of-range slot index. */
    if (!IsEditableBoxMon(boxMon) || slot >= MAX_MON_MOVES)
        return 0;

    ppBonuses = GetBoxMonData(boxMon, MON_DATA_PP_BONUSES);
    return UnpackSlotPpBonus(ppBonuses, slot);
}

u8 CustomMoveEditor_GetSlotPpBonus(struct Pokemon *mon, u8 slot)
{
    if (mon == NULL)
        return 0;

    return CustomMoveEditor_GetBoxSlotPpBonus(&mon->box, slot);
}

u8 CustomMoveEditor_GetBoxSlotMaxPp(struct BoxPokemon *boxMon, u8 slot)
{
    enum Move move;
    u8 ppBonuses;

    /* Guard: reject invalid BoxPokemon or out-of-range slot index. */
    if (!IsEditableBoxMon(boxMon) || slot >= MAX_MON_MOVES)
        return 0;

    move = GetBoxMonData(boxMon, MON_DATA_MOVE1 + slot);
    if (move == MOVE_NONE || move >= MOVES_COUNT)
        return 0;

    ppBonuses = GetBoxMonData(boxMon, MON_DATA_PP_BONUSES);
    return CalculatePPWithBonus(move, ppBonuses, slot);
}

u8 CustomMoveEditor_GetSlotMaxPp(struct Pokemon *mon, u8 slot)
{
    if (mon == NULL)
        return 0;

    return CustomMoveEditor_GetBoxSlotMaxPp(&mon->box, slot);
}

/* -------------------------------------------------------------------------
 * Public API: Safe Mutations
 * ------------------------------------------------------------------------- */

enum CustomMoveEditorResult CustomMoveEditor_SetBoxMoveSlot(struct BoxPokemon *boxMon,
                                                            u8 slot,
                                                            enum Move move)
{
    enum Species species;
    u8 ppBonuses;
    u8 count;
    u8 targetSlot;
    u8 existingSlot;
    u16 moveVal;
    u8 ppVal;

    /* Guard: validate target BoxPokemon and move slot index. */
    if (!IsEditableBoxMon(boxMon))
        return CUSTOM_MOVE_EDIT_ERR_INVALID_MON;
    if (slot >= MAX_MON_MOVES)
        return CUSTOM_MOVE_EDIT_ERR_INVALID_SLOT;

    ppBonuses = GetBoxMonData(boxMon, MON_DATA_PP_BONUSES);
    count = CustomMoveEditor_CountBoxMoves(boxMon);

    /* Branch 1: forgetting a move (MOVE_NONE) with last-move guard and left compaction. */
    if (move == MOVE_NONE)
    {
        u8 i;
        u16 currentMove = GetBoxMonData(boxMon, MON_DATA_MOVE1 + slot);

        /* Clearing an already-empty slot is a safe no-op. */
        if (currentMove == MOVE_NONE)
            return CUSTOM_MOVE_EDIT_OK;

        /* Guard: a Pokemon must always retain at least 1 move. */
        if (count <= 1)
            return CUSTOM_MOVE_EDIT_ERR_LAST_MOVE;

        /* Shift trailing moves, PP, and 2-bit PP bonuses left to avoid MOVE_NONE gaps. */
        for (i = slot; i < MAX_MON_MOVES - 1; i++)
        {
            u16 nextMove = GetBoxMonData(boxMon, MON_DATA_MOVE1 + i + 1);
            u8 nextPp = GetBoxMonData(boxMon, MON_DATA_PP1 + i + 1);
            u8 nextBonus = UnpackSlotPpBonus(ppBonuses, (u8)(i + 1));

            SetBoxMonData(boxMon, MON_DATA_MOVE1 + i, &nextMove);
            SetBoxMonData(boxMon, MON_DATA_PP1 + i, &nextPp);
            ppBonuses = PackSlotPpBonus(ppBonuses, i, nextBonus);
        }

        /* Clear the final vacated slot completely. */
        moveVal = MOVE_NONE;
        ppVal = 0;
        SetBoxMonData(boxMon, MON_DATA_MOVE1 + (MAX_MON_MOVES - 1), &moveVal);
        SetBoxMonData(boxMon, MON_DATA_PP1 + (MAX_MON_MOVES - 1), &ppVal);
        ppBonuses = PackSlotPpBonus(ppBonuses, MAX_MON_MOVES - 1, 0);
        SetBoxMonData(boxMon, MON_DATA_PP_BONUSES, &ppBonuses);
        return CUSTOM_MOVE_EDIT_OK;
    }

    /* Guard: reject non-standard moves (Z/Max/out-of-range) and 0-PP placeholders. */
    if (move >= MOVES_COUNT || GetMovePP(move) == 0)
        return CUSTOM_MOVE_EDIT_ERR_INVALID_MOVE;

    /* Guard: verify species learnability under all-gen + form + Smeargle rules. */
    species = GetBoxMonData(boxMon, MON_DATA_SPECIES);
    if (!CustomMoveEditor_CanSpeciesLearnMove(species, move))
        return CUSTOM_MOVE_EDIT_ERR_NOT_LEARNABLE;

    /* Guard: disallow duplicate moves across different slots; same-slot is idempotent. */
    existingSlot = FindBoxMoveSlot(boxMon, move);
    if (existingSlot != CUSTOM_MOVE_SLOT_NONE)
    {
        if (existingSlot != slot)
            return CUSTOM_MOVE_EDIT_ERR_DUPLICATE_MOVE;

        /* Same move already in target slot: preserve bonus and top off PP. */
        ppVal = CalculatePPWithBonus(move, ppBonuses, slot);
        SetBoxMonData(boxMon, MON_DATA_PP1 + slot, &ppVal);
        return CUSTOM_MOVE_EDIT_OK;
    }

    /* Keep slots left-compacted when writing past an earlier empty slot. */
    targetSlot = slot;
    if (targetSlot > count)
        targetSlot = count;

    /* Teaching a different move resets that slot's PP bonus to 0 and fills base PP. */
    moveVal = (u16)move;
    ppBonuses = PackSlotPpBonus(ppBonuses, targetSlot, 0);
    ppVal = CalculatePPWithBonus(move, ppBonuses, targetSlot);
    SetBoxMonData(boxMon, MON_DATA_MOVE1 + targetSlot, &moveVal);
    SetBoxMonData(boxMon, MON_DATA_PP_BONUSES, &ppBonuses);
    SetBoxMonData(boxMon, MON_DATA_PP1 + targetSlot, &ppVal);

    /* Move assignment succeeded. */
    return CUSTOM_MOVE_EDIT_OK;
}

enum CustomMoveEditorResult CustomMoveEditor_SetMoveSlot(struct Pokemon *mon,
                                                         u8 slot,
                                                         enum Move move)
{
    /* Guard: reject NULL Party Pokemon pointers. */
    if (mon == NULL)
        return CUSTOM_MOVE_EDIT_ERR_INVALID_MON;

    /* Apply validated move mutation directly to the embedded BoxPokemon. */
    return CustomMoveEditor_SetBoxMoveSlot(&mon->box, slot, move);
}

enum CustomMoveEditorResult CustomMoveEditor_SwapBoxMoveSlots(struct BoxPokemon *boxMon,
                                                              u8 slotA,
                                                              u8 slotB)
{
    u16 moveA;
    u16 moveB;
    u8 ppA;
    u8 ppB;
    u8 ppBonuses;
    u8 bonusA;
    u8 bonusB;

    /* Guard: validate BoxPokemon and both slot indices. */
    if (!IsEditableBoxMon(boxMon))
        return CUSTOM_MOVE_EDIT_ERR_INVALID_MON;
    if (slotA >= MAX_MON_MOVES || slotB >= MAX_MON_MOVES)
        return CUSTOM_MOVE_EDIT_ERR_INVALID_SLOT;

    moveA = GetBoxMonData(boxMon, MON_DATA_MOVE1 + slotA);
    moveB = GetBoxMonData(boxMon, MON_DATA_MOVE1 + slotB);

    /* Guard: refuse swapping empty slots so left-compaction is never broken. */
    if (moveA == MOVE_NONE || moveB == MOVE_NONE)
        return CUSTOM_MOVE_EDIT_ERR_EMPTY_SLOT;

    /* Swapping a slot with itself is a valid no-op. */
    if (slotA == slotB)
        return CUSTOM_MOVE_EDIT_OK;

    /* Swap move IDs, current PP values, and 2-bit PP Up bonuses atomically. */
    ppA = GetBoxMonData(boxMon, MON_DATA_PP1 + slotA);
    ppB = GetBoxMonData(boxMon, MON_DATA_PP1 + slotB);
    ppBonuses = GetBoxMonData(boxMon, MON_DATA_PP_BONUSES);
    bonusA = UnpackSlotPpBonus(ppBonuses, slotA);
    bonusB = UnpackSlotPpBonus(ppBonuses, slotB);

    SetBoxMonData(boxMon, MON_DATA_MOVE1 + slotA, &moveB);
    SetBoxMonData(boxMon, MON_DATA_MOVE1 + slotB, &moveA);
    SetBoxMonData(boxMon, MON_DATA_PP1 + slotA, &ppB);
    SetBoxMonData(boxMon, MON_DATA_PP1 + slotB, &ppA);
    ppBonuses = PackSlotPpBonus(ppBonuses, slotA, bonusB);
    ppBonuses = PackSlotPpBonus(ppBonuses, slotB, bonusA);
    SetBoxMonData(boxMon, MON_DATA_PP_BONUSES, &ppBonuses);

    /* Slot swap completed. */
    return CUSTOM_MOVE_EDIT_OK;
}

enum CustomMoveEditorResult CustomMoveEditor_SwapMoveSlots(struct Pokemon *mon,
                                                           u8 slotA,
                                                           u8 slotB)
{
    /* Guard: reject NULL Party Pokemon pointers. */
    if (mon == NULL)
        return CUSTOM_MOVE_EDIT_ERR_INVALID_MON;

    return CustomMoveEditor_SwapBoxMoveSlots(&mon->box, slotA, slotB);
}

enum CustomMoveEditorResult CustomMoveEditor_SetBoxSlotPpBonus(struct BoxPokemon *boxMon,
                                                               u8 slot,
                                                               u8 bonus)
{
    enum Move move;
    u8 ppBonuses;
    u8 newMaxPp;

    /* Guard: validate target BoxPokemon, slot index, bonus bounds, and occupied move. */
    if (!IsEditableBoxMon(boxMon))
        return CUSTOM_MOVE_EDIT_ERR_INVALID_MON;
    if (slot >= MAX_MON_MOVES)
        return CUSTOM_MOVE_EDIT_ERR_INVALID_SLOT;
    if (bonus > CUSTOM_MOVE_EDITOR_MAX_PP_BONUS)
        return CUSTOM_MOVE_EDIT_ERR_OUT_OF_RANGE;

    move = GetBoxMonData(boxMon, MON_DATA_MOVE1 + slot);
    if (move == MOVE_NONE || move >= MOVES_COUNT)
        return CUSTOM_MOVE_EDIT_ERR_EMPTY_SLOT;

    /* Commit the 2-bit PP bonus and synchronize current PP to the new maximum. */
    ppBonuses = GetBoxMonData(boxMon, MON_DATA_PP_BONUSES);
    ppBonuses = PackSlotPpBonus(ppBonuses, slot, bonus);
    newMaxPp = CalculatePPWithBonus(move, ppBonuses, slot);
    SetBoxMonData(boxMon, MON_DATA_PP_BONUSES, &ppBonuses);
    SetBoxMonData(boxMon, MON_DATA_PP1 + slot, &newMaxPp);

    /* PP bonus update succeeded. */
    return CUSTOM_MOVE_EDIT_OK;
}

enum CustomMoveEditorResult CustomMoveEditor_SetSlotPpBonus(struct Pokemon *mon,
                                                            u8 slot,
                                                            u8 bonus)
{
    /* Guard: reject NULL Party Pokemon pointers. */
    if (mon == NULL)
        return CUSTOM_MOVE_EDIT_ERR_INVALID_MON;

    return CustomMoveEditor_SetBoxSlotPpBonus(&mon->box, slot, bonus);
}

enum CustomMoveEditorResult CustomMoveEditor_ToggleBoxSlotPpMax(struct BoxPokemon *boxMon,
                                                                u8 slot)
{
    u8 currentBonus;
    u8 nextBonus;

    /* Guard: validate target BoxPokemon and occupied slot before reading bonus. */
    if (!IsEditableBoxMon(boxMon))
        return CUSTOM_MOVE_EDIT_ERR_INVALID_MON;
    if (slot >= MAX_MON_MOVES)
        return CUSTOM_MOVE_EDIT_ERR_INVALID_SLOT;
    if (GetBoxMonData(boxMon, MON_DATA_MOVE1 + slot) == MOVE_NONE)
        return CUSTOM_MOVE_EDIT_ERR_EMPTY_SLOT;

    /* Snap any non-max value (0..2) to PP Max (3); snap 3 back to base PP (0). */
    currentBonus = CustomMoveEditor_GetBoxSlotPpBonus(boxMon, slot);
    nextBonus = (currentBonus == CUSTOM_MOVE_EDITOR_MAX_PP_BONUS)
        ? 0u
        : CUSTOM_MOVE_EDITOR_MAX_PP_BONUS;

    return CustomMoveEditor_SetBoxSlotPpBonus(boxMon, slot, nextBonus);
}

enum CustomMoveEditorResult CustomMoveEditor_ToggleSlotPpMax(struct Pokemon *mon,
                                                             u8 slot)
{
    /* Guard: reject NULL Party Pokemon pointers. */
    if (mon == NULL)
        return CUSTOM_MOVE_EDIT_ERR_INVALID_MON;

    return CustomMoveEditor_ToggleBoxSlotPpMax(&mon->box, slot);
}

enum CustomMoveEditorResult CustomMoveEditor_MaxAllBoxPp(struct BoxPokemon *boxMon)
{
    u8 ppBonuses = 0;
    u8 slot;

    /* Guard: reject invalid BoxPokemon. */
    if (!IsEditableBoxMon(boxMon))
        return CUSTOM_MOVE_EDIT_ERR_INVALID_MON;

    /* Maximize bonus (3) on every occupied slot and keep empty slots cleanly zeroed. */
    for (slot = 0; slot < MAX_MON_MOVES; slot++)
    {
        enum Move move = GetBoxMonData(boxMon, MON_DATA_MOVE1 + slot);
        if (move != MOVE_NONE && move < MOVES_COUNT)
            ppBonuses = PackSlotPpBonus(ppBonuses, slot, CUSTOM_MOVE_EDITOR_MAX_PP_BONUS);
    }

    SetBoxMonData(boxMon, MON_DATA_PP_BONUSES, &ppBonuses);

    /* Synchronize current PP of each occupied slot to its maximized cap. */
    for (slot = 0; slot < MAX_MON_MOVES; slot++)
    {
        enum Move move = GetBoxMonData(boxMon, MON_DATA_MOVE1 + slot);
        u8 newPp = (move != MOVE_NONE && move < MOVES_COUNT)
            ? CalculatePPWithBonus(move, ppBonuses, slot)
            : 0u;
        SetBoxMonData(boxMon, MON_DATA_PP1 + slot, &newPp);
    }

    /* All occupied slots are now PP-maximized. */
    return CUSTOM_MOVE_EDIT_OK;
}

enum CustomMoveEditorResult CustomMoveEditor_MaxAllPp(struct Pokemon *mon)
{
    /* Guard: reject NULL Party Pokemon pointers. */
    if (mon == NULL)
        return CUSTOM_MOVE_EDIT_ERR_INVALID_MON;

    return CustomMoveEditor_MaxAllBoxPp(&mon->box);
}

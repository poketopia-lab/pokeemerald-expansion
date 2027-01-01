#include "global.h"
#include "event_data.h"
#include "event_object_movement.h"
#include "field_control_avatar.h"
#include "field_player_avatar.h"
#include "field_screen_effect.h"
#include "main.h"
#include "overworld.h"
#include "palette.h"
#include "pokemon.h"
#include "pokemon_summary_screen.h"
#include "script.h"
#include "sound.h"
#include "task.h"
#include "constants/abilities.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/pokemon.h"
#include "constants/rgb.h"
#include "constants/songs.h"
#include "constants/species.h"
#include "custom/economy.h"
#include "custom/mgba_ext.h"
#if CUSTOM_BALANCE
#include "custom/balance.h"
#endif
#if CUSTOM_PASSIVE_ABILITY
#include "custom/passive.h"
#endif
#if CUSTOM_POKEDEX_HD_UI
#include "custom/pokedex_ui.h"
#endif
#include "custom/poketopia_home.h"
#if CUSTOM_POKEDEX_HD_UI
#include "custom/pokedex_ui.h"
#endif
#include "custom/save_data.h"
#include "custom/scout.h"
#include "custom/scout_ui.h"
#include "custom/species_rank.h"

#if CUSTOM_MGBA_EXT && CUSTOM_SCOUT

#define CUSTOM_SCOUT_DIRECT_JUMP_ROWS   40u
#define CUSTOM_SCOUT_OWNED_BITSET_BYTES ((NUM_SPECIES + 7u) / 8u)

static EWRAM_DATA struct CustomScoutUiState sScoutUi = {0};
static EWRAM_DATA u16 sDirectSortedCount = 0;

static void Task_CustomScoutUi(u8 taskId);

static u8 GetDirectOwnedFilter(void)
{
    u8 flt = CUSTOM_MGBA_SCOUT_GET_OWNED_FILTER(sScoutUi.directFilterPacked);
    return (flt < CUSTOM_MGBA_SCOUT_OWNED_COUNT) ? flt : CUSTOM_MGBA_SCOUT_OWNED_ALL;
}

static bool32 IsDirectFilterModalOpen(void)
{
    return CUSTOM_MGBA_SCOUT_IS_FILTER_MODAL_OPEN(sScoutUi.directFilterPacked) ? TRUE : FALSE;
}

static u8 GetDirectFilterModalCursor(void)
{
    u8 cur = CUSTOM_MGBA_SCOUT_GET_FILTER_CURSOR(sScoutUi.directFilterPacked);
    return (cur < CUSTOM_MGBA_SCOUT_SF_ROW_COUNT) ? cur : 0u;
}

/*
 * Returns the active Direct Scout evolution-stage filter, clamped strictly to
 * FINAL_OR_EXC whenever Option bit 38 (CUSTOM_SAVE_FLAG_SCOUT_INCLUDE_PRE_EVO)
 * is OFF so non-exception pre-evolutions can never leak into the Direct list.
 */
static u8 GetDirectEvoFilter(void)
{
    u8 flt = CUSTOM_MGBA_SCOUT_GET_EVO_FILTER(sScoutUi.directFilterPacked);

    if (!CustomScout_IsIncludePreEvoEnabled())
        return CUSTOM_MGBA_SCOUT_EVO_FINAL_OR_EXC;
    return (flt < CUSTOM_MGBA_SCOUT_EVO_COUNT) ? flt : CUSTOM_MGBA_SCOUT_EVO_FINAL_OR_EXC;
}

static void SetDirectFilterState(u8 ownedFlt, bool32 modalOpen, u8 modalCur, u8 evoFlt)
{
    if (ownedFlt >= CUSTOM_MGBA_SCOUT_OWNED_COUNT)
        ownedFlt = CUSTOM_MGBA_SCOUT_OWNED_ALL;
    if (modalCur >= CUSTOM_MGBA_SCOUT_SF_ROW_COUNT)
        modalCur = 0u;
    if (!CustomScout_IsIncludePreEvoEnabled() || evoFlt >= CUSTOM_MGBA_SCOUT_EVO_COUNT)
        evoFlt = CUSTOM_MGBA_SCOUT_EVO_FINAL_OR_EXC;
    sScoutUi.directFilterPacked = CUSTOM_MGBA_SCOUT_PACK_DIRECT_FILTER(ownedFlt, modalOpen, modalCur, evoFlt);
}

static const char *GetOwnedFilterToast(u8 ownedFilter)
{
    static const char *const sOwnedToasts[CUSTOM_MGBA_SCOUT_OWNED_COUNT] = {
        "絞込：全所持状態",
        "絞込：未所持のみ",
        "絞込：所持済みのみ",
    };

    if (ownedFilter >= CUSTOM_MGBA_SCOUT_OWNED_COUNT)
        return sOwnedToasts[0];
    return sOwnedToasts[ownedFilter];
}

static const char *GetEvoFilterToast(u8 evoFilter)
{
    static const char *const sEvoToasts[CUSTOM_MGBA_SCOUT_EVO_COUNT] = {
        "絞込：最終進化＋例外",
        "絞込：進化前もすべて表示",
        "絞込：未進化のみ",
    };

    if (evoFilter >= CUSTOM_MGBA_SCOUT_EVO_COUNT)
        return sEvoToasts[0];
    return sEvoToasts[evoFilter];
}

static void CopyUtf8(u8 *dst, const char *src, u32 maxBytes)
{
    u32 i;

    if (dst == NULL || maxBytes == 0)
        return;
    if (src == NULL)
    {
        dst[0] = 0;
        return;
    }

    for (i = 0; i + 1u < maxBytes && src[i] != '\0'; i++)
        dst[i] = (u8)src[i];
    dst[i] = 0;
}

static void SetStatus(enum CustomScoutResult code, const char *utf8)
{
    sScoutUi.statusCode = (u8)code;
    CopyUtf8(sScoutUi.statusUtf8, utf8, sizeof(sScoutUi.statusUtf8));
}

static const char *GetSortToast(u8 sortMode)
{
    switch (sortMode)
    {
    case CUSTOM_MGBA_SCOUT_SORT_TYPE:
        return "並替：タイプ順";
    case CUSTOM_MGBA_SCOUT_SORT_PRICE_ASC:
        return "並替：価格が安い順";
    case CUSTOM_MGBA_SCOUT_SORT_PRICE_DESC:
        return "並替：価格が高い順";
    case CUSTOM_MGBA_SCOUT_SORT_COST_DESC:
        return "並替：コスト高い順";
    case CUSTOM_MGBA_SCOUT_SORT_COST_ASC:
        return "並替：コスト低い順";
    default:
        return "並替：ティア順";
    }
}

/*
 * Returns the UTF-8 toast message for the active Direct Scout rank filter.
 *
 * Params:
 *   rankFilter - 0 for ALL, or 1..CUSTOM_SPECIES_TIER_COUNT for F..EX.
 * Returns:
 *   Static NUL-terminated UTF-8 string describing the selected filter.
 */
static const char *GetRankFilterToast(u8 rankFilter)
{
    static const char *const sFilterToasts[CUSTOM_SPECIES_MACRO_COUNT + 1] = {
        "絞込：全ランク",
        "絞込：ランクF",
        "絞込：ランクE",
        "絞込：ランクD",
        "絞込：ランクC",
        "絞込：ランクB",
        "絞込：ランクA",
        "絞込：ランクS",
        "絞込：ランクSS",
        "絞込：ランクEX",
    };

    // Guard out-of-range filter states by returning the ALL toast.
    if (rankFilter > CUSTOM_SPECIES_MACRO_COUNT)
        return sFilterToasts[0];
    return sFilterToasts[rankFilter];
}

/*
 * Reports whether `catalogIndex` passes the active Direct Scout rank filter.
 *
 * Params:
 *   catalogIndex - Index into the static ROM Scout catalog.
 *   rankFilter   - 0 for ALL, or 1..9 mapping to CUSTOM_SPECIES_TIER_F..EX.
 * Returns:
 *   TRUE when included by the filter; FALSE otherwise.
 */
static bool32 MatchesDirectRankFilter(u16 catalogIndex, u8 rankFilter)
{
    const struct CustomScoutEntry *entry;

    // Filter 0 means all ranks match without looking up the entry.
    if (rankFilter == 0)
        return TRUE;

    entry = CustomScout_GetCatalogEntry(catalogIndex);
    if (entry == NULL)
        return FALSE;

    // Cost 0 maps to Tier F (unranked), so reject unranked species explicitly.
    if (CustomSpeciesRank_GetCostQuarter(entry->species) == 0u)
        return FALSE;

    // Filter values 1..9 correspond directly to enum CustomSpeciesMacroTier 0..8.
    return ((u8)CustomSpeciesRank_GetMacroTier(entry->species) + 1u == rankFilter) ? TRUE : FALSE;
}

/*
 * Reports whether `catalogIndex` passes the active Direct Scout evolution-stage
 * filter while respecting Option bit 38 (CUSTOM_SAVE_FLAG_SCOUT_INCLUDE_PRE_EVO).
 *
 * Params:
 *   catalogIndex - Index into the static ROM Scout catalog.
 *   evoFilter    - enum CustomMgbaScoutEvoFilter (0=FINAL+EXC, 1=ALL, 2=PRE_EVO_ONLY).
 * Returns:
 *   TRUE when included by the active evolution filter; FALSE otherwise.
 */
static bool32 MatchesDirectEvoFilter(u16 catalogIndex, u8 evoFilter)
{
    const struct CustomScoutEntry *entry = CustomScout_GetCatalogEntry(catalogIndex);
    bool32 allowPreEvo;
    bool32 isFinalOrExc;

    // Guard out-of-range catalog indices.
    if (entry == NULL)
        return FALSE;

    allowPreEvo = CustomScout_IsIncludePreEvoEnabled();
    isFinalOrExc = CustomScout_IsSpeciesFinalOrException(entry->species);

    // When Option bit 38 is OFF, always restrict to final-stage + allowlisted exceptions.
    if (!allowPreEvo || evoFilter == CUSTOM_MGBA_SCOUT_EVO_FINAL_OR_EXC)
        return isFinalOrExc;
    if (evoFilter == CUSTOM_MGBA_SCOUT_EVO_PRE_EVO_ONLY)
        return !isFinalOrExc;

    // CUSTOM_MGBA_SCOUT_EVO_ALL with Option bit 38 ON accepts all scoutable entries.
    return TRUE;
}

/*
 * Reports whether `catalogIndex` passes the active Direct Scout evolution-stage,
 * rank, and ownership filters using a pre-scanned ownership bitset.
 *
 * Params:
 *   catalogIndex - Index into the static ROM Scout catalog.
 *   rankFilter   - 0 for ALL, or 1..9 mapping to CUSTOM_SPECIES_MACRO_F..EX.
 *   ownedFilter  - enum CustomMgbaScoutOwnedFilter (0=ALL, 1=UNOWNED, 2=OWNED).
 *   evoFilter    - enum CustomMgbaScoutEvoFilter (0=FINAL+EXC, 1=ALL, 2=PRE_EVO_ONLY).
 *   ownedBitset  - Pre-scanned ownership bitset when ownedFilter != 0 (may be NULL if 0).
 * Returns:
 *   TRUE when included by all active filters; FALSE otherwise.
 */
static bool32 MatchesDirectFilters(u16 catalogIndex, u8 rankFilter, u8 ownedFilter, u8 evoFilter, const u8 *ownedBitset)
{
    const struct CustomScoutEntry *entry;
    bool32 isOwned = FALSE;

    // Evaluate evolution and rank filters first so excluded entries skip ownership bit lookup.
    if (!MatchesDirectEvoFilter(catalogIndex, evoFilter))
        return FALSE;
    if (!MatchesDirectRankFilter(catalogIndex, rankFilter))
        return FALSE;

    if (ownedFilter == CUSTOM_MGBA_SCOUT_OWNED_ALL)
        return TRUE;

    entry = CustomScout_GetCatalogEntry(catalogIndex);
    if (entry == NULL || entry->species == SPECIES_NONE || (u32)entry->species >= NUM_SPECIES)
        return FALSE;

    if (ownedBitset != NULL)
        isOwned = ((ownedBitset[(u32)entry->species >> 3] & (u8)(1u << ((u32)entry->species & 7u))) != 0u) ? TRUE : FALSE;

    if (ownedFilter == CUSTOM_MGBA_SCOUT_OWNED_UNOWNED)
        return !isOwned;
    if (ownedFilter == CUSTOM_MGBA_SCOUT_OWNED_ONLY)
        return isOwned;

    return TRUE;
}

/*
 * Counts how many catalog entries pass `rankFilter`, `ownedFilter`, and
 * `evoFilter` with zero permanent EWRAM overhead (single storage scan when
 * ownership filter is ON).
 *
 * Params:
 *   rankFilter  - 0 for ALL, or 1..9 mapping to CUSTOM_SPECIES_MACRO_F..EX.
 *   ownedFilter - enum CustomMgbaScoutOwnedFilter (0=ALL, 1=UNOWNED, 2=OWNED).
 *   evoFilter   - enum CustomMgbaScoutEvoFilter (0=FINAL+EXC, 1=ALL, 2=PRE_EVO_ONLY).
 * Returns:
 *   Total matching catalog entries.
 */
static u16 CountDirectFilteredEntries(u8 rankFilter, u8 ownedFilter, u8 evoFilter)
{
    u16 total = CustomScout_GetCatalogCount();
    u16 matched = 0;
    u16 i;
    u8 ownedBitset[CUSTOM_SCOUT_OWNED_BITSET_BYTES];
    const u8 *bitsetPtr = NULL;

    // O(1) fast path applies only when all three filters accept the full catalog.
    if (rankFilter == 0u
     && ownedFilter == CUSTOM_MGBA_SCOUT_OWNED_ALL
     && evoFilter == CUSTOM_MGBA_SCOUT_EVO_ALL
     && CustomScout_IsIncludePreEvoEnabled())
        return total;

    if (ownedFilter != CUSTOM_MGBA_SCOUT_OWNED_ALL)
    {
        CustomScout_FillOwnedSpeciesBitset(ownedBitset, sizeof(ownedBitset));
        bitsetPtr = ownedBitset;
    }

    for (i = 0; i < total; i++)
    {
        if (MatchesDirectFilters(i, rankFilter, ownedFilter, evoFilter, bitsetPtr))
            matched++;
    }
    return matched;
}

/*
 * Resolves the `filteredOrdinal`-th catalog index in the ROM precomputed sort
 * permutation after applying `rankFilter`, `ownedFilter`, and `evoFilter` (0 B EWRAM).
 *
 * Params:
 *   sortMode        - enum CustomMgbaScoutDirectSort [0..5].
 *   rankFilter      - 0 for ALL, or 1..9 mapping to CUSTOM_SPECIES_MACRO_F..EX.
 *   ownedFilter     - enum CustomMgbaScoutOwnedFilter (0=ALL, 1=UNOWNED, 2=OWNED).
 *   evoFilter       - enum CustomMgbaScoutEvoFilter (0=FINAL+EXC, 1=ALL, 2=PRE_EVO_ONLY).
 *   filteredOrdinal - Zero-based position inside the filtered view.
 * Returns:
 *   Catalog index in [0..count-1], or 0xFFFFu if empty or out of range.
 */
static u16 GetFilteredDirectCatalogIndexAt(u8 sortMode, u8 rankFilter, u8 ownedFilter, u8 evoFilter, u16 filteredOrdinal)
{
    const u16 *sortOrder = CustomScout_GetDirectSortOrder(sortMode);
    u16 total = CustomScout_GetCatalogCount();
    u16 matched = 0;
    u16 i;
    u8 ownedBitset[CUSTOM_SCOUT_OWNED_BITSET_BYTES];
    const u8 *bitsetPtr = NULL;

    // Guard missing ROM sort pointer or out-of-range ordinal.
    if (sortOrder == NULL || filteredOrdinal >= total)
        return 0xFFFFu;

    // O(1) lookup applies only when all three filters accept the full catalog.
    if (rankFilter == 0u
     && ownedFilter == CUSTOM_MGBA_SCOUT_OWNED_ALL
     && evoFilter == CUSTOM_MGBA_SCOUT_EVO_ALL
     && CustomScout_IsIncludePreEvoEnabled())
        return sortOrder[filteredOrdinal];

    if (ownedFilter != CUSTOM_MGBA_SCOUT_OWNED_ALL)
    {
        CustomScout_FillOwnedSpeciesBitset(ownedBitset, sizeof(ownedBitset));
        bitsetPtr = ownedBitset;
    }

    for (i = 0; i < total; i++)
    {
        u16 catIdx = sortOrder[i];
        if (!MatchesDirectFilters(catIdx, rankFilter, ownedFilter, evoFilter, bitsetPtr))
            continue;
        if (matched == filteredOrdinal)
            return catIdx;
        matched++;
    }

    return 0xFFFFu;
}

static void NormalizeDirectScroll(void)
{
    u16 vis = CUSTOM_MGBA_SCOUT_DIRECT_VISIBLE;

    if (sDirectSortedCount == 0)
    {
        sScoutUi.directCursor = 0;
        sScoutUi.directScroll = 0;
        return;
    }

    if (sScoutUi.directCursor >= sDirectSortedCount)
        sScoutUi.directCursor = (u16)(sDirectSortedCount - 1u);

    if (sScoutUi.directCursor < sScoutUi.directScroll)
        sScoutUi.directScroll = sScoutUi.directCursor;
    else if (sScoutUi.directCursor >= sScoutUi.directScroll + vis)
        sScoutUi.directScroll = (u16)(sScoutUi.directCursor - vis + 1u);

    if (sDirectSortedCount <= vis)
        sScoutUi.directScroll = 0;
    else if (sScoutUi.directScroll > (u16)(sDirectSortedCount - vis))
        sScoutUi.directScroll = (u16)(sDirectSortedCount - vis);
}

static void RefreshDirectFilteredList(bool32 resetCursor)
{
    sDirectSortedCount = CountDirectFilteredEntries(sScoutUi.directRankFilter, GetDirectOwnedFilter(), GetDirectEvoFilter());
    if (resetCursor)
    {
        sScoutUi.directCursor = 0u;
        sScoutUi.directScroll = 0u;
    }
    NormalizeDirectScroll();
}

static u16 GetFocusedDirectCatalogIndex(void)
{
    if (sDirectSortedCount == 0 || sScoutUi.directCursor >= sDirectSortedCount)
        return 0xFFFFu;

    return GetFilteredDirectCatalogIndexAt(
        sScoutUi.directSortMode,
        sScoutUi.directRankFilter,
        GetDirectOwnedFilter(),
        GetDirectEvoFilter(),
        sScoutUi.directCursor);
}

static const char *GetTierLockMessage(u8 requiredTier)
{
    const struct CustomScoutTierDef *def = CustomScout_GetTierDef(requiredTier);

    if (def != NULL && def->unlockHintUtf8 != NULL)
        return def->unlockHintUtf8;

    return "未解放のティアです";
}

static const char *DescribeScoutError(enum CustomScoutResult err, u8 requiredTier)
{
    switch (err)
    {
    case CUSTOM_SCOUT_ERR_TIER_LOCKED:
        return GetTierLockMessage(requiredTier);
    case CUSTOM_SCOUT_ERR_INSUFFICIENT_MONEY:
        return "お金が足りません";
    case CUSTOM_SCOUT_ERR_STORAGE_FULL:
        return "手持ちとPCが満杯のため受け取れません";
    case CUSTOM_SCOUT_ERR_ALREADY_CLAIMED:
        return "すでに受け取り済みです";
    default:
        return "スカウトを実行できませんでした";
    }
}

/*
 * Resolves the default display ability for a Direct Scout catalog entry,
 * honoring Balance Mode ability overrides when ON and exact vanilla abilities
 * when OFF.
 *
 * Params:
 *   entry - Catalog entry descriptor (returns 0 if NULL or species out of range).
 * Returns:
 *   Effective ability ID for entry->abilitySlot, falling back to slot 0 if empty.
 */
static u16 ResolveEntryDefaultAbility(const struct CustomScoutEntry *entry)
{
    enum Ability ability;

    // Guard NULL entries and sentinel/out-of-range species IDs.
    if (entry == NULL || entry->species == SPECIES_NONE || entry->species >= NUM_SPECIES)
        return 0;

    // Prefer the entry's configured ability slot through the balance-aware getter.
    if (entry->abilitySlot < NUM_ABILITY_SLOTS)
    {
        ability = GetSpeciesAbility(entry->species, entry->abilitySlot);
        if (ability != ABILITY_NONE)
            return (u16)ability;
    }

    // Fall back to slot 0 when the requested ability slot is empty or invalid.
    return (u16)GetSpeciesAbility(entry->species, 0);
}

/*
 * Computes the per-category active Balance modification bitmask
 * (CUSTOM_POKEDEX_MOD_*) for `species` under the currently active toggles.
 *
 * Params:
 *   species - Species ID to inspect.
 * Returns:
 *   Bitmask of CUSTOM_POKEDEX_MOD_* flags, or 0 for invalid species or when no
 *   active balance layer modifies `species`.
 */
static u8 ComputeScoutSpeciesModMask(enum Species species)
{
    u8 mask = 0u;
    u32 i;

    // Guard sentinel or out-of-range species IDs.
    if (species == SPECIES_NONE || (u32)species >= NUM_SPECIES)
        return 0u;

#if CUSTOM_BALANCE
    // Compare active base stats and types against vanilla gSpeciesInfo when enabled.
    if (CustomBalance_IsStatsTypesActive())
    {
        if (GetSpeciesBaseHP(species) != gSpeciesInfo[species].baseHP
         || GetSpeciesBaseAttack(species) != gSpeciesInfo[species].baseAttack
         || GetSpeciesBaseDefense(species) != gSpeciesInfo[species].baseDefense
         || GetSpeciesBaseSpAttack(species) != gSpeciesInfo[species].baseSpAttack
         || GetSpeciesBaseSpDefense(species) != gSpeciesInfo[species].baseSpDefense
         || GetSpeciesBaseSpeed(species) != gSpeciesInfo[species].baseSpeed)
            mask |= CUSTOM_POKEDEX_MOD_STATS;

        if (GetSpeciesType(species, 0) != gSpeciesInfo[species].types[0]
         || GetSpeciesType(species, 1) != gSpeciesInfo[species].types[1])
            mask |= CUSTOM_POKEDEX_MOD_TYPES;
    }

    // Compare ability slots and form-change tables when Balance Abilities is enabled.
    if (CustomBalance_IsAbilitiesActive())
    {
        for (i = 0; i < NUM_ABILITY_SLOTS; i++)
        {
            if (GetSpeciesAbility(species, (u8)i) != gSpeciesInfo[species].abilities[i])
            {
                mask |= CUSTOM_POKEDEX_MOD_ABILITIES;
                break;
            }
        }
        if (CustomBalance_GetSpeciesFormChanges(species, gSpeciesInfo[species].formChangeTable)
         != gSpeciesInfo[species].formChangeTable)
            mask |= CUSTOM_POKEDEX_MOD_FORM_CHANGE;
    }

    // Report own or pre-evolution inherited bonus moves when Bonus Moves is enabled.
    if (CustomBalance_IsBonusMovesActive() && CustomBalance_SpeciesHasEffectiveBonusMovesFast(species))
        mask |= CUSTOM_POKEDEX_MOD_BONUS_MOVES;
#else
    (void)i;
#endif

    // Non-zero only when at least one active balance layer alters this species.
    return mask;
}

/*
 * Reports whether a vanilla ability has a modified runtime battle specification
 * under active Balance Abilities or Champions Mode toggles (matching HPTK).
 * Newly added custom abilities (ABILITY_CUSTOM_*) are excluded.
 *
 * Params:
 *   species - Owning species (used for species-scoped Zen Mode).
 *   ability - Ability enum to check.
 * Returns:
 *   TRUE when a vanilla ability spec override is active; FALSE otherwise.
 */
static bool32 IsScoutAbilitySpecModified(enum Species species, enum Ability ability)
{
    // Empty ability slots have no specification.
    if (ability == ABILITY_NONE)
        return FALSE;

    // Newly added custom abilities have no vanilla baseline to differ from.
#ifdef ABILITY_CUSTOM_FIRST
    if (ability >= ABILITY_CUSTOM_FIRST)
        return FALSE;
#endif

#if CUSTOM_BALANCE
    if (CustomBalance_IsAbilitiesActive())
    {
        if (ability == ABILITY_FORECAST || ability == ABILITY_VICTORY_STAR)
            return TRUE;
#if P_FAMILY_DARUMAKA
        if (ability == ABILITY_ZEN_MODE
         && (species == SPECIES_DARMANITAN_STANDARD || species == SPECIES_DARMANITAN_ZEN))
            return TRUE;
#endif
    }

    if (CustomBalance_IsChampionsModeActive())
    {
        switch (ability)
        {
        case ABILITY_RUN_AWAY:
        case ABILITY_SHEER_FORCE:
        case ABILITY_TOXIC_BOOST:
        case ABILITY_WIMP_OUT:
        case ABILITY_EMERGENCY_EXIT:
        case ABILITY_UNSEEN_FIST:
        case ABILITY_PIERCING_DRILL:
            return TRUE;
        default:
            break;
        }
    }
#else
    (void)species;
#endif

    // Unmodified vanilla ability under current toggles.
    return FALSE;
}

/*
 * Resolves a species' passive ability ID and unlock status strictly while the
 * Passive Ability option (SaveBlock3 bit 29) is enabled.
 *
 * Params:
 *   species     - Species to query.
 *   outUnlocked - Optional pointer receiving TRUE when unlocked (via EXP or All-Unlocked).
 * Returns:
 *   Passive ability ID when Passive mode is ON and species is valid; 0 otherwise.
 */
static u16 ResolveScoutSpeciesPassive(enum Species species, bool32 *outUnlocked)
{
    if (outUnlocked != NULL)
        *outUnlocked = FALSE;

    // Guard invalid species IDs.
    if (species == SPECIES_NONE || (u32)species >= NUM_SPECIES)
        return 0u;

#if CUSTOM_PASSIVE_ABILITY
    // Expose passive metadata strictly while the Passive Ability toggle is ON.
    if (CustomPassive_IsEnabled())
    {
        enum Ability passive = CustomPassive_GetSpeciesPassive(species);
        if (passive != ABILITY_NONE)
        {
            if (outUnlocked != NULL)
                *outUnlocked = CustomPassive_IsSpeciesUnlocked(species);
            return (u16)passive;
        }
    }
#endif

    // Return 0 when Passive mode is OFF or species has no passive.
    return 0u;
}

/*
 * Populates the HPTA focused-species detail slice (0x1C0..0x1CE) with active vs
 * vanilla base stats, Tera type, ability spec-modification flags, and passive
 * unlock breakdown for the currently highlighted Gacha card or Direct row.
 *
 * Params:
 *   outPkt           - Destination 464-byte HPTA packet (must be non-NULL).
 *   species          - Focused species ID (no-op if invalid).
 *   displayedAbility - Normal/hidden ability shown in the inspector for this entry.
 *   teraType         - Tera type shown in the inspector (0 when unset).
 */
static void FillFocusedSpeciesDetails(
    struct CustomMgbaScoutPacket *outPkt,
    enum Species species,
    enum Ability displayedAbility,
    u8 teraType)
{
    u16 passiveAb = 0u;
    bool32 passiveUnlocked = FALSE;
    u8 specModMask = 0u;
    u8 pasFlags = 0u;

    // Guard NULL packet or invalid species.
    if (outPkt == NULL || species == SPECIES_NONE || (u32)species >= NUM_SPECIES)
        return;

    // Record active (Balance-aware) and vanilla base stats in [HP, Atk, Def, SpA, SpD, Spe] order.
    outPkt->focusedEffStats[0] = (u8)GetSpeciesBaseHP(species);
    outPkt->focusedEffStats[1] = (u8)GetSpeciesBaseAttack(species);
    outPkt->focusedEffStats[2] = (u8)GetSpeciesBaseDefense(species);
    outPkt->focusedEffStats[3] = (u8)GetSpeciesBaseSpAttack(species);
    outPkt->focusedEffStats[4] = (u8)GetSpeciesBaseSpDefense(species);
    outPkt->focusedEffStats[5] = (u8)GetSpeciesBaseSpeed(species);

    outPkt->focusedVanillaStats[0] = gSpeciesInfo[species].baseHP;
    outPkt->focusedVanillaStats[1] = gSpeciesInfo[species].baseAttack;
    outPkt->focusedVanillaStats[2] = gSpeciesInfo[species].baseDefense;
    outPkt->focusedVanillaStats[3] = gSpeciesInfo[species].baseSpAttack;
    outPkt->focusedVanillaStats[4] = gSpeciesInfo[species].baseSpDefense;
    outPkt->focusedVanillaStats[5] = gSpeciesInfo[species].baseSpeed;
    outPkt->focusedTeraType = teraType;

    // Flag vanilla-ability spec changes for the displayed normal ability and active passive.
    if (IsScoutAbilitySpecModified(species, displayedAbility))
        specModMask |= CUSTOM_POKEDEX_ABSPEC_SLOT0;

    passiveAb = ResolveScoutSpeciesPassive(species, &passiveUnlocked);
    if (passiveAb != 0u)
    {
        if (IsScoutAbilitySpecModified(species, (enum Ability)passiveAb))
            specModMask |= CUSTOM_POKEDEX_ABSPEC_PASSIVE;
        if (passiveUnlocked)
            pasFlags |= CUSTOM_MGBA_PASSIVE_FLAG_UNLOCKED;
#if CUSTOM_PASSIVE_ABILITY
        if (CustomPassive_IsAllUnlockedMode())
            pasFlags |= CUSTOM_MGBA_PASSIVE_FLAG_ALL_UNLOCKED;
#endif
    }

    outPkt->focusedAbilitySpecModMask = specModMask;
    outPkt->focusedPassiveFlags = pasFlags;
}

/*
 * Opens the embedded read-only HPTK HD Pokedex pre-selected to `focusSpecies`
 * while preserving the active Scout session, cursor, sort, and filter state.
 *
 * Params:
 *   focusSpecies - Species to pre-select (SPECIES_NONE selects entry 0).
 *   rawVkeys     - Current raw virtual key bitmask for edge debounce.
 * Returns:
 *   TRUE (caller remains open in Scout UI, with viewingPokedex set on success).
 */
static bool32 TryOpenScoutPokedex(enum Species focusSpecies, u16 rawVkeys)
{
#if CUSTOM_POKEDEX_HD_UI
    if (CustomPokedexUi_OpenEmbedded(CUSTOM_POKEDEX_MODE_FULL, focusSpecies, FALSE, FALSE, rawVkeys))
    {
        sScoutUi.viewingPokedex = TRUE;
        PlaySE(SE_SELECT);
        return TRUE;
    }
    PlaySE(SE_BOO);
#else
    (void)focusSpecies;
    (void)rawVkeys;
#endif
    return TRUE;
}

static void FillCardFromSession(struct CustomMgbaScoutCard *outCard, u8 idx)
{
    const struct CustomScoutSession *session = CustomScout_GetSession();
    struct Pokemon mon;
    enum Species species;
    const struct CustomScoutEntry *entry;

    memset(outCard, 0, sizeof(*outCard));
    if (session == NULL || !session->active || idx >= CUSTOM_SCOUT_GACHA_CANDIDATE_COUNT)
        return;

    mon = session->candidates[idx];
    species = GetMonData(&mon, MON_DATA_SPECIES);
    if (species == SPECIES_NONE || species >= NUM_SPECIES)
        return;

    entry = CustomScout_GetCatalogEntry(session->catalogIndices[idx]);
    outCard->species = (u16)species;
    outCard->ability = (u16)GetMonAbility(&mon);
    outCard->ownedCount = 0u;
    outCard->move0 = (u16)GetMonData(&mon, MON_DATA_MOVE1);
    outCard->level = (u8)GetMonData(&mon, MON_DATA_LEVEL);
    outCard->rarity = session->rarities[idx];
    outCard->type1 = GetSpeciesType(species, 0);
    outCard->type2 = GetSpeciesType(species, 1);
    outCard->teraType = (u8)GetMonData(&mon, MON_DATA_TERA_TYPE);
    outCard->nature = (u8)GetMonData(&mon, MON_DATA_HIDDEN_NATURE);
    outCard->isShiny = GetMonData(&mon, MON_DATA_IS_SHINY) ? 1u : 0u;
    outCard->flags = 0;
    if (session->claimed && session->claimedIndex == idx)
        outCard->flags |= (1u << 0);
    if (entry != NULL && entry->ivSpeedZero)
        outCard->flags |= (1u << 1);
}

static void FillDirectRow(struct CustomMgbaScoutCatalogRow *outRow, u16 catalogIndex)
{
    const struct CustomScoutEntry *entry = CustomScout_GetCatalogEntry(catalogIndex);

    memset(outRow, 0, sizeof(*outRow));
    if (entry == NULL)
        return;

    outRow->price = CustomScout_GetDirectCost(catalogIndex);
    outRow->species = (u16)entry->species;
    outRow->ability = ResolveEntryDefaultAbility(entry);
    outRow->catalogIndex = catalogIndex;
    outRow->rarityAndTier = CUSTOM_MGBA_SCOUT_ROW_PACK_RARITY_TIER(entry->rarity, entry->requiredTier);
    outRow->ownedCount = 0u;
    outRow->type1 = GetSpeciesType(entry->species, 0);
    outRow->type2 = GetSpeciesType(entry->species, 1);
    outRow->unlocked = CustomScout_IsEntryUnlocked(catalogIndex) ? 1u : 0u;
    outRow->nature = entry->nature;
}

/* =========================================================================
 * Public initialization, packet serialization, and state machine
 * ========================================================================= */

void CustomScoutUi_Init(void)
{
    u8 unlockedTier;

    if (!CustomSave_IsValid())
        CustomSave_InitDefaults();

    memset(&sScoutUi, 0, sizeof(sScoutUi));
    unlockedTier = CustomScout_GetUnlockedTier();
    sScoutUi.active = TRUE;
    sScoutUi.mode = CUSTOM_MGBA_SCOUT_MODE_GACHA;
    sScoutUi.phase = CUSTOM_MGBA_SCOUT_PHASE_SETUP;
    sScoutUi.selectedTier = unlockedTier;
    sScoutUi.gachaCursor = 0;
    sScoutUi.confirmCursor = 0;
    sScoutUi.directSortMode = CUSTOM_MGBA_SCOUT_SORT_TIER;
    sScoutUi.resultBoxId = 0xFFu;
    sScoutUi.resultBoxPos = 0xFFu;

    // Resume an in-progress unclaimed Gacha session if one is still active in EWRAM.
    if (CustomScout_GetSession()->active && !CustomScout_GetSession()->claimed)
    {
        sScoutUi.phase = CUSTOM_MGBA_SCOUT_PHASE_PICK9;
        sScoutUi.selectedTier = CustomScout_GetSession()->tier;
        sScoutUi.gachaCursor = CustomScout_GetSession()->cursor;
    }

    RefreshDirectFilteredList(TRUE);
    SetStatus(CUSTOM_SCOUT_OK, "ティアを選んで9候補を抽選できます");
}

void CustomScoutUi_BuildPacket(struct CustomMgbaScoutPacket *outPkt)
{
    const struct CustomScoutTierDef *tierDef;
    const u8 *weights;
    u32 i;
    u8 masterMask = 0;
    u8 visCount = 0;

    if (outPkt == NULL)
        return;

    memset(outPkt, 0, sizeof(*outPkt));
    outPkt->magic = CUSTOM_MGBA_EXT_SCOUT_MAGIC;
    outPkt->version = CUSTOM_MGBA_EXT_ABI_VERSION;
    outPkt->screenId = CUSTOM_MGBA_CMD_SCOUT_V1;

    outPkt->playerMoney = CustomEconomy_GetMoney();
    outPkt->playerBp = CustomEconomy_GetBp();
    outPkt->freeSlots = CustomScout_CountAvailableStorageSlots();
    outPkt->directTotal = sDirectSortedCount;
    outPkt->directCursor = sScoutUi.directCursor;
    outPkt->directScroll = sScoutUi.directScroll;
    outPkt->resultSpecies = sScoutUi.resultSpecies;

    outPkt->mode = sScoutUi.mode;
    outPkt->phase = sScoutUi.phase;
    outPkt->unlockedTier = CustomScout_GetUnlockedTier();
    outPkt->selectedTier = sScoutUi.selectedTier;

    for (i = 0; i < CUSTOM_SCOUT_TIER_COUNT; i++)
    {
        if (CustomScout_HasMasterBonusForTier((u8)i))
            masterMask |= (u8)(1u << i);
    }
    outPkt->masterBonusMask = masterMask;
    outPkt->freeFlags = (u8)(CustomEconomy_GetEffectiveFreeMask()
        | (CustomScout_IsIncludePreEvoEnabled() ? CUSTOM_MGBA_SCOUT_FREE_FLAG_PRE_EVO_POOL : 0u));
    outPkt->sandboxUnlocked = CustomEconomy_IsSandboxAllFree() ? 1u : 0u;
    outPkt->gachaCursor = sScoutUi.gachaCursor;
    outPkt->confirmCursor = sScoutUi.confirmCursor;
    outPkt->directSortMode = sScoutUi.directSortMode;
    outPkt->directRankFilter = sScoutUi.directRankFilter;
    outPkt->directFilterPacked = CUSTOM_MGBA_SCOUT_PACK_DIRECT_FILTER(
        GetDirectOwnedFilter(),
        IsDirectFilterModalOpen(),
        GetDirectFilterModalCursor(),
        GetDirectEvoFilter());
#if CUSTOM_BALANCE
    outPkt->balanceModeMask = CustomBalance_GetActiveModeMask();
#endif
    outPkt->resultRarity = sScoutUi.resultRarity;
    outPkt->resultDest = sScoutUi.resultDest;
    outPkt->resultBoxId = sScoutUi.resultBoxId;
    outPkt->resultBoxPos = sScoutUi.resultBoxPos;
    outPkt->statusCode = sScoutUi.statusCode;

    if (sScoutUi.mode == CUSTOM_MGBA_SCOUT_MODE_GACHA)
    {
        outPkt->activeCost = CustomScout_GetGachaCost(sScoutUi.selectedTier);
        outPkt->baseCost = CustomScout_GetGachaBaseCost(sScoutUi.selectedTier);
    }
    else
    {
        u16 catIdx = GetFocusedDirectCatalogIndex();
        outPkt->activeCost = CustomScout_GetDirectCost(catIdx);
        outPkt->baseCost = CustomScout_GetDirectBaseCost(catIdx);
    }

    tierDef = CustomScout_GetTierDef(sScoutUi.selectedTier);
    if (tierDef != NULL)
    {
        weights = CustomScout_HasMasterBonusForTier(sScoutUi.selectedTier)
            ? tierDef->masterWeights
            : tierDef->weights;
        for (i = 0; i < CUSTOM_SCOUT_RARITY_COUNT; i++)
            outPkt->activeWeights[i] = weights[i];
    }

    if (CustomScout_GetSession()->active)
    {
        for (i = 0; i < CUSTOM_MGBA_SCOUT_CANDIDATE_COUNT; i++)
        {
            bool32 pasUnlocked = FALSE;
            enum Species sp;

            FillCardFromSession(&outPkt->candidates[i], (u8)i);
            sp = (enum Species)outPkt->candidates[i].species;
            outPkt->candidateModMasks[i] = ComputeScoutSpeciesModMask(sp);
            outPkt->candidatePassiveAbilities[i] = ResolveScoutSpeciesPassive(sp, &pasUnlocked);
            if (pasUnlocked)
                outPkt->candidatePassiveUnlockedMask |= (u16)(1u << i);
        }
    }

    {
        const u16 *sortOrder = CustomScout_GetDirectSortOrder(sScoutUi.directSortMode);
        u16 catalogCount = CustomScout_GetCatalogCount();
        u8 ownedFilter = GetDirectOwnedFilter();
        u8 evoFilter = GetDirectEvoFilter();
        u8 ownedBitset[CUSTOM_SCOUT_OWNED_BITSET_BYTES];
        const u8 *bitsetPtr = NULL;
        u16 matched = 0;

        if (ownedFilter != CUSTOM_MGBA_SCOUT_OWNED_ALL)
        {
            CustomScout_FillOwnedSpeciesBitset(ownedBitset, sizeof(ownedBitset));
            bitsetPtr = ownedBitset;
        }

        // Fill up to 8 visible Direct Scout rows in one forward pass over ROM sort order.
        if (sortOrder != NULL)
        {
            for (i = 0; i < catalogCount && visCount < CUSTOM_MGBA_SCOUT_DIRECT_VISIBLE; i++)
            {
                u16 catIdx = sortOrder[i];
                if (!MatchesDirectFilters(catIdx, sScoutUi.directRankFilter, ownedFilter, evoFilter, bitsetPtr))
                    continue;
                if (matched >= sScoutUi.directScroll)
                {
                    bool32 pasUnlocked = FALSE;
                    enum Species sp;

                    FillDirectRow(&outPkt->directRows[visCount], catIdx);
                    sp = (enum Species)outPkt->directRows[visCount].species;
                    outPkt->directModMasks[visCount] = ComputeScoutSpeciesModMask(sp);
                    outPkt->directPassiveAbilities[visCount] = ResolveScoutSpeciesPassive(sp, &pasUnlocked);
                    if (pasUnlocked)
                        outPkt->directPassiveUnlockedMask |= (u8)(1u << visCount);
                    visCount++;
                }
                matched++;
            }
        }
    }
    outPkt->directVisibleCount = visCount;

    // Populate exact owned species counts for all 9 Gacha cards + visible Direct rows in one storage pass.
    {
        u16 batchSpecies[CUSTOM_MGBA_SCOUT_CANDIDATE_COUNT + CUSTOM_MGBA_SCOUT_DIRECT_VISIBLE];
        u16 batchCounts[CUSTOM_MGBA_SCOUT_CANDIDATE_COUNT + CUSTOM_MGBA_SCOUT_DIRECT_VISIBLE];
        u32 totalBatch = CUSTOM_MGBA_SCOUT_CANDIDATE_COUNT + visCount;

        for (i = 0; i < CUSTOM_MGBA_SCOUT_CANDIDATE_COUNT; i++)
            batchSpecies[i] = outPkt->candidates[i].species;
        for (i = 0; i < visCount; i++)
            batchSpecies[CUSTOM_MGBA_SCOUT_CANDIDATE_COUNT + i] = outPkt->directRows[i].species;

        CustomScout_CountOwnedSpeciesBatch(batchSpecies, batchCounts, totalBatch);

        for (i = 0; i < CUSTOM_MGBA_SCOUT_CANDIDATE_COUNT; i++)
            outPkt->candidates[i].ownedCount = batchCounts[i];
        for (i = 0; i < visCount; i++)
        {
            u16 cnt = batchCounts[CUSTOM_MGBA_SCOUT_CANDIDATE_COUNT + i];
            outPkt->directRows[i].ownedCount = (cnt > 255u) ? 255u : (u8)cnt;
        }
    }

    // Populate focused-species detail slice (base stats delta, Tera, spec mods, passive flags).
    if (sScoutUi.mode == CUSTOM_MGBA_SCOUT_MODE_GACHA)
    {
        if (sScoutUi.phase != CUSTOM_MGBA_SCOUT_PHASE_SETUP
         && CustomScout_GetSession()->active
         && sScoutUi.gachaCursor < CUSTOM_MGBA_SCOUT_CANDIDATE_COUNT)
        {
            const struct CustomMgbaScoutCard *fCard = &outPkt->candidates[sScoutUi.gachaCursor];
            FillFocusedSpeciesDetails(
                outPkt,
                (enum Species)fCard->species,
                (enum Ability)fCard->ability,
                fCard->teraType);
        }
    }
    else
    {
        u16 catIdx = GetFocusedDirectCatalogIndex();
        const struct CustomScoutEntry *entry = CustomScout_GetCatalogEntry(catIdx);
        if (entry != NULL)
        {
            FillFocusedSpeciesDetails(
                outPkt,
                entry->species,
                (enum Ability)ResolveEntryDefaultAbility(entry),
                entry->teraType);
        }
    }

    CopyUtf8(outPkt->statusUtf8, (const char *)sScoutUi.statusUtf8, sizeof(outPkt->statusUtf8));
}

void CustomScoutUi_Publish(void)
{
    struct CustomMgbaScoutPacket pkt;

    CustomScoutUi_BuildPacket(&pkt);
    CustomMgbaExt_PublishScout(&pkt);
}

const struct CustomScoutUiState *CustomScoutUi_GetState(void)
{
    return &sScoutUi;
}

void CustomScoutUi_AckPendingSummary(void)
{
    sScoutUi.pendingSummary = FALSE;
}

bool32 CustomScoutUi_HasPendingAutosave(void)
{
    return sScoutUi.pendingAutosave ? TRUE : FALSE;
}

void CustomScoutUi_ApplyAutosaveResult(bool32 saveOk)
{
    if (!sScoutUi.pendingAutosave)
        return;

    sScoutUi.pendingAutosave = FALSE;
    if (saveOk)
    {
        if (sScoutUi.mode == CUSTOM_MGBA_SCOUT_MODE_DIRECT)
            SetStatus(CUSTOM_SCOUT_OK, (sScoutUi.resultDest == CUSTOM_SCOUT_DEST_PARTY)
                ? "指名スカウト完了！手持ちへ(自動保存済)"
                : "指名スカウト完了！ボックスへ(自動保存済)");
        else
            SetStatus(CUSTOM_SCOUT_OK, (sScoutUi.resultDest == CUSTOM_SCOUT_DEST_PARTY)
                ? "スカウト完了！手持ちへ(自動保存済)"
                : "スカウト完了！ボックスへ(自動保存済)");
    }
    else
    {
        SetStatus(CUSTOM_SCOUT_OK, "スカウト完了(自動保存失敗・手動保存を)");
    }
}

static bool32 HandleGachaSetupInput(u16 newKeys, u16 newlyPressedVkeys, u16 rawVkeys)
{
    // B closes Scout UI cleanly.
    if (newKeys & B_BUTTON)
    {
        sScoutUi.active = FALSE;
        CustomMgbaExt_HideOverlay();
        return FALSE;
    }

    // L/R switches between Gacha and Direct Scout tabs (refreshing owned filter count).
    if (newKeys & (L_BUTTON | R_BUTTON))
    {
        sScoutUi.mode = CUSTOM_MGBA_SCOUT_MODE_DIRECT;
        sScoutUi.phase = CUSTOM_MGBA_SCOUT_PHASE_SETUP;
        SetDirectFilterState(GetDirectOwnedFilter(), FALSE, CUSTOM_MGBA_SCOUT_SF_ROW_SORT, GetDirectEvoFilter());
        RefreshDirectFilteredList(FALSE);
        SetStatus(CUSTOM_SCOUT_OK, "欲しいポケモンを指名してスカウトできます");
        PlaySE(SE_SELECT);
        CustomScoutUi_Publish();
        return TRUE;
    }

    // Unified Option 3 button contract: [START] (or POKEDEX hotkey) opens inline HPTK Pokedex.
    if ((newKeys & START_BUTTON) || (newlyPressedVkeys & CUSTOM_MGBA_VKEY_POKEDEX))
        return TryOpenScoutPokedex(SPECIES_NONE, rawVkeys);

    // Up/Down/Left/Right selects target Gacha tier [0..3] (including locked preview).
    if (newKeys & (DPAD_UP | DPAD_LEFT))
    {
        sScoutUi.selectedTier = (sScoutUi.selectedTier == 0)
            ? (u8)(CUSTOM_SCOUT_TIER_COUNT - 1u)
            : (u8)(sScoutUi.selectedTier - 1u);
        SetStatus(CUSTOM_SCOUT_OK, NULL);
        PlaySE(SE_SELECT);
        CustomScoutUi_Publish();
        return TRUE;
    }
    if (newKeys & (DPAD_DOWN | DPAD_RIGHT))
    {
        sScoutUi.selectedTier = (u8)((sScoutUi.selectedTier + 1u) % CUSTOM_SCOUT_TIER_COUNT);
        SetStatus(CUSTOM_SCOUT_OK, NULL);
        PlaySE(SE_SELECT);
        CustomScoutUi_Publish();
        return TRUE;
    }

    // A rolls 9 unique candidates for selectedTier (START is reserved for HPTK Pokedex).
    if (newKeys & A_BUTTON)
    {
        enum CustomScoutResult res = CustomScout_StartGacha(sScoutUi.selectedTier);
        if (res == CUSTOM_SCOUT_OK)
        {
            sScoutUi.phase = CUSTOM_MGBA_SCOUT_PHASE_PICK9;
            sScoutUi.gachaCursor = 0;
            CustomScout_SetSessionCursor(0);
            SetStatus(CUSTOM_SCOUT_OK, "9候補を抽選しました！ 1匹選んでください");
            PlaySE(SE_SELECT);
        }
        else
        {
            SetStatus(res, DescribeScoutError(res, sScoutUi.selectedTier));
            PlaySE(SE_BOO);
        }
        CustomScoutUi_Publish();
        return TRUE;
    }

    return TRUE;
}

static bool32 HandleGachaPick9Input(u16 newKeys, u16 newlyPressedVkeys, u16 rawVkeys)
{
    u8 row = (u8)(sScoutUi.gachaCursor / 3u);
    u8 col = (u8)(sScoutUi.gachaCursor % 3u);

    // B opens uncollected leave confirmation dialog defaulting safely to NO (0).
    if (newKeys & B_BUTTON)
    {
        sScoutUi.phase = CUSTOM_MGBA_SCOUT_PHASE_EXIT_CONFIRM;
        sScoutUi.confirmCursor = 0;
        SetStatus(CUSTOM_SCOUT_OK, "未受け取りのまま終了しますか？（返金なし）");
        PlaySE(SE_SELECT);
        CustomScoutUi_Publish();
        return TRUE;
    }

    // Unified Option 3 button contract: [START] (or POKEDEX hotkey) opens inline HPTK on focused candidate.
    if ((newKeys & START_BUTTON) || (newlyPressedVkeys & CUSTOM_MGBA_VKEY_POKEDEX))
    {
        const struct CustomScoutSession *session = CustomScout_GetSession();
        enum Species focusSp = SPECIES_NONE;

        if (session != NULL && session->active && sScoutUi.gachaCursor < CUSTOM_SCOUT_GACHA_CANDIDATE_COUNT)
        {
            struct Pokemon copy = session->candidates[sScoutUi.gachaCursor];
            focusSp = (enum Species)GetMonData(&copy, MON_DATA_SPECIES);
        }
        CustomScout_SetSessionCursor(sScoutUi.gachaCursor);
        return TryOpenScoutPokedex(focusSp, rawVkeys);
    }
    // Option 3: [X] (or legacy SELECT) opens Pokemon Summary Screen for the 9 EWRAM candidates.
    if ((newlyPressedVkeys & CUSTOM_MGBA_VKEY_X) || (newKeys & SELECT_BUTTON))
    {
        CustomScout_SetSessionCursor(sScoutUi.gachaCursor);
        sScoutUi.pendingSummary = TRUE;
        PlaySE(SE_SELECT);
        return TRUE;
    }

    // 3x3 D-Pad cursor navigation with wrap-around.
    if (newKeys & DPAD_LEFT)
    {
        col = (col == 0) ? 2u : (u8)(col - 1u);
        sScoutUi.gachaCursor = (u8)(row * 3u + col);
        CustomScout_SetSessionCursor(sScoutUi.gachaCursor);
        SetStatus(CUSTOM_SCOUT_OK, NULL);
        PlaySE(SE_SELECT);
        CustomScoutUi_Publish();
        return TRUE;
    }
    if (newKeys & DPAD_RIGHT)
    {
        col = (u8)((col + 1u) % 3u);
        sScoutUi.gachaCursor = (u8)(row * 3u + col);
        CustomScout_SetSessionCursor(sScoutUi.gachaCursor);
        SetStatus(CUSTOM_SCOUT_OK, NULL);
        PlaySE(SE_SELECT);
        CustomScoutUi_Publish();
        return TRUE;
    }
    if (newKeys & DPAD_UP)
    {
        row = (row == 0) ? 2u : (u8)(row - 1u);
        sScoutUi.gachaCursor = (u8)(row * 3u + col);
        CustomScout_SetSessionCursor(sScoutUi.gachaCursor);
        SetStatus(CUSTOM_SCOUT_OK, NULL);
        PlaySE(SE_SELECT);
        CustomScoutUi_Publish();
        return TRUE;
    }
    if (newKeys & DPAD_DOWN)
    {
        row = (u8)((row + 1u) % 3u);
        sScoutUi.gachaCursor = (u8)(row * 3u + col);
        CustomScout_SetSessionCursor(sScoutUi.gachaCursor);
        SetStatus(CUSTOM_SCOUT_OK, NULL);
        PlaySE(SE_SELECT);
        CustomScoutUi_Publish();
        return TRUE;
    }

    // A opens claim confirmation dialog for the focused candidate (START opens HPTK Pokedex).
    if (newKeys & A_BUTTON)
    {
        sScoutUi.phase = CUSTOM_MGBA_SCOUT_PHASE_CONFIRM;
        sScoutUi.confirmCursor = 1u;
        SetStatus(CUSTOM_SCOUT_OK, "このポケモンを受け取りますか？");
        PlaySE(SE_SELECT);
        CustomScoutUi_Publish();
        return TRUE;
    }

    return TRUE;
}

/*
 * Handles input inside the Direct Scout [Y] Unified Filter & Sort modal
 * (matching HPTM ergonomics: Sort / Rank / Ownership / Reset).
 *
 * Params:
 *   newKeys           - Newly pressed or repeated GBA keys.
 *   newlyPressedVkeys - Newly pressed virtual keys.
 * Returns:
 *   TRUE (Scout UI stays open while closing/operating the modal).
 */
static bool32 HandleDirectSortFilterModalInput(u16 newKeys, u16 newlyPressedVkeys)
{
    u8 ownedFlt = GetDirectOwnedFilter();
    u8 evoFlt = GetDirectEvoFilter();
    u8 cur = GetDirectFilterModalCursor();

    // [B] or [Y] closes modal while preserving active sort and filters.
    if ((newKeys & B_BUTTON) || (newlyPressedVkeys & CUSTOM_MGBA_VKEY_Y))
    {
        SetDirectFilterState(ownedFlt, FALSE, cur, evoFlt);
        PlaySE(SE_SELECT);
        CustomScoutUi_Publish();
        return TRUE;
    }

    // Up/Down steps between the 5 modal rows with wrap-around.
    if (newKeys & DPAD_UP)
    {
        cur = (cur == 0u) ? (u8)(CUSTOM_MGBA_SCOUT_SF_ROW_COUNT - 1u) : (u8)(cur - 1u);
        SetDirectFilterState(ownedFlt, TRUE, cur, evoFlt);
        PlaySE(SE_SELECT);
        CustomScoutUi_Publish();
        return TRUE;
    }
    if (newKeys & DPAD_DOWN)
    {
        cur = (u8)((cur + 1u) % CUSTOM_MGBA_SCOUT_SF_ROW_COUNT);
        SetDirectFilterState(ownedFlt, TRUE, cur, evoFlt);
        PlaySE(SE_SELECT);
        CustomScoutUi_Publish();
        return TRUE;
    }

    // Left/Right/A modifies the active row live (Reset requires A).
    if (newKeys & (DPAD_LEFT | DPAD_RIGHT | A_BUTTON))
    {
        s32 delta = (newKeys & DPAD_LEFT) ? -1 : 1;

        switch (cur)
        {
        case CUSTOM_MGBA_SCOUT_SF_ROW_SORT:
            sScoutUi.directSortMode = (u8)((sScoutUi.directSortMode + CUSTOM_MGBA_SCOUT_SORT_COUNT + delta) % CUSTOM_MGBA_SCOUT_SORT_COUNT);
            RefreshDirectFilteredList(TRUE);
            SetStatus(CUSTOM_SCOUT_OK, GetSortToast(sScoutUi.directSortMode));
            PlaySE(SE_SELECT);
            CustomScoutUi_Publish();
            return TRUE;

        case CUSTOM_MGBA_SCOUT_SF_ROW_RANK:
            sScoutUi.directRankFilter = (u8)((sScoutUi.directRankFilter + (CUSTOM_SPECIES_MACRO_COUNT + 1u) + delta) % (CUSTOM_SPECIES_MACRO_COUNT + 1u));
            RefreshDirectFilteredList(TRUE);
            SetStatus(CUSTOM_SCOUT_OK, GetRankFilterToast(sScoutUi.directRankFilter));
            PlaySE(SE_SELECT);
            CustomScoutUi_Publish();
            return TRUE;

        case CUSTOM_MGBA_SCOUT_SF_ROW_OWNED:
            ownedFlt = (u8)((ownedFlt + CUSTOM_MGBA_SCOUT_OWNED_COUNT + delta) % CUSTOM_MGBA_SCOUT_OWNED_COUNT);
            SetDirectFilterState(ownedFlt, TRUE, cur, evoFlt);
            RefreshDirectFilteredList(TRUE);
            SetStatus(CUSTOM_SCOUT_OK, GetOwnedFilterToast(ownedFlt));
            PlaySE(SE_SELECT);
            CustomScoutUi_Publish();
            return TRUE;

        case CUSTOM_MGBA_SCOUT_SF_ROW_EVO:
            if (!CustomScout_IsIncludePreEvoEnabled())
            {
                SetStatus(CUSTOM_SCOUT_OK, "未進化解禁オプションOFFのため固定です");
                PlaySE(SE_BOO);
                CustomScoutUi_Publish();
                return TRUE;
            }
            evoFlt = (u8)((evoFlt + CUSTOM_MGBA_SCOUT_EVO_COUNT + delta) % CUSTOM_MGBA_SCOUT_EVO_COUNT);
            SetDirectFilterState(ownedFlt, TRUE, cur, evoFlt);
            RefreshDirectFilteredList(TRUE);
            SetStatus(CUSTOM_SCOUT_OK, GetEvoFilterToast(evoFlt));
            PlaySE(SE_SELECT);
            CustomScoutUi_Publish();
            return TRUE;

        case CUSTOM_MGBA_SCOUT_SF_ROW_RESET:
        default:
            if (newKeys & A_BUTTON)
            {
                sScoutUi.directSortMode = CUSTOM_MGBA_SCOUT_SORT_TIER;
                sScoutUi.directRankFilter = 0u;
                SetDirectFilterState(
                    CUSTOM_MGBA_SCOUT_OWNED_ALL,
                    FALSE,
                    CUSTOM_MGBA_SCOUT_SF_ROW_SORT,
                    CUSTOM_MGBA_SCOUT_EVO_FINAL_OR_EXC);
                RefreshDirectFilteredList(TRUE);
                SetStatus(CUSTOM_SCOUT_OK, "並替・絞込を初期設定に戻しました");
                PlaySE(SE_SELECT);
                CustomScoutUi_Publish();
            }
            return TRUE;
        }
    }

    return TRUE;
}

static bool32 HandleDirectSetupInput(u16 newKeys, u16 newlyPressedVkeys, u16 rawVkeys)
{
    u16 pageStep = CUSTOM_MGBA_SCOUT_DIRECT_VISIBLE;

    // Route inputs into the unified [Y] Filter & Sort modal when open.
    if (IsDirectFilterModalOpen())
        return HandleDirectSortFilterModalInput(newKeys, newlyPressedVkeys);

    // B closes Scout UI cleanly.
    if (newKeys & B_BUTTON)
    {
        sScoutUi.active = FALSE;
        CustomMgbaExt_HideOverlay();
        return FALSE;
    }

    // L/R switches back to Gacha tab.
    if (newKeys & (L_BUTTON | R_BUTTON))
    {
        sScoutUi.mode = CUSTOM_MGBA_SCOUT_MODE_GACHA;
        sScoutUi.phase = CUSTOM_MGBA_SCOUT_PHASE_SETUP;
        SetStatus(CUSTOM_SCOUT_OK, "ティアを選んで9候補を抽選できます");
        PlaySE(SE_SELECT);
        CustomScoutUi_Publish();
        return TRUE;
    }

    // Option 3: [X] or [START]/POKEDEX opens inline HPTK Pokedex on the focused catalog species.
    if ((newlyPressedVkeys & (CUSTOM_MGBA_VKEY_X | CUSTOM_MGBA_VKEY_POKEDEX)) || (newKeys & START_BUTTON))
    {
        u16 catIdx = GetFocusedDirectCatalogIndex();
        const struct CustomScoutEntry *entry = CustomScout_GetCatalogEntry(catIdx);
        enum Species focusSp = (entry != NULL) ? entry->species : SPECIES_NONE;
        return TryOpenScoutPokedex(focusSp, rawVkeys);
    }

    // Option 3: [SELECT] quick-cycles Direct Scout macro rank filter: 0 (ALL) -> 1 (F) .. 9 (EX) -> 0.
    if (newKeys & SELECT_BUTTON)
    {
        sScoutUi.directRankFilter = (u8)((sScoutUi.directRankFilter + 1u) % (CUSTOM_SPECIES_MACRO_COUNT + 1u));
        RefreshDirectFilteredList(TRUE);
        SetStatus(CUSTOM_SCOUT_OK, GetRankFilterToast(sScoutUi.directRankFilter));
        PlaySE(SE_SELECT);
        CustomScoutUi_Publish();
        return TRUE;
    }

    // Option 3: Virtual [Y] opens the unified Filter & Sort modal (Sort / Rank / Ownership / Evo / Reset).
    if (newlyPressedVkeys & CUSTOM_MGBA_VKEY_Y)
    {
        SetDirectFilterState(GetDirectOwnedFilter(), TRUE, CUSTOM_MGBA_SCOUT_SF_ROW_SORT, GetDirectEvoFilter());
        PlaySE(SE_SELECT);
        CustomScoutUi_Publish();
        return TRUE;
    }

    if (sDirectSortedCount == 0)
        return TRUE;

    // Virtual [ZL]/[ZR] jump cursor by 5 pages (40 rows) across the filtered catalog.
    if (newlyPressedVkeys & CUSTOM_MGBA_VKEY_ZL)
    {
        if (sScoutUi.directCursor >= CUSTOM_SCOUT_DIRECT_JUMP_ROWS)
            sScoutUi.directCursor = (u16)(sScoutUi.directCursor - CUSTOM_SCOUT_DIRECT_JUMP_ROWS);
        else
            sScoutUi.directCursor = 0;
        NormalizeDirectScroll();
        SetStatus(CUSTOM_SCOUT_OK, NULL);
        PlaySE(SE_SELECT);
        CustomScoutUi_Publish();
        return TRUE;
    }
    if (newlyPressedVkeys & CUSTOM_MGBA_VKEY_ZR)
    {
        if ((u32)sScoutUi.directCursor + CUSTOM_SCOUT_DIRECT_JUMP_ROWS < sDirectSortedCount)
            sScoutUi.directCursor = (u16)(sScoutUi.directCursor + CUSTOM_SCOUT_DIRECT_JUMP_ROWS);
        else
            sScoutUi.directCursor = (u16)(sDirectSortedCount - 1u);
        NormalizeDirectScroll();
        SetStatus(CUSTOM_SCOUT_OK, NULL);
        PlaySE(SE_SELECT);
        CustomScoutUi_Publish();
        return TRUE;
    }

    // Up/Down steps single row; Left/Right jumps by one 8-row page.
    if (newKeys & DPAD_UP)
    {
        sScoutUi.directCursor = (sScoutUi.directCursor == 0)
            ? (u16)(sDirectSortedCount - 1u)
            : (u16)(sScoutUi.directCursor - 1u);
        NormalizeDirectScroll();
        SetStatus(CUSTOM_SCOUT_OK, NULL);
        PlaySE(SE_SELECT);
        CustomScoutUi_Publish();
        return TRUE;
    }
    if (newKeys & DPAD_DOWN)
    {
        sScoutUi.directCursor = (u16)((sScoutUi.directCursor + 1u) % sDirectSortedCount);
        NormalizeDirectScroll();
        SetStatus(CUSTOM_SCOUT_OK, NULL);
        PlaySE(SE_SELECT);
        CustomScoutUi_Publish();
        return TRUE;
    }
    if (newKeys & DPAD_LEFT)
    {
        if (sScoutUi.directCursor >= pageStep)
            sScoutUi.directCursor = (u16)(sScoutUi.directCursor - pageStep);
        else
            sScoutUi.directCursor = 0;
        NormalizeDirectScroll();
        SetStatus(CUSTOM_SCOUT_OK, NULL);
        PlaySE(SE_SELECT);
        CustomScoutUi_Publish();
        return TRUE;
    }
    if (newKeys & DPAD_RIGHT)
    {
        if (sScoutUi.directCursor + pageStep < sDirectSortedCount)
            sScoutUi.directCursor = (u16)(sScoutUi.directCursor + pageStep);
        else
            sScoutUi.directCursor = (u16)(sDirectSortedCount - 1u);
        NormalizeDirectScroll();
        SetStatus(CUSTOM_SCOUT_OK, NULL);
        PlaySE(SE_SELECT);
        CustomScoutUi_Publish();
        return TRUE;
    }

    // A pre-checks unlock, storage, and Money before opening Direct Confirm modal.
    if (newKeys & A_BUTTON)
    {
        u16 catIdx = GetFocusedDirectCatalogIndex();
        const struct CustomScoutEntry *entry = CustomScout_GetCatalogEntry(catIdx);
        u32 baseCost;

        if (entry == NULL)
            return TRUE;

        if (!CustomScout_IsEntryUnlocked(catIdx))
        {
            SetStatus(CUSTOM_SCOUT_ERR_TIER_LOCKED, GetTierLockMessage(entry->requiredTier));
            PlaySE(SE_BOO);
            CustomScoutUi_Publish();
            return TRUE;
        }
        if (!CustomScout_HasAvailableStorageSlot())
        {
            SetStatus(CUSTOM_SCOUT_ERR_STORAGE_FULL, DescribeScoutError(CUSTOM_SCOUT_ERR_STORAGE_FULL, 0));
            PlaySE(SE_BOO);
            CustomScoutUi_Publish();
            return TRUE;
        }
        baseCost = CustomScout_GetDirectBaseCost(catIdx);
        if (!CustomEconomy_CanAffordMoney(CUSTOM_ECON_CAT_SCOUT, baseCost))
        {
            SetStatus(CUSTOM_SCOUT_ERR_INSUFFICIENT_MONEY, DescribeScoutError(CUSTOM_SCOUT_ERR_INSUFFICIENT_MONEY, 0));
            PlaySE(SE_BOO);
            CustomScoutUi_Publish();
            return TRUE;
        }

        sScoutUi.phase = CUSTOM_MGBA_SCOUT_PHASE_CONFIRM;
        sScoutUi.confirmCursor = 1u;
        SetStatus(CUSTOM_SCOUT_OK, "このポケモンを指名スカウトしますか？");
        PlaySE(SE_SELECT);
        CustomScoutUi_Publish();
        return TRUE;
    }

    return TRUE;
}

static bool32 HandleConfirmInput(u16 newKeys)
{
    // Left/Right toggles YES (1) <-> NO (0).
    if (newKeys & (DPAD_LEFT | DPAD_RIGHT))
    {
        sScoutUi.confirmCursor = (sScoutUi.confirmCursor == 0) ? 1u : 0u;
        PlaySE(SE_SELECT);
        CustomScoutUi_Publish();
        return TRUE;
    }

    // B or confirming NO returns to PICK9 (Gacha) or SETUP (Direct).
    if ((newKeys & B_BUTTON) || ((newKeys & A_BUTTON) && sScoutUi.confirmCursor == 0))
    {
        sScoutUi.phase = (sScoutUi.mode == CUSTOM_MGBA_SCOUT_MODE_GACHA)
            ? CUSTOM_MGBA_SCOUT_PHASE_PICK9
            : CUSTOM_MGBA_SCOUT_PHASE_SETUP;
        SetStatus(CUSTOM_SCOUT_OK, NULL);
        PlaySE(SE_SELECT);
        CustomScoutUi_Publish();
        return TRUE;
    }

    // A on YES executes the claim or Direct Scout purchase.
    if (newKeys & A_BUTTON)
    {
        enum CustomScoutGrantDest dest = CUSTOM_SCOUT_DEST_NONE;
        u8 boxId = 0xFFu;
        u8 boxPos = 0xFFu;
        enum CustomScoutResult res;

        if (sScoutUi.mode == CUSTOM_MGBA_SCOUT_MODE_GACHA)
        {
            const struct CustomScoutSession *session = CustomScout_GetSession();
            u16 species = 0;
            u8 rarity = 0;

            if (session->active && sScoutUi.gachaCursor < CUSTOM_SCOUT_GACHA_CANDIDATE_COUNT)
            {
                struct Pokemon copy = session->candidates[sScoutUi.gachaCursor];
                species = (u16)GetMonData(&copy, MON_DATA_SPECIES);
                rarity = session->rarities[sScoutUi.gachaCursor];
            }

            res = CustomScout_ClaimGachaCandidate(sScoutUi.gachaCursor, &dest, &boxId, &boxPos);
            if (res == CUSTOM_SCOUT_OK)
            {
                sScoutUi.resultSpecies = species;
                sScoutUi.resultRarity = rarity;
                sScoutUi.resultDest = (u8)dest;
                sScoutUi.resultBoxId = boxId;
                sScoutUi.resultBoxPos = boxPos;
                sScoutUi.phase = CUSTOM_MGBA_SCOUT_PHASE_RESULT;
                // Mark shared batched Auto-Save dirty; flush once on Scout exit / Home return
                // instead of pausing Flash write after every individual Gacha claim.
                CustomSave_MarkAutosaveDirty();
                SetStatus(CUSTOM_SCOUT_OK, (dest == CUSTOM_SCOUT_DEST_PARTY)
                    ? "スカウト完了！ 手持ちに加わりました"
                    : "スカウト完了！ PCボックスに送りました");
                PlaySE(SE_SELECT);
            }
            else
            {
                sScoutUi.phase = CUSTOM_MGBA_SCOUT_PHASE_PICK9;
                SetStatus(res, DescribeScoutError(res, sScoutUi.selectedTier));
                PlaySE(SE_BOO);
            }
        }
        else
        {
            u16 catIdx = GetFocusedDirectCatalogIndex();
            const struct CustomScoutEntry *entry = CustomScout_GetCatalogEntry(catIdx);
            u32 paid = 0;

            res = CustomScout_PurchaseDirect(catIdx, &dest, &boxId, &boxPos, &paid);
            if (res == CUSTOM_SCOUT_OK && entry != NULL)
            {
                sScoutUi.resultSpecies = (u16)entry->species;
                sScoutUi.resultRarity = entry->rarity;
                sScoutUi.resultDest = (u8)dest;
                sScoutUi.resultBoxId = boxId;
                sScoutUi.resultBoxPos = boxPos;
                sScoutUi.phase = CUSTOM_MGBA_SCOUT_PHASE_RESULT;
                // Mark shared batched Auto-Save dirty; flush once on Scout exit / Home return.
                CustomSave_MarkAutosaveDirty();
                SetStatus(CUSTOM_SCOUT_OK, (dest == CUSTOM_SCOUT_DEST_PARTY)
                    ? "指名スカウト完了！ 手持ちに加わりました"
                    : "指名スカウト完了！ PCボックスに送りました");
                PlaySE(SE_SELECT);
            }
            else
            {
                sScoutUi.phase = CUSTOM_MGBA_SCOUT_PHASE_SETUP;
                SetStatus(res, DescribeScoutError(res, (entry != NULL) ? entry->requiredTier : 0));
                PlaySE(SE_BOO);
            }
        }
        CustomScoutUi_Publish();
        return TRUE;
    }

    return TRUE;
}

static bool32 HandleExitConfirmInput(u16 newKeys)
{
    // Left/Right toggles NO (0, safe default) <-> YES (1, discard without refund).
    if (newKeys & (DPAD_LEFT | DPAD_RIGHT))
    {
        sScoutUi.confirmCursor = (sScoutUi.confirmCursor == 0) ? 1u : 0u;
        PlaySE(SE_SELECT);
        CustomScoutUi_Publish();
        return TRUE;
    }

    // B or selecting NO returns safely to PICK9 with all 9 candidates intact.
    if ((newKeys & B_BUTTON) || ((newKeys & A_BUTTON) && sScoutUi.confirmCursor == 0))
    {
        sScoutUi.phase = CUSTOM_MGBA_SCOUT_PHASE_PICK9;
        SetStatus(CUSTOM_SCOUT_OK, "9候補から1匹選んで受け取ってください");
        PlaySE(SE_SELECT);
        CustomScoutUi_Publish();
        return TRUE;
    }

    // Confirming YES discards unclaimed Gacha candidates without refund and returns to SETUP.
    if (newKeys & A_BUTTON)
    {
        CustomScout_DiscardSession();
        sScoutUi.phase = CUSTOM_MGBA_SCOUT_PHASE_SETUP;
        sScoutUi.gachaCursor = 0;
        SetStatus(CUSTOM_SCOUT_OK, "未受け取りの候補を破棄しました（返金なし）");
        PlaySE(SE_SELECT);
        CustomScoutUi_Publish();
        return TRUE;
    }

    return TRUE;
}

static bool32 HandleResultInput(u16 newKeys)
{
    // A or B finishes the result card and returns to SETUP (refreshing owned filters).
    if (newKeys & (A_BUTTON | B_BUTTON))
    {
        if (sScoutUi.mode == CUSTOM_MGBA_SCOUT_MODE_GACHA)
            CustomScout_DiscardSession();
        sScoutUi.phase = CUSTOM_MGBA_SCOUT_PHASE_SETUP;
        sScoutUi.resultSpecies = SPECIES_NONE;
        RefreshDirectFilteredList(FALSE);
        SetStatus(CUSTOM_SCOUT_OK, (sScoutUi.mode == CUSTOM_MGBA_SCOUT_MODE_GACHA)
            ? "続けて抽選するか、Bボタンで終了できます"
            : "続けて指名するか、Bボタンで終了できます");
        PlaySE(SE_SELECT);
        CustomScoutUi_Publish();
        return TRUE;
    }

    return TRUE;
}

bool32 CustomScoutUi_StepInput(u16 newKeys, u16 vkeys)
{
    u16 newlyPressedVkeys;

    if (!sScoutUi.active)
        return FALSE;

    // Ignore inputs while deferred 2-frame Scout Auto-Save is running.
    if (sScoutUi.pendingAutosave)
    {
        sScoutUi.prevVkeys = vkeys;
        return TRUE;
    }

#if CUSTOM_POKEDEX_HD_UI
    // Forward all inputs into embedded HPTK Pokedex while active, then republish HPTA on close.
    if (sScoutUi.viewingPokedex)
    {
        if (!CustomPokedexUi_StepInput(newKeys, vkeys))
        {
            sScoutUi.viewingPokedex = FALSE;
            sScoutUi.prevVkeys = vkeys;
            CustomScoutUi_Publish();
        }
        return TRUE;
    }
#endif

    newlyPressedVkeys = (u16)(vkeys & (u16)(~sScoutUi.prevVkeys));
    sScoutUi.prevVkeys = vkeys;

    switch (sScoutUi.phase)
    {
    case CUSTOM_MGBA_SCOUT_PHASE_SETUP:
        if (sScoutUi.mode == CUSTOM_MGBA_SCOUT_MODE_DIRECT)
            return HandleDirectSetupInput(newKeys, newlyPressedVkeys, vkeys);
        return HandleGachaSetupInput(newKeys, newlyPressedVkeys, vkeys);
    case CUSTOM_MGBA_SCOUT_PHASE_PICK9:
        return HandleGachaPick9Input(newKeys, newlyPressedVkeys, vkeys);
    case CUSTOM_MGBA_SCOUT_PHASE_CONFIRM:
        return HandleConfirmInput(newKeys);
    case CUSTOM_MGBA_SCOUT_PHASE_EXIT_CONFIRM:
        return HandleExitConfirmInput(newKeys);
    case CUSTOM_MGBA_SCOUT_PHASE_RESULT:
        return HandleResultInput(newKeys);
    default:
        sScoutUi.phase = CUSTOM_MGBA_SCOUT_PHASE_SETUP;
        CustomScoutUi_Publish();
        return TRUE;
    }
}

/* =========================================================================
 * Overworld Task loop & standard GBA Summary Screen round-trip
 * ========================================================================= */

static void FieldCB_ResumeScoutUi(void)
{
    u8 taskId;

    FadeInFromBlack();
    LockPlayerFieldControls();
    FreezeObjectEvents();
    StopPlayerAvatar();
    CustomScoutUi_Publish();
    taskId = CreateTask(Task_CustomScoutUi, 8);
    gTasks[taskId].data[0] = 1;
}

static void CB2_ReturnFromScoutSummary(void)
{
    if (sScoutUi.fromHomeHub)
    {
        CB2_PoketopiaHome_ResumeScout();
        return;
    }
    gFieldCallback = FieldCB_ResumeScoutUi;
    CB2_ReturnToField();
}

static void Task_ScoutOpenSummary(u8 taskId)
{
    struct Pokemon *candidates;

    if (gPaletteFade.active)
        return;

    DestroyTask(taskId);
    candidates = CustomScout_GetSessionCandidatesMutable();
    if (candidates == NULL)
    {
        if (sScoutUi.fromHomeHub)
            CustomScoutUi_ResumeInHome();
        else
            FieldCB_ResumeScoutUi();
        return;
    }

    if (!sScoutUi.fromHomeHub)
        CleanupOverworldWindowsAndTilemaps();
    ShowPokemonSummaryScreen(
        SUMMARY_MODE_LOCK_MOVES,
        candidates,
        sScoutUi.gachaCursor,
        CUSTOM_SCOUT_GACHA_CANDIDATE_COUNT - 1u,
        CB2_ReturnFromScoutSummary);
}

static void Task_CustomScoutUi(u8 taskId)
{
    u16 vkeys = CustomMgbaExt_ReadVirtualKeys();
    u16 inputKeys;

    // Debounce first frame so launch/Summary-exit button presses do not bleed through.
    if (gTasks[taskId].data[0] != 0)
    {
        gTasks[taskId].data[0] = 0;
        sScoutUi.prevVkeys = vkeys;
        return;
    }

    // Deferred 2-frame exit Auto-Save when launched standalone from Overworld Script.
    if (sScoutUi.pendingAutosave)
    {
        if (gTasks[taskId].data[1] <= 0)
        {
            gTasks[taskId].data[1] = 2;
            CustomMgbaExt_NotifySaveIndicator(CUSTOM_MGBA_SAVE_IND_AUTO_WRITING);
            CustomScoutUi_Publish();
            return;
        }
        gTasks[taskId].data[1]--;
        if (gTasks[taskId].data[1] == 0)
        {
            bool32 saveOk = CustomHome_ExecuteSafeSaveKind(FALSE, TRUE);
            CustomScoutUi_ApplyAutosaveResult(saveOk);
            CustomMgbaExt_HideOverlay();
            PlaySE(SE_PC_OFF);
            sScoutUi.fromHomeHub = FALSE;
            DestroyTask(taskId);
            gSpecialVar_Result = TRUE;
            UnfreezeObjectEvents();
            UnlockPlayerFieldControls();
            ScriptContext_Enable();
        }
        return;
    }

    // When embedded HPTK Pokedex is active, use its slower dedicated repeat throttle.
#if CUSTOM_POKEDEX_HD_UI
    if (CustomPokedexUi_IsOpen())
        inputKeys = CustomPokedexUi_FilterLiveKeys(gMain.newKeys, gMain.heldKeys);
    else
#endif
        inputKeys = (u16)(gMain.newKeys | (gMain.newAndRepeatedKeys & DPAD_ANY));
    if (!CustomScoutUi_StepInput(inputKeys, vkeys))
    {
        bool8 fromHome = sScoutUi.fromHomeHub;

        // Standalone overworld Scout flushes batched Auto-Save once on exit;
        // Home-launched Scout defers to Home Hub return so the save runs cleanly once.
        if (!fromHome && CustomSave_IsAutosaveDirty())
        {
            sScoutUi.active = TRUE;
            sScoutUi.pendingAutosave = TRUE;
            SetStatus(CUSTOM_SCOUT_OK, "オートセーブ中…");
            CustomMgbaExt_NotifySaveIndicator(CUSTOM_MGBA_SAVE_IND_AUTO_WRITING);
            CustomScoutUi_Publish();
            gTasks[taskId].data[1] = 2;
            return;
        }

        PlaySE(SE_PC_OFF);
        sScoutUi.fromHomeHub = FALSE;
        DestroyTask(taskId);
        if (fromHome)
        {
            CustomHome_OnSubOverlayClosed();
            return;
        }
        gSpecialVar_Result = TRUE;
        UnfreezeObjectEvents();
        UnlockPlayerFieldControls();
        ScriptContext_Enable();
        return;
    }

    if (sScoutUi.pendingSummary)
    {
        sScoutUi.pendingSummary = FALSE;
        CustomMgbaExt_HideOverlay();
        BeginNormalPaletteFade(PALETTES_ALL, 0, 0, 16, RGB_BLACK);
        gTasks[taskId].func = Task_ScoutOpenSummary;
    }
}

void CustomScoutUi_ScriptLaunch(struct ScriptContext *ctx)
{
    u8 taskId;

    // Safely bypass on stock mGBA / real GBA hardware where HD overlay I/O is absent.
    if (!CustomMgbaExt_Probe())
    {
        gSpecialVar_Result = FALSE;
        return;
    }

    CustomScoutUi_Init();
    CustomScoutUi_Publish();

    ScriptContext_Stop();
    if (ctx != NULL)
        ctx->waitAfterCallNative = TRUE;
    LockPlayerFieldControls();
    FreezeObjectEvents();
    StopPlayerAvatar();

    gSpecialVar_Result = TRUE;
    taskId = CreateTask(Task_CustomScoutUi, 8);
    gTasks[taskId].data[0] = 1;
}

void CustomScoutUi_StartFromHome(void)
{
    u8 taskId;

    CustomScoutUi_Init();
    sScoutUi.fromHomeHub = TRUE;
    CustomScoutUi_Publish();

    taskId = CreateTask(Task_CustomScoutUi, 8);
    gTasks[taskId].data[0] = 1;
}

void CustomScoutUi_ResumeInHome(void)
{
    u8 taskId;

    sScoutUi.fromHomeHub = TRUE;
    CustomScoutUi_Publish();

    taskId = CreateTask(Task_CustomScoutUi, 8);
    gTasks[taskId].data[0] = 1;
}

#else

void CustomScoutUi_Init(void) {}
bool32 CustomScoutUi_StepInput(u16 newKeys, u16 vkeys) { (void)newKeys; (void)vkeys; return FALSE; }
void CustomScoutUi_BuildPacket(struct CustomMgbaScoutPacket *outPkt) { (void)outPkt; }
void CustomScoutUi_Publish(void) {}
const struct CustomScoutUiState *CustomScoutUi_GetState(void) { return NULL; }
void CustomScoutUi_AckPendingSummary(void) {}
bool32 CustomScoutUi_HasPendingAutosave(void) { return FALSE; }
void CustomScoutUi_ApplyAutosaveResult(bool32 saveOk) { (void)saveOk; }
void CustomScoutUi_ScriptLaunch(struct ScriptContext *ctx) { (void)ctx; gSpecialVar_Result = FALSE; }
void CustomScoutUi_StartFromHome(void) {}
void CustomScoutUi_ResumeInHome(void) {}

#endif // CUSTOM_MGBA_EXT && CUSTOM_SCOUT

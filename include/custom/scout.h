#ifndef GUARD_CUSTOM_SCOUT_H
#define GUARD_CUSTOM_SCOUT_H

#include "global.h"
#include "pokemon.h"
#include "constants/moves.h"
#include "constants/species.h"
#include "custom/economy.h"

/*
 * Poketopia Pokemon Scout core (Gacha 9-candidate 3x3 draw & Direct Catalog Scout).
 *
 * Design contract:
 * - Uses vanilla Money exclusively (via custom_economy.h), never BP.
 * - Progression unlocks tiers 0..3 from Colosseum cup clears
 *   (gSaveBlock3Ptr->custom.colosseum.cups[].singlesClearRank / doublesClearRank),
 *   with Sandbox Unlock (customFlags bit 11) opening all tiers immediately.
 * - Uses the generated 675-species rank-synced catalog
 *   (src/data/custom/generated_scout_catalog.h), mapping Phase A-1 tiers
 *   deterministically (F..C -> N/Tier 0, B -> R/Tier 1, A..S -> SR/Tier 2,
 *   SS..EX -> UR/Tier 3) and balancing Gacha sub-bands by tier (Low-N vs Core-N
 *   across Tiers 0..3, S vs A and EX vs SS at Tier 3).
 * - Gacha draws 9 distinct-species Lv50 6V candidates (deduped by National Dex
 *   number) using rarity weights with automatic 1-rarity-tier fallback when a
 *   higher rarity pool is exhausted.
 * - Drawn candidates live in static EWRAM (struct CustomScoutSession) so opening
 *   the standard GBA Summary screen and returning preserves all 9 Pokemon and
 *   the cursor without heap lifetime hazards.
 * - Storage capacity (Party + PC) is strictly pre-checked BEFORE charging Money
 *   so full storage never deducts currency.
 * - Scouted Pokemon arrive without held items (ITEM_NONE) and with base PP so
 *   BP Item Packs and HPT4 PP Max upgrades retain their economic role.
 */

#define CUSTOM_SCOUT_GACHA_CANDIDATE_COUNT 9u
#define CUSTOM_SCOUT_TIER_COUNT            CUSTOM_ECONOMY_SCOUT_TIER_COUNT

enum CustomScoutRarity
{
    CUSTOM_SCOUT_RARITY_N = 0,  /* Standard / early-accessible species */
    CUSTOM_SCOUT_RARITY_R = 1,  /* Competitive staples */
    CUSTOM_SCOUT_RARITY_SR = 2, /* 600-BST, Sub-legendaries, Paradox */
    CUSTOM_SCOUT_RARITY_UR = 3, /* Restricted Legendaries & Mythicals */
    CUSTOM_SCOUT_RARITY_COUNT = 4,
};

enum CustomScoutResult
{
    CUSTOM_SCOUT_OK = 0,
    CUSTOM_SCOUT_ERR_INVALID_ARG,
    CUSTOM_SCOUT_ERR_TIER_LOCKED,
    CUSTOM_SCOUT_ERR_INSUFFICIENT_MONEY,
    CUSTOM_SCOUT_ERR_STORAGE_FULL,
    CUSTOM_SCOUT_ERR_NO_SESSION,
    CUSTOM_SCOUT_ERR_ALREADY_CLAIMED,
    CUSTOM_SCOUT_ERR_POOL_EMPTY,
};

enum CustomScoutGrantDest
{
    CUSTOM_SCOUT_DEST_NONE = 0,
    CUSTOM_SCOUT_DEST_PARTY = 1,
    CUSTOM_SCOUT_DEST_PC = 2,
};

/*
 * Static ROM descriptor for one Gacha Scout tier [0..3].
 * masterWeights apply when the tier's corresponding Colosseum cup(s) have a
 * Master clear (clearRank >= 2), rewarding higher-rank clears with better odds.
 */
struct CustomScoutTierDef
{
    u8 tier;
    const char *nameUtf8;
    const char *unlockHintUtf8;
    u8 weights[CUSTOM_SCOUT_RARITY_COUNT];       /* Standard weights (sum == 100) */
    u8 masterWeights[CUSTOM_SCOUT_RARITY_COUNT]; /* Master-clear boosted weights (sum == 100) */
};

/*
 * Static ROM catalog specification for one scoutable Lv50 Pokemon.
 * points[6] uses UI/Champions display order: [HP, Atk, Def, SpA, SpD, Spe].
 */
struct CustomScoutEntry
{
    enum Species species;
    u8 rarity;       /* enum CustomScoutRarity (0..3) */
    u8 requiredTier; /* Minimum unlocked tier [0..3] for Direct Scout */
    u8 abilitySlot;  /* 0, 1, or 2 (Hidden Ability) */
    u8 nature;       /* NATURE_* (0..24) */
    u8 teraType;     /* enum Type */
    bool8 ivSpeedZero;
    u8 points[6];
    enum Move moves[MAX_MON_MOVES];
};

/*
 * Persistent in-RAM Gacha session (lives in static EWRAM across Summary screen
 * transitions so 9 candidates and cursor are never lost on heap reset).
 */
struct CustomScoutSession
{
    bool8 active;
    bool8 claimed;
    u8 tier;
    u8 cursor;
    u8 claimedIndex;
    u8 grantDest;   /* enum CustomScoutGrantDest */
    u8 grantBoxId;  /* PC box index when grantDest == CUSTOM_SCOUT_DEST_PC */
    u8 grantBoxPos; /* PC slot index when grantDest == CUSTOM_SCOUT_DEST_PC */
    u32 paidMoney;
    u16 catalogIndices[CUSTOM_SCOUT_GACHA_CANDIDATE_COUNT];
    u8 rarities[CUSTOM_SCOUT_GACHA_CANDIDATE_COUNT];
    struct Pokemon candidates[CUSTOM_SCOUT_GACHA_CANDIDATE_COUNT];
};

/* -------------------------------------------------------------------------
 * Storage capacity & progression queries
 * ------------------------------------------------------------------------- */

/*
 * Counts total free slots across the player's Party (up to 6) and all PC Boxes
 * (TOTAL_BOXES_COUNT * IN_BOX_COUNT).
 *
 * Returns:
 *   Total empty Pokemon slots available to receive a scouted Pokemon.
 */
u16 CustomScout_CountAvailableStorageSlots(void);

/*
 * Reports whether at least one Party or PC Box slot is open.
 *
 * Returns:
 *   TRUE when CustomScout_CountAvailableStorageSlots() > 0; FALSE when full.
 */
bool32 CustomScout_HasAvailableStorageSlot(void);

/*
 * Counts how many non-Egg Pokemon of exact `species` (distinguishing regional
 * forms, battle forms, and evolution stages) the player currently owns across
 * Party (6 slots) and all PC Boxes (14 x 30 = 420 slots).
 *
 * Params:
 *   species - Target species enum ID.
 * Returns:
 *   Exact owned count in [0..426]; returns 0 for SPECIES_NONE or invalid IDs.
 */
u16 CustomScout_CountOwnedSpecies(enum Species species);

/*
 * Populates a caller-provided bitset with bit `species` set for every non-Egg
 * species currently owned in Party or PC Boxes in a single storage pass.
 *
 * Params:
 *   outBitset   - Zeroed or overwritten byte buffer of length `bitsetBytes`.
 *   bitsetBytes - Buffer capacity in bytes (no-op if NULL or 0).
 */
void CustomScout_FillOwnedSpeciesBitset(u8 *outBitset, u32 bitsetBytes);

/*
 * Counts owned copies for up to `count` target species in a single Party + PC
 * scan so HD Scout packet serialization never rescans PC storage per entry.
 *
 * Params:
 *   speciesList - Array of `count` target species IDs (0 / invalid yield 0).
 *   outCounts   - Destination array of `count` u16 counts (zero-initialized).
 *   count       - Number of entries in both arrays.
 */
void CustomScout_CountOwnedSpeciesBatch(const u16 *speciesList, u16 *outCounts, u32 count);

/*
 * Reports whether the Option Menu toggle CUSTOM_SAVE_FLAG_SCOUT_INCLUDE_PRE_EVO
 * (bit 38) is active, unlocking non-exception pre-evolutions across Gacha and
 * Direct Scout.
 *
 * Returns:
 *   TRUE when non-exception pre-evolutions are enabled; FALSE (default) when
 *   Scout restricts pools to final-stage and allowlisted pre-evo species only.
 */
bool32 CustomScout_IsIncludePreEvoEnabled(void);

/*
 * Reports whether `species` belongs to the default competitive Scout pool:
 * either a final-stage/non-evolving species (CUSTOM_SPECIES_RANK_FLAG_FINAL_STAGE)
 * or an explicitly allowlisted pre-evolution (CUSTOM_SPECIES_RANK_FLAG_PRE_EVO_EXCEPTION).
 *
 * Params:
 *   species - Target species enum ID.
 * Returns:
 *   TRUE when final-stage or allowlisted exception; FALSE for other pre-evos or invalid IDs.
 */
bool32 CustomScout_IsSpeciesFinalOrException(enum Species species);

/*
 * Reports whether `species` is permitted in the active Scout pool under the
 * current CUSTOM_SAVE_FLAG_SCOUT_INCLUDE_PRE_EVO option state.
 *
 * Params:
 *   species - Target species enum ID.
 * Returns:
 *   TRUE when CustomScout_IsIncludePreEvoEnabled() is TRUE (for valid non-NONE
 *   species) or CustomScout_IsSpeciesFinalOrException(species) is TRUE; FALSE otherwise.
 */
bool32 CustomScout_IsSpeciesInActivePool(enum Species species);

/*
 * Evaluates the player's highest unlocked Scout tier [0..3] from Colosseum cup
 * clear records (and Sandbox Unlock override).
 *
 * Unlock chain:
 *   Tier 0: Always unlocked.
 *   Tier 1: Gate cleared (singlesClearRank >= 1 || doublesClearRank >= 1).
 *   Tier 2: Sunset or Factory cleared.
 *   Tier 3: Castle or Starview cleared (or Sandbox Unlock bit 11 ON).
 * Clearing a higher-tier cup unlocks all tiers up to that tier.
 *
 * Returns:
 *   Highest unlocked tier in [0..CUSTOM_SCOUT_TIER_COUNT-1].
 */
u8 CustomScout_GetUnlockedTier(void);

/*
 * Reports whether `tier` [0..3] is currently unlocked for Gacha or Direct Scout.
 *
 * Params:
 *   tier - Target tier index.
 * Returns:
 *   TRUE if tier < CUSTOM_SCOUT_TIER_COUNT and tier <= CustomScout_GetUnlockedTier();
 *   FALSE otherwise.
 */
bool32 CustomScout_IsTierUnlocked(u8 tier);

/*
 * Reports whether Master-clear rarity weight boost applies to `tier`.
 *
 * Params:
 *   tier - Target tier index [0..3].
 * Returns:
 *   TRUE if a cup corresponding to `tier` (or higher) has clearRank >= 2, or
 *   Sandbox Unlock is ON; FALSE for Tier 0 or invalid/non-master saves.
 */
bool32 CustomScout_HasMasterBonusForTier(u8 tier);

/*
 * Returns the static ROM descriptor for `tier`, or NULL if out of range.
 */
const struct CustomScoutTierDef *CustomScout_GetTierDef(u8 tier);

/*
 * Returns the nominal (un-discounted) Money price for one Gacha draw at `tier`,
 * or 0 if `tier` is out of range.
 */
u32 CustomScout_GetGachaBaseCost(u8 tier);

/*
 * Returns the effective Money price for one Gacha draw at `tier` after applying
 * Scout free-mode and Sandbox overrides (0 when free or out of range).
 */
u32 CustomScout_GetGachaCost(u8 tier);

/* -------------------------------------------------------------------------
 * Catalog queries & Pokemon materialization
 * ------------------------------------------------------------------------- */

/*
 * Returns the total number of scoutable entries in the static ROM catalog.
 */
u16 CustomScout_GetCatalogCount(void);

/*
 * Returns the catalog entry at `catalogIndex`, or NULL if out of range.
 */
const struct CustomScoutEntry *CustomScout_GetCatalogEntry(u16 catalogIndex);

/*
 * Returns the precomputed ROM sort permutation array for Direct Scout.
 *
 * Params:
 *   sortMode - enum CustomMgbaScoutDirectSort value [0..CUSTOM_MGBA_SCOUT_SORT_COUNT-1].
 * Returns:
 *   Non-NULL pointer to a ROM array of CustomScout_GetCatalogCount() catalog indices
 *   forming an exact permutation of [0..count-1]. Out-of-range sortMode falls back
 *   safely to CUSTOM_MGBA_SCOUT_SORT_TIER (0).
 * Preconditions:
 *   None (reads immutable ROM lookup data only).
 * Postconditions:
 *   Does not mutate global or caller state (0 B EWRAM).
 */
const u16 *CustomScout_GetDirectSortOrder(u8 sortMode);

/*
 * Reports whether the catalog entry at `catalogIndex` is unlocked for Direct Scout.
 *
 * Params:
 *   catalogIndex - Index in [0..CustomScout_GetCatalogCount()-1].
 * Returns:
 *   TRUE when entry exists and CustomScout_IsTierUnlocked(entry->requiredTier) is TRUE.
 */
bool32 CustomScout_IsEntryUnlocked(u16 catalogIndex);

/*
 * Returns the nominal Money price for Direct Scout of `catalogIndex`, or 0 if invalid.
 */
u32 CustomScout_GetDirectBaseCost(u16 catalogIndex);

/*
 * Returns the effective Money price for Direct Scout of `catalogIndex` after
 * applying Scout free-mode and Sandbox overrides (0 when free or invalid).
 */
u32 CustomScout_GetDirectCost(u16 catalogIndex);

/*
 * Finds the catalog index matching `species`.
 *
 * Params:
 *   species         - Species enum to search for.
 *   outCatalogIndex - Optional output receiving the found index.
 * Returns:
 *   TRUE if found; FALSE if `species` is not in the catalog.
 */
bool32 CustomScout_FindCatalogIndexBySpecies(enum Species species, u16 *outCatalogIndex);

/*
 * Materializes a battle-ready Lv50 6V Pokemon from `entry` using
 * CreateMonWithIVs(..., MAX_PER_STAT_IVS), respecting active Champions vs
 * Vanilla EV rules. Held item is always ITEM_NONE and PP starts at base PP.
 *
 * Params:
 *   outMon - Destination Pokemon struct (no-op if NULL).
 *   entry  - Source catalog specification (no-op if NULL or invalid species).
 */
void CustomScout_BuildMonFromEntry(struct Pokemon *outMon, const struct CustomScoutEntry *entry);

/*
 * Pure weighted draw helper exposed for deterministic unit testing of species
 * deduplication and 1-tier-down rarity fallback on arbitrary entry tables.
 *
 * Params:
 *   table             - Candidate pool array.
 *   tableCount        - Number of entries in `table`.
 *   weights           - 4 rarity weights [N, R, SR, UR] (sum > 0).
 *   requestedCount    - Number of distinct-dex candidates to draw.
 *   outCatalogIndices - Output buffer of length >= requestedCount.
 *   outRarities       - Optional output buffer of length >= requestedCount.
 * Returns:
 *   Number of unique candidates actually drawn (<= requestedCount).
 */
u8 CustomScout_DrawCandidatesFromTable(
    const struct CustomScoutEntry *table,
    u16 tableCount,
    const u8 weights[CUSTOM_SCOUT_RARITY_COUNT],
    u8 requestedCount,
    u16 *outCatalogIndices,
    u8 *outRarities);

/* -------------------------------------------------------------------------
 * Gacha session lifecycle & Direct Scout purchase
 * ------------------------------------------------------------------------- */

/*
 * Validates unlock, storage capacity, and Money, deducts Money, and draws 9
 * unique-species Lv50 candidates into static EWRAM session storage.
 *
 * Params:
 *   tier - Target Gacha tier [0..CUSTOM_SCOUT_TIER_COUNT-1].
 * Returns:
 *   CUSTOM_SCOUT_OK on success (session active with 9 candidates);
 *   CUSTOM_SCOUT_ERR_INVALID_ARG / TIER_LOCKED / STORAGE_FULL /
 *   INSUFFICIENT_MONEY / POOL_EMPTY on failure (currency untouched on failure).
 */
enum CustomScoutResult CustomScout_StartGacha(u8 tier);

/*
 * Returns read-only pointer to the static EWRAM Gacha session.
 */
const struct CustomScoutSession *CustomScout_GetSession(void);

/*
 * Returns mutable pointer to the 9 EWRAM candidate Pokemon array so the HD UI
 * can pass it directly to ShowPokemonSummaryScreen(). Returns NULL if no
 * session is active.
 */
struct Pokemon *CustomScout_GetSessionCandidatesMutable(void);

/*
 * Updates the saved cursor index [0..8] inside the active Gacha session so
 * Summary screen return restores exact cursor focus.
 */
void CustomScout_SetSessionCursor(u8 cursor);

/*
 * Grants one chosen candidate [0..8] from the active Gacha session into the
 * player's Party (or PC Box if Party is full) via GiveScriptedMonToPlayer().
 *
 * Params:
 *   candidateIndex - Chosen index in [0..8].
 *   outDest        - Optional output receiving PARTY or PC destination.
 *   outBoxId       - Optional output receiving PC box index when sent to PC.
 *   outBoxPos      - Optional output receiving PC slot index when sent to PC.
 * Returns:
 *   CUSTOM_SCOUT_OK on grant; error code if no session, already claimed,
 *   out of range, or storage became full.
 */
enum CustomScoutResult CustomScout_ClaimGachaCandidate(
    u8 candidateIndex,
    enum CustomScoutGrantDest *outDest,
    u8 *outBoxId,
    u8 *outBoxPos);

/*
 * Ends and clears the active Gacha session without refunding spent Money.
 */
void CustomScout_DiscardSession(void);

/*
 * Purchases and immediately grants a specific unlocked species from the Direct
 * Scout catalog. Checks unlock and Party+PC capacity BEFORE deducting Money.
 *
 * Params:
 *   catalogIndex - Index into the static Scout catalog.
 *   outDest      - Optional output receiving PARTY or PC destination.
 *   outBoxId     - Optional output receiving PC box index when sent to PC.
 *   outBoxPos    - Optional output receiving PC slot index when sent to PC.
 *   outPaid      - Optional output receiving actual yen deducted (0 when free).
 * Returns:
 *   CUSTOM_SCOUT_OK on purchase and grant; specific error code with Money
 *   untouched on failure.
 */
enum CustomScoutResult CustomScout_PurchaseDirect(
    u16 catalogIndex,
    enum CustomScoutGrantDest *outDest,
    u8 *outBoxId,
    u8 *outBoxPos,
    u32 *outPaid);

#endif // GUARD_CUSTOM_SCOUT_H

#include "global.h"
#include "money.h"
#include "pokemon.h"
#include "pokemon_storage_system.h"
#include "random.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/species.h"
#include "custom/colosseum.h"
#include "custom/economy.h"
#include "custom/mgba_ext.h"
#include "custom/save_data.h"
#include "custom/scout.h"
#include "custom/species_rank.h"
#include "custom/state_editor.h"
#include "test/test.h"

static void ResetScoutTestEnv(void)
{
    CustomScout_DiscardSession();
    CustomSave_InitDefaults();
    ZeroPlayerPartyMons();
    memset(gPokemonStoragePtr, 0, sizeof(*gPokemonStoragePtr));
    SetMoney(&gSaveBlock1Ptr->money, 0);
}

static void FillAllPartyAndPcSlots(void)
{
    struct Pokemon filler;
    u32 i;
    u32 b;
    u32 p;

    CreateMonWithIVs(&filler, SPECIES_PIKACHU, 50u, 0x11111111u, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
    for (i = 0; i < PARTY_SIZE; i++)
        gParties[B_TRAINER_PLAYER][i] = filler;
    CalculatePlayerPartyCount();

    for (b = 0; b < TOTAL_BOXES_COUNT; b++)
    {
        for (p = 0; p < IN_BOX_COUNT; p++)
            gPokemonStoragePtr->boxes[b][p] = filler.box;
    }
}

TEST("CustomScout tier unlocks map all 5 Colosseum cup clears and Sandbox Unlock accurately")
{
    ResetScoutTestEnv();

    /* Fresh save unlocks only Tier 0 */
    EXPECT_EQ(CustomScout_GetUnlockedTier(), 0u);
    EXPECT_EQ(CustomScout_IsTierUnlocked(0u), TRUE);
    EXPECT_EQ(CustomScout_IsTierUnlocked(1u), FALSE);
    EXPECT_EQ(CustomScout_IsTierUnlocked(2u), FALSE);
    EXPECT_EQ(CustomScout_IsTierUnlocked(3u), FALSE);
    EXPECT_EQ(CustomScout_IsTierUnlocked(4u), FALSE);

    /* Gate clear (Singles or Doubles) unlocks Tier 1 */
    gSaveBlock3Ptr->custom.colosseum.cups[CUSTOM_COLOSSEUM_GATE].singlesClearRank = 1u;
    EXPECT_EQ(CustomScout_GetUnlockedTier(), 1u);
    EXPECT_EQ(CustomScout_HasMasterBonusForTier(1u), FALSE);
    gSaveBlock3Ptr->custom.colosseum.cups[CUSTOM_COLOSSEUM_GATE].singlesClearRank = 2u;
    EXPECT_EQ(CustomScout_HasMasterBonusForTier(1u), TRUE);

    /* Sunset clear unlocks Tier 2 */
    ResetScoutTestEnv();
    gSaveBlock3Ptr->custom.colosseum.cups[CUSTOM_COLOSSEUM_SUNSET].doublesClearRank = 1u;
    EXPECT_EQ(CustomScout_GetUnlockedTier(), 2u);
    EXPECT_EQ(CustomScout_IsTierUnlocked(1u), TRUE);
    EXPECT_EQ(CustomScout_IsTierUnlocked(2u), TRUE);
    EXPECT_EQ(CustomScout_IsTierUnlocked(3u), FALSE);

    /* Factory clear also unlocks Tier 2 */
    ResetScoutTestEnv();
    gSaveBlock3Ptr->custom.colosseum.cups[CUSTOM_COLOSSEUM_FACTORY].singlesClearRank = 1u;
    EXPECT_EQ(CustomScout_GetUnlockedTier(), 2u);

    /* Castle clear unlocks Tier 3 */
    ResetScoutTestEnv();
    gSaveBlock3Ptr->custom.colosseum.cups[CUSTOM_COLOSSEUM_CASTLE].singlesClearRank = 1u;
    EXPECT_EQ(CustomScout_GetUnlockedTier(), 3u);

    /* Starview clear also unlocks Tier 3 */
    ResetScoutTestEnv();
    gSaveBlock3Ptr->custom.colosseum.cups[CUSTOM_COLOSSEUM_STARVIEW].doublesClearRank = 2u;
    EXPECT_EQ(CustomScout_GetUnlockedTier(), 3u);
    EXPECT_EQ(CustomScout_HasMasterBonusForTier(3u), TRUE);

    /* Sandbox Unlock opens all tiers immediately without cup clears */
    ResetScoutTestEnv();
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_COLOSSEUM_SANDBOX_UNLOCK);
    EXPECT_EQ(CustomScout_GetUnlockedTier(), 3u);
    EXPECT_EQ(CustomScout_IsTierUnlocked(3u), TRUE);
    EXPECT_EQ(CustomScout_HasMasterBonusForTier(3u), TRUE);
}

TEST("CustomScout Gacha draws 9 unique-species Lv50 6V candidates and claims into Party or PC")
{
    const struct CustomScoutSession *session;
    enum CustomScoutGrantDest dest = CUSTOM_SCOUT_DEST_NONE;
    u8 boxId = 0xFFu;
    u8 boxPos = 0xFFu;
    u32 i;
    u32 j;
    u16 expectedSpecies;

    ResetScoutTestEnv();
    CustomEconomy_AddMoney(10000u);

    /* Locked Tier 1 must fail without deducting Money */
    EXPECT_EQ(CustomScout_StartGacha(1u), CUSTOM_SCOUT_ERR_TIER_LOCKED);
    EXPECT_EQ(CustomEconomy_GetMoney(), 10000u);

    /* Tier 0 succeeds and deducts 3,000 yen */
    EXPECT_EQ(CustomScout_StartGacha(0u), CUSTOM_SCOUT_OK);
    EXPECT_EQ(CustomEconomy_GetMoney(), 7000u);

    session = CustomScout_GetSession();
    EXPECT_EQ(session->active, TRUE);
    EXPECT_EQ(session->claimed, FALSE);
    EXPECT_EQ(session->tier, 0u);
    EXPECT_EQ(session->paidMoney, 3000u);

    /* Verify all 9 candidates have distinct National Dex numbers, Lv50, 31 IVs, no free held items */
    for (i = 0; i < CUSTOM_SCOUT_GACHA_CANDIDATE_COUNT; i++)
    {
        struct Pokemon mon = session->candidates[i];
        enum Species sp = GetMonData(&mon, MON_DATA_SPECIES);
        u16 dexI = SpeciesToNationalPokedexNum(sp);
        const struct CustomScoutEntry *entry = CustomScout_GetCatalogEntry(session->catalogIndices[i]);

        EXPECT(entry != NULL);
        EXPECT_EQ(sp, entry->species);
        EXPECT_EQ(GetMonData(&mon, MON_DATA_LEVEL), 50u);
        EXPECT_EQ(GetMonData(&mon, MON_DATA_HELD_ITEM), ITEM_NONE);
        EXPECT_EQ(GetMonData(&mon, MON_DATA_HP_IV), MAX_PER_STAT_IVS);
        EXPECT_EQ(GetMonData(&mon, MON_DATA_ATK_IV), MAX_PER_STAT_IVS);
        EXPECT_EQ(GetMonData(&mon, MON_DATA_DEF_IV), MAX_PER_STAT_IVS);
        EXPECT_EQ(GetMonData(&mon, MON_DATA_SPATK_IV), MAX_PER_STAT_IVS);
        EXPECT_EQ(GetMonData(&mon, MON_DATA_SPDEF_IV), MAX_PER_STAT_IVS);
        if (entry->ivSpeedZero)
            EXPECT_EQ(GetMonData(&mon, MON_DATA_SPEED_IV), 0u);
        else
            EXPECT_EQ(GetMonData(&mon, MON_DATA_SPEED_IV), MAX_PER_STAT_IVS);
        EXPECT_NE(GetMonData(&mon, MON_DATA_MOVE1), MOVE_NONE);
        EXPECT_EQ(GetMonData(&mon, MON_DATA_PP_BONUSES), 0u);
        /* Tier 0 weights only allow N and R rarities */
        EXPECT_LE(session->rarities[i], CUSTOM_SCOUT_RARITY_R);

        for (j = i + 1; j < CUSTOM_SCOUT_GACHA_CANDIDATE_COUNT; j++)
        {
            struct Pokemon monJ = session->candidates[j];
            u16 dexJ = SpeciesToNationalPokedexNum(GetMonData(&monJ, MON_DATA_SPECIES));
            EXPECT_NE(dexI, dexJ);
        }
    }

    /* Cursor persists and claiming candidate 4 grants it into empty Party slot 0 */
    CustomScout_SetSessionCursor(4u);
    EXPECT_EQ(CustomScout_GetSession()->cursor, 4u);
    expectedSpecies = GetMonData((struct Pokemon *)&session->candidates[4], MON_DATA_SPECIES);

    EXPECT_EQ(CustomScout_ClaimGachaCandidate(4u, &dest, &boxId, &boxPos), CUSTOM_SCOUT_OK);
    EXPECT_EQ(dest, CUSTOM_SCOUT_DEST_PARTY);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_SPECIES), expectedSpecies);
    EXPECT_EQ(CustomScout_GetSession()->claimed, TRUE);

    /* Double-claiming must be rejected */
    EXPECT_EQ(CustomScout_ClaimGachaCandidate(0u, &dest, &boxId, &boxPos), CUSTOM_SCOUT_ERR_ALREADY_CLAIMED);

    /* Fill party to 6 and verify next Gacha claim goes to PC Box cleanly */
    for (i = 0; i < PARTY_SIZE; i++)
        gParties[B_TRAINER_PLAYER][i] = session->candidates[0];
    CalculatePlayerPartyCount();

    EXPECT_EQ(CustomScout_StartGacha(0u), CUSTOM_SCOUT_OK);
    EXPECT_EQ(CustomEconomy_GetMoney(), 4000u);
    expectedSpecies = GetMonData((struct Pokemon *)&CustomScout_GetSession()->candidates[2], MON_DATA_SPECIES);
    EXPECT_EQ(CustomScout_ClaimGachaCandidate(2u, &dest, &boxId, &boxPos), CUSTOM_SCOUT_OK);
    EXPECT_EQ(dest, CUSTOM_SCOUT_DEST_PC);
    EXPECT_LT(boxId, TOTAL_BOXES_COUNT);
    EXPECT_LT(boxPos, IN_BOX_COUNT);
    EXPECT_EQ(GetBoxMonData(&gPokemonStoragePtr->boxes[boxId][boxPos], MON_DATA_SPECIES), expectedSpecies);
}

TEST("CustomScout rarity draw falls back 1 rarity tier down when high-rarity candidates run out")
{
    static const struct CustomScoutEntry sMiniPool[] =
    {
        /* Only 2 UR, 2 SR, 2 R, and 4 N entries (10 distinct species total) */
        { SPECIES_KORAIDON,  CUSTOM_SCOUT_RARITY_UR, 3, 0, NATURE_JOLLY,  TYPE_FIRE,    FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_PROTECT, MOVE_NONE, MOVE_NONE, MOVE_NONE } },
        { SPECIES_MIRAIDON,  CUSTOM_SCOUT_RARITY_UR, 3, 0, NATURE_TIMID,  TYPE_ELECTRIC,FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_PROTECT, MOVE_NONE, MOVE_NONE, MOVE_NONE } },
        { SPECIES_DRAGONITE, CUSTOM_SCOUT_RARITY_SR, 2, 0, NATURE_ADAMANT,TYPE_NORMAL,  FALSE, { 32, 32, 0, 0, 0, 2 }, { MOVE_PROTECT, MOVE_NONE, MOVE_NONE, MOVE_NONE } },
        { SPECIES_GARCHOMP,  CUSTOM_SCOUT_RARITY_SR, 2, 0, NATURE_JOLLY,  TYPE_GROUND,  FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_PROTECT, MOVE_NONE, MOVE_NONE, MOVE_NONE } },
        { SPECIES_INCINEROAR,CUSTOM_SCOUT_RARITY_R,  1, 0, NATURE_CAREFUL,TYPE_GRASS,   FALSE, { 32, 2, 16, 0, 16, 0 }, { MOVE_PROTECT, MOVE_NONE, MOVE_NONE, MOVE_NONE } },
        { SPECIES_RILLABOOM, CUSTOM_SCOUT_RARITY_R,  1, 0, NATURE_ADAMANT,TYPE_FIRE,    FALSE, { 32, 32, 0, 0, 2, 0 }, { MOVE_PROTECT, MOVE_NONE, MOVE_NONE, MOVE_NONE } },
        { SPECIES_SCEPTILE,  CUSTOM_SCOUT_RARITY_N,  0, 0, NATURE_TIMID,  TYPE_DRAGON,  FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_PROTECT, MOVE_NONE, MOVE_NONE, MOVE_NONE } },
        { SPECIES_BLAZIKEN,  CUSTOM_SCOUT_RARITY_N,  0, 0, NATURE_ADAMANT,TYPE_FIRE,    FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_PROTECT, MOVE_NONE, MOVE_NONE, MOVE_NONE } },
        { SPECIES_SWAMPERT,  CUSTOM_SCOUT_RARITY_N,  0, 0, NATURE_ADAMANT,TYPE_WATER,   FALSE, { 32, 32, 0, 0, 2, 0 }, { MOVE_PROTECT, MOVE_NONE, MOVE_NONE, MOVE_NONE } },
        { SPECIES_MILOTIC,   CUSTOM_SCOUT_RARITY_N,  0, 0, NATURE_BOLD,   TYPE_FAIRY,   FALSE, { 32, 0, 20, 0, 14, 0 }, { MOVE_PROTECT, MOVE_NONE, MOVE_NONE, MOVE_NONE } },
    };
    /* Force 100% UR roll: must take 2 UR -> fallback to 2 SR -> fallback to 2 R -> fallback to 3 N */
    static const u8 sAllUrWeights[CUSTOM_SCOUT_RARITY_COUNT] = { 0, 0, 0, 100 };
    u16 indices[CUSTOM_SCOUT_GACHA_CANDIDATE_COUNT];
    u8 rarities[CUSTOM_SCOUT_GACHA_CANDIDATE_COUNT];
    u8 countsByRarity[CUSTOM_SCOUT_RARITY_COUNT] = { 0 };
    u8 drawn;
    u32 i;
    u32 j;

    drawn = CustomScout_DrawCandidatesFromTable(
        sMiniPool,
        (u16)ARRAY_COUNT(sMiniPool),
        sAllUrWeights,
        CUSTOM_SCOUT_GACHA_CANDIDATE_COUNT,
        indices,
        rarities);

    EXPECT_EQ(drawn, CUSTOM_SCOUT_GACHA_CANDIDATE_COUNT);
    for (i = 0; i < drawn; i++)
    {
        countsByRarity[rarities[i]]++;
        for (j = i + 1; j < drawn; j++)
            EXPECT_NE(indices[i], indices[j]);
    }
    EXPECT_EQ(countsByRarity[CUSTOM_SCOUT_RARITY_UR], 2u);
    EXPECT_EQ(countsByRarity[CUSTOM_SCOUT_RARITY_SR], 2u);
    EXPECT_EQ(countsByRarity[CUSTOM_SCOUT_RARITY_R], 2u);
    EXPECT_EQ(countsByRarity[CUSTOM_SCOUT_RARITY_N], 3u);
}

TEST("CustomScout rejects full Party+PC storage without charging Money for Gacha and Direct Scout")
{
    u16 sceptileIdx = 0;
    enum CustomScoutGrantDest dest = CUSTOM_SCOUT_DEST_NONE;
    u32 paid = 999u;

    ResetScoutTestEnv();
    CustomEconomy_AddMoney(200000u);
    FillAllPartyAndPcSlots();
    EXPECT_EQ(CustomScout_CountAvailableStorageSlots(), 0u);
    EXPECT_EQ(CustomScout_HasAvailableStorageSlot(), FALSE);

    EXPECT_EQ(CustomScout_StartGacha(0u), CUSTOM_SCOUT_ERR_STORAGE_FULL);
    EXPECT_EQ(CustomEconomy_GetMoney(), 200000u);
    EXPECT_EQ(CustomScout_GetSession()->active, FALSE);

    EXPECT_EQ(CustomScout_FindCatalogIndexBySpecies(SPECIES_TYPHLOSION, &sceptileIdx), TRUE);
    EXPECT_EQ(CustomScout_PurchaseDirect(sceptileIdx, &dest, NULL, NULL, &paid), CUSTOM_SCOUT_ERR_STORAGE_FULL);
    EXPECT_EQ(dest, CUSTOM_SCOUT_DEST_NONE);
    EXPECT_EQ(paid, 0u);
    EXPECT_EQ(CustomEconomy_GetMoney(), 200000u);
}

TEST("CustomScout Direct Scout enforces tier unlock, rarity pricing, and free-flag overrides")
{
    u16 sceptileIdx = 0;
    u16 koraidonIdx = 0;
    enum CustomScoutGrantDest dest = CUSTOM_SCOUT_DEST_NONE;
    u32 paid = 0;

    ResetScoutTestEnv();
    EXPECT_EQ(CustomScout_FindCatalogIndexBySpecies(SPECIES_TYPHLOSION, &sceptileIdx), TRUE);
    EXPECT_EQ(CustomScout_FindCatalogIndexBySpecies(SPECIES_KORAIDON, &koraidonIdx), TRUE);

    /* N costs 15,000 yen; UR costs 150,000 yen and requires Tier 3 */
    EXPECT_EQ(CustomScout_GetDirectBaseCost(sceptileIdx), 15000u);
    EXPECT_EQ(CustomScout_GetDirectBaseCost(koraidonIdx), 150000u);
    EXPECT_EQ(CustomScout_IsEntryUnlocked(sceptileIdx), TRUE);
    EXPECT_EQ(CustomScout_IsEntryUnlocked(koraidonIdx), FALSE);

    /* Insufficient Money fails cleanly */
    CustomEconomy_AddMoney(14999u);
    EXPECT_EQ(CustomScout_PurchaseDirect(sceptileIdx, &dest, NULL, NULL, &paid), CUSTOM_SCOUT_ERR_INSUFFICIENT_MONEY);
    EXPECT_EQ(CustomEconomy_GetMoney(), 14999u);

    /* Top up and buy Typhlosion (N) */
    CustomEconomy_AddMoney(1u);
    EXPECT_EQ(CustomScout_PurchaseDirect(sceptileIdx, &dest, NULL, NULL, &paid), CUSTOM_SCOUT_OK);
    EXPECT_EQ(dest, CUSTOM_SCOUT_DEST_PARTY);
    EXPECT_EQ(paid, 15000u);
    EXPECT_EQ(CustomEconomy_GetMoney(), 0u);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_SPECIES), SPECIES_TYPHLOSION);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_LEVEL), 50u);

    /* Locked Koraidon rejected even with plenty of Money */
    CustomEconomy_AddMoney(200000u);
    EXPECT_EQ(CustomScout_PurchaseDirect(koraidonIdx, &dest, NULL, NULL, &paid), CUSTOM_SCOUT_ERR_TIER_LOCKED);
    EXPECT_EQ(CustomEconomy_GetMoney(), 200000u);

    /* Unlock Tier 3 via Castle clear -> Koraidon purchase succeeds for 150,000 yen */
    gSaveBlock3Ptr->custom.colosseum.cups[CUSTOM_COLOSSEUM_CASTLE].singlesClearRank = 1u;
    EXPECT_EQ(CustomScout_IsEntryUnlocked(koraidonIdx), TRUE);
    EXPECT_EQ(CustomScout_PurchaseDirect(koraidonIdx, &dest, NULL, NULL, &paid), CUSTOM_SCOUT_OK);
    EXPECT_EQ(dest, CUSTOM_SCOUT_DEST_PARTY);
    EXPECT_EQ(paid, 150000u);
    EXPECT_EQ(CustomEconomy_GetMoney(), 50000u);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][1], MON_DATA_SPECIES), SPECIES_KORAIDON);

    /* SCOUT_FREE flag zeroes Direct Scout cost */
    CustomEconomy_SetCategoryFreeFlag(CUSTOM_ECON_CAT_SCOUT, TRUE);
    EXPECT_EQ(CustomScout_GetDirectCost(koraidonIdx), 0u);
    EXPECT_EQ(CustomScout_PurchaseDirect(koraidonIdx, &dest, NULL, NULL, &paid), CUSTOM_SCOUT_OK);
    EXPECT_EQ(paid, 0u);
    EXPECT_EQ(CustomEconomy_GetMoney(), 50000u);
}

TEST("CustomScout catalog covers all 4 rarities with >= 18 unique species each and builds cleanly in Vanilla EV mode")
{
    u16 count = CustomScout_GetCatalogCount();
    u16 rarityCounts[CUSTOM_SCOUT_RARITY_COUNT] = { 0 };
    u16 i;

    ResetScoutTestEnv();
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_VANILLA_EV_MODE);
    EXPECT_EQ(CustomStateEditor_IsChampionsEvMode(), FALSE);

    for (i = 0; i < count; i++)
    {
        const struct CustomScoutEntry *entry = CustomScout_GetCatalogEntry(i);
        struct Pokemon mon;
        u32 sum;

        EXPECT(entry != NULL);
        EXPECT_LT(entry->rarity, CUSTOM_SCOUT_RARITY_COUNT);
        rarityCounts[entry->rarity]++;

        CustomScout_BuildMonFromEntry(&mon, entry);
        EXPECT_EQ(GetMonData(&mon, MON_DATA_SPECIES), entry->species);
        EXPECT_EQ(GetMonData(&mon, MON_DATA_LEVEL), 50u);
        EXPECT_EQ(GetNatureFromPersonality(GetMonData(&mon, MON_DATA_PERSONALITY)), entry->nature);
        EXPECT_EQ(GetMonData(&mon, MON_DATA_HIDDEN_NATURE), entry->nature);
        sum = GetMonData(&mon, MON_DATA_HP_EV)
            + GetMonData(&mon, MON_DATA_ATK_EV)
            + GetMonData(&mon, MON_DATA_DEF_EV)
            + GetMonData(&mon, MON_DATA_SPATK_EV)
            + GetMonData(&mon, MON_DATA_SPDEF_EV)
            + GetMonData(&mon, MON_DATA_SPEED_EV);
        EXPECT_LE(sum, MAX_TOTAL_EVS);
    }

    EXPECT_GE(rarityCounts[CUSTOM_SCOUT_RARITY_N], 18u);
    EXPECT_GE(rarityCounts[CUSTOM_SCOUT_RARITY_R], 18u);
    EXPECT_GE(rarityCounts[CUSTOM_SCOUT_RARITY_SR], 18u);
    EXPECT_GE(rarityCounts[CUSTOM_SCOUT_RARITY_UR], 18u);
}

static u8 ExpectedRarityForMacroTier(enum CustomSpeciesMacroTier tier)
{
    if (tier <= CUSTOM_SPECIES_MACRO_C)
        return CUSTOM_SCOUT_RARITY_N;
    if (tier == CUSTOM_SPECIES_MACRO_B)
        return CUSTOM_SCOUT_RARITY_R;
    if (tier <= CUSTOM_SPECIES_MACRO_S)
        return CUSTOM_SCOUT_RARITY_SR;
    return CUSTOM_SCOUT_RARITY_UR;
}

static s32 CompareExpectedSortPair(u16 idxA, u16 idxB, u8 sortMode)
{
    const struct CustomScoutEntry *a = CustomScout_GetCatalogEntry(idxA);
    const struct CustomScoutEntry *b = CustomScout_GetCatalogEntry(idxB);
    u8 costA = CustomSpeciesRank_GetCostQuarter(a->species);
    u8 costB = CustomSpeciesRank_GetCostQuarter(b->species);
    u8 typeA = gSpeciesInfo[a->species].types[0];
    u8 typeB = gSpeciesInfo[b->species].types[0];

    switch (sortMode)
    {
    case CUSTOM_MGBA_SCOUT_SORT_TYPE:
        if (typeA != typeB) return (typeA < typeB) ? -1 : 1;
        if (a->rarity != b->rarity) return (a->rarity < b->rarity) ? -1 : 1;
        if (costA != costB) return (costA > costB) ? -1 : 1;
        break;
    case CUSTOM_MGBA_SCOUT_SORT_PRICE_ASC:
        if (a->rarity != b->rarity) return (a->rarity < b->rarity) ? -1 : 1;
        if (costA != costB) return (costA < costB) ? -1 : 1;
        break;
    case CUSTOM_MGBA_SCOUT_SORT_PRICE_DESC:
        if (a->rarity != b->rarity) return (a->rarity > b->rarity) ? -1 : 1;
        if (costA != costB) return (costA > costB) ? -1 : 1;
        break;
    case CUSTOM_MGBA_SCOUT_SORT_COST_DESC:
        if (costA != costB) return (costA > costB) ? -1 : 1;
        break;
    case CUSTOM_MGBA_SCOUT_SORT_COST_ASC:
        if (costA != costB) return (costA < costB) ? -1 : 1;
        break;
    case CUSTOM_MGBA_SCOUT_SORT_TIER:
    default:
        if (a->requiredTier != b->requiredTier) return (a->requiredTier < b->requiredTier) ? -1 : 1;
        if (a->rarity != b->rarity) return (a->rarity < b->rarity) ? -1 : 1;
        if (costA != costB) return (costA < costB) ? -1 : 1;
        break;
    }

    if (idxA == idxB) return 0;
    return (idxA < idxB) ? -1 : 1;
}

TEST("CustomScout expanded catalog (incl. unevolved) matches Phase A-1 ranks, eligibility, and legality invariants")
{
    u16 count = CustomScout_GetCatalogCount();
    u16 rarityCounts[CUSTOM_SCOUT_RARITY_COUNT] = { 0 };
    u16 macroCounts[CUSTOM_SPECIES_MACRO_COUNT] = { 0 };
    u16 prevSpecies = 0;
    u16 dummyIdx = 0;
    u16 i;

    EXPECT_GE(count, 1100u);
    EXPECT_EQ(CustomScout_FindCatalogIndexBySpecies(SPECIES_CATERPIE, &dummyIdx), TRUE);
    EXPECT_EQ(CustomScout_FindCatalogIndexBySpecies(SPECIES_BULBASAUR, &dummyIdx), TRUE);
    EXPECT_EQ(CustomScout_FindCatalogIndexBySpecies(SPECIES_COSMOG, &dummyIdx), TRUE);
    EXPECT_EQ(CustomScout_FindCatalogIndexBySpecies(SPECIES_RAYQUAZA_MEGA, &dummyIdx), FALSE);
    for (i = 0; i < count; i++)
    {
        const struct CustomScoutEntry *entry = CustomScout_GetCatalogEntry(i);
        enum CustomSpeciesMacroTier tier;
        u8 expectedRarity;
        u32 pointSum = 0;
        u32 k;
        u32 m;

        EXPECT(entry != NULL);
        EXPECT_GT(entry->species, prevSpecies);
        prevSpecies = entry->species;
        EXPECT_EQ(CustomSpeciesRank_IsScoutEligible(entry->species), TRUE);

        tier = CustomSpeciesRank_GetMacroTier(entry->species);
        expectedRarity = ExpectedRarityForMacroTier(tier);
        EXPECT_EQ(entry->rarity, expectedRarity);
        EXPECT_EQ(entry->requiredTier, expectedRarity);
        rarityCounts[entry->rarity]++;
        macroCounts[tier]++;

        EXPECT_NE(entry->moves[0], MOVE_NONE);
        for (k = 0; k < MAX_MON_MOVES; k++)
        {
            if (entry->moves[k] == MOVE_NONE)
                continue;
            for (m = k + 1; m < MAX_MON_MOVES; m++)
                EXPECT_NE(entry->moves[k], entry->moves[m]);
        }

        for (k = 0; k < 6; k++)
        {
            EXPECT_LE(entry->points[k], 32u);
            pointSum += entry->points[k];
        }
        EXPECT_LE(pointSum, 66u);
    }

    EXPECT_GT(rarityCounts[CUSTOM_SCOUT_RARITY_N], 0u);
    EXPECT_GT(rarityCounts[CUSTOM_SCOUT_RARITY_R], 0u);
    EXPECT_GT(rarityCounts[CUSTOM_SCOUT_RARITY_SR], 0u);
    EXPECT_GT(rarityCounts[CUSTOM_SCOUT_RARITY_UR], 0u);
    EXPECT_EQ((u32)rarityCounts[CUSTOM_SCOUT_RARITY_N] + rarityCounts[CUSTOM_SCOUT_RARITY_R]
            + rarityCounts[CUSTOM_SCOUT_RARITY_SR] + rarityCounts[CUSTOM_SCOUT_RARITY_UR], count);
    for (i = 0; i < CUSTOM_SPECIES_MACRO_COUNT; i++)
        EXPECT_GT(macroCounts[i], 0u);
    EXPECT_EQ(macroCounts[CUSTOM_SPECIES_MACRO_F] + macroCounts[CUSTOM_SPECIES_MACRO_E]
            + macroCounts[CUSTOM_SPECIES_MACRO_D] + macroCounts[CUSTOM_SPECIES_MACRO_C],
              rarityCounts[CUSTOM_SCOUT_RARITY_N]);
    EXPECT_EQ(macroCounts[CUSTOM_SPECIES_MACRO_B], rarityCounts[CUSTOM_SCOUT_RARITY_R]);
    EXPECT_EQ(macroCounts[CUSTOM_SPECIES_MACRO_A] + macroCounts[CUSTOM_SPECIES_MACRO_S],
              rarityCounts[CUSTOM_SCOUT_RARITY_SR]);
    EXPECT_EQ(macroCounts[CUSTOM_SPECIES_MACRO_SS] + macroCounts[CUSTOM_SPECIES_MACRO_EX],
              rarityCounts[CUSTOM_SCOUT_RARITY_UR]);
}

TEST("CustomScout Direct sort order tables are exact permutations for all 6 modes")
{
    u32 seenBits[(NUM_SPECIES + 31u) / 32u];
    u16 count = CustomScout_GetCatalogCount();
    u8 mode;
    u16 i;

    EXPECT_EQ(CUSTOM_MGBA_SCOUT_SORT_TIER, 0);
    EXPECT_EQ(CUSTOM_MGBA_SCOUT_SORT_TYPE, 1);
    EXPECT_EQ(CUSTOM_MGBA_SCOUT_SORT_PRICE_ASC, 2);
    EXPECT_EQ(CUSTOM_MGBA_SCOUT_SORT_PRICE_DESC, 3);
    EXPECT_EQ(CUSTOM_MGBA_SCOUT_SORT_COST_DESC, 4);
    EXPECT_EQ(CUSTOM_MGBA_SCOUT_SORT_COST_ASC, 5);
    EXPECT_EQ(CUSTOM_MGBA_SCOUT_SORT_COUNT, 6);
    EXPECT_GE(count, 1100u);
    EXPECT_LE(count, (u16)NUM_SPECIES);

    for (mode = 0; mode < CUSTOM_MGBA_SCOUT_SORT_COUNT; mode++)
    {
        const u16 *order = CustomScout_GetDirectSortOrder(mode);

        memset(seenBits, 0, sizeof(seenBits));
        EXPECT(order != NULL);
        for (i = 0; i < count; i++)
        {
            u16 idx = order[i];
            u32 word = idx >> 5;
            u32 bit = 1u << (idx & 31u);
            EXPECT_LT(idx, count);
            EXPECT_EQ((seenBits[word] & bit) != 0u, FALSE);
            seenBits[word] |= bit;
            if (i + 1u < count)
                EXPECT_LE(CompareExpectedSortPair(idx, order[i + 1u], mode), 0);
        }
    }

    EXPECT_EQ(
        CustomSpeciesRank_GetTier(CustomScout_GetCatalogEntry(CustomScout_GetDirectSortOrder(CUSTOM_MGBA_SCOUT_SORT_COST_DESC)[0])->species),
        CUSTOM_SPECIES_TIER_EX);
    EXPECT_EQ(
        CustomSpeciesRank_GetTier(CustomScout_GetCatalogEntry(CustomScout_GetDirectSortOrder(CUSTOM_MGBA_SCOUT_SORT_COST_ASC)[0])->species),
        CUSTOM_SPECIES_TIER_F);
    EXPECT_EQ(CustomScout_GetDirectSortOrder(6u), CustomScout_GetDirectSortOrder(0u));
    EXPECT_EQ(CustomScout_GetDirectSortOrder(0xFFu), CustomScout_GetDirectSortOrder(0u));
}

TEST("CustomScout Gacha tier sub-band balancing shifts Low-N, S, and EX odds by tier")
{
    u32 draw;
    u32 c;
    u32 tier0LowN = 0, tier0CoreN = 0;
    u32 tier1LowN = 0, tier1CoreN = 0;
    u32 tier2LowN = 0, tier2CoreN = 0;
    u32 tier3S = 0, tier3A = 0, tier3EX = 0, tier3SS = 0;

    ResetScoutTestEnv();
    CustomEconomy_SetCategoryFreeFlag(CUSTOM_ECON_CAT_SCOUT, TRUE);
    SeedRng(0x13572468u);

    /* Tier 0: 15% Low-N (<= D) / 85% Core-N (C) */
    for (draw = 0; draw < 80; draw++)
    {
        const struct CustomScoutSession *session;
        EXPECT_EQ(CustomScout_StartGacha(0u), CUSTOM_SCOUT_OK);
        session = CustomScout_GetSession();
        for (c = 0; c < CUSTOM_SCOUT_GACHA_CANDIDATE_COUNT; c++)
        {
            if (session->rarities[c] == CUSTOM_SCOUT_RARITY_N)
            {
                enum CustomSpeciesMacroTier t = CustomSpeciesRank_GetMacroTier(CustomScout_GetCatalogEntry(session->catalogIndices[c])->species);
                if (t <= CUSTOM_SPECIES_MACRO_D) tier0LowN++;
                else if (t == CUSTOM_SPECIES_MACRO_C) tier0CoreN++;
            }
        }
    }

    /* Tier 1 (Gate clear): 5% Low-N / 95% Core-N */
    gSaveBlock3Ptr->custom.colosseum.cups[CUSTOM_COLOSSEUM_GATE].singlesClearRank = 1u;
    for (draw = 0; draw < 80; draw++)
    {
        const struct CustomScoutSession *session;
        EXPECT_EQ(CustomScout_StartGacha(1u), CUSTOM_SCOUT_OK);
        session = CustomScout_GetSession();
        for (c = 0; c < CUSTOM_SCOUT_GACHA_CANDIDATE_COUNT; c++)
        {
            if (session->rarities[c] == CUSTOM_SCOUT_RARITY_N)
            {
                enum CustomSpeciesMacroTier t = CustomSpeciesRank_GetMacroTier(CustomScout_GetCatalogEntry(session->catalogIndices[c])->species);
                if (t <= CUSTOM_SPECIES_MACRO_D) tier1LowN++;
                else if (t == CUSTOM_SPECIES_MACRO_C) tier1CoreN++;
            }
        }
    }

    /* Tier 2 (Sunset clear): 0% Low-N / 100% Core-N */
    gSaveBlock3Ptr->custom.colosseum.cups[CUSTOM_COLOSSEUM_SUNSET].singlesClearRank = 1u;
    for (draw = 0; draw < 80; draw++)
    {
        const struct CustomScoutSession *session;
        EXPECT_EQ(CustomScout_StartGacha(2u), CUSTOM_SCOUT_OK);
        session = CustomScout_GetSession();
        for (c = 0; c < CUSTOM_SCOUT_GACHA_CANDIDATE_COUNT; c++)
        {
            if (session->rarities[c] == CUSTOM_SCOUT_RARITY_N)
            {
                enum CustomSpeciesMacroTier t = CustomSpeciesRank_GetMacroTier(CustomScout_GetCatalogEntry(session->catalogIndices[c])->species);
                if (t <= CUSTOM_SPECIES_MACRO_D) tier2LowN++;
                else if (t == CUSTOM_SPECIES_MACRO_C) tier2CoreN++;
            }
        }
    }

    /* Tier 3 (Castle clear, standard weights): SR splits 50/50 S/A, UR splits 35/65 EX/SS */
    gSaveBlock3Ptr->custom.colosseum.cups[CUSTOM_COLOSSEUM_CASTLE].singlesClearRank = 1u;
    for (draw = 0; draw < 80; draw++)
    {
        const struct CustomScoutSession *session;
        EXPECT_EQ(CustomScout_StartGacha(3u), CUSTOM_SCOUT_OK);
        session = CustomScout_GetSession();
        for (c = 0; c < CUSTOM_SCOUT_GACHA_CANDIDATE_COUNT; c++)
        {
            enum CustomSpeciesMacroTier t = CustomSpeciesRank_GetMacroTier(CustomScout_GetCatalogEntry(session->catalogIndices[c])->species);
            if (session->rarities[c] == CUSTOM_SCOUT_RARITY_SR)
            {
                if (t == CUSTOM_SPECIES_MACRO_S) tier3S++;
                else if (t == CUSTOM_SPECIES_MACRO_A) tier3A++;
            }
            else if (session->rarities[c] == CUSTOM_SCOUT_RARITY_UR)
            {
                if (t == CUSTOM_SPECIES_MACRO_EX) tier3EX++;
                else if (t == CUSTOM_SPECIES_MACRO_SS) tier3SS++;
            }
        }
    }

    EXPECT_GT(tier0LowN, 0u);
    EXPECT_LT(tier0LowN, tier0CoreN);
    EXPECT_GT(tier1LowN, 0u);
    EXPECT_LT(tier1LowN, tier1CoreN);
    EXPECT_GT(tier0LowN, tier1LowN);
    EXPECT_EQ(tier2LowN, 0u);
    EXPECT_GT(tier2CoreN, 0u);
    EXPECT_GT(tier3S, 0u);
    EXPECT_GT(tier3A, 0u);
    EXPECT_GT(tier3EX, 0u);
    EXPECT_GT(tier3SS, 0u);
}

TEST("CustomScout counts exact owned species across Party and PC excluding eggs and forms, and unlocks tiers across all 9 cups")
{
    struct Pokemon mon;
    bool32 isEgg = TRUE;
    static const enum CustomColosseumId sMidCups[4] = {
        CUSTOM_COLOSSEUM_REVERSE,
        CUSTOM_COLOSSEUM_SURVIVAL,
        CUSTOM_COLOSSEUM_NEON,
        CUSTOM_COLOSSEUM_PRISM,
    };
    u32 i;

    ResetScoutTestEnv();

    /* Empty save & invalid species guards return 0. */
    EXPECT_EQ(CustomScout_CountOwnedSpecies(SPECIES_NONE), 0u);
    EXPECT_EQ(CustomScout_CountOwnedSpecies(NUM_SPECIES), 0u);
    EXPECT_EQ(CustomScout_CountOwnedSpecies(SPECIES_NINETALES), 0u);
    EXPECT_EQ(CustomScout_CountOwnedSpecies(SPECIES_NINETALES_ALOLA), 0u);
    EXPECT_EQ(CustomScout_CountOwnedSpecies(SPECIES_CHARIZARD), 0u);

    /* Add 1 Ninetales in Party, 2 in PC Boxes (0 and 13), 1 Ninetales Egg, and 1 Charmander. */
    CreateMonWithIVs(&mon, SPECIES_NINETALES, 50u, 0x11111111u, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
    gParties[B_TRAINER_PLAYER][0] = mon;
    gPokemonStoragePtr->boxes[0][3] = mon.box;
    gPokemonStoragePtr->boxes[TOTAL_BOXES_COUNT - 1][IN_BOX_COUNT - 1] = mon.box;

    CreateMonWithIVs(&mon, SPECIES_NINETALES, 1u, 0x22222222u, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
    SetMonData(&mon, MON_DATA_IS_EGG, &isEgg);
    gParties[B_TRAINER_PLAYER][1] = mon;

    CreateMonWithIVs(&mon, SPECIES_CHARMANDER, 50u, 0x33333333u, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
    gParties[B_TRAINER_PLAYER][2] = mon;
    CalculatePlayerPartyCount();

    /* Exact species match: regional form (Alola) and evolved stage (Charizard) stay 0; Egg is excluded. */
    EXPECT_EQ(CustomScout_CountOwnedSpecies(SPECIES_NINETALES), 3u);
    EXPECT_EQ(CustomScout_CountOwnedSpecies(SPECIES_NINETALES_ALOLA), 0u);
    EXPECT_EQ(CustomScout_CountOwnedSpecies(SPECIES_CHARMANDER), 1u);
    EXPECT_EQ(CustomScout_CountOwnedSpecies(SPECIES_CHARIZARD), 0u);

    /* All 4 Phase C / Prism cups unlock Scout Tier 2 on Standard clear and Master bonus on Master clear. */
    for (i = 0; i < ARRAY_COUNT(sMidCups); i++)
    {
        ResetScoutTestEnv();
        CustomSave_GetColosseumCupRecordMut(&gSaveBlock3Ptr->custom, sMidCups[i])->singlesClearRank = 1u;
        EXPECT_EQ(CustomScout_GetUnlockedTier(), 2u);
        EXPECT_EQ(CustomScout_IsTierUnlocked(2u), TRUE);
        EXPECT_EQ(CustomScout_HasMasterBonusForTier(2u), FALSE);

        CustomSave_GetColosseumCupRecordMut(&gSaveBlock3Ptr->custom, sMidCups[i])->doublesClearRank = 2u;
        EXPECT_EQ(CustomScout_HasMasterBonusForTier(1u), TRUE);
        EXPECT_EQ(CustomScout_HasMasterBonusForTier(2u), TRUE);
        EXPECT_EQ(CustomScout_HasMasterBonusForTier(3u), FALSE);
    }

    ResetScoutTestEnv();
}

TEST("CustomScout Phase 4A includes battle-distinct and notable forms separately from base forms")
{
    static const enum Species sPhase4AForms[] = {
        SPECIES_TATSUGIRI_DROOPY,
        SPECIES_TATSUGIRI_STRETCHY,
        SPECIES_PIKACHU_COSPLAY,
        SPECIES_PIKACHU_ROCK_STAR,
        SPECIES_PIKACHU_BELLE,
        SPECIES_PIKACHU_POP_STAR,
        SPECIES_PIKACHU_PHD,
        SPECIES_PIKACHU_LIBRE,
        SPECIES_DUDUNSPARCE_THREE_SEGMENT,
        SPECIES_MAUSHOLD_FOUR,
        SPECIES_SINISTCHA_MASTERPIECE,
        SPECIES_MAGEARNA_ORIGINAL,
    };
    struct Pokemon mon;
    u32 count;
    u32 i;
    u32 k;

    ResetScoutTestEnv();
    count = CustomScout_GetCatalogCount();
    EXPECT_EQ(count, 1163u);

    for (k = 0; k < ARRAY_COUNT(sPhase4AForms); k++)
    {
        bool32 found = FALSE;
        for (i = 0; i < count; i++)
        {
            if (CustomScout_GetCatalogEntry(i)->species == sPhase4AForms[k])
            {
                found = TRUE;
                break;
            }
        }
        EXPECT_EQ(found, TRUE);
    }

    /* Owning Tatsugiri Curly keeps Droopy and Stretchy unowned (exact-species tracking). */
    CreateMonWithIVs(&mon, SPECIES_TATSUGIRI_CURLY, 50u, 0x44444444u, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
    gParties[B_TRAINER_PLAYER][0] = mon;
    CalculatePlayerPartyCount();
    EXPECT_EQ(CustomScout_CountOwnedSpecies(SPECIES_TATSUGIRI_CURLY), 1u);
    EXPECT_EQ(CustomScout_CountOwnedSpecies(SPECIES_TATSUGIRI_DROOPY), 0u);
    EXPECT_EQ(CustomScout_CountOwnedSpecies(SPECIES_TATSUGIRI_STRETCHY), 0u);

    ResetScoutTestEnv();
}

TEST("CustomScout pre-evo option defaults OFF (696 final+exceptions, Happiny excluded) and gates Gacha and Direct Scout")
{
    u16 totalCount;
    u16 finalOrExcCount = 0;
    u16 bulbasaurIdx = 0;
    u16 happinyIdx = 0;
    u32 draw;
    u32 c;
    u32 preEvoSeenWhenOn = 0;
    enum CustomScoutGrantDest dest = CUSTOM_SCOUT_DEST_NONE;
    u32 paid = 0;

    ResetScoutTestEnv();
    CustomEconomy_SetCategoryFreeFlag(CUSTOM_ECON_CAT_SCOUT, TRUE);
    SeedRng(0x24681357u);

    /* Option bit 38 defaults OFF: 696 final+exception species, Happiny excluded, Clefairy/Murkrow/Porygon2 kept. */
    EXPECT_EQ(CustomScout_IsIncludePreEvoEnabled(), FALSE);
    totalCount = CustomScout_GetCatalogCount();
    EXPECT_EQ(totalCount, 1163u);
    for (c = 0; c < totalCount; c++)
    {
        if (CustomScout_IsSpeciesFinalOrException(CustomScout_GetCatalogEntry((u16)c)->species))
            finalOrExcCount++;
    }
    EXPECT_EQ(finalOrExcCount, 696u);

    EXPECT_EQ(CustomScout_IsSpeciesFinalOrException(SPECIES_TAUROS), TRUE);
    EXPECT_EQ(CustomScout_IsSpeciesFinalOrException(SPECIES_FARFETCHD), TRUE);
    EXPECT_EQ(CustomScout_IsSpeciesFinalOrException(SPECIES_SABLEYE), TRUE);
    EXPECT_EQ(CustomScout_IsSpeciesFinalOrException(SPECIES_CRABOMINABLE), TRUE);
    EXPECT_EQ(CustomScout_IsSpeciesFinalOrException(SPECIES_CLEFAIRY), TRUE);
    EXPECT_EQ(CustomScout_IsSpeciesFinalOrException(SPECIES_PORYGON2), TRUE);
    EXPECT_EQ(CustomScout_IsSpeciesFinalOrException(SPECIES_MURKROW), TRUE);

    EXPECT_EQ(CustomScout_IsSpeciesFinalOrException(SPECIES_HAPPINY), FALSE);
    EXPECT_EQ(CustomScout_IsSpeciesFinalOrException(SPECIES_BUDEW), FALSE);
    EXPECT_EQ(CustomScout_IsSpeciesFinalOrException(SPECIES_CLEFFA), FALSE);
    EXPECT_EQ(CustomScout_IsSpeciesFinalOrException(SPECIES_MAGBY), FALSE);
    EXPECT_EQ(CustomScout_IsSpeciesFinalOrException(SPECIES_FARFETCHD_GALAR), FALSE);
    EXPECT_EQ(CustomScout_IsSpeciesFinalOrException(SPECIES_BULBASAUR), FALSE);
    EXPECT_EQ(CustomScout_IsSpeciesInActivePool(SPECIES_HAPPINY), FALSE);

    /* Direct Scout rejects non-exception pre-evos while Option OFF without spending Money. */
    EXPECT_EQ(CustomScout_FindCatalogIndexBySpecies(SPECIES_BULBASAUR, &bulbasaurIdx), TRUE);
    EXPECT_EQ(CustomScout_FindCatalogIndexBySpecies(SPECIES_HAPPINY, &happinyIdx), TRUE);
    EXPECT_EQ(CustomScout_PurchaseDirect(bulbasaurIdx, &dest, NULL, NULL, &paid), CUSTOM_SCOUT_ERR_INVALID_ARG);
    EXPECT_EQ(CustomScout_PurchaseDirect(happinyIdx, &dest, NULL, NULL, &paid), CUSTOM_SCOUT_ERR_INVALID_ARG);
    EXPECT_EQ(dest, CUSTOM_SCOUT_DEST_NONE);

    /* Gacha Tier 0 with Option OFF produces zero non-exception pre-evolutions across 40 draws (360 picks). */
    for (draw = 0; draw < 40; draw++)
    {
        const struct CustomScoutSession *session;
        EXPECT_EQ(CustomScout_StartGacha(0u), CUSTOM_SCOUT_OK);
        session = CustomScout_GetSession();
        for (c = 0; c < CUSTOM_SCOUT_GACHA_CANDIDATE_COUNT; c++)
        {
            enum Species sp = CustomScout_GetCatalogEntry(session->catalogIndices[c])->species;
            EXPECT_EQ(CustomScout_IsSpeciesFinalOrException(sp), TRUE);
        }
    }

    /* Turning Option bit 38 ON enables pre-evolutions in both Direct Scout and Gacha. */
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_SCOUT_INCLUDE_PRE_EVO);
    EXPECT_EQ(CustomScout_IsIncludePreEvoEnabled(), TRUE);
    EXPECT_EQ(CustomScout_IsSpeciesInActivePool(SPECIES_HAPPINY), TRUE);
    EXPECT_EQ(CustomScout_PurchaseDirect(bulbasaurIdx, &dest, NULL, NULL, &paid), CUSTOM_SCOUT_OK);
    EXPECT_EQ(dest, CUSTOM_SCOUT_DEST_PARTY);

    for (draw = 0; draw < 40; draw++)
    {
        const struct CustomScoutSession *session;
        EXPECT_EQ(CustomScout_StartGacha(0u), CUSTOM_SCOUT_OK);
        session = CustomScout_GetSession();
        for (c = 0; c < CUSTOM_SCOUT_GACHA_CANDIDATE_COUNT; c++)
        {
            enum Species sp = CustomScout_GetCatalogEntry(session->catalogIndices[c])->species;
            if (!CustomScout_IsSpeciesFinalOrException(sp))
                preEvoSeenWhenOn++;
        }
    }
    EXPECT_GT(preEvoSeenWhenOn, 0u);

    ResetScoutTestEnv();
}

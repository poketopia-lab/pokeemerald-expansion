#include "global.h"
#include "money.h"
#include "pokemon.h"
#include "pokemon_storage_system.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/species.h"
#include "custom/colosseum.h"
#include "custom/economy.h"
#include "custom/save_data.h"
#include "custom/scout.h"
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

    EXPECT_EQ(CustomScout_FindCatalogIndexBySpecies(SPECIES_SCEPTILE, &sceptileIdx), TRUE);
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
    EXPECT_EQ(CustomScout_FindCatalogIndexBySpecies(SPECIES_SCEPTILE, &sceptileIdx), TRUE);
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

    /* Top up and buy Sceptile (N) */
    CustomEconomy_AddMoney(1u);
    EXPECT_EQ(CustomScout_PurchaseDirect(sceptileIdx, &dest, NULL, NULL, &paid), CUSTOM_SCOUT_OK);
    EXPECT_EQ(dest, CUSTOM_SCOUT_DEST_PARTY);
    EXPECT_EQ(paid, 15000u);
    EXPECT_EQ(CustomEconomy_GetMoney(), 0u);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_SPECIES), SPECIES_SCEPTILE);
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

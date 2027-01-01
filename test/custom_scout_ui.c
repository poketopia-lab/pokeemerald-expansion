#include "global.h"
#include "event_data.h"
#include "malloc.h"
#include "money.h"
#include "pokemon.h"
#include "pokemon_storage_system.h"
#include "constants/abilities.h"
#include "constants/species.h"
#if CUSTOM_BALANCE
#include "custom/balance.h"
#endif
#include "custom/colosseum.h"
#include "custom/economy.h"
#include "custom/mgba_ext.h"
#if CUSTOM_PASSIVE_ABILITY
#include "custom/passive.h"
#endif
#if CUSTOM_POKEDEX_HD_UI
#include "custom/pokedex_ui.h"
#endif
#include "custom/save_data.h"
#include "custom/scout.h"
#include "custom/scout_ui.h"
#include "custom/species_rank.h"
#include "test/test.h"

#if CUSTOM_MGBA_EXT && CUSTOM_SCOUT

static void ResetScoutUiTestEnv(void)
{
    if (CustomPokedexUi_IsOpen())
        CustomPokedexUi_CloseImmediate();
    CustomScout_DiscardSession();
    CustomSave_InitDefaults();
    ZeroPlayerPartyMons();
    memset(gPokemonStoragePtr, 0, sizeof(*gPokemonStoragePtr));
    SetMoney(&gSaveBlock1Ptr->money, 0);
}

TEST("CustomScoutUi HPTA packet ABI is 464 B and publishes header invariants cleanly")
{
    struct CustomMgbaScoutPacket pkt;
    const struct CustomMgbaScoutPacket *last;

    ResetScoutUiTestEnv();
    CustomEconomy_AddMoney(25000u);
    CustomEconomy_AddBp(42u);

    EXPECT_EQ(sizeof(struct CustomMgbaScoutCard), 16u);
    EXPECT_EQ(sizeof(struct CustomMgbaScoutCatalogRow), 16u);
    EXPECT_EQ(sizeof(struct CustomMgbaScoutPacket), 464u);
    EXPECT_EQ(offsetof(struct CustomMgbaScoutPacket, directRankFilter), 0x188u);
    EXPECT_EQ(offsetof(struct CustomMgbaScoutPacket, balanceModeMask), 0x189u);
    EXPECT_EQ(offsetof(struct CustomMgbaScoutPacket, candidatePassiveAbilities), 0x18Au);
    EXPECT_EQ(offsetof(struct CustomMgbaScoutPacket, directPassiveAbilities), 0x19Cu);
    EXPECT_EQ(offsetof(struct CustomMgbaScoutPacket, candidatePassiveUnlockedMask), 0x1ACu);
    EXPECT_EQ(offsetof(struct CustomMgbaScoutPacket, candidateModMasks), 0x1AEu);
    EXPECT_EQ(offsetof(struct CustomMgbaScoutPacket, directModMasks), 0x1B7u);
    EXPECT_EQ(offsetof(struct CustomMgbaScoutPacket, directPassiveUnlockedMask), 0x1BFu);
    EXPECT_EQ(offsetof(struct CustomMgbaScoutPacket, focusedEffStats), 0x1C0u);
    EXPECT_EQ(offsetof(struct CustomMgbaScoutPacket, focusedVanillaStats), 0x1C6u);
    EXPECT_EQ(offsetof(struct CustomMgbaScoutPacket, focusedTeraType), 0x1CCu);
    EXPECT_EQ(offsetof(struct CustomMgbaScoutPacket, focusedAbilitySpecModMask), 0x1CDu);
    EXPECT_EQ(offsetof(struct CustomMgbaScoutPacket, focusedPassiveFlags), 0x1CEu);
    EXPECT_EQ(offsetof(struct CustomMgbaScoutPacket, directFilterPacked), 0x1CFu);
    EXPECT_EQ(sizeof(pkt.directFilterPacked), 1u);

    CustomScoutUi_Init();
    CustomScoutUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.magic, CUSTOM_MGBA_EXT_SCOUT_MAGIC);
    EXPECT_EQ(pkt.version, CUSTOM_MGBA_EXT_ABI_VERSION);
    EXPECT_EQ(pkt.screenId, CUSTOM_MGBA_CMD_SCOUT_V1);
    EXPECT_EQ(pkt.playerMoney, 25000u);
    EXPECT_EQ(pkt.playerBp, 42u);
    EXPECT_EQ(pkt.mode, CUSTOM_MGBA_SCOUT_MODE_GACHA);
    EXPECT_EQ(pkt.phase, CUSTOM_MGBA_SCOUT_PHASE_SETUP);
    EXPECT_EQ(pkt.unlockedTier, 0u);
    EXPECT_EQ(pkt.selectedTier, 0u);
    EXPECT_EQ(pkt.activeCost, 3000u);
    EXPECT_EQ(pkt.activeWeights[0], 75u);
    EXPECT_EQ(pkt.activeWeights[1], 25u);
    EXPECT_EQ(pkt.directTotal, 696u);
    EXPECT_EQ(pkt.directRankFilter, 0u);
    EXPECT_EQ(CUSTOM_MGBA_SCOUT_GET_EVO_FILTER(pkt.directFilterPacked), CUSTOM_MGBA_SCOUT_EVO_FINAL_OR_EXC);
    EXPECT_EQ((u8)(pkt.freeFlags & CUSTOM_MGBA_SCOUT_FREE_FLAG_PRE_EVO_POOL), 0u);
    EXPECT_EQ(pkt.directVisibleCount, CUSTOM_MGBA_SCOUT_DIRECT_VISIBLE);

    CustomScoutUi_Publish();
    last = CustomMgbaExt_GetLastScoutPacket();
    EXPECT_EQ(last->magic, CUSTOM_MGBA_EXT_SCOUT_MAGIC);
    EXPECT_EQ(last->screenId, CUSTOM_MGBA_CMD_SCOUT_V1);
    EXPECT_GT(last->sequence, 0u);
}

TEST("CustomScoutUi drives Gacha SETUP -> PICK9 -> Summary -> CONFIRM -> RESULT and preserves 9 candidates")
{
    const struct CustomScoutUiState *st;
    u16 snapSpecies[CUSTOM_SCOUT_GACHA_CANDIDATE_COUNT];
    u32 i;
    u16 expectedSpecies;

    ResetScoutUiTestEnv();
    CustomEconomy_AddMoney(10000u);
    CustomScoutUi_Init();

    /* Step onto locked Tier 1 and verify A rejects without spending Money */
    EXPECT_EQ(CustomScoutUi_StepInput(DPAD_DOWN, 0), TRUE);
    EXPECT_EQ(CustomScoutUi_GetState()->selectedTier, 1u);
    EXPECT_EQ(CustomScoutUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomScoutUi_GetState()->phase, CUSTOM_MGBA_SCOUT_PHASE_SETUP);
    EXPECT_EQ(CustomScoutUi_GetState()->statusCode, CUSTOM_SCOUT_ERR_TIER_LOCKED);
    EXPECT_EQ(CustomEconomy_GetMoney(), 10000u);

    /* Step back to Tier 0 and roll 9 candidates */
    EXPECT_EQ(CustomScoutUi_StepInput(DPAD_UP, 0), TRUE);
    EXPECT_EQ(CustomScoutUi_GetState()->selectedTier, 0u);
    EXPECT_EQ(CustomScoutUi_StepInput(A_BUTTON, 0), TRUE);

    st = CustomScoutUi_GetState();
    EXPECT_EQ(st->phase, CUSTOM_MGBA_SCOUT_PHASE_PICK9);
    EXPECT_EQ(st->gachaCursor, 0u);
    EXPECT_EQ(CustomEconomy_GetMoney(), 7000u);

    /* Move 3x3 cursor: Right -> (0,1)=1, Down -> (1,1)=4 */
    EXPECT_EQ(CustomScoutUi_StepInput(DPAD_RIGHT, 0), TRUE);
    EXPECT_EQ(CustomScoutUi_StepInput(DPAD_DOWN, 0), TRUE);
    EXPECT_EQ(CustomScoutUi_GetState()->gachaCursor, 4u);

    for (i = 0; i < CUSTOM_SCOUT_GACHA_CANDIDATE_COUNT; i++)
    {
        struct Pokemon copy = CustomScout_GetSession()->candidates[i];
        snapSpecies[i] = (u16)GetMonData(&copy, MON_DATA_SPECIES);
    }

    /* Option 3: [X] (or legacy SELECT) requests Summary while preserving exact 9 candidates and cursor == 4 */
    EXPECT_EQ(CustomScoutUi_StepInput(0, CUSTOM_MGBA_VKEY_X), TRUE);
    EXPECT_EQ(CustomScoutUi_GetState()->pendingSummary, TRUE);
    CustomScoutUi_AckPendingSummary();
    EXPECT_EQ(CustomScoutUi_StepInput(0, 0), TRUE);
    EXPECT_EQ(CustomScoutUi_GetState()->phase, CUSTOM_MGBA_SCOUT_PHASE_PICK9);
    EXPECT_EQ(CustomScoutUi_GetState()->gachaCursor, 4u);
    for (i = 0; i < CUSTOM_SCOUT_GACHA_CANDIDATE_COUNT; i++)
    {
        struct Pokemon copy = CustomScout_GetSession()->candidates[i];
        EXPECT_EQ(GetMonData(&copy, MON_DATA_SPECIES), snapSpecies[i]);
    }

#if CUSTOM_POKEDEX_HD_UI
    /* Unified [START] opens inline HPTK Pokedex focused on cursor 4 and [B] returns with session intact */
    EXPECT_EQ(CustomScoutUi_StepInput(START_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomScoutUi_GetState()->viewingPokedex, TRUE);
    EXPECT_EQ(CustomPokedexUi_IsOpen(), TRUE);
    EXPECT_EQ(CustomMgbaExt_GetLastPokedexPacket()->currentSpecies, snapSpecies[4]);
    EXPECT_EQ(CustomScoutUi_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomScoutUi_GetState()->viewingPokedex, FALSE);
    EXPECT_EQ(CustomPokedexUi_IsOpen(), FALSE);
    EXPECT_EQ(CustomScoutUi_GetState()->phase, CUSTOM_MGBA_SCOUT_PHASE_PICK9);
    EXPECT_EQ(CustomScoutUi_GetState()->gachaCursor, 4u);
    for (i = 0; i < CUSTOM_SCOUT_GACHA_CANDIDATE_COUNT; i++)
    {
        struct Pokemon copy = CustomScout_GetSession()->candidates[i];
        EXPECT_EQ(GetMonData(&copy, MON_DATA_SPECIES), snapSpecies[i]);
    }
#endif

    /* A opens CONFIRM; A confirms grant into Party and enters RESULT */
    expectedSpecies = snapSpecies[4];
    EXPECT_EQ(CustomScoutUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomScoutUi_GetState()->phase, CUSTOM_MGBA_SCOUT_PHASE_CONFIRM);
    EXPECT_EQ(CustomScoutUi_StepInput(A_BUTTON, 0), TRUE);

    st = CustomScoutUi_GetState();
    EXPECT_EQ(st->phase, CUSTOM_MGBA_SCOUT_PHASE_RESULT);
    /* Batched Auto-Save marks shared dirty flag without blocking per-pull pendingAutosave. */
    EXPECT_EQ(CustomScoutUi_HasPendingAutosave(), FALSE);
    EXPECT_EQ(CustomSave_IsAutosaveDirty(), TRUE);
    CustomSave_ClearAutosaveDirty();
    EXPECT_EQ(st->resultSpecies, expectedSpecies);
    EXPECT_EQ(st->resultDest, CUSTOM_SCOUT_DEST_PARTY);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_SPECIES), expectedSpecies);

    /* A returns to SETUP and B exits cleanly */
    EXPECT_EQ(CustomScoutUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomScoutUi_GetState()->phase, CUSTOM_MGBA_SCOUT_PHASE_SETUP);
    EXPECT_EQ(CustomScoutUi_StepInput(B_BUTTON, 0), FALSE);
}

TEST("CustomScoutUi PICK9 B leave confirmation defaults safely to NO and discards without refund on YES")
{
    ResetScoutUiTestEnv();
    CustomEconomy_AddMoney(5000u);
    CustomScoutUi_Init();

    /* Roll Tier 0 (5,000 -> 2,000) */
    EXPECT_EQ(CustomScoutUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomScoutUi_GetState()->phase, CUSTOM_MGBA_SCOUT_PHASE_PICK9);
    EXPECT_EQ(CustomEconomy_GetMoney(), 2000u);

    /* B opens EXIT_CONFIRM defaulting to 0 (NO); pressing A returns safely to PICK9 */
    EXPECT_EQ(CustomScoutUi_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomScoutUi_GetState()->phase, CUSTOM_MGBA_SCOUT_PHASE_EXIT_CONFIRM);
    EXPECT_EQ(CustomScoutUi_GetState()->confirmCursor, 0u);
    EXPECT_EQ(CustomScoutUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomScoutUi_GetState()->phase, CUSTOM_MGBA_SCOUT_PHASE_PICK9);
    EXPECT_EQ(CustomScout_GetSession()->active, TRUE);

    /* B -> Right (select YES=1) -> A discards session without refunding 3,000 yen */
    EXPECT_EQ(CustomScoutUi_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomScoutUi_StepInput(DPAD_RIGHT, 0), TRUE);
    EXPECT_EQ(CustomScoutUi_GetState()->confirmCursor, 1u);
    EXPECT_EQ(CustomScoutUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomScoutUi_GetState()->phase, CUSTOM_MGBA_SCOUT_PHASE_SETUP);
    EXPECT_EQ(CustomScout_GetSession()->active, FALSE);
    EXPECT_EQ(CustomEconomy_GetMoney(), 2000u);
}

TEST("CustomScoutUi Direct Scout tab supports L/R toggle, sort cycling, lock rejection, and purchase")
{
    struct CustomMgbaScoutPacket pkt;
    u16 firstSpecies;

    ResetScoutUiTestEnv();
    CustomEconomy_AddMoney(20000u);
    CustomScoutUi_Init();

    /* R switches to Direct Scout tab */
    EXPECT_EQ(CustomScoutUi_StepInput(R_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomScoutUi_GetState()->mode, CUSTOM_MGBA_SCOUT_MODE_DIRECT);

    /* Open unified [Y] Filter/Sort modal (Row 0 = Sort) and cycle through all 6 modes */
    EXPECT_EQ(CustomScoutUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);
    EXPECT_EQ(CustomScoutUi_StepInput(DPAD_RIGHT, 0), TRUE);
    EXPECT_EQ(CustomScoutUi_GetState()->directSortMode, CUSTOM_MGBA_SCOUT_SORT_TYPE);
    EXPECT_EQ(CustomScoutUi_StepInput(DPAD_RIGHT, 0), TRUE);
    EXPECT_EQ(CustomScoutUi_GetState()->directSortMode, CUSTOM_MGBA_SCOUT_SORT_PRICE_ASC);
    EXPECT_EQ(CustomScoutUi_StepInput(DPAD_RIGHT, 0), TRUE);
    EXPECT_EQ(CustomScoutUi_GetState()->directSortMode, CUSTOM_MGBA_SCOUT_SORT_PRICE_DESC);
    EXPECT_EQ(CustomScoutUi_StepInput(B_BUTTON, 0), TRUE); /* Close modal */

    /* Top entry in PRICE_DESC is UR (Tier 3 locked) -> A rejects cleanly */
    EXPECT_EQ(CustomScoutUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomScoutUi_GetState()->phase, CUSTOM_MGBA_SCOUT_PHASE_SETUP);
    EXPECT_EQ(CustomScoutUi_GetState()->statusCode, CUSTOM_SCOUT_ERR_TIER_LOCKED);
    EXPECT_EQ(CustomEconomy_GetMoney(), 20000u);

    /* Reopen [Y] modal and advance to COST_DESC (EX at top) and COST_ASC (F at top) */
    EXPECT_EQ(CustomScoutUi_StepInput(0, 0), TRUE);
    EXPECT_EQ(CustomScoutUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);
    EXPECT_EQ(CustomScoutUi_StepInput(DPAD_RIGHT, 0), TRUE);
    EXPECT_EQ(CustomScoutUi_GetState()->directSortMode, CUSTOM_MGBA_SCOUT_SORT_COST_DESC);
    CustomScoutUi_BuildPacket(&pkt);
    EXPECT_EQ(CustomSpeciesRank_GetTier(pkt.directRows[0].species), CUSTOM_SPECIES_TIER_EX);
    EXPECT_EQ(strcmp((const char *)pkt.statusUtf8, "並替：コスト高い順"), 0);

    EXPECT_EQ(CustomScoutUi_StepInput(DPAD_RIGHT, 0), TRUE);
    EXPECT_EQ(CustomScoutUi_GetState()->directSortMode, CUSTOM_MGBA_SCOUT_SORT_COST_ASC);
    CustomScoutUi_BuildPacket(&pkt);
    EXPECT_EQ(CustomSpeciesRank_GetTier(pkt.directRows[0].species), CUSTOM_SPECIES_TIER_F);
    EXPECT_EQ(strcmp((const char *)pkt.statusUtf8, "並替：コスト低い順"), 0);

    /* Cycle back to TIER sort (Tier 0 N entry at top), close modal, and buy it for 15,000 yen */
    EXPECT_EQ(CustomScoutUi_StepInput(DPAD_RIGHT, 0), TRUE);
    EXPECT_EQ(CustomScoutUi_GetState()->directSortMode, CUSTOM_MGBA_SCOUT_SORT_TIER);
    EXPECT_EQ(CustomScoutUi_StepInput(B_BUTTON, 0), TRUE);

    CustomScoutUi_BuildPacket(&pkt);
    firstSpecies = pkt.directRows[0].species;
    EXPECT_EQ(pkt.directRows[0].unlocked, 1u);
    EXPECT_EQ(pkt.directRows[0].price, 15000u);

    EXPECT_EQ(CustomScoutUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomScoutUi_GetState()->phase, CUSTOM_MGBA_SCOUT_PHASE_CONFIRM);
    EXPECT_EQ(CustomScoutUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomScoutUi_GetState()->phase, CUSTOM_MGBA_SCOUT_PHASE_RESULT);
    /* Batched Auto-Save marks shared dirty flag without blocking per-purchase pendingAutosave. */
    EXPECT_EQ(CustomScoutUi_HasPendingAutosave(), FALSE);
    EXPECT_EQ(CustomSave_IsAutosaveDirty(), TRUE);
    CustomSave_ClearAutosaveDirty();
    EXPECT_EQ(CustomScoutUi_GetState()->resultSpecies, firstSpecies);
    EXPECT_EQ(CustomEconomy_GetMoney(), 5000u);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_SPECIES), firstSpecies);
}

TEST("CustomScoutUi Direct Scout [SELECT] rank filter, [X]/[START] Pokedex, and [ZL]/[ZR] 5-page jump")
{
    u16 expectedCounts[CUSTOM_SPECIES_MACRO_COUNT + 1] = { 0 };
    static const char *const sExpectedToasts[CUSTOM_SPECIES_MACRO_COUNT + 1] = {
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
    struct CustomMgbaScoutPacket pkt;
    const u16 *tierOrder;
    u32 i;
    u8 filterState;
    u16 boughtSpecies;

    {
        u16 totalCat = CustomScout_GetCatalogCount();
        for (i = 0; i < totalCat; i++)
        {
            const struct CustomScoutEntry *entry = CustomScout_GetCatalogEntry((u16)i);
            if (!CustomScout_IsSpeciesFinalOrException(entry->species))
                continue;
            expectedCounts[0]++;
            expectedCounts[(u8)CustomSpeciesRank_GetMacroTier(entry->species) + 1u]++;
        }
    }
    EXPECT_EQ(expectedCounts[0], 696u);

    ResetScoutUiTestEnv();
    CustomEconomy_AddMoney(20000u);
    CustomScoutUi_Init();
    EXPECT_EQ(CustomScoutUi_StepInput(R_BUTTON, 0), TRUE);

    /* [ZL] clamps at 0; [ZR] jumps +40 rows (5 pages) and keeps cursor visible */
    EXPECT_EQ(CustomScoutUi_StepInput(0, CUSTOM_MGBA_VKEY_ZL), TRUE);
    EXPECT_EQ(CustomScoutUi_GetState()->directCursor, 0u);
    EXPECT_EQ(CustomScoutUi_StepInput(0, 0), TRUE);

    EXPECT_EQ(CustomScoutUi_StepInput(0, CUSTOM_MGBA_VKEY_ZR), TRUE);
    EXPECT_EQ(CustomScoutUi_GetState()->directCursor, 40u);
    EXPECT_EQ(CustomScoutUi_StepInput(0, 0), TRUE);
    EXPECT_EQ(CustomScoutUi_StepInput(0, CUSTOM_MGBA_VKEY_ZR), TRUE);
    EXPECT_EQ(CustomScoutUi_GetState()->directCursor, 80u);

    CustomScoutUi_BuildPacket(&pkt);
    tierOrder = CustomScout_GetDirectSortOrder(CUSTOM_MGBA_SCOUT_SORT_TIER);
    EXPECT_EQ(pkt.directTotal, expectedCounts[0]);
    EXPECT_EQ(pkt.directVisibleCount, 8u);
    EXPECT_LE(pkt.directScroll, pkt.directCursor);
    EXPECT_LT(pkt.directCursor, pkt.directScroll + CUSTOM_MGBA_SCOUT_DIRECT_VISIBLE);
    {
        u16 totalCat = CustomScout_GetCatalogCount();
        u16 matched = 0;
        u16 expectedRow = 0;
        for (i = 0; i < totalCat && expectedRow < pkt.directVisibleCount; i++)
        {
            const struct CustomScoutEntry *ent = CustomScout_GetCatalogEntry(tierOrder[i]);
            if (!CustomScout_IsSpeciesFinalOrException(ent->species))
                continue;
            if (matched >= pkt.directScroll)
            {
                EXPECT_EQ(pkt.directRows[expectedRow].catalogIndex, tierOrder[i]);
                expectedRow++;
            }
            matched++;
        }
        EXPECT_EQ(expectedRow, pkt.directVisibleCount);
    }

    /* Jump past end clamps cleanly to (directTotal - 1); [ZL] steps back 40 rows */
    {
        u16 total = expectedCounts[0];
        for (i = 0; i < 40; i++)
        {
            EXPECT_EQ(CustomScoutUi_StepInput(0, 0), TRUE);
            EXPECT_EQ(CustomScoutUi_StepInput(0, CUSTOM_MGBA_VKEY_ZR), TRUE);
        }
        EXPECT_EQ(CustomScoutUi_GetState()->directCursor, total - 1u);
        EXPECT_EQ(CustomScoutUi_StepInput(0, 0), TRUE);
        EXPECT_EQ(CustomScoutUi_StepInput(0, CUSTOM_MGBA_VKEY_ZL), TRUE);
        EXPECT_EQ(CustomScoutUi_GetState()->directCursor, total - 41u);
    }

    /* Cycle [SELECT] through all 10 filter states: 0 (ALL) -> 1 (F) .. 9 (EX) -> 0 (ALL) */
    for (filterState = 1; filterState <= CUSTOM_SPECIES_MACRO_COUNT; filterState++)
    {
        u8 expectedVis = (expectedCounts[filterState] < CUSTOM_MGBA_SCOUT_DIRECT_VISIBLE)
            ? (u8)expectedCounts[filterState]
            : CUSTOM_MGBA_SCOUT_DIRECT_VISIBLE;
        EXPECT_EQ(CustomScoutUi_StepInput(SELECT_BUTTON, 0), TRUE);
        CustomScoutUi_BuildPacket(&pkt);
        EXPECT_EQ(pkt.directRankFilter, filterState);
        EXPECT_EQ(pkt.directCursor, 0u);
        EXPECT_EQ(pkt.directScroll, 0u);
        EXPECT_EQ(pkt.directTotal, expectedCounts[filterState]);
        EXPECT_EQ(pkt.directVisibleCount, expectedVis);
        EXPECT_EQ(strcmp((const char *)pkt.statusUtf8, sExpectedToasts[filterState]), 0);
        for (i = 0; i < pkt.directVisibleCount; i++)
            EXPECT_EQ(CustomSpeciesRank_GetMacroTier(pkt.directRows[i].species), (enum CustomSpeciesMacroTier)(filterState - 1u));
    }

    /* Wrap back to 0 (ALL) */
    EXPECT_EQ(CustomScoutUi_StepInput(SELECT_BUTTON, 0), TRUE);
    CustomScoutUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.directRankFilter, 0u);
    EXPECT_EQ(pkt.directTotal, expectedCounts[0]);
    EXPECT_EQ(strcmp((const char *)pkt.statusUtf8, sExpectedToasts[0]), 0);

#if CUSTOM_POKEDEX_HD_UI
    /* Option 3: [X] and [START] both open inline HPTK Pokedex focused on directCursor and [B] returns */
    EXPECT_EQ(CustomScoutUi_StepInput(0, 0), TRUE);
    EXPECT_EQ(CustomScoutUi_StepInput(0, CUSTOM_MGBA_VKEY_X), TRUE);
    EXPECT_EQ(CustomScoutUi_GetState()->viewingPokedex, TRUE);
    EXPECT_EQ(CustomMgbaExt_GetLastPokedexPacket()->currentSpecies, pkt.directRows[0].species);
    EXPECT_EQ(CustomScoutUi_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomScoutUi_GetState()->viewingPokedex, FALSE);

    EXPECT_EQ(CustomScoutUi_StepInput(START_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomScoutUi_GetState()->viewingPokedex, TRUE);
    EXPECT_EQ(CustomScoutUi_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomScoutUi_GetState()->viewingPokedex, FALSE);
#endif
    /* Filter to Rank F (1) via [SELECT] and confirm direct purchase grants the filtered Rank F species */
    EXPECT_EQ(CustomScoutUi_StepInput(SELECT_BUTTON, 0), TRUE);
    CustomScoutUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.directRankFilter, 1u);
    boughtSpecies = pkt.directRows[0].species;
    EXPECT_EQ(CustomSpeciesRank_GetMacroTier(boughtSpecies), CUSTOM_SPECIES_MACRO_F);
    EXPECT_EQ(CustomScoutUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomScoutUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomScoutUi_GetState()->phase, CUSTOM_MGBA_SCOUT_PHASE_RESULT);
    EXPECT_EQ(CustomScoutUi_GetState()->resultSpecies, boughtSpecies);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_SPECIES), boughtSpecies);
}

#if CUSTOM_BALANCE
static bool32 FindDirectScoutRowForSpecies(enum Species targetSpecies, struct CustomMgbaScoutCatalogRow *outRow, u8 *outModeMask)
{
    const u16 *tierOrder = CustomScout_GetDirectSortOrder(CUSTOM_MGBA_SCOUT_SORT_TIER);
    u16 total = CustomScout_GetCatalogCount();
    u16 pos;
    u16 cur;
    struct CustomMgbaScoutPacket pkt;
    u32 i;

    if (tierOrder == NULL || outRow == NULL)
        return FALSE;

    // Locate targetSpecies inside the filtered Tier-sorted Direct Scout list.
    {
        u16 filteredPos = 0;
        bool32 foundTarget = FALSE;
        for (pos = 0; pos < total; pos++)
        {
            const struct CustomScoutEntry *entry = CustomScout_GetCatalogEntry(tierOrder[pos]);
            if (entry == NULL || !CustomScout_IsSpeciesFinalOrException(entry->species))
                continue;
            if (entry->species == targetSpecies)
            {
                pos = filteredPos;
                foundTarget = TRUE;
                break;
            }
            filteredPos++;
        }
        if (!foundTarget)
            return FALSE;
    }

    // Reset Direct Scout to index 0, then page + step cursor onto pos so it is visible.
    CustomScoutUi_Init();
    CustomScoutUi_StepInput(R_BUTTON, 0);
    cur = 0;
    while (cur + 40u <= pos)
    {
        CustomScoutUi_StepInput(0, CUSTOM_MGBA_VKEY_ZR);
        CustomScoutUi_StepInput(0, 0);
        cur = (u16)(cur + 40u);
    }
    while (cur + CUSTOM_MGBA_SCOUT_DIRECT_VISIBLE <= pos)
    {
        CustomScoutUi_StepInput(DPAD_RIGHT, 0);
        cur = (u16)(cur + CUSTOM_MGBA_SCOUT_DIRECT_VISIBLE);
    }
    while (cur < pos)
    {
        CustomScoutUi_StepInput(DPAD_DOWN, 0);
        cur++;
    }

    CustomScoutUi_BuildPacket(&pkt);
    if (outModeMask != NULL)
        *outModeMask = pkt.balanceModeMask;
    for (i = 0; i < pkt.directVisibleCount; i++)
    {
        if (pkt.directRows[i].species == targetSpecies)
        {
            *outRow = pkt.directRows[i];
            return TRUE;
        }
    }
    return FALSE;
}

TEST("CustomScoutUi Direct Scout HPTA reflects Balance Mode OFF -> ON -> OFF ability/type parity and balanceModeMask")
{
    struct CustomSaveData *savedCustom = Alloc(sizeof(*savedCustom));
    struct CustomMgbaScoutCatalogRow row;
    u8 mask = 0xFFu;

    EXPECT(savedCustom != NULL);
    *savedCustom = gSaveBlock3Ptr->custom;
    ResetScoutUiTestEnv();

    /* Default Champions ON exposes bit 6; turning Champions OFF yields exact 0x00 baseline. */
    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomBalance_SetBonusMovesEnabled(FALSE);
#if CUSTOM_PASSIVE_ABILITY
    CustomPassive_SetEnabled(FALSE);
#endif
    EXPECT_EQ(FindDirectScoutRowForSpecies(SPECIES_LEDIAN, &row, &mask), TRUE);
    EXPECT_EQ(mask, CUSTOM_BALANCE_MODE_MASK_CHAMPIONS);
    CustomBalance_SetChampionsModeEnabled(FALSE);
    EXPECT_EQ(FindDirectScoutRowForSpecies(SPECIES_LEDIAN, &row, &mask), TRUE);
    EXPECT_EQ(mask, 0x00u);
    EXPECT_EQ(row.ability, ABILITY_IRON_FIST);
    EXPECT_EQ(row.type1, TYPE_BUG);
    EXPECT_EQ(row.type2, TYPE_FLYING);

    EXPECT_EQ(FindDirectScoutRowForSpecies(SPECIES_FARFETCHD, &row, &mask), TRUE);
    EXPECT_EQ(mask, 0x00u);
    EXPECT_EQ(row.ability, ABILITY_DEFIANT);
    EXPECT_EQ(row.type1, TYPE_NORMAL);
    EXPECT_EQ(row.type2, TYPE_FLYING);

    EXPECT_EQ(FindDirectScoutRowForSpecies(SPECIES_PARASECT, &row, &mask), TRUE);
    EXPECT_EQ(mask, 0x00u);
    EXPECT_EQ(row.ability, ABILITY_DRY_SKIN);
    EXPECT_EQ(row.type1, TYPE_BUG);
    EXPECT_EQ(row.type2, TYPE_GRASS);

    /* ON: Balance abilities, Balance types, and balanceModeMask == 0x0F. */
    CustomBalance_SetBalanceModeEnabled(TRUE);
    EXPECT_EQ(FindDirectScoutRowForSpecies(SPECIES_LEDIAN, &row, &mask), TRUE);
    EXPECT_EQ(mask, 0x0Fu);
    EXPECT_EQ(row.ability, ABILITY_TINTED_LENS);
    EXPECT_EQ(row.type1, TYPE_BUG);
    EXPECT_EQ(row.type2, TYPE_FIGHTING);

    EXPECT_EQ(FindDirectScoutRowForSpecies(SPECIES_FARFETCHD, &row, &mask), TRUE);
    EXPECT_EQ(mask, 0x0Fu);
    EXPECT_EQ(row.ability, ABILITY_DEFIANT);
    EXPECT_EQ(row.type1, TYPE_FIGHTING);
    EXPECT_EQ(row.type2, TYPE_FLYING);

    EXPECT_EQ(FindDirectScoutRowForSpecies(SPECIES_PARASECT, &row, &mask), TRUE);
    EXPECT_EQ(mask, 0x0Fu);
    EXPECT_EQ(row.ability, ABILITY_DRY_SKIN);
    EXPECT_EQ(row.type1, TYPE_BUG);
    EXPECT_EQ(row.type2, TYPE_GHOST);

    CustomScoutUi_Publish();
    EXPECT_EQ(CustomMgbaExt_GetLastScoutPacket()->balanceModeMask, 0x0Fu);

    /* Back OFF: exact vanilla restoration and balanceModeMask == 0. */
    CustomBalance_SetBalanceModeEnabled(FALSE);
    EXPECT_EQ(FindDirectScoutRowForSpecies(SPECIES_LEDIAN, &row, &mask), TRUE);
    EXPECT_EQ(mask, 0x00u);
    EXPECT_EQ(row.ability, ABILITY_IRON_FIST);
    EXPECT_EQ(row.type1, TYPE_BUG);
    EXPECT_EQ(row.type2, TYPE_FLYING);

    EXPECT_EQ(FindDirectScoutRowForSpecies(SPECIES_FARFETCHD, &row, &mask), TRUE);
    EXPECT_EQ(mask, 0x00u);
    EXPECT_EQ(row.ability, ABILITY_DEFIANT);
    EXPECT_EQ(row.type1, TYPE_NORMAL);
    EXPECT_EQ(row.type2, TYPE_FLYING);

    EXPECT_EQ(FindDirectScoutRowForSpecies(SPECIES_PARASECT, &row, &mask), TRUE);
    EXPECT_EQ(mask, 0x00u);
    EXPECT_EQ(row.ability, ABILITY_DRY_SKIN);
    EXPECT_EQ(row.type1, TYPE_BUG);
    EXPECT_EQ(row.type2, TYPE_GRASS);

    ResetScoutUiTestEnv();
    gSaveBlock3Ptr->custom = *savedCustom;
    Free(savedCustom);
}

#if CUSTOM_PASSIVE_ABILITY
TEST("CustomScoutUi HPTA populates passive, unlock flags, modMasks, BST deltas, and Gacha SETUP Pokedex")
{
    struct CustomSaveData *savedCustom = Alloc(sizeof(*savedCustom));
    struct CustomMgbaScoutPacket pkt;
    struct CustomMgbaScoutCatalogRow row;
    u8 mask = 0;
    u32 i;
    enum Ability expectedLedianPassive;
    u8 reqExp;

    EXPECT(savedCustom != NULL);
    *savedCustom = gSaveBlock3Ptr->custom;
    ResetScoutUiTestEnv();
    CustomEconomy_AddMoney(20000u);

    /* Gacha SETUP [START] opens inline HPTK Pokedex and [B] returns cleanly to SETUP */
#if CUSTOM_POKEDEX_HD_UI
    CustomScoutUi_Init();
    EXPECT_EQ(CustomScoutUi_StepInput(START_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomScoutUi_GetState()->viewingPokedex, TRUE);
    EXPECT_EQ(CustomPokedexUi_IsOpen(), TRUE);
    EXPECT_EQ(CustomScoutUi_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomScoutUi_GetState()->viewingPokedex, FALSE);
    EXPECT_EQ(CustomScoutUi_GetState()->phase, CUSTOM_MGBA_SCOUT_PHASE_SETUP);
#endif

    /* Baseline OFF: passive slots are 0, modMasks are 0, focused eff == vanilla stats */
    CustomBalance_SetChampionsModeEnabled(FALSE);
    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomBalance_SetBonusMovesEnabled(FALSE);
    CustomPassive_SetEnabled(FALSE);
    CustomPassive_SetAllUnlockedMode(FALSE);

    EXPECT_EQ(FindDirectScoutRowForSpecies(SPECIES_LEDIAN, &row, &mask), TRUE);
    CustomScoutUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.balanceModeMask, 0x00u);
    EXPECT_EQ(pkt.directPassiveAbilities[pkt.directCursor - pkt.directScroll], 0u);
    EXPECT_EQ(pkt.directModMasks[pkt.directCursor - pkt.directScroll], 0u);
    EXPECT_EQ(pkt.directPassiveUnlockedMask, 0u);
    EXPECT_EQ(pkt.focusedPassiveFlags, 0u);
    for (i = 0; i < 6; i++)
        EXPECT_EQ(pkt.focusedEffStats[i], pkt.focusedVanillaStats[i]);

    /* Enable Champions + Balance + Bonus + Passive (locked EXP = 0) */
    CustomBalance_SetChampionsModeEnabled(TRUE);
    CustomBalance_SetBalanceModeEnabled(TRUE);
    CustomBalance_SetBonusMovesEnabled(TRUE);
    CustomPassive_SetEnabled(TRUE);
    expectedLedianPassive = CustomPassive_GetSpeciesPassive(SPECIES_LEDIAN);
    EXPECT_NE(expectedLedianPassive, ABILITY_NONE);

    EXPECT_EQ(FindDirectScoutRowForSpecies(SPECIES_LEDIAN, &row, &mask), TRUE);
    CustomScoutUi_BuildPacket(&pkt);
    {
        u32 rel = pkt.directCursor - pkt.directScroll;
        EXPECT_EQ(pkt.balanceModeMask, (u8)(0x0Fu | CUSTOM_BALANCE_MODE_MASK_BONUS_MOVES
                                          | CUSTOM_BALANCE_MODE_MASK_PASSIVE
                                          | CUSTOM_BALANCE_MODE_MASK_CHAMPIONS));
        EXPECT_EQ(pkt.directPassiveAbilities[rel], (u16)expectedLedianPassive);
        EXPECT_EQ((pkt.directPassiveUnlockedMask & (1u << rel)), 0u);
        EXPECT_NE((pkt.directModMasks[rel] & CUSTOM_POKEDEX_MOD_STATS), 0u);
        EXPECT_NE((pkt.directModMasks[rel] & CUSTOM_POKEDEX_MOD_TYPES), 0u);
        EXPECT_NE((pkt.directModMasks[rel] & CUSTOM_POKEDEX_MOD_ABILITIES), 0u);
        EXPECT_EQ(pkt.focusedPassiveFlags, 0u);
        EXPECT_GT(pkt.focusedEffStats[1], pkt.focusedVanillaStats[1]);
    }

    /* Unlock Ledian passive via EXP -> UNLOCKED bit set without ALL_UNLOCKED */
    reqExp = CustomPassive_GetRequiredExp(SPECIES_LEDIAN);
    CustomPassive_SetSpeciesExp(SPECIES_LEDIAN, reqExp);
    CustomScoutUi_BuildPacket(&pkt);
    {
        u32 rel = pkt.directCursor - pkt.directScroll;
        EXPECT_NE((pkt.directPassiveUnlockedMask & (1u << rel)), 0u);
        EXPECT_EQ(pkt.focusedPassiveFlags, CUSTOM_MGBA_PASSIVE_FLAG_UNLOCKED);
    }

    /* All-Unlocked mode sets both UNLOCKED and ALL_UNLOCKED flags */
    CustomPassive_SetSpeciesExp(SPECIES_LEDIAN, 0u);
    CustomPassive_SetAllUnlockedMode(TRUE);
    CustomScoutUi_BuildPacket(&pkt);
    {
        u32 rel = pkt.directCursor - pkt.directScroll;
        EXPECT_NE((pkt.directPassiveUnlockedMask & (1u << rel)), 0u);
        EXPECT_EQ(pkt.focusedPassiveFlags,
                  (u8)(CUSTOM_MGBA_PASSIVE_FLAG_UNLOCKED | CUSTOM_MGBA_PASSIVE_FLAG_ALL_UNLOCKED));
    }

    /* Roll Gacha PICK9 and verify candidatePassiveAbilities + focusedEffStats are populated */
    CustomScoutUi_Init();
    EXPECT_EQ(CustomScoutUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomScoutUi_GetState()->phase, CUSTOM_MGBA_SCOUT_PHASE_PICK9);
    CustomScoutUi_BuildPacket(&pkt);
    for (i = 0; i < CUSTOM_MGBA_SCOUT_CANDIDATE_COUNT; i++)
    {
        enum Species sp = (enum Species)pkt.candidates[i].species;
        EXPECT_EQ(pkt.candidatePassiveAbilities[i], (u16)CustomPassive_GetSpeciesPassive(sp));
        if (pkt.candidatePassiveAbilities[i] != 0u)
            EXPECT_NE((pkt.candidatePassiveUnlockedMask & (1u << i)), 0u);
    }
    EXPECT_GT(pkt.focusedEffStats[0], 0u);
    EXPECT_EQ(pkt.focusedTeraType, pkt.candidates[0].teraType);

    ResetScoutUiTestEnv();
    gSaveBlock3Ptr->custom = *savedCustom;
    Free(savedCustom);
}
#endif // CUSTOM_PASSIVE_ABILITY
#endif // CUSTOM_BALANCE

TEST("CustomScoutUi ScriptLaunch safely bypasses on stock mGBA without HD host")
{
    ResetScoutUiTestEnv();
    gSpecialVar_Result = TRUE;
    CustomScoutUi_ScriptLaunch(NULL);
    EXPECT_EQ(gSpecialVar_Result, FALSE);
}

TEST("CustomScoutUi HPTA populates ownedCount on Gacha cards and Direct rows and updates after claim or purchase")
{
    struct CustomMgbaScoutPacket pkt;
    struct Pokemon mon;
    u16 card0Species;
    u32 i;

    ResetScoutUiTestEnv();
    CustomEconomy_AddMoney(50000u);
    CustomScoutUi_Init();

    /* Roll Gacha Tier 0: fresh save reports ownedCount == 0 across all 9 cards. */
    EXPECT_EQ(CustomScoutUi_StepInput(A_BUTTON, 0), TRUE);
    CustomScoutUi_BuildPacket(&pkt);
    for (i = 0; i < CUSTOM_MGBA_SCOUT_CANDIDATE_COUNT; i++)
        EXPECT_EQ(pkt.candidates[i].ownedCount, 0u);

    /* Place 2 copies of card 0's species (1 Party + 1 PC) -> card 0 reports 2, other 8 remain 0. */
    card0Species = pkt.candidates[0].species;
    CreateMonWithIVs(&mon, (enum Species)card0Species, 50u, 0x10101010u, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
    gParties[B_TRAINER_PLAYER][0] = mon;
    gPokemonStoragePtr->boxes[2][5] = mon.box;
    CalculatePlayerPartyCount();

    CustomScoutUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.candidates[0].ownedCount, 2u);
    for (i = 1; i < CUSTOM_MGBA_SCOUT_CANDIDATE_COUNT; i++)
        EXPECT_EQ(pkt.candidates[i].ownedCount, 0u);

    /* Claiming card 0 increments exact owned count from 2 to 3. */
    EXPECT_EQ(CustomScoutUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomScoutUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomScout_CountOwnedSpecies((enum Species)card0Species), 3u);

    /* Direct Scout rows populate exact ownedCount and packed rarity/tier nibbles. */
    ResetScoutUiTestEnv();
    CreateMonWithIVs(&mon, SPECIES_VENUSAUR, 50u, 0x20202020u, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
    gParties[B_TRAINER_PLAYER][0] = mon;
    gPokemonStoragePtr->boxes[0][0] = mon.box;
    CalculatePlayerPartyCount();

    CustomScoutUi_Init();
    EXPECT_EQ(CustomScoutUi_StepInput(R_BUTTON, 0), TRUE);
    CustomScoutUi_BuildPacket(&pkt);
    {
        const u16 *tierOrder = CustomScout_GetDirectSortOrder(CUSTOM_MGBA_SCOUT_SORT_TIER);
        u16 total = CustomScout_GetCatalogCount();
        u16 pos;
        u16 cur = 0u;
        bool32 sawVenusaur = FALSE;

        /* Verify packed rarity/tier nibbles and 0 ownedCount on top visible rows (none are Venusaur). */
        for (i = 0; i < pkt.directVisibleCount; i++)
        {
            const struct CustomScoutEntry *ent = CustomScout_GetCatalogEntry(pkt.directRows[i].catalogIndex);
            EXPECT_NE(ent, NULL);
            EXPECT_EQ(CUSTOM_MGBA_SCOUT_ROW_GET_RARITY(pkt.directRows[i].rarityAndTier), ent->rarity);
            EXPECT_EQ(CUSTOM_MGBA_SCOUT_ROW_GET_TIER(pkt.directRows[i].rarityAndTier), ent->requiredTier);
            if (pkt.directRows[i].species != SPECIES_VENUSAUR)
                EXPECT_EQ(pkt.directRows[i].ownedCount, 0u);
        }

        /* Navigate directly to Venusaur in Tier sort (filtered default pool) and verify ownedCount == 2. */
        {
            u16 filteredPos = 0u;
            bool32 foundPos = FALSE;
            for (pos = 0; pos < total; pos++)
            {
                const struct CustomScoutEntry *ent = CustomScout_GetCatalogEntry(tierOrder[pos]);
                if (!CustomScout_IsSpeciesFinalOrException(ent->species))
                    continue;
                if (ent->species == SPECIES_VENUSAUR)
                {
                    pos = filteredPos;
                    foundPos = TRUE;
                    break;
                }
                filteredPos++;
            }
            EXPECT_EQ(foundPos, TRUE);
        }
        while (cur + 40u <= pos)
        {
            CustomScoutUi_StepInput(0, CUSTOM_MGBA_VKEY_ZR);
            CustomScoutUi_StepInput(0, 0);
            cur = (u16)(cur + 40u);
        }
        while (cur + CUSTOM_MGBA_SCOUT_DIRECT_VISIBLE <= pos)
        {
            CustomScoutUi_StepInput(DPAD_RIGHT, 0);
            cur = (u16)(cur + CUSTOM_MGBA_SCOUT_DIRECT_VISIBLE);
        }
        while (cur < pos)
        {
            CustomScoutUi_StepInput(DPAD_DOWN, 0);
            cur++;
        }
        CustomScoutUi_BuildPacket(&pkt);
        for (i = 0; i < pkt.directVisibleCount; i++)
        {
            if (pkt.directRows[i].species == SPECIES_VENUSAUR)
            {
                EXPECT_EQ(pkt.directRows[i].ownedCount, 2u);
                sawVenusaur = TRUE;
            }
        }
        EXPECT_EQ(sawVenusaur, TRUE);
    }

    ResetScoutUiTestEnv();
}

TEST("CustomScoutUi Direct Scout [Y] unified Filter/Sort modal filters UNOWNED/OWNED, handles empty results, and refreshes after purchase")
{
    struct CustomMgbaScoutPacket pkt;
    struct Pokemon mon;
    u16 defaultPool = 696u;
    u16 boughtSpecies;
    u32 i;

    ResetScoutUiTestEnv();
    CustomEconomy_AddMoney(50000u);

    /* Seed exactly 2 owned final-stage species: Venusaur (Party) and Charizard (PC Box 0). */
    CreateMonWithIVs(&mon, SPECIES_VENUSAUR, 50u, 0x11111111u, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
    gParties[B_TRAINER_PLAYER][0] = mon;
    CreateMonWithIVs(&mon, SPECIES_CHARIZARD, 50u, 0x22222222u, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
    gPokemonStoragePtr->boxes[0][0] = mon.box;
    CalculatePlayerPartyCount();

    CustomScoutUi_Init();
    EXPECT_EQ(CustomScoutUi_StepInput(R_BUTTON, 0), TRUE);

    /* Press [Y] -> opens Filter/Sort modal on Row 0 (Sort). */
    EXPECT_EQ(CustomScoutUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);
    CustomScoutUi_BuildPacket(&pkt);
    EXPECT_EQ(CUSTOM_MGBA_SCOUT_IS_FILTER_MODAL_OPEN(pkt.directFilterPacked), TRUE);
    EXPECT_EQ(CUSTOM_MGBA_SCOUT_GET_FILTER_CURSOR(pkt.directFilterPacked), CUSTOM_MGBA_SCOUT_SF_ROW_SORT);

    /* Row 0 RIGHT steps Sort TIER -> TYPE; Row 2 RIGHT sets UNOWNED filter (defaultPool - 2). */
    EXPECT_EQ(CustomScoutUi_StepInput(DPAD_RIGHT, 0), TRUE);
    EXPECT_EQ(CustomScoutUi_GetState()->directSortMode, CUSTOM_MGBA_SCOUT_SORT_TYPE);
    EXPECT_EQ(CustomScoutUi_StepInput(DPAD_DOWN, 0), TRUE); /* Row 1: Rank */
    EXPECT_EQ(CustomScoutUi_StepInput(DPAD_DOWN, 0), TRUE); /* Row 2: Owned */
    EXPECT_EQ(CustomScoutUi_StepInput(DPAD_RIGHT, 0), TRUE); /* ALL -> UNOWNED */
    CustomScoutUi_BuildPacket(&pkt);
    EXPECT_EQ(CUSTOM_MGBA_SCOUT_GET_OWNED_FILTER(pkt.directFilterPacked), CUSTOM_MGBA_SCOUT_OWNED_UNOWNED);
    EXPECT_EQ(pkt.directTotal, (u16)(defaultPool - 2u));
    for (i = 0; i < pkt.directVisibleCount; i++)
        EXPECT_EQ(pkt.directRows[i].ownedCount, 0u);

    /* Row 2 RIGHT again -> OWNED_ONLY (exactly 2 matching species). */
    EXPECT_EQ(CustomScoutUi_StepInput(DPAD_RIGHT, 0), TRUE);
    CustomScoutUi_BuildPacket(&pkt);
    EXPECT_EQ(CUSTOM_MGBA_SCOUT_GET_OWNED_FILTER(pkt.directFilterPacked), CUSTOM_MGBA_SCOUT_OWNED_ONLY);
    EXPECT_EQ(pkt.directTotal, 2u);
    EXPECT_EQ(pkt.directVisibleCount, 2u);
    for (i = 0; i < pkt.directVisibleCount; i++)
        EXPECT_EQ(pkt.directRows[i].ownedCount, 1u);

    /* Combine OWNED_ONLY + Rank EX (DPAD_LEFT wraps ALL -> EX) -> 0 matches handled cleanly after closing modal. */
    EXPECT_EQ(CustomScoutUi_StepInput(DPAD_UP, 0), TRUE);   /* Row 1: Rank */
    EXPECT_EQ(CustomScoutUi_StepInput(DPAD_LEFT, 0), TRUE); /* ALL -> Rank EX (9) */
    CustomScoutUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.directRankFilter, CUSTOM_SPECIES_MACRO_COUNT);
    EXPECT_EQ(pkt.directTotal, 0u);
    EXPECT_EQ(pkt.directVisibleCount, 0u);
    EXPECT_EQ(CustomScoutUi_StepInput(B_BUTTON, 0), TRUE);   /* Close modal */
    EXPECT_EQ(CustomScoutUi_StepInput(DPAD_DOWN, 0), TRUE);  /* Safe no-op on empty list */
    EXPECT_EQ(CustomScoutUi_StepInput(A_BUTTON, 0), TRUE);   /* Safe no-op on empty list */
    EXPECT_EQ(CustomScoutUi_GetState()->phase, CUSTOM_MGBA_SCOUT_PHASE_SETUP);

    /* Reopen [Y] -> Row 4 (Reset) -> [A] resets all filters & sort to defaults and closes modal. */
    EXPECT_EQ(CustomScoutUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);
    EXPECT_EQ(CustomScoutUi_StepInput(DPAD_UP, 0), TRUE); /* Wrap 0 -> 4 (Reset) */
    EXPECT_EQ(CustomScoutUi_StepInput(A_BUTTON, 0), TRUE);
    CustomScoutUi_BuildPacket(&pkt);
    EXPECT_EQ(CUSTOM_MGBA_SCOUT_IS_FILTER_MODAL_OPEN(pkt.directFilterPacked), FALSE);
    EXPECT_EQ(pkt.directSortMode, CUSTOM_MGBA_SCOUT_SORT_TIER);
    EXPECT_EQ(pkt.directRankFilter, 0u);
    EXPECT_EQ(CUSTOM_MGBA_SCOUT_GET_OWNED_FILTER(pkt.directFilterPacked), CUSTOM_MGBA_SCOUT_OWNED_ALL);
    EXPECT_EQ(CUSTOM_MGBA_SCOUT_GET_EVO_FILTER(pkt.directFilterPacked), CUSTOM_MGBA_SCOUT_EVO_FINAL_OR_EXC);
    EXPECT_EQ(pkt.directTotal, defaultPool);

    /* Set UNOWNED filter, close modal, purchase top unowned mon, and verify list shrinks by 1 on return. */
    EXPECT_EQ(CustomScoutUi_StepInput(0, 0), TRUE);
    EXPECT_EQ(CustomScoutUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);
    EXPECT_EQ(CustomScoutUi_StepInput(DPAD_DOWN, 0), TRUE);
    EXPECT_EQ(CustomScoutUi_StepInput(DPAD_DOWN, 0), TRUE);
    EXPECT_EQ(CustomScoutUi_StepInput(DPAD_RIGHT, 0), TRUE); /* UNOWNED */
    EXPECT_EQ(CustomScoutUi_StepInput(B_BUTTON, 0), TRUE);
    CustomScoutUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.directTotal, (u16)(defaultPool - 2u));
    boughtSpecies = pkt.directRows[0].species;
    EXPECT_EQ(pkt.directRows[0].ownedCount, 0u);

    EXPECT_EQ(CustomScoutUi_StepInput(A_BUTTON, 0), TRUE); /* CONFIRM */
    EXPECT_EQ(CustomScoutUi_StepInput(A_BUTTON, 0), TRUE); /* RESULT */
    EXPECT_EQ(CustomScoutUi_StepInput(A_BUTTON, 0), TRUE); /* Return to SETUP (must refresh UNOWNED count) */
    CustomScoutUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.directTotal, (u16)(defaultPool - 3u));
    EXPECT_NE(pkt.directRows[0].species, boughtSpecies);

    ResetScoutUiTestEnv();
}

TEST("CustomScoutUi [Y] modal locks Evo Stage when Option OFF and cycles FINAL+EXC / ALL / PRE-EVO when Option ON")
{
    struct CustomMgbaScoutPacket pkt;
    u32 i;

    ResetScoutUiTestEnv();
    CustomScoutUi_Init();
    EXPECT_EQ(CustomScoutUi_StepInput(R_BUTTON, 0), TRUE);

    /* Option bit 38 OFF: Row 3 (Evo Stage) stays locked at FINAL_OR_EXC (696). */
    EXPECT_EQ(CustomScoutUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);
    EXPECT_EQ(CustomScoutUi_StepInput(DPAD_DOWN, 0), TRUE); /* Row 1: Rank */
    EXPECT_EQ(CustomScoutUi_StepInput(DPAD_DOWN, 0), TRUE); /* Row 2: Owned */
    EXPECT_EQ(CustomScoutUi_StepInput(DPAD_DOWN, 0), TRUE); /* Row 3: Evo Stage */
    EXPECT_EQ(CustomScoutUi_StepInput(DPAD_RIGHT, 0), TRUE);
    CustomScoutUi_BuildPacket(&pkt);
    EXPECT_EQ((u8)(pkt.freeFlags & CUSTOM_MGBA_SCOUT_FREE_FLAG_PRE_EVO_POOL), 0u);
    EXPECT_EQ(CUSTOM_MGBA_SCOUT_GET_FILTER_CURSOR(pkt.directFilterPacked), CUSTOM_MGBA_SCOUT_SF_ROW_EVO);
    EXPECT_EQ(CUSTOM_MGBA_SCOUT_GET_EVO_FILTER(pkt.directFilterPacked), CUSTOM_MGBA_SCOUT_EVO_FINAL_OR_EXC);
    EXPECT_EQ(pkt.directTotal, 696u);

    /* Option bit 38 ON: re-init still defaults to FINAL_OR_EXC (696), and Row 3 now cycles 696 -> 1163 -> 467. */
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_SCOUT_INCLUDE_PRE_EVO);
    CustomScoutUi_Init();
    EXPECT_EQ(CustomScoutUi_StepInput(R_BUTTON, 0), TRUE);
    CustomScoutUi_BuildPacket(&pkt);
    EXPECT_NE((u8)(pkt.freeFlags & CUSTOM_MGBA_SCOUT_FREE_FLAG_PRE_EVO_POOL), 0u);
    EXPECT_EQ(CUSTOM_MGBA_SCOUT_GET_EVO_FILTER(pkt.directFilterPacked), CUSTOM_MGBA_SCOUT_EVO_FINAL_OR_EXC);
    EXPECT_EQ(pkt.directTotal, 696u);

    EXPECT_EQ(CustomScoutUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);
    EXPECT_EQ(CustomScoutUi_StepInput(DPAD_DOWN, 0), TRUE); /* Row 1 */
    EXPECT_EQ(CustomScoutUi_StepInput(DPAD_DOWN, 0), TRUE); /* Row 2 */
    EXPECT_EQ(CustomScoutUi_StepInput(DPAD_DOWN, 0), TRUE); /* Row 3: Evo Stage */
    EXPECT_EQ(CustomScoutUi_StepInput(DPAD_RIGHT, 0), TRUE); /* FINAL_OR_EXC -> ALL */
    CustomScoutUi_BuildPacket(&pkt);
    EXPECT_EQ(CUSTOM_MGBA_SCOUT_GET_EVO_FILTER(pkt.directFilterPacked), CUSTOM_MGBA_SCOUT_EVO_ALL);
    EXPECT_EQ(pkt.directTotal, CustomScout_GetCatalogCount());
    EXPECT_EQ(pkt.directTotal, 1163u);

    EXPECT_EQ(CustomScoutUi_StepInput(DPAD_RIGHT, 0), TRUE); /* ALL -> PRE_EVO_ONLY */
    CustomScoutUi_BuildPacket(&pkt);
    EXPECT_EQ(CUSTOM_MGBA_SCOUT_GET_EVO_FILTER(pkt.directFilterPacked), CUSTOM_MGBA_SCOUT_EVO_PRE_EVO_ONLY);
    EXPECT_EQ(pkt.directTotal, 467u);
    for (i = 0; i < pkt.directVisibleCount; i++)
        EXPECT_EQ(CustomScout_IsSpeciesFinalOrException((enum Species)pkt.directRows[i].species), FALSE);

    /* Row 4 (Reset) restores FINAL_OR_EXC (696) and closes modal. */
    EXPECT_EQ(CustomScoutUi_StepInput(DPAD_DOWN, 0), TRUE); /* Row 4: Reset */
    EXPECT_EQ(CustomScoutUi_StepInput(A_BUTTON, 0), TRUE);
    CustomScoutUi_BuildPacket(&pkt);
    EXPECT_EQ(CUSTOM_MGBA_SCOUT_IS_FILTER_MODAL_OPEN(pkt.directFilterPacked), FALSE);
    EXPECT_EQ(CUSTOM_MGBA_SCOUT_GET_EVO_FILTER(pkt.directFilterPacked), CUSTOM_MGBA_SCOUT_EVO_FINAL_OR_EXC);
    EXPECT_EQ(pkt.directTotal, 696u);

    ResetScoutUiTestEnv();
}

#endif // CUSTOM_MGBA_EXT && CUSTOM_SCOUT

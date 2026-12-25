#include "global.h"
#include "event_data.h"
#include "money.h"
#include "pokemon.h"
#include "pokemon_storage_system.h"
#include "constants/species.h"
#include "custom/colosseum.h"
#include "custom/economy.h"
#include "custom/mgba_ext.h"
#include "custom/save_data.h"
#include "custom/scout.h"
#include "custom/scout_ui.h"
#include "test/test.h"

#if CUSTOM_MGBA_EXT && CUSTOM_SCOUT

static void ResetScoutUiTestEnv(void)
{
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

    /* SELECT requests Summary while preserving exact 9 candidates and cursor == 4 */
    EXPECT_EQ(CustomScoutUi_StepInput(SELECT_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomScoutUi_GetState()->pendingSummary, TRUE);
    CustomScoutUi_AckPendingSummary();
    EXPECT_EQ(CustomScoutUi_GetState()->phase, CUSTOM_MGBA_SCOUT_PHASE_PICK9);
    EXPECT_EQ(CustomScoutUi_GetState()->gachaCursor, 4u);
    for (i = 0; i < CUSTOM_SCOUT_GACHA_CANDIDATE_COUNT; i++)
    {
        struct Pokemon copy = CustomScout_GetSession()->candidates[i];
        EXPECT_EQ(GetMonData(&copy, MON_DATA_SPECIES), snapSpecies[i]);
    }

    /* A opens CONFIRM; A confirms grant into Party and enters RESULT */
    expectedSpecies = snapSpecies[4];
    EXPECT_EQ(CustomScoutUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomScoutUi_GetState()->phase, CUSTOM_MGBA_SCOUT_PHASE_CONFIRM);
    EXPECT_EQ(CustomScoutUi_StepInput(A_BUTTON, 0), TRUE);

    st = CustomScoutUi_GetState();
    EXPECT_EQ(st->phase, CUSTOM_MGBA_SCOUT_PHASE_RESULT);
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

    /* Cycle sort mode via virtual [Y] through Type -> Price Asc -> Price Desc (UR locked at top) */
    EXPECT_EQ(CustomScoutUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);
    EXPECT_EQ(CustomScoutUi_GetState()->directSortMode, CUSTOM_MGBA_SCOUT_SORT_TYPE);
    EXPECT_EQ(CustomScoutUi_StepInput(0, 0), TRUE);
    EXPECT_EQ(CustomScoutUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);
    EXPECT_EQ(CustomScoutUi_GetState()->directSortMode, CUSTOM_MGBA_SCOUT_SORT_PRICE_ASC);
    EXPECT_EQ(CustomScoutUi_StepInput(0, 0), TRUE);
    EXPECT_EQ(CustomScoutUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);
    EXPECT_EQ(CustomScoutUi_GetState()->directSortMode, CUSTOM_MGBA_SCOUT_SORT_PRICE_DESC);

    /* Top entry in PRICE_DESC is UR (Tier 3 locked) -> A rejects cleanly */
    EXPECT_EQ(CustomScoutUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomScoutUi_GetState()->phase, CUSTOM_MGBA_SCOUT_PHASE_SETUP);
    EXPECT_EQ(CustomScoutUi_GetState()->statusCode, CUSTOM_SCOUT_ERR_TIER_LOCKED);
    EXPECT_EQ(CustomEconomy_GetMoney(), 20000u);

    /* Cycle back to TIER sort (Tier 0 N entry at top) and buy it for 15,000 yen */
    EXPECT_EQ(CustomScoutUi_StepInput(0, 0), TRUE);
    EXPECT_EQ(CustomScoutUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);
    EXPECT_EQ(CustomScoutUi_GetState()->directSortMode, CUSTOM_MGBA_SCOUT_SORT_TIER);

    CustomScoutUi_BuildPacket(&pkt);
    firstSpecies = pkt.directRows[0].species;
    EXPECT_EQ(pkt.directRows[0].unlocked, 1u);
    EXPECT_EQ(pkt.directRows[0].price, 15000u);

    EXPECT_EQ(CustomScoutUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomScoutUi_GetState()->phase, CUSTOM_MGBA_SCOUT_PHASE_CONFIRM);
    EXPECT_EQ(CustomScoutUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomScoutUi_GetState()->phase, CUSTOM_MGBA_SCOUT_PHASE_RESULT);
    EXPECT_EQ(CustomScoutUi_GetState()->resultSpecies, firstSpecies);
    EXPECT_EQ(CustomEconomy_GetMoney(), 5000u);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_SPECIES), firstSpecies);
}

TEST("CustomScoutUi ScriptLaunch safely bypasses on stock mGBA without HD host")
{
    ResetScoutUiTestEnv();
    gSpecialVar_Result = TRUE;
    CustomScoutUi_ScriptLaunch(NULL);
    EXPECT_EQ(gSpecialVar_Result, FALSE);
}

#endif // CUSTOM_MGBA_EXT && CUSTOM_SCOUT

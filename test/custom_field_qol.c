#include "global.h"
#include "battle.h"
#include "battle_setup.h"
#include "config/battle.h"
#include "config/overworld.h"
#include "config/wild_encounter.h"
#include "custom/field_moves.h"
#include "custom/field_qol.h"
#include "custom/save_data.h"
#include "event_data.h"
#include "item.h"
#include "pokemon.h"
#include "constants/battle.h"
#include "constants/flags.h"
#include "constants/items.h"
#include "constants/opponents.h"
#include "test/test.h"

static void ClearQoLFlags(void)
{
    ClearBag();
    FlagClear(FLAG_NO_ENCOUNTER);
    FlagClear(FLAG_BADGE01_GET);
    FlagClear(FLAG_BADGE02_GET);
    FlagClear(FLAG_BADGE03_GET);
    FlagClear(FLAG_BADGE04_GET);
    FlagClear(FLAG_BADGE05_GET);
    FlagClear(FLAG_BADGE06_GET);
    FlagClear(FLAG_BADGE07_GET);
    FlagClear(FLAG_BADGE08_GET);
    FlagClear(FLAG_RECEIVED_HM_FLY);
    CustomSave_InitDefaults();
}

TEST("CustomFieldQoL wires WE_FLAG_NO_ENCOUNTER and OW_HIDE_REPEAT_MAP_POPUP")
{
    ClearQoLFlags();

    EXPECT_EQ(WE_FLAG_NO_ENCOUNTER, FLAG_NO_ENCOUNTER);
    EXPECT_EQ(FLAG_NO_ENCOUNTER, FLAG_UNUSED_0x8E5);
    EXPECT_EQ(OW_HIDE_REPEAT_MAP_POPUP, TRUE);

    EXPECT_EQ(CustomFieldQoL_IsNoEncounterEnabled(), FALSE);
    EXPECT_EQ(CustomFieldQoL_ToggleNoEncounter(), TRUE);
    EXPECT_EQ(FlagGet(WE_FLAG_NO_ENCOUNTER), TRUE);
    EXPECT_EQ(CustomFieldQoL_IsNoEncounterEnabled(), TRUE);

    CustomFieldQoL_SetNoEncounter(FALSE);
    EXPECT_EQ(FlagGet(WE_FLAG_NO_ENCOUNTER), FALSE);
    EXPECT_EQ(CustomFieldQoL_IsNoEncounterEnabled(), FALSE);
}

TEST("CustomFieldQoL Poke Rider Fly follows Field Kit + Fly flag only, ignoring Badges")
{
    ClearQoLFlags();

    /* Locked initially and HM item alone never unlocks */
    AddBagItem(ITEM_HM_FLY, 1);
    EXPECT_EQ(CustomFieldMove_CanPokeRiderFly(), FALSE);

    /* Field Kit + FLAG_RECEIVED_HM_FLY unlocks with 0 badges */
    AddBagItem(ITEM_FIELD_KIT, 1);
    EXPECT_EQ(CustomFieldMove_CanPokeRiderFly(), FALSE);
    FlagSet(FLAG_RECEIVED_HM_FLY);
    EXPECT_EQ(CustomFieldMove_CanPokeRiderFly(), TRUE);

    /* Even all 8 Gym Badges must NOT unlock Poke Rider Fly without Field Kit */
    ClearQoLFlags();
    FlagSet(FLAG_BADGE01_GET);
    FlagSet(FLAG_BADGE02_GET);
    FlagSet(FLAG_BADGE03_GET);
    FlagSet(FLAG_BADGE04_GET);
    FlagSet(FLAG_BADGE05_GET);
    FlagSet(FLAG_BADGE06_GET);
    FlagSet(FLAG_BADGE07_GET);
    FlagSet(FLAG_BADGE08_GET);
    EXPECT_EQ(CustomFieldMove_CanPokeRiderFly(), FALSE);
}

TEST("CustomFieldQoL trainer battle aftercare defaults ON and filters special battles")
{
    u32 savedFlags = gBattleTypeFlags;
    u8 savedOutcome = gBattleOutcome;
    TrainerBattleParameter savedParam = gTrainerBattleParameter;

    ClearQoLFlags();
    memset(&gTrainerBattleParameter, 0, sizeof(gTrainerBattleParameter));

    EXPECT_EQ(CUSTOM_TRAINER_BATTLE_AFTERCARE, TRUE);
    EXPECT_EQ(CustomFieldQoL_IsTrainerAftercareEnabled(), TRUE);

    /* Normal trainer victory qualifies */
    gBattleTypeFlags = BATTLE_TYPE_TRAINER;
    gBattleOutcome = B_OUTCOME_WON;
    EXPECT_EQ(CustomFieldQoL_ShouldHealAfterTrainerBattle(), TRUE);

    /* Non-victory outcomes do not qualify */
    gBattleOutcome = B_OUTCOME_LOST;
    EXPECT_EQ(CustomFieldQoL_ShouldHealAfterTrainerBattle(), FALSE);
    gBattleOutcome = B_OUTCOME_FORFEITED;
    EXPECT_EQ(CustomFieldQoL_ShouldHealAfterTrainerBattle(), FALSE);
    gBattleOutcome = B_OUTCOME_DREW;
    EXPECT_EQ(CustomFieldQoL_ShouldHealAfterTrainerBattle(), FALSE);

    /* Wild, Link, Frontier, Early Rival, Secret Base battles are excluded */
    gBattleOutcome = B_OUTCOME_WON;
    gBattleTypeFlags = 0;
    EXPECT_EQ(CustomFieldQoL_ShouldHealAfterTrainerBattle(), FALSE);

    gBattleTypeFlags = BATTLE_TYPE_TRAINER | BATTLE_TYPE_LINK;
    EXPECT_EQ(CustomFieldQoL_ShouldHealAfterTrainerBattle(), FALSE);

    gBattleTypeFlags = BATTLE_TYPE_TRAINER | BATTLE_TYPE_FRONTIER;
    EXPECT_EQ(CustomFieldQoL_ShouldHealAfterTrainerBattle(), FALSE);

    gBattleTypeFlags = BATTLE_TYPE_TRAINER;
    TRAINER_BATTLE_PARAM.earlyRival = TRUE;
    EXPECT_EQ(CustomFieldQoL_ShouldHealAfterTrainerBattle(), FALSE);
    TRAINER_BATTLE_PARAM.earlyRival = FALSE;

    TRAINER_BATTLE_PARAM.opponentA = TRAINER_SECRET_BASE;
    EXPECT_EQ(CustomFieldQoL_ShouldHealAfterTrainerBattle(), FALSE);
    TRAINER_BATTLE_PARAM.opponentA = 0;

    /* Runtime toggle OFF disables without breaking SaveBlock3 layout */
    EXPECT_EQ(CustomFieldQoL_ToggleTrainerAftercare(), FALSE);
    EXPECT_EQ(CustomFieldQoL_ShouldHealAfterTrainerBattle(), FALSE);
    EXPECT_EQ(CustomFieldQoL_ToggleTrainerAftercare(), TRUE);
    EXPECT_EQ(CustomFieldQoL_ShouldHealAfterTrainerBattle(), TRUE);

    gBattleTypeFlags = savedFlags;
    gBattleOutcome = savedOutcome;
    gTrainerBattleParameter = savedParam;
}

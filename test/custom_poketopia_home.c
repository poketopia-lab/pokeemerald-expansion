#include "global.h"
#include "battle.h"
#include "event_data.h"
#include "item.h"
#include "money.h"
#include "pokedex.h"
#include "pokemon.h"
#include "pokemon_storage_system.h"
#include "constants/flags.h"
#include "constants/items.h"
#include "constants/map_groups.h"
#include "constants/maps.h"
#include "constants/species.h"
#include "custom/battle_teams.h"
#include "custom/colosseum.h"
#include "custom/economy.h"
#include "custom/mgba_ext.h"
#include "custom/poketopia_home.h"
#include "custom/save_data.h"
#include "test/test.h"

#if CUSTOM_POKETOPIA_HOME && CUSTOM_MGBA_EXT

static void ResetHomeTestEnv(void)
{
    CustomColosseum_AbortRun();
    CustomSave_InitDefaults();
    ZeroPlayerPartyMons();
    ClearBag();
    SetMoney(&gSaveBlock1Ptr->money, 0);
    memset(gPokemonStoragePtr, 0, sizeof(*gPokemonStoragePtr));
}

TEST("CustomHome InitNewGameData seeds Gen 1 Kanto 6-mon party, 12000 yen, 15 BP, and Omni Ring")
{
    static const enum Species expectedSpecies[CUSTOM_HOME_STARTER_COUNT] =
    {
        SPECIES_RAICHU,
        SPECIES_CHARIZARD,
        SPECIES_VENUSAUR,
        SPECIES_BLASTOISE,
        SPECIES_SNORLAX,
        SPECIES_LAPRAS,
    };
    struct CustomMgbaHomePacket pkt;
    u32 i;

    ResetHomeTestEnv();
    CustomHome_InitNewGameData();

    EXPECT_EQ(CalculatePlayerPartyCount(), 6);
    EXPECT_EQ(CustomEconomy_GetMoney(), 12000u);
    EXPECT_EQ(CustomColosseum_GetBp(), 15u);
    EXPECT_EQ(CheckBagHasItem(ITEM_OMNI_RING, 1), TRUE);
    EXPECT_EQ(FlagGet(FLAG_SYS_POKEMON_GET), TRUE);
    EXPECT_EQ(FlagGet(FLAG_SYS_B_DASH), TRUE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_POKETOPIA_HOME_ACTIVE), TRUE);
    EXPECT_EQ(gSaveBlock1Ptr->location.mapGroup, MAP_GROUP(MAP_POKETOPIA_LOBBY));
    EXPECT_EQ(gSaveBlock1Ptr->location.mapNum, MAP_NUM(MAP_POKETOPIA_LOBBY));

    for (i = 0; i < CUSTOM_HOME_STARTER_COUNT; i++)
    {
        struct Pokemon *mon = &gParties[B_TRAINER_PLAYER][i];
        EXPECT_EQ(GetMonData(mon, MON_DATA_SPECIES), expectedSpecies[i]);
        EXPECT_EQ(GetMonData(mon, MON_DATA_LEVEL), 50u);
        EXPECT_EQ(GetMonData(mon, MON_DATA_HELD_ITEM), ITEM_NONE);
        EXPECT_EQ(GetMonData(mon, MON_DATA_HP_IV), MAX_PER_STAT_IVS);
        EXPECT_EQ(GetMonData(mon, MON_DATA_SPEED_IV), MAX_PER_STAT_IVS);
        EXPECT_EQ(GetSetPokedexFlag(SpeciesToNationalPokedexNum(expectedSpecies[i]), FLAG_GET_CAUGHT), TRUE);
    }

    CustomHome_Init();
    CustomHome_BuildPacket(&pkt);
    EXPECT_EQ(pkt.magic, CUSTOM_MGBA_EXT_HOME_MAGIC);
    EXPECT_EQ(pkt.screenId, CUSTOM_MGBA_CMD_HOME_V1);
    EXPECT_EQ(pkt.cursor, CUSTOM_HOME_ITEM_COLOSSEUM);
    EXPECT_EQ(pkt.playerMoney, 12000u);
    EXPECT_EQ(pkt.playerBp, 15u);
    EXPECT_EQ(pkt.omniRingOwned, 1u);
    EXPECT_EQ(pkt.previewSource, 0u);
    EXPECT_EQ(pkt.previewCount, 6u);
    EXPECT_EQ(pkt.previewMons[0].species, SPECIES_RAICHU);
    EXPECT_EQ(pkt.previewMons[5].species, SPECIES_LAPRAS);
    EXPECT_EQ(pkt.trainerNameUtf8[0], 'P');
    EXPECT_EQ(pkt.trainerNameUtf8[1], 'O');
    EXPECT_EQ(pkt.trainerNameUtf8[2], 'K');
    EXPECT_EQ(pkt.trainerNameUtf8[3], 'E');
    EXPECT_EQ(pkt.trainerNameUtf8[4], 0);

    ResetHomeTestEnv();
}

TEST("CustomHome dashboard navigation, shortcuts, modals, and empty-party guards")
{
    const struct CustomHomeState *st;

    ResetHomeTestEnv();
    CustomHome_InitNewGameData();
    CustomHome_Init();
    st = CustomHome_GetState();

    /* Initial cursor starts on Hero Colosseum [0]. */
    EXPECT_EQ(st->cursor, CUSTOM_HOME_ITEM_COLOSSEUM);

    /* Right grid navigation: 0 -> 1 (Scout) -> 2 (Training) -> 4 (Organize) -> 6 (Records) -> 9 (Field). */
    CustomHome_StepInput(DPAD_RIGHT, 0);
    EXPECT_EQ(st->cursor, CUSTOM_HOME_ITEM_SCOUT);
    CustomHome_StepInput(DPAD_RIGHT, 0);
    EXPECT_EQ(st->cursor, CUSTOM_HOME_ITEM_TRAINING);
    CustomHome_StepInput(DPAD_DOWN, 0);
    EXPECT_EQ(st->cursor, CUSTOM_HOME_ITEM_ORGANIZE);
    CustomHome_StepInput(DPAD_DOWN, 0);
    EXPECT_EQ(st->cursor, CUSTOM_HOME_ITEM_RECORDS);
    CustomHome_StepInput(DPAD_DOWN, 0);
    EXPECT_EQ(st->cursor, CUSTOM_HOME_ITEM_FIELD);

    /* Field confirmation modal defaults to safe NO (0); pressing A without moving cancels cleanly. */
    CustomHome_StepInput(A_BUTTON, 0);
    EXPECT_EQ(st->modalKind, CUSTOM_HOME_MODAL_FIELD_CONFIRM);
    EXPECT_EQ(st->modalCursor, 0u);
    CustomHome_StepInput(A_BUTTON, 0);
    EXPECT_EQ(st->modalKind, CUSTOM_HOME_MODAL_NONE);
    EXPECT_EQ(CustomHome_ConsumePendingAction(), CUSTOM_HOME_ACTION_NONE);

    /* Moving to YES (1) confirms ENTER_FIELD. */
    CustomHome_StepInput(A_BUTTON, 0);
    CustomHome_StepInput(DPAD_RIGHT, 0);
    EXPECT_EQ(st->modalCursor, 1u);
    CustomHome_StepInput(A_BUTTON, 0);
    EXPECT_EQ(CustomHome_ConsumePendingAction(), CUSTOM_HOME_ACTION_ENTER_FIELD);

    /* [X] shortcut opens Save Confirm defaulting to YES (0). */
    CustomHome_StepInput(0, CUSTOM_MGBA_VKEY_X);
    EXPECT_EQ(st->modalKind, CUSTOM_HOME_MODAL_SAVE_CONFIRM);
    EXPECT_EQ(st->modalCursor, 0u);
    CustomHome_StepInput(A_BUTTON, 0);
    EXPECT_EQ(CustomHome_ConsumePendingAction(), CUSTOM_HOME_ACTION_SAVE);

    /* [Y] heals injured party Pokemon in place. */
    {
        u16 lowHp = 10u;
        SetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_HP, &lowHp);
        EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_HP), 10u);
        CustomHome_StepInput(0, CUSTOM_MGBA_VKEY_Y);
        EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_HP),
                  GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_MAX_HP));
    }

    /* [L]/[R] cycles previewSource across Party (0) and Battle Teams (1..6). */
    EXPECT_EQ(st->previewSource, 0u);
    CustomHome_StepInput(R_BUTTON, 0);
    EXPECT_EQ(st->previewSource, 1u);
    CustomHome_StepInput(L_BUTTON, 0);
    EXPECT_EQ(st->previewSource, 0u);
    CustomHome_StepInput(L_BUTTON, 0);
    EXPECT_EQ(st->previewSource, CUSTOM_BATTLE_TEAM_COUNT);

    /* [START] queues Option Menu directly. */
    CustomHome_StepInput(START_BUTTON, 0);
    EXPECT_EQ(CustomHome_ConsumePendingAction(), CUSTOM_HOME_ACTION_OPTIONS);

    /* Organize modal: 0 = Party (HPT9), 1 = PC Storage. */
    CustomHome_Init();
    CustomHome_StepInput(DPAD_RIGHT, 0);
    CustomHome_StepInput(DPAD_RIGHT, 0);
    CustomHome_StepInput(DPAD_DOWN, 0);
    EXPECT_EQ(st->cursor, CUSTOM_HOME_ITEM_ORGANIZE);
    CustomHome_StepInput(A_BUTTON, 0);
    EXPECT_EQ(st->modalKind, CUSTOM_HOME_MODAL_ORGANIZE_PICK);
    EXPECT_EQ(st->modalCursor, 0u);
    CustomHome_StepInput(A_BUTTON, 0);
    EXPECT_EQ(CustomHome_ConsumePendingAction(), CUSTOM_HOME_ACTION_PARTY_HPT9);

    CustomHome_StepInput(A_BUTTON, 0);
    CustomHome_StepInput(DPAD_RIGHT, 0);
    CustomHome_StepInput(A_BUTTON, 0);
    EXPECT_EQ(CustomHome_ConsumePendingAction(), CUSTOM_HOME_ACTION_PC_STORAGE);

    /* Empty-party guard blocks Training and Party HPT9 safely without crashing. */
    ZeroPlayerPartyMons();
    CalculatePlayerPartyCount();
    CustomHome_Init();
    CustomHome_StepInput(DPAD_RIGHT, 0);
    CustomHome_StepInput(DPAD_RIGHT, 0);
    EXPECT_EQ(st->cursor, CUSTOM_HOME_ITEM_TRAINING);
    CustomHome_StepInput(A_BUTTON, 0);
    EXPECT_EQ(CustomHome_ConsumePendingAction(), CUSTOM_HOME_ACTION_NONE);
    EXPECT_EQ(st->statusCode, CUSTOM_HOME_STATUS_ERR);

    ResetHomeTestEnv();
}

TEST("CustomHome hooks cleanly bypass when modified mGBA host extension is absent")
{
    ResetHomeTestEnv();

    /* Under stock mgba-rom-test without Poketopia I/O ACK, Probe() is FALSE. */
    EXPECT_EQ(CustomMgbaExt_Probe(), FALSE);
    EXPECT_EQ(CustomHome_TryStartNewGame(), FALSE);
    EXPECT_EQ(CustomHome_TryContinueSavedGame(), FALSE);
    EXPECT_EQ(CustomHome_StartFromOverworld(), FALSE);
    EXPECT_EQ(CustomHome_TryResumeFromStorage(), FALSE);
    EXPECT_EQ(CalculatePlayerPartyCount(), 0);
}

#endif // CUSTOM_POKETOPIA_HOME && CUSTOM_MGBA_EXT

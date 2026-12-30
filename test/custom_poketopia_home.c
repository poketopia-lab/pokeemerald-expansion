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
    EXPECT_EQ(pkt.cursor, CUSTOM_HOME_TOP_COLOSSEUM);
    EXPECT_EQ(pkt.pageMode, CUSTOM_HOME_PAGE_TOP);
    EXPECT_EQ(pkt.subCursor, 0u);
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
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_HOME_ALL_UNLOCKED);
    CustomHome_Init();
    st = CustomHome_GetState();

    /* Initial cursor starts on Hero Colosseum [0] on the 4-slot TOP page. */
    EXPECT_EQ(st->pageMode, CUSTOM_HOME_PAGE_TOP);
    EXPECT_EQ(st->cursor, CUSTOM_HOME_TOP_COLOSSEUM);

    /* TOP 4-slot navigation: Colosseum [0] -> Prep [1] -> Quest [2] -> Other [3] -> back left to [0]. */
    CustomHome_StepInput(DPAD_RIGHT, 0);
    EXPECT_EQ(st->cursor, CUSTOM_HOME_TOP_PREP);
    CustomHome_StepInput(DPAD_DOWN, 0);
    EXPECT_EQ(st->cursor, CUSTOM_HOME_TOP_QUEST);
    CustomHome_StepInput(A_BUTTON, 0);
    EXPECT_EQ(CustomHome_ConsumePendingAction(), CUSTOM_HOME_ACTION_QUESTS);
    CustomHome_StepInput(DPAD_DOWN, 0);
    EXPECT_EQ(st->cursor, CUSTOM_HOME_TOP_OTHER);
    CustomHome_StepInput(DPAD_LEFT, 0);
    EXPECT_EQ(st->cursor, CUSTOM_HOME_TOP_COLOSSEUM);

    /* Enter OTHER 2x2 sub-page and navigate Records [0] -> Options [1] -> Field [3]. */
    CustomHome_StepInput(DPAD_RIGHT, 0);
    CustomHome_StepInput(DPAD_DOWN, 0);
    CustomHome_StepInput(DPAD_DOWN, 0);
    EXPECT_EQ(st->cursor, CUSTOM_HOME_TOP_OTHER);
    CustomHome_StepInput(A_BUTTON, 0);
    EXPECT_EQ(st->pageMode, CUSTOM_HOME_PAGE_OTHER);
    EXPECT_EQ(st->subCursor, CUSTOM_HOME_OTHER_RECORDS);
    CustomHome_StepInput(DPAD_RIGHT, 0);
    EXPECT_EQ(st->subCursor, CUSTOM_HOME_OTHER_OPTIONS);
    CustomHome_StepInput(DPAD_DOWN, 0);
    EXPECT_EQ(st->subCursor, CUSTOM_HOME_OTHER_FIELD);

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

    /* [B] returns from OTHER to TOP with cursor preserved on OTHER [3]. */
    CustomHome_StepInput(B_BUTTON, 0);
    EXPECT_EQ(st->pageMode, CUSTOM_HOME_PAGE_TOP);
    EXPECT_EQ(st->cursor, CUSTOM_HOME_TOP_OTHER);

    /* [X] shortcut opens Report Sheet Confirm defaulting to YES (0); A enters SAVE_WRITING. */
    CustomHome_StepInput(0, CUSTOM_MGBA_VKEY_X);
    EXPECT_EQ(st->modalKind, CUSTOM_HOME_MODAL_SAVE_CONFIRM);
    EXPECT_EQ(st->modalCursor, 0u);
    CustomHome_StepInput(A_BUTTON, 0);
    EXPECT_EQ(st->modalKind, CUSTOM_HOME_MODAL_SAVE_WRITING);
    EXPECT_EQ(CustomHome_ConsumePendingAction(), CUSTOM_HOME_ACTION_SAVE);
    /* Complete save and dismiss SAVE_DONE so subsequent shortcuts run on TOP. */
    CustomHome_ApplySaveResult(TRUE);
    EXPECT_EQ(st->modalKind, CUSTOM_HOME_MODAL_SAVE_DONE);
    CustomHome_StepInput(A_BUTTON, 0);
    EXPECT_EQ(st->modalKind, CUSTOM_HOME_MODAL_NONE);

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

    /* Enter PREP 5-row sub-page: Scout [0] -> Training [1] -> Teams [2] -> Organize [3] -> BP Shop [4]. */
    CustomHome_Init();
    CustomHome_StepInput(DPAD_RIGHT, 0);
    EXPECT_EQ(st->cursor, CUSTOM_HOME_TOP_PREP);
    CustomHome_StepInput(A_BUTTON, 0);
    EXPECT_EQ(st->pageMode, CUSTOM_HOME_PAGE_PREP);
    EXPECT_EQ(st->subCursor, CUSTOM_HOME_PREP_SCOUT);
    CustomHome_StepInput(DPAD_DOWN, 0);
    CustomHome_StepInput(DPAD_DOWN, 0);
    CustomHome_StepInput(DPAD_DOWN, 0);
    EXPECT_EQ(st->subCursor, CUSTOM_HOME_PREP_ORGANIZE);
    CustomHome_StepInput(A_BUTTON, 0);
    EXPECT_EQ(st->modalKind, CUSTOM_HOME_MODAL_NONE);
    EXPECT_EQ(CustomHome_ConsumePendingAction(), CUSTOM_HOME_ACTION_BOX_HPTD);
    /* Launching a sub-overlay keeps PREP pageMode and subCursor for seamless return. */
    EXPECT_EQ(st->pageMode, CUSTOM_HOME_PAGE_PREP);
    EXPECT_EQ(st->subCursor, CUSTOM_HOME_PREP_ORGANIZE);

    /* [B] returns from PREP to TOP with cursor preserved on PREP [1]. */
    CustomHome_StepInput(B_BUTTON, 0);
    EXPECT_EQ(st->pageMode, CUSTOM_HOME_PAGE_TOP);
    EXPECT_EQ(st->cursor, CUSTOM_HOME_TOP_PREP);

    CustomHome_StepInput(SELECT_BUTTON, 0);
    EXPECT_EQ(CustomHome_ConsumePendingAction(), CUSTOM_HOME_ACTION_PARTY_HPT9);

    /* Empty-party guard blocks Training (inside PREP) and Party HPT9 safely without crashing. */
    ZeroPlayerPartyMons();
    CalculatePlayerPartyCount();
    CustomHome_Init();
    CustomHome_StepInput(DPAD_RIGHT, 0);
    CustomHome_StepInput(A_BUTTON, 0);
    CustomHome_StepInput(DPAD_DOWN, 0);
    EXPECT_EQ(st->pageMode, CUSTOM_HOME_PAGE_PREP);
    EXPECT_EQ(st->subCursor, CUSTOM_HOME_PREP_TRAINING);
    CustomHome_StepInput(A_BUTTON, 0);
    EXPECT_EQ(CustomHome_ConsumePendingAction(), CUSTOM_HOME_ACTION_NONE);
    EXPECT_EQ(st->statusCode, CUSTOM_HOME_STATUS_ERR);

    /* PREP -> Training opens inline 2x3 right-pane picker focusing slot 0 (Raichu), navigates grid, and confirms target. */
    {
        struct CustomMgbaHomePacket pkt;

        ResetHomeTestEnv();
        CustomHome_InitNewGameData();
        CustomHome_Init();
        CustomHome_StepInput(DPAD_RIGHT, 0);
        CustomHome_StepInput(A_BUTTON, 0);      /* Enter PREP */
        CustomHome_StepInput(DPAD_DOWN, 0);     /* Focus Training */
        EXPECT_EQ(st->subCursor, CUSTOM_HOME_PREP_TRAINING);
        CustomHome_StepInput(A_BUTTON, 0);      /* Enter inline 2x3 right-pane picker */
        EXPECT_EQ(st->trainingPickActive, TRUE);
        EXPECT_EQ(st->trainingPickCursor, 0u);
        EXPECT_EQ(CustomHome_ConsumePendingAction(), CUSTOM_HOME_ACTION_NONE);
        CustomHome_BuildPacket(&pkt);
        EXPECT_EQ(pkt.trainingPickActive, 1u);
        EXPECT_EQ(pkt.trainingPickCursor, 0u);
        CustomHome_StepInput(DPAD_RIGHT, 0);    /* Slot 0 -> Slot 1 */
        EXPECT_EQ(st->trainingPickCursor, 1u);
        CustomHome_StepInput(DPAD_DOWN, 0);     /* Slot 1 -> Slot 3 */
        EXPECT_EQ(st->trainingPickCursor, 3u);
        CustomHome_StepInput(A_BUTTON, 0);      /* Confirm Party slot 3 */
        EXPECT_EQ(CustomHome_ConsumePendingAction(), CUSTOM_HOME_ACTION_TRAINING);
        EXPECT_EQ(st->trainingTargetKind, CUSTOM_MGBA_STATUS_SOURCE_PARTY);
        EXPECT_EQ(st->trainingTargetSlot, 3u);
        CustomHome_StepInput(B_BUTTON, 0);      /* Cancel back to PREP menu */
        EXPECT_EQ(st->trainingPickActive, FALSE);
        EXPECT_EQ(st->pageMode, CUSTOM_HOME_PAGE_PREP);
    }

    ResetHomeTestEnv();
}

TEST("CustomHome staged progression, Clear-Getter goals, additive rating, and veteran overrides")
{
    struct CustomMgbaHomePacket pkt;
    u16 ratingBefore;
    u16 ratingAfterLoss;
    const struct CustomHomeState *st;

    ResetHomeTestEnv();
    CustomHome_InitNewGameData();
    CustomHome_Init();
    st = CustomHome_GetState();

    /* Brand-new save needs Opening Exhibition and starts at Stage 1 with core loop immediately open
     * (Colosseum / Scout / Training / Organize / BP Shop / Options / Save), while Records (Stage 2)
     * and Battle Teams / Field (Stage 3) unlock as players progress. */
    EXPECT_EQ(CustomHome_ShouldStartOpeningExhibition(), TRUE);
    CustomHome_BuildPacket(&pkt);
    EXPECT_EQ(pkt.homeStage, 1u);
    EXPECT_NE(pkt.unlockedItemsMask & (1u << CUSTOM_HOME_ITEM_COLOSSEUM), 0u);
    EXPECT_NE(pkt.unlockedItemsMask & (1u << CUSTOM_HOME_ITEM_SCOUT), 0u);
    EXPECT_NE(pkt.unlockedItemsMask & (1u << CUSTOM_HOME_ITEM_TRAINING), 0u);
    EXPECT_NE(pkt.unlockedItemsMask & (1u << CUSTOM_HOME_ITEM_ORGANIZE), 0u);
    EXPECT_NE(pkt.unlockedItemsMask & (1u << CUSTOM_HOME_ITEM_SHOP), 0u);
    EXPECT_NE(pkt.unlockedItemsMask & (1u << CUSTOM_HOME_ITEM_OPTIONS), 0u);
    EXPECT_NE(pkt.unlockedItemsMask & (1u << CUSTOM_HOME_ITEM_SAVE), 0u);
    EXPECT_EQ(pkt.unlockedItemsMask & (1u << CUSTOM_HOME_ITEM_RECORDS), 0u);
    EXPECT_EQ(pkt.unlockedItemsMask & (1u << CUSTOM_HOME_ITEM_TEAMS), 0u);
    EXPECT_EQ(pkt.unlockedItemsMask & (1u << CUSTOM_HOME_ITEM_FIELD), 0u);
    EXPECT_EQ(pkt.nextGoalId, 0u); /* Goal 0 = Opening Exhibition */
    EXPECT_EQ(pkt.poketopiaRankTier, 0u);

    /* Trying to open locked Battle Teams inside PREP in Stage 1 returns a friendly unlock hint. */
    CustomHome_StepInput(DPAD_RIGHT, 0);
    CustomHome_StepInput(A_BUTTON, 0);
    CustomHome_StepInput(DPAD_DOWN, 0);
    CustomHome_StepInput(DPAD_DOWN, 0);
    EXPECT_EQ(st->pageMode, CUSTOM_HOME_PAGE_PREP);
    EXPECT_EQ(st->subCursor, CUSTOM_HOME_PREP_TEAMS);
    CustomHome_StepInput(A_BUTTON, 0);
    EXPECT_EQ(CustomHome_ConsumePendingAction(), CUSTOM_HOME_ACTION_NONE);
    EXPECT_EQ(st->statusCode, CUSTOM_HOME_STATUS_ERR);

    /* Trying to open locked Records inside OTHER in Stage 1 also returns a friendly unlock hint. */
    CustomHome_StepInput(B_BUTTON, 0);
    CustomHome_StepInput(DPAD_DOWN, 0);
    CustomHome_StepInput(DPAD_DOWN, 0);
    CustomHome_StepInput(A_BUTTON, 0);
    EXPECT_EQ(st->pageMode, CUSTOM_HOME_PAGE_OTHER);
    EXPECT_EQ(st->subCursor, CUSTOM_HOME_OTHER_RECORDS);
    CustomHome_StepInput(A_BUTTON, 0);
    EXPECT_EQ(CustomHome_ConsumePendingAction(), CUSTOM_HOME_ACTION_NONE);
    EXPECT_EQ(st->statusCode, CUSTOM_HOME_STATUS_ERR);

    /* Completing Opening sets ONBOARDING_DONE and advances nextGoalId -> 1 (First Win). */
    CustomHome_NotifyOpeningComplete(TRUE, "初戦勝利！");
    EXPECT_EQ(CustomHome_ShouldStartOpeningExhibition(), FALSE);
    CustomHome_BuildPacket(&pkt);
    EXPECT_NE(pkt.goalCompletedMask & CUSTOM_HOME_GOAL_OPENING, 0u);
    EXPECT_EQ(pkt.nextGoalId, 1u);

    /* 1 Colosseum win promotes Stage 1 -> Stage 2 (Records unlocked; Battle Teams & Field remain Stage 3). */
    gSaveBlock3Ptr->custom.colosseum.totalWins = 1u;
    CustomHome_BuildPacket(&pkt);
    EXPECT_EQ(pkt.homeStage, 2u);
    EXPECT_NE(pkt.unlockedItemsMask & (1u << CUSTOM_HOME_ITEM_RECORDS), 0u);
    EXPECT_EQ(pkt.unlockedItemsMask & (1u << CUSTOM_HOME_ITEM_TEAMS), 0u);
    EXPECT_EQ(pkt.unlockedItemsMask & (1u << CUSTOM_HOME_ITEM_FIELD), 0u);
    EXPECT_NE(pkt.goalCompletedMask & CUSTOM_HOME_GOAL_FIRST_WIN, 0u);
    ratingBefore = pkt.poketopiaRating;
    EXPECT(ratingBefore > 0u);

    /* Losing battles must NEVER reduce additive Poketopia Rating. */
    gSaveBlock3Ptr->custom.colosseum.totalLosses = 50u;
    CustomHome_BuildPacket(&pkt);
    ratingAfterLoss = pkt.poketopiaRating;
    EXPECT_EQ(ratingAfterLoss, ratingBefore);

    /* 3 total wins promotes to Stage 3 (all 10 cards unlocked). */
    gSaveBlock3Ptr->custom.colosseum.totalWins = 3u;
    CustomHome_BuildPacket(&pkt);
    EXPECT_EQ(pkt.homeStage, 3u);
    EXPECT_EQ(pkt.unlockedItemsMask, (u16)((1u << CUSTOM_HOME_ITEM_COUNT) - 1u));

    /* On a fresh save, SANDBOX_UNLOCK or HOME_ALL_UNLOCKED unlocks Stage 3 immediately. */
    ResetHomeTestEnv();
    CustomHome_InitNewGameData();
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_HOME_ALL_UNLOCKED);
    CustomHome_BuildPacket(&pkt);
    EXPECT_EQ(pkt.homeStage, 3u);
    EXPECT_EQ(pkt.unlockedItemsMask, (u16)((1u << CUSTOM_HOME_ITEM_COUNT) - 1u));

    /* Phase C + Prism: HPTC masks report all 9 Colosseum cups (low bits 0..7 + hi bit 0) cleanly. */
    CustomColosseum_SetSandboxUnlocked(TRUE);
    gSaveBlock3Ptr->custom.colosseum.cups[CUSTOM_COLOSSEUM_REVERSE].singlesClearRank = 1u;
    gSaveBlock3Ptr->custom.colosseum.cups[CUSTOM_COLOSSEUM_NEON].doublesClearRank = 2u;
    CustomSave_GetColosseumCupRecordMut(&gSaveBlock3Ptr->custom, CUSTOM_COLOSSEUM_PRISM)->singlesClearRank = 2u;
    CustomHome_BuildPacket(&pkt);
    EXPECT_EQ(pkt.cupsUnlockedMask, 0xFFu);
    EXPECT_EQ(pkt.cupsUnlockedMaskHi, 0x01u);
    EXPECT_NE(pkt.cupsClearedStdMask & (1u << CUSTOM_COLOSSEUM_REVERSE), 0u);
    EXPECT_NE(pkt.cupsClearedMasterMask & (1u << CUSTOM_COLOSSEUM_NEON), 0u);
    EXPECT_NE(pkt.cupsClearedStdMaskHi & 0x01u, 0u);
    EXPECT_NE(pkt.cupsClearedMasterMaskHi & 0x01u, 0u);

    ResetHomeTestEnv();
}

TEST("CustomHome Report Sheet toggles Red/Blue protagonist, locks while writing, and snapshots live party")
{
    struct CustomMgbaHomePacket pkt;
    const struct CustomHomeState *st;

    ResetHomeTestEnv();
    CustomHome_InitNewGameData();
    CustomHome_Init();
    st = CustomHome_GetState();

    /* Switch Home preview to empty Battle Team 1 (previewSource == 1) before opening Report. */
    CustomHome_StepInput(R_BUTTON, 0);
    EXPECT_EQ(st->previewSource, 1u);
    CustomHome_BuildPacket(&pkt);
    EXPECT_EQ(pkt.previewCount, 0u);
    EXPECT_EQ(pkt.trainerGender, 0u); /* Default Quick Start = MALE (Red) */

    /* Opening Report via [X] snapshots actual 6-mon player party without mutating previewSource. */
    CustomHome_StepInput(0, CUSTOM_MGBA_VKEY_X);
    EXPECT_EQ(st->modalKind, CUSTOM_HOME_MODAL_SAVE_CONFIRM);
    EXPECT_EQ(st->previewSource, 1u);
    CustomHome_BuildPacket(&pkt);
    EXPECT_EQ(pkt.previewCount, 6u);
    EXPECT_NE(pkt.previewMons[0].species, SPECIES_NONE);

    /* [L]/[R] on SAVE_CONFIRM toggles protagonist gender (Red <-> Blue/Leaf) immediately. */
    CustomHome_StepInput(R_BUTTON, 0);
    EXPECT_EQ(gSaveBlock2Ptr->playerGender, FEMALE);
    CustomHome_BuildPacket(&pkt);
    EXPECT_EQ(pkt.trainerGender, 1u);
    CustomHome_StepInput(L_BUTTON, 0);
    EXPECT_EQ(gSaveBlock2Ptr->playerGender, MALE);
    CustomHome_BuildPacket(&pkt);
    EXPECT_EQ(pkt.trainerGender, 0u);
    CustomHome_StepInput(R_BUTTON, 0); /* Leave as Blue (FEMALE) for save verification */

    /* Confirming enters SAVE_WRITING and ignores all key inputs until Flash write finishes. */
    CustomHome_StepInput(A_BUTTON, 0);
    EXPECT_EQ(st->modalKind, CUSTOM_HOME_MODAL_SAVE_WRITING);
    EXPECT_EQ(CustomHome_ConsumePendingAction(), CUSTOM_HOME_ACTION_SAVE);
    CustomHome_StepInput(B_BUTTON | A_BUTTON | R_BUTTON | DPAD_RIGHT, 0);
    EXPECT_EQ(st->modalKind, CUSTOM_HOME_MODAL_SAVE_WRITING);
    EXPECT_EQ(gSaveBlock2Ptr->playerGender, FEMALE);

    /* Flash error transitions to SAVE_ERROR, ignores L/R, and closes on [B]. */
    CustomHome_ApplySaveResult(FALSE);
    EXPECT_EQ(st->modalKind, CUSTOM_HOME_MODAL_SAVE_ERROR);
    CustomHome_StepInput(L_BUTTON, 0);
    EXPECT_EQ(gSaveBlock2Ptr->playerGender, FEMALE);
    EXPECT_EQ(st->modalKind, CUSTOM_HOME_MODAL_SAVE_ERROR);
    CustomHome_StepInput(B_BUTTON, 0);
    EXPECT_EQ(st->modalKind, CUSTOM_HOME_MODAL_NONE);
    EXPECT_EQ(st->previewSource, 1u); /* Preview source restored intact after closing Report */

    /* Flash success transitions to SAVE_DONE, ignores L/R, and closes on [A]. */
    CustomHome_StepInput(0, CUSTOM_MGBA_VKEY_X);
    CustomHome_StepInput(A_BUTTON, 0);
    EXPECT_EQ(CustomHome_ConsumePendingAction(), CUSTOM_HOME_ACTION_SAVE);
    CustomHome_ApplySaveResult(TRUE);
    EXPECT_EQ(st->modalKind, CUSTOM_HOME_MODAL_SAVE_DONE);
    CustomHome_StepInput(R_BUTTON, 0);
    EXPECT_EQ(st->modalKind, CUSTOM_HOME_MODAL_SAVE_DONE);
    CustomHome_StepInput(A_BUTTON, 0);
    EXPECT_EQ(st->modalKind, CUSTOM_HOME_MODAL_NONE);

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

TEST("CustomHome batches Auto-Save until multi-member Training picker closes with [B]")
{
    const struct CustomHomeState *st;

    ResetHomeTestEnv();
    CustomHome_InitNewGameData();
    CustomSave_SetAutosaveEnabled(TRUE);
    CustomSave_ClearAutosaveDirty();
    CustomHome_Init();

    /* Enter TOP -> PREP ([DPAD_RIGHT] + [A]) -> Training ([DPAD_DOWN] + [A]) -> 2x3 picker. */
    EXPECT_EQ(CustomHome_StepInput(DPAD_RIGHT, 0), TRUE);
    EXPECT_EQ(CustomHome_StepInput(A_BUTTON, 0), TRUE); /* Open PREP */
    EXPECT_EQ(CustomHome_StepInput(DPAD_DOWN, 0), TRUE); /* Select Training (row 1) */
    EXPECT_EQ(CustomHome_StepInput(A_BUTTON, 0), TRUE); /* Enter trainingPickActive */
    st = CustomHome_GetState();
    EXPECT_EQ(st->trainingPickActive, TRUE);
    EXPECT_EQ(st->pendingBatchedAutosave, FALSE);

    /* Simulate committing edits on 2 different party members: dirty flag set, NO Home save yet. */
    CustomSave_MarkAutosaveDirty();
    EXPECT_EQ(CustomSave_IsAutosaveDirty(), TRUE);
    EXPECT_EQ(st->pendingBatchedAutosave, FALSE);

    /* Closing trainingPickActive via [B] after all members finishes arms ONE batched Auto-Save. */
    EXPECT_EQ(CustomHome_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(st->trainingPickActive, FALSE);
    EXPECT_EQ(st->pendingBatchedAutosave, TRUE);

    /* When Auto-Save is OFF, closing trainingPickActive must NOT arm batched Auto-Save. */
    CustomSave_SetAutosaveEnabled(FALSE);
    CustomHome_Init();
    EXPECT_EQ(CustomHome_StepInput(DPAD_RIGHT, 0), TRUE);
    EXPECT_EQ(CustomHome_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomHome_StepInput(DPAD_DOWN, 0), TRUE);
    EXPECT_EQ(CustomHome_StepInput(A_BUTTON, 0), TRUE);
    CustomSave_MarkAutosaveDirty();
    EXPECT_EQ(CustomHome_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomHome_GetState()->pendingBatchedAutosave, FALSE);

    ResetHomeTestEnv();
}

#endif // CUSTOM_POKETOPIA_HOME && CUSTOM_MGBA_EXT

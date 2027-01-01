#include "global.h"
#include "battle.h"
#include "battle_setup.h"
#include "config/battle.h"
#include "event_data.h"
#include "pokemon.h"
#include "pokemon_storage_system.h"
#include "constants/battle.h"
#include "constants/flags.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/opponents.h"
#include "constants/pokemon.h"
#include "constants/songs.h"
#include "constants/species.h"
#include "custom/battle_rules.h"
#include "custom/battle_teams.h"
#include "custom/colosseum.h"
#include "custom/mgba_ext.h"
#include "custom/owned_items.h"
#include "custom/save_data.h"
#include "custom/team_preview.h"
#include "test/test.h"

static void PutPreviewBoxMon(u8 boxId, u8 boxPos, enum Species species, u8 level, enum Item heldItem, enum Move m0, enum Move m1, enum Type teraType)
{
    struct Pokemon mon;
    u8 tera = (u8)teraType;

    CreateMon(&mon, species, level, 31, OTID_STRUCT_PLAYER_ID);
    SetMonData(&mon, MON_DATA_HELD_ITEM, &heldItem);
    SetMonData(&mon, MON_DATA_TERA_TYPE, &tera);
    SetMonMoveSlot(&mon, m0, 0);
    SetMonMoveSlot(&mon, m1, 1);
    SetMonMoveSlot(&mon, MOVE_NONE, 2);
    SetMonMoveSlot(&mon, MOVE_NONE, 3);
    CalculateMonStats(&mon);
    gPokemonStoragePtr->boxes[boxId][boxPos] = mon.box;
}

static void CreateOpponentMon(struct Pokemon *outMon, enum Species species, enum Item item)
{
    CreateMon(outMon, species, 50, 31, OTID_STRUCT_PLAYER_ID);
    SetMonData(outMon, MON_DATA_HELD_ITEM, &item);
    CalculateMonStats(outMon);
}

static void CreateAliveMon(struct Pokemon *outMon, enum Species species, u8 level)
{
    CreateMon(outMon, species, level, 31, OTID_STRUCT_PLAYER_ID);
    CalculateMonStats(outMon);
}

TEST("CustomTeamPreview serializes real Pokemon into HPT1 v1 packet with disclosure policy")
{
    struct Pokemon player[6];
    struct Pokemon opp[6];
    u8 order[6] = { 1, 0, 2, 0, 0, 0 };
    const struct CustomMgbaExtPacket *pkt;
    u8 tera = TYPE_FIRE;
    enum Item item = ITEM_CLEAR_AMULET;

    memset(player, 0, sizeof(player));
    memset(opp, 0, sizeof(opp));

    CreateMon(&player[0], SPECIES_KORAIDON, 50, 31, OTID_STRUCT_PLAYER_ID);
    SetMonData(&player[0], MON_DATA_HELD_ITEM, &item);
    SetMonData(&player[0], MON_DATA_TERA_TYPE, &tera);
    SetMonMoveSlot(&player[0], MOVE_COLLISION_COURSE, 0);
    SetMonMoveSlot(&player[0], MOVE_PROTECT, 1);
    CalculateMonStats(&player[0]);

    CreateOpponentMon(&opp[0], SPECIES_ARCEUS_FAIRY, ITEM_PIXIE_PLATE);
    CreateOpponentMon(&opp[1], SPECIES_SILVALLY_FAIRY, ITEM_FAIRY_MEMORY);
    CreateOpponentMon(&opp[2], SPECIES_URSHIFU_RAPID_STRIKE, ITEM_CHOICE_BAND);

    CustomMgbaExt_PublishTeamPreviewFromParties(
        player, 1, opp, 3, order, 1, 0, CUSTOM_MGBA_TAB_STATS, 4, NULL);

    pkt = CustomMgbaExt_GetLastPacket();
    EXPECT_EQ(pkt->magic, CUSTOM_MGBA_EXT_PKT_MAGIC);
    EXPECT_EQ(pkt->version, CUSTOM_MGBA_EXT_ABI_VERSION);
    EXPECT_EQ(pkt->screenId, CUSTOM_MGBA_CMD_TEAM_PREVIEW_V4);
    EXPECT_EQ(pkt->focusSide, 1);
    EXPECT_EQ(pkt->focusSlot, 0);
    EXPECT_EQ(pkt->detailTab, CUSTOM_MGBA_TAB_STATS);
    EXPECT_EQ(pkt->pickCount, 4);

    EXPECT_EQ(pkt->playerParty[0].species, SPECIES_KORAIDON);
    EXPECT_EQ(pkt->playerParty[0].item, ITEM_CLEAR_AMULET);
    EXPECT_EQ(pkt->playerParty[0].moves[0], MOVE_COLLISION_COURSE);
    EXPECT_EQ(pkt->playerParty[0].moves[1], MOVE_PROTECT);
    EXPECT_EQ(pkt->playerParty[0].level, 50);
    EXPECT_EQ(pkt->playerParty[0].teraType, TYPE_FIRE);
    EXPECT_EQ(CUSTOM_MGBA_PREVIEW_POLICY(pkt->playerParty[0].typeDisplayPolicy), TYPE_DISPLAY_PUBLIC);
    EXPECT_EQ(pkt->playerParty[0].selectionOrder, 1);
    EXPECT_GT(pkt->playerParty[0].stats[0], 0);
    EXPECT_EQ(pkt->playerParty[1].species, SPECIES_NONE);

    // Hidden / base-only opponents collapse to their base form so Plate / Memory identity never reaches the host.
    EXPECT_EQ(pkt->opponentParty[0].species, SPECIES_ARCEUS_NORMAL);
    EXPECT_EQ(pkt->opponentParty[0].typeDisplayPolicy, TYPE_DISPLAY_HIDDEN);
    EXPECT_EQ(pkt->opponentParty[0].type1, TYPE_MYSTERY);
    EXPECT_EQ(pkt->opponentParty[0].type2, TYPE_MYSTERY);
    EXPECT_EQ(pkt->opponentParty[1].species, SPECIES_SILVALLY_NORMAL);
    EXPECT_EQ(pkt->opponentParty[1].typeDisplayPolicy, TYPE_DISPLAY_BASE_ONLY);
    EXPECT_EQ(pkt->opponentParty[1].type1, TYPE_NORMAL);
    EXPECT_EQ(pkt->opponentParty[2].species, SPECIES_URSHIFU_RAPID_STRIKE);
    EXPECT_EQ(pkt->opponentParty[2].typeDisplayPolicy, TYPE_DISPLAY_PUBLIC);
    EXPECT_EQ(pkt->opponentParty[2].type1, TYPE_FIGHTING);
    EXPECT_EQ(pkt->opponentParty[2].type2, TYPE_WATER);

    // Every opponent secret (item, ability, moves, Tera, stats) is stripped at the source.
    EXPECT_EQ(pkt->opponentParty[0].item, ITEM_NONE);
    EXPECT_EQ(pkt->opponentParty[2].item, ITEM_NONE);
    EXPECT_EQ(pkt->opponentParty[2].ability, 0);
    EXPECT_EQ(pkt->opponentParty[2].moves[0], MOVE_NONE);
    EXPECT_EQ(pkt->opponentParty[2].teraType, TYPE_NONE);
    EXPECT_EQ(pkt->opponentParty[2].stats[0], 0);
    EXPECT_EQ(pkt->opponentParty[2].stats[5], 0);
    EXPECT_EQ(pkt->opponentParty[3].species, SPECIES_NONE);

    CustomMgbaExt_HideOverlay();
}

TEST("CustomTeamPreview InitFromBattleTeam enforces BattleTeams rules without mutating Box")
{
    struct Pokemon opp[6];
    struct CustomBattleRules rules;
    struct CustomBattleRuleResult result;
    const struct CustomTeamPreviewState *st;

    CustomSave_InitDefaults();
    ResetPokemonStorageSystem();
    memset(opp, 0, sizeof(opp));
    memset(&rules, 0, sizeof(rules));
    rules.allowDuplicateHeldItems = FALSE;
    rules.allowDuplicateSpecies = FALSE;
    rules.allowEggs = FALSE;
    rules.minPartySize = 4;
    rules.maxPartySize = 6;
    rules.normalizeLevel = 50;

    PutPreviewBoxMon(0, 0, SPECIES_KORAIDON, 72, ITEM_CLEAR_AMULET, MOVE_COLLISION_COURSE, MOVE_PROTECT, TYPE_FIRE);
    PutPreviewBoxMon(0, 1, SPECIES_FLUTTER_MANE, 60, ITEM_FOCUS_SASH, MOVE_MOONBLAST, MOVE_PROTECT, TYPE_FAIRY);
    PutPreviewBoxMon(0, 2, SPECIES_INCINEROAR, 65, ITEM_SITRUS_BERRY, MOVE_FAKE_OUT, MOVE_PROTECT, TYPE_GRASS);
    PutPreviewBoxMon(0, 3, SPECIES_RILLABOOM, 58, ITEM_ASSAULT_VEST, MOVE_FAKE_OUT, MOVE_WOOD_HAMMER, TYPE_FIRE);

    CustomOwnedItems_GrantItem(ITEM_CLEAR_AMULET);
    CustomOwnedItems_GrantItem(ITEM_FOCUS_SASH);
    CustomOwnedItems_GrantItem(ITEM_SITRUS_BERRY);
    CustomOwnedItems_GrantItem(ITEM_ASSAULT_VEST);

    EXPECT_EQ(CustomBattleTeams_TryRegister(0, 0, 0, 0), TRUE);
    EXPECT_EQ(CustomBattleTeams_TryRegister(0, 1, 0, 1), TRUE);
    EXPECT_EQ(CustomBattleTeams_TryRegister(0, 2, 0, 2), TRUE);
    EXPECT_EQ(CustomBattleTeams_TryRegister(0, 3, 0, 3), TRUE);

    /* Duplicate item override on slot 1 must fail entry validation */
    EXPECT_EQ(CustomBattleTeams_TrySetHeldItemOverride(0, 1, ITEM_CLEAR_AMULET), TRUE);
    EXPECT_EQ(CustomTeamPreview_InitFromBattleTeam(0, &rules, opp, 0, 4, &result), FALSE);
    EXPECT_EQ(result.violation, CUSTOM_RULE_ERR_DUPLICATE_ITEM);
    EXPECT_EQ(result.dupItem, ITEM_CLEAR_AMULET);

    /* Restore unique item override -> Init succeeds with Lv50 copies; Box stays Lv72 */
    EXPECT_EQ(CustomBattleTeams_TrySetHeldItemOverride(0, 1, ITEM_FOCUS_SASH), TRUE);
    EXPECT_EQ(CustomTeamPreview_InitFromBattleTeam(0, &rules, opp, 0, 4, &result), TRUE);
    EXPECT_EQ(result.violation, CUSTOM_RULE_OK);

    st = CustomTeamPreview_GetState();
    EXPECT_EQ(st->active, TRUE);
    EXPECT_EQ(st->teamId, 0);
    EXPECT_EQ(st->playerCount, 4);
    EXPECT_EQ(GetMonData((struct Pokemon *)&st->playerParty[0], MON_DATA_LEVEL), 50);
    EXPECT_EQ(GetLevelFromBoxMonExp(&gPokemonStoragePtr->boxes[0][0]), 72);
}

TEST("CustomTeamPreview interactive StepInput handles cursor, virtual X/Y, B undo/cancel, and START confirm")
{
    struct Pokemon player[6];
    struct Pokemon opp[6];
    const struct CustomTeamPreviewState *st;
    const struct CustomMgbaExtPacket *pkt;
    static const enum Species sPlayerSpecies[6] = {
        SPECIES_KORAIDON, SPECIES_FLUTTER_MANE, SPECIES_INCINEROAR,
        SPECIES_RILLABOOM, SPECIES_URSHIFU_RAPID_STRIKE, SPECIES_AMOONGUSS
    };
    static const enum Item sPlayerItems[6] = {
        ITEM_CLEAR_AMULET, ITEM_FOCUS_SASH, ITEM_SITRUS_BERRY,
        ITEM_ASSAULT_VEST, ITEM_CHOICE_SCARF, ITEM_ROCKY_HELMET
    };
    u32 i;

    for (i = 0; i < 6; i++)
    {
        CreateMon(&player[i], sPlayerSpecies[i], 50, 31, OTID_STRUCT_PLAYER_ID);
        SetMonData(&player[i], MON_DATA_HELD_ITEM, &sPlayerItems[i]);
        CalculateMonStats(&player[i]);
        CreateOpponentMon(&opp[i], SPECIES_ARCEUS_FAIRY, ITEM_PIXIE_PLATE);
    }

    EXPECT_EQ(CustomTeamPreview_InitFromParties(player, 6, opp, 6, 4, NULL), TRUE);
    CustomTeamPreview_Publish();
    st = CustomTeamPreview_GetState();

    /* Virtual [X] rising edge toggles detail tab MOVES -> STATS; holding X does not re-toggle */
    EXPECT_EQ(CustomTeamPreview_StepInput(0, CUSTOM_MGBA_VKEY_X), TRUE);
    EXPECT_EQ(st->detailTab, CUSTOM_MGBA_TAB_STATS);
    EXPECT_EQ(CustomTeamPreview_StepInput(0, CUSTOM_MGBA_VKEY_X), TRUE);
    EXPECT_EQ(st->detailTab, CUSTOM_MGBA_TAB_STATS);
    EXPECT_EQ(CustomTeamPreview_StepInput(0, 0), TRUE);
    EXPECT_EQ(CustomTeamPreview_StepInput(0, CUSTOM_MGBA_VKEY_X), TRUE);
    EXPECT_EQ(st->detailTab, CUSTOM_MGBA_TAB_MOVES);
    EXPECT_EQ(CustomTeamPreview_StepInput(0, 0), TRUE);

    /* Pick slots 0, 2, 4, 5 via D-Pad + A */
    EXPECT_EQ(CustomTeamPreview_StepInput(A_BUTTON, 0), TRUE);              /* pick slot 0 (#1) */
    EXPECT_EQ(CustomTeamPreview_StepInput(DPAD_DOWN, 0), TRUE);             /* slot 1 */
    EXPECT_EQ(CustomTeamPreview_StepInput(DPAD_DOWN, 0), TRUE);             /* slot 2 */
    EXPECT_EQ(CustomTeamPreview_StepInput(A_BUTTON, 0), TRUE);              /* pick slot 2 (#2) */
    EXPECT_EQ(CustomTeamPreview_StepInput(DPAD_DOWN, 0), TRUE);             /* slot 3 */
    EXPECT_EQ(CustomTeamPreview_StepInput(DPAD_DOWN, 0), TRUE);             /* slot 4 */
    EXPECT_EQ(CustomTeamPreview_StepInput(A_BUTTON, 0), TRUE);              /* pick slot 4 (#3) */
    EXPECT_EQ(CustomTeamPreview_StepInput(DPAD_DOWN, 0), TRUE);             /* slot 5 */
    EXPECT_EQ(CustomTeamPreview_StepInput(A_BUTTON, 0), TRUE);              /* pick slot 5 (#4) */
    EXPECT_EQ(st->selectedCount, 4);

    /* Virtual [Y] on focused slot 5 (#4) promotes it ahead of slot 4 (#3) */
    EXPECT_EQ(CustomTeamPreview_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);
    EXPECT_EQ(st->selectedSlots[0], 0);
    EXPECT_EQ(st->selectedSlots[1], 2);
    EXPECT_EQ(st->selectedSlots[2], 5);
    EXPECT_EQ(st->selectedSlots[3], 4);
    EXPECT_EQ(st->selectionOrder[5], 3);
    EXPECT_EQ(st->selectionOrder[4], 4);

    /* B pops last pick (slot 4), then re-pick slot 1 instead */
    EXPECT_EQ(CustomTeamPreview_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(st->selectedCount, 3);
    EXPECT_EQ(st->selectionOrder[4], 0);
    EXPECT_EQ(CustomTeamPreview_StepInput(DPAD_DOWN, 0), TRUE);             /* wrap -> slot 0 */
    EXPECT_EQ(CustomTeamPreview_StepInput(DPAD_DOWN, 0), TRUE);             /* slot 1 */
    EXPECT_EQ(CustomTeamPreview_StepInput(A_BUTTON, 0), TRUE);              /* pick slot 1 (#4) */
    EXPECT_EQ(st->selectedCount, 4);

    /* START confirms and builds ordered Lv50 entry party [slot0, slot2, slot5, slot1] */
    EXPECT_EQ(CustomTeamPreview_StepInput(START_BUTTON, 0), FALSE);
    EXPECT_EQ(st->active, FALSE);
    EXPECT_EQ(st->confirmed, TRUE);
    EXPECT_EQ(st->builtEntryCount, 4);
    EXPECT_EQ(GetMonData((struct Pokemon *)&st->builtEntryParty[0], MON_DATA_SPECIES), SPECIES_KORAIDON);
    EXPECT_EQ(GetMonData((struct Pokemon *)&st->builtEntryParty[1], MON_DATA_SPECIES), SPECIES_INCINEROAR);
    EXPECT_EQ(GetMonData((struct Pokemon *)&st->builtEntryParty[2], MON_DATA_SPECIES), SPECIES_AMOONGUSS);
    EXPECT_EQ(GetMonData((struct Pokemon *)&st->builtEntryParty[3], MON_DATA_SPECIES), SPECIES_FLUTTER_MANE);

    pkt = CustomMgbaExt_GetLastPacket();
    EXPECT_EQ(pkt->screenId, CUSTOM_MGBA_CMD_HIDE);

    /* Fresh session: pressing B with 0 picks cancels and hides overlay */
    EXPECT_EQ(CustomTeamPreview_InitFromParties(player, 6, opp, 6, 4, NULL), TRUE);
    EXPECT_EQ(CustomTeamPreview_StepInput(B_BUTTON, 0), FALSE);
    EXPECT_EQ(st->cancelled, TRUE);
    EXPECT_EQ(st->confirmed, FALSE);
}

TEST("CustomTeamPreview battle auto toggle persists via CustomSaveData")
{
    CustomSave_InitDefaults();

    /* Default ON via inverted bit semantics (customFlags bit 2 == 0) */
    EXPECT_EQ(CustomTeamPreview_IsBattleAutoEnabled(), TRUE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_BATTLE_TEAM_PREVIEW_OFF), FALSE);

    EXPECT_EQ(CustomTeamPreview_ToggleBattleAutoEnabled(), FALSE);
    EXPECT_EQ(CustomTeamPreview_IsBattleAutoEnabled(), FALSE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_BATTLE_TEAM_PREVIEW_OFF), TRUE);

    CustomTeamPreview_ScriptToggleBattleAuto();
    EXPECT_EQ(gSpecialVar_Result, TRUE);
    EXPECT_EQ(CustomTeamPreview_IsBattleAutoEnabled(), TRUE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_BATTLE_TEAM_PREVIEW_OFF), FALSE);
}

TEST("CustomTeamPreview CanInterceptCurrentBattle enforces battle type, toggle, and party guards")
{
    u16 zeroHp = 0;

    CustomSave_InitDefaults();
    InitTrainerBattleParameter();
    ZeroPlayerPartyMons();
    ZeroEnemyPartyMons();
    FlagClear(B_FLAG_BXPY);
    FlagClear(B_FLAG_SKY_BATTLE);

    CreateAliveMon(&gParties[B_TRAINER_PLAYER][0], SPECIES_TREECKO, 20);
    CreateAliveMon(&gParties[B_TRAINER_PLAYER][1], SPECIES_TORCHIC, 20);
    gPartiesCount[B_TRAINER_PLAYER] = 2;
    CreateAliveMon(&gParties[B_TRAINER_OPPONENT_A][0], SPECIES_POOCHYENA, 18);
    gPartiesCount[B_TRAINER_OPPONENT_A] = 1;

    TRAINER_BATTLE_PARAM.opponentA = TRAINER_CALVIN_1;
    gBattleTypeFlags = BATTLE_TYPE_TRAINER;

    /* Standard mGBA headless test runner reports Probe == FALSE, so host probe gate safely bypasses */
    EXPECT_EQ(CustomTeamPreview_CanInterceptCurrentBattle(FALSE, TRUE), FALSE);

    /* Policy checks pass for standard Singles/Doubles trainers and Battle Tower Singles/Doubles */
    EXPECT_EQ(CustomTeamPreview_CanInterceptCurrentBattle(FALSE, FALSE), TRUE);
    gBattleTypeFlags = BATTLE_TYPE_TRAINER | BATTLE_TYPE_DOUBLE;
    EXPECT_EQ(CustomTeamPreview_CanInterceptCurrentBattle(FALSE, FALSE), TRUE);
    gBattleTypeFlags = BATTLE_TYPE_TRAINER | BATTLE_TYPE_BATTLE_TOWER;
    EXPECT_EQ(CustomTeamPreview_CanInterceptCurrentBattle(FALSE, FALSE), FALSE);
    EXPECT_EQ(CustomTeamPreview_CanInterceptCurrentBattle(TRUE, FALSE), TRUE);
    gBattleTypeFlags = BATTLE_TYPE_TRAINER | BATTLE_TYPE_BATTLE_TOWER | BATTLE_TYPE_DOUBLE;
    EXPECT_EQ(CustomTeamPreview_CanInterceptCurrentBattle(TRUE, FALSE), TRUE);

    /* Excluded battle types and flags */
    gBattleTypeFlags = 0;
    EXPECT_EQ(CustomTeamPreview_CanInterceptCurrentBattle(FALSE, FALSE), FALSE);
    gBattleTypeFlags = BATTLE_TYPE_TRAINER | BATTLE_TYPE_LINK;
    EXPECT_EQ(CustomTeamPreview_CanInterceptCurrentBattle(FALSE, FALSE), FALSE);
    gBattleTypeFlags = BATTLE_TYPE_TRAINER | BATTLE_TYPE_MULTI | BATTLE_TYPE_INGAME_PARTNER;
    EXPECT_EQ(CustomTeamPreview_CanInterceptCurrentBattle(FALSE, FALSE), FALSE);
    gBattleTypeFlags = BATTLE_TYPE_TRAINER | BATTLE_TYPE_FIRST_BATTLE;
    EXPECT_EQ(CustomTeamPreview_CanInterceptCurrentBattle(FALSE, FALSE), FALSE);
    gBattleTypeFlags = BATTLE_TYPE_TRAINER | BATTLE_TYPE_DOME;
    EXPECT_EQ(CustomTeamPreview_CanInterceptCurrentBattle(TRUE, FALSE), FALSE);
    gBattleTypeFlags = BATTLE_TYPE_TRAINER | BATTLE_TYPE_PYRAMID;
    EXPECT_EQ(CustomTeamPreview_CanInterceptCurrentBattle(TRUE, FALSE), FALSE);

    gBattleTypeFlags = BATTLE_TYPE_TRAINER;
    TRAINER_BATTLE_PARAM.earlyRival = TRUE;
    EXPECT_EQ(CustomTeamPreview_CanInterceptCurrentBattle(FALSE, FALSE), FALSE);
    TRAINER_BATTLE_PARAM.earlyRival = FALSE;

    TRAINER_BATTLE_PARAM.opponentA = TRAINER_SECRET_BASE;
    EXPECT_EQ(CustomTeamPreview_CanInterceptCurrentBattle(FALSE, FALSE), FALSE);
    TRAINER_BATTLE_PARAM.opponentA = TRAINER_CALVIN_1;

#if B_FLAG_BXPY != 0
    FlagSet(B_FLAG_BXPY);
    EXPECT_EQ(CustomTeamPreview_CanInterceptCurrentBattle(FALSE, FALSE), FALSE);
    FlagClear(B_FLAG_BXPY);
#endif

    /* Runtime toggle OFF suppresses interception */
    CustomTeamPreview_SetBattleAutoEnabled(FALSE);
    EXPECT_EQ(CustomTeamPreview_CanInterceptCurrentBattle(FALSE, FALSE), FALSE);
    CustomTeamPreview_SetBattleAutoEnabled(TRUE);

    /* Single alive player mon still qualifies (Doubles runs as 1v2); 0 alive bypasses interception */
    SetMonData(&gParties[B_TRAINER_PLAYER][1], MON_DATA_HP, &zeroHp);
    EXPECT_EQ(CustomTeamPreview_CanInterceptCurrentBattle(FALSE, FALSE), TRUE);
    gBattleTypeFlags = BATTLE_TYPE_TRAINER | BATTLE_TYPE_DOUBLE;
    EXPECT_EQ(CustomTeamPreview_CanInterceptCurrentBattle(FALSE, FALSE), TRUE);
    SetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_HP, &zeroHp);
    EXPECT_EQ(CustomTeamPreview_CanInterceptCurrentBattle(FALSE, FALSE), FALSE);
}

TEST("CustomTeamPreview allows 1-mon live double session as 1v2 and restores fainted slots")
{
    const struct CustomTeamPreviewState *st;
    u16 zeroHp = 0;

    CustomSave_InitDefaults();
    InitTrainerBattleParameter();
    ZeroPlayerPartyMons();
    ZeroEnemyPartyMons();

    CreateAliveMon(&gParties[B_TRAINER_PLAYER][0], SPECIES_TREECKO, 20);
    CreateAliveMon(&gParties[B_TRAINER_PLAYER][1], SPECIES_TORCHIC, 20);
    SetMonData(&gParties[B_TRAINER_PLAYER][1], MON_DATA_HP, &zeroHp);
    gPartiesCount[B_TRAINER_PLAYER] = 2;

    gBattleTypeFlags = BATTLE_TYPE_TRAINER | BATTLE_TYPE_DOUBLE;
    CreateAliveMon(&gParties[B_TRAINER_OPPONENT_A][0], SPECIES_POOCHYENA, 18);
    CreateAliveMon(&gParties[B_TRAINER_OPPONENT_A][1], SPECIES_ZIGZAGOON, 18);
    gPartiesCount[B_TRAINER_OPPONENT_A] = 2;

    EXPECT_EQ(CustomTeamPreview_CanInterceptCurrentBattle(FALSE, FALSE), TRUE);
    EXPECT_EQ(CustomTeamPreview_PrepareLiveBattleSession(FALSE, TRUE, FALSE), TRUE);
    st = CustomTeamPreview_GetState();
    EXPECT_EQ(st->playerCount, 1);
    EXPECT_EQ(st->opponentCount, 2);
    EXPECT_EQ(st->pickCount, 1);

    /* [B] cannot cancel mandatory battle at 0/1; pick slot 0 -> [START] confirms 1v2 */
    EXPECT_EQ(CustomTeamPreview_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomTeamPreview_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(st->selectedCount, 1);
    EXPECT_EQ(CustomTeamPreview_StepInput(START_BUTTON, 0), FALSE);
    EXPECT_EQ(st->confirmed, TRUE);

    EXPECT_EQ(CustomTeamPreview_CommitConfirmedPartyForBattle(), TRUE);
    EXPECT_EQ(gPartiesCount[B_TRAINER_PLAYER], 1);
    EXPECT_EQ(gPartiesCount[B_TRAINER_OPPONENT_A], 2);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_SPECIES), SPECIES_TREECKO);

    CustomTeamPreview_RestorePartyAfterBattle();
    EXPECT_EQ(gPartiesCount[B_TRAINER_PLAYER], 2);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_SPECIES), SPECIES_TREECKO);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][1], MON_DATA_SPECIES), SPECIES_TORCHIC);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][1], MON_DATA_HP), 0);
}

TEST("CustomTeamPreview mandatory trainer session blocks B cancel, preserves story EXP/HP, and restores unpicked slots")
{
    const struct CustomTeamPreviewState *st;
    u16 zeroHp = 0;
    u16 battleHp = 10;
    u32 beforeExp;
    u32 afterExp;
    u8 isEgg = TRUE;

    CustomSave_InitDefaults();
    InitTrainerBattleParameter();
    ZeroPlayerPartyMons();
    ZeroEnemyPartyMons();

    /* 6-slot hand party: slot 1 Egg, slot 2 fainted -> 4 alive non-egg mons at original slots {0, 3, 4, 5} */
    CreateAliveMon(&gParties[B_TRAINER_PLAYER][0], SPECIES_TREECKO, 20);
    CreateAliveMon(&gParties[B_TRAINER_PLAYER][1], SPECIES_PICHU, 5);
    SetMonData(&gParties[B_TRAINER_PLAYER][1], MON_DATA_IS_EGG, &isEgg);
    CreateAliveMon(&gParties[B_TRAINER_PLAYER][2], SPECIES_TORCHIC, 20);
    SetMonData(&gParties[B_TRAINER_PLAYER][2], MON_DATA_HP, &zeroHp);
    CreateAliveMon(&gParties[B_TRAINER_PLAYER][3], SPECIES_MUDKIP, 20);
    CreateAliveMon(&gParties[B_TRAINER_PLAYER][4], SPECIES_WAILMER, 20);
    CreateAliveMon(&gParties[B_TRAINER_PLAYER][5], SPECIES_TROPIUS, 20);
    gPartiesCount[B_TRAINER_PLAYER] = 6;
    beforeExp = GetMonData(&gParties[B_TRAINER_PLAYER][5], MON_DATA_EXP);

    /* Two-opponent trainer battle collects both Opponent A and Opponent B */
    TRAINER_BATTLE_PARAM.opponentA = TRAINER_CALVIN_1;
    TRAINER_BATTLE_PARAM.opponentB = TRAINER_RICK;
    gBattleTypeFlags = BATTLE_TYPE_TRAINER | BATTLE_TYPE_TWO_OPPONENTS;
    CreateAliveMon(&gParties[B_TRAINER_OPPONENT_A][0], SPECIES_POOCHYENA, 18);
    CreateAliveMon(&gParties[B_TRAINER_OPPONENT_A][1], SPECIES_ZIGZAGOON, 18);
    CreateAliveMon(&gParties[B_TRAINER_OPPONENT_B][0], SPECIES_WURMPLE, 18);
    CreateAliveMon(&gParties[B_TRAINER_OPPONENT_B][1], SPECIES_SILCOON, 18);

    EXPECT_EQ(CustomTeamPreview_PrepareLiveBattleSession(FALSE, TRUE, FALSE), TRUE);
    st = CustomTeamPreview_GetState();
    EXPECT_EQ(st->playerCount, 4);
    EXPECT_EQ(st->opponentCount, 4);
    EXPECT_EQ(st->pickCount, 3);
    EXPECT_EQ(st->allowCancel, FALSE);

    /* Pressing B with 0 picks must NOT cancel a mandatory trainer battle */
    EXPECT_EQ(CustomTeamPreview_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(st->active, TRUE);
    EXPECT_EQ(st->cancelled, FALSE);

    /* Pick preview slots 3 (Tropius), 1 (Mudkip), 0 (Treecko) and confirm with START */
    EXPECT_EQ(CustomTeamPreview_StepInput(DPAD_UP, 0), TRUE);      /* wrap -> slot 3 (Tropius) */
    EXPECT_EQ(CustomTeamPreview_StepInput(A_BUTTON, 0), TRUE);     /* #1 Tropius */
    EXPECT_EQ(CustomTeamPreview_StepInput(DPAD_UP, 0), TRUE);      /* slot 2 (Wailmer) */
    EXPECT_EQ(CustomTeamPreview_StepInput(DPAD_UP, 0), TRUE);      /* slot 1 (Mudkip) */
    EXPECT_EQ(CustomTeamPreview_StepInput(A_BUTTON, 0), TRUE);     /* #2 Mudkip */
    EXPECT_EQ(CustomTeamPreview_StepInput(DPAD_UP, 0), TRUE);      /* slot 0 (Treecko) */
    EXPECT_EQ(CustomTeamPreview_StepInput(A_BUTTON, 0), TRUE);     /* #3 Treecko */
    EXPECT_EQ(CustomTeamPreview_StepInput(START_BUTTON, 0), FALSE);
    EXPECT_EQ(st->confirmed, TRUE);

    EXPECT_EQ(CustomTeamPreview_CommitConfirmedPartyForBattle(), TRUE);
    EXPECT_EQ(CustomTeamPreview_IsBattleSessionActive(), TRUE);
    EXPECT_EQ(gPartiesCount[B_TRAINER_PLAYER], 3);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_SPECIES), SPECIES_TROPIUS);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][1], MON_DATA_SPECIES), SPECIES_MUDKIP);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][2], MON_DATA_SPECIES), SPECIES_TREECKO);

    /* Simulate Tropius taking damage and gaining EXP in the live trainer battle */
    afterExp = beforeExp + 250;
    SetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_HP, &battleHp);
    SetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_EXP, &afterExp);

    CustomTeamPreview_RestorePartyAfterBattle();
    EXPECT_EQ(CustomTeamPreview_IsBattleSessionActive(), FALSE);
    EXPECT_EQ(gPartiesCount[B_TRAINER_PLAYER], 6);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_SPECIES), SPECIES_TREECKO);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][1], MON_DATA_IS_EGG), TRUE);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][2], MON_DATA_SPECIES), SPECIES_TORCHIC);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][2], MON_DATA_HP), 0);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][3], MON_DATA_SPECIES), SPECIES_MUDKIP);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][4], MON_DATA_SPECIES), SPECIES_WAILMER);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][5], MON_DATA_SPECIES), SPECIES_TROPIUS);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][5], MON_DATA_HP), battleHp);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][5], MON_DATA_EXP), afterExp);
}

TEST("CustomTeamPreview facility session restores original party verbatim after battle")
{
    const struct CustomTeamPreviewState *st;
    u16 origSlot3MaxHp;
    u16 zeroHp = 0;

    CustomSave_InitDefaults();
    InitTrainerBattleParameter();
    ZeroPlayerPartyMons();
    ZeroEnemyPartyMons();

    CreateAliveMon(&gParties[B_TRAINER_PLAYER][0], SPECIES_KORAIDON, 50);
    CreateAliveMon(&gParties[B_TRAINER_PLAYER][1], SPECIES_FLUTTER_MANE, 50);
    CreateAliveMon(&gParties[B_TRAINER_PLAYER][2], SPECIES_INCINEROAR, 50);
    CreateAliveMon(&gParties[B_TRAINER_PLAYER][3], SPECIES_AMOONGUSS, 50);
    gPartiesCount[B_TRAINER_PLAYER] = 4;
    origSlot3MaxHp = GetMonData(&gParties[B_TRAINER_PLAYER][3], MON_DATA_MAX_HP);

    gBattleTypeFlags = BATTLE_TYPE_TRAINER | BATTLE_TYPE_DOUBLE | BATTLE_TYPE_BATTLE_TOWER;
    CreateAliveMon(&gParties[B_TRAINER_OPPONENT_A][0], SPECIES_ARCEUS_FAIRY, 50);
    CreateAliveMon(&gParties[B_TRAINER_OPPONENT_A][1], SPECIES_URSHIFU_RAPID_STRIKE, 50);
    CreateAliveMon(&gParties[B_TRAINER_OPPONENT_A][2], SPECIES_MIRAIDON, 50);
    CreateAliveMon(&gParties[B_TRAINER_OPPONENT_A][3], SPECIES_CHIEN_PAO, 50);

    EXPECT_EQ(CustomTeamPreview_PrepareLiveBattleSession(TRUE, FALSE, FALSE), TRUE);
    st = CustomTeamPreview_GetState();
    EXPECT_EQ(st->pickCount, 4);

    /* Reverse order: pick 3, 2, 1, 0 */
    EXPECT_EQ(CustomTeamPreview_StepInput(DPAD_UP, 0), TRUE);
    EXPECT_EQ(CustomTeamPreview_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomTeamPreview_StepInput(DPAD_UP, 0), TRUE);
    EXPECT_EQ(CustomTeamPreview_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomTeamPreview_StepInput(DPAD_UP, 0), TRUE);
    EXPECT_EQ(CustomTeamPreview_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomTeamPreview_StepInput(DPAD_UP, 0), TRUE);
    EXPECT_EQ(CustomTeamPreview_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomTeamPreview_StepInput(START_BUTTON, 0), FALSE);

    EXPECT_EQ(CustomTeamPreview_CommitConfirmedPartyForBattle(), TRUE);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_SPECIES), SPECIES_AMOONGUSS);

    /* Simulate Amoonguss fainting during the facility match */
    SetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_HP, &zeroHp);

    CustomTeamPreview_RestorePartyAfterBattle();
    EXPECT_EQ(gPartiesCount[B_TRAINER_PLAYER], 4);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_SPECIES), SPECIES_KORAIDON);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][3], MON_DATA_SPECIES), SPECIES_AMOONGUSS);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][3], MON_DATA_HP), origSlot3MaxHp);
}

TEST("CustomTeamPreview packs effective nature bits for player entries only")
{
    struct Pokemon player[1];
    struct Pokemon opp[1];
    u8 order[1] = { 0 };
    u8 nature = NATURE_ADAMANT;
    u8 neutral = NATURE_HARDY;
    const struct CustomMgbaExtPacket *pkt;

    CreateAliveMon(&player[0], SPECIES_RILLABOOM, 50);
    SetMonData(&player[0], MON_DATA_HIDDEN_NATURE, &nature);
    CalculateMonStats(&player[0]);
    CreateOpponentMon(&opp[0], SPECIES_URSHIFU_RAPID_STRIKE, ITEM_CHOICE_BAND);
    SetMonData(&opp[0], MON_DATA_HIDDEN_NATURE, &nature);

    CustomMgbaExt_PublishTeamPreviewFromParties(player, 1, opp, 1, order, 0, 0, CUSTOM_MGBA_TAB_STATS, 4, NULL);
    pkt = CustomMgbaExt_GetLastPacket();

    // Adamant (mint-aware hidden nature): +Atk (UI 1) / -SpA (UI 3), policy bits untouched.
    EXPECT_EQ(CUSTOM_MGBA_PREVIEW_POLICY(pkt->playerParty[0].typeDisplayPolicy), TYPE_DISPLAY_PUBLIC);
    EXPECT_EQ(CUSTOM_MGBA_PREVIEW_NATURE_UP(pkt->playerParty[0].typeDisplayPolicy), 1);
    EXPECT_EQ(CUSTOM_MGBA_PREVIEW_NATURE_DOWN(pkt->playerParty[0].typeDisplayPolicy), 3);

    // Opponent entries never expose nature, even with the same nature set.
    EXPECT_EQ(pkt->opponentParty[0].typeDisplayPolicy, TYPE_DISPLAY_PUBLIC);

    // Neutral natures encode as zero in both fields.
    SetMonData(&player[0], MON_DATA_HIDDEN_NATURE, &neutral);
    CustomMgbaExt_PublishTeamPreviewFromParties(player, 1, opp, 1, order, 0, 0, CUSTOM_MGBA_TAB_STATS, 4, NULL);
    EXPECT_EQ(pkt->playerParty[0].typeDisplayPolicy, TYPE_DISPLAY_PUBLIC);

    CustomMgbaExt_HideOverlay();
}

TEST("CustomTeamPreview emits diagnostic events on START rejection and confirmation")
{
    struct Pokemon player[4];
    struct Pokemon opp[4];
    struct CustomBattleRules rules;
    const struct CustomMgbaDiagRecord *diag;
    static const enum Species sSpecies[4] = {
        SPECIES_KORAIDON, SPECIES_INCINEROAR, SPECIES_RILLABOOM, SPECIES_AMOONGUSS
    };
    static const enum Item sItems[4] = {
        ITEM_CLEAR_AMULET, ITEM_SITRUS_BERRY, ITEM_ASSAULT_VEST, ITEM_ROCKY_HELMET
    };
    u32 i;

    for (i = 0; i < 4; i++)
    {
        CreateMon(&player[i], sSpecies[i], 50, 31, OTID_STRUCT_PLAYER_ID);
        SetMonData(&player[i], MON_DATA_HELD_ITEM, &sItems[i]);
        CalculateMonStats(&player[i]);
        CreateOpponentMon(&opp[i], SPECIES_URSHIFU_RAPID_STRIKE, ITEM_CHOICE_SCARF);
    }

    /* Case 1: Strict Standard rules (0 Restricted) -> START before 4 picks emits 0xFF, then 4 picks emits RESTRICTED_LIMIT. */
    memset(&rules, 0, sizeof(rules));
    rules.minPartySize = 4;
    rules.maxPartySize = 4;
    rules.normalizeLevel = 50;
    rules.restrictedPolicy = CUSTOM_RESTRICTED_NONE;

    CustomMgbaExt_ClearLastDiagEvent();
    EXPECT_EQ(CustomTeamPreview_InitFromParties(player, 4, opp, 4, 4, &rules), TRUE);
    EXPECT_EQ(CustomTeamPreview_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomTeamPreview_StepInput(START_BUTTON, 0), TRUE);
    diag = CustomMgbaExt_GetLastDiagEvent();
    EXPECT_EQ(diag->eventId, CUSTOM_MGBA_DIAG_PREVIEW_START_REJECTED);
    EXPECT_EQ(diag->detail, 0xFFu);
    EXPECT_EQ(diag->arg1 & 0xFu, 1u);
    EXPECT_EQ((diag->arg1 >> 4) & 0xFu, 4u);

    for (i = 1; i < 4; i++)
    {
        EXPECT_EQ(CustomTeamPreview_StepInput(DPAD_DOWN, 0), TRUE);
        EXPECT_EQ(CustomTeamPreview_StepInput(A_BUTTON, 0), TRUE);
    }
    EXPECT_EQ(CustomTeamPreview_StepInput(START_BUTTON, 0), TRUE);
    diag = CustomMgbaExt_GetLastDiagEvent();
    EXPECT_EQ(diag->eventId, CUSTOM_MGBA_DIAG_PREVIEW_START_REJECTED);
    EXPECT_EQ(diag->detail, CUSTOM_RULE_ERR_RESTRICTED_LIMIT);
    EXPECT_EQ((diag->arg1 >> 8) & 0xFu, CUSTOM_RESTRICTED_NONE);

    /* Case 2: GS rules (Max 2 Restricted) -> START confirms and emits PREVIEW_CONFIRMED. */
    rules.restrictedPolicy = CUSTOM_RESTRICTED_MAX_2;
    CustomMgbaExt_ClearLastDiagEvent();
    EXPECT_EQ(CustomTeamPreview_InitFromParties(player, 4, opp, 4, 4, &rules), TRUE);
    for (i = 0; i < 4; i++)
    {
        if (i > 0)
            EXPECT_EQ(CustomTeamPreview_StepInput(DPAD_DOWN, 0), TRUE);
        EXPECT_EQ(CustomTeamPreview_StepInput(A_BUTTON, 0), TRUE);
    }
    EXPECT_EQ(CustomTeamPreview_StepInput(START_BUTTON, 0), FALSE);
    diag = CustomMgbaExt_GetLastDiagEvent();
    EXPECT_EQ(diag->eventId, CUSTOM_MGBA_DIAG_PREVIEW_CONFIRMED);
    EXPECT_EQ(diag->detail, 4u);
}

TEST("CustomTeamPreview tracks overworld trainer selection variety across first meeting, loss retry, and rematch")
{
    u8 ctx = 0xFFu;
    u32 seed1 = 0u;
    u32 seed2 = 0u;
    u16 trainerId = TRAINER_SAWYER_1;

    CustomTeamPreview_ResetTrainerVarietyHistory();
    ClearTrainerFlag(trainerId);

    // Unseen trainer resolves as FIRST_MEETING with a non-zero seed.
    CustomTeamPreview_ResolveTrainerSelectionVariety(trainerId, TRUE, &ctx, &seed1);
    EXPECT_EQ(ctx, CUSTOM_MGBA_AI_SELECT_CTX_FIRST_MEETING);
    EXPECT(seed1 != 0u);

    // After a defeat/forfeit, same trainer resolves as LOSS_RETRY and rotates seed.
    CustomTeamPreview_RecordTrainerBattleOutcome(trainerId, B_OUTCOME_LOST);
    CustomTeamPreview_ResolveTrainerSelectionVariety(trainerId, TRUE, &ctx, &seed2);
    EXPECT_EQ(ctx, CUSTOM_MGBA_AI_SELECT_CTX_LOSS_RETRY);
    EXPECT(seed2 != 0u);
    EXPECT(seed2 != seed1);

    // After a win, same trainer resolves as REMATCH_VARIETY.
    CustomTeamPreview_RecordTrainerBattleOutcome(trainerId, B_OUTCOME_WON);
    CustomTeamPreview_ResolveTrainerSelectionVariety(trainerId, TRUE, &ctx, &seed1);
    EXPECT_EQ(ctx, CUSTOM_MGBA_AI_SELECT_CTX_REMATCH_VARIETY);

    // Even after EWRAM history reset, vanilla HasTrainerBeenFought() marks defeated story trainers as REMATCH_VARIETY.
    CustomTeamPreview_ResetTrainerVarietyHistory();
    SetTrainerFlag(trainerId);
    CustomTeamPreview_ResolveTrainerSelectionVariety(trainerId, TRUE, &ctx, &seed1);
    EXPECT_EQ(ctx, CUSTOM_MGBA_AI_SELECT_CTX_REMATCH_VARIETY);

    ClearTrainerFlag(trainerId);
    CustomTeamPreview_ResetTrainerVarietyHistory();
}

TEST("CustomTeamPreview 2-minute timer pauses cleanly and auto-fills remaining picks on expiry")
{
    struct Pokemon player[6];
    struct Pokemon opp[6];
    struct CustomBattleRules rules;
    const struct CustomTeamPreviewState *st;
    u16 tenths = 0;
    u8 flags = 0;

    memset(&rules, 0, sizeof(rules));
    rules.allowDuplicateHeldItems = TRUE;
    rules.allowDuplicateSpecies = TRUE;
    rules.minPartySize = 4;
    rules.maxPartySize = 4;

    CreateAliveMon(&player[0], SPECIES_CHARIZARD, 50);
    CreateAliveMon(&player[1], SPECIES_BLASTOISE, 50);
    CreateAliveMon(&player[2], SPECIES_VENUSAUR, 50);
    CreateAliveMon(&player[3], SPECIES_PIKACHU, 50);
    CreateAliveMon(&player[4], SPECIES_SNORLAX, 50);
    CreateAliveMon(&player[5], SPECIES_LAPRAS, 50);
    CreateOpponentMon(&opp[0], SPECIES_GARCHOMP, ITEM_NONE);
    CreateOpponentMon(&opp[1], SPECIES_TYRANITAR, ITEM_NONE);
    CreateOpponentMon(&opp[2], SPECIES_METAGROSS, ITEM_NONE);
    CreateOpponentMon(&opp[3], SPECIES_SALAMENCE, ITEM_NONE);

    EXPECT(CustomTeamPreview_InitFromParties(player, 6, opp, 4, 4, &rules));
    CustomTeamPreview_SetTimerConfigForTest(TRUE, TRUE, 3);
    /* Pick slot 2 manually first so auto-fill preserves existing order and fills 0, 1, 3. */
    EXPECT(CustomTeamPreview_TogglePick(2));

    /* Pause with [ZL]: clock freezes and blocks normal cursor movement. */
    EXPECT(CustomTeamPreview_StepInput(0, CUSTOM_MGBA_VKEY_ZL));
    st = CustomTeamPreview_GetState();
    EXPECT_EQ(st->timerPaused, TRUE);
    EXPECT_EQ(st->timerFrames, 3u);
    CustomTeamPreview_GetTimerHudSnapshot(&tenths, &flags);
    EXPECT((flags & CUSTOM_MGBA_PREVIEW_TIMER_PAUSED) != 0u);
    EXPECT(CustomTeamPreview_StepInput(DPAD_DOWN, 0));
    EXPECT_EQ(st->focusSlot, 0u);
    EXPECT_EQ(st->timerFrames, 3u);

    /* Resume with [START], then tick down 3 frames to auto-confirm. */
    EXPECT(CustomTeamPreview_StepInput(START_BUTTON, 0));
    EXPECT_EQ(st->timerPaused, FALSE);
    EXPECT(CustomTeamPreview_StepInput(0, 0));
    EXPECT(CustomTeamPreview_StepInput(0, 0));
    EXPECT(!CustomTeamPreview_StepInput(0, 0));
    EXPECT_EQ(st->confirmed, TRUE);
    EXPECT_EQ(st->builtEntryCount, 4u);
    EXPECT_EQ(st->selectedSlots[0], 2u);
    EXPECT_EQ(st->selectedSlots[1], 0u);
    EXPECT_EQ(st->selectedSlots[2], 1u);
    EXPECT_EQ(st->selectedSlots[3], 3u);
    EXPECT_EQ(st->lastSePlayed, SE_SUCCESS);
}

TEST("CustomTeamPreview triggers distinct SE for pick, unpick, undo, reject, cancel, and confirm")
{
    struct Pokemon player[6];
    struct Pokemon opp[6];
    struct CustomBattleRules rules;
    const struct CustomTeamPreviewState *st;

    memset(&rules, 0, sizeof(rules));
    rules.allowDuplicateHeldItems = TRUE;
    rules.allowDuplicateSpecies = TRUE;
    rules.minPartySize = 3;
    rules.maxPartySize = 3;

    CreateAliveMon(&player[0], SPECIES_CHARIZARD, 50);
    CreateAliveMon(&player[1], SPECIES_BLASTOISE, 50);
    CreateAliveMon(&player[2], SPECIES_VENUSAUR, 50);
    CreateAliveMon(&player[3], SPECIES_PIKACHU, 50);
    CreateOpponentMon(&opp[0], SPECIES_GARCHOMP, ITEM_NONE);
    CreateOpponentMon(&opp[1], SPECIES_TYRANITAR, ITEM_NONE);
    CreateOpponentMon(&opp[2], SPECIES_METAGROSS, ITEM_NONE);

    // Cancellable preview (InitFromParties defaults allowCancel = TRUE): [B] at 0 picks closes with SE_PC_OFF.
    EXPECT(CustomTeamPreview_InitFromParties(player, 4, opp, 3, 3, &rules));
    st = CustomTeamPreview_GetState();
    EXPECT(!CustomTeamPreview_StepInput(B_BUTTON, 0));
    EXPECT_EQ(st->cancelled, TRUE);
    EXPECT_EQ(st->lastSePlayed, SE_PC_OFF);

    // Pick #1, #2, #3 emit SE_SELECT; unpick via [A] and undo via [B] emit SE_PC_OFF; full [A] emits SE_BOO.
    EXPECT(CustomTeamPreview_InitFromParties(player, 4, opp, 3, 3, &rules));
    st = CustomTeamPreview_GetState();
    EXPECT(CustomTeamPreview_StepInput(A_BUTTON, 0));
    EXPECT_EQ(st->selectedCount, 1u);
    EXPECT_EQ(st->lastSePlayed, SE_SELECT);

    // START with incomplete party emits SE_FAILURE.
    EXPECT(CustomTeamPreview_StepInput(START_BUTTON, 0));
    EXPECT_EQ(st->lastSePlayed, SE_FAILURE);

    EXPECT(CustomTeamPreview_StepInput(DPAD_DOWN, 0));
    EXPECT(CustomTeamPreview_StepInput(A_BUTTON, 0));
    EXPECT_EQ(st->selectedCount, 2u);
    EXPECT_EQ(st->lastSePlayed, SE_SELECT);

    // Unpicking an already-chosen slot via [A] emits SE_PC_OFF.
    EXPECT(CustomTeamPreview_StepInput(A_BUTTON, 0));
    EXPECT_EQ(st->selectedCount, 1u);
    EXPECT_EQ(st->lastSePlayed, SE_PC_OFF);

    // Re-pick slot 1 (#2) and slot 2 (#3).
    EXPECT(CustomTeamPreview_StepInput(A_BUTTON, 0));
    EXPECT_EQ(st->lastSePlayed, SE_SELECT);
    EXPECT(CustomTeamPreview_StepInput(DPAD_DOWN, 0));
    EXPECT(CustomTeamPreview_StepInput(A_BUTTON, 0));
    EXPECT_EQ(st->selectedCount, 3u);
    EXPECT_EQ(st->lastSePlayed, SE_SELECT);

    // Picking a 4th slot while already at pickCount emits SE_BOO.
    EXPECT(CustomTeamPreview_StepInput(DPAD_DOWN, 0));
    EXPECT(CustomTeamPreview_StepInput(A_BUTTON, 0));
    EXPECT_EQ(st->selectedCount, 3u);
    EXPECT_EQ(st->lastSePlayed, SE_BOO);

    // [B] pops the last pick with SE_PC_OFF.
    EXPECT(CustomTeamPreview_StepInput(B_BUTTON, 0));
    EXPECT_EQ(st->selectedCount, 2u);
    EXPECT_EQ(st->lastSePlayed, SE_PC_OFF);

    // Re-pick slot 3 (#3) and confirm with [START] -> SE_SUCCESS.
    EXPECT(CustomTeamPreview_StepInput(A_BUTTON, 0));
    EXPECT_EQ(st->lastSePlayed, SE_SELECT);
    EXPECT(!CustomTeamPreview_StepInput(START_BUTTON, 0));
    EXPECT_EQ(st->confirmed, TRUE);
    EXPECT_EQ(st->lastSePlayed, SE_SUCCESS);

    // Mandatory battle (allowCancel = FALSE): [B] at 0 picks emits SE_BOO and stays active.
    CustomSave_InitDefaults();
    InitTrainerBattleParameter();
    ZeroPlayerPartyMons();
    ZeroEnemyPartyMons();
    gBattleTypeFlags = BATTLE_TYPE_TRAINER;
    TRAINER_BATTLE_PARAM.opponentA = TRAINER_CALVIN_1;
    CreateAliveMon(&gParties[B_TRAINER_PLAYER][0], SPECIES_CHARIZARD, 50);
    CreateAliveMon(&gParties[B_TRAINER_PLAYER][1], SPECIES_BLASTOISE, 50);
    CreateAliveMon(&gParties[B_TRAINER_PLAYER][2], SPECIES_VENUSAUR, 50);
    gPartiesCount[B_TRAINER_PLAYER] = 3;
    CreateAliveMon(&gParties[B_TRAINER_OPPONENT_A][0], SPECIES_GARCHOMP, 50);
    EXPECT_EQ(CustomTeamPreview_PrepareLiveBattleSession(FALSE, TRUE, FALSE), TRUE);
    st = CustomTeamPreview_GetState();
    EXPECT_EQ(st->allowCancel, FALSE);
    EXPECT(CustomTeamPreview_StepInput(B_BUTTON, 0));
    EXPECT_EQ(st->active, TRUE);
    EXPECT_EQ(st->cancelled, FALSE);
    EXPECT_EQ(st->lastSePlayed, SE_BOO);
}

TEST("CustomTeamPreview publishes HPT1 Colosseum round metadata for regular, retry, leader, and special battles")
{
    struct Pokemon player[6];
    struct Pokemon opp[6];
    u8 oppCount = 0;
    const struct CustomMgbaExtPacket *pkt;
    u32 r;

    CustomSave_InitDefaults();
    CustomColosseum_AbortRun();
    ZeroPlayerPartyMons();

    CreateAliveMon(&player[0], SPECIES_CHARIZARD, 50);
    CreateAliveMon(&player[1], SPECIES_BLASTOISE, 50);
    CreateAliveMon(&player[2], SPECIES_VENUSAUR, 50);
    CreateAliveMon(&player[3], SPECIES_PIKACHU, 50);
    for (r = 0; r < 4; r++)
        gParties[B_TRAINER_PLAYER][r] = player[r];
    gPartiesCount[B_TRAINER_PLAYER] = 4;
    CreateOpponentMon(&opp[0], SPECIES_GARCHOMP, ITEM_NONE);
    CreateOpponentMon(&opp[1], SPECIES_TYRANITAR, ITEM_NONE);
    CreateOpponentMon(&opp[2], SPECIES_METAGROSS, ITEM_NONE);

    // Non-Colosseum preview leaves round metadata cleared.
    EXPECT(CustomTeamPreview_InitFromParties(player, 4, opp, 3, 3, NULL));
    CustomTeamPreview_Publish();
    pkt = CustomMgbaExt_GetLastPacket();
    EXPECT_EQ(pkt->roundFlags, 0u);
    EXPECT_EQ(pkt->roundNumber, 0u);
    EXPECT_EQ(pkt->roundTotal, 0u);

    // Opening Exhibition sets ROUND_SPECIAL without showing "Battle X/7".
    EXPECT_EQ(CustomColosseum_StartOpeningExhibition(), CUSTOM_COLOSSEUM_OK);
    EXPECT(CustomColosseum_PrepareCurrentBattle(opp, &oppCount) != NULL);
    EXPECT(CustomTeamPreview_InitFromParties(player, 4, opp, oppCount, 3, NULL));
    CustomTeamPreview_Publish();
    pkt = CustomMgbaExt_GetLastPacket();
    EXPECT_EQ(pkt->roundFlags, CUSTOM_MGBA_PREVIEW_ROUND_SPECIAL);
    EXPECT_EQ(pkt->roundNumber, 0u);
    EXPECT_EQ(pkt->roundTotal, 0u);
    CustomColosseum_AbortRun();

    // Standard 7-battle run: Battle 1/7 -> Retry Battle 1/7 -> advance to Battle 7/7 Leader.
    EXPECT_EQ(CustomColosseum_StartRun(
        CUSTOM_COLOSSEUM_GATE,
        CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD,
        CUSTOM_COLOSSEUM_ENTRY_RENTAL,
        0,
        NULL), CUSTOM_COLOSSEUM_OK);
    EXPECT(CustomColosseum_PrepareCurrentBattle(opp, &oppCount) != NULL);
    EXPECT(CustomTeamPreview_InitFromParties(player, 4, opp, oppCount, 3, NULL));
    CustomTeamPreview_Publish();
    pkt = CustomMgbaExt_GetLastPacket();
    EXPECT_EQ(pkt->roundFlags, CUSTOM_MGBA_PREVIEW_ROUND_ACTIVE);
    EXPECT_EQ(pkt->roundNumber, 1u);
    EXPECT_EQ(pkt->roundTotal, CUSTOM_COLOSSEUM_BATTLES_PER_CUP);

    // Mid-run 1-battle retry sets ROUND_RETRY on the replayed round.
    EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_LOST), CUSTOM_COLOSSEUM_OK);
    EXPECT(CustomColosseum_IsMidRunRetryPending());
    EXPECT_EQ(CustomColosseum_AcceptMidRunRetry(), CUSTOM_COLOSSEUM_OK);
    EXPECT(CustomColosseum_PrepareCurrentBattle(opp, &oppCount) != NULL);
    CustomTeamPreview_Publish();
    pkt = CustomMgbaExt_GetLastPacket();
    EXPECT_EQ(pkt->roundFlags, (u8)(CUSTOM_MGBA_PREVIEW_ROUND_ACTIVE | CUSTOM_MGBA_PREVIEW_ROUND_RETRY));
    EXPECT_EQ(pkt->roundNumber, 1u);
    EXPECT_EQ(pkt->roundTotal, CUSTOM_COLOSSEUM_BATTLES_PER_CUP);

    // Win Battles 1..6 to reach Battle 7/7 Leader.
    for (r = 0; r < CUSTOM_COLOSSEUM_LEADER_BATTLE_INDEX; r++)
    {
        EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
        EXPECT(CustomColosseum_PrepareCurrentBattle(opp, &oppCount) != NULL);
    }
    CustomTeamPreview_Publish();
    pkt = CustomMgbaExt_GetLastPacket();
    EXPECT_EQ(pkt->roundFlags, (u8)(CUSTOM_MGBA_PREVIEW_ROUND_ACTIVE | CUSTOM_MGBA_PREVIEW_ROUND_LEADER));
    EXPECT_EQ(pkt->roundNumber, 7u);
    EXPECT_EQ(pkt->roundTotal, CUSTOM_COLOSSEUM_BATTLES_PER_CUP);

    CustomColosseum_AbortRun();
}

TEST("CustomTeamPreview HPT1 Open Team Sheet discloses item, ability, 4 moves, Tera, Mint nature, Arceus Plate type, and zeroes stats[6]")
{
    struct Pokemon player[6];
    struct Pokemon opp[6];
    const struct CustomMgbaExtPacket *pkt;
    u16 move0 = MOVE_JUDGMENT;
    u16 move1 = MOVE_PROTECT;
    u16 move2 = MOVE_RECOVER;
    u16 move3 = MOVE_FLAMETHROWER;
    u8 mintModest = NATURE_MODEST;
    u8 teraFire = TYPE_FIRE;
    u8 i;

    CustomSave_InitDefaults();
    CustomColosseum_AbortRun();
    ZeroPlayerPartyMons();

    for (i = 0; i < 4; i++)
    {
        CreateAliveMon(&player[i], SPECIES_CHARIZARD + i * 3u, 50);
        gParties[B_TRAINER_PLAYER][i] = player[i];
    }
    gPartiesCount[B_TRAINER_PLAYER] = 4;

    /* Opponent slot 0: Arceus holding Flame Plate + Modest mint + Fire Tera + 4 known moves;
     * Opponent slot 1: Silvally holding Water Memory. */
    memset(opp, 0, sizeof(opp));
    CreateOpponentMon(&opp[0], SPECIES_ARCEUS_NORMAL, ITEM_FLAME_PLATE);
    SetMonData(&opp[0], MON_DATA_MOVE1, &move0);
    SetMonData(&opp[0], MON_DATA_MOVE2, &move1);
    SetMonData(&opp[0], MON_DATA_MOVE3, &move2);
    SetMonData(&opp[0], MON_DATA_MOVE4, &move3);
    SetMonData(&opp[0], MON_DATA_HIDDEN_NATURE, &mintModest);
    SetMonData(&opp[0], MON_DATA_TERA_TYPE, &teraFire);
    CalculateMonStats(&opp[0]);
    CreateOpponentMon(&opp[1], SPECIES_SILVALLY_NORMAL, ITEM_WATER_MEMORY);
    CreateOpponentMon(&opp[2], SPECIES_GARCHOMP, ITEM_CHOICE_SCARF);

    /* 1. CLOSED sheet: opponent item, ability, moves, Tera, nature, stats, and Arceus/Silvally types stay hidden. */
    EXPECT_EQ(CustomColosseum_StartRunWithRules(
        CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_SINGLES, CUSTOM_COLOSSEUM_RANK_STANDARD,
        CUSTOM_COLOSSEUM_ENTRY_RENTAL, 0, 4u,
        CUSTOM_COLOSSEUM_SHEET_CLOSED, CUSTOM_COLOSSEUM_MATCH_BO1, NULL), CUSTOM_COLOSSEUM_OK);
    EXPECT(CustomTeamPreview_InitFromParties(player, 4, opp, 3, 3, NULL));
    CustomTeamPreview_Publish();
    pkt = CustomMgbaExt_GetLastPacket();
    EXPECT_EQ(pkt->roundFlags & CUSTOM_MGBA_PREVIEW_ROUND_OPEN_SHEET, 0u);
    EXPECT_EQ(pkt->opponentParty[0].item, ITEM_NONE);
    EXPECT_EQ(pkt->opponentParty[0].ability, ABILITY_NONE);
    EXPECT_EQ(pkt->opponentParty[0].moves[0], MOVE_NONE);
    EXPECT_EQ(pkt->opponentParty[0].teraType, TYPE_NONE);
    EXPECT_EQ(CUSTOM_MGBA_PREVIEW_POLICY(pkt->opponentParty[0].typeDisplayPolicy), TYPE_DISPLAY_HIDDEN);
    EXPECT_EQ(CUSTOM_MGBA_PREVIEW_NATURE_UP(pkt->opponentParty[0].typeDisplayPolicy), 0u);
    EXPECT_EQ(CUSTOM_MGBA_PREVIEW_POLICY(pkt->opponentParty[1].typeDisplayPolicy), TYPE_DISPLAY_BASE_ONLY);
    for (i = 0; i < 6; i++)
        EXPECT_EQ(pkt->opponentParty[0].stats[i], 0u);
    CustomColosseum_AbortRun();

    /* 2. OPEN + FULL_BO3 sheet: discloses item, ability, 4 moves, Tera, Mint nature (+SpA=3, -Atk=1),
     * real Arceus Plate (FIRE) & Silvally Memory (WATER) types, BO3 flags/score, while keeping stats[6] strictly 0! */
    EXPECT_EQ(CustomColosseum_StartRunWithRules(
        CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_SINGLES, CUSTOM_COLOSSEUM_RANK_STANDARD,
        CUSTOM_COLOSSEUM_ENTRY_RENTAL, 0, 4u,
        CUSTOM_COLOSSEUM_SHEET_OPEN, CUSTOM_COLOSSEUM_MATCH_FULL_BO3, NULL), CUSTOM_COLOSSEUM_OK);
    EXPECT(CustomTeamPreview_InitFromParties(player, 4, opp, 3, 3, NULL));
    CustomTeamPreview_Publish();
    pkt = CustomMgbaExt_GetLastPacket();
    EXPECT_NE(pkt->roundFlags & CUSTOM_MGBA_PREVIEW_ROUND_OPEN_SHEET, 0u);
    EXPECT_NE(pkt->roundFlags & CUSTOM_MGBA_PREVIEW_ROUND_BO3, 0u);
    EXPECT_EQ(pkt->roundTotal, CUSTOM_COLOSSEUM_BO3_FULL_BATTLES);
    EXPECT_EQ(pkt->opponentParty[0].item, ITEM_FLAME_PLATE);
    EXPECT_EQ(pkt->opponentParty[0].ability, ABILITY_MULTITYPE);
    EXPECT_EQ(pkt->opponentParty[0].moves[0], MOVE_JUDGMENT);
    EXPECT_EQ(pkt->opponentParty[0].moves[1], MOVE_PROTECT);
    EXPECT_EQ(pkt->opponentParty[0].teraType, TYPE_FIRE);
    EXPECT_EQ(CUSTOM_MGBA_PREVIEW_POLICY(pkt->opponentParty[0].typeDisplayPolicy), TYPE_DISPLAY_PUBLIC);
    EXPECT_EQ(pkt->opponentParty[0].type1, TYPE_FIRE);
    EXPECT_EQ(pkt->opponentParty[0].type2, TYPE_FIRE);
    EXPECT_EQ(CUSTOM_MGBA_PREVIEW_NATURE_UP(pkt->opponentParty[0].typeDisplayPolicy), 3u);   /* UI SpA */
    EXPECT_EQ(CUSTOM_MGBA_PREVIEW_NATURE_DOWN(pkt->opponentParty[0].typeDisplayPolicy), 1u); /* UI Atk */
    EXPECT_EQ(CUSTOM_MGBA_PREVIEW_POLICY(pkt->opponentParty[1].typeDisplayPolicy), TYPE_DISPLAY_PUBLIC);
    EXPECT_EQ(pkt->opponentParty[1].type1, TYPE_WATER);
    EXPECT_EQ(pkt->opponentParty[1].type2, TYPE_WATER);
    EXPECT_EQ(pkt->opponentParty[1].item, ITEM_WATER_MEMORY);
    for (i = 0; i < 6; i++)
        EXPECT_EQ(pkt->opponentParty[0].stats[i], 0u);

    CustomColosseum_AbortRun();
}

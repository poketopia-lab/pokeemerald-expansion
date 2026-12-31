#include "global.h"
#include "event_data.h"
#include "main.h"
#include "pokemon.h"
#include "pokemon_storage_system.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/pokemon.h"
#include "constants/species.h"
#include "custom/battle_teams.h"
#include "custom/economy.h"
#include "custom/editor_session.h"
#include "custom/item_ui.h"
#include "custom/mgba_ext.h"
#include "custom/move_editor.h"
#include "custom/move_editor_ui.h"
#include "custom/owned_items.h"
#include "custom/pokedex_ui.h"
#include "custom/save_data.h"
#include "custom/state_editor.h"
#include "custom/state_editor_ui.h"
#include "custom/team_editor.h"
#if CUSTOM_BALANCE
#include "custom/balance.h"
#endif
#include "test/test.h"

#if CUSTOM_MGBA_EXT && CUSTOM_MOVE_EDITOR

static void PutMovePartyMon(u8 slot, enum Species species, u8 level, u8 abilityNum, u8 nature, enum Item item, const enum Move moves[4])
{
    struct Pokemon *mon = &gParties[B_TRAINER_PLAYER][slot];
    u32 i;

    CreateMonWithIVs(mon, species, level, 0x34567890u + slot, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
    SetMonData(mon, MON_DATA_ABILITY_NUM, &abilityNum);
    SetMonData(mon, MON_DATA_HIDDEN_NATURE, &nature);
    SetMonData(mon, MON_DATA_HELD_ITEM, &item);
    for (i = 0; i < MAX_MON_MOVES; i++)
        SetMonMoveSlot(mon, moves[i], i);
    CalculateMonStats(mon);
}

static void PutMoveBoxMon(u8 boxId, u8 pos, enum Species species, u8 level, u8 abilityNum, u8 nature, enum Item item, const enum Move moves[4])
{
    struct Pokemon mon;
    u32 i;

    CreateMonWithIVs(&mon, species, level, 0x45678901u + pos, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
    SetMonData(&mon, MON_DATA_ABILITY_NUM, &abilityNum);
    SetMonData(&mon, MON_DATA_HIDDEN_NATURE, &nature);
    SetMonData(&mon, MON_DATA_HELD_ITEM, &item);
    for (i = 0; i < MAX_MON_MOVES; i++)
        SetMonMoveSlot(&mon, moves[i], i);
    CalculateMonStats(&mon);
    gPokemonStoragePtr->boxes[boxId][pos] = mon.box;
}

static void ResetMoveUiTestState(void)
{
    static const enum Move sIncinMoves[4] = { MOVE_FAKE_OUT, MOVE_FLARE_BLITZ, MOVE_PARTING_SHOT, MOVE_PROTECT };
    static const enum Move sSmeargleMoves[4] = { MOVE_SKETCH, MOVE_NONE, MOVE_NONE, MOVE_NONE };
    static const enum Move sKoraidonMoves[4] = { MOVE_COLLISION_COURSE, MOVE_FLARE_BLITZ, MOVE_CLOSE_COMBAT, MOVE_PROTECT };

    if (CustomPokedexUi_IsOpen())
        CustomPokedexUi_CloseImmediate();
    ZeroPlayerPartyMons();
    CustomSave_InitDefaults();
    ResetPokemonStorageSystem();
    PutMovePartyMon(0, SPECIES_INCINEROAR, 50, 2, NATURE_CAREFUL, ITEM_SITRUS_BERRY, sIncinMoves);
    PutMovePartyMon(1, SPECIES_SMEARGLE, 50, 2, NATURE_JOLLY, ITEM_FOCUS_SASH, sSmeargleMoves);
    PutMovePartyMon(2, SPECIES_KORAIDON, 50, 0, NATURE_JOLLY, ITEM_CLEAR_AMULET, sKoraidonMoves);
    CalculatePlayerPartyCount();
}

TEST("CustomMoveEditorUi HPT4 packet ABI is 464 bytes and serializes live move metadata")
{
    struct CustomMgbaMoveEditorPacket pkt;

    ResetMoveUiTestState();
    EXPECT_EQ(sizeof(struct CustomMgbaMoveSlotView), 12);
    EXPECT_EQ(sizeof(struct CustomMgbaMoveCandidateView), 12);
    EXPECT_EQ(sizeof(struct CustomMgbaMoveEditorPacket), 464);

    /* Reject empty slot, accept valid party slot 0 (Incineroar) */
    EXPECT_EQ(CustomMoveEditorUi_InitForParty(5), FALSE);
    EXPECT_EQ(CustomMoveEditorUi_InitForParty(0), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);

    EXPECT_EQ(pkt.magic, CUSTOM_MGBA_EXT_MOVE_PKT_MAGIC);
    EXPECT_EQ(pkt.version, CUSTOM_MGBA_EXT_ABI_VERSION);
    EXPECT_EQ(pkt.screenId, CUSTOM_MGBA_CMD_MOVE_EDITOR_V1);
    EXPECT_EQ(pkt.species, SPECIES_INCINEROAR);
    EXPECT_EQ(pkt.level, 50);
    EXPECT_EQ(pkt.pane, CUSTOM_MGBA_MOVE_PANE_SLOTS);
    EXPECT_EQ(pkt.slotCursor, 0);
    EXPECT_EQ(pkt.swapSourceSlot, CUSTOM_MOVE_SWAP_NONE);
    EXPECT_EQ(pkt.activeFilter, CUSTOM_MOVE_FILTER_ALL);
    EXPECT_EQ(pkt.moveCount, 4);
    EXPECT_EQ(pkt.sourceKind, CUSTOM_MGBA_STATUS_SOURCE_PARTY);
    EXPECT_EQ(pkt.sourceSlot, 0);
    EXPECT_EQ(pkt.targetOrdinal, 1);
    EXPECT_EQ(pkt.targetTotal, 3);
    EXPECT_GT(pkt.candidateTotal, 80);
    EXPECT_EQ(pkt.hasForgetEntry, 1);
    EXPECT_EQ(pkt.candidateTotal, pkt.allCandidateTotal + 1);
    EXPECT_EQ(pkt.visibleCandidates[0].move, MOVE_NONE);
    EXPECT_EQ(pkt.candidateVisibleCount, CUSTOM_MGBA_MOVE_VISIBLE);

    /* Verify slot 0 (Fake Out) metadata matches gMovesInfo */
    EXPECT_EQ(pkt.slots[0].move, MOVE_FAKE_OUT);
    EXPECT_EQ(pkt.slots[0].type, TYPE_NORMAL);
    EXPECT_EQ(pkt.slots[0].category, DAMAGE_CATEGORY_PHYSICAL);
    EXPECT_EQ(pkt.slots[0].power, 40);
    EXPECT_EQ(pkt.slots[0].accuracy, 100);
    EXPECT_EQ(pkt.slots[0].ppBonus, 0);
    EXPECT_EQ(pkt.slots[0].priority, 3);

    /* Verify slot 1 (Flare Blitz) and real stats context */
    EXPECT_EQ(pkt.slots[1].move, MOVE_FLARE_BLITZ);
    EXPECT_EQ(pkt.slots[1].type, TYPE_FIRE);
    EXPECT_EQ(pkt.slots[1].power, 120);
    EXPECT_EQ(pkt.stats[1], GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_ATK));
    EXPECT_EQ(pkt.stats[3], GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_SPATK));
}

TEST("CustomMoveEditorUi Slots pane supports PP Max, swap, forget, and last-move guard")
{
    struct CustomMgbaMoveEditorPacket pkt;
    struct Pokemon *incin;
    struct Pokemon *smeargle;

    ResetMoveUiTestState();
#if CUSTOM_BALANCE
    CustomBalance_SetChampionsModeEnabled(FALSE);
#endif
    incin = &gParties[B_TRAINER_PLAYER][0];
    smeargle = &gParties[B_TRAINER_PLAYER][1];
    EXPECT_EQ(CustomMoveEditorUi_InitForParty(0), TRUE);

    /* DPAD_LEFT toggles slot 0 PP Max (0 -> 3 -> 0) in working draft (Incineroar HIGH 1.5x: 2 BP/slot) */
    CustomEconomy_AddBp(50);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_LEFT, 0), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.slots[0].ppBonus, 3);
    EXPECT_EQ(pkt.slots[0].pp, pkt.slots[0].maxPp);
    EXPECT_EQ(pkt.pendingBpCost, 2);
    EXPECT_EQ(pkt.statusCode, CUSTOM_MOVE_EDIT_OK);
    EXPECT_NE(pkt.statusUtf8[0], 0);
    EXPECT_EQ(CustomMoveEditor_GetSlotPpBonus(incin, 0), 0); /* Backing mon untouched until commit */

    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_LEFT, 0), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.slots[0].ppBonus, 0);
    EXPECT_EQ(pkt.pendingBpCost, 0);

    /* DPAD_LEFT on each of the 4 move slots maximizes all 4 (8 BP; SELECT switches to HPTM under Option 3) */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_LEFT, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_DOWN, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_LEFT, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_DOWN, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_LEFT, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_DOWN, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_LEFT, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_DOWN, 0), TRUE); /* wrap back to slot 0 */
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.slots[0].ppBonus, 3);
    EXPECT_EQ(pkt.slots[1].ppBonus, 3);
    EXPECT_EQ(pkt.slots[2].ppBonus, 3);
    EXPECT_EQ(pkt.slots[3].ppBonus, 3);
    EXPECT_EQ(pkt.pendingBpCost, 8);

    /* [Y] grabs slot 0, DOWN moves to slot 1, A swaps Fake Out <-> Flare Blitz (0 extra BP) */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.swapSourceSlot, 0);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_DOWN, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(A_BUTTON, 0), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.slots[0].move, MOVE_FLARE_BLITZ);
    EXPECT_EQ(pkt.slots[1].move, MOVE_FAKE_OUT);
    EXPECT_EQ(pkt.pendingBpCost, 8);

    /* [Y] then B cancels swap without exiting HPT4 */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(B_BUTTON, 0), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.swapSourceSlot, CUSTOM_MOVE_SWAP_NONE);

    /* Candidate row 0 forgets slot 1 (Fake Out) safely and left-compacts slots 2/3 */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(A_BUTTON, 0), TRUE);  /* enter Candidates (cursor defaults to row 1) */
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.pane, CUSTOM_MGBA_MOVE_PANE_CANDIDATES);
    EXPECT_EQ(pkt.hasForgetEntry, 1);
    EXPECT_EQ(pkt.candidateCursor, 1); /* Anti-misclick: lands on first learnable move, row 0 Forget visible above */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_UP, 0), TRUE);   /* Deliberately move to row 0 (Forget) */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(A_BUTTON, 0), TRUE);  /* Confirm Forget */
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.pane, CUSTOM_MGBA_MOVE_PANE_SLOTS);
    EXPECT_EQ(pkt.moveCount, 3);
    EXPECT_EQ(pkt.slots[0].move, MOVE_FLARE_BLITZ);
    EXPECT_EQ(pkt.slots[1].move, MOVE_PARTING_SHOT);
    EXPECT_EQ(pkt.slots[2].move, MOVE_PROTECT);
    EXPECT_EQ(pkt.slots[3].move, MOVE_NONE);

    /* Commit Incineroar's draft via B -> A (3 surviving PP-maxed moves = 6 BP) */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(B_BUTTON, 0), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.billingDialog, 1);
    EXPECT_EQ(pkt.pendingBpCost, 6);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(A_BUTTON, 0), FALSE);
    EXPECT_EQ(CustomEconomy_GetBp(), 44);
    EXPECT_EQ(CustomMoveEditor_CountMoves(incin), 3);
    EXPECT_EQ(GetMonData(incin, MON_DATA_MOVE1), MOVE_FLARE_BLITZ);
    EXPECT_EQ(GetMonData(incin, MON_DATA_MOVE2), MOVE_PARTING_SHOT);
    EXPECT_EQ(GetMonData(incin, MON_DATA_MOVE3), MOVE_PROTECT);
    EXPECT_EQ(GetMonData(incin, MON_DATA_MOVE4), MOVE_NONE);
    EXPECT_EQ(CustomMoveEditor_GetSlotPpBonus(incin, 0), 3);

    /* Open Smeargle (slot 1) to verify last-move forget guard */
    EXPECT_EQ(CustomMoveEditorUi_InitForParty(1), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.species, SPECIES_SMEARGLE);
    EXPECT_EQ(pkt.sourceSlot, 1);

    EXPECT_EQ(CustomMoveEditorUi_StepInput(A_BUTTON, 0), TRUE);  /* enter Candidates (cursor=1) */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_UP, 0), TRUE);   /* move to row 0 (Forget) */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(A_BUTTON, 0), TRUE);  /* blocked by last-move guard */
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.statusCode, CUSTOM_MOVE_EDIT_ERR_LAST_MOVE);
    EXPECT_NE(pkt.statusUtf8[0], 0);
    EXPECT_EQ(GetMonData(smeargle, MON_DATA_MOVE1), MOVE_SKETCH);
}

TEST("CustomMoveEditorUi Candidate pane switches category tabs via L/R, excludes duplicates, pages Smeargle, and teaches")
{
    static const enum Move sUnownMoves[4] = { MOVE_HIDDEN_POWER, MOVE_NONE, MOVE_NONE, MOVE_NONE };
    struct CustomMgbaMoveEditorPacket pkt;
    struct Pokemon *smeargle;
    enum Move taughtMove;
    u16 steps;
    u16 totalIncin;

    ResetMoveUiTestState();
    smeargle = &gParties[B_TRAINER_PLAYER][1];
    PutMovePartyMon(3, SPECIES_UNOWN, 50, 0, NATURE_MODEST, ITEM_NONE, sUnownMoves);
    CalculatePlayerPartyCount();
    EXPECT_EQ(CustomMoveEditorUi_InitForParty(0), TRUE);

    /* L/R switch top category tabs (ALL <-> STATUS <-> PHYSICAL ...) while keeping activeFilter == ALL */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(L_BUTTON, 0), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.activeFilter, CUSTOM_MOVE_FILTER_ALL);
    EXPECT_EQ(pkt.categoryFilter, CUSTOM_MGBA_MOVE_CAT_STATUS);
    EXPECT_GT(pkt.candidateTotal, 1);
    EXPECT_EQ(pkt.visibleCandidates[1].category, DAMAGE_CATEGORY_STATUS);

    EXPECT_EQ(CustomMoveEditorUi_StepInput(R_BUTTON, 0), TRUE); /* STATUS -> ALL */
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.categoryFilter, CUSTOM_MGBA_MOVE_CAT_ALL);
    totalIncin = pkt.candidateTotal;

    /* Enter Candidates pane and confirm none of Incineroar's 4 already-known moves appear in candidates */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(A_BUTTON, 0), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.pane, CUSTOM_MGBA_MOVE_PANE_CANDIDATES);
    for (steps = 0; steps < totalIncin; steps++)
    {
        u16 rel = (u16)(pkt.candidateCursor - pkt.candidateScroll);
        u16 mv = pkt.visibleCandidates[rel].move;
        EXPECT_EQ(pkt.visibleCandidates[rel].knownSlot, CUSTOM_MOVE_SLOT_NONE);
        EXPECT_NE(mv, MOVE_FAKE_OUT);
        EXPECT_NE(mv, MOVE_FLARE_BLITZ);
        EXPECT_NE(mv, MOVE_PARTING_SHOT);
        EXPECT_NE(mv, MOVE_PROTECT);
        EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_DOWN, 0), TRUE);
        CustomMoveEditorUi_BuildPacket(&pkt);
    }

    /* B returns to Slots pane; open Smeargle (slot 1) with 800+ non-duplicate Sketchable candidates */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(B_BUTTON, 0), FALSE);
    EXPECT_EQ(CustomMoveEditorUi_InitForParty(1), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.species, SPECIES_SMEARGLE);
    EXPECT_GE(pkt.candidateTotal, 800);

    /* Focus empty slot 1 on Smeargle, enter Candidates, page-jump RIGHT (+10) x2, and teach a move */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_DOWN, 0), TRUE); /* slotCursor = 1 */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_RIGHT, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_RIGHT, 0), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.candidateCursor, 20);
    EXPECT_GE(pkt.candidateScroll, 11);
    {
        u16 rel = (u16)(pkt.candidateCursor - pkt.candidateScroll);
        taughtMove = (enum Move)pkt.visibleCandidates[rel].move;
    }
    EXPECT_NE(taughtMove, MOVE_NONE);
    EXPECT_NE(taughtMove, MOVE_SKETCH);

    /* Page jump LEFT (-10) then RIGHT (+10) lands back on index 20, A teaches into slot 1 */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_LEFT, 0), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.candidateCursor, 10);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_RIGHT, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(A_BUTTON, 0), TRUE);

    /* Verify live draft teach, auto-return to Slots, and commit via B -> A */
    CustomEconomy_AddBp(20);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.pane, CUSTOM_MGBA_MOVE_PANE_SLOTS);
    EXPECT_EQ(pkt.statusCode, CUSTOM_MOVE_EDIT_OK);
    EXPECT_EQ(pkt.slots[0].move, MOVE_SKETCH);
    EXPECT_EQ(pkt.slots[1].move, taughtMove);
    EXPECT_EQ(pkt.pendingBpCost, 3);

    /* Commit Smeargle (3 BP), then open Unown (slot 3) to verify empty candidate pool guard */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(A_BUTTON, 0), FALSE);
    EXPECT_EQ(GetMonData(smeargle, MON_DATA_MOVE1), MOVE_SKETCH);
    EXPECT_EQ(GetMonData(smeargle, MON_DATA_MOVE2), taughtMove);
    EXPECT_EQ(CustomMoveEditorUi_InitForParty(3), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_DOWN, 0), TRUE); /* slot 1 (empty) */
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.species, SPECIES_UNOWN);
    EXPECT_EQ(pkt.candidateTotal, 0);
    EXPECT_EQ(pkt.candidateVisibleCount, 0);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(A_BUTTON, 0), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.pane, CUSTOM_MGBA_MOVE_PANE_SLOTS); /* Stays safely on Slots when candidate pool is empty */

    /* B exits cleanly and sends HIDE */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(B_BUTTON, 0), FALSE);
    EXPECT_EQ(CustomMgbaExt_GetLastPacket()->screenId, CUSTOM_MGBA_CMD_HIDE);
}

TEST("CustomMoveEditorUi round-trips seamlessly through HPT2 -> ZL -> HPT3 -> ZR -> HPT4 with unified commit")
{
    static const enum Move sBoxKoraidonMoves[4] = { MOVE_COLLISION_COURSE, MOVE_PROTECT, MOVE_NONE, MOVE_NONE };
    struct CustomMgbaTeamEditorPacket teamPkt;
    struct CustomMgbaStatusEditorPacket statusPkt;
    struct CustomMgbaMoveEditorPacket movePkt;
    struct Pokemon readBack;
    enum Move chosenMove;
    u16 atkBefore;
    u8 origNature;

    ResetMoveUiTestState();
#if CUSTOM_BALANCE
    CustomBalance_SetChampionsModeEnabled(FALSE);
#endif
    PutMoveBoxMon(0, 0, SPECIES_KORAIDON, 50, 0, NATURE_JOLLY, ITEM_CLEAR_AMULET, sBoxKoraidonMoves);
    EXPECT_EQ(CustomBattleTeams_TryRegister(0, 0, 0, 0), TRUE);

    /* 1. Start in HPT2 Team Editor on Team 0 Slot 0 (Box 0 Pos 0: Koraidon) */
    CustomTeamEditor_Init(0);
    CustomTeamEditor_BuildPacket(&teamPkt);
    EXPECT_EQ(teamPkt.focusedMon.species, SPECIES_KORAIDON);
    EXPECT_EQ(teamPkt.focusedMon.moves[2], MOVE_NONE);
    atkBefore = teamPkt.focusedMon.stats[1];

    /* 2. Press ZL in HPT2 -> opens embedded HPT3 Status Editor; Koraidon TOP 2.0x: EV (6 BP) + Nature (6 BP) = 12 BP */
    CustomEconomy_AddBp(30);
    EXPECT_EQ(CustomTeamEditor_StepInput(0, CUSTOM_MGBA_VKEY_ZL), TRUE);
    EXPECT_EQ(CustomTeamEditor_IsEditingStatus(), TRUE);
    EXPECT_EQ(CustomStateEditorUi_IsEditingMoves(), FALSE);
    CustomStateEditorUi_BuildPacket(&statusPkt);
    origNature = statusPkt.nature;
    EXPECT_EQ(CustomTeamEditor_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE); /* AS preset (6 BP) */
    EXPECT_EQ(CustomTeamEditor_StepInput(0, 0), TRUE);
    EXPECT_EQ(CustomTeamEditor_StepInput(R_BUTTON, 0), TRUE);     /* Tab 1 */
    EXPECT_EQ(CustomTeamEditor_StepInput(R_BUTTON, 0), TRUE);     /* Tab 2 (Nature) */
    EXPECT_EQ(CustomTeamEditor_StepInput(DPAD_RIGHT, 0), TRUE);   /* Nature (+6 BP = 12 BP) */

    /* 3. Press ZR in HPT3 -> flips modal-free to HPT4 carrying live unsaved stats, nature, and 12 BP pending */
    EXPECT_EQ(CustomTeamEditor_StepInput(0, CUSTOM_MGBA_VKEY_ZR), TRUE);
    EXPECT_EQ(CustomStateEditorUi_IsEditingMoves(), TRUE);
    EXPECT_EQ(CustomEconomy_GetBp(), 30); /* Not billed yet! */
    CustomMoveEditorUi_BuildPacket(&movePkt);
    EXPECT_EQ(movePkt.sourceKind, CUSTOM_MGBA_STATUS_SOURCE_BOX);
    EXPECT_EQ(movePkt.sourceBoxId, 0);
    EXPECT_EQ(movePkt.sourceSlot, 0);
    EXPECT_EQ(movePkt.species, SPECIES_KORAIDON);
    EXPECT_EQ(movePkt.moveCount, 2);
    EXPECT_GT(movePkt.stats[1], atkBefore);
    EXPECT_NE(movePkt.nature, origNature);
    EXPECT_EQ(movePkt.pendingBpCost, 12);
    EXPECT_EQ(movePkt.statePendingBp, 12);
    EXPECT_EQ(movePkt.movePendingBp, 0);

    /* 4. Move to empty slot 2, teach first non-known move (+4 BP) & PP Max slots 0..2 (+6 BP) => 22 BP combined */
    EXPECT_EQ(CustomTeamEditor_StepInput(DPAD_DOWN, 0), TRUE); /* slot 1 */
    EXPECT_EQ(CustomTeamEditor_StepInput(DPAD_DOWN, 0), TRUE); /* slot 2 (empty) */
    EXPECT_EQ(CustomTeamEditor_StepInput(A_BUTTON, 0), TRUE);  /* enter Candidates */
    CustomMoveEditorUi_BuildPacket(&movePkt);
    chosenMove = (enum Move)movePkt.visibleCandidates[0].move;
    EXPECT_NE(chosenMove, MOVE_NONE);
    EXPECT_NE(chosenMove, MOVE_COLLISION_COURSE);
    EXPECT_NE(chosenMove, MOVE_PROTECT);

    EXPECT_EQ(CustomTeamEditor_StepInput(A_BUTTON, 0), TRUE);      /* Teach into slot 2 (+4 BP) */
    EXPECT_EQ(CustomTeamEditor_StepInput(DPAD_LEFT, 0), TRUE);     /* PP Max slot 2 (+2 BP) */
    EXPECT_EQ(CustomTeamEditor_StepInput(DPAD_UP, 0), TRUE);       /* slot 1 */
    EXPECT_EQ(CustomTeamEditor_StepInput(DPAD_LEFT, 0), TRUE);     /* PP Max slot 1 (+2 BP) */
    EXPECT_EQ(CustomTeamEditor_StepInput(DPAD_UP, 0), TRUE);       /* slot 0 */
    EXPECT_EQ(CustomTeamEditor_StepInput(DPAD_LEFT, 0), TRUE);     /* PP Max slot 0 (+2 BP) */
    CustomMoveEditorUi_BuildPacket(&movePkt);
    EXPECT_EQ(movePkt.pendingBpCost, 22);
    EXPECT_EQ(movePkt.statePendingBp, 12);
    EXPECT_EQ(movePkt.movePendingBp, 10);
    EXPECT_EQ(movePkt.dirtyScopeMask, CUSTOM_EDITOR_DIRTY_STATE | CUSTOM_EDITOR_DIRTY_MOVE);

    /* 5. Flip [ZL] back to HPT3 (modal-free) and confirm unsaved move & combined 22 BP are visible */
    EXPECT_EQ(CustomTeamEditor_StepInput(0, CUSTOM_MGBA_VKEY_ZL), TRUE);
    EXPECT_EQ(CustomStateEditorUi_IsEditingMoves(), FALSE);
    EXPECT_EQ(CustomTeamEditor_IsEditingStatus(), TRUE);
    CustomStateEditorUi_BuildPacket(&statusPkt);
    EXPECT_EQ(statusPkt.moves[2], chosenMove);
    EXPECT_EQ(statusPkt.pendingBpCost, 22);
    EXPECT_EQ(statusPkt.statePendingBp, 12);
    EXPECT_EQ(statusPkt.movePendingBp, 10);

    /* 6. Flip [ZR] back to HPT4, then B -> A commits ALL changes once (30 -> 8 BP) & returns straight to HPT2 */
    EXPECT_EQ(CustomTeamEditor_StepInput(0, CUSTOM_MGBA_VKEY_ZR), TRUE);
    EXPECT_EQ(CustomStateEditorUi_IsEditingMoves(), TRUE);
    EXPECT_EQ(CustomTeamEditor_StepInput(B_BUTTON, 0), TRUE);
    CustomMoveEditorUi_BuildPacket(&movePkt);
    EXPECT_EQ(movePkt.billingDialog, 1);
    EXPECT_EQ(movePkt.pendingBpCost, 22);
    EXPECT_EQ(CustomTeamEditor_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomEconomy_GetBp(), 8);
    EXPECT_EQ(CustomStateEditorUi_IsEditingMoves(), FALSE);
    EXPECT_EQ(CustomTeamEditor_IsEditingStatus(), FALSE);
    CustomTeamEditor_BuildPacket(&teamPkt);
    EXPECT_EQ(teamPkt.focusedMon.moves[2], chosenMove);
    EXPECT_GT(teamPkt.focusedMon.stats[1], atkBefore);

    /* 7. Confirm backing BoxPokemon persisted EVs, Nature, new move, and PP Max together */
    BoxMonToMon(&gPokemonStoragePtr->boxes[0][0], &readBack);
    EXPECT_EQ(GetMonData(&readBack, MON_DATA_ATK_EV), 32);
    EXPECT_NE(GetMonData(&readBack, MON_DATA_HIDDEN_NATURE), origNature);
    EXPECT_EQ(GetMonData(&readBack, MON_DATA_MOVE3), chosenMove);
    EXPECT_EQ(CustomMoveEditor_GetSlotPpBonus(&readBack, 0), 3);
    EXPECT_EQ(CustomMoveEditor_GetSlotPpBonus(&readBack, 2), 3);

    /* 8. Confirm Debug ScriptLaunch safely bypasses on stock mGBA */
    gSpecialVar_Result = TRUE;
    CustomMoveEditorUi_ScriptLaunch(NULL);
    EXPECT_EQ(gSpecialVar_Result, FALSE);
}

TEST("CustomTeamEditor HPT2 launches HPT4 directly via ZR from Team and Box panes and guards empty slots")
{
    static const enum Move sKoraidonMoves[4] = { MOVE_COLLISION_COURSE, MOVE_PROTECT, MOVE_NONE, MOVE_NONE };
    static const enum Move sIncinMoves[4] = { MOVE_FAKE_OUT, MOVE_PROTECT, MOVE_NONE, MOVE_NONE };
    struct CustomMgbaTeamEditorPacket teamPkt;
    struct CustomMgbaMoveEditorPacket movePkt;
    enum Move teamTaughtMove;
    enum Move boxTaughtMove;

    ResetMoveUiTestState();
    PutMoveBoxMon(0, 0, SPECIES_KORAIDON, 50, 0, NATURE_JOLLY, ITEM_CLEAR_AMULET, sKoraidonMoves);
    PutMoveBoxMon(0, 1, SPECIES_INCINEROAR, 50, 2, NATURE_CAREFUL, ITEM_SITRUS_BERRY, sIncinMoves);
    EXPECT_EQ(CustomBattleTeams_TryRegister(0, 0, 0, 0), TRUE);

    /* Start in HPT2 Team pane on occupied slot 0 (Koraidon) */
    CustomTeamEditor_Init(0);
    EXPECT_EQ(CustomTeamEditor_IsEditingMoves(), FALSE);

    /* Press ZR on empty Team slot 1 -> stays in HPT2 with error toast */
    EXPECT_EQ(CustomTeamEditor_StepInput(DPAD_DOWN, 0), TRUE);
    EXPECT_EQ(CustomTeamEditor_StepInput(0, CUSTOM_MGBA_VKEY_ZR), TRUE);
    EXPECT_EQ(CustomTeamEditor_IsEditingMoves(), FALSE);
    CustomTeamEditor_BuildPacket(&teamPkt);
    EXPECT_NE(teamPkt.statusUtf8[0], 0);

    /* Return to slot 0 and press ZR -> opens HPT4 directly without going through HPT3 */
    EXPECT_EQ(CustomTeamEditor_StepInput(DPAD_UP, 0), TRUE);
    EXPECT_EQ(CustomTeamEditor_StepInput(0, CUSTOM_MGBA_VKEY_ZR), TRUE);
    EXPECT_EQ(CustomTeamEditor_IsEditingMoves(), TRUE);
    EXPECT_EQ(CustomTeamEditor_IsEditingStatus(), FALSE);
    CustomMoveEditorUi_BuildPacket(&movePkt);
    EXPECT_EQ(movePkt.species, SPECIES_KORAIDON);
    EXPECT_EQ(movePkt.sourceKind, CUSTOM_MGBA_STATUS_SOURCE_BOX);
    EXPECT_EQ(movePkt.sourceBoxId, 0);
    EXPECT_EQ(movePkt.sourceSlot, 0);

    /* Teach candidate 0 into empty slot 2, B -> A commits (2 BP) and returns directly to HPT2 Team pane */
    CustomEconomy_AddBp(20);
    EXPECT_EQ(CustomTeamEditor_StepInput(DPAD_DOWN, 0), TRUE);
    EXPECT_EQ(CustomTeamEditor_StepInput(DPAD_DOWN, 0), TRUE);
    EXPECT_EQ(CustomTeamEditor_StepInput(A_BUTTON, 0), TRUE);
    CustomMoveEditorUi_BuildPacket(&movePkt);
    teamTaughtMove = (enum Move)movePkt.visibleCandidates[0].move;
    EXPECT_EQ(CustomTeamEditor_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomTeamEditor_StepInput(B_BUTTON, 0), TRUE); /* billing modal */
    EXPECT_EQ(CustomTeamEditor_StepInput(A_BUTTON, 0), TRUE); /* commit & exit HPT4 */
    EXPECT_EQ(CustomTeamEditor_IsEditingMoves(), FALSE);
    CustomTeamEditor_BuildPacket(&teamPkt);
    EXPECT_EQ(teamPkt.pane, CUSTOM_MGBA_EDITOR_PANE_TEAM);
    EXPECT_EQ(teamPkt.focusedMon.moves[2], teamTaughtMove);

    /* Confirm L/R still switch active Battle Team cleanly */
    EXPECT_EQ(CustomTeamEditor_StepInput(R_BUTTON, 0), TRUE);
    CustomTeamEditor_BuildPacket(&teamPkt);
    EXPECT_EQ(teamPkt.activeTeam, 1);
    EXPECT_EQ(CustomTeamEditor_StepInput(L_BUTTON, 0), TRUE);

    /* Enter Box pane, move to Box 0 pos 1 (Incineroar), press ZR -> opens HPT4 directly */
    EXPECT_EQ(CustomTeamEditor_StepInput(DPAD_RIGHT, 0), TRUE); /* TEAM -> BOX (pos 0) */
    EXPECT_EQ(CustomTeamEditor_StepInput(DPAD_RIGHT, 0), TRUE); /* pos 1 (Incineroar) */
    EXPECT_EQ(CustomTeamEditor_StepInput(0, CUSTOM_MGBA_VKEY_ZR), TRUE);
    EXPECT_EQ(CustomTeamEditor_IsEditingMoves(), TRUE);
    CustomMoveEditorUi_BuildPacket(&movePkt);
    EXPECT_EQ(movePkt.species, SPECIES_INCINEROAR);
    EXPECT_EQ(movePkt.sourceSlot, 1);

    /* Teach candidate 0 into slot 2, B -> A commits (2 BP) -> returns directly to HPT2 Box pane at pos 1 */
    EXPECT_EQ(CustomTeamEditor_StepInput(DPAD_DOWN, 0), TRUE);
    EXPECT_EQ(CustomTeamEditor_StepInput(DPAD_DOWN, 0), TRUE);
    EXPECT_EQ(CustomTeamEditor_StepInput(A_BUTTON, 0), TRUE);
    CustomMoveEditorUi_BuildPacket(&movePkt);
    boxTaughtMove = (enum Move)movePkt.visibleCandidates[0].move;
    EXPECT_EQ(CustomTeamEditor_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomTeamEditor_StepInput(B_BUTTON, 0), TRUE); /* billing modal */
    EXPECT_EQ(CustomTeamEditor_StepInput(A_BUTTON, 0), TRUE); /* commit & exit HPT4 */
    EXPECT_EQ(CustomTeamEditor_IsEditingMoves(), FALSE);
    CustomTeamEditor_BuildPacket(&teamPkt);
    EXPECT_EQ(teamPkt.pane, CUSTOM_MGBA_EDITOR_PANE_BOX);
    EXPECT_EQ(teamPkt.boxCursor, 1);
    EXPECT_EQ(teamPkt.focusedMon.moves[2], boxTaughtMove);
}

TEST("CustomMoveEditorUi Candidates pane supports Power/Type/Category sort, category filter, and SELECT to HPTM")
{
    struct CustomMgbaMoveEditorPacket pkt;
    struct CustomMgbaItemUiPacket itemPkt;
    u32 i;

    ResetMoveUiTestState();
    CustomOwnedItems_GrantItem(ITEM_SITRUS_BERRY);
    EXPECT_EQ(CustomMoveEditorUi_InitForParty(0), TRUE);

    /* Enter Candidates on occupied slot 0: row 0 is Forget, default sort is TYPE ascending */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(A_BUTTON, 0), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.sortMode, CUSTOM_MGBA_MOVE_SORT_TYPE);
    EXPECT_EQ(pkt.categoryFilter, CUSTOM_MGBA_MOVE_CAT_ALL);
    EXPECT_EQ(pkt.visibleCandidates[0].move, MOVE_NONE);
    for (i = 2; i < pkt.candidateVisibleCount; i++)
        EXPECT_LE(pkt.visibleCandidates[i - 1].type, pkt.visibleCandidates[i].type);

    /* [Y] switches TYPE -> POWER descending: row 0 remains Forget, rows 1..9 are non-increasing power */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.sortMode, CUSTOM_MGBA_MOVE_SORT_POWER);
    EXPECT_EQ(pkt.visibleCandidates[0].move, MOVE_NONE);
    EXPECT_GE(pkt.visibleCandidates[1].power, 120);
    for (i = 2; i < pkt.candidateVisibleCount; i++)
        EXPECT_GE(pkt.visibleCandidates[i - 1].power, pkt.visibleCandidates[i].power);

    /* [Y] -> CATEGORY, [Y] -> DEFAULT(ID), [Y] -> back to TYPE */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(0, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.sortMode, CUSTOM_MGBA_MOVE_SORT_CATEGORY);

    EXPECT_EQ(CustomMoveEditorUi_StepInput(0, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.sortMode, CUSTOM_MGBA_MOVE_SORT_DEFAULT);

    EXPECT_EQ(CustomMoveEditorUi_StepInput(0, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.sortMode, CUSTOM_MGBA_MOVE_SORT_TYPE);

    /* R switches category tabs (ALL -> PHYSICAL -> SPECIAL); check every visible learnable row */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(R_BUTTON, 0), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.categoryFilter, CUSTOM_MGBA_MOVE_CAT_PHYSICAL);
    EXPECT_GT(pkt.candidateVisibleCount, 1);
    for (i = 1; i < pkt.candidateVisibleCount; i++)
        EXPECT_EQ(pkt.visibleCandidates[i].category, DAMAGE_CATEGORY_PHYSICAL);

    EXPECT_EQ(CustomMoveEditorUi_StepInput(R_BUTTON, 0), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.categoryFilter, CUSTOM_MGBA_MOVE_CAT_SPECIAL);
    EXPECT_GT(pkt.candidateVisibleCount, 1);
    for (i = 1; i < pkt.candidateVisibleCount; i++)
        EXPECT_EQ(pkt.visibleCandidates[i].category, DAMAGE_CATEGORY_SPECIAL);

    /* Option 3: [SELECT] switches directly from Candidates to HPTM [道具], and [ZR] returns to HPT4 */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(SELECT_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_IsEditingStatus(), TRUE);
    EXPECT_EQ(CustomStateEditorUi_IsItemPickerActive(), TRUE);
    CustomItemUi_BuildPacket(&itemPkt);
    EXPECT_EQ(itemPkt.mode, CUSTOM_MGBA_ITEM_UI_MODE_EQUIP);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_ZR), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_IsEditingStatus(), FALSE);
}

TEST("CustomMoveEditorUi, CustomStateEditorUi, and HPTM switch freely via Option 3 ZL/ZR/SELECT triad")
{
    static const enum Move sKoraidonMoves[4] = { MOVE_COLLISION_COURSE, MOVE_PROTECT, MOVE_NONE, MOVE_NONE };
    struct CustomMgbaStatusEditorPacket statusPkt;
    struct CustomMgbaMoveEditorPacket movePkt;
    struct CustomMgbaItemUiPacket itemPkt;
    struct CustomMgbaTeamEditorPacket teamPkt;
    struct Pokemon *incin;
    enum Move taughtMove;

    ResetMoveUiTestState();
    CustomOwnedItems_GrantItem(ITEM_ASSAULT_VEST);
    CustomOwnedItems_GrantItem(ITEM_SITRUS_BERRY);
    incin = &gParties[B_TRAINER_PLAYER][0];

    /* Path A: Standalone HPT4 -> [ZL] HPT3 -> [SELECT] HPTM (equip item) -> [ZR] HPT4 -> B commits all */
    CustomEconomy_AddBp(20);
    EXPECT_EQ(CustomMoveEditorUi_InitForParty(0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_IsEditingStatus(), FALSE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_ZL), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_IsEditingStatus(), TRUE);
    CustomStateEditorUi_BuildPacket(&statusPkt);
    EXPECT_EQ(statusPkt.species, SPECIES_INCINEROAR);

    /* Apply EV preset in HPT3 via [Y] (Incineroar HIGH 1.5x: 5 BP), then [SELECT] -> HPTM [道具] */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(0, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(SELECT_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomStateEditorUi_IsItemPickerActive(), TRUE);
    CustomItemUi_BuildPacket(&itemPkt);
    EXPECT_EQ(itemPkt.mode, CUSTOM_MGBA_ITEM_UI_MODE_EQUIP);

    /* Equip Assault Vest (row 1 or 2) in HPTM, then [ZR] -> HPT4 preserving EV draft */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_DOWN, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_ZR), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_IsEditingStatus(), FALSE);
    CustomMoveEditorUi_BuildPacket(&movePkt);
    EXPECT_EQ(movePkt.species, SPECIES_INCINEROAR);
    EXPECT_EQ(movePkt.pendingBpCost, 5);

    /* Teach a move in HPT4 (+3 BP = 8 BP), then [SELECT] -> HPTM -> [ZL] HPT3 -> B -> A commits */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(A_BUTTON, 0), TRUE);
    CustomMoveEditorUi_BuildPacket(&movePkt);
    taughtMove = (enum Move)movePkt.visibleCandidates[1].move;
    EXPECT_NE(taughtMove, MOVE_NONE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(SELECT_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomStateEditorUi_IsItemPickerActive(), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(0, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_ZL), TRUE);
    EXPECT_EQ(CustomStateEditorUi_IsItemPickerActive(), FALSE);
    CustomStateEditorUi_BuildPacket(&statusPkt);
    EXPECT_EQ(statusPkt.pendingBpCost, 8);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(A_BUTTON, 0), FALSE);
    EXPECT_EQ(CustomEconomy_GetBp(), 12);
    EXPECT_EQ(GetMonData(incin, MON_DATA_ATK_EV), 32);
    EXPECT_EQ(GetMonData(incin, MON_DATA_MOVE1), taughtMove);

    /* Path B: Standalone HPT3 -> [ZR] HPT4 -> [SELECT] HPTM -> [ZL] HPT3 */
    EXPECT_EQ(CustomStateEditorUi_InitForParty(0), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_ZR), TRUE);
    EXPECT_EQ(CustomStateEditorUi_IsEditingMoves(), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(SELECT_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomStateEditorUi_IsEditingMoves(), FALSE);
    EXPECT_EQ(CustomStateEditorUi_IsItemPickerActive(), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(0, 0), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_ZL), TRUE);
    EXPECT_EQ(CustomStateEditorUi_IsItemPickerActive(), FALSE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(B_BUTTON, 0), FALSE);

    /* Path C: HPT2 -> [ZR] HPT4 -> [ZL] HPT3 (apply preset via [Y]) -> [ZR] HPT4 -> B -> HPT2 reflects updated stats */
    PutMoveBoxMon(0, 0, SPECIES_KORAIDON, 50, 0, NATURE_JOLLY, ITEM_CLEAR_AMULET, sKoraidonMoves);
    EXPECT_EQ(CustomBattleTeams_TryRegister(0, 0, 0, 0), TRUE);
    CustomTeamEditor_Init(0);
    {
        u16 atkBefore;
        CustomTeamEditor_BuildPacket(&teamPkt);
        atkBefore = teamPkt.focusedMon.stats[1];

        CustomEconomy_AddBp(8); /* 12 -> 20 BP */
        EXPECT_EQ(CustomTeamEditor_StepInput(0, CUSTOM_MGBA_VKEY_ZR), TRUE); /* HPT2 -> HPT4 */
        EXPECT_EQ(CustomTeamEditor_IsEditingMoves(), TRUE);
        EXPECT_EQ(CustomTeamEditor_StepInput(0, CUSTOM_MGBA_VKEY_ZL), TRUE); /* HPT4 -> HPT3 */
        EXPECT_EQ(CustomTeamEditor_StepInput(0, 0), TRUE);
        EXPECT_EQ(CustomMoveEditorUi_IsEditingStatus(), TRUE);
        EXPECT_EQ(CustomTeamEditor_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);  /* Apply AS preset in HPT3 (Koraidon TOP 2.0x: 6 BP) */
        EXPECT_EQ(CustomTeamEditor_StepInput(0, 0), TRUE);
        EXPECT_EQ(CustomTeamEditor_StepInput(0, CUSTOM_MGBA_VKEY_ZR), TRUE); /* Modal-free flip HPT3 -> HPT4 */
        EXPECT_EQ(CustomEconomy_GetBp(), 20);                                /* Still unbilled until B commit */
        EXPECT_EQ(CustomMoveEditorUi_IsEditingStatus(), FALSE);
        CustomMoveEditorUi_BuildPacket(&movePkt);
        EXPECT_GT(movePkt.stats[1], atkBefore);
        EXPECT_EQ(movePkt.pendingBpCost, 6);
        EXPECT_EQ(movePkt.statePendingBp, 6);
        EXPECT_EQ(movePkt.movePendingBp, 0);
        EXPECT_EQ(CustomTeamEditor_StepInput(B_BUTTON, 0), TRUE);            /* Unified billing modal */
        EXPECT_EQ(CustomTeamEditor_StepInput(A_BUTTON, 0), TRUE);            /* Commit 6 BP & exit to HPT2 */
        EXPECT_EQ(CustomEconomy_GetBp(), 14);
        EXPECT_EQ(CustomTeamEditor_IsEditingMoves(), FALSE);
        CustomTeamEditor_BuildPacket(&teamPkt);
        EXPECT_GT(teamPkt.focusedMon.stats[1], atkBefore);
    }
}

TEST("CustomMoveEditorUi [X] opens Champions move detail modal in Slots and Candidates with live navigation and teach")
{
    struct CustomMgbaMoveEditorPacket pkt;
    struct Pokemon *incin;
    enum Move expectedCandidate;

    ResetMoveUiTestState();
    incin = &gParties[B_TRAINER_PLAYER][0];
    EXPECT_EQ(CustomMoveEditorUi_InitForParty(0), TRUE);

    /* Starts closed on Slots pane */
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.detailOpen, 0);
    EXPECT_EQ(pkt.pane, CUSTOM_MGBA_MOVE_PANE_SLOTS);
    EXPECT_EQ(pkt.slotCursor, 0);

    /* [Y] swap grab then [X] cancels pending swap and opens move detail on page 0 */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_X), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.detailOpen, 1);
    EXPECT_EQ(pkt.detailPage, 0);
    EXPECT_EQ(pkt.swapSourceSlot, CUSTOM_MOVE_SWAP_NONE);

    /* Left/Right/L/R toggle detailPage 0 <-> 1; DOWN switches slot and resets detailPage to 0 */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_RIGHT, 0), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.detailOpen, 1);
    EXPECT_EQ(pkt.detailPage, 1);

    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_LEFT, 0), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.detailPage, 0);

    EXPECT_EQ(CustomMoveEditorUi_StepInput(R_BUTTON, 0), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.detailPage, 1);

    /* UP / DOWN cycle across occupied move slots live while keeping detailOpen == 1 and resetting detailPage */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_DOWN, 0), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.detailOpen, 1);
    EXPECT_EQ(pkt.detailPage, 0);
    EXPECT_EQ(pkt.slotCursor, 1);
    EXPECT_EQ(pkt.slots[1].move, MOVE_FLARE_BLITZ);

    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_UP, 0), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.detailOpen, 1);
    EXPECT_EQ(pkt.slotCursor, 0);

    /* B closes detail modal without exiting HPT4 */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(B_BUTTON, 0), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.detailOpen, 0);
    EXPECT_EQ(pkt.pane, CUSTOM_MGBA_MOVE_PANE_SLOTS);

    /* On Smeargle (only slot 0 occupied), empty slot 1 rejects [X] detail cleanly */
    EXPECT_EQ(CustomMoveEditorUi_InitForParty(1), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_DOWN, 0), TRUE); /* empty slot 1 */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_X), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.species, SPECIES_SMEARGLE);
    EXPECT_EQ(pkt.detailOpen, 0);
    EXPECT_EQ(pkt.statusCode, CUSTOM_MOVE_EDIT_ERR_EMPTY_SLOT);

    /* Occupied slot 0 opens detail, DOWN skips empty slots 1..3, [X] closes */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_UP, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(0, 0), TRUE); /* release [X] */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_X), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.detailOpen, 1);
    EXPECT_EQ(pkt.slotCursor, 0);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_DOWN, 0), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.detailOpen, 1);
    EXPECT_EQ(pkt.slotCursor, 0);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(0, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_X), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.detailOpen, 0);

    /* Return to Incineroar (slot 0) and enter Candidates pane */
    EXPECT_EQ(CustomMoveEditorUi_InitForParty(0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(A_BUTTON, 0), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.pane, CUSTOM_MGBA_MOVE_PANE_CANDIDATES);
    EXPECT_EQ(pkt.candidateCursor, 1);

    /* Virtual row 0 (Forget) rejects [X] detail cleanly */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_UP, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_X), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.candidateCursor, 0);
    EXPECT_EQ(pkt.detailOpen, 0);

    /* Move back to row 1, open detail via [X], UP wraps skipping row 0 Forget, DOWN returns to row 1 */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_DOWN, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(0, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_X), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.detailOpen, 1);
    EXPECT_EQ(pkt.candidateCursor, 1);

    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_UP, 0), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.detailOpen, 1);
    EXPECT_EQ(pkt.candidateCursor, pkt.candidateTotal - 1);

    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_DOWN, 0), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.detailOpen, 1);
    EXPECT_EQ(pkt.candidateCursor, 1);

    /* [X] toggles detail closed and open in Candidates pane; A teaches directly and closes modal */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_X), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(0, 0), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.detailOpen, 0);
    EXPECT_EQ(pkt.pane, CUSTOM_MGBA_MOVE_PANE_CANDIDATES);

    EXPECT_EQ(CustomMoveEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_X), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(0, 0), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.detailOpen, 1);
    expectedCandidate = (enum Move)pkt.visibleCandidates[pkt.candidateCursor - pkt.candidateScroll].move;
    EXPECT_NE(expectedCandidate, MOVE_NONE);

    CustomEconomy_AddBp(10);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(A_BUTTON, 0), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.detailOpen, 0);
    EXPECT_EQ(pkt.pane, CUSTOM_MGBA_MOVE_PANE_SLOTS);
    EXPECT_EQ(pkt.slots[0].move, expectedCandidate);
    EXPECT_EQ(CustomMoveEditorUi_TryCommit(NULL), CUSTOM_MOVE_EDIT_OK);
    EXPECT_EQ(GetMonData(incin, MON_DATA_MOVE1), expectedCandidate);
}

TEST("CustomMoveEditorUi bills diff BP only on commit, treats reorder/forget/revert as 0 BP, blocks insufficient BP, restores on cancel, and honors free flags")
{
    struct CustomMgbaMoveEditorPacket pkt;
    struct Pokemon *incin;
    enum Move newMove;

    ResetMoveUiTestState();
#if CUSTOM_BALANCE
    CustomBalance_SetChampionsModeEnabled(FALSE);
#endif
    incin = &gParties[B_TRAINER_PLAYER][0];
    CustomEconomy_AddBp(3); /* Incineroar HIGH 1.5x: enough for 1 new move (3 BP), NOT enough for move + PP Max (5 BP) */

    EXPECT_EQ(CustomMoveEditorUi_InitForParty(0), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.draftDirty, 0);
    EXPECT_EQ(pkt.pendingBpCost, 0);
    EXPECT_EQ(pkt.playerBp, 3);

    /* 1. Pure slot reorder (Swap 0 <-> 1) costs 0 BP; swapping back returns clean */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_DOWN, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_IsDraftDirty(), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_ComputePendingBpCost(), 0);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(0, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_UP, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_IsDraftDirty(), FALSE);
    EXPECT_EQ(CustomMoveEditorUi_ComputePendingBpCost(), 0);

    /* 2. Teach 1 new move into slot 0 (+3 BP) + PP Max slot 0 (+2 BP) = 5 BP (> 3 BP) */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(A_BUTTON, 0), TRUE); /* Candidates (row 1) */
    CustomMoveEditorUi_BuildPacket(&pkt);
    newMove = (enum Move)pkt.visibleCandidates[1].move;
    EXPECT_NE(newMove, MOVE_NONE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(A_BUTTON, 0), TRUE);     /* Teach */
    EXPECT_EQ(CustomMoveEditorUi_ComputePendingBpCost(), 3);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_LEFT, 0), TRUE);    /* PP Max slot 0 (+2 BP) */
    EXPECT_EQ(CustomMoveEditorUi_ComputePendingBpCost(), 5);
    EXPECT_EQ(GetMonData(incin, MON_DATA_MOVE1), MOVE_FAKE_OUT);    /* Backing mon untouched */

    /* 3. Press B -> A (Commit) with 3 BP < 5 BP: blocked, draft preserved, shortfall toast set */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(B_BUTTON, 0), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.billingDialog, 1);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(A_BUTTON, 0), TRUE); /* stays open! */
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.billingDialog, 0);
    EXPECT_EQ(pkt.statusCode, CUSTOM_MOVE_EDIT_ERR_INSUFFICIENT_BP);
    EXPECT_NE(pkt.statusUtf8[0], 0);
    EXPECT_EQ(pkt.slots[0].move, newMove); /* Draft NOT discarded */
    EXPECT_EQ(CustomEconomy_GetBp(), 3);
    EXPECT_EQ(GetMonData(incin, MON_DATA_MOVE1), MOVE_FAKE_OUT);

    /* 4. Toggle PP Max off -> cost drops back from 5 BP to 3 BP (now affordable!) */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_LEFT, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_ComputePendingBpCost(), 3);

    /* 5. Press B -> RIGHT (Discard) -> A: restores snapshot, 0 BP deducted, exits cleanly */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_RIGHT, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(A_BUTTON, 0), FALSE);
    EXPECT_EQ(CustomEconomy_GetBp(), 3);
    EXPECT_EQ(GetMonData(incin, MON_DATA_MOVE1), MOVE_FAKE_OUT);

    /* 6. Re-open, teach 1 move (3 BP), B -> A commits & deducts 3 -> 0 BP */
    EXPECT_EQ(CustomMoveEditorUi_InitForParty(0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(A_BUTTON, 0), FALSE);
    EXPECT_EQ(CustomEconomy_GetBp(), 0);
    EXPECT_EQ(GetMonData(incin, MON_DATA_MOVE1), newMove);

    /* 7. MOVE_EDIT_FREE (bit 17) allows PP Max on all 4 slots (8 BP raw) at 0 BP balance */
    CustomEconomy_SetCategoryFreeFlag(CUSTOM_ECON_CAT_MOVE_EDIT, TRUE);
    EXPECT_EQ(CustomMoveEditorUi_InitForParty(0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_LEFT, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_DOWN, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_LEFT, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_DOWN, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_LEFT, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_DOWN, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_LEFT, 0), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.rawBpCost, 8);
    EXPECT_EQ(pkt.pendingBpCost, 0);
    EXPECT_EQ(pkt.editFreeFlag, 1);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(A_BUTTON, 0), FALSE);
    EXPECT_EQ(CustomEconomy_GetBp(), 0);
    EXPECT_EQ(CustomMoveEditor_GetSlotPpBonus(incin, 0), 3);
    CustomEconomy_SetCategoryFreeFlag(CUSTOM_ECON_CAT_MOVE_EDIT, FALSE);
}

TEST("HPT3 and HPT4 share one draft session for combined commit, shortfall preservation, combined discard, and mixed free flags")
{
    struct CustomMgbaStatusEditorPacket statusPkt;
    struct CustomMgbaMoveEditorPacket movePkt;
    struct Pokemon *incin;
    u8 origNature;
    u8 origTera;
    enum Move newMove;
    enum Move secondMove;

    ResetMoveUiTestState();
#if CUSTOM_BALANCE
    CustomBalance_SetChampionsModeEnabled(FALSE);
#endif
    incin = &gParties[B_TRAINER_PLAYER][0];
    origNature = (u8)GetMonData(incin, MON_DATA_HIDDEN_NATURE);
    origTera = (u8)GetMonData(incin, MON_DATA_TERA_TYPE);

    /* 1. Start in HPT3 with 12 BP (Incineroar HIGH 1.5x): edit EVs (5 BP) + Nature (5 BP) = 10 BP */
    CustomEconomy_AddBp(12);
    EXPECT_EQ(CustomStateEditorUi_InitForParty(0), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE); /* AS preset (5 BP) */
    EXPECT_EQ(CustomStateEditorUi_StepInput(0, 0), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(R_BUTTON, 0), TRUE);     /* Tab 1 */
    EXPECT_EQ(CustomStateEditorUi_StepInput(R_BUTTON, 0), TRUE);     /* Tab 2 (Nature row 0) */
    EXPECT_EQ(CustomStateEditorUi_StepInput(DPAD_RIGHT, 0), TRUE);   /* Nature (+5 BP = 10 BP) */

    /* 2. Flip [ZR] modal-free to HPT4, teach move (+3 BP) + PP Max (+2 BP) => 15 BP (> 12 BP balance) */
    EXPECT_EQ(CustomStateEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_ZR), TRUE);
    EXPECT_EQ(CustomStateEditorUi_IsEditingMoves(), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(A_BUTTON, 0), TRUE); /* Candidates */
    CustomMoveEditorUi_BuildPacket(&movePkt);
    newMove = (enum Move)movePkt.visibleCandidates[1].move;
    EXPECT_NE(newMove, MOVE_NONE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(A_BUTTON, 0), TRUE);     /* Teach (+3 BP) */
    EXPECT_EQ(CustomStateEditorUi_StepInput(DPAD_LEFT, 0), TRUE);    /* PP Max (+2 BP) */
    CustomMoveEditorUi_BuildPacket(&movePkt);
    EXPECT_EQ(movePkt.pendingBpCost, 15);
    EXPECT_EQ(movePkt.statePendingBp, 10);
    EXPECT_EQ(movePkt.movePendingBp, 5);
    EXPECT_EQ(movePkt.dirtyScopeMask, CUSTOM_EDITOR_DIRTY_STATE | CUSTOM_EDITOR_DIRTY_MOVE);

    /* 3. Attempt combined commit (15 BP > 12 BP): blocked, BOTH status and move drafts preserved */
    EXPECT_EQ(CustomStateEditorUi_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(A_BUTTON, 0), TRUE); /* stays open! */
    CustomMoveEditorUi_BuildPacket(&movePkt);
    EXPECT_EQ(movePkt.billingDialog, 0);
    EXPECT_EQ(movePkt.statusCode, CUSTOM_MOVE_EDIT_ERR_INSUFFICIENT_BP);
    EXPECT_EQ(movePkt.slots[0].move, newMove);
    EXPECT_EQ(CustomEconomy_GetBp(), 12);
    EXPECT_EQ(GetMonData(incin, MON_DATA_ATK_EV), 0);
    EXPECT_EQ(GetMonData(incin, MON_DATA_MOVE1), MOVE_FAKE_OUT);

    /* 4. Flip [ZL] back to HPT3 (still on Tab 2 Nature), revert Nature (15 -> 10 BP), then B -> A commits ALL */
    EXPECT_EQ(CustomStateEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_ZL), TRUE);
    EXPECT_EQ(CustomStateEditorUi_IsEditingMoves(), FALSE);
    CustomStateEditorUi_BuildPacket(&statusPkt);
    EXPECT_EQ(statusPkt.moves[0], newMove);
    EXPECT_EQ(statusPkt.pendingBpCost, 15);
    EXPECT_EQ(CustomStateEditorUi_StepInput(DPAD_LEFT, 0), TRUE); /* Revert Nature -> 10 BP */
    CustomStateEditorUi_BuildPacket(&statusPkt);
    EXPECT_EQ(statusPkt.pendingBpCost, 10);
    EXPECT_EQ(statusPkt.statePendingBp, 5);
    EXPECT_EQ(statusPkt.movePendingBp, 5);

    EXPECT_EQ(CustomStateEditorUi_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(A_BUTTON, 0), FALSE); /* Atomic commit & exit */
    EXPECT_EQ(CustomEconomy_GetBp(), 2);
    EXPECT_EQ(GetMonData(incin, MON_DATA_ATK_EV), 32);
    EXPECT_EQ(GetMonData(incin, MON_DATA_HIDDEN_NATURE), origNature);
    EXPECT_EQ(GetMonData(incin, MON_DATA_MOVE1), newMove);
    EXPECT_EQ(CustomMoveEditor_GetSlotPpBonus(incin, 0), 3);

    /* 5. Combined Discard: start in HPT4 (20 BP), teach another move (+3 BP), [ZL] HPT3 change Tera (+8 BP) -> Discard */
    CustomEconomy_AddBp(18); /* balance = 20 BP */
    EXPECT_EQ(CustomMoveEditorUi_InitForParty(0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(A_BUTTON, 0), TRUE);
    CustomMoveEditorUi_BuildPacket(&movePkt);
    secondMove = (enum Move)movePkt.visibleCandidates[1].move;
    EXPECT_EQ(CustomMoveEditorUi_StepInput(A_BUTTON, 0), TRUE); /* Teach (+3 BP) */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_ZL), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_IsEditingStatus(), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(L_BUTTON, 0), TRUE);   /* Tab 3 (Tera) */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_RIGHT, 0), TRUE); /* Change Tera (+8 BP = 11 BP total) */
    CustomStateEditorUi_BuildPacket(&statusPkt);
    EXPECT_EQ(statusPkt.pendingBpCost, 11);
    EXPECT_EQ(statusPkt.statePendingBp, 8);
    EXPECT_EQ(statusPkt.movePendingBp, 3);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_RIGHT, 0), TRUE); /* Cursor 1: Discard */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(A_BUTTON, 0), FALSE);  /* Exits BOTH HPT3 and parent HPT4 */
    EXPECT_EQ(CustomEconomy_GetBp(), 20);
    EXPECT_EQ(GetMonData(incin, MON_DATA_MOVE1), newMove);
    EXPECT_EQ(GetMonData(incin, MON_DATA_TERA_TYPE), origTera);

    /* 6. Mixed free flags: MOVE_EDIT_FREE=ON, STATE_EDIT_FREE=OFF -> charges ONLY status (5 BP) */
    CustomEconomy_SetCategoryFreeFlag(CUSTOM_ECON_CAT_MOVE_EDIT, TRUE);
    EXPECT_EQ(CustomStateEditorUi_InitForParty(0), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(R_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(R_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(DPAD_RIGHT, 0), TRUE); /* Nature (5 BP raw, 5 BP eff) */
    EXPECT_EQ(CustomStateEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_ZR), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(A_BUTTON, 0), TRUE); /* Teach secondMove (3 BP raw, 0 BP eff) */
    CustomMoveEditorUi_BuildPacket(&movePkt);
    EXPECT_EQ(movePkt.rawBpCost, 8);
    EXPECT_EQ(movePkt.pendingBpCost, 5);
    EXPECT_EQ(movePkt.statePendingBp, 5);
    EXPECT_EQ(movePkt.movePendingBp, 0);
    EXPECT_EQ(movePkt.editFreeFlag, 0);
    EXPECT_EQ(movePkt.dirtyScopeMask,
              CUSTOM_EDITOR_DIRTY_STATE | CUSTOM_EDITOR_DIRTY_MOVE | CUSTOM_EDITOR_FREE_MOVE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(A_BUTTON, 0), FALSE); /* Atomic commit & exit */
    EXPECT_EQ(CustomEconomy_GetBp(), 15);
    EXPECT_NE(GetMonData(incin, MON_DATA_HIDDEN_NATURE), origNature);
    EXPECT_EQ(GetMonData(incin, MON_DATA_MOVE1), secondMove);
    CustomEconomy_SetCategoryFreeFlag(CUSTOM_ECON_CAT_MOVE_EDIT, FALSE);
}

#if CUSTOM_BALANCE
TEST("CustomMoveEditorUi HPT4 syncs balanceModeMask, disallowed bonus flags, Rock Smash priority, and 1-button replace jump")
{
    static const u8 sExpectedReplacePrompt[] = {
        0xE7, 0x84, 0xA1, 0xE5, 0x8A, 0xB9, 0xE3, 0x81, 0xAA, 0xE8, 0xBF, 0xBD,
        0xE5, 0x8A, 0xA0, 0xE6, 0x8A, 0x80, 0xEF, 0xBC, 0x9A, 0x5B, 0x41, 0x5D,
        0xE3, 0x81, 0xA7, 0xE4, 0xBB, 0xA3, 0xE6, 0x9B, 0xBF, 0xE6, 0x8A, 0x80,
        0xE3, 0x81, 0xB8, 0x00,
    };
    static const enum Move sLedianMovesWithSmash[4] = { MOVE_VICTORY_DANCE, MOVE_ROCK_SMASH, MOVE_NONE, MOVE_NONE };
    static const enum Move sLedianMovesNoSmash[4] = { MOVE_VICTORY_DANCE, MOVE_TACKLE, MOVE_NONE, MOVE_NONE };
    static const enum Move sUnownMoves[4] = { MOVE_POWER_SWAP, MOVE_NONE, MOVE_NONE, MOVE_NONE };
    struct CustomMgbaMoveEditorPacket pkt;
    struct Pokemon *mon;
    u8 origPp;
    u32 page;
    u32 i;
    bool32 foundRockSmash;

    ResetMoveUiTestState();
    PutMovePartyMon(0, SPECIES_LEDIAN, 50, 0, NATURE_ADAMANT, ITEM_NONE, sLedianMovesWithSmash);
    PutMovePartyMon(1, SPECIES_LEDIAN, 50, 0, NATURE_ADAMANT, ITEM_NONE, sLedianMovesNoSmash);
    PutMovePartyMon(2, SPECIES_UNOWN, 50, 0, NATURE_MODEST, ITEM_NONE, sUnownMoves);
    CustomBalance_SetChampionsModeEnabled(FALSE);
    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomBalance_SetBonusMovesEnabled(FALSE);

    /* OFF state: balanceModeMask == 0, disallowed bonus flagged, Rock Smash priority == 0. */
    EXPECT_EQ(CustomMoveEditorUi_InitForParty(0), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.balanceModeMask, 0u);
    EXPECT_EQ(pkt.disallowedBonusMask, 1u);
    EXPECT_NE(pkt.slots[0].flags & CUSTOM_MGBA_MOVE_SLOT_FLAG_DISALLOWED_BONUS, 0u);
    EXPECT_EQ(pkt.slots[1].flags & CUSTOM_MGBA_MOVE_SLOT_FLAG_DISALLOWED_BONUS, 0u);
    EXPECT_EQ(pkt.slots[1].move, MOVE_ROCK_SMASH);
    EXPECT_EQ(pkt.slots[1].priority, 0);

    /* Balance ON + Bonus OFF: balanceModeMask == 0x0F, Rock Smash slot priority == 1, bonus still disallowed. */
    CustomBalance_SetBalanceModeEnabled(TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.balanceModeMask, 0x0Fu);
    EXPECT_EQ(pkt.disallowedBonusMask, 1u);
    EXPECT_EQ(pkt.slots[1].priority, 1);

    /* Balance ON + Bonus ON: balanceModeMask == 0x1F and disallowed bonus flag/mask clear immediately. */
    CustomBalance_SetBonusMovesEnabled(TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.balanceModeMask, 0x1Fu);
    EXPECT_EQ(pkt.disallowedBonusMask, 0u);
    EXPECT_EQ(pkt.slots[0].flags & CUSTOM_MGBA_MOVE_SLOT_FLAG_DISALLOWED_BONUS, 0u);

    /* Verify visibleCandidates[].priority tracks MOVE_ROCK_SMASH (1 when ON, 0 when OFF). */
    CustomBalance_SetBonusMovesEnabled(FALSE);
    EXPECT_EQ(CustomMoveEditorUi_InitForParty(1), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(A_BUTTON, 0), TRUE);
    foundRockSmash = FALSE;
    for (page = 0; page < 12u && !foundRockSmash; page++)
    {
        CustomMoveEditorUi_BuildPacket(&pkt);
        for (i = 0; i < pkt.candidateVisibleCount; i++)
        {
            if (pkt.visibleCandidates[i].move == MOVE_ROCK_SMASH)
            {
                EXPECT_EQ(pkt.visibleCandidates[i].priority, 1);
                foundRockSmash = TRUE;
                break;
            }
        }
        if (!foundRockSmash)
            EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_RIGHT, 0), TRUE);
    }
    EXPECT_EQ(foundRockSmash, TRUE);
    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    foundRockSmash = FALSE;
    for (i = 0; i < pkt.candidateVisibleCount; i++)
    {
        if (pkt.visibleCandidates[i].move == MOVE_ROCK_SMASH)
        {
            EXPECT_EQ(pkt.visibleCandidates[i].priority, 0);
            foundRockSmash = TRUE;
            break;
        }
    }
    EXPECT_EQ(foundRockSmash, TRUE);

    /* 1-button [A] replace jump on disallowed bonus slot resets empty filters and skips row-0 Forget. */
    mon = &gParties[B_TRAINER_PLAYER][2];
    origPp = (u8)GetMonData(mon, MON_DATA_PP1);
    EXPECT_EQ(CustomMoveEditorUi_InitForParty(2), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(R_BUTTON, 0), TRUE); /* Physical filter */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(A_BUTTON, 0), TRUE); /* Jump straight to legal Hidden Power */
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.pane, CUSTOM_MGBA_MOVE_PANE_CANDIDATES);
    EXPECT_EQ(pkt.activeFilter, CUSTOM_MOVE_FILTER_ALL);
    EXPECT_EQ(pkt.categoryFilter, CUSTOM_MGBA_MOVE_CAT_ALL);
    EXPECT_EQ(pkt.stabOnly, 0u);
    EXPECT_EQ(pkt.hasForgetEntry, 1u);
    EXPECT_EQ(pkt.candidateTotal, 2u);
    EXPECT_EQ(pkt.candidateCursor, 1u);
    EXPECT_EQ(pkt.visibleCandidates[1].move, MOVE_HIDDEN_POWER);
    EXPECT_EQ(pkt.statusCode, CUSTOM_MOVE_EDIT_OK);
    EXPECT_EQ(memcmp(pkt.statusUtf8, sExpectedReplacePrompt, sizeof(sExpectedReplacePrompt)), 0);
    /* Stored move/PP MUST remain untouched until user confirms replacement. */
    EXPECT_EQ(GetMonData(mon, MON_DATA_MOVE1), MOVE_POWER_SWAP);
    EXPECT_EQ(GetMonData(mon, MON_DATA_PP1), origPp);

    /* Test empty Physical filter too via DPAD_RIGHT after returning to Slots. */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(R_BUTTON, 0), TRUE);      /* Physical => 0 candidates on Unown */
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.categoryFilter, CUSTOM_MGBA_MOVE_CAT_PHYSICAL);
    EXPECT_EQ(pkt.candidateTotal, 0u);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(B_BUTTON, 0), TRUE);      /* Back to Slots */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_RIGHT, 0), TRUE);    /* Disallowed jump via DPAD_RIGHT */
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.pane, CUSTOM_MGBA_MOVE_PANE_CANDIDATES);
    EXPECT_EQ(pkt.categoryFilter, CUSTOM_MGBA_MOVE_CAT_ALL);
    EXPECT_EQ(pkt.candidateCursor, 1u);
    EXPECT_EQ(pkt.visibleCandidates[1].move, MOVE_HIDDEN_POWER);
    EXPECT_EQ(GetMonData(mon, MON_DATA_MOVE1), MOVE_POWER_SWAP);
    EXPECT_EQ(GetMonData(mon, MON_DATA_PP1), origPp);

    /* Confirming replacement with [A] replaces MOVE_POWER_SWAP and clears disallowedBonusMask. */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(A_BUTTON, 0), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.pane, CUSTOM_MGBA_MOVE_PANE_SLOTS);
    EXPECT_EQ(pkt.slots[0].move, MOVE_HIDDEN_POWER);
    EXPECT_EQ(pkt.disallowedBonusMask, 0u);
    EXPECT_EQ(pkt.slots[0].flags & CUSTOM_MGBA_MOVE_SLOT_FLAG_DISALLOWED_BONUS, 0u);

    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomBalance_SetBonusMovesEnabled(FALSE);
    CustomBalance_SetChampionsModeEnabled(TRUE);
}

TEST("CustomMoveEditorUi HPT4 enforces Champions fixed PP, hides ppBonus, and disables DPAD_LEFT PP Max")
{
    struct CustomMgbaMoveEditorPacket pkt;
    struct Pokemon *incin;

    ResetMoveUiTestState();
    incin = &gParties[B_TRAINER_PLAYER][0];
    CustomEconomy_AddBp(20);

    /* Pre-seed legacy PP Ups on Protect (slot 3) to verify non-destructive masking while Champions Mode is ON. */
    EXPECT_EQ(CustomMoveEditor_SetSlotPpBonus(incin, 3, 3), CUSTOM_MOVE_EDIT_OK);
    EXPECT_EQ(CustomMoveEditorUi_InitForParty(0), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);

    EXPECT_EQ(pkt.balanceModeMask, CUSTOM_BALANCE_MODE_MASK_CHAMPIONS);
    EXPECT_EQ(pkt.slots[0].move, MOVE_FAKE_OUT);
    EXPECT_EQ(pkt.slots[0].maxPp, 12);
    EXPECT_EQ(pkt.slots[0].ppBonus, 0);
    EXPECT_EQ(pkt.slots[3].move, MOVE_PROTECT);
    EXPECT_EQ(pkt.slots[3].maxPp, 8);
    EXPECT_EQ(pkt.slots[3].ppBonus, 0);
    EXPECT_EQ(pkt.pendingBpCost, 0);

    /* DPAD_LEFT in Slots pane stays open (TRUE) and does not modify ppBonus or bill BP. */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_LEFT, 0), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.slots[0].ppBonus, 0);
    EXPECT_EQ(pkt.pendingBpCost, 0);
    EXPECT_EQ(pkt.draftDirty, 0);

    /* Turning Champions Mode OFF exposes preserved legacy PP Ups and restores DPAD_LEFT PP Max billing. */
    CustomBalance_SetChampionsModeEnabled(FALSE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.balanceModeMask, 0u);
    EXPECT_EQ(pkt.slots[3].maxPp, 16);
    EXPECT_EQ(pkt.slots[3].ppBonus, 3);

    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_LEFT, 0), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.slots[0].ppBonus, 3);
    EXPECT_EQ(pkt.pendingBpCost, 2);
    EXPECT_EQ(pkt.draftDirty, 1);

    CustomBalance_SetChampionsModeEnabled(TRUE);
}
#endif // CUSTOM_BALANCE

TEST("CustomMoveEditorUi accelerated hold-to-scroll advances candidate cursor smoothly and clamps at list ends")
{
    struct CustomMgbaMoveEditorPacket pkt;
    u16 savedHeld = gMain.heldKeys;
    u32 frame;

    ResetMoveUiTestState();
    EXPECT_EQ(CustomMoveEditorUi_InitForParty(0), TRUE);

    /* Entering Candidates while DPAD_RIGHT is still held must suppress accidental +10 jump. */
    gMain.heldKeys = DPAD_RIGHT;
    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_RIGHT, 0), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.pane, CUSTOM_MGBA_MOVE_PANE_CANDIDATES);
    EXPECT_EQ(pkt.candidateCursor, 1u);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(0, 0), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.candidateCursor, 1u);

    /* Release DPAD_RIGHT, then hold DPAD_DOWN for 45 frames -> accelerates well past 5 rows. */
    gMain.heldKeys = 0;
    EXPECT_EQ(CustomMoveEditorUi_StepInput(0, 0), TRUE);
    gMain.heldKeys = DPAD_DOWN;
    for (frame = 0; frame < 45u; frame++)
        EXPECT_EQ(CustomMoveEditorUi_StepInput(frame == 0 ? DPAD_DOWN : 0u, 0), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_GT(pkt.candidateCursor, 8u);

    /* Continuing to hold DPAD_DOWN clamps cleanly at candidateTotal - 1 without wrapping. */
    for (frame = 0; frame < 300u; frame++)
        EXPECT_EQ(CustomMoveEditorUi_StepInput(0, 0), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.candidateCursor, (u16)(pkt.candidateTotal - 1u));

    gMain.heldKeys = savedHeld;
}

#endif // CUSTOM_MGBA_EXT && CUSTOM_MOVE_EDITOR

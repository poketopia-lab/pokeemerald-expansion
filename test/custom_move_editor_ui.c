#include "global.h"
#include "event_data.h"
#include "pokemon.h"
#include "pokemon_storage_system.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/pokemon.h"
#include "constants/species.h"
#include "custom/battle_teams.h"
#include "custom/mgba_ext.h"
#include "custom/move_editor.h"
#include "custom/move_editor_ui.h"
#include "custom/save_data.h"
#include "custom/state_editor.h"
#include "custom/state_editor_ui.h"
#include "custom/team_editor.h"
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
    EXPECT_EQ(pkt.allCandidateTotal, pkt.candidateTotal);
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

TEST("CustomMoveEditorUi Slots pane supports PP Max, Max All PP, swap, forget, and last-move guard")
{
    struct CustomMgbaMoveEditorPacket pkt;
    struct Pokemon *incin;
    struct Pokemon *smeargle;

    ResetMoveUiTestState();
    incin = &gParties[B_TRAINER_PLAYER][0];
    smeargle = &gParties[B_TRAINER_PLAYER][1];
    EXPECT_EQ(CustomMoveEditorUi_InitForParty(0), TRUE);

    /* [X] toggles slot 0 PP Max (0 -> 3 -> 0) */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_X), TRUE);
    EXPECT_EQ(CustomMoveEditor_GetSlotPpBonus(incin, 0), 3);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.slots[0].ppBonus, 3);
    EXPECT_EQ(pkt.slots[0].pp, pkt.slots[0].maxPp);
    EXPECT_EQ(pkt.statusCode, CUSTOM_MOVE_EDIT_OK);
    EXPECT_NE(pkt.statusUtf8[0], 0);

    EXPECT_EQ(CustomMoveEditorUi_StepInput(START_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomMoveEditor_GetSlotPpBonus(incin, 0), 0);

    /* SELECT maximizes PP on all 4 move slots */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(SELECT_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomMoveEditor_GetSlotPpBonus(incin, 0), 3);
    EXPECT_EQ(CustomMoveEditor_GetSlotPpBonus(incin, 1), 3);
    EXPECT_EQ(CustomMoveEditor_GetSlotPpBonus(incin, 2), 3);
    EXPECT_EQ(CustomMoveEditor_GetSlotPpBonus(incin, 3), 3);

    /* [Y] grabs slot 0, DOWN moves to slot 1, A swaps Fake Out <-> Flare Blitz */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.swapSourceSlot, 0);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_DOWN, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(GetMonData(incin, MON_DATA_MOVE1), MOVE_FLARE_BLITZ);
    EXPECT_EQ(GetMonData(incin, MON_DATA_MOVE2), MOVE_FAKE_OUT);

    /* [Y] then B cancels swap without exiting HPT4 */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(B_BUTTON, 0), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.swapSourceSlot, CUSTOM_MOVE_SWAP_NONE);

    /* [ZL] forgets slot 1 (Fake Out) and left-compacts slots 2/3 */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_ZL), TRUE);
    EXPECT_EQ(CustomMoveEditor_CountMoves(incin), 3);
    EXPECT_EQ(GetMonData(incin, MON_DATA_MOVE1), MOVE_FLARE_BLITZ);
    EXPECT_EQ(GetMonData(incin, MON_DATA_MOVE2), MOVE_PARTING_SHOT);
    EXPECT_EQ(GetMonData(incin, MON_DATA_MOVE3), MOVE_PROTECT);
    EXPECT_EQ(GetMonData(incin, MON_DATA_MOVE4), MOVE_NONE);

    /* Switch to Smeargle (slot 1, knows only Sketch) via [ZR] -> [ZL] must reject last-move deletion */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_ZR), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.species, SPECIES_SMEARGLE);
    EXPECT_EQ(pkt.sourceSlot, 1);

    EXPECT_EQ(CustomMoveEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_ZL), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.statusCode, CUSTOM_MOVE_EDIT_ERR_LAST_MOVE);
    EXPECT_NE(pkt.statusUtf8[0], 0);
    EXPECT_EQ(GetMonData(smeargle, MON_DATA_MOVE1), MOVE_SKETCH);
}

TEST("CustomMoveEditorUi Candidate pane filters, pages Smeargle Sketch pool, teaches, and rejects duplicates")
{
    struct CustomMgbaMoveEditorPacket pkt;
    struct Pokemon *smeargle;
    enum Move taughtMove;
    u16 eggCountIncin;

    ResetMoveUiTestState();
    smeargle = &gParties[B_TRAINER_PLAYER][1];
    EXPECT_EQ(CustomMoveEditorUi_InitForParty(0), TRUE);

    /* Switch Incineroar filter ALL -> EGG (L wraps 0 -> 3) and confirm Egg candidates exist */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(L_BUTTON, 0), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.activeFilter, CUSTOM_MOVE_FILTER_EGG);
    eggCountIncin = pkt.candidateTotal;
    EXPECT_GT(eggCountIncin, 0);

    /* Enter Candidates pane, locate Fake Out (already known in slot 0), try teaching to slot 1 -> duplicate error */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_DOWN, 0), TRUE); /* slotCursor = 1 */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(A_BUTTON, 0), TRUE);  /* enter Candidates */
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.pane, CUSTOM_MGBA_MOVE_PANE_CANDIDATES);

    /* Step until candidateCursor points at a move already known in another slot */
    {
        u16 steps;
        bool32 foundDup = FALSE;
        for (steps = 0; steps < eggCountIncin; steps++)
        {
            CustomMoveEditorUi_BuildPacket(&pkt);
            if (pkt.candidateVisibleCount > 0)
            {
                u16 rel = (u16)(pkt.candidateCursor - pkt.candidateScroll);
                if (rel < pkt.candidateVisibleCount
                 && pkt.visibleCandidates[rel].knownSlot < MAX_MON_MOVES
                 && pkt.visibleCandidates[rel].knownSlot != pkt.slotCursor)
                {
                    foundDup = TRUE;
                    break;
                }
            }
            EXPECT_EQ(CustomMoveEditorUi_StepInput(DPAD_DOWN, 0), TRUE);
        }
        EXPECT_EQ(foundDup, TRUE);
    }

    EXPECT_EQ(CustomMoveEditorUi_StepInput(A_BUTTON, 0), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.statusCode, CUSTOM_MOVE_EDIT_ERR_DUPLICATE_MOVE);
    EXPECT_EQ(pkt.pane, CUSTOM_MGBA_MOVE_PANE_CANDIDATES);

    /* B returns to Slots pane, then [ZR] -> Smeargle with 800+ Sketchable candidates */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(R_BUTTON, 0), TRUE); /* EGG -> ALL */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_ZR), TRUE);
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

    /* Verify immediate write-back to Smeargle slot 1 and auto-return to Slots pane */
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.pane, CUSTOM_MGBA_MOVE_PANE_SLOTS);
    EXPECT_EQ(pkt.statusCode, CUSTOM_MOVE_EDIT_OK);
    EXPECT_EQ(GetMonData(smeargle, MON_DATA_MOVE1), MOVE_SKETCH);
    EXPECT_EQ(GetMonData(smeargle, MON_DATA_MOVE2), taughtMove);

    /* Switch to Koraidon (slot 2) and verify empty EGG filter handles gracefully without crash */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_ZR), TRUE);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(L_BUTTON, 0), TRUE); /* ALL -> EGG */
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.species, SPECIES_KORAIDON);
    EXPECT_EQ(pkt.activeFilter, CUSTOM_MOVE_FILTER_EGG);
    EXPECT_EQ(pkt.candidateTotal, 0);
    EXPECT_EQ(pkt.candidateVisibleCount, 0);
    EXPECT_EQ(CustomMoveEditorUi_StepInput(A_BUTTON, 0), TRUE);
    CustomMoveEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.pane, CUSTOM_MGBA_MOVE_PANE_SLOTS); /* Stays safely on Slots when filter is empty */

    /* B exits cleanly and sends HIDE */
    EXPECT_EQ(CustomMoveEditorUi_StepInput(B_BUTTON, 0), FALSE);
    EXPECT_EQ(CustomMgbaExt_GetLastPacket()->screenId, CUSTOM_MGBA_CMD_HIDE);
}

TEST("CustomMoveEditorUi round-trips seamlessly through HPT2 -> ZL -> HPT3 -> ZR -> HPT4 -> B -> HPT3 -> B -> HPT2")
{
    static const enum Move sBoxKoraidonMoves[4] = { MOVE_COLLISION_COURSE, MOVE_PROTECT, MOVE_NONE, MOVE_NONE };
    struct CustomMgbaTeamEditorPacket teamPkt;
    struct CustomMgbaStatusEditorPacket statusPkt;
    struct CustomMgbaMoveEditorPacket movePkt;
    struct Pokemon readBack;
    enum Move chosenMove;

    ResetMoveUiTestState();
    PutMoveBoxMon(0, 0, SPECIES_KORAIDON, 50, 0, NATURE_JOLLY, ITEM_CLEAR_AMULET, sBoxKoraidonMoves);
    EXPECT_EQ(CustomBattleTeams_TryRegister(0, 0, 0, 0), TRUE);

    /* 1. Start in HPT2 Team Editor on Team 0 Slot 0 (Box 0 Pos 0: Koraidon) */
    CustomTeamEditor_Init(0);
    CustomTeamEditor_BuildPacket(&teamPkt);
    EXPECT_EQ(teamPkt.focusedMon.species, SPECIES_KORAIDON);
    EXPECT_EQ(teamPkt.focusedMon.moves[2], MOVE_NONE);

    /* 2. Press ZL in HPT2 -> opens embedded HPT3 Status Editor */
    EXPECT_EQ(CustomTeamEditor_StepInput(0, CUSTOM_MGBA_VKEY_ZL), TRUE);
    EXPECT_EQ(CustomTeamEditor_IsEditingStatus(), TRUE);
    EXPECT_EQ(CustomStateEditorUi_IsEditingMoves(), FALSE);

    /* 3. Press ZR in HPT3 -> opens embedded HPT4 Move Editor on same Box 0 Pos 0 Koraidon */
    EXPECT_EQ(CustomTeamEditor_StepInput(0, CUSTOM_MGBA_VKEY_ZR), TRUE);
    EXPECT_EQ(CustomStateEditorUi_IsEditingMoves(), TRUE);
    CustomMoveEditorUi_BuildPacket(&movePkt);
    EXPECT_EQ(movePkt.sourceKind, CUSTOM_MGBA_STATUS_SOURCE_BOX);
    EXPECT_EQ(movePkt.sourceBoxId, 0);
    EXPECT_EQ(movePkt.sourceSlot, 0);
    EXPECT_EQ(movePkt.species, SPECIES_KORAIDON);
    EXPECT_EQ(movePkt.moveCount, 2);

    /* 4. Move to empty slot 2, enter Candidates, pick first non-known move, teach & PP Max all */
    EXPECT_EQ(CustomTeamEditor_StepInput(DPAD_DOWN, 0), TRUE); /* slot 1 */
    EXPECT_EQ(CustomTeamEditor_StepInput(DPAD_DOWN, 0), TRUE); /* slot 2 (empty) */
    EXPECT_EQ(CustomTeamEditor_StepInput(A_BUTTON, 0), TRUE);  /* enter Candidates */
    CustomMoveEditorUi_BuildPacket(&movePkt);
    chosenMove = (enum Move)movePkt.visibleCandidates[0].move;
    EXPECT_NE(chosenMove, MOVE_NONE);
    EXPECT_NE(chosenMove, MOVE_COLLISION_COURSE);
    EXPECT_NE(chosenMove, MOVE_PROTECT);

    EXPECT_EQ(CustomTeamEditor_StepInput(A_BUTTON, 0), TRUE);       /* Teach into slot 2 */
    EXPECT_EQ(CustomTeamEditor_StepInput(SELECT_BUTTON, 0), TRUE);  /* Max all PP */

    /* 5. Press B -> exits HPT4 back into HPT3 with updated moves[2] reflected immediately */
    EXPECT_EQ(CustomTeamEditor_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomTeamEditor_IsEditingStatus(), TRUE);
    EXPECT_EQ(CustomStateEditorUi_IsEditingMoves(), FALSE);
    CustomStateEditorUi_BuildPacket(&statusPkt);
    EXPECT_EQ(statusPkt.moves[2], chosenMove);
    EXPECT_NE(statusPkt.statusUtf8[0], 0);

    /* 6. Press B again -> exits HPT3 back into HPT2 with updated moves[2] in focusedMon */
    EXPECT_EQ(CustomTeamEditor_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomTeamEditor_IsEditingStatus(), FALSE);
    CustomTeamEditor_BuildPacket(&teamPkt);
    EXPECT_EQ(teamPkt.focusedMon.moves[2], chosenMove);

    /* 7. Confirm backing BoxPokemon persisted both the new move and PP Max bonus */
    BoxMonToMon(&gPokemonStoragePtr->boxes[0][0], &readBack);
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

    /* Teach candidate 0 into empty slot 2, exit HPT4 with B -> returns directly to HPT2 Team pane */
    EXPECT_EQ(CustomTeamEditor_StepInput(DPAD_DOWN, 0), TRUE);
    EXPECT_EQ(CustomTeamEditor_StepInput(DPAD_DOWN, 0), TRUE);
    EXPECT_EQ(CustomTeamEditor_StepInput(A_BUTTON, 0), TRUE);
    CustomMoveEditorUi_BuildPacket(&movePkt);
    teamTaughtMove = (enum Move)movePkt.visibleCandidates[0].move;
    EXPECT_EQ(CustomTeamEditor_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomTeamEditor_StepInput(B_BUTTON, 0), TRUE);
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

    /* Teach candidate 0 into slot 2, exit HPT4 -> returns directly to HPT2 Box pane at pos 1 */
    EXPECT_EQ(CustomTeamEditor_StepInput(DPAD_DOWN, 0), TRUE);
    EXPECT_EQ(CustomTeamEditor_StepInput(DPAD_DOWN, 0), TRUE);
    EXPECT_EQ(CustomTeamEditor_StepInput(A_BUTTON, 0), TRUE);
    CustomMoveEditorUi_BuildPacket(&movePkt);
    boxTaughtMove = (enum Move)movePkt.visibleCandidates[0].move;
    EXPECT_EQ(CustomTeamEditor_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomTeamEditor_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomTeamEditor_IsEditingMoves(), FALSE);
    CustomTeamEditor_BuildPacket(&teamPkt);
    EXPECT_EQ(teamPkt.pane, CUSTOM_MGBA_EDITOR_PANE_BOX);
    EXPECT_EQ(teamPkt.boxCursor, 1);
    EXPECT_EQ(teamPkt.focusedMon.moves[2], boxTaughtMove);
}

#endif // CUSTOM_MGBA_EXT && CUSTOM_MOVE_EDITOR

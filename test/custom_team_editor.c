#include "global.h"
#include "item.h"
#include "pokemon.h"
#include "pokemon_storage_system.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/species.h"
#include "custom/battle_teams.h"
#include "custom/mgba_ext.h"
#include "custom/owned_items.h"
#include "custom/save_data.h"
#include "custom/team_editor.h"
#include "test/test.h"

#if CUSTOM_MGBA_EXT

static void PutTestBoxMon(u8 boxId, u8 pos, enum Species species, enum Item heldItem)
{
    struct Pokemon mon;

    CreateMon(&mon, species, 50, 31, OTID_STRUCT_PLAYER_ID);
    SetMonData(&mon, MON_DATA_HELD_ITEM, &heldItem);
    SetMonMoveSlot(&mon, MOVE_PROTECT, 0);
    CalculateMonStats(&mon);
    gPokemonStoragePtr->boxes[boxId][pos] = mon.box;
}

static void ResetTeamEditorTestState(void)
{
    ClearBag();
    CustomSave_InitDefaults();
    ResetPokemonStorageSystem();
    PutTestBoxMon(0, 0, SPECIES_KORAIDON, ITEM_CLEAR_AMULET);
    PutTestBoxMon(0, 1, SPECIES_FLUTTER_MANE, ITEM_FOCUS_SASH);
    PutTestBoxMon(0, 2, SPECIES_INCINEROAR, ITEM_SITRUS_BERRY);
    PutTestBoxMon(0, 3, SPECIES_RILLABOOM, ITEM_ASSAULT_VEST);
    PutTestBoxMon(0, 4, SPECIES_URSHIFU_RAPID_STRIKE, ITEM_CHOICE_SCARF);
    PutTestBoxMon(0, 5, SPECIES_AMOONGUSS, ITEM_ROCKY_HELMET);
    PutTestBoxMon(0, 6, SPECIES_KORAIDON, ITEM_LIFE_ORB); /* duplicate species for rule test */
    CustomOwnedItems_GrantItem(ITEM_CHOICE_BAND);
    CustomOwnedItems_GrantItem(ITEM_CHOICE_SPECS);
    CustomOwnedItems_GrantItem(ITEM_CLEAR_AMULET);
    CustomOwnedItems_GrantItem(ITEM_FOCUS_SASH);
}

TEST("CustomTeamEditor HPT2 packet ABI matches 464 bytes and serializes box grid and team counts")
{
    struct CustomMgbaTeamEditorPacket pkt;

    ResetTeamEditorTestState();
    CustomTeamEditor_Init(0);
    CustomTeamEditor_BuildPacket(&pkt);

    EXPECT_EQ(sizeof(struct CustomMgbaEditorTeamSlot), 12);
    EXPECT_EQ(sizeof(struct CustomMgbaEditorBoxCell), 8);
    EXPECT_EQ(sizeof(struct CustomMgbaTeamEditorPacket), 464);
    EXPECT_EQ(pkt.magic, CUSTOM_MGBA_EXT_EDITOR_PKT_MAGIC);
    EXPECT_EQ(pkt.version, CUSTOM_MGBA_EXT_ABI_VERSION);
    EXPECT_EQ(pkt.screenId, CUSTOM_MGBA_CMD_TEAM_EDITOR_V1);
    EXPECT_EQ(pkt.activeTeam, 0);
    EXPECT_EQ(pkt.pane, CUSTOM_MGBA_EDITOR_PANE_TEAM);
    EXPECT_EQ(pkt.boxOccupiedCount, 7);
    EXPECT_EQ(pkt.boxCells[0].species, SPECIES_KORAIDON);
    EXPECT_EQ(pkt.boxCells[0].heldItem, ITEM_CLEAR_AMULET);
    EXPECT_EQ(pkt.teamCounts[0], 0);
}

TEST("CustomTeamEditor registers from Box, rejects same-team duplicate, swaps via Y, and removes via SELECT")
{
    struct CustomMgbaTeamEditorPacket pkt;
    struct CustomBattleTeamSlot slot;

    ResetTeamEditorTestState();
    CustomTeamEditor_Init(0);

    /* Open Box pane with A, register Box 0 slot 0 (Koraidon) into Team 0 slot 0 */
    EXPECT_EQ(CustomTeamEditor_StepInput(A_BUTTON, 0), TRUE);
    CustomTeamEditor_BuildPacket(&pkt);
    EXPECT_EQ(pkt.pane, CUSTOM_MGBA_EDITOR_PANE_BOX);
    EXPECT_EQ(pkt.focusedMon.species, SPECIES_KORAIDON);

    EXPECT_EQ(CustomTeamEditor_StepInput(A_BUTTON, 0), TRUE);
    CustomTeamEditor_BuildPacket(&pkt);
    EXPECT_EQ(pkt.pane, CUSTOM_MGBA_EDITOR_PANE_TEAM);
    EXPECT_EQ(pkt.teamCounts[0], 1);
    EXPECT_EQ(pkt.teamSlots[0].species, SPECIES_KORAIDON);
    EXPECT_EQ(pkt.teamCursor, 1); /* auto-advanced to next empty slot */
    EXPECT((pkt.boxCells[0].flags & 2u) != 0);

    /* Try registering the exact same Box slot (0,0) into slot 1 -> rejected cleanly */
    EXPECT_EQ(CustomTeamEditor_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomTeamEditor_StepInput(A_BUTTON, 0), TRUE);
    CustomTeamEditor_BuildPacket(&pkt);
    EXPECT_EQ(pkt.pane, CUSTOM_MGBA_EDITOR_PANE_BOX);
    EXPECT_EQ(pkt.teamCounts[0], 1);

    /* Move right to Box slot 1 (Flutter Mane) and register into slot 1 */
    EXPECT_EQ(CustomTeamEditor_StepInput(DPAD_RIGHT, 0), TRUE);
    EXPECT_EQ(CustomTeamEditor_StepInput(A_BUTTON, 0), TRUE);
    CustomTeamEditor_BuildPacket(&pkt);
    EXPECT_EQ(pkt.teamCounts[0], 2);
    EXPECT_EQ(pkt.teamSlots[1].species, SPECIES_FLUTTER_MANE);

    /* Swap slot 0 and slot 1 via virtual Y */
    EXPECT_EQ(CustomTeamEditor_StepInput(DPAD_UP, 0), TRUE);   /* cursor 2 -> 1 */
    EXPECT_EQ(CustomTeamEditor_StepInput(DPAD_UP, 0), TRUE);   /* cursor 1 -> 0 */
    EXPECT_EQ(CustomTeamEditor_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);
    EXPECT_EQ(CustomTeamEditor_StepInput(DPAD_DOWN, 0), TRUE); /* cursor 0 -> 1 */
    EXPECT_EQ(CustomTeamEditor_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);

    EXPECT_EQ(CustomBattleTeams_TryGetMember(0, 0, &slot), TRUE);
    EXPECT_EQ(slot.boxPosition, 1); /* Flutter Mane now in slot 0 */
    EXPECT_EQ(CustomBattleTeams_TryGetMember(0, 1, &slot), TRUE);
    EXPECT_EQ(slot.boxPosition, 0); /* Koraidon now in slot 1 */

    /* Remove slot 1 via SELECT */
    EXPECT_EQ(CustomTeamEditor_StepInput(SELECT_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomBattleTeams_GetRegisteredCount(0), 1);
    EXPECT_EQ(CustomBattleTeams_TryGetMember(0, 1, NULL), FALSE);

    /* B exits cleanly from Team pane */
    EXPECT_EQ(CustomTeamEditor_StepInput(B_BUTTON, 0), FALSE);
}

TEST("CustomTeamEditor Held Item Override picker sets and clears overrides without mutating Box")
{
    struct CustomMgbaTeamEditorPacket pkt;
    struct CustomBattleTeamSlot slot;

    ResetTeamEditorTestState();
    EXPECT_EQ(CustomBattleTeams_TryRegister(0, 0, 0, 0), TRUE); /* Koraidon holding Clear Amulet */
    CustomTeamEditor_Init(0);

    /* Open Item Override picker via virtual X */
    EXPECT_EQ(CustomTeamEditor_StepInput(0, CUSTOM_MGBA_VKEY_X), TRUE);
    CustomTeamEditor_BuildPacket(&pkt);
    EXPECT_EQ(pkt.pane, CUSTOM_MGBA_EDITOR_PANE_ITEM_PICKER);
    EXPECT_EQ(pkt.visibleItems[0], ITEM_NONE);
    EXPECT_GE(pkt.itemTotalCount, 5); /* ITEM_NONE + 4 granted held items */

    /* Move to first non-NONE owned item and confirm with A */
    EXPECT_EQ(CustomTeamEditor_StepInput(DPAD_RIGHT, 0), TRUE);
    CustomTeamEditor_BuildPacket(&pkt);
    {
        u16 expectedItem = pkt.visibleItems[1];
        EXPECT_NE(expectedItem, ITEM_NONE);
        EXPECT_EQ(CustomTeamEditor_StepInput(A_BUTTON, 0), TRUE);
        EXPECT_EQ(CustomBattleTeams_TryGetMember(0, 0, &slot), TRUE);
        EXPECT_EQ(slot.heldItemOverride, expectedItem);
        /* Source Box Pokemon held item remains completely untouched */
        EXPECT_EQ(GetBoxMonData(&gPokemonStoragePtr->boxes[0][0], MON_DATA_HELD_ITEM), ITEM_CLEAR_AMULET);
    }

    /* Re-open via START fallback, jump back to index 0 (Clear), and confirm */
    EXPECT_EQ(CustomTeamEditor_StepInput(START_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomTeamEditor_StepInput(L_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomTeamEditor_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomBattleTeams_TryGetMember(0, 0, &slot), TRUE);
    EXPECT_EQ(slot.heldItemOverride, ITEM_NONE);

    /* Verify unified category cycling (All -> Battle -> Berries) and SELECT reset inside HPT2 picker */
    CustomOwnedItems_GrantItem(ITEM_POTION);
    CustomOwnedItems_GrantItem(ITEM_SITRUS_BERRY);
    EXPECT_EQ(CustomTeamEditor_StepInput(0, CUSTOM_MGBA_VKEY_X), TRUE);
    CustomTeamEditor_BuildPacket(&pkt);
    EXPECT_EQ(pkt.pane, CUSTOM_MGBA_EDITOR_PANE_ITEM_PICKER);
    EXPECT_EQ(pkt.itemCategory, CUSTOM_MGBA_ITEM_CAT_ALL);
    EXPECT_EQ(pkt.itemTotalCount, 7); /* ITEM_NONE + 4 battle + Potion + Sitrus Berry */

    /* [X] cycles ALL -> BATTLE (release X first so edge-trigger fires cleanly) */
    EXPECT_EQ(CustomTeamEditor_StepInput(0, 0), TRUE);
    EXPECT_EQ(CustomTeamEditor_StepInput(0, CUSTOM_MGBA_VKEY_X), TRUE);
    CustomTeamEditor_BuildPacket(&pkt);
    EXPECT_EQ(pkt.itemCategory, CUSTOM_MGBA_ITEM_CAT_BATTLE);
    EXPECT_EQ(pkt.itemTotalCount, 5); /* ITEM_NONE + 4 battle items */

    /* START cycles BATTLE -> BERRIES (only ITEM_NONE + Sitrus Berry) */
    EXPECT_EQ(CustomTeamEditor_StepInput(START_BUTTON, 0), TRUE);
    CustomTeamEditor_BuildPacket(&pkt);
    EXPECT_EQ(pkt.itemCategory, CUSTOM_MGBA_ITEM_CAT_BERRIES);
    EXPECT_EQ(pkt.itemTotalCount, 2);
    EXPECT_EQ(pkt.visibleItems[1], ITEM_SITRUS_BERRY);

    /* SELECT resets category back to ALL and snaps cursor to index 0 */
    EXPECT_EQ(CustomTeamEditor_StepInput(DPAD_RIGHT, 0), TRUE);
    EXPECT_EQ(CustomTeamEditor_StepInput(SELECT_BUTTON, 0), TRUE);
    CustomTeamEditor_BuildPacket(&pkt);
    EXPECT_EQ(pkt.itemCategory, CUSTOM_MGBA_ITEM_CAT_ALL);
    EXPECT_EQ(pkt.itemCursor, 0);
}

TEST("CustomTeamEditor maps sparse-slot Species and Item Clause violations and tracks team switches")
{
    struct CustomMgbaTeamEditorPacket pkt;

    ResetTeamEditorTestState();
    /* Leave slot 1 empty to verify sparse -> raw slot index remapping! */
    EXPECT_EQ(CustomBattleTeams_TryRegister(0, 0, 0, 0), TRUE); /* Koraidon / Clear Amulet */
    EXPECT_EQ(CustomBattleTeams_TryRegister(0, 2, 0, 1), TRUE); /* Flutter Mane / Focus Sash */
    EXPECT_EQ(CustomBattleTeams_TryRegister(0, 3, 0, 2), TRUE); /* Incineroar / Sitrus Berry */
    EXPECT_EQ(CustomBattleTeams_TryRegister(0, 4, 0, 3), TRUE); /* Rillaboom / Assault Vest */

    CustomTeamEditor_Init(0);
    CustomTeamEditor_BuildPacket(&pkt);
    EXPECT_EQ(pkt.ruleCode, 0); /* OK with 4 distinct species & items */

    /* Override slot 4 to Clear Amulet -> duplicate item between raw slots 0 and 4 */
    EXPECT_EQ(CustomBattleTeams_TrySetHeldItemOverride(0, 4, ITEM_CLEAR_AMULET), TRUE);
    CustomTeamEditor_BuildPacket(&pkt);
    EXPECT_EQ(pkt.ruleCode, 1);
    EXPECT_EQ(pkt.ruleSlotA, 0);
    EXPECT_EQ(pkt.ruleSlotB, 4);

    /* Clear override and add duplicate Koraidon (Box 0 slot 6) at raw slot 5 -> Species Clause */
    EXPECT_EQ(CustomBattleTeams_TrySetHeldItemOverride(0, 4, ITEM_NONE), TRUE);
    EXPECT_EQ(CustomBattleTeams_TryRegister(0, 5, 0, 6), TRUE);
    CustomTeamEditor_BuildPacket(&pkt);
    EXPECT_EQ(pkt.ruleCode, 2);
    EXPECT_EQ(pkt.ruleSlotA, 0);
    EXPECT_EQ(pkt.ruleSlotB, 5);

    /* Switching team with R updates activeTeam and persists lastViewedTeam */
    EXPECT_EQ(CustomTeamEditor_StepInput(R_BUTTON, 0), TRUE);
    CustomTeamEditor_BuildPacket(&pkt);
    EXPECT_EQ(pkt.activeTeam, 1);
    EXPECT_EQ(CustomBattleTeams_GetLastViewedTeam(), 1);
}

TEST("CustomTeamEditor clears stale status toasts when the Box cursor moves")
{
    struct CustomMgbaTeamEditorPacket pkt;

    ResetTeamEditorTestState();
    CustomTeamEditor_Init(0);

    // Register Box 0 slot 0, then retry the same Box slot to raise the duplicate toast.
    EXPECT_EQ(CustomTeamEditor_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomTeamEditor_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomTeamEditor_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomTeamEditor_StepInput(A_BUTTON, 0), TRUE);
    CustomTeamEditor_BuildPacket(&pkt);
    EXPECT_EQ(pkt.pane, CUSTOM_MGBA_EDITOR_PANE_BOX);
    EXPECT_NE(pkt.statusUtf8[0], 0);

    // Moving inside the Box grid clears the toast.
    EXPECT_EQ(CustomTeamEditor_StepInput(DPAD_DOWN, 0), TRUE);
    CustomTeamEditor_BuildPacket(&pkt);
    EXPECT_EQ(pkt.statusUtf8[0], 0);

    // Switching boxes with R also leaves no stale toast.
    EXPECT_EQ(CustomTeamEditor_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomTeamEditor_StepInput(R_BUTTON, 0), TRUE);
    CustomTeamEditor_BuildPacket(&pkt);
    EXPECT_EQ(pkt.statusUtf8[0], 0);
}

#endif // CUSTOM_MGBA_EXT

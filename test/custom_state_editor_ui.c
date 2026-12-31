#include "global.h"
#include "event_data.h"
#include "item.h"
#include "pokemon.h"
#include "pokemon_storage_system.h"
#include "constants/abilities.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/pokeball.h"
#include "constants/pokemon.h"
#include "constants/species.h"
#include "custom/battle_teams.h"
#include "custom/economy.h"
#include "custom/editor_session.h"
#include "custom/item_ui.h"
#include "custom/mgba_ext.h"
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

#if CUSTOM_MGBA_EXT && CUSTOM_STATE_EDITOR

static void PutPartyMon(u8 slot, enum Species species, u8 level, u8 iv, u8 abilityNum, u8 nature, enum Item item, enum Type teraType)
{
    struct Pokemon *mon = &gParties[B_TRAINER_PLAYER][slot];
    u8 tera = (u8)teraType;

    CreateMonWithIVs(mon, species, level, 0x12345678u + slot, OTID_STRUCT_PLAYER_ID, iv);
    SetMonData(mon, MON_DATA_ABILITY_NUM, &abilityNum);
    SetMonData(mon, MON_DATA_HIDDEN_NATURE, &nature);
    SetMonData(mon, MON_DATA_HELD_ITEM, &item);
    if (CustomStateEditor_CanEditTeraType(species))
        SetMonData(mon, MON_DATA_TERA_TYPE, &tera);
    SetMonMoveSlot(mon, MOVE_PROTECT, 0);
    CalculateMonStats(mon);
}

static void PutBoxMon(u8 boxId, u8 pos, enum Species species, u8 level, u8 iv, u8 abilityNum, u8 nature, enum Item item, enum Type teraType)
{
    struct Pokemon mon;
    u8 tera = (u8)teraType;

    CreateMonWithIVs(&mon, species, level, 0x23456789u + pos, OTID_STRUCT_PLAYER_ID, iv);
    SetMonData(&mon, MON_DATA_ABILITY_NUM, &abilityNum);
    SetMonData(&mon, MON_DATA_HIDDEN_NATURE, &nature);
    SetMonData(&mon, MON_DATA_HELD_ITEM, &item);
    if (CustomStateEditor_CanEditTeraType(species))
        SetMonData(&mon, MON_DATA_TERA_TYPE, &tera);
    SetMonMoveSlot(&mon, MOVE_PROTECT, 0);
    CalculateMonStats(&mon);
    gPokemonStoragePtr->boxes[boxId][pos] = mon.box;
}

static void ResetStatusUiTestState(void)
{
    if (CustomPokedexUi_IsOpen())
        CustomPokedexUi_CloseImmediate();
    ZeroPlayerPartyMons();
    CustomSave_InitDefaults();
    ResetPokemonStorageSystem();
    PutPartyMon(0, SPECIES_KORAIDON, 50, 31, 0, NATURE_JOLLY, ITEM_CLEAR_AMULET, TYPE_FIRE);
    PutPartyMon(1, SPECIES_INCINEROAR, 50, 31, 0, NATURE_ADAMANT, ITEM_SITRUS_BERRY, TYPE_GRASS);
    PutPartyMon(2, SPECIES_OGERPON_WELLSPRING, 50, 31, 0, NATURE_JOLLY, ITEM_WELLSPRING_MASK, TYPE_WATER);
    CalculatePlayerPartyCount();
}

TEST("CustomStateEditorUi HPT3 packet ABI is 464 bytes and serializes stats in UI order")
{
    struct CustomMgbaStatusEditorPacket pkt;

    ResetStatusUiTestState();
    EXPECT_EQ(sizeof(struct CustomMgbaStatusEditorPacket), 464);

    /* Reject empty slot explicitly, succeed on valid slot 0 */
    EXPECT_EQ(CustomStateEditorUi_InitForParty(5), FALSE);
    EXPECT_EQ(CustomStateEditorUi_InitForParty(0), TRUE);
    CustomStateEditorUi_BuildPacket(&pkt);

    EXPECT_EQ(pkt.magic, CUSTOM_MGBA_EXT_STATUS_PKT_MAGIC);
    EXPECT_EQ(pkt.version, CUSTOM_MGBA_EXT_ABI_VERSION);
    EXPECT_EQ(pkt.screenId, CUSTOM_MGBA_CMD_STATUS_EDITOR_V1);
    EXPECT_EQ(pkt.species, SPECIES_KORAIDON);
    EXPECT_EQ(pkt.heldItem, ITEM_CLEAR_AMULET);
    EXPECT_EQ(pkt.ability, ABILITY_ORICHALCUM_PULSE);
    EXPECT_EQ(pkt.nature, NATURE_JOLLY);
    EXPECT_EQ(pkt.level, 50);
    EXPECT_EQ(pkt.maxEditableLevel, 50);
    EXPECT_EQ(pkt.teraType, TYPE_FIRE);
    EXPECT_EQ(pkt.teraLocked, 0);
    EXPECT_EQ(pkt.genderLocked, 1); /* Koraidon is genderless */
    EXPECT_EQ(pkt.evMode, CUSTOM_EV_MODE_CHAMPIONS);
    EXPECT_EQ(pkt.evMaxPerStat, 32);
    EXPECT_EQ(pkt.evMaxTotal, 66);
    EXPECT_EQ(pkt.ivFixed, 1);
    EXPECT_EQ(pkt.levelFixed, 1);
    EXPECT_EQ(pkt.activeTab, CUSTOM_MGBA_STATUS_TAB_EV);
    EXPECT_EQ(pkt.cursorRow, 0);
    EXPECT_EQ(pkt.sourceKind, CUSTOM_MGBA_STATUS_SOURCE_PARTY);
    EXPECT_EQ(pkt.sourceSlot, 0);
    EXPECT_EQ(pkt.targetOrdinal, 1);
    EXPECT_EQ(pkt.targetTotal, 3);

    /* Confirm UI order [HP, Atk, Def, SpA, SpD, Spe] matches live struct Pokemon getters */
    EXPECT_EQ(pkt.ivs[0], 31);
    EXPECT_EQ(pkt.ivs[5], 31);
    EXPECT_EQ(pkt.stats[0], GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_MAX_HP));
    EXPECT_EQ(pkt.stats[1], GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_ATK));
    EXPECT_EQ(pkt.stats[2], GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_DEF));
    EXPECT_EQ(pkt.stats[3], GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_SPATK));
    EXPECT_EQ(pkt.stats[4], GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_SPDEF));
    EXPECT_EQ(pkt.stats[5], GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_SPEED));
}

TEST("CustomStateEditorUi Tab 0 adjusts ability points, cycles presets, enforces caps, and clears")
{
    struct CustomMgbaStatusEditorPacket pkt;
    u16 hpBefore;

    ResetStatusUiTestState();
    EXPECT_EQ(CustomStateEditorUi_InitForParty(0), TRUE);
    hpBefore = (u16)GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_MAX_HP);

    /* RIGHT adds +1 HP ability point -> flat +1 HP in Champions mode */
    EXPECT_EQ(CustomStateEditorUi_StepInput(DPAD_RIGHT, 0), TRUE);
    CustomStateEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.evs[0], 1);
    EXPECT_EQ(pkt.evTotal, 1);
    EXPECT_EQ(pkt.stats[0], hpBefore + 1);

    /* LEFT decrements back to 0; pressing LEFT again at 0 reports OUT_OF_RANGE */
    EXPECT_EQ(CustomStateEditorUi_StepInput(DPAD_LEFT, 0), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(DPAD_LEFT, 0), TRUE);
    CustomStateEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.evs[0], 0);
    EXPECT_EQ(pkt.statusCode, CUSTOM_STATE_EDIT_ERR_OUT_OF_RANGE);
    EXPECT(pkt.statusUtf8[0] != 0);

    /* Option 3: [Y] applies Preset 1: ATK/SPE/HP (H2, A32, S32, total 66) */
    EXPECT_EQ(CustomStateEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(0, 0), TRUE);
    CustomStateEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.presetIndex, CUSTOM_STAT_PRESET_ATK_SPE_HP);
    EXPECT_EQ(pkt.evs[0], 2);  /* HP */
    EXPECT_EQ(pkt.evs[1], 32); /* Atk */
    EXPECT_EQ(pkt.evs[5], 32); /* Spe */
    EXPECT_EQ(pkt.evTotal, 66);

    /* Attempting +1 HP at total 66 is rejected with TOTAL_EXCEEDED */
    EXPECT_EQ(CustomStateEditorUi_StepInput(DPAD_RIGHT, 0), TRUE);
    CustomStateEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.statusCode, CUSTOM_STATE_EDIT_ERR_TOTAL_EXCEEDED);
    EXPECT_EQ(pkt.evTotal, 66);

    /* [Y] cycles to Preset 2: SPA/SPE/HP (H2, C32, S32, total 66) */
    EXPECT_EQ(CustomStateEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(0, 0), TRUE);
    CustomStateEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.presetIndex, CUSTOM_STAT_PRESET_SPA_SPE_HP);
    EXPECT_EQ(pkt.evs[3], 32); /* SpA */
    EXPECT_EQ(pkt.evs[5], 32); /* Spe */

    /* Continuing [Y] cycles through remaining presets back to CLEAR (all 0) */
    EXPECT_EQ(CustomStateEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE); /* 3: HP/ATK */
    EXPECT_EQ(CustomStateEditorUi_StepInput(0, 0), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE); /* 4: HP/SPA */
    EXPECT_EQ(CustomStateEditorUi_StepInput(0, 0), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE); /* 5: HP/DEF */
    EXPECT_EQ(CustomStateEditorUi_StepInput(0, 0), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE); /* 0: CLEAR */
    EXPECT_EQ(CustomStateEditorUi_StepInput(0, 0), TRUE);
    CustomStateEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.evTotal, 0);
    EXPECT_EQ(pkt.presetIndex, CUSTOM_STAT_PRESET_CLEAR);
    EXPECT_EQ(pkt.stats[0], hpBefore);
}

TEST("CustomStateEditorUi Tab 1 reports IV/Lv mode locks, supports 6V/Lv50 enforce, and unlocks freely")
{
    struct CustomMgbaStatusEditorPacket pkt;
    u8 lowIv = 10;

    ResetStatusUiTestState();
    /* Create a Lv30 mon with IV 10 in HP to verify 6V & Lv50 enforce even while locked */
    PutPartyMon(0, SPECIES_KORAIDON, 30, 10, 0, NATURE_JOLLY, ITEM_CLEAR_AMULET, TYPE_FIRE);
    SetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_HP_IV, &lowIv);
    CalculateMonStats(&gParties[B_TRAINER_PLAYER][0]);

    EXPECT_EQ(CustomStateEditorUi_InitForParty(0), TRUE);
    /* R switches to Tab 1 (IV/LV) */
    EXPECT_EQ(CustomStateEditorUi_StepInput(R_BUTTON, 0), TRUE);
    CustomStateEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.activeTab, CUSTOM_MGBA_STATUS_TAB_IV_LV);
    EXPECT_EQ(pkt.cursorRow, CUSTOM_STATUS_ROW_IV_HP);

    /* While IV 31 Lock is ON, LEFT/RIGHT reject with LOCKED_BY_MODE and toast */
    EXPECT_EQ(CustomStateEditorUi_StepInput(DPAD_RIGHT, 0), TRUE);
    CustomStateEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.statusCode, CUSTOM_STATE_EDIT_ERR_LOCKED_BY_MODE);
    EXPECT(pkt.statusUtf8[0] != 0);
    EXPECT_EQ(pkt.ivs[0], 10);

    /* Option 3: [Y] on IV row enforces 6V (all 31) cleanly */
    EXPECT_EQ(CustomStateEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(0, 0), TRUE);
    CustomStateEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.statusCode, CUSTOM_STATE_EDIT_OK);
    EXPECT_EQ(pkt.ivs[0], 31);
    EXPECT_EQ(pkt.ivs[5], 31);

    /* UP wraps from row 0 to row 6 (Level); while Lv50 Lock is ON, RIGHT rejects with LOCKED_BY_MODE */
    EXPECT_EQ(CustomStateEditorUi_StepInput(DPAD_UP, 0), TRUE);
    CustomStateEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.cursorRow, CUSTOM_STATUS_ROW_LEVEL);
    EXPECT_EQ(CustomStateEditorUi_StepInput(DPAD_RIGHT, 0), TRUE);
    CustomStateEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.statusCode, CUSTOM_STATE_EDIT_ERR_LOCKED_BY_MODE);
    EXPECT_EQ(pkt.level, 30);

    /* Option 3: [Y] on Level row enforces Lv50 cleanly */
    EXPECT_EQ(CustomStateEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(0, 0), TRUE);
    CustomStateEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.statusCode, CUSTOM_STATE_EDIT_OK);
    EXPECT_EQ(pkt.level, 50);

    /* Unlock both IV and Level modes -> direct edits succeed */
    CustomStateEditor_SetIvFixedMode(FALSE);
    CustomStateEditor_SetLevelFixedMode(FALSE);

    EXPECT_EQ(CustomStateEditorUi_StepInput(DPAD_RIGHT, 0), TRUE); /* Lv 50 -> 51 */
    CustomStateEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.level, 51);
    EXPECT_EQ(pkt.levelFixed, 0);

    EXPECT_EQ(CustomStateEditorUi_StepInput(DPAD_DOWN, 0), TRUE); /* Wrap to Row 0 (HP IV) */
    EXPECT_EQ(CustomStateEditorUi_StepInput(DPAD_LEFT, 0), TRUE); /* HP IV 31 -> 30 */
    CustomStateEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.ivs[0], 30);
    EXPECT_EQ(pkt.ivFixed, 0);
}

TEST("CustomStateEditorUi Tab 2 and Tab 3 edit nature, ability, gender, ball, tera, dynamax, gmax, and friendship")
{
    struct CustomMgbaStatusEditorPacket pkt;
    u8 origGender;
    u8 origAbilitySlot;

    ResetStatusUiTestState();
    /* Start on Incineroar (slot 1: dual-gender, Blaze/Intimidate, editable Tera) */
    EXPECT_EQ(CustomStateEditorUi_InitForParty(1), TRUE);

    /* Switch to Tab 2 (TRAITS): R, R */
    EXPECT_EQ(CustomStateEditorUi_StepInput(R_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(R_BUTTON, 0), TRUE);
    CustomStateEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.activeTab, CUSTOM_MGBA_STATUS_TAB_TRAITS);
    EXPECT_EQ(pkt.nature, NATURE_ADAMANT);

    /* Row 0: Nature RIGHT steps Adamant -> Naughty */
    EXPECT_EQ(CustomStateEditorUi_StepInput(DPAD_RIGHT, 0), TRUE);
    CustomStateEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.nature, NATURE_NAUGHTY);

    /* Row 1: Ability RIGHT skips empty slot 1 on Incineroar (slot 0 Blaze -> slot 2 Intimidate) */
    origAbilitySlot = pkt.abilitySlot;
    EXPECT_EQ(CustomStateEditorUi_StepInput(DPAD_DOWN, 0), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(DPAD_RIGHT, 0), TRUE);
    CustomStateEditorUi_BuildPacket(&pkt);
    EXPECT_NE(pkt.abilitySlot, origAbilitySlot);
    EXPECT_EQ(pkt.ability, ABILITY_INTIMIDATE);

    /* Row 2: Gender toggle flips Male <-> Female preserving checksum */
    origGender = pkt.gender;
    EXPECT_EQ(CustomStateEditorUi_StepInput(DPAD_DOWN, 0), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(DPAD_RIGHT, 0), TRUE);
    CustomStateEditorUi_BuildPacket(&pkt);
    EXPECT_NE(pkt.gender, origGender);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][1], MON_DATA_SANITY_IS_BAD_EGG), FALSE);

    /* Row 3: Ball steps BALL_POKE -> BALL_GREAT */
    EXPECT_EQ(CustomStateEditorUi_StepInput(DPAD_DOWN, 0), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(DPAD_RIGHT, 0), TRUE);
    CustomStateEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.ball, BALL_GREAT);

    /* Switch to Tab 3 (GIMMICK): R */
    EXPECT_EQ(CustomStateEditorUi_StepInput(R_BUTTON, 0), TRUE);
    CustomStateEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.activeTab, CUSTOM_MGBA_STATUS_TAB_GIMMICK);
    {
        u8 prevTera = pkt.teraType;
        EXPECT_EQ(CustomStateEditorUi_StepInput(DPAD_RIGHT, 0), TRUE);
        CustomStateEditorUi_BuildPacket(&pkt);
        EXPECT_NE(pkt.teraType, prevTera);
    }

    /* Row 1: Dynamax toggles 0 -> 10 -> 0 strictly via [Y] / LEFT */
    EXPECT_EQ(CustomStateEditorUi_StepInput(DPAD_DOWN, 0), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(0, 0), TRUE);
    CustomStateEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.dynamaxLevel, 10);
    EXPECT_EQ(CustomStateEditorUi_StepInput(DPAD_LEFT, 0), TRUE);
    CustomStateEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.dynamaxLevel, 0);

    /* Row 2: Gigantamax toggles OFF -> ON */
    EXPECT_EQ(CustomStateEditorUi_StepInput(DPAD_DOWN, 0), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(DPAD_RIGHT, 0), TRUE);
    CustomStateEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.gmaxFactor, 1);

    /* Row 3: Friendship [Y] snaps to 255, then [Y] again snaps to 0 */
    EXPECT_EQ(CustomStateEditorUi_StepInput(DPAD_DOWN, 0), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(0, 0), TRUE);
    CustomStateEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.friendship, 255);
    EXPECT_EQ(CustomStateEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(0, 0), TRUE);
    CustomStateEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.friendship, 0);

    /* Commit dirty Tab 2+3 edits via B -> A */
    CustomEconomy_AddBp(100);
    EXPECT_EQ(CustomStateEditorUi_StepInput(B_BUTTON, 0), TRUE);
    CustomStateEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.billingDialog, 1);
    EXPECT_EQ(CustomStateEditorUi_StepInput(A_BUTTON, 0), FALSE);
    EXPECT_EQ(CustomMgbaExt_GetLastPacket()->screenId, CUSTOM_MGBA_CMD_HIDE);

    /* Open slot 2 (Ogerpon Wellspring) and verify species-locked Tera/Gender */
    EXPECT_EQ(CustomStateEditorUi_InitForParty(2), TRUE);
    CustomStateEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.species, SPECIES_OGERPON_WELLSPRING);
    EXPECT_EQ(pkt.teraLocked, 1);
    EXPECT_EQ(pkt.genderLocked, 1);

    /* Switch to Tab 3 (GIMMICK) row 0 (Tera) and attempt edit -> LOCKED_BY_SPECIES */
    EXPECT_EQ(CustomStateEditorUi_StepInput(L_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(DPAD_RIGHT, 0), TRUE);
    CustomStateEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.statusCode, CUSTOM_STATE_EDIT_ERR_LOCKED_BY_SPECIES);
    EXPECT_EQ(pkt.teraType, TYPE_WATER);

    /* B exits cleanly and publishes HIDE */
    EXPECT_EQ(CustomStateEditorUi_StepInput(B_BUTTON, 0), FALSE);
    EXPECT_EQ(CustomMgbaExt_GetLastPacket()->screenId, CUSTOM_MGBA_CMD_HIDE);
}

TEST("CustomStateEditorUi persists Box edits immediately and round-trips seamlessly from HPT2 Team Editor")
{
    struct CustomMgbaTeamEditorPacket teamPkt;
    struct CustomMgbaStatusEditorPacket statusPkt;
    struct Pokemon readBack;
    u16 atkBefore;

    ResetStatusUiTestState();
    PutBoxMon(0, 0, SPECIES_KORAIDON, 50, 31, 0, NATURE_ADAMANT, ITEM_CLEAR_AMULET, TYPE_FIRE);
    PutBoxMon(0, 2, SPECIES_INCINEROAR, 50, 31, 0, NATURE_CAREFUL, ITEM_SITRUS_BERRY, TYPE_GRASS);
    EXPECT_EQ(CustomBattleTeams_TryRegister(0, 1, 0, 0), TRUE);

    /* Launch HPT2 Team Editor, move cursor to Team slot 1 (Box 0 slot 0: Koraidon) */
    CustomTeamEditor_Init(0);
    EXPECT_EQ(CustomTeamEditor_StepInput(DPAD_DOWN, 0), TRUE);
    CustomTeamEditor_BuildPacket(&teamPkt);
    EXPECT_EQ(teamPkt.teamCursor, 1);
    EXPECT_EQ(teamPkt.focusedMon.species, SPECIES_KORAIDON);
    atkBefore = teamPkt.focusedMon.stats[1];

    /* Press ZL in HPT2 Team pane -> opens HPT3 bound to Box 0 slot 0 */
    EXPECT_EQ(CustomTeamEditor_StepInput(0, CUSTOM_MGBA_VKEY_ZL), TRUE);
    EXPECT_EQ(CustomTeamEditor_IsEditingStatus(), TRUE);
    CustomStateEditorUi_BuildPacket(&statusPkt);
    EXPECT_EQ(statusPkt.sourceKind, CUSTOM_MGBA_STATUS_SOURCE_BOX);
    EXPECT_EQ(statusPkt.sourceBoxId, 0);
    EXPECT_EQ(statusPkt.sourceSlot, 0);
    EXPECT_EQ(statusPkt.species, SPECIES_KORAIDON);

    /* Apply ATK/SPE preset (+32 Atk points) via [Y] and change Tera Type on Tab 3 */
    EXPECT_EQ(CustomTeamEditor_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);
    EXPECT_EQ(CustomTeamEditor_StepInput(0, 0), TRUE);
    EXPECT_EQ(CustomTeamEditor_StepInput(L_BUTTON, 0), TRUE); /* Tab 0 -> Tab 3 (GIMMICK) */
    EXPECT_EQ(CustomTeamEditor_StepInput(DPAD_RIGHT, 0), TRUE); /* Step Tera type off TYPE_FIRE */
    CustomStateEditorUi_BuildPacket(&statusPkt);
    EXPECT_NE(statusPkt.teraType, TYPE_FIRE);

    /* Confirm [B] opens commit modal when dirty, deducts 16 BP (Koraidon TOP 2.0x: EV 6 + Tera 10), commits Box 0 slot 0, and returns to HPT2 */
    CustomEconomy_AddBp(20);
    EXPECT_EQ(CustomTeamEditor_StepInput(B_BUTTON, 0), TRUE);
    CustomStateEditorUi_BuildPacket(&statusPkt);
    EXPECT_EQ(statusPkt.billingDialog, 1);
    EXPECT_EQ(statusPkt.pendingBpCost, 16);
    EXPECT_EQ(CustomTeamEditor_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomEconomy_GetBp(), 4);
    EXPECT_EQ(CustomTeamEditor_IsEditingStatus(), FALSE);
    CustomTeamEditor_BuildPacket(&teamPkt);
    EXPECT_EQ(teamPkt.pane, CUSTOM_MGBA_EDITOR_PANE_TEAM);
    EXPECT_EQ(teamPkt.teamCursor, 1);
    EXPECT_GT(teamPkt.focusedMon.stats[1], atkBefore);
    EXPECT_NE(teamPkt.teamSlots[1].teraType, TYPE_FIRE);

    /* Verify BoxPokemon in storage reflects both EV and Tera mutations directly */
    BoxMonToMon(&gPokemonStoragePtr->boxes[0][0], &readBack);
    EXPECT_EQ(GetMonData(&readBack, MON_DATA_ATK_EV), 32);
    EXPECT_EQ(GetMonData(&readBack, MON_DATA_SPEED_EV), 32);
    EXPECT_EQ(GetMonData(&readBack, MON_DATA_TERA_TYPE), teamPkt.teamSlots[1].teraType);

    /* Also test launching HPT3 from HPT2 Box pane via Option 3 [ZL] on Box 0 slot 2 (Incineroar) */
    EXPECT_EQ(CustomTeamEditor_StepInput(DPAD_RIGHT, 0), TRUE); /* TEAM -> BOX (Box 0 slot 0) */
    EXPECT_EQ(CustomTeamEditor_StepInput(DPAD_RIGHT, 0), TRUE); /* slot 1 */
    EXPECT_EQ(CustomTeamEditor_StepInput(DPAD_RIGHT, 0), TRUE); /* slot 2 (Incineroar) */
    EXPECT_EQ(CustomTeamEditor_StepInput(0, CUSTOM_MGBA_VKEY_ZL), TRUE);
    EXPECT_EQ(CustomTeamEditor_IsEditingStatus(), TRUE);
    CustomStateEditorUi_BuildPacket(&statusPkt);
    EXPECT_EQ(statusPkt.species, SPECIES_INCINEROAR);
    EXPECT_EQ(statusPkt.sourceBoxId, 0);
    EXPECT_EQ(statusPkt.sourceSlot, 2);
    EXPECT_EQ(CustomTeamEditor_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomTeamEditor_IsEditingStatus(), FALSE);
    CustomTeamEditor_BuildPacket(&teamPkt);
    EXPECT_EQ(teamPkt.pane, CUSTOM_MGBA_EDITOR_PANE_BOX);
    EXPECT_EQ(teamPkt.boxCursor, 2);

    /* Verify ScriptLaunch bypasses safely on stock mGBA */
    gSpecialVar_Result = TRUE;
    CustomStateEditorUi_ScriptLaunch(NULL);
    EXPECT_EQ(gSpecialVar_Result, FALSE);
}

TEST("CustomStateEditorUi Held Item Picker uses shared HPTM via SELECT/Tab2 and ON/OFF ownership modes")
{
    struct CustomMgbaStatusEditorPacket pkt;
    struct CustomMgbaItemUiPacket itemPkt;
    struct Pokemon *koraidon;

    ClearBag();
    ResetStatusUiTestState();
    koraidon = &gParties[B_TRAINER_PLAYER][0];
    CustomSave_SetOwnedItemsMode(CUSTOM_OWNED_ITEMS_MODE_ON);
    CustomOwnedItems_GrantItem(ITEM_CLEAR_AMULET);
    CustomOwnedItems_GrantItem(ITEM_LIFE_ORB);
    CustomOwnedItems_GrantItem(ITEM_SITRUS_BERRY);
    CustomOwnedItems_GrantItem(ITEM_POTION);

    /* 1. Option 3: Open shared HPTM [道具] directly from Tab 0 via [SELECT] */
    EXPECT_EQ(CustomStateEditorUi_InitForParty(0), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(SELECT_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomStateEditorUi_IsItemPickerActive(), TRUE);
    CustomItemUi_BuildPacket(&itemPkt);
    EXPECT_EQ(itemPkt.mode, CUSTOM_MGBA_ITEM_UI_MODE_EQUIP);
    EXPECT_EQ(itemPkt.category, CUSTOM_ITEM_UI_EQUIP_CAT_ALL);
    EXPECT_EQ(itemPkt.totalCount, 5u); /* ITEM_NONE + 4 granted */
    EXPECT_EQ(itemPkt.rows[0].itemOrShopId, ITEM_NONE);

    /* L/R switch HPTM categories ALL -> GENERAL -> BERRY, equip Sitrus Berry, return to HPT3 via [ZL] */
    EXPECT_EQ(CustomStateEditorUi_StepInput(R_BUTTON, 0), TRUE);
    CustomItemUi_BuildPacket(&itemPkt);
    EXPECT_EQ(itemPkt.category, CUSTOM_ITEM_UI_EQUIP_CAT_GENERAL);
    EXPECT_EQ(itemPkt.totalCount, 3u); /* ITEM_NONE + Clear Amulet + Life Orb */

    EXPECT_EQ(CustomStateEditorUi_StepInput(R_BUTTON, 0), TRUE);
    CustomItemUi_BuildPacket(&itemPkt);
    EXPECT_EQ(itemPkt.category, CUSTOM_ITEM_UI_EQUIP_CAT_BERRY);
    EXPECT_EQ(itemPkt.totalCount, 2u); /* ITEM_NONE + Sitrus Berry */
    EXPECT_EQ(itemPkt.rows[1].itemOrShopId, ITEM_SITRUS_BERRY);

    EXPECT_EQ(CustomStateEditorUi_StepInput(DPAD_DOWN, 0), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(GetMonData(koraidon, MON_DATA_HELD_ITEM), ITEM_SITRUS_BERRY);
    EXPECT_EQ(CountTotalItemQuantityInBag(ITEM_CLEAR_AMULET), 0); /* Managed mode never duplicates into physical bag */
    EXPECT_EQ(CountTotalItemQuantityInBag(ITEM_SITRUS_BERRY), 0);

    /* Option 3: [ZL] flips back from HPTM [道具] to HPT3 [能力] */
    EXPECT_EQ(CustomStateEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_ZL), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(0, 0), TRUE);
    EXPECT_EQ(CustomStateEditorUi_IsItemPickerActive(), FALSE);

    /* 2. Switch to Tab 2 Row 4 (Held Item): [Y] quick-removes held item cleanly */
    EXPECT_EQ(CustomStateEditorUi_StepInput(R_BUTTON, 0), TRUE); /* Tab 1 */
    EXPECT_EQ(CustomStateEditorUi_StepInput(R_BUTTON, 0), TRUE); /* Tab 2 */
    EXPECT_EQ(CustomStateEditorUi_StepInput(DPAD_UP, 0), TRUE);  /* Wrap row 0 -> row 4 (HELD_ITEM) */
    CustomStateEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.cursorRow, CUSTOM_STATUS_ROW_HELD_ITEM);

    EXPECT_EQ(CustomStateEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(0, 0), TRUE);
    EXPECT_EQ(GetMonData(koraidon, MON_DATA_HELD_ITEM), ITEM_NONE);
    EXPECT_EQ(CountTotalItemQuantityInBag(ITEM_SITRUS_BERRY), 0);

    /* 3. Switch to Vanilla mode OFF: picker reads SaveBlock1.bag and swaps safely */
    CustomSave_SetOwnedItemsMode(CUSTOM_OWNED_ITEMS_MODE_OFF);
    /* Empty bag + no held item rejects opening picker cleanly */
    EXPECT_EQ(CustomStateEditorUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomStateEditorUi_IsItemPickerActive(), FALSE);
    CustomStateEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.statusCode, CUSTOM_STATE_EDIT_ERR_OUT_OF_RANGE);

    /* Add Choice Scarf to bag -> open HPTM from Row 4 via A -> equip consumes 1 copy from bag */
    EXPECT_EQ(AddBagItem(ITEM_CHOICE_SCARF, 1), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomStateEditorUi_IsItemPickerActive(), TRUE);
    CustomItemUi_BuildPacket(&itemPkt);
    EXPECT_EQ(itemPkt.totalCount, 2u);
    EXPECT_EQ(itemPkt.rows[1].itemOrShopId, ITEM_CHOICE_SCARF);

    EXPECT_EQ(CustomStateEditorUi_StepInput(DPAD_DOWN, 0), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(GetMonData(koraidon, MON_DATA_HELD_ITEM), ITEM_CHOICE_SCARF);
    EXPECT_EQ(CheckBagHasItem(ITEM_CHOICE_SCARF, 1), FALSE);

    /* Flip back to HPT3 via [ZL] and remove via [Y] -> returns Choice Scarf back to SaveBlock1.bag */
    EXPECT_EQ(CustomStateEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_ZL), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(0, 0), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(0, 0), TRUE);
    EXPECT_EQ(GetMonData(koraidon, MON_DATA_HELD_ITEM), ITEM_NONE);
    EXPECT_EQ(CheckBagHasItem(ITEM_CHOICE_SCARF, 1), TRUE);
}

TEST("CustomStateEditorUi bills diff BP only on commit, reverts to 0 BP, blocks insufficient BP, restores on cancel, and honors free flags")
{
    struct CustomMgbaStatusEditorPacket pkt;
    struct Pokemon *incin;
    u8 origNature;
    u8 origTera;

    ResetStatusUiTestState();
    incin = &gParties[B_TRAINER_PLAYER][1];
    origNature = (u8)GetMonData(incin, MON_DATA_HIDDEN_NATURE);
    origTera = (u8)GetMonData(incin, MON_DATA_TERA_TYPE);

    /* Start with 8 BP balance (Incineroar HIGH 1.5x: enough for EV 5 BP, NOT enough for EV 5 + Nature 5 = 10 BP) */
    CustomEconomy_AddBp(8);
    EXPECT_EQ(CustomStateEditorUi_InitForParty(1), TRUE);
    CustomStateEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.draftDirty, 0);
    EXPECT_EQ(pkt.pendingBpCost, 0);
    EXPECT_EQ(pkt.playerBp, 8);

    /* 1. Mutate EVs (+5 BP) -> backing mon stays untouched while draft updates live */
    EXPECT_EQ(CustomStateEditorUi_StepInput(DPAD_RIGHT, 0), TRUE);
    EXPECT_EQ(CustomStateEditorUi_IsDraftDirty(), TRUE);
    EXPECT_EQ(CustomStateEditorUi_ComputePendingBpCost(), 5);
    EXPECT_EQ(GetMonData(incin, MON_DATA_HP_EV), 0); /* Backing mon NOT mutated yet */

    /* Revert EV back to 0 -> cost drops to 0 BP and draft becomes clean */
    EXPECT_EQ(CustomStateEditorUi_StepInput(DPAD_LEFT, 0), TRUE);
    EXPECT_EQ(CustomStateEditorUi_IsDraftDirty(), FALSE);
    EXPECT_EQ(CustomStateEditorUi_ComputePendingBpCost(), 0);

    /* 2. Apply EV preset (5 BP) via [Y] + change Nature (5 BP) = 10 BP (> 8 BP balance) */
    EXPECT_EQ(CustomStateEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE); /* AS preset */
    EXPECT_EQ(CustomStateEditorUi_StepInput(0, 0), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(R_BUTTON, 0), TRUE);     /* Tab 1 */
    EXPECT_EQ(CustomStateEditorUi_StepInput(R_BUTTON, 0), TRUE);     /* Tab 2 (Nature row 0) */
    EXPECT_EQ(CustomStateEditorUi_StepInput(DPAD_RIGHT, 0), TRUE);   /* Nature changed */
    CustomStateEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.draftDirty, 1);
    EXPECT_EQ(pkt.pendingBpCost, 10);
    EXPECT_EQ(pkt.evs[1], 32);
    EXPECT_NE(pkt.nature, origNature);
    EXPECT_EQ(GetMonData(incin, MON_DATA_ATK_EV), 0);
    EXPECT_EQ(GetMonData(incin, MON_DATA_HIDDEN_NATURE), origNature);

    /* 3. Press B -> opens billing modal; B again returns to editor without losing draft or BP */
    EXPECT_EQ(CustomStateEditorUi_StepInput(B_BUTTON, 0), TRUE);
    CustomStateEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.billingDialog, 1);
    EXPECT_EQ(pkt.billingCursor, 0);
    EXPECT_EQ(CustomStateEditorUi_StepInput(B_BUTTON, 0), TRUE);
    CustomStateEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.billingDialog, 0);
    EXPECT_EQ(pkt.draftDirty, 1);
    EXPECT_EQ(pkt.pendingBpCost, 10);

    /* 4. Press B -> A (Commit) with 8 BP < 10 BP: blocks cleanly, keeps draft, shows shortfall */
    EXPECT_EQ(CustomStateEditorUi_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(A_BUTTON, 0), TRUE); /* stays open! */
    CustomStateEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.billingDialog, 0);
    EXPECT_EQ(pkt.statusCode, CUSTOM_STATE_EDIT_ERR_INSUFFICIENT_BP);
    EXPECT_NE(pkt.statusUtf8[0], 0);
    EXPECT_EQ(pkt.draftDirty, 1);
    EXPECT_EQ(pkt.evs[1], 32); /* Draft NOT discarded */
    EXPECT_EQ(CustomEconomy_GetBp(), 8);
    EXPECT_EQ(GetMonData(incin, MON_DATA_ATK_EV), 0);

    /* 5. Press B -> RIGHT (cursor 1: Discard) -> A: restores snapshot, 0 BP deducted, exits */
    EXPECT_EQ(CustomStateEditorUi_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(DPAD_RIGHT, 0), TRUE);
    CustomStateEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.billingCursor, 1);
    EXPECT_EQ(CustomStateEditorUi_StepInput(A_BUTTON, 0), FALSE);
    EXPECT_EQ(CustomEconomy_GetBp(), 8);
    EXPECT_EQ(GetMonData(incin, MON_DATA_ATK_EV), 0);
    EXPECT_EQ(GetMonData(incin, MON_DATA_HIDDEN_NATURE), origNature);

    /* 6. Re-open, edit EVs (5 BP) via [Y] with 8 BP balance -> B -> A commits & deducts 5 BP (8 -> 3) */
    EXPECT_EQ(CustomStateEditorUi_InitForParty(1), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE); /* AS preset (5 BP) */
    EXPECT_EQ(CustomStateEditorUi_StepInput(0, 0), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(A_BUTTON, 0), FALSE);
    EXPECT_EQ(CustomEconomy_GetBp(), 3);
    EXPECT_EQ(GetMonData(incin, MON_DATA_ATK_EV), 32);
    EXPECT_EQ(GetMonData(incin, MON_DATA_SPEED_EV), 32);

    /* 7. STATE_EDIT_FREE (bit 18) makes Tera (8 BP raw) free (0 BP) even with 3 BP balance */
    CustomEconomy_SetCategoryFreeFlag(CUSTOM_ECON_CAT_STATE_EDIT, TRUE);
    EXPECT_EQ(CustomStateEditorUi_InitForParty(1), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(L_BUTTON, 0), TRUE);   /* Tab 3 (Tera row 0) */
    EXPECT_EQ(CustomStateEditorUi_StepInput(DPAD_RIGHT, 0), TRUE); /* Change Tera (8 BP raw) */
    CustomStateEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.rawBpCost, 8);
    EXPECT_EQ(pkt.pendingBpCost, 0);
    EXPECT_EQ(pkt.editFreeFlag, 1);
    EXPECT_EQ(CustomStateEditorUi_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(A_BUTTON, 0), FALSE);
    EXPECT_EQ(CustomEconomy_GetBp(), 3);
    EXPECT_NE(GetMonData(incin, MON_DATA_TERA_TYPE), origTera);
    CustomEconomy_SetCategoryFreeFlag(CUSTOM_ECON_CAT_STATE_EDIT, FALSE);
}

#if CUSTOM_BALANCE
TEST("CustomStateEditorUi HPT3 syncs balanceModeMask for OFF, 0x0F, and 0x1F")
{
    struct CustomMgbaStatusEditorPacket pkt;

    ResetStatusUiTestState();
    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomBalance_SetBonusMovesEnabled(FALSE);
    EXPECT_EQ(CustomStateEditorUi_InitForParty(0), TRUE);
    CustomStateEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.balanceModeMask, CUSTOM_BALANCE_MODE_MASK_CHAMPIONS);

    CustomBalance_SetChampionsModeEnabled(FALSE);
    CustomStateEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.balanceModeMask, 0u);

    CustomBalance_SetBalanceModeEnabled(TRUE);
    CustomStateEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.balanceModeMask, 0x0Fu);

    CustomBalance_SetBonusMovesEnabled(TRUE);
    CustomStateEditorUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.balanceModeMask, 0x1Fu);

    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomBalance_SetBonusMovesEnabled(FALSE);
    CustomBalance_SetChampionsModeEnabled(TRUE);
}
#endif // CUSTOM_BALANCE

TEST("CustomEditorSession marks Auto-Save flags on EV/Move commit and held-item swap")
{
    u16 itemLeftovers = ITEM_LEFTOVERS;
    u16 itemSash = ITEM_FOCUS_SASH;

    ResetStatusUiTestState();
    CustomSave_SetAutosaveEnabled(TRUE);
    CustomEditorSession_ClearAutosaveFlags();

    /* Opening and closing without edits must NOT arm Auto-Save. */
    EXPECT_EQ(CustomStateEditorUi_InitForParty(0), TRUE);
    EXPECT_EQ(CustomEditorSession_NeedsAutosave(), FALSE);
    EXPECT_EQ(CustomEditorSession_NeedsCommitAutosave(), FALSE);

    /* Syncing a new held item marks exit Auto-Save (without commit flag). */
    CustomEditorSession_SyncHeldItem(itemLeftovers);
    EXPECT_EQ(CustomEditorSession_NeedsAutosave(), TRUE);
    EXPECT_EQ(CustomEditorSession_NeedsCommitAutosave(), FALSE);
    CustomEditorSession_ClearAutosaveFlags();

    /* Re-syncing the exact same held item must NOT re-arm Auto-Save. */
    CustomEditorSession_SyncHeldItem(itemLeftovers);
    EXPECT_EQ(CustomEditorSession_NeedsAutosave(), FALSE);

    /* Swapping to a different held item arms Auto-Save, while Autosave OFF suppresses reporting TRUE. */
    CustomEditorSession_SyncHeldItem(itemSash);
    EXPECT_EQ(CustomEditorSession_NeedsAutosave(), TRUE);
    CustomSave_SetAutosaveEnabled(FALSE);
    EXPECT_EQ(CustomEditorSession_NeedsAutosave(), FALSE);
    CustomSave_SetAutosaveEnabled(TRUE);
    CustomEditorSession_ClearAutosaveFlags();

    /* Committing a dirty EV change marks batched exit Auto-Save (no mid-session commit Flash pause). */
    CustomEconomy_SetCategoryFreeFlag(CUSTOM_ECON_CAT_STATE_EDIT, TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(DPAD_RIGHT, 0), TRUE);
    EXPECT_EQ(CustomStateEditorUi_TryCommit(NULL), CUSTOM_STATE_EDIT_OK);
    EXPECT_EQ(CustomEditorSession_NeedsAutosave(), TRUE);
    EXPECT_EQ(CustomEditorSession_NeedsCommitAutosave(), FALSE);
    EXPECT_EQ(CustomSave_IsAutosaveDirty(), TRUE);
    CustomEditorSession_ClearAutosaveFlags();
    EXPECT_EQ(CustomEditorSession_NeedsAutosave(), FALSE);
    EXPECT_EQ(CustomSave_IsAutosaveDirty(), FALSE);
    CustomEconomy_SetCategoryFreeFlag(CUSTOM_ECON_CAT_STATE_EDIT, FALSE);
}

TEST("CustomStateEditorUi scales functional edit BP by species rank band while keeping cosmetic edits 1 BP")
{
    static const enum Species sBandSpecies[4] = {
        SPECIES_LEDIAN,     /* E  -> LOW  (0.5x): EV=2, Nature=2, Ball=1 => 5 BP */
        SPECIES_CHARIZARD,  /* C  -> MID  (1.0x): EV=3, Nature=3, Ball=1 => 7 BP */
        SPECIES_INCINEROAR, /* S  -> HIGH (1.5x): EV=5, Nature=5, Ball=1 => 11 BP */
        SPECIES_KORAIDON,   /* EX -> TOP  (2.0x): EV=6, Nature=6, Ball=1 => 13 BP */
    };
    static const u16 sExpectedEvBp[4] = { 2u, 3u, 5u, 6u };
    static const u16 sExpectedEvNatureBp[4] = { 4u, 6u, 10u, 12u };
    static const u16 sExpectedWithBallBp[4] = { 5u, 7u, 11u, 13u };
    u32 i;

    for (i = 0; i < 4u; i++)
    {
        struct CustomMgbaStatusEditorPacket pkt;

        ResetStatusUiTestState();
        PutPartyMon(0, sBandSpecies[i], 50, 31, 0, NATURE_JOLLY, ITEM_NONE, TYPE_NORMAL);
        CustomEconomy_AddBp(100);
        EXPECT_EQ(CustomStateEditorUi_InitForParty(0), TRUE);

        /* Adjust HP EV (+1 EV spread edit). */
        EXPECT_EQ(CustomStateEditorUi_StepInput(DPAD_RIGHT, 0), TRUE);
        CustomStateEditorUi_BuildPacket(&pkt);
        EXPECT_EQ(pkt.pendingBpCost, sExpectedEvBp[i]);

        /* Switch to Tab 2 (TRAITS) and change Nature. */
        EXPECT_EQ(CustomStateEditorUi_StepInput(R_BUTTON, 0), TRUE);
        EXPECT_EQ(CustomStateEditorUi_StepInput(R_BUTTON, 0), TRUE);
        EXPECT_EQ(CustomStateEditorUi_StepInput(DPAD_RIGHT, 0), TRUE);
        CustomStateEditorUi_BuildPacket(&pkt);
        EXPECT_EQ(pkt.pendingBpCost, sExpectedEvNatureBp[i]);

        /* Move to Ball row (row 3 on Tab 2) and change Ball: always +1 BP regardless of rank band. */
        EXPECT_EQ(CustomStateEditorUi_StepInput(DPAD_DOWN, 0), TRUE);
        EXPECT_EQ(CustomStateEditorUi_StepInput(DPAD_DOWN, 0), TRUE);
        EXPECT_EQ(CustomStateEditorUi_StepInput(DPAD_DOWN, 0), TRUE);
        EXPECT_EQ(CustomStateEditorUi_StepInput(DPAD_RIGHT, 0), TRUE);
        CustomStateEditorUi_BuildPacket(&pkt);
        EXPECT_EQ(pkt.pendingBpCost, sExpectedWithBallBp[i]);
    }
}

#endif // CUSTOM_MGBA_EXT && CUSTOM_STATE_EDITOR

#include "global.h"
#include "config/general.h"
#include "custom/balance.h"
#include "custom/battle_rules.h"
#include "custom/battle_ui.h"
#include "custom/economy.h"
#include "custom/field_qol.h"
#include "custom/option_menu.h"
#include "custom/passive.h"
#include "custom/save_data.h"
#include "custom/state_editor.h"
#include "custom/team_preview.h"
#include "event_data.h"
#include "pokemon.h"
#include "text.h"
#include "text_window.h"
#include "constants/battle.h"
#include "constants/flags.h"
#include "constants/species.h"
#include "test/test.h"

static void ResetOptionTestState(void)
{
    gSaveBlock2Ptr->optionsTextSpeed = OPTIONS_TEXT_SPEED_MID;
    gSaveBlock2Ptr->optionsBattleSceneOff = FALSE;
    gSaveBlock2Ptr->optionsBattleStyle = OPTIONS_BATTLE_STYLE_SHIFT;
    gSaveBlock2Ptr->optionsSound = OPTIONS_SOUND_MONO;
    gSaveBlock2Ptr->optionsButtonMode = OPTIONS_BUTTON_MODE_NORMAL;
    gSaveBlock2Ptr->optionsWindowFrameType = 0;
    FlagClear(FLAG_NO_ENCOUNTER);
    CustomSave_InitDefaults();
}

TEST("CustomOptionMenu registry exposes GAME, UI, RULE, BOOST, and ALL categories with trailing close row")
{
    u8 allCount = CustomOptionMenu_GetVisibleCount(CUSTOM_OPTION_CAT_ALL);
    u8 gameCount = CustomOptionMenu_GetVisibleCount(CUSTOM_OPTION_CAT_GAME);
    u8 uiCount = CustomOptionMenu_GetVisibleCount(CUSTOM_OPTION_CAT_UI);
    u8 ruleCount = CustomOptionMenu_GetVisibleCount(CUSTOM_OPTION_CAT_RULE);
    u8 boostCount = CustomOptionMenu_GetVisibleCount(CUSTOM_OPTION_CAT_BOOST);
    u8 i;

    EXPECT_EQ(CUSTOM_OPTION_MENU, TRUE);
    EXPECT_EQ(allCount, CUSTOM_OPT_COUNT);
    EXPECT_EQ(CUSTOM_OPT_COUNT, 37);
    EXPECT_EQ(gameCount, 6);   /* 5 vanilla SaveBlock2 options + SAVE & EXIT */
    EXPECT_EQ(uiCount, 8);     /* 7 everyday Poketopia play/UI options + SAVE & EXIT */
    EXPECT_EQ(ruleCount, 9);   /* 8 competitive regulation & balance options + SAVE & EXIT */
    EXPECT_EQ(boostCount, 17); /* 16 boost/freebie/unlock/assist/convenience options + SAVE & EXIT */
    EXPECT_EQ((u8)(gameCount - 1u + uiCount - 1u + ruleCount - 1u + boostCount - 1u + 1u), allCount);
    EXPECT_EQ(CustomOptionMenu_GetVisibleCount(CUSTOM_OPTION_CAT_COUNT), 0);

    for (i = 0; i < allCount; i++)
    {
        const struct CustomOptionEntry *entry = CustomOptionMenu_GetEntryAt(CUSTOM_OPTION_CAT_ALL, i);
        EXPECT(entry != NULL);
        EXPECT(entry->label != NULL);
        EXPECT(entry->description != NULL);
    }

    EXPECT_EQ(CustomOptionMenu_GetEntryAt(CUSTOM_OPTION_CAT_ALL, allCount - 1)->id, CUSTOM_OPT_CLOSE);
    EXPECT_EQ(CustomOptionMenu_GetEntryAt(CUSTOM_OPTION_CAT_GAME, gameCount - 1)->id, CUSTOM_OPT_CLOSE);
    EXPECT_EQ(CustomOptionMenu_GetEntryAt(CUSTOM_OPTION_CAT_UI, uiCount - 1)->id, CUSTOM_OPT_CLOSE);
    EXPECT_EQ(CustomOptionMenu_GetEntryAt(CUSTOM_OPTION_CAT_RULE, ruleCount - 1)->id, CUSTOM_OPT_CLOSE);
    EXPECT_EQ(CustomOptionMenu_GetEntryAt(CUSTOM_OPTION_CAT_BOOST, boostCount - 1)->id, CUSTOM_OPT_CLOSE);
    EXPECT(CustomOptionMenu_GetEntryAt(CUSTOM_OPTION_CAT_ALL, allCount) == NULL);
}

TEST("CustomOptionMenu vertical scroll tracks cursor, clamps viewport, and wraps cleanly")
{
    s16 cursor = 0;
    s16 scroll = 0;
    u8 step;

    /* Stepping down within the first 6 visible rows keeps scroll at 0 */
    for (step = 0; step < 5; step++)
    {
        CustomOptionMenu_MoveCursor(&cursor, &scroll, 11, CUSTOM_OPTION_VISIBLE_ROWS, 1);
        EXPECT_EQ(cursor, step + 1);
        EXPECT_EQ(scroll, 0);
    }

    /* Stepping past row 5 scrolls the viewport row by row down to bottom (cursor 10, scroll 5) */
    for (step = 0; step < 5; step++)
    {
        CustomOptionMenu_MoveCursor(&cursor, &scroll, 11, CUSTOM_OPTION_VISIBLE_ROWS, 1);
        EXPECT_EQ(cursor, 6 + step);
        EXPECT_EQ(scroll, 1 + step);
    }

    /* Wrap from bottom back to top resets scroll to 0 */
    CustomOptionMenu_MoveCursor(&cursor, &scroll, 11, CUSTOM_OPTION_VISIBLE_ROWS, 1);
    EXPECT_EQ(cursor, 0);
    EXPECT_EQ(scroll, 0);

    /* Wrap from top to bottom jumps scroll to bottom (11 - 6 = 5) */
    CustomOptionMenu_MoveCursor(&cursor, &scroll, 11, CUSTOM_OPTION_VISIBLE_ROWS, -1);
    EXPECT_EQ(cursor, 10);
    EXPECT_EQ(scroll, 5);

    /* Stepping up inside visible window keeps scroll at 5 until leaving top visible row */
    for (step = 0; step < 5; step++)
    {
        CustomOptionMenu_MoveCursor(&cursor, &scroll, 11, CUSTOM_OPTION_VISIBLE_ROWS, -1);
        EXPECT_EQ(cursor, 9 - step);
        EXPECT_EQ(scroll, 5);
    }
    CustomOptionMenu_MoveCursor(&cursor, &scroll, 11, CUSTOM_OPTION_VISIBLE_ROWS, -1);
    EXPECT_EQ(cursor, 4);
    EXPECT_EQ(scroll, 4);

    /* Short category (5 items < 6 visible rows) never scrolls past 0 */
    cursor = 0;
    scroll = 3;
    CustomOptionMenu_MoveCursor(&cursor, &scroll, 5, CUSTOM_OPTION_VISIBLE_ROWS, -1);
    EXPECT_EQ(cursor, 4);
    EXPECT_EQ(scroll, 0);
}

TEST("CustomOptionMenu StepChoice wraps across binary, 4-way, and 20-way options")
{
    EXPECT_EQ(CustomOptionMenu_StepChoice(0, 2, 1), 1);
    EXPECT_EQ(CustomOptionMenu_StepChoice(1, 2, 1), 0);
    EXPECT_EQ(CustomOptionMenu_StepChoice(0, 2, -1), 1);

    EXPECT_EQ(CustomOptionMenu_StepChoice(OPTIONS_TEXT_SPEED_FAST, 4, 1), OPTIONS_TEXT_SPEED_INSTANT);
    EXPECT_EQ(CustomOptionMenu_StepChoice(OPTIONS_TEXT_SPEED_INSTANT, 4, 1), OPTIONS_TEXT_SPEED_SLOW);
    EXPECT_EQ(CustomOptionMenu_StepChoice(OPTIONS_TEXT_SPEED_SLOW, 4, -1), OPTIONS_TEXT_SPEED_INSTANT);

    EXPECT_EQ(CustomOptionMenu_StepChoice(0, WINDOW_FRAMES_COUNT, -1), WINDOW_FRAMES_COUNT - 1);
    EXPECT_EQ(CustomOptionMenu_StepChoice(WINDOW_FRAMES_COUNT - 1, WINDOW_FRAMES_COUNT, 1), 0);
    EXPECT_EQ(CustomOptionMenu_StepChoice(0, 0, 1), 0);
}

TEST("CustomOptionMenu loads and commits all 29 options including INSTANT text speed and CustomSave flags")
{
    struct CustomOptionDraft draft;
    struct CustomOptionDraft reloaded;

    ResetOptionTestState();
    CustomOptionMenu_LoadDraft(&draft);

    /* Verify initial defaults */
    EXPECT_EQ(draft.textSpeed, OPTIONS_TEXT_SPEED_MID);
    EXPECT_EQ(draft.battleSceneOff, 0);
    EXPECT_EQ(draft.sound, OPTIONS_SOUND_MONO);
    EXPECT_EQ(draft.buttonMode, OPTIONS_BUTTON_MODE_NORMAL);
    EXPECT_EQ(draft.windowFrameType, 0);
    EXPECT_EQ(draft.teamPreviewEnabled, TRUE);
    EXPECT_EQ(draft.trainerAftercare, TRUE);
    EXPECT_EQ(draft.noEncounter, FALSE);
    EXPECT_EQ(draft.ownedItemsMode, CUSTOM_OWNED_ITEMS_MODE_ON);
    EXPECT_EQ(draft.evMode, CUSTOM_EV_MODE_CHAMPIONS);
    EXPECT_EQ(draft.ivFixed, TRUE);
    EXPECT_EQ(draft.levelFixed, TRUE);
    EXPECT_EQ(draft.colosseumSandbox, FALSE);
    EXPECT_EQ(draft.homeFullMenu, FALSE);
    EXPECT_EQ(draft.battleBagEnabled, FALSE);
    EXPECT_EQ(draft.affectionAssist, FALSE);
    EXPECT_EQ(draft.shiftAssist, FALSE);
    EXPECT_EQ(draft.surrenderMode, CUSTOM_SURRENDER_MODE_DIALOG);
    EXPECT_EQ(draft.scoutFree, FALSE);
    EXPECT_EQ(draft.moveEditFree, FALSE);
    EXPECT_EQ(draft.stateEditFree, FALSE);
    EXPECT_EQ(draft.itemPackFree, FALSE);
    EXPECT_EQ(draft.championsMode, TRUE);
    EXPECT_EQ(draft.balanceStatsTypes, FALSE);
    EXPECT_EQ(draft.balanceAbilities, FALSE);
    EXPECT_EQ(draft.balanceItems, FALSE);
    EXPECT_EQ(draft.balanceMoves, FALSE);
    EXPECT_EQ(draft.bonusMoves, FALSE);
    EXPECT_EQ(draft.passiveAbility, FALSE);
    EXPECT_EQ(draft.battleTimerEnabled, TRUE);

    /* Verify uniform ON=0 / OFF=1 choice adapter */
    EXPECT_EQ(CustomOptionMenu_GetDraftChoice(&draft, CUSTOM_OPT_TEAM_PREVIEW), 0);
    EXPECT_EQ(CustomOptionMenu_GetDraftChoice(&draft, CUSTOM_OPT_NO_ENCOUNTER), 1);
    EXPECT_EQ(CustomOptionMenu_GetDraftChoice(&draft, CUSTOM_OPT_EV_MODE), 0);
    EXPECT_EQ(CustomOptionMenu_GetDraftChoice(&draft, CUSTOM_OPT_IV_FIXED), 0);
    EXPECT_EQ(CustomOptionMenu_GetDraftChoice(&draft, CUSTOM_OPT_LEVEL_FIXED), 0);
    EXPECT_EQ(CustomOptionMenu_GetDraftChoice(&draft, CUSTOM_OPT_COLOSSEUM_SANDBOX), 1);
    EXPECT_EQ(CustomOptionMenu_GetDraftChoice(&draft, CUSTOM_OPT_HOME_FULL_MENU), 1);
    EXPECT_EQ(CustomOptionMenu_GetDraftChoice(&draft, CUSTOM_OPT_BATTLE_BAG), 1);
    EXPECT_EQ(CustomOptionMenu_GetDraftChoice(&draft, CUSTOM_OPT_AFFECTION_ASSIST), 1);
    EXPECT_EQ(CustomOptionMenu_GetDraftChoice(&draft, CUSTOM_OPT_SHIFT_ASSIST), 1);
    EXPECT_EQ(CustomOptionMenu_GetDraftChoice(&draft, CUSTOM_OPT_SURRENDER_MODE), CUSTOM_SURRENDER_MODE_DIALOG);
    EXPECT_EQ(CustomOptionMenu_GetDraftChoice(&draft, CUSTOM_OPT_SCOUT_FREE), 1);
    EXPECT_EQ(CustomOptionMenu_GetDraftChoice(&draft, CUSTOM_OPT_MOVE_EDIT_FREE), 1);
    EXPECT_EQ(CustomOptionMenu_GetDraftChoice(&draft, CUSTOM_OPT_STATE_EDIT_FREE), 1);
    EXPECT_EQ(CustomOptionMenu_GetDraftChoice(&draft, CUSTOM_OPT_ITEM_PACK_FREE), 1);
    EXPECT_EQ(CustomOptionMenu_GetDraftChoice(&draft, CUSTOM_OPT_CHAMPIONS_MODE), 0);
    EXPECT_EQ(CustomOptionMenu_GetDraftChoice(&draft, CUSTOM_OPT_BALANCE_STATS_TYPES), 1);
    EXPECT_EQ(CustomOptionMenu_GetDraftChoice(&draft, CUSTOM_OPT_BALANCE_ABILITIES), 1);
    EXPECT_EQ(CustomOptionMenu_GetDraftChoice(&draft, CUSTOM_OPT_BALANCE_ITEMS), 1);
    EXPECT_EQ(CustomOptionMenu_GetDraftChoice(&draft, CUSTOM_OPT_BALANCE_MOVES), 1);
    EXPECT_EQ(CustomOptionMenu_GetDraftChoice(&draft, CUSTOM_OPT_BONUS_MOVES), 1);
    EXPECT_EQ(CustomOptionMenu_GetDraftChoice(&draft, CUSTOM_OPT_PASSIVE_ABILITY), 1);
    EXPECT_EQ(CustomOptionMenu_GetDraftChoice(&draft, CUSTOM_OPT_BATTLE_TIMER), 0);
    EXPECT_EQ(CustomOptionMenu_GetDraftChoice(&draft, CUSTOM_OPT_AUTOSAVE), 0);

    /* Mutate every single option through the UI choice adapter */
    CustomOptionMenu_SetDraftChoice(&draft, CUSTOM_OPT_TEXT_SPEED, OPTIONS_TEXT_SPEED_INSTANT);
    CustomOptionMenu_SetDraftChoice(&draft, CUSTOM_OPT_BATTLE_SCENE, 1); /* OFF */
    CustomOptionMenu_SetDraftChoice(&draft, CUSTOM_OPT_SOUND, OPTIONS_SOUND_STEREO);
    CustomOptionMenu_SetDraftChoice(&draft, CUSTOM_OPT_BUTTON_MODE, OPTIONS_BUTTON_MODE_LR);
    CustomOptionMenu_SetDraftChoice(&draft, CUSTOM_OPT_FRAME_TYPE, 7);
    CustomOptionMenu_SetDraftChoice(&draft, CUSTOM_OPT_TEAM_PREVIEW, 1);   /* OFF */
    CustomOptionMenu_SetDraftChoice(&draft, CUSTOM_OPT_AFTERCARE_HEAL, 1); /* OFF */
    CustomOptionMenu_SetDraftChoice(&draft, CUSTOM_OPT_NO_ENCOUNTER, 0);   /* ON */
    CustomOptionMenu_SetDraftChoice(&draft, CUSTOM_OPT_INFINITE_ITEMS, 1); /* OFF */
    CustomOptionMenu_SetDraftChoice(&draft, CUSTOM_OPT_EV_MODE, 1);        /* VANILLA */
    CustomOptionMenu_SetDraftChoice(&draft, CUSTOM_OPT_IV_FIXED, 1);         /* OFF (unlocked) */
    CustomOptionMenu_SetDraftChoice(&draft, CUSTOM_OPT_LEVEL_FIXED, 1);      /* OFF (unlocked) */
    CustomOptionMenu_SetDraftChoice(&draft, CUSTOM_OPT_COLOSSEUM_SANDBOX, 0);/* ON (sandbox unlock) */
    CustomOptionMenu_SetDraftChoice(&draft, CUSTOM_OPT_HOME_FULL_MENU, 0);   /* ON (bit 22) */
    CustomOptionMenu_SetDraftChoice(&draft, CUSTOM_OPT_BATTLE_BAG, 0);       /* ON (Normal Mode) */
    CustomOptionMenu_SetDraftChoice(&draft, CUSTOM_OPT_AFFECTION_ASSIST, 0); /* ON (assist mode, bit 15) */
    CustomOptionMenu_SetDraftChoice(&draft, CUSTOM_OPT_SHIFT_ASSIST, 0);     /* ON (switch assist, bit 23) */
    CustomOptionMenu_SetDraftChoice(&draft, CUSTOM_OPT_SURRENDER_MODE, CUSTOM_SURRENDER_MODE_HOLD_DIALOG);
    CustomOptionMenu_SetDraftChoice(&draft, CUSTOM_OPT_SCOUT_FREE, 0);       /* ON (bit 16) */
    CustomOptionMenu_SetDraftChoice(&draft, CUSTOM_OPT_MOVE_EDIT_FREE, 0);   /* ON (bit 17) */
    CustomOptionMenu_SetDraftChoice(&draft, CUSTOM_OPT_STATE_EDIT_FREE, 0);  /* ON (bit 18) */
    CustomOptionMenu_SetDraftChoice(&draft, CUSTOM_OPT_ITEM_PACK_FREE, 0);        /* ON (bit 19) */
    CustomOptionMenu_SetDraftChoice(&draft, CUSTOM_OPT_CHAMPIONS_MODE, 1);        /* OFF (bit 31 set) */
    CustomOptionMenu_SetDraftChoice(&draft, CUSTOM_OPT_BALANCE_STATS_TYPES, 0);   /* ON (bit 24) */
    CustomOptionMenu_SetDraftChoice(&draft, CUSTOM_OPT_BALANCE_ABILITIES, 0);     /* ON (bit 25) */
    CustomOptionMenu_SetDraftChoice(&draft, CUSTOM_OPT_BALANCE_ITEMS, 0);         /* ON (bit 26) */
    CustomOptionMenu_SetDraftChoice(&draft, CUSTOM_OPT_BALANCE_MOVES, 0);         /* ON (bit 27) */
    CustomOptionMenu_SetDraftChoice(&draft, CUSTOM_OPT_BONUS_MOVES, 0);           /* ON (bit 28) */
    CustomOptionMenu_SetDraftChoice(&draft, CUSTOM_OPT_PASSIVE_ABILITY, 0);       /* ON (bit 29) */
    CustomOptionMenu_SetDraftChoice(&draft, CUSTOM_OPT_BATTLE_TIMER, 1);          /* OFF (bit 33) */
    CustomOptionMenu_SetDraftChoice(&draft, CUSTOM_OPT_AUTOSAVE, 1);              /* OFF (bit 34) */

    CustomOptionMenu_CommitDraft(&draft);

    /* Confirm backing SaveBlock2, SaveBlock1 flags, and SaveBlock3 CustomSaveData */
    EXPECT_EQ(GetPlayerTextSpeed(), OPTIONS_TEXT_SPEED_INSTANT);
    EXPECT_EQ((u32)gSaveBlock2Ptr->optionsBattleSceneOff, 1);
    EXPECT_EQ((u32)gSaveBlock2Ptr->optionsBattleStyle, OPTIONS_BATTLE_STYLE_SHIFT);
    EXPECT_EQ((u32)gSaveBlock2Ptr->optionsSound, OPTIONS_SOUND_STEREO);
    EXPECT_EQ((u32)gSaveBlock2Ptr->optionsButtonMode, OPTIONS_BUTTON_MODE_LR);
    EXPECT_EQ((u32)gSaveBlock2Ptr->optionsWindowFrameType, 7);
    EXPECT_EQ(CustomTeamPreview_IsBattleAutoEnabled(), FALSE);
    EXPECT_EQ(CustomFieldQoL_IsTrainerAftercareEnabled(), FALSE);
    EXPECT_EQ(CustomFieldQoL_IsNoEncounterEnabled(), TRUE);
    EXPECT_EQ(CustomSave_GetOwnedItemsMode(), CUSTOM_OWNED_ITEMS_MODE_OFF);
    EXPECT_EQ(CustomStateEditor_GetEvMode(), CUSTOM_EV_MODE_VANILLA);
    EXPECT_EQ(CustomStateEditor_IsIvFixedMode(), FALSE);
    EXPECT_EQ(CustomStateEditor_IsLevelFixedMode(), FALSE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_VANILLA_EV_MODE), TRUE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_IV_UNLOCKED), TRUE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_LEVEL_UNLOCKED), TRUE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_COLOSSEUM_SANDBOX_UNLOCK), TRUE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_HOME_ALL_UNLOCKED), TRUE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_AFFECTION_ASSIST_ON), TRUE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_SHIFT_ASSIST_ON), TRUE);
    EXPECT_EQ(CustomBattleRules_IsShiftAssistEnabled(), TRUE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_SCOUT_FREE), TRUE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_MOVE_EDIT_FREE), TRUE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_STATE_EDIT_FREE), TRUE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_ITEM_PACK_FREE), TRUE);
    EXPECT_EQ(CustomBalance_IsBalanceModeActive(), TRUE);
    EXPECT_EQ(CustomBalance_IsChampionsModeActive(), FALSE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_CHAMPIONS_MODE_OFF), TRUE);
    EXPECT_EQ(CustomBalance_IsBonusMovesActive(), TRUE);
    EXPECT_EQ(CustomPassive_IsEnabled(), TRUE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_PASSIVE_ABILITY_ON), TRUE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_BATTLE_TIMER_OFF), TRUE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_AUTOSAVE_OFF), TRUE);
    EXPECT_EQ(CustomSave_IsAutosaveEnabled(), FALSE);
    EXPECT_EQ(CustomBalance_GetActiveModeMask(), 0x3Fu);
    EXPECT_EQ(CustomBattleUi_IsBattleBagEnabled(), TRUE);
    EXPECT_EQ(CustomBattleUi_GetSurrenderMode(), CUSTOM_SURRENDER_MODE_HOLD_DIALOG);

    /* Reload into a fresh draft and confirm full round-trip fidelity */
    memset(&reloaded, 0, sizeof(reloaded));
    CustomOptionMenu_LoadDraft(&reloaded);
    EXPECT_EQ(reloaded.textSpeed, OPTIONS_TEXT_SPEED_INSTANT);
    EXPECT_EQ(reloaded.battleSceneOff, 1);
    EXPECT_EQ(reloaded.sound, OPTIONS_SOUND_STEREO);
    EXPECT_EQ(reloaded.buttonMode, OPTIONS_BUTTON_MODE_LR);
    EXPECT_EQ(reloaded.windowFrameType, 7);
    EXPECT_EQ(reloaded.teamPreviewEnabled, FALSE);
    EXPECT_EQ(reloaded.trainerAftercare, FALSE);
    EXPECT_EQ(reloaded.noEncounter, TRUE);
    EXPECT_EQ(reloaded.ownedItemsMode, CUSTOM_OWNED_ITEMS_MODE_OFF);
    EXPECT_EQ(reloaded.evMode, CUSTOM_EV_MODE_VANILLA);
    EXPECT_EQ(reloaded.ivFixed, FALSE);
    EXPECT_EQ(reloaded.levelFixed, FALSE);
    EXPECT_EQ(reloaded.colosseumSandbox, TRUE);
    EXPECT_EQ(reloaded.homeFullMenu, TRUE);
    EXPECT_EQ(reloaded.battleBagEnabled, TRUE);
    EXPECT_EQ(reloaded.affectionAssist, TRUE);
    EXPECT_EQ(reloaded.shiftAssist, TRUE);
    EXPECT_EQ(reloaded.surrenderMode, CUSTOM_SURRENDER_MODE_HOLD_DIALOG);
    EXPECT_EQ(reloaded.championsMode, FALSE);
    EXPECT_EQ(reloaded.balanceStatsTypes, TRUE);
    EXPECT_EQ(reloaded.balanceAbilities, TRUE);
    EXPECT_EQ(reloaded.balanceItems, TRUE);
    EXPECT_EQ(reloaded.balanceMoves, TRUE);
    EXPECT_EQ(reloaded.bonusMoves, TRUE);
    EXPECT_EQ(reloaded.passiveAbility, TRUE);
    EXPECT_EQ(reloaded.battleTimerEnabled, FALSE);
    EXPECT_EQ(reloaded.autosaveEnabled, FALSE);

    /* Round-trip Champions, BATTLE TIMER, and AUTOSAVE back to ON and AFFECTION, SWITCH ASSIST, 4-way BALANCE, BONUS MOVES, and PASSIVE ABILITY back to OFF */
    CustomOptionMenu_SetDraftChoice(&reloaded, CUSTOM_OPT_CHAMPIONS_MODE, 0);
    CustomOptionMenu_SetDraftChoice(&reloaded, CUSTOM_OPT_BATTLE_TIMER, 0);
    CustomOptionMenu_SetDraftChoice(&reloaded, CUSTOM_OPT_AUTOSAVE, 0);
    CustomOptionMenu_SetDraftChoice(&reloaded, CUSTOM_OPT_AFFECTION_ASSIST, 1);
    CustomOptionMenu_SetDraftChoice(&reloaded, CUSTOM_OPT_SHIFT_ASSIST, 1);
    CustomOptionMenu_SetDraftChoice(&reloaded, CUSTOM_OPT_BALANCE_STATS_TYPES, 1);
    CustomOptionMenu_SetDraftChoice(&reloaded, CUSTOM_OPT_BALANCE_ABILITIES, 1);
    CustomOptionMenu_SetDraftChoice(&reloaded, CUSTOM_OPT_BALANCE_ITEMS, 1);
    CustomOptionMenu_SetDraftChoice(&reloaded, CUSTOM_OPT_BALANCE_MOVES, 1);
    CustomOptionMenu_SetDraftChoice(&reloaded, CUSTOM_OPT_BONUS_MOVES, 1);
    CustomOptionMenu_SetDraftChoice(&reloaded, CUSTOM_OPT_PASSIVE_ABILITY, 1);
    CustomOptionMenu_CommitDraft(&reloaded);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_AFFECTION_ASSIST_ON), FALSE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_SHIFT_ASSIST_ON), FALSE);
    EXPECT_EQ(CustomBattleRules_IsShiftAssistEnabled(), FALSE);
    EXPECT_EQ(CustomBalance_IsChampionsModeActive(), TRUE);
    EXPECT_EQ(CustomBalance_IsBalanceModeActive(), FALSE);
    EXPECT_EQ(CustomBalance_IsBonusMovesActive(), FALSE);
    EXPECT_EQ(CustomPassive_IsEnabled(), FALSE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_PASSIVE_ABILITY_ON), FALSE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_BATTLE_TIMER_OFF), FALSE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_AUTOSAVE_OFF), FALSE);
    EXPECT_EQ(CustomSave_IsAutosaveEnabled(), TRUE);
    EXPECT_EQ(CustomBalance_GetActiveModeMask(), CUSTOM_BALANCE_MODE_MASK_CHAMPIONS);
    CustomOptionMenu_LoadDraft(&draft);
    EXPECT_EQ(draft.championsMode, TRUE);
    EXPECT_EQ(draft.battleTimerEnabled, TRUE);
    EXPECT_EQ(draft.affectionAssist, FALSE);
    EXPECT_EQ(draft.shiftAssist, FALSE);
    EXPECT_EQ(draft.balanceStatsTypes, FALSE);
    EXPECT_EQ(draft.balanceAbilities, FALSE);
    EXPECT_EQ(draft.balanceItems, FALSE);
    EXPECT_EQ(draft.balanceMoves, FALSE);
    EXPECT_EQ(draft.bonusMoves, FALSE);
    EXPECT_EQ(draft.passiveAbility, FALSE);
    EXPECT_EQ(CustomOptionMenu_GetDraftChoice(&draft, CUSTOM_OPT_AFFECTION_ASSIST), 1);
    EXPECT_EQ(CustomOptionMenu_GetDraftChoice(&draft, CUSTOM_OPT_SHIFT_ASSIST), 1);
    EXPECT_EQ(CustomOptionMenu_GetDraftChoice(&draft, CUSTOM_OPT_BALANCE_STATS_TYPES), 1);
    EXPECT_EQ(CustomOptionMenu_GetDraftChoice(&draft, CUSTOM_OPT_BALANCE_ABILITIES), 1);
    EXPECT_EQ(CustomOptionMenu_GetDraftChoice(&draft, CUSTOM_OPT_BALANCE_ITEMS), 1);
    EXPECT_EQ(CustomOptionMenu_GetDraftChoice(&draft, CUSTOM_OPT_BALANCE_MOVES), 1);
    EXPECT_EQ(CustomOptionMenu_GetDraftChoice(&draft, CUSTOM_OPT_BONUS_MOVES), 1);
    EXPECT_EQ(CustomOptionMenu_GetDraftChoice(&draft, CUSTOM_OPT_PASSIVE_ABILITY), 1);
    EXPECT_EQ(CustomOptionMenu_GetDraftChoice(&draft, CUSTOM_OPT_BATTLE_TIMER), 0);
    EXPECT_EQ(CustomOptionMenu_GetDraftChoice(&draft, CUSTOM_OPT_AUTOSAVE), 0);
    EXPECT_EQ(reloaded.scoutFree, TRUE);
    EXPECT_EQ(reloaded.moveEditFree, TRUE);
    EXPECT_EQ(reloaded.stateEditFree, TRUE);
    EXPECT_EQ(reloaded.itemPackFree, TRUE);

    ResetOptionTestState();
}

TEST("CustomOptionMenu syncs EV SYSTEM, IV 31 LOCK, and LV50 LOCK bidirectionally with customFlags bits 8..10")
{
    struct CustomOptionDraft draft;
    const struct CustomOptionEntry *entry;

    ResetOptionTestState();
    EXPECT_EQ(sizeof(struct SaveBlock3), 1548);
    EXPECT_EQ(sizeof(struct CustomSaveData), 1544);

    /* Confirm separated UI / RULE / BOOST category placement ahead of SAVE & EXIT */
    entry = CustomOptionMenu_GetEntryAt(CUSTOM_OPTION_CAT_UI, 2);
    EXPECT(entry != NULL);
    EXPECT_EQ(entry->id, CUSTOM_OPT_BATTLE_TIMER);
    entry = CustomOptionMenu_GetEntryAt(CUSTOM_OPTION_CAT_UI, 3);
    EXPECT(entry != NULL);
    EXPECT_EQ(entry->id, CUSTOM_OPT_BATTLE_TIMER_EXPIRY);
    entry = CustomOptionMenu_GetEntryAt(CUSTOM_OPTION_CAT_UI, 4);
    EXPECT(entry != NULL);
    EXPECT_EQ(entry->id, CUSTOM_OPT_PREVIEW_TIMER);
    entry = CustomOptionMenu_GetEntryAt(CUSTOM_OPTION_CAT_UI, 5);
    EXPECT(entry != NULL);
    EXPECT_EQ(entry->id, CUSTOM_OPT_PREVIEW_TIMER_PAUSE);
    entry = CustomOptionMenu_GetEntryAt(CUSTOM_OPTION_CAT_UI, 6);
    EXPECT(entry != NULL);
    EXPECT_EQ(entry->id, CUSTOM_OPT_AUTOSAVE);

    entry = CustomOptionMenu_GetEntryAt(CUSTOM_OPTION_CAT_RULE, 0);
    EXPECT(entry != NULL);
    EXPECT_EQ(entry->id, CUSTOM_OPT_EV_MODE);
    entry = CustomOptionMenu_GetEntryAt(CUSTOM_OPTION_CAT_RULE, 1);
    EXPECT(entry != NULL);
    EXPECT_EQ(entry->id, CUSTOM_OPT_CHAMPIONS_MODE);
    entry = CustomOptionMenu_GetEntryAt(CUSTOM_OPTION_CAT_RULE, 2);
    EXPECT(entry != NULL);
    EXPECT_EQ(entry->id, CUSTOM_OPT_BALANCE_STATS_TYPES);
    entry = CustomOptionMenu_GetEntryAt(CUSTOM_OPTION_CAT_RULE, 3);
    EXPECT(entry != NULL);
    EXPECT_EQ(entry->id, CUSTOM_OPT_BALANCE_ABILITIES);
    entry = CustomOptionMenu_GetEntryAt(CUSTOM_OPTION_CAT_RULE, 4);
    EXPECT(entry != NULL);
    EXPECT_EQ(entry->id, CUSTOM_OPT_BALANCE_ITEMS);
    entry = CustomOptionMenu_GetEntryAt(CUSTOM_OPTION_CAT_RULE, 5);
    EXPECT(entry != NULL);
    EXPECT_EQ(entry->id, CUSTOM_OPT_BALANCE_MOVES);
    entry = CustomOptionMenu_GetEntryAt(CUSTOM_OPTION_CAT_RULE, 6);
    EXPECT(entry != NULL);
    EXPECT_EQ(entry->id, CUSTOM_OPT_BONUS_MOVES);
    entry = CustomOptionMenu_GetEntryAt(CUSTOM_OPTION_CAT_RULE, 7);
    EXPECT(entry != NULL);
    EXPECT_EQ(entry->id, CUSTOM_OPT_PASSIVE_ABILITY);

    entry = CustomOptionMenu_GetEntryAt(CUSTOM_OPTION_CAT_BOOST, 4);
    EXPECT(entry != NULL);
    EXPECT_EQ(entry->id, CUSTOM_OPT_COLOSSEUM_SANDBOX);
    entry = CustomOptionMenu_GetEntryAt(CUSTOM_OPTION_CAT_BOOST, 5);
    EXPECT(entry != NULL);
    EXPECT_EQ(entry->id, CUSTOM_OPT_HOME_FULL_MENU);
    entry = CustomOptionMenu_GetEntryAt(CUSTOM_OPTION_CAT_BOOST, 7);
    EXPECT(entry != NULL);
    EXPECT_EQ(entry->id, CUSTOM_OPT_SCOUT_INCLUDE_PRE_EVO);
    entry = CustomOptionMenu_GetEntryAt(CUSTOM_OPTION_CAT_BOOST, 9);
    EXPECT(entry != NULL);
    EXPECT_EQ(entry->id, CUSTOM_OPT_IV_FIXED);
    entry = CustomOptionMenu_GetEntryAt(CUSTOM_OPTION_CAT_BOOST, 10);
    EXPECT(entry != NULL);
    EXPECT_EQ(entry->id, CUSTOM_OPT_LEVEL_FIXED);
    entry = CustomOptionMenu_GetEntryAt(CUSTOM_OPTION_CAT_BOOST, 11);
    EXPECT(entry != NULL);
    EXPECT_EQ(entry->id, CUSTOM_OPT_AFFECTION_ASSIST);
    entry = CustomOptionMenu_GetEntryAt(CUSTOM_OPTION_CAT_BOOST, 12);
    EXPECT(entry != NULL);
    EXPECT_EQ(entry->id, CUSTOM_OPT_SHIFT_ASSIST);

    /* Mutate customFlags bits 8..10 directly via CustomStateEditor setters and verify LoadDraft */
    CustomStateEditor_SetEvMode(CUSTOM_EV_MODE_VANILLA);
    CustomStateEditor_SetIvFixedMode(TRUE);
    CustomStateEditor_SetLevelFixedMode(FALSE);
    CustomOptionMenu_LoadDraft(&draft);
    EXPECT_EQ(CustomOptionMenu_GetDraftChoice(&draft, CUSTOM_OPT_EV_MODE), 1);
    EXPECT_EQ(CustomOptionMenu_GetDraftChoice(&draft, CUSTOM_OPT_IV_FIXED), 0);
    EXPECT_EQ(CustomOptionMenu_GetDraftChoice(&draft, CUSTOM_OPT_LEVEL_FIXED), 1);

    /* Invert through the Option Menu choice adapter and verify customFlags bits 8..10 */
    CustomOptionMenu_SetDraftChoice(&draft, CUSTOM_OPT_EV_MODE, 0);
    CustomOptionMenu_SetDraftChoice(&draft, CUSTOM_OPT_IV_FIXED, 1);
    CustomOptionMenu_SetDraftChoice(&draft, CUSTOM_OPT_LEVEL_FIXED, 0);
    CustomOptionMenu_CommitDraft(&draft);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_VANILLA_EV_MODE), FALSE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_IV_UNLOCKED), TRUE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_LEVEL_UNLOCKED), FALSE);
    EXPECT_EQ(CustomStateEditor_IsChampionsEvMode(), TRUE);
    EXPECT_EQ(CustomStateEditor_IsIvFixedMode(), FALSE);
    EXPECT_EQ(CustomStateEditor_IsLevelFixedMode(), TRUE);

    ResetOptionTestState();
}

TEST("CustomOptionMenu LoadDraft safely initializes uninitialized CustomSaveData")
{
    struct CustomOptionDraft draft;

    ResetOptionTestState();
    gSaveBlock3Ptr->custom.magic = 0;
    EXPECT_EQ(CustomSave_IsValid(), FALSE);

    CustomOptionMenu_LoadDraft(&draft);
    EXPECT_EQ(CustomSave_IsValid(), TRUE);
    EXPECT_EQ(draft.teamPreviewEnabled, TRUE);
    EXPECT_EQ(draft.trainerAftercare, TRUE);
    EXPECT_EQ(draft.ownedItemsMode, CUSTOM_OWNED_ITEMS_MODE_ON);
    EXPECT_EQ(draft.evMode, CUSTOM_EV_MODE_CHAMPIONS);
    EXPECT_EQ(draft.ivFixed, TRUE);
    EXPECT_EQ(draft.levelFixed, TRUE);
    EXPECT_EQ(draft.championsMode, TRUE);
    EXPECT_EQ(draft.balanceStatsTypes, FALSE);
    EXPECT_EQ(draft.balanceAbilities, FALSE);
    EXPECT_EQ(draft.balanceItems, FALSE);
    EXPECT_EQ(draft.balanceMoves, FALSE);
    EXPECT_EQ(draft.bonusMoves, FALSE);
    EXPECT_EQ(draft.passiveAbility, FALSE);
    EXPECT_EQ(draft.battleTimerEnabled, TRUE);

    ResetOptionTestState();
}

TEST("CustomOptionMenu CommitDraft recalculates gParties[B_TRAINER_PLAYER][0] stats when balanceMode flips")
{
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;
    struct Pokemon savedMon0 = gParties[B_TRAINER_PLAYER][0];
    struct CustomOptionDraft draft;
    u16 vanillaMaxHp;
    u16 vanillaSpA;
    u16 vanillaSpe;

    ResetOptionTestState();
    CreateMonWithIVs(&gParties[B_TRAINER_PLAYER][0], SPECIES_BUTTERFREE, 50, 0, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
    CalculateMonStats(&gParties[B_TRAINER_PLAYER][0]);
    vanillaMaxHp = GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_MAX_HP);
    vanillaSpA = GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_SPATK);
    vanillaSpe = GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_SPEED);

    CustomOptionMenu_LoadDraft(&draft);
    CustomOptionMenu_SetDraftChoice(&draft, CUSTOM_OPT_BALANCE_STATS_TYPES, 0); /* ON */
    CustomOptionMenu_CommitDraft(&draft);

    EXPECT_GT(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_MAX_HP), vanillaMaxHp);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_HP), GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_MAX_HP));
    EXPECT_GT(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_SPATK), vanillaSpA);
    EXPECT_GT(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_SPEED), vanillaSpe);

    CustomOptionMenu_SetDraftChoice(&draft, CUSTOM_OPT_BALANCE_STATS_TYPES, 1); /* OFF */
    CustomOptionMenu_CommitDraft(&draft);

    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_MAX_HP), vanillaMaxHp);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_HP), vanillaMaxHp);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_SPATK), vanillaSpA);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_SPEED), vanillaSpe);

    gParties[B_TRAINER_PLAYER][0] = savedMon0;
    gSaveBlock3Ptr->custom = savedCustom;
}

#if CUSTOM_MGBA_EXT
TEST("CustomOptionMenu BuildHdPacket serializes HPTH v1 464B ABI for all categories and choices")
{
    struct CustomOptionDraft draft;
    struct CustomMgbaOptionPacket pkt;
    const struct CustomMgbaOptionPacket *published;

    ResetOptionTestState();
    CustomOptionMenu_LoadDraft(&draft);
    CustomOptionMenu_SetDraftChoice(&draft, CUSTOM_OPT_TEXT_SPEED, OPTIONS_TEXT_SPEED_INSTANT);
    CustomOptionMenu_SetDraftChoice(&draft, CUSTOM_OPT_HOME_FULL_MENU, 0); /* ON */

    /* ALL tab serializes all 37 entries grouped by GAME(5) -> UI(7) -> RULE(8) -> BOOST(16) -> CLOSE(1). */
    CustomOptionMenu_BuildHdPacket(&pkt, CUSTOM_OPTION_CAT_ALL, 25, 18, &draft, TRUE);
    EXPECT_EQ(pkt.magic, CUSTOM_MGBA_EXT_OPTION_MAGIC);
    EXPECT_EQ(pkt.version, CUSTOM_MGBA_EXT_ABI_VERSION);
    EXPECT_EQ(pkt.screenId, CUSTOM_MGBA_CMD_OPTION_MENU_V1);
    EXPECT_EQ(pkt.category, CUSTOM_OPTION_CAT_ALL);
    EXPECT_EQ(pkt.itemCount, CUSTOM_OPT_COUNT);
    EXPECT_EQ(pkt.visibleRows, CUSTOM_MGBA_OPTION_HD_VISIBLE_ROWS);
    EXPECT_EQ(pkt.cursor, 25u);
    EXPECT_EQ(pkt.scrollOffset, 18u);
    EXPECT_EQ(pkt.flags, CUSTOM_MGBA_OPTION_FLAG_DIRTY);
    EXPECT_EQ(pkt.entryIds[0], CUSTOM_OPT_TEXT_SPEED);
    EXPECT_EQ(pkt.choices[0], OPTIONS_TEXT_SPEED_INSTANT);
    EXPECT_EQ(pkt.choiceCounts[0], 4u);
    EXPECT_EQ(pkt.entryIds[7], CUSTOM_OPT_BATTLE_TIMER);
    EXPECT_EQ(pkt.choices[7], 0u);
    EXPECT_EQ(pkt.choiceCounts[7], 2u);
    EXPECT_EQ(pkt.entryIds[8], CUSTOM_OPT_BATTLE_TIMER_EXPIRY);
    EXPECT_EQ(pkt.choices[8], 0u);
    EXPECT_EQ(pkt.choiceCounts[8], 2u);
    EXPECT_EQ(pkt.entryIds[9], CUSTOM_OPT_PREVIEW_TIMER);
    EXPECT_EQ(pkt.choices[9], 0u);
    EXPECT_EQ(pkt.entryIds[10], CUSTOM_OPT_PREVIEW_TIMER_PAUSE);
    EXPECT_EQ(pkt.choices[10], 0u);
    EXPECT_EQ(pkt.entryIds[13], CUSTOM_OPT_CHAMPIONS_MODE);
    EXPECT_EQ(pkt.choices[13], 0u);
    EXPECT_EQ(pkt.choiceCounts[13], 2u);
    EXPECT_EQ(pkt.entryIds[14], CUSTOM_OPT_BALANCE_STATS_TYPES);
    EXPECT_EQ(pkt.entryIds[15], CUSTOM_OPT_BALANCE_ABILITIES);
    EXPECT_EQ(pkt.entryIds[16], CUSTOM_OPT_BALANCE_ITEMS);
    EXPECT_EQ(pkt.entryIds[17], CUSTOM_OPT_BALANCE_MOVES);
    EXPECT_EQ(pkt.entryIds[18], CUSTOM_OPT_BONUS_MOVES);
    EXPECT_EQ(pkt.entryIds[19], CUSTOM_OPT_PASSIVE_ABILITY);
    EXPECT_EQ(pkt.choices[19], 1u);
    EXPECT_EQ(pkt.choiceCounts[19], 2u);
    EXPECT_EQ(pkt.entryIds[25], CUSTOM_OPT_HOME_FULL_MENU);
    EXPECT_EQ(pkt.choices[25], 0u);
    EXPECT_EQ(pkt.entryIds[26], CUSTOM_OPT_PASSIVE_ALL_UNLOCKED);
    EXPECT_EQ(pkt.choices[26], 1u);
    EXPECT_EQ(pkt.choiceCounts[26], 2u);
    EXPECT_EQ(pkt.entryIds[27], CUSTOM_OPT_SCOUT_INCLUDE_PRE_EVO);
    EXPECT_EQ(pkt.choices[27], 1u);
    EXPECT_EQ(pkt.choiceCounts[27], 2u);
    EXPECT_EQ(pkt.entryIds[CUSTOM_OPT_COUNT - 1], CUSTOM_OPT_CLOSE);
    EXPECT_EQ(pkt.choiceCounts[CUSTOM_OPT_COUNT - 1], 0u);

    /* Toggling CUSTOM_OPT_SCOUT_INCLUDE_PRE_EVO commits bit 38 cleanly (0=ON, 1=OFF default). */
    CustomOptionMenu_SetDraftChoice(&draft, CUSTOM_OPT_SCOUT_INCLUDE_PRE_EVO, 0u);
    EXPECT_EQ(draft.scoutIncludePreEvo, TRUE);
    CustomOptionMenu_CommitDraft(&draft);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_SCOUT_INCLUDE_PRE_EVO), TRUE);
    CustomOptionMenu_SetDraftChoice(&draft, CUSTOM_OPT_SCOUT_INCLUDE_PRE_EVO, 1u);
    EXPECT_EQ(draft.scoutIncludePreEvo, FALSE);
    CustomOptionMenu_CommitDraft(&draft);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_SCOUT_INCLUDE_PRE_EVO), FALSE);

    /* Toggling CUSTOM_OPT_BATTLE_TIMER_EXPIRY commits bit 37 cleanly (0=DRAW default, 1=TOD). */
    CustomOptionMenu_SetDraftChoice(&draft, CUSTOM_OPT_BATTLE_TIMER_EXPIRY, 1u);
    EXPECT_EQ(draft.battleTimerTod, TRUE);
    CustomOptionMenu_CommitDraft(&draft);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_BATTLE_TIMER_TOD_ON), TRUE);
    CustomOptionMenu_SetDraftChoice(&draft, CUSTOM_OPT_BATTLE_TIMER_EXPIRY, 0u);
    EXPECT_EQ(draft.battleTimerTod, FALSE);
    CustomOptionMenu_CommitDraft(&draft);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_BATTLE_TIMER_TOD_ON), FALSE);

    /* Toggling CUSTOM_OPT_PASSIVE_ALL_UNLOCKED in draft commits bit 32 cleanly. */
    CustomOptionMenu_SetDraftChoice(&draft, CUSTOM_OPT_PASSIVE_ALL_UNLOCKED, 0u);
    EXPECT_EQ(draft.passiveAllUnlocked, TRUE);
    CustomOptionMenu_CommitDraft(&draft);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_PASSIVE_ALL_UNLOCKED), TRUE);
    CustomOptionMenu_SetDraftChoice(&draft, CUSTOM_OPT_PASSIVE_ALL_UNLOCKED, 1u);
    EXPECT_EQ(draft.passiveAllUnlocked, FALSE);
    CustomOptionMenu_CommitDraft(&draft);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_PASSIVE_ALL_UNLOCKED), FALSE);

    /* GAME tab filters down to 6 entries and clamps out-of-range cursor/scroll cleanly. */
    CustomOptionMenu_BuildHdPacket(&pkt, CUSTOM_OPTION_CAT_GAME, 99, 50, &draft, FALSE);
    EXPECT_EQ(pkt.category, CUSTOM_OPTION_CAT_GAME);
    EXPECT_EQ(pkt.itemCount, 6u);
    EXPECT_EQ(pkt.cursor, 5u);
    EXPECT_EQ(pkt.scrollOffset, 0u);
    EXPECT_EQ(pkt.flags, 0u);

    /* PublishOptionMenu stamps sequence and writes into shared modal EWRAM buffer cleanly. */
    CustomMgbaExt_PublishOptionMenu(&pkt);
    published = CustomMgbaExt_GetLastOptionPacket();
    EXPECT_EQ(published->magic, CUSTOM_MGBA_EXT_OPTION_MAGIC);
    EXPECT_EQ(published->screenId, CUSTOM_MGBA_CMD_OPTION_MENU_V1);
    EXPECT_EQ(published->itemCount, 6u);

    ResetOptionTestState();
}
#endif

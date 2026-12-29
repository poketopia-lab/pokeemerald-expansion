#include "global.h"
#include "battle.h"
#include "config/battle.h"
#include "custom/battle_rules.h"
#include "custom/save_data.h"
#include "constants/battle.h"
#include "constants/moves.h"
#include "constants/species.h"
#include "test/battle.h"
#include "test/test.h"

TEST("CustomShiftAssist defaults to SET and fails closed even when legacy optionsBattleStyle is SHIFT")
{
    u8 savedBattleStyle = gSaveBlock2Ptr->optionsBattleStyle;
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;

    EXPECT_EQ(CUSTOM_SHIFT_ASSIST, TRUE);
    EXPECT_EQ(sizeof(struct SaveBlock3), 1304);
    EXPECT_EQ(sizeof(struct CustomSaveData), 1300);

    // Fresh save defaults to OFF (bit 23 clear) and forces SET even if SaveBlock2 holds SHIFT.
    CustomSave_InitDefaults();
    gSaveBlock2Ptr->optionsBattleStyle = OPTIONS_BATTLE_STYLE_SHIFT;
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_SHIFT_ASSIST_ON), FALSE);
    EXPECT_EQ(CustomBattleRules_IsShiftAssistEnabled(), FALSE);
    EXPECT_EQ(CustomBattleRules_GetEffectiveBattleStyle(), OPTIONS_BATTLE_STYLE_SET);

    // Uninitialized or corrupt CustomSaveData must fail closed to SET.
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_SHIFT_ASSIST_ON);
    gSaveBlock3Ptr->custom.magic = 0;
    EXPECT_EQ(CustomSave_IsValid(), FALSE);
    EXPECT_EQ(CustomBattleRules_IsShiftAssistEnabled(), FALSE);
    EXPECT_EQ(CustomBattleRules_GetEffectiveBattleStyle(), OPTIONS_BATTLE_STYLE_SET);

    gSaveBlock3Ptr->custom = savedCustom;
    gSaveBlock2Ptr->optionsBattleStyle = savedBattleStyle;
}

TEST("CustomShiftAssist toggles bit 23 cleanly between SET and SHIFT")
{
    u8 savedBattleStyle = gSaveBlock2Ptr->optionsBattleStyle;
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;

    CustomSave_InitDefaults();
    gSaveBlock2Ptr->optionsBattleStyle = OPTIONS_BATTLE_STYLE_SHIFT;

    CustomBattleRules_SetShiftAssistEnabled(TRUE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_SHIFT_ASSIST_ON), TRUE);
    EXPECT_EQ(CustomBattleRules_IsShiftAssistEnabled(), TRUE);
    EXPECT_EQ(CustomBattleRules_GetEffectiveBattleStyle(), OPTIONS_BATTLE_STYLE_SHIFT);

    // SaveBlock2 optionsBattleStyle must remain untouched by the assist toggle.
    gSaveBlock2Ptr->optionsBattleStyle = OPTIONS_BATTLE_STYLE_SET;
    EXPECT_EQ(CustomBattleRules_GetEffectiveBattleStyle(), OPTIONS_BATTLE_STYLE_SHIFT);

    CustomBattleRules_SetShiftAssistEnabled(FALSE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_SHIFT_ASSIST_ON), FALSE);
    EXPECT_EQ(CustomBattleRules_IsShiftAssistEnabled(), FALSE);
    EXPECT_EQ(CustomBattleRules_GetEffectiveBattleStyle(), OPTIONS_BATTLE_STYLE_SET);

    gSaveBlock3Ptr->custom = savedCustom;
    gSaveBlock2Ptr->optionsBattleStyle = savedBattleStyle;
}

SINGLE_BATTLE_TEST("CustomShiftAssist propagates bit 23 into gBattleScripting.battleStyle at battle start")
{
    bool32 assistOn = FALSE;

    PARAMETRIZE { assistOn = FALSE; }
    PARAMETRIZE { assistOn = TRUE; }

    GIVEN {
        CustomSave_InitDefaults();
        gSaveBlock2Ptr->optionsBattleStyle = OPTIONS_BATTLE_STYLE_SHIFT;
        CustomBattleRules_SetShiftAssistEnabled(assistOn);
        PLAYER(SPECIES_WOBBUFFET);
        OPPONENT(SPECIES_WOBBUFFET);
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, player);
    } THEN {
        EXPECT_EQ(gBattleScripting.battleStyle,
                  assistOn ? OPTIONS_BATTLE_STYLE_SHIFT : OPTIONS_BATTLE_STYLE_SET);
        CustomBattleRules_SetShiftAssistEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomShiftAssist default OFF sends out next foe immediately on KO without switch prompt")
{
    GIVEN {
        CustomSave_InitDefaults();
        gSaveBlock2Ptr->optionsBattleStyle = OPTIONS_BATTLE_STYLE_SHIFT;
        PLAYER(SPECIES_WOBBUFFET);
        PLAYER(SPECIES_WYNAUT);
        OPPONENT(SPECIES_WOBBUFFET) { HP(1); }
        OPPONENT(SPECIES_WYNAUT);
    } WHEN {
        TURN { MOVE(player, MOVE_TACKLE); SEND_OUT(opponent, 1); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TACKLE, player);
        HP_BAR(opponent, hp: 0);
        MESSAGE("The opposing Wobbuffet fainted!");
        MESSAGE("2 sent out Wynaut!");
    } THEN {
        EXPECT_EQ(gBattleScripting.battleStyle, OPTIONS_BATTLE_STYLE_SET);
    }
}

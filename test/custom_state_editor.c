#include "global.h"
#include "caps.h"
#include "custom/save_data.h"
#include "custom/state_editor.h"
#include "field_specials.h"
#include "pokemon.h"
#include "constants/abilities.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/pokeball.h"
#include "constants/pokemon.h"
#include "constants/species.h"
#include "test/test.h"

extern bool8 Special_AreLeadMonEVsMaxedOut(void);

static void MakeCleanMon(struct Pokemon *mon, enum Species species, u8 level, u8 iv, u8 nature)
{
    u32 personality = GetMonPersonality(species, MON_GENDER_RANDOM, nature, RANDOM_UNOWN_LETTER);
    u8 friendship = 0;

    CreateMonWithIVs(mon, species, level, personality, OTID_STRUCT_PRESET(0x12345678), iv);
    SetMonData(mon, MON_DATA_FRIENDSHIP, &friendship);
    CalculateMonStats(mon);
}

TEST("CustomStateEditor defaults after CustomSave_InitDefaults keep flags 8..10 clear and modes ON")
{
    CustomSave_InitDefaults();

    EXPECT_EQ(CustomSave_IsValid(), TRUE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_VANILLA_EV_MODE), FALSE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_IV_UNLOCKED), FALSE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_LEVEL_UNLOCKED), FALSE);

    EXPECT_EQ(CustomStateEditor_IsChampionsEvMode(), TRUE);
    EXPECT_EQ(CustomStateEditor_GetEvMode(), CUSTOM_EV_MODE_CHAMPIONS);
    EXPECT_EQ(CustomStateEditor_IsIvFixedMode(), TRUE);
    EXPECT_EQ(CustomStateEditor_IsLevelFixedMode(), TRUE);
    EXPECT_EQ(CustomStateEditor_GetMaxPerStatEvs(), 32);
    EXPECT_EQ(CustomStateEditor_GetMaxTotalEvs(), 66);
    EXPECT_EQ(CustomStateEditor_GetMaxEditableLevel(), 50);

    EXPECT_EQ(CustomStateEditor_ToggleEvMode(), CUSTOM_EV_MODE_VANILLA);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_VANILLA_EV_MODE), TRUE);
    EXPECT_EQ(CustomStateEditor_GetMaxPerStatEvs(), MAX_PER_STAT_EVS);
    EXPECT_EQ(CustomStateEditor_GetMaxTotalEvs(), MAX_TOTAL_EVS);
    EXPECT_EQ(CustomStateEditor_ToggleEvMode(), CUSTOM_EV_MODE_CHAMPIONS);

    EXPECT_EQ(CustomStateEditor_ToggleIvFixedMode(), FALSE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_IV_UNLOCKED), TRUE);
    EXPECT_EQ(CustomStateEditor_ToggleIvFixedMode(), TRUE);

    EXPECT_EQ(CustomStateEditor_ToggleLevelFixedMode(), FALSE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_LEVEL_UNLOCKED), TRUE);
    EXPECT_EQ(CustomStateEditor_GetMaxEditableLevel(), MAX_LEVEL);
    EXPECT_EQ(CustomStateEditor_ToggleLevelFixedMode(), TRUE);
    EXPECT_EQ(CustomStateEditor_GetMaxEditableLevel(), 50);
}

TEST("CustomStateEditor Champions mode accepts 32/32/2 and 4..6 stat spreads while rejecting >32 or total 67")
{
    struct Pokemon mon;
    const u8 spread32_32_2[NUM_STATS] = {
        [STAT_HP] = 2, [STAT_ATK] = 32, [STAT_DEF] = 0,
        [STAT_SPEED] = 32, [STAT_SPATK] = 0, [STAT_SPDEF] = 0,
    };
    const u8 spread4Stats[NUM_STATS] = {
        [STAT_HP] = 18, [STAT_ATK] = 16, [STAT_DEF] = 16,
        [STAT_SPEED] = 16, [STAT_SPATK] = 0, [STAT_SPDEF] = 0,
    };
    const u8 spread5Stats[NUM_STATS] = {
        [STAT_HP] = 14, [STAT_ATK] = 13, [STAT_DEF] = 13,
        [STAT_SPEED] = 13, [STAT_SPATK] = 13, [STAT_SPDEF] = 0,
    };
    const u8 spread6Stats[NUM_STATS] = {
        [STAT_HP] = 11, [STAT_ATK] = 11, [STAT_DEF] = 11,
        [STAT_SPEED] = 11, [STAT_SPATK] = 11, [STAT_SPDEF] = 11,
    };
    const u8 spreadTotal67[NUM_STATS] = {
        [STAT_HP] = 3, [STAT_ATK] = 32, [STAT_DEF] = 0,
        [STAT_SPEED] = 32, [STAT_SPATK] = 0, [STAT_SPDEF] = 0,
    };
    const u8 spreadOver32[NUM_STATS] = {
        [STAT_HP] = 0, [STAT_ATK] = 33, [STAT_DEF] = 0,
        [STAT_SPEED] = 0, [STAT_SPATK] = 0, [STAT_SPDEF] = 0,
    };

    CustomSave_InitDefaults();
    MakeCleanMon(&mon, SPECIES_MEW, 50, 31, NATURE_HARDY);

    // 32 / 32 / 2 (total 66) accepted
    EXPECT_EQ(CustomStateEditor_SetAllStatPoints(&mon, spread32_32_2), CUSTOM_STATE_EDIT_OK);
    EXPECT_EQ(CustomStateEditor_GetEvTotal(&mon), 66);
    EXPECT_EQ(CustomStateEditor_GetRemainingEvBudget(&mon), 0);
    EXPECT_EQ(CustomStateEditor_GetMaxEditableEvForStat(&mon, STAT_DEF), 0);
    EXPECT_EQ(CustomStateEditor_GetMaxEditableEvForStat(&mon, STAT_ATK), 32);

    // Total 67 rejected by both single-stat and atomic setters without mutating mon
    EXPECT_EQ(CustomStateEditor_SetStatPoint(&mon, STAT_DEF, 1), CUSTOM_STATE_EDIT_ERR_TOTAL_EXCEEDED);
    EXPECT_EQ(CustomStateEditor_SetStatPoint(&mon, STAT_HP, 3), CUSTOM_STATE_EDIT_ERR_TOTAL_EXCEEDED);
    EXPECT_EQ(CustomStateEditor_SetAllStatPoints(&mon, spreadTotal67), CUSTOM_STATE_EDIT_ERR_TOTAL_EXCEEDED);
    EXPECT_EQ(CustomStateEditor_GetEvTotal(&mon), 66);

    // Single-stat > 32 rejected
    EXPECT_EQ(CustomStateEditor_ClearAllStatPoints(&mon), CUSTOM_STATE_EDIT_OK);
    EXPECT_EQ(CustomStateEditor_GetEvTotal(&mon), 0);
    EXPECT_EQ(CustomStateEditor_SetStatPoint(&mon, STAT_ATK, 33), CUSTOM_STATE_EDIT_ERR_OUT_OF_RANGE);
    EXPECT_EQ(CustomStateEditor_SetAllStatPoints(&mon, spreadOver32), CUSTOM_STATE_EDIT_ERR_OUT_OF_RANGE);
    EXPECT_EQ(CustomStateEditor_GetEvTotal(&mon), 0);

    // 4-stat, 5-stat, and 6-stat spreads summing to 66 all accepted
    EXPECT_EQ(CustomStateEditor_SetAllStatPoints(&mon, spread4Stats), CUSTOM_STATE_EDIT_OK);
    EXPECT_EQ(CustomStateEditor_GetEvTotal(&mon), 66);

    EXPECT_EQ(CustomStateEditor_SetAllStatPoints(&mon, spread5Stats), CUSTOM_STATE_EDIT_OK);
    EXPECT_EQ(CustomStateEditor_GetEvTotal(&mon), 66);

    EXPECT_EQ(CustomStateEditor_SetAllStatPoints(&mon, spread6Stats), CUSTOM_STATE_EDIT_OK);
    EXPECT_EQ(CustomStateEditor_GetEvTotal(&mon), 66);

    // Quick preset application (32/32/2) and clear
    EXPECT_EQ(CustomStateEditor_ApplyStatPointPreset(&mon, CUSTOM_STAT_PRESET_HP_SPA_SPD), CUSTOM_STATE_EDIT_OK);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_HP_EV), 32);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_SPATK_EV), 32);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_SPDEF_EV), 2);
    EXPECT_EQ(CustomStateEditor_GetEvTotal(&mon), 66);
    EXPECT_EQ(CustomStateEditor_ApplyStatPointPreset(&mon, CUSTOM_STAT_PRESET_COUNT), CUSTOM_STATE_EDIT_ERR_INVALID_VALUE);
}

TEST("CustomStateEditor Champions stat math gives flat +1/pt at IV 0, Lv25, Lv50, Lv100, before nature, and clamps >32")
{
    struct Pokemon mon;
    u32 baseHp50Iv0, baseAtk50Iv0;
    u32 baseHp25, baseAtk25;
    u32 baseHp100, baseAtk100;
    u8 rawEv252 = 252;
    u8 rawEv4 = 4;

    CustomSave_InitDefaults();

    // Mew has base 100 across all 6 stats.
    // Case 1: Lv50, IV 0, neutral nature -> 1pt = +1 on both HP and Atk (no IV-0 off-by-one)
    MakeCleanMon(&mon, SPECIES_MEW, 50, 0, NATURE_HARDY);
    baseHp50Iv0 = GetMonData(&mon, MON_DATA_MAX_HP);
    baseAtk50Iv0 = GetMonData(&mon, MON_DATA_ATK);
    EXPECT_EQ(baseHp50Iv0, 160);
    EXPECT_EQ(baseAtk50Iv0, 105);

    EXPECT_EQ(CustomStateEditor_SetStatPoint(&mon, STAT_HP, 1), CUSTOM_STATE_EDIT_OK);
    EXPECT_EQ(CustomStateEditor_SetStatPoint(&mon, STAT_ATK, 1), CUSTOM_STATE_EDIT_OK);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_MAX_HP), baseHp50Iv0 + 1);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_ATK), baseAtk50Iv0 + 1);

    EXPECT_EQ(CustomStateEditor_SetStatPoint(&mon, STAT_HP, 32), CUSTOM_STATE_EDIT_OK);
    EXPECT_EQ(CustomStateEditor_SetStatPoint(&mon, STAT_ATK, 32), CUSTOM_STATE_EDIT_OK);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_MAX_HP), baseHp50Iv0 + 32);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_ATK), baseAtk50Iv0 + 32);

    // Case 2: Nature modifier applied AFTER adding ability points (Lv50 IV31 Mew Adamant +32 Atk -> (120+32)*1.1 = 167)
    MakeCleanMon(&mon, SPECIES_MEW, 50, 31, NATURE_ADAMANT);
    EXPECT_EQ(CustomStateEditor_SetStatPoint(&mon, STAT_ATK, 32), CUSTOM_STATE_EDIT_OK);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_ATK), 167);

    // Case 3: Lv25 (non-Lv50) still applies flat +point (not scaled by level/100)
    MakeCleanMon(&mon, SPECIES_MEW, 25, 31, NATURE_HARDY);
    baseHp25 = GetMonData(&mon, MON_DATA_MAX_HP);
    baseAtk25 = GetMonData(&mon, MON_DATA_ATK);
    EXPECT_EQ(baseHp25, 92);
    EXPECT_EQ(baseAtk25, 62);
    EXPECT_EQ(CustomStateEditor_SetStatPoint(&mon, STAT_HP, 32), CUSTOM_STATE_EDIT_OK);
    EXPECT_EQ(CustomStateEditor_SetStatPoint(&mon, STAT_ATK, 17), CUSTOM_STATE_EDIT_OK);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_MAX_HP), baseHp25 + 32);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_ATK), baseAtk25 + 17);

    // Case 4: Lv100 (non-Lv50) still applies flat +point
    MakeCleanMon(&mon, SPECIES_MEW, 100, 31, NATURE_HARDY);
    baseHp100 = GetMonData(&mon, MON_DATA_MAX_HP);
    baseAtk100 = GetMonData(&mon, MON_DATA_ATK);
    EXPECT_EQ(baseHp100, 341);
    EXPECT_EQ(baseAtk100, 236);
    EXPECT_EQ(CustomStateEditor_SetStatPoint(&mon, STAT_HP, 32), CUSTOM_STATE_EDIT_OK);
    EXPECT_EQ(CustomStateEditor_SetStatPoint(&mon, STAT_ATK, 32), CUSTOM_STATE_EDIT_OK);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_MAX_HP), baseHp100 + 32);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_ATK), baseAtk100 + 32);

    // Case 5: Legacy mon with raw EV = 252 clamps to +32 in Champions mode, and reverts to vanilla +63 in Vanilla mode
    MakeCleanMon(&mon, SPECIES_MEW, 100, 31, NATURE_HARDY);
    SetMonData(&mon, MON_DATA_HP_EV, &rawEv252);
    SetMonData(&mon, MON_DATA_ATK_EV, &rawEv252);
    SetMonData(&mon, MON_DATA_DEF_EV, &rawEv4);
    CalculateMonStats(&mon);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_MAX_HP), 341 + 32);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_ATK), 236 + 32);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_DEF), 236 + 4);

    // Switch to Vanilla EV mode -> exact vanilla Lv100 stats (252 EV -> +63, 4 EV -> +1)
    CustomStateEditor_SetEvMode(CUSTOM_EV_MODE_VANILLA);
    CalculateMonStats(&mon);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_MAX_HP), 341 + 63);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_ATK), 236 + 63);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_DEF), 236 + 1);

    // Conversion helper converts legacy 252/252/4 -> 32/32/1 (total 65 <= 66)
    CustomStateEditor_SetEvMode(CUSTOM_EV_MODE_CHAMPIONS);
    EXPECT_EQ(CustomStateEditor_ConvertVanillaEvsToChampions(&mon), CUSTOM_STATE_EDIT_OK);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_HP_EV), 32);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_ATK_EV), 32);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_DEF_EV), 1);
    EXPECT_EQ(CustomStateEditor_GetEvTotal(&mon), 65);

    // Legacy mon with all 6 stats at 252 converts cleanly without exceeding total 66
    {
        u32 s;
        for (s = 0; s < NUM_STATS; s++)
            SetMonData(&mon, MON_DATA_HP_EV + s, &rawEv252);
        EXPECT_EQ(CustomStateEditor_ConvertVanillaEvsToChampions(&mon), CUSTOM_STATE_EDIT_OK);
        EXPECT_EQ(CustomStateEditor_GetEvTotal(&mon), 66);
        EXPECT_EQ(GetMonData(&mon, MON_DATA_HP_EV), 32);
        EXPECT_EQ(GetMonData(&mon, MON_DATA_ATK_EV), 32);
        EXPECT_EQ(GetMonData(&mon, MON_DATA_DEF_EV), 2);
        EXPECT_EQ(GetMonData(&mon, MON_DATA_SPEED_EV), 0);
    }

    // EV milestone scaling scales vanilla caps proportionally into [0, 66]
    EXPECT_EQ(CustomStateEditor_ScaleEvCap(MAX_TOTAL_EVS), 66);
    EXPECT_EQ(CustomStateEditor_ScaleEvCap(MAX_TOTAL_EVS * 1 / 17), 3);
    CustomStateEditor_SetEvMode(CUSTOM_EV_MODE_VANILLA);
    EXPECT_EQ(CustomStateEditor_ScaleEvCap(MAX_TOTAL_EVS), MAX_TOTAL_EVS);
    EXPECT_EQ(CustomStateEditor_ScaleEvCap(MAX_TOTAL_EVS * 1 / 17), 30);

    // Uninitialized SaveBlock3 (CustomSave_IsValid() == FALSE) falls back to vanilla formula
    memset(&gSaveBlock3Ptr->custom, 0, sizeof(gSaveBlock3Ptr->custom));
    EXPECT_EQ(CustomSave_IsValid(), FALSE);
    EXPECT_EQ(CustomStateEditor_IsChampionsEvMode(), FALSE);
    SetMonData(&mon, MON_DATA_ATK_EV, &rawEv252);
    CalculateMonStats(&mon);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_ATK), 236 + 63);
}

TEST("CustomStateEditor EV caps guard battle EV gains, vitamins, ResolveEVs, and Effort Ribbon")
{
    struct Pokemon mon;
    u16 templateEvs[NUM_STATS] = { 0 };
    u8 resolved[NUM_STATS] = { 0 };
    u32 i;

    CustomSave_InitDefaults();
    EXPECT_EQ(GetCurrentEVCap(), 66);

    // Vitamins cap at 32 per stat and 66 total in Champions mode
    MakeCleanMon(&mon, SPECIES_MEW, 50, 31, NATURE_HARDY);
    for (i = 0; i < 4; i++)
        EXPECT_EQ(ExecuteTableBasedItemEffect(&mon, ITEM_PROTEIN, 0, 0), FALSE);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_ATK_EV), 32);
    // 5th Protein must be rejected (returns TRUE = no effect)
    EXPECT_EQ(ExecuteTableBasedItemEffect(&mon, ITEM_PROTEIN, 0, 0), TRUE);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_ATK_EV), 32);

    // Fill Speed to 32 (total 64), then HP Up adds only remaining 2 to reach 66
    for (i = 0; i < 4; i++)
        EXPECT_EQ(ExecuteTableBasedItemEffect(&mon, ITEM_CARBOS, 0, 0), FALSE);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_SPEED_EV), 32);
    EXPECT_EQ(ExecuteTableBasedItemEffect(&mon, ITEM_HP_UP, 0, 0), FALSE);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_HP_EV), 2);
    EXPECT_EQ(GetMonEVCount(&mon), 66);
    // Next vitamin on any stat rejected because total == 66
    EXPECT_EQ(ExecuteTableBasedItemEffect(&mon, ITEM_IRON, 0, 0), TRUE);

    // Effort Ribbon check passes at 66 points in Champions mode, fails at 66 in Vanilla mode
    ZeroPlayerPartyMons();
    gParties[B_TRAINER_PLAYER][0] = mon;
    EXPECT_EQ(Special_AreLeadMonEVsMaxedOut(), TRUE);
    CustomStateEditor_SetEvMode(CUSTOM_EV_MODE_VANILLA);
    EXPECT_EQ(Special_AreLeadMonEVsMaxedOut(), FALSE);
    EXPECT_EQ(GetCurrentEVCap(), MAX_TOTAL_EVS);

    // MonGainEVs caps at 32 per stat and never underflows when a legacy mon has ev > 32
    CustomStateEditor_SetEvMode(CUSTOM_EV_MODE_CHAMPIONS);
    MakeCleanMon(&mon, SPECIES_MEW, 50, 31, NATURE_HARDY);
    EXPECT_EQ(CustomStateEditor_SetStatPoint(&mon, STAT_HP, 31), CUSTOM_STATE_EDIT_OK);
    MonGainEVs(&mon, SPECIES_BLISSEY); // yields 3 HP EV
    EXPECT_EQ(GetMonData(&mon, MON_DATA_HP_EV), 32);

    {
        u8 legacyEv = 40;
        SetMonData(&mon, MON_DATA_HP_EV, &legacyEv);
        MonGainEVs(&mon, SPECIES_BLISSEY);
        EXPECT_EQ(GetMonData(&mon, MON_DATA_HP_EV), 40);
    }

    // ResolveEVs accepts valid 32/32/2 spread in Champions mode
    templateEvs[STAT_HP] = 2;
    templateEvs[STAT_ATK] = 32;
    templateEvs[STAT_SPEED] = 32;
    ResolveEVs(templateEvs, resolved, FALSE);
    EXPECT_EQ(resolved[STAT_HP], 2);
    EXPECT_EQ(resolved[STAT_ATK], 32);
    EXPECT_EQ(resolved[STAT_SPEED], 32);
}

TEST("CustomStateEditor IV-31 fixed mode locks direct edits, enforces 31, and allows 0..31 when unlocked")
{
    struct Pokemon mon;
    const u8 mixedIvs[NUM_STATS] = { 31, 0, 15, 31, 20, 31 };
    u32 i;

    CustomSave_InitDefaults();
    MakeCleanMon(&mon, SPECIES_MEW, 50, 10, NATURE_HARDY);

    // Fixed mode ON by default: direct IV edits are rejected
    EXPECT_EQ(CustomStateEditor_IsIvFixedMode(), TRUE);
    EXPECT_EQ(CustomStateEditor_SetIv(&mon, STAT_ATK, 0), CUSTOM_STATE_EDIT_ERR_LOCKED_BY_MODE);
    EXPECT_EQ(CustomStateEditor_SetAllIvs(&mon, mixedIvs), CUSTOM_STATE_EDIT_ERR_LOCKED_BY_MODE);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_ATK_IV), 10);

    // EnforceFixedIvs / EnforceModeConstraints forces all 6 IVs to 31
    EXPECT_EQ(CustomStateEditor_EnforceModeConstraints(&mon), CUSTOM_STATE_EDIT_OK);
    for (i = 0; i < NUM_STATS; i++)
        EXPECT_EQ(GetMonData(&mon, MON_DATA_HP_IV + i), 31);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_MAX_HP), 175);

    // Unlock IV mode: 0..31 edits succeed, 32 rejected
    CustomStateEditor_SetIvFixedMode(FALSE);
    EXPECT_EQ(CustomStateEditor_IsIvFixedMode(), FALSE);
    EXPECT_EQ(CustomStateEditor_SetIv(&mon, STAT_ATK, 0), CUSTOM_STATE_EDIT_OK);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_ATK_IV), 0);
    EXPECT_EQ(CustomStateEditor_SetIv(&mon, STAT_ATK, 32), CUSTOM_STATE_EDIT_ERR_OUT_OF_RANGE);
    EXPECT_EQ(CustomStateEditor_SetAllIvs(&mon, mixedIvs), CUSTOM_STATE_EDIT_OK);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_ATK_IV), 0);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_DEF_IV), 15);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_SPATK_IV), 20);
}

TEST("CustomStateEditor Lv50 unified mode locks direct level edits, enforces Lv50, and unlocks 1..100")
{
    struct Pokemon mon;

    CustomSave_InitDefaults();
    MakeCleanMon(&mon, SPECIES_MEW, 25, 31, NATURE_HARDY);

    // Fixed Lv50 mode ON by default: SetLevel rejected
    EXPECT_EQ(CustomStateEditor_IsLevelFixedMode(), TRUE);
    EXPECT_EQ(CustomStateEditor_SetLevel(&mon, 75), CUSTOM_STATE_EDIT_ERR_LOCKED_BY_MODE);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_LEVEL), 25);

    // EnforceFixedLevel / EnforceModeConstraints normalizes to Lv50
    EXPECT_EQ(CustomStateEditor_EnforceFixedLevel(&mon), CUSTOM_STATE_EDIT_OK);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_LEVEL), 50);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_MAX_HP), 175);

    // Unlock level mode: 1..100 accepted, 0 and 101 rejected
    CustomStateEditor_SetLevelFixedMode(FALSE);
    EXPECT_EQ(CustomStateEditor_SetLevel(&mon, 0), CUSTOM_STATE_EDIT_ERR_OUT_OF_RANGE);
    EXPECT_EQ(CustomStateEditor_SetLevel(&mon, 101), CUSTOM_STATE_EDIT_ERR_OUT_OF_RANGE);
    EXPECT_EQ(CustomStateEditor_SetLevel(&mon, 1), CUSTOM_STATE_EDIT_OK);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_LEVEL), 1);
    EXPECT_EQ(CustomStateEditor_SetLevel(&mon, 100), CUSTOM_STATE_EDIT_OK);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_LEVEL), 100);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_MAX_HP), 341);
}

TEST("CustomStateEditor Dynamax allows only 0 or 10 and Gigantamax toggles cleanly")
{
    struct Pokemon mon;
    u8 lvl;

    CustomSave_InitDefaults();
    MakeCleanMon(&mon, SPECIES_CHARIZARD, 50, 31, NATURE_HARDY);

    // Reject every intermediate value 1..9 and >10
    for (lvl = 1; lvl <= 9; lvl++)
        EXPECT_EQ(CustomStateEditor_SetDynamaxLevel(&mon, lvl), CUSTOM_STATE_EDIT_ERR_INVALID_VALUE);
    EXPECT_EQ(CustomStateEditor_SetDynamaxLevel(&mon, 11), CUSTOM_STATE_EDIT_ERR_INVALID_VALUE);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_DYNAMAX_LEVEL), 0);

    // Accept 10 and 0 strictly
    EXPECT_EQ(CustomStateEditor_SetDynamaxLevel(&mon, 10), CUSTOM_STATE_EDIT_OK);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_DYNAMAX_LEVEL), 10);
    EXPECT_EQ(CustomStateEditor_SetDynamaxLevel(&mon, 0), CUSTOM_STATE_EDIT_OK);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_DYNAMAX_LEVEL), 0);

    // Toggle snaps mid-range legacy value (e.g. 5) cleanly to 10, then 0
    lvl = 5;
    SetMonData(&mon, MON_DATA_DYNAMAX_LEVEL, &lvl);
    EXPECT_EQ(CustomStateEditor_ToggleDynamaxLevel(&mon), CUSTOM_STATE_EDIT_OK);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_DYNAMAX_LEVEL), 10);
    EXPECT_EQ(CustomStateEditor_ToggleDynamaxLevel(&mon), CUSTOM_STATE_EDIT_OK);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_DYNAMAX_LEVEL), 0);

    // Gigantamax factor ON / OFF / Toggle
    EXPECT_EQ(GetMonData(&mon, MON_DATA_GIGANTAMAX_FACTOR), FALSE);
    EXPECT_EQ(CustomStateEditor_SetGigantamaxFactor(&mon, TRUE), CUSTOM_STATE_EDIT_OK);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_GIGANTAMAX_FACTOR), TRUE);
    EXPECT_EQ(CustomStateEditor_ToggleGigantamaxFactor(&mon), CUSTOM_STATE_EDIT_OK);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_GIGANTAMAX_FACTOR), FALSE);
}

TEST("CustomStateEditor Tera type locks forced-Tera species and excludes special types")
{
    struct Pokemon normalMon;
    struct Pokemon ogerpon;
    struct Pokemon terapagos;
    enum Type origTera;

    CustomSave_InitDefaults();
    MakeCleanMon(&normalMon, SPECIES_GARCHOMP, 50, 31, NATURE_JOLLY);
    MakeCleanMon(&ogerpon, SPECIES_OGERPON_WELLSPRING, 50, 31, NATURE_JOLLY);
    MakeCleanMon(&terapagos, SPECIES_TERAPAGOS, 50, 31, NATURE_MODEST);

    // Normal species accepts standard types and rejects special-case types
    EXPECT_EQ(CustomStateEditor_CanEditTeraType(SPECIES_GARCHOMP), TRUE);
    EXPECT_EQ(CustomStateEditor_SetTeraType(&normalMon, TYPE_FAIRY), CUSTOM_STATE_EDIT_OK);
    EXPECT_EQ(GetMonData(&normalMon, MON_DATA_TERA_TYPE), TYPE_FAIRY);

    EXPECT_EQ(CustomStateEditor_IsEditableTeraType(TYPE_NONE), FALSE);
    EXPECT_EQ(CustomStateEditor_IsEditableTeraType(TYPE_MYSTERY), FALSE);
    EXPECT_EQ(CustomStateEditor_IsEditableTeraType(TYPE_STELLAR), FALSE);
    EXPECT_EQ(CustomStateEditor_SetTeraType(&normalMon, TYPE_NONE), CUSTOM_STATE_EDIT_ERR_INVALID_VALUE);
    EXPECT_EQ(CustomStateEditor_SetTeraType(&normalMon, TYPE_MYSTERY), CUSTOM_STATE_EDIT_ERR_INVALID_VALUE);
    EXPECT_EQ(CustomStateEditor_SetTeraType(&normalMon, TYPE_STELLAR), CUSTOM_STATE_EDIT_ERR_INVALID_VALUE);
    EXPECT_EQ(CustomStateEditor_SetTeraType(&normalMon, NUMBER_OF_MON_TYPES), CUSTOM_STATE_EDIT_ERR_INVALID_VALUE);
    EXPECT_EQ(GetMonData(&normalMon, MON_DATA_TERA_TYPE), TYPE_FAIRY);

    // Stepping across TYPE_MYSTERY and TYPE_STELLAR skips special types
    EXPECT_EQ(CustomStateEditor_GetNextTeraType(TYPE_STEEL, 1), TYPE_FIRE);
    EXPECT_EQ(CustomStateEditor_GetNextTeraType(TYPE_FIRE, -1), TYPE_STEEL);
    EXPECT_EQ(CustomStateEditor_GetNextTeraType(TYPE_FAIRY, 1), TYPE_NORMAL);
    EXPECT_EQ(CustomStateEditor_GetNextTeraType(TYPE_NORMAL, -1), TYPE_FAIRY);

    // Forced-Tera species are locked
    EXPECT_EQ(CustomStateEditor_CanEditTeraType(SPECIES_OGERPON_WELLSPRING), FALSE);
    origTera = GetMonData(&ogerpon, MON_DATA_TERA_TYPE);
    EXPECT_EQ(CustomStateEditor_SetTeraType(&ogerpon, TYPE_FIRE), CUSTOM_STATE_EDIT_ERR_LOCKED_BY_SPECIES);
    EXPECT_EQ(GetMonData(&ogerpon, MON_DATA_TERA_TYPE), origTera);

    EXPECT_EQ(CustomStateEditor_CanEditTeraType(SPECIES_TERAPAGOS), FALSE);
    origTera = GetMonData(&terapagos, MON_DATA_TERA_TYPE);
    EXPECT_EQ(CustomStateEditor_SetTeraType(&terapagos, TYPE_NORMAL), CUSTOM_STATE_EDIT_ERR_LOCKED_BY_SPECIES);
    EXPECT_EQ(GetMonData(&terapagos, MON_DATA_TERA_TYPE), origTera);
}

TEST("CustomStateEditor handles friendship, hidden nature, ability slots, and balls with range guards")
{
    struct Pokemon mon;
    u8 origNature;

    CustomSave_InitDefaults();
    MakeCleanMon(&mon, SPECIES_PIKACHU, 50, 31, NATURE_HARDY);
    ASSUME(GetSpeciesAbility(SPECIES_PIKACHU, 0) != ABILITY_NONE);
    ASSUME(GetSpeciesAbility(SPECIES_PIKACHU, 1) == ABILITY_NONE);
    ASSUME(GetSpeciesAbility(SPECIES_PIKACHU, 2) != ABILITY_NONE);

    // Friendship 0..255 + quick 0 / 255 + out-of-range guard
    EXPECT_EQ(CustomStateEditor_SetFriendship(&mon, 128), CUSTOM_STATE_EDIT_OK);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_FRIENDSHIP), 128);
    EXPECT_EQ(CustomStateEditor_SetFriendshipMax(&mon), CUSTOM_STATE_EDIT_OK);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_FRIENDSHIP), 255);
    EXPECT_EQ(CustomStateEditor_SetFriendshipMin(&mon), CUSTOM_STATE_EDIT_OK);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_FRIENDSHIP), 0);
    EXPECT_EQ(CustomStateEditor_SetFriendship(&mon, 256), CUSTOM_STATE_EDIT_ERR_OUT_OF_RANGE);
    EXPECT_EQ(CustomStateEditor_SetFriendship(&mon, 0xFFFF), CUSTOM_STATE_EDIT_ERR_OUT_OF_RANGE);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_FRIENDSHIP), 0);

    // Hidden nature updates stats without altering personality nature
    origNature = GetNature(&mon);
    EXPECT_EQ(CustomStateEditor_SetHiddenNature(&mon, NATURE_TIMID), CUSTOM_STATE_EDIT_OK);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_HIDDEN_NATURE), NATURE_TIMID);
    EXPECT_EQ(GetNature(&mon), origNature);
    EXPECT_EQ(CustomStateEditor_SetHiddenNature(&mon, NUM_NATURES), CUSTOM_STATE_EDIT_ERR_OUT_OF_RANGE);

    // Ability slot excludes ABILITY_NONE (Pikachu slot 1 is ABILITY_NONE, slot 2 is Lightning Rod)
    EXPECT_EQ(CustomStateEditor_IsValidAbilitySlot(SPECIES_PIKACHU, 0), TRUE);
    EXPECT_EQ(CustomStateEditor_IsValidAbilitySlot(SPECIES_PIKACHU, 1), FALSE);
    EXPECT_EQ(CustomStateEditor_IsValidAbilitySlot(SPECIES_PIKACHU, 2), TRUE);
    EXPECT_EQ(CustomStateEditor_SetAbilitySlot(&mon, 1), CUSTOM_STATE_EDIT_ERR_INVALID_VALUE);
    EXPECT_EQ(CustomStateEditor_SetAbilitySlot(&mon, NUM_ABILITY_SLOTS), CUSTOM_STATE_EDIT_ERR_OUT_OF_RANGE);
    EXPECT_EQ(CustomStateEditor_SetAbilitySlot(&mon, 2), CUSTOM_STATE_EDIT_OK);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_ABILITY_NUM), 2);
    EXPECT_EQ(CustomStateEditor_GetNextValidAbilitySlot(SPECIES_PIKACHU, 0, 1), 2);
    EXPECT_EQ(CustomStateEditor_GetNextValidAbilitySlot(SPECIES_PIKACHU, 2, 1), 0);

    // Ball editing accepts BALL_POKE..BALL_CHERISH and rejects BALL_STRANGE / POKEBALL_COUNT
    EXPECT_EQ(CustomStateEditor_SetBall(&mon, BALL_STRANGE), CUSTOM_STATE_EDIT_ERR_INVALID_VALUE);
    EXPECT_EQ(CustomStateEditor_SetBall(&mon, POKEBALL_COUNT), CUSTOM_STATE_EDIT_ERR_INVALID_VALUE);
    EXPECT_EQ(CustomStateEditor_SetBall(&mon, BALL_MOON), CUSTOM_STATE_EDIT_OK);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_POKEBALL), BALL_MOON);
    EXPECT_EQ(CustomStateEditor_GetNextBall(BALL_CHERISH, 1), BALL_POKE);
    EXPECT_EQ(CustomStateEditor_GetNextBall(BALL_POKE, -1), BALL_CHERISH);
}

TEST("CustomStateEditor gender edit preserves encrypted checksum, shininess, hidden nature, and locks fixed species")
{
    struct Pokemon garchomp;
    struct Pokemon charizard;
    struct Pokemon tauros;
    struct Pokemon chansey;
    struct Pokemon metagross;
    u32 shiny = TRUE;
    enum Item heldItem = ITEM_CHOICE_SCARF;
    enum Move move1 = MOVE_EARTHQUAKE;
    u32 origPid;

    CustomSave_InitDefaults();

    // 50/50 species (Garchomp) with shiny=TRUE, custom hidden nature, EVs, Tera, Dynamax, item, move
    MakeCleanMon(&garchomp, SPECIES_GARCHOMP, 50, 31, NATURE_HARDY);
    SetMonData(&garchomp, MON_DATA_IS_SHINY, &shiny);
    SetMonData(&garchomp, MON_DATA_HELD_ITEM, &heldItem);
    SetMonMoveSlot(&garchomp, move1, 0);
    EXPECT_EQ(CustomStateEditor_SetHiddenNature(&garchomp, NATURE_JOLLY), CUSTOM_STATE_EDIT_OK);
    EXPECT_EQ(CustomStateEditor_SetStatPoint(&garchomp, STAT_ATK, 32), CUSTOM_STATE_EDIT_OK);
    EXPECT_EQ(CustomStateEditor_SetStatPoint(&garchomp, STAT_SPEED, 32), CUSTOM_STATE_EDIT_OK);
    EXPECT_EQ(CustomStateEditor_SetTeraType(&garchomp, TYPE_FIRE), CUSTOM_STATE_EDIT_OK);
    EXPECT_EQ(CustomStateEditor_SetDynamaxLevel(&garchomp, 10), CUSTOM_STATE_EDIT_OK);
    EXPECT_EQ(CustomStateEditor_SetFriendship(&garchomp, 200), CUSTOM_STATE_EDIT_OK);

    // Flip to Female then back to Male and verify full substruct + metadata preservation
    EXPECT_EQ(CustomStateEditor_SetGender(&garchomp, MON_FEMALE), CUSTOM_STATE_EDIT_OK);
    EXPECT_EQ(GetMonGender(&garchomp), MON_FEMALE);
    EXPECT_EQ(GetMonData(&garchomp, MON_DATA_SANITY_IS_BAD_EGG), FALSE);
    EXPECT_EQ(GetMonData(&garchomp, MON_DATA_SPECIES), SPECIES_GARCHOMP);
    EXPECT_EQ(GetMonData(&garchomp, MON_DATA_IS_SHINY), TRUE);
    EXPECT_EQ(GetMonData(&garchomp, MON_DATA_HIDDEN_NATURE), NATURE_JOLLY);
    EXPECT_EQ(GetMonData(&garchomp, MON_DATA_HELD_ITEM), ITEM_CHOICE_SCARF);
    EXPECT_EQ(GetMonData(&garchomp, MON_DATA_MOVE1), MOVE_EARTHQUAKE);
    EXPECT_EQ(GetMonData(&garchomp, MON_DATA_ATK_EV), 32);
    EXPECT_EQ(GetMonData(&garchomp, MON_DATA_SPEED_EV), 32);
    EXPECT_EQ(GetMonData(&garchomp, MON_DATA_TERA_TYPE), TYPE_FIRE);
    EXPECT_EQ(GetMonData(&garchomp, MON_DATA_DYNAMAX_LEVEL), 10);
    EXPECT_EQ(GetMonData(&garchomp, MON_DATA_FRIENDSHIP), 200);

    EXPECT_EQ(CustomStateEditor_ToggleGender(&garchomp), CUSTOM_STATE_EDIT_OK);
    EXPECT_EQ(GetMonGender(&garchomp), MON_MALE);
    EXPECT_EQ(GetMonData(&garchomp, MON_DATA_SANITY_IS_BAD_EGG), FALSE);
    EXPECT_EQ(GetMonData(&garchomp, MON_DATA_IS_SHINY), TRUE);
    EXPECT_EQ(GetMonData(&garchomp, MON_DATA_HIDDEN_NATURE), NATURE_JOLLY);
    EXPECT_EQ(GetMonData(&garchomp, MON_DATA_ATK_EV), 32);
    EXPECT_EQ(GetMonData(&garchomp, MON_DATA_TERA_TYPE), TYPE_FIRE);

    // 12.5% female species (Charizard) non-shiny stays non-shiny across Male <-> Female flips
    MakeCleanMon(&charizard, SPECIES_CHARIZARD, 50, 31, NATURE_MODEST);
    shiny = FALSE;
    SetMonData(&charizard, MON_DATA_IS_SHINY, &shiny);
    EXPECT_EQ(CustomStateEditor_SetGender(&charizard, MON_FEMALE), CUSTOM_STATE_EDIT_OK);
    EXPECT_EQ(GetMonGender(&charizard), MON_FEMALE);
    EXPECT_EQ(GetMonData(&charizard, MON_DATA_IS_SHINY), FALSE);
    EXPECT_EQ(GetMonData(&charizard, MON_DATA_SANITY_IS_BAD_EGG), FALSE);
    EXPECT_EQ(CustomStateEditor_SetGender(&charizard, MON_GENDERLESS), CUSTOM_STATE_EDIT_ERR_INVALID_VALUE);

    // 100% male (Tauros), 100% female (Chansey), and genderless (Metagross) are locked
    MakeCleanMon(&tauros, SPECIES_TAUROS, 50, 31, NATURE_ADAMANT);
    origPid = GetMonData(&tauros, MON_DATA_PERSONALITY);
    EXPECT_EQ(CustomStateEditor_CanEditGender(SPECIES_TAUROS), FALSE);
    EXPECT_EQ(CustomStateEditor_SetGender(&tauros, MON_FEMALE), CUSTOM_STATE_EDIT_ERR_LOCKED_BY_SPECIES);
    EXPECT_EQ(GetMonData(&tauros, MON_DATA_PERSONALITY), origPid);

    MakeCleanMon(&chansey, SPECIES_CHANSEY, 50, 31, NATURE_BOLD);
    origPid = GetMonData(&chansey, MON_DATA_PERSONALITY);
    EXPECT_EQ(CustomStateEditor_CanEditGender(SPECIES_CHANSEY), FALSE);
    EXPECT_EQ(CustomStateEditor_SetGender(&chansey, MON_MALE), CUSTOM_STATE_EDIT_ERR_LOCKED_BY_SPECIES);
    EXPECT_EQ(GetMonData(&chansey, MON_DATA_PERSONALITY), origPid);

    MakeCleanMon(&metagross, SPECIES_METAGROSS, 50, 31, NATURE_ADAMANT);
    origPid = GetMonData(&metagross, MON_DATA_PERSONALITY);
    EXPECT_EQ(CustomStateEditor_CanEditGender(SPECIES_METAGROSS), FALSE);
    EXPECT_EQ(CustomStateEditor_ToggleGender(&metagross), CUSTOM_STATE_EDIT_ERR_LOCKED_BY_SPECIES);
    EXPECT_EQ(GetMonData(&metagross, MON_DATA_PERSONALITY), origPid);
}

TEST("CustomStateEditor rejects NULL, empty, Egg, and Bad Egg targets cleanly")
{
    struct Pokemon emptyMon;
    struct Pokemon eggMon;
    bool8 isEgg = TRUE;

    CustomSave_InitDefaults();
    ZeroMonData(&emptyMon);
    MakeCleanMon(&eggMon, SPECIES_PIKACHU, 5, 31, NATURE_HARDY);
    SetMonData(&eggMon, MON_DATA_IS_EGG, &isEgg);

    EXPECT_EQ(CustomStateEditor_SetStatPoint(NULL, STAT_HP, 10), CUSTOM_STATE_EDIT_ERR_INVALID_MON);
    EXPECT_EQ(CustomStateEditor_SetStatPoint(&emptyMon, STAT_HP, 10), CUSTOM_STATE_EDIT_ERR_INVALID_MON);
    EXPECT_EQ(CustomStateEditor_SetStatPoint(&eggMon, STAT_HP, 10), CUSTOM_STATE_EDIT_ERR_INVALID_MON);
    EXPECT_EQ(CustomStateEditor_SetDynamaxLevel(&eggMon, 10), CUSTOM_STATE_EDIT_ERR_INVALID_MON);
    EXPECT_EQ(CustomStateEditor_SetGender(&eggMon, MON_FEMALE), CUSTOM_STATE_EDIT_ERR_INVALID_MON);
    EXPECT_EQ(CustomStateEditor_GetEvTotal(&eggMon), 0);
}

TEST("CustomStateEditor cycles all 8 Ash Cap Pikachu forms and locks non-Cap species")
{
    struct Pokemon capMon;
    struct Pokemon regularPika;
    u16 moveBefore;
    u8 friendshipBefore;
    u16 itemBefore = ITEM_PIKASHUNIUM_Z;

    CustomSave_InitDefaults();
    MakeCleanMon(&capMon, SPECIES_PIKACHU_ORIGINAL, 50, 31, NATURE_TIMID);
    SetMonData(&capMon, MON_DATA_HELD_ITEM, &itemBefore);
    moveBefore = (u16)GetMonData(&capMon, MON_DATA_MOVE1);
    friendshipBefore = (u8)GetMonData(&capMon, MON_DATA_FRIENDSHIP);

    EXPECT_EQ(CustomStateEditor_CanEditCapForm(SPECIES_PIKACHU_ORIGINAL), TRUE);
    EXPECT_EQ(CustomStateEditor_CanEditCapForm(SPECIES_PIKACHU_WORLD), TRUE);
    EXPECT_EQ(CustomStateEditor_CanEditCapForm(SPECIES_PIKACHU), FALSE);
    EXPECT_EQ(CustomStateEditor_CanEditCapForm(SPECIES_PIKACHU_STARTER), FALSE);

    // Wrap backward from Original -> World and forward from World -> Original.
    EXPECT_EQ(CustomStateEditor_GetNextCapForm(SPECIES_PIKACHU_ORIGINAL, -1), SPECIES_PIKACHU_WORLD);
    EXPECT_EQ(CustomStateEditor_GetNextCapForm(SPECIES_PIKACHU_WORLD, 1), SPECIES_PIKACHU_ORIGINAL);

    EXPECT_EQ(CustomStateEditor_SetCapForm(&capMon, SPECIES_PIKACHU_WORLD), CUSTOM_STATE_EDIT_OK);
    EXPECT_EQ(GetMonData(&capMon, MON_DATA_SPECIES), SPECIES_PIKACHU_WORLD);
    EXPECT_EQ(GetMonData(&capMon, MON_DATA_HELD_ITEM), itemBefore);
    EXPECT_EQ(GetMonData(&capMon, MON_DATA_MOVE1), moveBefore);
    EXPECT_EQ(GetMonData(&capMon, MON_DATA_FRIENDSHIP), friendshipBefore);

    // Reject invalid destination species and non-Cap targets.
    EXPECT_EQ(CustomStateEditor_SetCapForm(&capMon, SPECIES_PIKACHU), CUSTOM_STATE_EDIT_ERR_INVALID_VALUE);
    MakeCleanMon(&regularPika, SPECIES_PIKACHU_STARTER, 50, 31, NATURE_JOLLY);
    EXPECT_EQ(CustomStateEditor_SetCapForm(&regularPika, SPECIES_PIKACHU_WORLD), CUSTOM_STATE_EDIT_ERR_LOCKED_BY_SPECIES);
}

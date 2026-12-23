#include "global.h"
#include "event_data.h"
#include "main.h"
#include "pokemon.h"
#include "pokemon_storage_system.h"
#include "random.h"
#include "script.h"
#include "sound.h"
#include "task.h"
#include "constants/abilities.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/pokeball.h"
#include "constants/pokemon.h"
#include "constants/songs.h"
#include "constants/species.h"
#include "custom/mgba_ext.h"
#include "custom/move_editor_ui.h"
#include "custom/save_data.h"
#include "custom/state_editor.h"
#include "custom/state_editor_ui.h"

#if CUSTOM_MGBA_EXT && CUSTOM_STATE_EDITOR

/*
 * Maps UI display stat index (0..5: HP, Atk, Def, SpA, SpD, Spe) to pokeemerald's
 * enum Stat (where STAT_SPEED == 3 precedes STAT_SPATK == 4).
 */
static const enum Stat sUiStatToEnumStat[NUM_STATS] =
{
    STAT_HP,
    STAT_ATK,
    STAT_DEF,
    STAT_SPATK,
    STAT_SPDEF,
    STAT_SPEED,
};

/* Compact UTF-8 Japanese status toasts (all verified <= 48 B including NUL). */
/* プリセット: AS振り (A32/S32/H2) (39 B) */
static const u8 sMsgPresetAtkSpe[] = { 0xE3, 0x83, 0x97, 0xE3, 0x83, 0xAA, 0xE3, 0x82, 0xBB, 0xE3, 0x83, 0x83, 0xE3, 0x83, 0x88, 0x3A, 0x20, 0x41, 0x53, 0xE6, 0x8C, 0xAF, 0xE3, 0x82, 0x8A, 0x20, 0x28, 0x41, 0x33, 0x32, 0x2F, 0x53, 0x33, 0x32, 0x2F, 0x48, 0x32, 0x29, 0x00 };
/* プリセット: CS振り (C32/S32/H2) (39 B) */
static const u8 sMsgPresetSpaSpe[] = { 0xE3, 0x83, 0x97, 0xE3, 0x83, 0xAA, 0xE3, 0x82, 0xBB, 0xE3, 0x83, 0x83, 0xE3, 0x83, 0x88, 0x3A, 0x20, 0x43, 0x53, 0xE6, 0x8C, 0xAF, 0xE3, 0x82, 0x8A, 0x20, 0x28, 0x43, 0x33, 0x32, 0x2F, 0x53, 0x33, 0x32, 0x2F, 0x48, 0x32, 0x29, 0x00 };
/* プリセット: HA振り (H32/A32/B2) (39 B) */
static const u8 sMsgPresetHpAtk[] = { 0xE3, 0x83, 0x97, 0xE3, 0x83, 0xAA, 0xE3, 0x82, 0xBB, 0xE3, 0x83, 0x83, 0xE3, 0x83, 0x88, 0x3A, 0x20, 0x48, 0x41, 0xE6, 0x8C, 0xAF, 0xE3, 0x82, 0x8A, 0x20, 0x28, 0x48, 0x33, 0x32, 0x2F, 0x41, 0x33, 0x32, 0x2F, 0x42, 0x32, 0x29, 0x00 };
/* プリセット: HC振り (H32/C32/D2) (39 B) */
static const u8 sMsgPresetHpSpa[] = { 0xE3, 0x83, 0x97, 0xE3, 0x83, 0xAA, 0xE3, 0x82, 0xBB, 0xE3, 0x83, 0x83, 0xE3, 0x83, 0x88, 0x3A, 0x20, 0x48, 0x43, 0xE6, 0x8C, 0xAF, 0xE3, 0x82, 0x8A, 0x20, 0x28, 0x48, 0x33, 0x32, 0x2F, 0x43, 0x33, 0x32, 0x2F, 0x44, 0x32, 0x29, 0x00 };
/* プリセット: HB振り (H32/B32/D2) (39 B) */
static const u8 sMsgPresetHpDef[] = { 0xE3, 0x83, 0x97, 0xE3, 0x83, 0xAA, 0xE3, 0x82, 0xBB, 0xE3, 0x83, 0x83, 0xE3, 0x83, 0x88, 0x3A, 0x20, 0x48, 0x42, 0xE6, 0x8C, 0xAF, 0xE3, 0x82, 0x8A, 0x20, 0x28, 0x48, 0x33, 0x32, 0x2F, 0x42, 0x33, 0x32, 0x2F, 0x44, 0x32, 0x29, 0x00 };
/* 能力ポイントを全クリアしました (46 B) */
static const u8 sMsgEvCleared[] = { 0xE8, 0x83, 0xBD, 0xE5, 0x8A, 0x9B, 0xE3, 0x83, 0x9D, 0xE3, 0x82, 0xA4, 0xE3, 0x83, 0xB3, 0xE3, 0x83, 0x88, 0xE3, 0x82, 0x92, 0xE5, 0x85, 0xA8, 0xE3, 0x82, 0xAF, 0xE3, 0x83, 0xAA, 0xE3, 0x82, 0xA2, 0xE3, 0x81, 0x97, 0xE3, 0x81, 0xBE, 0xE3, 0x81, 0x97, 0xE3, 0x81, 0x9F, 0x00 };
/* この能力の上限に達しています (43 B) */
static const u8 sMsgEvPerStatCap[] = { 0xE3, 0x81, 0x93, 0xE3, 0x81, 0xAE, 0xE8, 0x83, 0xBD, 0xE5, 0x8A, 0x9B, 0xE3, 0x81, 0xAE, 0xE4, 0xB8, 0x8A, 0xE9, 0x99, 0x90, 0xE3, 0x81, 0xAB, 0xE9, 0x81, 0x94, 0xE3, 0x81, 0x97, 0xE3, 0x81, 0xA6, 0xE3, 0x81, 0x84, 0xE3, 0x81, 0xBE, 0xE3, 0x81, 0x99, 0x00 };
/* 合計上限に達しています (34 B) */
static const u8 sMsgEvTotalCap[] = { 0xE5, 0x90, 0x88, 0xE8, 0xA8, 0x88, 0xE4, 0xB8, 0x8A, 0xE9, 0x99, 0x90, 0xE3, 0x81, 0xAB, 0xE9, 0x81, 0x94, 0xE3, 0x81, 0x97, 0xE3, 0x81, 0xA6, 0xE3, 0x81, 0x84, 0xE3, 0x81, 0xBE, 0xE3, 0x81, 0x99, 0x00 };
/* 能力ポイントは0が下限です (38 B) */
static const u8 sMsgEvMin[] = { 0xE8, 0x83, 0xBD, 0xE5, 0x8A, 0x9B, 0xE3, 0x83, 0x9D, 0xE3, 0x82, 0xA4, 0xE3, 0x83, 0xB3, 0xE3, 0x83, 0x88, 0xE3, 0x81, 0xAF, 0x30, 0xE3, 0x81, 0x8C, 0xE4, 0xB8, 0x8B, 0xE9, 0x99, 0x90, 0xE3, 0x81, 0xA7, 0xE3, 0x81, 0x99, 0x00 };
/* 個体値31固定中(オプションで解除) (47 B) */
static const u8 sMsgIvLocked[] = { 0xE5, 0x80, 0x8B, 0xE4, 0xBD, 0x93, 0xE5, 0x80, 0xA4, 0x33, 0x31, 0xE5, 0x9B, 0xBA, 0xE5, 0xAE, 0x9A, 0xE4, 0xB8, 0xAD, 0x28, 0xE3, 0x82, 0xAA, 0xE3, 0x83, 0x97, 0xE3, 0x82, 0xB7, 0xE3, 0x83, 0xA7, 0xE3, 0x83, 0xB3, 0xE3, 0x81, 0xA7, 0xE8, 0xA7, 0xA3, 0xE9, 0x99, 0xA4, 0x29, 0x00 };
/* 全個体値を31(6V)へ統一しました (43 B) */
static const u8 sMsgIvEnforced[] = { 0xE5, 0x85, 0xA8, 0xE5, 0x80, 0x8B, 0xE4, 0xBD, 0x93, 0xE5, 0x80, 0xA4, 0xE3, 0x82, 0x92, 0x33, 0x31, 0x28, 0x36, 0x56, 0x29, 0xE3, 0x81, 0xB8, 0xE7, 0xB5, 0xB1, 0xE4, 0xB8, 0x80, 0xE3, 0x81, 0x97, 0xE3, 0x81, 0xBE, 0xE3, 0x81, 0x97, 0xE3, 0x81, 0x9F, 0x00 };
/* 個体値は0〜31の範囲です (34 B) */
static const u8 sMsgIvRange[] = { 0xE5, 0x80, 0x8B, 0xE4, 0xBD, 0x93, 0xE5, 0x80, 0xA4, 0xE3, 0x81, 0xAF, 0x30, 0xE3, 0x80, 0x9C, 0x33, 0x31, 0xE3, 0x81, 0xAE, 0xE7, 0xAF, 0x84, 0xE5, 0x9B, 0xB2, 0xE3, 0x81, 0xA7, 0xE3, 0x81, 0x99, 0x00 };
/* Lv50固定中(オプションで解除) (40 B) */
static const u8 sMsgLvLocked[] = { 0x4C, 0x76, 0x35, 0x30, 0xE5, 0x9B, 0xBA, 0xE5, 0xAE, 0x9A, 0xE4, 0xB8, 0xAD, 0x28, 0xE3, 0x82, 0xAA, 0xE3, 0x83, 0x97, 0xE3, 0x82, 0xB7, 0xE3, 0x83, 0xA7, 0xE3, 0x83, 0xB3, 0xE3, 0x81, 0xA7, 0xE8, 0xA7, 0xA3, 0xE9, 0x99, 0xA4, 0x29, 0x00 };
/* レベルをLv50へ統一しました (38 B) */
static const u8 sMsgLvEnforced[] = { 0xE3, 0x83, 0xAC, 0xE3, 0x83, 0x99, 0xE3, 0x83, 0xAB, 0xE3, 0x82, 0x92, 0x4C, 0x76, 0x35, 0x30, 0xE3, 0x81, 0xB8, 0xE7, 0xB5, 0xB1, 0xE4, 0xB8, 0x80, 0xE3, 0x81, 0x97, 0xE3, 0x81, 0xBE, 0xE3, 0x81, 0x97, 0xE3, 0x81, 0x9F, 0x00 };
/* 編集可能なレベル範囲外です (40 B) */
static const u8 sMsgLvRange[] = { 0xE7, 0xB7, 0xA8, 0xE9, 0x9B, 0x86, 0xE5, 0x8F, 0xAF, 0xE8, 0x83, 0xBD, 0xE3, 0x81, 0xAA, 0xE3, 0x83, 0xAC, 0xE3, 0x83, 0x99, 0xE3, 0x83, 0xAB, 0xE7, 0xAF, 0x84, 0xE5, 0x9B, 0xB2, 0xE5, 0xA4, 0x96, 0xE3, 0x81, 0xA7, 0xE3, 0x81, 0x99, 0x00 };
/* 性格を本来の性格へ戻しました (43 B) */
static const u8 sMsgNatureReset[] = { 0xE6, 0x80, 0xA7, 0xE6, 0xA0, 0xBC, 0xE3, 0x82, 0x92, 0xE6, 0x9C, 0xAC, 0xE6, 0x9D, 0xA5, 0xE3, 0x81, 0xAE, 0xE6, 0x80, 0xA7, 0xE6, 0xA0, 0xBC, 0xE3, 0x81, 0xB8, 0xE6, 0x88, 0xBB, 0xE3, 0x81, 0x97, 0xE3, 0x81, 0xBE, 0xE3, 0x81, 0x97, 0xE3, 0x81, 0x9F, 0x00 };
/* 変更できる別特性がありません (43 B) */
static const u8 sMsgAbilitySingle[] = { 0xE5, 0xA4, 0x89, 0xE6, 0x9B, 0xB4, 0xE3, 0x81, 0xA7, 0xE3, 0x81, 0x8D, 0xE3, 0x82, 0x8B, 0xE5, 0x88, 0xA5, 0xE7, 0x89, 0xB9, 0xE6, 0x80, 0xA7, 0xE3, 0x81, 0x8C, 0xE3, 0x81, 0x82, 0xE3, 0x82, 0x8A, 0xE3, 0x81, 0xBE, 0xE3, 0x81, 0x9B, 0xE3, 0x82, 0x93, 0x00 };
/* この種族は性別を変更できません (46 B) */
static const u8 sMsgGenderLocked[] = { 0xE3, 0x81, 0x93, 0xE3, 0x81, 0xAE, 0xE7, 0xA8, 0xAE, 0xE6, 0x97, 0x8F, 0xE3, 0x81, 0xAF, 0xE6, 0x80, 0xA7, 0xE5, 0x88, 0xA5, 0xE3, 0x82, 0x92, 0xE5, 0xA4, 0x89, 0xE6, 0x9B, 0xB4, 0xE3, 0x81, 0xA7, 0xE3, 0x81, 0x8D, 0xE3, 0x81, 0xBE, 0xE3, 0x81, 0x9B, 0xE3, 0x82, 0x93, 0x00 };
/* この種族はテラスタイプ固定です (46 B) */
static const u8 sMsgTeraLocked[] = { 0xE3, 0x81, 0x93, 0xE3, 0x81, 0xAE, 0xE7, 0xA8, 0xAE, 0xE6, 0x97, 0x8F, 0xE3, 0x81, 0xAF, 0xE3, 0x83, 0x86, 0xE3, 0x83, 0xA9, 0xE3, 0x82, 0xB9, 0xE3, 0x82, 0xBF, 0xE3, 0x82, 0xA4, 0xE3, 0x83, 0x97, 0xE5, 0x9B, 0xBA, 0xE5, 0xAE, 0x9A, 0xE3, 0x81, 0xA7, 0xE3, 0x81, 0x99, 0x00 };
/* なつき度は0〜255の範囲です (38 B) */
static const u8 sMsgFriendRange[] = { 0xE3, 0x81, 0xAA, 0xE3, 0x81, 0xA4, 0xE3, 0x81, 0x8D, 0xE5, 0xBA, 0xA6, 0xE3, 0x81, 0xAF, 0x30, 0xE3, 0x80, 0x9C, 0x32, 0x35, 0x35, 0xE3, 0x81, 0xAE, 0xE7, 0xAF, 0x84, 0xE5, 0x9B, 0xB2, 0xE3, 0x81, 0xA7, 0xE3, 0x81, 0x99, 0x00 };
/* なつき度を255(最大)にしました (42 B) */
static const u8 sMsgFriendMax[] = { 0xE3, 0x81, 0xAA, 0xE3, 0x81, 0xA4, 0xE3, 0x81, 0x8D, 0xE5, 0xBA, 0xA6, 0xE3, 0x82, 0x92, 0x32, 0x35, 0x35, 0x28, 0xE6, 0x9C, 0x80, 0xE5, 0xA4, 0xA7, 0x29, 0xE3, 0x81, 0xAB, 0xE3, 0x81, 0x97, 0xE3, 0x81, 0xBE, 0xE3, 0x81, 0x97, 0xE3, 0x81, 0x9F, 0x00 };
/* なつき度を0(最小)にしました (40 B) */
static const u8 sMsgFriendMin[] = { 0xE3, 0x81, 0xAA, 0xE3, 0x81, 0xA4, 0xE3, 0x81, 0x8D, 0xE5, 0xBA, 0xA6, 0xE3, 0x82, 0x92, 0x30, 0x28, 0xE6, 0x9C, 0x80, 0xE5, 0xB0, 0x8F, 0x29, 0xE3, 0x81, 0xAB, 0xE3, 0x81, 0x97, 0xE3, 0x81, 0xBE, 0xE3, 0x81, 0x97, 0xE3, 0x81, 0x9F, 0x00 };
/* ダイマックスLvを10にしました (41 B) */
static const u8 sMsgDynamaxMax[] = { 0xE3, 0x83, 0x80, 0xE3, 0x82, 0xA4, 0xE3, 0x83, 0x9E, 0xE3, 0x83, 0x83, 0xE3, 0x82, 0xAF, 0xE3, 0x82, 0xB9, 0x4C, 0x76, 0xE3, 0x82, 0x92, 0x31, 0x30, 0xE3, 0x81, 0xAB, 0xE3, 0x81, 0x97, 0xE3, 0x81, 0xBE, 0xE3, 0x81, 0x97, 0xE3, 0x81, 0x9F, 0x00 };
/* ダイマックスLvを0にしました (40 B) */
static const u8 sMsgDynamaxOff[] = { 0xE3, 0x83, 0x80, 0xE3, 0x82, 0xA4, 0xE3, 0x83, 0x9E, 0xE3, 0x83, 0x83, 0xE3, 0x82, 0xAF, 0xE3, 0x82, 0xB9, 0x4C, 0x76, 0xE3, 0x82, 0x92, 0x30, 0xE3, 0x81, 0xAB, 0xE3, 0x81, 0x97, 0xE3, 0x81, 0xBE, 0xE3, 0x81, 0x97, 0xE3, 0x81, 0x9F, 0x00 };
/* 編集対象を切り替えました (37 B) */
static const u8 sMsgSwitchedMon[] = { 0xE7, 0xB7, 0xA8, 0xE9, 0x9B, 0x86, 0xE5, 0xAF, 0xBE, 0xE8, 0xB1, 0xA1, 0xE3, 0x82, 0x92, 0xE5, 0x88, 0x87, 0xE3, 0x82, 0x8A, 0xE6, 0x9B, 0xBF, 0xE3, 0x81, 0x88, 0xE3, 0x81, 0xBE, 0xE3, 0x81, 0x97, 0xE3, 0x81, 0x9F, 0x00 };
/* 他に編集できる個体がいません (43 B) */
static const u8 sMsgNoOtherMon[] = { 0xE4, 0xBB, 0x96, 0xE3, 0x81, 0xAB, 0xE7, 0xB7, 0xA8, 0xE9, 0x9B, 0x86, 0xE3, 0x81, 0xA7, 0xE3, 0x81, 0x8D, 0xE3, 0x82, 0x8B, 0xE5, 0x80, 0x8B, 0xE4, 0xBD, 0x93, 0xE3, 0x81, 0x8C, 0xE3, 0x81, 0x84, 0xE3, 0x81, 0xBE, 0xE3, 0x81, 0x9B, 0xE3, 0x82, 0x93, 0x00 };
/* 技の変更を反映しました (34 B) */
static const u8 sMsgMovesUpdated[] = { 0xE6, 0x8A, 0x80, 0xE3, 0x81, 0xAE, 0xE5, 0xA4, 0x89, 0xE6, 0x9B, 0xB4, 0xE3, 0x82, 0x92, 0xE5, 0x8F, 0x8D, 0xE6, 0x98, 0xA0, 0xE3, 0x81, 0x97, 0xE3, 0x81, 0xBE, 0xE3, 0x81, 0x97, 0xE3, 0x81, 0x9F, 0x00 };

static const u8 *const sPresetToastMessages[CUSTOM_STAT_PRESET_COUNT] =
{
    [CUSTOM_STAT_PRESET_CLEAR]      = sMsgEvCleared,
    [CUSTOM_STAT_PRESET_ATK_SPE_HP] = sMsgPresetAtkSpe,
    [CUSTOM_STAT_PRESET_SPA_SPE_HP] = sMsgPresetSpaSpe,
    [CUSTOM_STAT_PRESET_HP_ATK_DEF] = sMsgPresetHpAtk,
    [CUSTOM_STAT_PRESET_HP_SPA_SPD] = sMsgPresetHpSpa,
    [CUSTOM_STAT_PRESET_HP_DEF_SPD] = sMsgPresetHpDef,
};

struct CustomStateEditorUiState
{
    bool8 active;
    bool8 launchedFromScript;
    bool8 editingMoves;
    u8 sourceKind;  /* enum CustomMgbaStatusSourceKind */
    u8 sourceBoxId; /* 0..TOTAL_BOXES_COUNT-1, or 0xFF for Party */
    u8 sourceSlot;  /* Party [0..5] or Box [0..29] */
    u8 activeTab;   /* enum CustomMgbaStatusTab */
    u8 cursorRow;
    u8 presetIndex; /* enum CustomStatPointPreset */
    u8 statusCode;  /* enum CustomStateEditorResult */
    u16 prevVkeys;
    u8 statusUtf8[48];
};

static EWRAM_DATA struct CustomStateEditorUiState sUiState = {0};

static u8 GetTabRowCount(u8 tab)
{
    // Return the exact row count owned by each HPT3 tab.
    switch (tab)
    {
    case CUSTOM_MGBA_STATUS_TAB_EV:
        return CUSTOM_STATUS_ROW_EV_COUNT;
    case CUSTOM_MGBA_STATUS_TAB_IV_LV:
        return CUSTOM_STATUS_ROW_IV_LV_COUNT;
    case CUSTOM_MGBA_STATUS_TAB_TRAITS:
        return CUSTOM_STATUS_ROW_TRAITS_COUNT;
    case CUSTOM_MGBA_STATUS_TAB_GIMMICK:
        return CUSTOM_STATUS_ROW_GIMMICK_COUNT;
    default:
        return CUSTOM_STATUS_ROW_EV_COUNT;
    }
}

static void SetStatusFeedback(enum CustomStateEditorResult code, const u8 *utf8)
{
    u32 i;

    sUiState.statusCode = (u8)code;

    // Clear toast when no message is requested.
    if (utf8 == NULL)
    {
        sUiState.statusUtf8[0] = 0;
        return;
    }

    // Copy raw UTF-8 bytes up to buffer limit - 1 with guaranteed NUL terminator.
    for (i = 0; i + 1 < sizeof(sUiState.statusUtf8) && utf8[i] != 0; i++)
        sUiState.statusUtf8[i] = utf8[i];
    sUiState.statusUtf8[i] = 0;
}

static bool32 IsEditablePartySlot(u8 slot)
{
    struct Pokemon *mon;
    enum Species species;

    // Reject out-of-range party indices.
    if (slot >= PARTY_SIZE)
        return FALSE;

    // Reject empty slots, Eggs, and corrupted Bad Eggs.
    mon = &gParties[B_TRAINER_PLAYER][slot];
    if (!GetMonData(mon, MON_DATA_SANITY_HAS_SPECIES)
     || GetMonData(mon, MON_DATA_SANITY_IS_EGG)
     || GetMonData(mon, MON_DATA_SANITY_IS_BAD_EGG))
        return FALSE;

    // Verify decrypted species ID is valid and checksum stayed clean.
    species = GetMonData(mon, MON_DATA_SPECIES);
    if (GetMonData(mon, MON_DATA_SANITY_IS_BAD_EGG) || species == SPECIES_NONE || species >= NUM_SPECIES)
        return FALSE;

    // Confirmed editable party member.
    return TRUE;
}

static bool32 IsEditableBoxSlot(u8 boxId, u8 boxSlot)
{
    struct BoxPokemon *boxMon;
    enum Species species;

    // Reject uninitialized PC storage or out-of-range coordinates.
    if (gPokemonStoragePtr == NULL || boxId >= TOTAL_BOXES_COUNT || boxSlot >= IN_BOX_COUNT)
        return FALSE;

    // Reject empty cells, Eggs, and Bad Eggs.
    boxMon = &gPokemonStoragePtr->boxes[boxId][boxSlot];
    if (!GetBoxMonData(boxMon, MON_DATA_SANITY_HAS_SPECIES)
     || GetBoxMonData(boxMon, MON_DATA_SANITY_IS_EGG)
     || GetBoxMonData(boxMon, MON_DATA_SANITY_IS_BAD_EGG))
        return FALSE;

    // Verify decrypted species ID is valid and checksum stayed clean.
    species = GetBoxMonData(boxMon, MON_DATA_SPECIES);
    if (GetBoxMonData(boxMon, MON_DATA_SANITY_IS_BAD_EGG) || species == SPECIES_NONE || species >= NUM_SPECIES)
        return FALSE;

    // Confirmed editable PC Box Pokemon.
    return TRUE;
}

static bool32 LoadActiveMon(struct Pokemon *outMon)
{
    // Guard NULL output buffer or inactive editor state.
    if (outMon == NULL || !sUiState.active)
        return FALSE;

    // Load either a live copy from gParties[B_TRAINER_PLAYER] or materialize the target BoxPokemon.
    if (sUiState.sourceKind == CUSTOM_MGBA_STATUS_SOURCE_PARTY)
    {
        if (!IsEditablePartySlot(sUiState.sourceSlot))
            return FALSE;
        *outMon = gParties[B_TRAINER_PLAYER][sUiState.sourceSlot];
        CalculateMonStats(outMon);
        return TRUE;
    }

    if (!IsEditableBoxSlot(sUiState.sourceBoxId, sUiState.sourceSlot))
        return FALSE;

    BoxMonToMon(&gPokemonStoragePtr->boxes[sUiState.sourceBoxId][sUiState.sourceSlot], outMon);

    // Valid working struct Pokemon ready for inspection or state_editor mutation.
    return TRUE;
}

static void CommitActiveMon(const struct Pokemon *mon)
{
    // Guard NULL source or inactive state.
    if (mon == NULL || !sUiState.active)
        return;

    // Persist immediately into gParties[B_TRAINER_PLAYER] or backing BoxPokemon slot.
    if (sUiState.sourceKind == CUSTOM_MGBA_STATUS_SOURCE_PARTY)
    {
        if (sUiState.sourceSlot < PARTY_SIZE)
            gParties[B_TRAINER_PLAYER][sUiState.sourceSlot] = *mon;
        return;
    }

    if (gPokemonStoragePtr != NULL
     && sUiState.sourceBoxId < TOTAL_BOXES_COUNT
     && sUiState.sourceSlot < IN_BOX_COUNT)
    {
        gPokemonStoragePtr->boxes[sUiState.sourceBoxId][sUiState.sourceSlot] = mon->box;
    }
}

static void CountSourceOrdinals(u8 *outOrdinal, u8 *outTotal)
{
    u8 total = 0;
    u8 ordinal = 0;
    u8 i;

    if (sUiState.sourceKind == CUSTOM_MGBA_STATUS_SOURCE_PARTY)
    {
        for (i = 0; i < PARTY_SIZE; i++)
        {
            if (!IsEditablePartySlot(i))
                continue;
            total++;
            if (i == sUiState.sourceSlot)
                ordinal = total;
        }
    }
    else
    {
        for (i = 0; i < IN_BOX_COUNT; i++)
        {
            if (!IsEditableBoxSlot(sUiState.sourceBoxId, i))
                continue;
            total++;
            if (i == sUiState.sourceSlot)
                ordinal = total;
        }
    }

    if (outOrdinal != NULL)
        *outOrdinal = ordinal;
    if (outTotal != NULL)
        *outTotal = total;
}

static bool32 SwitchToNextTargetMon(void)
{
    u8 limit;
    u8 step;

    limit = (sUiState.sourceKind == CUSTOM_MGBA_STATUS_SOURCE_PARTY) ? PARTY_SIZE : IN_BOX_COUNT;

    // Scan forward with wrap-around for the next non-empty, non-egg Pokemon in the same container.
    for (step = 1; step < limit; step++)
    {
        u8 cand = (u8)((sUiState.sourceSlot + step) % limit);
        bool32 valid = (sUiState.sourceKind == CUSTOM_MGBA_STATUS_SOURCE_PARTY)
            ? IsEditablePartySlot(cand)
            : IsEditableBoxSlot(sUiState.sourceBoxId, cand);
        if (valid)
        {
            sUiState.sourceSlot = cand;
            sUiState.presetIndex = CUSTOM_STAT_PRESET_CLEAR;
            SetStatusFeedback(CUSTOM_STATE_EDIT_OK, sMsgSwitchedMon);
            return TRUE;
        }
    }

    // Only one editable Pokemon exists in the current container.
    SetStatusFeedback(CUSTOM_STATE_EDIT_OK, sMsgNoOtherMon);
    return FALSE;
}

static void HandleEvTabAction(struct Pokemon *mon, u16 newKeys, u16 newlyPressedVkeys)
{
    u8 row = (sUiState.cursorRow < CUSTOM_STATUS_ROW_EV_COUNT) ? sUiState.cursorRow : 0u;
    enum Stat stat = sUiStatToEnumStat[row];
    u8 curEv = (u8)GetMonData(mon, MON_DATA_HP_EV + stat);
    enum CustomStateEditorResult res;

    // SELECT clears all 6 ability points / EVs to 0.
    if (newKeys & SELECT_BUTTON)
    {
        res = CustomStateEditor_ClearAllStatPoints(mon);
        if (res == CUSTOM_STATE_EDIT_OK)
        {
            CommitActiveMon(mon);
            sUiState.presetIndex = CUSTOM_STAT_PRESET_CLEAR;
            SetStatusFeedback(res, sMsgEvCleared);
            PlaySE(SE_SELECT);
        }
        else
        {
            SetStatusFeedback(res, NULL);
            PlaySE(SE_BOO);
        }
        return;
    }

    // Virtual [X] or START cycles Champions 32/32/2 presets (skipping CLEAR=0).
    if ((newlyPressedVkeys & CUSTOM_MGBA_VKEY_X) || (newKeys & START_BUTTON))
    {
        u8 nextPreset = (u8)(sUiState.presetIndex + 1u);
        if (nextPreset >= CUSTOM_STAT_PRESET_COUNT || nextPreset == CUSTOM_STAT_PRESET_CLEAR)
            nextPreset = CUSTOM_STAT_PRESET_ATK_SPE_HP;

        res = CustomStateEditor_ApplyStatPointPreset(mon, (enum CustomStatPointPreset)nextPreset);
        if (res == CUSTOM_STATE_EDIT_OK)
        {
            CommitActiveMon(mon);
            sUiState.presetIndex = nextPreset;
            SetStatusFeedback(res, sPresetToastMessages[nextPreset]);
            PlaySE(SE_SELECT);
        }
        else
        {
            SetStatusFeedback(res, sMsgEvTotalCap);
            PlaySE(SE_BOO);
        }
        return;
    }

    // A quickly toggles the focused stat between 0 and its maximum legal investment.
    if (newKeys & A_BUTTON)
    {
        u8 maxLegal = CustomStateEditor_GetMaxEditableEvForStat(mon, stat);
        u16 target = (curEv < maxLegal) ? maxLegal : 0u;
        res = CustomStateEditor_SetStatPoint(mon, stat, target);
        if (res == CUSTOM_STATE_EDIT_OK)
        {
            CommitActiveMon(mon);
            SetStatusFeedback(res, NULL);
            PlaySE(SE_SELECT);
        }
        else
        {
            SetStatusFeedback(res, (res == CUSTOM_STATE_EDIT_ERR_TOTAL_EXCEEDED) ? sMsgEvTotalCap : sMsgEvPerStatCap);
            PlaySE(SE_BOO);
        }
        return;
    }

    // RIGHT increments ability points / EVs by +1 through state_editor cap validation.
    if (newKeys & DPAD_RIGHT)
    {
        res = CustomStateEditor_SetStatPoint(mon, stat, (u16)(curEv + 1u));
        if (res == CUSTOM_STATE_EDIT_OK)
        {
            CommitActiveMon(mon);
            SetStatusFeedback(res, NULL);
            PlaySE(SE_SELECT);
        }
        else
        {
            SetStatusFeedback(res, (res == CUSTOM_STATE_EDIT_ERR_TOTAL_EXCEEDED) ? sMsgEvTotalCap : sMsgEvPerStatCap);
            PlaySE(SE_BOO);
        }
        return;
    }

    // LEFT decrements ability points / EVs by -1 (clamping legacy values > cap cleanly).
    if (newKeys & DPAD_LEFT)
    {
        u32 cap = CustomStateEditor_GetMaxPerStatEvs();
        u16 nextVal;

        if (curEv == 0)
        {
            SetStatusFeedback(CUSTOM_STATE_EDIT_ERR_OUT_OF_RANGE, sMsgEvMin);
            PlaySE(SE_BOO);
            return;
        }
        nextVal = (curEv > cap) ? (u16)cap : (u16)(curEv - 1u);
        res = CustomStateEditor_SetStatPoint(mon, stat, nextVal);
        if (res == CUSTOM_STATE_EDIT_OK)
        {
            CommitActiveMon(mon);
            SetStatusFeedback(res, NULL);
            PlaySE(SE_SELECT);
        }
        else
        {
            SetStatusFeedback(res, sMsgEvTotalCap);
            PlaySE(SE_BOO);
        }
    }
}

static void HandleIvLvTabAction(struct Pokemon *mon, u16 newKeys, u16 newlyPressedVkeys)
{
    u8 row = (sUiState.cursorRow < CUSTOM_STATUS_ROW_IV_LV_COUNT) ? sUiState.cursorRow : 0u;
    enum CustomStateEditorResult res;

    // Level row (Row 6).
    if (row == CUSTOM_STATUS_ROW_LEVEL)
    {
        u8 curLv = (u8)GetMonData(mon, MON_DATA_LEVEL);

        // [X] or START enforces Lv50 unification immediately.
        if ((newlyPressedVkeys & CUSTOM_MGBA_VKEY_X) || (newKeys & START_BUTTON))
        {
            res = CustomStateEditor_EnforceFixedLevel(mon);
            if (res == CUSTOM_STATE_EDIT_OK)
            {
                CommitActiveMon(mon);
                SetStatusFeedback(res, sMsgLvEnforced);
                PlaySE(SE_SELECT);
            }
            else
            {
                SetStatusFeedback(res, NULL);
                PlaySE(SE_BOO);
            }
            return;
        }

        if (newKeys & DPAD_RIGHT)
        {
            res = CustomStateEditor_SetLevel(mon, (u8)(curLv + 1u));
            if (res == CUSTOM_STATE_EDIT_OK)
            {
                CommitActiveMon(mon);
                SetStatusFeedback(res, NULL);
                PlaySE(SE_SELECT);
            }
            else
            {
                SetStatusFeedback(res, (res == CUSTOM_STATE_EDIT_ERR_LOCKED_BY_MODE) ? sMsgLvLocked : sMsgLvRange);
                PlaySE(SE_BOO);
            }
            return;
        }

        if (newKeys & DPAD_LEFT)
        {
            u8 nextLv = (curLv > 0) ? (u8)(curLv - 1u) : 0u;
            res = CustomStateEditor_SetLevel(mon, nextLv);
            if (res == CUSTOM_STATE_EDIT_OK)
            {
                CommitActiveMon(mon);
                SetStatusFeedback(res, NULL);
                PlaySE(SE_SELECT);
            }
            else
            {
                SetStatusFeedback(res, (res == CUSTOM_STATE_EDIT_ERR_LOCKED_BY_MODE) ? sMsgLvLocked : sMsgLvRange);
                PlaySE(SE_BOO);
            }
        }
        return;
    }

    // IV rows (Rows 0..5: HP..Spe).
    {
        enum Stat stat = sUiStatToEnumStat[row];
        u8 curIv = (u8)GetMonData(mon, MON_DATA_HP_IV + stat);

        // [X] or START forces all 6 IVs to 31 (6V).
        if ((newlyPressedVkeys & CUSTOM_MGBA_VKEY_X) || (newKeys & START_BUTTON))
        {
            res = CustomStateEditor_EnforceFixedIvs(mon);
            if (res == CUSTOM_STATE_EDIT_OK)
            {
                CommitActiveMon(mon);
                SetStatusFeedback(res, sMsgIvEnforced);
                PlaySE(SE_SELECT);
            }
            else
            {
                SetStatusFeedback(res, NULL);
                PlaySE(SE_BOO);
            }
            return;
        }

        // A toggles focused IV between 31 and 0 (useful for Trick Room S0 / Foul Play A0 when unlocked).
        if (newKeys & A_BUTTON)
        {
            u8 targetIv = (curIv == 0) ? MAX_PER_STAT_IVS : 0u;
            res = CustomStateEditor_SetIv(mon, stat, targetIv);
            if (res == CUSTOM_STATE_EDIT_OK)
            {
                CommitActiveMon(mon);
                SetStatusFeedback(res, NULL);
                PlaySE(SE_SELECT);
            }
            else
            {
                SetStatusFeedback(res, (res == CUSTOM_STATE_EDIT_ERR_LOCKED_BY_MODE) ? sMsgIvLocked : sMsgIvRange);
                PlaySE(SE_BOO);
            }
            return;
        }

        if (newKeys & DPAD_RIGHT)
        {
            res = CustomStateEditor_SetIv(mon, stat, (u8)(curIv + 1u));
            if (res == CUSTOM_STATE_EDIT_OK)
            {
                CommitActiveMon(mon);
                SetStatusFeedback(res, NULL);
                PlaySE(SE_SELECT);
            }
            else
            {
                SetStatusFeedback(res, (res == CUSTOM_STATE_EDIT_ERR_LOCKED_BY_MODE) ? sMsgIvLocked : sMsgIvRange);
                PlaySE(SE_BOO);
            }
            return;
        }

        if (newKeys & DPAD_LEFT)
        {
            u8 targetIv = (curIv > 0) ? (u8)(curIv - 1u) : (u8)(MAX_PER_STAT_IVS + 1u);
            res = CustomStateEditor_SetIv(mon, stat, targetIv);
            if (res == CUSTOM_STATE_EDIT_OK)
            {
                CommitActiveMon(mon);
                SetStatusFeedback(res, NULL);
                PlaySE(SE_SELECT);
            }
            else
            {
                SetStatusFeedback(res, (res == CUSTOM_STATE_EDIT_ERR_LOCKED_BY_MODE) ? sMsgIvLocked : sMsgIvRange);
                PlaySE(SE_BOO);
            }
        }
    }
}

static void HandleTraitsTabAction(struct Pokemon *mon, u16 newKeys, u16 newlyPressedVkeys)
{
    u8 row = (sUiState.cursorRow < CUSTOM_STATUS_ROW_TRAITS_COUNT) ? sUiState.cursorRow : 0u;
    enum Species species = GetMonData(mon, MON_DATA_SPECIES);
    s8 delta = 0;
    enum CustomStateEditorResult res;

    if (newKeys & (DPAD_RIGHT | A_BUTTON))
        delta = 1;
    else if (newKeys & DPAD_LEFT)
        delta = -1;

    switch (row)
    {
    case CUSTOM_STATUS_ROW_NATURE:
        if ((newlyPressedVkeys & CUSTOM_MGBA_VKEY_X) || (newKeys & START_BUTTON))
        {
            u8 origNature = GetNatureFromPersonality(GetMonData(mon, MON_DATA_PERSONALITY));
            res = CustomStateEditor_SetHiddenNature(mon, origNature);
            if (res == CUSTOM_STATE_EDIT_OK)
            {
                CommitActiveMon(mon);
                SetStatusFeedback(res, sMsgNatureReset);
                PlaySE(SE_SELECT);
            }
            return;
        }
        if (delta != 0)
        {
            u8 curNature = (u8)GetMonData(mon, MON_DATA_HIDDEN_NATURE);
            u8 nextNature = CustomStateEditor_GetNextNature(curNature, delta);
            res = CustomStateEditor_SetHiddenNature(mon, nextNature);
            if (res == CUSTOM_STATE_EDIT_OK)
            {
                CommitActiveMon(mon);
                SetStatusFeedback(res, NULL);
                PlaySE(SE_SELECT);
            }
            else
            {
                SetStatusFeedback(res, NULL);
                PlaySE(SE_BOO);
            }
        }
        break;

    case CUSTOM_STATUS_ROW_ABILITY:
        if (delta != 0 || (newlyPressedVkeys & CUSTOM_MGBA_VKEY_X) || (newKeys & START_BUTTON))
        {
            u8 curSlot = (u8)GetMonData(mon, MON_DATA_ABILITY_NUM);
            u8 nextSlot = CustomStateEditor_GetNextValidAbilitySlot(species, curSlot, delta != 0 ? delta : 1);
            if (nextSlot == curSlot)
            {
                SetStatusFeedback(CUSTOM_STATE_EDIT_OK, sMsgAbilitySingle);
                PlaySE(SE_BOO);
                return;
            }
            res = CustomStateEditor_SetAbilitySlot(mon, nextSlot);
            if (res == CUSTOM_STATE_EDIT_OK)
            {
                CommitActiveMon(mon);
                SetStatusFeedback(res, NULL);
                PlaySE(SE_SELECT);
            }
            else
            {
                SetStatusFeedback(res, sMsgAbilitySingle);
                PlaySE(SE_BOO);
            }
        }
        break;

    case CUSTOM_STATUS_ROW_GENDER:
        if (delta != 0 || (newlyPressedVkeys & CUSTOM_MGBA_VKEY_X) || (newKeys & START_BUTTON))
        {
            res = CustomStateEditor_ToggleGender(mon);
            if (res == CUSTOM_STATE_EDIT_OK)
            {
                CommitActiveMon(mon);
                SetStatusFeedback(res, NULL);
                PlaySE(SE_SELECT);
            }
            else
            {
                SetStatusFeedback(res, sMsgGenderLocked);
                PlaySE(SE_BOO);
            }
        }
        break;

    case CUSTOM_STATUS_ROW_BALL:
        if ((newlyPressedVkeys & CUSTOM_MGBA_VKEY_X) || (newKeys & START_BUTTON))
        {
            res = CustomStateEditor_SetBall(mon, BALL_POKE);
            if (res == CUSTOM_STATE_EDIT_OK)
            {
                CommitActiveMon(mon);
                SetStatusFeedback(res, NULL);
                PlaySE(SE_SELECT);
            }
            return;
        }
        if (delta != 0)
        {
            enum PokeBall curBall = (enum PokeBall)GetMonData(mon, MON_DATA_POKEBALL);
            enum PokeBall nextBall = CustomStateEditor_GetNextBall(curBall, delta);
            res = CustomStateEditor_SetBall(mon, nextBall);
            if (res == CUSTOM_STATE_EDIT_OK)
            {
                CommitActiveMon(mon);
                SetStatusFeedback(res, NULL);
                PlaySE(SE_SELECT);
            }
            else
            {
                SetStatusFeedback(res, NULL);
                PlaySE(SE_BOO);
            }
        }
        break;
    }
}

static void HandleGimmickTabAction(struct Pokemon *mon, u16 newKeys, u16 newlyPressedVkeys)
{
    u8 row = (sUiState.cursorRow < CUSTOM_STATUS_ROW_GIMMICK_COUNT) ? sUiState.cursorRow : 0u;
    enum Species species = GetMonData(mon, MON_DATA_SPECIES);
    s8 delta = 0;
    enum CustomStateEditorResult res;

    if (newKeys & (DPAD_RIGHT | A_BUTTON))
        delta = 1;
    else if (newKeys & DPAD_LEFT)
        delta = -1;

    switch (row)
    {
    case CUSTOM_STATUS_ROW_TERA_TYPE:
        if ((newlyPressedVkeys & CUSTOM_MGBA_VKEY_X) || (newKeys & START_BUTTON))
        {
            enum Type baseType = gSpeciesInfo[species].types[0];
            res = CustomStateEditor_SetTeraType(mon, baseType);
            if (res == CUSTOM_STATE_EDIT_OK)
            {
                CommitActiveMon(mon);
                SetStatusFeedback(res, NULL);
                PlaySE(SE_SELECT);
            }
            else
            {
                SetStatusFeedback(res, sMsgTeraLocked);
                PlaySE(SE_BOO);
            }
            return;
        }
        if (delta != 0)
        {
            enum Type curTera = (enum Type)GetMonData(mon, MON_DATA_TERA_TYPE);
            enum Type nextTera = CustomStateEditor_GetNextTeraType(curTera, delta);
            res = CustomStateEditor_SetTeraType(mon, nextTera);
            if (res == CUSTOM_STATE_EDIT_OK)
            {
                CommitActiveMon(mon);
                SetStatusFeedback(res, NULL);
                PlaySE(SE_SELECT);
            }
            else
            {
                SetStatusFeedback(res, sMsgTeraLocked);
                PlaySE(SE_BOO);
            }
        }
        break;

    case CUSTOM_STATUS_ROW_DYNAMAX:
        if (delta != 0 || (newlyPressedVkeys & CUSTOM_MGBA_VKEY_X) || (newKeys & START_BUTTON))
        {
            res = CustomStateEditor_ToggleDynamaxLevel(mon);
            if (res == CUSTOM_STATE_EDIT_OK)
            {
                u8 dLv = (u8)GetMonData(mon, MON_DATA_DYNAMAX_LEVEL);
                CommitActiveMon(mon);
                SetStatusFeedback(res, dLv >= CUSTOM_STATE_EDITOR_DYNAMAX_MAX ? sMsgDynamaxMax : sMsgDynamaxOff);
                PlaySE(SE_SELECT);
            }
            else
            {
                SetStatusFeedback(res, NULL);
                PlaySE(SE_BOO);
            }
        }
        break;

    case CUSTOM_STATUS_ROW_GMAX:
        if (delta != 0 || (newlyPressedVkeys & CUSTOM_MGBA_VKEY_X) || (newKeys & START_BUTTON))
        {
            res = CustomStateEditor_ToggleGigantamaxFactor(mon);
            if (res == CUSTOM_STATE_EDIT_OK)
            {
                CommitActiveMon(mon);
                SetStatusFeedback(res, NULL);
                PlaySE(SE_SELECT);
            }
            else
            {
                SetStatusFeedback(res, NULL);
                PlaySE(SE_BOO);
            }
        }
        break;

    case CUSTOM_STATUS_ROW_FRIENDSHIP:
        if ((newlyPressedVkeys & CUSTOM_MGBA_VKEY_X) || (newKeys & (START_BUTTON | A_BUTTON)))
        {
            u8 curFr = (u8)GetMonData(mon, MON_DATA_FRIENDSHIP);
            if (curFr < MAX_FRIENDSHIP)
            {
                res = CustomStateEditor_SetFriendshipMax(mon);
                if (res == CUSTOM_STATE_EDIT_OK)
                {
                    CommitActiveMon(mon);
                    SetStatusFeedback(res, sMsgFriendMax);
                    PlaySE(SE_SELECT);
                }
            }
            else
            {
                res = CustomStateEditor_SetFriendshipMin(mon);
                if (res == CUSTOM_STATE_EDIT_OK)
                {
                    CommitActiveMon(mon);
                    SetStatusFeedback(res, sMsgFriendMin);
                    PlaySE(SE_SELECT);
                }
            }
            return;
        }
        if (newKeys & DPAD_RIGHT)
        {
            u16 curFr = (u16)GetMonData(mon, MON_DATA_FRIENDSHIP);
            res = CustomStateEditor_SetFriendship(mon, (u16)(curFr + 1u));
            if (res == CUSTOM_STATE_EDIT_OK)
            {
                CommitActiveMon(mon);
                SetStatusFeedback(res, NULL);
                PlaySE(SE_SELECT);
            }
            else
            {
                SetStatusFeedback(res, sMsgFriendRange);
                PlaySE(SE_BOO);
            }
            return;
        }
        if (newKeys & DPAD_LEFT)
        {
            u16 curFr = (u16)GetMonData(mon, MON_DATA_FRIENDSHIP);
            if (curFr == 0)
            {
                SetStatusFeedback(CUSTOM_STATE_EDIT_ERR_OUT_OF_RANGE, sMsgFriendRange);
                PlaySE(SE_BOO);
                return;
            }
            res = CustomStateEditor_SetFriendship(mon, (u16)(curFr - 1u));
            if (res == CUSTOM_STATE_EDIT_OK)
            {
                CommitActiveMon(mon);
                SetStatusFeedback(res, NULL);
                PlaySE(SE_SELECT);
            }
            else
            {
                SetStatusFeedback(res, sMsgFriendRange);
                PlaySE(SE_BOO);
            }
        }
        break;
    }
}

bool32 CustomStateEditorUi_InitForParty(u8 partySlot)
{
    u8 resolvedSlot = partySlot;
    u8 i;

    // Ensure SaveBlock3 mode flags exist before reading Champions/IV/Lv rules.
    if (!CustomSave_IsValid())
        CustomSave_InitDefaults();

    // Auto-select the first editable party Pokemon when CUSTOM_STATUS_AUTO_SLOT is passed.
    if (resolvedSlot == CUSTOM_STATUS_AUTO_SLOT)
    {
        for (i = 0; i < PARTY_SIZE; i++)
        {
            if (IsEditablePartySlot(i))
            {
                resolvedSlot = i;
                break;
            }
        }
    }

    // Reject out-of-range, empty, Egg, or corrupted target slots.
    if (!IsEditablePartySlot(resolvedSlot))
        return FALSE;

    // Reset state machine cleanly on Tab 0 (EV), row 0.
    memset(&sUiState, 0, sizeof(sUiState));
    sUiState.active = TRUE;
    sUiState.sourceKind = CUSTOM_MGBA_STATUS_SOURCE_PARTY;
    sUiState.sourceBoxId = 0xFFu;
    sUiState.sourceSlot = resolvedSlot;
    sUiState.activeTab = CUSTOM_MGBA_STATUS_TAB_EV;
    sUiState.cursorRow = 0;
    sUiState.presetIndex = CUSTOM_STAT_PRESET_CLEAR;
    sUiState.statusCode = CUSTOM_STATE_EDIT_OK;

    // Party target ready.
    return TRUE;
}

bool32 CustomStateEditorUi_InitForBox(u8 boxId, u8 boxSlot)
{
    // Ensure SaveBlock3 mode flags exist before reading Champions/IV/Lv rules.
    if (!CustomSave_IsValid())
        CustomSave_InitDefaults();

    // Reject out-of-range, empty, Egg, or corrupted Box cells.
    if (!IsEditableBoxSlot(boxId, boxSlot))
        return FALSE;

    // Reset state machine cleanly on Tab 0 (EV), row 0, bound to the Box slot.
    memset(&sUiState, 0, sizeof(sUiState));
    sUiState.active = TRUE;
    sUiState.sourceKind = CUSTOM_MGBA_STATUS_SOURCE_BOX;
    sUiState.sourceBoxId = boxId;
    sUiState.sourceSlot = boxSlot;
    sUiState.activeTab = CUSTOM_MGBA_STATUS_TAB_EV;
    sUiState.cursorRow = 0;
    sUiState.presetIndex = CUSTOM_STAT_PRESET_CLEAR;
    sUiState.statusCode = CUSTOM_STATE_EDIT_OK;

    // Box target ready.
    return TRUE;
}

void CustomStateEditorUi_SyncInitialVkeys(u16 vkeys)
{
    // Seed previous virtual-key mask so buttons held at launch do not edge-fire.
    sUiState.prevVkeys = vkeys;
}

void CustomStateEditorUi_BuildPacket(struct CustomMgbaStatusEditorPacket *outPkt)
{
    struct Pokemon mon;
    enum Species species;
    u32 i;
    u8 ordinal = 0;
    u8 total = 0;

    // Guard NULL destination packet.
    if (outPkt == NULL)
        return;

    // Zero-initialize entire 464 B struct including reserved padding.
    memset(outPkt, 0, sizeof(*outPkt));
    outPkt->magic = CUSTOM_MGBA_EXT_STATUS_PKT_MAGIC;
    outPkt->version = CUSTOM_MGBA_EXT_ABI_VERSION;
    outPkt->screenId = CUSTOM_MGBA_CMD_STATUS_EDITOR_V1;

    // Always fill active mode & cursor metadata even if target lookup fails.
    outPkt->evMode = (u8)CustomStateEditor_GetEvMode();
    outPkt->evMaxPerStat = (u16)CustomStateEditor_GetMaxPerStatEvs();
    outPkt->evMaxTotal = (u16)CustomStateEditor_GetMaxTotalEvs();
    outPkt->ivFixed = CustomStateEditor_IsIvFixedMode() ? 1u : 0u;
    outPkt->levelFixed = CustomStateEditor_IsLevelFixedMode() ? 1u : 0u;
    outPkt->maxEditableLevel = CustomStateEditor_GetMaxEditableLevel();
    outPkt->activeTab = sUiState.activeTab;
    outPkt->cursorRow = sUiState.cursorRow;
    outPkt->presetIndex = sUiState.presetIndex;
    outPkt->sourceKind = sUiState.sourceKind;
    outPkt->sourceSlot = sUiState.sourceSlot;
    outPkt->sourceBoxId = sUiState.sourceBoxId;
    outPkt->statusCode = sUiState.statusCode;
    memcpy(outPkt->statusUtf8, sUiState.statusUtf8, sizeof(outPkt->statusUtf8));
    outPkt->statusUtf8[sizeof(outPkt->statusUtf8) - 1] = 0;

    // Leave species == 0 when no valid editable Pokemon is loaded.
    if (!LoadActiveMon(&mon))
        return;

    CountSourceOrdinals(&ordinal, &total);
    outPkt->targetOrdinal = ordinal;
    outPkt->targetTotal = total;

    // Populate species identity, types, item, abilities, and moves.
    species = GetMonData(&mon, MON_DATA_SPECIES);
    outPkt->species = (u16)species;
    outPkt->heldItem = (u16)GetMonData(&mon, MON_DATA_HELD_ITEM);
    outPkt->ability = (u16)GetMonAbility(&mon);
    outPkt->abilitySlot = (u8)GetMonData(&mon, MON_DATA_ABILITY_NUM);
    for (i = 0; i < NUM_ABILITY_SLOTS; i++)
        outPkt->speciesAbilities[i] = (u16)GetSpeciesAbility(species, i);
    for (i = 0; i < MAX_MON_MOVES; i++)
        outPkt->moves[i] = (u16)GetMonData(&mon, MON_DATA_MOVE1 + i);

    outPkt->type1 = gSpeciesInfo[species].types[0];
    outPkt->type2 = gSpeciesInfo[species].types[1];
    outPkt->nature = (u8)GetMonData(&mon, MON_DATA_HIDDEN_NATURE);
    outPkt->originalNature = GetNatureFromPersonality(GetMonData(&mon, MON_DATA_PERSONALITY));
    outPkt->ball = (u8)GetMonData(&mon, MON_DATA_POKEBALL);
    outPkt->gender = GetMonGender(&mon);
    outPkt->genderLocked = CustomStateEditor_CanEditGender(species) ? 0u : 1u;
    outPkt->level = (u8)GetMonData(&mon, MON_DATA_LEVEL);
    outPkt->teraType = (u8)GetMonData(&mon, MON_DATA_TERA_TYPE);
    outPkt->teraLocked = CustomStateEditor_CanEditTeraType(species) ? 0u : 1u;
    outPkt->dynamaxLevel = (u8)GetMonData(&mon, MON_DATA_DYNAMAX_LEVEL);
    outPkt->gmaxFactor = GetMonData(&mon, MON_DATA_GIGANTAMAX_FACTOR) ? 1u : 0u;
    outPkt->friendship = (u8)GetMonData(&mon, MON_DATA_FRIENDSHIP);
    outPkt->isShiny = GetMonData(&mon, MON_DATA_IS_SHINY) ? 1u : 0u;

    // Populate 6-stat arrays in UI display order (HP, Atk, Def, SpA, SpD, Spe).
    outPkt->baseStats[0] = gSpeciesInfo[species].baseHP;
    outPkt->baseStats[1] = gSpeciesInfo[species].baseAttack;
    outPkt->baseStats[2] = gSpeciesInfo[species].baseDefense;
    outPkt->baseStats[3] = gSpeciesInfo[species].baseSpAttack;
    outPkt->baseStats[4] = gSpeciesInfo[species].baseSpDefense;
    outPkt->baseStats[5] = gSpeciesInfo[species].baseSpeed;

    outPkt->stats[0] = (u16)GetMonData(&mon, MON_DATA_MAX_HP);
    outPkt->stats[1] = (u16)GetMonData(&mon, MON_DATA_ATK);
    outPkt->stats[2] = (u16)GetMonData(&mon, MON_DATA_DEF);
    outPkt->stats[3] = (u16)GetMonData(&mon, MON_DATA_SPATK);
    outPkt->stats[4] = (u16)GetMonData(&mon, MON_DATA_SPDEF);
    outPkt->stats[5] = (u16)GetMonData(&mon, MON_DATA_SPEED);

    for (i = 0; i < NUM_STATS; i++)
    {
        enum Stat st = sUiStatToEnumStat[i];
        outPkt->evs[i] = (u8)GetMonData(&mon, MON_DATA_HP_EV + st);
        outPkt->ivs[i] = (u8)GetMonData(&mon, MON_DATA_HP_IV + st);
    }
    outPkt->evTotal = CustomStateEditor_GetEvTotal(&mon);
}

void CustomStateEditorUi_Publish(void)
{
    struct CustomMgbaStatusEditorPacket pkt;

    // Rebuild full 464 B HPT3 snapshot and transmit to host.
    CustomStateEditorUi_BuildPacket(&pkt);
    CustomMgbaExt_PublishStatusEditor(&pkt);
}

bool32 CustomStateEditorUi_IsEditingMoves(void)
{
    // Report whether embedded HPT4 Move Editor owns input focus.
    return sUiState.editingMoves != FALSE;
}

bool32 CustomStateEditorUi_StepInput(u16 newKeys, u16 vkeys)
{
    u16 newlyPressedVkeys;
    struct Pokemon mon;

    // Guard inactive state cleanly.
    if (!sUiState.active)
        return FALSE;

#if CUSTOM_MOVE_EDITOR
    // Route all input to embedded HPT4 Move Editor until the player exits with B.
    if (sUiState.editingMoves)
    {
        if (!CustomMoveEditorUi_StepInput(newKeys, vkeys))
        {
            sUiState.editingMoves = FALSE;
            sUiState.prevVkeys = vkeys;
            SetStatusFeedback(CUSTOM_STATE_EDIT_OK, sMsgMovesUpdated);
            PlaySE(SE_SELECT);
            CustomStateEditorUi_Publish();
        }
        return TRUE;
    }
#endif

    newlyPressedVkeys = (u16)(vkeys & (u16)(~sUiState.prevVkeys));
    sUiState.prevVkeys = vkeys;

    // B saves (all edits are already live) and dismisses the HPT3 overlay.
    if (newKeys & B_BUTTON)
    {
        sUiState.active = FALSE;
        CustomMgbaExt_HideOverlay();
        return FALSE;
    }

#if CUSTOM_MOVE_EDITOR
    // Virtual [ZR] opens embedded HPT4 Move Editor directly on the current Pokemon.
    if (newlyPressedVkeys & CUSTOM_MGBA_VKEY_ZR)
    {
        bool32 opened = (sUiState.sourceKind == CUSTOM_MGBA_STATUS_SOURCE_PARTY)
            ? CustomMoveEditorUi_InitForParty(sUiState.sourceSlot)
            : CustomMoveEditorUi_InitForBox(sUiState.sourceBoxId, sUiState.sourceSlot);
        if (opened)
        {
            sUiState.editingMoves = TRUE;
            CustomMoveEditorUi_SyncInitialVkeys(vkeys);
            PlaySE(SE_SELECT);
            CustomMoveEditorUi_Publish();
        }
        else
        {
            PlaySE(SE_BOO);
        }
        return TRUE;
    }
#endif

    // L/R switch across the 4 editor tabs with wrap-around and reset row cursor to 0.
    if (newKeys & L_BUTTON)
    {
        sUiState.activeTab = (sUiState.activeTab == 0)
            ? (u8)(CUSTOM_MGBA_STATUS_TAB_COUNT - 1u)
            : (u8)(sUiState.activeTab - 1u);
        sUiState.cursorRow = 0;
        SetStatusFeedback(CUSTOM_STATE_EDIT_OK, NULL);
        PlaySE(SE_SELECT);
        CustomStateEditorUi_Publish();
        return TRUE;
    }
    if (newKeys & R_BUTTON)
    {
        sUiState.activeTab = (u8)((sUiState.activeTab + 1u) % CUSTOM_MGBA_STATUS_TAB_COUNT);
        sUiState.cursorRow = 0;
        SetStatusFeedback(CUSTOM_STATE_EDIT_OK, NULL);
        PlaySE(SE_SELECT);
        CustomStateEditorUi_Publish();
        return TRUE;
    }

    // Virtual [Y] cycles to the next editable Pokemon in Party or current PC Box.
    if (newlyPressedVkeys & CUSTOM_MGBA_VKEY_Y)
    {
        if (SwitchToNextTargetMon())
            PlaySE(SE_SELECT);
        else
            PlaySE(SE_BOO);
        CustomStateEditorUi_Publish();
        return TRUE;
    }

    // Vertical D-Pad navigation within the active tab's row list.
    if (newKeys & DPAD_UP)
    {
        u8 rowCount = GetTabRowCount(sUiState.activeTab);
        sUiState.cursorRow = (sUiState.cursorRow == 0) ? (u8)(rowCount - 1u) : (u8)(sUiState.cursorRow - 1u);
        SetStatusFeedback(CUSTOM_STATE_EDIT_OK, NULL);
        PlaySE(SE_SELECT);
        CustomStateEditorUi_Publish();
        return TRUE;
    }
    if (newKeys & DPAD_DOWN)
    {
        u8 rowCount = GetTabRowCount(sUiState.activeTab);
        sUiState.cursorRow = (u8)((sUiState.cursorRow + 1u) % rowCount);
        SetStatusFeedback(CUSTOM_STATE_EDIT_OK, NULL);
        PlaySE(SE_SELECT);
        CustomStateEditorUi_Publish();
        return TRUE;
    }

    // Skip mutation work when no value-editing key was pressed this frame.
    if ((newKeys & (DPAD_LEFT | DPAD_RIGHT | A_BUTTON | START_BUTTON | SELECT_BUTTON)) == 0
     && (newlyPressedVkeys & CUSTOM_MGBA_VKEY_X) == 0)
        return TRUE;

    // Load working Pokemon copy and dispatch to the active tab handler.
    if (!LoadActiveMon(&mon))
        return FALSE;

    switch (sUiState.activeTab)
    {
    case CUSTOM_MGBA_STATUS_TAB_EV:
        HandleEvTabAction(&mon, newKeys, newlyPressedVkeys);
        break;
    case CUSTOM_MGBA_STATUS_TAB_IV_LV:
        HandleIvLvTabAction(&mon, newKeys, newlyPressedVkeys);
        break;
    case CUSTOM_MGBA_STATUS_TAB_TRAITS:
        HandleTraitsTabAction(&mon, newKeys, newlyPressedVkeys);
        break;
    case CUSTOM_MGBA_STATUS_TAB_GIMMICK:
        HandleGimmickTabAction(&mon, newKeys, newlyPressedVkeys);
        break;
    }

    CustomStateEditorUi_Publish();

    // Editor stays active until B is pressed.
    return TRUE;
}

static void SeedSandboxPartyIfEmpty(void)
{
    static const struct
    {
        enum Species species;
        u8 level;
        u8 abilityNum;
        u8 nature;
        enum Item item;
        enum Type teraType;
        enum Move moves[4];
    } sSeedParty[3] = {
        { SPECIES_KORAIDON, 50, 0, NATURE_JOLLY, ITEM_CLEAR_AMULET, TYPE_FIRE, { MOVE_COLLISION_COURSE, MOVE_FLARE_BLITZ, MOVE_CLOSE_COMBAT, MOVE_PROTECT } },
        { SPECIES_INCINEROAR, 50, 2, NATURE_CAREFUL, ITEM_SITRUS_BERRY, TYPE_GRASS, { MOVE_FAKE_OUT, MOVE_FLARE_BLITZ, MOVE_PARTING_SHOT, MOVE_PROTECT } },
        { SPECIES_OGERPON_WELLSPRING, 50, 0, NATURE_ADAMANT, ITEM_WELLSPRING_MASK, TYPE_WATER, { MOVE_IVY_CUDGEL, MOVE_HORN_LEECH, MOVE_FOLLOW_ME, MOVE_SPIKY_SHIELD } },
    };
    u32 i;

    // Leave existing party intact when at least one editable Pokemon is already present.
    for (i = 0; i < PARTY_SIZE; i++)
    {
        if (IsEditablePartySlot((u8)i))
            return;
    }

    // Populate 3 representative competitive Pokemon (genderless, dual-gender, forced-Tera).
    for (i = 0; i < ARRAY_COUNT(sSeedParty); i++)
    {
        struct Pokemon *mon = &gParties[B_TRAINER_PLAYER][i];
        u8 abNum = sSeedParty[i].abilityNum;
        u8 tera = (u8)sSeedParty[i].teraType;
        u8 nat = sSeedParty[i].nature;
        u32 m;

        CreateMonWithIVs(mon, sSeedParty[i].species, sSeedParty[i].level, Random32(), OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
        SetMonData(mon, MON_DATA_ABILITY_NUM, &abNum);
        SetMonData(mon, MON_DATA_HIDDEN_NATURE, &nat);
        SetMonData(mon, MON_DATA_HELD_ITEM, &sSeedParty[i].item);
        if (CustomStateEditor_CanEditTeraType(sSeedParty[i].species))
            SetMonData(mon, MON_DATA_TERA_TYPE, &tera);
        for (m = 0; m < MAX_MON_MOVES; m++)
            SetMonMoveSlot(mon, sSeedParty[i].moves[m], m);
        CalculateMonStats(mon);
    }
    CalculatePlayerPartyCount();
}

static void Task_CustomStateEditorUi(u8 taskId)
{
    u16 vkeys = CustomMgbaExt_ReadVirtualKeys();
    u16 inputKeys;

    // Debounce opening frame so the A press that triggered Script 11 does not trigger an edit.
    if (gTasks[taskId].data[0] != 0)
    {
        gTasks[taskId].data[0] = 0;
        sUiState.prevVkeys = vkeys;
        return;
    }

    // Allow smooth D-Pad key repeat for dialing EVs/IVs/Level/Friendship while keeping action buttons edge-only.
    inputKeys = (u16)(gMain.newKeys | (gMain.newAndRepeatedKeys & DPAD_ANY));
    if (!CustomStateEditorUi_StepInput(inputKeys, vkeys))
    {
        bool8 fromScript = sUiState.launchedFromScript;

        PlaySE(SE_PC_OFF);
        DestroyTask(taskId);
        if (fromScript)
            ScriptContext_Enable();
    }
}

void CustomStateEditorUi_ScriptLaunch(struct ScriptContext *ctx)
{
    u8 taskId;

    // Safely bypass on stock mGBA / real GBA hardware where HD overlay I/O is absent.
    if (!CustomMgbaExt_Probe())
    {
        gSpecialVar_Result = FALSE;
        return;
    }

    if (!CustomSave_IsValid())
        CustomSave_InitDefaults();

    // Seed sample party if empty, then initialize on the first valid party Pokemon.
    SeedSandboxPartyIfEmpty();
    if (!CustomStateEditorUi_InitForParty(CUSTOM_STATUS_AUTO_SLOT))
    {
        gSpecialVar_Result = FALSE;
        return;
    }

    sUiState.launchedFromScript = TRUE;
    CustomStateEditorUi_Publish();

    // Pause script execution until the player exits HPT3 with B.
    ScriptContext_Stop();
    if (ctx != NULL)
        ctx->waitAfterCallNative = TRUE;

    gSpecialVar_Result = TRUE;
    taskId = CreateTask(Task_CustomStateEditorUi, 8);
    gTasks[taskId].data[0] = 1;
}

#else

bool32 CustomStateEditorUi_InitForParty(u8 partySlot) { (void)partySlot; return FALSE; }
bool32 CustomStateEditorUi_InitForBox(u8 boxId, u8 boxSlot) { (void)boxId; (void)boxSlot; return FALSE; }
void CustomStateEditorUi_SyncInitialVkeys(u16 vkeys) { (void)vkeys; }
bool32 CustomStateEditorUi_StepInput(u16 newKeys, u16 vkeys) { (void)newKeys; (void)vkeys; return FALSE; }
void CustomStateEditorUi_BuildPacket(struct CustomMgbaStatusEditorPacket *outPkt) { (void)outPkt; }
void CustomStateEditorUi_Publish(void) {}
bool32 CustomStateEditorUi_IsEditingMoves(void) { return FALSE; }
void CustomStateEditorUi_ScriptLaunch(struct ScriptContext *ctx) { (void)ctx; gSpecialVar_Result = FALSE; }

#endif // CUSTOM_MGBA_EXT && CUSTOM_STATE_EDITOR

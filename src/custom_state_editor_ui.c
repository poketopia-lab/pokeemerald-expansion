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
#if CUSTOM_COLOSSEUM
#include "custom/colosseum.h"
#endif
#include "custom/economy.h"
#include "custom/editor_session.h"
#include "custom/list_scroll_repeat.h"
#include "custom/mgba_ext.h"
#include "custom/move_editor_ui.h"
#include "custom/owned_items.h"
#include "custom/pokedex_ui.h"
#include "custom/poketopia_home.h"
#include "custom/save_data.h"
#include "custom/state_editor.h"
#include "custom/state_editor_ui.h"
#if CUSTOM_BALANCE
#include "custom/balance.h"
#endif
#if CUSTOM_PASSIVE_ABILITY
#include "custom/passive.h"
#endif

#if CUSTOM_MGBA_EXT && CUSTOM_STATE_EDITOR

#define CUSTOM_STATUS_ITEM_MAX_CANDIDATES 512u

STATIC_ASSERT((u32)CUSTOM_MGBA_ITEM_CAT_COUNT == (u32)CUSTOM_HELD_ITEM_CAT_COUNT, StatusEditorItemCatMatch);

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
/* わざ変更を引き継ぎ中 (Bで確定) (44 B) */
static const u8 sMsgMovesUpdated[] = { 0xE3, 0x82, 0x8F, 0xE3, 0x81, 0x96, 0xE5, 0xA4, 0x89, 0xE6, 0x9B, 0xB4, 0xE3, 0x82, 0x92, 0xE5, 0xBC, 0x95, 0xE3, 0x81, 0x8D, 0xE7, 0xB6, 0x99, 0xE3, 0x81, 0x8E, 0xE4, 0xB8, 0xAD, 0x20, 0x28, 0x42, 0xE3, 0x81, 0xA7, 0xE7, 0xA2, 0xBA, 0xE5, 0xAE, 0x9A, 0x29, 0x00 };
/* もちものを装備しました (34 B) */
static const u8 sMsgItemEquipped[] = { 0xE3, 0x82, 0x82, 0xE3, 0x81, 0xA1, 0xE3, 0x82, 0x82, 0xE3, 0x81, 0xAE, 0xE3, 0x82, 0x92, 0xE8, 0xA3, 0x85, 0xE5, 0x82, 0x99, 0xE3, 0x81, 0x97, 0xE3, 0x81, 0xBE, 0xE3, 0x81, 0x97, 0xE3, 0x81, 0x9F, 0x00 };
/* もちものを外しました (31 B) */
static const u8 sMsgItemRemoved[] = { 0xE3, 0x82, 0x82, 0xE3, 0x81, 0xA1, 0xE3, 0x82, 0x82, 0xE3, 0x81, 0xAE, 0xE3, 0x82, 0x92, 0xE5, 0xA4, 0x96, 0xE3, 0x81, 0x97, 0xE3, 0x81, 0xBE, 0xE3, 0x81, 0x97, 0xE3, 0x81, 0x9F, 0x00 };
/* バッグ満杯のため変更できません (46 B) */
static const u8 sMsgItemBagFull[] = { 0xE3, 0x83, 0x90, 0xE3, 0x83, 0x83, 0xE3, 0x82, 0xB0, 0xE6, 0xBA, 0x80, 0xE6, 0x9D, 0xAF, 0xE3, 0x81, 0xAE, 0xE3, 0x81, 0x9F, 0xE3, 0x82, 0x81, 0xE5, 0xA4, 0x89, 0xE6, 0x9B, 0xB4, 0xE3, 0x81, 0xA7, 0xE3, 0x81, 0x8D, 0xE3, 0x81, 0xBE, 0xE3, 0x81, 0x9B, 0xE3, 0x82, 0x93, 0x00 };
/* 装備できる所持品がありません (43 B) */
static const u8 sMsgItemNoneOwned[] = { 0xE8, 0xA3, 0x85, 0xE5, 0x82, 0x99, 0xE3, 0x81, 0xA7, 0xE3, 0x81, 0x8D, 0xE3, 0x82, 0x8B, 0xE6, 0x89, 0x80, 0xE6, 0x8C, 0x81, 0xE5, 0x93, 0x81, 0xE3, 0x81, 0x8C, 0xE3, 0x81, 0x82, 0xE3, 0x82, 0x8A, 0xE3, 0x81, 0xBE, 0xE3, 0x81, 0x9B, 0xE3, 0x82, 0x93, 0x00 };
/* もちものは装備していません (40 B) */
static const u8 sMsgItemAlreadyEmpty[] = { 0xE3, 0x82, 0x82, 0xE3, 0x81, 0xA1, 0xE3, 0x82, 0x82, 0xE3, 0x81, 0xAE, 0xE3, 0x81, 0xAF, 0xE8, 0xA3, 0x85, 0xE5, 0x82, 0x99, 0xE3, 0x81, 0x97, 0xE3, 0x81, 0xA6, 0xE3, 0x81, 0x84, 0xE3, 0x81, 0xBE, 0xE3, 0x81, 0x9B, 0xE3, 0x82, 0x93, 0x00 };
/* 分類: すべて (18 B) */
static const u8 sMsgCatAll[] = { 0xE5, 0x88, 0x86, 0xE9, 0xA1, 0x9E, 0x3A, 0x20, 0xE3, 0x81, 0x99, 0xE3, 0x81, 0xB9, 0xE3, 0x81, 0xA6, 0x00 };
/* 分類: 対戦道具 (21 B) */
static const u8 sMsgCatBattle[] = { 0xE5, 0x88, 0x86, 0xE9, 0xA1, 0x9E, 0x3A, 0x20, 0xE5, 0xAF, 0xBE, 0xE6, 0x88, 0xA6, 0xE9, 0x81, 0x93, 0xE5, 0x85, 0xB7, 0x00 };
/* 分類: きのみ (18 B) */
static const u8 sMsgCatBerries[] = { 0xE5, 0x88, 0x86, 0xE9, 0xA1, 0x9E, 0x3A, 0x20, 0xE3, 0x81, 0x8D, 0xE3, 0x81, 0xAE, 0xE3, 0x81, 0xBF, 0x00 };

static const u8 *const sItemCatMessages[CUSTOM_MGBA_ITEM_CAT_COUNT] =
{
    [CUSTOM_MGBA_ITEM_CAT_ALL]     = sMsgCatAll,
    [CUSTOM_MGBA_ITEM_CAT_BATTLE]  = sMsgCatBattle,
    [CUSTOM_MGBA_ITEM_CAT_BERRIES] = sMsgCatBerries,
};

static const u8 *const sPresetToastMessages[CUSTOM_STAT_PRESET_COUNT] =
{
    [CUSTOM_STAT_PRESET_CLEAR]      = sMsgEvCleared,
    [CUSTOM_STAT_PRESET_ATK_SPE_HP] = sMsgPresetAtkSpe,
    [CUSTOM_STAT_PRESET_SPA_SPE_HP] = sMsgPresetSpaSpe,
    [CUSTOM_STAT_PRESET_HP_ATK_DEF] = sMsgPresetHpAtk,
    [CUSTOM_STAT_PRESET_HP_SPA_SPD] = sMsgPresetHpSpa,
    [CUSTOM_STAT_PRESET_HP_DEF_SPD] = sMsgPresetHpDef,
};

enum CustomStateBillingAction
{
    CUSTOM_STATE_BILLING_ACTION_NONE = 0,
    CUSTOM_STATE_BILLING_ACTION_EXIT = 1,
    CUSTOM_STATE_BILLING_ACTION_SWITCH_MON = 2,
};

struct CustomStateEditorUiState
{
    bool8 active;
    bool8 launchedFromScript;
    bool8 launchedFromHome;
    bool8 editingMoves;
    bool8 embeddedInMoves;
    bool8 viewingPokedex;
    bool8 exitToHome;
    bool8 sessionClosed;
    bool8 itemPickerActive;
    u8 itemCategory; /* enum CustomMgbaItemCategory */
    u8 sourceKind;   /* enum CustomMgbaStatusSourceKind */
    u8 sourceBoxId;  /* 0..TOTAL_BOXES_COUNT-1, or 0xFF for Party */
    u8 sourceSlot;   /* Party [0..5] or Box [0..29] */
    u8 activeTab;    /* enum CustomMgbaStatusTab */
    u8 cursorRow;
    u8 presetIndex;  /* enum CustomStatPointPreset */
    u8 statusCode;   /* enum CustomStateEditorResult */
    u8 billingDialog;  /* 0 = closed, 1 = commit/discard modal open */
    u8 billingCursor;  /* 0 = Commit, 1 = Discard, 2 = Continue editing */
    u8 billingAction;  /* enum CustomStateBillingAction */
    u16 itemCount;
    u16 itemCursor;
    u16 itemScrollOffset;
    u16 prevVkeys;
    struct CustomListScrollRepeat itemScrollRepeat;
    u8 statusUtf8[48];
};

static EWRAM_DATA struct CustomStateEditorUiState sUiState = {0};
static EWRAM_DATA u16 sStatusItemCandidates[CUSTOM_STATUS_ITEM_MAX_CANDIDATES];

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
        if (sUiState.active && CustomStateEditor_CanEditCapForm(CustomEditorSession_GetDraftSpecies()))
            return CUSTOM_STATUS_ROW_GIMMICK_CAP_COUNT;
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

    if (!CustomEditorSession_IsActive()
     && !CustomEditorSession_ResetTarget(sUiState.sourceKind, sUiState.sourceBoxId, sUiState.sourceSlot))
        return FALSE;

    return CustomEditorSession_LoadDraft(outMon);
}

static void CommitActiveMon(const struct Pokemon *mon)
{
    // Mutate only the shared EWRAM working draft; backing storage updates only on explicit commit.
    if (mon == NULL || !sUiState.active)
        return;

    CustomEditorSession_SaveDraft(mon);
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

static bool32 HasOtherEditableTarget(void)
{
    u8 total = 0;

    CountSourceOrdinals(NULL, &total);
    return total > 1u;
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
            CustomEditorSession_ResetTarget(sUiState.sourceKind, sUiState.sourceBoxId, cand);
            SetStatusFeedback(CUSTOM_STATE_EDIT_OK, sMsgSwitchedMon);
            return TRUE;
        }
    }

    // Only one editable Pokemon exists in the current container.
    SetStatusFeedback(CUSTOM_STATE_EDIT_OK, sMsgNoOtherMon);
    return FALSE;
}

/*
 * Rebuilds the HPT3 Held Item Picker candidate table under the active category
 * filter, always reserving index 0 for ITEM_NONE (remove held item).
 *
 * Params:
 *   currentHeld - Currently held item ID to pre-select when present in the list.
 */
static void RebuildStatusItemCandidates(enum Item currentHeld)
{
    enum Item item;
    u16 count = 0;
    u16 selectedIdx = 0;

    // Index 0 always removes the held item cleanly.
#if CUSTOM_COLOSSEUM
    CustomColosseum_SyncUnlockedItemPacks();
#endif
    sStatusItemCandidates[count++] = ITEM_NONE;

    // Scan owned holdable items matching the active category via the shared predicate.
    for (item = ITEM_NONE + 1; item < ITEMS_COUNT && count < CUSTOM_STATUS_ITEM_MAX_CANDIDATES; item++)
    {
        if (!CustomOwnedItems_IsHeldItemCandidate(item, (enum CustomHeldItemCategory)sUiState.itemCategory))
            continue;
        if (item == currentHeld)
            selectedIdx = count;
        sStatusItemCandidates[count++] = (u16)item;
    }

    sUiState.itemCount = count;
    sUiState.itemCursor = selectedIdx;
    sUiState.itemScrollOffset = (selectedIdx >= CUSTOM_MGBA_EDITOR_ITEM_VISIBLE)
        ? (u16)(selectedIdx - (selectedIdx % CUSTOM_MGBA_EDITOR_ITEM_VISIBLE))
        : 0u;
    CustomListScrollRepeat_Reset(&sUiState.itemScrollRepeat, gMain.heldKeys);
}

/*
 * Keeps itemScrollOffset aligned to the 2-column, 10-entry HPT3 Held Item Picker grid.
 */
static void NormalizeStatusItemScroll(void)
{
    u16 visible = CUSTOM_MGBA_EDITOR_ITEM_VISIBLE;
    u16 cur = sUiState.itemCursor;
    u16 scroll = sUiState.itemScrollOffset;

    if (sUiState.itemCount <= visible)
    {
        sUiState.itemScrollOffset = 0;
        return;
    }

    if (cur < scroll)
        scroll = (u16)(cur - (cur % 2u));
    else if (cur >= scroll + visible)
        scroll = (u16)((cur - visible + 2u) & ~1u);

    if (scroll + visible > sUiState.itemCount)
    {
        u16 maxScroll = (u16)(sUiState.itemCount - visible);
        if (scroll > maxScroll)
            scroll = maxScroll;
    }

    sUiState.itemScrollOffset = scroll;
}

/*
 * Attempts to open the right-pane Held Item Picker for `mon`.
 * Rejects cleanly only when no owned items exist AND `mon` holds nothing.
 *
 * Params:
 *   mon - Live copy of the currently targeted Pokemon.
 */
static void TryOpenStatusItemPicker(struct Pokemon *mon)
{
    enum Item curHeld;

    // Guard NULL Pokemon copy.
    if (mon == NULL)
        return;

    curHeld = (enum Item)GetMonData(mon, MON_DATA_HELD_ITEM);
    sUiState.itemCategory = CUSTOM_MGBA_ITEM_CAT_ALL;
    RebuildStatusItemCandidates(curHeld);

    // Reject opening an empty picker when there is nothing to equip and nothing to remove.
    if (sUiState.itemCount <= 1 && curHeld == ITEM_NONE)
    {
        SetStatusFeedback(CUSTOM_STATE_EDIT_ERR_OUT_OF_RANGE, sMsgItemNoneOwned);
        PlaySE(SE_BOO);
        return;
    }

    sUiState.itemPickerActive = TRUE;
    CustomListScrollRepeat_Reset(&sUiState.itemScrollRepeat, gMain.heldKeys);
    SetStatusFeedback(CUSTOM_STATE_EDIT_OK, NULL);
    PlaySE(SE_SELECT);
}

/*
 * Processes one input step while the HPT3 Held Item Picker sub-pane has focus.
 * Controls match the HPT2 Held Item Override Picker identically.
 *
 * Params:
 *   newKeys           - Newly pressed or D-Pad repeated GBA buttons.
 *   newlyPressedVkeys - Edge-triggered virtual key bitmask.
 * Returns:
 *   TRUE while HPT3 remains open; FALSE only if backing Pokemon disappeared.
 */
static bool32 HandleStatusItemPickerInput(u16 newKeys, u16 newlyPressedVkeys)
{
    // B or [ZL] dismisses the picker without modifying the Pokemon.
    if ((newKeys & B_BUTTON) || (newlyPressedVkeys & CUSTOM_MGBA_VKEY_ZL))
    {
        sUiState.itemPickerActive = FALSE;
        SetStatusFeedback(CUSTOM_STATE_EDIT_OK, NULL);
        PlaySE(SE_SELECT);
        CustomStateEditorUi_Publish();
        return TRUE;
    }

    // [X] or START cycles the shared item category filter (All -> Battle -> Berries).
    if ((newlyPressedVkeys & CUSTOM_MGBA_VKEY_X) || (newKeys & START_BUTTON))
    {
        struct Pokemon mon;
        enum Item curHeld = ITEM_NONE;

        if (LoadActiveMon(&mon))
            curHeld = (enum Item)GetMonData(&mon, MON_DATA_HELD_ITEM);
        sUiState.itemCategory = (u8)((sUiState.itemCategory + 1u) % CUSTOM_MGBA_ITEM_CAT_COUNT);
        RebuildStatusItemCandidates(curHeld);
        SetStatusFeedback(CUSTOM_STATE_EDIT_OK, sItemCatMessages[sUiState.itemCategory]);
        PlaySE(SE_SELECT);
        CustomStateEditorUi_Publish();
        return TRUE;
    }

    // SELECT resets category to All and snaps cursor to index 0 (remove item).
    if (newKeys & SELECT_BUTTON)
    {
        sUiState.itemCategory = CUSTOM_MGBA_ITEM_CAT_ALL;
        RebuildStatusItemCandidates(ITEM_NONE);
        SetStatusFeedback(CUSTOM_STATE_EDIT_OK, sMsgCatAll);
        PlaySE(SE_SELECT);
        CustomStateEditorUi_Publish();
        return TRUE;
    }

    if (sUiState.itemCount == 0)
        return TRUE;

    // 2-column grid 3-stage accelerated hold-to-scroll (D-Pad) and L/R +/-10 page repeat.
    // Fresh taps wrap at list ends; continuous holds stop cleanly at the boundary.
    {
        bool32 isRepeat = FALSE;
        u16 scrollKey = CustomListScrollRepeat_Step(
            &sUiState.itemScrollRepeat,
            newKeys,
            gMain.heldKeys,
            DPAD_UP | DPAD_DOWN | DPAD_LEFT | DPAD_RIGHT,
            L_BUTTON | R_BUTTON,
            &isRepeat);

        if (scrollKey == DPAD_UP)
        {
            if (sUiState.itemCursor >= 2)
                sUiState.itemCursor -= 2;
            else if (!isRepeat)
                sUiState.itemCursor = (u16)(sUiState.itemCount - 1u);
            else
                return TRUE;

            NormalizeStatusItemScroll();
            SetStatusFeedback(CUSTOM_STATE_EDIT_OK, NULL);
            if (CustomListScrollRepeat_ShouldPlaySe(&sUiState.itemScrollRepeat, isRepeat))
                PlaySE(SE_SELECT);
            CustomStateEditorUi_Publish();
            return TRUE;
        }
        if (scrollKey == DPAD_DOWN)
        {
            if (sUiState.itemCursor + 2u < sUiState.itemCount)
                sUiState.itemCursor += 2;
            else if (!isRepeat)
                sUiState.itemCursor = 0;
            else
                return TRUE;

            NormalizeStatusItemScroll();
            SetStatusFeedback(CUSTOM_STATE_EDIT_OK, NULL);
            if (CustomListScrollRepeat_ShouldPlaySe(&sUiState.itemScrollRepeat, isRepeat))
                PlaySE(SE_SELECT);
            CustomStateEditorUi_Publish();
            return TRUE;
        }
        if (scrollKey == DPAD_LEFT)
        {
            if (sUiState.itemCursor > 0)
                sUiState.itemCursor--;
            else if (!isRepeat)
                sUiState.itemCursor = (u16)(sUiState.itemCount - 1u);
            else
                return TRUE;

            NormalizeStatusItemScroll();
            SetStatusFeedback(CUSTOM_STATE_EDIT_OK, NULL);
            if (CustomListScrollRepeat_ShouldPlaySe(&sUiState.itemScrollRepeat, isRepeat))
                PlaySE(SE_SELECT);
            CustomStateEditorUi_Publish();
            return TRUE;
        }
        if (scrollKey == DPAD_RIGHT)
        {
            if (sUiState.itemCursor + 1u < sUiState.itemCount)
                sUiState.itemCursor++;
            else if (!isRepeat)
                sUiState.itemCursor = 0;
            else
                return TRUE;

            NormalizeStatusItemScroll();
            SetStatusFeedback(CUSTOM_STATE_EDIT_OK, NULL);
            if (CustomListScrollRepeat_ShouldPlaySe(&sUiState.itemScrollRepeat, isRepeat))
                PlaySE(SE_SELECT);
            CustomStateEditorUi_Publish();
            return TRUE;
        }
        if (scrollKey == L_BUTTON)
        {
            u16 nextCursor = (sUiState.itemCursor >= CUSTOM_MGBA_EDITOR_ITEM_VISIBLE)
                ? (u16)(sUiState.itemCursor - CUSTOM_MGBA_EDITOR_ITEM_VISIBLE)
                : 0u;
            if (nextCursor == sUiState.itemCursor && isRepeat)
                return TRUE;

            sUiState.itemCursor = nextCursor;
            NormalizeStatusItemScroll();
            SetStatusFeedback(CUSTOM_STATE_EDIT_OK, NULL);
            if (CustomListScrollRepeat_ShouldPlaySe(&sUiState.itemScrollRepeat, isRepeat))
                PlaySE(SE_SELECT);
            CustomStateEditorUi_Publish();
            return TRUE;
        }
        if (scrollKey == R_BUTTON)
        {
            u16 nextCursor = (sUiState.itemCursor + CUSTOM_MGBA_EDITOR_ITEM_VISIBLE < sUiState.itemCount)
                ? (u16)(sUiState.itemCursor + CUSTOM_MGBA_EDITOR_ITEM_VISIBLE)
                : (u16)(sUiState.itemCount - 1u);
            if (nextCursor == sUiState.itemCursor && isRepeat)
                return TRUE;

            sUiState.itemCursor = nextCursor;
            NormalizeStatusItemScroll();
            SetStatusFeedback(CUSTOM_STATE_EDIT_OK, NULL);
            if (CustomListScrollRepeat_ShouldPlaySe(&sUiState.itemScrollRepeat, isRepeat))
                PlaySE(SE_SELECT);
            CustomStateEditorUi_Publish();
            return TRUE;
        }
    }

    // A applies the selected held item (or removes it on index 0) via CustomOwnedItems API.
    if (newKeys & A_BUTTON)
    {
        struct Pokemon mon;
        enum Item chosen = (enum Item)sStatusItemCandidates[sUiState.itemCursor];

        if (!LoadActiveMon(&mon))
            return FALSE;

        if (chosen == ITEM_NONE)
        {
            if (GetMonData(&mon, MON_DATA_HELD_ITEM) == ITEM_NONE)
            {
                sUiState.itemPickerActive = FALSE;
                SetStatusFeedback(CUSTOM_STATE_EDIT_OK, sMsgItemAlreadyEmpty);
                PlaySE(SE_SELECT);
            }
            else if (CustomOwnedItems_TryTakeFromMon(&mon, NULL))
            {
                CustomEditorSession_SyncHeldItem((u16)GetMonData(&mon, MON_DATA_HELD_ITEM));
                sUiState.itemPickerActive = FALSE;
                SetStatusFeedback(CUSTOM_STATE_EDIT_OK, sMsgItemRemoved);
                PlaySE(SE_SELECT);
            }
            else
            {
                SetStatusFeedback(CUSTOM_STATE_EDIT_ERR_OUT_OF_RANGE, sMsgItemBagFull);
                PlaySE(SE_BOO);
            }
        }
        else
        {
            if (CustomOwnedItems_TryEquipToMon(&mon, chosen))
            {
                CustomEditorSession_SyncHeldItem((u16)GetMonData(&mon, MON_DATA_HELD_ITEM));
                sUiState.itemPickerActive = FALSE;
                SetStatusFeedback(CUSTOM_STATE_EDIT_OK, sMsgItemEquipped);
                PlaySE(SE_SELECT);
            }
            else
            {
                SetStatusFeedback(CUSTOM_STATE_EDIT_ERR_OUT_OF_RANGE, sMsgItemBagFull);
                PlaySE(SE_BOO);
            }
        }
        CustomStateEditorUi_Publish();
        return TRUE;
    }

    return TRUE;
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

    case CUSTOM_STATUS_ROW_HELD_ITEM:
        // [X] or START quickly unequips the current held item via CustomOwnedItems.
        if ((newlyPressedVkeys & CUSTOM_MGBA_VKEY_X) || (newKeys & START_BUTTON))
        {
            if (GetMonData(mon, MON_DATA_HELD_ITEM) == ITEM_NONE)
            {
                SetStatusFeedback(CUSTOM_STATE_EDIT_OK, sMsgItemAlreadyEmpty);
                PlaySE(SE_BOO);
            }
            else if (CustomOwnedItems_TryTakeFromMon(mon, NULL))
            {
                CustomEditorSession_SyncHeldItem((u16)GetMonData(mon, MON_DATA_HELD_ITEM));
                SetStatusFeedback(CUSTOM_STATE_EDIT_OK, sMsgItemRemoved);
                PlaySE(SE_SELECT);
            }
            else
            {
                SetStatusFeedback(CUSTOM_STATE_EDIT_ERR_OUT_OF_RANGE, sMsgItemBagFull);
                PlaySE(SE_BOO);
            }
            return;
        }
        // A / Left / Right open the Held Item Picker on the right pane.
        if (delta != 0)
            TryOpenStatusItemPicker(mon);
        break;
    }
}

static void HandleGimmickTabAction(struct Pokemon *mon, u16 newKeys, u16 newlyPressedVkeys)
{
    enum Species species = GetMonData(mon, MON_DATA_SPECIES);
    u8 rowCount = CustomStateEditor_CanEditCapForm(species)
        ? CUSTOM_STATUS_ROW_GIMMICK_CAP_COUNT
        : CUSTOM_STATUS_ROW_GIMMICK_COUNT;
    u8 row = (sUiState.cursorRow < rowCount) ? sUiState.cursorRow : 0u;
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
            enum Type baseType = GetSpeciesType(species, 0);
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

    case CUSTOM_STATUS_ROW_GIMMICK_CAP_FORM:
        if ((newlyPressedVkeys & CUSTOM_MGBA_VKEY_X) || (newKeys & START_BUTTON))
        {
            res = CustomStateEditor_SetCapForm(mon, SPECIES_PIKACHU_ORIGINAL);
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
            return;
        }
        if (delta != 0)
        {
            enum Species nextCap = CustomStateEditor_GetNextCapForm(species, delta);
            res = CustomStateEditor_SetCapForm(mon, nextCap);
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
    if (!CustomEditorSession_ResetTarget(sUiState.sourceKind, sUiState.sourceBoxId, sUiState.sourceSlot))
    {
        sUiState.active = FALSE;
        return FALSE;
    }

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
    if (!CustomEditorSession_ResetTarget(sUiState.sourceKind, sUiState.sourceBoxId, sUiState.sourceSlot))
    {
        sUiState.active = FALSE;
        return FALSE;
    }

    // Box target ready.
    return TRUE;
}

bool32 CustomStateEditorUi_InitFromSharedSession(u8 sourceKind, u8 sourceBoxId, u8 sourceSlot)
{
    u8 normalizedBox = (sourceKind == CUSTOM_MGBA_STATUS_SOURCE_PARTY) ? 0xFFu : sourceBoxId;

    // Ensure SaveBlock3 mode flags exist before reading Champions/IV/Lv rules.
    if (!CustomSave_IsValid())
        CustomSave_InitDefaults();

    if (sourceKind == CUSTOM_MGBA_STATUS_SOURCE_PARTY)
    {
        if (!IsEditablePartySlot(sourceSlot))
            return FALSE;
    }
    else if (!IsEditableBoxSlot(normalizedBox, sourceSlot))
    {
        return FALSE;
    }

    // Attach to existing shared draft session (preserving all unsaved HPT4 edits).
    if (!CustomEditorSession_AttachOrReset(sourceKind, normalizedBox, sourceSlot))
        return FALSE;

    memset(&sUiState, 0, sizeof(sUiState));
    sUiState.active = TRUE;
    sUiState.sourceKind = sourceKind;
    sUiState.sourceBoxId = normalizedBox;
    sUiState.sourceSlot = sourceSlot;
    sUiState.activeTab = CUSTOM_MGBA_STATUS_TAB_EV;
    sUiState.cursorRow = 0;
    sUiState.presetIndex = CUSTOM_STAT_PRESET_CLEAR;
    sUiState.statusCode = CUSTOM_STATE_EDIT_OK;
    return TRUE;
}

bool32 CustomStateEditorUi_DidCloseSession(void)
{
    return sUiState.sessionClosed != FALSE;
}

bool32 CustomStateEditorUi_DidRequestHome(void)
{
    return sUiState.exitToHome != FALSE;
}

void CustomStateEditorUi_SyncInitialVkeys(u16 vkeys)
{
    // Seed previous virtual-key mask so buttons held at launch do not edge-fire.
    sUiState.prevVkeys = vkeys;
}

/*
 * Serializes the live HPT3 Status Editor view and active balance mode mask
 * into a 464-byte host packet.
 *
 * Params:
 *   outPkt - Destination buffer; no-op when NULL.
 * Preconditions:
 *   EWRAM and SaveBlock3 pointers are initialized.
 * Postconditions:
 *   outPkt is zero-filled before writing header, billing, mode, and (when a
 *   target mon loads) Pokemon fields.
 * Edge cases:
 *   If LoadActiveMon fails, header/mode/billing fields are still populated and
 *   species remains 0.
 */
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
#if CUSTOM_BALANCE
    outPkt->balanceModeMask = CustomBalance_GetActiveModeMask();
#endif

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

    // Populate live combined diff-BP billing metadata (shared HPT3 + HPT4 session).
    {
        struct CustomEditorDiffSummary diff;

        CustomEditorSession_ComputeDiff(&diff);
        outPkt->rawBpCost = diff.totalRawBp;
        outPkt->pendingBpCost = diff.totalEffBp;
        outPkt->playerBp = CustomEconomy_GetBp();
        outPkt->draftDirty = diff.anyDirty ? 1u : 0u;
        outPkt->billingDialog = sUiState.billingDialog;
        outPkt->billingCursor = sUiState.billingCursor;
        outPkt->editFreeFlag = diff.anyDirty
            ? ((diff.totalRawBp > 0 && diff.totalEffBp == 0) ? 1u : 0u)
            : (diff.stateFree ? 1u : 0u);
        outPkt->statePendingBp = (diff.stateEffBp > 255u) ? 255u : (u8)diff.stateEffBp;
        outPkt->movePendingBp = (diff.moveEffBp > 255u) ? 255u : (u8)diff.moveEffBp;
        outPkt->dirtyScopeMask = diff.dirtyScopeMask;
    }

    // Populate Held Item Picker metadata and visible slice when picker sub-pane is active.
    outPkt->itemPickerActive = sUiState.itemPickerActive ? 1u : 0u;
    outPkt->itemCategory = sUiState.itemCategory;
    if (sUiState.itemPickerActive)
    {
        u8 vis = 0;
        outPkt->itemTotalCount = sUiState.itemCount;
        outPkt->itemCursor = sUiState.itemCursor;
        outPkt->itemScrollOffset = sUiState.itemScrollOffset;
        for (i = 0; i < CUSTOM_MGBA_EDITOR_ITEM_VISIBLE; i++)
        {
            u16 idx = (u16)(sUiState.itemScrollOffset + i);
            if (idx >= sUiState.itemCount)
                break;
            outPkt->visibleItems[vis++] = sStatusItemCandidates[idx];
        }
        outPkt->itemVisibleCount = vis;
    }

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
#if CUSTOM_PASSIVE_ABILITY
    outPkt->passiveAbility = (u16)CustomPassive_GetEffectiveSpeciesPassive(species, (enum Ability)outPkt->ability);
    if (outPkt->passiveAbility != ABILITY_NONE)
    {
        u8 pflags = CUSTOM_MGBA_PASSIVE_FLAG_HAS_EXP_META;
        if (CustomPassive_IsAllUnlockedMode())
            pflags |= CUSTOM_MGBA_PASSIVE_FLAG_ALL_UNLOCKED | CUSTOM_MGBA_PASSIVE_FLAG_UNLOCKED;
        else if (CustomPassive_IsSpeciesUnlocked(species))
            pflags |= CUSTOM_MGBA_PASSIVE_FLAG_UNLOCKED;
        outPkt->passiveFlags = pflags;
        outPkt->passiveExp = CustomPassive_GetSpeciesExp(species);
        outPkt->passiveExpReq = CustomPassive_GetRequiredExp(species);
    }
#endif
    outPkt->abilitySlot = (u8)GetMonData(&mon, MON_DATA_ABILITY_NUM);
    for (i = 0; i < NUM_ABILITY_SLOTS; i++)
        outPkt->speciesAbilities[i] = (u16)GetSpeciesAbility(species, i);
    for (i = 0; i < MAX_MON_MOVES; i++)
        outPkt->moves[i] = (u16)GetMonData(&mon, MON_DATA_MOVE1 + i);

    outPkt->type1 = GetSpeciesType(species, 0);
    outPkt->type2 = GetSpeciesType(species, 1);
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
    outPkt->baseStats[0] = GetSpeciesBaseHP(species);
    outPkt->baseStats[1] = GetSpeciesBaseAttack(species);
    outPkt->baseStats[2] = GetSpeciesBaseDefense(species);
    outPkt->baseStats[3] = GetSpeciesBaseSpAttack(species);
    outPkt->baseStats[4] = GetSpeciesBaseSpDefense(species);
    outPkt->baseStats[5] = GetSpeciesBaseSpeed(species);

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

__attribute__((noinline)) void CustomStateEditorUi_Publish(void)
{
    struct CustomMgbaStatusEditorPacket pkt;

    // Rebuild full 464 B HPT3 snapshot and transmit to host.
    CustomStateEditorUi_BuildPacket(&pkt);
    CustomMgbaExt_PublishStatusEditor(&pkt);
}

void CustomStateEditorUi_SetEmbeddedInMoves(bool32 embedded)
{
    // Record whether a parent HPT4 Move Editor owns this HPT3 session.
    sUiState.embeddedInMoves = embedded ? TRUE : FALSE;
}

bool32 CustomStateEditorUi_GetTarget(u8 *outSourceKind, u8 *outBoxId, u8 *outSlot)
{
    // Validate the tracked slot so parent HPT4 can synchronize after target switches.
    if (sUiState.sourceKind == CUSTOM_MGBA_STATUS_SOURCE_PARTY)
    {
        if (!IsEditablePartySlot(sUiState.sourceSlot))
            return FALSE;
    }
    else
    {
        if (!IsEditableBoxSlot(sUiState.sourceBoxId, sUiState.sourceSlot))
            return FALSE;
    }

    if (outSourceKind != NULL)
        *outSourceKind = sUiState.sourceKind;
    if (outBoxId != NULL)
        *outBoxId = sUiState.sourceBoxId;
    if (outSlot != NULL)
        *outSlot = sUiState.sourceSlot;
    return TRUE;
}

bool32 CustomStateEditorUi_IsEditingMoves(void)
{
    // Report whether embedded HPT4 Move Editor owns input focus.
    return sUiState.editingMoves != FALSE;
}

bool32 CustomStateEditorUi_IsItemPickerActive(void)
{
    // Report whether the right-pane Held Item Picker owns input focus.
    return sUiState.itemPickerActive != FALSE;
}

u16 CustomStateEditorUi_ComputePendingBpCost(void)
{
    if (!sUiState.active)
        return 0;

    return CustomEditorSession_ComputeTotalPendingBp();
}

bool32 CustomStateEditorUi_IsDraftDirty(void)
{
    if (!sUiState.active)
        return FALSE;

    return CustomEditorSession_IsDirty();
}

enum CustomStateEditorResult CustomStateEditorUi_TryCommit(u16 *outPaidBp)
{
    u16 shortfall = 0;

    if (outPaidBp != NULL)
        *outPaidBp = 0;

    if (!sUiState.active || !CustomEditorSession_IsActive())
        return CUSTOM_STATE_EDIT_ERR_INVALID_MON;

    if (!CustomEditorSession_TryCommit(outPaidBp, &shortfall))
    {
        sUiState.statusCode = (u8)CUSTOM_STATE_EDIT_ERR_INSUFFICIENT_BP;
        CustomEditorSession_FormatShortfallToast(sUiState.statusUtf8, sizeof(sUiState.statusUtf8), shortfall);
        return CUSTOM_STATE_EDIT_ERR_INSUFFICIENT_BP;
    }

    SetStatusFeedback(CUSTOM_STATE_EDIT_OK, (const u8 *)"変更を確定しました");
    return CUSTOM_STATE_EDIT_OK;
}

void CustomStateEditorUi_DiscardDraft(void)
{
    if (!sUiState.active || !CustomEditorSession_IsActive())
        return;

    CustomEditorSession_Discard();
    SetStatusFeedback(CUSTOM_STATE_EDIT_OK, (const u8 *)"変更を破棄して元に戻しました");
}

static bool32 ExecutePendingStateBillingAction(void)
{
    u8 action = sUiState.billingAction;

    sUiState.billingDialog = 0;
    sUiState.billingCursor = 0;
    sUiState.billingAction = CUSTOM_STATE_BILLING_ACTION_NONE;

    if (action == CUSTOM_STATE_BILLING_ACTION_EXIT)
    {
        CustomEditorSession_End();
        sUiState.sessionClosed = TRUE;
        sUiState.active = FALSE;
        if (!sUiState.embeddedInMoves)
            CustomMgbaExt_HideOverlay();
        return FALSE;
    }

    if (action == CUSTOM_STATE_BILLING_ACTION_SWITCH_MON)
    {
        if (SwitchToNextTargetMon())
            PlaySE(SE_SELECT);
        else
            PlaySE(SE_BOO);
        CustomStateEditorUi_Publish();
        return TRUE;
    }

    CustomStateEditorUi_Publish();
    return TRUE;
}

static bool32 HandleStateBillingDialogInput(u16 newKeys)
{
    // B closes modal cleanly and returns to editing without spending BP or losing draft.
    if (newKeys & B_BUTTON)
    {
        sUiState.billingDialog = 0;
        sUiState.billingCursor = 0;
        sUiState.billingAction = CUSTOM_STATE_BILLING_ACTION_NONE;
        SetStatusFeedback(CUSTOM_STATE_EDIT_OK, NULL);
        PlaySE(SE_SELECT);
        CustomStateEditorUi_Publish();
        return TRUE;
    }

    // Left/Up and Right/Down cycle 0 (Commit) <-> 1 (Discard) <-> 2 (Continue editing).
    if (newKeys & (DPAD_LEFT | DPAD_UP))
    {
        sUiState.billingCursor = (sUiState.billingCursor == 0) ? 2u : (u8)(sUiState.billingCursor - 1u);
        PlaySE(SE_SELECT);
        CustomStateEditorUi_Publish();
        return TRUE;
    }
    if (newKeys & (DPAD_RIGHT | DPAD_DOWN))
    {
        sUiState.billingCursor = (u8)((sUiState.billingCursor + 1u) % 3u);
        PlaySE(SE_SELECT);
        CustomStateEditorUi_Publish();
        return TRUE;
    }

    if (newKeys & (A_BUTTON | START_BUTTON))
    {
        if (sUiState.billingCursor == 0)
        {
            // Commit combined status + move draft & deduct effective BP. On insufficient BP, preserve draft and stay open.
            enum CustomStateEditorResult res = CustomStateEditorUi_TryCommit(NULL);
            if (res == CUSTOM_STATE_EDIT_OK)
            {
                PlaySE(SE_SELECT);
                return ExecutePendingStateBillingAction();
            }
            sUiState.billingDialog = 0;
            sUiState.billingCursor = 0;
            sUiState.billingAction = CUSTOM_STATE_BILLING_ACTION_NONE;
            PlaySE(SE_BOO);
            CustomStateEditorUi_Publish();
            return TRUE;
        }
        if (sUiState.billingCursor == 1)
        {
            // Discard combined status + move draft & restore snapshot (0 BP spent).
            CustomStateEditorUi_DiscardDraft();
            PlaySE(SE_SELECT);
            return ExecutePendingStateBillingAction();
        }

        // Cursor 2: Continue editing without modifying draft.
        sUiState.billingDialog = 0;
        sUiState.billingCursor = 0;
        sUiState.billingAction = CUSTOM_STATE_BILLING_ACTION_NONE;
        SetStatusFeedback(CUSTOM_STATE_EDIT_OK, NULL);
        PlaySE(SE_SELECT);
        CustomStateEditorUi_Publish();
        return TRUE;
    }

    return TRUE;
}

static bool32 RequestStateBillingOrAction(enum CustomStateBillingAction action)
{
    if (action == CUSTOM_STATE_BILLING_ACTION_SWITCH_MON && !HasOtherEditableTarget())
    {
        SetStatusFeedback(CUSTOM_STATE_EDIT_OK, sMsgNoOtherMon);
        PlaySE(SE_BOO);
        CustomStateEditorUi_Publish();
        return TRUE;
    }

    sUiState.billingAction = (u8)action;
    if (CustomStateEditorUi_IsDraftDirty())
    {
        sUiState.billingDialog = 1;
        sUiState.billingCursor = 0;
        SetStatusFeedback(CUSTOM_STATE_EDIT_OK, NULL);
        PlaySE(SE_SELECT);
        CustomStateEditorUi_Publish();
        return TRUE;
    }

    return ExecutePendingStateBillingAction();
}

#if CUSTOM_POKEDEX_HD_UI
static __attribute__((noinline)) void TryOpenPokedexFromStateEditor(u16 vkeys)
{
    struct Pokemon mon;

    if (LoadActiveMon(&mon))
    {
        enum Species sp = (enum Species)GetMonData(&mon, MON_DATA_SPECIES);
        if (CustomPokedexUi_OpenEmbedded(CUSTOM_POKEDEX_MODE_TRAINING_JUMP,
                                         sp,
                                         CustomEditorSession_IsDirty(),
                                         TRUE,
                                         vkeys))
        {
            sUiState.viewingPokedex = TRUE;
            sUiState.exitToHome = FALSE;
            PlaySE(SE_SELECT);
            return;
        }
    }
    PlaySE(SE_BOO);
}
#endif

static __attribute__((noinline)) bool32 TryOpenItemPickerFromStateEditor(void)
{
    struct Pokemon mon;

    if (!LoadActiveMon(&mon))
        return FALSE;
    TryOpenStatusItemPicker(&mon);
    CustomStateEditorUi_Publish();
    return TRUE;
}

static __attribute__((noinline)) bool32 DispatchStateTabAction(u16 newKeys, u16 newlyPressedVkeys)
{
    struct Pokemon mon;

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
    return TRUE;
}

bool32 CustomStateEditorUi_StepInput(u16 newKeys, u16 vkeys)
{
    u16 newlyPressedVkeys;

    // Guard inactive state cleanly.
    if (!sUiState.active)
        return FALSE;

#if CUSTOM_POKEDEX_HD_UI
    // Route all input to embedded HPTK Pokedex (TRAINING_JUMP) until B back or confirmed START->Home.
    if (sUiState.viewingPokedex)
    {
        if (!CustomPokedexUi_StepInput(newKeys, vkeys))
        {
            sUiState.viewingPokedex = FALSE;
            sUiState.prevVkeys = vkeys;
            if (CustomPokedexUi_DidRequestHome())
            {
                CustomEditorSession_End();
                sUiState.sessionClosed = TRUE;
                sUiState.exitToHome = TRUE;
                sUiState.active = FALSE;
                if (!sUiState.embeddedInMoves)
                    CustomMgbaExt_HideOverlay();
                return FALSE;
            }
            // Normal B exit: return directly to this Pokemon's HPT3 screen with draft intact.
            CustomStateEditorUi_Publish();
        }
        return TRUE;
    }
#endif

#if CUSTOM_MOVE_EDITOR
    // Route all input to embedded HPT4 Move Editor until the player flips back ([ZL]) or finishes session (B).
    if (sUiState.editingMoves)
    {
        if (!CustomMoveEditorUi_StepInput(newKeys, vkeys))
        {
            u8 retKind = 0;
            u8 retBox = 0;
            u8 retSlot = 0;

            // If player committed, discarded, or exited via B in HPT4, finish the unified session cleanly in one step.
            if (CustomMoveEditorUi_DidCloseSession())
            {
                sUiState.editingMoves = FALSE;
                sUiState.sessionClosed = TRUE;
                sUiState.exitToHome = CustomMoveEditorUi_DidRequestHome() ? TRUE : FALSE;
                sUiState.active = FALSE;
                if (!sUiState.embeddedInMoves)
                    CustomMgbaExt_HideOverlay();
                return FALSE;
            }

            // Otherwise [ZL] flipped back to HPT3 while preserving the shared live draft session.
            if (CustomMoveEditorUi_GetTarget(&retKind, &retBox, &retSlot)
             && retKind == sUiState.sourceKind)
            {
                if (retBox != sUiState.sourceBoxId || retSlot != sUiState.sourceSlot)
                {
                    sUiState.sourceBoxId = retBox;
                    sUiState.sourceSlot = retSlot;
                    sUiState.presetIndex = CUSTOM_STAT_PRESET_CLEAR;
                }
            }
            sUiState.editingMoves = FALSE;
            sUiState.prevVkeys = vkeys;
            SetStatusFeedback(CUSTOM_STATE_EDIT_OK, CustomEditorSession_IsDirty() ? sMsgMovesUpdated : NULL);
            PlaySE(SE_SELECT);
            CustomStateEditorUi_Publish();
        }
        return TRUE;
    }
#endif

    newlyPressedVkeys = (u16)(vkeys & (u16)(~sUiState.prevVkeys));
    sUiState.prevVkeys = vkeys;

    // Billing commit/discard confirmation modal intercepts all input above editor tabs.
    if (sUiState.billingDialog != 0)
        return HandleStateBillingDialogInput(newKeys);

    // Route all input to the Held Item Picker sub-pane while active.
    if (sUiState.itemPickerActive)
        return HandleStatusItemPickerInput(newKeys, newlyPressedVkeys);

    // B exits immediately when clean, or opens the unified commit/discard modal when draft has unsaved changes.
    if (newKeys & B_BUTTON)
        return RequestStateBillingOrAction(CUSTOM_STATE_BILLING_ACTION_EXIT);

    // Virtual [ZL] opens the Held Item Picker directly from any tab.
    if (newlyPressedVkeys & CUSTOM_MGBA_VKEY_ZL)
        return TryOpenItemPickerFromStateEditor();

#if CUSTOM_POKEDEX_HD_UI
    // [START] (or [G]/[R3] fallback) jumps to HPTK Pokedex (TRAINING_JUMP) preserving draft; presets stay on [X].
    if ((newKeys & START_BUTTON) || (newlyPressedVkeys & CUSTOM_MGBA_VKEY_POKEDEX))
    {
        TryOpenPokedexFromStateEditor(vkeys);
        return TRUE;
    }
#endif

#if CUSTOM_MOVE_EDITOR
    // Virtual [ZR] flips seamlessly to/from HPT4 without prompting, carrying unsaved edits in the shared session.
    if (newlyPressedVkeys & CUSTOM_MGBA_VKEY_ZR)
    {
        if (sUiState.embeddedInMoves)
        {
            sUiState.sessionClosed = FALSE;
            sUiState.active = FALSE;
            return FALSE;
        }
        if (CustomMoveEditorUi_InitFromSharedSession(sUiState.sourceKind, sUiState.sourceBoxId, sUiState.sourceSlot))
        {
            sUiState.editingMoves = TRUE;
            CustomMoveEditorUi_SetEmbeddedInStatus(TRUE);
            CustomMoveEditorUi_SyncInitialVkeys(vkeys);
            PlaySE(SE_SELECT);
            CustomMoveEditorUi_Publish();
        }
        else
        {
            PlaySE(SE_BOO);
            CustomStateEditorUi_Publish();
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

    // Virtual [Y] cycles to the next editable Pokemon (prompting to commit/discard if dirty).
    if (newlyPressedVkeys & CUSTOM_MGBA_VKEY_Y)
        return RequestStateBillingOrAction(CUSTOM_STATE_BILLING_ACTION_SWITCH_MON);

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

    return DispatchStateTabAction(newKeys, newlyPressedVkeys);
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
    static const enum Item sSeedItems[] = {
        ITEM_CLEAR_AMULET,
        ITEM_FOCUS_SASH,
        ITEM_SITRUS_BERRY,
        ITEM_WELLSPRING_MASK,
        ITEM_ASSAULT_VEST,
        ITEM_CHOICE_SCARF,
        ITEM_CHOICE_BAND,
        ITEM_CHOICE_SPECS,
        ITEM_LIFE_ORB,
        ITEM_LEFTOVERS,
        ITEM_ROCKY_HELMET,
        ITEM_COVERT_CLOAK,
        ITEM_LUM_BERRY,
        ITEM_BOOSTER_ENERGY,
    };
    u32 i;
    bool32 hasEditableParty = FALSE;

    // Preserve existing player party whenever at least one editable Pokemon is present.
    for (i = 0; i < PARTY_SIZE; i++)
    {
        if (IsEditablePartySlot((u8)i))
        {
            hasEditableParty = TRUE;
            break;
        }
    }

    // Populate 3 representative competitive Pokemon (genderless, dual-gender, forced-Tera).
    if (!hasEditableParty)
    {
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

    // Seed core competitive items in infinite-owned mode only when no held items are unlocked yet.
    if (CustomSave_GetOwnedItemsMode() == CUSTOM_OWNED_ITEMS_MODE_ON
     && !CustomOwnedItems_HasAnyInPocket(POCKET_ITEMS)
     && !CustomOwnedItems_HasAnyInPocket(POCKET_BERRIES))
    {
        for (i = 0; i < ARRAY_COUNT(sSeedItems); i++)
            CustomOwnedItems_GrantItem(sSeedItems[i]);
    }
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
    // When embedded HPTK Pokedex is active, use its slower dedicated repeat throttle instead of vanilla 5-frame speed.
    if (CustomPokedexUi_IsOpen())
        inputKeys = CustomPokedexUi_FilterLiveKeys(gMain.newKeys, gMain.heldKeys);
    else
        inputKeys = (u16)(gMain.newKeys | (gMain.newAndRepeatedKeys & DPAD_ANY));
    if (!CustomStateEditorUi_StepInput(inputKeys, vkeys))
    {
        bool8 fromScript = sUiState.launchedFromScript;
        bool8 fromHome = sUiState.launchedFromHome;

        sUiState.launchedFromHome = FALSE;
        PlaySE(SE_PC_OFF);
        DestroyTask(taskId);
        if (fromHome)
            CustomHome_OnSubOverlayClosed();
        else if (fromScript)
            ScriptContext_Enable();
    }
}

static void LaunchStateEditorFromScript(struct ScriptContext *ctx, bool32 seedIfEmpty)
{
    u8 taskId;
    bool32 initialized = FALSE;

    // Safely bypass on stock mGBA / real GBA hardware where HD overlay I/O is absent.
    if (!CustomMgbaExt_Probe())
    {
        gSpecialVar_Result = 0;
        return;
    }

    if (!CustomSave_IsValid())
        CustomSave_InitDefaults();

    if (seedIfEmpty)
    {
        SeedSandboxPartyIfEmpty();
        initialized = CustomStateEditorUi_InitForParty(CUSTOM_STATUS_AUTO_SLOT);
    }
    else
    {
        // Lobby NPCs inspect real party first, then fall back to the first populated PC box.
        initialized = CustomStateEditorUi_InitForParty(CUSTOM_STATUS_AUTO_SLOT);
        if (!initialized)
        {
            u8 boxId;
            for (boxId = 0; boxId < TOTAL_BOXES_COUNT; boxId++)
            {
                if (CustomStateEditorUi_InitForBox(boxId, CUSTOM_STATUS_AUTO_SLOT))
                {
                    initialized = TRUE;
                    break;
                }
            }
        }
    }

    if (!initialized)
    {
        gSpecialVar_Result = seedIfEmpty ? 0 : 2;
        return;
    }

    sUiState.launchedFromScript = TRUE;
    CustomStateEditorUi_Publish();

    // Pause script execution until the player exits HPT3 with B.
    ScriptContext_Stop();
    if (ctx != NULL)
        ctx->waitAfterCallNative = TRUE;

    gSpecialVar_Result = 1;
    taskId = CreateTask(Task_CustomStateEditorUi, 8);
    gTasks[taskId].data[0] = 1;
}

void CustomStateEditorUi_ScriptLaunch(struct ScriptContext *ctx)
{
    LaunchStateEditorFromScript(ctx, TRUE);
}

void CustomStateEditorUi_ScriptLaunchNoSeed(struct ScriptContext *ctx)
{
    LaunchStateEditorFromScript(ctx, FALSE);
}

bool32 CustomStateEditorUi_StartFromHome(void)
{
    u8 taskId;
    bool32 initialized = FALSE;

    if (!CustomMgbaExt_Probe())
        return FALSE;

    if (!CustomSave_IsValid())
        CustomSave_InitDefaults();

    // Prefer real Party first, falling back to the first populated PC Box.
    initialized = CustomStateEditorUi_InitForParty(CUSTOM_STATUS_AUTO_SLOT);
    if (!initialized)
    {
        u8 boxId;
        for (boxId = 0; boxId < TOTAL_BOXES_COUNT; boxId++)
        {
            if (CustomStateEditorUi_InitForBox(boxId, CUSTOM_STATUS_AUTO_SLOT))
            {
                initialized = TRUE;
                break;
            }
        }
    }

    if (!initialized)
        return FALSE;

    sUiState.launchedFromScript = FALSE;
    sUiState.launchedFromHome = TRUE;
    CustomStateEditorUi_Publish();

    taskId = CreateTask(Task_CustomStateEditorUi, 8);
    gTasks[taskId].data[0] = 1;
    return TRUE;
}

bool32 CustomStateEditorUi_StartFromHomeForTarget(u8 sourceKind, u8 sourceBoxId, u8 sourceSlot)
{
    u8 taskId;
    bool32 initialized;

    if (!CustomMgbaExt_Probe())
        return FALSE;

    if (!CustomSave_IsValid())
        CustomSave_InitDefaults();

    initialized = (sourceKind == CUSTOM_MGBA_STATUS_SOURCE_PARTY)
        ? CustomStateEditorUi_InitForParty(sourceSlot)
        : CustomStateEditorUi_InitForBox(sourceBoxId, sourceSlot);
    if (!initialized)
        return FALSE;

    sUiState.launchedFromScript = FALSE;
    sUiState.launchedFromHome = TRUE;
    CustomStateEditorUi_Publish();

    taskId = CreateTask(Task_CustomStateEditorUi, 8);
    gTasks[taskId].data[0] = 1;
    return TRUE;
}

#else

bool32 CustomStateEditorUi_InitForParty(u8 partySlot) { (void)partySlot; return FALSE; }
bool32 CustomStateEditorUi_InitForBox(u8 boxId, u8 boxSlot) { (void)boxId; (void)boxSlot; return FALSE; }
void CustomStateEditorUi_SyncInitialVkeys(u16 vkeys) { (void)vkeys; }
bool32 CustomStateEditorUi_StepInput(u16 newKeys, u16 vkeys) { (void)newKeys; (void)vkeys; return FALSE; }
void CustomStateEditorUi_BuildPacket(struct CustomMgbaStatusEditorPacket *outPkt) { (void)outPkt; }
void CustomStateEditorUi_Publish(void) {}
void CustomStateEditorUi_SetEmbeddedInMoves(bool32 embedded) { (void)embedded; }
bool32 CustomStateEditorUi_GetTarget(u8 *outSourceKind, u8 *outBoxId, u8 *outSlot) { (void)outSourceKind; (void)outBoxId; (void)outSlot; return FALSE; }
bool32 CustomStateEditorUi_IsEditingMoves(void) { return FALSE; }
bool32 CustomStateEditorUi_IsItemPickerActive(void) { return FALSE; }
bool32 CustomStateEditorUi_DidCloseSession(void) { return FALSE; }
bool32 CustomStateEditorUi_DidRequestHome(void) { return FALSE; }
void CustomStateEditorUi_ScriptLaunch(struct ScriptContext *ctx) { (void)ctx; gSpecialVar_Result = FALSE; }
void CustomStateEditorUi_ScriptLaunchNoSeed(struct ScriptContext *ctx) { (void)ctx; gSpecialVar_Result = FALSE; }
bool32 CustomStateEditorUi_StartFromHome(void) { return FALSE; }
bool32 CustomStateEditorUi_StartFromHomeForTarget(u8 sourceKind, u8 sourceBoxId, u8 sourceSlot) { (void)sourceKind; (void)sourceBoxId; (void)sourceSlot; return FALSE; }

#endif // CUSTOM_MGBA_EXT && CUSTOM_STATE_EDITOR

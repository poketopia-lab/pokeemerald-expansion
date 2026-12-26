#include "global.h"
#include "battle.h"
#include "pokemon.h"
#include "pokemon_storage_system.h"
#include "sound.h"
#include "constants/battle.h"
#include "constants/pokemon.h"
#include "constants/songs.h"
#include "constants/species.h"
#include "custom/battle_teams.h"
#include "custom/colosseum.h"
#include "custom/economy.h"
#include "custom/mgba_ext.h"
#include "custom/quest.h"
#include "custom/save_data.h"

#if CUSTOM_QUEST

#define QUEST_PACK_ALL_MASK (CUSTOM_COLOSSEUM_UNLOCK_PACK_CHOICE \
                           | CUSTOM_COLOSSEUM_UNLOCK_PACK_DEFENSE \
                           | CUSTOM_COLOSSEUM_UNLOCK_PACK_BERRIES \
                           | CUSTOM_COLOSSEUM_UNLOCK_PACK_FIELD \
                           | CUSTOM_COLOSSEUM_UNLOCK_PACK_GIMMICK)

static EWRAM_DATA struct CustomQuestBattleTracker sBattleTracker = {0};
static EWRAM_DATA struct CustomQuestToastBatch sToastQueue[CUSTOM_QUEST_TOAST_QUEUE_CAPACITY] = {0};
static EWRAM_DATA u8 sToastHead = 0;
static EWRAM_DATA u8 sToastTail = 0;
static EWRAM_DATA u8 sToastCount = 0;
static EWRAM_DATA u16 sToastBatchSeq = 0;
static EWRAM_DATA u8 sToastSeRemaining = 0;
static EWRAM_DATA u8 sToastSeCooldown = 0;

/* Matches mGBA HPTF cascade card cadence: 8F slide-in + 50F chain hold + 6F slide-out. */
#define CUSTOM_QUEST_TOAST_SE_INTERVAL_FRAMES 64u

/*
 * Provisional 50-quest ROM catalog (single source of truth).
 * Every entry defines an explicit Japanese completion condition so players
 * always know exactly how to complete each quest.
 * Stable IDs [0..49] map 1:1 to SaveBlock3.custom.quest completedBits/claimedBits.
 */
static const struct CustomQuestDef sQuestDefs[CUSTOM_QUEST_ACTIVE_COUNT] =
{
    /* ---- Category A: Main progression & early start-dash (Q01..Q12) ---- */
    {
        .questId = 0,
        .category = CUSTOM_QUEST_CAT_MAIN,
        .prereqQuestId = CUSTOM_QUEST_ID_NONE,
        .ruleKind = CUSTOM_QUEST_RULE_ONBOARDING_DONE,
        .ruleParam = 0,
        .targetValue = 1,
        .rewardBp = 5,
        .rewardMoneyHundred = 10,
        .rewardUnlockBit = 0,
        .nameUtf8 = "はじまりの一戦",
        .conditionUtf8 = "開幕エキシビションを完了する（またはスキップしてホームへ進む）",
        .rewardNoteUtf8 = "¥1,000 / 5 BP",
    },
    {
        .questId = 1,
        .category = CUSTOM_QUEST_CAT_MAIN,
        .prereqQuestId = CUSTOM_QUEST_ID_NONE,
        .ruleKind = CUSTOM_QUEST_RULE_TOTAL_WINS,
        .ruleParam = 0,
        .targetValue = 1,
        .rewardBp = 10,
        .rewardMoneyHundred = 20,
        .rewardUnlockBit = 0,
        .nameUtf8 = "初勝利の凱歌",
        .conditionUtf8 = "いずれかのコロシアムで初めて 1 勝する",
        .rewardNoteUtf8 = "¥2,000 / 10 BP",
    },
    {
        .questId = 2,
        .category = CUSTOM_QUEST_CAT_MAIN,
        .prereqQuestId = CUSTOM_QUEST_ID_NONE,
        .ruleKind = CUSTOM_QUEST_RULE_COUNTER_AT_LEAST,
        .ruleParam = CUSTOM_QUEST_CTR_SUPER_EFF_KOS,
        .targetValue = 1,
        .rewardBp = 5,
        .rewardMoneyHundred = 15,
        .rewardUnlockBit = 0,
        .nameUtf8 = "弱点を見抜く",
        .conditionUtf8 = "戦闘中に「効果ばつぐん」の技で相手ポケモンを 1 体倒す",
        .rewardNoteUtf8 = "¥1,500 / 5 BP",
    },
    {
        .questId = 3,
        .category = CUSTOM_QUEST_CAT_MAIN,
        .prereqQuestId = CUSTOM_QUEST_ID_NONE,
        .ruleKind = CUSTOM_QUEST_RULE_COUNTER_AT_LEAST,
        .ruleParam = CUSTOM_QUEST_CTR_TERA_WINS,
        .targetValue = 1,
        .rewardBp = 8,
        .rewardMoneyHundred = 15,
        .rewardUnlockBit = 0,
        .nameUtf8 = "テラスタル初実戦",
        .conditionUtf8 = "テラスタルを発動したバトルに 1 回勝利する",
        .rewardNoteUtf8 = "¥1,500 / 8 BP",
    },
    {
        .questId = 4,
        .category = CUSTOM_QUEST_CAT_MAIN,
        .prereqQuestId = CUSTOM_QUEST_ID_NONE,
        .ruleKind = CUSTOM_QUEST_RULE_COUNTER_AT_LEAST,
        .ruleParam = CUSTOM_QUEST_CTR_DEATHLESS_WINS,
        .targetValue = 1,
        .rewardBp = 10,
        .rewardMoneyHundred = 20,
        .rewardUnlockBit = 0,
        .nameUtf8 = "無傷の快勝",
        .conditionUtf8 = "味方が 1 体もひんしにならずにバトルへ 1 回勝利する",
        .rewardNoteUtf8 = "¥2,000 / 10 BP",
    },
    {
        .questId = 5,
        .category = CUSTOM_QUEST_CAT_MAIN,
        .prereqQuestId = CUSTOM_QUEST_ID_NONE,
        .ruleKind = CUSTOM_QUEST_RULE_MAX_STREAK,
        .ruleParam = 0,
        .targetValue = 3,
        .rewardBp = 10,
        .rewardMoneyHundred = 25,
        .rewardUnlockBit = 0,
        .nameUtf8 = "連勝の波に乗る",
        .conditionUtf8 = "いずれかのコロシアムで 3 連勝を達成する",
        .rewardNoteUtf8 = "¥2,500 / 10 BP",
    },
    {
        .questId = 6,
        .category = CUSTOM_QUEST_CAT_MAIN,
        .prereqQuestId = 1,
        .ruleKind = CUSTOM_QUEST_RULE_CUP_RANK_CLEAR,
        .ruleParam = 0, /* Gate */
        .targetValue = 1,
        .rewardBp = 20,
        .rewardMoneyHundred = 50,
        .rewardUnlockBit = 0,
        .nameUtf8 = "ゲート突破",
        .conditionUtf8 = "ゲートコロシアムをシングルまたはダブルで 7 連勝して制覇する",
        .rewardNoteUtf8 = "¥5,000 / 20 BP",
    },
    {
        .questId = 7,
        .category = CUSTOM_QUEST_CAT_MAIN,
        .prereqQuestId = 1,
        .ruleKind = CUSTOM_QUEST_RULE_CUP_RANK_CLEAR,
        .ruleParam = 1, /* Sunset */
        .targetValue = 1,
        .rewardBp = 20,
        .rewardMoneyHundred = 50,
        .rewardUnlockBit = 0,
        .nameUtf8 = "純戦術の証明",
        .conditionUtf8 = "サンセットコロシアム（ギミックなし）を 7 連勝して制覇する",
        .rewardNoteUtf8 = "¥5,000 / 20 BP",
    },
    {
        .questId = 8,
        .category = CUSTOM_QUEST_CAT_MAIN,
        .prereqQuestId = 1,
        .ruleKind = CUSTOM_QUEST_RULE_CUP_RANK_CLEAR,
        .ruleParam = 2, /* Factory */
        .targetValue = 1,
        .rewardBp = 20,
        .rewardMoneyHundred = 50,
        .rewardUnlockBit = 0,
        .nameUtf8 = "レンタル使いの心得",
        .conditionUtf8 = "ファクトリーコロシアム（レンタル限定）を 7 連勝して制覇する",
        .rewardNoteUtf8 = "¥5,000 / 20 BP",
    },
    {
        .questId = 9,
        .category = CUSTOM_QUEST_CAT_MAIN,
        .prereqQuestId = 6,
        .ruleKind = CUSTOM_QUEST_RULE_CUP_RANK_CLEAR,
        .ruleParam = 3, /* Castle */
        .targetValue = 1,
        .rewardBp = 30,
        .rewardMoneyHundred = 80,
        .rewardUnlockBit = 0,
        .nameUtf8 = "禁伝激突",
        .conditionUtf8 = "キャッスルコロシアム（禁伝 2 体ルール）を 7 連勝して制覇する",
        .rewardNoteUtf8 = "¥8,000 / 30 BP",
    },
    {
        .questId = 10,
        .category = CUSTOM_QUEST_CAT_MAIN,
        .prereqQuestId = 9,
        .ruleKind = CUSTOM_QUEST_RULE_CUP_RANK_CLEAR,
        .ruleParam = 4, /* Starview */
        .targetValue = 1,
        .rewardBp = 40,
        .rewardMoneyHundred = 100,
        .rewardUnlockBit = 0,
        .nameUtf8 = "全ギミックの頂",
        .conditionUtf8 = "スタービューコロシアム（全ギミック許可）を 7 連勝して制覇する",
        .rewardNoteUtf8 = "¥10,000 / 40 BP",
    },
    {
        .questId = 11,
        .category = CUSTOM_QUEST_CAT_MAIN,
        .prereqQuestId = 6,
        .ruleKind = CUSTOM_QUEST_RULE_CUP_MASK_CLEAR,
        .ruleParam = 0x1Fu, /* cups[0..4] */
        .targetValue = 1,
        .rewardBp = 60,
        .rewardMoneyHundred = 150,
        .rewardUnlockBit = CUSTOM_QUEST_UNLOCK_TITLE_FIVE_CUPS,
        .nameUtf8 = "基本 5 施設制覇",
        .conditionUtf8 = "ゲート・サンセット・ファクトリー・キャッスル・スタービューの 5 施設すべてを制覇する",
        .rewardNoteUtf8 = "¥15,000 / 60 BP / 称号",
    },

    /* ---- Category B: Per-facility Master, Phase C rules & Cauldron (Q13..Q28) ---- */
    {
        .questId = 12,
        .category = CUSTOM_QUEST_CAT_FACILITY,
        .prereqQuestId = 6,
        .ruleKind = CUSTOM_QUEST_RULE_CUP_RANK_CLEAR,
        .ruleParam = 0,
        .targetValue = 2,
        .rewardBp = 35,
        .rewardMoneyHundred = 80,
        .rewardUnlockBit = 0,
        .nameUtf8 = "ゲート・マスター",
        .conditionUtf8 = "ゲートコロシアムのマスターランクを 7 連勝して制覇する",
        .rewardNoteUtf8 = "¥8,000 / 35 BP",
    },
    {
        .questId = 13,
        .category = CUSTOM_QUEST_CAT_FACILITY,
        .prereqQuestId = 7,
        .ruleKind = CUSTOM_QUEST_RULE_CUP_RANK_CLEAR,
        .ruleParam = 1,
        .targetValue = 2,
        .rewardBp = 35,
        .rewardMoneyHundred = 80,
        .rewardUnlockBit = 0,
        .nameUtf8 = "サンセット・マスター",
        .conditionUtf8 = "サンセットコロシアムのマスターランクを 7 連勝して制覇する",
        .rewardNoteUtf8 = "¥8,000 / 35 BP",
    },
    {
        .questId = 14,
        .category = CUSTOM_QUEST_CAT_FACILITY,
        .prereqQuestId = 8,
        .ruleKind = CUSTOM_QUEST_RULE_CUP_RANK_CLEAR,
        .ruleParam = 2,
        .targetValue = 2,
        .rewardBp = 35,
        .rewardMoneyHundred = 80,
        .rewardUnlockBit = 0,
        .nameUtf8 = "ファクトリー・マスター",
        .conditionUtf8 = "ファクトリーコロシアムのマスターランクを 7 連勝して制覇する",
        .rewardNoteUtf8 = "¥8,000 / 35 BP",
    },
    {
        .questId = 15,
        .category = CUSTOM_QUEST_CAT_FACILITY,
        .prereqQuestId = 9,
        .ruleKind = CUSTOM_QUEST_RULE_CUP_RANK_CLEAR,
        .ruleParam = 3,
        .targetValue = 2,
        .rewardBp = 45,
        .rewardMoneyHundred = 120,
        .rewardUnlockBit = 0,
        .nameUtf8 = "キャッスル・マスター",
        .conditionUtf8 = "キャッスルコロシアムのマスターランクを 7 連勝して制覇する",
        .rewardNoteUtf8 = "¥12,000 / 45 BP",
    },
    {
        .questId = 16,
        .category = CUSTOM_QUEST_CAT_FACILITY,
        .prereqQuestId = 10,
        .ruleKind = CUSTOM_QUEST_RULE_CUP_RANK_CLEAR,
        .ruleParam = 4,
        .targetValue = 2,
        .rewardBp = 50,
        .rewardMoneyHundred = 150,
        .rewardUnlockBit = 0,
        .nameUtf8 = "スタービュー・マスター",
        .conditionUtf8 = "スタービューコロシアムのマスターランクを 7 連勝して制覇する",
        .rewardNoteUtf8 = "¥15,000 / 50 BP",
    },
    {
        .questId = 17,
        .category = CUSTOM_QUEST_CAT_FACILITY,
        .prereqQuestId = 6,
        .ruleKind = CUSTOM_QUEST_RULE_CUP_BEST_WINS,
        .ruleParam = 5, /* Reverse (Phase C) */
        .targetValue = 1,
        .rewardBp = 12,
        .rewardMoneyHundred = 30,
        .rewardUnlockBit = 0,
        .nameUtf8 = "さかさ世界の第一歩",
        .conditionUtf8 = "リバースコロシアム（タイプ相性反転）で 1 勝する",
        .rewardNoteUtf8 = "¥3,000 / 12 BP",
    },
    {
        .questId = 18,
        .category = CUSTOM_QUEST_CAT_FACILITY,
        .prereqQuestId = 17,
        .ruleKind = CUSTOM_QUEST_RULE_CUP_RANK_CLEAR,
        .ruleParam = 5,
        .targetValue = 1,
        .rewardBp = 30,
        .rewardMoneyHundred = 80,
        .rewardUnlockBit = 0,
        .nameUtf8 = "リバース制覇",
        .conditionUtf8 = "リバースコロシアムを 7 連勝して制覇する",
        .rewardNoteUtf8 = "¥8,000 / 30 BP",
    },
    {
        .questId = 19,
        .category = CUSTOM_QUEST_CAT_FACILITY,
        .prereqQuestId = 18,
        .ruleKind = CUSTOM_QUEST_RULE_CUP_RANK_CLEAR,
        .ruleParam = 5,
        .targetValue = 2,
        .rewardBp = 45,
        .rewardMoneyHundred = 120,
        .rewardUnlockBit = 0,
        .nameUtf8 = "リバース・マスター",
        .conditionUtf8 = "リバースコロシアムのマスターランクを 7 連勝して制覇する",
        .rewardNoteUtf8 = "¥12,000 / 45 BP",
    },
    {
        .questId = 20,
        .category = CUSTOM_QUEST_CAT_FACILITY,
        .prereqQuestId = 6,
        .ruleKind = CUSTOM_QUEST_RULE_CUP_RANK_CLEAR,
        .ruleParam = 6, /* Survival (Phase C) */
        .targetValue = 1,
        .rewardBp = 35,
        .rewardMoneyHundred = 90,
        .rewardUnlockBit = 0,
        .nameUtf8 = "限界サバイバル",
        .conditionUtf8 = "サバイバルコロシアム（HP・PP 引き継ぎ）を 7 連勝して制覇する",
        .rewardNoteUtf8 = "¥9,000 / 35 BP",
    },
    {
        .questId = 21,
        .category = CUSTOM_QUEST_CAT_FACILITY,
        .prereqQuestId = 20,
        .ruleKind = CUSTOM_QUEST_RULE_COUNTER_AT_LEAST,
        .ruleParam = CUSTOM_QUEST_CTR_SURVIVAL_NO_SUPPLY_CLEARS,
        .targetValue = 1,
        .rewardBp = 55,
        .rewardMoneyHundred = 150,
        .rewardUnlockBit = CUSTOM_QUEST_UNLOCK_TITLE_NO_SUPPLY,
        .nameUtf8 = "無補給生還",
        .conditionUtf8 = "サバイバルコロシアムで補給を 1 度も使わずに 7 連勝して制覇する",
        .rewardNoteUtf8 = "¥15,000 / 55 BP / 称号",
    },
    {
        .questId = 22,
        .category = CUSTOM_QUEST_CAT_FACILITY,
        .prereqQuestId = 6,
        .ruleKind = CUSTOM_QUEST_RULE_COUNTER_AT_LEAST,
        .ruleParam = CUSTOM_QUEST_CTR_NEON_TRADES,
        .targetValue = 1,
        .rewardBp = 12,
        .rewardMoneyHundred = 30,
        .rewardUnlockBit = 0,
        .nameUtf8 = "ネオン・トレード初成立",
        .conditionUtf8 = "ネオンコロシアムで勝利後の 1 体トレードを 1 回実行する",
        .rewardNoteUtf8 = "¥3,000 / 12 BP",
    },
    {
        .questId = 23,
        .category = CUSTOM_QUEST_CAT_FACILITY,
        .prereqQuestId = 22,
        .ruleKind = CUSTOM_QUEST_RULE_CUP_RANK_CLEAR,
        .ruleParam = 7, /* Neon (Phase C) */
        .targetValue = 1,
        .rewardBp = 35,
        .rewardMoneyHundred = 90,
        .rewardUnlockBit = 0,
        .nameUtf8 = "ネオン制覇",
        .conditionUtf8 = "ネオンコロシアムを 7 連勝して制覇する",
        .rewardNoteUtf8 = "¥9,000 / 35 BP",
    },
    {
        .questId = 24,
        .category = CUSTOM_QUEST_CAT_FACILITY,
        .prereqQuestId = 11,
        .ruleKind = CUSTOM_QUEST_RULE_CUP_MASK_CLEAR,
        .ruleParam = 0xFFu, /* cups[0..7] */
        .targetValue = 1,
        .rewardBp = 80,
        .rewardMoneyHundred = 250,
        .rewardUnlockBit = CUSTOM_QUEST_UNLOCK_SPECIAL_ALL_8,
        .nameUtf8 = "全 8 施設制覇",
        .conditionUtf8 = "全 8 コロシアム（基本 5 施設＋リバース・サバイバル・ネオン）をすべて制覇する",
        .rewardNoteUtf8 = "¥25,000 / 80 BP / 特別枠",
    },
    {
        .questId = 25,
        .category = CUSTOM_QUEST_CAT_FACILITY,
        .prereqQuestId = 24,
        .ruleKind = CUSTOM_QUEST_RULE_CUP_MASK_CLEAR,
        .ruleParam = 0xFFu,
        .targetValue = 2,
        .rewardBp = 150,
        .rewardMoneyHundred = 400,
        .rewardUnlockBit = CUSTOM_QUEST_UNLOCK_TITLE_ALL_MASTER,
        .nameUtf8 = "全 8 施設マスター",
        .conditionUtf8 = "全 8 コロシアムのマスターランクをすべて制覇する",
        .rewardNoteUtf8 = "¥40,000 / 150 BP / 称号",
    },
    {
        .questId = 26,
        .category = CUSTOM_QUEST_CAT_FACILITY,
        .prereqQuestId = 6,
        .ruleKind = CUSTOM_QUEST_RULE_COUNTER_AT_LEAST,
        .ruleParam = CUSTOM_QUEST_CTR_CAULDRON_WINS,
        .targetValue = 1,
        .rewardBp = 15,
        .rewardMoneyHundred = 40,
        .rewardUnlockBit = 0,
        .nameUtf8 = "悪魔の釜に挑む",
        .conditionUtf8 = "セットアップで「悪魔の釜 Lv.1 以上」を選び、コロシアム戦で 1 勝する",
        .rewardNoteUtf8 = "¥4,000 / 15 BP",
    },
    {
        .questId = 27,
        .category = CUSTOM_QUEST_CAT_FACILITY,
        .prereqQuestId = 26,
        .ruleKind = CUSTOM_QUEST_RULE_COUNTER_AT_LEAST,
        .ruleParam = CUSTOM_QUEST_CTR_CAULDRON_LV3_CLEARS,
        .targetValue = 1,
        .rewardBp = 60,
        .rewardMoneyHundred = 180,
        .rewardUnlockBit = 0,
        .nameUtf8 = "釜の炎を越えて",
        .conditionUtf8 = "「悪魔の釜 Lv.3 以上」でいずれかのコロシアムを 7 連勝して制覇する",
        .rewardNoteUtf8 = "¥18,000 / 60 BP",
    },

    /* ---- Category C: Training, Scout, Teams & Items (Q29..Q38) ---- */
    {
        .questId = 28,
        .category = CUSTOM_QUEST_CAT_TRAINING,
        .prereqQuestId = CUSTOM_QUEST_ID_NONE,
        .ruleKind = CUSTOM_QUEST_RULE_COUNTER_AT_LEAST,
        .ruleParam = CUSTOM_QUEST_CTR_SCOUT_COUNT,
        .targetValue = 1,
        .rewardBp = 10,
        .rewardMoneyHundred = 20,
        .rewardUnlockBit = 0,
        .nameUtf8 = "新たな仲間",
        .conditionUtf8 = "スカウト画面（ガチャまたは指名）でポケモンを 1 体仲間にする",
        .rewardNoteUtf8 = "¥2,000 / 10 BP",
    },
    {
        .questId = 29,
        .category = CUSTOM_QUEST_CAT_TRAINING,
        .prereqQuestId = 28,
        .ruleKind = CUSTOM_QUEST_RULE_COUNTER_AT_LEAST,
        .ruleParam = CUSTOM_QUEST_CTR_SCOUT_COUNT,
        .targetValue = 5,
        .rewardBp = 20,
        .rewardMoneyHundred = 50,
        .rewardUnlockBit = 0,
        .nameUtf8 = "スカウト常連",
        .conditionUtf8 = "スカウトでポケモンを累計 5 体仲間にする",
        .rewardNoteUtf8 = "¥5,000 / 20 BP",
    },
    {
        .questId = 30,
        .category = CUSTOM_QUEST_CAT_TRAINING,
        .prereqQuestId = CUSTOM_QUEST_ID_NONE,
        .ruleKind = CUSTOM_QUEST_RULE_COUNTER_AT_LEAST,
        .ruleParam = CUSTOM_QUEST_CTR_STATE_COMMITS,
        .targetValue = 1,
        .rewardBp = 10,
        .rewardMoneyHundred = 15,
        .rewardUnlockBit = 0,
        .nameUtf8 = "能力チューニング",
        .conditionUtf8 = "ステータス編集（HPT3）で能力・性格・特性・テラスを変更して保存する",
        .rewardNoteUtf8 = "¥1,500 / 10 BP",
    },
    {
        .questId = 31,
        .category = CUSTOM_QUEST_CAT_TRAINING,
        .prereqQuestId = CUSTOM_QUEST_ID_NONE,
        .ruleKind = CUSTOM_QUEST_RULE_COUNTER_AT_LEAST,
        .ruleParam = CUSTOM_QUEST_CTR_MOVE_COMMITS,
        .targetValue = 1,
        .rewardBp = 10,
        .rewardMoneyHundred = 15,
        .rewardUnlockBit = 0,
        .nameUtf8 = "技構成の最適化",
        .conditionUtf8 = "技編集（HPT4）で技の変更または PP マックスを確定して保存する",
        .rewardNoteUtf8 = "¥1,500 / 10 BP",
    },
    {
        .questId = 32,
        .category = CUSTOM_QUEST_CAT_TRAINING,
        .prereqQuestId = CUSTOM_QUEST_ID_NONE,
        .ruleKind = CUSTOM_QUEST_RULE_PACK_COUNT,
        .ruleParam = 0,
        .targetValue = 1,
        .rewardBp = 15,
        .rewardMoneyHundred = 25,
        .rewardUnlockBit = 0,
        .nameUtf8 = "道具パック初解放",
        .conditionUtf8 = "BP 交換で対戦道具パックを 1 つ解放する",
        .rewardNoteUtf8 = "¥2,500 / 15 BP",
    },
    {
        .questId = 33,
        .category = CUSTOM_QUEST_CAT_TRAINING,
        .prereqQuestId = 32,
        .ruleKind = CUSTOM_QUEST_RULE_PACK_COUNT,
        .ruleParam = 0,
        .targetValue = 5,
        .rewardBp = 40,
        .rewardMoneyHundred = 100,
        .rewardUnlockBit = 0,
        .nameUtf8 = "道具コレクター",
        .conditionUtf8 = "BP 交換の対戦道具パック全 5 種をすべて解放する",
        .rewardNoteUtf8 = "¥10,000 / 40 BP",
    },
    {
        .questId = 34,
        .category = CUSTOM_QUEST_CAT_TRAINING,
        .prereqQuestId = CUSTOM_QUEST_ID_NONE,
        .ruleKind = CUSTOM_QUEST_RULE_FULL_TEAM_COUNT,
        .ruleParam = 0,
        .targetValue = 1,
        .rewardBp = 10,
        .rewardMoneyHundred = 25,
        .rewardUnlockBit = 0,
        .nameUtf8 = "マイバトルチーム",
        .conditionUtf8 = "バトルチーム編集（HPT2）で 6 体登録したチームを 1 組作成する",
        .rewardNoteUtf8 = "¥2,500 / 10 BP",
    },
    {
        .questId = 35,
        .category = CUSTOM_QUEST_CAT_TRAINING,
        .prereqQuestId = 34,
        .ruleKind = CUSTOM_QUEST_RULE_FULL_TEAM_COUNT,
        .ruleParam = 0,
        .targetValue = 3,
        .rewardBp = 25,
        .rewardMoneyHundred = 60,
        .rewardUnlockBit = 0,
        .nameUtf8 = "戦術ローテーション",
        .conditionUtf8 = "バトルチーム編集（HPT2）で 6 体登録したチームを 3 組以上作成する",
        .rewardNoteUtf8 = "¥6,000 / 25 BP",
    },
    {
        .questId = 36,
        .category = CUSTOM_QUEST_CAT_TRAINING,
        .prereqQuestId = CUSTOM_QUEST_ID_NONE,
        .ruleKind = CUSTOM_QUEST_RULE_COUNTER_AT_LEAST,
        .ruleParam = CUSTOM_QUEST_CTR_SPARRING_COUNT,
        .targetValue = 1,
        .rewardBp = 8,
        .rewardMoneyHundred = 15,
        .rewardUnlockBit = 0,
        .nameUtf8 = "スパーリング試運転",
        .conditionUtf8 = "ボックス整理（HPTD）で [START] から 1 戦スパーリングを 1 回プレイする",
        .rewardNoteUtf8 = "¥1,500 / 8 BP",
    },
    {
        .questId = 37,
        .category = CUSTOM_QUEST_CAT_TRAINING,
        .prereqQuestId = 28,
        .ruleKind = CUSTOM_QUEST_RULE_TOTAL_OWNED_MONS,
        .ruleParam = 0,
        .targetValue = 20,
        .rewardBp = 25,
        .rewardMoneyHundred = 60,
        .rewardUnlockBit = 0,
        .nameUtf8 = "大所帯ボックス",
        .conditionUtf8 = "ボックスと手持ちを合わせてポケモンを 20 体以上所持する",
        .rewardNoteUtf8 = "¥6,000 / 25 BP",
    },

    /* ---- Category D: Gimmick, Tactics & Restriction Challenges (Q39..Q46) ---- */
    {
        .questId = 38,
        .category = CUSTOM_QUEST_CAT_CHALLENGE,
        .prereqQuestId = 10,
        .ruleKind = CUSTOM_QUEST_RULE_COUNTER_AT_LEAST,
        .ruleParam = CUSTOM_QUEST_CTR_MEGA_WINS,
        .targetValue = 5,
        .rewardBp = 25,
        .rewardMoneyHundred = 60,
        .rewardUnlockBit = 0,
        .nameUtf8 = "メガシンカの使い手",
        .conditionUtf8 = "メガシンカを発動したバトルに累計 5 回勝利する",
        .rewardNoteUtf8 = "¥6,000 / 25 BP",
    },
    {
        .questId = 39,
        .category = CUSTOM_QUEST_CAT_CHALLENGE,
        .prereqQuestId = 10,
        .ruleKind = CUSTOM_QUEST_RULE_COUNTER_AT_LEAST,
        .ruleParam = CUSTOM_QUEST_CTR_DMAX_WINS,
        .targetValue = 5,
        .rewardBp = 25,
        .rewardMoneyHundred = 60,
        .rewardUnlockBit = 0,
        .nameUtf8 = "ダイマックス圧勝",
        .conditionUtf8 = "ダイマックスを発動したバトルに累計 5 回勝利する",
        .rewardNoteUtf8 = "¥6,000 / 25 BP",
    },
    {
        .questId = 40,
        .category = CUSTOM_QUEST_CAT_CHALLENGE,
        .prereqQuestId = 10,
        .ruleKind = CUSTOM_QUEST_RULE_COUNTER_AT_LEAST,
        .ruleParam = CUSTOM_QUEST_CTR_ZMOVE_WINS,
        .targetValue = 5,
        .rewardBp = 25,
        .rewardMoneyHundred = 60,
        .rewardUnlockBit = 0,
        .nameUtf8 = "Z ワザフィニッシュ",
        .conditionUtf8 = "Z ワザを発動したバトルに累計 5 回勝利する",
        .rewardNoteUtf8 = "¥6,000 / 25 BP",
    },
    {
        .questId = 41,
        .category = CUSTOM_QUEST_CAT_CHALLENGE,
        .prereqQuestId = CUSTOM_QUEST_ID_NONE,
        .ruleKind = CUSTOM_QUEST_RULE_COUNTER_AT_LEAST,
        .ruleParam = CUSTOM_QUEST_CTR_OHKO_KOS,
        .targetValue = 10,
        .rewardBp = 20,
        .rewardMoneyHundred = 50,
        .rewardUnlockBit = 0,
        .nameUtf8 = "一撃必殺の火力",
        .conditionUtf8 = "満タン HP の相手ポケモンを 1 回の技で累計 10 体倒す",
        .rewardNoteUtf8 = "¥5,000 / 20 BP",
    },
    {
        .questId = 42,
        .category = CUSTOM_QUEST_CAT_CHALLENGE,
        .prereqQuestId = 6,
        .ruleKind = CUSTOM_QUEST_RULE_CHALLENGE_BIT,
        .ruleParam = 1, /* CUSTOM_QUEST_CHAL_BOTH_FORMATS_CUP */
        .targetValue = 1,
        .rewardBp = 30,
        .rewardMoneyHundred = 80,
        .rewardUnlockBit = 0,
        .nameUtf8 = "シングル＆ダブル両刀",
        .conditionUtf8 = "同じコロシアム施設でシングル（6→3）とダブル（6→4）の両方を制覇する",
        .rewardNoteUtf8 = "¥8,000 / 30 BP",
    },
    {
        .questId = 43,
        .category = CUSTOM_QUEST_CAT_CHALLENGE,
        .prereqQuestId = 6,
        .ruleKind = CUSTOM_QUEST_RULE_CHALLENGE_BIT,
        .ruleParam = 0, /* CUSTOM_QUEST_CHAL_KANTO6_GATE_CLEAR */
        .targetValue = 1,
        .rewardBp = 40,
        .rewardMoneyHundred = 100,
        .rewardUnlockBit = CUSTOM_QUEST_UNLOCK_TITLE_KANTO6,
        .nameUtf8 = "カントーの絆",
        .conditionUtf8 = "初期カントー 6 種のみでゲートコロシアムを 7 連勝して制覇する",
        .rewardNoteUtf8 = "¥10,000 / 40 BP / 称号",
    },
    {
        .questId = 44,
        .category = CUSTOM_QUEST_CAT_CHALLENGE,
        .prereqQuestId = 6,
        .ruleKind = CUSTOM_QUEST_RULE_MONO_TYPE_ANY,
        .ruleParam = 0,
        .targetValue = 1,
        .rewardBp = 50,
        .rewardMoneyHundred = 120,
        .rewardUnlockBit = 0,
        .nameUtf8 = "タイプ統一の証明",
        .conditionUtf8 = "全員が共通のタイプを持つ 6 体パーティでいずれかのコロシアムを 7 連勝制覇する",
        .rewardNoteUtf8 = "¥12,000 / 50 BP",
    },
    {
        .questId = 45,
        .category = CUSTOM_QUEST_CAT_CHALLENGE,
        .prereqQuestId = 27,
        .ruleKind = CUSTOM_QUEST_RULE_COUNTER_AT_LEAST,
        .ruleParam = CUSTOM_QUEST_CTR_CAULDRON_LV4_CLEARS,
        .targetValue = 1,
        .rewardBp = 120,
        .rewardMoneyHundred = 300,
        .rewardUnlockBit = CUSTOM_QUEST_UNLOCK_SPECIAL_CAULDRON4,
        .nameUtf8 = "悪魔の釜 Lv.4 制覇",
        .conditionUtf8 = "「悪魔の釜 Lv.4」でいずれかのコロシアムを 7 連勝して制覇する",
        .rewardNoteUtf8 = "¥30,000 / 120 BP / 特別枠",
    },

    /* ---- Category E: Completion-rate Milestones (Q47..Q50) ---- */
    {
        .questId = 46,
        .category = CUSTOM_QUEST_CAT_MILESTONE,
        .prereqQuestId = CUSTOM_QUEST_ID_NONE,
        .ruleKind = CUSTOM_QUEST_RULE_COMPLETED_COUNT,
        .ruleParam = 0,
        .targetValue = 13,
        .rewardBp = 30,
        .rewardMoneyHundred = 80,
        .rewardUnlockBit = 0,
        .nameUtf8 = "クエスト達成度 25%",
        .conditionUtf8 = "全クエストのうち 13 件以上を達成する",
        .rewardNoteUtf8 = "¥8,000 / 30 BP",
    },
    {
        .questId = 47,
        .category = CUSTOM_QUEST_CAT_MILESTONE,
        .prereqQuestId = 46,
        .ruleKind = CUSTOM_QUEST_RULE_COMPLETED_COUNT,
        .ruleParam = 0,
        .targetValue = 25,
        .rewardBp = 60,
        .rewardMoneyHundred = 150,
        .rewardUnlockBit = CUSTOM_QUEST_UNLOCK_SPECIAL_RENTAL_50,
        .nameUtf8 = "クエスト達成度 50%",
        .conditionUtf8 = "全クエストのうち 25 件以上を達成する",
        .rewardNoteUtf8 = "¥15,000 / 60 BP / 特別レンタル",
    },
    {
        .questId = 48,
        .category = CUSTOM_QUEST_CAT_MILESTONE,
        .prereqQuestId = 47,
        .ruleKind = CUSTOM_QUEST_RULE_COMPLETED_COUNT,
        .ruleParam = 0,
        .targetValue = 38,
        .rewardBp = 100,
        .rewardMoneyHundred = 250,
        .rewardUnlockBit = CUSTOM_QUEST_UNLOCK_SPECIAL_SCOUT_75,
        .nameUtf8 = "クエスト達成度 75%",
        .conditionUtf8 = "全クエストのうち 38 件以上を達成する",
        .rewardNoteUtf8 = "¥25,000 / 100 BP / 特別スカウト枠",
    },
    {
        .questId = 49,
        .category = CUSTOM_QUEST_CAT_MILESTONE,
        .prereqQuestId = 48,
        .ruleKind = CUSTOM_QUEST_RULE_COMPLETED_COUNT,
        .ruleParam = 0,
        .targetValue = 49,
        .rewardBp = 250,
        .rewardMoneyHundred = 500,
        .rewardUnlockBit = CUSTOM_QUEST_UNLOCK_TITLE_GRAND_100,
        .nameUtf8 = "グランドコンプリート",
        .conditionUtf8 = "Q50 を除く全 49 クエストをすべて達成する",
        .rewardNoteUtf8 = "¥50,000 / 250 BP / 最終称号",
    },
};

static struct CustomQuestSaveData *GetQuestSaveMutable(void)
{
    if (!CustomSave_IsValid())
        CustomSave_InitDefaults();
    return &gSaveBlock3Ptr->custom.quest;
}

static const struct CustomQuestSaveData *GetQuestSaveConst(void)
{
    if (!CustomSave_IsValid())
        return NULL;
    return &gSaveBlock3Ptr->custom.quest;
}

static bool32 GetQuestBit(const u8 *bitset, u8 questId)
{
    if (bitset == NULL || questId >= CUSTOM_QUEST_MAX_COUNT)
        return FALSE;
    return (bitset[questId >> 3] & (u8)(1u << (questId & 7u))) != 0;
}

static void SetQuestBit(u8 *bitset, u8 questId)
{
    if (bitset == NULL || questId >= CUSTOM_QUEST_MAX_COUNT)
        return;
    bitset[questId >> 3] |= (u8)(1u << (questId & 7u));
}

static u16 GetCupMaxClearRank(u16 cupIndex)
{
    const struct CustomColosseumSaveData *col;
    u16 s;
    u16 d;

    if (!CustomSave_IsValid() || cupIndex >= CUSTOM_COLOSSEUM_SAVE_SLOTS)
        return 0;
    col = &gSaveBlock3Ptr->custom.colosseum;
    s = col->cups[cupIndex].singlesClearRank;
    d = col->cups[cupIndex].doublesClearRank;
    return (s >= d) ? s : d;
}

static u16 GetCupMaxBestWins(u16 cupIndex)
{
    const struct CustomColosseumSaveData *col;
    u16 s;
    u16 d;

    if (!CustomSave_IsValid() || cupIndex >= CUSTOM_COLOSSEUM_SAVE_SLOTS)
        return 0;
    col = &gSaveBlock3Ptr->custom.colosseum;
    s = col->cups[cupIndex].singlesBestWins;
    d = col->cups[cupIndex].doublesBestWins;
    return (s >= d) ? s : d;
}

static u16 ComputeMaxStreak(void)
{
    const struct CustomColosseumSaveData *col;
    u16 best;
    u32 i;

    if (!CustomSave_IsValid())
        return 0;
    col = &gSaveBlock3Ptr->custom.colosseum;
    best = col->currentStreak;
    for (i = 0; i < CUSTOM_COLOSSEUM_SAVE_SLOTS; i++)
    {
        u16 cupBest = GetCupMaxBestWins((u16)i);
        if (cupBest > best)
            best = cupBest;
    }
    return best;
}

static u16 CountUnlockedItemPacks(void)
{
    static const u32 sPackBits[5] = {
        CUSTOM_COLOSSEUM_UNLOCK_PACK_CHOICE,
        CUSTOM_COLOSSEUM_UNLOCK_PACK_DEFENSE,
        CUSTOM_COLOSSEUM_UNLOCK_PACK_BERRIES,
        CUSTOM_COLOSSEUM_UNLOCK_PACK_FIELD,
        CUSTOM_COLOSSEUM_UNLOCK_PACK_GIMMICK,
    };
    u32 flags;
    u16 count = 0;
    u32 i;

    if (!CustomSave_IsValid())
        return 0;
    flags = gSaveBlock3Ptr->custom.colosseum.unlockFlags & QUEST_PACK_ALL_MASK;
    for (i = 0; i < ARRAY_COUNT(sPackBits); i++)
    {
        if ((flags & sPackBits[i]) != 0)
            count++;
    }
    return count;
}

static u16 CountFullBattleTeams(void)
{
    u16 count = 0;
    u32 t;

    if (!CustomSave_IsValid())
        return 0;
    for (t = 0; t < CUSTOM_BATTLE_TEAM_COUNT; t++)
    {
        if (CustomBattleTeams_GetRegisteredCount((u8)t) >= CUSTOM_BATTLE_TEAM_MEMBER_COUNT)
            count++;
    }
    return count;
}

static u16 CountTotalOwnedNonEggMons(void)
{
    u16 count = 0;
    u32 i;
    u32 box;
    u32 pos;

    for (i = 0; i < PARTY_SIZE; i++)
    {
        u16 species = GetMonData(&gParties[B_TRAINER_PLAYER][i], MON_DATA_SPECIES);
        if (species != SPECIES_NONE && species < NUM_SPECIES
         && !GetMonData(&gParties[B_TRAINER_PLAYER][i], MON_DATA_IS_EGG))
            count++;
    }

    if (gPokemonStoragePtr != NULL)
    {
        for (box = 0; box < TOTAL_BOXES_COUNT; box++)
        {
            for (pos = 0; pos < IN_BOX_COUNT; pos++)
            {
                struct BoxPokemon *bm = &gPokemonStoragePtr->boxes[box][pos];
                u16 species = GetBoxMonData(bm, MON_DATA_SPECIES);
                if (species != SPECIES_NONE && species < NUM_SPECIES
                 && !GetBoxMonData(bm, MON_DATA_IS_EGG))
                    count++;
            }
        }
    }

    return count;
}

static bool32 HasAnyCupBothFormatsCleared(void)
{
    const struct CustomColosseumSaveData *col;
    u32 i;

    if (!CustomSave_IsValid())
        return FALSE;
    col = &gSaveBlock3Ptr->custom.colosseum;
    for (i = 0; i < CUSTOM_COLOSSEUM_SAVE_SLOTS; i++)
    {
        if (col->cups[i].singlesClearRank >= 1u && col->cups[i].doublesClearRank >= 1u)
            return TRUE;
    }
    return FALSE;
}

static u16 CountCompletedExcluding(u8 excludeQuestId)
{
    const struct CustomQuestSaveData *q = GetQuestSaveConst();
    u16 count = 0;
    u32 i;

    if (q == NULL)
        return 0;

    for (i = 0; i < CUSTOM_QUEST_ACTIVE_COUNT; i++)
    {
        u8 id = sQuestDefs[i].questId;
        if (id != excludeQuestId && GetQuestBit(q->completedBits, id))
            count++;
    }
    return count;
}

/*
 * Computes live (currentValue, targetValue) and satisfaction boolean for one
 * quest definition against persistent SaveBlock3 and party/PC state.
 */
static bool32 EvaluateQuestRule(const struct CustomQuestDef *def, u16 *outCurrent, u16 *outTarget)
{
    const struct CustomQuestSaveData *q = GetQuestSaveConst();
    u16 cur = 0;
    u16 tgt = def->targetValue;
    bool32 satisfied = FALSE;

    switch (def->ruleKind)
    {
    case CUSTOM_QUEST_RULE_ONBOARDING_DONE:
        tgt = 1;
        if (CustomSave_IsValid()
         && (CustomSave_GetFlag(CUSTOM_SAVE_FLAG_ONBOARDING_DONE)
          || gSaveBlock3Ptr->custom.colosseum.totalWins > 0
          || gSaveBlock3Ptr->custom.colosseum.totalLosses > 0))
            cur = 1;
        satisfied = (cur >= 1);
        break;

    case CUSTOM_QUEST_RULE_TOTAL_WINS:
        if (CustomSave_IsValid())
            cur = gSaveBlock3Ptr->custom.colosseum.totalWins;
        satisfied = (cur >= tgt);
        break;

    case CUSTOM_QUEST_RULE_MAX_STREAK:
        cur = ComputeMaxStreak();
        satisfied = (cur >= tgt);
        break;

    case CUSTOM_QUEST_RULE_CUP_BEST_WINS:
        cur = GetCupMaxBestWins(def->ruleParam);
        satisfied = (cur >= tgt);
        break;

    case CUSTOM_QUEST_RULE_CUP_RANK_CLEAR:
        if (def->targetValue <= 1u)
        {
            // Standard clear displays 0..6 best wins until cleared (7/7).
            tgt = CUSTOM_COLOSSEUM_BATTLES_PER_CUP;
            if (GetCupMaxClearRank(def->ruleParam) >= 1u)
            {
                cur = CUSTOM_COLOSSEUM_BATTLES_PER_CUP;
                satisfied = TRUE;
            }
            else
            {
                u16 wins = GetCupMaxBestWins(def->ruleParam);
                cur = (wins >= CUSTOM_COLOSSEUM_BATTLES_PER_CUP)
                    ? (CUSTOM_COLOSSEUM_BATTLES_PER_CUP - 1u)
                    : wins;
                satisfied = FALSE;
            }
        }
        else
        {
            tgt = 1;
            satisfied = (GetCupMaxClearRank(def->ruleParam) >= def->targetValue);
            cur = satisfied ? 1 : 0;
        }
        break;

    case CUSTOM_QUEST_RULE_CUP_MASK_CLEAR:
        {
            u32 cup;
            u16 totalNeeded = 0;
            u16 cleared = 0;
            for (cup = 0; cup < CUSTOM_COLOSSEUM_SAVE_SLOTS; cup++)
            {
                if ((def->ruleParam & (1u << cup)) != 0)
                {
                    totalNeeded++;
                    if (GetCupMaxClearRank((u16)cup) >= def->targetValue)
                        cleared++;
                }
            }
            cur = cleared;
            tgt = totalNeeded;
            satisfied = (totalNeeded > 0 && cleared >= totalNeeded);
        }
        break;

    case CUSTOM_QUEST_RULE_COUNTER_AT_LEAST:
        if (q != NULL && def->ruleParam < CUSTOM_QUEST_COUNTER_COUNT)
            cur = q->counters[def->ruleParam];
        satisfied = (cur >= tgt);
        break;

    case CUSTOM_QUEST_RULE_PACK_COUNT:
        cur = CountUnlockedItemPacks();
        satisfied = (cur >= tgt);
        break;

    case CUSTOM_QUEST_RULE_FULL_TEAM_COUNT:
        cur = CountFullBattleTeams();
        satisfied = (cur >= tgt);
        break;

    case CUSTOM_QUEST_RULE_TOTAL_OWNED_MONS:
        cur = CountTotalOwnedNonEggMons();
        satisfied = (cur >= tgt);
        break;

    case CUSTOM_QUEST_RULE_CHALLENGE_BIT:
        tgt = 1;
        if (q != NULL && def->ruleParam < 32u && (q->challengeFlags & (1u << def->ruleParam)) != 0)
            cur = 1;
        // Also derive BOTH_FORMATS_CUP automatically from cup records for backfill safety.
        if (cur == 0 && (1u << def->ruleParam) == CUSTOM_QUEST_CHAL_BOTH_FORMATS_CUP
         && HasAnyCupBothFormatsCleared())
            cur = 1;
        satisfied = (cur >= 1);
        break;

    case CUSTOM_QUEST_RULE_MONO_TYPE_ANY:
        tgt = 1;
        cur = (q != NULL && q->monoTypeClearMask != 0) ? 1 : 0;
        satisfied = (cur >= 1);
        break;

    case CUSTOM_QUEST_RULE_COMPLETED_COUNT:
        cur = CountCompletedExcluding(def->questId);
        satisfied = (cur >= tgt);
        break;

    default:
        break;
    }

    if (outCurrent != NULL)
        *outCurrent = (cur > tgt) ? tgt : cur;
    if (outTarget != NULL)
        *outTarget = tgt;

    return satisfied;
}

static void EnqueueToastBatch(const struct CustomQuestToastBatch *batch)
{
    if (batch == NULL || batch->count == 0)
        return;

    // Overwrite oldest queued batch on rare overflow so the latest unlocks remain visible.
    if (sToastCount >= CUSTOM_QUEST_TOAST_QUEUE_CAPACITY)
    {
        sToastHead = (u8)((sToastHead + 1u) % CUSTOM_QUEST_TOAST_QUEUE_CAPACITY);
        sToastCount--;
    }

    sToastQueue[sToastTail] = *batch;
    sToastTail = (u8)((sToastTail + 1u) % CUSTOM_QUEST_TOAST_QUEUE_CAPACITY);
    sToastCount++;
}

/* =========================================================================
 * Public API
 * ========================================================================= */

u16 CustomQuest_GetCount(void)
{
    return CUSTOM_QUEST_ACTIVE_COUNT;
}

const struct CustomQuestDef *CustomQuest_GetDefByIndex(u16 index)
{
    if (index >= CUSTOM_QUEST_ACTIVE_COUNT)
        return NULL;
    return &sQuestDefs[index];
}

const struct CustomQuestDef *CustomQuest_GetDefById(u8 questId)
{
    u32 i;

    for (i = 0; i < CUSTOM_QUEST_ACTIVE_COUNT; i++)
    {
        if (sQuestDefs[i].questId == questId)
            return &sQuestDefs[i];
    }
    return NULL;
}

bool32 CustomQuest_IsCompleted(u8 questId)
{
    const struct CustomQuestSaveData *q = GetQuestSaveConst();
    return GetQuestBit((q != NULL) ? q->completedBits : NULL, questId);
}

bool32 CustomQuest_IsClaimed(u8 questId)
{
    const struct CustomQuestSaveData *q = GetQuestSaveConst();
    return GetQuestBit((q != NULL) ? q->claimedBits : NULL, questId);
}

enum CustomQuestState CustomQuest_GetState(u8 questId)
{
    const struct CustomQuestDef *def = CustomQuest_GetDefById(questId);

    if (def == NULL)
        return CUSTOM_QUEST_STATE_LOCKED;

    if (CustomQuest_IsCompleted(questId))
    {
        return CustomQuest_IsClaimed(questId)
            ? CUSTOM_QUEST_STATE_COMPLETED
            : CUSTOM_QUEST_STATE_CLAIMABLE;
    }

    if (def->prereqQuestId != CUSTOM_QUEST_ID_NONE
     && !CustomQuest_IsCompleted(def->prereqQuestId))
        return CUSTOM_QUEST_STATE_LOCKED;

    return CUSTOM_QUEST_STATE_ACTIVE;
}

bool32 CustomQuest_GetProgress(u8 questId, struct CustomQuestProgress *outProgress)
{
    const struct CustomQuestDef *def = CustomQuest_GetDefById(questId);
    enum CustomQuestState state;
    u16 cur = 0;
    u16 tgt = 1;

    if (def == NULL || outProgress == NULL)
        return FALSE;

    state = CustomQuest_GetState(questId);
    EvaluateQuestRule(def, &cur, &tgt);

    if (state == CUSTOM_QUEST_STATE_CLAIMABLE || state == CUSTOM_QUEST_STATE_COMPLETED)
        cur = tgt;

    outProgress->state = (u8)state;
    outProgress->currentValue = cur;
    outProgress->targetValue = tgt;
    if (tgt == 0)
        outProgress->percent = 100u;
    else
        outProgress->percent = (u8)(((u32)cur * 100u) / (u32)tgt);

    return TRUE;
}

u16 CustomQuest_CountCompleted(void)
{
    const struct CustomQuestSaveData *q = GetQuestSaveConst();
    u16 count = 0;
    u32 i;

    if (q == NULL)
        return 0;

    for (i = 0; i < CUSTOM_QUEST_ACTIVE_COUNT; i++)
    {
        if (GetQuestBit(q->completedBits, sQuestDefs[i].questId))
            count++;
    }
    return count;
}

u16 CustomQuest_CountClaimable(void)
{
    const struct CustomQuestSaveData *q = GetQuestSaveConst();
    u16 count = 0;
    u32 i;

    if (q == NULL)
        return 0;

    for (i = 0; i < CUSTOM_QUEST_ACTIVE_COUNT; i++)
    {
        u8 id = sQuestDefs[i].questId;
        if (GetQuestBit(q->completedBits, id) && !GetQuestBit(q->claimedBits, id))
            count++;
    }
    return count;
}

u8 CustomQuest_GetCompletionPercent(void)
{
    u16 completed = CustomQuest_CountCompleted();
    return (u8)(((u32)completed * 100u) / CUSTOM_QUEST_ACTIVE_COUNT);
}

u8 CustomQuest_GetPinnedQuestId(void)
{
    const struct CustomQuestSaveData *q = GetQuestSaveConst();

    if (q == NULL || q->pinnedQuestId >= CUSTOM_QUEST_MAX_COUNT)
        return CUSTOM_QUEST_ID_NONE;
    if (CustomQuest_GetDefById(q->pinnedQuestId) == NULL)
        return CUSTOM_QUEST_ID_NONE;
    return q->pinnedQuestId;
}

bool32 CustomQuest_SetPinnedQuestId(u8 questId)
{
    struct CustomQuestSaveData *q = GetQuestSaveMutable();

    if (questId == CUSTOM_QUEST_ID_NONE)
    {
        q->pinnedQuestId = CUSTOM_QUEST_ID_NONE;
        return TRUE;
    }

    if (CustomQuest_GetDefById(questId) == NULL)
        return FALSE;

    q->pinnedQuestId = questId;
    return TRUE;
}

u8 CustomQuest_GetRecommendedQuestId(void)
{
    u8 pinned = CustomQuest_GetPinnedQuestId();
    u32 i;

    // Keep user-pinned quest visible on Home strip until claimed.
    if (pinned != CUSTOM_QUEST_ID_NONE && CustomQuest_GetState(pinned) != CUSTOM_QUEST_STATE_COMPLETED)
        return pinned;

    // Prefer first claimable quest to nudge the player toward collecting rewards.
    for (i = 0; i < CUSTOM_QUEST_ACTIVE_COUNT; i++)
    {
        if (CustomQuest_GetState(sQuestDefs[i].questId) == CUSTOM_QUEST_STATE_CLAIMABLE)
            return sQuestDefs[i].questId;
    }

    // Otherwise recommend the first active (unlocked, uncompleted) quest.
    for (i = 0; i < CUSTOM_QUEST_ACTIVE_COUNT; i++)
    {
        if (CustomQuest_GetState(sQuestDefs[i].questId) == CUSTOM_QUEST_STATE_ACTIVE)
            return sQuestDefs[i].questId;
    }

    return CUSTOM_QUEST_ID_NONE;
}

u8 CustomQuest_EvaluateAll(bool32 suppressToast, struct CustomQuestToastBatch *outBatch)
{
    struct CustomQuestSaveData *q = GetQuestSaveMutable();
    u8 totalNewlyCompleted = 0;
    u8 newlyCompletedIds[CUSTOM_QUEST_ACTIVE_COUNT];
    u32 pass;
    u32 i;

    // Run up to 3 passes so prerequisite chains and completion-rate milestones
    // (25/50/75/100%) cascade inside a single event evaluation.
    for (pass = 0; pass < 3u; pass++)
    {
        bool32 progressInPass = FALSE;

        for (i = 0; i < CUSTOM_QUEST_ACTIVE_COUNT; i++)
        {
            const struct CustomQuestDef *def = &sQuestDefs[i];
            u8 id = def->questId;

            if (GetQuestBit(q->completedBits, id))
                continue;
            if (def->prereqQuestId != CUSTOM_QUEST_ID_NONE
             && !GetQuestBit(q->completedBits, def->prereqQuestId))
                continue;

            if (EvaluateQuestRule(def, NULL, NULL))
            {
                SetQuestBit(q->completedBits, id);
                if (totalNewlyCompleted < ARRAY_COUNT(newlyCompletedIds))
                    newlyCompletedIds[totalNewlyCompleted] = id;
                totalNewlyCompleted++;
                progressInPass = TRUE;
            }
        }

        if (!progressInPass)
            break;
    }

    q->totalCompleted = CustomQuest_CountCompleted();

    if (outBatch != NULL)
        memset(outBatch, 0, sizeof(*outBatch));

    if (totalNewlyCompleted == 0)
        return 0;

    // Package newly completed quests into HPTF-sized batches (up to 8 per batch).
    if (!suppressToast || outBatch != NULL)
    {
        u16 claimableNow = CustomQuest_CountClaimable();
        u8 claimableByte = (claimableNow > 0xFFu) ? 0xFFu : (u8)claimableNow;
        u8 offset = 0;
        bool32 copiedOut = FALSE;

        while (offset < totalNewlyCompleted)
        {
            struct CustomQuestToastBatch batch;
            u8 slot = 0;

            memset(&batch, 0, sizeof(batch));
            sToastBatchSeq++;
            batch.batchSeq = sToastBatchSeq;
            batch.totalClaimable = claimableByte;
            batch.completedCount = q->totalCompleted;
            batch.totalActiveQuests = CUSTOM_QUEST_ACTIVE_COUNT;

            while (offset < totalNewlyCompleted && slot < CUSTOM_QUEST_TOAST_BATCH_MAX)
            {
                const struct CustomQuestDef *def = CustomQuest_GetDefById(newlyCompletedIds[offset]);
                if (def != NULL)
                {
                    batch.questIds[slot] = def->questId;
                    batch.categories[slot] = def->category;
                    batch.rewardBp[slot] = def->rewardBp;
                    batch.rewardMoneyHundred[slot] = def->rewardMoneyHundred;
                    slot++;
                }
                offset++;
            }
            batch.count = slot;

            if (outBatch != NULL && !copiedOut)
            {
                *outBatch = batch;
                copiedOut = TRUE;
            }
            if (!suppressToast)
                EnqueueToastBatch(&batch);
        }
    }

    return totalNewlyCompleted;
}

u8 CustomQuest_BackfillFromExistingSave(void)
{
    return CustomQuest_EvaluateAll(TRUE, NULL);
}

bool32 CustomQuest_HasPendingToast(void)
{
    return sToastCount > 0;
}

bool32 CustomQuest_ConsumePendingToast(struct CustomQuestToastBatch *outBatch)
{
    if (sToastCount == 0)
        return FALSE;

    if (outBatch != NULL)
        *outBatch = sToastQueue[sToastHead];

    sToastHead = (u8)((sToastHead + 1u) % CUSTOM_QUEST_TOAST_QUEUE_CAPACITY);
    sToastCount--;
    return TRUE;
}

void CustomQuest_ClearPendingToasts(void)
{
    sToastHead = 0;
    sToastTail = 0;
    sToastCount = 0;
    sToastSeRemaining = 0;
    sToastSeCooldown = 0;
}

static void ArmCascadeToastSe(u8 newlyCompleted)
{
    if (newlyCompleted == 0)
        return;

    // Play first chime immediately when no chain is already ringing; otherwise append to chain.
    if (sToastSeRemaining == 0 && sToastSeCooldown == 0)
    {
        PlaySE(SE_SUCCESS);
        if (newlyCompleted > 1u)
        {
            sToastSeRemaining = (u8)(newlyCompleted - 1u);
            sToastSeCooldown = CUSTOM_QUEST_TOAST_SE_INTERVAL_FRAMES;
        }
    }
    else
    {
        u16 total = (u16)sToastSeRemaining + (u16)newlyCompleted;
        sToastSeRemaining = (total > 16u) ? 16u : (u8)total;
        if (sToastSeCooldown == 0)
            sToastSeCooldown = CUSTOM_QUEST_TOAST_SE_INTERVAL_FRAMES;
    }
}

u8 CustomQuest_FlushPendingToasts(void)
{
#if CUSTOM_MGBA_EXT
    struct CustomQuestToastBatch batch;
    u8 published = 0;

    // On stock mGBA / unit tests without HD host, keep queue untouched for inspection.
    if (!CustomMgbaExt_Probe())
        return 0;

    while (CustomQuest_ConsumePendingToast(&batch))
    {
        struct CustomMgbaQuestToastPacket pkt;
        u32 i;

        memset(&pkt, 0, sizeof(pkt));
        pkt.magic = CUSTOM_MGBA_EXT_QUEST_TOAST_MAGIC;
        pkt.version = CUSTOM_MGBA_EXT_ABI_VERSION;
        pkt.screenId = CUSTOM_MGBA_CMD_QUEST_TOAST_V1;
        pkt.batchSeq = batch.batchSeq;
        pkt.count = (batch.count > CUSTOM_MGBA_QUEST_TOAST_MAX)
            ? CUSTOM_MGBA_QUEST_TOAST_MAX
            : batch.count;
        pkt.totalClaimable = batch.totalClaimable;
        pkt.completedCount = batch.completedCount;
        pkt.totalActiveQuests = batch.totalActiveQuests;

        for (i = 0; i < pkt.count; i++)
        {
            pkt.questIds[i] = batch.questIds[i];
            pkt.categories[i] = batch.categories[i];
            pkt.rewardBp[i] = batch.rewardBp[i];
            pkt.rewardMoneyHundred[i] = batch.rewardMoneyHundred[i];
        }

        CustomMgbaExt_PublishQuestToast(&pkt);
        published++;
    }

    return published;
#else
    return 0;
#endif
}

u8 CustomQuest_EvaluateAndNotify(void)
{
    u8 newly = CustomQuest_EvaluateAll(FALSE, NULL);

    if (newly > 0)
    {
        CustomQuest_FlushPendingToasts();
        ArmCascadeToastSe(newly);
    }

    return newly;
}

void CustomQuest_TickToastSe(void)
{
    if (sToastSeRemaining == 0)
    {
        sToastSeCooldown = 0;
        return;
    }

    if (sToastSeCooldown > 0)
    {
        sToastSeCooldown--;
        if (sToastSeCooldown > 0)
            return;
    }

    sToastSeRemaining--;
    // Play a brighter finishing chime on the final toast of a multi-quest cascade.
    PlaySE((sToastSeRemaining == 0) ? SE_RG_SHOP : SE_SUCCESS);
    if (sToastSeRemaining > 0)
        sToastSeCooldown = CUSTOM_QUEST_TOAST_SE_INTERVAL_FRAMES;
}

u8 CustomQuest_GetPendingSeCount(void)
{
    return sToastSeRemaining;
}

bool32 CustomQuest_ClaimOne(u8 questId, struct CustomQuestClaimSummary *outSummary)
{
    struct CustomQuestSaveData *q = GetQuestSaveMutable();
    const struct CustomQuestDef *def = CustomQuest_GetDefById(questId);
    u32 yen;

    if (outSummary != NULL)
        memset(outSummary, 0, sizeof(*outSummary));

    if (def == NULL)
        return FALSE;
    if (!GetQuestBit(q->completedBits, questId) || GetQuestBit(q->claimedBits, questId))
        return FALSE;

    SetQuestBit(q->claimedBits, questId);

    yen = (u32)def->rewardMoneyHundred * 100u;
    if (def->rewardBp > 0)
    {
        CustomColosseum_AddBp(def->rewardBp);
        q->lifetimeQuestBp += def->rewardBp;
    }
    if (yen > 0)
    {
        CustomEconomy_AddMoney(yen);
        q->lifetimeQuestMoney += yen;
    }
    if (def->rewardUnlockBit != 0)
        q->questUnlockFlags |= def->rewardUnlockBit;

    if (outSummary != NULL)
    {
        outSummary->claimedCount = 1u;
        outSummary->totalBp = def->rewardBp;
        outSummary->totalMoney = yen;
        outSummary->unlockMask = def->rewardUnlockBit;
    }

    return TRUE;
}

u8 CustomQuest_ClaimAll(struct CustomQuestClaimSummary *outSummary)
{
    struct CustomQuestClaimSummary total = {0};
    u32 i;

    for (i = 0; i < CUSTOM_QUEST_ACTIVE_COUNT; i++)
    {
        struct CustomQuestClaimSummary one;
        if (CustomQuest_ClaimOne(sQuestDefs[i].questId, &one))
        {
            total.claimedCount++;
            total.totalBp = (u16)(total.totalBp + one.totalBp);
            total.totalMoney += one.totalMoney;
            total.unlockMask |= one.unlockMask;
        }
    }

    if (outSummary != NULL)
        *outSummary = total;

    return total.claimedCount;
}

void CustomQuest_IncrementCounter(enum CustomQuestCounterId counterId, u16 delta)
{
    struct CustomQuestSaveData *q = GetQuestSaveMutable();
    u32 sum;

    if (counterId >= CUSTOM_QUEST_COUNTER_COUNT || delta == 0)
        return;

    sum = (u32)q->counters[counterId] + (u32)delta;
    q->counters[counterId] = (sum > 0xFFFFu) ? 0xFFFFu : (u16)sum;
}

u16 CustomQuest_GetCounter(enum CustomQuestCounterId counterId)
{
    const struct CustomQuestSaveData *q = GetQuestSaveConst();

    if (q == NULL || counterId >= CUSTOM_QUEST_COUNTER_COUNT)
        return 0;
    return q->counters[counterId];
}

void CustomQuest_SetChallengeFlag(u32 flagBit)
{
    struct CustomQuestSaveData *q = GetQuestSaveMutable();
    q->challengeFlags |= flagBit;
}

bool32 CustomQuest_HasChallengeFlag(u32 flagBit)
{
    const struct CustomQuestSaveData *q = GetQuestSaveConst();

    if (q == NULL || flagBit == 0)
        return FALSE;
    return (q->challengeFlags & flagBit) == flagBit;
}

void CustomQuest_RecordMonoTypeClear(u32 typeBitMask)
{
    struct CustomQuestSaveData *q = GetQuestSaveMutable();
    q->monoTypeClearMask |= typeBitMask;
}

u32 CustomQuest_CheckMonoTypeParty(const struct Pokemon *party, u8 count)
{
    u32 commonMask = 0;
    u32 i;

    if (party == NULL || count < PARTY_SIZE)
        return 0;

    for (i = 0; i < PARTY_SIZE; i++)
    {
        u16 species = GetMonData((struct Pokemon *)&party[i], MON_DATA_SPECIES);
        u32 monMask = 0;
        u8 t1;
        u8 t2;

        if (species == SPECIES_NONE || species >= NUM_SPECIES
         || GetMonData((struct Pokemon *)&party[i], MON_DATA_IS_EGG))
            return 0;

        t1 = gSpeciesInfo[species].types[0];
        t2 = gSpeciesInfo[species].types[1];
        if (t1 >= TYPE_NORMAL && t1 <= TYPE_FAIRY && t1 != TYPE_MYSTERY)
            monMask |= (1u << t1);
        if (t2 >= TYPE_NORMAL && t2 <= TYPE_FAIRY && t2 != TYPE_MYSTERY)
            monMask |= (1u << t2);

        if (i == 0)
            commonMask = monMask;
        else
            commonMask &= monMask;

        if (commonMask == 0)
            return 0;
    }

    return commonMask;
}

bool32 CustomQuest_CheckKantoStarterParty(const struct Pokemon *party, u8 count)
{
    static const enum Species sKanto6[PARTY_SIZE] = {
        SPECIES_RAICHU,
        SPECIES_CHARIZARD,
        SPECIES_VENUSAUR,
        SPECIES_BLASTOISE,
        SPECIES_SNORLAX,
        SPECIES_LAPRAS,
    };
    u8 seenMask = 0;
    u32 i;
    u32 k;

    if (party == NULL || count < PARTY_SIZE)
        return FALSE;

    for (i = 0; i < PARTY_SIZE; i++)
    {
        u16 species = GetMonData((struct Pokemon *)&party[i], MON_DATA_SPECIES);
        bool32 matched = FALSE;

        if (species == SPECIES_NONE || species >= NUM_SPECIES
         || GetMonData((struct Pokemon *)&party[i], MON_DATA_IS_EGG))
            return FALSE;

        for (k = 0; k < PARTY_SIZE; k++)
        {
            if (species == sKanto6[k])
            {
                seenMask |= (u8)(1u << k);
                matched = TRUE;
                break;
            }
        }
        if (!matched)
            return FALSE;
    }

    return seenMask == 0x3Fu;
}

void CustomQuest_BattleBegin(void)
{
    memset(&sBattleTracker, 0, sizeof(sBattleTracker));
    sBattleTracker.active = TRUE;
}

void CustomQuest_BattleRecordGimmick(enum Gimmick gimmick)
{
    if (!sBattleTracker.active)
        return;
    if (gimmick > GIMMICK_NONE && gimmick < GIMMICKS_COUNT)
        sBattleTracker.usedGimmickMask |= (u8)(1u << gimmick);
}

void CustomQuest_BattleRecordSuperEffectiveKo(void)
{
    if (!sBattleTracker.active)
        return;
    if (sBattleTracker.superEffectiveKos < 0xFFFFu)
        sBattleTracker.superEffectiveKos++;
}

void CustomQuest_BattleRecordOhkoKo(void)
{
    if (!sBattleTracker.active)
        return;
    if (sBattleTracker.ohkoKos < 0xFFFFu)
        sBattleTracker.ohkoKos++;
}

void CustomQuest_BattleRecordPlayerFaint(void)
{
    if (!sBattleTracker.active)
        return;
    sBattleTracker.playerFainted = TRUE;
}

u8 CustomQuest_BattleFinish(u8 battleOutcome)
{
    if (!sBattleTracker.active)
        return 0;

    sBattleTracker.active = FALSE;

    if (battleOutcome != B_OUTCOME_WON)
        return 0;

    if ((sBattleTracker.usedGimmickMask & (1u << GIMMICK_TERA)) != 0)
        CustomQuest_IncrementCounter(CUSTOM_QUEST_CTR_TERA_WINS, 1);
    if ((sBattleTracker.usedGimmickMask & ((1u << GIMMICK_MEGA) | (1u << GIMMICK_ULTRA_BURST))) != 0)
        CustomQuest_IncrementCounter(CUSTOM_QUEST_CTR_MEGA_WINS, 1);
    if ((sBattleTracker.usedGimmickMask & (1u << GIMMICK_DYNAMAX)) != 0)
        CustomQuest_IncrementCounter(CUSTOM_QUEST_CTR_DMAX_WINS, 1);
    if ((sBattleTracker.usedGimmickMask & (1u << GIMMICK_Z_MOVE)) != 0)
        CustomQuest_IncrementCounter(CUSTOM_QUEST_CTR_ZMOVE_WINS, 1);
    if (!sBattleTracker.playerFainted)
        CustomQuest_IncrementCounter(CUSTOM_QUEST_CTR_DEATHLESS_WINS, 1);
    if (sBattleTracker.superEffectiveKos > 0)
        CustomQuest_IncrementCounter(CUSTOM_QUEST_CTR_SUPER_EFF_KOS, sBattleTracker.superEffectiveKos);
    if (sBattleTracker.ohkoKos > 0)
        CustomQuest_IncrementCounter(CUSTOM_QUEST_CTR_OHKO_KOS, sBattleTracker.ohkoKos);

    return CustomQuest_EvaluateAndNotify();
}

#endif // CUSTOM_QUEST

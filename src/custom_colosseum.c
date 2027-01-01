#include "global.h"
#include "battle.h"
#include "battle_gimmick.h"
#include "battle_main.h"
#include "event_data.h"
#include "item.h"
#include "main.h"
#include "m4a.h"
#include "money.h"
#include "pokemon.h"
#include "random.h"
#include "sound.h"
#include "string_util.h"
#include "constants/battle.h"
#include "constants/battle_ai.h"
#include "constants/flags.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/pokemon.h"
#include "constants/songs.h"
#include "constants/species.h"
#include "constants/trainers.h"
#include "custom/ai_team_select.h"
#include "custom/balance.h"
#include "custom/battle_rules.h"
#include "custom/battle_teams.h"
#include "custom/colosseum.h"
#include "custom/economy.h"
#if CUSTOM_QUEST
#include "custom/quest.h"
#endif
#include "custom/owned_items.h"
#include "custom/passive.h"
#include "custom/save_data.h"
#include "custom/species_rank.h"
#include "custom/state_editor.h"
#include "data/custom/generated_item_packs.h"

#define COLOSSEUM_TIER_STANDARD     0u
#define COLOSSEUM_TIER_GS           1u
#define COLOSSEUM_TIER_UNRESTRICTED 2u
#define COLOSSEUM_TIER_COUNT        3u

static EWRAM_DATA struct CustomColosseumRunState sRunState = {0};
static EWRAM_DATA u8 sSparringAttempts = 0u;
static EWRAM_DATA u32 sColosseumSelectSeq = 0u;
static EWRAM_DATA u32 sColosseumVariantSeq = 0u;

/* =========================================================================
 * Static theme Colosseum definitions (5 original cups)
 * ========================================================================= */

static const u8 sLeaderName_Green[]    = _("GREEN");
static const u8 sLeaderName_Brock[]    = _("BROCK");
static const u8 sLeaderName_Giovanni[] = _("GIOVANNI");
static const u8 sLeaderName_Lance[]    = _("LANCE");
static const u8 sLeaderName_Red[]      = _("RED");
static const u8 sLeaderName_Sabrina[]  = _("SABRINA");
static const u8 sLeaderName_Koga[]     = _("KOGA");
static const u8 sLeaderName_LtSurge[]  = _("LT. SURGE");
static const u8 sLeaderName_Leaf[]     = _("LEAF");

static const u8 sRegName_Misty[]  = _("MISTY");
static const u8 sRegName_Blaine[] = _("BLAINE");
static const u8 sRegName_Erika[]  = _("ERIKA");
static const u8 sRegName_Kai[]    = _("KAI");
static const u8 sRegName_Dante[]  = _("DANTE");
static const u8 sRegName_Yuki[]   = _("YUKI");
static const u8 sRegName_Haruka[] = _("HARUKA");
static const u8 sRegName_Riku[]   = _("RIKU");
static const u8 sRegName_Aoi[]    = _("AOI");
static const u8 sRegName_Shun[]   = _("SHUN");

static const u8 sGsName_Lorelei[] = _("LORELEI");
static const u8 sGsName_Vance[]   = _("VANCE");
static const u8 sGsName_Iris[]    = _("IRIS");
static const u8 sGsName_Bruno[]   = _("BRUNO");
static const u8 sGsName_Tessa[]   = _("TESSA");
static const u8 sGsName_Orion[]   = _("ORION");
static const u8 sGsName_Karen[]   = _("KAREN");
static const u8 sGsName_Marco[]   = _("MARCO");
static const u8 sGsName_Sena[]    = _("SENA");
static const u8 sGsName_Victor[]  = _("VICTOR");

static const u8 sUnrName_Lyra[]   = _("LYRA");
static const u8 sUnrName_Cyrus[]  = _("CYRUS");
static const u8 sUnrName_Nova[]   = _("NOVA");
static const u8 sUnrName_Atlas[]  = _("ATLAS");
static const u8 sUnrName_Vega[]   = _("VEGA");
static const u8 sUnrName_Zenith[] = _("ZENITH");
static const u8 sUnrName_Agatha[] = _("AGATHA");
static const u8 sUnrName_Claude[] = _("CLAUDE");
static const u8 sUnrName_Leaf[]   = _("LEAF");
static const u8 sUnrName_Oak[]    = _("OAK");

static const u8 sRegReplName_Kenta[]   = _("KENTA");
static const u8 sRegReplName_Miki[]    = _("MIKI");
static const u8 sRegReplName_Sota[]    = _("SOTA");
static const u8 sRegReplName_Yui[]     = _("YUI");
static const u8 sRegReplName_Tatsuya[] = _("TATSUYA");

struct ColosseumTrainerIdentity
{
    const char *nameUtf8;
    const u8 *gbaName;
    enum TrainerClassID trainerClass;
    enum TrainerPicID trainerPic;
};

/*
 * Five non-VIP FRLG regular NPC identities (disjoint from all pool/regular
 * trainer names) used to keep Rounds 1..5 strictly regular challengers.
 */
static const struct ColosseumTrainerIdentity sRegularReplacementNpcs[5] =
{
    { "ケンタ", sRegReplName_Kenta,   TRAINER_CLASS_CAMPER_FRLG,      TRAINER_PIC_CAMPER_FRLG      },
    { "ミキ",   sRegReplName_Miki,    TRAINER_CLASS_PICNICKER_FRLG,   TRAINER_PIC_PICNICKER_FRLG   },
    { "ソウタ", sRegReplName_Sota,    TRAINER_CLASS_SWIMMER_M_FRLG,   TRAINER_PIC_SWIMMER_M_FRLG   },
    { "ユイ",   sRegReplName_Yui,     TRAINER_CLASS_SWIMMER_F_FRLG,   TRAINER_PIC_SWIMMER_F_FRLG   },
    { "タツヤ", sRegReplName_Tatsuya, TRAINER_CLASS_BIRD_KEEPER_FRLG, TRAINER_PIC_BIRD_KEEPER_FRLG },
};

/*
 * Six Kanto Gym Leader / Elite Four identities disjoint from all 9 facility
 * Battle 7 Leaders, assigned exclusively to Round 6 (Semifinal).
 */
static const struct ColosseumTrainerIdentity sSemifinalLeaders[6] =
{
    { "カスミ", sRegName_Misty,    TRAINER_CLASS_LEADER_FRLG,     TRAINER_PIC_LEADER_MISTY_FRLG        },
    { "カツラ", sRegName_Blaine,   TRAINER_CLASS_LEADER_FRLG,     TRAINER_PIC_LEADER_BLAINE_FRLG       },
    { "エリカ", sRegName_Erika,    TRAINER_CLASS_LEADER_FRLG,     TRAINER_PIC_LEADER_ERIKA_FRLG        },
    { "カンナ", sGsName_Lorelei,   TRAINER_CLASS_ELITE_FOUR_FRLG, TRAINER_PIC_ELITE_FOUR_LORELEI_FRLG  },
    { "シバ",   sGsName_Bruno,     TRAINER_CLASS_ELITE_FOUR_FRLG, TRAINER_PIC_ELITE_FOUR_BRUNO_FRLG    },
    { "キクコ", sUnrName_Agatha,   TRAINER_CLASS_ELITE_FOUR_FRLG, TRAINER_PIC_ELITE_FOUR_AGATHA_FRLG   },
};

static const struct CustomColosseumCupDef sCupDefs[CUSTOM_COLOSSEUM_COUNT] =
{
    [CUSTOM_COLOSSEUM_GATE] = {
        .id = CUSTOM_COLOSSEUM_GATE,
        .nameUtf8 = "ゲートコロシアム",
        .subtitleUtf8 = "入門・ノーギミック純戦術",
        .leaderNameUtf8 = "グリーン",
        .leaderGbaName = sLeaderName_Green,
        .leaderClass = TRAINER_CLASS_RIVAL_LATE_FRLG,
        .leaderPic = TRAINER_PIC_CHAMPION_RIVAL_FRLG,
        .restrictedPolicy = CUSTOM_RESTRICTED_NONE,
        .allowedGimmickMask = CUSTOM_COLOSSEUM_GIMMICKS_NONE,
        .rentalOnly = FALSE,
        .defaultUnlocked = TRUE,
        .defaultIntensityStep = CUSTOM_COLOSSEUM_CAULDRON_NEUTRAL, /* 100% */
        .baseRankTier = 2u, /* 100% baseline: E-〜E+ */
        .unlockPassBit = 0,
        .bpPerWinStandard = 4,
        .bpPerWinMaster = 7,
        .bpClearStandard = 24,
        .bpClearMaster = 48,
        .moneyPerWinStandard = 1000,
        .moneyPerWinMaster = 2000,
        .moneyClearStandard = 5000,
        .moneyClearMaster = 10000,
    },
    [CUSTOM_COLOSSEUM_SUNSET] = {
        .id = CUSTOM_COLOSSEUM_SUNSET,
        .nameUtf8 = "サンセットコロシアム",
        .subtitleUtf8 = "標準ルール・テラスタル",
        .leaderNameUtf8 = "タケシ",
        .leaderGbaName = sLeaderName_Brock,
        .leaderClass = TRAINER_CLASS_LEADER_FRLG,
        .leaderPic = TRAINER_PIC_LEADER_BROCK_FRLG,
        .restrictedPolicy = CUSTOM_RESTRICTED_NONE,
        .allowedGimmickMask = CUSTOM_COLOSSEUM_GIMMICKS_TERA_ONLY,
        .rentalOnly = FALSE,
        .defaultUnlocked = TRUE,
        .defaultIntensityStep = CUSTOM_COLOSSEUM_CAULDRON_NEUTRAL, /* 100% */
        .baseRankTier = 4u, /* 100% baseline: D-〜D+ */
        .unlockPassBit = 0,
        .bpPerWinStandard = 4,
        .bpPerWinMaster = 8,
        .bpClearStandard = 30,
        .bpClearMaster = 60,
        .moneyPerWinStandard = 1200,
        .moneyPerWinMaster = 2400,
        .moneyClearStandard = 6000,
        .moneyClearMaster = 12000,
    },
    [CUSTOM_COLOSSEUM_FACTORY] = {
        .id = CUSTOM_COLOSSEUM_FACTORY,
        .nameUtf8 = "ファクトリーコロシアム",
        .subtitleUtf8 = "レンタル構築限定・全帯対応",
        .leaderNameUtf8 = "サカキ",
        .leaderGbaName = sLeaderName_Giovanni,
        .leaderClass = TRAINER_CLASS_BOSS_FRLG,
        .leaderPic = TRAINER_PIC_LEADER_GIOVANNI_FRLG,
        .restrictedPolicy = CUSTOM_RESTRICTED_NONE,
        .allowedGimmickMask = CUSTOM_COLOSSEUM_GIMMICKS_TERA_ONLY,
        .rentalOnly = TRUE,
        .defaultUnlocked = TRUE,
        .defaultIntensityStep = CUSTOM_COLOSSEUM_CAULDRON_NEUTRAL, /* 100% */
        .baseRankTier = 6u, /* 100% baseline: C-〜C+ */
        .unlockPassBit = 0,
        .bpPerWinStandard = 5,
        .bpPerWinMaster = 9,
        .bpClearStandard = 35,
        .bpClearMaster = 70,
        .moneyPerWinStandard = 1200,
        .moneyPerWinMaster = 2400,
        .moneyClearStandard = 6000,
        .moneyClearMaster = 12000,
    },
    [CUSTOM_COLOSSEUM_CASTLE] = {
        .id = CUSTOM_COLOSSEUM_CASTLE,
        .nameUtf8 = "キャッスルコロシアム",
        .subtitleUtf8 = "GSルール・禁伝2体・テラス",
        .leaderNameUtf8 = "ワタル",
        .leaderGbaName = sLeaderName_Lance,
        .leaderClass = TRAINER_CLASS_ELITE_FOUR_FRLG,
        .leaderPic = TRAINER_PIC_ELITE_FOUR_LANCE_FRLG,
        .restrictedPolicy = CUSTOM_RESTRICTED_MAX_2,
        .allowedGimmickMask = CUSTOM_COLOSSEUM_GIMMICKS_TERA_ONLY,
        .rentalOnly = FALSE,
        .defaultUnlocked = FALSE,
        .defaultIntensityStep = CUSTOM_COLOSSEUM_CAULDRON_NEUTRAL, /* 100% */
        .baseRankTier = 9u, /* 100% baseline: B+〜A- */
        .unlockPassBit = CUSTOM_COLOSSEUM_UNLOCK_PASS_CASTLE,
        .bpPerWinStandard = 8,
        .bpPerWinMaster = 14,
        .bpClearStandard = 74,
        .bpClearMaster = 148,
        .moneyPerWinStandard = 1500,
        .moneyPerWinMaster = 3000,
        .moneyClearStandard = 10000,
        .moneyClearMaster = 20000,
    },
    [CUSTOM_COLOSSEUM_STARVIEW] = {
        .id = CUSTOM_COLOSSEUM_STARVIEW,
        .nameUtf8 = "スタービューコロシアム",
        .subtitleUtf8 = "全解禁・全ギミック許可",
        .leaderNameUtf8 = "レッド",
        .leaderGbaName = sLeaderName_Red,
        .leaderClass = TRAINER_CLASS_CHAMPION_FRLG,
        .leaderPic = TRAINER_PIC_RED,
        .restrictedPolicy = CUSTOM_RESTRICTED_UNLIMITED,
        .allowedGimmickMask = CUSTOM_COLOSSEUM_GIMMICKS_ALL,
        .specialRule = CUSTOM_COLOSSEUM_RULE_NORMAL,
        .rentalOnly = FALSE,
        .defaultUnlocked = FALSE,
        .defaultIntensityStep = CUSTOM_COLOSSEUM_CAULDRON_NEUTRAL, /* 100% */
        .baseRankTier = 10u, /* 100% baseline: A-〜A+ */
        .unlockPassBit = CUSTOM_COLOSSEUM_UNLOCK_PASS_STARVIEW,
        .bpPerWinStandard = 10,
        .bpPerWinMaster = 18,
        .bpClearStandard = 100,
        .bpClearMaster = 180,
        .moneyPerWinStandard = 2000,
        .moneyPerWinMaster = 4000,
        .moneyClearStandard = 15000,
        .moneyClearMaster = 30000,
    },
    [CUSTOM_COLOSSEUM_REVERSE] = {
        .id = CUSTOM_COLOSSEUM_REVERSE,
        .nameUtf8 = "リバースコロシアム",
        .subtitleUtf8 = "さかさバトル・相性反転・テラス",
        .leaderNameUtf8 = "ナツメ",
        .leaderGbaName = sLeaderName_Sabrina,
        .leaderClass = TRAINER_CLASS_LEADER_FRLG,
        .leaderPic = TRAINER_PIC_LEADER_SABRINA_FRLG,
        .restrictedPolicy = CUSTOM_RESTRICTED_NONE,
        .allowedGimmickMask = CUSTOM_COLOSSEUM_GIMMICKS_TERA_ONLY,
        .specialRule = CUSTOM_COLOSSEUM_RULE_REVERSE,
        .rentalOnly = FALSE,
        .defaultUnlocked = FALSE,
        .defaultIntensityStep = CUSTOM_COLOSSEUM_CAULDRON_NEUTRAL, /* 100% */
        .baseRankTier = 5u, /* 100% baseline: D+〜C- */
        .unlockPassBit = 0,
        .bpPerWinStandard = 5,
        .bpPerWinMaster = 9,
        .bpClearStandard = 42,
        .bpClearMaster = 84,
        .moneyPerWinStandard = 1500,
        .moneyPerWinMaster = 3000,
        .moneyClearStandard = 8000,
        .moneyClearMaster = 16000,
    },
    [CUSTOM_COLOSSEUM_SURVIVAL] = {
        .id = CUSTOM_COLOSSEUM_SURVIVAL,
        .nameUtf8 = "サバイバルコロシアム",
        .subtitleUtf8 = "HP/PP引継・補給2回・テラス",
        .leaderNameUtf8 = "キョウ",
        .leaderGbaName = sLeaderName_Koga,
        .leaderClass = TRAINER_CLASS_LEADER_FRLG,
        .leaderPic = TRAINER_PIC_LEADER_KOGA_FRLG,
        .restrictedPolicy = CUSTOM_RESTRICTED_NONE,
        .allowedGimmickMask = CUSTOM_COLOSSEUM_GIMMICKS_TERA_ONLY,
        .specialRule = CUSTOM_COLOSSEUM_RULE_SURVIVAL,
        .rentalOnly = FALSE,
        .defaultUnlocked = FALSE,
        .defaultIntensityStep = CUSTOM_COLOSSEUM_CAULDRON_NEUTRAL, /* 100% */
        .baseRankTier = 6u, /* 100% baseline: C-〜C+ */
        .unlockPassBit = 0,
        .bpPerWinStandard = 6,
        .bpPerWinMaster = 11,
        .bpClearStandard = 54,
        .bpClearMaster = 108,
        .moneyPerWinStandard = 1800,
        .moneyPerWinMaster = 3600,
        .moneyClearStandard = 12000,
        .moneyClearMaster = 24000,
    },
    [CUSTOM_COLOSSEUM_NEON] = {
        .id = CUSTOM_COLOSSEUM_NEON,
        .nameUtf8 = "ネオンコロシアム",
        .subtitleUtf8 = "ネオントレード・1勝1体交換・テラス",
        .leaderNameUtf8 = "マチス",
        .leaderGbaName = sLeaderName_LtSurge,
        .leaderClass = TRAINER_CLASS_LEADER_FRLG,
        .leaderPic = TRAINER_PIC_LEADER_LT_SURGE_FRLG,
        .restrictedPolicy = CUSTOM_RESTRICTED_NONE,
        .allowedGimmickMask = CUSTOM_COLOSSEUM_GIMMICKS_TERA_ONLY,
        .specialRule = CUSTOM_COLOSSEUM_RULE_NEON_TRADE,
        .rentalOnly = FALSE,
        .defaultUnlocked = FALSE,
        .defaultIntensityStep = CUSTOM_COLOSSEUM_CAULDRON_NEUTRAL, /* 100% */
        .baseRankTier = 6u, /* 100% baseline: C-〜C+ */
        .unlockPassBit = 0,
        .bpPerWinStandard = 6,
        .bpPerWinMaster = 10,
        .bpClearStandard = 45,
        .bpClearMaster = 90,
        .moneyPerWinStandard = 1500,
        .moneyPerWinMaster = 3000,
        .moneyClearStandard = 9000,
        .moneyClearMaster = 18000,
    },
    [CUSTOM_COLOSSEUM_PRISM] = {
        .id = CUSTOM_COLOSSEUM_PRISM,
        .nameUtf8 = "プリズムコロシアム",
        .subtitleUtf8 = "非伝説・4ギミック全解禁",
        .leaderNameUtf8 = "リーフ",
        .leaderGbaName = sLeaderName_Leaf,
        .leaderClass = TRAINER_CLASS_CHAMPION_FRLG,
        .leaderPic = TRAINER_PIC_LEAF,
        .restrictedPolicy = CUSTOM_RESTRICTED_NONE,
        .allowedGimmickMask = CUSTOM_COLOSSEUM_GIMMICKS_ALL,
        .specialRule = CUSTOM_COLOSSEUM_RULE_NORMAL,
        .rentalOnly = FALSE,
        .defaultUnlocked = FALSE,
        .defaultIntensityStep = CUSTOM_COLOSSEUM_CAULDRON_NEUTRAL, /* 100% */
        .baseRankTier = 8u, /* 100% baseline: B-〜B+ */
        .unlockPassBit = 0,
        .bpPerWinStandard = 7,
        .bpPerWinMaster = 12,
        .bpClearStandard = 60,
        .bpClearMaster = 120,
        .moneyPerWinStandard = 1800,
        .moneyPerWinMaster = 3600,
        .moneyClearStandard = 12000,
        .moneyClearMaster = 24000,
    },
};

/* =========================================================================
 * Built-in competitive Rental Teams (6 x 6 Lv50 curated sets)
 * ========================================================================= */

static const struct CustomColosseumRentalDef sRentalDefs[CUSTOM_COLOSSEUM_RENTAL_COUNT] =
{
    [0] = {
        .id = 0,
        .nameUtf8 = "スタンダード・サイクル",
        .themeUtf8 = "威嚇＋グラス＋高速アタッカーの万能構築",
        .restrictedPolicy = CUSTOM_RESTRICTED_NONE,
        .unlockFlagBit = 0,
        .members = {
            { SPECIES_INCINEROAR, ITEM_SITRUS_BERRY, 2, NATURE_CAREFUL, TYPE_GRASS, FALSE, 0, FALSE, FALSE, { 32, 2, 12, 0, 20, 0 }, { MOVE_FAKE_OUT, MOVE_FLARE_BLITZ, MOVE_KNOCK_OFF, MOVE_PARTING_SHOT } },
            { SPECIES_RILLABOOM, ITEM_ASSAULT_VEST, 2, NATURE_ADAMANT, TYPE_FIRE, FALSE, 0, FALSE, FALSE, { 32, 32, 0, 0, 2, 0 }, { MOVE_FAKE_OUT, MOVE_WOOD_HAMMER, MOVE_GRASSY_GLIDE, MOVE_U_TURN } },
            { SPECIES_FLUTTER_MANE, ITEM_BOOSTER_ENERGY, 0, NATURE_TIMID, TYPE_FAIRY, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_MOONBLAST, MOVE_SHADOW_BALL, MOVE_ICY_WIND, MOVE_PROTECT } },
            { SPECIES_URSHIFU_RAPID_STRIKE, ITEM_CHOICE_SCARF, 0, NATURE_ADAMANT, TYPE_WATER, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_SURGING_STRIKES, MOVE_CLOSE_COMBAT, MOVE_U_TURN, MOVE_AQUA_JET } },
            { SPECIES_AMOONGUSS, ITEM_ROCKY_HELMET, 2, NATURE_RELAXED, TYPE_WATER, TRUE, 0, FALSE, FALSE, { 32, 0, 20, 0, 14, 0 }, { MOVE_SPORE, MOVE_RAGE_POWDER, MOVE_POLLEN_PUFF, MOVE_PROTECT } },
            { SPECIES_TORNADUS_INCARNATE, ITEM_COVERT_CLOAK, 0, NATURE_TIMID, TYPE_DARK, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_BLEAKWIND_STORM, MOVE_TAILWIND, MOVE_TAUNT, MOVE_PROTECT } },
        },
    },
    [1] = {
        .id = 1,
        .nameUtf8 = "レイン・ブリッツ",
        .themeUtf8 = "雨＋ブリジュラス＆連撃ウーラの制圧構築",
        .restrictedPolicy = CUSTOM_RESTRICTED_NONE,
        .unlockFlagBit = 0,
        .members = {
            { SPECIES_PELIPPER, ITEM_FOCUS_SASH, 1, NATURE_MODEST, TYPE_GHOST, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_WEATHER_BALL, MOVE_HURRICANE, MOVE_TAILWIND, MOVE_WIDE_GUARD } },
            { SPECIES_ARCHALUDON, ITEM_ASSAULT_VEST, 0, NATURE_MODEST, TYPE_GRASS, FALSE, 0, FALSE, FALSE, { 32, 0, 0, 32, 2, 0 }, { MOVE_ELECTRO_SHOT, MOVE_DRACO_METEOR, MOVE_FLASH_CANNON, MOVE_BODY_PRESS } },
            { SPECIES_URSHIFU_RAPID_STRIKE, ITEM_CHOICE_BAND, 0, NATURE_JOLLY, TYPE_WATER, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_SURGING_STRIKES, MOVE_CLOSE_COMBAT, MOVE_AQUA_JET, MOVE_U_TURN } },
            { SPECIES_LANDORUS_THERIAN, ITEM_CHOICE_SCARF, 0, NATURE_ADAMANT, TYPE_FLYING, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_EARTHQUAKE, MOVE_ROCK_SLIDE, MOVE_U_TURN, MOVE_EARTH_POWER } },
            { SPECIES_CHIEN_PAO, ITEM_LIFE_ORB, 0, NATURE_JOLLY, TYPE_GHOST, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_ICICLE_CRASH, MOVE_SUCKER_PUNCH, MOVE_SACRED_SWORD, MOVE_PROTECT } },
            { SPECIES_AMOONGUSS, ITEM_SITRUS_BERRY, 2, NATURE_SASSY, TYPE_WATER, TRUE, 0, FALSE, FALSE, { 32, 0, 14, 0, 20, 0 }, { MOVE_SPORE, MOVE_RAGE_POWDER, MOVE_POLLEN_PUFF, MOVE_CLEAR_SMOG } },
        },
    },
    [2] = {
        .id = 2,
        .nameUtf8 = "トリル・ヘビープレス",
        .themeUtf8 = "クレセガチグマ＋コータス軸の重火力トリル",
        .restrictedPolicy = CUSTOM_RESTRICTED_NONE,
        .unlockFlagBit = 0,
        .members = {
            { SPECIES_CRESSELIA, ITEM_SAFETY_GOGGLES, 0, NATURE_SASSY, TYPE_FAIRY, TRUE, 0, FALSE, FALSE, { 32, 0, 18, 0, 16, 0 }, { MOVE_TRICK_ROOM, MOVE_LUNAR_BLESSING, MOVE_ICE_BEAM, MOVE_HELPING_HAND } },
            { SPECIES_URSALUNA, ITEM_FLAME_ORB, 0, NATURE_BRAVE, TYPE_GHOST, TRUE, 0, FALSE, FALSE, { 32, 32, 0, 0, 2, 0 }, { MOVE_FACADE, MOVE_HEADLONG_RUSH, MOVE_EARTHQUAKE, MOVE_PROTECT } },
            { SPECIES_TORKOAL, ITEM_CHARCOAL, 1, NATURE_QUIET, TYPE_FIRE, TRUE, 0, FALSE, FALSE, { 32, 0, 2, 32, 0, 0 }, { MOVE_ERUPTION, MOVE_HEAT_WAVE, MOVE_EARTH_POWER, MOVE_PROTECT } },
            { SPECIES_INCINEROAR, ITEM_SITRUS_BERRY, 2, NATURE_CAREFUL, TYPE_GRASS, FALSE, 0, FALSE, FALSE, { 32, 2, 16, 0, 16, 0 }, { MOVE_FAKE_OUT, MOVE_FLARE_BLITZ, MOVE_PARTING_SHOT, MOVE_KNOCK_OFF } },
            { SPECIES_FLUTTER_MANE, ITEM_CHOICE_SPECS, 0, NATURE_MODEST, TYPE_FAIRY, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_MOONBLAST, MOVE_SHADOW_BALL, MOVE_DAZZLING_GLEAM, MOVE_ICY_WIND } },
            { SPECIES_KINGAMBIT, ITEM_BLACK_GLASSES, 0, NATURE_ADAMANT, TYPE_DARK, FALSE, 0, FALSE, FALSE, { 32, 32, 0, 0, 2, 0 }, { MOVE_KOWTOW_CLEAVE, MOVE_SUCKER_PUNCH, MOVE_IRON_HEAD, MOVE_PROTECT } },
        },
    },
    [3] = {
        .id = 3,
        .nameUtf8 = "ハイパー・オフェンス",
        .themeUtf8 = "サーフゴー＋カイリュー＋オーガポン攻め構築",
        .restrictedPolicy = CUSTOM_RESTRICTED_NONE,
        .unlockFlagBit = CUSTOM_COLOSSEUM_UNLOCK_RENTAL_3,
        .members = {
            { SPECIES_GHOLDENGO, ITEM_CHOICE_SPECS, 0, NATURE_TIMID, TYPE_STEEL, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_MAKE_IT_RAIN, MOVE_SHADOW_BALL, MOVE_THUNDERBOLT, MOVE_NASTY_PLOT } },
            { SPECIES_DRAGONITE, ITEM_CHOICE_BAND, 2, NATURE_ADAMANT, TYPE_NORMAL, FALSE, 0, FALSE, FALSE, { 32, 32, 0, 0, 0, 2 }, { MOVE_EXTREME_SPEED, MOVE_OUTRAGE, MOVE_IRON_HEAD, MOVE_EARTHQUAKE } },
            { SPECIES_CHIEN_PAO, ITEM_FOCUS_SASH, 0, NATURE_JOLLY, TYPE_GHOST, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_ICICLE_CRASH, MOVE_SUCKER_PUNCH, MOVE_SACRED_SWORD, MOVE_PROTECT } },
            { SPECIES_OGERPON_WELLSPRING, ITEM_WELLSPRING_MASK, 0, NATURE_JOLLY, TYPE_WATER, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_IVY_CUDGEL, MOVE_HORN_LEECH, MOVE_FOLLOW_ME, MOVE_PROTECT } },
            { SPECIES_LANDORUS_THERIAN, ITEM_ASSAULT_VEST, 0, NATURE_ADAMANT, TYPE_WATER, FALSE, 0, FALSE, FALSE, { 32, 32, 0, 0, 2, 0 }, { MOVE_EARTHQUAKE, MOVE_ROCK_SLIDE, MOVE_U_TURN, MOVE_SLUDGE_BOMB } },
            { SPECIES_RAGING_BOLT, ITEM_BOOSTER_ENERGY, 0, NATURE_MODEST, TYPE_FAIRY, FALSE, 0, FALSE, FALSE, { 32, 0, 0, 32, 2, 0 }, { MOVE_THUNDERCLAP, MOVE_DRACO_METEOR, MOVE_THUNDERBOLT, MOVE_PROTECT } },
        },
    },
    [4] = {
        .id = 4,
        .nameUtf8 = "GS・サン＆シャドー",
        .themeUtf8 = "コライドン＋黒バドレックスのGS標準構築",
        .restrictedPolicy = CUSTOM_RESTRICTED_MAX_2,
        .unlockFlagBit = 0,
        .members = {
            { SPECIES_KORAIDON, ITEM_CLEAR_AMULET, 0, NATURE_JOLLY, TYPE_FIRE, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_COLLISION_COURSE, MOVE_FLARE_BLITZ, MOVE_CLOSE_COMBAT, MOVE_PROTECT } },
            { SPECIES_CALYREX_SHADOW, ITEM_FOCUS_SASH, 0, NATURE_TIMID, TYPE_GHOST, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_ASTRAL_BARRAGE, MOVE_PSYSHOCK, MOVE_NASTY_PLOT, MOVE_PROTECT } },
            { SPECIES_FLUTTER_MANE, ITEM_BOOSTER_ENERGY, 0, NATURE_TIMID, TYPE_FAIRY, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_MOONBLAST, MOVE_SHADOW_BALL, MOVE_ICY_WIND, MOVE_PROTECT } },
            { SPECIES_INCINEROAR, ITEM_SITRUS_BERRY, 2, NATURE_CAREFUL, TYPE_GRASS, FALSE, 0, FALSE, FALSE, { 32, 2, 16, 0, 16, 0 }, { MOVE_FAKE_OUT, MOVE_FLARE_BLITZ, MOVE_KNOCK_OFF, MOVE_PARTING_SHOT } },
            { SPECIES_RILLABOOM, ITEM_ASSAULT_VEST, 2, NATURE_ADAMANT, TYPE_FIRE, FALSE, 0, FALSE, FALSE, { 32, 32, 0, 0, 2, 0 }, { MOVE_FAKE_OUT, MOVE_WOOD_HAMMER, MOVE_GRASSY_GLIDE, MOVE_U_TURN } },
            { SPECIES_AMOONGUSS, ITEM_ROCKY_HELMET, 2, NATURE_RELAXED, TYPE_WATER, TRUE, 0, FALSE, FALSE, { 32, 0, 18, 0, 16, 0 }, { MOVE_SPORE, MOVE_RAGE_POWDER, MOVE_POLLEN_PUFF, MOVE_PROTECT } },
        },
    },
    [5] = {
        .id = 5,
        .nameUtf8 = "スタービュー・オールスター",
        .themeUtf8 = "メガ・Z・キョダイ・テラス全ギミック対応構築",
        .restrictedPolicy = CUSTOM_RESTRICTED_UNLIMITED,
        .unlockFlagBit = CUSTOM_COLOSSEUM_UNLOCK_RENTAL_5,
        .members = {
            { SPECIES_MIRAIDON, ITEM_CHOICE_SPECS, 0, NATURE_TIMID, TYPE_ELECTRIC, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_ELECTRO_DRIFT, MOVE_DRACO_METEOR, MOVE_VOLT_SWITCH, MOVE_DAZZLING_GLEAM } },
            { SPECIES_RAYQUAZA, ITEM_LIFE_ORB, 0, NATURE_JOLLY, TYPE_NORMAL, FALSE, 10, FALSE, TRUE, { 2, 32, 0, 0, 0, 32 }, { MOVE_DRAGON_ASCENT, MOVE_EXTREME_SPEED, MOVE_V_CREATE, MOVE_PROTECT } },
            { SPECIES_NECROZMA_DUSK_MANE, ITEM_ULTRANECROZIUM_Z, 0, NATURE_JOLLY, TYPE_STEEL, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_PHOTON_GEYSER, MOVE_SUNSTEEL_STRIKE, MOVE_EARTHQUAKE, MOVE_PROTECT } },
            { SPECIES_CHARIZARD, ITEM_CHARCOAL, 2, NATURE_TIMID, TYPE_FIRE, FALSE, 10, TRUE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_HEAT_WAVE, MOVE_AIR_SLASH, MOVE_SOLAR_BEAM, MOVE_PROTECT } },
            { SPECIES_INCINEROAR, ITEM_SITRUS_BERRY, 2, NATURE_CAREFUL, TYPE_GRASS, FALSE, 0, FALSE, FALSE, { 32, 2, 16, 0, 16, 0 }, { MOVE_FAKE_OUT, MOVE_FLARE_BLITZ, MOVE_KNOCK_OFF, MOVE_PARTING_SHOT } },
            { SPECIES_URSHIFU_RAPID_STRIKE, ITEM_FOCUS_SASH, 0, NATURE_ADAMANT, TYPE_WATER, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_SURGING_STRIKES, MOVE_CLOSE_COMBAT, MOVE_AQUA_JET, MOVE_PROTECT } },
        },
    },
    [6] = {
        .id = 6,
        .nameUtf8 = "スノウ＆サイコ",
        .themeUtf8 = "雪ベール＋サイコフィールドの二軸構築",
        .restrictedPolicy = CUSTOM_RESTRICTED_NONE,
        .unlockFlagBit = 0,
        .members = {
            { SPECIES_NINETALES_ALOLA, ITEM_LIGHT_CLAY, 2, NATURE_TIMID, TYPE_GHOST, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_AURORA_VEIL, MOVE_BLIZZARD, MOVE_FREEZE_DRY, MOVE_PROTECT } },
            { SPECIES_BAXCALIBUR, ITEM_LOADED_DICE, 0, NATURE_JOLLY, TYPE_POISON, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_ICICLE_SPEAR, MOVE_SCALE_SHOT, MOVE_GLAIVE_RUSH, MOVE_PROTECT } },
            { SPECIES_INDEEDEE_F, ITEM_PSYCHIC_SEED, 2, NATURE_BOLD, TYPE_FAIRY, FALSE, 0, FALSE, FALSE, { 32, 0, 20, 0, 14, 0 }, { MOVE_FOLLOW_ME, MOVE_HELPING_HAND, MOVE_TRICK_ROOM, MOVE_PSYCHIC } },
            { SPECIES_ARMAROUGE, ITEM_WEAKNESS_POLICY, 0, NATURE_QUIET, TYPE_GRASS, TRUE, 0, FALSE, FALSE, { 32, 0, 2, 32, 0, 0 }, { MOVE_EXPANDING_FORCE, MOVE_ARMOR_CANNON, MOVE_WIDE_GUARD, MOVE_TRICK_ROOM } },
            { SPECIES_URSALUNA_BLOODMOON, ITEM_LIFE_ORB, 0, NATURE_MODEST, TYPE_NORMAL, FALSE, 0, FALSE, FALSE, { 32, 0, 0, 32, 2, 0 }, { MOVE_BLOOD_MOON, MOVE_EARTH_POWER, MOVE_VACUUM_WAVE, MOVE_PROTECT } },
            { SPECIES_URSHIFU_SINGLE_STRIKE, ITEM_FOCUS_SASH, 0, NATURE_JOLLY, TYPE_DARK, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_WICKED_BLOW, MOVE_CLOSE_COMBAT, MOVE_SUCKER_PUNCH, MOVE_PROTECT } },
        },
    },
    [7] = {
        .id = 7,
        .nameUtf8 = "GS・ミライ＆白バド",
        .themeUtf8 = "ミライドン＋白バドの電気トリル構築",
        .restrictedPolicy = CUSTOM_RESTRICTED_MAX_2,
        .unlockFlagBit = 0,
        .members = {
            { SPECIES_MIRAIDON, ITEM_CHOICE_SPECS, 0, NATURE_TIMID, TYPE_ELECTRIC, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_ELECTRO_DRIFT, MOVE_DRACO_METEOR, MOVE_VOLT_SWITCH, MOVE_DAZZLING_GLEAM } },
            { SPECIES_CALYREX_ICE, ITEM_CLEAR_AMULET, 0, NATURE_BRAVE, TYPE_FIRE, TRUE, 0, FALSE, FALSE, { 32, 32, 0, 0, 2, 0 }, { MOVE_GLACIAL_LANCE, MOVE_HIGH_HORSEPOWER, MOVE_TRICK_ROOM, MOVE_PROTECT } },
            { SPECIES_IRON_HANDS, ITEM_ASSAULT_VEST, 0, NATURE_ADAMANT, TYPE_GRASS, FALSE, 0, FALSE, FALSE, { 32, 32, 0, 0, 2, 0 }, { MOVE_FAKE_OUT, MOVE_DRAIN_PUNCH, MOVE_WILD_CHARGE, MOVE_HEAVY_SLAM } },
            { SPECIES_FARIGIRAF, ITEM_ELECTRIC_SEED, 1, NATURE_BOLD, TYPE_FAIRY, FALSE, 0, FALSE, FALSE, { 32, 0, 18, 0, 16, 0 }, { MOVE_PSYCHIC, MOVE_HYPER_VOICE, MOVE_TRICK_ROOM, MOVE_HELPING_HAND } },
            { SPECIES_WHIMSICOTT, ITEM_FOCUS_SASH, 0, NATURE_TIMID, TYPE_GHOST, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_TAILWIND, MOVE_MOONBLAST, MOVE_ENCORE, MOVE_PROTECT } },
            { SPECIES_URSHIFU_RAPID_STRIKE, ITEM_CHOICE_SCARF, 0, NATURE_ADAMANT, TYPE_WATER, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_SURGING_STRIKES, MOVE_CLOSE_COMBAT, MOVE_U_TURN, MOVE_AQUA_JET } },
        },
    },
};

/* =========================================================================
 * Themed Opponent Pools (3 tiers x 10 unique trainers = 30 regular rosters)
 * ========================================================================= */

static const struct CustomColosseumOpponentDef sRegularOpponents[COLOSSEUM_TIER_COUNT][CUSTOM_COLOSSEUM_REGULAR_POOL_PER_TIER] =
{
    /* Tier 0: Standard (0 Restricted, 0 Mythical) — Gate / Sunset / Factory */
    [COLOSSEUM_TIER_STANDARD] = {
        {
            .nameUtf8 = "カスミ", .archetypeUtf8 = "雨ブリッツ", .gbaName = sRegName_Misty,
            .trainerClass = TRAINER_CLASS_LEADER_FRLG, .trainerPic = TRAINER_PIC_LEADER_MISTY_FRLG, .isLeader = FALSE,
            .aiStyle = CUSTOM_COLOSSEUM_AI_WEATHER_TERRAIN, .doublesCoreCount = 2,
            .members = {
                { SPECIES_PELIPPER, ITEM_FOCUS_SASH, 1, NATURE_MODEST, TYPE_GHOST, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_WEATHER_BALL, MOVE_HURRICANE, MOVE_TAILWIND, MOVE_WIDE_GUARD } },
                { SPECIES_ARCHALUDON, ITEM_ASSAULT_VEST, 0, NATURE_MODEST, TYPE_GRASS, FALSE, 0, FALSE, FALSE, { 32, 0, 0, 32, 2, 0 }, { MOVE_ELECTRO_SHOT, MOVE_DRACO_METEOR, MOVE_FLASH_CANNON, MOVE_BODY_PRESS } },
                { SPECIES_URSHIFU_RAPID_STRIKE, ITEM_CHOICE_SCARF, 0, NATURE_ADAMANT, TYPE_WATER, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_SURGING_STRIKES, MOVE_CLOSE_COMBAT, MOVE_U_TURN, MOVE_AQUA_JET } },
                { SPECIES_LANDORUS_THERIAN, ITEM_LIFE_ORB, 0, NATURE_JOLLY, TYPE_FLYING, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_EARTHQUAKE, MOVE_ROCK_SLIDE, MOVE_U_TURN, MOVE_PROTECT } },
                { SPECIES_AMOONGUSS, ITEM_ROCKY_HELMET, 2, NATURE_RELAXED, TYPE_WATER, TRUE, 0, FALSE, FALSE, { 32, 0, 20, 0, 14, 0 }, { MOVE_SPORE, MOVE_RAGE_POWDER, MOVE_POLLEN_PUFF, MOVE_PROTECT } },
                { SPECIES_TORNADUS_INCARNATE, ITEM_COVERT_CLOAK, 0, NATURE_TIMID, TYPE_DARK, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_BLEAKWIND_STORM, MOVE_TAILWIND, MOVE_RAIN_DANCE, MOVE_TAUNT } },
            },
        },
        {
            .nameUtf8 = "カツラ", .archetypeUtf8 = "晴れビート", .gbaName = sRegName_Blaine,
            .trainerClass = TRAINER_CLASS_LEADER_FRLG, .trainerPic = TRAINER_PIC_LEADER_BLAINE_FRLG, .isLeader = FALSE,
            .aiStyle = CUSTOM_COLOSSEUM_AI_WEATHER_TERRAIN, .doublesCoreCount = 2,
            .members = {
                { SPECIES_TORKOAL, ITEM_CHARCOAL, 1, NATURE_QUIET, TYPE_FIRE, TRUE, 0, FALSE, FALSE, { 32, 0, 2, 32, 0, 0 }, { MOVE_ERUPTION, MOVE_HEAT_WAVE, MOVE_SOLAR_BEAM, MOVE_PROTECT } },
                { SPECIES_FLUTTER_MANE, ITEM_CHOICE_SPECS, 0, NATURE_TIMID, TYPE_FAIRY, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_MOONBLAST, MOVE_SHADOW_BALL, MOVE_DAZZLING_GLEAM, MOVE_ICY_WIND } },
                { SPECIES_RAGING_BOLT, ITEM_ASSAULT_VEST, 0, NATURE_MODEST, TYPE_FAIRY, FALSE, 0, FALSE, FALSE, { 32, 0, 0, 32, 2, 0 }, { MOVE_THUNDERCLAP, MOVE_DRACO_METEOR, MOVE_THUNDERBOLT, MOVE_SNARL } },
                { SPECIES_INCINEROAR, ITEM_SITRUS_BERRY, 2, NATURE_CAREFUL, TYPE_GRASS, FALSE, 0, FALSE, FALSE, { 32, 2, 16, 0, 16, 0 }, { MOVE_FAKE_OUT, MOVE_FLARE_BLITZ, MOVE_KNOCK_OFF, MOVE_PARTING_SHOT } },
                { SPECIES_RILLABOOM, ITEM_MIRACLE_SEED, 2, NATURE_ADAMANT, TYPE_FIRE, FALSE, 0, FALSE, FALSE, { 32, 32, 0, 0, 2, 0 }, { MOVE_FAKE_OUT, MOVE_WOOD_HAMMER, MOVE_GRASSY_GLIDE, MOVE_HIGH_HORSEPOWER } },
                { SPECIES_DRAGONITE, ITEM_CHOICE_BAND, 2, NATURE_ADAMANT, TYPE_NORMAL, FALSE, 0, FALSE, FALSE, { 32, 32, 0, 0, 0, 2 }, { MOVE_EXTREME_SPEED, MOVE_OUTRAGE, MOVE_EARTHQUAKE, MOVE_IRON_HEAD } },
            },
        },
        {
            .nameUtf8 = "エリカ", .archetypeUtf8 = "トリックルーム", .gbaName = sRegName_Erika,
            .trainerClass = TRAINER_CLASS_LEADER_FRLG, .trainerPic = TRAINER_PIC_LEADER_ERIKA_FRLG, .isLeader = FALSE,
            .aiStyle = CUSTOM_COLOSSEUM_AI_TRICK_ROOM, .doublesCoreCount = 2,
            .members = {
                { SPECIES_CRESSELIA, ITEM_SAFETY_GOGGLES, 0, NATURE_SASSY, TYPE_FAIRY, TRUE, 0, FALSE, FALSE, { 32, 0, 18, 0, 16, 0 }, { MOVE_TRICK_ROOM, MOVE_LUNAR_BLESSING, MOVE_ICE_BEAM, MOVE_HELPING_HAND } },
                { SPECIES_URSALUNA, ITEM_FLAME_ORB, 0, NATURE_BRAVE, TYPE_GHOST, TRUE, 0, FALSE, FALSE, { 32, 32, 0, 0, 2, 0 }, { MOVE_FACADE, MOVE_HEADLONG_RUSH, MOVE_EARTHQUAKE, MOVE_PROTECT } },
                { SPECIES_HATTERENE, ITEM_LIFE_ORB, 2, NATURE_QUIET, TYPE_FIRE, TRUE, 0, FALSE, FALSE, { 32, 0, 2, 32, 0, 0 }, { MOVE_DAZZLING_GLEAM, MOVE_EXPANDING_FORCE, MOVE_TRICK_ROOM, MOVE_PROTECT } },
                { SPECIES_INCINEROAR, ITEM_SITRUS_BERRY, 2, NATURE_CAREFUL, TYPE_GRASS, FALSE, 0, FALSE, FALSE, { 32, 2, 16, 0, 16, 0 }, { MOVE_FAKE_OUT, MOVE_FLARE_BLITZ, MOVE_PARTING_SHOT, MOVE_KNOCK_OFF } },
                { SPECIES_AMOONGUSS, ITEM_ROCKY_HELMET, 2, NATURE_RELAXED, TYPE_WATER, TRUE, 0, FALSE, FALSE, { 32, 0, 20, 0, 14, 0 }, { MOVE_SPORE, MOVE_RAGE_POWDER, MOVE_POLLEN_PUFF, MOVE_CLEAR_SMOG } },
                { SPECIES_KINGAMBIT, ITEM_BLACK_GLASSES, 0, NATURE_BRAVE, TYPE_DARK, TRUE, 0, FALSE, FALSE, { 32, 32, 0, 0, 2, 0 }, { MOVE_KOWTOW_CLEAVE, MOVE_SUCKER_PUNCH, MOVE_IRON_HEAD, MOVE_PROTECT } },
            },
        },
        {
            .nameUtf8 = "カイ", .archetypeUtf8 = "追い風ハイパー攻め", .gbaName = sRegName_Kai,
            .trainerClass = TRAINER_CLASS_BLACK_BELT_FRLG, .trainerPic = TRAINER_PIC_BLACK_BELT_FRLG, .isLeader = FALSE,
            .aiStyle = CUSTOM_COLOSSEUM_AI_HYPER_OFFENSE, .doublesCoreCount = 2,
            .members = {
                { SPECIES_WHIMSICOTT, ITEM_FOCUS_SASH, 0, NATURE_TIMID, TYPE_GHOST, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_TAILWIND, MOVE_MOONBLAST, MOVE_ENCORE, MOVE_PROTECT } },
                { SPECIES_GHOLDENGO, ITEM_CHOICE_SPECS, 0, NATURE_MODEST, TYPE_STEEL, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_MAKE_IT_RAIN, MOVE_SHADOW_BALL, MOVE_THUNDERBOLT, MOVE_DAZZLING_GLEAM } },
                { SPECIES_CHIEN_PAO, ITEM_LIFE_ORB, 0, NATURE_JOLLY, TYPE_GHOST, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_ICICLE_CRASH, MOVE_SUCKER_PUNCH, MOVE_SACRED_SWORD, MOVE_PROTECT } },
                { SPECIES_OGERPON_WELLSPRING, ITEM_WELLSPRING_MASK, 0, NATURE_JOLLY, TYPE_WATER, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_IVY_CUDGEL, MOVE_HORN_LEECH, MOVE_FOLLOW_ME, MOVE_PROTECT } },
                { SPECIES_LANDORUS_THERIAN, ITEM_CHOICE_SCARF, 0, NATURE_ADAMANT, TYPE_FLYING, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_EARTHQUAKE, MOVE_ROCK_SLIDE, MOVE_U_TURN, MOVE_EARTH_POWER } },
                { SPECIES_IRON_HANDS, ITEM_ASSAULT_VEST, 0, NATURE_ADAMANT, TYPE_GRASS, FALSE, 0, FALSE, FALSE, { 32, 32, 0, 0, 2, 0 }, { MOVE_FAKE_OUT, MOVE_DRAIN_PUNCH, MOVE_WILD_CHARGE, MOVE_HEAVY_SLAM } },
            },
        },
        {
            .nameUtf8 = "ダンテ", .archetypeUtf8 = "砂＆鋼サイクル", .gbaName = sRegName_Dante,
            .trainerClass = TRAINER_CLASS_COOLTRAINER_FRLG, .trainerPic = TRAINER_PIC_COOLTRAINER_M_FRLG, .isLeader = FALSE,
            .aiStyle = CUSTOM_COLOSSEUM_AI_BULKY_CYCLE, .doublesCoreCount = 2,
            .members = {
                { SPECIES_TYRANITAR, ITEM_ASSAULT_VEST, 0, NATURE_ADAMANT, TYPE_FLYING, FALSE, 0, FALSE, FALSE, { 32, 32, 0, 0, 2, 0 }, { MOVE_ROCK_SLIDE, MOVE_KNOCK_OFF, MOVE_LOW_KICK, MOVE_IRON_HEAD } },
                { SPECIES_EXCADRILL, ITEM_FOCUS_SASH, 0, NATURE_ADAMANT, TYPE_GROUND, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_HIGH_HORSEPOWER, MOVE_IRON_HEAD, MOVE_ROCK_SLIDE, MOVE_PROTECT } },
                { SPECIES_SALAMENCE, ITEM_LIFE_ORB, 0, NATURE_TIMID, TYPE_STEEL, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_DRACO_METEOR, MOVE_HURRICANE, MOVE_HEAT_WAVE, MOVE_TAILWIND } },
                { SPECIES_ROTOM_WASH, ITEM_SITRUS_BERRY, 0, NATURE_CALM, TYPE_GRASS, FALSE, 0, FALSE, FALSE, { 32, 0, 12, 0, 22, 0 }, { MOVE_HYDRO_PUMP, MOVE_THUNDERBOLT, MOVE_WILL_O_WISP, MOVE_PROTECT } },
                { SPECIES_HEATRAN, ITEM_LEFTOVERS, 0, NATURE_MODEST, TYPE_GRASS, FALSE, 0, FALSE, FALSE, { 32, 0, 0, 32, 2, 0 }, { MOVE_HEAT_WAVE, MOVE_EARTH_POWER, MOVE_FLASH_CANNON, MOVE_PROTECT } },
                { SPECIES_AMOONGUSS, ITEM_ROCKY_HELMET, 2, NATURE_RELAXED, TYPE_WATER, TRUE, 0, FALSE, FALSE, { 32, 0, 20, 0, 14, 0 }, { MOVE_SPORE, MOVE_RAGE_POWDER, MOVE_POLLEN_PUFF, MOVE_PROTECT } },
            },
        },
        {
            .nameUtf8 = "ユキ", .archetypeUtf8 = "先制＆対面バランス", .gbaName = sRegName_Yuki,
            .trainerClass = TRAINER_CLASS_CRUSH_GIRL_FRLG, .trainerPic = TRAINER_PIC_CRUSH_GIRL_FRLG, .isLeader = FALSE,
            .aiStyle = CUSTOM_COLOSSEUM_AI_BALANCED, .doublesCoreCount = 1,
            .members = {
                { SPECIES_IRON_BUNDLE, ITEM_BOOSTER_ENERGY, 0, NATURE_TIMID, TYPE_GHOST, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_FREEZE_DRY, MOVE_HYDRO_PUMP, MOVE_ICY_WIND, MOVE_PROTECT } },
                { SPECIES_FARIGIRAF, ITEM_THROAT_SPRAY, 1, NATURE_MODEST, TYPE_FAIRY, FALSE, 0, FALSE, FALSE, { 32, 0, 2, 32, 0, 0 }, { MOVE_HYPER_VOICE, MOVE_PSYCHIC, MOVE_TRICK_ROOM, MOVE_HELPING_HAND } },
                { SPECIES_DRAGONITE, ITEM_CHOICE_BAND, 2, NATURE_ADAMANT, TYPE_NORMAL, FALSE, 0, FALSE, FALSE, { 32, 32, 0, 0, 0, 2 }, { MOVE_EXTREME_SPEED, MOVE_OUTRAGE, MOVE_EARTHQUAKE, MOVE_IRON_HEAD } },
                { SPECIES_KINGAMBIT, ITEM_ASSAULT_VEST, 0, NATURE_ADAMANT, TYPE_DARK, FALSE, 0, FALSE, FALSE, { 32, 32, 0, 0, 2, 0 }, { MOVE_KOWTOW_CLEAVE, MOVE_SUCKER_PUNCH, MOVE_IRON_HEAD, MOVE_LOW_KICK } },
                { SPECIES_INCINEROAR, ITEM_SITRUS_BERRY, 2, NATURE_CAREFUL, TYPE_GRASS, FALSE, 0, FALSE, FALSE, { 32, 2, 16, 0, 16, 0 }, { MOVE_FAKE_OUT, MOVE_FLARE_BLITZ, MOVE_KNOCK_OFF, MOVE_PARTING_SHOT } },
                { SPECIES_RILLABOOM, ITEM_CLEAR_AMULET, 2, NATURE_ADAMANT, TYPE_FIRE, FALSE, 0, FALSE, FALSE, { 32, 32, 0, 0, 2, 0 }, { MOVE_FAKE_OUT, MOVE_WOOD_HAMMER, MOVE_GRASSY_GLIDE, MOVE_PROTECT } },
            },
        },
        {
            .nameUtf8 = "ハルカ", .archetypeUtf8 = "雪＆オーロラベール", .gbaName = sRegName_Haruka,
            .trainerClass = TRAINER_CLASS_BEAUTY_FRLG, .trainerPic = TRAINER_PIC_BEAUTY_FRLG, .isLeader = FALSE,
            .aiStyle = CUSTOM_COLOSSEUM_AI_WEATHER_TERRAIN, .doublesCoreCount = 2,
            .members = {
                { SPECIES_NINETALES_ALOLA, ITEM_LIGHT_CLAY, 2, NATURE_TIMID, TYPE_GHOST, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_AURORA_VEIL, MOVE_BLIZZARD, MOVE_FREEZE_DRY, MOVE_PROTECT } },
                { SPECIES_BAXCALIBUR, ITEM_LOADED_DICE, 0, NATURE_JOLLY, TYPE_POISON, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_ICICLE_SPEAR, MOVE_SCALE_SHOT, MOVE_GLAIVE_RUSH, MOVE_PROTECT } },
                { SPECIES_IRON_BUNDLE, ITEM_BOOSTER_ENERGY, 0, NATURE_TIMID, TYPE_WATER, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_BLIZZARD, MOVE_HYDRO_PUMP, MOVE_ICY_WIND, MOVE_PROTECT } },
                { SPECIES_INCINEROAR, ITEM_SITRUS_BERRY, 2, NATURE_CAREFUL, TYPE_GRASS, FALSE, 0, FALSE, FALSE, { 32, 2, 16, 0, 16, 0 }, { MOVE_FAKE_OUT, MOVE_FLARE_BLITZ, MOVE_KNOCK_OFF, MOVE_PARTING_SHOT } },
                { SPECIES_RILLABOOM, ITEM_ASSAULT_VEST, 2, NATURE_ADAMANT, TYPE_FIRE, FALSE, 0, FALSE, FALSE, { 32, 32, 0, 0, 2, 0 }, { MOVE_FAKE_OUT, MOVE_WOOD_HAMMER, MOVE_GRASSY_GLIDE, MOVE_U_TURN } },
                { SPECIES_FLUTTER_MANE, ITEM_FOCUS_SASH, 0, NATURE_TIMID, TYPE_FAIRY, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_MOONBLAST, MOVE_SHADOW_BALL, MOVE_DAZZLING_GLEAM, MOVE_PROTECT } },
            },
        },
        {
            .nameUtf8 = "リク", .archetypeUtf8 = "サイコフィールド攻め", .gbaName = sRegName_Riku,
            .trainerClass = TRAINER_CLASS_PSYCHIC_FRLG, .trainerPic = TRAINER_PIC_PSYCHIC_M_FRLG, .isLeader = FALSE,
            .aiStyle = CUSTOM_COLOSSEUM_AI_TRICK_ROOM, .doublesCoreCount = 2,
            .members = {
                { SPECIES_INDEEDEE_F, ITEM_PSYCHIC_SEED, 2, NATURE_BOLD, TYPE_FAIRY, FALSE, 0, FALSE, FALSE, { 32, 0, 20, 0, 14, 0 }, { MOVE_FOLLOW_ME, MOVE_HELPING_HAND, MOVE_TRICK_ROOM, MOVE_PSYCHIC } },
                { SPECIES_ARMAROUGE, ITEM_WEAKNESS_POLICY, 0, NATURE_QUIET, TYPE_GRASS, TRUE, 0, FALSE, FALSE, { 32, 0, 2, 32, 0, 0 }, { MOVE_EXPANDING_FORCE, MOVE_ARMOR_CANNON, MOVE_WIDE_GUARD, MOVE_TRICK_ROOM } },
                { SPECIES_IRON_CROWN, ITEM_BOOSTER_ENERGY, 0, NATURE_TIMID, TYPE_WATER, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_TACHYON_CUTTER, MOVE_EXPANDING_FORCE, MOVE_FOCUS_BLAST, MOVE_PROTECT } },
                { SPECIES_TORKOAL, ITEM_CHARCOAL, 1, NATURE_QUIET, TYPE_FIRE, TRUE, 0, FALSE, FALSE, { 32, 0, 2, 32, 0, 0 }, { MOVE_ERUPTION, MOVE_HEAT_WAVE, MOVE_EARTH_POWER, MOVE_PROTECT } },
                { SPECIES_URSALUNA_BLOODMOON, ITEM_LIFE_ORB, 0, NATURE_MODEST, TYPE_NORMAL, FALSE, 0, FALSE, FALSE, { 32, 0, 0, 32, 2, 0 }, { MOVE_BLOOD_MOON, MOVE_EARTH_POWER, MOVE_VACUUM_WAVE, MOVE_PROTECT } },
                { SPECIES_URSHIFU_SINGLE_STRIKE, ITEM_FOCUS_SASH, 0, NATURE_JOLLY, TYPE_DARK, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_WICKED_BLOW, MOVE_CLOSE_COMBAT, MOVE_SUCKER_PUNCH, MOVE_PROTECT } },
            },
        },
        {
            .nameUtf8 = "アオイ", .archetypeUtf8 = "合体ヘイラッシャ軸", .gbaName = sRegName_Aoi,
            .trainerClass = TRAINER_CLASS_LADY_FRLG, .trainerPic = TRAINER_PIC_LADY_FRLG, .isLeader = FALSE,
            .aiStyle = CUSTOM_COLOSSEUM_AI_SETUP_SWEEP, .doublesCoreCount = 2,
            .members = {
                { SPECIES_DONDOZO, ITEM_LEFTOVERS, 0, NATURE_ADAMANT, TYPE_GRASS, FALSE, 0, FALSE, FALSE, { 32, 32, 0, 0, 2, 0 }, { MOVE_WAVE_CRASH, MOVE_ORDER_UP, MOVE_EARTHQUAKE, MOVE_PROTECT } },
                { SPECIES_TATSUGIRI, ITEM_CHOICE_SCARF, 0, NATURE_TIMID, TYPE_DRAGON, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_DRACO_METEOR, MOVE_MUDDY_WATER, MOVE_ICY_WIND, MOVE_PROTECT } },
                { SPECIES_GLIMMORA, ITEM_FOCUS_SASH, 0, NATURE_TIMID, TYPE_GRASS, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_MORTAL_SPIN, MOVE_SLUDGE_BOMB, MOVE_EARTH_POWER, MOVE_SPIKY_SHIELD } },
                { SPECIES_DRAGONITE, ITEM_CHOICE_BAND, 2, NATURE_ADAMANT, TYPE_NORMAL, FALSE, 0, FALSE, FALSE, { 32, 32, 0, 0, 0, 2 }, { MOVE_EXTREME_SPEED, MOVE_OUTRAGE, MOVE_EARTHQUAKE, MOVE_IRON_HEAD } },
                { SPECIES_CHIEN_PAO, ITEM_LIFE_ORB, 0, NATURE_JOLLY, TYPE_GHOST, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_ICICLE_CRASH, MOVE_SUCKER_PUNCH, MOVE_SACRED_SWORD, MOVE_PROTECT } },
                { SPECIES_FLUTTER_MANE, ITEM_BOOSTER_ENERGY, 0, NATURE_TIMID, TYPE_FAIRY, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_MOONBLAST, MOVE_SHADOW_BALL, MOVE_ICY_WIND, MOVE_PROTECT } },
            },
        },
        {
            .nameUtf8 = "シュン", .archetypeUtf8 = "壁＆積みサイクル", .gbaName = sRegName_Shun,
            .trainerClass = TRAINER_CLASS_GENTLEMAN_FRLG, .trainerPic = TRAINER_PIC_GENTLEMAN_FRLG, .isLeader = FALSE,
            .aiStyle = CUSTOM_COLOSSEUM_AI_SETUP_SWEEP, .doublesCoreCount = 2,
            .members = {
                { SPECIES_GRIMMSNARL, ITEM_LIGHT_CLAY, 0, NATURE_CAREFUL, TYPE_GHOST, FALSE, 0, FALSE, FALSE, { 32, 0, 16, 0, 18, 0 }, { MOVE_REFLECT, MOVE_LIGHT_SCREEN, MOVE_SPIRIT_BREAK, MOVE_PARTING_SHOT } },
                { SPECIES_ANNIHILAPE, ITEM_LEFTOVERS, 2, NATURE_CAREFUL, TYPE_FIRE, FALSE, 0, FALSE, FALSE, { 32, 2, 16, 0, 16, 0 }, { MOVE_RAGE_FIST, MOVE_DRAIN_PUNCH, MOVE_BULK_UP, MOVE_PROTECT } },
                { SPECIES_GHOLDENGO, ITEM_LIFE_ORB, 0, NATURE_MODEST, TYPE_DRAGON, FALSE, 0, FALSE, FALSE, { 32, 0, 0, 32, 2, 0 }, { MOVE_MAKE_IT_RAIN, MOVE_SHADOW_BALL, MOVE_NASTY_PLOT, MOVE_PROTECT } },
                { SPECIES_OGERPON_HEARTHFLAME, ITEM_HEARTHFLAME_MASK, 0, NATURE_JOLLY, TYPE_FIRE, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_IVY_CUDGEL, MOVE_WOOD_HAMMER, MOVE_FOLLOW_ME, MOVE_SPIKY_SHIELD } },
                { SPECIES_LANDORUS_THERIAN, ITEM_CHOICE_SCARF, 0, NATURE_ADAMANT, TYPE_FLYING, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_EARTHQUAKE, MOVE_ROCK_SLIDE, MOVE_U_TURN, MOVE_EARTH_POWER } },
                { SPECIES_RAGING_BOLT, ITEM_ASSAULT_VEST, 0, NATURE_MODEST, TYPE_FAIRY, FALSE, 0, FALSE, FALSE, { 32, 0, 0, 32, 2, 0 }, { MOVE_THUNDERCLAP, MOVE_DRACO_METEOR, MOVE_THUNDERBOLT, MOVE_SNARL } },
            },
        },
    },

    /* Tier 1: GS Cup (<= 2 Restricted, 0 Mythical) — Castle */
    [COLOSSEUM_TIER_GS] = {
        {
            .nameUtf8 = "カンナ", .archetypeUtf8 = "カイオーガ＆ザシアン雨", .gbaName = sGsName_Lorelei,
            .trainerClass = TRAINER_CLASS_ELITE_FOUR_FRLG, .trainerPic = TRAINER_PIC_ELITE_FOUR_LORELEI_FRLG, .isLeader = FALSE,
            .aiStyle = CUSTOM_COLOSSEUM_AI_WEATHER_TERRAIN, .doublesCoreCount = 2,
            .members = {
                { SPECIES_KYOGRE, ITEM_MYSTIC_WATER, 0, NATURE_MODEST, TYPE_GRASS, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_WATER_SPOUT, MOVE_ORIGIN_PULSE, MOVE_ICE_BEAM, MOVE_PROTECT } },
                { SPECIES_ZACIAN_CROWNED, ITEM_RUSTED_SWORD, 0, NATURE_JOLLY, TYPE_FAIRY, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_BEHEMOTH_BLADE, MOVE_PLAY_ROUGH, MOVE_SACRED_SWORD, MOVE_PROTECT } },
                { SPECIES_TORNADUS_INCARNATE, ITEM_COVERT_CLOAK, 0, NATURE_TIMID, TYPE_DARK, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_BLEAKWIND_STORM, MOVE_TAILWIND, MOVE_TAUNT, MOVE_PROTECT } },
                { SPECIES_INCINEROAR, ITEM_SITRUS_BERRY, 2, NATURE_CAREFUL, TYPE_GRASS, FALSE, 0, FALSE, FALSE, { 32, 2, 16, 0, 16, 0 }, { MOVE_FAKE_OUT, MOVE_FLARE_BLITZ, MOVE_KNOCK_OFF, MOVE_PARTING_SHOT } },
                { SPECIES_RILLABOOM, ITEM_ASSAULT_VEST, 2, NATURE_ADAMANT, TYPE_FIRE, FALSE, 0, FALSE, FALSE, { 32, 32, 0, 0, 2, 0 }, { MOVE_FAKE_OUT, MOVE_WOOD_HAMMER, MOVE_GRASSY_GLIDE, MOVE_U_TURN } },
                { SPECIES_AMOONGUSS, ITEM_ROCKY_HELMET, 2, NATURE_RELAXED, TYPE_WATER, TRUE, 0, FALSE, FALSE, { 32, 0, 20, 0, 14, 0 }, { MOVE_SPORE, MOVE_RAGE_POWDER, MOVE_POLLEN_PUFF, MOVE_PROTECT } },
            },
        },
        {
            .nameUtf8 = "ヴァンス", .archetypeUtf8 = "グラードン＆黒バド晴れ", .gbaName = sGsName_Vance,
            .trainerClass = TRAINER_CLASS_SCIENTIST_FRLG, .trainerPic = TRAINER_PIC_SCIENTIST_FRLG, .isLeader = FALSE,
            .aiStyle = CUSTOM_COLOSSEUM_AI_WEATHER_TERRAIN, .doublesCoreCount = 2,
            .members = {
                { SPECIES_GROUDON, ITEM_CLEAR_AMULET, 0, NATURE_ADAMANT, TYPE_FIRE, FALSE, 0, FALSE, FALSE, { 32, 32, 0, 0, 0, 2 }, { MOVE_PRECIPICE_BLADES, MOVE_HEAT_CRASH, MOVE_ROCK_SLIDE, MOVE_PROTECT } },
                { SPECIES_CALYREX_SHADOW, ITEM_FOCUS_SASH, 0, NATURE_TIMID, TYPE_GHOST, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_ASTRAL_BARRAGE, MOVE_PSYSHOCK, MOVE_NASTY_PLOT, MOVE_PROTECT } },
                { SPECIES_FLUTTER_MANE, ITEM_CHOICE_SPECS, 0, NATURE_TIMID, TYPE_FAIRY, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_MOONBLAST, MOVE_SHADOW_BALL, MOVE_DAZZLING_GLEAM, MOVE_ICY_WIND } },
                { SPECIES_RAGING_BOLT, ITEM_ASSAULT_VEST, 0, NATURE_MODEST, TYPE_FAIRY, FALSE, 0, FALSE, FALSE, { 32, 0, 0, 32, 2, 0 }, { MOVE_THUNDERCLAP, MOVE_DRACO_METEOR, MOVE_THUNDERBOLT, MOVE_SNARL } },
                { SPECIES_WHIMSICOTT, ITEM_COVERT_CLOAK, 0, NATURE_TIMID, TYPE_DARK, FALSE, 0, FALSE, FALSE, { 32, 0, 0, 2, 0, 32 }, { MOVE_TAILWIND, MOVE_MOONBLAST, MOVE_ENCORE, MOVE_HELPING_HAND } },
                { SPECIES_INCINEROAR, ITEM_SITRUS_BERRY, 2, NATURE_CAREFUL, TYPE_GRASS, FALSE, 0, FALSE, FALSE, { 32, 2, 16, 0, 16, 0 }, { MOVE_FAKE_OUT, MOVE_FLARE_BLITZ, MOVE_KNOCK_OFF, MOVE_PARTING_SHOT } },
            },
        },
        {
            .nameUtf8 = "アイリス", .archetypeUtf8 = "ミライドン＆白バド電気トリル", .gbaName = sGsName_Iris,
            .trainerClass = TRAINER_CLASS_PSYCHIC_FRLG, .trainerPic = TRAINER_PIC_PSYCHIC_F_FRLG, .isLeader = FALSE,
            .aiStyle = CUSTOM_COLOSSEUM_AI_TRICK_ROOM, .doublesCoreCount = 2,
            .members = {
                { SPECIES_MIRAIDON, ITEM_CHOICE_SPECS, 0, NATURE_TIMID, TYPE_ELECTRIC, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_ELECTRO_DRIFT, MOVE_DRACO_METEOR, MOVE_VOLT_SWITCH, MOVE_DAZZLING_GLEAM } },
                { SPECIES_CALYREX_ICE, ITEM_CLEAR_AMULET, 0, NATURE_BRAVE, TYPE_FIRE, TRUE, 0, FALSE, FALSE, { 32, 32, 0, 0, 2, 0 }, { MOVE_GLACIAL_LANCE, MOVE_HIGH_HORSEPOWER, MOVE_TRICK_ROOM, MOVE_PROTECT } },
                { SPECIES_IRON_HANDS, ITEM_ASSAULT_VEST, 0, NATURE_ADAMANT, TYPE_GRASS, FALSE, 0, FALSE, FALSE, { 32, 32, 0, 0, 2, 0 }, { MOVE_FAKE_OUT, MOVE_DRAIN_PUNCH, MOVE_WILD_CHARGE, MOVE_HEAVY_SLAM } },
                { SPECIES_FARIGIRAF, ITEM_ELECTRIC_SEED, 1, NATURE_BOLD, TYPE_FAIRY, FALSE, 0, FALSE, FALSE, { 32, 0, 18, 0, 16, 0 }, { MOVE_PSYCHIC, MOVE_HYPER_VOICE, MOVE_TRICK_ROOM, MOVE_HELPING_HAND } },
                { SPECIES_WHIMSICOTT, ITEM_FOCUS_SASH, 0, NATURE_TIMID, TYPE_GHOST, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_TAILWIND, MOVE_MOONBLAST, MOVE_ENCORE, MOVE_PROTECT } },
                { SPECIES_URSHIFU_RAPID_STRIKE, ITEM_CHOICE_SCARF, 0, NATURE_ADAMANT, TYPE_WATER, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_SURGING_STRIKES, MOVE_CLOSE_COMBAT, MOVE_U_TURN, MOVE_AQUA_JET } },
            },
        },
        {
            .nameUtf8 = "シバ", .archetypeUtf8 = "コライドン＆ルナアーラ攻め", .gbaName = sGsName_Bruno,
            .trainerClass = TRAINER_CLASS_ELITE_FOUR_FRLG, .trainerPic = TRAINER_PIC_ELITE_FOUR_BRUNO_FRLG, .isLeader = FALSE,
            .aiStyle = CUSTOM_COLOSSEUM_AI_HYPER_OFFENSE, .doublesCoreCount = 2,
            .members = {
                { SPECIES_KORAIDON, ITEM_LIFE_ORB, 0, NATURE_JOLLY, TYPE_FIRE, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_COLLISION_COURSE, MOVE_FLARE_BLITZ, MOVE_CLOSE_COMBAT, MOVE_PROTECT } },
                { SPECIES_LUNALA, ITEM_POWER_HERB, 0, NATURE_MODEST, TYPE_FAIRY, FALSE, 0, FALSE, FALSE, { 32, 0, 0, 32, 2, 0 }, { MOVE_MOONGEIST_BEAM, MOVE_DAZZLING_GLEAM, MOVE_WIDE_GUARD, MOVE_TRICK_ROOM } },
                { SPECIES_FLUTTER_MANE, ITEM_BOOSTER_ENERGY, 0, NATURE_TIMID, TYPE_FAIRY, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_MOONBLAST, MOVE_SHADOW_BALL, MOVE_ICY_WIND, MOVE_PROTECT } },
                { SPECIES_INCINEROAR, ITEM_SITRUS_BERRY, 2, NATURE_CAREFUL, TYPE_GRASS, FALSE, 0, FALSE, FALSE, { 32, 2, 16, 0, 16, 0 }, { MOVE_FAKE_OUT, MOVE_FLARE_BLITZ, MOVE_KNOCK_OFF, MOVE_PARTING_SHOT } },
                { SPECIES_RILLABOOM, ITEM_ASSAULT_VEST, 2, NATURE_ADAMANT, TYPE_FIRE, FALSE, 0, FALSE, FALSE, { 32, 32, 0, 0, 2, 0 }, { MOVE_FAKE_OUT, MOVE_WOOD_HAMMER, MOVE_GRASSY_GLIDE, MOVE_U_TURN } },
                { SPECIES_CHIEN_PAO, ITEM_FOCUS_SASH, 0, NATURE_JOLLY, TYPE_GHOST, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_ICICLE_CRASH, MOVE_SUCKER_PUNCH, MOVE_SACRED_SWORD, MOVE_PROTECT } },
            },
        },
        {
            .nameUtf8 = "テッサ", .archetypeUtf8 = "ザマゼンタ＆黒バド堅守", .gbaName = sGsName_Tessa,
            .trainerClass = TRAINER_CLASS_COOLTRAINER_FRLG, .trainerPic = TRAINER_PIC_COOLTRAINER_F_FRLG, .isLeader = FALSE,
            .aiStyle = CUSTOM_COLOSSEUM_AI_BULKY_CYCLE, .doublesCoreCount = 2,
            .members = {
                { SPECIES_ZAMAZENTA_CROWNED, ITEM_RUSTED_SHIELD, 0, NATURE_IMPISH, TYPE_GRASS, FALSE, 0, FALSE, FALSE, { 32, 0, 32, 0, 0, 2 }, { MOVE_BODY_PRESS, MOVE_HEAVY_SLAM, MOVE_WIDE_GUARD, MOVE_PROTECT } },
                { SPECIES_CALYREX_SHADOW, ITEM_LIFE_ORB, 0, NATURE_TIMID, TYPE_FAIRY, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_ASTRAL_BARRAGE, MOVE_PSYSHOCK, MOVE_DAZZLING_GLEAM, MOVE_PROTECT } },
                { SPECIES_PELIPPER, ITEM_FOCUS_SASH, 1, NATURE_MODEST, TYPE_GHOST, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_WEATHER_BALL, MOVE_HURRICANE, MOVE_TAILWIND, MOVE_PROTECT } },
                { SPECIES_URSHIFU_RAPID_STRIKE, ITEM_CHOICE_SCARF, 0, NATURE_ADAMANT, TYPE_WATER, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_SURGING_STRIKES, MOVE_CLOSE_COMBAT, MOVE_U_TURN, MOVE_AQUA_JET } },
                { SPECIES_AMOONGUSS, ITEM_ROCKY_HELMET, 2, NATURE_RELAXED, TYPE_WATER, TRUE, 0, FALSE, FALSE, { 32, 0, 20, 0, 14, 0 }, { MOVE_SPORE, MOVE_RAGE_POWDER, MOVE_POLLEN_PUFF, MOVE_PROTECT } },
                { SPECIES_RILLABOOM, ITEM_ASSAULT_VEST, 2, NATURE_ADAMANT, TYPE_FIRE, FALSE, 0, FALSE, FALSE, { 32, 32, 0, 0, 2, 0 }, { MOVE_FAKE_OUT, MOVE_WOOD_HAMMER, MOVE_GRASSY_GLIDE, MOVE_U_TURN } },
            },
        },
        {
            .nameUtf8 = "オリオン", .archetypeUtf8 = "テラパゴス＆白バド要塞", .gbaName = sGsName_Orion,
            .trainerClass = TRAINER_CLASS_PKMN_RANGER_FRLG, .trainerPic = TRAINER_PIC_POKEMON_RANGER_M_FRLG, .isLeader = FALSE,
            .aiStyle = CUSTOM_COLOSSEUM_AI_SETUP_SWEEP, .doublesCoreCount = 2,
            .members = {
                { SPECIES_TERAPAGOS, ITEM_LEFTOVERS, 0, NATURE_MODEST, TYPE_STELLAR, FALSE, 0, FALSE, FALSE, { 32, 0, 0, 32, 2, 0 }, { MOVE_TERA_STARSTORM, MOVE_EARTH_POWER, MOVE_CALM_MIND, MOVE_PROTECT } },
                { SPECIES_CALYREX_ICE, ITEM_CLEAR_AMULET, 0, NATURE_BRAVE, TYPE_WATER, TRUE, 0, FALSE, FALSE, { 32, 32, 0, 0, 2, 0 }, { MOVE_GLACIAL_LANCE, MOVE_HIGH_HORSEPOWER, MOVE_TRICK_ROOM, MOVE_PROTECT } },
                { SPECIES_INCINEROAR, ITEM_SITRUS_BERRY, 2, NATURE_CAREFUL, TYPE_GRASS, FALSE, 0, FALSE, FALSE, { 32, 2, 16, 0, 16, 0 }, { MOVE_FAKE_OUT, MOVE_FLARE_BLITZ, MOVE_KNOCK_OFF, MOVE_PARTING_SHOT } },
                { SPECIES_AMOONGUSS, ITEM_ROCKY_HELMET, 2, NATURE_RELAXED, TYPE_WATER, TRUE, 0, FALSE, FALSE, { 32, 0, 20, 0, 14, 0 }, { MOVE_SPORE, MOVE_RAGE_POWDER, MOVE_POLLEN_PUFF, MOVE_PROTECT } },
                { SPECIES_CRESSELIA, ITEM_SAFETY_GOGGLES, 0, NATURE_SASSY, TYPE_FAIRY, TRUE, 0, FALSE, FALSE, { 32, 0, 18, 0, 16, 0 }, { MOVE_TRICK_ROOM, MOVE_LUNAR_BLESSING, MOVE_ICE_BEAM, MOVE_HELPING_HAND } },
                { SPECIES_URSHIFU_SINGLE_STRIKE, ITEM_FOCUS_SASH, 0, NATURE_ADAMANT, TYPE_DARK, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_WICKED_BLOW, MOVE_CLOSE_COMBAT, MOVE_SUCKER_PUNCH, MOVE_PROTECT } },
            },
        },
        {
            .nameUtf8 = "カレン", .archetypeUtf8 = "ザシアン＆黒バド高速制圧", .gbaName = sGsName_Karen,
            .trainerClass = TRAINER_CLASS_AROMA_LADY_FRLG, .trainerPic = TRAINER_PIC_AROMA_LADY_FRLG, .isLeader = FALSE,
            .aiStyle = CUSTOM_COLOSSEUM_AI_HYPER_OFFENSE, .doublesCoreCount = 2,
            .members = {
                { SPECIES_ZACIAN_CROWNED, ITEM_RUSTED_SWORD, 0, NATURE_JOLLY, TYPE_FAIRY, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_BEHEMOTH_BLADE, MOVE_PLAY_ROUGH, MOVE_SACRED_SWORD, MOVE_PROTECT } },
                { SPECIES_CALYREX_SHADOW, ITEM_FOCUS_SASH, 0, NATURE_TIMID, TYPE_GHOST, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_ASTRAL_BARRAGE, MOVE_PSYSHOCK, MOVE_NASTY_PLOT, MOVE_PROTECT } },
                { SPECIES_TORNADUS_INCARNATE, ITEM_COVERT_CLOAK, 0, NATURE_TIMID, TYPE_DARK, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_BLEAKWIND_STORM, MOVE_TAILWIND, MOVE_TAUNT, MOVE_PROTECT } },
                { SPECIES_INDEEDEE_F, ITEM_PSYCHIC_SEED, 2, NATURE_BOLD, TYPE_FAIRY, FALSE, 0, FALSE, FALSE, { 32, 0, 20, 0, 14, 0 }, { MOVE_FOLLOW_ME, MOVE_HELPING_HAND, MOVE_TRICK_ROOM, MOVE_PSYCHIC } },
                { SPECIES_URSHIFU_RAPID_STRIKE, ITEM_CHOICE_SCARF, 0, NATURE_ADAMANT, TYPE_WATER, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_SURGING_STRIKES, MOVE_CLOSE_COMBAT, MOVE_U_TURN, MOVE_AQUA_JET } },
                { SPECIES_RAGING_BOLT, ITEM_ASSAULT_VEST, 0, NATURE_MODEST, TYPE_FAIRY, FALSE, 0, FALSE, FALSE, { 32, 0, 0, 32, 2, 0 }, { MOVE_THUNDERCLAP, MOVE_DRACO_METEOR, MOVE_THUNDERBOLT, MOVE_SNARL } },
            },
        },
        {
            .nameUtf8 = "マルコ", .archetypeUtf8 = "ルギア＆ムゲンダイナ要塞", .gbaName = sGsName_Marco,
            .trainerClass = TRAINER_CLASS_GENTLEMAN_FRLG, .trainerPic = TRAINER_PIC_GENTLEMAN_FRLG, .isLeader = FALSE,
            .aiStyle = CUSTOM_COLOSSEUM_AI_BULKY_CYCLE, .doublesCoreCount = 2,
            .members = {
                { SPECIES_LUGIA, ITEM_LEFTOVERS, 2, NATURE_BOLD, TYPE_FAIRY, FALSE, 0, FALSE, FALSE, { 32, 0, 20, 0, 14, 0 }, { MOVE_AEROBLAST, MOVE_EARTH_POWER, MOVE_CALM_MIND, MOVE_RECOVER } },
                { SPECIES_ETERNATUS, ITEM_LIFE_ORB, 0, NATURE_TIMID, TYPE_DRAGON, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_DYNAMAX_CANNON, MOVE_SLUDGE_BOMB, MOVE_FLAMETHROWER, MOVE_PROTECT } },
                { SPECIES_GRIMMSNARL, ITEM_LIGHT_CLAY, 0, NATURE_CAREFUL, TYPE_GHOST, FALSE, 0, FALSE, FALSE, { 32, 0, 16, 0, 18, 0 }, { MOVE_REFLECT, MOVE_LIGHT_SCREEN, MOVE_SPIRIT_BREAK, MOVE_PARTING_SHOT } },
                { SPECIES_INCINEROAR, ITEM_SITRUS_BERRY, 2, NATURE_CAREFUL, TYPE_GRASS, FALSE, 0, FALSE, FALSE, { 32, 2, 16, 0, 16, 0 }, { MOVE_FAKE_OUT, MOVE_FLARE_BLITZ, MOVE_KNOCK_OFF, MOVE_PARTING_SHOT } },
                { SPECIES_AMOONGUSS, ITEM_ROCKY_HELMET, 2, NATURE_RELAXED, TYPE_WATER, TRUE, 0, FALSE, FALSE, { 32, 0, 20, 0, 14, 0 }, { MOVE_SPORE, MOVE_RAGE_POWDER, MOVE_POLLEN_PUFF, MOVE_PROTECT } },
                { SPECIES_RILLABOOM, ITEM_ASSAULT_VEST, 2, NATURE_ADAMANT, TYPE_FIRE, FALSE, 0, FALSE, FALSE, { 32, 32, 0, 0, 2, 0 }, { MOVE_FAKE_OUT, MOVE_WOOD_HAMMER, MOVE_GRASSY_GLIDE, MOVE_U_TURN } },
            },
        },
        {
            .nameUtf8 = "セナ", .archetypeUtf8 = "コライドン＆白バド晴れトリル", .gbaName = sGsName_Sena,
            .trainerClass = TRAINER_CLASS_TEAM_ROCKET_FRLG, .trainerPic = TRAINER_PIC_ROCKET_GRUNT_F_FRLG, .isLeader = FALSE,
            .aiStyle = CUSTOM_COLOSSEUM_AI_TRICK_ROOM, .doublesCoreCount = 2,
            .members = {
                { SPECIES_KORAIDON, ITEM_CLEAR_AMULET, 0, NATURE_JOLLY, TYPE_FIRE, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_COLLISION_COURSE, MOVE_FLARE_BLITZ, MOVE_CLOSE_COMBAT, MOVE_PROTECT } },
                { SPECIES_CALYREX_ICE, ITEM_ASSAULT_VEST, 0, NATURE_BRAVE, TYPE_WATER, TRUE, 0, FALSE, FALSE, { 32, 32, 0, 0, 2, 0 }, { MOVE_GLACIAL_LANCE, MOVE_HIGH_HORSEPOWER, MOVE_CLOSE_COMBAT, MOVE_CRUNCH } },
                { SPECIES_INDEEDEE_F, ITEM_PSYCHIC_SEED, 2, NATURE_BOLD, TYPE_FAIRY, FALSE, 0, FALSE, FALSE, { 32, 0, 20, 0, 14, 0 }, { MOVE_FOLLOW_ME, MOVE_HELPING_HAND, MOVE_TRICK_ROOM, MOVE_PSYCHIC } },
                { SPECIES_CHI_YU, ITEM_CHOICE_SCARF, 0, NATURE_TIMID, TYPE_GHOST, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_HEAT_WAVE, MOVE_DARK_PULSE, MOVE_OVERHEAT, MOVE_SNARL } },
                { SPECIES_FLUTTER_MANE, ITEM_FOCUS_SASH, 0, NATURE_TIMID, TYPE_FAIRY, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_MOONBLAST, MOVE_SHADOW_BALL, MOVE_ICY_WIND, MOVE_PROTECT } },
                { SPECIES_TORKOAL, ITEM_CHARCOAL, 1, NATURE_QUIET, TYPE_FIRE, TRUE, 0, FALSE, FALSE, { 32, 0, 2, 32, 0, 0 }, { MOVE_ERUPTION, MOVE_HEAT_WAVE, MOVE_EARTH_POWER, MOVE_PROTECT } },
            },
        },
        {
            .nameUtf8 = "ヴィクトル", .archetypeUtf8 = "カイオーガ＆ミライドン雷雨", .gbaName = sGsName_Victor,
            .trainerClass = TRAINER_CLASS_TEAM_ROCKET_FRLG, .trainerPic = TRAINER_PIC_ROCKET_GRUNT_M_FRLG, .isLeader = FALSE,
            .aiStyle = CUSTOM_COLOSSEUM_AI_WEATHER_TERRAIN, .doublesCoreCount = 2,
            .members = {
                { SPECIES_KYOGRE, ITEM_MYSTIC_WATER, 0, NATURE_MODEST, TYPE_GRASS, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_WATER_SPOUT, MOVE_ORIGIN_PULSE, MOVE_THUNDER, MOVE_PROTECT } },
                { SPECIES_MIRAIDON, ITEM_CHOICE_SPECS, 0, NATURE_TIMID, TYPE_ELECTRIC, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_ELECTRO_DRIFT, MOVE_DRACO_METEOR, MOVE_VOLT_SWITCH, MOVE_DAZZLING_GLEAM } },
                { SPECIES_IRON_HANDS, ITEM_ASSAULT_VEST, 0, NATURE_ADAMANT, TYPE_GRASS, FALSE, 0, FALSE, FALSE, { 32, 32, 0, 0, 2, 0 }, { MOVE_FAKE_OUT, MOVE_DRAIN_PUNCH, MOVE_WILD_CHARGE, MOVE_HEAVY_SLAM } },
                { SPECIES_FARIGIRAF, ITEM_ELECTRIC_SEED, 1, NATURE_BOLD, TYPE_FAIRY, FALSE, 0, FALSE, FALSE, { 32, 0, 18, 0, 16, 0 }, { MOVE_PSYCHIC, MOVE_HYPER_VOICE, MOVE_TRICK_ROOM, MOVE_HELPING_HAND } },
                { SPECIES_TORNADUS_INCARNATE, ITEM_COVERT_CLOAK, 0, NATURE_TIMID, TYPE_DARK, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_BLEAKWIND_STORM, MOVE_TAILWIND, MOVE_RAIN_DANCE, MOVE_PROTECT } },
                { SPECIES_LANDORUS_THERIAN, ITEM_CHOICE_SCARF, 0, NATURE_ADAMANT, TYPE_FLYING, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_EARTHQUAKE, MOVE_ROCK_SLIDE, MOVE_U_TURN, MOVE_EARTH_POWER } },
            },
        },
    },

    /* Tier 2: Unrestricted All-Gimmicks — Starview */
    [COLOSSEUM_TIER_UNRESTRICTED] = {
        {
            .nameUtf8 = "ライラ", .archetypeUtf8 = "メガマンダ＆ミライドン", .gbaName = sUnrName_Lyra,
            .trainerClass = TRAINER_CLASS_PKMN_RANGER_FRLG, .trainerPic = TRAINER_PIC_POKEMON_RANGER_F_FRLG, .isLeader = FALSE,
            .aiStyle = CUSTOM_COLOSSEUM_AI_HYPER_OFFENSE, .doublesCoreCount = 2,
            .members = {
                { SPECIES_MIRAIDON, ITEM_CHOICE_SPECS, 0, NATURE_TIMID, TYPE_ELECTRIC, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_ELECTRO_DRIFT, MOVE_DRACO_METEOR, MOVE_VOLT_SWITCH, MOVE_DAZZLING_GLEAM } },
                { SPECIES_SALAMENCE, ITEM_SALAMENCITE, 0, NATURE_JOLLY, TYPE_FLYING, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_DOUBLE_EDGE, MOVE_EARTHQUAKE, MOVE_TAILWIND, MOVE_PROTECT } },
                { SPECIES_MAGEARNA, ITEM_SAFETY_GOGGLES, 0, NATURE_QUIET, TYPE_WATER, TRUE, 0, FALSE, FALSE, { 32, 0, 2, 32, 0, 0 }, { MOVE_FLEUR_CANNON, MOVE_DAZZLING_GLEAM, MOVE_TRICK_ROOM, MOVE_PROTECT } },
                { SPECIES_INCINEROAR, ITEM_SITRUS_BERRY, 2, NATURE_CAREFUL, TYPE_GRASS, FALSE, 0, FALSE, FALSE, { 32, 2, 16, 0, 16, 0 }, { MOVE_FAKE_OUT, MOVE_FLARE_BLITZ, MOVE_KNOCK_OFF, MOVE_PARTING_SHOT } },
                { SPECIES_AMOONGUSS, ITEM_ROCKY_HELMET, 2, NATURE_RELAXED, TYPE_WATER, TRUE, 0, FALSE, FALSE, { 32, 0, 20, 0, 14, 0 }, { MOVE_SPORE, MOVE_RAGE_POWDER, MOVE_POLLEN_PUFF, MOVE_PROTECT } },
                { SPECIES_URSHIFU_RAPID_STRIKE, ITEM_FOCUS_SASH, 0, NATURE_ADAMANT, TYPE_WATER, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_SURGING_STRIKES, MOVE_CLOSE_COMBAT, MOVE_AQUA_JET, MOVE_PROTECT } },
            },
        },
        {
            .nameUtf8 = "サイラス", .archetypeUtf8 = "メガグロス＆アルセウス雨", .gbaName = sUnrName_Cyrus,
            .trainerClass = TRAINER_CLASS_SCIENTIST_FRLG, .trainerPic = TRAINER_PIC_SCIENTIST_FRLG, .isLeader = FALSE,
            .aiStyle = CUSTOM_COLOSSEUM_AI_WEATHER_TERRAIN, .doublesCoreCount = 2,
            .members = {
                { SPECIES_KYOGRE, ITEM_MYSTIC_WATER, 0, NATURE_MODEST, TYPE_GRASS, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_WATER_SPOUT, MOVE_ORIGIN_PULSE, MOVE_ICE_BEAM, MOVE_PROTECT } },
                { SPECIES_METAGROSS, ITEM_METAGROSSITE, 0, NATURE_JOLLY, TYPE_STEEL, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_METEOR_MASH, MOVE_PSYCHIC_FANGS, MOVE_BULLET_PUNCH, MOVE_PROTECT } },
                { SPECIES_ARCEUS_FAIRY, ITEM_PIXIE_PLATE, 0, NATURE_TIMID, TYPE_FAIRY, FALSE, 0, FALSE, FALSE, { 32, 0, 0, 32, 0, 2 }, { MOVE_JUDGMENT, MOVE_EARTH_POWER, MOVE_RECOVER, MOVE_PROTECT } },
                { SPECIES_TORNADUS_INCARNATE, ITEM_COVERT_CLOAK, 0, NATURE_TIMID, TYPE_DARK, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_BLEAKWIND_STORM, MOVE_TAILWIND, MOVE_TAUNT, MOVE_PROTECT } },
                { SPECIES_RILLABOOM, ITEM_ASSAULT_VEST, 2, NATURE_ADAMANT, TYPE_FIRE, FALSE, 0, FALSE, FALSE, { 32, 32, 0, 0, 2, 0 }, { MOVE_FAKE_OUT, MOVE_WOOD_HAMMER, MOVE_GRASSY_GLIDE, MOVE_U_TURN } },
                { SPECIES_CHIEN_PAO, ITEM_FOCUS_SASH, 0, NATURE_JOLLY, TYPE_GHOST, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_ICICLE_CRASH, MOVE_SUCKER_PUNCH, MOVE_SACRED_SWORD, MOVE_PROTECT } },
            },
        },
        {
            .nameUtf8 = "ノヴァ", .archetypeUtf8 = "ウルトラネクロ＆マーシャドー", .gbaName = sUnrName_Nova,
            .trainerClass = TRAINER_CLASS_CHANNELER_FRLG, .trainerPic = TRAINER_PIC_CHANNELER_FRLG, .isLeader = FALSE,
            .aiStyle = CUSTOM_COLOSSEUM_AI_HYPER_OFFENSE, .doublesCoreCount = 2,
            .members = {
                { SPECIES_KORAIDON, ITEM_CLEAR_AMULET, 0, NATURE_JOLLY, TYPE_FIRE, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_COLLISION_COURSE, MOVE_FLARE_BLITZ, MOVE_CLOSE_COMBAT, MOVE_PROTECT } },
                { SPECIES_NECROZMA_DUSK_MANE, ITEM_ULTRANECROZIUM_Z, 0, NATURE_JOLLY, TYPE_DRAGON, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_PHOTON_GEYSER, MOVE_SUNSTEEL_STRIKE, MOVE_EARTHQUAKE, MOVE_PROTECT } },
                { SPECIES_MARSHADOW, ITEM_FOCUS_SASH, 0, NATURE_JOLLY, TYPE_GHOST, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_SPECTRAL_THIEF, MOVE_CLOSE_COMBAT, MOVE_SHADOW_SNEAK, MOVE_PROTECT } },
                { SPECIES_FLUTTER_MANE, ITEM_BOOSTER_ENERGY, 0, NATURE_TIMID, TYPE_FAIRY, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_MOONBLAST, MOVE_SHADOW_BALL, MOVE_ICY_WIND, MOVE_PROTECT } },
                { SPECIES_INCINEROAR, ITEM_SITRUS_BERRY, 2, NATURE_CAREFUL, TYPE_GRASS, FALSE, 0, FALSE, FALSE, { 32, 2, 16, 0, 16, 0 }, { MOVE_FAKE_OUT, MOVE_FLARE_BLITZ, MOVE_KNOCK_OFF, MOVE_PARTING_SHOT } },
                { SPECIES_AMOONGUSS, ITEM_ROCKY_HELMET, 2, NATURE_RELAXED, TYPE_WATER, TRUE, 0, FALSE, FALSE, { 32, 0, 20, 0, 14, 0 }, { MOVE_SPORE, MOVE_RAGE_POWDER, MOVE_POLLEN_PUFF, MOVE_PROTECT } },
            },
        },
        {
            .nameUtf8 = "アトラス", .archetypeUtf8 = "メガリザY＆ダークライ晴れ", .gbaName = sUnrName_Atlas,
            .trainerClass = TRAINER_CLASS_TAMER_FRLG, .trainerPic = TRAINER_PIC_TAMER_FRLG, .isLeader = FALSE,
            .aiStyle = CUSTOM_COLOSSEUM_AI_WEATHER_TERRAIN, .doublesCoreCount = 2,
            .members = {
                { SPECIES_GROUDON, ITEM_CLEAR_AMULET, 0, NATURE_ADAMANT, TYPE_FIRE, FALSE, 0, FALSE, FALSE, { 32, 32, 0, 0, 0, 2 }, { MOVE_PRECIPICE_BLADES, MOVE_HEAT_CRASH, MOVE_ROCK_SLIDE, MOVE_PROTECT } },
                { SPECIES_CHARIZARD, ITEM_CHARIZARDITE_Y, 0, NATURE_TIMID, TYPE_FIRE, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_HEAT_WAVE, MOVE_SOLAR_BEAM, MOVE_AIR_SLASH, MOVE_PROTECT } },
                { SPECIES_DARKRAI, ITEM_FOCUS_SASH, 0, NATURE_TIMID, TYPE_GHOST, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_DARK_PULSE, MOVE_ICE_BEAM, MOVE_SLUDGE_BOMB, MOVE_PROTECT } },
                { SPECIES_RAGING_BOLT, ITEM_ASSAULT_VEST, 0, NATURE_MODEST, TYPE_FAIRY, FALSE, 0, FALSE, FALSE, { 32, 0, 0, 32, 2, 0 }, { MOVE_THUNDERCLAP, MOVE_DRACO_METEOR, MOVE_THUNDERBOLT, MOVE_SNARL } },
                { SPECIES_WHIMSICOTT, ITEM_COVERT_CLOAK, 0, NATURE_TIMID, TYPE_DARK, FALSE, 0, FALSE, FALSE, { 32, 0, 0, 2, 0, 32 }, { MOVE_TAILWIND, MOVE_MOONBLAST, MOVE_ENCORE, MOVE_HELPING_HAND } },
                { SPECIES_URSHIFU_SINGLE_STRIKE, ITEM_CHOICE_BAND, 0, NATURE_JOLLY, TYPE_DARK, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_WICKED_BLOW, MOVE_CLOSE_COMBAT, MOVE_SUCKER_PUNCH, MOVE_U_TURN } },
            },
        },
        {
            .nameUtf8 = "ベガ", .archetypeUtf8 = "メガレック＆黒バド超火力", .gbaName = sUnrName_Vega,
            .trainerClass = TRAINER_CLASS_RIVAL_EARLY_FRLG, .trainerPic = TRAINER_PIC_RIVAL_EARLY_FRLG, .isLeader = FALSE,
            .aiStyle = CUSTOM_COLOSSEUM_AI_HYPER_OFFENSE, .doublesCoreCount = 2,
            .members = {
                { SPECIES_RAYQUAZA, ITEM_LIFE_ORB, 0, NATURE_JOLLY, TYPE_NORMAL, FALSE, 10, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_DRAGON_ASCENT, MOVE_EXTREME_SPEED, MOVE_V_CREATE, MOVE_PROTECT } },
                { SPECIES_CALYREX_SHADOW, ITEM_FOCUS_SASH, 0, NATURE_TIMID, TYPE_GHOST, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_ASTRAL_BARRAGE, MOVE_PSYSHOCK, MOVE_NASTY_PLOT, MOVE_PROTECT } },
                { SPECIES_MAGEARNA, ITEM_LEFTOVERS, 0, NATURE_MODEST, TYPE_WATER, FALSE, 0, FALSE, FALSE, { 32, 0, 0, 32, 2, 0 }, { MOVE_FLEUR_CANNON, MOVE_DAZZLING_GLEAM, MOVE_CALM_MIND, MOVE_PROTECT } },
                { SPECIES_INCINEROAR, ITEM_SITRUS_BERRY, 2, NATURE_CAREFUL, TYPE_GRASS, FALSE, 0, FALSE, FALSE, { 32, 2, 16, 0, 16, 0 }, { MOVE_FAKE_OUT, MOVE_FLARE_BLITZ, MOVE_KNOCK_OFF, MOVE_PARTING_SHOT } },
                { SPECIES_RILLABOOM, ITEM_ASSAULT_VEST, 2, NATURE_ADAMANT, TYPE_FIRE, FALSE, 0, FALSE, FALSE, { 32, 32, 0, 0, 2, 0 }, { MOVE_FAKE_OUT, MOVE_WOOD_HAMMER, MOVE_GRASSY_GLIDE, MOVE_U_TURN } },
                { SPECIES_IRON_HANDS, ITEM_SAFETY_GOGGLES, 0, NATURE_ADAMANT, TYPE_GRASS, FALSE, 0, FALSE, FALSE, { 32, 32, 0, 0, 2, 0 }, { MOVE_FAKE_OUT, MOVE_DRAIN_PUNCH, MOVE_WILD_CHARGE, MOVE_PROTECT } },
            },
        },
        {
            .nameUtf8 = "ゼニス", .archetypeUtf8 = "キョダイリザ＆ザシアン", .gbaName = sUnrName_Zenith,
            .trainerClass = TRAINER_CLASS_COOLTRAINER_FRLG, .trainerPic = TRAINER_PIC_COOLTRAINER_M_FRLG, .isLeader = FALSE,
            .aiStyle = CUSTOM_COLOSSEUM_AI_TRICK_ROOM, .doublesCoreCount = 2,
            .members = {
                { SPECIES_ZACIAN_CROWNED, ITEM_RUSTED_SWORD, 0, NATURE_JOLLY, TYPE_FAIRY, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_BEHEMOTH_BLADE, MOVE_PLAY_ROUGH, MOVE_SACRED_SWORD, MOVE_PROTECT } },
                { SPECIES_CHARIZARD, ITEM_LIFE_ORB, 2, NATURE_TIMID, TYPE_FIRE, FALSE, 10, TRUE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_HEAT_WAVE, MOVE_AIR_SLASH, MOVE_SCORCHING_SANDS, MOVE_PROTECT } },
                { SPECIES_ARCEUS_FAIRY, ITEM_PIXIE_PLATE, 0, NATURE_MODEST, TYPE_FAIRY, FALSE, 0, FALSE, FALSE, { 32, 0, 0, 32, 2, 0 }, { MOVE_JUDGMENT, MOVE_EARTH_POWER, MOVE_RECOVER, MOVE_PROTECT } },
                { SPECIES_CALYREX_ICE, ITEM_CLEAR_AMULET, 0, NATURE_BRAVE, TYPE_WATER, TRUE, 0, FALSE, FALSE, { 32, 32, 0, 0, 2, 0 }, { MOVE_GLACIAL_LANCE, MOVE_HIGH_HORSEPOWER, MOVE_TRICK_ROOM, MOVE_PROTECT } },
                { SPECIES_FARIGIRAF, ITEM_SITRUS_BERRY, 1, NATURE_BOLD, TYPE_FAIRY, FALSE, 0, FALSE, FALSE, { 32, 0, 18, 0, 16, 0 }, { MOVE_PSYCHIC, MOVE_HYPER_VOICE, MOVE_TRICK_ROOM, MOVE_HELPING_HAND } },
                { SPECIES_AMOONGUSS, ITEM_ROCKY_HELMET, 2, NATURE_RELAXED, TYPE_WATER, TRUE, 0, FALSE, FALSE, { 32, 0, 20, 0, 14, 0 }, { MOVE_SPORE, MOVE_RAGE_POWDER, MOVE_POLLEN_PUFF, MOVE_PROTECT } },
            },
        },
        {
            .nameUtf8 = "キクコ", .archetypeUtf8 = "メガゲンガー＆黒バド霊撃", .gbaName = sUnrName_Agatha,
            .trainerClass = TRAINER_CLASS_ELITE_FOUR_FRLG, .trainerPic = TRAINER_PIC_ELITE_FOUR_AGATHA_FRLG, .isLeader = FALSE,
            .aiStyle = CUSTOM_COLOSSEUM_AI_HYPER_OFFENSE, .doublesCoreCount = 2,
            .members = {
                { SPECIES_GENGAR, ITEM_GENGARITE, 0, NATURE_TIMID, TYPE_GHOST, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_SHADOW_BALL, MOVE_SLUDGE_BOMB, MOVE_ICY_WIND, MOVE_PROTECT } },
                { SPECIES_CALYREX_SHADOW, ITEM_FOCUS_SASH, 0, NATURE_TIMID, TYPE_FAIRY, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_ASTRAL_BARRAGE, MOVE_PSYSHOCK, MOVE_DAZZLING_GLEAM, MOVE_PROTECT } },
                { SPECIES_MARSHADOW, ITEM_LIFE_ORB, 0, NATURE_JOLLY, TYPE_GHOST, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_SPECTRAL_THIEF, MOVE_CLOSE_COMBAT, MOVE_SHADOW_SNEAK, MOVE_PROTECT } },
                { SPECIES_INDEEDEE_F, ITEM_PSYCHIC_SEED, 2, NATURE_BOLD, TYPE_FAIRY, FALSE, 0, FALSE, FALSE, { 32, 0, 20, 0, 14, 0 }, { MOVE_FOLLOW_ME, MOVE_HELPING_HAND, MOVE_TRICK_ROOM, MOVE_PSYCHIC } },
                { SPECIES_URSHIFU_RAPID_STRIKE, ITEM_CHOICE_SCARF, 0, NATURE_ADAMANT, TYPE_WATER, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_SURGING_STRIKES, MOVE_CLOSE_COMBAT, MOVE_U_TURN, MOVE_AQUA_JET } },
                { SPECIES_INCINEROAR, ITEM_SITRUS_BERRY, 2, NATURE_CAREFUL, TYPE_GRASS, FALSE, 0, FALSE, FALSE, { 32, 2, 16, 0, 16, 0 }, { MOVE_FAKE_OUT, MOVE_FLARE_BLITZ, MOVE_KNOCK_OFF, MOVE_PARTING_SHOT } },
            },
        },
        {
            .nameUtf8 = "クロード", .archetypeUtf8 = "メガルカリオ＆キョダイラプラス", .gbaName = sUnrName_Claude,
            .trainerClass = TRAINER_CLASS_BLACK_BELT_FRLG, .trainerPic = TRAINER_PIC_BLACK_BELT_FRLG, .isLeader = FALSE,
            .aiStyle = CUSTOM_COLOSSEUM_AI_BULKY_CYCLE, .doublesCoreCount = 2,
            .members = {
                { SPECIES_LUCARIO, ITEM_LUCARIONITE, 1, NATURE_JOLLY, TYPE_FIGHTING, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_CLOSE_COMBAT, MOVE_METEOR_MASH, MOVE_BULLET_PUNCH, MOVE_PROTECT } },
                { SPECIES_LAPRAS, ITEM_LIGHT_CLAY, 0, NATURE_MODEST, TYPE_WATER, FALSE, 10, TRUE, FALSE, { 32, 0, 0, 32, 2, 0 }, { MOVE_FREEZE_DRY, MOVE_HYDRO_PUMP, MOVE_THUNDER, MOVE_PROTECT } },
                { SPECIES_ZACIAN_CROWNED, ITEM_RUSTED_SWORD, 0, NATURE_JOLLY, TYPE_FAIRY, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_BEHEMOTH_BLADE, MOVE_PLAY_ROUGH, MOVE_SACRED_SWORD, MOVE_PROTECT } },
                { SPECIES_MIRAIDON, ITEM_CHOICE_SPECS, 0, NATURE_TIMID, TYPE_ELECTRIC, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_ELECTRO_DRIFT, MOVE_DRACO_METEOR, MOVE_VOLT_SWITCH, MOVE_DAZZLING_GLEAM } },
                { SPECIES_RILLABOOM, ITEM_ASSAULT_VEST, 2, NATURE_ADAMANT, TYPE_FIRE, FALSE, 0, FALSE, FALSE, { 32, 32, 0, 0, 2, 0 }, { MOVE_FAKE_OUT, MOVE_WOOD_HAMMER, MOVE_GRASSY_GLIDE, MOVE_U_TURN } },
                { SPECIES_INCINEROAR, ITEM_SITRUS_BERRY, 2, NATURE_CAREFUL, TYPE_GRASS, FALSE, 0, FALSE, FALSE, { 32, 2, 16, 0, 16, 0 }, { MOVE_FAKE_OUT, MOVE_FLARE_BLITZ, MOVE_KNOCK_OFF, MOVE_PARTING_SHOT } },
            },
        },
        {
            .nameUtf8 = "リーフ", .archetypeUtf8 = "メガサナ＆ゼルネアス妖精", .gbaName = sUnrName_Leaf,
            .trainerClass = TRAINER_CLASS_PLAYER_FRLG, .trainerPic = TRAINER_PIC_LEAF, .isLeader = FALSE,
            .aiStyle = CUSTOM_COLOSSEUM_AI_SETUP_SWEEP, .doublesCoreCount = 2,
            .members = {
                { SPECIES_XERNEAS, ITEM_POWER_HERB, 0, NATURE_MODEST, TYPE_FAIRY, FALSE, 0, FALSE, FALSE, { 32, 0, 0, 32, 2, 0 }, { MOVE_GEOMANCY, MOVE_MOONBLAST, MOVE_DAZZLING_GLEAM, MOVE_PROTECT } },
                { SPECIES_GARDEVOIR, ITEM_GARDEVOIRITE, 1, NATURE_TIMID, TYPE_FAIRY, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_HYPER_VOICE, MOVE_PSYCHIC, MOVE_TRICK_ROOM, MOVE_PROTECT } },
                { SPECIES_MAGEARNA, ITEM_LEFTOVERS, 0, NATURE_MODEST, TYPE_WATER, FALSE, 0, FALSE, FALSE, { 32, 0, 0, 32, 2, 0 }, { MOVE_FLEUR_CANNON, MOVE_DAZZLING_GLEAM, MOVE_CALM_MIND, MOVE_PROTECT } },
                { SPECIES_INCINEROAR, ITEM_SITRUS_BERRY, 2, NATURE_CAREFUL, TYPE_GRASS, FALSE, 0, FALSE, FALSE, { 32, 2, 16, 0, 16, 0 }, { MOVE_FAKE_OUT, MOVE_FLARE_BLITZ, MOVE_KNOCK_OFF, MOVE_PARTING_SHOT } },
                { SPECIES_AMOONGUSS, ITEM_ROCKY_HELMET, 2, NATURE_RELAXED, TYPE_WATER, TRUE, 0, FALSE, FALSE, { 32, 0, 20, 0, 14, 0 }, { MOVE_SPORE, MOVE_RAGE_POWDER, MOVE_POLLEN_PUFF, MOVE_PROTECT } },
                { SPECIES_LANDORUS_THERIAN, ITEM_CHOICE_SCARF, 0, NATURE_ADAMANT, TYPE_FLYING, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_EARTHQUAKE, MOVE_ROCK_SLIDE, MOVE_U_TURN, MOVE_EARTH_POWER } },
            },
        },
        {
            .nameUtf8 = "オーキド", .archetypeUtf8 = "イベルタル＆メガミュウツーY", .gbaName = sUnrName_Oak,
            .trainerClass = TRAINER_CLASS_PKMN_PROF_FRLG, .trainerPic = TRAINER_PIC_PROFESSOR_OAK_FRLG, .isLeader = FALSE,
            .aiStyle = CUSTOM_COLOSSEUM_AI_HYPER_OFFENSE, .doublesCoreCount = 2,
            .members = {
                { SPECIES_YVELTAL, ITEM_LIFE_ORB, 0, NATURE_TIMID, TYPE_DARK, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_OBLIVION_WING, MOVE_DARK_PULSE, MOVE_SUCKER_PUNCH, MOVE_PROTECT } },
                { SPECIES_MEWTWO, ITEM_MEWTWONITE_Y, 0, NATURE_TIMID, TYPE_PSYCHIC, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_PSYSTRIKE, MOVE_AURA_SPHERE, MOVE_ICE_BEAM, MOVE_PROTECT } },
                { SPECIES_CINDERACE, ITEM_EXPERT_BELT, 2, NATURE_JOLLY, TYPE_FIRE, FALSE, 10, TRUE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_PYRO_BALL, MOVE_HIGH_JUMP_KICK, MOVE_SUCKER_PUNCH, MOVE_PROTECT } },
                { SPECIES_NECROZMA_DUSK_MANE, ITEM_ULTRANECROZIUM_Z, 0, NATURE_JOLLY, TYPE_DRAGON, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_PHOTON_GEYSER, MOVE_SUNSTEEL_STRIKE, MOVE_EARTHQUAKE, MOVE_PROTECT } },
                { SPECIES_GRIMMSNARL, ITEM_LIGHT_CLAY, 0, NATURE_CAREFUL, TYPE_GHOST, FALSE, 0, FALSE, FALSE, { 32, 0, 16, 0, 18, 0 }, { MOVE_REFLECT, MOVE_LIGHT_SCREEN, MOVE_SPIRIT_BREAK, MOVE_PARTING_SHOT } },
                { SPECIES_URSHIFU_SINGLE_STRIKE, ITEM_FOCUS_SASH, 0, NATURE_JOLLY, TYPE_DARK, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_WICKED_BLOW, MOVE_CLOSE_COMBAT, MOVE_SUCKER_PUNCH, MOVE_PROTECT } },
            },
        },
    },
};

/* =========================================================================
 * Dedicated Colosseum Leader Rosters (5 Standard + 5 Master = 10 Leaders)
 * ========================================================================= */

static const struct CustomColosseumOpponentDef sLeaderOpponents[CUSTOM_COLOSSEUM_COUNT] =
{
    [CUSTOM_COLOSSEUM_GATE] = {
        .nameUtf8 = "グリーン", .archetypeUtf8 = "ゲートリーダー・王道バランス", .gbaName = sLeaderName_Green,
        .trainerClass = TRAINER_CLASS_RIVAL_LATE_FRLG, .trainerPic = TRAINER_PIC_CHAMPION_RIVAL_FRLG, .isLeader = TRUE,
        .aiStyle = CUSTOM_COLOSSEUM_AI_BALANCED, .doublesCoreCount = 2,
        .members = {
            { SPECIES_INCINEROAR, ITEM_SITRUS_BERRY, 2, NATURE_CAREFUL, TYPE_GRASS, FALSE, 0, FALSE, FALSE, { 32, 2, 16, 0, 16, 0 }, { MOVE_FAKE_OUT, MOVE_FLARE_BLITZ, MOVE_KNOCK_OFF, MOVE_PARTING_SHOT } },
            { SPECIES_RILLABOOM, ITEM_ASSAULT_VEST, 2, NATURE_ADAMANT, TYPE_FIRE, FALSE, 0, FALSE, FALSE, { 32, 32, 0, 0, 2, 0 }, { MOVE_FAKE_OUT, MOVE_WOOD_HAMMER, MOVE_GRASSY_GLIDE, MOVE_U_TURN } },
            { SPECIES_FLUTTER_MANE, ITEM_BOOSTER_ENERGY, 0, NATURE_TIMID, TYPE_FAIRY, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_MOONBLAST, MOVE_SHADOW_BALL, MOVE_ICY_WIND, MOVE_PROTECT } },
            { SPECIES_URSHIFU_RAPID_STRIKE, ITEM_FOCUS_SASH, 0, NATURE_ADAMANT, TYPE_WATER, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_SURGING_STRIKES, MOVE_CLOSE_COMBAT, MOVE_AQUA_JET, MOVE_PROTECT } },
            { SPECIES_GHOLDENGO, ITEM_CHOICE_SPECS, 0, NATURE_TIMID, TYPE_STEEL, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_MAKE_IT_RAIN, MOVE_SHADOW_BALL, MOVE_THUNDERBOLT, MOVE_DAZZLING_GLEAM } },
            { SPECIES_DRAGONITE, ITEM_CHOICE_BAND, 2, NATURE_ADAMANT, TYPE_NORMAL, FALSE, 0, FALSE, FALSE, { 32, 32, 0, 0, 0, 2 }, { MOVE_EXTREME_SPEED, MOVE_OUTRAGE, MOVE_EARTHQUAKE, MOVE_IRON_HEAD } },
        },
    },
    [CUSTOM_COLOSSEUM_SUNSET] = {
        .nameUtf8 = "タケシ", .archetypeUtf8 = "サンセットリーダー・純戦術サイクル", .gbaName = sLeaderName_Brock,
        .trainerClass = TRAINER_CLASS_LEADER_FRLG, .trainerPic = TRAINER_PIC_LEADER_BROCK_FRLG, .isLeader = TRUE,
        .aiStyle = CUSTOM_COLOSSEUM_AI_BULKY_CYCLE, .doublesCoreCount = 2,
        .members = {
            { SPECIES_TYRANITAR, ITEM_ASSAULT_VEST, 0, NATURE_ADAMANT, TYPE_ROCK, FALSE, 0, FALSE, FALSE, { 32, 32, 0, 0, 2, 0 }, { MOVE_ROCK_SLIDE, MOVE_KNOCK_OFF, MOVE_LOW_KICK, MOVE_IRON_HEAD } },
            { SPECIES_GARCHOMP, ITEM_LIFE_ORB, 2, NATURE_JOLLY, TYPE_GROUND, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_EARTHQUAKE, MOVE_ROCK_SLIDE, MOVE_OUTRAGE, MOVE_PROTECT } },
            { SPECIES_HEATRAN, ITEM_LEFTOVERS, 0, NATURE_MODEST, TYPE_FIRE, FALSE, 0, FALSE, FALSE, { 32, 0, 0, 32, 2, 0 }, { MOVE_HEAT_WAVE, MOVE_EARTH_POWER, MOVE_FLASH_CANNON, MOVE_PROTECT } },
            { SPECIES_ROTOM_WASH, ITEM_SITRUS_BERRY, 0, NATURE_CALM, TYPE_WATER, FALSE, 0, FALSE, FALSE, { 32, 0, 12, 0, 22, 0 }, { MOVE_HYDRO_PUMP, MOVE_THUNDERBOLT, MOVE_WILL_O_WISP, MOVE_PROTECT } },
            { SPECIES_SCIZOR, ITEM_CHOICE_BAND, 1, NATURE_ADAMANT, TYPE_STEEL, FALSE, 0, FALSE, FALSE, { 32, 32, 0, 0, 2, 0 }, { MOVE_BULLET_PUNCH, MOVE_U_TURN, MOVE_CLOSE_COMBAT, MOVE_KNOCK_OFF } },
            { SPECIES_ZAPDOS, ITEM_ROCKY_HELMET, 2, NATURE_TIMID, TYPE_ELECTRIC, FALSE, 0, FALSE, FALSE, { 32, 0, 0, 2, 0, 32 }, { MOVE_THUNDERBOLT, MOVE_HURRICANE, MOVE_TAILWIND, MOVE_ROOST } },
        },
    },
    [CUSTOM_COLOSSEUM_FACTORY] = {
        .nameUtf8 = "サカキ", .archetypeUtf8 = "ファクトリーリーダー・対応力特化", .gbaName = sLeaderName_Giovanni,
        .trainerClass = TRAINER_CLASS_BOSS_FRLG, .trainerPic = TRAINER_PIC_LEADER_GIOVANNI_FRLG, .isLeader = TRUE,
        .rosterPolicy = CUSTOM_COLOSSEUM_ROSTER_FIXED,
        .aiStyle = CUSTOM_COLOSSEUM_AI_BALANCED, .doublesCoreCount = 2,
        .members = {
            { SPECIES_LANDORUS_THERIAN, ITEM_CHOICE_SCARF, 0, NATURE_ADAMANT, TYPE_FLYING, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_EARTHQUAKE, MOVE_ROCK_SLIDE, MOVE_U_TURN, MOVE_EARTH_POWER } },
            { SPECIES_CHIEN_PAO, ITEM_FOCUS_SASH, 0, NATURE_JOLLY, TYPE_GHOST, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_ICICLE_CRASH, MOVE_SUCKER_PUNCH, MOVE_SACRED_SWORD, MOVE_PROTECT } },
            { SPECIES_OGERPON_WELLSPRING, ITEM_WELLSPRING_MASK, 0, NATURE_JOLLY, TYPE_WATER, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_IVY_CUDGEL, MOVE_HORN_LEECH, MOVE_FOLLOW_ME, MOVE_PROTECT } },
            { SPECIES_KINGAMBIT, ITEM_ASSAULT_VEST, 0, NATURE_ADAMANT, TYPE_DARK, FALSE, 0, FALSE, FALSE, { 32, 32, 0, 0, 2, 0 }, { MOVE_KOWTOW_CLEAVE, MOVE_SUCKER_PUNCH, MOVE_IRON_HEAD, MOVE_LOW_KICK } },
            { SPECIES_AMOONGUSS, ITEM_ROCKY_HELMET, 2, NATURE_RELAXED, TYPE_WATER, TRUE, 0, FALSE, FALSE, { 32, 0, 20, 0, 14, 0 }, { MOVE_SPORE, MOVE_RAGE_POWDER, MOVE_POLLEN_PUFF, MOVE_PROTECT } },
            { SPECIES_FARIGIRAF, ITEM_SITRUS_BERRY, 1, NATURE_BOLD, TYPE_FAIRY, FALSE, 0, FALSE, FALSE, { 32, 0, 18, 0, 16, 0 }, { MOVE_PSYCHIC, MOVE_HYPER_VOICE, MOVE_TRICK_ROOM, MOVE_HELPING_HAND } },
        },
    },
    [CUSTOM_COLOSSEUM_CASTLE] = {
        .nameUtf8 = "ワタル", .archetypeUtf8 = "キャッスルリーダー・ミライコライ双璧", .gbaName = sLeaderName_Lance,
        .trainerClass = TRAINER_CLASS_ELITE_FOUR_FRLG, .trainerPic = TRAINER_PIC_ELITE_FOUR_LANCE_FRLG, .isLeader = TRUE,
        .aiStyle = CUSTOM_COLOSSEUM_AI_HYPER_OFFENSE, .doublesCoreCount = 2,
        .members = {
            { SPECIES_MIRAIDON, ITEM_CHOICE_SPECS, 0, NATURE_TIMID, TYPE_ELECTRIC, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_ELECTRO_DRIFT, MOVE_DRACO_METEOR, MOVE_VOLT_SWITCH, MOVE_DAZZLING_GLEAM } },
            { SPECIES_KORAIDON, ITEM_CLEAR_AMULET, 0, NATURE_JOLLY, TYPE_FIRE, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_COLLISION_COURSE, MOVE_FLARE_BLITZ, MOVE_CLOSE_COMBAT, MOVE_PROTECT } },
            { SPECIES_FLUTTER_MANE, ITEM_FOCUS_SASH, 0, NATURE_TIMID, TYPE_FAIRY, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_MOONBLAST, MOVE_SHADOW_BALL, MOVE_ICY_WIND, MOVE_PROTECT } },
            { SPECIES_INCINEROAR, ITEM_SITRUS_BERRY, 2, NATURE_CAREFUL, TYPE_GRASS, FALSE, 0, FALSE, FALSE, { 32, 2, 16, 0, 16, 0 }, { MOVE_FAKE_OUT, MOVE_FLARE_BLITZ, MOVE_KNOCK_OFF, MOVE_PARTING_SHOT } },
            { SPECIES_URSHIFU_RAPID_STRIKE, ITEM_CHOICE_SCARF, 0, NATURE_ADAMANT, TYPE_WATER, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_SURGING_STRIKES, MOVE_CLOSE_COMBAT, MOVE_U_TURN, MOVE_AQUA_JET } },
            { SPECIES_AMOONGUSS, ITEM_ROCKY_HELMET, 2, NATURE_RELAXED, TYPE_WATER, TRUE, 0, FALSE, FALSE, { 32, 0, 20, 0, 14, 0 }, { MOVE_SPORE, MOVE_RAGE_POWDER, MOVE_POLLEN_PUFF, MOVE_PROTECT } },
        },
    },
    [CUSTOM_COLOSSEUM_STARVIEW] = {
        .nameUtf8 = "レッド", .archetypeUtf8 = "スタービューマスター・全ギミック頂点", .gbaName = sLeaderName_Red,
        .trainerClass = TRAINER_CLASS_CHAMPION_FRLG, .trainerPic = TRAINER_PIC_RED, .isLeader = TRUE,
        .rosterPolicy = CUSTOM_COLOSSEUM_ROSTER_FIXED,
        .aiStyle = CUSTOM_COLOSSEUM_AI_HYPER_OFFENSE, .doublesCoreCount = 2,
        .members = {
            { SPECIES_RAYQUAZA, ITEM_LIFE_ORB, 0, NATURE_JOLLY, TYPE_NORMAL, FALSE, 10, FALSE, TRUE, { 2, 32, 0, 0, 0, 32 }, { MOVE_DRAGON_ASCENT, MOVE_EXTREME_SPEED, MOVE_V_CREATE, MOVE_PROTECT } },
            { SPECIES_NECROZMA_DUSK_MANE, ITEM_ULTRANECROZIUM_Z, 0, NATURE_JOLLY, TYPE_STEEL, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_PHOTON_GEYSER, MOVE_SUNSTEEL_STRIKE, MOVE_EARTHQUAKE, MOVE_PROTECT } },
            { SPECIES_ARCEUS_FAIRY, ITEM_PIXIE_PLATE, 0, NATURE_MODEST, TYPE_FAIRY, FALSE, 0, FALSE, FALSE, { 32, 0, 0, 32, 2, 0 }, { MOVE_JUDGMENT, MOVE_EARTH_POWER, MOVE_RECOVER, MOVE_PROTECT } },
            { SPECIES_CALYREX_SHADOW, ITEM_FOCUS_SASH, 0, NATURE_TIMID, TYPE_GHOST, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_ASTRAL_BARRAGE, MOVE_PSYSHOCK, MOVE_NASTY_PLOT, MOVE_PROTECT } },
            { SPECIES_INCINEROAR, ITEM_SITRUS_BERRY, 2, NATURE_CAREFUL, TYPE_GRASS, FALSE, 0, FALSE, FALSE, { 32, 2, 16, 0, 16, 0 }, { MOVE_FAKE_OUT, MOVE_FLARE_BLITZ, MOVE_KNOCK_OFF, MOVE_PARTING_SHOT } },
            { SPECIES_AMOONGUSS, ITEM_ROCKY_HELMET, 2, NATURE_RELAXED, TYPE_WATER, TRUE, 0, FALSE, FALSE, { 32, 0, 20, 0, 14, 0 }, { MOVE_SPORE, MOVE_RAGE_POWDER, MOVE_POLLEN_PUFF, MOVE_PROTECT } },
        },
    },
    [CUSTOM_COLOSSEUM_REVERSE] = {
        .nameUtf8 = "ナツメ", .archetypeUtf8 = "リバースリーダー・氷草反転制圧", .gbaName = sLeaderName_Sabrina,
        .trainerClass = TRAINER_CLASS_LEADER_FRLG, .trainerPic = TRAINER_PIC_LEADER_SABRINA_FRLG, .isLeader = TRUE,
        .aiStyle = CUSTOM_COLOSSEUM_AI_BULKY_CYCLE, .doublesCoreCount = 2,
        .members = {
            { SPECIES_AVALUGG, ITEM_HEAVY_DUTY_BOOTS, 2, NATURE_IMPISH, TYPE_ICE, FALSE, 0, FALSE, FALSE, { 32, 2, 32, 0, 0, 0 }, { MOVE_AVALANCHE, MOVE_BODY_PRESS, MOVE_IRON_DEFENSE, MOVE_RECOVER } },
            { SPECIES_PORYGON2, ITEM_EVIOLITE, 1, NATURE_QUIET, TYPE_NORMAL, TRUE, 0, FALSE, FALSE, { 32, 0, 16, 18, 0, 0 }, { MOVE_TRI_ATTACK, MOVE_ICE_BEAM, MOVE_TRICK_ROOM, MOVE_RECOVER } },
            { SPECIES_SERPERIOR, ITEM_LEFTOVERS, 2, NATURE_TIMID, TYPE_GRASS, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_LEAF_STORM, MOVE_DRAGON_PULSE, MOVE_GLARE, MOVE_PROTECT } },
            { SPECIES_REGICE, ITEM_ASSAULT_VEST, 0, NATURE_MODEST, TYPE_ICE, FALSE, 0, FALSE, FALSE, { 32, 0, 0, 32, 2, 0 }, { MOVE_ICE_BEAM, MOVE_THUNDERBOLT, MOVE_FOCUS_BLAST, MOVE_ICY_WIND } },
            { SPECIES_GARDEVOIR, ITEM_CHOICE_SCARF, 1, NATURE_TIMID, TYPE_FAIRY, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_MOONBLAST, MOVE_PSYCHIC, MOVE_DAZZLING_GLEAM, MOVE_MYSTICAL_FIRE } },
            { SPECIES_VOLCARONA, ITEM_CHARTI_BERRY, 0, NATURE_TIMID, TYPE_BUG, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_QUIVER_DANCE, MOVE_FIERY_DANCE, MOVE_BUG_BUZZ, MOVE_PROTECT } },
        },
    },
    [CUSTOM_COLOSSEUM_SURVIVAL] = {
        .nameUtf8 = "キョウ", .archetypeUtf8 = "サバイバルリーダー・鉄壁持久戦", .gbaName = sLeaderName_Koga,
        .trainerClass = TRAINER_CLASS_LEADER_FRLG, .trainerPic = TRAINER_PIC_LEADER_KOGA_FRLG, .isLeader = TRUE,
        .aiStyle = CUSTOM_COLOSSEUM_AI_BULKY_CYCLE, .doublesCoreCount = 2,
        .members = {
            { SPECIES_TOXAPEX, ITEM_BLACK_SLUDGE, 2, NATURE_BOLD, TYPE_POISON, FALSE, 0, FALSE, FALSE, { 32, 0, 20, 0, 14, 0 }, { MOVE_SCALD, MOVE_TOXIC, MOVE_RECOVER, MOVE_BANEFUL_BUNKER } },
            { SPECIES_CORVIKNIGHT, ITEM_ROCKY_HELMET, 2, NATURE_IMPISH, TYPE_DRAGON, FALSE, 0, FALSE, FALSE, { 32, 2, 32, 0, 0, 0 }, { MOVE_BRAVE_BIRD, MOVE_BODY_PRESS, MOVE_ROOST, MOVE_TAILWIND } },
            { SPECIES_GARGANACL, ITEM_LEFTOVERS, 0, NATURE_CAREFUL, TYPE_WATER, FALSE, 0, FALSE, FALSE, { 32, 0, 14, 0, 20, 0 }, { MOVE_SALT_CURE, MOVE_RECOVER, MOVE_IRON_DEFENSE, MOVE_PROTECT } },
            { SPECIES_SKELEDIRGE, ITEM_HEAVY_DUTY_BOOTS, 2, NATURE_BOLD, TYPE_FAIRY, FALSE, 0, FALSE, FALSE, { 32, 0, 20, 14, 0, 0 }, { MOVE_TORCH_SONG, MOVE_SHADOW_BALL, MOVE_SLACK_OFF, MOVE_WILL_O_WISP } },
            { SPECIES_AMOONGUSS, ITEM_SITRUS_BERRY, 2, NATURE_RELAXED, TYPE_WATER, TRUE, 0, FALSE, FALSE, { 32, 0, 18, 0, 16, 0 }, { MOVE_SPORE, MOVE_RAGE_POWDER, MOVE_POLLEN_PUFF, MOVE_PROTECT } },
            { SPECIES_GARCHOMP, ITEM_ASSAULT_VEST, 2, NATURE_JOLLY, TYPE_GROUND, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_EARTHQUAKE, MOVE_ROCK_SLIDE, MOVE_DRAGON_CLAW, MOVE_IRON_HEAD } },
        },
    },
    [CUSTOM_COLOSSEUM_NEON] = {
        .nameUtf8 = "マチス", .archetypeUtf8 = "ネオンリーダー・閃光ハイテンポ", .gbaName = sLeaderName_LtSurge,
        .trainerClass = TRAINER_CLASS_LEADER_FRLG, .trainerPic = TRAINER_PIC_LEADER_LT_SURGE_FRLG, .isLeader = TRUE,
        .aiStyle = CUSTOM_COLOSSEUM_AI_HYPER_OFFENSE, .doublesCoreCount = 2,
        .members = {
            { SPECIES_ROTOM_WASH, ITEM_SITRUS_BERRY, 0, NATURE_MODEST, TYPE_ELECTRIC, FALSE, 0, FALSE, FALSE, { 32, 0, 0, 32, 2, 0 }, { MOVE_HYDRO_PUMP, MOVE_VOLT_SWITCH, MOVE_WILL_O_WISP, MOVE_PROTECT } },
            { SPECIES_DRAGAPULT, ITEM_CHOICE_BAND, 0, NATURE_JOLLY, TYPE_DRAGON, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_DRAGON_DARTS, MOVE_PHANTOM_FORCE, MOVE_U_TURN, MOVE_SUCKER_PUNCH } },
            { SPECIES_SCIZOR, ITEM_LIFE_ORB, 1, NATURE_ADAMANT, TYPE_STEEL, FALSE, 0, FALSE, FALSE, { 32, 32, 0, 0, 2, 0 }, { MOVE_BULLET_PUNCH, MOVE_U_TURN, MOVE_CLOSE_COMBAT, MOVE_PROTECT } },
            { SPECIES_MIMIKYU, ITEM_FOCUS_SASH, 0, NATURE_JOLLY, TYPE_GHOST, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_PLAY_ROUGH, MOVE_SHADOW_CLAW, MOVE_SHADOW_SNEAK, MOVE_SWORDS_DANCE } },
            { SPECIES_ROARING_MOON, ITEM_BOOSTER_ENERGY, 0, NATURE_JOLLY, TYPE_FLYING, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_KNOCK_OFF, MOVE_ACROBATICS, MOVE_TAILWIND, MOVE_PROTECT } },
            { SPECIES_IRON_BUNDLE, ITEM_HEAVY_DUTY_BOOTS, 0, NATURE_TIMID, TYPE_ICE, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_FREEZE_DRY, MOVE_HYDRO_PUMP, MOVE_ICY_WIND, MOVE_PROTECT } },
        },
    },
    [CUSTOM_COLOSSEUM_PRISM] = {
        .nameUtf8 = "リーフ", .archetypeUtf8 = "プリズムリーダー・非伝説4ギミック", .gbaName = sLeaderName_Leaf,
        .trainerClass = TRAINER_CLASS_CHAMPION_FRLG, .trainerPic = TRAINER_PIC_LEAF, .isLeader = TRUE,
        .aiStyle = CUSTOM_COLOSSEUM_AI_BALANCED, .doublesCoreCount = 2,
        .members = {
            { SPECIES_KANGASKHAN, ITEM_KANGASKHANITE, 1, NATURE_JOLLY, TYPE_NORMAL, FALSE, 10, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_FAKE_OUT, MOVE_DOUBLE_EDGE, MOVE_POWER_UP_PUNCH, MOVE_SUCKER_PUNCH } },
            { SPECIES_CHARIZARD, ITEM_CHARCOAL, 2, NATURE_TIMID, TYPE_FIRE, FALSE, 10, TRUE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_HEAT_WAVE, MOVE_AIR_SLASH, MOVE_SOLAR_BEAM, MOVE_PROTECT } },
            { SPECIES_MIMIKYU, ITEM_MIMIKIUM_Z, 0, NATURE_JOLLY, TYPE_FAIRY, FALSE, 10, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_PLAY_ROUGH, MOVE_SHADOW_CLAW, MOVE_SHADOW_SNEAK, MOVE_SWORDS_DANCE } },
            { SPECIES_MAMOSWINE, ITEM_WEAKNESS_POLICY, 2, NATURE_JOLLY, TYPE_ICE, FALSE, 10, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_ICICLE_SPEAR, MOVE_EARTHQUAKE, MOVE_PECK, MOVE_ICE_SHARD } },
            { SPECIES_FLUTTER_MANE, ITEM_BOOSTER_ENERGY, 0, NATURE_TIMID, TYPE_FAIRY, FALSE, 10, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_MOONBLAST, MOVE_SHADOW_BALL, MOVE_ICY_WIND, MOVE_PROTECT } },
            { SPECIES_RILLABOOM, ITEM_ASSAULT_VEST, 2, NATURE_ADAMANT, TYPE_FIRE, FALSE, 10, FALSE, FALSE, { 32, 14, 20, 0, 0, 0 }, { MOVE_FAKE_OUT, MOVE_WOOD_HAMMER, MOVE_GRASSY_GLIDE, MOVE_U_TURN } },
        },
    },
};

static const struct CustomColosseumOpponentDef sMasterLeaderOpponents[CUSTOM_COLOSSEUM_COUNT] =
{
    [CUSTOM_COLOSSEUM_GATE] = {
        .nameUtf8 = "グリーン", .archetypeUtf8 = "ゲートマスター・極限サイクル", .gbaName = sLeaderName_Green,
        .trainerClass = TRAINER_CLASS_RIVAL_LATE_FRLG, .trainerPic = TRAINER_PIC_CHAMPION_RIVAL_FRLG, .isLeader = TRUE,
        .aiStyle = CUSTOM_COLOSSEUM_AI_BULKY_CYCLE, .doublesCoreCount = 2,
        .members = {
            { SPECIES_INCINEROAR, ITEM_SITRUS_BERRY, 2, NATURE_CAREFUL, TYPE_GRASS, FALSE, 0, FALSE, FALSE, { 32, 2, 16, 0, 16, 0 }, { MOVE_FAKE_OUT, MOVE_FLARE_BLITZ, MOVE_KNOCK_OFF, MOVE_PARTING_SHOT } },
            { SPECIES_RILLABOOM, ITEM_ASSAULT_VEST, 2, NATURE_ADAMANT, TYPE_FIRE, FALSE, 0, FALSE, FALSE, { 32, 32, 0, 0, 2, 0 }, { MOVE_FAKE_OUT, MOVE_WOOD_HAMMER, MOVE_GRASSY_GLIDE, MOVE_U_TURN } },
            { SPECIES_URSHIFU_RAPID_STRIKE, ITEM_CHOICE_SCARF, 0, NATURE_ADAMANT, TYPE_WATER, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_SURGING_STRIKES, MOVE_CLOSE_COMBAT, MOVE_U_TURN, MOVE_AQUA_JET } },
            { SPECIES_RAGING_BOLT, ITEM_BOOSTER_ENERGY, 0, NATURE_MODEST, TYPE_FAIRY, FALSE, 0, FALSE, FALSE, { 32, 0, 0, 32, 2, 0 }, { MOVE_THUNDERCLAP, MOVE_DRACO_METEOR, MOVE_THUNDERBOLT, MOVE_PROTECT } },
            { SPECIES_OGERPON_HEARTHFLAME, ITEM_HEARTHFLAME_MASK, 0, NATURE_JOLLY, TYPE_FIRE, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_IVY_CUDGEL, MOVE_WOOD_HAMMER, MOVE_FOLLOW_ME, MOVE_SPIKY_SHIELD } },
            { SPECIES_FLUTTER_MANE, ITEM_FOCUS_SASH, 0, NATURE_TIMID, TYPE_FAIRY, FALSE, 0, FALSE, TRUE, { 2, 0, 0, 32, 0, 32 }, { MOVE_MOONBLAST, MOVE_SHADOW_BALL, MOVE_ICY_WIND, MOVE_PROTECT } },
        },
    },
    [CUSTOM_COLOSSEUM_SUNSET] = {
        .nameUtf8 = "タケシ", .archetypeUtf8 = "サンセットマスター・雪鋼純戦術", .gbaName = sLeaderName_Brock,
        .trainerClass = TRAINER_CLASS_LEADER_FRLG, .trainerPic = TRAINER_PIC_LEADER_BROCK_FRLG, .isLeader = TRUE,
        .aiStyle = CUSTOM_COLOSSEUM_AI_WEATHER_TERRAIN, .doublesCoreCount = 2,
        .members = {
            { SPECIES_NINETALES_ALOLA, ITEM_LIGHT_CLAY, 2, NATURE_TIMID, TYPE_ICE, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_AURORA_VEIL, MOVE_BLIZZARD, MOVE_FREEZE_DRY, MOVE_PROTECT } },
            { SPECIES_BAXCALIBUR, ITEM_LOADED_DICE, 0, NATURE_JOLLY, TYPE_DRAGON, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_ICICLE_SPEAR, MOVE_SCALE_SHOT, MOVE_GLAIVE_RUSH, MOVE_PROTECT } },
            { SPECIES_GHOLDENGO, ITEM_CHOICE_SPECS, 0, NATURE_TIMID, TYPE_STEEL, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_MAKE_IT_RAIN, MOVE_SHADOW_BALL, MOVE_THUNDERBOLT, MOVE_DAZZLING_GLEAM } },
            { SPECIES_LANDORUS_THERIAN, ITEM_CHOICE_SCARF, 0, NATURE_ADAMANT, TYPE_GROUND, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_EARTHQUAKE, MOVE_ROCK_SLIDE, MOVE_U_TURN, MOVE_EARTH_POWER } },
            { SPECIES_HEATRAN, ITEM_LEFTOVERS, 0, NATURE_MODEST, TYPE_FIRE, FALSE, 0, FALSE, FALSE, { 32, 0, 0, 32, 2, 0 }, { MOVE_HEAT_WAVE, MOVE_EARTH_POWER, MOVE_FLASH_CANNON, MOVE_PROTECT } },
            { SPECIES_DRAGONITE, ITEM_CHOICE_BAND, 2, NATURE_ADAMANT, TYPE_DRAGON, FALSE, 0, FALSE, TRUE, { 32, 32, 0, 0, 0, 2 }, { MOVE_EXTREME_SPEED, MOVE_OUTRAGE, MOVE_EARTHQUAKE, MOVE_IRON_HEAD } },
        },
    },
    [CUSTOM_COLOSSEUM_FACTORY] = {
        .nameUtf8 = "サカキ", .archetypeUtf8 = "ファクトリーマスター・変幻合体", .gbaName = sLeaderName_Giovanni,
        .trainerClass = TRAINER_CLASS_BOSS_FRLG, .trainerPic = TRAINER_PIC_LEADER_GIOVANNI_FRLG, .isLeader = TRUE,
        .rosterPolicy = CUSTOM_COLOSSEUM_ROSTER_FIXED,
        .aiStyle = CUSTOM_COLOSSEUM_AI_SETUP_SWEEP, .doublesCoreCount = 2,
        .members = {
            { SPECIES_DONDOZO, ITEM_LEFTOVERS, 0, NATURE_ADAMANT, TYPE_GRASS, FALSE, 0, FALSE, FALSE, { 32, 32, 0, 0, 2, 0 }, { MOVE_WAVE_CRASH, MOVE_ORDER_UP, MOVE_EARTHQUAKE, MOVE_PROTECT } },
            { SPECIES_TATSUGIRI, ITEM_CHOICE_SCARF, 0, NATURE_TIMID, TYPE_DRAGON, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_DRACO_METEOR, MOVE_MUDDY_WATER, MOVE_ICY_WIND, MOVE_PROTECT } },
            { SPECIES_GLIMMORA, ITEM_FOCUS_SASH, 0, NATURE_TIMID, TYPE_GRASS, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_MORTAL_SPIN, MOVE_SLUDGE_BOMB, MOVE_EARTH_POWER, MOVE_SPIKY_SHIELD } },
            { SPECIES_CHIEN_PAO, ITEM_LIFE_ORB, 0, NATURE_JOLLY, TYPE_GHOST, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_ICICLE_CRASH, MOVE_SUCKER_PUNCH, MOVE_SACRED_SWORD, MOVE_PROTECT } },
            { SPECIES_ANNIHILAPE, ITEM_SITRUS_BERRY, 2, NATURE_CAREFUL, TYPE_FIRE, FALSE, 0, FALSE, FALSE, { 32, 2, 16, 0, 16, 0 }, { MOVE_RAGE_FIST, MOVE_DRAIN_PUNCH, MOVE_BULK_UP, MOVE_PROTECT } },
            { SPECIES_KINGAMBIT, ITEM_ASSAULT_VEST, 0, NATURE_ADAMANT, TYPE_DARK, FALSE, 0, FALSE, TRUE, { 32, 32, 0, 0, 2, 0 }, { MOVE_KOWTOW_CLEAVE, MOVE_SUCKER_PUNCH, MOVE_IRON_HEAD, MOVE_LOW_KICK } },
        },
    },
    [CUSTOM_COLOSSEUM_CASTLE] = {
        .nameUtf8 = "ワタル", .archetypeUtf8 = "キャッスルマスター・蒼響＆黒馬", .gbaName = sLeaderName_Lance,
        .trainerClass = TRAINER_CLASS_ELITE_FOUR_FRLG, .trainerPic = TRAINER_PIC_ELITE_FOUR_LANCE_FRLG, .isLeader = TRUE,
        .aiStyle = CUSTOM_COLOSSEUM_AI_HYPER_OFFENSE, .doublesCoreCount = 2,
        .members = {
            { SPECIES_CALYREX_SHADOW, ITEM_FOCUS_SASH, 0, NATURE_TIMID, TYPE_FAIRY, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_ASTRAL_BARRAGE, MOVE_PSYSHOCK, MOVE_DAZZLING_GLEAM, MOVE_PROTECT } },
            { SPECIES_ZACIAN_CROWNED, ITEM_RUSTED_SWORD, 0, NATURE_JOLLY, TYPE_FAIRY, FALSE, 0, FALSE, TRUE, { 2, 32, 0, 0, 0, 32 }, { MOVE_BEHEMOTH_BLADE, MOVE_PLAY_ROUGH, MOVE_SACRED_SWORD, MOVE_PROTECT } },
            { SPECIES_INDEEDEE_F, ITEM_PSYCHIC_SEED, 2, NATURE_BOLD, TYPE_FAIRY, FALSE, 0, FALSE, FALSE, { 32, 0, 20, 0, 14, 0 }, { MOVE_FOLLOW_ME, MOVE_HELPING_HAND, MOVE_TRICK_ROOM, MOVE_PSYCHIC } },
            { SPECIES_TORNADUS_INCARNATE, ITEM_COVERT_CLOAK, 0, NATURE_TIMID, TYPE_DARK, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_BLEAKWIND_STORM, MOVE_TAILWIND, MOVE_TAUNT, MOVE_PROTECT } },
            { SPECIES_URSHIFU_RAPID_STRIKE, ITEM_CHOICE_SCARF, 0, NATURE_ADAMANT, TYPE_WATER, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_SURGING_STRIKES, MOVE_CLOSE_COMBAT, MOVE_U_TURN, MOVE_AQUA_JET } },
            { SPECIES_RILLABOOM, ITEM_ASSAULT_VEST, 2, NATURE_ADAMANT, TYPE_FIRE, FALSE, 0, FALSE, FALSE, { 32, 32, 0, 0, 2, 0 }, { MOVE_FAKE_OUT, MOVE_WOOD_HAMMER, MOVE_GRASSY_GLIDE, MOVE_U_TURN } },
        },
    },
    [CUSTOM_COLOSSEUM_STARVIEW] = {
        .nameUtf8 = "レッド", .archetypeUtf8 = "スタービュー真極・全ギミック制覇", .gbaName = sLeaderName_Red,
        .trainerClass = TRAINER_CLASS_CHAMPION_FRLG, .trainerPic = TRAINER_PIC_RED, .isLeader = TRUE,
        .rosterPolicy = CUSTOM_COLOSSEUM_ROSTER_FIXED,
        .aiStyle = CUSTOM_COLOSSEUM_AI_SETUP_SWEEP, .doublesCoreCount = 2,
        .members = {
            { SPECIES_RAYQUAZA, ITEM_LIFE_ORB, 0, NATURE_JOLLY, TYPE_NORMAL, FALSE, 10, FALSE, TRUE, { 2, 32, 0, 0, 0, 32 }, { MOVE_DRAGON_ASCENT, MOVE_EXTREME_SPEED, MOVE_V_CREATE, MOVE_PROTECT } },
            { SPECIES_MIRAIDON, ITEM_CHOICE_SPECS, 0, NATURE_TIMID, TYPE_ELECTRIC, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_ELECTRO_DRIFT, MOVE_DRACO_METEOR, MOVE_VOLT_SWITCH, MOVE_DAZZLING_GLEAM } },
            { SPECIES_NECROZMA_DUSK_MANE, ITEM_ULTRANECROZIUM_Z, 0, NATURE_JOLLY, TYPE_STEEL, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_PHOTON_GEYSER, MOVE_SUNSTEEL_STRIKE, MOVE_EARTHQUAKE, MOVE_PROTECT } },
            { SPECIES_XERNEAS, ITEM_POWER_HERB, 0, NATURE_MODEST, TYPE_FAIRY, FALSE, 0, FALSE, FALSE, { 32, 0, 0, 32, 2, 0 }, { MOVE_GEOMANCY, MOVE_MOONBLAST, MOVE_DAZZLING_GLEAM, MOVE_PROTECT } },
            { SPECIES_CHARIZARD, ITEM_CHARCOAL, 2, NATURE_TIMID, TYPE_FIRE, FALSE, 10, TRUE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_HEAT_WAVE, MOVE_AIR_SLASH, MOVE_SOLAR_BEAM, MOVE_PROTECT } },
            { SPECIES_ARCEUS_FAIRY, ITEM_PIXIE_PLATE, 0, NATURE_MODEST, TYPE_FAIRY, FALSE, 0, FALSE, FALSE, { 32, 0, 0, 32, 2, 0 }, { MOVE_JUDGMENT, MOVE_EARTH_POWER, MOVE_RECOVER, MOVE_PROTECT } },
        },
    },
    [CUSTOM_COLOSSEUM_REVERSE] = {
        .nameUtf8 = "ナツメ", .archetypeUtf8 = "リバースマスター・極寒反転崩壊", .gbaName = sLeaderName_Sabrina,
        .trainerClass = TRAINER_CLASS_LEADER_FRLG, .trainerPic = TRAINER_PIC_LEADER_SABRINA_FRLG, .isLeader = TRUE,
        .aiStyle = CUSTOM_COLOSSEUM_AI_WEATHER_TERRAIN, .doublesCoreCount = 2,
        .members = {
            { SPECIES_CHIEN_PAO, ITEM_FOCUS_SASH, 0, NATURE_JOLLY, TYPE_ICE, FALSE, 0, FALSE, TRUE, { 2, 32, 0, 0, 0, 32 }, { MOVE_ICICLE_CRASH, MOVE_SUCKER_PUNCH, MOVE_SACRED_SWORD, MOVE_PROTECT } },
            { SPECIES_NINETALES_ALOLA, ITEM_LIGHT_CLAY, 2, NATURE_TIMID, TYPE_ICE, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_AURORA_VEIL, MOVE_BLIZZARD, MOVE_MOONBLAST, MOVE_PROTECT } },
            { SPECIES_URSALUNA_BLOODMOON, ITEM_LIFE_ORB, 0, NATURE_MODEST, TYPE_NORMAL, FALSE, 0, FALSE, FALSE, { 32, 0, 0, 32, 2, 0 }, { MOVE_BLOOD_MOON, MOVE_HYPER_VOICE, MOVE_EARTH_POWER, MOVE_PROTECT } },
            { SPECIES_HATTERENE, ITEM_LEFTOVERS, 2, NATURE_QUIET, TYPE_PSYCHIC, TRUE, 0, FALSE, FALSE, { 32, 0, 2, 32, 0, 0 }, { MOVE_TRICK_ROOM, MOVE_DAZZLING_GLEAM, MOVE_PSYCHIC, MOVE_PROTECT } },
            { SPECIES_VENUSAUR, ITEM_ASSAULT_VEST, 0, NATURE_MODEST, TYPE_GRASS, FALSE, 0, FALSE, FALSE, { 32, 0, 0, 32, 2, 0 }, { MOVE_GIGA_DRAIN, MOVE_SLUDGE_BOMB, MOVE_EARTH_POWER, MOVE_LEAF_STORM } },
            { SPECIES_SNORLAX, ITEM_SITRUS_BERRY, 1, NATURE_ADAMANT, TYPE_NORMAL, FALSE, 0, FALSE, FALSE, { 32, 32, 2, 0, 0, 0 }, { MOVE_BODY_SLAM, MOVE_HIGH_HORSEPOWER, MOVE_CRUNCH, MOVE_PROTECT } },
        },
    },
    [CUSTOM_COLOSSEUM_SURVIVAL] = {
        .nameUtf8 = "キョウ", .archetypeUtf8 = "サバイバルマスター・不沈要塞", .gbaName = sLeaderName_Koga,
        .trainerClass = TRAINER_CLASS_LEADER_FRLG, .trainerPic = TRAINER_PIC_LEADER_KOGA_FRLG, .isLeader = TRUE,
        .aiStyle = CUSTOM_COLOSSEUM_AI_BULKY_CYCLE, .doublesCoreCount = 2,
        .members = {
            { SPECIES_DONDOZO, ITEM_LEFTOVERS, 0, NATURE_IMPISH, TYPE_GRASS, FALSE, 0, FALSE, TRUE, { 32, 2, 32, 0, 0, 0 }, { MOVE_WAVE_CRASH, MOVE_BODY_PRESS, MOVE_EARTHQUAKE, MOVE_PROTECT } },
            { SPECIES_GLISCOR, ITEM_TOXIC_ORB, 2, NATURE_IMPISH, TYPE_WATER, FALSE, 0, FALSE, FALSE, { 32, 2, 32, 0, 0, 0 }, { MOVE_EARTHQUAKE, MOVE_TOXIC, MOVE_KNOCK_OFF, MOVE_PROTECT } },
            { SPECIES_GARGANACL, ITEM_CLEAR_AMULET, 0, NATURE_CAREFUL, TYPE_WATER, FALSE, 0, FALSE, FALSE, { 32, 0, 14, 0, 20, 0 }, { MOVE_SALT_CURE, MOVE_RECOVER, MOVE_WIDE_GUARD, MOVE_PROTECT } },
            { SPECIES_GHOLDENGO, ITEM_CHOICE_SPECS, 0, NATURE_TIMID, TYPE_STEEL, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_MAKE_IT_RAIN, MOVE_SHADOW_BALL, MOVE_THUNDERBOLT, MOVE_DAZZLING_GLEAM } },
            { SPECIES_RAGING_BOLT, ITEM_ASSAULT_VEST, 0, NATURE_MODEST, TYPE_FAIRY, FALSE, 0, FALSE, FALSE, { 32, 0, 0, 32, 2, 0 }, { MOVE_THUNDERCLAP, MOVE_DRACO_METEOR, MOVE_THUNDERBOLT, MOVE_SNARL } },
            { SPECIES_INCINEROAR, ITEM_SITRUS_BERRY, 2, NATURE_CAREFUL, TYPE_GRASS, FALSE, 0, FALSE, FALSE, { 32, 2, 16, 0, 16, 0 }, { MOVE_FAKE_OUT, MOVE_FLARE_BLITZ, MOVE_KNOCK_OFF, MOVE_PARTING_SHOT } },
        },
    },
    [CUSTOM_COLOSSEUM_NEON] = {
        .nameUtf8 = "マチス", .archetypeUtf8 = "ネオンマスター・極光オールスター", .gbaName = sLeaderName_LtSurge,
        .trainerClass = TRAINER_CLASS_LEADER_FRLG, .trainerPic = TRAINER_PIC_LEADER_LT_SURGE_FRLG, .isLeader = TRUE,
        .aiStyle = CUSTOM_COLOSSEUM_AI_HYPER_OFFENSE, .doublesCoreCount = 2,
        .members = {
            { SPECIES_FLUTTER_MANE, ITEM_BOOSTER_ENERGY, 0, NATURE_TIMID, TYPE_FAIRY, FALSE, 0, FALSE, TRUE, { 2, 0, 0, 32, 0, 32 }, { MOVE_MOONBLAST, MOVE_SHADOW_BALL, MOVE_ICY_WIND, MOVE_PROTECT } },
            { SPECIES_IRON_HANDS, ITEM_ASSAULT_VEST, 0, NATURE_ADAMANT, TYPE_GRASS, FALSE, 0, FALSE, FALSE, { 32, 32, 0, 0, 2, 0 }, { MOVE_FAKE_OUT, MOVE_DRAIN_PUNCH, MOVE_WILD_CHARGE, MOVE_HEAVY_SLAM } },
            { SPECIES_URSHIFU_RAPID_STRIKE, ITEM_CHOICE_SCARF, 0, NATURE_ADAMANT, TYPE_WATER, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_SURGING_STRIKES, MOVE_CLOSE_COMBAT, MOVE_U_TURN, MOVE_AQUA_JET } },
            { SPECIES_DRAGONITE, ITEM_CHOICE_BAND, 2, NATURE_ADAMANT, TYPE_NORMAL, FALSE, 0, FALSE, FALSE, { 32, 32, 0, 0, 0, 2 }, { MOVE_EXTREME_SPEED, MOVE_OUTRAGE, MOVE_EARTHQUAKE, MOVE_IRON_HEAD } },
            { SPECIES_OGERPON_HEARTHFLAME, ITEM_HEARTHFLAME_MASK, 0, NATURE_JOLLY, TYPE_FIRE, FALSE, 0, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_IVY_CUDGEL, MOVE_WOOD_HAMMER, MOVE_FOLLOW_ME, MOVE_SPIKY_SHIELD } },
            { SPECIES_CHI_YU, ITEM_FOCUS_SASH, 0, NATURE_TIMID, TYPE_GHOST, FALSE, 0, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_HEAT_WAVE, MOVE_DARK_PULSE, MOVE_SNARL, MOVE_PROTECT } },
        },
    },
    [CUSTOM_COLOSSEUM_PRISM] = {
        .nameUtf8 = "リーフ", .archetypeUtf8 = "プリズムマスター・4ギミック極致", .gbaName = sLeaderName_Leaf,
        .trainerClass = TRAINER_CLASS_CHAMPION_FRLG, .trainerPic = TRAINER_PIC_LEAF, .isLeader = TRUE,
        .aiStyle = CUSTOM_COLOSSEUM_AI_SETUP_SWEEP, .doublesCoreCount = 2,
        .members = {
            { SPECIES_SALAMENCE, ITEM_SALAMENCITE, 0, NATURE_JOLLY, TYPE_FLYING, FALSE, 10, FALSE, TRUE, { 2, 32, 0, 0, 0, 32 }, { MOVE_DOUBLE_EDGE, MOVE_EARTHQUAKE, MOVE_DRAGON_DANCE, MOVE_PROTECT } },
            { SPECIES_KOMMO_O, ITEM_KOMMONIUM_Z, 1, NATURE_TIMID, TYPE_STEEL, FALSE, 10, FALSE, FALSE, { 2, 0, 0, 32, 0, 32 }, { MOVE_CLANGING_SCALES, MOVE_FLAMETHROWER, MOVE_FLASH_CANNON, MOVE_PROTECT } },
            { SPECIES_LAPRAS, ITEM_LIGHT_CLAY, 1, NATURE_MODEST, TYPE_WATER, FALSE, 10, TRUE, FALSE, { 32, 0, 0, 32, 2, 0 }, { MOVE_FREEZE_DRY, MOVE_HYDRO_PUMP, MOVE_THUNDER, MOVE_PROTECT } },
            { SPECIES_DRAGAPULT, ITEM_WEAKNESS_POLICY, 0, NATURE_JOLLY, TYPE_GHOST, FALSE, 10, FALSE, FALSE, { 2, 32, 0, 0, 0, 32 }, { MOVE_DRAGON_DARTS, MOVE_PHANTOM_FORCE, MOVE_FLY, MOVE_PROTECT } },
            { SPECIES_INCINEROAR, ITEM_SITRUS_BERRY, 2, NATURE_CAREFUL, TYPE_GRASS, FALSE, 10, FALSE, FALSE, { 32, 2, 16, 0, 16, 0 }, { MOVE_FAKE_OUT, MOVE_FLARE_BLITZ, MOVE_KNOCK_OFF, MOVE_PARTING_SHOT } },
            { SPECIES_INDEEDEE_F, ITEM_PSYCHIC_SEED, 2, NATURE_BOLD, TYPE_FAIRY, FALSE, 10, FALSE, FALSE, { 32, 0, 32, 0, 2, 0 }, { MOVE_FOLLOW_ME, MOVE_HELPING_HAND, MOVE_TRICK_ROOM, MOVE_PSYCHIC } },
        },
    },
};

#include "data/custom/generated_opponent_variants.h"
#include "data/custom/generated_colosseum_rosters.h"

/* =========================================================================
 * BP Exchange Non-Item Catalog (Rentals & Cup Passes)
 *
 * All 353 competitive held items are purchased individually via
 * CustomColosseum_PurchaseBattleItem() backed by sCustomColosseumBattleItems[]
 * (generated from tools/custom_item_rank/item_rank.tsv). Item packs are retired.
 * ========================================================================= */

static const struct CustomColosseumShopDef sShopDefs[CUSTOM_COLOSSEUM_SHOP_COUNT] =
{
    { 0, CUSTOM_COLOSSEUM_SHOP_RENTAL,   30, CUSTOM_COLOSSEUM_UNLOCK_RENTAL_3,      3,                        CUSTOM_COLOSSEUM_SHOP_GATE_NONE, "レンタル: ハイパー攻め", "サーフゴー＋カイリュー＋オーガポン構築を解放" },
    { 1, CUSTOM_COLOSSEUM_SHOP_RENTAL,   50, CUSTOM_COLOSSEUM_UNLOCK_RENTAL_5,      5,                        CUSTOM_COLOSSEUM_SHOP_GATE_NONE, "レンタル: オールスター", "全ギミック対応ファクトリー構築を解放" },
    { 2, CUSTOM_COLOSSEUM_SHOP_CUP_PASS, 45, CUSTOM_COLOSSEUM_UNLOCK_PASS_CASTLE,   CUSTOM_COLOSSEUM_CASTLE,  CUSTOM_COLOSSEUM_SHOP_GATE_NONE, "キャッスル招待状",       "GSルール・キャッスルコロシアムを即時解放" },
    { 3, CUSTOM_COLOSSEUM_SHOP_CUP_PASS, 80, CUSTOM_COLOSSEUM_UNLOCK_PASS_STARVIEW, CUSTOM_COLOSSEUM_STARVIEW,CUSTOM_COLOSSEUM_SHOP_GATE_NONE, "スタービュー招待状",     "全解禁・スタービューコロシアムを即時解放" },
};

/* =========================================================================
 * Internal helpers
 * ========================================================================= */

static void EnsureSaveReady(void)
{
    // Cold-boot or test invocations must always observe valid CustomSaveData.
    if (!CustomSave_IsValid())
        CustomSave_InitDefaults();
}

static u8 GetTierForColosseum(enum CustomColosseumId colosseumId)
{
    // Map each Colosseum to its matching 6-trainer regular opponent tier.
    if (colosseumId == CUSTOM_COLOSSEUM_CASTLE)
        return COLOSSEUM_TIER_GS;
    if (colosseumId == CUSTOM_COLOSSEUM_STARVIEW)
        return COLOSSEUM_TIER_UNRESTRICTED;

    return COLOSSEUM_TIER_STANDARD;
}

/*
 * Counts how many of the 5 base Colosseums (Gate..Starview) have been cleared
 * at least once in either Singles or Doubles to gate Phase C progression unlocks.
 */
static u8 CountClearedBaseCups(void)
{
    const struct CustomColosseumSaveData *save = &gSaveBlock3Ptr->custom.colosseum;
    u8 count = 0;
    u32 i;

    for (i = 0; i < 5u; i++)
    {
        if (save->cups[i].singlesClearRank > 0 || save->cups[i].doublesClearRank > 0)
            count++;
    }

    return count;
}

/*
 * Counts how many of the 8 non-Starview Colosseums have been cleared at least
 * once in Singles or Doubles to drive the 2-cups-per-clear unlock ladder and
 * the all-8-cleared Starview requirement.
 */
static u8 CountClearedNonStarviewCups(void)
{
    u8 count = 0;
    u32 i;

    for (i = 0; i < CUSTOM_COLOSSEUM_COUNT; i++)
    {
        const struct CustomColosseumCupRecord *rec;

        if (i == CUSTOM_COLOSSEUM_STARVIEW)
            continue;
        rec = CustomSave_GetColosseumCupRecordConst(&gSaveBlock3Ptr->custom, (u8)i);
        if (rec != NULL && (rec->singlesClearRank > 0 || rec->doublesClearRank > 0))
            count++;
    }

    return count;
}

/*
 * Deterministically picks a distinct cross-cup Master Leader (never equal to
 * ownCup) for Fiend's Cauldron Lv.3 (Round 6) and Lv.4 (Rounds 4..6) boss rush.
 */
static const struct CustomColosseumOpponentDef *PickCrossCupMasterLeader(enum CustomColosseumId ownCup, u8 offset)
{
    enum CustomColosseumId others[CUSTOM_COLOSSEUM_COUNT];
    u8 otherCount = 0;
    u8 base;
    u32 i;

    for (i = 0; i < CUSTOM_COLOSSEUM_COUNT; i++)
    {
        if ((enum CustomColosseumId)i != ownCup)
            others[otherCount++] = (enum CustomColosseumId)i;
    }
    if (otherCount == 0)
        return &sMasterLeaderOpponents[ownCup];

    base = (u8)(sRunState.opponentOrder[3] % otherCount);
    return &sMasterLeaderOpponents[others[(base + offset) % otherCount]];
}

/*
 * Converts Champions ability points [0..32] (sum <= 66) into legal Lv50 Vanilla
 * EVs (0 -> 0, 1 -> 4, p >= 2 -> p*8 - 4, max 252 per stat, total <= 510).
 *
 * Allocates stats in descending order of Champions points (tie-breaking by
 * Spe -> Atk -> SpA -> HP -> Def -> SpD) so any 510-EV total clamp trims the
 * smallest auxiliary stat rather than truncating primary 32-point stats.
 *
 * Params:
 *   points - Input 6-stat Champions points in UI order [HP, Atk, Def, SpA, SpD, Spe].
 *   outEvs - Output 6-stat Vanilla EVs in matching UI order.
 * Preconditions:
 *   points != NULL && outEvs != NULL.
 * Postconditions:
 *   Every outEvs[i] <= MAX_PER_STAT_EVS (252) and sum(outEvs[0..5]) <= MAX_TOTAL_EVS (510).
 */
static void ConvertChampionsPointsToVanillaEvs(const u8 points[6], u8 outEvs[6])
{
    static const u8 sTieBreakOrder[6] = { 5u, 1u, 3u, 0u, 2u, 4u }; /* Spe, Atk, SpA, HP, Def, SpD */
    u8 order[6];
    u8 clampedPts[6];
    u16 remaining = MAX_TOTAL_EVS;
    u32 i;
    u32 j;

    // Seed tie-break priority order and clamp raw points to [0..32].
    for (i = 0; i < 6u; i++)
    {
        u8 stat = sTieBreakOrder[i];
        u8 pt = points[stat];

        if (pt > CUSTOM_STATE_EDITOR_MAX_STAT_POINTS)
            pt = CUSTOM_STATE_EDITOR_MAX_STAT_POINTS;
        order[i] = stat;
        clampedPts[stat] = pt;
        outEvs[stat] = 0u;
    }

    // Stable insertion sort by descending points so primary 32-pt investments allocate first.
    for (i = 1u; i < 6u; i++)
    {
        u8 keyStat = order[i];
        u8 keyPt = clampedPts[keyStat];

        j = i;
        while (j > 0u && clampedPts[order[j - 1u]] < keyPt)
        {
            order[j] = order[j - 1u];
            j--;
        }
        order[j] = keyStat;
    }

    // Convert each stat into legal Vanilla EVs while enforcing 252 per-stat and 510 total caps.
    for (i = 0; i < 6u; i++)
    {
        u8 stat = order[i];
        u8 pt = clampedPts[stat];
        u16 ev;

        if (pt == 0u)
            ev = 0u;
        else if (pt == 1u)
            ev = 4u;
        else
            ev = (u16)(pt * 8u - 4u);

        if (ev > MAX_PER_STAT_EVS)
            ev = MAX_PER_STAT_EVS;
        if (ev > remaining)
            ev = remaining;

        outEvs[stat] = (u8)ev;
        remaining = (u16)(remaining - ev);
    }
}

/*
 * Resets EWRAM 3-layer synthesized roster state to idle defaults.
 *
 * Preconditions:
 *   Called whenever a run starts, advances rounds, ends, or before re-preparing a round.
 * Postconditions:
 *   activeSynthOppValid == FALSE, activeRosterPoolIdx == CUSTOM_COLOSSEUM_ROSTER_POOL_NONE,
 *   and battle-core/decoy/combo masks are zeroed.
 */
static void ClearActiveSynthState(void)
{
    u32 i;

    sRunState.activeSynthOppValid = FALSE;
    sRunState.usedIntensityDynamicRoster = FALSE;
    sRunState.activeBattleCoreMask = 0u;
    sRunState.activeDecoyMask = 0u;
    sRunState.activeRosterPoolIdx = CUSTOM_COLOSSEUM_ROSTER_POOL_NONE;
    sRunState.activeRosterComboMask = 0u;
    for (i = 0; i < PARTY_SIZE; i++)
        sRunState.activeRosterSetIds[i] = CUSTOM_COLOSSEUM_ROSTER_SET_NONE;
}

/*
 * Projects a 25%-step intensity index [0..14] onto the legacy 5-tier Cauldron
 * scale [0..4] used by TSV pool unlock conditions (minCauldron):
 *   0..100% -> 0, 125..200% -> 1, 225..275% -> 2, 300% -> 3, 325..350% -> 4.
 * Keeping step 11 (275%) at legacy tier 2 lets standard curated 3-layer pools
 * run Pass-2 PASSIVE_SLOT_ACTIVE overlays cleanly before CAULDRON>=3 special
 * pools take over at 300%+ (steps 12..14).
 */
static u8 GetLegacyCauldronTier(u8 intensityStep)
{
    if (intensityStep >= 13u)
        return 4u;
    if (intensityStep >= 12u)
        return 3u;
    if (intensityStep >= 9u)
        return 2u;
    if (intensityStep >= 5u)
        return 1u;
    return 0u;
}

/*
 * Maps a Colosseum cup ID to its 3-layer pool group enum, or COLOSSEUM_POOL_GROUP_COUNT
 * for cups that currently use legacy/rental-driven tables (Factory).
 *
 * Params:
 *   colosseumId - Active facility enum.
 * Returns:
 *   Matching enum CustomColosseumPoolGroup, or COLOSSEUM_POOL_GROUP_COUNT if unmapped.
 */
static u8 GetPoolGroupForColosseum(enum CustomColosseumId colosseumId)
{
    switch (colosseumId)
    {
    case CUSTOM_COLOSSEUM_GATE:
        return COLOSSEUM_POOL_GROUP_GATE_STD;
    case CUSTOM_COLOSSEUM_SUNSET:
        return COLOSSEUM_POOL_GROUP_SUNSET_NO_GIMMICK;
    case CUSTOM_COLOSSEUM_REVERSE:
        return COLOSSEUM_POOL_GROUP_REVERSE_INVERSE;
    case CUSTOM_COLOSSEUM_CASTLE:
        return COLOSSEUM_POOL_GROUP_CASTLE_GS;
    case CUSTOM_COLOSSEUM_STARVIEW:
        return COLOSSEUM_POOL_GROUP_STARVIEW_ALL;
    case CUSTOM_COLOSSEUM_SURVIVAL:
        return COLOSSEUM_POOL_GROUP_SURVIVAL_ENDURANCE;
    case CUSTOM_COLOSSEUM_NEON:
        return COLOSSEUM_POOL_GROUP_NEON_TRADE;
    case CUSTOM_COLOSSEUM_PRISM:
        return COLOSSEUM_POOL_GROUP_GIMMICK_OPEN;
    default:
        return COLOSSEUM_POOL_GROUP_COUNT;
    }
}

/*
 * Computes the active 16-bit rule condition bitmask (COLOSSEUM_ROSTER_COND_*)
 * from the active gimmick bitmask and SaveBlock3 Balance/Bonus/Passive/Champions modes.
 *
 * Params:
 *   gimmickMask - Active allowed gimmick bitmask for the current battle.
 * Returns:
 *   Bitmask of COLOSSEUM_ROSTER_COND_* flags (excluding PASSIVE_SLOT_ACTIVE,
 *   which is added per-slot during Pass 2 overlay application).
 */
static u16 ComputeActiveRosterCondFlags(u8 gimmickMask)
{
    u16 flags = 0u;
    u8 balMask = CustomBalance_GetActiveModeMask();

    // Classify facility gimmick environment cleanly into NONE / ALL / TERA.
    if (gimmickMask == CUSTOM_COLOSSEUM_GIMMICKS_NONE)
        flags |= COLOSSEUM_ROSTER_COND_GIMMICK_NONE;
    else if ((gimmickMask & CUSTOM_COLOSSEUM_GIMMICKS_ALL) == CUSTOM_COLOSSEUM_GIMMICKS_ALL)
        flags |= COLOSSEUM_ROSTER_COND_GIMMICK_ALL;
    else if ((gimmickMask & CUSTOM_COLOSSEUM_GIMMICKS_TERA_ONLY) != 0u)
        flags |= COLOSSEUM_ROSTER_COND_GIMMICK_TERA;

    // Mirror active Balance / Bonus / Passive / Champions bits from CustomBalance.
    if ((balMask & CUSTOM_BALANCE_MODE_MASK_CHAMPIONS) != 0u)
        flags |= COLOSSEUM_ROSTER_COND_CHAMPIONS;
    if ((balMask & CUSTOM_BALANCE_MODE_MASK_STATS_TYPES) != 0u)
        flags |= COLOSSEUM_ROSTER_COND_BAL_STATS;
    if ((balMask & CUSTOM_BALANCE_MODE_MASK_ABILITIES) != 0u)
        flags |= COLOSSEUM_ROSTER_COND_BAL_ABILITY;
    if ((balMask & CUSTOM_BALANCE_MODE_MASK_ITEMS) != 0u)
        flags |= COLOSSEUM_ROSTER_COND_BAL_ITEM;
    if ((balMask & CUSTOM_BALANCE_MODE_MASK_MOVES) != 0u)
        flags |= COLOSSEUM_ROSTER_COND_BAL_MOVE;
    if ((balMask & CUSTOM_BALANCE_MODE_MASK_BONUS_MOVES) != 0u)
        flags |= COLOSSEUM_ROSTER_COND_BONUS;
    if ((balMask & CUSTOM_BALANCE_MODE_MASK_PASSIVE) != 0u)
        flags |= COLOSSEUM_ROSTER_COND_PASSIVE;

    // Tag active team-sheet disclosure mode so CTS-only surprise builds and
    // OTS-only open-sheet macro builds filter cleanly alongside shared sets.
    if (CustomColosseum_IsCurrentRoundOpenSheet())
        flags |= COLOSSEUM_ROSTER_COND_OPEN_SHEET;
    else
        flags |= COLOSSEUM_ROSTER_COND_CLOSED_SHEET;

    return flags;
}

/*
 * Evaluates a generated roster/overlay condition predicate against active runtime flags.
 *
 * Params:
 *   cond          - Predicate to test (returns FALSE if NULL).
 *   activeFlags   - Active COLOSSEUM_ROSTER_COND_* bitmask.
 *   cauldronLevel - Current 25%-step Fiend's Cauldron intensity [0..14].
 * Returns:
 *   TRUE when all required flags are set, all forbidden flags are clear, and cauldron >= minCauldron.
 */
static bool32 RosterCondMatches(const struct CustomColosseumRosterCond *cond, u16 activeFlags, u8 cauldronLevel)
{
    u8 legacyTier;

    if (cond == NULL)
        return FALSE;

    // Compare against projected [0..4] legacy Cauldron tier so TSV CAULDRON>=3 unlocks at 300%+.
    legacyTier = GetLegacyCauldronTier(cauldronLevel);

    return (activeFlags & cond->reqFlags) == cond->reqFlags
        && (activeFlags & cond->forbidFlags) == 0u
        && legacyTier >= cond->minCauldron;
}

/*
 * Projects the 6 unique values in sRunState.opponentOrder[0..5] (sampled from [0..9])
 * onto a uniform permutation of [0..5] via order-statistic rank, guaranteeing that
 * aligned EARLY and MID_LATE trainer slots never repeat a trainer across Rounds 1..6.
 *
 * Params:
 *   battleIndex - Regular round index in [0, CUSTOM_COLOSSEUM_REGULAR_BATTLES_PER_CUP).
 * Returns:
 *   Unique aligned trainer slot index in [0..5].
 */
static u8 GetAlignedRegularTrainerIndex(u8 battleIndex)
{
    u8 rank = 0u;
    u8 target;
    u32 i;

    // Guard out-of-range round index safely.
    if (battleIndex >= CUSTOM_COLOSSEUM_REGULAR_BATTLES_PER_CUP)
        return 0u;

    target = sRunState.opponentOrder[battleIndex];
    for (i = 0; i < CUSTOM_COLOSSEUM_REGULAR_BATTLES_PER_CUP; i++)
    {
        if (sRunState.opponentOrder[i] < target)
            rank++;
    }
    return rank;
}

/*
 * Applies a single matching conditional overlay onto a mutable member spec and
 * its battle-core / decoy flags according to ovl->fieldMask.
 *
 * Params:
 *   ovl         - Source overlay descriptor (no-op if NULL).
 *   ioSpec      - Target member spec mutated in place (no-op if NULL).
 *   ioCoreFlag  - Target battle-core flag mutated when OVL_FIELD_BATTLE_CORE is set.
 *   ioDecoyFlag - Target decoy flag mutated when OVL_FIELD_DECOY_FLAG is set.
 */
static void ApplyRosterOverlayToSlot(
    const struct CustomColosseumRosterOverlay *ovl,
    struct CustomColosseumMonSpec *ioSpec,
    bool8 *ioCoreFlag,
    bool8 *ioDecoyFlag)
{
    u16 mask;

    // Guard NULL pointers.
    if (ovl == NULL || ioSpec == NULL)
        return;

    mask = ovl->fieldMask;
    if ((mask & COLOSSEUM_OVL_FIELD_SPECIES) != 0u)
        ioSpec->species = ovl->spec.species;
    if ((mask & COLOSSEUM_OVL_FIELD_ITEM) != 0u)
        ioSpec->heldItem = ovl->spec.heldItem;
    if ((mask & COLOSSEUM_OVL_FIELD_ABILITY_SLOT) != 0u)
        ioSpec->abilitySlot = ovl->spec.abilitySlot;
    if ((mask & COLOSSEUM_OVL_FIELD_NATURE) != 0u)
        ioSpec->nature = ovl->spec.nature;
    if ((mask & COLOSSEUM_OVL_FIELD_TERA_TYPE) != 0u)
        ioSpec->teraType = ovl->spec.teraType;
    if ((mask & COLOSSEUM_OVL_FIELD_IV_SPEED_ZERO) != 0u)
        ioSpec->ivSpeedZero = ovl->spec.ivSpeedZero;
    if ((mask & COLOSSEUM_OVL_FIELD_DMAX_LEVEL) != 0u)
        ioSpec->dynamaxLevel = ovl->spec.dynamaxLevel;
    if ((mask & COLOSSEUM_OVL_FIELD_GMAX_FACTOR) != 0u)
        ioSpec->gmaxFactor = ovl->spec.gmaxFactor;
    if ((mask & COLOSSEUM_OVL_FIELD_IS_SHINY) != 0u)
        ioSpec->isShiny = ovl->spec.isShiny;
    if ((mask & COLOSSEUM_OVL_FIELD_POINTS) != 0u)
        memcpy(ioSpec->points, ovl->spec.points, sizeof(ioSpec->points));
    if ((mask & COLOSSEUM_OVL_FIELD_MOVES) != 0u)
        memcpy(ioSpec->moves, ovl->spec.moves, sizeof(ioSpec->moves));
    if ((mask & COLOSSEUM_OVL_FIELD_BATTLE_CORE) != 0u && ioCoreFlag != NULL)
        *ioCoreFlag = ovl->battleCore;
    if ((mask & COLOSSEUM_OVL_FIELD_DECOY_FLAG) != 0u && ioDecoyFlag != NULL)
        *ioDecoyFlag = ovl->decoyFlag;
}

static void ShuffleOpponentOrder(u8 order[CUSTOM_COLOSSEUM_REGULAR_BATTLES_PER_CUP])
{
    u8 pool[CUSTOM_COLOSSEUM_REGULAR_POOL_PER_TIER];
    u32 i;

    // Seed all pool indices [0..9] and apply Fisher-Yates shuffle to sample 6 distinct opponents.
    for (i = 0; i < CUSTOM_COLOSSEUM_REGULAR_POOL_PER_TIER; i++)
        pool[i] = (u8)i;

    for (i = CUSTOM_COLOSSEUM_REGULAR_POOL_PER_TIER - 1u; i > 0; i--)
    {
        u32 j = Random() % (i + 1u);
        u8 tmp = pool[i];
        pool[i] = pool[j];
        pool[j] = tmp;
    }

    for (i = 0; i < CUSTOM_COLOSSEUM_REGULAR_BATTLES_PER_CUP; i++)
        order[i] = pool[i];
}

static u8 CopyPlayerPartyBattleCopies(struct Pokemon *outParty, u8 normalizeLevel)
{
    u8 i;
    u8 count = 0;

    // Copy non-empty player hand slots without mutating gParties[B_TRAINER_PLAYER].
    for (i = 0; i < PARTY_SIZE; i++)
    {
        struct Pokemon copy = gParties[B_TRAINER_PLAYER][i];
        if (!GetMonData(&copy, MON_DATA_SANITY_HAS_SPECIES)
         || GetMonData(&copy, MON_DATA_SPECIES) == SPECIES_NONE)
            continue;

        if (normalizeLevel > 0)
            CustomBattleRules_NormalizeMonLevel(&copy, normalizeLevel);
        outParty[count++] = copy;
    }

    return count;
}

/*
 * Dedicated Welcome Challenger roster for the first-boot 3v3 Opening Exhibition
 * battle (slots 0..2 are sent into battle in order: Rapidash / Vaporeon / Exeggutor).
 * Gentle 48-point spreads and clean non-stalling movesets pair with the external
 * beginner AI preset so first-time players feel natural momentum and type matchups.
 */
static const struct CustomColosseumOpponentDef sOpeningChallengerDef =
{
    .nameUtf8 = "ウェルカム・ハル",
    .archetypeUtf8 = "開幕エキシビション（入門 3v3）",
    .gbaName = COMPOUND_STRING("HARU"),
    .trainerClass = TRAINER_CLASS_YOUNGSTER_FRLG,
    .trainerPic = TRAINER_PIC_YOUNGSTER_FRLG,
    .isLeader = FALSE,
    .rosterPolicy = CUSTOM_COLOSSEUM_ROSTER_FIXED,
    .aiStyle = CUSTOM_COLOSSEUM_AI_BALANCED,
    .doublesCoreCount = 1,
    .members = {
        {
            .species = SPECIES_RAPIDASH,
            .heldItem = ITEM_NONE,
            .abilitySlot = 1,
            .nature = NATURE_JOLLY,
            .teraType = TYPE_FIRE,
            .points = { 0, 16, 0, 16, 0, 16 },
            .moves = { MOVE_FLAME_CHARGE, MOVE_FLAMETHROWER, MOVE_QUICK_ATTACK, MOVE_STOMP },
        },
        {
            .species = SPECIES_VAPOREON,
            .heldItem = ITEM_NONE,
            .abilitySlot = 0,
            .nature = NATURE_MODEST,
            .teraType = TYPE_WATER,
            .points = { 16, 0, 8, 16, 8, 0 },
            .moves = { MOVE_SURF, MOVE_AURORA_BEAM, MOVE_QUICK_ATTACK, MOVE_BITE },
        },
        {
            .species = SPECIES_EXEGGUTOR,
            .heldItem = ITEM_NONE,
            .abilitySlot = 0,
            .nature = NATURE_MODEST,
            .teraType = TYPE_GRASS,
            .points = { 16, 0, 8, 16, 8, 0 },
            .moves = { MOVE_GIGA_DRAIN, MOVE_PSYCHIC, MOVE_SEED_BOMB, MOVE_STUN_SPORE },
        },
        {
            .species = SPECIES_FLAREON,
            .heldItem = ITEM_NONE,
            .abilitySlot = 0,
            .nature = NATURE_ADAMANT,
            .teraType = TYPE_FIRE,
            .points = { 16, 16, 0, 0, 16, 0 },
            .moves = { MOVE_FLARE_BLITZ, MOVE_QUICK_ATTACK, MOVE_BITE, MOVE_FIRE_FANG },
        },
        {
            .species = SPECIES_JOLTEON,
            .heldItem = ITEM_NONE,
            .abilitySlot = 0,
            .nature = NATURE_TIMID,
            .teraType = TYPE_ELECTRIC,
            .points = { 0, 0, 0, 24, 0, 24 },
            .moves = { MOVE_THUNDERBOLT, MOVE_SHADOW_BALL, MOVE_QUICK_ATTACK, MOVE_THUNDER_WAVE },
        },
        {
            .species = SPECIES_WIGGLYTUFF,
            .heldItem = ITEM_NONE,
            .abilitySlot = 0,
            .nature = NATURE_MODEST,
            .teraType = TYPE_FAIRY,
            .points = { 16, 0, 8, 16, 8, 0 },
            .moves = { MOVE_DAZZLING_GLEAM, MOVE_HYPER_VOICE, MOVE_ICE_BEAM, MOVE_FLAMETHROWER },
        },
    },
};

/*
 * Two approachable warmup challengers for Gate Colosseum Standard (Cauldron Lv.0)
 * Rounds 1 and 2 so first-time players transition smoothly from the Opening
 * Exhibition into competitive Colosseum opponents (Rounds 3..6 + Leader Green).
 * Master Rank, Cauldron Lv.1+, and all other facilities bypass this warmup.
 */
static const struct CustomColosseumOpponentDef sGateWarmupOpponents[2] =
{
    [0] = {
        .nameUtf8 = "ルリ",
        .archetypeUtf8 = "入門バランス（もちものなし）",
        .gbaName = COMPOUND_STRING("RURI"),
        .trainerClass = TRAINER_CLASS_LASS_FRLG,
        .trainerPic = TRAINER_PIC_LASS_FRLG,
        .isLeader = FALSE,
        .rosterPolicy = CUSTOM_COLOSSEUM_ROSTER_FIXED,
        .aiStyle = CUSTOM_COLOSSEUM_AI_BALANCED,
        .doublesCoreCount = 1,
        .members = {
            {
                .species = SPECIES_PIKACHU,
                .heldItem = ITEM_NONE,
                .abilitySlot = 0,
                .nature = NATURE_TIMID,
                .teraType = TYPE_ELECTRIC,
                .points = { 0, 0, 0, 24, 0, 24 },
                .moves = { MOVE_THUNDERBOLT, MOVE_GRASS_KNOT, MOVE_QUICK_ATTACK, MOVE_THUNDER_WAVE },
            },
            {
                .species = SPECIES_ARCANINE,
                .heldItem = ITEM_NONE,
                .abilitySlot = 0,
                .nature = NATURE_ADAMANT,
                .teraType = TYPE_FIRE,
                .points = { 16, 20, 0, 0, 0, 12 },
                .moves = { MOVE_FLARE_BLITZ, MOVE_EXTREME_SPEED, MOVE_CRUNCH, MOVE_SNARL },
            },
            {
                .species = SPECIES_VAPOREON,
                .heldItem = ITEM_NONE,
                .abilitySlot = 0,
                .nature = NATURE_MODEST,
                .teraType = TYPE_WATER,
                .points = { 20, 0, 8, 20, 0, 0 },
                .moves = { MOVE_SURF, MOVE_ICE_BEAM, MOVE_SHADOW_BALL, MOVE_HELPING_HAND },
            },
            {
                .species = SPECIES_EXEGGUTOR,
                .heldItem = ITEM_NONE,
                .abilitySlot = 0,
                .nature = NATURE_MODEST,
                .teraType = TYPE_GRASS,
                .points = { 16, 0, 8, 24, 0, 0 },
                .moves = { MOVE_GIGA_DRAIN, MOVE_PSYCHIC, MOVE_FLAMETHROWER, MOVE_REFLECT },
            },
            {
                .species = SPECIES_GENGAR,
                .heldItem = ITEM_NONE,
                .abilitySlot = 0,
                .nature = NATURE_TIMID,
                .teraType = TYPE_GHOST,
                .points = { 0, 0, 0, 24, 0, 24 },
                .moves = { MOVE_SHADOW_BALL, MOVE_SLUDGE_BOMB, MOVE_DAZZLING_GLEAM, MOVE_ICY_WIND },
            },
            {
                .species = SPECIES_MACHAMP,
                .heldItem = ITEM_NONE,
                .abilitySlot = 1,
                .nature = NATURE_ADAMANT,
                .teraType = TYPE_FIGHTING,
                .points = { 20, 24, 4, 0, 0, 0 },
                .moves = { MOVE_DYNAMIC_PUNCH, MOVE_ROCK_SLIDE, MOVE_BULLET_PUNCH, MOVE_KNOCK_OFF },
            },
        },
    },
    [1] = {
        .nameUtf8 = "ゲンジロウ",
        .archetypeUtf8 = "中級・パワー＆タフネス",
        .gbaName = COMPOUND_STRING("GENJIRO"),
        .trainerClass = TRAINER_CLASS_HIKER_FRLG,
        .trainerPic = TRAINER_PIC_HIKER_FRLG,
        .isLeader = FALSE,
        .rosterPolicy = CUSTOM_COLOSSEUM_ROSTER_FIXED,
        .aiStyle = CUSTOM_COLOSSEUM_AI_BALANCED,
        .doublesCoreCount = 1,
        .members = {
            {
                .species = SPECIES_GYARADOS,
                .heldItem = ITEM_SITRUS_BERRY,
                .abilitySlot = 0,
                .nature = NATURE_ADAMANT,
                .teraType = TYPE_WATER,
                .points = { 16, 24, 0, 0, 0, 16 },
                .moves = { MOVE_WATERFALL, MOVE_ICE_FANG, MOVE_CRUNCH, MOVE_THUNDER_WAVE },
            },
            {
                .species = SPECIES_SCIZOR,
                .heldItem = ITEM_LUM_BERRY,
                .abilitySlot = 1,
                .nature = NATURE_ADAMANT,
                .teraType = TYPE_STEEL,
                .points = { 24, 24, 0, 0, 8, 0 },
                .moves = { MOVE_BULLET_PUNCH, MOVE_X_SCISSOR, MOVE_CLOSE_COMBAT, MOVE_SWORDS_DANCE },
            },
            {
                .species = SPECIES_RHYDON,
                .heldItem = ITEM_NONE,
                .abilitySlot = 0,
                .nature = NATURE_ADAMANT,
                .teraType = TYPE_GROUND,
                .points = { 24, 24, 8, 0, 0, 0 },
                .moves = { MOVE_HIGH_HORSEPOWER, MOVE_ROCK_SLIDE, MOVE_MEGAHORN, MOVE_HAMMER_ARM },
            },
            {
                .species = SPECIES_LUCARIO,
                .heldItem = ITEM_NONE,
                .abilitySlot = 0,
                .nature = NATURE_TIMID,
                .teraType = TYPE_FIGHTING,
                .points = { 0, 0, 0, 28, 0, 28 },
                .moves = { MOVE_AURA_SPHERE, MOVE_FLASH_CANNON, MOVE_DARK_PULSE, MOVE_VACUUM_WAVE },
            },
            {
                .species = SPECIES_SKARMORY,
                .heldItem = ITEM_LEFTOVERS,
                .abilitySlot = 1,
                .nature = NATURE_IMPISH,
                .teraType = TYPE_FLYING,
                .points = { 24, 0, 24, 0, 8, 0 },
                .moves = { MOVE_BODY_PRESS, MOVE_BRAVE_BIRD, MOVE_IRON_DEFENSE, MOVE_TAILWIND },
            },
            {
                .species = SPECIES_TYRANITAR,
                .heldItem = ITEM_CHOPLE_BERRY,
                .abilitySlot = 0,
                .nature = NATURE_ADAMANT,
                .teraType = TYPE_ROCK,
                .points = { 24, 24, 0, 0, 8, 0 },
                .moves = { MOVE_ROCK_SLIDE, MOVE_CRUNCH, MOVE_LOW_KICK, MOVE_ICE_PUNCH },
            },
        },
    },
};

static u8 GetTierForRental(u8 rentalId)
{
    // Out-of-range rental IDs fall back safely to Standard tier.
    if (rentalId >= CUSTOM_COLOSSEUM_RENTAL_COUNT)
        return COLOSSEUM_TIER_STANDARD;

    if (sRentalDefs[rentalId].restrictedPolicy == CUSTOM_RESTRICTED_UNLIMITED)
        return COLOSSEUM_TIER_UNRESTRICTED;
    if (sRentalDefs[rentalId].restrictedPolicy == CUSTOM_RESTRICTED_MAX_2)
        return COLOSSEUM_TIER_GS;

    return COLOSSEUM_TIER_STANDARD;
}

static const struct CustomColosseumOpponentDef *GetCurrentRoundOpponentDef(void)
{
    u8 baseTier;
    u8 effectiveTier;
    u8 poolIdx;
    u8 cauldron;
    u8 totalBattles;
    bool32 isLeader;

    // No opponent exists when no run is active or battleIndex is out of range.
    totalBattles = CustomColosseum_GetTotalBattlesInRun();
    if (!sRunState.runActive || sRunState.battleIndex >= totalBattles)
        return NULL;

    // Opening Exhibition always faces the dedicated approachable Welcome Challenger.
    if (sRunState.specialBattleKind == CUSTOM_MGBA_COLOSSEUM_SPECIAL_OPENING)
        return &sOpeningChallengerDef;

    cauldron = sRunState.cauldronLevel;
    if (cauldron > CUSTOM_COLOSSEUM_CAULDRON_MAX)
        cauldron = CUSTOM_COLOSSEUM_CAULDRON_MAX;

    // Gate Colosseum Standard (Cauldron Lv.0) opens with 2 warmup rounds before
    // entering the full competitive opponent pool on Rounds 3..6 (1 warmup in 4-round Full BO3).
    if (sRunState.specialBattleKind == CUSTOM_MGBA_COLOSSEUM_SPECIAL_NONE
     && sRunState.colosseumId == CUSTOM_COLOSSEUM_GATE
     && sRunState.rank == CUSTOM_COLOSSEUM_RANK_STANDARD
     && cauldron == 0u
     && sRunState.battleIndex < ((totalBattles <= CUSTOM_COLOSSEUM_BO3_FULL_BATTLES) ? 1u : ARRAY_COUNT(sGateWarmupOpponents)))
    {
        return &sGateWarmupOpponents[sRunState.battleIndex];
    }

    // Factory Colosseum dynamically matches opponent tier to the chosen Rental's rule tier.
    if (sRunState.colosseumId == CUSTOM_COLOSSEUM_FACTORY
     && sRunState.entrySource == CUSTOM_COLOSSEUM_ENTRY_RENTAL)
        baseTier = GetTierForRental(sRunState.entryIndex);
    else
        baseTier = GetTierForColosseum((enum CustomColosseumId)sRunState.colosseumId);

    // Final round faces the tier-matched Colosseum Leader (Master at >= 325%).
    isLeader = CustomColosseum_IsLeaderBattleIndex(
        sRunState.battleIndex,
        (enum CustomColosseumMatchFormat)sRunState.matchFormat);
    if (isLeader)
    {
        enum CustomColosseumId leaderCup = (enum CustomColosseumId)sRunState.colosseumId;
        enum CustomColosseumRank effRank = (cauldron >= 13u)
            ? CUSTOM_COLOSSEUM_RANK_MASTER
            : (enum CustomColosseumRank)sRunState.rank;

        if (sRunState.colosseumId == CUSTOM_COLOSSEUM_FACTORY
         && sRunState.entrySource == CUSTOM_COLOSSEUM_ENTRY_RENTAL)
        {
            if (baseTier == COLOSSEUM_TIER_UNRESTRICTED)
                leaderCup = CUSTOM_COLOSSEUM_STARVIEW;
            else if (baseTier == COLOSSEUM_TIER_GS)
                leaderCup = CUSTOM_COLOSSEUM_CASTLE;
        }
        return CustomColosseum_GetLeaderOpponentDefForRank(leaderCup, effRank);
    }

    // High-intensity boss rush: 325% (step 13) Semifinal and 350% (step 14) late rounds summon cross-cup Master Leaders.
    {
        u8 semiIdx = (u8)(totalBattles - 2u);
        u8 rushStartIdx = (totalBattles <= CUSTOM_COLOSSEUM_BO3_FULL_BATTLES) ? 1u : 3u;
        if (cauldron == 13u && sRunState.battleIndex == semiIdx)
            return PickCrossCupMasterLeader((enum CustomColosseumId)sRunState.colosseumId, 0u);
        if (cauldron >= 14u && sRunState.battleIndex >= rushStartIdx)
            return PickCrossCupMasterLeader((enum CustomColosseumId)sRunState.colosseumId, (u8)(sRunState.battleIndex - rushStartIdx));
    }

    // Progressive opponent tier rank-up at SS/EX intensities [300%..350%]; 275% (step 11) keeps native cup tier.
    effectiveTier = baseTier;
    if (cauldron == 12u)
    {
        u8 gsStart = (totalBattles <= CUSTOM_COLOSSEUM_BO3_FULL_BATTLES) ? 2u : 3u;
        if (sRunState.battleIndex >= gsStart && effectiveTier < COLOSSEUM_TIER_GS)
            effectiveTier = COLOSSEUM_TIER_GS;
    }
    else if (cauldron == 13u)
    {
        u8 unresStart = (totalBattles <= CUSTOM_COLOSSEUM_BO3_FULL_BATTLES) ? 1u : 2u;
        if (effectiveTier < COLOSSEUM_TIER_GS)
            effectiveTier = COLOSSEUM_TIER_GS;
        if (sRunState.battleIndex >= unresStart && effectiveTier < COLOSSEUM_TIER_UNRESTRICTED)
            effectiveTier = COLOSSEUM_TIER_UNRESTRICTED;
    }
    else if (cauldron >= 14u)
    {
        effectiveTier = COLOSSEUM_TIER_UNRESTRICTED;
    }

    poolIdx = sRunState.opponentOrder[sRunState.battleIndex];
    if (poolIdx >= CUSTOM_COLOSSEUM_REGULAR_POOL_PER_TIER)
        poolIdx = 0;

    return &sRegularOpponents[effectiveTier][poolIdx];
}

/* =========================================================================
 * Static catalogs & rule construction
 * ========================================================================= */

const struct CustomColosseumCupDef *CustomColosseum_GetCupDef(enum CustomColosseumId colosseumId)
{
    // Guard out-of-range Colosseum IDs.
    if (colosseumId >= CUSTOM_COLOSSEUM_COUNT)
        return NULL;

    return &sCupDefs[colosseumId];
}

const struct CustomColosseumRentalDef *CustomColosseum_GetRentalDef(u8 rentalId)
{
    // Guard out-of-range Rental Team IDs.
    if (rentalId >= CUSTOM_COLOSSEUM_RENTAL_COUNT)
        return NULL;

    return &sRentalDefs[rentalId];
}

const struct CustomColosseumShopDef *CustomColosseum_GetShopDef(u8 shopId)
{
    // Guard out-of-range Shop IDs.
    if (shopId >= CUSTOM_COLOSSEUM_SHOP_COUNT)
        return NULL;

    return &sShopDefs[shopId];
}

enum CustomItemRankTier CustomColosseum_GetItemRankTier(enum Item item)
{
    // Return NONE for ITEM_NONE or out-of-range item IDs.
    if (item == ITEM_NONE || item >= ITEMS_COUNT)
        return CUSTOM_ITEM_RANK_NONE;

    return (enum CustomItemRankTier)sCustomItemRankTier[item];
}

u16 CustomColosseum_GetBattleItemCount(void)
{
    return CUSTOM_COLOSSEUM_BATTLE_ITEM_COUNT;
}

const struct CustomColosseumBattleItemEntry *CustomColosseum_GetBattleItemByIndex(u16 index)
{
    if (index >= CUSTOM_COLOSSEUM_BATTLE_ITEM_COUNT)
        return NULL;

    return &sCustomColosseumBattleItems[index];
}

const struct CustomColosseumBattleItemEntry *CustomColosseum_FindBattleItem(enum Item item)
{
    u16 plusOne;

    // Reject ITEM_NONE and out-of-range item IDs before indexing ROM table.
    if (item == ITEM_NONE || item >= ITEMS_COUNT)
        return NULL;

    plusOne = sCustomItemCatalogIndexPlusOne[item];
    if (plusOne == 0u || plusOne > CUSTOM_COLOSSEUM_BATTLE_ITEM_COUNT)
        return NULL;

    return &sCustomColosseumBattleItems[plusOne - 1u];
}

u8 CustomColosseum_CountClearedBaseCups(void)
{
    EnsureSaveReady();
    return CountClearedBaseCups();
}

bool32 CustomColosseum_IsCastleCleared(void)
{
    const struct CustomColosseumSaveData *save;

    EnsureSaveReady();
    save = &gSaveBlock3Ptr->custom.colosseum;
    return (save->cups[CUSTOM_COLOSSEUM_CASTLE].singlesClearRank > 0
         || save->cups[CUSTOM_COLOSSEUM_CASTLE].doublesClearRank > 0);
}

bool32 CustomColosseum_IsShopGateSatisfied(enum CustomColosseumShopGate gate)
{
    EnsureSaveReady();
    if (CustomColosseum_IsSandboxUnlocked())
        return TRUE;

    switch (gate)
    {
    case CUSTOM_COLOSSEUM_SHOP_GATE_NONE:
        return TRUE;
    case CUSTOM_COLOSSEUM_SHOP_GATE_CLEAR_1:
        return CountClearedNonStarviewCups() >= 1u;
    case CUSTOM_COLOSSEUM_SHOP_GATE_CLEAR_2:
        return CountClearedNonStarviewCups() >= 2u;
    case CUSTOM_COLOSSEUM_SHOP_GATE_CASTLE_OR_3:
        return CustomColosseum_IsCastleCleared() || CountClearedNonStarviewCups() >= 3u;
    case CUSTOM_COLOSSEUM_SHOP_GATE_CASTLE_CLEAR:
        return CustomColosseum_IsCastleCleared();
    default:
        return FALSE;
    }
}

bool32 CustomColosseum_IsBattleItemOwned(enum Item item)
{
    if (CustomColosseum_FindBattleItem(item) == NULL)
        return FALSE;

    EnsureSaveReady();
    if (CustomOwnedItems_IsManagedItem(item))
        return CustomOwnedItems_HasItem(item);

    return CheckBagHasItem(item, 1);
}

bool32 CustomColosseum_IsBattleItemUnlocked(enum Item item)
{
    const struct CustomColosseumBattleItemEntry *entry = CustomColosseum_FindBattleItem(item);

    if (entry == NULL)
        return FALSE;

    EnsureSaveReady();
    if (CustomColosseum_IsBattleItemOwned(item))
        return TRUE;

    return CustomColosseum_IsShopGateSatisfied((enum CustomColosseumShopGate)entry->gate);
}

u16 CustomColosseum_GetBattleItemEffectiveCostBp(enum Item item)
{
    const struct CustomColosseumBattleItemEntry *entry = CustomColosseum_FindBattleItem(item);

    if (entry == NULL)
        return 0u;

    EnsureSaveReady();
#if CUSTOM_ECONOMY
    return CustomEconomy_GetEffectiveBpCost(CUSTOM_ECON_CAT_ITEM_PACK, entry->costBp);
#else
    return entry->costBp;
#endif
}

enum CustomColosseumResult CustomColosseum_PurchaseBattleItem(enum Item item)
{
    const struct CustomColosseumBattleItemEntry *entry = CustomColosseum_FindBattleItem(item);

    // Reject unknown or non-competitive items.
    if (entry == NULL)
        return CUSTOM_COLOSSEUM_ERR_INVALID_ARG;

    EnsureSaveReady();

    // Prevent double purchase of an already-owned item.
    if (CustomColosseum_IsBattleItemOwned(item))
        return CUSTOM_COLOSSEUM_ERR_ALREADY_UNLOCKED;

    // Require Colosseum progression unlock gate before allowing BP purchase.
    if (!CustomColosseum_IsShopGateSatisfied((enum CustomColosseumShopGate)entry->gate))
        return CUSTOM_COLOSSEUM_ERR_LOCKED_SHOP;

    // Deduct BP atomically, honoring ITEM_PACK_FREE (bit 19) and SANDBOX_UNLOCK (bit 11).
#if CUSTOM_ECONOMY
    if (!CustomEconomy_TrySpendBp(CUSTOM_ECON_CAT_ITEM_PACK, entry->costBp, NULL))
        return CUSTOM_COLOSSEUM_ERR_INSUFFICIENT_BP;
#else
    if (!CustomColosseum_TrySpendBp(entry->costBp))
        return CUSTOM_COLOSSEUM_ERR_INSUFFICIENT_BP;
#endif

    // Grant ownership in 1-bit infinite pool (and vanilla bag when Owned Items mode is OFF).
    if (CustomOwnedItems_IsManagedItem(item))
        CustomOwnedItems_GrantItem(item);
    else
        AddBagItem(item, 1);

#if CUSTOM_QUEST
    CustomQuest_EvaluateAndNotify();
#endif

    return CUSTOM_COLOSSEUM_OK;
}

u16 CustomColosseum_CountOwnedBattleItems(void)
{
    u16 i;
    u16 count = 0u;

    if (!CustomSave_IsValid())
        return 0u;

    for (i = 0u; i < CUSTOM_COLOSSEUM_BATTLE_ITEM_COUNT; i++)
    {
        if (CustomColosseum_IsBattleItemOwned((enum Item)sCustomColosseumBattleItems[i].item))
            count++;
    }
    return count;
}

const struct CustomColosseumOpponentDef *CustomColosseum_GetRegularOpponentDef(u8 tier, u8 index)
{
    // Guard out-of-range tier or trainer slot index.
    if (tier >= COLOSSEUM_TIER_COUNT || index >= CUSTOM_COLOSSEUM_REGULAR_POOL_PER_TIER)
        return NULL;

    return &sRegularOpponents[tier][index];
}

const struct CustomColosseumOpponentDef *CustomColosseum_GetLeaderOpponentDef(enum CustomColosseumId colosseumId)
{
    return CustomColosseum_GetLeaderOpponentDefForRank(colosseumId, CUSTOM_COLOSSEUM_RANK_STANDARD);
}

const struct CustomColosseumOpponentDef *CustomColosseum_GetLeaderOpponentDefForRank(enum CustomColosseumId colosseumId, enum CustomColosseumRank rank)
{
    // Guard out-of-range Colosseum IDs.
    if (colosseumId >= CUSTOM_COLOSSEUM_COUNT)
        return NULL;

    // Master Rank faces upgraded rematch Leader teams with distinct synergy and shiny aces.
    if (rank == CUSTOM_COLOSSEUM_RANK_MASTER)
        return &sMasterLeaderOpponents[colosseumId];

    return &sLeaderOpponents[colosseumId];
}

bool32 CustomColosseum_GetLeaderPreviewRoster(
    enum CustomColosseumId colosseumId,
    enum CustomColosseumId previewLeaderCup,
    enum CustomColosseumFormat format,
    enum CustomColosseumRank rank,
    u8 cauldronLevel,
    struct CustomColosseumMonSpec outMembers[PARTY_SIZE],
    const char **outNameUtf8,
    const char **outArchetypeUtf8)
{
    u8 poolGroup;
    u8 roundBand;
    bool32 isDynamic;
    u16 activeFlags;
    u32 i;
    const struct CustomColosseumRosterPool *pool = NULL;

    if (colosseumId >= CUSTOM_COLOSSEUM_COUNT
     || previewLeaderCup >= CUSTOM_COLOSSEUM_COUNT
     || format >= CUSTOM_COLOSSEUM_FORMAT_COUNT
     || rank >= CUSTOM_COLOSSEUM_RANK_COUNT
     || outMembers == NULL)
        return FALSE;

    if (cauldronLevel > CUSTOM_COLOSSEUM_CAULDRON_MAX)
        cauldronLevel = CUSTOM_COLOSSEUM_CAULDRON_MAX;

    poolGroup = (previewLeaderCup == CUSTOM_COLOSSEUM_FACTORY)
        ? COLOSSEUM_POOL_GROUP_FACTORY_LEADER
        : GetPoolGroupForColosseum(previewLeaderCup);
    if (poolGroup >= COLOSSEUM_POOL_GROUP_COUNT)
        return FALSE;

    // Mirror Battle 7 pool selection in CustomColosseum_PrepareCurrentBattle() + SelectGeneratedRosterPool():
    //   - 100% (step 4): dedicated tier-calibrated LEADER_100_STD / LEADER_100_MST fixed pool.
    //   - High-intensity steps (effective rank tier > 10, e.g. 275%..350% or Starview 150%+):
    //     curated peak LEADER_STD / LEADER_MST fixed pool (cauldron >= 13 promotes to MST).
    //   - Dynamic non-100% steps (effective rank tier <= 10): display the calibrated LEADER_100_*
    //     facility baseline with a dynamic-intensity subtitle instead of legacy static teams.
    isDynamic = (cauldronLevel != CUSTOM_COLOSSEUM_CAULDRON_NEUTRAL
              && CustomColosseum_GetCupIntensityRankTier(colosseumId, cauldronLevel) <= 10u);
    if (cauldronLevel == CUSTOM_COLOSSEUM_CAULDRON_NEUTRAL || isDynamic)
    {
        roundBand = (rank == CUSTOM_COLOSSEUM_RANK_MASTER)
            ? COLOSSEUM_ROSTER_BAND_LEADER_100_MST
            : COLOSSEUM_ROSTER_BAND_LEADER_100_STD;
    }
    else
    {
        roundBand = (rank == CUSTOM_COLOSSEUM_RANK_MASTER || cauldronLevel >= 13u)
            ? COLOSSEUM_ROSTER_BAND_LEADER_MST
            : COLOSSEUM_ROSTER_BAND_LEADER_STD;
    }

    activeFlags = ComputeActiveRosterCondFlags(sCupDefs[previewLeaderCup].allowedGimmickMask);
    for (i = 0; i < CUSTOM_COLOSSEUM_GENERATED_POOL_COUNT; i++)
    {
        const struct CustomColosseumRosterPool *cand = &sGeneratedRosterPools[i];
        if (cand->poolGroup == poolGroup
         && cand->format == format
         && cand->roundBand == roundBand
         && cand->trainerIndex == 0u
         && cand->memberCount == PARTY_SIZE
         && RosterCondMatches(&cand->unlockCond, activeFlags, cauldronLevel))
        {
            pool = cand;
            break;
        }
    }
    if (pool == NULL)
        return FALSE;

    for (i = 0; i < PARTY_SIZE; i++)
    {
        const struct CustomColosseumRosterMember *mem = &sGeneratedRosterMembers[pool->memberOffset + i];
        u16 setId;
        struct CustomColosseumMonSpec spec;
        bool8 dummyCore = FALSE;
        bool8 dummyDecoy = FALSE;
        u32 o;

        if (mem->setRefCount == 0u)
            return FALSE;
        setId = sGeneratedRosterSetRefs[mem->setRefOffset].setId;
        spec = sGeneratedRosterSets[setId];

        for (o = 0; o < pool->overlayCount; o++)
        {
            const struct CustomColosseumRosterOverlay *ovl = &sGeneratedRosterOverlays[pool->overlayOffset + o];
            if (ovl->slotId != (u8)i)
                continue;
            if ((ovl->cond.reqFlags & COLOSSEUM_ROSTER_COND_PASSIVE_SLOT_ACTIVE) != 0u)
                continue;
            if (!RosterCondMatches(&ovl->cond, activeFlags, cauldronLevel))
                continue;
            ApplyRosterOverlayToSlot(ovl, &spec, &dummyCore, &dummyDecoy);
        }
        outMembers[i] = spec;
    }

    if (outNameUtf8 != NULL)
        *outNameUtf8 = pool->nameUtf8;
    if (outArchetypeUtf8 != NULL)
        *outArchetypeUtf8 = isDynamic ? "本気度連動・動的編成" : pool->archetypeUtf8;

    return TRUE;
}

/*
 * Looks up the 2-element generated ROM variant array (Patterns B and C) for a
 * base opponent pointer, returning NULL when no extra variants exist.
 */
static const struct CustomColosseumOpponentDef *FindOpponentVariantTable(const struct CustomColosseumOpponentDef *baseOpp)
{
    const struct CustomColosseumOpponentDef *regStart = &sRegularOpponents[0][0];
    const struct CustomColosseumOpponentDef *regEnd = regStart + (COLOSSEUM_TIER_COUNT * CUSTOM_COLOSSEUM_REGULAR_POOL_PER_TIER);

    if (baseOpp == NULL)
        return NULL;

    // Regular pool opponents map directly by pointer offset into sRegularOpponentVariants.
    if (baseOpp >= regStart && baseOpp < regEnd)
    {
        u32 flatIdx = (u32)(baseOpp - regStart);
        u32 tier = flatIdx / CUSTOM_COLOSSEUM_REGULAR_POOL_PER_TIER;
        u32 idx = flatIdx % CUSTOM_COLOSSEUM_REGULAR_POOL_PER_TIER;
        return sRegularOpponentVariants[tier][idx];
    }

    // Explicitly variant-enabled exception bosses (Factory Giovanni, Starview Red).
    if (baseOpp == &sLeaderOpponents[CUSTOM_COLOSSEUM_FACTORY])
        return sExceptionLeaderVariants[COLOSSEUM_VAR_LEADER_STD_FACTORY];
    if (baseOpp == &sMasterLeaderOpponents[CUSTOM_COLOSSEUM_FACTORY])
        return sExceptionLeaderVariants[COLOSSEUM_VAR_LEADER_MST_FACTORY];
    if (baseOpp == &sLeaderOpponents[CUSTOM_COLOSSEUM_STARVIEW])
        return sExceptionLeaderVariants[COLOSSEUM_VAR_LEADER_STD_STARVIEW];
    if (baseOpp == &sMasterLeaderOpponents[CUSTOM_COLOSSEUM_STARVIEW])
        return sExceptionLeaderVariants[COLOSSEUM_VAR_LEADER_MST_STARVIEW];

    return NULL;
}

/*
 * Applies a 32-bit SplitMix-style avalanche to spread per-round variant rolls
 * evenly across {0, 1, 2} even when consecutive attempt counts differ by 1.
 */
static u32 MixVariantHash(u32 x)
{
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return x;
}

/*
 * Computes a non-zero per-run entropy seed for weighted set_id selection so
 * repeated playthroughs—including wiped fresh saves on FIRST_MEETING—still
 * vary competitive builds while staying idempotent within each round.
 *
 * Preconditions:
 *   gSaveBlock2Ptr is valid and sRunState cup/format/rank fields are populated.
 * Returns:
 *   Non-zero 32-bit mixed seed stored in sRunState.runRosterSeed.
 */
static u32 RollRunRosterSeed(void)
{
    u32 trainerId = ((u32)gSaveBlock2Ptr->playerTrainerId[0])
                  | ((u32)gSaveBlock2Ptr->playerTrainerId[1] << 8)
                  | ((u32)gSaveBlock2Ptr->playerTrainerId[2] << 16)
                  | ((u32)gSaveBlock2Ptr->playerTrainerId[3] << 24);
    u32 seed = (((u32)Random() << 16) ^ (u32)Random())
             ^ trainerId
             ^ gMain.vblankCounter1
             ^ ((u32)sRunState.colosseumId << 24)
             ^ ((u32)sRunState.format << 20)
             ^ ((u32)sRunState.rank << 16)
             ^ (sColosseumVariantSeq * 0x9E3779B9u);

    seed = MixVariantHash(seed);
    // Guarantee non-zero sentinel so callers can distinguish active runs from idle.
    return (seed != 0u) ? seed : 0xA5A55A5Au;
}

/*
 * Pre-rolls per-round roster variant indices [0..2] and the per-run weighted
 * set seed once at run start so Intermission preview, Team Preview, and battle
 * stay consistent within a round.
 * First-ever runs (FIRST_MEETING) stay on canonical Pattern A (archetype 0)
 * while still rolling a fresh runRosterSeed so multi-set species vary even
 * across brand-new/wiped save playthroughs.
 */
static void AssignRunOpponentVariants(void)
{
    u32 r;
    u32 baseSeed;

    memset(sRunState.opponentVariants, 0, sizeof(sRunState.opponentVariants));
    sRunState.activeVariantIndex = 0u;
    sRunState.runRosterSeed = 0u;

    // Opening Exhibition always uses fixed Pattern A.
    if (sRunState.specialBattleKind == CUSTOM_MGBA_COLOSSEUM_SPECIAL_OPENING)
        return;

    sColosseumVariantSeq++;
    // Always roll per-run set entropy before FIRST_MEETING returns so wiped saves vary sets.
    sRunState.runRosterSeed = RollRunRosterSeed();

    // Sparring stays on Pattern A for the first session bout, then rotates across A/B/C.
    if (sRunState.specialBattleKind == CUSTOM_MGBA_COLOSSEUM_SPECIAL_SPARRING)
    {
        if (sSparringAttempts == 0u)
            return;
        baseSeed = (((u32)Random() << 16) ^ (u32)Random())
                 ^ ((u32)sRunState.format << 20)
                 ^ ((u32)sSparringAttempts << 8)
                 ^ (sColosseumVariantSeq * 0x9E3779B9u);
        sRunState.opponentVariants[0] = (u8)(MixVariantHash(baseSeed) % CUSTOM_COLOSSEUM_ROSTER_VARIANT_COUNT);
        return;
    }

    // Standard 7-battle Colosseum run: inspect persistent cup history to distinguish first run vs retry/rematch.
    {
        const struct CustomColosseumSaveData *save = &gSaveBlock3Ptr->custom.colosseum;
        const struct CustomColosseumCupRecord *rec = CustomSave_GetColosseumCupRecordConst(&gSaveBlock3Ptr->custom, sRunState.colosseumId);
        bool32 isDoubles = (sRunState.format == CUSTOM_COLOSSEUM_FORMAT_DOUBLES);
        u16 clears = (rec != NULL) ? (isDoubles ? rec->doublesClears : rec->singlesClears) : 0u;
        u8 attempts = (rec != NULL) ? (isDoubles ? rec->doublesAttempts : rec->singlesAttempts) : 0u;
        u8 lostFlag = isDoubles
            ? CUSTOM_COLOSSEUM_CUP_FLAG_DOUBLES_LAST_LOST
            : CUSTOM_COLOSSEUM_CUP_FLAG_SINGLES_LAST_LOST;

        // First-ever attempt in this cup/format presents canonical Pattern A rosters.
        if (rec == NULL || (clears == 0u && attempts == 0u && (rec->flags & lostFlag) == 0u))
            return;

        baseSeed = (((u32)Random() << 16) ^ (u32)Random())
                 ^ ((u32)sRunState.colosseumId << 24)
                 ^ ((u32)sRunState.format << 20)
                 ^ ((u32)sRunState.rank << 16)
                 ^ ((u32)(save->totalWins + save->totalLosses) << 12)
                 ^ ((u32)attempts << 6)
                 ^ ((u32)clears << 2)
                 ^ (sColosseumVariantSeq * 0x9E3779B9u);

        for (r = 0; r < CUSTOM_COLOSSEUM_BATTLES_PER_CUP; r++)
        {
            u32 h = MixVariantHash(baseSeed ^ ((r + 1u) * 0x9E3779B9u));
            sRunState.opponentVariants[r] = (u8)(h % CUSTOM_COLOSSEUM_ROSTER_VARIANT_COUNT);
        }
    }
}

bool32 CustomColosseum_OpponentAllowsRosterVariants(const struct CustomColosseumOpponentDef *opp)
{
    // Guard NULL opponent pointer.
    if (opp == NULL)
        return FALSE;

    // Explicit per-opponent overrides take precedence over the default boss flag.
    if (opp->rosterPolicy == CUSTOM_COLOSSEUM_ROSTER_FIXED)
        return FALSE;
    if (opp->rosterPolicy == CUSTOM_COLOSSEUM_ROSTER_VARIANT_POOL)
        return TRUE;

    // AUTO default: regular NPCs vary across 3 rosters; Colosseum Leaders stay fixed.
    return !opp->isLeader;
}

u8 CustomColosseum_GetOpponentVariantCount(const struct CustomColosseumOpponentDef *baseOpp)
{
    // Guard NULL opponent pointer.
    if (baseOpp == NULL)
        return 0u;

    // Report 3 only when both policy and generated variant table enable extra patterns.
    if (CustomColosseum_OpponentAllowsRosterVariants(baseOpp)
     && FindOpponentVariantTable(baseOpp) != NULL)
        return CUSTOM_COLOSSEUM_ROSTER_VARIANT_COUNT;

    return 1u;
}

const struct CustomColosseumOpponentDef *CustomColosseum_GetOpponentVariantDef(const struct CustomColosseumOpponentDef *baseOpp, u8 variantIndex)
{
    const struct CustomColosseumOpponentDef *table;

    // Guard NULL base pointer.
    if (baseOpp == NULL)
        return NULL;

    // Variant 0 always maps to the canonical base definition.
    if (variantIndex == 0u)
        return baseOpp;

    // Reject extra variants when out of range or disabled by boss/fixed policy.
    if (variantIndex >= CUSTOM_COLOSSEUM_ROSTER_VARIANT_COUNT
     || !CustomColosseum_OpponentAllowsRosterVariants(baseOpp))
        return NULL;

    table = FindOpponentVariantTable(baseOpp);
    if (table == NULL)
        return NULL;

    return &table[variantIndex - 1u];
}

u8 CustomColosseum_GetActiveVariantIndex(void)
{
    const struct CustomColosseumOpponentDef *baseOpp;
    u8 vIdx;

    // Idle run or out-of-range round defaults cleanly to Pattern 0.
    if (!sRunState.runActive || sRunState.battleIndex >= CUSTOM_COLOSSEUM_BATTLES_PER_CUP)
        return 0u;

    // 3-layer synthesized rosters store their resolved archetype index directly.
    if (sRunState.activeSynthOppValid)
        return sRunState.activeVariantIndex;

    // Clamp fixed opponents strictly to Pattern 0 regardless of pre-rolled slot value.
    baseOpp = GetCurrentRoundOpponentDef();
    if (baseOpp == NULL || CustomColosseum_GetOpponentVariantCount(baseOpp) <= 1u)
        return 0u;

    vIdx = sRunState.opponentVariants[sRunState.battleIndex];
    if (vIdx >= CUSTOM_COLOSSEUM_ROSTER_VARIANT_COUNT)
        vIdx = 0u;

    return vIdx;
}

u8 CustomColosseum_GetActiveDecoyMask(void)
{
    // Return 0 when idle or running on legacy opponent tables.
    if (!sRunState.runActive || !sRunState.activeSynthOppValid)
        return 0u;

    return (u8)(sRunState.activeDecoyMask & 0x3Fu);
}

u8 CustomColosseum_GetActiveBattleCoreMask(void)
{
    // Return 0 when idle or running on legacy opponent tables.
    if (!sRunState.runActive || !sRunState.activeSynthOppValid)
        return 0u;

    return (u8)(sRunState.activeBattleCoreMask & 0x3Fu);
}

u16 CustomColosseum_GetActiveRosterPoolIndex(void)
{
    if (!sRunState.runActive || !sRunState.activeSynthOppValid)
        return CUSTOM_COLOSSEUM_ROSTER_POOL_NONE;

    return sRunState.activeRosterPoolIdx;
}

u16 CustomColosseum_GetActiveRosterComboMask(void)
{
    if (!sRunState.runActive || !sRunState.activeSynthOppValid)
        return 0u;

    return sRunState.activeRosterComboMask;
}

u16 CustomColosseum_GetActiveRosterSetId(u8 slotIndex)
{
    // Guard idle run, legacy path, or out-of-range party slot.
    if (!sRunState.runActive || !sRunState.activeSynthOppValid || slotIndex >= PARTY_SIZE)
        return CUSTOM_COLOSSEUM_ROSTER_SET_NONE;

    return sRunState.activeRosterSetIds[slotIndex];
}

u32 CustomColosseum_GetRunRosterSeed(void)
{
    // Idle state has no active per-run seed.
    if (!sRunState.runActive)
        return 0u;

    return sRunState.runRosterSeed;
}

const struct CustomColosseumOpponentDef *CustomColosseum_GetActiveOpponentVariantDef(void)
{
    const struct CustomColosseumOpponentDef *baseOpp;
    const struct CustomColosseumOpponentDef *varDef;
    u8 vIdx;

    // Return NULL when idle or no valid opponent exists for the active round.
    if (!sRunState.runActive)
        return NULL;

    // Prefer synthesized 3-layer opponent descriptor when active for this round.
    if (sRunState.activeSynthOppValid)
        return &sRunState.activeSynthOppDef;

    baseOpp = GetCurrentRoundOpponentDef();
    if (baseOpp == NULL)
        return NULL;

    vIdx = CustomColosseum_GetActiveVariantIndex();
    varDef = CustomColosseum_GetOpponentVariantDef(baseOpp, vIdx);
    return (varDef != NULL) ? varDef : baseOpp;
}

u8 CustomColosseum_GetPickCount(enum CustomColosseumFormat format)
{
    // Doubles uses 6->4 selection; Singles uses 6->3 selection.
    if (format == CUSTOM_COLOSSEUM_FORMAT_DOUBLES)
        return CUSTOM_COLOSSEUM_DOUBLES_PICK_COUNT;

    return CUSTOM_COLOSSEUM_SINGLES_PICK_COUNT;
}

bool32 CustomColosseum_BuildBattleRules(enum CustomColosseumId colosseumId, enum CustomColosseumFormat format, struct CustomBattleRules *outRules)
{
    const struct CustomColosseumCupDef *cup;

    // Guard NULL output and out-of-range cup/format selectors.
    if (outRules == NULL || colosseumId >= CUSTOM_COLOSSEUM_COUNT || format >= CUSTOM_COLOSSEUM_FORMAT_COUNT)
        return FALSE;

    cup = &sCupDefs[colosseumId];

    // Configure strict competitive clauses + Lv50 normalization + cup legend policy.
    memset(outRules, 0, sizeof(*outRules));
    outRules->allowDuplicateHeldItems = FALSE;
    outRules->allowDuplicateSpecies = FALSE;
    outRules->allowEggs = FALSE;
    outRules->minPartySize = CustomColosseum_GetPickCount(format);
    outRules->maxPartySize = PARTY_SIZE;
    outRules->normalizeLevel = 50u;
    outRules->restrictedPolicy = cup->restrictedPolicy;
    outRules->useContextCost = TRUE;
    outRules->isDoublesRule = (format == CUSTOM_COLOSSEUM_FORMAT_DOUBLES) ? TRUE : FALSE;
    outRules->isInverseRule = (cup->specialRule == CUSTOM_COLOSSEUM_RULE_REVERSE) ? TRUE : FALSE;
    outRules->allowedGimmickMask = cup->allowedGimmickMask;
    // Standard non-restricted cups allow S+ and below (including Mythicals <= S+) while blocking SS-..EX.
    if (cup->restrictedPolicy == CUSTOM_RESTRICTED_NONE)
    {
        outRules->maxSpeciesCostQuarter = CUSTOM_RULE_COST_MAX_BELOW_SS_MINUS;
        outRules->useBaseSpeciesCap = TRUE;
    }

    return TRUE;
}

bool32 CustomColosseum_BuildActiveRunRules(struct CustomBattleRules *outRules)
{
    const struct CustomColosseumCupDef *cup;

    // Reject NULL output or calls outside an active Colosseum challenge run.
    if (outRules == NULL || !sRunState.runActive)
        return FALSE;

    // Seed baseline cup/format clauses before applying active-run overrides.
    if (!CustomColosseum_BuildBattleRules((enum CustomColosseumId)sRunState.colosseumId,
                                          (enum CustomColosseumFormat)sRunState.format,
                                          outRules))
        return FALSE;

    cup = &sCupDefs[sRunState.colosseumId];

    // Factory Colosseum honors the chosen rental team's policy tier (Standard / GS / Unlimited).
    if (cup->rentalOnly && sRunState.entrySource == CUSTOM_COLOSSEUM_ENTRY_RENTAL)
    {
        const struct CustomColosseumRentalDef *rental = CustomColosseum_GetRentalDef(sRunState.entryIndex);
        if (rental != NULL)
            outRules->restrictedPolicy = rental->restrictedPolicy;
    }
    // Neon Colosseum allows restricted/mythical mons legally acquired via Neon Trade.
    else if (cup->specialRule == CUSTOM_COLOSSEUM_RULE_NEON_TRADE)
    {
        outRules->restrictedPolicy = CUSTOM_RESTRICTED_UNLIMITED;
    }
    // High-intensity Fiend's Cauldron relaxes player restricted-legend policy when effective opponent tier reaches SS/EX.
    else
    {
        u8 effTier = CustomColosseum_GetCupIntensityRankTier((enum CustomColosseumId)sRunState.colosseumId, sRunState.cauldronLevel);
        if (effTier >= 13u)
            outRules->restrictedPolicy = CUSTOM_RESTRICTED_UNLIMITED;
        else if (effTier >= 12u && outRules->restrictedPolicy == CUSTOM_RESTRICTED_NONE)
            outRules->restrictedPolicy = CUSTOM_RESTRICTED_MAX_2;
    }

    // Lift the S+ single-species rank cap whenever GS or Unlimited policy is active.
    if (outRules->restrictedPolicy != CUSTOM_RESTRICTED_NONE)
        outRules->maxSpeciesCostQuarter = 0u;

    // Returns TRUE once outRules matches the active run's effective preview rules.
    return TRUE;
}

u64 CustomColosseum_ComputeAiFlagsForBattle(
    enum CustomColosseumFormat format,
    enum CustomColosseumRank rank,
    u8 battleIndex,
    enum CustomColosseumAiStyle aiStyle)
{
    bool32 isDoubles = (format == CUSTOM_COLOSSEUM_FORMAT_DOUBLES);

    /*
     * Host-side HPTL search owns live strength and policy progression.
     * Keep ROM AI_FLAG_* strictly as a single clean fallback baseline for
     * non-mGBA / error paths, excluding flags that distort move/switch scoring
     * (CONSERVATIVE, RANDOMIZE_SWITCHIN, PREDICTION, ACE_POKEMON) and the
     * upstream out-of-bounds crash bug (DEEP_PARTNER_THINKING).
     */
    u64 flags = AI_FLAG_BASIC_TRAINER
              | AI_FLAG_TRY_TO_2HKO
              | AI_FLAG_HP_AWARE
              | AI_FLAG_SMART_MON_CHOICES
              | AI_FLAG_SMART_TERA
              | AI_FLAG_KNOW_OPPONENT_PARTY
              | AI_FLAG_SMART_SWITCHING
              | AI_FLAG_ASSUMPTIONS
              | AI_FLAG_PP_STALL_PREVENTION;

    (void)rank;
    (void)battleIndex;
    (void)aiStyle;

    // Enable Doubles partner awareness whenever Doubles format is active.
    if (isDoubles)
        flags |= AI_FLAG_DOUBLE_BATTLE;

    return flags;
}

u64 CustomColosseum_ComputeAiFlags(enum CustomColosseumFormat format, enum CustomColosseumRank rank, bool32 isLeader)
{
    u8 battleIndex = isLeader ? CUSTOM_COLOSSEUM_LEADER_BATTLE_INDEX : 2u;

    return CustomColosseum_ComputeAiFlagsForBattle(format, rank, battleIndex, CUSTOM_COLOSSEUM_AI_BALANCED);
}

u64 CustomColosseum_ComputeAiFlagsForOpening(void)
{
    // External beginner AI preset: plays sensible damaging moves without
    // smart-switching, assumptions, or prediction (zero core AI mutation).
    return AI_FLAG_BASIC_TRAINER | AI_FLAG_TRY_TO_2HKO;
}

const struct CustomColosseumOpponentDef *CustomColosseum_GetOpeningOpponentDef(void)
{
    return &sOpeningChallengerDef;
}

u8 CustomColosseum_GetActiveSpecialKind(void)
{
    if (!sRunState.runActive && !sRunState.battleContextActive)
        return CUSTOM_MGBA_COLOSSEUM_SPECIAL_NONE;
    return sRunState.specialBattleKind;
}

void CustomColosseum_BuildMonFromSpec(struct Pokemon *outMon, const struct CustomColosseumMonSpec *spec, u8 allowedGimmickMask)
{
    u32 i;
    u8 evs[6];
    u8 ivVal;
    u8 speedIv;
    u8 teraType;
    u8 dmaxLevel;
    u8 gmax;
    u8 nature;
    u8 abilitySlot;
    u8 friendship = MAX_FRIENDSHIP;
    u8 ppBonuses = 0;
    u8 isShiny;
    u16 item;
    u32 maxHp;

    // Guard invalid pointers or empty/out-of-range species specifications.
    if (outMon == NULL || spec == NULL || spec->species == SPECIES_NONE || spec->species >= NUM_SPECIES)
        return;

    // Build Lv50 base Pokemon with 31 IVs (Speed IV = 0 for Trick Room specs).
    CreateMonWithIVs(outMon, spec->species, 50u, Random32(), OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
    if (spec->ivSpeedZero)
    {
        speedIv = 0;
        SetMonData(outMon, MON_DATA_SPEED_IV, &speedIv);
    }

    // Apply ability slot, hidden nature, held item, shininess, and max friendship.
    abilitySlot = (spec->abilitySlot <= 2u) ? spec->abilitySlot : 0u;
    nature = (spec->nature < NUM_NATURES) ? spec->nature : NATURE_HARDY;
    item = spec->heldItem;
    isShiny = spec->isShiny ? 1u : 0u;
    SetMonData(outMon, MON_DATA_ABILITY_NUM, &abilitySlot);
    SetMonData(outMon, MON_DATA_HIDDEN_NATURE, &nature);
    SetMonData(outMon, MON_DATA_HELD_ITEM, &item);
    SetMonData(outMon, MON_DATA_IS_SHINY, &isShiny);
    SetMonData(outMon, MON_DATA_FRIENDSHIP, &friendship);

    // Respect Colosseum gimmick mask on Tera and Dynamax metadata so AI and UI agree.
    if ((allowedGimmickMask & (1u << GIMMICK_TERA)) != 0)
        teraType = (spec->teraType < NUMBER_OF_MON_TYPES) ? spec->teraType : TYPE_NONE;
    else
        teraType = TYPE_MYSTERY;
    SetMonData(outMon, MON_DATA_TERA_TYPE, &teraType);

    if ((allowedGimmickMask & (1u << GIMMICK_DYNAMAX)) != 0)
    {
        // Keep all 6 party slots Dynamax-eligible (level 10) in Dynamax-legal cups
        // even when reusing shared ALL-scope sets; Mega/Primal/Z-Crystal holders are
        // gated naturally by CanDynamax().
        dmaxLevel = (spec->dynamaxLevel > 0 && spec->dynamaxLevel <= MAX_DYNAMAX_LEVEL)
            ? spec->dynamaxLevel
            : MAX_DYNAMAX_LEVEL;
        gmax = spec->gmaxFactor ? 1u : 0u;
    }
    else
    {
        dmaxLevel = BLOCK_AI_DYNAMAX;
        gmax = 0;
    }
    SetMonData(outMon, MON_DATA_DYNAMAX_LEVEL, &dmaxLevel);
    SetMonData(outMon, MON_DATA_GIGANTAMAX_FACTOR, &gmax);

    // Populate EVs/ability points matching active Champions vs Vanilla stat rules.
    if (CustomStateEditor_IsChampionsEvMode())
    {
        u16 total = 0;
        for (i = 0; i < 6; i++)
        {
            u8 pt = spec->points[i];
            if (pt > CUSTOM_STATE_EDITOR_MAX_STAT_POINTS)
                pt = CUSTOM_STATE_EDITOR_MAX_STAT_POINTS;
            if (total + pt > CUSTOM_STATE_EDITOR_MAX_TOTAL_POINTS)
                pt = (u8)(CUSTOM_STATE_EDITOR_MAX_TOTAL_POINTS - total);
            evs[i] = pt;
            total = (u16)(total + pt);
        }
    }
    else
    {
        ConvertChampionsPointsToVanillaEvs(spec->points, evs);
    }

    // Write EVs in HP, Atk, Def, SpA, SpD, Spe display order onto engine stat fields.
    ivVal = evs[0]; SetMonData(outMon, MON_DATA_HP_EV, &ivVal);
    ivVal = evs[1]; SetMonData(outMon, MON_DATA_ATK_EV, &ivVal);
    ivVal = evs[2]; SetMonData(outMon, MON_DATA_DEF_EV, &ivVal);
    ivVal = evs[3]; SetMonData(outMon, MON_DATA_SPATK_EV, &ivVal);
    ivVal = evs[4]; SetMonData(outMon, MON_DATA_SPDEF_EV, &ivVal);
    ivVal = evs[5]; SetMonData(outMon, MON_DATA_SPEED_EV, &ivVal);

    // Assign moves and grant PP Max (+3 bonuses) on every populated move slot.
    for (i = 0; i < MAX_MON_MOVES; i++)
    {
        enum Move move = spec->moves[i];
        SetMonMoveSlot(outMon, move, i);
        if (move != MOVE_NONE)
            ppBonuses |= (u8)(3u << (i * 2u));
    }
    SetMonData(outMon, MON_DATA_PP_BONUSES, &ppBonuses);
    for (i = 0; i < MAX_MON_MOVES; i++)
    {
        enum Move move = spec->moves[i];
        if (move != MOVE_NONE)
        {
            u8 pp = CalculatePPWithBonus(move, ppBonuses, i);
            SetMonData(outMon, MON_DATA_PP1 + i, &pp);
        }
    }

    // Recalculate final Lv50 stats and restore HP to full.
    CalculateMonStats(outMon);
    maxHp = GetMonData(outMon, MON_DATA_MAX_HP);
    SetMonData(outMon, MON_DATA_HP, &maxHp);
}

u8 CustomColosseum_BuildRentalTeam(u8 rentalId, u8 allowedGimmickMask, struct Pokemon *outParty)
{
    u32 i;

    // Guard invalid pointer or out-of-range rental ID.
    if (outParty == NULL || rentalId >= CUSTOM_COLOSSEUM_RENTAL_COUNT)
        return 0;

    // Materialize all 6 curated Lv50 rental members.
    for (i = 0; i < PARTY_SIZE; i++)
        CustomColosseum_BuildMonFromSpec(&outParty[i], &sRentalDefs[rentalId].members[i], allowedGimmickMask);

    return PARTY_SIZE;
}

/* =========================================================================
 * Persistent progression, unlocks, BP economy, and Sandbox mode
 * ========================================================================= */

bool32 CustomColosseum_IsSandboxUnlocked(void)
{
    // Uninitialized SaveBlock3 defaults to progression mode (Sandbox OFF).
    if (!CustomSave_IsValid())
        return FALSE;

    return CustomSave_GetFlag(CUSTOM_SAVE_FLAG_COLOSSEUM_SANDBOX_UNLOCK);
}

void CustomColosseum_SetSandboxUnlocked(bool32 enabled)
{
    EnsureSaveReady();
    if (enabled)
        CustomSave_SetFlag(CUSTOM_SAVE_FLAG_COLOSSEUM_SANDBOX_UNLOCK);
    else
        CustomSave_ClearFlag(CUSTOM_SAVE_FLAG_COLOSSEUM_SANDBOX_UNLOCK);
}

bool32 CustomColosseum_IsCupUnlocked(enum CustomColosseumId colosseumId)
{
    const struct CustomColosseumCupDef *cup;
    const struct CustomColosseumSaveData *save;

    // Guard out-of-range Colosseum IDs.
    if (colosseumId >= CUSTOM_COLOSSEUM_COUNT)
        return FALSE;

    EnsureSaveReady();
    cup = &sCupDefs[colosseumId];
    save = &gSaveBlock3Ptr->custom.colosseum;

    // Default cups and Sandbox mode are always open.
    if (cup->defaultUnlocked || CustomColosseum_IsSandboxUnlocked())
        return TRUE;

    // BP-purchased early passes unlock their target cup directly.
    if (cup->unlockPassBit != 0 && (save->unlockFlags & cup->unlockPassBit) != 0)
        return TRUE;

    // Natural clear-based unlock ladder:
    //   Start (3): Gate, Sunset, Factory
    //   1 clear (+2): Reverse, Neon
    //   2 clears (+2): Survival, Prism
    //   3 clears (+1): Castle (GS)
    //   All 8 other cups cleared (+1): Starview (All-Unrestricted)
    {
        u8 cleared = CountClearedNonStarviewCups();

        if (colosseumId == CUSTOM_COLOSSEUM_REVERSE || colosseumId == CUSTOM_COLOSSEUM_NEON)
            return cleared >= 1u;

        if (colosseumId == CUSTOM_COLOSSEUM_SURVIVAL || colosseumId == CUSTOM_COLOSSEUM_PRISM)
            return cleared >= 2u;

        if (colosseumId == CUSTOM_COLOSSEUM_CASTLE)
            return cleared >= 3u;

        if (colosseumId == CUSTOM_COLOSSEUM_STARVIEW)
            return cleared >= (CUSTOM_COLOSSEUM_COUNT - 1u);
    }

    return FALSE;
}

bool32 CustomColosseum_IsRankUnlocked(enum CustomColosseumId colosseumId, enum CustomColosseumRank rank)
{
    const struct CustomColosseumCupRecord *rec;

    // Guard out-of-range cup or rank.
    if (colosseumId >= CUSTOM_COLOSSEUM_COUNT || rank >= CUSTOM_COLOSSEUM_RANK_COUNT)
        return FALSE;

    // Any rank requires the cup itself to be unlocked first.
    if (!CustomColosseum_IsCupUnlocked(colosseumId))
        return FALSE;

    // Standard rank is always open on unlocked cups; Sandbox unlocks Master too.
    if (rank == CUSTOM_COLOSSEUM_RANK_STANDARD || CustomColosseum_IsSandboxUnlocked())
        return TRUE;

    // Master rank unlocks once Standard rank has been cleared in Singles or Doubles.
    rec = CustomSave_GetColosseumCupRecordConst(&gSaveBlock3Ptr->custom, colosseumId);
    return rec != NULL && (rec->singlesClearRank > 0 || rec->doublesClearRank > 0);
}

bool32 CustomColosseum_IsRentalUnlocked(u8 rentalId)
{
    const struct CustomColosseumRentalDef *rental;

    // Guard out-of-range Rental IDs.
    if (rentalId >= CUSTOM_COLOSSEUM_RENTAL_COUNT)
        return FALSE;

    EnsureSaveReady();
    rental = &sRentalDefs[rentalId];

    // Default rentals and Sandbox mode are always usable.
    if (rental->unlockFlagBit == 0 || CustomColosseum_IsSandboxUnlocked())
        return TRUE;

    return (gSaveBlock3Ptr->custom.colosseum.unlockFlags & rental->unlockFlagBit) != 0;
}

u8 CustomColosseum_GetRentalEffectiveGimmickMask(u8 rentalId)
{
    // Guard out-of-range rental IDs safely to Tera-only.
    if (rentalId >= CUSTOM_COLOSSEUM_RENTAL_COUNT)
        return CUSTOM_COLOSSEUM_GIMMICKS_TERA_ONLY;

    // Unrestricted All-Star rentals engage full gimmick rules; Standard/GS use Tera-only.
    if (sRentalDefs[rentalId].restrictedPolicy == CUSTOM_RESTRICTED_UNLIMITED)
        return CUSTOM_COLOSSEUM_GIMMICKS_ALL;

    return CUSTOM_COLOSSEUM_GIMMICKS_TERA_ONLY;
}

/*
 * Checks whether a Rental Team's restricted policy satisfies a cup's policy.
 * Enum values are NOT monotonically ordered (UNLIMITED=0, NONE=1, MAX_2=2, NO_MYTHICAL=3).
 */
static bool32 RentalPolicyFitsCup(u8 rentalPolicy, u8 cupPolicy)
{
    switch (cupPolicy)
    {
    case CUSTOM_RESTRICTED_UNLIMITED:
        return TRUE;
    case CUSTOM_RESTRICTED_NO_MYTHICAL:
        return rentalPolicy != CUSTOM_RESTRICTED_UNLIMITED;
    case CUSTOM_RESTRICTED_MAX_2:
        return rentalPolicy == CUSTOM_RESTRICTED_NONE || rentalPolicy == CUSTOM_RESTRICTED_MAX_2;
    case CUSTOM_RESTRICTED_NONE:
    default:
        return rentalPolicy == CUSTOM_RESTRICTED_NONE;
    }
}

bool32 CustomColosseum_IsRentalEligibleForCup(u8 rentalId, enum CustomColosseumId colosseumId)
{
    const struct CustomColosseumCupDef *cup;

    // Guard invalid indices.
    if (rentalId >= CUSTOM_COLOSSEUM_RENTAL_COUNT || colosseumId >= CUSTOM_COLOSSEUM_COUNT)
        return FALSE;

    cup = &sCupDefs[colosseumId];

    // Factory Colosseum dynamically matches opponent tier to any unlocked rental.
    if (cup->rentalOnly)
        return TRUE;

    // All other 7 cups allow any rental whose restricted/mythical policy fits the cup's rules.
    return RentalPolicyFitsCup(sRentalDefs[rentalId].restrictedPolicy, cup->restrictedPolicy);
}

u16 CustomColosseum_GetBp(void)
{
    EnsureSaveReady();
    return gSaveBlock3Ptr->custom.colosseum.battlePoints;
}

u32 CustomColosseum_GetLifetimeBp(void)
{
    EnsureSaveReady();
    return gSaveBlock3Ptr->custom.colosseum.lifetimeBp;
}

void CustomColosseum_AddBp(u16 amount)
{
    struct CustomColosseumSaveData *save;
    u32 nextBp;

    if (amount == 0)
        return;

    EnsureSaveReady();
    save = &gSaveBlock3Ptr->custom.colosseum;

    // Saturate spendable BP at CUSTOM_COLOSSEUM_MAX_BP while tracking lifetime total.
    nextBp = (u32)save->battlePoints + (u32)amount;
    save->battlePoints = (nextBp > CUSTOM_COLOSSEUM_MAX_BP) ? CUSTOM_COLOSSEUM_MAX_BP : (u16)nextBp;
    if (0xFFFFFFFFu - save->lifetimeBp < amount)
        save->lifetimeBp = 0xFFFFFFFFu;
    else
        save->lifetimeBp += amount;
}

void CustomColosseum_SetBp(u16 amount)
{
    struct CustomColosseumSaveData *save;

    EnsureSaveReady();
    save = &gSaveBlock3Ptr->custom.colosseum;

    // Clamp to CUSTOM_COLOSSEUM_MAX_BP and leave lifetimeBp untouched so rating never regresses.
    save->battlePoints = (amount > CUSTOM_COLOSSEUM_MAX_BP) ? CUSTOM_COLOSSEUM_MAX_BP : amount;
}

void CustomColosseum_ResetItemPacks(void)
{
    // Initialize defaults if SaveBlock3 has never been formatted; avoid SyncUnlockedItemPacksInternal
    // before clearing bits 4..15 so revoked packs are never momentarily re-granted.
    if (!CustomSave_IsValid())
        CustomSave_InitDefaults();

    // Mask only item-pack bits (4..15) so rental/pass unlocks (bits 0..3) stay intact.
    gSaveBlock3Ptr->custom.colosseum.unlockFlags &= ~CUSTOM_COLOSSEUM_UNLOCK_ALL_PACKS_MASK;
}

bool32 CustomColosseum_TrySpendBp(u16 amount)
{
    struct CustomColosseumSaveData *save;

    EnsureSaveReady();
    save = &gSaveBlock3Ptr->custom.colosseum;

    // Reject purchase when player has insufficient BP.
    if (save->battlePoints < amount)
        return FALSE;

    save->battlePoints = (u16)(save->battlePoints - amount);
    return TRUE;
}

const struct CustomColosseumSaveData *CustomColosseum_GetSaveData(void)
{
    EnsureSaveReady();
    return &gSaveBlock3Ptr->custom.colosseum;
}

const struct CustomColosseumCupRecord *CustomColosseum_GetCupRecord(enum CustomColosseumId colosseumId)
{
    // Guard out-of-range cup indices against the persistent save slots [0..11].
    if (colosseumId >= CUSTOM_COLOSSEUM_SAVE_SLOTS)
        return NULL;

    EnsureSaveReady();
    return CustomSave_GetColosseumCupRecordConst(&gSaveBlock3Ptr->custom, colosseumId);
}

bool32 CustomColosseum_IsShopItemPurchased(u8 shopId)
{
    const struct CustomColosseumShopDef *shop;

    if (shopId >= CUSTOM_COLOSSEUM_SHOP_COUNT)
        return FALSE;

    EnsureSaveReady();
    shop = &sShopDefs[shopId];
    if ((gSaveBlock3Ptr->custom.colosseum.unlockFlags & shop->unlockFlagBit) != 0)
        return TRUE;

    // Early-unlock cup passes retire naturally once their target cup opens via progression.
    if (shop->kind == CUSTOM_COLOSSEUM_SHOP_CUP_PASS
     && shop->targetId < CUSTOM_COLOSSEUM_COUNT
     && CustomColosseum_IsCupUnlocked((enum CustomColosseumId)shop->targetId))
        return TRUE;

    return FALSE;
}

u16 CustomColosseum_GetShopEffectiveCostBp(u8 shopId)
{
    const struct CustomColosseumShopDef *shop;

    if (shopId >= CUSTOM_COLOSSEUM_SHOP_COUNT)
        return 0;

    EnsureSaveReady();
    shop = &sShopDefs[shopId];

#if CUSTOM_ECONOMY
    if (CustomEconomy_IsSandboxAllFree())
        return 0;
#endif

    return shop->costBp;
}

bool32 CustomColosseum_IsShopItemUnlocked(u8 shopId)
{
    const struct CustomColosseumShopDef *shop;
    const struct CustomColosseumSaveData *save;

    // Guard out-of-range shop index.
    if (shopId >= CUSTOM_COLOSSEUM_SHOP_COUNT)
        return FALSE;

    EnsureSaveReady();
    shop = &sShopDefs[shopId];
    save = &gSaveBlock3Ptr->custom.colosseum;

    // Already-owned entries and Sandbox Unlock always satisfy progression gates.
    if ((save->unlockFlags & shop->unlockFlagBit) != 0)
        return TRUE;

    return CustomColosseum_IsShopGateSatisfied(shop->progressionGate);
}

void CustomColosseum_SyncUnlockedItemPacks(void)
{
    // No-op: item packs are retired in favor of individual battle-item purchases
    // persisted directly in SaveBlock3.custom.ownedItemFlags. Retained as a safe
    // link stub so upstream src/save.c hooks remain untouched.
}

enum CustomColosseumResult CustomColosseum_PurchaseShopItem(u8 shopId)
{
    const struct CustomColosseumShopDef *shop;
    struct CustomColosseumSaveData *save;
    u16 effectiveCost;

    // Guard out-of-range shop entry.
    if (shopId >= CUSTOM_COLOSSEUM_SHOP_COUNT)
        return CUSTOM_COLOSSEUM_ERR_INVALID_ARG;

    EnsureSaveReady();
    shop = &sShopDefs[shopId];
    save = &gSaveBlock3Ptr->custom.colosseum;

    // Prevent double purchase of already-unlocked rentals or naturally-opened cup passes.
    if (CustomColosseum_IsShopItemPurchased(shopId))
        return CUSTOM_COLOSSEUM_ERR_ALREADY_UNLOCKED;

    // Enforce progression gates before deducting any BP.
    if (!CustomColosseum_IsShopItemUnlocked(shopId))
        return CUSTOM_COLOSSEUM_ERR_LOCKED_SHOP;

    // Deduct BP atomically before applying unlock bit.
    effectiveCost = CustomColosseum_GetShopEffectiveCostBp(shopId);
    if (effectiveCost > 0 && !CustomColosseum_TrySpendBp(effectiveCost))
        return CUSTOM_COLOSSEUM_ERR_INSUFFICIENT_BP;

    save->unlockFlags |= shop->unlockFlagBit;

#if CUSTOM_QUEST
    CustomQuest_EvaluateAndNotify();
#endif

    return CUSTOM_COLOSSEUM_OK;
}

/* =========================================================================
 * 7-battle challenge state machine & battle-engine hooks
 * ========================================================================= */

enum CustomColosseumResult CustomColosseum_StartRun(
    enum CustomColosseumId colosseumId,
    enum CustomColosseumFormat format,
    enum CustomColosseumRank rank,
    enum CustomColosseumEntrySource entrySource,
    u8 entryIndex,
    struct CustomBattleRuleResult *outRuleResult)
{
    return CustomColosseum_StartRunWithCauldron(
        colosseumId,
        format,
        rank,
        entrySource,
        entryIndex,
        CustomColosseum_GetDefaultIntensityStep(colosseumId),
        outRuleResult);
}

enum CustomColosseumResult CustomColosseum_StartRunWithCauldron(
    enum CustomColosseumId colosseumId,
    enum CustomColosseumFormat format,
    enum CustomColosseumRank rank,
    enum CustomColosseumEntrySource entrySource,
    u8 entryIndex,
    u8 cauldronLevel,
    struct CustomBattleRuleResult *outRuleResult)
{
    return CustomColosseum_StartRunWithRules(
        colosseumId,
        format,
        rank,
        entrySource,
        entryIndex,
        cauldronLevel,
        CUSTOM_COLOSSEUM_SHEET_CLOSED,
        CUSTOM_COLOSSEUM_MATCH_BO1,
        outRuleResult);
}

enum CustomColosseumResult CustomColosseum_StartRunWithRules(
    enum CustomColosseumId colosseumId,
    enum CustomColosseumFormat format,
    enum CustomColosseumRank rank,
    enum CustomColosseumEntrySource entrySource,
    u8 entryIndex,
    u8 cauldronLevel,
    enum CustomColosseumSheetMode sheetMode,
    enum CustomColosseumMatchFormat matchFormat,
    struct CustomBattleRuleResult *outRuleResult)
{
    const struct CustomColosseumCupDef *cup;
    struct CustomBattleRules rules;
    struct Pokemon candidateParty[PARTY_SIZE];
    u8 candidateCount = 0;

    // Zero the full rule result (including cost fields) before any early return.
    if (outRuleResult != NULL)
    {
        memset(outRuleResult, 0, sizeof(*outRuleResult));
        outRuleResult->slotA = CUSTOM_RULE_SLOT_NONE;
        outRuleResult->slotB = CUSTOM_RULE_SLOT_NONE;
    }

    // Guard out-of-range selectors before accessing tables or SaveBlock3.
    if (colosseumId >= CUSTOM_COLOSSEUM_COUNT
     || format >= CUSTOM_COLOSSEUM_FORMAT_COUNT
     || rank >= CUSTOM_COLOSSEUM_RANK_COUNT
     || entrySource >= CUSTOM_COLOSSEUM_ENTRY_COUNT
     || cauldronLevel > CUSTOM_COLOSSEUM_CAULDRON_MAX
     || sheetMode >= CUSTOM_COLOSSEUM_SHEET_COUNT
     || matchFormat >= CUSTOM_COLOSSEUM_MATCH_COUNT)
        return CUSTOM_COLOSSEUM_ERR_INVALID_ARG;

    EnsureSaveReady();
    cup = &sCupDefs[colosseumId];

    // Verify cup, rank, and 25%-step Fiend's Cauldron unlock state.
    if (!CustomColosseum_IsCupUnlocked(colosseumId))
        return CUSTOM_COLOSSEUM_ERR_LOCKED_CUP;
    if (!CustomColosseum_IsRankUnlocked(colosseumId, rank))
        return CUSTOM_COLOSSEUM_ERR_LOCKED_RANK;
    if (!CustomColosseum_IsIntensityStepUnlocked(colosseumId, format, cauldronLevel))
        return CUSTOM_COLOSSEUM_ERR_LOCKED_CAULDRON;

    // Factory Colosseum remains Rental-only; all other 8 cups allow own Pokemon OR rule-fitting Rentals.
    if (cup->rentalOnly && entrySource != CUSTOM_COLOSSEUM_ENTRY_RENTAL)
        return CUSTOM_COLOSSEUM_ERR_RENTAL_REQUIRED;

    // Build exact entry rules for (colosseumId, format) and relax restricted policy at SS/EX effective tiers.
    CustomColosseum_BuildBattleRules(colosseumId, format, &rules);
    if (!cup->rentalOnly)
    {
        u8 effTier = CustomColosseum_GetCupIntensityRankTier(colosseumId, cauldronLevel);
        if (effTier >= 13u)
            rules.restrictedPolicy = CUSTOM_RESTRICTED_UNLIMITED;
        else if (effTier >= 12u && rules.restrictedPolicy == CUSTOM_RESTRICTED_NONE)
            rules.restrictedPolicy = CUSTOM_RESTRICTED_MAX_2;
    }
    if (rules.restrictedPolicy != CUSTOM_RESTRICTED_NONE)
        rules.maxSpeciesCostQuarter = 0u;

    // Materialize a non-mutating Lv50 candidate roster from the selected entry source.
    memset(candidateParty, 0, sizeof(candidateParty));
    switch (entrySource)
    {
    case CUSTOM_COLOSSEUM_ENTRY_PARTY:
        candidateCount = CopyPlayerPartyBattleCopies(candidateParty, rules.normalizeLevel);
        if (!CustomBattleRules_ValidateParty(candidateParty, candidateCount, &rules, outRuleResult))
            return CUSTOM_COLOSSEUM_ERR_RULE_VIOLATION;
        break;
    case CUSTOM_COLOSSEUM_ENTRY_BATTLE_TEAM:
        if (entryIndex >= CUSTOM_BATTLE_TEAM_COUNT)
            return CUSTOM_COLOSSEUM_ERR_INVALID_ARG;
        if (!CustomBattleTeams_ValidateAndBuildEntryParty(entryIndex, &rules, candidateParty, PARTY_SIZE, &candidateCount, outRuleResult))
            return CUSTOM_COLOSSEUM_ERR_RULE_VIOLATION;
        break;
    case CUSTOM_COLOSSEUM_ENTRY_RENTAL:
    {
        u8 rentalGimmickMask;

        if (entryIndex >= CUSTOM_COLOSSEUM_RENTAL_COUNT)
            return CUSTOM_COLOSSEUM_ERR_INVALID_ARG;
        if (!CustomColosseum_IsRentalUnlocked(entryIndex))
            return CUSTOM_COLOSSEUM_ERR_LOCKED_RENTAL;
        if (!CustomColosseum_IsRentalEligibleForCup(entryIndex, colosseumId))
            return CUSTOM_COLOSSEUM_ERR_RULE_VIOLATION;
        if (cup->rentalOnly)
        {
            rules.restrictedPolicy = sRentalDefs[entryIndex].restrictedPolicy;
            if (rules.restrictedPolicy != CUSTOM_RESTRICTED_NONE)
                rules.maxSpeciesCostQuarter = 0u;
        }
        rentalGimmickMask = cup->rentalOnly
            ? CustomColosseum_GetRentalEffectiveGimmickMask(entryIndex)
            : cup->allowedGimmickMask;
        candidateCount = CustomColosseum_BuildRentalTeam(
            entryIndex,
            rentalGimmickMask,
            candidateParty);
        if (!CustomBattleRules_ValidateParty(candidateParty, candidateCount, &rules, outRuleResult))
            return CUSTOM_COLOSSEUM_ERR_RULE_VIOLATION;
        break;
    }
    default:
        return CUSTOM_COLOSSEUM_ERR_INVALID_ARG;
    }

    // Persist last-selected lobby preferences cleanly in SaveBlock3 v9.
    gSaveBlock3Ptr->custom.colosseum.lastColosseumId = (u8)colosseumId;
    gSaveBlock3Ptr->custom.colosseum.lastFormat = (u8)format;
    gSaveBlock3Ptr->custom.colosseum.lastRank = (u8)rank;
    gSaveBlock3Ptr->custom.colosseum.lastEntrySource = (u8)entrySource;
    gSaveBlock3Ptr->custom.colosseumModeMeta.lastSheetMode = (u8)sheetMode;
    gSaveBlock3Ptr->custom.colosseumModeMeta.lastMatchFormat = (u8)matchFormat;

    // Initialize clean Colosseum run state in EWRAM and prepare Round 1.
    FlagClear(B_FLAG_INVERSE_BATTLE);
    CustomPassive_ClearBattleOppEligibleMask();
    memset(&sRunState, 0, sizeof(sRunState));
    sRunState.runActive = TRUE;
    sRunState.midRunRetriesLeft = CUSTOM_COLOSSEUM_MIDRUN_RETRY_MAX;
    sRunState.colosseumId = (u8)colosseumId;
    sRunState.format = (u8)format;
    sRunState.rank = (u8)rank;
    sRunState.sheetMode = (u8)sheetMode;
    sRunState.matchFormat = (u8)matchFormat;
    sRunState.entrySource = (u8)entrySource;
    sRunState.entryIndex = entryIndex;
    sRunState.battleIndex = 0;
    sRunState.cauldronLevel = cauldronLevel;
    sRunState.survivalHealsLeft = (cup->specialRule == CUSTOM_COLOSSEUM_RULE_SURVIVAL)
        ? CUSTOM_COLOSSEUM_SURVIVAL_MAX_HEALS
        : 0u;
    sRunState.playerRosterCount = candidateCount;
    sRunState.neonOwnedMask = 0x3Fu;
    sRunState.activeGimmickMask = (cup->rentalOnly && entrySource == CUSTOM_COLOSSEUM_ENTRY_RENTAL)
        ? CustomColosseum_GetRentalEffectiveGimmickMask(entryIndex)
        : cup->allowedGimmickMask;
    memcpy(sRunState.playerRoster, candidateParty, sizeof(sRunState.playerRoster));
    ClearActiveSynthState();
    ShuffleOpponentOrder(sRunState.opponentOrder);
    AssignRunOpponentVariants();

    return CUSTOM_COLOSSEUM_OK;
}

enum CustomColosseumResult CustomColosseum_StartOpeningExhibition(void)
{
    struct Pokemon candidateParty[PARTY_SIZE];
    u8 candidateCount;

    EnsureSaveReady();
    memset(candidateParty, 0, sizeof(candidateParty));
    candidateCount = CopyPlayerPartyBattleCopies(candidateParty, 50u);
    if (candidateCount < CUSTOM_COLOSSEUM_SINGLES_PICK_COUNT)
        return CUSTOM_COLOSSEUM_ERR_RULE_VIOLATION;

    // Configure 1-battle Opening Exhibition on Gate Colosseum Normal BG (3v3 Singles).
    memset(&sRunState, 0, sizeof(sRunState));
    sRunState.runActive = TRUE;
    sRunState.specialBattleKind = CUSTOM_MGBA_COLOSSEUM_SPECIAL_OPENING;
    sRunState.colosseumId = CUSTOM_COLOSSEUM_GATE;
    sRunState.format = CUSTOM_COLOSSEUM_FORMAT_SINGLES;
    sRunState.rank = CUSTOM_COLOSSEUM_RANK_STANDARD;
    sRunState.entrySource = CUSTOM_COLOSSEUM_ENTRY_PARTY;
    sRunState.battleIndex = 0;
    sRunState.playerRosterCount = candidateCount;
    sRunState.activeGimmickMask = CUSTOM_COLOSSEUM_GIMMICKS_TERA_ONLY;
    memcpy(sRunState.playerRoster, candidateParty, sizeof(sRunState.playerRoster));
    ClearActiveSynthState();
    return CUSTOM_COLOSSEUM_OK;
}

enum CustomColosseumResult CustomColosseum_StartSparringBattle(enum CustomColosseumFormat format)
{
    struct Pokemon candidateParty[PARTY_SIZE];
    u8 candidateCount;
    u8 pickCount;

    if (format >= CUSTOM_COLOSSEUM_FORMAT_COUNT)
        return CUSTOM_COLOSSEUM_ERR_INVALID_ARG;

    EnsureSaveReady();
    pickCount = CustomColosseum_GetPickCount(format);
    memset(candidateParty, 0, sizeof(candidateParty));
    candidateCount = CopyPlayerPartyBattleCopies(candidateParty, 50u);
    if (candidateCount < pickCount)
        return CUSTOM_COLOSSEUM_ERR_RULE_VIOLATION;

    // Configure zero-stakes 1-battle Sparring match on Gate Colosseum Normal BG.
    memset(&sRunState, 0, sizeof(sRunState));
    sRunState.runActive = TRUE;
    sRunState.specialBattleKind = CUSTOM_MGBA_COLOSSEUM_SPECIAL_SPARRING;
    sRunState.colosseumId = CUSTOM_COLOSSEUM_GATE;
    sRunState.format = (u8)format;
    sRunState.rank = CUSTOM_COLOSSEUM_RANK_STANDARD;
    sRunState.entrySource = CUSTOM_COLOSSEUM_ENTRY_PARTY;
    sRunState.battleIndex = 0;
    sRunState.playerRosterCount = candidateCount;
    sRunState.activeGimmickMask = CUSTOM_COLOSSEUM_GIMMICKS_ALL;
    memcpy(sRunState.playerRoster, candidateParty, sizeof(sRunState.playerRoster));
    ClearActiveSynthState();
    ShuffleOpponentOrder(sRunState.opponentOrder);
    AssignRunOpponentVariants();
    return CUSTOM_COLOSSEUM_OK;
}

/*
 * Reports whether the active Colosseum run represents the player's first-ever
 * attempt at this (cup, format) without losing or clearing yet.
 *
 * Preconditions:
 *   sRunState.runActive == TRUE && sRunState.colosseumId < CUSTOM_COLOSSEUM_COUNT.
 * Returns:
 *   TRUE during a fresh first-meeting run (keeps canonical archetype 0 and combo 0);
 *   FALSE on retries after defeat/retire or post-clear rematches.
 */
static bool32 IsCurrentRunFirstMeeting(void)
{
    const struct CustomColosseumSaveData *save;
    const struct CustomColosseumCupRecord *rec;
    bool32 isDoubles;
    u16 clears;
    u8 attempts;
    u8 lostFlag;

    EnsureSaveReady();
    save = &gSaveBlock3Ptr->custom.colosseum;
    (void)save;
    rec = CustomSave_GetColosseumCupRecordConst(&gSaveBlock3Ptr->custom, sRunState.colosseumId);
    isDoubles = (sRunState.format == CUSTOM_COLOSSEUM_FORMAT_DOUBLES);
    clears = (rec != NULL) ? (isDoubles ? rec->doublesClears : rec->singlesClears) : 0u;
    attempts = (rec != NULL) ? (isDoubles ? rec->doublesAttempts : rec->singlesAttempts) : 0u;
    lostFlag = isDoubles
        ? CUSTOM_COLOSSEUM_CUP_FLAG_DOUBLES_LAST_LOST
        : CUSTOM_COLOSSEUM_CUP_FLAG_SINGLES_LAST_LOST;

    // Account for attempts incremented on earlier wins within the same first-ever run.
    return clears == 0u
        && (rec->flags & lostFlag) == 0u
        && attempts <= sRunState.battlesWonInRun;
}

/*
 * Resolves a matching 3-layer generated roster pool and pre-validated 6-Pokemon
 * combo bitmask for the current Colosseum round.
 *
 * Params:
 *   activeFlags  - Active COLOSSEUM_ROSTER_COND_* bitmask for this battle.
 *   cauldron     - Clamped Fiend's Cauldron level [0..4].
 *   variantRoll  - Pre-rolled round variant index [0..2].
 *   outPoolIdx   - Output index into sGeneratedRosterPools[].
 *   outComboMask - Output 6-bit-popcount slot bitmask inside the chosen pool.
 * Returns:
 *   TRUE when a generated pool matches (cup, format, band, trainer, unlockCond);
 *   FALSE when the round belongs to legacy tables, special battles, or cross-cup bosses.
 */
static bool32 SelectGeneratedRosterPool(
    u16 activeFlags,
    u8 cauldron,
    u8 variantRoll,
    u16 *outPoolIdx,
    u16 *outComboMask)
{
    u8 baseTier;
    u8 basePoolGroup;
    u8 effectivePoolGroup;
    u8 roundBand;
    u8 trainerIndex;
    u16 specialIdxs[16];
    u16 normalIdxs[16];
    u8 specialCount = 0u;
    u8 normalCount = 0u;
    u16 chosenPoolIdx;
    u16 comboIdx;
    const struct CustomColosseumRosterPool *pool;
    u8 totalBattles;
    bool32 isLeader;
    u8 semiIdx;
    u8 rushStartIdx;
    u32 i;

    // Guard invalid outputs, special single battles, and out-of-range round index.
    if (outPoolIdx == NULL || outComboMask == NULL)
        return FALSE;
    if (sRunState.specialBattleKind != CUSTOM_MGBA_COLOSSEUM_SPECIAL_NONE)
        return FALSE;
    totalBattles = CustomColosseum_GetTotalBattlesInRun();
    if (sRunState.battleIndex >= totalBattles)
        return FALSE;

    isLeader = CustomColosseum_IsLeaderBattleIndex(
        sRunState.battleIndex,
        (enum CustomColosseumMatchFormat)sRunState.matchFormat);
    semiIdx = (u8)(totalBattles - 2u);
    rushStartIdx = (totalBattles <= CUSTOM_COLOSSEUM_BO3_FULL_BATTLES) ? 1u : 3u;

    // Preserve high-intensity cross-cup Master Leader boss rush at 325% (Semifinal) and 350% (late rounds).
    if ((cauldron == 13u && sRunState.battleIndex == semiIdx)
     || (cauldron >= 14u && sRunState.battleIndex >= rushStartIdx && !isLeader))
        return FALSE;

    // Factory Colosseum routes regular and leader pools dynamically by the chosen Rental's rule tier.
    if (sRunState.colosseumId == CUSTOM_COLOSSEUM_FACTORY
     && sRunState.entrySource == CUSTOM_COLOSSEUM_ENTRY_RENTAL)
    {
        baseTier = GetTierForRental(sRunState.entryIndex);

        if (baseTier == COLOSSEUM_TIER_UNRESTRICTED)
            basePoolGroup = COLOSSEUM_POOL_GROUP_STARVIEW_ALL;
        else if (baseTier == COLOSSEUM_TIER_GS)
            basePoolGroup = COLOSSEUM_POOL_GROUP_CASTLE_GS;
        else if (isLeader)
            basePoolGroup = COLOSSEUM_POOL_GROUP_FACTORY_LEADER;
        else
            basePoolGroup = COLOSSEUM_POOL_GROUP_GATE_STD;
    }
    else
    {
        baseTier = GetTierForColosseum((enum CustomColosseumId)sRunState.colosseumId);
        // Gate (now No-Gimmick) and Sunset (now Tera-only) swap regular-round pool groups
        // while keeping each cup's own Leader (Green for Gate, Brock for Sunset) on Final.
        if (!isLeader
         && sRunState.colosseumId == CUSTOM_COLOSSEUM_GATE)
            basePoolGroup = COLOSSEUM_POOL_GROUP_SUNSET_NO_GIMMICK;
        else if (!isLeader
              && sRunState.colosseumId == CUSTOM_COLOSSEUM_SUNSET)
            basePoolGroup = COLOSSEUM_POOL_GROUP_GATE_STD;
        else
            basePoolGroup = GetPoolGroupForColosseum((enum CustomColosseumId)sRunState.colosseumId);
    }
    if (basePoolGroup >= COLOSSEUM_POOL_GROUP_COUNT)
        return FALSE;

    // Mirror SS/EX intensity [300%..350%] escalation onto Castle GS / Starview Unrestricted pools on regular rounds.
    // Step 11 (275%) preserves each cup's own curated 3-layer thematic pool.
    effectivePoolGroup = basePoolGroup;
    if (!isLeader && cauldron >= 12u)
    {
        u8 effectiveTier = baseTier;

        if (cauldron == 12u)
        {
            u8 gsStart = (totalBattles <= CUSTOM_COLOSSEUM_BO3_FULL_BATTLES) ? 2u : 3u;
            if (sRunState.battleIndex >= gsStart && effectiveTier < COLOSSEUM_TIER_GS)
                effectiveTier = COLOSSEUM_TIER_GS;
        }
        else if (cauldron == 13u)
        {
            u8 unresStart = (totalBattles <= CUSTOM_COLOSSEUM_BO3_FULL_BATTLES) ? 1u : 2u;
            if (effectiveTier < COLOSSEUM_TIER_GS)
                effectiveTier = COLOSSEUM_TIER_GS;
            if (sRunState.battleIndex >= unresStart && effectiveTier < COLOSSEUM_TIER_UNRESTRICTED)
                effectiveTier = COLOSSEUM_TIER_UNRESTRICTED;
        }
        else
        {
            effectiveTier = COLOSSEUM_TIER_UNRESTRICTED;
        }

        if (effectiveTier > baseTier)
        {
            effectivePoolGroup = (effectiveTier >= COLOSSEUM_TIER_UNRESTRICTED)
                ? COLOSSEUM_POOL_GROUP_STARVIEW_ALL
                : COLOSSEUM_POOL_GROUP_CASTLE_GS;
        }
    }

    // Map current round and rank into (roundBand, aligned trainerIndex).
    // At baseline 100% (step 4), Battle 7 uses dedicated tier-calibrated LEADER_100_* fixed
    // rosters (+1..+2 tiers above each cup's 100% regular window) while 275%+ preserves
    // the high-tier LEADER_STD / LEADER_MST boss rosters intact.
    if (isLeader)
    {
        if (cauldron == CUSTOM_COLOSSEUM_CAULDRON_NEUTRAL)
        {
            roundBand = (sRunState.rank == CUSTOM_COLOSSEUM_RANK_MASTER)
                ? COLOSSEUM_ROSTER_BAND_LEADER_100_MST
                : COLOSSEUM_ROSTER_BAND_LEADER_100_STD;
        }
        else
        {
            roundBand = (sRunState.rank == CUSTOM_COLOSSEUM_RANK_MASTER || cauldron >= 13u)
                ? COLOSSEUM_ROSTER_BAND_LEADER_MST
                : COLOSSEUM_ROSTER_BAND_LEADER_STD;
        }
        trainerIndex = 0u;
    }
    else if (sRunState.rank == CUSTOM_COLOSSEUM_RANK_MASTER)
    {
        roundBand = COLOSSEUM_ROSTER_BAND_MASTER;
        trainerIndex = GetAlignedRegularTrainerIndex(sRunState.battleIndex);
    }
    else
    {
        u8 earlyLimit = (totalBattles <= CUSTOM_COLOSSEUM_BO3_FULL_BATTLES) ? 1u : 3u;
        roundBand = (sRunState.battleIndex < earlyLimit)
            ? COLOSSEUM_ROSTER_BAND_EARLY
            : COLOSSEUM_ROSTER_BAND_MID_LATE;
        trainerIndex = GetAlignedRegularTrainerIndex(sRunState.battleIndex);
    }

    // Collect eligible mode-exclusive pools (checking native cup group too so PASSIVE&CAULDRON>=3 teams stay reachable)
    // and normal pools from the Cauldron-escalated effectivePoolGroup.
    for (i = 0; i < CUSTOM_COLOSSEUM_GENERATED_POOL_COUNT; i++)
    {
        const struct CustomColosseumRosterPool *cand = &sGeneratedRosterPools[i];
        bool32 isSpecial;

        if (cand->format != sRunState.format
         || cand->roundBand != roundBand
         || cand->trainerIndex != trainerIndex)
            continue;
        if (!RosterCondMatches(&cand->unlockCond, activeFlags, cauldron))
            continue;

        isSpecial = (cand->unlockCond.reqFlags != 0u
                  || cand->unlockCond.forbidFlags != 0u
                  || cand->unlockCond.minCauldron > 0u);
        if (isSpecial)
        {
            if (cand->poolGroup != basePoolGroup && cand->poolGroup != effectivePoolGroup)
                continue;
            if (specialCount < ARRAY_COUNT(specialIdxs))
                specialIdxs[specialCount++] = (u16)i;
        }
        else
        {
            if (cand->poolGroup != effectivePoolGroup)
                continue;
            if (normalCount < ARRAY_COUNT(normalIdxs))
                normalIdxs[normalCount++] = (u16)i;
        }
    }

    if (specialCount == 0u && normalCount == 0u)
        return FALSE;

    // Prioritize mode-exclusive pools when unlocked, while mixing sheet-specific pools
    // (OPEN_SHEET / CLOSED_SHEET) with shared pools at 2:1 so shared builds remain reachable.
    if (specialCount > 0u)
    {
        bool32 useSpecial = TRUE;

        if (normalCount > 0u && !sGeneratedRosterPools[specialIdxs[0]].isLeader)
        {
            u16 sheetOnlyMask = (u16)(COLOSSEUM_ROSTER_COND_OPEN_SHEET | COLOSSEUM_ROSTER_COND_CLOSED_SHEET);
            bool32 allSheetOnly = TRUE;

            for (i = 0; i < specialCount; i++)
            {
                const struct CustomColosseumRosterCond *c = &sGeneratedRosterPools[specialIdxs[i]].unlockCond;
                if ((c->reqFlags & ~sheetOnlyMask) != 0u || c->forbidFlags != 0u || c->minCauldron > 0u)
                {
                    allSheetOnly = FALSE;
                    break;
                }
            }
            if (allSheetOnly)
            {
                u32 mixHash = MixVariantHash(
                    sRunState.runRosterSeed
                    ^ ((u32)sRunState.colosseumId << 24)
                    ^ ((u32)sRunState.format << 20)
                    ^ ((u32)sRunState.battleIndex << 12)
                    ^ ((u32)variantRoll << 4)
                    ^ 0x3C6EF372u);
                // Mix 2:1 in favor of sheet-specialized pools while keeping shared pools in rotation.
                if ((mixHash % 3u) == 2u)
                    useSpecial = FALSE;
            }
        }

        if (useSpecial)
        {
            if (specialCount <= CUSTOM_COLOSSEUM_ROSTER_VARIANT_COUNT || IsCurrentRunFirstMeeting())
            {
                chosenPoolIdx = specialIdxs[variantRoll % specialCount];
            }
            else
            {
                u32 poolHash = MixVariantHash(
                    sRunState.runRosterSeed
                    ^ ((u32)sRunState.colosseumId << 24)
                    ^ ((u32)sRunState.format << 20)
                    ^ ((u32)sRunState.rank << 16)
                    ^ ((u32)sRunState.battleIndex << 12)
                    ^ ((u32)variantRoll << 4)
                    ^ 0xBB67AE85u);
                chosenPoolIdx = specialIdxs[poolHash % specialCount];
            }
        }
        else if (normalCount == 1u || sGeneratedRosterPools[normalIdxs[0]].isLeader)
        {
            chosenPoolIdx = normalIdxs[0];
        }
        else
        {
            u32 poolHash = MixVariantHash(
                sRunState.runRosterSeed
                ^ ((u32)sRunState.colosseumId << 24)
                ^ ((u32)sRunState.format << 20)
                ^ ((u32)sRunState.rank << 16)
                ^ ((u32)sRunState.battleIndex << 12)
                ^ ((u32)variantRoll << 4)
                ^ 0x6A09E667u);
            chosenPoolIdx = normalIdxs[poolHash % normalCount];
        }
    }
    else if (normalCount == 1u || sGeneratedRosterPools[normalIdxs[0]].isLeader)
    {
        chosenPoolIdx = normalIdxs[0];
    }
    else if (normalCount <= CUSTOM_COLOSSEUM_ROSTER_VARIANT_COUNT || IsCurrentRunFirstMeeting())
    {
        chosenPoolIdx = normalIdxs[variantRoll % normalCount];
    }
    else
    {
        u32 poolHash = MixVariantHash(
            sRunState.runRosterSeed
            ^ ((u32)sRunState.colosseumId << 24)
            ^ ((u32)sRunState.format << 20)
            ^ ((u32)sRunState.rank << 16)
            ^ ((u32)sRunState.battleIndex << 12)
            ^ ((u32)variantRoll << 4)
            ^ 0x6A09E667u);
        chosenPoolIdx = normalIdxs[poolHash % normalCount];
    }

    pool = &sGeneratedRosterPools[chosenPoolIdx];
    if (pool->comboCount == 0u)
        return FALSE;

    // Leaders, single-combo pools, and first-ever runs deterministically select combo 0.
    if (pool->isLeader || pool->comboCount == 1u || IsCurrentRunFirstMeeting())
    {
        comboIdx = 0u;
    }
    else
    {
        u8 orderSalt = (sRunState.battleIndex < CUSTOM_COLOSSEUM_REGULAR_BATTLES_PER_CUP)
            ? sRunState.opponentOrder[sRunState.battleIndex]
            : 0u;
        u32 h = MixVariantHash(
            ((u32)sRunState.colosseumId << 24)
          ^ ((u32)sRunState.format << 20)
          ^ ((u32)sRunState.rank << 16)
          ^ ((u32)sRunState.battleIndex << 12)
          ^ ((u32)orderSalt << 8)
          ^ ((u32)variantRoll << 4)
          ^ (sColosseumVariantSeq * 0x9E3779B9u));

        comboIdx = (u16)(h % pool->comboCount);
    }

    *outPoolIdx = chosenPoolIdx;
    *outComboMask = sGeneratedRosterCombos[pool->comboOffset + comboIdx];
    return TRUE;
}

/*
 * Computes the effective Pass-1 held item for one candidate set on `slotId`
 * after applying any matching non-PASSIVE_SLOT_ACTIVE item overlays.
 *
 * Params:
 *   pool        - Active generated roster pool descriptor.
 *   slotId      - Pool member slot [0..pool->memberCount-1].
 *   baseItem    - Held item from the candidate set in sGeneratedRosterSets[].
 *   activeFlags - Active COLOSSEUM_ROSTER_COND_* bitmask (Pass-1).
 *   cauldron    - Clamped Fiend's Cauldron level [0..4].
 * Returns:
 *   Effective enum Item used for Pass-1 Item Clause collision filtering.
 */
static enum Item GetEffectivePass1ItemForSlot(
    const struct CustomColosseumRosterPool *pool,
    u8 slotId,
    enum Item baseItem,
    u16 activeFlags,
    u8 cauldron)
{
    enum Item item = baseItem;
    u32 i;

    for (i = 0; i < pool->overlayCount; i++)
    {
        const struct CustomColosseumRosterOverlay *ovl = &sGeneratedRosterOverlays[pool->overlayOffset + i];

        if (ovl->slotId != slotId)
            continue;
        if ((ovl->cond.reqFlags & COLOSSEUM_ROSTER_COND_PASSIVE_SLOT_ACTIVE) != 0u)
            continue;
        if ((ovl->fieldMask & COLOSSEUM_OVL_FIELD_ITEM) == 0u)
            continue;
        if (!RosterCondMatches(&ovl->cond, activeFlags, cauldron))
            continue;
        item = ovl->spec.heldItem;
    }
    return item;
}

/*
 * Deterministically draws one setId from `mem`'s weighted candidate list while
 * excluding sets whose effective Pass-1 held item collides with `usedItems`.
 *
 * Params:
 *   pool          - Active generated roster pool descriptor.
 *   slotId        - Pool member slot index [0..pool->memberCount-1].
 *   mem           - Member descriptor referencing sGeneratedRosterSetRefs[].
 *   activeFlags   - Active Pass-1 COLOSSEUM_ROSTER_COND_* bitmask.
 *   cauldron      - Clamped Fiend's Cauldron level [0..4].
 *   slotSeed      - Deterministic per-(run, round, pool, combo, slot) seed.
 *   usedItems     - Effective Pass-1 items already claimed by earlier slots.
 *   usedItemCount - Number of valid entries in `usedItems`.
 * Preconditions:
 *   Build-time lint guarantees mem->setRefCount >= 1 and at least one
 *   collision-free set exists in fewest-first slot order.
 * Returns:
 *   Selected index into sGeneratedRosterSets[] (falls back to ref[0] only if
 *   all candidates unexpectedly collide).
 */
static u16 SelectWeightedRosterSetId(
    const struct CustomColosseumRosterPool *pool,
    u8 slotId,
    const struct CustomColosseumRosterMember *mem,
    u16 activeFlags,
    u8 cauldron,
    u32 slotSeed,
    const enum Item *usedItems,
    u8 usedItemCount)
{
    u32 totalWeight = 0u;
    u32 roll;
    u32 accum = 0u;
    u8 i;
    u8 j;

    // Guard malformed empty ref list.
    if (mem->setRefCount == 0u)
        return 0u;

    // Single-set slots (Leaders, Warmup, and 1-set species) need no draw.
    if (mem->setRefCount == 1u)
        return sGeneratedRosterSetRefs[mem->setRefOffset].setId;

    // Sum weights across sheet-compatible and Item-Clause-compatible candidate sets.
    for (i = 0; i < mem->setRefCount; i++)
    {
        const struct CustomColosseumRosterSetRef *ref = &sGeneratedRosterSetRefs[mem->setRefOffset + i];
        const struct CustomColosseumRosterSetMeta *meta = &sGeneratedRosterSetMeta[ref->setId];
        enum Item effItem;
        bool32 conflict = FALSE;

        if ((meta->reqFlags & ~activeFlags) != 0u)
            continue;
        effItem = GetEffectivePass1ItemForSlot(
            pool, slotId, sGeneratedRosterSets[ref->setId].heldItem, activeFlags, cauldron);

        if (effItem != ITEM_NONE)
        {
            for (j = 0; j < usedItemCount; j++)
            {
                if (usedItems[j] == effItem)
                {
                    conflict = TRUE;
                    break;
                }
            }
        }
        if (!conflict)
            totalWeight += ref->weight;
    }

    // Defensive fallback: if all sheet-matching sets collided, retry ignoring sheet reqFlags;
    // otherwise fall back to baseline set 0 (unreachable when build-time lint passes).
    if (totalWeight == 0u)
    {
        for (i = 0; i < mem->setRefCount; i++)
        {
            const struct CustomColosseumRosterSetRef *ref = &sGeneratedRosterSetRefs[mem->setRefOffset + i];
            if ((sGeneratedRosterSetMeta[ref->setId].reqFlags & ~activeFlags) == 0u)
                return ref->setId;
        }
        return sGeneratedRosterSetRefs[mem->setRefOffset].setId;
    }

    // Pick candidate via deterministic weighted draw from slotSeed.
    roll = MixVariantHash(slotSeed) % totalWeight;
    for (i = 0; i < mem->setRefCount; i++)
    {
        const struct CustomColosseumRosterSetRef *ref = &sGeneratedRosterSetRefs[mem->setRefOffset + i];
        const struct CustomColosseumRosterSetMeta *meta = &sGeneratedRosterSetMeta[ref->setId];
        enum Item effItem;
        bool32 conflict = FALSE;

        if ((meta->reqFlags & ~activeFlags) != 0u)
            continue;
        effItem = GetEffectivePass1ItemForSlot(
            pool, slotId, sGeneratedRosterSets[ref->setId].heldItem, activeFlags, cauldron);

        if (effItem != ITEM_NONE)
        {
            for (j = 0; j < usedItemCount; j++)
            {
                if (usedItems[j] == effItem)
                {
                    conflict = TRUE;
                    break;
                }
            }
        }
        if (conflict)
            continue;

        accum += ref->weight;
        if (roll < accum)
            return ref->setId;
    }

    // Defensive tail fallback to primary set.
    return sGeneratedRosterSetRefs[mem->setRefOffset].setId;
}

/*
 * Synthesizes a 6-Pokemon opponent roster from sGeneratedRosterPools[] using a
 * 2-pass overlay pipeline and weighted set_id selection:
 *   Pass 0: Unpack comboMask slots and pick one weighted set_id per slot in
 *           fewest-candidates-first order with Item Clause collision avoidance.
 *   Pass 1: Apply non-PASSIVE_SLOT_ACTIVE overlays onto chosen specs and
 *           materialize sRunState.currentOpponentRoster[0..5].
 *   Pass 2: Compute sRunState.oppPassiveEligibleMask, then apply PASSIVE_SLOT_ACTIVE
 *           overlays onto passive-eligible slots and rebuild only modified slots.
 *
 * Params:
 *   activeFlags - Active COLOSSEUM_ROSTER_COND_* bitmask (excluding PASSIVE_SLOT_ACTIVE).
 *   variantRoll - Pre-rolled round variant index [0..2].
 * Preconditions:
 *   sRunState.runActive == TRUE and sRunState.activeGimmickMask is already resolved.
 * Postconditions:
 *   On TRUE, sRunState.activeSynthOppDef, currentOpponentRoster, oppPassiveEligibleMask,
 *   activeBattleCoreMask, activeDecoyMask, activeRosterPoolIdx, activeRosterComboMask,
 *   and activeRosterSetIds[] are fully populated. On FALSE, activeSynthOppValid remains FALSE.
 * Returns:
 *   TRUE if a 3-layer roster was synthesized; FALSE to fall back to legacy tables.
 */
static bool32 IsFallbackItemTaken(
    enum Item candidate,
    const enum Item *usedItems,
    u8 usedCount,
    const struct CustomColosseumMonSpec *futureMembers,
    u32 slotIdx)
{
    u32 j;

    // ITEM_NONE never collides under Item Clause.
    if (candidate == ITEM_NONE)
        return FALSE;

    // Reject items already claimed by earlier finalized slots.
    if (usedItems != NULL)
    {
        for (j = 0; j < usedCount; j++)
        {
            if (usedItems[j] == candidate)
                return TRUE;
        }
    }

    // Reject items already reserved by later slots in the same party.
    if (futureMembers != NULL)
    {
        for (j = slotIdx + 1u; j < PARTY_SIZE; j++)
        {
            if (futureMembers[j].heldItem == candidate)
                return TRUE;
        }
    }

    return FALSE;
}

enum Item CustomColosseum_PickRoleAwareFallbackItem(
    const struct CustomColosseumMonSpec *spec,
    const enum Item *usedItems,
    u8 usedCount,
    const struct CustomColosseumMonSpec *futureMembers,
    u32 slotIdx)
{
    static const enum Item sPhysOffenseItems[] = {
        ITEM_CLEAR_AMULET,
        ITEM_LIFE_ORB,
        ITEM_MUSCLE_BAND,
        ITEM_EXPERT_BELT,
        ITEM_ASSAULT_VEST,
        ITEM_FOCUS_SASH,
        ITEM_LUM_BERRY,
        ITEM_CHOICE_BAND,
        ITEM_SITRUS_BERRY,
        ITEM_COVERT_CLOAK,
        ITEM_HEAVY_DUTY_BOOTS,
        ITEM_SAFETY_GOGGLES,
        ITEM_MENTAL_HERB,
        ITEM_NONE,
    };
    static const enum Item sSpecOffenseItems[] = {
        ITEM_LIFE_ORB,
        ITEM_WISE_GLASSES,
        ITEM_EXPERT_BELT,
        ITEM_ASSAULT_VEST,
        ITEM_FOCUS_SASH,
        ITEM_COVERT_CLOAK,
        ITEM_SITRUS_BERRY,
        ITEM_LUM_BERRY,
        ITEM_HEAVY_DUTY_BOOTS,
        ITEM_SAFETY_GOGGLES,
        ITEM_MENTAL_HERB,
        ITEM_NONE,
    };
    static const enum Item sBulkSupportItems[] = {
        ITEM_SITRUS_BERRY,
        ITEM_LEFTOVERS,
        ITEM_ROCKY_HELMET,
        ITEM_COVERT_CLOAK,
        ITEM_SAFETY_GOGGLES,
        ITEM_MENTAL_HERB,
        ITEM_HEAVY_DUTY_BOOTS,
        ITEM_LUM_BERRY,
        ITEM_FOCUS_SASH,
        ITEM_EXPERT_BELT,
        ITEM_NONE,
    };
    static const enum Item sGeneralItems[] = {
        ITEM_SITRUS_BERRY,
        ITEM_LUM_BERRY,
        ITEM_FOCUS_SASH,
        ITEM_LEFTOVERS,
        ITEM_LIFE_ORB,
        ITEM_ROCKY_HELMET,
        ITEM_HEAVY_DUTY_BOOTS,
        ITEM_COVERT_CLOAK,
        ITEM_SAFETY_GOGGLES,
        ITEM_EXPERT_BELT,
        ITEM_MENTAL_HERB,
        ITEM_NONE,
    };
    const enum Item *table = sGeneralItems;
    u32 tableCount = ARRAY_COUNT(sGeneralItems);
    bool32 hasStatusMove = FALSE;
    u32 k;

    // Guard NULL spec before inspecting moves or stats.
    if (spec == NULL)
        return ITEM_NONE;

    // Detect status moves so Assault Vest is never assigned to a set it would lock out.
    for (k = 0; k < MAX_MON_MOVES; k++)
    {
        enum Move mv = spec->moves[k];
        if (mv != MOVE_NONE && GetMoveCategory(mv) == DAMAGE_CATEGORY_STATUS)
        {
            hasStatusMove = TRUE;
            break;
        }
    }

    // Classify the collided set's competitive role from its original item and point bias.
    switch (spec->heldItem)
    {
    case ITEM_CHOICE_BAND:
    case ITEM_MUSCLE_BAND:
    case ITEM_CLEAR_AMULET:
    case ITEM_LOADED_DICE:
    case ITEM_SCOPE_LENS:
    case ITEM_PUNCHING_GLOVE:
        table = sPhysOffenseItems;
        tableCount = ARRAY_COUNT(sPhysOffenseItems);
        break;
    case ITEM_CHOICE_SPECS:
    case ITEM_WISE_GLASSES:
    case ITEM_THROAT_SPRAY:
    case ITEM_POWER_HERB:
        table = sSpecOffenseItems;
        tableCount = ARRAY_COUNT(sSpecOffenseItems);
        break;
    case ITEM_EVIOLITE:
    case ITEM_LEFTOVERS:
    case ITEM_SITRUS_BERRY:
    case ITEM_ROCKY_HELMET:
    case ITEM_COVERT_CLOAK:
    case ITEM_SAFETY_GOGGLES:
    case ITEM_MENTAL_HERB:
    case ITEM_HEAVY_DUTY_BOOTS:
    case ITEM_LIGHT_CLAY:
        table = sBulkSupportItems;
        tableCount = ARRAY_COUNT(sBulkSupportItems);
        break;
    case ITEM_LIFE_ORB:
    case ITEM_CHOICE_SCARF:
    case ITEM_EXPERT_BELT:
    case ITEM_ASSAULT_VEST:
    case ITEM_FOCUS_SASH:
        if (spec->points[1] >= 16u && spec->points[1] > spec->points[3])
        {
            table = sPhysOffenseItems;
            tableCount = ARRAY_COUNT(sPhysOffenseItems);
        }
        else if (spec->points[3] >= 16u && spec->points[3] > spec->points[1])
        {
            table = sSpecOffenseItems;
            tableCount = ARRAY_COUNT(sSpecOffenseItems);
        }
        else if (spec->points[2] + spec->points[4] >= 20u)
        {
            table = sBulkSupportItems;
            tableCount = ARRAY_COUNT(sBulkSupportItems);
        }
        break;
    default:
        if (spec->points[1] >= 20u && spec->points[1] > spec->points[3])
        {
            table = sPhysOffenseItems;
            tableCount = ARRAY_COUNT(sPhysOffenseItems);
        }
        else if (spec->points[3] >= 20u && spec->points[3] > spec->points[1])
        {
            table = sSpecOffenseItems;
            tableCount = ARRAY_COUNT(sSpecOffenseItems);
        }
        else if (spec->points[0] >= 20u && (spec->points[2] + spec->points[4]) >= 16u)
        {
            table = sBulkSupportItems;
            tableCount = ARRAY_COUNT(sBulkSupportItems);
        }
        break;
    }

    // Pick the first conflict-free role-compatible item, skipping Assault Vest when status moves exist.
    for (k = 0; k < tableCount; k++)
    {
        enum Item fb = table[k];
        if (fb == ITEM_ASSAULT_VEST && hasStatusMove)
            continue;
        if (!IsFallbackItemTaken(fb, usedItems, usedCount, futureMembers, slotIdx))
            return fb;
    }

    // Returns ITEM_NONE only when every candidate in the role table is already claimed.
    return ITEM_NONE;
}

/*
 * Enforces strict Item Clause across the finalized 6-Pokemon NPC roster so no
 * two opponent slots ever share a non-empty held item. When a duplicate item
 * survives set fallback or overlay application, deterministically redraws a
 * conflict-free set for the same species first, then falls back to an unused
 * role-compatible competitive item (never leaving duplicate Choice Scarf / Sash / etc.).
 */
static void EnforceStrictNpcItemClause(
    struct CustomColosseumMonSpec members[PARTY_SIZE],
    struct Pokemon roster[PARTY_SIZE],
    u16 setIds[PARTY_SIZE],
    u8 gimmickMask,
    bool32 isDoubles,
    bool32 isInverse,
    u32 seed)
{
    enum Item usedItems[PARTY_SIZE];
    u8 usedCount = 0u;
    u8 reqFmtFlag = isDoubles ? COLOSSEUM_SET_META_DOUBLES : COLOSSEUM_SET_META_SINGLES;
    u16 activeCondFlags = ComputeActiveRosterCondFlags(gimmickMask);
    u32 p;

    for (p = 0; p < PARTY_SIZE; p++)
    {
        enum Item item = members[p].heldItem;
        bool32 dup = FALSE;
        u32 j;

        if (item == ITEM_NONE)
            continue;

        for (j = 0; j < usedCount; j++)
        {
            if (usedItems[j] == item)
            {
                dup = TRUE;
                break;
            }
        }

        if (!dup)
        {
            usedItems[usedCount++] = item;
            continue;
        }

        // First try redrawing a conflict-free set for the exact same species.
        {
            u16 pickedIdx = CUSTOM_COLOSSEUM_ROSTER_SET_NONE;
            u32 totalWeight = 0u;
            u32 idx;
            u32 slotSeed = seed ^ ((p + 1u) * 0x9E3779B9u);

            for (idx = 0; idx < CUSTOM_COLOSSEUM_GENERATED_SET_COUNT; idx++)
            {
                const struct CustomColosseumRosterSetMeta *meta = &sGeneratedRosterSetMeta[idx];
                const struct CustomColosseumMonSpec *cand = &sGeneratedRosterSets[idx];
                bool32 conflict = FALSE;
                u32 w;

                if (cand->species != members[p].species)
                    continue;
                if ((meta->flags & reqFmtFlag) == 0u)
                    continue;
                if ((meta->reqFlags & ~activeCondFlags) != 0u)
                    continue;
                if (!isInverse && (meta->flags & COLOSSEUM_SET_META_INVERSE_ONLY) != 0u)
                    continue;
                if ((gimmickMask & (1u << GIMMICK_MEGA)) == 0u && (meta->flags & COLOSSEUM_SET_META_NEEDS_MEGA) != 0u)
                    continue;
                if ((gimmickMask & (1u << GIMMICK_Z_MOVE)) == 0u && (meta->flags & COLOSSEUM_SET_META_NEEDS_Z) != 0u)
                    continue;
                if ((gimmickMask & (1u << GIMMICK_DYNAMAX)) == 0u && (meta->flags & COLOSSEUM_SET_META_NEEDS_DMAX) != 0u)
                    continue;

                if (cand->heldItem != ITEM_NONE)
                {
                    for (j = 0; j < usedCount; j++)
                    {
                        if (usedItems[j] == cand->heldItem)
                        {
                            conflict = TRUE;
                            break;
                        }
                    }
                    // Also avoid colliding with subsequent already-assigned slots.
                    for (j = p + 1u; j < PARTY_SIZE && !conflict; j++)
                    {
                        if (members[j].heldItem == cand->heldItem)
                            conflict = TRUE;
                    }
                }
                if (conflict)
                    continue;

                w = (meta->weight > 0u) ? (u32)meta->weight : 1u;
                totalWeight += w;
                if ((MixVariantHash(slotSeed ^ (idx * 0x85EBCA6Bu)) % totalWeight) < w)
                    pickedIdx = (u16)idx;
            }

            if (pickedIdx != CUSTOM_COLOSSEUM_ROSTER_SET_NONE)
            {
                members[p] = sGeneratedRosterSets[pickedIdx];
                if (setIds != NULL)
                    setIds[p] = pickedIdx;
            }
            else
            {
                // Role-aware fallback: swap the collided item to an unused role-compatible item.
                members[p].heldItem = CustomColosseum_PickRoleAwareFallbackItem(
                    &members[p], usedItems, usedCount, members, p);
            }

            CustomColosseum_BuildMonFromSpec(&roster[p], &members[p], gimmickMask);
            if (members[p].heldItem != ITEM_NONE && usedCount < PARTY_SIZE)
                usedItems[usedCount++] = members[p].heldItem;
        }
    }
}

static bool32 TrySynthesizeGeneratedRoster(u16 activeFlags, u8 variantRoll)
{
    u8 cauldron = sRunState.cauldronLevel;
    u16 poolIdx = CUSTOM_COLOSSEUM_ROSTER_POOL_NONE;
    u16 comboMask = 0u;
    const struct CustomColosseumRosterPool *pool;
    u8 chosenSlots[PARTY_SIZE];
    u8 pickOrder[PARTY_SIZE];
    u16 chosenSetIds[PARTY_SIZE];
    enum Item usedItems[PARTY_SIZE];
    u8 usedItemCount = 0u;
    u8 chosenCount = 0u;
    u8 coreMask = 0u;
    u8 decoyMask = 0u;
    u8 coreBits = 0u;
    u32 roundSetBaseSeed;
    bool32 isLeader;
    bool32 isMaster;
    bool32 isStarviewFinal;
    u32 i;
    u32 p;

    if (cauldron > CUSTOM_COLOSSEUM_CAULDRON_MAX)
        cauldron = CUSTOM_COLOSSEUM_CAULDRON_MAX;

    if (!SelectGeneratedRosterPool(activeFlags, cauldron, variantRoll, &poolIdx, &comboMask))
        return FALSE;

    pool = &sGeneratedRosterPools[poolIdx];

    // Unpack exactly 6 member slot IDs from the pre-validated combo bitmask.
    for (i = 0; i < pool->memberCount && chosenCount < PARTY_SIZE; i++)
    {
        if ((comboMask & (1u << i)) != 0u)
            chosenSlots[chosenCount++] = (u8)i;
    }
    if (chosenCount != PARTY_SIZE)
        return FALSE;

    // Order slots by (setRefCount ascending, slotId ascending) so fixed-item slots
    // claim their items before flexible multi-set slots draw (matches build-time lint).
    for (p = 0; p < PARTY_SIZE; p++)
        pickOrder[p] = (u8)p;
    for (p = 1; p < PARTY_SIZE; p++)
    {
        u8 keyPartyIdx = pickOrder[p];
        u8 keySlotId = chosenSlots[keyPartyIdx];
        u8 keyCount = sGeneratedRosterMembers[pool->memberOffset + keySlotId].setRefCount;
        s32 j = (s32)p - 1;

        while (j >= 0)
        {
            u8 prevSlotId = chosenSlots[pickOrder[j]];
            u8 prevCount = sGeneratedRosterMembers[pool->memberOffset + prevSlotId].setRefCount;

            if (prevCount < keyCount || (prevCount == keyCount && prevSlotId <= keySlotId))
                break;
            pickOrder[j + 1] = pickOrder[j];
            j--;
        }
        pickOrder[j + 1] = keyPartyIdx;
    }

    // Pass 0: draw one weighted setId per chosen slot using pure per-run hash (idempotent mid-round).
    roundSetBaseSeed = sRunState.runRosterSeed
                     ^ ((u32)sRunState.battleIndex * 0x85EBCA6Bu)
                     ^ ((u32)poolIdx << 16)
                     ^ (u32)comboMask;
    for (i = 0; i < PARTY_SIZE; i++)
    {
        u8 partyIdx = pickOrder[i];
        u8 slotId = chosenSlots[partyIdx];
        const struct CustomColosseumRosterMember *mem = &sGeneratedRosterMembers[pool->memberOffset + slotId];
        u32 slotSeed = roundSetBaseSeed ^ (((u32)slotId + 1u) * 0xC2B2AE35u);
        u16 setId = SelectWeightedRosterSetId(
            pool, slotId, mem, activeFlags, cauldron, slotSeed, usedItems, usedItemCount);
        enum Item effItem = GetEffectivePass1ItemForSlot(
            pool, slotId, sGeneratedRosterSets[setId].heldItem, activeFlags, cauldron);

        chosenSetIds[partyIdx] = setId;
        if (effItem != ITEM_NONE && usedItemCount < PARTY_SIZE)
            usedItems[usedItemCount++] = effItem;
    }

    // Populate opponent descriptor header from pool metadata.
    memset(&sRunState.activeSynthOppDef, 0, sizeof(sRunState.activeSynthOppDef));
    sRunState.activeSynthOppDef.nameUtf8 = pool->nameUtf8;
    sRunState.activeSynthOppDef.archetypeUtf8 = pool->archetypeUtf8;
    sRunState.activeSynthOppDef.gbaName = pool->gbaName;
    sRunState.activeSynthOppDef.trainerClass = pool->trainerClass;
    sRunState.activeSynthOppDef.trainerPic = pool->trainerPic;
    sRunState.activeSynthOppDef.isLeader = pool->isLeader;
    sRunState.activeSynthOppDef.rosterPolicy = pool->isLeader
        ? CUSTOM_COLOSSEUM_ROSTER_FIXED
        : CUSTOM_COLOSSEUM_ROSTER_AUTO;
    sRunState.activeSynthOppDef.aiStyle = pool->aiStyle;

    // Pass 1: resolve chosen set specs + all matching non-PASSIVE_SLOT_ACTIVE overlays.
    memset(sRunState.currentOpponentRoster, 0, sizeof(sRunState.currentOpponentRoster));
    for (p = 0; p < PARTY_SIZE; p++)
    {
        u8 slotId = chosenSlots[p];
        const struct CustomColosseumRosterMember *mem = &sGeneratedRosterMembers[pool->memberOffset + slotId];
        u16 setId = chosenSetIds[p];
        struct CustomColosseumMonSpec spec = sGeneratedRosterSets[setId];
        bool8 battleCore = ((mem->flags & COLOSSEUM_ROSTER_MEM_FLAG_BATTLE_CORE) != 0u) ? TRUE : FALSE;
        bool8 decoyFlag = ((mem->flags & COLOSSEUM_ROSTER_MEM_FLAG_DECOY) != 0u) ? TRUE : FALSE;

        for (i = 0; i < pool->overlayCount; i++)
        {
            const struct CustomColosseumRosterOverlay *ovl = &sGeneratedRosterOverlays[pool->overlayOffset + i];

            if (ovl->slotId != slotId)
                continue;
            if ((ovl->cond.reqFlags & COLOSSEUM_ROSTER_COND_PASSIVE_SLOT_ACTIVE) != 0u)
                continue;
            if (!RosterCondMatches(&ovl->cond, activeFlags, cauldron))
                continue;
            ApplyRosterOverlayToSlot(ovl, &spec, &battleCore, &decoyFlag);
        }

        sRunState.activeRosterSetIds[p] = setId;
        sRunState.activeSynthOppDef.members[p] = spec;
        if (battleCore)
            coreMask |= (u8)(1u << p);
        if (decoyFlag)
            decoyMask |= (u8)(1u << p);

        CustomColosseum_BuildMonFromSpec(&sRunState.currentOpponentRoster[p],
                                         &sRunState.activeSynthOppDef.members[p],
                                         sRunState.activeGimmickMask);
    }

    // Compute per-slot opponent passive eligibility mask before running Pass 2 overlays.
    isLeader = CustomColosseum_IsLeaderBattleIndex(
        sRunState.battleIndex,
        (enum CustomColosseumMatchFormat)sRunState.matchFormat) || pool->isLeader;
    isMaster = (sRunState.rank == CUSTOM_COLOSSEUM_RANK_MASTER)
        || (pool->isLeader && cauldron >= 11u);
    isStarviewFinal = (sRunState.colosseumId == CUSTOM_COLOSSEUM_STARVIEW
                    && sRunState.rank == CUSTOM_COLOSSEUM_RANK_MASTER
                    && CustomColosseum_IsLeaderBattleIndex(
                           sRunState.battleIndex,
                           (enum CustomColosseumMatchFormat)sRunState.matchFormat));

    sRunState.oppPassiveEligibleMask = CustomPassive_ComputeOppEligibleMask(
        sRunState.currentOpponentRoster,
        PARTY_SIZE,
        cauldron,
        isLeader,
        isMaster,
        isStarviewFinal);

    // Pass 2: apply PASSIVE_SLOT_ACTIVE overlays exclusively onto passive-eligible party slots.
    if (sRunState.oppPassiveEligibleMask != 0u && pool->overlayCount > 0u)
    {
        u16 pass2Flags = (u16)(activeFlags | COLOSSEUM_ROSTER_COND_PASSIVE_SLOT_ACTIVE);

        for (p = 0; p < PARTY_SIZE; p++)
        {
            u8 slotId = chosenSlots[p];
            bool8 battleCore = ((coreMask & (1u << p)) != 0u) ? TRUE : FALSE;
            bool8 decoyFlag = ((decoyMask & (1u << p)) != 0u) ? TRUE : FALSE;
            bool32 changed = FALSE;

            if ((sRunState.oppPassiveEligibleMask & (1u << p)) == 0u)
                continue;

            for (i = 0; i < pool->overlayCount; i++)
            {
                const struct CustomColosseumRosterOverlay *ovl = &sGeneratedRosterOverlays[pool->overlayOffset + i];

                if (ovl->slotId != slotId)
                    continue;
                if ((ovl->cond.reqFlags & COLOSSEUM_ROSTER_COND_PASSIVE_SLOT_ACTIVE) == 0u)
                    continue;
                if (!RosterCondMatches(&ovl->cond, pass2Flags, cauldron))
                    continue;
                ApplyRosterOverlayToSlot(ovl, &sRunState.activeSynthOppDef.members[p], &battleCore, &decoyFlag);
                changed = TRUE;
            }

            if (changed)
            {
                if (battleCore)
                    coreMask |= (u8)(1u << p);
                else
                    coreMask &= (u8)(~(1u << p));

                if (decoyFlag)
                    decoyMask |= (u8)(1u << p);
                else
                    decoyMask &= (u8)(~(1u << p));

                CustomColosseum_BuildMonFromSpec(&sRunState.currentOpponentRoster[p],
                                                 &sRunState.activeSynthOppDef.members[p],
                                                 sRunState.activeGimmickMask);
            }
        }
    }

    // Guarantee strict NPC Item Clause across all 6 slots even after Pass 2 overlays.
    EnforceStrictNpcItemClause(
        sRunState.activeSynthOppDef.members,
        sRunState.currentOpponentRoster,
        sRunState.activeRosterSetIds,
        sRunState.activeGimmickMask,
        sRunState.format == CUSTOM_COLOSSEUM_FORMAT_DOUBLES,
        sCupDefs[sRunState.colosseumId].specialRule == CUSTOM_COLOSSEUM_RULE_REVERSE,
        roundSetBaseSeed ^ 0x51A7BEEFu);

    // Derive legacy doublesCoreCount summary [1..2] alongside exact 6-bit battle-core/decoy masks.
    for (p = 0; p < PARTY_SIZE; p++)
    {
        if ((coreMask & (1u << p)) != 0u)
            coreBits++;
    }
    sRunState.activeSynthOppDef.doublesCoreCount = (coreBits >= 2u) ? 2u : 1u;
    sRunState.activeBattleCoreMask = coreMask;
    sRunState.activeDecoyMask = decoyMask;
    sRunState.activeRosterPoolIdx = poolIdx;
    sRunState.activeRosterComboMask = comboMask;
    sRunState.activeVariantIndex = pool->archetypeIdx;
    sRunState.activeSynthOppValid = TRUE;
    return TRUE;
}

/*
 * Dynamically synthesizes a 6-Pokemon opponent roster directly from the full
 * 1,025-species set dictionary (sGeneratedRosterSets[] + sGeneratedRosterSetMeta[])
 * filtered by the active 25%-step Fiend's Cauldron rank window [minQ..maxQ].
 *
 * Uses O(1)-memory deterministic reservoir sampling so every legal National Dex
 * species (unevolved, single-stage, final-stage, Mythical, and Restricted) can
 * appear at its natural rank tier without expanding sGeneratedRosterCombos[].
 *
 * Params:
 *   baseOpp     - Fallback trainer descriptor supplying trainer name/class/pic for R1..R6.
 *   variantRoll - Pre-rolled round variant index [0..2].
 * Preconditions:
 *   sRunState.runActive == TRUE, specialBattleKind == NONE, and activeGimmickMask is resolved.
 * Postconditions:
 *   On TRUE, sRunState.activeSynthOppDef, currentOpponentRoster[0..5], oppPassiveEligibleMask,
 *   activeRosterSetIds[0..5], activeSynthOppValid, and usedIntensityDynamicRoster are populated,
 *   with activeRosterPoolIdx == CUSTOM_COLOSSEUM_ROSTER_POOL_NONE (unknown-pool HPTL belief).
 * Returns:
 *   TRUE when 6 distinct NatDex species passing Item Clause were materialized; FALSE otherwise.
 */
static bool32 TrySynthesizeIntensityRoster(const struct CustomColosseumOpponentDef *baseOpp, u8 variantRoll)
{
    static const u8 sExpandSteps[] = { 0u, 2u, 4u, 8u, 40u };
    const struct CustomColosseumCupDef *cup;
    bool32 isDoubles;
    bool32 isInverse;
    bool32 isLeader;
    bool32 isMaster;
    bool32 isStarviewFinal;
    u8 cauldron;
    u8 baseEffTier;
    u8 roundEffTier;
    u8 minQ = 1u;
    u8 maxQ = 40u;
    u8 gimmickMask;
    u16 chosenSetIds[PARTY_SIZE];
    u16 usedDex[PARTY_SIZE];
    enum Item usedItems[PARTY_SIZE];
    u8 usedItemCount = 0u;
    u32 baseSeed;
    u32 p;
    u32 idx;
    u32 e;
    u16 activeCondFlags;

    if (sRunState.specialBattleKind != CUSTOM_MGBA_COLOSSEUM_SPECIAL_NONE)
        return FALSE;
    if (sRunState.colosseumId >= CUSTOM_COLOSSEUM_COUNT)
        return FALSE;

    cup = &sCupDefs[sRunState.colosseumId];
    isDoubles = (sRunState.format == CUSTOM_COLOSSEUM_FORMAT_DOUBLES);
    isInverse = (cup->specialRule == CUSTOM_COLOSSEUM_RULE_REVERSE);
    isLeader = CustomColosseum_IsLeaderBattleIndex(
        sRunState.battleIndex,
        (enum CustomColosseumMatchFormat)sRunState.matchFormat);
    gimmickMask = sRunState.activeGimmickMask;
    cauldron = sRunState.cauldronLevel;
    if (cauldron > CUSTOM_COLOSSEUM_CAULDRON_MAX)
        cauldron = CUSTOM_COLOSSEUM_CAULDRON_MAX;
    baseEffTier = CustomColosseum_GetCupIntensityRankTier((enum CustomColosseumId)sRunState.colosseumId, cauldron);
    roundEffTier = baseEffTier;

    // Escalate Semifinal by +1 full rank tier and dynamic non-100% Final by +2 rank tiers.
    {
        u8 semiIdx = (u8)(CustomColosseum_GetTotalBattlesInRun() - 2u);
        if (cauldron > 0u)
        {
            if (sRunState.battleIndex == semiIdx)
                roundEffTier = (baseEffTier + 1u <= 14u) ? (u8)(baseEffTier + 1u) : 14u;
            else if (isLeader)
                roundEffTier = (baseEffTier + 2u <= 14u) ? (u8)(baseEffTier + 2u) : 14u;
        }

        // Resolve cup-calibrated quarter-point rank window and apply mild intra-cup round progression.
        CustomColosseum_GetIntensityRankWindow(roundEffTier, &minQ, &maxQ);
        if (sRunState.battleIndex < 2u)
        {
            if (minQ > 1u)
                minQ--;
        }
        else if (cauldron == 0u)
        {
            if (sRunState.battleIndex == semiIdx)
                maxQ = 3u;
            else if (isLeader)
                maxQ = 4u;
        }
    }

    baseSeed = sRunState.runRosterSeed
             ^ ((u32)sRunState.colosseumId << 24)
             ^ ((u32)sRunState.format << 20)
             ^ ((u32)cauldron << 12)
             ^ ((u32)sRunState.battleIndex * 0x85EBCA6Bu)
             ^ ((u32)variantRoll * 0x27D4EB2Du);
    activeCondFlags = ComputeActiveRosterCondFlags(gimmickMask);

    // Draw 6 distinct NatDex species with deterministic weighted reservoir sampling.
    for (p = 0; p < PARTY_SIZE; p++)
    {
        u16 pickedIdx = CUSTOM_COLOSSEUM_ROSTER_SET_NONE;
        u32 slotSeed = baseSeed ^ (((u32)p + 1u) * 0xC2B2AE35u);

        for (e = 0; e < ARRAY_COUNT(sExpandSteps) && pickedIdx == CUSTOM_COLOSSEUM_ROSTER_SET_NONE; e++)
        {
            u8 exp = sExpandSteps[e];
            u8 lo = (minQ > exp) ? (u8)(minQ - exp) : 1u;
            u8 hi = ((u32)maxQ + exp <= CUSTOM_SPECIES_COST_MAX)
                ? (u8)(maxQ + exp)
                : (u8)CUSTOM_SPECIES_COST_MAX;
            u32 totalWeight = 0u;

            for (idx = 0; idx < CUSTOM_COLOSSEUM_GENERATED_SET_COUNT; idx++)
            {
                const struct CustomColosseumRosterSetMeta *meta = &sGeneratedRosterSetMeta[idx];
                const struct CustomColosseumMonSpec *spec = &sGeneratedRosterSets[idx];
                u8 reqFmtFlag = isDoubles ? COLOSSEUM_SET_META_DOUBLES : COLOSSEUM_SET_META_SINGLES;
                u8 q;
                u16 dex;
                enum Item effItem;
                u32 w;
                u32 j;
                bool32 dup;

                if ((meta->flags & reqFmtFlag) == 0u)
                    continue;
                if ((meta->reqFlags & ~activeCondFlags) != 0u)
                    continue;
                if (!isInverse && (meta->flags & COLOSSEUM_SET_META_INVERSE_ONLY) != 0u)
                    continue;
                if ((gimmickMask & (1u << GIMMICK_MEGA)) == 0u
                 && (meta->flags & COLOSSEUM_SET_META_NEEDS_MEGA) != 0u)
                    continue;
                if ((gimmickMask & (1u << GIMMICK_Z_MOVE)) == 0u
                 && (meta->flags & COLOSSEUM_SET_META_NEEDS_Z) != 0u)
                    continue;
                if ((gimmickMask & (1u << GIMMICK_DYNAMAX)) == 0u
                 && (meta->flags & COLOSSEUM_SET_META_NEEDS_DMAX) != 0u)
                    continue;

                q = CustomSpeciesRank_GetCostQuarterForContext(spec->species, isDoubles, isInverse, gimmickMask);
                if (q == 0u)
                    q = CustomSpeciesRank_GetCostQuarter(spec->species);
                if (q < lo || q > hi)
                    continue;

                // Enforce Species Clause by National Dex number across all 6 party slots.
                dex = SpeciesToNationalPokedexNum(spec->species);
                dup = FALSE;
                for (j = 0; j < p; j++)
                {
                    if (usedDex[j] == dex)
                    {
                        dup = TRUE;
                        break;
                    }
                }
                if (dup)
                    continue;

                // Strip strong competitive held items at introductory effective tiers (F..E+).
                effItem = spec->heldItem;
                if (cauldron == 0u || roundEffTier <= 1u)
                    effItem = ITEM_NONE;
                else if (roundEffTier == 2u
                      && effItem != ITEM_NONE
                      && effItem != ITEM_ORAN_BERRY
                      && effItem != ITEM_SITRUS_BERRY)
                    effItem = ITEM_NONE;

                // Enforce Item Clause across non-empty held items.
                if (effItem != ITEM_NONE)
                {
                    for (j = 0; j < usedItemCount; j++)
                    {
                        if (usedItems[j] == effItem)
                        {
                            dup = TRUE;
                            break;
                        }
                    }
                    if (dup)
                        continue;
                }

                w = (meta->weight > 0u) ? (u32)meta->weight : 1u;
                if (meta->reqFlags != 0u)
                    w *= 2u; /* Favor sheet-specialized sets when matching active sheet mode */
                if (isInverse && (meta->flags & COLOSSEUM_SET_META_INVERSE_ONLY) != 0u)
                    w *= 3u;
                // On dynamic non-100% Finals, favor the cup Leader's signature species when within tier bounds.
                if (isLeader)
                {
                    const struct CustomColosseumOpponentDef *sigLeader = &sLeaderOpponents[sRunState.colosseumId];
                    for (j = 0; j < PARTY_SIZE; j++)
                    {
                        if (sigLeader->members[j].species == spec->species)
                        {
                            w *= 4u;
                            break;
                        }
                    }
                }
                totalWeight += w;
                if ((MixVariantHash(slotSeed ^ ((u32)idx * 0x9E3779B9u) ^ (e * 0x45D9F3Bu)) % totalWeight) < w)
                    pickedIdx = (u16)idx;
            }
        }

        if (pickedIdx == CUSTOM_COLOSSEUM_ROSTER_SET_NONE)
            return FALSE;

        chosenSetIds[p] = pickedIdx;
        usedDex[p] = SpeciesToNationalPokedexNum(sGeneratedRosterSets[pickedIdx].species);
        {
            enum Item effItem = sGeneratedRosterSets[pickedIdx].heldItem;
            if (cauldron == 0u || roundEffTier <= 1u)
                effItem = ITEM_NONE;
            else if (roundEffTier == 2u
                  && effItem != ITEM_NONE
                  && effItem != ITEM_ORAN_BERRY
                  && effItem != ITEM_SITRUS_BERRY)
                effItem = ITEM_NONE;
            if (effItem != ITEM_NONE && usedItemCount < PARTY_SIZE)
                usedItems[usedItemCount++] = effItem;
        }
    }

    // Populate opponent metadata using cup Leader identity on Battle 7 and regular FRLG trainers on R1..R6.
    memset(&sRunState.activeSynthOppDef, 0, sizeof(sRunState.activeSynthOppDef));
    if (isLeader)
    {
        sRunState.activeSynthOppDef.nameUtf8 = cup->leaderNameUtf8;
        sRunState.activeSynthOppDef.archetypeUtf8 = CustomColosseum_GetIntensityRankRangeUtf8(roundEffTier);
        sRunState.activeSynthOppDef.gbaName = cup->leaderGbaName;
        sRunState.activeSynthOppDef.trainerClass = cup->leaderClass;
        sRunState.activeSynthOppDef.trainerPic = cup->leaderPic;
        sRunState.activeSynthOppDef.isLeader = TRUE;
        sRunState.activeSynthOppDef.rosterPolicy = CUSTOM_COLOSSEUM_ROSTER_FIXED;
    }
    else if (baseOpp != NULL)
    {
        sRunState.activeSynthOppDef.nameUtf8 = baseOpp->nameUtf8;
        sRunState.activeSynthOppDef.archetypeUtf8 = CustomColosseum_GetIntensityRankRangeUtf8(roundEffTier);
        sRunState.activeSynthOppDef.gbaName = baseOpp->gbaName;
        sRunState.activeSynthOppDef.trainerClass = baseOpp->trainerClass;
        sRunState.activeSynthOppDef.trainerPic = baseOpp->trainerPic;
        sRunState.activeSynthOppDef.isLeader = FALSE;
        sRunState.activeSynthOppDef.rosterPolicy = CUSTOM_COLOSSEUM_ROSTER_AUTO;
    }
    else
    {
        return FALSE;
    }
    sRunState.activeSynthOppDef.aiStyle = CUSTOM_COLOSSEUM_AI_BALANCED;

    // Materialize all 6 chosen Pokemon respecting intensity item capping and active gimmick mask.
    memset(sRunState.currentOpponentRoster, 0, sizeof(sRunState.currentOpponentRoster));
    for (p = 0; p < PARTY_SIZE; p++)
    {
        struct CustomColosseumMonSpec spec = sGeneratedRosterSets[chosenSetIds[p]];

        if (cauldron == 0u || roundEffTier <= 1u)
            spec.heldItem = ITEM_NONE;
        else if (roundEffTier == 2u
              && spec.heldItem != ITEM_NONE
              && spec.heldItem != ITEM_ORAN_BERRY
              && spec.heldItem != ITEM_SITRUS_BERRY)
            spec.heldItem = ITEM_NONE;

        sRunState.activeRosterSetIds[p] = chosenSetIds[p];
        sRunState.activeSynthOppDef.members[p] = spec;
        CustomColosseum_BuildMonFromSpec(&sRunState.currentOpponentRoster[p],
                                         &sRunState.activeSynthOppDef.members[p],
                                         gimmickMask);
    }

    isMaster = (sRunState.rank == CUSTOM_COLOSSEUM_RANK_MASTER) || (isLeader && cauldron >= 11u);
    isStarviewFinal = (sRunState.colosseumId == CUSTOM_COLOSSEUM_STARVIEW
                    && sRunState.rank == CUSTOM_COLOSSEUM_RANK_MASTER
                    && isLeader);
    sRunState.oppPassiveEligibleMask = CustomPassive_ComputeOppEligibleMask(
        sRunState.currentOpponentRoster,
        PARTY_SIZE,
        cauldron,
        isLeader,
        isMaster,
        isStarviewFinal);

    sRunState.activeSynthOppValid = TRUE;
    sRunState.usedIntensityDynamicRoster = TRUE;
    sRunState.activeBattleCoreMask = 0u;
    sRunState.activeDecoyMask = 0u;
    sRunState.activeRosterPoolIdx = CUSTOM_COLOSSEUM_ROSTER_POOL_NONE;
    sRunState.activeRosterComboMask = 0x3Fu;
    sRunState.activeVariantIndex = variantRoll;
    return TRUE;
}

/*
 * Returns TRUE when a trainer class represents a Gym Leader, Elite Four,
 * Champion, Boss, Rival-Late, Professor, or Player avatar that must be
 * reserved for Semifinal (R6), Final (R7), or high-intensity boss rush.
 */
static bool32 IsVipTrainerClass(enum TrainerClassID cls)
{
    return cls == TRAINER_CLASS_LEADER_FRLG
        || cls == TRAINER_CLASS_ELITE_FOUR_FRLG
        || cls == TRAINER_CLASS_CHAMPION_FRLG
        || cls == TRAINER_CLASS_BOSS_FRLG
        || cls == TRAINER_CLASS_RIVAL_LATE_FRLG
        || cls == TRAINER_CLASS_PKMN_PROF_FRLG
        || cls == TRAINER_CLASS_PLAYER_FRLG;
}

/*
 * Enforces the Colosseum round trainer-class progression in place on
 * sRunState.activeSynthOppDef:
 *   - Rounds 1..5 (battleIndex 0..4): regular non-VIP NPC trainers only
 *     (unless an explicit 350% cross-cup Master Leader boss rush is active).
 *   - Round 6 (Semifinal, battleIndex 5): Kanto Gym Leader / Elite Four
 *     disjoint from all 9 facility Battle 7 Leaders (unless already a boss-rush Leader).
 *   - Round 7 (Final, battleIndex 6): preserves the facility's fixed signature Leader.
 */
static void NormalizeRoundTrainerIdentity(void)
{
    if (sRunState.specialBattleKind != CUSTOM_MGBA_COLOSSEUM_SPECIAL_NONE)
        return;

    if (sRunState.battleIndex < 5u)
    {
        if (!sRunState.activeSynthOppDef.isLeader
         && IsVipTrainerClass(sRunState.activeSynthOppDef.trainerClass))
        {
            const struct ColosseumTrainerIdentity *repl = &sRegularReplacementNpcs[sRunState.battleIndex];
            sRunState.activeSynthOppDef.nameUtf8 = repl->nameUtf8;
            sRunState.activeSynthOppDef.gbaName = repl->gbaName;
            sRunState.activeSynthOppDef.trainerClass = repl->trainerClass;
            sRunState.activeSynthOppDef.trainerPic = repl->trainerPic;
        }
    }
    else if (sRunState.battleIndex == 5u)
    {
        if (!sRunState.activeSynthOppDef.isLeader)
        {
            u32 sfIdx = MixVariantHash(
                sRunState.runRosterSeed
                ^ ((u32)sRunState.colosseumId << 8)
                ^ (u32)sRunState.format
                ^ 0x5E41F1A1u) % ARRAY_COUNT(sSemifinalLeaders);
            const struct ColosseumTrainerIdentity *sf = &sSemifinalLeaders[sfIdx];
            sRunState.activeSynthOppDef.nameUtf8 = sf->nameUtf8;
            sRunState.activeSynthOppDef.gbaName = sf->gbaName;
            sRunState.activeSynthOppDef.trainerClass = sf->trainerClass;
            sRunState.activeSynthOppDef.trainerPic = sf->trainerPic;
        }
    }
}

const struct CustomColosseumOpponentDef *CustomColosseum_PrepareCurrentBattle(
    struct Pokemon *outOpponentRoster,
    u8 *outOpponentCount)
{
    const struct CustomColosseumOpponentDef *baseOpp;
    const struct CustomColosseumOpponentDef *activeOpp;
    const struct CustomColosseumCupDef *cup;
    u8 variantRoll;
    u16 activeFlags;
    bool32 synthesized;
    bool32 useFixed100Leader;
    u32 i;

    if (outOpponentCount != NULL)
        *outOpponentCount = 0;

    // During an accepted mid-run retry, 15m draw rematch, or BO3 Game 2/3, preserve the exact
    // opponent 6-mon roster, trainer metadata, passive eligibility, and AI flags rolled for this round.
    if (sRunState.runActive
     && (sRunState.activeBattleIsRetry || sRunState.activeBattleIsDrawRematch || sRunState.bo3MidSeries)
     && sRunState.activeSynthOppValid)
    {
        if (outOpponentRoster != NULL)
            memcpy(outOpponentRoster, sRunState.currentOpponentRoster, sizeof(sRunState.currentOpponentRoster));
        if (outOpponentCount != NULL)
            *outOpponentCount = PARTY_SIZE;
        return &sRunState.activeSynthOppDef;
    }

    ClearActiveSynthState();

    // Guard idle run or out-of-range round.
    baseOpp = GetCurrentRoundOpponentDef();
    if (baseOpp == NULL)
        return NULL;

    // Resolve effective gimmick mask before evaluating 3-layer roster conditions.
    cup = &sCupDefs[sRunState.colosseumId];
    if (sRunState.specialBattleKind == CUSTOM_MGBA_COLOSSEUM_SPECIAL_OPENING)
    {
        sRunState.activeGimmickMask = CUSTOM_COLOSSEUM_GIMMICKS_TERA_ONLY;
    }
    else if (sRunState.specialBattleKind == CUSTOM_MGBA_COLOSSEUM_SPECIAL_SPARRING)
    {
        sRunState.activeGimmickMask = CUSTOM_COLOSSEUM_GIMMICKS_ALL;
    }
    else
    {
        sRunState.activeGimmickMask = (sRunState.colosseumId == CUSTOM_COLOSSEUM_FACTORY
                                    && sRunState.entrySource == CUSTOM_COLOSSEUM_ENTRY_RENTAL)
            ? CustomColosseum_GetRentalEffectiveGimmickMask(sRunState.entryIndex)
            : cup->allowedGimmickMask;
    }

    variantRoll = (sRunState.battleIndex < CUSTOM_COLOSSEUM_BATTLES_PER_CUP)
        ? sRunState.opponentVariants[sRunState.battleIndex]
        : 0u;
    if (variantRoll >= CUSTOM_COLOSSEUM_ROSTER_VARIANT_COUNT)
        variantRoll = 0u;

    // Battle 7 at baseline 100% (step 4) routes into dedicated tier-calibrated fixed Leader
    // rosters (LEADER_100_STD / LEADER_100_MST, +1..+2 tiers above each cup's 100% regular
    // window). Non-100% Cauldron steps with effective tier F..A+ (0..10) draw dynamically
    // from the full set dictionary (R6 Semifinal +1 tier, R7 Final +2 tiers).
    activeFlags = ComputeActiveRosterCondFlags(sRunState.activeGimmickMask);
    useFixed100Leader = (sRunState.specialBattleKind == CUSTOM_MGBA_COLOSSEUM_SPECIAL_NONE
                      && CustomColosseum_IsLeaderBattleIndex(
                             sRunState.battleIndex,
                             (enum CustomColosseumMatchFormat)sRunState.matchFormat)
                      && sRunState.cauldronLevel == CUSTOM_COLOSSEUM_CAULDRON_NEUTRAL);
    if (sRunState.specialBattleKind == CUSTOM_MGBA_COLOSSEUM_SPECIAL_NONE
     && !useFixed100Leader
     && CustomColosseum_GetCupIntensityRankTier((enum CustomColosseumId)sRunState.colosseumId, sRunState.cauldronLevel) <= 10u)
    {
        synthesized = TrySynthesizeIntensityRoster(baseOpp, variantRoll);
        if (!synthesized)
            synthesized = TrySynthesizeGeneratedRoster(activeFlags, variantRoll);
    }
    else
    {
        synthesized = TrySynthesizeGeneratedRoster(activeFlags, variantRoll);
        if (!synthesized && sRunState.specialBattleKind == CUSTOM_MGBA_COLOSSEUM_SPECIAL_NONE)
            synthesized = TrySynthesizeIntensityRoster(baseOpp, variantRoll);
    }
    if (synthesized)
    {
        activeOpp = &sRunState.activeSynthOppDef;
    }
    else
    {
        u8 activeVariant = CustomColosseum_GetActiveVariantIndex();

        sRunState.activeVariantIndex = activeVariant;
        activeOpp = CustomColosseum_GetOpponentVariantDef(baseOpp, activeVariant);
        if (activeOpp == NULL)
            activeOpp = baseOpp;

        // Materialize active legacy variant's 6-Pokemon roster respecting active EV mode and gimmick mask.
        memset(sRunState.currentOpponentRoster, 0, sizeof(sRunState.currentOpponentRoster));
        sRunState.activeSynthOppDef = *activeOpp;
        for (i = 0; i < PARTY_SIZE; i++)
            CustomColosseum_BuildMonFromSpec(&sRunState.currentOpponentRoster[i], &sRunState.activeSynthOppDef.members[i], sRunState.activeGimmickMask);
        EnforceStrictNpcItemClause(
            sRunState.activeSynthOppDef.members,
            sRunState.currentOpponentRoster,
            NULL,
            sRunState.activeGimmickMask,
            sRunState.format == CUSTOM_COLOSSEUM_FORMAT_DOUBLES,
            sCupDefs[sRunState.colosseumId].specialRule == CUSTOM_COLOSSEUM_RULE_REVERSE,
            sRunState.runRosterSeed ^ ((u32)sRunState.battleIndex * 0x85EBCA6Bu));
        sRunState.activeSynthOppValid = TRUE;
        activeOpp = &sRunState.activeSynthOppDef;

        // Compute 6-mon opponent passive eligibility mask from Cauldron Lv.0..4 and Leader/Starview Master rules.
        if (sRunState.specialBattleKind == CUSTOM_MGBA_COLOSSEUM_SPECIAL_NONE)
        {
            bool32 isLeader = CustomColosseum_IsLeaderBattleIndex(
                sRunState.battleIndex,
                (enum CustomColosseumMatchFormat)sRunState.matchFormat) || activeOpp->isLeader;
            bool32 isMaster = (sRunState.rank == CUSTOM_COLOSSEUM_RANK_MASTER)
                || (activeOpp->isLeader && sRunState.cauldronLevel >= 11u);
            bool32 isStarviewFinal = (sRunState.colosseumId == CUSTOM_COLOSSEUM_STARVIEW
                                   && sRunState.rank == CUSTOM_COLOSSEUM_RANK_MASTER
                                   && CustomColosseum_IsLeaderBattleIndex(
                                          sRunState.battleIndex,
                                          (enum CustomColosseumMatchFormat)sRunState.matchFormat));

            sRunState.oppPassiveEligibleMask = CustomPassive_ComputeOppEligibleMask(
                sRunState.currentOpponentRoster,
                PARTY_SIZE,
                sRunState.cauldronLevel,
                isLeader,
                isMaster,
                isStarviewFinal);
        }
        else
        {
            sRunState.oppPassiveEligibleMask = 0u;
        }
    }

    NormalizeRoundTrainerIdentity();
    activeOpp = &sRunState.activeSynthOppDef;

    sRunState.battleOppPassiveMask = sRunState.oppPassiveEligibleMask;

    // Resolve host HPTL policy tier, archetype hint, and fallback ROM AI flags.
    sRunState.activeAiStyle = activeOpp->aiStyle;
    if (sRunState.specialBattleKind == CUSTOM_MGBA_COLOSSEUM_SPECIAL_OPENING)
    {
        sRunState.activeAiPolicy = CUSTOM_COLOSSEUM_AI_POLICY_OPENING;
        sRunState.activeAiFlags = CustomColosseum_ComputeAiFlagsForOpening();
    }
    else if (sRunState.specialBattleKind == CUSTOM_MGBA_COLOSSEUM_SPECIAL_SPARRING)
    {
        sRunState.activeAiPolicy = CUSTOM_COLOSSEUM_AI_POLICY_OPTIMAL;
        sRunState.activeAiFlags = CustomColosseum_ComputeAiFlagsForBattle(
            (enum CustomColosseumFormat)sRunState.format,
            CUSTOM_COLOSSEUM_RANK_STANDARD,
            0u,
            (enum CustomColosseumAiStyle)activeOpp->aiStyle);
    }
    else
    {
        enum CustomColosseumRank aiRank = (enum CustomColosseumRank)sRunState.rank;
        u8 aiRound = sRunState.battleIndex;

        // Cross-cup Master Leaders summoned at 275%+ (steps 11..14) fight at Master Leader tier.
        if (activeOpp->isLeader && sRunState.cauldronLevel >= 11u)
        {
            aiRank = CUSTOM_COLOSSEUM_RANK_MASTER;
            aiRound = CUSTOM_COLOSSEUM_LEADER_BATTLE_INDEX;
        }
        sRunState.activeAiPolicy = CUSTOM_COLOSSEUM_AI_POLICY_OPTIMAL;
        sRunState.activeAiFlags = CustomColosseum_ComputeAiFlagsForBattle(
            (enum CustomColosseumFormat)sRunState.format,
            aiRank,
            aiRound,
            (enum CustomColosseumAiStyle)activeOpp->aiStyle);
    }

    // Synthesize activeTrainer struct so battle engine shows authentic Colosseum identity.
    memset(&sRunState.activeTrainer, 0, sizeof(sRunState.activeTrainer));
    sRunState.activeTrainer.aiFlags = sRunState.activeAiFlags;
    sRunState.activeTrainer.trainerClass = activeOpp->trainerClass;
    sRunState.activeTrainer.trainerPic = activeOpp->trainerPic;
    sRunState.activeTrainer.battleType = (sRunState.format == CUSTOM_COLOSSEUM_FORMAT_DOUBLES)
        ? TRAINER_BATTLE_TYPE_DOUBLES
        : TRAINER_BATTLE_TYPE_SINGLES;
    sRunState.activeTrainer.partySize = CustomColosseum_GetPickCount((enum CustomColosseumFormat)sRunState.format);
    StringCopy(sRunState.activeTrainer.trainerName, activeOpp->gbaName);

    if (outOpponentRoster != NULL)
        memcpy(outOpponentRoster, sRunState.currentOpponentRoster, sizeof(sRunState.currentOpponentRoster));
    if (outOpponentCount != NULL)
        *outOpponentCount = PARTY_SIZE;

    return baseOpp;
}

void CustomColosseum_ResolveSelectionVariety(u8 *outContext, u32 *outSeed)
{
    const struct CustomColosseumSaveData *save;
    const struct CustomColosseumCupRecord *rec;
    bool32 isDoubles;
    u16 clears;
    u8 attempts;
    u8 lostFlag;
    u8 ctx;
    u32 seed;

    // Idle state and Opening Exhibition stay strictly deterministic rank-1.
    if (!sRunState.runActive
     || sRunState.specialBattleKind == CUSTOM_MGBA_COLOSSEUM_SPECIAL_OPENING)
    {
        if (outContext != NULL)
            *outContext = CUSTOM_MGBA_AI_SELECT_CTX_DETERMINISTIC;
        if (outSeed != NULL)
            *outSeed = 0u;
        return;
    }

    sColosseumSelectSeq++;

    // Sparring mode tracks session attempt count in EWRAM without mutating SaveBlock3.
    if (sRunState.specialBattleKind == CUSTOM_MGBA_COLOSSEUM_SPECIAL_SPARRING)
    {
        ctx = (sSparringAttempts == 0u)
            ? CUSTOM_MGBA_AI_SELECT_CTX_FIRST_MEETING
            : CUSTOM_MGBA_AI_SELECT_CTX_REMATCH_VARIETY;
        seed = (((u32)Random() << 16) ^ (u32)Random())
             ^ ((u32)sRunState.format << 20)
             ^ ((u32)sSparringAttempts << 8)
             ^ sColosseumSelectSeq;
        if (seed == 0u)
            seed = 1u;
        if (outContext != NULL)
            *outContext = ctx;
        if (outSeed != NULL)
            *outSeed = seed;
        return;
    }

    EnsureSaveReady();
    save = &gSaveBlock3Ptr->custom.colosseum;
    (void)save;
    rec = CustomSave_GetColosseumCupRecordConst(&gSaveBlock3Ptr->custom, sRunState.colosseumId);
    isDoubles = (sRunState.format == CUSTOM_COLOSSEUM_FORMAT_DOUBLES);
    clears = (rec != NULL) ? (isDoubles ? rec->doublesClears : rec->singlesClears) : 0u;
    attempts = (rec != NULL) ? (isDoubles ? rec->doublesAttempts : rec->singlesAttempts) : 0u;
    lostFlag = isDoubles ? CUSTOM_COLOSSEUM_CUP_FLAG_DOUBLES_LAST_LOST : CUSTOM_COLOSSEUM_CUP_FLAG_SINGLES_LAST_LOST;

    if (clears > 0u)
        ctx = CUSTOM_MGBA_AI_SELECT_CTX_REMATCH_VARIETY;
    else if ((rec != NULL && (rec->flags & lostFlag) != 0u) || attempts > 0u)
        ctx = CUSTOM_MGBA_AI_SELECT_CTX_LOSS_RETRY;
    else
        ctx = CUSTOM_MGBA_AI_SELECT_CTX_FIRST_MEETING;

    seed = (((u32)Random() << 16) ^ (u32)Random())
         ^ ((u32)sRunState.colosseumId << 24)
         ^ ((u32)sRunState.format << 20)
         ^ ((u32)sRunState.rank << 16)
         ^ ((u32)sRunState.battleIndex << 12)
         ^ ((u32)(save->totalWins + save->totalLosses) << 8)
         ^ ((u32)attempts << 4)
         ^ sColosseumSelectSeq;
    if (seed == 0u)
        seed = 1u;

    if (outContext != NULL)
        *outContext = ctx;
    if (outSeed != NULL)
        *outSeed = seed;
}

u8 CustomColosseum_SelectOpponentIndices(u8 *outIndices, u8 maxOutCount)
{
    const struct CustomColosseumOpponentDef *opp;
    bool32 isDoubles;
    bool32 aceReserveLast;
    u8 pickCount;
    u8 hintCoreMask = 0u;
    u8 selCtx = CUSTOM_MGBA_AI_SELECT_CTX_DETERMINISTIC;
    u32 selSeed = 0u;

    // Guard invalid output buffer, zero capacity, or idle run.
    if (outIndices == NULL || maxOutCount == 0 || !sRunState.runActive)
        return 0;

    isDoubles = (sRunState.format == CUSTOM_COLOSSEUM_FORMAT_DOUBLES);
    pickCount = CustomColosseum_GetPickCount((enum CustomColosseumFormat)sRunState.format);
    if (pickCount > maxOutCount)
        pickCount = maxOutCount;
    if (pickCount > PARTY_SIZE)
        pickCount = PARTY_SIZE;

    opp = CustomColosseum_GetActiveOpponentVariantDef();
    if (isDoubles)
    {
        if (sRunState.activeSynthOppValid && sRunState.activeBattleCoreMask != 0u)
            hintCoreMask = (u8)(sRunState.activeBattleCoreMask & 0x3Fu);
        else
            hintCoreMask = (opp != NULL && opp->doublesCoreCount >= 2u) ? 0x03u : 0x01u;
    }

    // Delegate Singles/Doubles selection order fully to HPTB without ACE_POKEMON lock-in.
    aceReserveLast = FALSE;
    CustomColosseum_ResolveSelectionVariety(&selCtx, &selSeed);

    // Delegate to unified AI selector (HPTB host RPC on Poketopia mGBA, ROM fallback otherwise).
    return CustomAiTeamSelect_ChooseIndicesWithVariety(
        sRunState.currentOpponentRoster,
        PARTY_SIZE,
        sRunState.playerRoster,
        sRunState.playerRosterCount,
        isDoubles,
        pickCount,
        hintCoreMask,
        aceReserveLast,
        selCtx,
        selSeed,
        outIndices,
        maxOutCount,
        NULL);
}

u8 CustomColosseum_BuildOpponentBattleSlice(struct Pokemon *outSlice, u8 maxOutCount)
{
    u8 selected[PARTY_SIZE];
    u8 count;
    u8 i;

    // Guard invalid pointer, zero capacity, or idle run.
    if (outSlice == NULL || maxOutCount == 0 || !sRunState.runActive)
        return 0;

    // Opening Exhibition sends slots 0..2 deterministically so the fire/water/grass
    // showcase matches the intro preview card exactly.
    if (sRunState.specialBattleKind == CUSTOM_MGBA_COLOSSEUM_SPECIAL_OPENING)
    {
        count = CUSTOM_COLOSSEUM_SINGLES_PICK_COUNT;
        if (count > maxOutCount)
            count = maxOutCount;
        for (i = 0; i < count; i++)
            outSlice[i] = sRunState.currentOpponentRoster[i];
        sRunState.battleOppPassiveMask = 0u;
        return count;
    }

    count = CustomColosseum_SelectOpponentIndices(selected, maxOutCount);
    sRunState.battleOppPassiveMask = 0u;
    for (i = 0; i < count; i++)
    {
        outSlice[i] = sRunState.currentOpponentRoster[selected[i]];
        // Remap 6-mon roster passive eligibility onto the packed battle slice index [0..count-1].
        if ((sRunState.oppPassiveEligibleMask & (1u << selected[i])) != 0u)
            sRunState.battleOppPassiveMask |= (u8)(1u << i);
    }

    return count;
}

/*
 * Awards per-species passive unlock EXP to the player's selected battle slots
 * after a regular Colosseum win and publishes non-blocking HPTF unlock toasts.
 * Factory, Rental entries, and Neon-traded opponent mons are strictly excluded.
 */
static void AwardPassiveExpForColosseumWin(const struct CustomColosseumCupDef *cup, u8 multQ)
{
    u16 myEffX5;
    u16 oppEffX5;
    u8 expGain;
    u16 seenDex[PARTY_SIZE];
    u8 seenCount = 0u;
    u16 unlockedSpecies[PARTY_SIZE];
    u16 unlockedAbility[PARTY_SIZE];
    u8 unlockedCount = 0u;
    u8 i;

    sRunState.lastBattlePassiveExpGained = 0u;
    sRunState.lastBattlePassiveUnlockedCount = 0u;

    // Require Passive Ability ON, per-species unlock mode (not all-unlocked), and own-party entry.
    if (!CustomPassive_IsEnabled()
     || CustomPassive_IsAllUnlockedMode()
     || cup == NULL
     || cup->rentalOnly
     || sRunState.entrySource == CUSTOM_COLOSSEUM_ENTRY_RENTAL)
        return;

    myEffX5 = CustomPassive_CalcPartyEffCostX5(sRunState.playerRoster, sRunState.playerRosterCount);
    oppEffX5 = CustomPassive_CalcPartyEffCostX5(sRunState.currentOpponentRoster, PARTY_SIZE);
    expGain = CustomPassive_CalcExpGain(myEffX5, oppEffX5, multQ);
    sRunState.lastBattlePassiveExpGained = expGain;
    if (expGain == 0u)
        return;

    // Award EXP ONLY to the 3..4 slots selected for this battle, skipping Neon-traded foes.
    for (i = 0; i < sRunState.lastSelectedCount && i < PARTY_SIZE; i++)
    {
        u8 slot = sRunState.lastSelectedSlots[i];
        struct Pokemon monCopy;
        enum Species sp;
        u16 dex;
        bool32 alreadySeen = FALSE;
        bool32 justUnlocked = FALSE;
        u8 j;

        if (slot >= sRunState.playerRosterCount || slot >= PARTY_SIZE)
            continue;
        if (cup->specialRule == CUSTOM_COLOSSEUM_RULE_NEON_TRADE
         && (sRunState.neonOwnedMask & (1u << slot)) == 0u)
            continue;

        monCopy = sRunState.playerRoster[slot];
        sp = (enum Species)GetMonData(&monCopy, MON_DATA_SPECIES_OR_EGG);
        if (sp == SPECIES_NONE || sp == SPECIES_EGG || (u32)sp >= NUM_SPECIES)
            continue;

        dex = gSpeciesInfo[sp].natDexNum;
        if (dex == 0u || dex > CUSTOM_PASSIVE_DEX_COUNT)
            continue;

        // Avoid double-granting the same National Dex slot in a single battle.
        for (j = 0; j < seenCount; j++)
        {
            if (seenDex[j] == dex)
            {
                alreadySeen = TRUE;
                break;
            }
        }
        if (alreadySeen)
            continue;
        seenDex[seenCount++] = dex;

        if (CustomPassive_AddSpeciesExp(sp, expGain, NULL, NULL, &justUnlocked) && justUnlocked)
        {
            enum Ability passive = CustomPassive_GetSpeciesPassive(sp);
            if (passive != ABILITY_NONE && unlockedCount < PARTY_SIZE)
            {
                unlockedSpecies[unlockedCount] = (u16)sp;
                unlockedAbility[unlockedCount] = (u16)passive;
                unlockedCount++;
            }
        }
    }

    sRunState.lastBattlePassiveUnlockedCount = unlockedCount;

#if CUSTOM_MGBA_EXT
    if (unlockedCount > 0u)
    {
        struct CustomMgbaQuestToastPacket toast;
        memset(&toast, 0, sizeof(toast));
        toast.count = unlockedCount;
        for (i = 0; i < unlockedCount && i < CUSTOM_MGBA_QUEST_TOAST_MAX; i++)
        {
            toast.questIds[i] = CUSTOM_QUEST_ID_NONE;
            toast.categories[i] = CUSTOM_MGBA_TOAST_CAT_PASSIVE_UNLOCK;
            toast.rewardBp[i] = unlockedSpecies[i];
            toast.rewardMoneyHundred[i] = unlockedAbility[i];
        }
        CustomMgbaExt_PublishQuestToast(&toast);
    }
#endif
}

/*
 * Captures pre-battle HP, status1, and move PP for every active slot in
 * sRunState.playerRoster[] before Survival post-battle sync overwrites them,
 * allowing an accepted mid-run retry to roll back to exact pre-battle state.
 */
static void SnapshotSurvivalPreBattleState(void)
{
    u8 i;
    u8 m;

    if (sRunState.survivalPreBattleSnapValid)
        return;

    memset(sRunState.survivalPreBattleSnap, 0, sizeof(sRunState.survivalPreBattleSnap));
    for (i = 0; i < sRunState.playerRosterCount && i < PARTY_SIZE; i++)
    {
        struct Pokemon *mon = &sRunState.playerRoster[i];
        sRunState.survivalPreBattleSnap[i].hp = (u16)GetMonData(mon, MON_DATA_HP);
        sRunState.survivalPreBattleSnap[i].status = GetMonData(mon, MON_DATA_STATUS);
        for (m = 0; m < MAX_MON_MOVES; m++)
            sRunState.survivalPreBattleSnap[i].pp[m] = (u8)GetMonData(mon, MON_DATA_PP1 + m);
    }
    sRunState.survivalPreBattleSnapValid = TRUE;
}

/*
 * Restores pre-battle HP, status1, and move PP onto sRunState.playerRoster[].
 * When clearSnap is FALSE (used between BO3 games in the same series), preserves
 * the series-start snapshot so Game 2 and Game 3 start on identical Survival footing.
 */
static void RestoreSurvivalPreBattleStateEx(bool32 clearSnap)
{
    u8 i;
    u8 m;

    if (!sRunState.survivalPreBattleSnapValid)
        return;

    for (i = 0; i < sRunState.playerRosterCount && i < PARTY_SIZE; i++)
    {
        struct Pokemon *mon = &sRunState.playerRoster[i];
        u32 hp = sRunState.survivalPreBattleSnap[i].hp;
        u32 status = sRunState.survivalPreBattleSnap[i].status;

        SetMonData(mon, MON_DATA_HP, &hp);
        SetMonData(mon, MON_DATA_STATUS, &status);
        for (m = 0; m < MAX_MON_MOVES; m++)
        {
            u8 pp = sRunState.survivalPreBattleSnap[i].pp[m];
            SetMonData(mon, MON_DATA_PP1 + m, &pp);
        }
    }
    if (clearSnap)
        sRunState.survivalPreBattleSnapValid = FALSE;
}

static void RestoreSurvivalPreBattleState(void)
{
    RestoreSurvivalPreBattleStateEx(TRUE);
}

/*
 * Claws back ONLY the Fiend's Cauldron bonus earned above 1.0x base when a run
 * ends in defeat (or a post-loss retire) above 100% intensity, guaranteeing
 * 100% of base 1.0x BP and prize money is always preserved.
 */
static void ClawbackCauldronBonusIfAboveNeutral(struct CustomColosseumSaveData *save)
{
    if (save == NULL || sRunState.cauldronLevel <= CUSTOM_COLOSSEUM_CAULDRON_NEUTRAL)
        return;

    {
        u16 bpBonus = (sRunState.bpEarnedInRun > sRunState.baseBpEarnedInRun)
            ? (u16)(sRunState.bpEarnedInRun - sRunState.baseBpEarnedInRun)
            : 0u;
        u32 moneyBonus = (sRunState.moneyEarnedInRun > sRunState.baseMoneyEarnedInRun)
            ? (sRunState.moneyEarnedInRun - sRunState.baseMoneyEarnedInRun)
            : 0u;

        if (bpBonus > 0)
        {
            u16 bpDeduct = (bpBonus > save->battlePoints) ? save->battlePoints : bpBonus;
            save->battlePoints = (u16)(save->battlePoints - bpDeduct);
            if (save->lifetimeBp >= bpDeduct)
                save->lifetimeBp -= bpDeduct;
            else
                save->lifetimeBp = 0;
        }
        if (moneyBonus > 0)
        {
            u32 curMoney = GetMoney(&gSaveBlock1Ptr->money);
            u32 moneyDeduct = (moneyBonus > curMoney) ? curMoney : moneyBonus;
            if (moneyDeduct > 0)
                RemoveMoney(&gSaveBlock1Ptr->money, moneyDeduct);
        }
        sRunState.bpEarnedInRun = sRunState.baseBpEarnedInRun;
        sRunState.moneyEarnedInRun = sRunState.baseMoneyEarnedInRun;
    }
}

/*
 * Finalizes a Colosseum defeat or mid-battle forfeit: applies >100% Fiend's
 * Cauldron bonus clawback, records persistent loss/streak/attempt counters,
 * clears active run state, and notifies the Quest hook.
 */
static void FinalizeColosseumDefeat(u8 battleOutcome)
{
    struct CustomColosseumSaveData *save;
    struct CustomColosseumCupRecord *rec;
    bool32 isDoubles;

    EnsureSaveReady();
    save = &gSaveBlock3Ptr->custom.colosseum;
    rec = CustomSave_GetColosseumCupRecordMut(&gSaveBlock3Ptr->custom, sRunState.colosseumId);
    isDoubles = (sRunState.format == CUSTOM_COLOSSEUM_FORMAT_DOUBLES);

    ClawbackCauldronBonusIfAboveNeutral(save);

    if (save->totalLosses < 0xFFFFu)
        save->totalLosses++;
    save->currentStreak = 0;
    if (rec != NULL)
    {
        if (isDoubles)
        {
            if (rec->doublesAttempts < 0xFFu)
                rec->doublesAttempts++;
            rec->flags |= CUSTOM_COLOSSEUM_CUP_FLAG_DOUBLES_LAST_LOST;
        }
        else
        {
            if (rec->singlesAttempts < 0xFFu)
                rec->singlesAttempts++;
            rec->flags |= CUSTOM_COLOSSEUM_CUP_FLAG_SINGLES_LAST_LOST;
        }
    }

    sRunState.lastBattleBpAwarded = 0;
    sRunState.lastBattleMoneyAwarded = 0;
    sRunState.neonTradeAvailable = FALSE;
    sRunState.midRunRetryPending = FALSE;
    sRunState.activeBattleIsRetry = FALSE;
    sRunState.survivalPreBattleSnapValid = FALSE;
    sRunState.runActive = FALSE;
    sRunState.runFailed = TRUE;
    ClearActiveSynthState();
    CustomAiTeamSelect_ResetBattlePlan();
#if CUSTOM_QUEST
    CustomQuest_BattleFinish(battleOutcome);
#else
    (void)battleOutcome;
#endif
}

enum CustomColosseumResult CustomColosseum_RecordBattleOutcome(u8 battleOutcome)
{
    const struct CustomColosseumCupDef *cup;
    struct CustomColosseumSaveData *save;
    struct CustomColosseumCupRecord *rec;
    bool32 isMaster;
    bool32 isDoubles;
    u16 baseBp = 0;
    u16 awardedBp = 0;
    u32 baseMoney = 0;
    u32 awardedMoney = 0;
    u8 multQ;

    // Always deactivate live battle hooks, inverse flag, and opponent passive mask before updating run progression.
    sRunState.battleContextActive = FALSE;
    FlagClear(B_FLAG_INVERSE_BATTLE);
    CustomPassive_ClearBattleOppEligibleMask();

    // Guard calls when no challenge run is active or while awaiting a pending retry decision.
    if (!sRunState.runActive || sRunState.midRunRetryPending)
        return CUSTOM_COLOSSEUM_ERR_RUN_NOT_ACTIVE;

    // Opening Exhibition and Sparring are single-battle modes that never mutate
    // SaveBlock3 wins, losses, streaks, cup records, BP, or prize money here.
    if (sRunState.specialBattleKind != CUSTOM_MGBA_COLOSSEUM_SPECIAL_NONE)
    {
        u8 specialKind = sRunState.specialBattleKind;

        sRunState.lastBattleBpAwarded = 0;
        sRunState.lastBattleMoneyAwarded = 0;
        sRunState.runActive = FALSE;
        sRunState.runCleared = (battleOutcome == B_OUTCOME_WON) ? TRUE : FALSE;
        sRunState.runFailed = (battleOutcome != B_OUTCOME_WON) ? TRUE : FALSE;
        if (specialKind == CUSTOM_MGBA_COLOSSEUM_SPECIAL_SPARRING && sSparringAttempts < 0xFFu)
            sSparringAttempts++;
        CustomAiTeamSelect_ResetBattlePlan();
#if CUSTOM_QUEST
        if (specialKind == CUSTOM_MGBA_COLOSSEUM_SPECIAL_SPARRING)
        {
            CustomQuest_IncrementCounter(CUSTOM_QUEST_CTR_SPARRING_COUNT, 1);
            if (CustomQuest_BattleFinish(battleOutcome) == 0)
                CustomQuest_EvaluateAndNotify();
        }
        else
        {
            CustomQuest_BattleFinish(battleOutcome);
        }
#else
        (void)specialKind;
#endif
        return CUSTOM_COLOSSEUM_OK;
    }

    EnsureSaveReady();
    cup = &sCupDefs[sRunState.colosseumId];
    save = &gSaveBlock3Ptr->custom.colosseum;
    rec = CustomSave_GetColosseumCupRecordMut(&gSaveBlock3Ptr->custom, sRunState.colosseumId);
    if (rec == NULL)
        return CUSTOM_COLOSSEUM_ERR_INVALID_ARG;
    isMaster = (sRunState.rank == CUSTOM_COLOSSEUM_RANK_MASTER);
    isDoubles = (sRunState.format == CUSTOM_COLOSSEUM_FORMAT_DOUBLES);
    multQ = CustomColosseum_GetCauldronMultiplierQuarter(sRunState.cauldronLevel);

    if (battleOutcome == B_OUTCOME_DREW)
    {
        // 15-minute draw triggers a clean same-battle rematch without consuming the
        // mid-run retry chance, advancing BO3 wins/losses, spilling Fiend's Cauldron,
        // halving rewards, or mutating stats.
        sRunState.lastBattleBpAwarded = 0;
        sRunState.lastBattleMoneyAwarded = 0;
        sRunState.activeBattleIsDrawRematch = TRUE;
        sRunState.neonTradeAvailable = FALSE;
        RestoreSurvivalPreBattleStateEx(!CustomColosseum_IsCurrentRoundBo3());
        CustomAiTeamSelect_ResetBattlePlan();
        return CUSTOM_COLOSSEUM_OK;
    }

    {
        bool32 isBo3Round = CustomColosseum_IsCurrentRoundBo3();
        bool32 isLeaderRound = CustomColosseum_IsLeaderBattleIndex(
            sRunState.battleIndex,
            (enum CustomColosseumMatchFormat)sRunState.matchFormat);
        struct CustomColosseumModeCupRecord *modeRec = CustomSave_GetColosseumModeCupRecordMut(
            &gSaveBlock3Ptr->custom, sRunState.colosseumId);

        // Commit publicly observed player picks/leads from this completed game for BO3 Game 2/3 AI.
        if (isBo3Round)
        {
            sRunState.bo3PrevPlayerPickedMask |= sRunState.bo3CurGamePickedMask;
            sRunState.bo3PrevPlayerLeadMask = sRunState.bo3CurGameLeadMask;
        }
        sRunState.bo3CurGamePickedMask = 0u;
        sRunState.bo3CurGameLeadMask = 0u;

        if (battleOutcome == B_OUTCOME_WON)
        {
            sRunState.activeBattleIsDrawRematch = FALSE;

            if (isBo3Round)
            {
                if (sRunState.bo3PlayerWins < CUSTOM_COLOSSEUM_BO3_WINS_REQUIRED)
                    sRunState.bo3PlayerWins++;

                // Series not yet decided (1-0 or 1-1): advance to next game against same 6-mon opponent.
                if (sRunState.bo3PlayerWins < CUSTOM_COLOSSEUM_BO3_WINS_REQUIRED)
                {
                    if (sRunState.bo3GameIndex + 1u < CUSTOM_COLOSSEUM_BO3_MAX_GAMES)
                        sRunState.bo3GameIndex++;
                    sRunState.bo3MidSeries = TRUE;
                    sRunState.lastBattleBpAwarded = 0;
                    sRunState.lastBattleMoneyAwarded = 0;
                    sRunState.neonTradeAvailable = FALSE;
                    RestoreSurvivalPreBattleStateEx(FALSE);
                    CustomAiTeamSelect_ResetBattlePlan();
                    return CUSTOM_COLOSSEUM_OK;
                }

                // Series won (2-0 or 2-1): record BO3 victory and clear mid-series state.
                if (modeRec != NULL && modeRec->bo3SeriesWon < 0xFFu)
                    modeRec->bo3SeriesWon++;
                sRunState.bo3PlayerWins = 0u;
                sRunState.bo3OppWins = 0u;
                sRunState.bo3GameIndex = 0u;
                sRunState.bo3MidSeries = FALSE;
                sRunState.bo3PrevPlayerPickedMask = 0u;
                sRunState.bo3PrevPlayerLeadMask = 0u;
            }

            // Increment persistent win counters and active streak safely without u16 wrap.
            if (save->totalWins < 0xFFFFu)
                save->totalWins++;
            if (save->currentStreak < 0xFFFFu)
                save->currentStreak++;
#if CUSTOM_QUEST
            if (sRunState.cauldronLevel > CUSTOM_COLOSSEUM_CAULDRON_NEUTRAL)
                CustomQuest_IncrementCounter(CUSTOM_QUEST_CTR_CAULDRON_WINS, 1);
#endif

            sRunState.battlesWonInRun++;
            sRunState.survivalPreBattleSnapValid = FALSE;
            AwardPassiveExpForColosseumWin(cup, multQ);
            baseBp = isMaster ? cup->bpPerWinMaster : cup->bpPerWinStandard;
            baseMoney = isMaster ? cup->moneyPerWinMaster : cup->moneyPerWinStandard;
            // Award +25% round bonus for winning a Best-of-3 series.
            if (isBo3Round)
            {
                baseBp = (u16)(baseBp + (baseBp / 4u));
                baseMoney += baseMoney / 4u;
            }
            // Winning an accepted mid-run retry halves ONLY this battle's win reward;
            // Final's clear bonus and Fiend's Cauldron level remain intact.
            if (sRunState.activeBattleIsRetry)
            {
                baseBp = (u16)(baseBp / 2u);
                baseMoney /= 2u;
                sRunState.activeBattleIsRetry = FALSE;
            }

            // Track best consecutive wins per format inside this cup's record (overall & OTS).
            if (isDoubles)
            {
                if (sRunState.battlesWonInRun > rec->doublesBestWins)
                    rec->doublesBestWins = sRunState.battlesWonInRun;
                if (modeRec != NULL && sRunState.sheetMode == CUSTOM_COLOSSEUM_SHEET_OPEN
                 && sRunState.battlesWonInRun > modeRec->otsDoublesBestWins)
                    modeRec->otsDoublesBestWins = sRunState.battlesWonInRun;
            }
            else
            {
                if (sRunState.battlesWonInRun > rec->singlesBestWins)
                    rec->singlesBestWins = sRunState.battlesWonInRun;
                if (modeRec != NULL && sRunState.sheetMode == CUSTOM_COLOSSEUM_SHEET_OPEN
                 && sRunState.battlesWonInRun > modeRec->otsSinglesBestWins)
                    modeRec->otsSinglesBestWins = sRunState.battlesWonInRun;
            }

            // Final round victory clears the Colosseum Cup and awards the Clear Bonus BP and prize money.
            if (isLeaderRound)
            {
                u8 achievedRank = isMaster ? 2u : 1u;

                baseBp = (u16)(baseBp + (isMaster ? cup->bpClearMaster : cup->bpClearStandard));
                baseMoney += isMaster ? cup->moneyClearMaster : cup->moneyClearStandard;
                awardedBp = (u16)(((u32)baseBp * multQ) / 4u);
                awardedMoney = (baseMoney * multQ) / 4u;

                if (modeRec != NULL)
                {
                    CustomSave_PromoteColosseumModeClearRank(
                        modeRec,
                        isDoubles,
                        sRunState.sheetMode,
                        sRunState.matchFormat,
                        achievedRank);
                    if (sRunState.sheetMode == CUSTOM_COLOSSEUM_SHEET_OPEN)
                    {
                        u8 enc = (u8)((sRunState.cauldronLevel <= CUSTOM_COLOSSEUM_CAULDRON_MAX)
                            ? (sRunState.cauldronLevel + 1u)
                            : (CUSTOM_COLOSSEUM_CAULDRON_MAX + 1u));
                        if (isDoubles)
                        {
                            u8 prevEnc = (u8)((modeRec->otsMaxIntensityPacked >> 4) & 0x0Fu);
                            if (enc > prevEnc)
                                modeRec->otsMaxIntensityPacked = (u8)((modeRec->otsMaxIntensityPacked & 0x0Fu) | ((enc & 0x0Fu) << 4));
                            if (modeRec->otsDoublesClears < 0xFFFFu)
                                modeRec->otsDoublesClears++;
                        }
                        else
                        {
                            u8 prevEnc = (u8)(modeRec->otsMaxIntensityPacked & 0x0Fu);
                            if (enc > prevEnc)
                                modeRec->otsMaxIntensityPacked = (u8)((modeRec->otsMaxIntensityPacked & 0xF0u) | (enc & 0x0Fu));
                            if (modeRec->otsSinglesClears < 0xFFFFu)
                                modeRec->otsSinglesClears++;
                        }
                    }
                }

                if (isDoubles)
                {
                    u8 enc = (u8)((sRunState.cauldronLevel <= CUSTOM_COLOSSEUM_CAULDRON_MAX)
                        ? (sRunState.cauldronLevel + 1u)
                        : (CUSTOM_COLOSSEUM_CAULDRON_MAX + 1u));
                    u8 prevEnc = (u8)((rec->maxClearedIntensityPacked >> 4) & 0x0Fu);

                    if (enc > prevEnc)
                        rec->maxClearedIntensityPacked = (u8)((rec->maxClearedIntensityPacked & 0x0Fu) | ((enc & 0x0Fu) << 4));
                    if (achievedRank > rec->doublesClearRank)
                        rec->doublesClearRank = achievedRank;
                    if (rec->doublesClears < 0xFFFFu)
                        rec->doublesClears++;
                    if (rec->doublesAttempts < 0xFFu)
                        rec->doublesAttempts++;
                    rec->flags &= (u8)(~CUSTOM_COLOSSEUM_CUP_FLAG_DOUBLES_LAST_LOST);
                }
                else
                {
                    u8 enc = (u8)((sRunState.cauldronLevel <= CUSTOM_COLOSSEUM_CAULDRON_MAX)
                        ? (sRunState.cauldronLevel + 1u)
                        : (CUSTOM_COLOSSEUM_CAULDRON_MAX + 1u));
                    u8 prevEnc = (u8)(rec->maxClearedIntensityPacked & 0x0Fu);

                    if (enc > prevEnc)
                        rec->maxClearedIntensityPacked = (u8)((rec->maxClearedIntensityPacked & 0xF0u) | (enc & 0x0Fu));
                    if (achievedRank > rec->singlesClearRank)
                        rec->singlesClearRank = achievedRank;
                    if (rec->singlesClears < 0xFFFFu)
                        rec->singlesClears++;
                    if (rec->singlesAttempts < 0xFFu)
                        rec->singlesAttempts++;
                    rec->flags &= (u8)(~CUSTOM_COLOSSEUM_CUP_FLAG_SINGLES_LAST_LOST);
                }

                CustomColosseum_AddBp(awardedBp);
                CustomEconomy_AddMoney(awardedMoney);
                sRunState.lastBattleBpAwarded = awardedBp;
                sRunState.baseBpEarnedInRun = (u16)(sRunState.baseBpEarnedInRun + baseBp);
                sRunState.bpEarnedInRun = (u16)(sRunState.bpEarnedInRun + awardedBp);
                sRunState.lastBattleMoneyAwarded = awardedMoney;
                sRunState.baseMoneyEarnedInRun += baseMoney;
                sRunState.moneyEarnedInRun += awardedMoney;
                sRunState.neonTradeAvailable = FALSE;
                sRunState.runActive = FALSE;
                sRunState.runCleared = TRUE;
                ClearActiveSynthState();
                CustomAiTeamSelect_ResetBattlePlan();
#if CUSTOM_QUEST
                if (sRunState.cauldronLevel >= 9u)
                    CustomQuest_IncrementCounter(CUSTOM_QUEST_CTR_CAULDRON_LV3_CLEARS, 1);
                if (sRunState.cauldronLevel >= 10u)
                    CustomQuest_IncrementCounter(CUSTOM_QUEST_CTR_CAULDRON_LV4_CLEARS, 1);
                if (cup->specialRule == CUSTOM_COLOSSEUM_RULE_SURVIVAL
                 && sRunState.survivalHealsLeft == CUSTOM_COLOSSEUM_SURVIVAL_MAX_HEALS)
                    CustomQuest_IncrementCounter(CUSTOM_QUEST_CTR_SURVIVAL_NO_SUPPLY_CLEARS, 1);
                if (rec->singlesClearRank >= 1u && rec->doublesClearRank >= 1u)
                    CustomQuest_SetChallengeFlag(CUSTOM_QUEST_CHAL_BOTH_FORMATS_CUP);
                if (sRunState.colosseumId == CUSTOM_COLOSSEUM_GATE
                 && CustomQuest_CheckKantoStarterParty(sRunState.playerRoster, sRunState.playerRosterCount))
                    CustomQuest_SetChallengeFlag(CUSTOM_QUEST_CHAL_KANTO6_GATE_CLEAR);
                {
                    u32 monoMask = CustomQuest_CheckMonoTypeParty(sRunState.playerRoster, sRunState.playerRosterCount);
                    if (monoMask != 0)
                        CustomQuest_RecordMonoTypeClear(monoMask);
                }
                if (CustomQuest_BattleFinish(B_OUTCOME_WON) == 0)
                    CustomQuest_EvaluateAndNotify();
#endif
                return CUSTOM_COLOSSEUM_OK;
            }

            // Advance to the next round within the cup.
            awardedBp = (u16)(((u32)baseBp * multQ) / 4u);
            awardedMoney = (baseMoney * multQ) / 4u;
            CustomColosseum_AddBp(awardedBp);
            CustomEconomy_AddMoney(awardedMoney);
            sRunState.lastBattleBpAwarded = awardedBp;
            sRunState.baseBpEarnedInRun = (u16)(sRunState.baseBpEarnedInRun + baseBp);
            sRunState.bpEarnedInRun = (u16)(sRunState.bpEarnedInRun + awardedBp);
            sRunState.lastBattleMoneyAwarded = awardedMoney;
            sRunState.baseMoneyEarnedInRun += baseMoney;
            sRunState.moneyEarnedInRun += awardedMoney;

            // Neon Colosseum: snapshot just-defeated opponent's 6-mon roster for 1-for-1 trade.
            if (cup->specialRule == CUSTOM_COLOSSEUM_RULE_NEON_TRADE)
            {
                memcpy(sRunState.lastDefeatedOpponentRoster,
                       sRunState.currentOpponentRoster,
                       sizeof(sRunState.lastDefeatedOpponentRoster));
                sRunState.neonTradeAvailable = TRUE;
                sRunState.neonTradeDoneThisRound = FALSE;
                sRunState.lastTradeClearedDupItem = FALSE;
            }

            if (isDoubles)
            {
                if (rec->doublesAttempts < 0xFFu)
                    rec->doublesAttempts++;
            }
            else
            {
                if (rec->singlesAttempts < 0xFFu)
                    rec->singlesAttempts++;
            }

            sRunState.battleIndex++;
            ClearActiveSynthState();
#if CUSTOM_QUEST
            if (CustomQuest_BattleFinish(B_OUTCOME_WON) == 0)
                CustomQuest_EvaluateAndNotify();
#endif
            return CUSTOM_COLOSSEUM_OK;
        }

        // Loss / forfeit path: in BO3, a first game loss (including conceding Game 1) advances
        // to the next game of the same series instead of ending the run or consuming retry.
        sRunState.activeBattleIsDrawRematch = FALSE;
        if (isBo3Round)
        {
            if (sRunState.bo3OppWins < CUSTOM_COLOSSEUM_BO3_WINS_REQUIRED)
                sRunState.bo3OppWins++;

            if (sRunState.bo3OppWins < CUSTOM_COLOSSEUM_BO3_WINS_REQUIRED)
            {
                if (sRunState.bo3GameIndex + 1u < CUSTOM_COLOSSEUM_BO3_MAX_GAMES)
                    sRunState.bo3GameIndex++;
                sRunState.bo3MidSeries = TRUE;
                sRunState.lastBattleBpAwarded = 0;
                sRunState.lastBattleMoneyAwarded = 0;
                sRunState.neonTradeAvailable = FALSE;
                RestoreSurvivalPreBattleStateEx(FALSE);
                CustomAiTeamSelect_ResetBattlePlan();
                return CUSTOM_COLOSSEUM_OK;
            }
        }
    }

    // First non-forfeit series defeat while a mid-run retry chance remains pauses the run
    // without spilling Fiend's Cauldron, clawing back bonuses, or wiping the opponent.
    if (battleOutcome != B_OUTCOME_FORFEITED && sRunState.midRunRetriesLeft > 0u)
    {
        sRunState.midRunRetryPending = TRUE;
        sRunState.pendingDefeatOutcome = battleOutcome;
        sRunState.lastBattleBpAwarded = 0;
        sRunState.lastBattleMoneyAwarded = 0;
        sRunState.neonTradeAvailable = FALSE;
        return CUSTOM_COLOSSEUM_OK;
    }

    // Forfeit or second defeat (no retries left) finalizes defeat immediately.
    FinalizeColosseumDefeat(battleOutcome);
    return CUSTOM_COLOSSEUM_OK;
}

enum CustomColosseumResult CustomColosseum_RetireRun(void)
{
    struct CustomColosseumSaveData *save;
    bool32 hadUnresolvedLoss;

    sRunState.battleContextActive = FALSE;
    FlagClear(B_FLAG_INVERSE_BATTLE);
    CustomPassive_ClearBattleOppEligibleMask();

    if (!sRunState.runActive)
        return CUSTOM_COLOSSEUM_ERR_RUN_NOT_ACTIVE;

    EnsureSaveReady();
    save = &gSaveBlock3Ptr->custom.colosseum;
    hadUnresolvedLoss = (sRunState.midRunRetryPending || sRunState.activeBattleIsRetry) ? TRUE : FALSE;

    // Voluntary intermission retire resets streak and ends run while keeping 100%
    // of Cauldron-boosted BP and prize money already earned, EXCEPT when retiring
    // after a defeat or during an unresolved mid-run retry (prevents bonus-keep exploit).
    if (sRunState.specialBattleKind == CUSTOM_MGBA_COLOSSEUM_SPECIAL_NONE)
    {
        struct CustomColosseumCupRecord *rec = CustomSave_GetColosseumCupRecordMut(&gSaveBlock3Ptr->custom, sRunState.colosseumId);
        bool32 isDoubles = (sRunState.format == CUSTOM_COLOSSEUM_FORMAT_DOUBLES);

        if (hadUnresolvedLoss)
            ClawbackCauldronBonusIfAboveNeutral(save);

        if (save->totalLosses < 0xFFFFu)
            save->totalLosses++;
        save->currentStreak = 0;
        if (rec != NULL && isDoubles)
        {
            if (rec->doublesAttempts < 0xFFu)
                rec->doublesAttempts++;
            rec->flags |= CUSTOM_COLOSSEUM_CUP_FLAG_DOUBLES_LAST_LOST;
        }
        else if (rec != NULL)
        {
            if (rec->singlesAttempts < 0xFFu)
                rec->singlesAttempts++;
            rec->flags |= CUSTOM_COLOSSEUM_CUP_FLAG_SINGLES_LAST_LOST;
        }
    }

    sRunState.lastBattleBpAwarded = 0;
    sRunState.lastBattleMoneyAwarded = 0;
    sRunState.neonTradeAvailable = FALSE;
    sRunState.midRunRetryPending = FALSE;
    sRunState.activeBattleIsRetry = FALSE;
    sRunState.survivalPreBattleSnapValid = FALSE;
    sRunState.runActive = FALSE;
    sRunState.runFailed = TRUE;
    ClearActiveSynthState();
    CustomAiTeamSelect_ResetBattlePlan();
    return CUSTOM_COLOSSEUM_OK;
}

void CustomColosseum_AbortRun(void)
{
    // Clear live battle context, inverse flag, opponent passive mask, and active run flags cleanly.
    FlagClear(B_FLAG_INVERSE_BATTLE);
    CustomPassive_ClearBattleOppEligibleMask();
    memset(&sRunState, 0, sizeof(sRunState));
    ClearActiveSynthState();
    CustomAiTeamSelect_ResetBattlePlan();
}

const struct CustomColosseumRunState *CustomColosseum_GetRunState(void)
{
    return &sRunState;
}

void CustomColosseum_BeginBattleContext(void)
{
    // Only engage battle-engine hooks while a Colosseum run is actively in progress.
    if (!sRunState.runActive)
        return;

    sRunState.battleContextActive = TRUE;
    // Stage remapped gEnemyParty[] passive eligibility mask (survives battle_main's ResetBattleState).
    CustomPassive_SetBattleOppEligibleMask(sRunState.battleOppPassiveMask, TRUE);
    if (sRunState.specialBattleKind == CUSTOM_MGBA_COLOSSEUM_SPECIAL_NONE
     && sRunState.colosseumId == CUSTOM_COLOSSEUM_REVERSE)
        FlagSet(B_FLAG_INVERSE_BATTLE);
    else
        FlagClear(B_FLAG_INVERSE_BATTLE);
}

void CustomColosseum_EndBattleContext(void)
{
    sRunState.battleContextActive = FALSE;
    FlagClear(B_FLAG_INVERSE_BATTLE);
    CustomPassive_ClearBattleOppEligibleMask();
}

bool32 CustomColosseum_IsBattleActive(void)
{
    return sRunState.runActive && sRunState.battleContextActive;
}

const struct Trainer *CustomColosseum_GetActiveTrainerStruct(void)
{
    // Return NULL outside Colosseum battles so GetTrainerStructFromId() stays vanilla.
    if (!CustomColosseum_IsBattleActive())
        return NULL;

    return &sRunState.activeTrainer;
}

const char *CustomColosseum_GetActiveTrainerNameUtf8(void)
{
    const struct CustomColosseumOpponentDef *opp;

    // Return NULL outside active Colosseum battles so vanilla Hoenn trainers use GBA names.
    if (!CustomColosseum_IsBattleActive())
        return NULL;

    // Prefer synthesized 3-layer opponent identity when active.
    if (sRunState.activeSynthOppValid)
        return sRunState.activeSynthOppDef.nameUtf8;

    opp = GetCurrentRoundOpponentDef();
    if (opp == NULL)
        return NULL;

    return opp->nameUtf8;
}

u64 CustomColosseum_GetActiveAiFlags(void)
{
    // Return 0 outside Colosseum battles so GetAiFlags() stays vanilla.
    if (!CustomColosseum_IsBattleActive())
        return 0;

    return sRunState.activeAiFlags;
}

u8 CustomColosseum_GetActiveAiPolicy(void)
{
    // Outside Colosseum battles, let host treat AUTO_MAX as full fair-play search.
    if (!CustomColosseum_IsBattleActive())
        return CUSTOM_COLOSSEUM_AI_POLICY_AUTO_MAX;

    return sRunState.activeAiPolicy;
}

u8 CustomColosseum_GetActiveAiStyle(void)
{
    // Outside Colosseum battles, report neutral balanced style.
    if (!CustomColosseum_IsBattleActive())
        return CUSTOM_COLOSSEUM_AI_BALANCED;

    return sRunState.activeAiStyle;
}

bool32 CustomColosseum_IsGimmickAllowed(enum Gimmick gimmick)
{
    // Outside Colosseum battles, defer completely to vanilla gimmick checks.
    if (!CustomColosseum_IsBattleActive())
        return TRUE;

    // Reject GIMMICK_NONE or out-of-range values cleanly.
    if (gimmick == GIMMICK_NONE || gimmick >= GIMMICKS_COUNT)
        return FALSE;

    return (sRunState.activeGimmickMask & (u8)(1u << gimmick)) != 0;
}

/* =========================================================================
 * Phase C special rules: Cauldron multipliers, Survival carry-over/supply,
 * and Neon Colosseum 1-for-1 post-win trade
 * ========================================================================= */

enum CustomColosseumSpecialRule CustomColosseum_GetSpecialRule(enum CustomColosseumId colosseumId)
{
    if (colosseumId >= CUSTOM_COLOSSEUM_COUNT)
        return CUSTOM_COLOSSEUM_RULE_NORMAL;

    return (enum CustomColosseumSpecialRule)sCupDefs[colosseumId].specialRule;
}

u8 CustomColosseum_GetCauldronMultiplierQuarter(u8 cauldronLevel)
{
    // Direct 25%-step quarter multiplier: step 0..14 maps to 0/4..14/4 (0%..350%).
    if (cauldronLevel > CUSTOM_COLOSSEUM_CAULDRON_MAX)
        cauldronLevel = CUSTOM_COLOSSEUM_CAULDRON_MAX;

    return cauldronLevel;
}

u8 CustomColosseum_GetDefaultIntensityStep(enum CustomColosseumId colosseumId)
{
    if (colosseumId >= CUSTOM_COLOSSEUM_COUNT)
        return CUSTOM_COLOSSEUM_CAULDRON_NEUTRAL;

    return sCupDefs[colosseumId].defaultIntensityStep;
}

u8 CustomColosseum_GetCupIntensityRankTier(enum CustomColosseumId colosseumId, u8 intensityStep)
{
    u8 base;
    u8 tier;

    if (intensityStep > CUSTOM_COLOSSEUM_CAULDRON_MAX)
        intensityStep = CUSTOM_COLOSSEUM_CAULDRON_MAX;

    // 0% intensity always maps to F-rank (Q 1..2, zero-reward breakthrough band).
    if (intensityStep == 0u)
        return 0u;

    base = (colosseumId < CUSTOM_COLOSSEUM_COUNT)
        ? sCupDefs[colosseumId].baseRankTier
        : CUSTOM_COLOSSEUM_CAULDRON_NEUTRAL;
    if (base > CUSTOM_COLOSSEUM_CAULDRON_MAX)
        base = CUSTOM_COLOSSEUM_CAULDRON_MAX;

    if (intensityStep == CUSTOM_COLOSSEUM_CAULDRON_NEUTRAL)
        return base;

    // Below 100% (steps 1..3 = 25%..75%): scale smoothly down while staying strictly below 100% baseline.
    if (intensityStep < CUSTOM_COLOSSEUM_CAULDRON_NEUTRAL)
    {
        tier = (u8)((base * intensityStep + 1u) / CUSTOM_COLOSSEUM_CAULDRON_NEUTRAL);
        if (base >= 2u && tier == 0u)
            tier = 1u;
        if (base > 0u && tier >= base)
            tier = (u8)(base - 1u);
        return tier;
    }

    // Above 100% (steps 5..14 = 125%..350%): escalate linearly from cup baseline up to EX (14) at 350%,
    // rounding with +6 so all cups (including Gate base 2) reach S-tier (11) at curated 275% (step 11).
    tier = (u8)(base + (((CUSTOM_COLOSSEUM_CAULDRON_MAX - base) * (intensityStep - CUSTOM_COLOSSEUM_CAULDRON_NEUTRAL) + 6u) / 10u));
    if (tier == base && base < CUSTOM_COLOSSEUM_CAULDRON_MAX)
        tier = (u8)(base + 1u);
    if (tier > CUSTOM_COLOSSEUM_CAULDRON_MAX)
        tier = CUSTOM_COLOSSEUM_CAULDRON_MAX;
    return tier;
}

u16 CustomColosseum_GetIntensityPercent(u8 intensityStep)
{
    if (intensityStep > CUSTOM_COLOSSEUM_CAULDRON_MAX)
        intensityStep = CUSTOM_COLOSSEUM_CAULDRON_MAX;

    return (u16)intensityStep * 25u;
}

void CustomColosseum_GetIntensityRankWindow(u8 intensityStep, u8 *outMinQ, u8 *outMaxQ)
{
    static const u8 sMinQ[CUSTOM_COLOSSEUM_CAULDRON_MAX + 1u] = {
         1u,  1u,  3u,  5u,  7u,  9u, 11u, 13u, 15u, 17u, 19u, 23u, 27u, 30u, 33u
    };
    static const u8 sMaxQ[CUSTOM_COLOSSEUM_CAULDRON_MAX + 1u] = {
         2u,  4u,  6u,  8u, 10u, 12u, 14u, 16u, 18u, 20u, 22u, 26u, 32u, 36u, 40u
    };

    if (intensityStep > CUSTOM_COLOSSEUM_CAULDRON_MAX)
        intensityStep = CUSTOM_COLOSSEUM_CAULDRON_MAX;

    if (outMinQ != NULL)
        *outMinQ = sMinQ[intensityStep];
    if (outMaxQ != NULL)
        *outMaxQ = sMaxQ[intensityStep];
}

const char *CustomColosseum_GetIntensityRankRangeUtf8(u8 intensityStep)
{
    static const char *const sLabels[CUSTOM_COLOSSEUM_CAULDRON_MAX + 1u] = {
        "F",
        "F〜E-",
        "E-〜E+",
        "E+〜D-",
        "D-〜D+",
        "D+〜C-",
        "C-〜C+",
        "C+〜B-",
        "B-〜B+",
        "B+〜A-",
        "A-〜A+",
        "S-〜S+",
        "SS-〜SS+",
        "SS+〜EX",
        "EX",
    };

    if (intensityStep > CUSTOM_COLOSSEUM_CAULDRON_MAX)
        intensityStep = CUSTOM_COLOSSEUM_CAULDRON_MAX;

    return sLabels[intensityStep];
}

bool32 CustomColosseum_HasClearedIntensity(
    enum CustomColosseumId colosseumId,
    enum CustomColosseumFormat format,
    u8 *outMaxClearedStep)
{
    const struct CustomColosseumCupRecord *rec;
    u8 enc;

    if (outMaxClearedStep != NULL)
        *outMaxClearedStep = 0u;
    if (colosseumId >= CUSTOM_COLOSSEUM_COUNT || format >= CUSTOM_COLOSSEUM_FORMAT_COUNT)
        return FALSE;

    EnsureSaveReady();
    rec = CustomSave_GetColosseumCupRecordConst(&gSaveBlock3Ptr->custom, colosseumId);
    if (rec == NULL)
        return FALSE;

    enc = (format == CUSTOM_COLOSSEUM_FORMAT_DOUBLES)
        ? (u8)((rec->maxClearedIntensityPacked >> 4) & 0x0Fu)
        : (u8)(rec->maxClearedIntensityPacked & 0x0Fu);
    if (enc == 0u)
    {
        // Backward compatibility for legacy v8 saves that cleared Standard/Master before step tracking.
        u8 legacyRank = (format == CUSTOM_COLOSSEUM_FORMAT_DOUBLES)
            ? rec->doublesClearRank
            : rec->singlesClearRank;
        if (legacyRank == 0u)
            return FALSE;
        if (outMaxClearedStep != NULL)
            *outMaxClearedStep = (legacyRank >= 2u)
                ? CUSTOM_COLOSSEUM_CAULDRON_MAX
                : sCupDefs[colosseumId].defaultIntensityStep;
        return TRUE;
    }

    if (outMaxClearedStep != NULL)
        *outMaxClearedStep = (u8)((enc - 1u <= CUSTOM_COLOSSEUM_CAULDRON_MAX)
            ? (enc - 1u)
            : CUSTOM_COLOSSEUM_CAULDRON_MAX);
    return TRUE;
}

u8 CustomColosseum_GetMaxUnlockedIntensityStep(
    enum CustomColosseumId colosseumId,
    enum CustomColosseumFormat format)
{
    u8 defaultStep;
    u8 clearedStep = 0u;
    u8 unlocked;

    if (colosseumId >= CUSTOM_COLOSSEUM_COUNT || format >= CUSTOM_COLOSSEUM_FORMAT_COUNT)
        return 0u;

    if (CustomColosseum_IsSandboxUnlocked())
        return CUSTOM_COLOSSEUM_CAULDRON_MAX;

    defaultStep = sCupDefs[colosseumId].defaultIntensityStep;
    if (!CustomColosseum_HasClearedIntensity(colosseumId, format, &clearedStep))
        return defaultStep;

    unlocked = (u8)((clearedStep < CUSTOM_COLOSSEUM_CAULDRON_MAX)
        ? (clearedStep + 1u)
        : CUSTOM_COLOSSEUM_CAULDRON_MAX);
    return (unlocked > defaultStep) ? unlocked : defaultStep;
}

bool32 CustomColosseum_IsIntensityStepUnlocked(
    enum CustomColosseumId colosseumId,
    enum CustomColosseumFormat format,
    u8 intensityStep)
{
    if (intensityStep > CUSTOM_COLOSSEUM_CAULDRON_MAX)
        return FALSE;

    return (intensityStep <= CustomColosseum_GetMaxUnlockedIntensityStep(colosseumId, format)) ? TRUE : FALSE;
}

u8 CustomColosseum_ComputeSpilledIntensityStep(u8 attemptedStep)
{
    if (attemptedStep > CUSTOM_COLOSSEUM_CAULDRON_MAX)
        attemptedStep = CUSTOM_COLOSSEUM_CAULDRON_MAX;

    return (attemptedStep >= CUSTOM_COLOSSEUM_CAULDRON_SPILL_STEPS)
        ? (u8)(attemptedStep - CUSTOM_COLOSSEUM_CAULDRON_SPILL_STEPS)
        : 0u;
}

void CustomColosseum_RecordSelectedSlots(const u8 *rosterSlots, u8 count)
{
    u8 i;
    u8 leadCount;

    sRunState.lastSelectedCount = 0;
    memset(sRunState.lastSelectedSlots, 0, sizeof(sRunState.lastSelectedSlots));
    sRunState.bo3CurGamePickedMask = 0u;
    sRunState.bo3CurGameLeadMask = 0u;

    if (rosterSlots == NULL || count == 0)
        return;

    if (count > PARTY_SIZE)
        count = PARTY_SIZE;

    leadCount = (sRunState.format == CUSTOM_COLOSSEUM_FORMAT_DOUBLES) ? 2u : 1u;
    for (i = 0; i < count; i++)
    {
        sRunState.lastSelectedSlots[i] = rosterSlots[i];
        if (rosterSlots[i] < PARTY_SIZE)
        {
            u8 bit = (u8)(1u << rosterSlots[i]);
            sRunState.bo3CurGamePickedMask |= bit;
            if (i < leadCount)
                sRunState.bo3CurGameLeadMask |= bit;
        }
    }
    sRunState.lastSelectedCount = count;
}

u8 CustomColosseum_GetSurvivalAliveMask(void)
{
    u8 mask = 0;
    u8 i;

    for (i = 0; i < sRunState.playerRosterCount && i < PARTY_SIZE; i++)
    {
        struct Pokemon copy = sRunState.playerRoster[i];
        if (GetMonData(&copy, MON_DATA_SPECIES) != SPECIES_NONE
         && GetMonData(&copy, MON_DATA_HP) > 0)
            mask |= (u8)(1u << i);
    }

    return mask;
}

u8 CustomColosseum_GetSurvivalAliveCount(void)
{
    u8 mask = CustomColosseum_GetSurvivalAliveMask();
    u8 count = 0;
    u8 i;

    for (i = 0; i < PARTY_SIZE; i++)
    {
        if (mask & (1u << i))
            count++;
    }

    return count;
}

bool32 CustomColosseum_SyncSurvivalPartyAfterBattle(const struct Pokemon *postBattleParty, u8 count)
{
    u8 i;
    u8 m;

    // Only synchronize during an active Survival Colosseum run with recorded slot mapping.
    if (!sRunState.runActive
     || CustomColosseum_GetSpecialRule((enum CustomColosseumId)sRunState.colosseumId) != CUSTOM_COLOSSEUM_RULE_SURVIVAL
     || postBattleParty == NULL
     || count == 0
     || sRunState.lastSelectedCount == 0)
        return FALSE;

    // Snapshot pre-battle HP/PP/status once per round before applying post-battle damage
    // so an accepted mid-run retry rolls back cleanly without duplicating supplies.
    SnapshotSurvivalPreBattleState();

    if (count > sRunState.lastSelectedCount)
        count = sRunState.lastSelectedCount;
    if (count > PARTY_SIZE)
        count = PARTY_SIZE;

    for (i = 0; i < count; i++)
    {
        u8 rosterIdx = sRunState.lastSelectedSlots[i];
        struct Pokemon srcCopy;
        struct Pokemon *dst;
        u32 hp;
        u32 maxHp;
        u32 status;

        if (rosterIdx >= sRunState.playerRosterCount || rosterIdx >= PARTY_SIZE)
            continue;

        srcCopy = postBattleParty[i];
        dst = &sRunState.playerRoster[rosterIdx];
        hp = GetMonData(&srcCopy, MON_DATA_HP);
        maxHp = GetMonData(dst, MON_DATA_MAX_HP);
        if (hp > maxHp)
            hp = maxHp;
        status = GetMonData(&srcCopy, MON_DATA_STATUS);

        // Persist HP, status1, and remaining PP per move while preserving held items verbatim.
        SetMonData(dst, MON_DATA_HP, &hp);
        SetMonData(dst, MON_DATA_STATUS, &status);
        for (m = 0; m < MAX_MON_MOVES; m++)
        {
            u8 pp = (u8)GetMonData(&srcCopy, MON_DATA_PP1 + m);
            SetMonData(dst, MON_DATA_PP1 + m, &pp);
        }
    }

    return TRUE;
}

enum CustomColosseumResult CustomColosseum_ApplySurvivalSupply(enum CustomColosseumSupplyKind kind, u8 targetSlot)
{
    bool32 anyChanged = FALSE;
    u8 i;

    if (!sRunState.runActive
     || CustomColosseum_GetSpecialRule((enum CustomColosseumId)sRunState.colosseumId) != CUSTOM_COLOSSEUM_RULE_SURVIVAL)
        return CUSTOM_COLOSSEUM_ERR_RUN_NOT_ACTIVE;

    if (kind >= CUSTOM_COLOSSEUM_SUPPLY_COUNT)
        return CUSTOM_COLOSSEUM_ERR_INVALID_ARG;

    if (sRunState.survivalHealsLeft == 0)
        return CUSTOM_COLOSSEUM_ERR_RULE_VIOLATION;

    switch (kind)
    {
    case CUSTOM_COLOSSEUM_SUPPLY_HP_HALF:
        for (i = 0; i < sRunState.playerRosterCount && i < PARTY_SIZE; i++)
        {
            struct Pokemon *mon = &sRunState.playerRoster[i];
            u32 hp = GetMonData(mon, MON_DATA_HP);
            u32 maxHp = GetMonData(mon, MON_DATA_MAX_HP);

            if (hp > 0 && hp < maxHp)
            {
                u32 heal = maxHp / 2u;
                if (heal == 0)
                    heal = 1u;
                hp += heal;
                if (hp > maxHp)
                    hp = maxHp;
                SetMonData(mon, MON_DATA_HP, &hp);
                anyChanged = TRUE;
            }
        }
        break;

    case CUSTOM_COLOSSEUM_SUPPLY_PP_STATUS:
        for (i = 0; i < sRunState.playerRosterCount && i < PARTY_SIZE; i++)
        {
            struct Pokemon *mon = &sRunState.playerRoster[i];
            u32 status = GetMonData(mon, MON_DATA_STATUS);
            u8 ppBonuses = (u8)GetMonData(mon, MON_DATA_PP_BONUSES);
            u8 m;

            if (status != STATUS1_NONE)
            {
                u32 clearStatus = STATUS1_NONE;
                SetMonData(mon, MON_DATA_STATUS, &clearStatus);
                anyChanged = TRUE;
            }
            for (m = 0; m < MAX_MON_MOVES; m++)
            {
                enum Move move = (enum Move)GetMonData(mon, MON_DATA_MOVE1 + m);
                if (move != MOVE_NONE)
                {
                    u8 curPp = (u8)GetMonData(mon, MON_DATA_PP1 + m);
                    u8 maxPp = CalculatePPWithBonus(move, ppBonuses, m);
                    if (curPp < maxPp)
                    {
                        SetMonData(mon, MON_DATA_PP1 + m, &maxPp);
                        anyChanged = TRUE;
                    }
                }
            }
        }
        break;

    case CUSTOM_COLOSSEUM_SUPPLY_REVIVE_ONE:
    {
        u8 chosen = 0xFFu;

        if (targetSlot < sRunState.playerRosterCount && targetSlot < PARTY_SIZE)
        {
            if (GetMonData(&sRunState.playerRoster[targetSlot], MON_DATA_HP) == 0)
                chosen = targetSlot;
        }
        else
        {
            for (i = 0; i < sRunState.playerRosterCount && i < PARTY_SIZE; i++)
            {
                if (GetMonData(&sRunState.playerRoster[i], MON_DATA_HP) == 0)
                {
                    chosen = i;
                    break;
                }
            }
        }

        if (chosen != 0xFFu)
        {
            struct Pokemon *mon = &sRunState.playerRoster[chosen];
            u32 maxHp = GetMonData(mon, MON_DATA_MAX_HP);
            u32 reviveHp = maxHp / 2u;
            u32 clearStatus = STATUS1_NONE;

            if (reviveHp == 0)
                reviveHp = 1u;
            SetMonData(mon, MON_DATA_HP, &reviveHp);
            SetMonData(mon, MON_DATA_STATUS, &clearStatus);
            anyChanged = TRUE;
        }
        break;
    }

    default:
        return CUSTOM_COLOSSEUM_ERR_INVALID_ARG;
    }

    // Refuse no-op supply actions without burning a limited charge.
    if (!anyChanged)
        return CUSTOM_COLOSSEUM_ERR_RULE_VIOLATION;

    sRunState.survivalHealsLeft--;
    return CUSTOM_COLOSSEUM_OK;
}

bool32 CustomColosseum_CanTradeNeonSlot(u8 oppSlot, u8 selfSlot, bool32 *outWillClearDupItem)
{
    struct Pokemon oppCopy;
    enum Species oppSpecies;
    enum Item oppItem;
    u16 oppDex;
    bool32 dupItem = FALSE;
    u8 i;

    if (outWillClearDupItem != NULL)
        *outWillClearDupItem = FALSE;

    if (!sRunState.runActive
     || CustomColosseum_GetSpecialRule((enum CustomColosseumId)sRunState.colosseumId) != CUSTOM_COLOSSEUM_RULE_NEON_TRADE
     || !sRunState.neonTradeAvailable
     || sRunState.neonTradeDoneThisRound
     || oppSlot >= PARTY_SIZE
     || selfSlot >= sRunState.playerRosterCount
     || selfSlot >= PARTY_SIZE)
        return FALSE;

    oppCopy = sRunState.lastDefeatedOpponentRoster[oppSlot];
    oppSpecies = (enum Species)GetMonData(&oppCopy, MON_DATA_SPECIES);
    if (oppSpecies == SPECIES_NONE || oppSpecies >= NUM_SPECIES)
        return FALSE;

    oppDex = SpeciesToNationalPokedexNum(oppSpecies);
    oppItem = (enum Item)GetMonData(&oppCopy, MON_DATA_HELD_ITEM);

    // Enforce Species Clause across all OTHER slots (replacing same-species at selfSlot is allowed).
    for (i = 0; i < sRunState.playerRosterCount && i < PARTY_SIZE; i++)
    {
        struct Pokemon selfCopy;
        enum Species selfSpecies;
        enum Item selfItem;

        if (i == selfSlot)
            continue;

        selfCopy = sRunState.playerRoster[i];
        selfSpecies = (enum Species)GetMonData(&selfCopy, MON_DATA_SPECIES);
        if (selfSpecies != SPECIES_NONE && SpeciesToNationalPokedexNum(selfSpecies) == oppDex)
            return FALSE;

        selfItem = (enum Item)GetMonData(&selfCopy, MON_DATA_HELD_ITEM);
        if (oppItem != ITEM_NONE && selfItem == oppItem)
            dupItem = TRUE;
    }

    if (outWillClearDupItem != NULL)
        *outWillClearDupItem = dupItem;
    return TRUE;
}

enum CustomColosseumResult CustomColosseum_ExecuteNeonTrade(u8 oppSlot, u8 selfSlot, bool32 *outClearedDupItem)
{
    bool32 willClearDupItem = FALSE;
    struct Pokemon incoming;

    if (outClearedDupItem != NULL)
        *outClearedDupItem = FALSE;

    if (!sRunState.runActive
     || CustomColosseum_GetSpecialRule((enum CustomColosseumId)sRunState.colosseumId) != CUSTOM_COLOSSEUM_RULE_NEON_TRADE)
        return CUSTOM_COLOSSEUM_ERR_RUN_NOT_ACTIVE;

    if (!sRunState.neonTradeAvailable || sRunState.neonTradeDoneThisRound)
        return CUSTOM_COLOSSEUM_ERR_RULE_VIOLATION;

    if (oppSlot >= PARTY_SIZE || selfSlot >= sRunState.playerRosterCount || selfSlot >= PARTY_SIZE)
        return CUSTOM_COLOSSEUM_ERR_INVALID_ARG;

    if (!CustomColosseum_CanTradeNeonSlot(oppSlot, selfSlot, &willClearDupItem))
        return CUSTOM_COLOSSEUM_ERR_RULE_VIOLATION;

    incoming = sRunState.lastDefeatedOpponentRoster[oppSlot];
    HealPokemon(&incoming);
    if (willClearDupItem)
    {
        u16 noneItem = ITEM_NONE;
        SetMonData(&incoming, MON_DATA_HELD_ITEM, &noneItem);
    }

    sRunState.playerRoster[selfSlot] = incoming;
    // Opponent-traded Pokemon in Neon Colosseum are no longer player-owned for passive EXP.
    sRunState.neonOwnedMask &= (u8)~(1u << selfSlot);
    sRunState.neonTradeDoneThisRound = TRUE;
    sRunState.neonTradeAvailable = FALSE;
    sRunState.lastTradeClearedDupItem = willClearDupItem ? TRUE : FALSE;

    if (outClearedDupItem != NULL)
        *outClearedDupItem = willClearDupItem;

#if CUSTOM_QUEST
    CustomQuest_IncrementCounter(CUSTOM_QUEST_CTR_NEON_TRADES, 1);
    CustomQuest_EvaluateAndNotify();
#endif

    return CUSTOM_COLOSSEUM_OK;
}

/* =========================================================================
 * Per-facility BGM presentation table (FRLG defaults; single swap point for
 * future custom REAPER/mid2agb tracks)
 * ========================================================================= */

struct CustomColosseumBgmSpec
{
    u16 intermissionBgm;
    u16 normalBattleBgm;
    u16 leaderBattleBgm;
    u16 masterLeaderBattleBgm;
};

static const struct CustomColosseumBgmSpec sColosseumBgmTable[CUSTOM_COLOSSEUM_COUNT] =
{
    [CUSTOM_COLOSSEUM_GATE] = {
        .intermissionBgm = MUS_RG_GYM,
        .normalBattleBgm = MUS_RG_VS_TRAINER,
        .leaderBattleBgm = MUS_RG_VS_GYM_LEADER,
        .masterLeaderBattleBgm = MUS_RG_VS_CHAMPION,
    },
    [CUSTOM_COLOSSEUM_SUNSET] = {
        .intermissionBgm = MUS_RG_ROUTE24,
        .normalBattleBgm = MUS_RG_VS_TRAINER,
        .leaderBattleBgm = MUS_RG_VS_GYM_LEADER,
        .masterLeaderBattleBgm = MUS_RG_VS_GYM_LEADER,
    },
    [CUSTOM_COLOSSEUM_FACTORY] = {
        .intermissionBgm = MUS_RG_SILPH,
        .normalBattleBgm = MUS_RG_VS_WILD,
        .leaderBattleBgm = MUS_RG_VS_GYM_LEADER,
        .masterLeaderBattleBgm = MUS_RG_VS_LEGEND,
    },
    [CUSTOM_COLOSSEUM_CASTLE] = {
        .intermissionBgm = MUS_RG_VICTORY_ROAD,
        .normalBattleBgm = MUS_RG_VS_LEGEND,
        .leaderBattleBgm = MUS_RG_VS_CHAMPION,
        .masterLeaderBattleBgm = MUS_RG_VS_CHAMPION,
    },
    [CUSTOM_COLOSSEUM_STARVIEW] = {
        .intermissionBgm = MUS_RG_SEVII_67,
        .normalBattleBgm = MUS_RG_VS_MEWTWO,
        .leaderBattleBgm = MUS_RG_VS_CHAMPION,
        .masterLeaderBattleBgm = MUS_RG_VS_CHAMPION,
    },
    [CUSTOM_COLOSSEUM_REVERSE] = {
        .intermissionBgm = MUS_RG_POKE_TOWER,
        .normalBattleBgm = MUS_RG_VS_MEWTWO,
        .leaderBattleBgm = MUS_RG_VS_DEOXYS,
        .masterLeaderBattleBgm = MUS_RG_VS_DEOXYS,
    },
    [CUSTOM_COLOSSEUM_SURVIVAL] = {
        .intermissionBgm = MUS_RG_ROCKET_HIDEOUT,
        .normalBattleBgm = MUS_RG_VS_WILD,
        .leaderBattleBgm = MUS_RG_VS_LEGEND,
        .masterLeaderBattleBgm = MUS_RG_VS_CHAMPION,
    },
    [CUSTOM_COLOSSEUM_NEON] = {
        .intermissionBgm = MUS_RG_GAME_CORNER,
        .normalBattleBgm = MUS_RG_VS_DEOXYS,
        .leaderBattleBgm = MUS_RG_VS_GYM_LEADER,
        .masterLeaderBattleBgm = MUS_RG_VS_CHAMPION,
    },
    [CUSTOM_COLOSSEUM_PRISM] = {
        .intermissionBgm = MUS_RG_SEVII_45,
        .normalBattleBgm = MUS_RG_VS_GYM_LEADER,
        .leaderBattleBgm = MUS_RG_VS_LEGEND,
        .masterLeaderBattleBgm = MUS_RG_VS_CHAMPION,
    },
};

u16 CustomColosseum_GetHomeBgm(void)
{
    // Return FRLG Trainer Tower under Kanto presentation; vanilla Battle Tower otherwise.
#if CUSTOM_KANTO_PRESENTATION
    return MUS_RG_TRAINER_TOWER;
#else
    return MUS_B_TOWER_RS;
#endif
}

u16 CustomColosseum_GetClearResultBgm(void)
{
    // Play FRLG Hall of Fame theme upon 7-win Cup Clear under Kanto presentation.
#if CUSTOM_KANTO_PRESENTATION
    return MUS_RG_HALL_OF_FAME;
#else
    return MUS_B_TOWER_RS;
#endif
}

u16 CustomColosseum_GetIntermissionBgm(enum CustomColosseumId colosseumId)
{
#if CUSTOM_KANTO_PRESENTATION
    // Fall back safely to Home BGM when cup ID is invalid.
    if ((u32)colosseumId >= CUSTOM_COLOSSEUM_COUNT)
        return CustomColosseum_GetHomeBgm();

    // Look up the facility-specific FRLG intermission track.
    return sColosseumBgmTable[colosseumId].intermissionBgm;
#else
    (void)colosseumId;
    return MUS_B_TOWER_RS;
#endif
}

u16 CustomColosseum_GetBattleBgm(
    enum CustomColosseumId colosseumId,
    enum CustomColosseumRank rank,
    u8 battleIndex,
    u8 cauldronLevel,
    u8 specialBattleKind)
{
#if CUSTOM_KANTO_PRESENTATION
    const struct CustomColosseumBgmSpec *spec;
    bool32 isLeaderRound;
    bool32 useMasterTrack;

    // Opening Exhibition and Sparring always use the approachable FRLG trainer theme.
    if (specialBattleKind != CUSTOM_MGBA_COLOSSEUM_SPECIAL_NONE)
        return MUS_RG_VS_TRAINER;

    // Guard against out-of-range cup indices by falling back to FRLG trainer battle.
    if ((u32)colosseumId >= CUSTOM_COLOSSEUM_COUNT)
        return MUS_RG_VS_TRAINER;

    // Select normal vs leader vs escalated master/Cauldron-Lv4 leader track for this cup.
    spec = &sColosseumBgmTable[colosseumId];
    isLeaderRound = CustomColosseum_IsLeaderBattleIndex(
        battleIndex,
        sRunState.runActive
            ? (enum CustomColosseumMatchFormat)sRunState.matchFormat
            : CUSTOM_COLOSSEUM_MATCH_BO1);
    if (!isLeaderRound)
        return spec->normalBattleBgm;

    useMasterTrack = (rank == CUSTOM_COLOSSEUM_RANK_MASTER || cauldronLevel >= 11u);
    return useMasterTrack ? spec->masterLeaderBattleBgm : spec->leaderBattleBgm;
#else
    (void)colosseumId;
    (void)rank;
    (void)cauldronLevel;
    if (specialBattleKind != CUSTOM_MGBA_COLOSSEUM_SPECIAL_NONE)
        return MUS_VS_TRAINER;
    return CustomColosseum_IsLeaderBattleIndex(
               battleIndex,
               sRunState.runActive
                   ? (enum CustomColosseumMatchFormat)sRunState.matchFormat
                   : CUSTOM_COLOSSEUM_MATCH_BO1)
        ? MUS_VS_FRONTIER_BRAIN
        : MUS_VS_TRAINER;
#endif
}

u16 CustomColosseum_GetVictoryBgm(bool32 isLeaderBattle)
{
    // Return FRLG voicegroup victory themes under Kanto presentation; Hoenn defaults otherwise.
#if CUSTOM_KANTO_PRESENTATION
    return isLeaderBattle ? MUS_RG_VICTORY_GYM_LEADER : MUS_RG_VICTORY_TRAINER;
#else
    return isLeaderBattle ? MUS_VICTORY_GYM_LEADER : MUS_VICTORY_TRAINER;
#endif
}

void CustomColosseum_PlayBgmIfChanged(u16 songNum, bool32 forceRestart)
{
    // Ignore empty song IDs safely.
    if (songNum == MUS_NONE)
        return;

    // Avoid restarting when the exact same song header is already playing.
    if (!forceRestart
     && gMPlayInfo_BGM.songHeader == gSongTable[songNum].header
     && IsBGMPlaying())
        return;

    // Delegate playback to PlayBGM() so sound.c mute state is always respected.
    PlayBGM(songNum);
}

bool32 CustomColosseum_IsMidRunRetryPending(void)
{
    // Pending mid-run retry exists only while the run stays alive awaiting rematch choice.
    return (sRunState.runActive && sRunState.midRunRetryPending) ? TRUE : FALSE;
}

enum CustomColosseumResult CustomColosseum_AcceptMidRunRetry(void)
{
    // Reject calls outside a pending first-defeat state.
    if (!sRunState.runActive || !sRunState.midRunRetryPending)
        return CUSTOM_COLOSSEUM_ERR_RUN_NOT_ACTIVE;

    // Guard against consuming more retries than allowed in a single run.
    if (sRunState.midRunRetriesLeft == 0u)
        return CUSTOM_COLOSSEUM_ERR_RULE_VIOLATION;

    // Consume the run's single retry chance while preserving round, Cauldron, and opponent.
    sRunState.midRunRetriesLeft--;
    sRunState.midRunRetryPending = FALSE;
    sRunState.activeBattleIsRetry = TRUE;
    sRunState.bo3PlayerWins = 0u;
    sRunState.bo3OppWins = 0u;
    sRunState.bo3GameIndex = 0u;
    sRunState.bo3MidSeries = FALSE;
    sRunState.bo3PrevPlayerPickedMask = 0u;
    sRunState.bo3PrevPlayerLeadMask = 0u;
    sRunState.neonTradeAvailable = FALSE;
    RestoreSurvivalPreBattleState();
    CustomAiTeamSelect_ResetBattlePlan();

    // Caller may now resume Intermission or Team Preview against the same opponent.
    return CUSTOM_COLOSSEUM_OK;
}

enum CustomColosseumResult CustomColosseum_FinalizePendingDefeat(void)
{
    // Reject calls when no pending first defeat is waiting to be finalized.
    if (!sRunState.runActive || !sRunState.midRunRetryPending)
        return CUSTOM_COLOSSEUM_ERR_RUN_NOT_ACTIVE;

    // Commit >100% Cauldron clawback, loss/streak stats, and run termination.
    FinalizeColosseumDefeat(sRunState.pendingDefeatOutcome);
    return CUSTOM_COLOSSEUM_OK;
}

u8 CustomColosseum_GetTotalBattlesForMatchFormat(enum CustomColosseumMatchFormat matchFormat)
{
    // Full-BO3 uses a streamlined 4-round tournament (3 regular + Leader Final).
    if (matchFormat == CUSTOM_COLOSSEUM_MATCH_FULL_BO3)
        return CUSTOM_COLOSSEUM_BO3_FULL_BATTLES;
    return CUSTOM_COLOSSEUM_BATTLES_PER_CUP;
}

u8 CustomColosseum_GetTotalBattlesInRun(void)
{
    if (!sRunState.runActive || sRunState.specialBattleKind != CUSTOM_MGBA_COLOSSEUM_SPECIAL_NONE)
        return CUSTOM_COLOSSEUM_BATTLES_PER_CUP;
    return CustomColosseum_GetTotalBattlesForMatchFormat(
        (enum CustomColosseumMatchFormat)sRunState.matchFormat);
}

bool32 CustomColosseum_IsLeaderBattleIndex(u8 battleIndex, enum CustomColosseumMatchFormat matchFormat)
{
    u8 total = CustomColosseum_GetTotalBattlesForMatchFormat(matchFormat);

    return (battleIndex + 1u >= total) ? TRUE : FALSE;
}

bool32 CustomColosseum_IsRoundOpenSheet(
    enum CustomColosseumSheetMode sheetMode,
    u8 battleIndex,
    enum CustomColosseumMatchFormat matchFormat)
{
    if (sheetMode == CUSTOM_COLOSSEUM_SHEET_OPEN)
        return TRUE;
    if (sheetMode == CUSTOM_COLOSSEUM_SHEET_HYBRID)
        return CustomColosseum_IsLeaderBattleIndex(battleIndex, matchFormat);
    return FALSE;
}

bool32 CustomColosseum_IsRoundBo3(enum CustomColosseumMatchFormat matchFormat, u8 battleIndex)
{
    if (matchFormat == CUSTOM_COLOSSEUM_MATCH_FULL_BO3)
        return TRUE;
    if (matchFormat == CUSTOM_COLOSSEUM_MATCH_LEADER_BO3)
        return CustomColosseum_IsLeaderBattleIndex(battleIndex, matchFormat);
    return FALSE;
}

bool32 CustomColosseum_IsCurrentRoundOpenSheet(void)
{
    if (!sRunState.runActive || sRunState.specialBattleKind != CUSTOM_MGBA_COLOSSEUM_SPECIAL_NONE)
        return FALSE;
    return CustomColosseum_IsRoundOpenSheet(
        (enum CustomColosseumSheetMode)sRunState.sheetMode,
        sRunState.battleIndex,
        (enum CustomColosseumMatchFormat)sRunState.matchFormat);
}

bool32 CustomColosseum_IsActiveBattleOpenSheet(void)
{
    if (!sRunState.battleContextActive)
        return FALSE;
    return CustomColosseum_IsCurrentRoundOpenSheet();
}

bool32 CustomColosseum_IsCurrentRoundBo3(void)
{
    if (!sRunState.runActive || sRunState.specialBattleKind != CUSTOM_MGBA_COLOSSEUM_SPECIAL_NONE)
        return FALSE;
    return CustomColosseum_IsRoundBo3(
        (enum CustomColosseumMatchFormat)sRunState.matchFormat,
        sRunState.battleIndex);
}

bool32 CustomColosseum_IsActiveBattleBo3(void)
{
    if (!sRunState.battleContextActive)
        return FALSE;
    return CustomColosseum_IsCurrentRoundBo3();
}

enum CustomColosseumSheetMode CustomColosseum_GetLastSheetMode(void)
{
    u8 val;

    EnsureSaveReady();
    val = gSaveBlock3Ptr->custom.colosseumModeMeta.lastSheetMode;
    if (val >= CUSTOM_COLOSSEUM_SHEET_COUNT)
        return CUSTOM_COLOSSEUM_SHEET_OPEN;
    return (enum CustomColosseumSheetMode)val;
}

enum CustomColosseumMatchFormat CustomColosseum_GetLastMatchFormat(void)
{
    u8 val;

    EnsureSaveReady();
    val = gSaveBlock3Ptr->custom.colosseumModeMeta.lastMatchFormat;
    if (val >= CUSTOM_COLOSSEUM_MATCH_COUNT)
        return CUSTOM_COLOSSEUM_MATCH_LEADER_BO3;
    return (enum CustomColosseumMatchFormat)val;
}

u8 CustomColosseum_GetLastRecordCombo(void)
{
    u8 val;

    EnsureSaveReady();
    val = gSaveBlock3Ptr->custom.colosseumModeMeta.lastRecordCombo;
    if (val >= CUSTOM_COLOSSEUM_MODE_COMBO_COUNT && val != CUSTOM_COLOSSEUM_RECORD_COMBO_ALL)
        return CUSTOM_COLOSSEUM_RECORD_COMBO_ALL;
    return val;
}

void CustomColosseum_SetLastRecordCombo(u8 combo)
{
    EnsureSaveReady();
    if (combo >= CUSTOM_COLOSSEUM_MODE_COMBO_COUNT && combo != CUSTOM_COLOSSEUM_RECORD_COMBO_ALL)
        combo = CUSTOM_COLOSSEUM_RECORD_COMBO_ALL;
    gSaveBlock3Ptr->custom.colosseumModeMeta.lastRecordCombo = combo;
}

const struct CustomColosseumModeCupRecord *CustomColosseum_GetModeCupRecord(enum CustomColosseumId colosseumId)
{
    EnsureSaveReady();
    return CustomSave_GetColosseumModeCupRecordConst(&gSaveBlock3Ptr->custom, colosseumId);
}

u8 CustomColosseum_GetModeClearRank(
    enum CustomColosseumId colosseumId,
    enum CustomColosseumFormat format,
    enum CustomColosseumSheetMode sheetMode,
    enum CustomColosseumMatchFormat matchFormat)
{
    const struct CustomColosseumModeCupRecord *rec = CustomColosseum_GetModeCupRecord(colosseumId);

    if (rec == NULL || format >= CUSTOM_COLOSSEUM_FORMAT_COUNT)
        return 0u;
    return CustomSave_GetColosseumModeClearRank(
        rec,
        format == CUSTOM_COLOSSEUM_FORMAT_DOUBLES,
        (u8)sheetMode,
        (u8)matchFormat);
}

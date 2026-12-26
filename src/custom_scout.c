#include "global.h"
#include "event_data.h"
#include "pokemon.h"
#include "pokemon_storage_system.h"
#include "random.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/pokemon.h"
#include "constants/species.h"
#include "custom/colosseum.h"
#include "custom/economy.h"
#include "custom/save_data.h"
#include "custom/scout.h"
#include "custom/state_editor.h"
#if CUSTOM_QUEST
#include "custom/quest.h"
#endif

#if CUSTOM_SCOUT

/* =========================================================================
 * Static ROM tier descriptors & rarity weight tables (provisional values)
 * ========================================================================= */

static const struct CustomScoutTierDef sTierDefs[CUSTOM_SCOUT_TIER_COUNT] =
{
    [0] = {
        .tier = 0,
        .nameUtf8 = "ティア1：ベーシック",
        .unlockHintUtf8 = "初期解放",
        .weights       = { 75, 25,  0,  0 },
        .masterWeights = { 75, 25,  0,  0 },
    },
    [1] = {
        .tier = 1,
        .nameUtf8 = "ティア2：スタンダード",
        .unlockHintUtf8 = "ゲートコロシアム制覇で解放",
        .weights       = { 55, 35, 10,  0 },
        .masterWeights = { 45, 40, 15,  0 },
    },
    [2] = {
        .tier = 2,
        .nameUtf8 = "ティア3：エリート",
        .unlockHintUtf8 = "サンセットまたはファクトリー制覇で解放",
        .weights       = { 35, 40, 20,  5 },
        .masterWeights = { 25, 40, 25, 10 },
    },
    [3] = {
        .tier = 3,
        .nameUtf8 = "ティア4：マスター",
        .unlockHintUtf8 = "キャッスルまたはスタービュー制覇で解放",
        .weights       = { 20, 35, 30, 15 },
        .masterWeights = { 10, 30, 35, 25 },
    },
};

/* =========================================================================
 * Static ROM Scout Catalog (92 Lv50 battle-ready species across N/R/SR/UR)
 *
 * - N  (20 entries, Tier 0): Accessible evolved Hoenn & all-gen favorites
 * - R  (28 entries, Tier 1): Competitive staples matching Colosseum rosters
 * - SR (23 entries, Tier 2): 600-BST, Sub-legendaries, Paradox species
 * - UR (21 entries, Tier 3): Restricted Legendaries & Mythical Pokemon
 *
 * Held items are intentionally omitted (ITEM_NONE) so Scout never bypasses
 * BP Item Packs; form-changing items (Rusted Sword/Shield, Masks, Plates)
 * are obtained via BP Exchange.
 * ========================================================================= */

static const struct CustomScoutEntry sScoutCatalog[] =
{
    /* ---- Rarity N (Tier 0): 20 distinct species ---- */
    { SPECIES_SCEPTILE,    CUSTOM_SCOUT_RARITY_N, 0, 2, NATURE_TIMID,   TYPE_DRAGON,   FALSE, {  2,  0,  0, 32,  0, 32 }, { MOVE_LEAF_STORM,   MOVE_DRAGON_PULSE, MOVE_FOCUS_BLAST, MOVE_PROTECT } },
    { SPECIES_BLAZIKEN,    CUSTOM_SCOUT_RARITY_N, 0, 2, NATURE_ADAMANT, TYPE_FIRE,     FALSE, {  2, 32,  0,  0,  0, 32 }, { MOVE_FLARE_BLITZ,  MOVE_CLOSE_COMBAT, MOVE_BRAVE_BIRD,  MOVE_PROTECT } },
    { SPECIES_SWAMPERT,    CUSTOM_SCOUT_RARITY_N, 0, 0, NATURE_ADAMANT, TYPE_WATER,    FALSE, { 32, 32,  0,  0,  2,  0 }, { MOVE_WATERFALL,    MOVE_EARTHQUAKE,   MOVE_ICE_PUNCH,   MOVE_FLIP_TURN } },
    { SPECIES_BRELOOM,     CUSTOM_SCOUT_RARITY_N, 0, 2, NATURE_JOLLY,   TYPE_GRASS,    FALSE, {  2, 32,  0,  0,  0, 32 }, { MOVE_SPORE,        MOVE_MACH_PUNCH,   MOVE_BULLET_SEED, MOVE_ROCK_TOMB } },
    { SPECIES_MILOTIC,     CUSTOM_SCOUT_RARITY_N, 0, 1, NATURE_BOLD,    TYPE_FAIRY,    FALSE, { 32,  0, 20,  0, 14,  0 }, { MOVE_SCALD,        MOVE_ICE_BEAM,     MOVE_RECOVER,     MOVE_ICY_WIND } },
    { SPECIES_FLYGON,      CUSTOM_SCOUT_RARITY_N, 0, 0, NATURE_JOLLY,   TYPE_GROUND,   FALSE, {  2, 32,  0,  0,  0, 32 }, { MOVE_EARTHQUAKE,   MOVE_DRAGON_CLAW,  MOVE_U_TURN,      MOVE_ROCK_SLIDE } },
    { SPECIES_ALTARIA,     CUSTOM_SCOUT_RARITY_N, 0, 0, NATURE_MODEST,  TYPE_FAIRY,    FALSE, { 32,  0,  0, 32,  2,  0 }, { MOVE_DRACO_METEOR, MOVE_HYPER_VOICE,  MOVE_ROOST,       MOVE_TAILWIND } },
    { SPECIES_AGGRON,      CUSTOM_SCOUT_RARITY_N, 0, 1, NATURE_ADAMANT, TYPE_STEEL,    FALSE, { 32, 32,  2,  0,  0,  0 }, { MOVE_HEAD_SMASH,   MOVE_HEAVY_SLAM,   MOVE_EARTHQUAKE,  MOVE_BODY_PRESS } },
    { SPECIES_MANECTRIC,   CUSTOM_SCOUT_RARITY_N, 0, 1, NATURE_TIMID,   TYPE_ELECTRIC, FALSE, {  2,  0,  0, 32,  0, 32 }, { MOVE_THUNDERBOLT,  MOVE_VOLT_SWITCH,  MOVE_OVERHEAT,    MOVE_SNARL } },
    { SPECIES_ABSOL,       CUSTOM_SCOUT_RARITY_N, 0, 1, NATURE_JOLLY,   TYPE_DARK,     FALSE, {  2, 32,  0,  0,  0, 32 }, { MOVE_SUCKER_PUNCH, MOVE_NIGHT_SLASH,  MOVE_PLAY_ROUGH,  MOVE_CLOSE_COMBAT } },
    { SPECIES_GYARADOS,    CUSTOM_SCOUT_RARITY_N, 0, 0, NATURE_JOLLY,   TYPE_GROUND,   FALSE, {  2, 32,  0,  0,  0, 32 }, { MOVE_WATERFALL,    MOVE_EARTHQUAKE,   MOVE_DRAGON_DANCE,MOVE_PROTECT } },
    { SPECIES_ARCANINE,    CUSTOM_SCOUT_RARITY_N, 0, 0, NATURE_ADAMANT, TYPE_NORMAL,   FALSE, { 32, 32,  0,  0,  2,  0 }, { MOVE_FLARE_BLITZ,  MOVE_EXTREME_SPEED,MOVE_WILL_O_WISP, MOVE_SNARL } },
    { SPECIES_AZUMARILL,   CUSTOM_SCOUT_RARITY_N, 0, 1, NATURE_ADAMANT, TYPE_WATER,    FALSE, { 32, 32,  0,  0,  2,  0 }, { MOVE_LIQUIDATION,  MOVE_PLAY_ROUGH,   MOVE_AQUA_JET,    MOVE_PROTECT } },
    { SPECIES_TALONFLAME,  CUSTOM_SCOUT_RARITY_N, 0, 2, NATURE_JOLLY,   TYPE_GHOST,    FALSE, {  2, 32,  0,  0,  0, 32 }, { MOVE_BRAVE_BIRD,   MOVE_FLARE_BLITZ,  MOVE_TAILWIND,    MOVE_WILL_O_WISP } },
    { SPECIES_MIMIKYU,     CUSTOM_SCOUT_RARITY_N, 0, 0, NATURE_JOLLY,   TYPE_GHOST,    FALSE, {  2, 32,  0,  0,  0, 32 }, { MOVE_PLAY_ROUGH,   MOVE_SHADOW_CLAW,  MOVE_SHADOW_SNEAK,MOVE_SWORDS_DANCE } },
    { SPECIES_CORVIKNIGHT, CUSTOM_SCOUT_RARITY_N, 0, 2, NATURE_IMPISH,  TYPE_DRAGON,   FALSE, { 32,  0, 32,  0,  2,  0 }, { MOVE_BRAVE_BIRD,   MOVE_IRON_HEAD,    MOVE_BODY_PRESS,  MOVE_ROOST } },
    { SPECIES_TOGEKISS,    CUSTOM_SCOUT_RARITY_N, 0, 1, NATURE_TIMID,   TYPE_STEEL,    FALSE, { 32,  0,  0, 18,  0, 16 }, { MOVE_AIR_SLASH,    MOVE_DAZZLING_GLEAM,MOVE_FOLLOW_ME,  MOVE_TAILWIND } },
    { SPECIES_CLODSIRE,    CUSTOM_SCOUT_RARITY_N, 0, 2, NATURE_CAREFUL, TYPE_DARK,     FALSE, { 32,  0, 14,  0, 20,  0 }, { MOVE_EARTHQUAKE,   MOVE_POISON_JAB,   MOVE_TOXIC,       MOVE_RECOVER } },
    { SPECIES_SKELEDIRGE,  CUSTOM_SCOUT_RARITY_N, 0, 2, NATURE_BOLD,    TYPE_FAIRY,    FALSE, { 32,  0, 20,  0, 14,  0 }, { MOVE_TORCH_SONG,   MOVE_HEX,          MOVE_WILL_O_WISP, MOVE_SLACK_OFF } },
    { SPECIES_MEOWSCARADA, CUSTOM_SCOUT_RARITY_N, 0, 2, NATURE_JOLLY,   TYPE_GRASS,    FALSE, {  2, 32,  0,  0,  0, 32 }, { MOVE_FLOWER_TRICK, MOVE_KNOCK_OFF,    MOVE_U_TURN,      MOVE_TRIPLE_AXEL } },

    /* ---- Rarity R (Tier 1): 28 distinct species ---- */
    { SPECIES_INCINEROAR,     CUSTOM_SCOUT_RARITY_R, 1, 2, NATURE_CAREFUL, TYPE_GRASS,    FALSE, { 32,  2, 16,  0, 16,  0 }, { MOVE_FAKE_OUT,       MOVE_FLARE_BLITZ,    MOVE_KNOCK_OFF,      MOVE_PARTING_SHOT } },
    { SPECIES_RILLABOOM,      CUSTOM_SCOUT_RARITY_R, 1, 2, NATURE_ADAMANT, TYPE_FIRE,     FALSE, { 32, 32,  0,  0,  2,  0 }, { MOVE_FAKE_OUT,       MOVE_WOOD_HAMMER,    MOVE_GRASSY_GLIDE,   MOVE_U_TURN } },
    { SPECIES_GHOLDENGO,      CUSTOM_SCOUT_RARITY_R, 1, 0, NATURE_TIMID,   TYPE_STEEL,    FALSE, {  2,  0,  0, 32,  0, 32 }, { MOVE_MAKE_IT_RAIN,   MOVE_SHADOW_BALL,    MOVE_THUNDERBOLT,    MOVE_NASTY_PLOT } },
    { SPECIES_KINGAMBIT,      CUSTOM_SCOUT_RARITY_R, 1, 0, NATURE_ADAMANT, TYPE_DARK,     FALSE, { 32, 32,  0,  0,  2,  0 }, { MOVE_KOWTOW_CLEAVE,  MOVE_SUCKER_PUNCH,   MOVE_IRON_HEAD,      MOVE_PROTECT } },
    { SPECIES_ANNIHILAPE,     CUSTOM_SCOUT_RARITY_R, 1, 2, NATURE_CAREFUL, TYPE_FIRE,     FALSE, { 32,  2, 16,  0, 16,  0 }, { MOVE_RAGE_FIST,      MOVE_DRAIN_PUNCH,    MOVE_BULK_UP,        MOVE_PROTECT } },
    { SPECIES_URSALUNA,       CUSTOM_SCOUT_RARITY_R, 1, 0, NATURE_BRAVE,   TYPE_GHOST,    TRUE,  { 32, 32,  0,  0,  2,  0 }, { MOVE_FACADE,         MOVE_HEADLONG_RUSH,  MOVE_EARTHQUAKE,     MOVE_PROTECT } },
    { SPECIES_DONDOZO,        CUSTOM_SCOUT_RARITY_R, 1, 0, NATURE_ADAMANT, TYPE_GRASS,    FALSE, { 32, 32,  0,  0,  2,  0 }, { MOVE_WAVE_CRASH,     MOVE_ORDER_UP,       MOVE_EARTHQUAKE,     MOVE_PROTECT } },
    { SPECIES_TATSUGIRI,      CUSTOM_SCOUT_RARITY_R, 1, 0, NATURE_TIMID,   TYPE_DRAGON,   FALSE, {  2,  0,  0, 32,  0, 32 }, { MOVE_DRACO_METEOR,   MOVE_MUDDY_WATER,    MOVE_ICY_WIND,       MOVE_PROTECT } },
    { SPECIES_GLIMMORA,       CUSTOM_SCOUT_RARITY_R, 1, 0, NATURE_TIMID,   TYPE_GRASS,    FALSE, {  2,  0,  0, 32,  0, 32 }, { MOVE_MORTAL_SPIN,    MOVE_SLUDGE_BOMB,    MOVE_EARTH_POWER,    MOVE_SPIKY_SHIELD } },
    { SPECIES_GRIMMSNARL,     CUSTOM_SCOUT_RARITY_R, 1, 0, NATURE_CAREFUL, TYPE_GHOST,    FALSE, { 32,  0, 16,  0, 18,  0 }, { MOVE_REFLECT,        MOVE_LIGHT_SCREEN,   MOVE_SPIRIT_BREAK,   MOVE_PARTING_SHOT } },
    { SPECIES_GARDEVOIR,      CUSTOM_SCOUT_RARITY_R, 1, 1, NATURE_TIMID,   TYPE_FAIRY,    FALSE, {  2,  0,  0, 32,  0, 32 }, { MOVE_MOONBLAST,      MOVE_PSYCHIC,        MOVE_DAZZLING_GLEAM, MOVE_PROTECT } },
    { SPECIES_GENGAR,         CUSTOM_SCOUT_RARITY_R, 1, 0, NATURE_TIMID,   TYPE_GHOST,    FALSE, {  2,  0,  0, 32,  0, 32 }, { MOVE_SHADOW_BALL,    MOVE_SLUDGE_BOMB,    MOVE_ICY_WIND,       MOVE_PROTECT } },
    { SPECIES_SCIZOR,         CUSTOM_SCOUT_RARITY_R, 1, 1, NATURE_ADAMANT, TYPE_STEEL,    FALSE, { 32, 32,  0,  0,  2,  0 }, { MOVE_BULLET_PUNCH,   MOVE_U_TURN,         MOVE_CLOSE_COMBAT,   MOVE_PROTECT } },
    { SPECIES_LUCARIO,        CUSTOM_SCOUT_RARITY_R, 1, 1, NATURE_JOLLY,   TYPE_NORMAL,   FALSE, {  2, 32,  0,  0,  0, 32 }, { MOVE_CLOSE_COMBAT,   MOVE_METEOR_MASH,    MOVE_EXTREME_SPEED,  MOVE_PROTECT } },
    { SPECIES_EXCADRILL,      CUSTOM_SCOUT_RARITY_R, 1, 0, NATURE_ADAMANT, TYPE_GROUND,   FALSE, {  2, 32,  0,  0,  0, 32 }, { MOVE_HIGH_HORSEPOWER,MOVE_IRON_HEAD,      MOVE_ROCK_SLIDE,     MOVE_PROTECT } },
    { SPECIES_ROTOM_WASH,     CUSTOM_SCOUT_RARITY_R, 1, 0, NATURE_CALM,    TYPE_GRASS,    FALSE, { 32,  0, 12,  0, 22,  0 }, { MOVE_HYDRO_PUMP,     MOVE_THUNDERBOLT,    MOVE_WILL_O_WISP,    MOVE_PROTECT } },
    { SPECIES_NINETALES_ALOLA,CUSTOM_SCOUT_RARITY_R, 1, 2, NATURE_TIMID,   TYPE_GHOST,    FALSE, {  2,  0,  0, 32,  0, 32 }, { MOVE_AURORA_VEIL,    MOVE_BLIZZARD,       MOVE_FREEZE_DRY,     MOVE_PROTECT } },
    { SPECIES_ARMAROUGE,      CUSTOM_SCOUT_RARITY_R, 1, 0, NATURE_QUIET,   TYPE_GRASS,    TRUE,  { 32,  0,  2, 32,  0,  0 }, { MOVE_EXPANDING_FORCE,MOVE_ARMOR_CANNON,   MOVE_WIDE_GUARD,     MOVE_TRICK_ROOM } },
    { SPECIES_INDEEDEE_F,     CUSTOM_SCOUT_RARITY_R, 1, 2, NATURE_BOLD,    TYPE_FAIRY,    FALSE, { 32,  0, 20,  0, 14,  0 }, { MOVE_FOLLOW_ME,      MOVE_HELPING_HAND,   MOVE_TRICK_ROOM,     MOVE_PSYCHIC } },
    { SPECIES_FARIGIRAF,      CUSTOM_SCOUT_RARITY_R, 1, 1, NATURE_BOLD,    TYPE_FAIRY,    FALSE, { 32,  0, 18,  0, 16,  0 }, { MOVE_PSYCHIC,        MOVE_HYPER_VOICE,    MOVE_TRICK_ROOM,     MOVE_HELPING_HAND } },
    { SPECIES_HATTERENE,      CUSTOM_SCOUT_RARITY_R, 1, 2, NATURE_QUIET,   TYPE_FIRE,     TRUE,  { 32,  0,  2, 32,  0,  0 }, { MOVE_DAZZLING_GLEAM, MOVE_EXPANDING_FORCE,MOVE_TRICK_ROOM,     MOVE_PROTECT } },
    { SPECIES_AMOONGUSS,      CUSTOM_SCOUT_RARITY_R, 1, 2, NATURE_RELAXED, TYPE_WATER,    TRUE,  { 32,  0, 20,  0, 14,  0 }, { MOVE_SPORE,          MOVE_RAGE_POWDER,    MOVE_POLLEN_PUFF,    MOVE_PROTECT } },
    { SPECIES_WHIMSICOTT,     CUSTOM_SCOUT_RARITY_R, 1, 0, NATURE_TIMID,   TYPE_GHOST,    FALSE, {  2,  0,  0, 32,  0, 32 }, { MOVE_TAILWIND,       MOVE_MOONBLAST,      MOVE_ENCORE,         MOVE_PROTECT } },
    { SPECIES_TORKOAL,        CUSTOM_SCOUT_RARITY_R, 1, 1, NATURE_QUIET,   TYPE_FIRE,     TRUE,  { 32,  0,  2, 32,  0,  0 }, { MOVE_ERUPTION,       MOVE_HEAT_WAVE,      MOVE_EARTH_POWER,    MOVE_PROTECT } },
    { SPECIES_PELIPPER,       CUSTOM_SCOUT_RARITY_R, 1, 1, NATURE_MODEST,  TYPE_GHOST,    FALSE, {  2,  0,  0, 32,  0, 32 }, { MOVE_WEATHER_BALL,   MOVE_HURRICANE,      MOVE_TAILWIND,       MOVE_WIDE_GUARD } },
    { SPECIES_CHARIZARD,      CUSTOM_SCOUT_RARITY_R, 1, 2, NATURE_TIMID,   TYPE_FIRE,     FALSE, {  2,  0,  0, 32,  0, 32 }, { MOVE_HEAT_WAVE,      MOVE_AIR_SLASH,      MOVE_SOLAR_BEAM,     MOVE_PROTECT } },
    { SPECIES_CINDERACE,      CUSTOM_SCOUT_RARITY_R, 1, 2, NATURE_JOLLY,   TYPE_FIRE,     FALSE, {  2, 32,  0,  0,  0, 32 }, { MOVE_PYRO_BALL,      MOVE_HIGH_JUMP_KICK, MOVE_U_TURN,         MOVE_SUCKER_PUNCH } },
    { SPECIES_LAPRAS,         CUSTOM_SCOUT_RARITY_R, 1, 0, NATURE_MODEST,  TYPE_WATER,    FALSE, { 32,  0,  0, 32,  2,  0 }, { MOVE_HYDRO_PUMP,     MOVE_FREEZE_DRY,     MOVE_THUNDERBOLT,    MOVE_PROTECT } },

    /* ---- Rarity SR (Tier 2): 23 entries (600-BST, Sub-legend, Paradox) ---- */
    { SPECIES_DRAGONITE,           CUSTOM_SCOUT_RARITY_SR, 2, 2, NATURE_ADAMANT, TYPE_NORMAL,   FALSE, { 32, 32,  0,  0,  0,  2 }, { MOVE_EXTREME_SPEED, MOVE_OUTRAGE,       MOVE_EARTHQUAKE,  MOVE_IRON_HEAD } },
    { SPECIES_TYRANITAR,           CUSTOM_SCOUT_RARITY_SR, 2, 0, NATURE_ADAMANT, TYPE_FLYING,   FALSE, { 32, 32,  0,  0,  2,  0 }, { MOVE_ROCK_SLIDE,    MOVE_KNOCK_OFF,     MOVE_LOW_KICK,    MOVE_IRON_HEAD } },
    { SPECIES_SALAMENCE,           CUSTOM_SCOUT_RARITY_SR, 2, 0, NATURE_TIMID,   TYPE_STEEL,    FALSE, {  2,  0,  0, 32,  0, 32 }, { MOVE_DRACO_METEOR,  MOVE_HURRICANE,     MOVE_HEAT_WAVE,   MOVE_TAILWIND } },
    { SPECIES_METAGROSS,           CUSTOM_SCOUT_RARITY_SR, 2, 0, NATURE_ADAMANT, TYPE_STEEL,    FALSE, { 32, 32,  0,  0,  2,  0 }, { MOVE_METEOR_MASH,   MOVE_BULLET_PUNCH,  MOVE_EARTHQUAKE,  MOVE_PROTECT } },
    { SPECIES_GARCHOMP,            CUSTOM_SCOUT_RARITY_SR, 2, 2, NATURE_JOLLY,   TYPE_GROUND,   FALSE, {  2, 32,  0,  0,  0, 32 }, { MOVE_EARTHQUAKE,    MOVE_DRAGON_CLAW,   MOVE_ROCK_SLIDE,  MOVE_PROTECT } },
    { SPECIES_BAXCALIBUR,          CUSTOM_SCOUT_RARITY_SR, 2, 0, NATURE_JOLLY,   TYPE_POISON,   FALSE, {  2, 32,  0,  0,  0, 32 }, { MOVE_ICICLE_SPEAR,  MOVE_SCALE_SHOT,    MOVE_GLAIVE_RUSH, MOVE_PROTECT } },
    { SPECIES_ARCHALUDON,          CUSTOM_SCOUT_RARITY_SR, 2, 0, NATURE_MODEST,  TYPE_GRASS,    FALSE, { 32,  0,  0, 32,  2,  0 }, { MOVE_ELECTRO_SHOT,  MOVE_DRACO_METEOR,  MOVE_FLASH_CANNON,MOVE_BODY_PRESS } },
    { SPECIES_FLUTTER_MANE,        CUSTOM_SCOUT_RARITY_SR, 2, 0, NATURE_TIMID,   TYPE_FAIRY,    FALSE, {  2,  0,  0, 32,  0, 32 }, { MOVE_MOONBLAST,     MOVE_SHADOW_BALL,   MOVE_ICY_WIND,    MOVE_PROTECT } },
    { SPECIES_IRON_BUNDLE,         CUSTOM_SCOUT_RARITY_SR, 2, 0, NATURE_TIMID,   TYPE_GHOST,    FALSE, {  2,  0,  0, 32,  0, 32 }, { MOVE_FREEZE_DRY,    MOVE_HYDRO_PUMP,    MOVE_ICY_WIND,    MOVE_PROTECT } },
    { SPECIES_IRON_HANDS,          CUSTOM_SCOUT_RARITY_SR, 2, 0, NATURE_ADAMANT, TYPE_GRASS,    FALSE, { 32, 32,  0,  0,  2,  0 }, { MOVE_FAKE_OUT,      MOVE_DRAIN_PUNCH,   MOVE_WILD_CHARGE, MOVE_HEAVY_SLAM } },
    { SPECIES_IRON_CROWN,          CUSTOM_SCOUT_RARITY_SR, 2, 0, NATURE_TIMID,   TYPE_WATER,    FALSE, {  2,  0,  0, 32,  0, 32 }, { MOVE_TACHYON_CUTTER,MOVE_EXPANDING_FORCE,MOVE_FOCUS_BLAST,MOVE_PROTECT } },
    { SPECIES_RAGING_BOLT,         CUSTOM_SCOUT_RARITY_SR, 2, 0, NATURE_MODEST,  TYPE_FAIRY,    FALSE, { 32,  0,  0, 32,  2,  0 }, { MOVE_THUNDERCLAP,   MOVE_DRACO_METEOR,  MOVE_THUNDERBOLT, MOVE_PROTECT } },
    { SPECIES_URSHIFU_RAPID_STRIKE,CUSTOM_SCOUT_RARITY_SR, 2, 0, NATURE_ADAMANT, TYPE_WATER,    FALSE, {  2, 32,  0,  0,  0, 32 }, { MOVE_SURGING_STRIKES,MOVE_CLOSE_COMBAT, MOVE_AQUA_JET,    MOVE_U_TURN } },
    { SPECIES_URSHIFU_SINGLE_STRIKE,CUSTOM_SCOUT_RARITY_SR,2, 0, NATURE_JOLLY,   TYPE_DARK,     FALSE, {  2, 32,  0,  0,  0, 32 }, { MOVE_WICKED_BLOW,   MOVE_CLOSE_COMBAT,  MOVE_SUCKER_PUNCH,MOVE_PROTECT } },
    { SPECIES_CHIEN_PAO,           CUSTOM_SCOUT_RARITY_SR, 2, 0, NATURE_JOLLY,   TYPE_GHOST,    FALSE, {  2, 32,  0,  0,  0, 32 }, { MOVE_ICICLE_CRASH,  MOVE_SUCKER_PUNCH,  MOVE_SACRED_SWORD,MOVE_PROTECT } },
    { SPECIES_CHI_YU,              CUSTOM_SCOUT_RARITY_SR, 2, 0, NATURE_TIMID,   TYPE_GHOST,    FALSE, {  2,  0,  0, 32,  0, 32 }, { MOVE_HEAT_WAVE,     MOVE_DARK_PULSE,    MOVE_OVERHEAT,    MOVE_SNARL } },
    { SPECIES_OGERPON_TEAL,        CUSTOM_SCOUT_RARITY_SR, 2, 0, NATURE_JOLLY,   TYPE_GRASS,    FALSE, {  2, 32,  0,  0,  0, 32 }, { MOVE_IVY_CUDGEL,    MOVE_HORN_LEECH,    MOVE_FOLLOW_ME,   MOVE_SPIKY_SHIELD } },
    { SPECIES_LANDORUS_THERIAN,    CUSTOM_SCOUT_RARITY_SR, 2, 0, NATURE_ADAMANT, TYPE_FLYING,   FALSE, {  2, 32,  0,  0,  0, 32 }, { MOVE_EARTHQUAKE,    MOVE_ROCK_SLIDE,    MOVE_U_TURN,      MOVE_EARTH_POWER } },
    { SPECIES_TORNADUS_INCARNATE,  CUSTOM_SCOUT_RARITY_SR, 2, 0, NATURE_TIMID,   TYPE_DARK,     FALSE, {  2,  0,  0, 32,  0, 32 }, { MOVE_BLEAKWIND_STORM,MOVE_TAILWIND,     MOVE_TAUNT,       MOVE_PROTECT } },
    { SPECIES_CRESSELIA,           CUSTOM_SCOUT_RARITY_SR, 2, 0, NATURE_SASSY,   TYPE_FAIRY,    TRUE,  { 32,  0, 18,  0, 16,  0 }, { MOVE_TRICK_ROOM,    MOVE_LUNAR_BLESSING,MOVE_ICE_BEAM,    MOVE_HELPING_HAND } },
    { SPECIES_HEATRAN,             CUSTOM_SCOUT_RARITY_SR, 2, 0, NATURE_MODEST,  TYPE_GRASS,    FALSE, { 32,  0,  0, 32,  2,  0 }, { MOVE_HEAT_WAVE,     MOVE_EARTH_POWER,   MOVE_FLASH_CANNON,MOVE_PROTECT } },
    { SPECIES_ZAPDOS,              CUSTOM_SCOUT_RARITY_SR, 2, 0, NATURE_TIMID,   TYPE_ELECTRIC, FALSE, { 32,  0,  0, 32,  2,  0 }, { MOVE_THUNDERBOLT,   MOVE_HURRICANE,     MOVE_TAILWIND,    MOVE_ROOST } },
    { SPECIES_URSALUNA_BLOODMOON,  CUSTOM_SCOUT_RARITY_SR, 2, 0, NATURE_MODEST,  TYPE_NORMAL,   FALSE, { 32,  0,  0, 32,  2,  0 }, { MOVE_BLOOD_MOON,    MOVE_EARTH_POWER,   MOVE_VACUUM_WAVE, MOVE_PROTECT } },

    /* ---- Rarity UR (Tier 3): 21 entries (Restricted Legendaries & Mythicals) ---- */
    { SPECIES_KORAIDON,          CUSTOM_SCOUT_RARITY_UR, 3, 0, NATURE_JOLLY,   TYPE_FIRE,     FALSE, {  2, 32,  0,  0,  0, 32 }, { MOVE_COLLISION_COURSE,MOVE_FLARE_BLITZ,     MOVE_CLOSE_COMBAT,   MOVE_PROTECT } },
    { SPECIES_MIRAIDON,          CUSTOM_SCOUT_RARITY_UR, 3, 0, NATURE_TIMID,   TYPE_ELECTRIC, FALSE, {  2,  0,  0, 32,  0, 32 }, { MOVE_ELECTRO_DRIFT,   MOVE_DRACO_METEOR,    MOVE_VOLT_SWITCH,    MOVE_DAZZLING_GLEAM } },
    { SPECIES_CALYREX_SHADOW,    CUSTOM_SCOUT_RARITY_UR, 3, 0, NATURE_TIMID,   TYPE_GHOST,    FALSE, {  2,  0,  0, 32,  0, 32 }, { MOVE_ASTRAL_BARRAGE,  MOVE_PSYSHOCK,        MOVE_NASTY_PLOT,     MOVE_PROTECT } },
    { SPECIES_CALYREX_ICE,       CUSTOM_SCOUT_RARITY_UR, 3, 0, NATURE_BRAVE,   TYPE_FIRE,     TRUE,  { 32, 32,  0,  0,  2,  0 }, { MOVE_GLACIAL_LANCE,   MOVE_HIGH_HORSEPOWER, MOVE_TRICK_ROOM,     MOVE_PROTECT } },
    { SPECIES_ZACIAN,            CUSTOM_SCOUT_RARITY_UR, 3, 0, NATURE_JOLLY,   TYPE_FAIRY,    FALSE, {  2, 32,  0,  0,  0, 32 }, { MOVE_IRON_HEAD,       MOVE_PLAY_ROUGH,      MOVE_SACRED_SWORD,   MOVE_PROTECT } },
    { SPECIES_ZAMAZENTA,         CUSTOM_SCOUT_RARITY_UR, 3, 0, NATURE_IMPISH,  TYPE_GRASS,    FALSE, { 32,  0, 32,  0,  0,  2 }, { MOVE_BODY_PRESS,      MOVE_HEAVY_SLAM,      MOVE_WIDE_GUARD,     MOVE_PROTECT } },
    { SPECIES_KYOGRE,            CUSTOM_SCOUT_RARITY_UR, 3, 0, NATURE_MODEST,  TYPE_GRASS,    FALSE, {  2,  0,  0, 32,  0, 32 }, { MOVE_WATER_SPOUT,     MOVE_ORIGIN_PULSE,    MOVE_ICE_BEAM,       MOVE_PROTECT } },
    { SPECIES_GROUDON,           CUSTOM_SCOUT_RARITY_UR, 3, 0, NATURE_ADAMANT, TYPE_FIRE,     FALSE, { 32, 32,  0,  0,  0,  2 }, { MOVE_PRECIPICE_BLADES,MOVE_HEAT_CRASH,      MOVE_ROCK_SLIDE,     MOVE_PROTECT } },
    { SPECIES_RAYQUAZA,          CUSTOM_SCOUT_RARITY_UR, 3, 0, NATURE_JOLLY,   TYPE_NORMAL,   FALSE, {  2, 32,  0,  0,  0, 32 }, { MOVE_DRAGON_ASCENT,   MOVE_EXTREME_SPEED,   MOVE_V_CREATE,       MOVE_PROTECT } },
    { SPECIES_NECROZMA_DUSK_MANE,CUSTOM_SCOUT_RARITY_UR, 3, 0, NATURE_JOLLY,   TYPE_STEEL,    FALSE, {  2, 32,  0,  0,  0, 32 }, { MOVE_PHOTON_GEYSER,   MOVE_SUNSTEEL_STRIKE, MOVE_EARTHQUAKE,     MOVE_PROTECT } },
    { SPECIES_LUNALA,            CUSTOM_SCOUT_RARITY_UR, 3, 0, NATURE_MODEST,  TYPE_FAIRY,    FALSE, { 32,  0,  0, 32,  2,  0 }, { MOVE_MOONGEIST_BEAM,  MOVE_DAZZLING_GLEAM,  MOVE_WIDE_GUARD,     MOVE_TRICK_ROOM } },
    { SPECIES_TERAPAGOS,         CUSTOM_SCOUT_RARITY_UR, 3, 0, NATURE_MODEST,  TYPE_STELLAR,  FALSE, { 32,  0,  0, 32,  2,  0 }, { MOVE_TERA_STARSTORM,  MOVE_EARTH_POWER,     MOVE_CALM_MIND,      MOVE_PROTECT } },
    { SPECIES_XERNEAS,           CUSTOM_SCOUT_RARITY_UR, 3, 0, NATURE_MODEST,  TYPE_FAIRY,    FALSE, { 32,  0,  0, 32,  2,  0 }, { MOVE_GEOMANCY,        MOVE_MOONBLAST,       MOVE_DAZZLING_GLEAM, MOVE_PROTECT } },
    { SPECIES_YVELTAL,           CUSTOM_SCOUT_RARITY_UR, 3, 0, NATURE_TIMID,   TYPE_DARK,     FALSE, {  2,  0,  0, 32,  0, 32 }, { MOVE_OBLIVION_WING,   MOVE_DARK_PULSE,      MOVE_SNARL,          MOVE_PROTECT } },
    { SPECIES_MEWTWO,            CUSTOM_SCOUT_RARITY_UR, 3, 0, NATURE_TIMID,   TYPE_PSYCHIC,  FALSE, {  2,  0,  0, 32,  0, 32 }, { MOVE_PSYSTRIKE,       MOVE_ICE_BEAM,        MOVE_AURA_SPHERE,    MOVE_PROTECT } },
    { SPECIES_LUGIA,             CUSTOM_SCOUT_RARITY_UR, 3, 2, NATURE_BOLD,    TYPE_FAIRY,    FALSE, { 32,  0, 20,  0, 14,  0 }, { MOVE_AEROBLAST,       MOVE_EARTH_POWER,     MOVE_CALM_MIND,      MOVE_RECOVER } },
    { SPECIES_ETERNATUS,         CUSTOM_SCOUT_RARITY_UR, 3, 0, NATURE_TIMID,   TYPE_POISON,   FALSE, {  2,  0,  0, 32,  0, 32 }, { MOVE_DYNAMAX_CANNON,  MOVE_SLUDGE_BOMB,     MOVE_FLAMETHROWER,   MOVE_PROTECT } },
    { SPECIES_ARCEUS_NORMAL,     CUSTOM_SCOUT_RARITY_UR, 3, 0, NATURE_MODEST,  TYPE_NORMAL,   FALSE, { 32,  0,  0, 32,  2,  0 }, { MOVE_JUDGMENT,        MOVE_EARTH_POWER,     MOVE_RECOVER,        MOVE_PROTECT } },
    { SPECIES_MAGEARNA,          CUSTOM_SCOUT_RARITY_UR, 3, 0, NATURE_QUIET,   TYPE_FAIRY,    TRUE,  { 32,  0,  2, 32,  0,  0 }, { MOVE_FLEUR_CANNON,    MOVE_FLASH_CANNON,    MOVE_TRICK_ROOM,     MOVE_PROTECT } },
    { SPECIES_MARSHADOW,         CUSTOM_SCOUT_RARITY_UR, 3, 0, NATURE_JOLLY,   TYPE_GHOST,    FALSE, {  2, 32,  0,  0,  0, 32 }, { MOVE_SPECTRAL_THIEF,  MOVE_CLOSE_COMBAT,    MOVE_SHADOW_SNEAK,   MOVE_PROTECT } },
    { SPECIES_DARKRAI,           CUSTOM_SCOUT_RARITY_UR, 3, 0, NATURE_TIMID,   TYPE_DARK,     FALSE, {  2,  0,  0, 32,  0, 32 }, { MOVE_DARK_PULSE,      MOVE_SLUDGE_BOMB,     MOVE_ICY_WIND,       MOVE_PROTECT } },
};

static EWRAM_DATA struct CustomScoutSession sScoutSession = {0};

/* =========================================================================
 * Internal helpers
 * ========================================================================= */

static void ConvertChampionsPointsToVanillaEvs(const u8 points[6], u8 outEvs[6])
{
    u32 i;
    u16 remaining = MAX_TOTAL_EVS;

    // Convert Champions ability points [0..32] (sum <= 66) into legal Vanilla EVs.
    for (i = 0; i < 6; i++)
    {
        u16 ev;
        u8 pt = points[i];

        if (pt > CUSTOM_STATE_EDITOR_MAX_STAT_POINTS)
            pt = CUSTOM_STATE_EDITOR_MAX_STAT_POINTS;

        if (pt == 0)
            ev = 0;
        else if (pt == 1)
            ev = 4;
        else
            ev = (u16)(pt * 8u - 4u);

        if (ev > MAX_PER_STAT_EVS)
            ev = MAX_PER_STAT_EVS;
        if (ev > remaining)
            ev = remaining;

        outEvs[i] = (u8)ev;
        remaining = (u16)(remaining - ev);
    }
}

static bool32 HasCupClearAtLeast(enum CustomColosseumId cupId, u8 minRank)
{
    const struct CustomColosseumCupRecord *rec;

    if (!CustomSave_IsValid() || cupId >= CUSTOM_COLOSSEUM_COUNT)
        return FALSE;

    rec = &gSaveBlock3Ptr->custom.colosseum.cups[cupId];
    return (rec->singlesClearRank >= minRank || rec->doublesClearRank >= minRank) ? TRUE : FALSE;
}

static u8 RollWeightedRarity(const u8 weights[CUSTOM_SCOUT_RARITY_COUNT])
{
    u32 total = 0;
    u32 i;
    u32 roll;
    u32 acc = 0;

    for (i = 0; i < CUSTOM_SCOUT_RARITY_COUNT; i++)
        total += weights[i];

    // Guard zero-weight tables by defaulting to Rarity N.
    if (total == 0)
        return CUSTOM_SCOUT_RARITY_N;

    roll = Random() % total;
    for (i = 0; i < CUSTOM_SCOUT_RARITY_COUNT; i++)
    {
        acc += weights[i];
        if (roll < acc)
            return (u8)i;
    }

    return CUSTOM_SCOUT_RARITY_N;
}

static bool32 IsDexAlreadyPicked(const u16 *pickedDex, u8 pickedCount, u16 dexNum)
{
    u32 i;

    for (i = 0; i < pickedCount; i++)
    {
        if (pickedDex[i] == dexNum)
            return TRUE;
    }

    return FALSE;
}

static bool32 PickUnusedFromRarity(
    const struct CustomScoutEntry *table,
    u16 tableCount,
    u8 targetRarity,
    const u16 *pickedDex,
    u8 pickedCount,
    u16 *outCatalogIndex)
{
    u16 eligibleCount = 0;
    u16 i;
    u16 targetOrdinal;
    u16 seen = 0;

    // Two-pass reservoir-equivalent uniform selection with zero stack array overhead.
    for (i = 0; i < tableCount; i++)
    {
        u16 dexNum;
        if (table[i].rarity != targetRarity)
            continue;
        dexNum = SpeciesToNationalPokedexNum(table[i].species);
        if (IsDexAlreadyPicked(pickedDex, pickedCount, dexNum))
            continue;
        eligibleCount++;
    }

    if (eligibleCount == 0)
        return FALSE;

    targetOrdinal = (u16)(Random() % eligibleCount);
    for (i = 0; i < tableCount; i++)
    {
        u16 dexNum;
        if (table[i].rarity != targetRarity)
            continue;
        dexNum = SpeciesToNationalPokedexNum(table[i].species);
        if (IsDexAlreadyPicked(pickedDex, pickedCount, dexNum))
            continue;
        if (seen == targetOrdinal)
        {
            *outCatalogIndex = i;
            return TRUE;
        }
        seen++;
    }

    return FALSE;
}

static enum CustomScoutGrantDest TranslateGiveResult(u32 giveResult, u8 *outBoxId, u8 *outBoxPos)
{
    if (outBoxId != NULL)
        *outBoxId = 0xFFu;
    if (outBoxPos != NULL)
        *outBoxPos = 0xFFu;

    if (giveResult == MON_GIVEN_TO_PARTY)
        return CUSTOM_SCOUT_DEST_PARTY;

    if (giveResult == MON_GIVEN_TO_PC)
    {
        if (outBoxId != NULL)
            *outBoxId = (u8)gSpecialVar_MonBoxId;
        if (outBoxPos != NULL)
            *outBoxPos = (u8)gSpecialVar_MonBoxPos;
        return CUSTOM_SCOUT_DEST_PC;
    }

    return CUSTOM_SCOUT_DEST_NONE;
}

/* =========================================================================
 * Storage capacity & progression queries
 * ========================================================================= */

u16 CustomScout_CountAvailableStorageSlots(void)
{
    u32 i;
    u32 j;
    u16 count = 0;

    // Count empty Party slots first.
    for (i = 0; i < PARTY_SIZE; i++)
    {
        if (GetMonData(&gParties[B_TRAINER_PLAYER][i], MON_DATA_SPECIES) == SPECIES_NONE)
            count++;
    }

    // Count empty PC Box slots across all boxes when PC storage is available.
    if (gPokemonStoragePtr != NULL)
    {
        for (i = 0; i < TOTAL_BOXES_COUNT; i++)
        {
            for (j = 0; j < IN_BOX_COUNT; j++)
            {
                if (GetBoxMonData(&gPokemonStoragePtr->boxes[i][j], MON_DATA_SPECIES) == SPECIES_NONE)
                    count++;
            }
        }
    }

    return count;
}

bool32 CustomScout_HasAvailableStorageSlot(void)
{
    return (CustomScout_CountAvailableStorageSlots() > 0) ? TRUE : FALSE;
}

u8 CustomScout_GetUnlockedTier(void)
{
    // Sandbox Unlock (bit 11) opens every Scout tier immediately.
    if (CustomEconomy_IsSandboxAllFree())
        return CUSTOM_SCOUT_TIER_COUNT - 1u;

    // Evaluate highest Colosseum progression tier from SaveBlock3 v5 records.
    if (HasCupClearAtLeast(CUSTOM_COLOSSEUM_CASTLE, 1u)
     || HasCupClearAtLeast(CUSTOM_COLOSSEUM_STARVIEW, 1u))
        return 3u;

    if (HasCupClearAtLeast(CUSTOM_COLOSSEUM_SUNSET, 1u)
     || HasCupClearAtLeast(CUSTOM_COLOSSEUM_FACTORY, 1u))
        return 2u;

    if (HasCupClearAtLeast(CUSTOM_COLOSSEUM_GATE, 1u))
        return 1u;

    return 0u;
}

bool32 CustomScout_IsTierUnlocked(u8 tier)
{
    if (tier >= CUSTOM_SCOUT_TIER_COUNT)
        return FALSE;

    return (tier <= CustomScout_GetUnlockedTier()) ? TRUE : FALSE;
}

bool32 CustomScout_HasMasterBonusForTier(u8 tier)
{
    if (tier == 0 || tier >= CUSTOM_SCOUT_TIER_COUNT)
        return FALSE;

    if (CustomEconomy_IsSandboxAllFree())
        return TRUE;

    if (tier == 1u)
    {
        return HasCupClearAtLeast(CUSTOM_COLOSSEUM_GATE, 2u)
            || HasCupClearAtLeast(CUSTOM_COLOSSEUM_SUNSET, 2u)
            || HasCupClearAtLeast(CUSTOM_COLOSSEUM_FACTORY, 2u)
            || HasCupClearAtLeast(CUSTOM_COLOSSEUM_CASTLE, 2u)
            || HasCupClearAtLeast(CUSTOM_COLOSSEUM_STARVIEW, 2u);
    }

    if (tier == 2u)
    {
        return HasCupClearAtLeast(CUSTOM_COLOSSEUM_SUNSET, 2u)
            || HasCupClearAtLeast(CUSTOM_COLOSSEUM_FACTORY, 2u)
            || HasCupClearAtLeast(CUSTOM_COLOSSEUM_CASTLE, 2u)
            || HasCupClearAtLeast(CUSTOM_COLOSSEUM_STARVIEW, 2u);
    }

    return HasCupClearAtLeast(CUSTOM_COLOSSEUM_CASTLE, 2u)
        || HasCupClearAtLeast(CUSTOM_COLOSSEUM_STARVIEW, 2u);
}

const struct CustomScoutTierDef *CustomScout_GetTierDef(u8 tier)
{
    if (tier >= CUSTOM_SCOUT_TIER_COUNT)
        return NULL;

    return &sTierDefs[tier];
}

u32 CustomScout_GetGachaBaseCost(u8 tier)
{
    if (tier >= CUSTOM_SCOUT_TIER_COUNT)
        return 0;

    return CustomEconomy_GetPrices()->gachaCostByTier[tier];
}

u32 CustomScout_GetGachaCost(u8 tier)
{
    if (tier >= CUSTOM_SCOUT_TIER_COUNT)
        return 0;

    return CustomEconomy_GetEffectiveMoneyCost(CUSTOM_ECON_CAT_SCOUT, CustomScout_GetGachaBaseCost(tier));
}

/* =========================================================================
 * Catalog queries & Pokemon materialization
 * ========================================================================= */

u16 CustomScout_GetCatalogCount(void)
{
    return (u16)ARRAY_COUNT(sScoutCatalog);
}

const struct CustomScoutEntry *CustomScout_GetCatalogEntry(u16 catalogIndex)
{
    if (catalogIndex >= ARRAY_COUNT(sScoutCatalog))
        return NULL;

    return &sScoutCatalog[catalogIndex];
}

bool32 CustomScout_IsEntryUnlocked(u16 catalogIndex)
{
    const struct CustomScoutEntry *entry = CustomScout_GetCatalogEntry(catalogIndex);

    if (entry == NULL)
        return FALSE;

    return CustomScout_IsTierUnlocked(entry->requiredTier);
}

u32 CustomScout_GetDirectBaseCost(u16 catalogIndex)
{
    const struct CustomScoutEntry *entry = CustomScout_GetCatalogEntry(catalogIndex);

    if (entry == NULL || entry->rarity >= CUSTOM_SCOUT_RARITY_COUNT)
        return 0;

    return CustomEconomy_GetPrices()->directCostByRarity[entry->rarity];
}

u32 CustomScout_GetDirectCost(u16 catalogIndex)
{
    u32 baseCost = CustomScout_GetDirectBaseCost(catalogIndex);

    if (baseCost == 0)
        return 0;

    return CustomEconomy_GetEffectiveMoneyCost(CUSTOM_ECON_CAT_SCOUT, baseCost);
}

bool32 CustomScout_FindCatalogIndexBySpecies(enum Species species, u16 *outCatalogIndex)
{
    u16 i;

    if (species == SPECIES_NONE || species >= NUM_SPECIES)
        return FALSE;

    for (i = 0; i < ARRAY_COUNT(sScoutCatalog); i++)
    {
        if (sScoutCatalog[i].species == species)
        {
            if (outCatalogIndex != NULL)
                *outCatalogIndex = i;
            return TRUE;
        }
    }

    return FALSE;
}

void CustomScout_BuildMonFromEntry(struct Pokemon *outMon, const struct CustomScoutEntry *entry)
{
    u32 i;
    u8 evs[6];
    u8 val;
    u8 speedIv;
    u8 abilitySlot;
    u8 nature;
    u8 teraType;
    u8 friendship = MAX_FRIENDSHIP;
    u8 ppBonuses = 0;
    u16 heldItem = ITEM_NONE;
    u32 maxHp;

    // Guard invalid output pointer or species specification.
    if (outMon == NULL || entry == NULL || entry->species == SPECIES_NONE || entry->species >= NUM_SPECIES)
        return;

    // Resolve nature first so personality % NUM_NATURES and hiddenNature both match
    // (standard GBA Summary Screen Trainer Memo displays birth nature from personality).
    abilitySlot = (entry->abilitySlot <= 2u) ? entry->abilitySlot : 0u;
    nature = (entry->nature < NUM_NATURES) ? entry->nature : NATURE_HARDY;
    teraType = (entry->teraType < NUMBER_OF_MON_TYPES) ? entry->teraType : TYPE_NONE;

    // Build Lv50 6V base Pokemon with fresh random personality matching the target nature.
    CreateMonWithIVs(
        outMon,
        entry->species,
        50u,
        (((Random32() & 0x7FFFFFFFu) / NUM_NATURES) * NUM_NATURES) + nature,
        OTID_STRUCT_PLAYER_ID,
        MAX_PER_STAT_IVS);
    if (entry->ivSpeedZero)
    {
        speedIv = 0;
        SetMonData(outMon, MON_DATA_SPEED_IV, &speedIv);
    }

    // Apply ability slot, hidden nature, Tera type, friendship, and ITEM_NONE (no free BP items).
    SetMonData(outMon, MON_DATA_ABILITY_NUM, &abilitySlot);
    SetMonData(outMon, MON_DATA_HIDDEN_NATURE, &nature);
    SetMonData(outMon, MON_DATA_TERA_TYPE, &teraType);
    SetMonData(outMon, MON_DATA_HELD_ITEM, &heldItem);
    SetMonData(outMon, MON_DATA_FRIENDSHIP, &friendship);

    // Populate EVs/ability points matching active Champions vs Vanilla stat rules.
    if (CustomStateEditor_IsChampionsEvMode())
    {
        u16 total = 0;
        for (i = 0; i < 6; i++)
        {
            u8 pt = entry->points[i];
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
        ConvertChampionsPointsToVanillaEvs(entry->points, evs);
    }

    // Write EVs in UI order [HP, Atk, Def, SpA, SpD, Spe] onto engine stat fields.
    val = evs[0]; SetMonData(outMon, MON_DATA_HP_EV, &val);
    val = evs[1]; SetMonData(outMon, MON_DATA_ATK_EV, &val);
    val = evs[2]; SetMonData(outMon, MON_DATA_DEF_EV, &val);
    val = evs[3]; SetMonData(outMon, MON_DATA_SPATK_EV, &val);
    val = evs[4]; SetMonData(outMon, MON_DATA_SPDEF_EV, &val);
    val = evs[5]; SetMonData(outMon, MON_DATA_SPEED_EV, &val);

    // Assign moves with base PP (ppBonuses == 0 so HPT4 PP Max upgrades retain BP value).
    SetMonData(outMon, MON_DATA_PP_BONUSES, &ppBonuses);
    for (i = 0; i < MAX_MON_MOVES; i++)
    {
        enum Move move = entry->moves[i];
        SetMonMoveSlot(outMon, move, i);
    }

    // Recalculate Lv50 stats and set HP to full.
    CalculateMonStats(outMon);
    maxHp = GetMonData(outMon, MON_DATA_MAX_HP);
    SetMonData(outMon, MON_DATA_HP, &maxHp);
}

u8 CustomScout_DrawCandidatesFromTable(
    const struct CustomScoutEntry *table,
    u16 tableCount,
    const u8 weights[CUSTOM_SCOUT_RARITY_COUNT],
    u8 requestedCount,
    u16 *outCatalogIndices,
    u8 *outRarities)
{
    u16 pickedDex[CUSTOM_SCOUT_GACHA_CANDIDATE_COUNT];
    u8 drawn = 0;

    // Guard invalid inputs and clamp draw count to supported maximum.
    if (table == NULL || tableCount == 0 || weights == NULL || outCatalogIndices == NULL || requestedCount == 0)
        return 0;
    if (requestedCount > CUSTOM_SCOUT_GACHA_CANDIDATE_COUNT)
        requestedCount = CUSTOM_SCOUT_GACHA_CANDIDATE_COUNT;

    // Draw distinct-dex candidates one by one with 1-tier-down rarity fallback.
    while (drawn < requestedCount)
    {
        u8 rolledRarity = RollWeightedRarity(weights);
        u16 chosenIdx = 0;
        bool32 found = FALSE;
        s32 r;

        // First try rolled rarity, then fall back 1 rarity tier down toward N.
        for (r = (s32)rolledRarity; r >= 0; r--)
        {
            if (PickUnusedFromRarity(table, tableCount, (u8)r, pickedDex, drawn, &chosenIdx))
            {
                found = TRUE;
                break;
            }
        }

        // Defensive upward fallback only if all rarities <= rolledRarity were exhausted.
        if (!found)
        {
            for (r = (s32)rolledRarity + 1; r < (s32)CUSTOM_SCOUT_RARITY_COUNT; r++)
            {
                if (PickUnusedFromRarity(table, tableCount, (u8)r, pickedDex, drawn, &chosenIdx))
                {
                    found = TRUE;
                    break;
                }
            }
        }

        if (!found)
            break;

        pickedDex[drawn] = SpeciesToNationalPokedexNum(table[chosenIdx].species);
        outCatalogIndices[drawn] = chosenIdx;
        if (outRarities != NULL)
            outRarities[drawn] = table[chosenIdx].rarity;
        drawn++;
    }

    return drawn;
}

/* =========================================================================
 * Gacha session lifecycle & Direct Scout purchase
 * ========================================================================= */

enum CustomScoutResult CustomScout_StartGacha(u8 tier)
{
    const struct CustomScoutTierDef *tierDef;
    const u8 *activeWeights;
    u16 drawnIndices[CUSTOM_SCOUT_GACHA_CANDIDATE_COUNT];
    u8 drawnRarities[CUSTOM_SCOUT_GACHA_CANDIDATE_COUNT];
    u32 baseCost;
    u32 paidMoney = 0;
    u8 drawn;
    u32 i;

    // Validate tier index and progression unlock.
    tierDef = CustomScout_GetTierDef(tier);
    if (tierDef == NULL)
        return CUSTOM_SCOUT_ERR_INVALID_ARG;
    if (!CustomScout_IsTierUnlocked(tier))
        return CUSTOM_SCOUT_ERR_TIER_LOCKED;

    // Safety guard: refuse before charging Money when Party + PC storage is full.
    if (!CustomScout_HasAvailableStorageSlot())
        return CUSTOM_SCOUT_ERR_STORAGE_FULL;

    // Pre-draw candidates before charging Money so a pool failure never consumes currency.
    activeWeights = CustomScout_HasMasterBonusForTier(tier) ? tierDef->masterWeights : tierDef->weights;
    drawn = CustomScout_DrawCandidatesFromTable(
        sScoutCatalog,
        (u16)ARRAY_COUNT(sScoutCatalog),
        activeWeights,
        CUSTOM_SCOUT_GACHA_CANDIDATE_COUNT,
        drawnIndices,
        drawnRarities);
    if (drawn < CUSTOM_SCOUT_GACHA_CANDIDATE_COUNT)
        return CUSTOM_SCOUT_ERR_POOL_EMPTY;

    // Charge Money atomically (respects Scout free flag & Sandbox Unlock).
    baseCost = CustomScout_GetGachaBaseCost(tier);
    if (!CustomEconomy_TrySpendMoney(CUSTOM_ECON_CAT_SCOUT, baseCost, &paidMoney))
        return CUSTOM_SCOUT_ERR_INSUFFICIENT_MONEY;

    // Populate persistent static EWRAM session with all 9 materialized Lv50 Pokemon.
    memset(&sScoutSession, 0, sizeof(sScoutSession));
    sScoutSession.active = TRUE;
    sScoutSession.claimed = FALSE;
    sScoutSession.tier = tier;
    sScoutSession.cursor = 0;
    sScoutSession.claimedIndex = 0xFFu;
    sScoutSession.grantDest = CUSTOM_SCOUT_DEST_NONE;
    sScoutSession.grantBoxId = 0xFFu;
    sScoutSession.grantBoxPos = 0xFFu;
    sScoutSession.paidMoney = paidMoney;

    for (i = 0; i < CUSTOM_SCOUT_GACHA_CANDIDATE_COUNT; i++)
    {
        sScoutSession.catalogIndices[i] = drawnIndices[i];
        sScoutSession.rarities[i] = drawnRarities[i];
        CustomScout_BuildMonFromEntry(&sScoutSession.candidates[i], &sScoutCatalog[drawnIndices[i]]);
    }

    return CUSTOM_SCOUT_OK;
}

const struct CustomScoutSession *CustomScout_GetSession(void)
{
    return &sScoutSession;
}

struct Pokemon *CustomScout_GetSessionCandidatesMutable(void)
{
    if (!sScoutSession.active)
        return NULL;

    return sScoutSession.candidates;
}

void CustomScout_SetSessionCursor(u8 cursor)
{
    if (!sScoutSession.active || cursor >= CUSTOM_SCOUT_GACHA_CANDIDATE_COUNT)
        return;

    sScoutSession.cursor = cursor;
}

enum CustomScoutResult CustomScout_ClaimGachaCandidate(
    u8 candidateIndex,
    enum CustomScoutGrantDest *outDest,
    u8 *outBoxId,
    u8 *outBoxPos)
{
    struct Pokemon monCopy;
    u32 giveResult;
    enum CustomScoutGrantDest dest;
    u8 boxId = 0xFFu;
    u8 boxPos = 0xFFu;

    if (outDest != NULL)
        *outDest = CUSTOM_SCOUT_DEST_NONE;
    if (outBoxId != NULL)
        *outBoxId = 0xFFu;
    if (outBoxPos != NULL)
        *outBoxPos = 0xFFu;

    // Validate session state and chosen slot index.
    if (!sScoutSession.active)
        return CUSTOM_SCOUT_ERR_NO_SESSION;
    if (sScoutSession.claimed)
        return CUSTOM_SCOUT_ERR_ALREADY_CLAIMED;
    if (candidateIndex >= CUSTOM_SCOUT_GACHA_CANDIDATE_COUNT)
        return CUSTOM_SCOUT_ERR_INVALID_ARG;

    // Re-check Party + PC availability right before granting.
    if (!CustomScout_HasAvailableStorageSlot())
        return CUSTOM_SCOUT_ERR_STORAGE_FULL;

    // Grant chosen candidate to Party (or PC if Party is full) and update Pokedex.
    monCopy = sScoutSession.candidates[candidateIndex];
    giveResult = GiveScriptedMonToPlayer(&monCopy, PARTY_SIZE);
    dest = TranslateGiveResult(giveResult, &boxId, &boxPos);
    if (dest == CUSTOM_SCOUT_DEST_NONE)
        return CUSTOM_SCOUT_ERR_STORAGE_FULL;

    sScoutSession.claimed = TRUE;
    sScoutSession.claimedIndex = candidateIndex;
    sScoutSession.grantDest = (u8)dest;
    sScoutSession.grantBoxId = boxId;
    sScoutSession.grantBoxPos = boxPos;

    if (outDest != NULL)
        *outDest = dest;
    if (outBoxId != NULL)
        *outBoxId = boxId;
    if (outBoxPos != NULL)
        *outBoxPos = boxPos;

#if CUSTOM_QUEST
    CustomQuest_IncrementCounter(CUSTOM_QUEST_CTR_SCOUT_COUNT, 1);
    CustomQuest_EvaluateAndNotify();
#endif

    return CUSTOM_SCOUT_OK;
}

void CustomScout_DiscardSession(void)
{
    memset(&sScoutSession, 0, sizeof(sScoutSession));
}

enum CustomScoutResult CustomScout_PurchaseDirect(
    u16 catalogIndex,
    enum CustomScoutGrantDest *outDest,
    u8 *outBoxId,
    u8 *outBoxPos,
    u32 *outPaid)
{
    const struct CustomScoutEntry *entry;
    struct Pokemon mon;
    u32 baseCost;
    u32 paidMoney = 0;
    u32 giveResult;
    enum CustomScoutGrantDest dest;
    u8 boxId = 0xFFu;
    u8 boxPos = 0xFFu;

    if (outDest != NULL)
        *outDest = CUSTOM_SCOUT_DEST_NONE;
    if (outBoxId != NULL)
        *outBoxId = 0xFFu;
    if (outBoxPos != NULL)
        *outBoxPos = 0xFFu;
    if (outPaid != NULL)
        *outPaid = 0;

    // Validate catalog index and progression unlock.
    entry = CustomScout_GetCatalogEntry(catalogIndex);
    if (entry == NULL)
        return CUSTOM_SCOUT_ERR_INVALID_ARG;
    if (!CustomScout_IsEntryUnlocked(catalogIndex))
        return CUSTOM_SCOUT_ERR_TIER_LOCKED;

    // Safety guard: refuse before charging Money when Party + PC storage is full.
    if (!CustomScout_HasAvailableStorageSlot())
        return CUSTOM_SCOUT_ERR_STORAGE_FULL;

    // Charge Money atomically (respects Scout free flag & Sandbox Unlock).
    baseCost = CustomScout_GetDirectBaseCost(catalogIndex);
    if (!CustomEconomy_TrySpendMoney(CUSTOM_ECON_CAT_SCOUT, baseCost, &paidMoney))
        return CUSTOM_SCOUT_ERR_INSUFFICIENT_MONEY;

    // Materialize and grant the Lv50 Pokemon; refund defensively on unexpected failure.
    CustomScout_BuildMonFromEntry(&mon, entry);
    giveResult = GiveScriptedMonToPlayer(&mon, PARTY_SIZE);
    dest = TranslateGiveResult(giveResult, &boxId, &boxPos);
    if (dest == CUSTOM_SCOUT_DEST_NONE)
    {
        if (paidMoney > 0)
            CustomEconomy_AddMoney(paidMoney);
        return CUSTOM_SCOUT_ERR_STORAGE_FULL;
    }

    if (outDest != NULL)
        *outDest = dest;
    if (outBoxId != NULL)
        *outBoxId = boxId;
    if (outBoxPos != NULL)
        *outBoxPos = boxPos;
    if (outPaid != NULL)
        *outPaid = paidMoney;

#if CUSTOM_QUEST
    CustomQuest_IncrementCounter(CUSTOM_QUEST_CTR_SCOUT_COUNT, 1);
    CustomQuest_EvaluateAndNotify();
#endif

    return CUSTOM_SCOUT_OK;
}

#endif // CUSTOM_SCOUT

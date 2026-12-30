#include "global.h"
#include "test_runner.h"
#include "custom/colosseum.h"
#include "custom/colosseum_bg.h"

#if CUSTOM_COLOSSEUM

/*
 * Dedicated GBA battle background assets for the 5 Poketopia Colosseum cups.
 * Normal rounds (Battles 1-6) and Leader rounds (Battle 7) share tiles.png and
 * map.bin per cup and switch only the 48-color JASC palette (palette.pal vs
 * leader.pal), keeping ROM footprint compact and bank 4 free for BattleIntroSlide3.
 */

static const u32 sColosseumBgTiles_Gate[] = INCGFX_U32("graphics/battle_environment/custom_colosseum_gate/tiles.png", ".4bpp.smol");
static const u32 sColosseumBgTilemap_Gate[] = INCGFX_U32("graphics/battle_environment/custom_colosseum_gate/map.bin", ".smolTM");
static const u16 sColosseumBgPal_Gate[] = INCGFX_U16("graphics/battle_environment/custom_colosseum_gate/palette.pal", ".gbapal");
static const u16 sColosseumBgPal_GateLeader[] = INCGFX_U16("graphics/battle_environment/custom_colosseum_gate/leader.pal", ".gbapal");

static const u32 sColosseumBgTiles_Sunset[] = INCGFX_U32("graphics/battle_environment/custom_colosseum_sunset/tiles.png", ".4bpp.smol");
static const u32 sColosseumBgTilemap_Sunset[] = INCGFX_U32("graphics/battle_environment/custom_colosseum_sunset/map.bin", ".smolTM");
static const u16 sColosseumBgPal_Sunset[] = INCGFX_U16("graphics/battle_environment/custom_colosseum_sunset/palette.pal", ".gbapal");
static const u16 sColosseumBgPal_SunsetLeader[] = INCGFX_U16("graphics/battle_environment/custom_colosseum_sunset/leader.pal", ".gbapal");

static const u32 sColosseumBgTiles_Factory[] = INCGFX_U32("graphics/battle_environment/custom_colosseum_factory/tiles.png", ".4bpp.smol");
static const u32 sColosseumBgTilemap_Factory[] = INCGFX_U32("graphics/battle_environment/custom_colosseum_factory/map.bin", ".smolTM");
static const u16 sColosseumBgPal_Factory[] = INCGFX_U16("graphics/battle_environment/custom_colosseum_factory/palette.pal", ".gbapal");
static const u16 sColosseumBgPal_FactoryLeader[] = INCGFX_U16("graphics/battle_environment/custom_colosseum_factory/leader.pal", ".gbapal");

static const u32 sColosseumBgTiles_Castle[] = INCGFX_U32("graphics/battle_environment/custom_colosseum_castle/tiles.png", ".4bpp.smol");
static const u32 sColosseumBgTilemap_Castle[] = INCGFX_U32("graphics/battle_environment/custom_colosseum_castle/map.bin", ".smolTM");
static const u16 sColosseumBgPal_Castle[] = INCGFX_U16("graphics/battle_environment/custom_colosseum_castle/palette.pal", ".gbapal");
static const u16 sColosseumBgPal_CastleLeader[] = INCGFX_U16("graphics/battle_environment/custom_colosseum_castle/leader.pal", ".gbapal");

static const u32 sColosseumBgTiles_Starview[] = INCGFX_U32("graphics/battle_environment/custom_colosseum_starview/tiles.png", ".4bpp.smol");
static const u32 sColosseumBgTilemap_Starview[] = INCGFX_U32("graphics/battle_environment/custom_colosseum_starview/map.bin", ".smolTM");
static const u16 sColosseumBgPal_Starview[] = INCGFX_U16("graphics/battle_environment/custom_colosseum_starview/palette.pal", ".gbapal");
static const u16 sColosseumBgPal_StarviewLeader[] = INCGFX_U16("graphics/battle_environment/custom_colosseum_starview/leader.pal", ".gbapal");

static const u32 sColosseumBgTiles_Reverse[] = INCGFX_U32("graphics/battle_environment/custom_colosseum_reverse/tiles.png", ".4bpp.smol");
static const u32 sColosseumBgTilemap_Reverse[] = INCGFX_U32("graphics/battle_environment/custom_colosseum_reverse/map.bin", ".smolTM");
static const u16 sColosseumBgPal_Reverse[] = INCGFX_U16("graphics/battle_environment/custom_colosseum_reverse/palette.pal", ".gbapal");
static const u16 sColosseumBgPal_ReverseLeader[] = INCGFX_U16("graphics/battle_environment/custom_colosseum_reverse/leader.pal", ".gbapal");

static const u32 sColosseumBgTiles_Survival[] = INCGFX_U32("graphics/battle_environment/custom_colosseum_survival/tiles.png", ".4bpp.smol");
static const u32 sColosseumBgTilemap_Survival[] = INCGFX_U32("graphics/battle_environment/custom_colosseum_survival/map.bin", ".smolTM");
static const u16 sColosseumBgPal_Survival[] = INCGFX_U16("graphics/battle_environment/custom_colosseum_survival/palette.pal", ".gbapal");
static const u16 sColosseumBgPal_SurvivalLeader[] = INCGFX_U16("graphics/battle_environment/custom_colosseum_survival/leader.pal", ".gbapal");

static const u32 sColosseumBgTiles_Neon[] = INCGFX_U32("graphics/battle_environment/custom_colosseum_neon/tiles.png", ".4bpp.smol");
static const u32 sColosseumBgTilemap_Neon[] = INCGFX_U32("graphics/battle_environment/custom_colosseum_neon/map.bin", ".smolTM");
static const u16 sColosseumBgPal_Neon[] = INCGFX_U16("graphics/battle_environment/custom_colosseum_neon/palette.pal", ".gbapal");
static const u16 sColosseumBgPal_NeonLeader[] = INCGFX_U16("graphics/battle_environment/custom_colosseum_neon/leader.pal", ".gbapal");

static const u32 sColosseumBgTiles_Prism[] = INCGFX_U32("graphics/battle_environment/custom_colosseum_prism/tiles.png", ".4bpp.smol");
static const u32 sColosseumBgTilemap_Prism[] = INCGFX_U32("graphics/battle_environment/custom_colosseum_prism/map.bin", ".smolTM");
static const u16 sColosseumBgPal_Prism[] = INCGFX_U16("graphics/battle_environment/custom_colosseum_prism/palette.pal", ".gbapal");
static const u16 sColosseumBgPal_PrismLeader[] = INCGFX_U16("graphics/battle_environment/custom_colosseum_prism/leader.pal", ".gbapal");

/*
 * Index [cup][0] = Regular round (Battles 1-6); [cup][1] = Leader round (Battle 7).
 */
static const struct CustomColosseumBattleBg sColosseumBattleBgs[CUSTOM_COLOSSEUM_COUNT][2] =
{
    [CUSTOM_COLOSSEUM_GATE] = {
        {
            .tileset = sColosseumBgTiles_Gate,
            .tilemap = sColosseumBgTilemap_Gate,
            .palette = sColosseumBgPal_Gate,
        },
        {
            .tileset = sColosseumBgTiles_Gate,
            .tilemap = sColosseumBgTilemap_Gate,
            .palette = sColosseumBgPal_GateLeader,
        },
    },
    [CUSTOM_COLOSSEUM_SUNSET] = {
        {
            .tileset = sColosseumBgTiles_Sunset,
            .tilemap = sColosseumBgTilemap_Sunset,
            .palette = sColosseumBgPal_Sunset,
        },
        {
            .tileset = sColosseumBgTiles_Sunset,
            .tilemap = sColosseumBgTilemap_Sunset,
            .palette = sColosseumBgPal_SunsetLeader,
        },
    },
    [CUSTOM_COLOSSEUM_FACTORY] = {
        {
            .tileset = sColosseumBgTiles_Factory,
            .tilemap = sColosseumBgTilemap_Factory,
            .palette = sColosseumBgPal_Factory,
        },
        {
            .tileset = sColosseumBgTiles_Factory,
            .tilemap = sColosseumBgTilemap_Factory,
            .palette = sColosseumBgPal_FactoryLeader,
        },
    },
    [CUSTOM_COLOSSEUM_CASTLE] = {
        {
            .tileset = sColosseumBgTiles_Castle,
            .tilemap = sColosseumBgTilemap_Castle,
            .palette = sColosseumBgPal_Castle,
        },
        {
            .tileset = sColosseumBgTiles_Castle,
            .tilemap = sColosseumBgTilemap_Castle,
            .palette = sColosseumBgPal_CastleLeader,
        },
    },
    [CUSTOM_COLOSSEUM_STARVIEW] = {
        {
            .tileset = sColosseumBgTiles_Starview,
            .tilemap = sColosseumBgTilemap_Starview,
            .palette = sColosseumBgPal_Starview,
        },
        {
            .tileset = sColosseumBgTiles_Starview,
            .tilemap = sColosseumBgTilemap_Starview,
            .palette = sColosseumBgPal_StarviewLeader,
        },
    },
    [CUSTOM_COLOSSEUM_REVERSE] = {
        {
            .tileset = sColosseumBgTiles_Reverse,
            .tilemap = sColosseumBgTilemap_Reverse,
            .palette = sColosseumBgPal_Reverse,
        },
        {
            .tileset = sColosseumBgTiles_Reverse,
            .tilemap = sColosseumBgTilemap_Reverse,
            .palette = sColosseumBgPal_ReverseLeader,
        },
    },
    [CUSTOM_COLOSSEUM_SURVIVAL] = {
        {
            .tileset = sColosseumBgTiles_Survival,
            .tilemap = sColosseumBgTilemap_Survival,
            .palette = sColosseumBgPal_Survival,
        },
        {
            .tileset = sColosseumBgTiles_Survival,
            .tilemap = sColosseumBgTilemap_Survival,
            .palette = sColosseumBgPal_SurvivalLeader,
        },
    },
    [CUSTOM_COLOSSEUM_NEON] = {
        {
            .tileset = sColosseumBgTiles_Neon,
            .tilemap = sColosseumBgTilemap_Neon,
            .palette = sColosseumBgPal_Neon,
        },
        {
            .tileset = sColosseumBgTiles_Neon,
            .tilemap = sColosseumBgTilemap_Neon,
            .palette = sColosseumBgPal_NeonLeader,
        },
    },
    [CUSTOM_COLOSSEUM_PRISM] = {
        {
            .tileset = sColosseumBgTiles_Prism,
            .tilemap = sColosseumBgTilemap_Prism,
            .palette = sColosseumBgPal_Prism,
        },
        {
            .tileset = sColosseumBgTiles_Prism,
            .tilemap = sColosseumBgTilemap_Prism,
            .palette = sColosseumBgPal_PrismLeader,
        },
    },
};

const struct CustomColosseumBattleBg *CustomColosseumBg_GetForCup(
    enum CustomColosseumId colosseumId,
    bool32 isLeader)
{
    // Out-of-range cup guard: return NULL so callers can fall back cleanly.
    if (colosseumId >= CUSTOM_COLOSSEUM_COUNT)
        return NULL;

    // Return immutable normal [0] or leader [1] descriptor.
    return &sColosseumBattleBgs[colosseumId][isLeader ? 1 : 0];
}

const struct CustomColosseumBattleBg *CustomColosseumBg_GetActive(void)
{
    const struct CustomColosseumRunState *run;
    bool32 isLeader;

    // Respect explicit battle test environment overrides before Colosseum overrides.
    if (TestRunner_Battle_GetForcedEnvironment())
        return NULL;

    // Outside an active Colosseum battle context, use vanilla battle environments.
    if (!CustomColosseum_IsBattleActive())
        return NULL;

    // Resolve cup and round index from EWRAM run state.
    run = CustomColosseum_GetRunState();
    if (run == NULL || run->colosseumId >= CUSTOM_COLOSSEUM_COUNT)
        return NULL;

    // Battle 7 (index == CUSTOM_COLOSSEUM_LEADER_BATTLE_INDEX) selects the Leader palette.
    isLeader = (run->battleIndex >= CUSTOM_COLOSSEUM_LEADER_BATTLE_INDEX);

    return CustomColosseumBg_GetForCup((enum CustomColosseumId)run->colosseumId, isLeader);
}

#else

const struct CustomColosseumBattleBg *CustomColosseumBg_GetForCup(
    enum CustomColosseumId colosseumId,
    bool32 isLeader)
{
    return NULL;
}

const struct CustomColosseumBattleBg *CustomColosseumBg_GetActive(void)
{
    return NULL;
}

#endif // CUSTOM_COLOSSEUM

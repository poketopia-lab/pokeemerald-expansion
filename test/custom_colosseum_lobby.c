#include "global.h"
#include "event_data.h"
#include "event_object_movement.h"
#include "overworld.h"
#include "pokemon.h"
#include "pokemon_storage_system.h"
#include "safari_zone.h"
#include "string_util.h"
#include "constants/map_groups.h"
#include "constants/map_types.h"
#include "constants/maps.h"
#include "custom/colosseum.h"
#include "custom/colosseum_lobby.h"
#include "custom/colosseum_ui.h"
#include "custom/mgba_ext.h"
#include "custom/move_editor_ui.h"
#include "custom/save_data.h"
#include "custom/state_editor_ui.h"
#include "custom/team_editor.h"
#include "test/test.h"

#if CUSTOM_COLOSSEUM

/*
 * Helper to stage a synthetic player location and map header in SaveBlock1
 * for deterministic PoketopiaLobby guard and dynamic-warp unit tests.
 */
static void SetTestMapLocation(s8 mapGroup, s8 mapNum, s16 x, s16 y)
{
    gSaveBlock1Ptr->location.mapGroup = mapGroup;
    gSaveBlock1Ptr->location.mapNum = mapNum;
    gSaveBlock1Ptr->pos.x = x;
    gSaveBlock1Ptr->pos.y = y;
    gMapHeader = *Overworld_GetMapHeaderByGroupAndId(mapGroup, mapNum);
}

TEST("CustomColosseumLobby allows normal maps and blocks lobby, restricted rooms, and Safari Zone")
{
    struct WarpData savedLoc = gSaveBlock1Ptr->location;
    struct Coords16 savedPos = gSaveBlock1Ptr->pos;
    struct MapHeader savedHeader = gMapHeader;
    bool32 savedSafari = GetSafariZoneFlag();

    ResetSafariZoneFlag();

    // Early-game town and Pokemon Center 1F hubs must allow entry.
    SetTestMapLocation(MAP_GROUP(MAP_LITTLEROOT_TOWN), MAP_NUM(MAP_LITTLEROOT_TOWN), 11, 17);
    EXPECT(!CustomColosseumLobby_IsInLobby());
    EXPECT(CustomColosseumLobby_CanEnterFromCurrentMap());

    SetTestMapLocation(MAP_GROUP(MAP_OLDALE_TOWN_POKEMON_CENTER_1F), MAP_NUM(MAP_OLDALE_TOWN_POKEMON_CENTER_1F), 12, 4);
    EXPECT(CustomColosseumLobby_CanEnterFromCurrentMap());

    // Already inside PoketopiaLobby -> must reject nested entry.
    SetTestMapLocation(MAP_GROUP(MAP_POKETOPIA_LOBBY), MAP_NUM(MAP_POKETOPIA_LOBBY), 10, 8);
    EXPECT(CustomColosseumLobby_IsInLobby());
    EXPECT(!CustomColosseumLobby_CanEnterFromCurrentMap());

    // Multiplayer / link room must reject shuttle departure.
    SetTestMapLocation(MAP_GROUP(MAP_UNION_ROOM), MAP_NUM(MAP_UNION_ROOM), 5, 5);
    EXPECT(!CustomColosseumLobby_CanEnterFromCurrentMap());

    // Active Safari Zone state must reject shuttle departure.
    SetTestMapLocation(MAP_GROUP(MAP_SAFARI_ZONE_SOUTH), MAP_NUM(MAP_SAFARI_ZONE_SOUTH), 10, 10);
    EnterSafariMode(SAFARI_EVENT_HOENN);
    EXPECT(!CustomColosseumLobby_CanEnterFromCurrentMap());
    ResetSafariZoneFlag();

    // Restore prior test environment cleanly.
    if (savedSafari)
        EnterSafariMode(SAFARI_EVENT_HOENN);
    gSaveBlock1Ptr->location = savedLoc;
    gSaveBlock1Ptr->pos = savedPos;
    gMapHeader = savedHeader;
}

TEST("CustomColosseumLobby PrepareReturnWarp saves exact origin and EnsureValidReturnWarp guards invalid warps")
{
    struct WarpData savedLoc = gSaveBlock1Ptr->location;
    struct WarpData savedDyn = gSaveBlock1Ptr->dynamicWarp;
    struct Coords16 savedPos = gSaveBlock1Ptr->pos;
    struct MapHeader savedHeader = gMapHeader;

    ResetSafariZoneFlag();

    // Departure from Oldale Pokemon Center (12, 4) saves exact coordinates to dynamicWarp.
    SetTestMapLocation(MAP_GROUP(MAP_OLDALE_TOWN_POKEMON_CENTER_1F), MAP_NUM(MAP_OLDALE_TOWN_POKEMON_CENTER_1F), 12, 4);
    EXPECT(CustomColosseumLobby_PrepareReturnWarp());
    EXPECT_EQ(gSaveBlock1Ptr->dynamicWarp.mapGroup, MAP_GROUP(MAP_OLDALE_TOWN_POKEMON_CENTER_1F));
    EXPECT_EQ(gSaveBlock1Ptr->dynamicWarp.mapNum, MAP_NUM(MAP_OLDALE_TOWN_POKEMON_CENTER_1F));
    EXPECT_EQ(gSaveBlock1Ptr->dynamicWarp.warpId, WARP_ID_NONE);
    EXPECT_EQ(gSaveBlock1Ptr->dynamicWarp.x, 12);
    EXPECT_EQ(gSaveBlock1Ptr->dynamicWarp.y, 4);

    // Calling PrepareReturnWarp again while already inside PoketopiaLobby must preserve the prior dynamicWarp.
    SetTestMapLocation(MAP_GROUP(MAP_POKETOPIA_LOBBY), MAP_NUM(MAP_POKETOPIA_LOBBY), 10, 8);
    EXPECT(!CustomColosseumLobby_PrepareReturnWarp());
    EXPECT_EQ(gSaveBlock1Ptr->dynamicWarp.mapGroup, MAP_GROUP(MAP_OLDALE_TOWN_POKEMON_CENTER_1F));
    EXPECT_EQ(gSaveBlock1Ptr->dynamicWarp.mapNum, MAP_NUM(MAP_OLDALE_TOWN_POKEMON_CENTER_1F));

    // EnsureValidReturnWarp leaves a valid dynamicWarp untouched.
    CustomColosseumLobby_EnsureValidReturnWarp();
    EXPECT_EQ(gSaveBlock1Ptr->dynamicWarp.mapGroup, MAP_GROUP(MAP_OLDALE_TOWN_POKEMON_CENTER_1F));
    EXPECT_EQ(gSaveBlock1Ptr->dynamicWarp.mapNum, MAP_NUM(MAP_OLDALE_TOWN_POKEMON_CENTER_1F));

    // Self-referential lobby dynamicWarp must be healed to Littleroot Town fallback.
    SetDynamicWarpWithCoords(0, MAP_GROUP(MAP_POKETOPIA_LOBBY), MAP_NUM(MAP_POKETOPIA_LOBBY), WARP_ID_NONE, 10, 8);
    CustomColosseumLobby_EnsureValidReturnWarp();
    EXPECT_EQ(gSaveBlock1Ptr->dynamicWarp.mapGroup, MAP_GROUP(MAP_LITTLEROOT_TOWN));
    EXPECT_EQ(gSaveBlock1Ptr->dynamicWarp.mapNum, MAP_NUM(MAP_LITTLEROOT_TOWN));
    EXPECT_EQ(gSaveBlock1Ptr->dynamicWarp.x, CUSTOM_COLOSSEUM_LOBBY_FALLBACK_X);
    EXPECT_EQ(gSaveBlock1Ptr->dynamicWarp.y, CUSTOM_COLOSSEUM_LOBBY_FALLBACK_Y);

    // Zero-initialized dynamicWarp must also heal cleanly to Littleroot Town fallback.
    memset(&gSaveBlock1Ptr->dynamicWarp, 0, sizeof(gSaveBlock1Ptr->dynamicWarp));
    CustomColosseumLobby_EnsureValidReturnWarp();
    EXPECT_EQ(gSaveBlock1Ptr->dynamicWarp.mapGroup, MAP_GROUP(MAP_LITTLEROOT_TOWN));
    EXPECT_EQ(gSaveBlock1Ptr->dynamicWarp.mapNum, MAP_NUM(MAP_LITTLEROOT_TOWN));

    // Restore prior test state.
    gSaveBlock1Ptr->location = savedLoc;
    gSaveBlock1Ptr->dynamicWarp = savedDyn;
    gSaveBlock1Ptr->pos = savedPos;
    gMapHeader = savedHeader;
}

TEST("CustomColosseumLobby InitOnTab, summary buffer, and NoSeed launchers behave safely")
{
    u8 expectedBp[] = _("123");
    u8 expectedWins[] = _("7");
    u32 i;

    CustomSave_InitDefaults();
    CustomColosseum_AddBp(123);
    gSaveBlock3Ptr->custom.colosseum.totalWins = 7;

    // Script summary helper formats live BP and lifetime wins into gStringVar1/2.
    CustomColosseumLobby_ScriptBufferSummary(NULL);
    EXPECT_EQ(StringCompare(gStringVar1, expectedBp), 0);
    EXPECT_EQ(StringCompare(gStringVar2, expectedWins), 0);

#if CUSTOM_MGBA_EXT
    // Direct tab initialization selects each Lobby tab cleanly, enables standalone exit for Shop/Records, and clamps out-of-range indices.
    CustomColosseumUi_InitOnTab(CUSTOM_MGBA_COLOSSEUM_TAB_SHOP);
    EXPECT_EQ(CustomColosseumUi_GetState()->activeTab, CUSTOM_MGBA_COLOSSEUM_TAB_SHOP);
    EXPECT_EQ(CustomColosseumUi_GetState()->standaloneTabMode, TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(B_BUTTON, 0), FALSE);
    CustomColosseumUi_InitOnTab(CUSTOM_MGBA_COLOSSEUM_TAB_RECORDS);
    EXPECT_EQ(CustomColosseumUi_GetState()->activeTab, CUSTOM_MGBA_COLOSSEUM_TAB_RECORDS);
    EXPECT_EQ(CustomColosseumUi_GetState()->standaloneTabMode, TRUE);
    EXPECT_EQ(CustomColosseumUi_StepInput(B_BUTTON, 0), FALSE);
    CustomColosseumUi_InitOnTab(99u);
    EXPECT_EQ(CustomColosseumUi_GetState()->activeTab, CUSTOM_MGBA_COLOSSEUM_TAB_CUPS);
    EXPECT_EQ(CustomColosseumUi_GetState()->standaloneTabMode, FALSE);
#endif

    // Verify PoketopiaLobby map header resolves cleanly with 2 MAP_DYNAMIC exit warps and MAPSEC_POKETOPIA_COLOSSEUM.
    {
        const struct MapHeader *hdr = Overworld_GetMapHeaderByGroupAndId(
            MAP_GROUP(MAP_POKETOPIA_LOBBY),
            MAP_NUM(MAP_POKETOPIA_LOBBY));
        EXPECT(hdr != NULL);
        EXPECT_EQ(hdr->regionMapSectionId, MAPSEC_POKETOPIA_COLOSSEUM);
        EXPECT_EQ(hdr->events->warpCount, 2);
        for (i = 0; i < hdr->events->warpCount; i++)
        {
            EXPECT_EQ(hdr->events->warps[i].mapGroup, MAP_GROUP(MAP_DYNAMIC));
            EXPECT_EQ(hdr->events->warps[i].mapNum, MAP_NUM(MAP_DYNAMIC));
        }
        // Every NPC graphics_id on PoketopiaLobby must resolve to an Emerald-valid graphics table (no FRLG-only NULL entries).
        EXPECT_GT(hdr->events->objectEventCount, 0);
        for (i = 0; i < hdr->events->objectEventCount; i++)
        {
            EXPECT(GetObjectEventGraphicsInfo(hdr->events->objectEvents[i].graphicsId) != NULL);
        }
    }

    // NoSeed launchers must never inject fake Pokemon into an empty party/box when HD host is absent.
    ZeroPlayerPartyMons();
    CustomStateEditorUi_ScriptLaunchNoSeed(NULL);
    EXPECT_EQ(CalculatePlayerPartyCount(), 0);
    CustomMoveEditorUi_ScriptLaunchNoSeed(NULL);
    EXPECT_EQ(CalculatePlayerPartyCount(), 0);
}

#endif // CUSTOM_COLOSSEUM

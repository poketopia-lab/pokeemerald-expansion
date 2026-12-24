#include "global.h"
#include "battle_pike.h"
#include "battle_pyramid.h"
#include "event_data.h"
#include "field_screen_effect.h"
#include "overworld.h"
#include "pokemon.h"
#include "safari_zone.h"
#include "script.h"
#include "string_util.h"
#include "constants/map_groups.h"
#include "constants/map_types.h"
#include "constants/maps.h"
#include "data/map_group_count.h"
#include "custom/colosseum.h"
#include "custom/colosseum_lobby.h"
#include "custom/save_data.h"

/*
 * Checks whether a WarpData destination points to PoketopiaLobby.
 *
 * Params:
 *   warp - WarpData record to inspect.
 * Returns:
 *   TRUE if warp targets MAP_POKETOPIA_LOBBY; FALSE otherwise.
 */
static bool32 IsWarpToLobby(const struct WarpData *warp)
{
    // Guard against null pointer before dereferencing map identifiers.
    if (warp == NULL)
        return FALSE;

    // Compare both map group and map number against the generated PoketopiaLobby constants.
    return (warp->mapGroup == MAP_GROUP(MAP_POKETOPIA_LOBBY)
         && warp->mapNum == MAP_NUM(MAP_POKETOPIA_LOBBY));
}

/*
 * Checks whether a WarpData record holds a usable non-lobby return target.
 *
 * Params:
 *   warp - SaveBlock1 dynamicWarp record to validate.
 * Returns:
 *   TRUE when the warp refers to a concrete non-lobby map; FALSE if undefined or self-referential.
 */
static bool32 IsValidReturnWarp(const struct WarpData *warp)
{
    // Reject missing, undefined, dynamic, zero-uninitialized, or self-referential lobby targets.
    if (warp == NULL)
        return FALSE;
    if (warp->mapGroup < 0 || warp->mapNum < 0)
        return FALSE;
    if (warp->mapGroup == MAP_GROUP(MAP_UNDEFINED) && warp->mapNum == MAP_NUM(MAP_UNDEFINED))
        return FALSE;
    if (warp->mapGroup == MAP_GROUP(MAP_DYNAMIC) && warp->mapNum == MAP_NUM(MAP_DYNAMIC))
        return FALSE;
    if (warp->mapGroup == 0 && warp->mapNum == 0 && warp->warpId == 0 && warp->x == 0 && warp->y == 0)
        return FALSE;
    if (IsWarpToLobby(warp))
        return FALSE;

    // Bounds-check mapGroup and mapNum before indexing gMapGroups.
    if ((u32)warp->mapGroup >= ARRAY_COUNT(MAP_GROUP_COUNT))
        return FALSE;
    if ((u32)warp->mapNum >= MAP_GROUP_COUNT[warp->mapGroup])
        return FALSE;

    // Confirm the destination resolves to a real MapHeader entry.
    if (Overworld_GetMapHeaderByGroupAndId(warp->mapGroup, warp->mapNum) == NULL)
        return FALSE;

    return TRUE;
}

/*
 * Checks whether the current map belongs to a restricted multiplayer or
 * dynamic-instance room that should not be bypassed by the Colosseum shuttle.
 *
 * Params:
 *   mapGroup - Current SaveBlock1 location mapGroup.
 *   mapNum   - Current SaveBlock1 location mapNum.
 * Returns:
 *   TRUE when the map is restricted; FALSE for normal overworld/indoor maps.
 */
static bool32 IsRestrictedShuttleMap(s8 mapGroup, s8 mapNum)
{
    // Block dynamic multiplayer/link/secret-base rooms so their dynamicWarp is never clobbered.
    if (mapGroup == MAP_GROUP(MAP_UNION_ROOM) && mapNum == MAP_NUM(MAP_UNION_ROOM))
        return TRUE;
    if (mapGroup == MAP_GROUP(MAP_RECORD_CORNER) && mapNum == MAP_NUM(MAP_RECORD_CORNER))
        return TRUE;
    if (mapGroup == MAP_GROUP(MAP_TRADE_CENTER) && mapNum == MAP_NUM(MAP_TRADE_CENTER))
        return TRUE;
    if (mapGroup == MAP_GROUP(MAP_BATTLE_COLOSSEUM_2P) && mapNum == MAP_NUM(MAP_BATTLE_COLOSSEUM_2P))
        return TRUE;
    if (mapGroup == MAP_GROUP(MAP_BATTLE_COLOSSEUM_4P) && mapNum == MAP_NUM(MAP_BATTLE_COLOSSEUM_4P))
        return TRUE;

    return FALSE;
}

/*
 * Checks whether the player is currently standing inside MAP_POKETOPIA_LOBBY.
 *
 * Returns:
 *   TRUE if SaveBlock1.location matches MAP_POKETOPIA_LOBBY; FALSE otherwise.
 */
bool32 CustomColosseumLobby_IsInLobby(void)
{
    return IsWarpToLobby(&gSaveBlock1Ptr->location);
}

/*
 * Evaluates whether the player may launch the direct shuttle to PoketopiaLobby
 * from the current map and overworld state.
 *
 * Returns:
 *   TRUE if shuttle departure is allowed; FALSE when inside the lobby or restricted rooms.
 */
bool32 CustomColosseumLobby_CanEnterFromCurrentMap(void)
{
    // Do not allow nested entry from inside PoketopiaLobby itself.
    if (CustomColosseumLobby_IsInLobby())
        return FALSE;

    // Preserve active vanilla Safari Zone and Battle Frontier room states.
    if (GetSafariZoneFlag() || InBattlePyramid() || InBattlePike())
        return FALSE;

    // Reject undefined maps, secret bases, and multiplayer/link rooms.
    if (gMapHeader.mapType == MAP_TYPE_NONE || gMapHeader.mapType == MAP_TYPE_SECRET_BASE)
        return FALSE;
    if (IsRestrictedShuttleMap(gSaveBlock1Ptr->location.mapGroup, gSaveBlock1Ptr->location.mapNum))
        return FALSE;

    return TRUE;
}

/*
 * Snapshots the player's current map and tile coordinates into SaveBlock1.dynamicWarp
 * so PoketopiaLobby's MAP_DYNAMIC exit mat restores the exact departure spot.
 *
 * Returns:
 *   TRUE after saving dynamicWarp; FALSE if departure from the current map is blocked.
 */
bool32 CustomColosseumLobby_PrepareReturnWarp(void)
{
    // Refuse to overwrite dynamicWarp from disallowed or self-referential maps.
    if (!CustomColosseumLobby_CanEnterFromCurrentMap())
        return FALSE;

    // Use WARP_ID_NONE with explicit (x, y) so exit works from arbitrary tiles without a warp tile.
    SetDynamicWarpWithCoords(
        0,
        gSaveBlock1Ptr->location.mapGroup,
        gSaveBlock1Ptr->location.mapNum,
        WARP_ID_NONE,
        (s8)gSaveBlock1Ptr->pos.x,
        (s8)gSaveBlock1Ptr->pos.y);

    return TRUE;
}

/*
 * Guarantees PoketopiaLobby always has a safe non-lobby exit target even if
 * entered via Debug -> Warp to Map without running PrepareReturnWarp first.
 */
void CustomColosseumLobby_EnsureValidReturnWarp(void)
{
    // Keep any valid saved return warp intact across map loads and cold boots.
    if (IsValidReturnWarp(&gSaveBlock1Ptr->dynamicWarp))
        return;

    // Fall back to open ground in Littleroot Town so the exit mat can never softlock.
    SetDynamicWarpWithCoords(
        0,
        MAP_GROUP(MAP_LITTLEROOT_TOWN),
        MAP_NUM(MAP_LITTLEROOT_TOWN),
        WARP_ID_NONE,
        CUSTOM_COLOSSEUM_LOBBY_FALLBACK_X,
        CUSTOM_COLOSSEUM_LOBBY_FALLBACK_Y);
}

/*
 * Prepares the dynamic return warp and immediately starts an overworld warp
 * to the PoketopiaLobby spawn tile (10, 8).
 *
 * Returns:
 *   TRUE when the warp transition has been queued; FALSE if blocked.
 */
bool32 CustomColosseumLobby_WarpToLobbyFromField(void)
{
    // Validate and store the departure coordinates before queueing the fade/warp.
    if (!CustomColosseumLobby_PrepareReturnWarp())
        return FALSE;

    SetWarpDestination(
        MAP_GROUP(MAP_POKETOPIA_LOBBY),
        MAP_NUM(MAP_POKETOPIA_LOBBY),
        WARP_ID_NONE,
        CUSTOM_COLOSSEUM_LOBBY_SPAWN_X,
        CUSTOM_COLOSSEUM_LOBBY_SPAWN_Y);
    DoWarp();
    ResetInitialPlayerAvatarState();
    return TRUE;
}

/*
 * Script callnative entry point: validates and stores the return warp before
 * an NPC or debug script executes `warp MAP_POKETOPIA_LOBBY, 10, 8`.
 *
 * Params:
 *   ctx - Active script context (unused).
 * Postconditions:
 *   gSpecialVar_Result is set to TRUE if warp is allowed, FALSE otherwise.
 */
void CustomColosseumLobby_ScriptPrepareWarp(struct ScriptContext *ctx)
{
    (void)ctx;
    gSpecialVar_Result = CustomColosseumLobby_PrepareReturnWarp();
}

/*
 * Script callnative entry point called from PoketopiaLobby_OnTransition so the
 * exit mat is always valid even after direct map debug warps.
 *
 * Params:
 *   ctx - Active script context (unused).
 */
void CustomColosseumLobby_ScriptEnsureReturnWarp(struct ScriptContext *ctx)
{
    (void)ctx;
    CustomColosseumLobby_EnsureValidReturnWarp();
}

/*
 * Script callnative entry point: formats live SaveBlock3 v5 BP balance into
 * gStringVar1 and lifetime Colosseum wins into gStringVar2 for lobby dialogue.
 *
 * Params:
 *   ctx - Active script context (unused).
 */
void CustomColosseumLobby_ScriptBufferSummary(struct ScriptContext *ctx)
{
    u32 bp = 0;
    u32 wins = 0;

    (void)ctx;

    // Ensure SaveBlock3 v5 metadata is initialized before reading Colosseum totals.
    if (!CustomSave_IsValid())
        CustomSave_InitDefaults();

#if CUSTOM_COLOSSEUM
    bp = CustomColosseum_GetBp();
    wins = CustomColosseum_GetSaveData()->totalWins;
#endif

    ConvertIntToDecimalStringN(gStringVar1, bp, STR_CONV_MODE_LEFT_ALIGN, 5);
    ConvertIntToDecimalStringN(gStringVar2, wins, STR_CONV_MODE_LEFT_ALIGN, 5);
}

/*
 * Script callnative entry point: checks whether the player currently carries
 * at least one party Pokemon before running HealPlayerParty.
 *
 * Params:
 *   ctx - Active script context (unused).
 * Postconditions:
 *   gSpecialVar_Result is TRUE when party count > 0; FALSE when party is empty.
 */
void CustomColosseumLobby_ScriptHasParty(struct ScriptContext *ctx)
{
    (void)ctx;
    gSpecialVar_Result = (CalculatePlayerPartyCount() > 0) ? TRUE : FALSE;
}

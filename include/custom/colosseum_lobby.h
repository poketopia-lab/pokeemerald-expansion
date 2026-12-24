#ifndef GUARD_CUSTOM_COLOSSEUM_LOBBY_H
#define GUARD_CUSTOM_COLOSSEUM_LOBBY_H

#include "global.h"

struct ScriptContext;

#define CUSTOM_COLOSSEUM_LOBBY_SPAWN_X 10
#define CUSTOM_COLOSSEUM_LOBBY_SPAWN_Y 8

#define CUSTOM_COLOSSEUM_LOBBY_FALLBACK_X 10
#define CUSTOM_COLOSSEUM_LOBBY_FALLBACK_Y 10

/*
 * Checks whether the player's current map location is MAP_POKETOPIA_LOBBY.
 *
 * Returns:
 *   TRUE when standing inside PoketopiaLobby; FALSE on all other maps.
 */
bool32 CustomColosseumLobby_IsInLobby(void);

/*
 * Checks whether a direct shuttle warp into PoketopiaLobby is permitted from
 * the current map and game state. Blocks entry when already inside the lobby,
 * inside Safari Zone / Battle Pyramid / Battle Pike, inside secret bases, or
 * inside link / union rooms so active vanilla facility states cannot be escaped.
 *
 * Returns:
 *   TRUE when entering PoketopiaLobby is safe; FALSE otherwise.
 */
bool32 CustomColosseumLobby_CanEnterFromCurrentMap(void);

/*
 * Records the player's current map and coordinates into SaveBlock1.dynamicWarp
 * so stepping onto PoketopiaLobby's MAP_DYNAMIC exit mat returns the player to
 * the exact departure tile, including after saving and cold-booting inside the lobby.
 *
 * Returns:
 *   TRUE when dynamicWarp was updated; FALSE if entry from the current map is blocked.
 */
bool32 CustomColosseumLobby_PrepareReturnWarp(void);

/*
 * Defensive guard run on PoketopiaLobby map transition: ensures dynamicWarp
 * points to a valid non-lobby destination (falling back to Littleroot Town
 * if dynamicWarp is unset or points back to PoketopiaLobby itself).
 */
void CustomColosseumLobby_EnsureValidReturnWarp(void);

/*
 * Saves the return warp and initiates an overworld warp into PoketopiaLobby
 * (used by Field Kit's Colosseum shuttle option).
 *
 * Returns:
 *   TRUE when the warp was queued; FALSE if entry from the current map is blocked.
 */
bool32 CustomColosseumLobby_WarpToLobbyFromField(void);

/*
 * Overworld script callnative helpers used by PoketopiaLobby NPCs, early-game
 * guide NPCs, and Debug Script 14.
 */
void CustomColosseumLobby_ScriptPrepareWarp(struct ScriptContext *ctx);
void CustomColosseumLobby_ScriptEnsureReturnWarp(struct ScriptContext *ctx);
void CustomColosseumLobby_ScriptBufferSummary(struct ScriptContext *ctx);
void CustomColosseumLobby_ScriptHasParty(struct ScriptContext *ctx);

#endif // GUARD_CUSTOM_COLOSSEUM_LOBBY_H

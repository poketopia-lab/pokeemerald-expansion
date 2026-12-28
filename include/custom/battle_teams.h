#ifndef GUARD_CUSTOM_BATTLE_TEAMS_H
#define GUARD_CUSTOM_BATTLE_TEAMS_H

#include "gba/types.h"
#include "constants/items.h"
#include "custom/battle_rules.h"
#include "custom/save_data.h"

struct Pokemon;

/*
 * Resets all 6 persistent battle teams in CustomSaveData to empty slots
 * (CUSTOM_BATTLE_TEAM_SLOT_NONE / ITEM_NONE) and resets lastViewedTeam to 0.
 *
 * Preconditions:
 *   gSaveBlock3Ptr is initialized.
 */
void CustomBattleTeams_Reset(void);

/*
 * Checks whether the specified PC Box slot currently contains a valid non-egg Pokemon
 * eligible for battle team registration.
 *
 * Params:
 *   boxId       - PC box index in [0, TOTAL_BOXES_COUNT).
 *   boxPosition - Slot index in [0, IN_BOX_COUNT).
 * Returns:
 *   TRUE if gPokemonStoragePtr != NULL and CheckBoxMonSanityAt(boxId, boxPosition) is TRUE.
 */
bool32 CustomBattleTeams_CanRegisterBoxSlot(u8 boxId, u8 boxPosition);

/*
 * Registers a PC Box Pokemon into (teamId, teamPosition) with heldItemOverride = ITEM_NONE.
 * Rejects registering the same (boxId, boxPosition) twice in the same team, while
 * allowing the same Box Pokemon to be registered across different teams.
 *
 * Params:
 *   teamId       - Team index in [0, CUSTOM_BATTLE_TEAM_COUNT).
 *   teamPosition - Member slot in [0, CUSTOM_BATTLE_TEAM_MEMBER_COUNT).
 *   boxId        - PC box index.
 *   boxPosition  - PC box slot index.
 * Returns:
 *   TRUE if registered; FALSE if indices/source are invalid or already in another slot of teamId.
 */
bool32 CustomBattleTeams_TryRegister(u8 teamId, u8 teamPosition, u8 boxId, u8 boxPosition);

/*
 * Sets or clears a per-team held-item override on an occupied team slot without
 * modifying the source BoxPokemon or SaveBlock1.bag.
 *
 * Behavior:
 *   - ITEM_NONE clears the override so battle-party building uses the BoxPokemon's item.
 *   - Rejects empty/invalid slots, out-of-range items, important/Key items, and Mail.
 *   - Under infinite mode ON for managed items: requires CustomOwnedItems_HasItem(item).
 *   - Under mode OFF / unmanaged items: requires CheckBagHasItem(item, 1).
 *   - Duplicate items across team members are allowed here and enforced only at battle entry.
 * Params:
 *   teamId       - Team index in [0, CUSTOM_BATTLE_TEAM_COUNT).
 *   teamPosition - Member slot in [0, CUSTOM_BATTLE_TEAM_MEMBER_COUNT).
 *   item         - Override item ID, or ITEM_NONE to clear override.
 * Returns:
 *   TRUE if updated; FALSE if rejected.
 */
bool32 CustomBattleTeams_TrySetHeldItemOverride(u8 teamId, u8 teamPosition, enum Item item);

/*
 * Clears a single team slot back to empty (CUSTOM_BATTLE_TEAM_SLOT_NONE / ITEM_NONE).
 */
void CustomBattleTeams_ClearSlot(u8 teamId, u8 teamPosition);

/*
 * Clears all 6 member slots of teamId.
 */
void CustomBattleTeams_ClearTeam(u8 teamId);

/*
 * Swaps two member slots (both Box reference and heldItemOverride) within teamId.
 */
void CustomBattleTeams_SwapSlots(u8 teamId, u8 firstPosition, u8 secondPosition);

/*
 * Reads a registered team slot. Automatically clears the slot and returns FALSE if
 * the referenced PC Box slot no longer contains a valid non-egg Pokemon.
 *
 * Params:
 *   teamId       - Team index in [0, CUSTOM_BATTLE_TEAM_COUNT).
 *   teamPosition - Member slot in [0, CUSTOM_BATTLE_TEAM_MEMBER_COUNT).
 *   outSlot      - Optional output receiving boxId, boxPosition, and heldItemOverride.
 * Returns:
 *   TRUE if the slot references a valid BoxPokemon; FALSE otherwise.
 */
bool32 CustomBattleTeams_TryGetMember(u8 teamId, u8 teamPosition, struct CustomBattleTeamSlot *outSlot);

/*
 * Finds the member position in teamId referencing (boxId, boxPosition), or
 * CUSTOM_BATTLE_TEAM_SLOT_NONE if not registered in teamId.
 */
u8 CustomBattleTeams_FindSourcePosition(u8 teamId, u8 boxId, u8 boxPosition);

/*
 * Returns the first empty/invalid slot index [0..5] in teamId, or
 * CUSTOM_BATTLE_TEAM_SLOT_NONE if all 6 slots are valid (or teamId is out of range).
 */
u8 CustomBattleTeams_GetFirstInvalidPosition(u8 teamId);

/*
 * Counts how many slots in teamId currently reference valid BoxPokemon.
 */
u8 CustomBattleTeams_GetRegisteredCount(u8 teamId);

/*
 * Returns TRUE iff (boxId, boxPosition) is referenced by at least one battle team.
 */
bool32 CustomBattleTeams_IsBoxSlotRegistered(u8 boxId, u8 boxPosition);

/*
 * Returns a bitmask of teams (bit t == 1 for teamId t in [0..5]) referencing (boxId, boxPosition).
 */
u8 CustomBattleTeams_GetBoxSlotTeamMask(u8 boxId, u8 boxPosition);

/*
 * Fills teamMasks[0..IN_BOX_COUNT-1] with per-slot team bitmasks for boxId,
 * automatically pruning any stale slots.
 */
void CustomBattleTeams_BuildBoxSlotTeamMasks(u8 boxId, u8 *teamMasks);

/*
 * Reads or updates the last viewed team index [0, CUSTOM_BATTLE_TEAM_COUNT).
 */
u8 CustomBattleTeams_GetLastViewedTeam(void);
void CustomBattleTeams_SetLastViewedTeam(u8 teamId);

/*
 * Materializes valid members of teamId into outParty[0..maxOutCount-1] as battle copies
 * without mutating any source BoxPokemon in gPokemonStoragePtr.
 * Applies valid heldItemOverride values and optional rules->normalizeLevel.
 *
 * Params:
 *   teamId      - Team index in [0, CUSTOM_BATTLE_TEAM_COUNT).
 *   outParty    - Destination array of at least maxOutCount Pokemon.
 *   maxOutCount - Maximum entries to write (capped at CUSTOM_BATTLE_TEAM_MEMBER_COUNT).
 *   rules       - Optional rules providing normalizeLevel (0 or NULL keeps box level).
 * Returns:
 *   Number of materialized Pokemon in [0, min(6, maxOutCount)].
 */
u8 CustomBattleTeams_BuildParty(u8 teamId, struct Pokemon *outParty, u8 maxOutCount, const struct CustomBattleRules *rules);

/*
 * Materializes teamId via CustomBattleTeams_BuildParty() and validates the resulting
 * battle party against rules via CustomBattleRules_ValidateParty().
 *
 * Params:
 *   teamId      - Team index in [0, CUSTOM_BATTLE_TEAM_COUNT).
 *   rules       - Battle entry rules (NULL applies strict Item/Species/Egg defaults).
 *   outParty    - Destination array receiving materialized battle copies.
 *   maxOutCount - Capacity of outParty.
 *   outCount    - Optional output receiving materialized member count.
 *   outResult   - Optional detailed rule validation result.
 * Returns:
 *   TRUE iff validation succeeds (CUSTOM_RULE_OK); FALSE otherwise.
 */
bool32 CustomBattleTeams_ValidateAndBuildEntryParty(u8 teamId, const struct CustomBattleRules *rules, struct Pokemon *outParty, u8 maxOutCount, u8 *outCount, struct CustomBattleRuleResult *outResult);

/*
 * Remaps all persistent battle-team references across teams [0..5] whenever
 * two PC Box slots (boxA, posA) and (boxB, posB) are moved or swapped, keeping
 * registered Battle Teams intact without losing per-team heldItemOverrides.
 */
void CustomBattleTeams_OnBoxSlotsSwapped(u8 boxA, u8 posA, u8 boxB, u8 posB);

/*
 * Remaps all persistent battle-team references within `boxId` after an in-place
 * box sort using oldPosToNewPos[oldPos] -> newPos (0xFF clears the reference).
 */
void CustomBattleTeams_OnBoxPermuted(u8 boxId, const u8 *oldPosToNewPos);

/*
 * Clears every battle-team slot pointing to (boxId, boxPosition) across all
 * 6 teams (used when withdrawing or replacing a registered Box Pokemon with a
 * Party Pokemon).
 *
 * Returns:
 *   TRUE if at least one team reference was cleared; FALSE otherwise.
 */
bool32 CustomBattleTeams_ClearBoxSlotReferences(u8 boxId, u8 boxPosition);

/*
 * Resets heldItemOverride to ITEM_NONE across every slot of all 6 Battle Teams
 * while preserving registered PC Box references (boxId / boxPosition).
 *
 * Preconditions:
 *   gSaveBlock3Ptr points to valid SaveBlock3 storage.
 */
void CustomBattleTeams_ClearAllHeldItemOverrides(void);

#endif // GUARD_CUSTOM_BATTLE_TEAMS_H

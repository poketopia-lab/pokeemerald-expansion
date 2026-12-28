#ifndef GUARD_CUSTOM_DEBUG_H
#define GUARD_CUSTOM_DEBUG_H

#include "gba/types.h"

/*
 * Native script entry points wired into the "Poketopia..." debug submenu
 * (data/scripts/custom_debug.inc).
 *
 * Each helper operates on persistent SaveBlock1 / SaveBlock3 state while
 * keeping upstream src/debug.c changes limited to thin menu hooks.
 */

/*
 * Executes the Poketopia "Soft Reset (Keep Quest)" / NG+ booster reset:
 * clears item packs (bits 4..15), ownedItemFlags, non-Key/non-Mail bag items,
 * and Battle Team heldItemOverrides; restores starting Money (12,000),
 * spendable BP (15), Omni Ring, and the 6 Kanto starter party Pokemon;
 * preserves Quest progress, Colosseum cup records, lifetimeBp, rental/pass
 * unlocks (bits 0..3), PC Storage, Pokedex, and Key Items.
 */
void CustomDebug_ScriptSoftResetKeepQuest(void);

/*
 * Clears item-pack unlock bits (4..15), all ownedItemFlags (ON/OFF mode
 * agnostic), and non-Key/non-Mail SaveBlock1.bag items while preserving
 * quests, cups, rental/pass unlocks (bits 0..3), Money, BP, party, PC boxes,
 * and Key Items.
 */
void CustomDebug_ScriptResetItemsAndPacks(void);

/*
 * Removes non-Mail held items from every Pokemon currently in the player party
 * without modifying species, stats, moves, bag, or PC Storage.
 */
void CustomDebug_ScriptClearPartyHeldItems(void);

/*
 * Replaces the current player party with the 6 Lv50 6V Kanto starter Pokemon
 * without altering bag, packs, currencies, quests, or PC Storage.
 */
void CustomDebug_ScriptResetPartyToStarters(void);

/*
 * Toggles Colosseum Sandbox All-Unlock (CUSTOM_SAVE_FLAG_COLOSSEUM_SANDBOX_UNLOCK)
 * and writes the resulting state (TRUE = ON, FALSE = OFF) to gSpecialVar_Result.
 */
void CustomDebug_ScriptToggleSandboxUnlock(void);

/*
 * Toggles BP Item Pack Free Mode (CUSTOM_SAVE_FLAG_ITEM_PACK_FREE) and writes
 * the resulting state (TRUE = ON, FALSE = OFF) to gSpecialVar_Result.
 */
void CustomDebug_ScriptToggleItemPackFree(void);

#endif // GUARD_CUSTOM_DEBUG_H

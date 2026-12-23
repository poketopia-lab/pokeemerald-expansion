#ifndef GUARD_CUSTOM_FIELD_MOVES_H
#define GUARD_CUSTOM_FIELD_MOVES_H

#include "global.h"
#include "constants/field_move.h"

/*
 * Decoupled HM field move access layer.
 *
 * When CUSTOM_FIELD_MOVE_MODERNIZATION is TRUE:
 * - The 8 HM field moves (Cut, Flash, Rock Smash, Strength, Surf, Fly, Dive,
 *   Waterfall) are unlocked by total badge count OR by owning ITEM_FIELD_KIT
 *   with the corresponding FLAG_RECEIVED_HM_* capability flag (configurable via
 *   CUSTOM_FIELD_MOVE_UNLOCK_MODE).
 * - Knowing the HM move in a party slot or owning an HM item never unlocks or
 *   runs the field move.
 * - The 8 HM field moves are hidden and blocked in the party menu.
 * - Flash activates automatically on entering a cave map once unlocked.
 */

bool32 CustomFieldMove_IsHM(enum FieldMove fieldMove);
bool32 CustomFieldMove_UsesModernUnlock(enum FieldMove fieldMove);
u32 CustomFieldMove_GetBadgeCount(void);
u32 CustomFieldMove_GetRequiredBadgeCount(enum FieldMove fieldMove);
u16 CustomFieldMove_GetCapabilityFlag(enum FieldMove fieldMove);
bool32 CustomFieldMove_HasKitAndFlag(enum FieldMove fieldMove);
bool32 CustomFieldMove_IsUnlocked(enum FieldMove fieldMove);
bool32 CustomFieldMove_ShouldHideInPartyMenu(enum FieldMove fieldMove);
const u8 *CustomFieldMove_GetLockedMessage(enum FieldMove fieldMove);
bool32 CustomFieldMove_CanPokeRiderFly(void);
void CustomFieldMove_TryAutoFlashOnMapLoad(void);

#endif // GUARD_CUSTOM_FIELD_MOVES_H

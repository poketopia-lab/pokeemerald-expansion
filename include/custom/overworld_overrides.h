#ifndef GUARD_CUSTOM_OVERWORLD_OVERRIDES_H
#define GUARD_CUSTOM_OVERWORLD_OVERRIDES_H

/*
 * Field move modernization controls.
 *
 * Unlock mode values for CUSTOM_FIELD_MOVE_UNLOCK_MODE:
 *   0 = badge count OR (ITEM_FIELD_KIT + capability flag)  [default]
 *   1 = ITEM_FIELD_KIT + capability flag only
 *   2 = badge count only
 *
 * Knowing an HM move on a party Pokemon never bypasses these gates.
 */
#define CUSTOM_FIELD_MOVE_UNLOCK_BADGE_COUNT_OR_KIT_FLAG 0
#define CUSTOM_FIELD_MOVE_UNLOCK_KIT_FLAG_ONLY           1
#define CUSTOM_FIELD_MOVE_UNLOCK_BADGE_COUNT_ONLY        2

#ifndef CUSTOM_FIELD_MOVE_MODERNIZATION
#define CUSTOM_FIELD_MOVE_MODERNIZATION TRUE
#endif

#ifndef CUSTOM_FIELD_MOVE_FAST_ANIM
#define CUSTOM_FIELD_MOVE_FAST_ANIM TRUE
#endif

#ifndef CUSTOM_FIELD_MOVE_UNLOCK_MODE
#define CUSTOM_FIELD_MOVE_UNLOCK_MODE CUSTOM_FIELD_MOVE_UNLOCK_BADGE_COUNT_OR_KIT_FLAG
#endif

#ifndef CUSTOM_FIELD_MOVE_DIVE_CONFIRM
#define CUSTOM_FIELD_MOVE_DIVE_CONFIRM TRUE
#endif

/* Suppress repeated map name popups when crossing same-MapSec borders. */
#ifndef OW_HIDE_REPEAT_MAP_POPUP
#error "Upstream OW_HIDE_REPEAT_MAP_POPUP macro was renamed or removed"
#endif
#undef OW_HIDE_REPEAT_MAP_POPUP
#define OW_HIDE_REPEAT_MAP_POPUP TRUE

/* Allow R-button Fly from Town Map and PokeNav Region Map whenever Fly is unlocked. */
#ifndef CUSTOM_POKE_RIDER_FOLLOWS_FIELD_KIT
#define CUSTOM_POKE_RIDER_FOLLOWS_FIELD_KIT TRUE
#endif

#endif // GUARD_CUSTOM_OVERWORLD_OVERRIDES_H

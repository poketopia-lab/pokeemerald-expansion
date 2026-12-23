#include "global.h"
#include "config/overworld.h"
#include "custom/field_moves.h"
#include "event_data.h"
#include "field_move.h"
#include "item.h"
#include "overworld.h"
#include "constants/flags.h"
#include "constants/items.h"

static const u16 sBadgeFlags[] =
{
    FLAG_BADGE01_GET,
    FLAG_BADGE02_GET,
    FLAG_BADGE03_GET,
    FLAG_BADGE04_GET,
    FLAG_BADGE05_GET,
    FLAG_BADGE06_GET,
    FLAG_BADGE07_GET,
    FLAG_BADGE08_GET,
};

/*
 * Return TRUE if fieldMove is one of the 8 core HM field moves managed by the
 * Field Kit / badge-count system.
 */
bool32 CustomFieldMove_IsHM(enum FieldMove fieldMove)
{
    switch (fieldMove)
    {
    case FIELD_MOVE_CUT:
    case FIELD_MOVE_FLASH:
    case FIELD_MOVE_ROCK_SMASH:
    case FIELD_MOVE_STRENGTH:
    case FIELD_MOVE_SURF:
    case FIELD_MOVE_FLY:
    case FIELD_MOVE_DIVE:
    case FIELD_MOVE_WATERFALL:
        return TRUE;
    default:
        return FALSE;
    }
}

/*
 * Return TRUE when the modernized unlock gate should govern fieldMove.
 */
bool32 CustomFieldMove_UsesModernUnlock(enum FieldMove fieldMove)
{
#if CUSTOM_FIELD_MOVE_MODERNIZATION
    return CustomFieldMove_IsHM(fieldMove);
#else
    (void)fieldMove;
    return FALSE;
#endif
}

/*
 * Count total earned Gym Badges (0..8), independent of badge order.
 */
u32 CustomFieldMove_GetBadgeCount(void)
{
    u32 count = 0;
    u32 i;

    for (i = 0; i < ARRAY_COUNT(sBadgeFlags); i++)
    {
        if (FlagGet(sBadgeFlags[i]))
            count++;
    }
    return count;
}

/*
 * Return the minimum total badge count required to unlock an HM field move.
 * Returns 0 for non-HM moves.
 */
u32 CustomFieldMove_GetRequiredBadgeCount(enum FieldMove fieldMove)
{
    switch (fieldMove)
    {
    case FIELD_MOVE_CUT:        return 1;
    case FIELD_MOVE_FLASH:      return 2;
    case FIELD_MOVE_ROCK_SMASH: return 3;
    case FIELD_MOVE_STRENGTH:   return 4;
    case FIELD_MOVE_SURF:       return 5;
    case FIELD_MOVE_FLY:        return 6;
    case FIELD_MOVE_DIVE:       return 7;
    case FIELD_MOVE_WATERFALL:  return 8;
    default:                    return 0;
    }
}

/*
 * Return the capability flag paired with ITEM_FIELD_KIT for an HM field move.
 * Reuses existing FLAG_RECEIVED_HM_* flags so SaveBlock layout stays unchanged.
 */
u16 CustomFieldMove_GetCapabilityFlag(enum FieldMove fieldMove)
{
    switch (fieldMove)
    {
    case FIELD_MOVE_CUT:        return FLAG_RECEIVED_HM_CUT;
    case FIELD_MOVE_FLASH:      return FLAG_RECEIVED_HM_FLASH;
    case FIELD_MOVE_ROCK_SMASH: return FLAG_RECEIVED_HM_ROCK_SMASH;
    case FIELD_MOVE_STRENGTH:   return FLAG_RECEIVED_HM_STRENGTH;
    case FIELD_MOVE_SURF:       return FLAG_RECEIVED_HM_SURF;
    case FIELD_MOVE_FLY:        return FLAG_RECEIVED_HM_FLY;
    case FIELD_MOVE_DIVE:       return FLAG_RECEIVED_HM_DIVE;
    case FIELD_MOVE_WATERFALL:  return FLAG_RECEIVED_HM_WATERFALL;
    default:                    return 0;
    }
}

/*
 * Return TRUE if the player holds ITEM_FIELD_KIT and the move's capability flag
 * is set. Owning an HM item alone does not satisfy this check.
 */
bool32 CustomFieldMove_HasKitAndFlag(enum FieldMove fieldMove)
{
    u16 flag = CustomFieldMove_GetCapabilityFlag(fieldMove);

    if (flag == 0)
        return FALSE;
    return FlagGet(flag) && CheckBagHasItem(ITEM_FIELD_KIT, 1);
}

/*
 * Evaluate the modernized unlock gate for an HM field move.
 * For non-HM moves, callers should fall back to upstream IsFieldMoveUnlocked().
 */
bool32 CustomFieldMove_IsUnlocked(enum FieldMove fieldMove)
{
    u32 requiredBadges;
    bool32 hasBadges;
    bool32 hasKitAndFlag;

    if (!CustomFieldMove_IsHM(fieldMove))
        return FALSE;

    requiredBadges = CustomFieldMove_GetRequiredBadgeCount(fieldMove);
    hasBadges = CustomFieldMove_GetBadgeCount() >= requiredBadges;
    hasKitAndFlag = CustomFieldMove_HasKitAndFlag(fieldMove);

#if CUSTOM_FIELD_MOVE_UNLOCK_MODE == CUSTOM_FIELD_MOVE_UNLOCK_KIT_FLAG_ONLY
    (void)hasBadges;
    return hasKitAndFlag;
#elif CUSTOM_FIELD_MOVE_UNLOCK_MODE == CUSTOM_FIELD_MOVE_UNLOCK_BADGE_COUNT_ONLY
    (void)hasKitAndFlag;
    return hasBadges;
#else
    return hasBadges || hasKitAndFlag;
#endif
}

/*
 * Hide and block the 8 HM field moves in the party menu so party move slots
 * cannot bypass Field Kit / badge-count gating.
 */
bool32 CustomFieldMove_ShouldHideInPartyMenu(enum FieldMove fieldMove)
{
#if CUSTOM_FIELD_MOVE_MODERNIZATION
    return CustomFieldMove_IsHM(fieldMove);
#else
    (void)fieldMove;
    return FALSE;
#endif
}

/*
 * Return the user-facing message shown when an HM field move is still locked.
 */
const u8 *CustomFieldMove_GetLockedMessage(enum FieldMove fieldMove)
{
    (void)fieldMove;
#if CUSTOM_FIELD_MOVE_UNLOCK_MODE == CUSTOM_FIELD_MOVE_UNLOCK_KIT_FLAG_ONLY
    static const u8 sText_NeedFieldKit[] = _("You need the Field Kit upgrade\nto use that.");
    return sText_NeedFieldKit;
#elif CUSTOM_FIELD_MOVE_UNLOCK_MODE == CUSTOM_FIELD_MOVE_UNLOCK_BADGE_COUNT_ONLY
    return gFieldMoveUnlocks[BADGE_UNLOCK].lockedMessage;
#else
    static const u8 sText_NeedFieldKitOrBadges[] = _("You need more Badges or the\nField Kit upgrade to use that.");
    return sText_NeedFieldKitOrBadges;
#endif
}

/*
 * Return TRUE when Town Map / PokeNav Region Map R-button Fly should be enabled.
 * Tracks CustomFieldMove_IsUnlocked(FIELD_MOVE_FLY) so both 6-badge and Field Kit
 * unlocks work seamlessly on the region map.
 */
bool32 CustomFieldMove_CanPokeRiderFly(void)
{
#if CUSTOM_FIELD_MOVE_MODERNIZATION && CUSTOM_POKE_RIDER_FOLLOWS_FIELD_KIT
    return CustomFieldMove_IsUnlocked(FIELD_MOVE_FLY);
#else
    return FlagGet(OW_FLAG_POKE_RIDER);
#endif
}

/*
 * Enable FLAG_SYS_USE_FLASH automatically during cave map load once Flash is
 * unlocked, avoiding manual field-effect fade collisions.
 */
void CustomFieldMove_TryAutoFlashOnMapLoad(void)
{
    if (CustomFieldMove_UsesModernUnlock(FIELD_MOVE_FLASH)
     && gMapHeader.cave
     && !FlagGet(FLAG_SYS_USE_FLASH)
     && CustomFieldMove_IsUnlocked(FIELD_MOVE_FLASH))
    {
        FlagSet(FLAG_SYS_USE_FLASH);
    }
}

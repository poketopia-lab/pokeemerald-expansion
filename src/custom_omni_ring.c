#include "global.h"
#include "config/battle.h"
#include "custom/omni_ring.h"
#include "item.h"
#include "constants/items.h"

#if CUSTOM_OMNI_RING

/*
 * Return TRUE if ITEM_OMNI_RING is present in the player bag.
 * Note: Separate helper avoids coupling upstream callers directly to the item ID.
 */
bool32 CustomOmniRing_HasRing(void)
{
    // Read bag state directly; Key Items cannot be consumed in battle.
    return CheckBagHasItem(ITEM_OMNI_RING, 1);
}

/*
 * Return TRUE when the player holds ITEM_OMNI_RING and gimmick is one of the
 * five battle gimmicks covered by the all-in-one bracelet.
 * Does not check Colosseum facility rules; HasPlayerUnlockedGimmick() applies
 * CustomColosseum_IsGimmickAllowed() before calling this function.
 */
bool32 CustomOmniRing_IsGimmickUnlocked(enum Gimmick gimmick)
{
    // Reject non-gimmick sentinel and out-of-range enum values.
    if (gimmick == GIMMICK_NONE || gimmick >= GIMMICKS_COUNT)
        return FALSE;

    // Require the Omni Ring Key Item in bag; callers fall back to legacy rings otherwise.
    if (!CustomOmniRing_HasRing())
        return FALSE;

    switch (gimmick)
    {
    case GIMMICK_MEGA:
    case GIMMICK_ULTRA_BURST:
    case GIMMICK_Z_MOVE:
    case GIMMICK_DYNAMAX:
    case GIMMICK_TERA:
        return TRUE;
    default:
        // Unknown future upstream gimmick values fail closed until reviewed.
        return FALSE;
    }
}

#endif // CUSTOM_OMNI_RING

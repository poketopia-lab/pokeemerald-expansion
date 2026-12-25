#ifndef GUARD_CUSTOM_OMNI_RING_H
#define GUARD_CUSTOM_OMNI_RING_H

#include "battle_gimmick.h"

/*
 * Omni Ring (Champions-inspired all-in-one gimmick bracelet).
 *
 * Contract:
 *   When CUSTOM_OMNI_RING is TRUE and the player holds ITEM_OMNI_RING in the
 *   Key Items pocket, all 5 battle gimmicks (Mega Evolution, Ultra Burst,
 *   Z-Move, Dynamax, and Terastallization) are unlocked for normal battles.
 *   Colosseum facility rules remain authoritative inside Colosseum battles
 *   because HasPlayerUnlockedGimmick() checks CustomColosseum_IsBattleActive()
 *   before consulting this module.
 *
 *   Paired battle overrides in include/custom/battle_overrides.h:
 *   - B_TERA_ORB_ALWAYS_CHARGED = TRUE (no Pokemon Center recharge needed)
 *   - CUSTOM_DYNAMAX_ALWAYS_ENABLED = TRUE (no per-map B_FLAG_DYNAMAX_BATTLE)
 *   Per-battle usage remains strictly once per battle via upstream
 *   HasTrainerUsedGimmick().
 */

#ifndef CUSTOM_OMNI_RING
#define CUSTOM_OMNI_RING TRUE
#endif

/*
 * Return TRUE if the player currently holds ITEM_OMNI_RING in their bag.
 * Precondition: gSaveBlock1Ptr->bag is initialized.
 * Postcondition: Read-only; does not modify bag or save state.
 */
bool32 CustomOmniRing_HasRing(void);

/*
 * Return TRUE if gimmick is one of the 5 supported battle gimmicks and the
 * player holds ITEM_OMNI_RING.
 * Abnormal cases: Returns FALSE for GIMMICK_NONE or any value >= GIMMICKS_COUNT.
 * Precondition: gSaveBlock1Ptr->bag is initialized.
 * Postcondition: Read-only; caller still enforces per-battle usage limits and
 *   facility restrictions (see HasPlayerUnlockedGimmick).
 */
bool32 CustomOmniRing_IsGimmickUnlocked(enum Gimmick gimmick);

#endif // GUARD_CUSTOM_OMNI_RING_H

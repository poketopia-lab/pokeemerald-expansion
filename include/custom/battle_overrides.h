#ifndef GUARD_CUSTOM_BATTLE_OVERRIDES_H
#define GUARD_CUSTOM_BATTLE_OVERRIDES_H

/*
 * Disable catch-swap HM lock because HM field moves no longer depend on party
 * Pokémon knowing the move.
 */
#ifndef B_CATCH_SWAP_CHECK_HMS
#error "Upstream B_CATCH_SWAP_CHECK_HMS macro was renamed or removed"
#endif
#undef B_CATCH_SWAP_CHECK_HMS
#define B_CATCH_SWAP_CHECK_HMS FALSE

/*
 * Enable automatic party healing after victorious standard trainer battles
 * (runtime toggleable via CustomSaveData.customFlags bit 1).
 */
#ifndef CUSTOM_TRAINER_BATTLE_AFTERCARE
#define CUSTOM_TRAINER_BATTLE_AFTERCARE TRUE
#endif

#endif // GUARD_CUSTOM_BATTLE_OVERRIDES_H

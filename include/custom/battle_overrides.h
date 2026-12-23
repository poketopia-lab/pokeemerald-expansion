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

/*
 * Enable automatic 720x480 HPT1 Team Preview before qualifying trainer and
 * Battle Frontier facility battles on Poketopia-extended mGBA (runtime
 * toggleable via CustomSaveData.customFlags bit 2). Standard mGBA and real GBA
 * hardware automatically bypass via CustomMgbaExt_Probe().
 */
#ifndef CUSTOM_BATTLE_TEAM_PREVIEW
#define CUSTOM_BATTLE_TEAM_PREVIEW TRUE
#endif

#endif // GUARD_CUSTOM_BATTLE_OVERRIDES_H

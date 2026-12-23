#ifndef GUARD_CUSTOM_FIELD_QOL_H
#define GUARD_CUSTOM_FIELD_QOL_H

#include "global.h"

/*
 * Field QoL helpers:
 * - Step-only wild encounter toggle backed by FLAG_NO_ENCOUNTER (WE_FLAG_NO_ENCOUNTER).
 * - Post-trainer-battle party heal aftercare backed by CustomSaveData.customFlags bit 1
 *   (default ON, runtime toggleable without changing SaveBlock3 layout).
 */

bool32 CustomFieldQoL_IsNoEncounterEnabled(void);
void CustomFieldQoL_SetNoEncounter(bool32 enabled);
bool32 CustomFieldQoL_ToggleNoEncounter(void);

bool32 CustomFieldQoL_IsTrainerAftercareEnabled(void);
void CustomFieldQoL_SetTrainerAftercare(bool32 enabled);
bool32 CustomFieldQoL_ToggleTrainerAftercare(void);

bool32 CustomFieldQoL_ShouldHealAfterTrainerBattle(void);
void CustomFieldQoL_ApplyTrainerBattleAftercare(void);

/* Script callnative entry points for debug toggles (result stored in VAR_RESULT). */
void CustomFieldQoL_ScriptToggleNoEncounter(void);
void CustomFieldQoL_ScriptToggleTrainerAftercare(void);

#endif // GUARD_CUSTOM_FIELD_QOL_H

#include "global.h"
#include "battle.h"
#include "battle_pyramid.h"
#include "battle_setup.h"
#include "config/battle.h"
#include "config/wild_encounter.h"
#include "custom/field_qol.h"
#include "custom/save_data.h"
#include "event_data.h"
#include "follower_npc.h"
#include "pokemon.h"
#include "script_pokemon_util.h"
#include "trainer_hill.h"
#include "constants/battle.h"
#include "constants/flags.h"
#include "constants/opponents.h"

/*
 * Return TRUE when step-only wild encounter suppression is active.
 */
bool32 CustomFieldQoL_IsNoEncounterEnabled(void)
{
#if WE_FLAG_NO_ENCOUNTER != 0
    return FlagGet(WE_FLAG_NO_ENCOUNTER);
#else
    return FALSE;
#endif
}

/*
 * Explicitly enable or disable step-only wild encounter suppression.
 */
void CustomFieldQoL_SetNoEncounter(bool32 enabled)
{
#if WE_FLAG_NO_ENCOUNTER != 0
    if (enabled)
        FlagSet(WE_FLAG_NO_ENCOUNTER);
    else
        FlagClear(WE_FLAG_NO_ENCOUNTER);
#else
    (void)enabled;
#endif
}

/*
 * Invert step-only wild encounter suppression and return the new state.
 */
bool32 CustomFieldQoL_ToggleNoEncounter(void)
{
    bool32 next = !CustomFieldQoL_IsNoEncounterEnabled();
    CustomFieldQoL_SetNoEncounter(next);
    return next;
}

/*
 * Return TRUE when automatic post-trainer-battle healing is enabled.
 * Uses inverted bit semantics (0 = ON default, 1 = OFF) in CustomSaveData.customFlags
 * so existing v4 saves enable aftercare cleanly without schema migration.
 */
bool32 CustomFieldQoL_IsTrainerAftercareEnabled(void)
{
#if CUSTOM_TRAINER_BATTLE_AFTERCARE
    return !CustomSave_GetFlag(CUSTOM_SAVE_FLAG_TRAINER_AFTERCARE_OFF);
#else
    return FALSE;
#endif
}

/*
 * Set the runtime toggle for post-trainer-battle healing.
 */
void CustomFieldQoL_SetTrainerAftercare(bool32 enabled)
{
#if CUSTOM_TRAINER_BATTLE_AFTERCARE
    if (enabled)
        CustomSave_ClearFlag(CUSTOM_SAVE_FLAG_TRAINER_AFTERCARE_OFF);
    else
        CustomSave_SetFlag(CUSTOM_SAVE_FLAG_TRAINER_AFTERCARE_OFF);
#else
    (void)enabled;
#endif
}

/*
 * Invert post-trainer-battle healing and return the new state.
 */
bool32 CustomFieldQoL_ToggleTrainerAftercare(void)
{
    bool32 next = !CustomFieldQoL_IsTrainerAftercareEnabled();
    CustomFieldQoL_SetTrainerAftercare(next);
    return next;
}

/*
 * Decide whether the just-finished battle qualifies for automatic party healing.
 * Restricted strictly to victorious standard trainer battles, excluding Link,
 * Battle Frontier, Battle Pyramid, Trainer Hill, Early Rival, Secret Base, and
 * Follower-partner battles (which have their own heal contracts).
 */
bool32 CustomFieldQoL_ShouldHealAfterTrainerBattle(void)
{
    if (!CustomFieldQoL_IsTrainerAftercareEnabled())
        return FALSE;
    if (gBattleOutcome != B_OUTCOME_WON)
        return FALSE;
    if (!(gBattleTypeFlags & BATTLE_TYPE_TRAINER))
        return FALSE;
    if (gBattleTypeFlags & (BATTLE_TYPE_LINK | BATTLE_TYPE_RECORDED_LINK | BATTLE_TYPE_FRONTIER))
        return FALSE;
    if (CurrentBattlePyramidLocation() != PYRAMID_LOCATION_NONE || InTrainerHillChallenge())
        return FALSE;
    if (TRAINER_BATTLE_PARAM.earlyRival)
        return FALSE;
    if (TRAINER_BATTLE_PARAM.opponentA == TRAINER_SECRET_BASE)
        return FALSE;
    if (FollowerNPCIsBattlePartner())
        return FALSE;
    return TRUE;
}

/*
 * Heal the player's party after a qualifying normal trainer battle victory.
 */
void CustomFieldQoL_ApplyTrainerBattleAftercare(void)
{
    if (CustomFieldQoL_ShouldHealAfterTrainerBattle())
        HealPlayerParty();
}

/*
 * Script callnative wrapper toggling step-only no-encounter mode and writing
 * the resulting state (TRUE/FALSE) to VAR_RESULT.
 */
void CustomFieldQoL_ScriptToggleNoEncounter(void)
{
    gSpecialVar_Result = CustomFieldQoL_ToggleNoEncounter();
}

/*
 * Script callnative wrapper toggling trainer-battle aftercare healing and
 * writing the resulting state (TRUE/FALSE) to VAR_RESULT.
 */
void CustomFieldQoL_ScriptToggleTrainerAftercare(void)
{
    gSpecialVar_Result = CustomFieldQoL_ToggleTrainerAftercare();
}

#include "global.h"
#include "event_data.h"
#include "custom/colosseum.h"
#include "custom/debug.h"
#include "custom/economy.h"
#include "custom/owned_items.h"
#include "custom/poketopia_home.h"
#include "custom/save_data.h"

void CustomDebug_ScriptSoftResetKeepQuest(void)
{
    CustomHome_SoftResetKeepQuest();
}

void CustomDebug_ScriptResetItemsAndPacks(void)
{
    // Clear pack unlock bits before wiping ownedItemFlags so EnsureSaveReady() cannot backfill them.
#if CUSTOM_COLOSSEUM
    CustomColosseum_ResetItemPacks();
#endif
    CustomOwnedItems_ResetItemsAndBagNonKey();
}

void CustomDebug_ScriptClearPartyHeldItems(void)
{
    CustomHome_ClearPartyHeldItems();
}

void CustomDebug_ScriptResetPartyToStarters(void)
{
    CustomHome_ResetPartyToStarters();
}

void CustomDebug_ScriptToggleSandboxUnlock(void)
{
#if CUSTOM_COLOSSEUM
    bool32 nextEnabled = !CustomColosseum_IsSandboxUnlocked();

    CustomColosseum_SetSandboxUnlocked(nextEnabled);
    gSpecialVar_Result = nextEnabled ? TRUE : FALSE;
#else
    gSpecialVar_Result = FALSE;
#endif
}

void CustomDebug_ScriptToggleItemPackFree(void)
{
#if CUSTOM_ECONOMY
    bool32 nextEnabled = !CustomEconomy_GetCategoryFreeFlag(CUSTOM_ECON_CAT_ITEM_PACK);

    CustomEconomy_SetCategoryFreeFlag(CUSTOM_ECON_CAT_ITEM_PACK, nextEnabled);
    gSpecialVar_Result = nextEnabled ? TRUE : FALSE;
#else
    gSpecialVar_Result = FALSE;
#endif
}

Debug_EventScript_Poketopia_SoftReset::
	msgbox Debug_Text_Poketopia_SoftResetConfirm, MSGBOX_YESNO
	goto_if_eq VAR_RESULT, NO, Debug_EventScript_Poketopia_Cancelled
	callnative CustomDebug_ScriptSoftResetKeepQuest
	playse SE_SUCCESS
	msgbox Debug_Text_Poketopia_SoftResetDone, MSGBOX_DEFAULT
	releaseall
	end

Debug_EventScript_Poketopia_ResetItemsPacks::
	msgbox Debug_Text_Poketopia_ResetItemsConfirm, MSGBOX_YESNO
	goto_if_eq VAR_RESULT, NO, Debug_EventScript_Poketopia_Cancelled
	callnative CustomDebug_ScriptResetItemsAndPacks
	playse SE_SUCCESS
	msgbox Debug_Text_Poketopia_ResetItemsDone, MSGBOX_DEFAULT
	releaseall
	end

Debug_EventScript_Poketopia_ClearPartyItems::
	msgbox Debug_Text_Poketopia_ClearPartyItemsConfirm, MSGBOX_YESNO
	goto_if_eq VAR_RESULT, NO, Debug_EventScript_Poketopia_Cancelled
	callnative CustomDebug_ScriptClearPartyHeldItems
	playse SE_SUCCESS
	msgbox Debug_Text_Poketopia_ClearPartyItemsDone, MSGBOX_DEFAULT
	releaseall
	end

Debug_EventScript_Poketopia_ResetStarters::
	msgbox Debug_Text_Poketopia_ResetStartersConfirm, MSGBOX_YESNO
	goto_if_eq VAR_RESULT, NO, Debug_EventScript_Poketopia_Cancelled
	callnative CustomDebug_ScriptResetPartyToStarters
	playse SE_SUCCESS
	msgbox Debug_Text_Poketopia_ResetStartersDone, MSGBOX_DEFAULT
	releaseall
	end

Debug_EventScript_Poketopia_ToggleSandbox::
	callnative CustomDebug_ScriptToggleSandboxUnlock
	goto_if_eq VAR_RESULT, TRUE, Debug_EventScript_Poketopia_SandboxOn
	msgbox Debug_Text_Poketopia_SandboxOff, MSGBOX_DEFAULT
	releaseall
	end

Debug_EventScript_Poketopia_SandboxOn:
	msgbox Debug_Text_Poketopia_SandboxOn, MSGBOX_DEFAULT
	releaseall
	end

Debug_EventScript_Poketopia_TogglePackFree::
	callnative CustomDebug_ScriptToggleItemPackFree
	goto_if_eq VAR_RESULT, TRUE, Debug_EventScript_Poketopia_PackFreeOn
	msgbox Debug_Text_Poketopia_PackFreeOff, MSGBOX_DEFAULT
	releaseall
	end

Debug_EventScript_Poketopia_PackFreeOn:
	msgbox Debug_Text_Poketopia_PackFreeOn, MSGBOX_DEFAULT
	releaseall
	end

Debug_EventScript_Poketopia_Cancelled:
	msgbox Debug_Text_Poketopia_Cancelled, MSGBOX_DEFAULT
	releaseall
	end

Debug_Text_Poketopia_SoftResetConfirm:
	.string "Soft Reset (NG+) resets items,\n"
	.string "packs, money, BP, and party.\p"
	.string "Quests, cups, PC boxes, and key\n"
	.string "items stay intact. Proceed?$"

Debug_Text_Poketopia_SoftResetDone:
	.string "Soft Reset (NG+) complete.\n"
	.string "Party set to 6 Kanto starters.$"

Debug_Text_Poketopia_ResetItemsConfirm:
	.string "Reset owned items, non-key bag,\n"
	.string "and BP item pack unlocks?\p"
	.string "Quests, cups, key items, money,\n"
	.string "and BP stay intact. Proceed?$"

Debug_Text_Poketopia_ResetItemsDone:
	.string "Owned items and BP item pack\n"
	.string "unlocks were reset.$"

Debug_Text_Poketopia_ClearPartyItemsConfirm:
	.string "Remove held items from all\n"
	.string "party POKéMON?$"

Debug_Text_Poketopia_ClearPartyItemsDone:
	.string "Party held items were cleared.$"

Debug_Text_Poketopia_ResetStartersConfirm:
	.string "Replace current party with the\n"
	.string "6 Kanto starter POKéMON?\p"
	.string "PC boxes stay intact. Proceed?$"

Debug_Text_Poketopia_ResetStartersDone:
	.string "Party reset to 6 Kanto starters.$"

Debug_Text_Poketopia_SandboxOn:
	.string "Sandbox All-Unlock: ON$"

Debug_Text_Poketopia_SandboxOff:
	.string "Sandbox All-Unlock: OFF$"

Debug_Text_Poketopia_PackFreeOn:
	.string "Item Pack Free Mode: ON$"

Debug_Text_Poketopia_PackFreeOff:
	.string "Item Pack Free Mode: OFF$"

Debug_Text_Poketopia_Cancelled:
	.string "Cancelled.$"

PoketopiaLobby_MapScripts::
	map_script MAP_SCRIPT_ON_TRANSITION, PoketopiaLobby_OnTransition
	map_script MAP_SCRIPT_ON_WARP_INTO_MAP_TABLE, PoketopiaLobby_OnWarp
	.byte 0

PoketopiaLobby_OnTransition:
	callnative CustomColosseumLobby_ScriptEnsureReturnWarp
	end

PoketopiaLobby_OnWarp:
	map_script_2 VAR_TEMP_1, 0, PoketopiaLobby_EventScript_TurnPlayerNorth
	.2byte 0

PoketopiaLobby_EventScript_TurnPlayerNorth::
	setvar VAR_TEMP_1, 1
	turnobject LOCALID_PLAYER, DIR_NORTH
	end

@ ============================================================================
@ Center Desk: Poketopia Colosseum Reception (HPT7)
@ ============================================================================
PoketopiaLobby_EventScript_ColosseumReception::
	lock
	faceplayer
	setvar VAR_0x8004, 0
	callnative CustomColosseumUi_ScriptLaunchTab
	compare VAR_RESULT, FALSE
	goto_if_eq PoketopiaLobby_EventScript_NeedsHdHost
	release
	end

@ ============================================================================
@ Left Counter: Build & Care Staff (HPT2 / HPT3 / HPT4 / Heal)
@ ============================================================================
PoketopiaLobby_EventScript_BuildCounter::
	lock
	faceplayer
	message PoketopiaLobby_Text_BuildCounterWelcome
	waitmessage
	dynmultipush PoketopiaLobby_Text_MenuBattleTeams, 0
	dynmultipush PoketopiaLobby_Text_MenuStatusEditor, 1
	dynmultipush PoketopiaLobby_Text_MenuMoveEditor, 2
	dynmultipush PoketopiaLobby_Text_MenuHealParty, 3
	dynmultipush PoketopiaLobby_Text_MenuCancel, 4
	dynmultistack 0, 0, FALSE, 5, 0, 0, DYN_MULTICHOICE_CB_NONE
	closemessage
	switch VAR_RESULT
	case 0, PoketopiaLobby_EventScript_OpenBattleTeams
	case 1, PoketopiaLobby_EventScript_OpenStatusEditor
	case 2, PoketopiaLobby_EventScript_OpenMoveEditor
	case 3, PoketopiaLobby_EventScript_HealParty
	goto PoketopiaLobby_EventScript_CounterGoodbye
	end

PoketopiaLobby_EventScript_OpenBattleTeams:
	callnative CustomTeamEditor_ScriptLaunchNoSeed
	compare VAR_RESULT, FALSE
	goto_if_eq PoketopiaLobby_EventScript_NeedsHdHost
	release
	end

PoketopiaLobby_EventScript_OpenStatusEditor:
	callnative CustomStateEditorUi_ScriptLaunchNoSeed
	compare VAR_RESULT, 0
	goto_if_eq PoketopiaLobby_EventScript_NeedsHdHost
	compare VAR_RESULT, 2
	goto_if_eq PoketopiaLobby_EventScript_NoEditablePokemon
	release
	end

PoketopiaLobby_EventScript_OpenMoveEditor:
	callnative CustomMoveEditorUi_ScriptLaunchNoSeed
	compare VAR_RESULT, 0
	goto_if_eq PoketopiaLobby_EventScript_NeedsHdHost
	compare VAR_RESULT, 2
	goto_if_eq PoketopiaLobby_EventScript_NoEditablePokemon
	release
	end

PoketopiaLobby_EventScript_HealParty:
	callnative CustomColosseumLobby_ScriptHasParty
	compare VAR_RESULT, FALSE
	goto_if_eq PoketopiaLobby_EventScript_NoPartyToHeal
	special HealPlayerParty
	playfanfare MUS_HEAL
	waitfanfare
	msgbox PoketopiaLobby_Text_PartyHealed, MSGBOX_DEFAULT
	release
	end

PoketopiaLobby_EventScript_NoPartyToHeal:
	msgbox PoketopiaLobby_Text_NoPartyToHeal, MSGBOX_DEFAULT
	release
	end

PoketopiaLobby_EventScript_NoEditablePokemon:
	msgbox PoketopiaLobby_Text_NoEditablePokemon, MSGBOX_DEFAULT
	release
	end

@ ============================================================================
@ Right Counter: BP Exchange, Rental Teams & Records (HPT7 tabs)
@ ============================================================================
PoketopiaLobby_EventScript_BpRentalCounter::
	lock
	faceplayer
	callnative CustomColosseumLobby_ScriptBufferSummary
	message PoketopiaLobby_Text_BpCounterWelcome
	waitmessage
	dynmultipush PoketopiaLobby_Text_MenuBpExchange, 0
	dynmultipush PoketopiaLobby_Text_MenuRentalsSetup, 1
	dynmultipush PoketopiaLobby_Text_MenuCupRecords, 2
	dynmultipush PoketopiaLobby_Text_MenuColosseumGuide, 3
	dynmultipush PoketopiaLobby_Text_MenuCancel, 4
	dynmultistack 0, 0, FALSE, 5, 0, 0, DYN_MULTICHOICE_CB_NONE
	closemessage
	switch VAR_RESULT
	case 0, PoketopiaLobby_EventScript_OpenBpShop
	case 1, PoketopiaLobby_EventScript_OpenRentalsSetup
	case 2, PoketopiaLobby_EventScript_OpenCupRecords
	case 3, PoketopiaLobby_EventScript_ShowColosseumGuide
	goto PoketopiaLobby_EventScript_CounterGoodbye
	end

PoketopiaLobby_EventScript_OpenBpShop:
	setvar VAR_0x8004, 2
	callnative CustomColosseumUi_ScriptLaunchTab
	compare VAR_RESULT, FALSE
	goto_if_eq PoketopiaLobby_EventScript_NeedsHdHost
	release
	end

PoketopiaLobby_EventScript_OpenRentalsSetup:
	setvar VAR_0x8004, 1
	callnative CustomColosseumUi_ScriptLaunchTab
	compare VAR_RESULT, FALSE
	goto_if_eq PoketopiaLobby_EventScript_NeedsHdHost
	release
	end

PoketopiaLobby_EventScript_OpenCupRecords:
	setvar VAR_0x8004, 3
	callnative CustomColosseumUi_ScriptLaunchTab
	compare VAR_RESULT, FALSE
	goto_if_eq PoketopiaLobby_EventScript_NeedsHdHost
	release
	end

PoketopiaLobby_EventScript_ShowColosseumGuide:
	msgbox PoketopiaLobby_Text_ColosseumGuide, MSGBOX_DEFAULT
	release
	end

PoketopiaLobby_EventScript_CounterGoodbye:
	release
	end

PoketopiaLobby_EventScript_NeedsHdHost::
	msgbox PoketopiaLobby_Text_NeedsHdHost, MSGBOX_DEFAULT
	release
	end

@ ============================================================================
@ Right Lounge: Pokemon Scout Reception (HPTA: Gacha 3x3 & Direct Scout)
@ ============================================================================
PoketopiaLobby_EventScript_ScoutReception::
	lock
	faceplayer
	callnative CustomScoutUi_ScriptLaunch
	compare VAR_RESULT, FALSE
	goto_if_eq PoketopiaLobby_EventScript_NeedsHdHost
	release
	end

@ ============================================================================
@ Lounge NPC & Signs
@ ============================================================================
PoketopiaLobby_EventScript_LoungeTrainer::
	lock
	faceplayer
	call Common_EventScript_GiveOmniRing
	msgbox PoketopiaLobby_Text_LoungeTrainer, MSGBOX_DEFAULT
	release
	end

PoketopiaLobby_EventScript_RulesBoard::
	msgbox PoketopiaLobby_Text_RulesBoard, MSGBOX_SIGN
	end

PoketopiaLobby_EventScript_BuildSign::
	msgbox PoketopiaLobby_Text_BuildSign, MSGBOX_SIGN
	end

PoketopiaLobby_EventScript_ColosseumSign::
	msgbox PoketopiaLobby_Text_ColosseumSign, MSGBOX_SIGN
	end

PoketopiaLobby_EventScript_BpSign::
	msgbox PoketopiaLobby_Text_BpSign, MSGBOX_SIGN
	end

@ ============================================================================
@ Shared Early-Game Guide NPC Script (Littleroot & Hoenn Pokemon Centers)
@ ============================================================================
PoketopiaLobby_EventScript_GuideNpc::
	lock
	faceplayer
	msgbox PoketopiaLobby_Text_GuideOfferWarp, MSGBOX_YESNO
	compare VAR_RESULT, YES
	goto_if_ne PoketopiaLobby_EventScript_GuideDeclined
	callnative CustomColosseumLobby_ScriptPrepareWarp
	compare VAR_RESULT, FALSE
	goto_if_eq PoketopiaLobby_EventScript_GuideCannotWarp
	msgbox PoketopiaLobby_Text_GuideDeparting, MSGBOX_DEFAULT
	closemessage
	warp MAP_POKETOPIA_LOBBY, 10, 8
	waitstate
	release
	end

PoketopiaLobby_EventScript_GuideDeclined:
	msgbox PoketopiaLobby_Text_GuideDeclined, MSGBOX_DEFAULT
	release
	end

PoketopiaLobby_EventScript_GuideCannotWarp:
	msgbox PoketopiaLobby_Text_GuideCannotWarp, MSGBOX_DEFAULT
	release
	end

@ ============================================================================
@ Text Strings
@ ============================================================================
PoketopiaLobby_Text_BuildCounterWelcome:
	.string "Welcome to the BUILD & CARE DESK!\n"
	.string "How can I help prepare your team?$"

PoketopiaLobby_Text_MenuBattleTeams:
	.string "BATTLE TEAMS$"

PoketopiaLobby_Text_MenuStatusEditor:
	.string "STATUS EDITOR$"

PoketopiaLobby_Text_MenuMoveEditor:
	.string "MOVE EDITOR$"

PoketopiaLobby_Text_MenuHealParty:
	.string "HEAL PARTY$"

PoketopiaLobby_Text_MenuCancel:
	.string "CANCEL$"

PoketopiaLobby_Text_PartyHealed:
	.string "Your POKeMON are fully restored!\n"
	.string "Good luck in the COLOSSEUM!$"

PoketopiaLobby_Text_NoPartyToHeal:
	.string "You don't have any POKeMON with you\n"
	.string "yet. Rental teams are ready to play!$"

PoketopiaLobby_Text_NoEditablePokemon:
	.string "You don't have any POKeMON in your\n"
	.string "party or PC boxes yet.\p"
	.string "Try a Rental Team at the center desk!$"

PoketopiaLobby_Text_BpCounterWelcome:
	.string "BP & RENTAL DESK\n"
	.string "Current BP: {STR_VAR_1} BP  Wins: {STR_VAR_2}$"

PoketopiaLobby_Text_MenuBpExchange:
	.string "BP EXCHANGE$"

PoketopiaLobby_Text_MenuRentalsSetup:
	.string "RENTALS & RULES$"

PoketopiaLobby_Text_MenuCupRecords:
	.string "CUP RECORDS$"

PoketopiaLobby_Text_MenuColosseumGuide:
	.string "COLOSSEUM INFO$"

PoketopiaLobby_Text_ColosseumGuide:
	.string "POKeTOPIA COLOSSEUM features 5 themed\n"
	.string "cups, each a 7-battle challenge.\p"
	.string "Every cup supports SINGLES (6->3) and\n"
	.string "DOUBLES (6->4) at Lv. 50.\p"
	.string "Use your Party, Battle Teams, or free\n"
	.string "Rental Teams, and spend BP on passes\l"
	.string "and item packs!\p"
	.string "You can also toggle SANDBOX UNLOCK\n"
	.string "in the OPTION menu at any time.$"

PoketopiaLobby_Text_NeedsHdHost:
	.string "This terminal requires the POKeTOPIA\n"
	.string "HD display host (mgba-poketopia).$"

PoketopiaLobby_Text_LoungeTrainer:
	.string "Step onto the mat behind you whenever\n"
	.string "you want to return to your journey.\p"
	.string "Even if you save right here, the exit\n"
	.string "still remembers where you came from!$"

PoketopiaLobby_Text_RulesBoard:
	.string "POKeTOPIA COLOSSEUM RULES\n"
	.string "- 5 Cups x 7 Battles (Leader on 7th)\p"
	.string "- Lv. 50 Flat, Item & Species Clauses\n"
	.string "- SINGLES 6->3 / DOUBLES 6->4\p"
	.string "- Left: Teams, Status, Moves & Heal\n"
	.string "- Center: Enter Colosseum\l"
	.string "- Right: BP Exchange & Rentals$"

PoketopiaLobby_Text_BuildSign:
	.string "LEFT DESK: BUILD & CARE\n"
	.string "Battle Teams, Status, Moves & Heal.$"

PoketopiaLobby_Text_ColosseumSign:
	.string "CENTER DESK: POKeTOPIA COLOSSEUM\n"
	.string "Enter the 5-Cup 7-Battle Challenge!$"

PoketopiaLobby_Text_BpSign:
	.string "RIGHT DESK: BP & RENTALS\n"
	.string "BP Exchange, Rentals & Cup Records.$"

PoketopiaLobby_Text_GuideOfferWarp:
	.string "Welcome! I'm the POKeTOPIA GUIDE.\n"
	.string "Would you like a direct shuttle to\l"
	.string "the POKeTOPIA COLOSSEUM LOBBY?$"

PoketopiaLobby_Text_GuideDeparting:
	.string "Right away! Step onto the lobby exit\n"
	.string "mat anytime to return right here.$"

PoketopiaLobby_Text_GuideDeclined:
	.string "Anytime! Rental teams are always\n"
	.string "waiting whenever you want to battle.$"

PoketopiaLobby_Text_GuideCannotWarp:
	.string "Sorry, shuttle access isn't available\n"
	.string "from this location right now.$"

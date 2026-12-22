
CustomPoryscriptSample_MapScripts::
	map_script MAP_SCRIPT_ON_TRANSITION, CustomPoryscriptSample_OnTransition
	.byte 0

CustomPoryscriptSample_OnTransition::
	setflag FLAG_TEMP_1
	end


CustomPoryscriptSample_GreetingNpc::
	lock
	faceplayer
	goto_if_set FLAG_TEMP_1, CustomPoryscriptSample_GreetingNpc_2
	msgbox CustomPoryscriptSample_GreetingNpc_Text_1
CustomPoryscriptSample_GreetingNpc_1:
	release
	end

CustomPoryscriptSample_GreetingNpc_2:
	msgbox CustomPoryscriptSample_GreetingNpc_Text_0
	goto CustomPoryscriptSample_GreetingNpc_1


CustomPoryscriptSample_GreetingNpc_Text_0:
	.string "Welcome to the Poketopia facility.$"

CustomPoryscriptSample_GreetingNpc_Text_1:
	.string "Preparing battle rules...$"

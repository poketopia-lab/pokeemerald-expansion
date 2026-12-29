#ifndef GUARD_CUSTOM_GENERAL_OVERRIDES_H
#define GUARD_CUSTOM_GENERAL_OVERRIDES_H

/*
 * Gate optional mGBA host extension I/O calls behind an integer TRUE/FALSE macro
 * so vanilla mGBA builds and upstream merges remain isolated.
 */
#ifndef CUSTOM_MGBA_EXT
#define CUSTOM_MGBA_EXT TRUE
#endif

/*
 * Keep the Main Menu HPT1 demo trigger opt-in so booting into normal gameplay
 * on modified mGBA does not leave the PoC overlay covering the overworld.
 */
#ifndef CUSTOM_MGBA_EXT_MAIN_MENU_DEMO
#define CUSTOM_MGBA_EXT_MAIN_MENU_DEMO FALSE
#endif

/*
 * Enable the extensible, vertically scrollable Option Menu with category tabs,
 * live frame preview, and runtime Poketopia QoL toggles.
 */
#ifndef CUSTOM_OPTION_MENU
#define CUSTOM_OPTION_MENU TRUE
#endif

/*
 * Enable the 720x480 HD Battle Team Preset Editor (HPT2) accessible from the
 * Start Menu on Poketopia-extended mGBA and via Debug Scripts.
 */
#ifndef CUSTOM_TEAM_EDITOR
#define CUSTOM_TEAM_EDITOR TRUE
#endif

/*
 * Enable the Champions ability-point stat formula (0..32 per stat, total <= 66,
 * flat +1/point before nature) and the status-editor core validation/mutation API.
 */
#ifndef CUSTOM_STATE_EDITOR
#define CUSTOM_STATE_EDITOR TRUE
#endif

/*
 * Enable the all-generation move-editor core API (level-up, pre-evo, egg,
 * historical TM/tutor pool, form-specific moves, Smeargle sketchable pool, and PP Max).
 */
#ifndef CUSTOM_MOVE_EDITOR
#define CUSTOM_MOVE_EDITOR TRUE
#endif

/*
 * Enable the 720x480 in-battle Field State HD HUD (HPT5) toggled via [ZL]
 * during player action/move/target selection on Poketopia-extended mGBA.
 */
#ifndef CUSTOM_BATTLE_HUD
#define CUSTOM_BATTLE_HUD TRUE
#endif

/*
 * Enable multi-gimmick candidate tracking, simultaneous GBA trigger display,
 * and SELECT/R cycling (START toggles ON/OFF) when two or more gimmicks are usable.
 */
#ifndef CUSTOM_GIMMICK_SELECT
#define CUSTOM_GIMMICK_SELECT TRUE
#endif

/*
 * Enable the standalone Poketopia Colosseum battle facility core (7-battle cups,
 * Singles 6->3 & Doubles 6->4, theme colosseum rules, rental teams, BP progression,
 * and isolated AI/gimmick/trainer battle hooks without modifying vanilla Frontier).
 */
#ifndef CUSTOM_COLOSSEUM
#define CUSTOM_COLOSSEUM TRUE
#endif

/*
 * Enable the 720x480 HD Battle Command UI & top-left Surrender confirmation
 * dialog (HPT8) on Poketopia-extended mGBA with full vanilla 240x160 fallback.
 */
#ifndef CUSTOM_BATTLE_HD_UI
#define CUSTOM_BATTLE_HD_UI TRUE
#endif

/*
 * Enable the dual-currency economy layer (vanilla Money for Scout, existing
 * SaveBlock3 BP for item packs / move edits / status edits) with per-category
 * free-mode toggles and centralized ROM price tables.
 */
#ifndef CUSTOM_ECONOMY
#define CUSTOM_ECONOMY TRUE
#endif

/*
 * Enable the Poketopia Scout core (9-candidate no-duplicate rarity gacha &
 * direct catalog scout gated by Colosseum cup clears).
 */
#ifndef CUSTOM_SCOUT
#define CUSTOM_SCOUT TRUE
#endif

/*
 * Enable the 720x480 HD Party Screen (HPT9) for Field Party (Emerald palette)
 * and In-Battle Switch Party (Stadium palette + 6-slot opponent reveal tracker)
 * on Poketopia-extended mGBA, keeping vanilla 240x160 intact on stock mGBA.
 */
#ifndef CUSTOM_PARTY_HD_UI
#define CUSTOM_PARTY_HD_UI TRUE
#endif

/*
 * Enable the standalone CB2_PoketopiaHome dashboard (HPTC) booting directly
 * from New Game / Continue on Poketopia-extended mGBA while keeping stock
 * mGBA and optional field-mode switching intact.
 */
#ifndef CUSTOM_POKETOPIA_HOME
#define CUSTOM_POKETOPIA_HOME TRUE
#endif

/*
 * Enable the 720x480 HD Pokemon Box & Party Organizer screen (HPTD, 0x000D)
 * providing move/swap, sort, cross-box filtering, safe release, and direct
 * embedded HPT3/HPT4 training without overworld PC fade transitions.
 */
#ifndef CUSTOM_BOX_HD_UI
#define CUSTOM_BOX_HD_UI TRUE
#endif

/*
 * Enable the Poketopia Quest System (SaveBlock3 v6 persistent completion/claim
 * bitsets, 16 battle/training counters, simultaneous multi-quest auto-evaluation,
 * HPTF top-right cascade toast queue, and HPTE 720x480 quest board).
 */
#ifndef CUSTOM_QUEST
#define CUSTOM_QUEST TRUE
#endif

/*
 * Enable the ROM species rank lookup tables, tier classification, Scout
 * eligibility flags, and pure-integer cost formatting core API.
 */
#ifndef CUSTOM_SPECIES_RANK
#define CUSTOM_SPECIES_RANK TRUE
#endif

/*
 * Enable runtime balance mode overrides (species stats/types/abilities, held
 * items, moves, and per-species bonus move lookup tables) gated behind
 * SaveBlock3 customFlags bits 24..29 (default OFF for vanilla parity).
 */
#ifndef CUSTOM_BALANCE
#define CUSTOM_BALANCE TRUE
#endif

/*
 * Enable the 2nd passive ability system (ROM lookup table, battle lifecycle
 * state tracking, fair-play disclosure, Option Menu toggle, and 464 B HD UI
 * packet synchronization) gated behind SaveBlock3 customFlags bit 29
 * (default OFF for vanilla parity).
 */
#ifndef CUSTOM_PASSIVE_ABILITY
#define CUSTOM_PASSIVE_ABILITY TRUE
#endif

/*
 * Enable the 720x480 HD Japanese Pokemon Summary Screen (HPTI, 0x0012)
 * intercepting player-facing ShowPokemonSummaryScreen() calls on Poketopia
 * mGBA while preserving exact vanilla 240x160 behavior on stock mGBA.
 */
#ifndef CUSTOM_SUMMARY_HD_UI
#define CUSTOM_SUMMARY_HD_UI TRUE
#endif

/*
 * Enable Poketopia original abilities (ABILITY_CUSTOM_*) appended after
 * ABILITIES_COUNT_GEN9 so upstream Gen 9/10 additions never collide.
 */
#ifndef CUSTOM_ABILITIES
#define CUSTOM_ABILITIES TRUE
#endif

/*
 * Enable additional trainer front sprites imported from Pokabbie/pokeemerald-rogue
 * (expansion branch) appended after TRAINER_PIC_COUNT_VANILLA without shifting
 * upstream TrainerPicID values.
 */
#ifndef CUSTOM_TRAINER_SPRITES
#define CUSTOM_TRAINER_SPRITES TRUE
#endif

/*
 * Enable DP/Platinum and HGSS BGM tracks (142 songs) and DS DirectSound samples
 * imported from Pokabbie/pokeemerald-rogue (expansion branch) appended after
 * PH_NURSE_SOLO (609) without shifting upstream song IDs.
 */
#ifndef CUSTOM_DS_BGM
#define CUSTOM_DS_BGM TRUE
#endif

/*
 * Enable overworld trainer NPC sprites (154 regional/rival/team/misc NPCs)
 * imported from Pokabbie/pokeemerald-rogue (expansion branch) appended after
 * OBJ_EVENT_GFX_BREAKABLE_ROCK_FRLG without shifting upstream object event IDs.
 */
#ifndef CUSTOM_OVERWORLD_NPCS
#define CUSTOM_OVERWORLD_NPCS TRUE
#endif

/*
 * Enable the 720x480 HD Poketopia Pokedex UI (HPTK, command 0x0015) accessible
 * from Home Hub (FULL), Training editors HPT3/HPT4 (TRAINING_JUMP), Box UI,
 * and in-battle Party tracker HPT9 (BATTLE_RESTRICTED).
 */
#ifndef CUSTOM_POKEDEX_HD_UI
#define CUSTOM_POKEDEX_HD_UI TRUE
#endif

#endif // GUARD_CUSTOM_GENERAL_OVERRIDES_H

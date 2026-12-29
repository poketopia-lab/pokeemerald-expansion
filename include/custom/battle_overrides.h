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
 * Display opponent remaining HP percentage (100% / 1..99% / 0%) on native
 * GBA healthboxes (always visible below HP bar in Singles, START-toggled in
 * Doubles; paired with live 720x480 Doubles badges on Poketopia mGBA).
 */
#ifndef B_HP_PERCENTAGE_DISPLAY
#error "Upstream B_HP_PERCENTAGE_DISPLAY macro was renamed or removed"
#endif
#undef B_HP_PERCENTAGE_DISPLAY
#define B_HP_PERCENTAGE_DISPLAY TRUE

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

/*
 * Keep the Tera Orb permanently charged across battles so Terastallization is
 * usable once per battle without visiting a Pokemon Center.
 */
#ifndef B_TERA_ORB_ALWAYS_CHARGED
#error "Upstream B_TERA_ORB_ALWAYS_CHARGED macro was renamed or removed"
#endif
#undef B_TERA_ORB_ALWAYS_CHARGED
#define B_TERA_ORB_ALWAYS_CHARGED TRUE

/*
 * Bypass the per-map B_FLAG_DYNAMAX_BATTLE requirement so Dynamax is usable
 * once per battle whenever unlocked by Omni Ring or facility rules.
 */
#ifndef CUSTOM_DYNAMAX_ALWAYS_ENABLED
#define CUSTOM_DYNAMAX_ALWAYS_ENABLED TRUE
#endif

/*
 * Enable ITEM_OMNI_RING (Champions-inspired all-in-one gimmick bracelet)
 * unlocking Mega Evolution, Ultra Burst, Z-Move, Dynamax, and Terastallization
 * from a single Key Item.
 */
#ifndef CUSTOM_OMNI_RING
#define CUSTOM_OMNI_RING TRUE
#endif

/*
 * Keep Gym Badge stat boosts explicitly disabled regardless of future changes
 * to GEN_LATEST; progression uses quests/clear-checker goals instead of Badges.
 */
#ifndef B_BADGE_BOOST
#error "Upstream B_BADGE_BOOST macro was renamed or removed"
#endif
#undef B_BADGE_BOOST
#define B_BADGE_BOOST GEN_9

/*
 * Disable the Gen 8/9 missing-badge wild catch rate penalty so 0-badge Lv50
 * saves are not penalized if the player catches high-level wild Pokemon.
 */
#ifndef B_MISSING_BADGE_CATCH_MALUS
#error "Upstream B_MISSING_BADGE_CATCH_MALUS macro was renamed or removed"
#endif
#undef B_MISSING_BADGE_CATCH_MALUS
#define B_MISSING_BADGE_CATCH_MALUS GEN_7

/*
 * Disable badge-based disobedience across all battles (Colosseum, wild,
 * regular trainers, and outsider/traded Pokemon) so Lv50 starters and scouted
 * Pokemon always obey without Gym Badges.
 */
#ifndef CUSTOM_DISABLE_OBEDIENCE
#define CUSTOM_DISABLE_OBEDIENCE TRUE
#endif

/*
 * Bind B_FLAG_INVERSE_BATTLE to an unused Emerald system flag so Reverse
 * Colosseum (Phase C) can toggle official Inverse Battle type-chart inversion
 * strictly during active Reverse Colosseum battles with zero upstream C edits.
 * Under TESTING=1, include/config/test.h overrides this macro afterward.
 */
#ifndef B_FLAG_INVERSE_BATTLE
#error "Upstream B_FLAG_INVERSE_BATTLE macro was renamed or removed"
#endif
#undef B_FLAG_INVERSE_BATTLE
#define B_FLAG_INVERSE_BATTLE FLAG_UNUSED_0x8E6

/*
 * Default all battles (Colosseum, Opening Exhibition, Sparring, and regular
 * trainers) to Set battle style (no post-KO switch prompt), with an opt-in
 * default-OFF Switch Assist toggle (CustomSaveData.customFlags bit 23) for
 * struggling players in Singles battles.
 */
#ifndef CUSTOM_SHIFT_ASSIST
#define CUSTOM_SHIFT_ASSIST TRUE
#endif

/*
 * Enable Kanto (FRLG) presentation across Poketopia Home/Lobby BGM, per-cup
 * Colosseum battle/intermission/victory BGM, Kanto opponent rosters, and
 * Red/Leaf player battle back sprites using assets already linked in ROM.
 */
#ifndef CUSTOM_KANTO_PRESENTATION
#define CUSTOM_KANTO_PRESENTATION TRUE
#endif

/*
 * Compile Mega Evolution and Palafin Hero Form faint-retention entries into
 * form_change_tables.h so Champions Mode can toggle B_FAINTING_KEEPS_FORM
 * cleanly at runtime (src/pokemon.c checks GetConfig(B_FAINTING_KEEPS_FORM)).
 */
#ifndef B_FAINTING_KEEPS_FORM
#error "Upstream B_FAINTING_KEEPS_FORM macro was renamed or removed"
#endif
#undef B_FAINTING_KEEPS_FORM
#define B_FAINTING_KEEPS_FORM GEN_CHAMPIONS

/*
 * Enable ITEM_LEGEND_PLATE and its Legends: Arceus Judgment mechanics
 * (4-step type selection, in-battle Arceus form change, end-of-battle
 * revert to Normal, 1.2x Plate boost, and per-battle remembrance of
 * ability-based type immunities).
 */
#ifndef CUSTOM_LEGEND_PLATE
#define CUSTOM_LEGEND_PLATE TRUE
#endif

#endif // GUARD_CUSTOM_BATTLE_OVERRIDES_H

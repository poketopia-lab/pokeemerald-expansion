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

#endif // GUARD_CUSTOM_GENERAL_OVERRIDES_H

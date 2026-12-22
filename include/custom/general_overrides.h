#ifndef GUARD_CUSTOM_GENERAL_OVERRIDES_H
#define GUARD_CUSTOM_GENERAL_OVERRIDES_H

/*
 * Gate optional mGBA host extension I/O calls behind an integer TRUE/FALSE macro
 * so vanilla mGBA builds and upstream merges remain isolated.
 */
#ifndef CUSTOM_MGBA_EXT
#define CUSTOM_MGBA_EXT TRUE
#endif

#endif // GUARD_CUSTOM_GENERAL_OVERRIDES_H

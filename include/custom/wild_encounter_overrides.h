#ifndef GUARD_CUSTOM_WILD_ENCOUNTER_OVERRIDES_H
#define GUARD_CUSTOM_WILD_ENCOUNTER_OVERRIDES_H

/*
 * Enable step-only random wild encounter suppression via a dedicated system flag
 * (FLAG_NO_ENCOUNTER -> FLAG_UNUSED_0x8E5). Also lights up the built-in debug
 * menu No Encounter toggle without affecting fishing, Sweet Scent, or Rock Smash.
 */
#ifndef WE_FLAG_NO_ENCOUNTER
#error "Upstream WE_FLAG_NO_ENCOUNTER macro was renamed or removed"
#endif
#undef WE_FLAG_NO_ENCOUNTER
#define WE_FLAG_NO_ENCOUNTER FLAG_NO_ENCOUNTER

#endif // GUARD_CUSTOM_WILD_ENCOUNTER_OVERRIDES_H

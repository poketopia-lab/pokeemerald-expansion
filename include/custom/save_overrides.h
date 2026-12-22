#ifndef GUARD_CUSTOM_SAVE_OVERRIDES_H
#define GUARD_CUSTOM_SAVE_OVERRIDES_H

/*
 * Reclaim SaveBlock1 and SaveBlock2 space using official pokeemerald-expansion
 * FREE_* flags for a single-player, no-link, Lv50 Battle Frontier/Colosseum target.
 *
 * Every override guards #undef with #ifndef -> #error so upstream renames or
 * removals fail loudly at compile time instead of silently dropping the override.
 *
 * Intentionally NOT overridden:
 * - FREE_TRAINER_TOWER: guarded by IS_FRLG in include/global.h (0 bytes on Emerald).
 *
 * Save compatibility note:
 * Enabling these flags changes struct SaveBlock1 and struct SaveBlock2 layouts
 * and breaks compatibility with saves created before this change.
 */

// SaveBlock1: unused Pokedex filler (measured -52 B)
#ifndef FREE_EXTRA_SEEN_FLAGS_SAVEBLOCK1
#error "FREE_EXTRA_SEEN_FLAGS_SAVEBLOCK1 was renamed or removed upstream"
#endif
#undef FREE_EXTRA_SEEN_FLAGS_SAVEBLOCK1
#define FREE_EXTRA_SEEN_FLAGS_SAVEBLOCK1 TRUE

// SaveBlock1: Route 111 Trainer Hill e-Reader/time-attack data (measured -28 B; Battle Frontier unaffected)
#ifndef FREE_TRAINER_HILL
#error "FREE_TRAINER_HILL was renamed or removed upstream"
#endif
#undef FREE_TRAINER_HILL
#define FREE_TRAINER_HILL TRUE

// SaveBlock1: Mystery Event / e-Reader ramScript buffer (measured -1004 B; upstream comment says 1104 B)
#ifndef FREE_MYSTERY_EVENT_BUFFERS
#error "FREE_MYSTERY_EVENT_BUFFERS was renamed or removed upstream"
#endif
#undef FREE_MYSTERY_EVENT_BUFFERS
#define FREE_MYSTERY_EVENT_BUFFERS TRUE

// SaveBlock1: PokéNav Match Call / overworld rematch / VS Seeker state (measured -104 B)
#ifndef FREE_MATCH_CALL
#error "FREE_MATCH_CALL was renamed or removed upstream"
#endif
#undef FREE_MATCH_CALL
#define FREE_MATCH_CALL TRUE

// SaveBlock1: Wireless Union Room custom chat phrases (measured -212 B)
#ifndef FREE_UNION_ROOM_CHAT
#error "FREE_UNION_ROOM_CHAT was renamed or removed upstream"
#endif
#undef FREE_UNION_ROOM_CHAT
#define FREE_UNION_ROOM_CHAT TRUE

// SaveBlock1: Gen 3 e-Reader custom Enigma Berry data (measured -52 B; Gen 4+ ITEM_ENIGMA_BERRY unaffected)
#ifndef FREE_ENIGMA_BERRY
#error "FREE_ENIGMA_BERRY was renamed or removed upstream"
#endif
#undef FREE_ENIGMA_BERRY
#define FREE_ENIGMA_BERRY TRUE

// SaveBlock1: Link Cable / Wireless link battle records (measured -88 B)
#ifndef FREE_LINK_BATTLE_RECORDS
#error "FREE_LINK_BATTLE_RECORDS was renamed or removed upstream"
#endif
#undef FREE_LINK_BATTLE_RECORDS
#define FREE_LINK_BATTLE_RECORDS TRUE

// SaveBlock1: Mystery Gift Wonder News / Wonder Card data (measured -876 B)
#ifndef FREE_MYSTERY_GIFT
#error "FREE_MYSTERY_GIFT was renamed or removed upstream"
#endif
#undef FREE_MYSTERY_GIFT
#define FREE_MYSTERY_GIFT TRUE

// SaveBlock2: Battle Tower e-Reader trainer data (measured -188 B; regular Battle Tower / Frontier unaffected)
#ifndef FREE_BATTLE_TOWER_E_READER
#error "FREE_BATTLE_TOWER_E_READER was renamed or removed upstream"
#endif
#undef FREE_BATTLE_TOWER_E_READER
#define FREE_BATTLE_TOWER_E_READER TRUE

// SaveBlock2: Wireless Pokemon Jump minigame records (measured -16 B)
#ifndef FREE_POKEMON_JUMP
#error "FREE_POKEMON_JUMP was renamed or removed upstream"
#endif
#undef FREE_POKEMON_JUMP
#define FREE_POKEMON_JUMP TRUE

// SaveBlock2: Record Mixing Battle Frontier Ranking Hall partner records (measured -1032 B)
#ifndef FREE_RECORD_MIXING_HALL_RECORDS
#error "FREE_RECORD_MIXING_HALL_RECORDS was renamed or removed upstream"
#endif
#undef FREE_RECORD_MIXING_HALL_RECORDS
#define FREE_RECORD_MIXING_HALL_RECORDS TRUE

// SaveBlock2: unused Pokedex filler (measured -104 B; upstream comment says 108 B)
#ifndef FREE_EXTRA_SEEN_FLAGS_SAVEBLOCK2
#error "FREE_EXTRA_SEEN_FLAGS_SAVEBLOCK2 was renamed or removed upstream"
#endif
#undef FREE_EXTRA_SEEN_FLAGS_SAVEBLOCK2
#define FREE_EXTRA_SEEN_FLAGS_SAVEBLOCK2 TRUE

#endif // GUARD_CUSTOM_SAVE_OVERRIDES_H

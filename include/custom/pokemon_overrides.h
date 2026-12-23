#ifndef GUARD_CUSTOM_POKEMON_OVERRIDES_H
#define GUARD_CUSTOM_POKEMON_OVERRIDES_H

/*
 * Allow forgetting HM moves normally because HM field progression is decoupled
 * from party move slots.
 */
#ifndef P_CAN_FORGET_HIDDEN_MOVE
#error "Upstream P_CAN_FORGET_HIDDEN_MOVE macro was renamed or removed"
#endif
#undef P_CAN_FORGET_HIDDEN_MOVE
#define P_CAN_FORGET_HIDDEN_MOVE TRUE

#endif // GUARD_CUSTOM_POKEMON_OVERRIDES_H

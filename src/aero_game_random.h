#ifndef AERO_GAME_RANDOM_H
#define AERO_GAME_RANDOM_H

#include "aero_guest.h"

#define AERO_GAME_RANDOM_STATE AERO_GUEST(0x80082CB0u, 0x80082860u)

static inline int32_t aero_game_random_next(uint8_t* rdram) {
    enum { MULTIPLIER = 0x41C64E6D, INCREMENT = 0x3039, LIMIT = 0x7FFF };
    const uint32_t state = (uint32_t)MEM_W(0, AERO_GAME_RANDOM_STATE) * MULTIPLIER + INCREMENT;
    MEM_W(0, AERO_GAME_RANDOM_STATE) = (int32_t)state;
    return (int32_t)((state >> 16) % LIMIT);
}

static inline int aero_game_random_coin(uint8_t* rdram) {
    enum { HALF = 0x4000 };
    return aero_game_random_next(rdram) < HALF;
}

static inline int32_t aero_game_random_direction(uint8_t* rdram) {
    return aero_game_random_coin(rdram) ? 1 : -1;
}

#endif

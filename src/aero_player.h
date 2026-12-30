#ifndef AERO_PLAYER_H
#define AERO_PLAYER_H

#include "aero_region.h"
#include "recomp.h"
#include "aero_car_layout.h"
#include "aero_guest_functions.h"
#include "aero_guest_globals.h"

static inline int aero_is_guest_record(uint32_t address, uint32_t size) {
    const uint32_t memory_size = 0x800000u;
    return address - (uint32_t)RDRAM_SEGMENT <= memory_size - size;
}

static inline int aero_is_guest_word_record(uint32_t address, uint32_t size) {
    return aero_is_guest_record(address, size) && (address & 3u) == 0;
}

static inline int aero_car_player(uint8_t* rdram, gpr car) {
    const uint32_t callback = (uint32_t)MEM_W(CAR_INPUT_CALLBACK, car);
    if (callback == AERO_ENTRY(aero_player1_vehicle_input)) return 0;
    if (callback == AERO_ENTRY(aero_player2_vehicle_input)) return 1;
    return -1;
}

#endif

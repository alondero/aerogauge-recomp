#ifndef AERO_RACE_H
#define AERO_RACE_H

#include "aero_car_layout.h"
#include "aero_guest_sdk.h"

enum {
    BUTTON_START = 0x1000,
    BUTTON_A = 0x8000,

    ANNOUNCER_SLOT = 6,

    WRECK_FRAMES = 160,

    FADE_FRAMES = 30,
};

static inline int32_t aero_race_mode(uint8_t* rdram) {
    return MEM_B(SETUP_MODE, RACE_SETUP);
}

static inline gpr aero_racer(int32_t index) {
    return ADD32(RACE_STATE, RACE_RACERS + index * RACER_SIZE);
}

static inline gpr aero_car(int32_t index) {
    return ADD32(CARS, index * CAR_STRIDE);
}

static inline int32_t aero_race_outcome(uint8_t* rdram, int32_t player) {
    return MEM_W(FIELD_ELEMENT_W(RACE_OUTCOMES, player), RACE_STATE);
}

static inline void aero_set_race_flags(uint8_t* rdram, uint32_t flags) {
    MEM_H(RACE_FLAGS, RACE_STATE) = (int16_t)(MEM_HU(RACE_FLAGS, RACE_STATE) | flags);
}

static inline void aero_clear_race_flags(uint8_t* rdram, uint32_t flags) {
    MEM_H(RACE_FLAGS, RACE_STATE) = (int16_t)(MEM_HU(RACE_FLAGS, RACE_STATE) & ~flags);
}

static inline void aero_play_sound(uint8_t* rdram, recomp_context* ctx, int32_t sound) {
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_play_effect), sound, ANNOUNCER_SLOT, 0, 0);
}

recomp_func_t aero_apply_race_outcome;
recomp_func_t aero_publish_race_result;
recomp_func_t aero_stop_race_audio;
recomp_func_t aero_update_race_time;
recomp_func_t aero_update_race_warnings;

#endif

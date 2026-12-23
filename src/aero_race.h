#ifndef AERO_RACE_H
#define AERO_RACE_H

#include "aero_guest_sdk.h"

#define PLAYER_VIEWS       AERO_GUEST(0x8013FC70u, 0x8013CCF0u)
#define PLAYER_PANELS      AERO_GUEST(0x8013FC80u, 0x8013CD00u)
#define RACE_STATE         AERO_GUEST(0x8013FC88u, 0x8013CD08u)
#define PRESSED_BUTTONS    AERO_GUEST(0x8013FF70u, 0x8013CFF0u)
#define SCENE_CURRENT      AERO_GUEST(0x8013FF80u, 0x8013D000u)
#define SCENE_REQUESTED    AERO_GUEST(0x8013FF84u, 0x8013D004u)
#define SCENE_PHASE        AERO_GUEST(0x8013FF88u, 0x8013D008u)
#define SCENE_TRANSITION   AERO_GUEST(0x8013FF8Cu, 0x8013D00Cu)
#define RACE_SETUP         AERO_GUEST(0x8013FF90u, 0x8013D010u)
#define CARS               AERO_GUEST(0x8013FFB0u, 0x8013D030u)
#define CAR_STRIDE         AERO_BRANCH(0x20A0, 0x2094)
#define RACE_RESULT        AERO_GUEST(0x8016C2B0u, 0x801692D0u)
#define CHAMPIONSHIP_ROWS  AERO_GUEST(0x8016C338u, 0x80169358u)
#define HUD_STATE          AERO_GUEST(0x8019DDF0u, 0x8019ADF0u)
#define RECORDED_GHOST     AERO_GUEST(0x8008B4A0u, 0x8008B050u)

#define START_MUSIC AERO_ADDR(0x800005C0u, 0x800005C0u)
#define PLAY_SOUND  AERO_ADDR(0x800013C0u, 0x800014A0u)
#define LINK_OBJECT AERO_ADDR(0x80020684u, 0x80020FE0u)

enum {
    MODE_TIME_TRIAL = 0,
    MODE_1 = 1,
    MODE_2 = 2,
    MODE_3 = 3,
    MODE_4 = 4,
    MODE_VERSUS = 5,
    MODE_REPLAY = 6,
    MODE_DEMO_7 = 7,
    MODE_DEMO_8 = 8,
    MODE_DEMO_9 = 9,
    MODE_DEMO_10 = 10,
    MODE_11 = 11,

    SETUP_MODE = 0x00,
    SETUP_FRAME_LIMIT = 0x02,
    SETUP_COURSE_GROUP = 0x04,
    SETUP_CRAFT = 0x05,
    SETUP_PAINT = 0x07,
    SETUP_START_POSITION = 0x09,
    SETUP_FIELD_0A = 0x0A,
    SETUP_TRACK = 0x0B,
    SETUP_CONTROLS = 0x10,
    SETUP_ENDLESS_LAPS = 0x18,
    SETUP_GHOST_MODE = 0x19,
    SETUP_FIELD_1A = 0x1A,

    PHASE_SETUP = 1,
    PHASE_COUNTDOWN = 2,
    PHASE_RACING = 3,
    PHASE_PAUSED = 4,
    PHASE_FINISHED = 5,
    PHASE_EXIT = 6,
    PHASE_LEAVE = 7,

    BUTTON_START = 0x1000,
    BUTTON_A = 0x8000,

    RACE_CLOCK = 0x00,
    RACE_FLAGS = 0x04,
    RACE_LEADER = 0x06,
    RACE_LAPS = 0x07,
    RACE_LAST_WAYPOINT = 0x08,
    RACE_CAR_COUNT = 0x09,
    RACE_ELAPSED = 0x0C,
    RACE_RACERS = 0x10,
    RACE_COUNTDOWN = 0x2B0,
    RACE_OUTCOMES = 0x2B4,
    RACE_COURSE_OBJECTS = 0x2BC,
    RACE_START_DELAY = 0x2C0,
    RACE_TIME_LIMIT = 0x2C4,
    RACE_BEST_LAPS = 0x2C8,
    RACE_BEST_LAP_COUNT = 5,
    RACE_FIELD_2E0 = 0x2E0,

    RACE_FLAG_TIME_WARNING = 0x0001,
    RACE_FLAG_PAUSABLE = 0x0002,
    RACE_FLAG_FINAL_MUSIC = 0x0010,
    RACE_FLAG_WARNING_1 = 0x0400,
    RACE_FLAG_WARNING_2 = 0x0800,
    RACE_FLAG_DEMO = 0x1000,
    RACE_FLAG_QUIET_START = 0x2000,
    RACE_FLAG_SKIPPED = 0x4000,
    RACE_FLAG_TIMED = 0x8000,

    OUTCOME_NONE = 0,
    OUTCOME_FINISHED = 1,
    OUTCOME_QUIT = 2,
    OUTCOME_WRECKED = 3,
    OUTCOME_TIME_UP = 4,

    RACER_COUNT = 8,
    RACER_SIZE = 0x54,
    RACER_LAP = 0x00,
    RACER_BEST_LAPS = 0x01,
    RACER_LAP_TIMES = 0x04,
    RACER_RANKED_LAP = 0x20,
    RACER_TOTAL_TIME = 0x24,
    RACER_LAP_DISTANCES = 0x28,
    RACER_TOTAL_DISTANCE = 0x44,
    RACER_RANK = 0x48,
    RACER_WAYPOINT = 0x4A,
    RACER_LAPS_BACK = 0x4B,
    RACER_MESSAGE_TIMER = 0x4C,
    RACER_WRECK_TIMER = 0x4E,
    WRECK_FRAMES = 160,

    RESULT_LAPS = 0x00,
    RESULT_LAP = 0x01,
    RESULT_RIVAL_LAP = 0x02,
    RESULT_RANK = 0x03,
    RESULT_LAP_TIMES = 0x04,
    RESULT_RIVAL_LAP_TIMES = 0x20,
    RESULT_TOTAL_TIME = 0x3C,
    RESULT_RIVAL_TOTAL_TIME = 0x40,
    RESULT_LAP_DISTANCES = 0x44,
    RESULT_RIVAL_LAP_DISTANCES = 0x60,
    RESULT_TOTAL_DISTANCE = 0x7C,
    RESULT_RIVAL_TOTAL_DISTANCE = 0x80,
    LAP_TIME_COUNT = 7,

    HUD_FRAME_COUNT = 0x04,
    HUD_LAYERS = 0x18,
    HUD_LAYER_SIZE = 0x38,
    LAYER_FADE_OUT = 0x31,
    HUD_FADE_OUT = 0x245,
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
    return MEM_W(RACE_OUTCOMES + player * 4, RACE_STATE);
}

static inline void aero_set_race_flags(uint8_t* rdram, uint32_t flags) {
    MEM_H(RACE_FLAGS, RACE_STATE) = (int16_t)(MEM_HU(RACE_FLAGS, RACE_STATE) | flags);
}

static inline void aero_clear_race_flags(uint8_t* rdram, uint32_t flags) {
    MEM_H(RACE_FLAGS, RACE_STATE) = (int16_t)(MEM_HU(RACE_FLAGS, RACE_STATE) & ~flags);
}

static inline void aero_play_sound(uint8_t* rdram, recomp_context* ctx, int32_t sound) {
    aero_guest_call(rdram, ctx, PLAY_SOUND, sound, 6, 0, 0);
}

recomp_func_t aero_apply_race_outcome;
recomp_func_t aero_publish_race_result;
recomp_func_t aero_stop_race_audio;
recomp_func_t aero_update_race_time;
recomp_func_t aero_update_race_warnings;

#endif

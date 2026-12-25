#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "aero_control_tape.h"
#include "aero_guest_math.h"
#include "aero_port_seams.h"
#include "aero_region.h"

int aero_japan = 0;

enum {
    RAM_SIZE = 0x800000,
    FRAMES = 120,
    TAPE = 0x00600000,
    SETTINGS = 0x00610000,
    STACK = 0x007F0000,
    TURBO_FRAMES = 13,
    PHASE_RACING = 3,
    PAD_R = 0x0010,
    ACCELERATE = 0x8000,

    CAR_CALLBACK = 0x04,
    CAR_CONTROL_MODE = 0x02,
    CAR_SETTINGS = 0x20,
    CAR_FLAGS = 0x34,
    CAR_CONTROLS = 0x40,
    CAR_BOOST_TIMER = 0x55,
    CAR_EFFECT_TIMER = 0x56,
    CAR_HEAT = 0x22C,
};

#define CAR         AERO_GUEST(0x8013FFB0u, 0x8013D030u)
#define RACE_CLOCK  AERO_GUEST(0x8013FC88u, 0x8013CD08u)
#define SCENE_PHASE AERO_GUEST(0x8013FF88u, 0x8013D008u)
#define PAD_HELD    AERO_GUEST(0x8010CAB2u, 0x80109BA2u)
#define PLAYBACK    AERO_GUEST(0x8008FA00u, 0x8008D960u)
#define RECORDING   AERO_GUEST(0x8008FA04u, 0x8008D964u)
#define GUEST_RAM(offset) ((gpr)(int32_t)(0x80000000u + (offset)))

void aero_player1_vehicle_input(uint8_t* rdram, recomp_context* ctx);
void aero_play_back_controls(uint8_t* rdram, recomp_context* ctx);

static uint8_t ram[RAM_SIZE];
static int easy_turbo;
static uint16_t next_controls;

typedef struct {
    uint16_t controls;
    uint8_t boost, effect;
    uint32_t flags;
} CarFrame;

int aero_easy_turbo_enabled_for_player(int player) { return player == 0 && easy_turbo; }

static void map_controls(uint8_t* rdram, recomp_context* ctx) {
    MEM_H(CAR_CONTROLS, ctx->r4) = (int16_t)next_controls;
}

static CarFrame driven;

static void race_controls(uint8_t* rdram, recomp_context* ctx) {
    const gpr car = ctx->r4;
    driven = (CarFrame){MEM_HU(CAR_CONTROLS, car), MEM_BU(CAR_BOOST_TIMER, car), MEM_BU(CAR_EFFECT_TIMER, car),
                        (uint32_t)MEM_W(CAR_FLAGS, car)};
}

static void ignore_call(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    ctx->r2 = 0;
}

recomp_func_t* get_function(int32_t address) {
    switch ((uint32_t)address) {
        case 0x8005C9E4u:
        case 0x8005CF60u: return map_controls;
        case 0x8005CED4u:
        case 0x8005D520u: return race_controls;
        default: return ignore_call;
    }
}

static void place_car(uint32_t callback) {
    uint8_t* rdram = ram;
    const gpr car = CAR;
    for (int32_t offset = 0; offset < 0x230; offset += 4) MEM_W(offset, car) = 0;
    MEM_W(CAR_CALLBACK, car) = (int32_t)callback;
    MEM_B(CAR_CONTROL_MODE, car) = 1;
    MEM_W(CAR_SETTINGS, car) = (int32_t)GUEST_RAM(SETTINGS);
    MEM_W(CAR_FLAGS, car) = 0x1000;
    MEM_B(0x28, GUEST_RAM(SETTINGS)) = TURBO_FRAMES;
    MEM_W(0, SCENE_PHASE) = PHASE_RACING;
}

static void spend_boost(void) {
    uint8_t* rdram = ram;
    const int32_t timer = MEM_BU(CAR_BOOST_TIMER, CAR);
    if (timer > 0) MEM_B(CAR_BOOST_TIMER, CAR) = (int8_t)(timer - 1);
}

static void run_frame(recomp_func_t* input, int frame) {
    uint8_t* rdram = ram;
    recomp_context ctx = {0};
    ctx.r29 = GUEST_RAM(STACK);
    ctx.r4 = CAR;
    MEM_W(0, RACE_CLOCK) = frame;
    memset(&driven, 0, sizeof(driven));
    input(rdram, &ctx);
    spend_boost();
}

static uint16_t steering_controls(int frame) {
    const int steer = frame % 41;
    const int pitch = (frame * 7) % 41;
    return (uint16_t)(ACCELERATE | steer << 6 | pitch);
}

static int press_turbo(int frame) { return frame == 20 || frame == 60 || frame == 61; }

static void check_region(int japan) {
    uint8_t* rdram = ram;
    static CarFrame recorded[FRAMES];
    aero_japan = japan;
    memset(ram, 0, sizeof(ram));
    MEM_W(0, RECORDING) = (int32_t)GUEST_RAM(TAPE);

    easy_turbo = 1;
    place_car(AERO_ADDR(0x8005C750u, 0x8005CCD0u));
    int boosts = 0;
    for (int frame = 0; frame < FRAMES; ++frame) {
        MEM_H(0, PAD_HELD) = press_turbo(frame) ? PAD_R : 0;
        next_controls = steering_controls(frame);
        run_frame(aero_player1_vehicle_input, frame);
        recorded[frame] = driven;
        boosts += driven.boost == TURBO_FRAMES;
    }
    assert(boosts == 2);

    easy_turbo = 0;
    MEM_H(0, PAD_HELD) = 0;
    MEM_W(0, RECORDING) = 0;
    MEM_W(0, PLAYBACK) = (int32_t)GUEST_RAM(TAPE);
    place_car(AERO_ADDR(0x8005C95Cu, 0x8005CED4u));
    for (int frame = 0; frame < FRAMES; ++frame) {
        run_frame(aero_play_back_controls, frame);
        assert(driven.controls == steering_controls(frame));
        assert(driven.controls == recorded[frame].controls);
        assert(driven.boost == recorded[frame].boost);
        assert(driven.effect == recorded[frame].effect);
        assert(driven.flags == recorded[frame].flags);
    }
}

static void play_marked_frame(uint8_t mode, uint32_t settings, uint8_t boost, float heat, int starts) {
    uint8_t* rdram = ram;
    const gpr car = CAR;
    MEM_W(0, PLAYBACK) = (int32_t)GUEST_RAM(TAPE);
    MEM_H(0, GUEST_RAM(TAPE)) = (int16_t)(steering_controls(0) | AERO_TAPE_TURBO_START);
    MEM_W(0, RACE_CLOCK) = 0;
    place_car(AERO_ADDR(0x8005C95Cu, 0x8005CED4u));
    MEM_B(CAR_CONTROL_MODE, car) = (int8_t)mode;
    MEM_W(CAR_SETTINGS, car) = (int32_t)settings;
    MEM_B(CAR_BOOST_TIMER, car) = (int8_t)boost;
    aero_guest_store_f32(rdram, car, CAR_HEAT, heat);

    recomp_context ctx = {0};
    ctx.r29 = GUEST_RAM(STACK);
    ctx.r4 = car;
    aero_play_back_controls(rdram, &ctx);
    assert(MEM_HU(CAR_CONTROLS, car) == steering_controls(0));
    assert(MEM_BU(CAR_BOOST_TIMER, car) == (starts ? TURBO_FRAMES : boost));
    assert(MEM_BU(CAR_EFFECT_TIMER, car) == (starts ? 5 : 0));
    assert(MEM_W(CAR_FLAGS, car) == (starts ? 0 : 0x1000));
}

static void check_marker_guards(int japan) {
    enum { COUNTDOWN, RACE, RESPAWN, VANISH, UNKNOWN_MODE };
    const uint32_t settings = 0x80000000u + SETTINGS;
    const uint32_t bad_settings[] = {0, 0x7FFFFFFFu, 0x807FFFD8u, 0x80800000u, 0xFFFFFFFFu};
    aero_japan = japan;
    memset(ram, 0, sizeof(ram));
    play_marked_frame(RACE, settings, 0, 79.0f, 1);
    play_marked_frame(RESPAWN, settings, 0, 0.0f, 1);
    play_marked_frame(COUNTDOWN, settings, 0, 0.0f, 0);
    play_marked_frame(VANISH, settings, 0, 0.0f, 0);
    play_marked_frame(UNKNOWN_MODE, settings, 0, 0.0f, 0);
    play_marked_frame(RACE, settings, 4, 0.0f, 0);
    play_marked_frame(RACE, settings, 0, 80.0f, 0);
    for (unsigned i = 0; i < sizeof(bad_settings) / sizeof(bad_settings[0]); ++i) {
        play_marked_frame(RACE, bad_settings[i], 0, 0.0f, 0);
    }
    assert(!aero_turbo_boost_start(NULL, CAR));
    assert(!aero_turbo_boost_start(ram, 0));
    assert(!aero_turbo_boost_start(ram, CAR + 2));
    assert(!aero_turbo_boost_start(ram, (gpr)(int32_t)0x80800000u));
}

int main(void) {
    check_region(0);
    check_region(1);
    check_marker_guards(0);
    check_marker_guards(1);
    puts("control tape: playback matches the recorded run");
    return 0;
}

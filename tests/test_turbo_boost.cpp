#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "recomp.h"

#undef NDEBUG
#include <assert.h>

extern "C" void aero_turbo_boost_tick(uint8_t* rdram, recomp_context* ctx);
static int g_enabled = 1;
static int g_enabled_p2 = 1;
extern "C" int aero_easy_turbo_enabled_for_player(int player) { return player == 0 ? g_enabled : g_enabled_p2; }

#define RDRAM_SIZE (8u * 1024u * 1024u)
#define CAR         0x8013FFB0u
#define RACE_PHASE  0x8013FF88u
#define RACE_STEP   0x8013FF38u
#define PAD_BUTTONS 0x8010CAB2u

#define ACCEL 0x80u
#define BRAKE 0x40u
#define DRIFT 0x20u
#define N64_R 0x0010u

static uint8_t* rdram;

static uint32_t off(uint32_t a) { return a - 0x80000000u; }
static void w8(uint32_t a, uint8_t v) { rdram[off(a ^ 3u)] = v; }
static uint8_t r8(uint32_t a) { return rdram[off(a ^ 3u)]; }
static void w16(uint32_t a, uint16_t v) { *(uint16_t*)(rdram + off(a ^ 2u)) = v; }
static uint16_t r16(uint32_t a) { return *(uint16_t*)(rdram + off(a ^ 2u)); }
static void w32(uint32_t a, uint32_t v) { *(uint32_t*)(rdram + off(a)) = v; }
static uint32_t r32(uint32_t a) { return *(uint32_t*)(rdram + off(a)); }
static uint8_t actions(void) { return r8(CAR + 0x40u) & (ACCEL | BRAKE | DRIFT); }

static void turbo(int down) { w16(PAD_BUTTONS, down ? N64_R : 0); }

static void set_turn(int turn) {
    assert(turn >= -20 && turn <= 20);
    uint16_t controls = r16(CAR + 0x40u);
    controls = (uint16_t)((controls & 0xF03Fu) | ((uint16_t)(turn + 20) << 6));
    w16(CAR + 0x40u, controls);
}

static void reset_guest(uint32_t phase, uint32_t step, uint8_t controls, int turn) {
    memset(rdram, 0, RDRAM_SIZE);
    w32(CAR + 4, 0x8005C750u);
    w32(RACE_PHASE, phase);
    w32(RACE_STEP, step);
    w8(CAR + 0x40u, controls);
    set_turn(turn);
}

static void tick_with_car(gpr car) {
    recomp_context ctx = {};
    ctx.r16 = car;
    aero_turbo_boost_tick(rdram, &ctx);
}

static void tick(void) {
    tick_with_car((gpr)(int32_t)CAR);
}

int main(void) {
    rdram = (uint8_t*)malloc(RDRAM_SIZE);
    assert(rdram != nullptr);

    recomp_context guard_ctx = {};
    guard_ctx.r16 = (gpr)(int32_t)CAR;
    aero_turbo_boost_tick(nullptr, &guard_ctx);
    aero_turbo_boost_tick(rdram, nullptr);
    const gpr invalid_cars[] = { 0, 0x7FFFFFFFu, 0x80800000u };
    for (gpr invalid_car : invalid_cars) {
        guard_ctx.r16 = invalid_car;
        aero_turbo_boost_tick(rdram, &guard_ctx);
    }

    reset_guest(3, 3, 0, 0);
    w32(CAR + 0x20u, 0x80100000u);
    w8(0x80100028u, 13);
    tick_with_car((gpr)CAR);
    turbo(1);
    tick_with_car((gpr)CAR);
    assert(r8(CAR + 0x55u) == 13);
    assert(actions() == 0);

    reset_guest(1, 0, ACCEL, 0);
    tick();
    assert(actions() == (ACCEL | BRAKE));

    reset_guest(2, 1, ACCEL, 0);
    tick();
    assert(actions() == (ACCEL | BRAKE));

    w32(RACE_STEP, 2);
    w8(CAR + 0x40u, ACCEL | BRAKE);
    tick();
    assert(actions() == (ACCEL | BRAKE));

    w32(RACE_STEP, 3);
    w8(CAR + 0x40u, ACCEL | BRAKE);
    tick();
    assert(actions() == ACCEL);

    reset_guest(1, 0, 0, 0);
    tick();
    assert(actions() == 0);

    reset_guest(3, 3, 0, 0);
    w32(CAR + 0x20u, 0x80100000u);
    w8(0x80100028u, 13);
    tick();
    turbo(1);
    tick();
    assert(r8(CAR + 0x55u) == 13);
    assert(r8(CAR + 0x56u) == 5);
    assert(actions() == 0);

    reset_guest(3, 3, 0, 0);
    tick();
    w32(CAR + 0x20u, 0);
    w32(CAR + 0x34u, 0xA0001000u);
    w8(CAR + 0x55u, 0);
    w8(CAR + 0x56u, 9);
    turbo(1);
    tick();
    assert(actions() == 0);
    assert(r32(CAR + 0x34u) == 0xA0001000u);
    assert(r8(CAR + 0x55u) == 0);
    assert(r8(CAR + 0x56u) == 9);

    w32(CAR + 0x20u, 0x80100000u);
    w8(0x80100028u, 13);

    turbo(1);
    for (int timer = 12; timer >= 0; --timer) {
        w8(CAR + 0x55u, (uint8_t)timer);
        w8(CAR + 0x40u, ACCEL);
        tick();
        assert(r8(CAR + 0x55u) == timer);
        assert(actions() == ACCEL);
    }
    turbo(0);
    w8(CAR + 0x40u, ACCEL);
    tick();
    set_turn(-20);
    w8(CAR + 0x40u, ACCEL | BRAKE | DRIFT);
    turbo(1);
    tick();
    assert(r8(CAR + 0x55u) == 13);
    assert(actions() == (ACCEL | BRAKE | DRIFT));

    turbo(0);
    w8(CAR + 0x40u, ACCEL);
    tick();
    turbo(1);
    w8(CAR + 0x40u, ACCEL);
    tick();
    assert(r8(CAR + 0x55u) == 13);
    w8(CAR + 0x55u, 0);
    turbo(1);
    w8(CAR + 0x40u, ACCEL);
    tick();
    assert(r8(CAR + 0x55u) == 0);

    w32(CAR + 0x34u, 0x2000u);
    w8(CAR + 0x40u, ACCEL);
    set_turn(20);
    turbo(0);
    tick();
    assert(r8(CAR + 0x55u) == 0);
    assert(actions() == ACCEL);

    reset_guest(2, 3, ACCEL, 0);
    w32(CAR + 0x20u, 0x80100000u);
    w8(0x80100028u, 10);
    turbo(1);
    tick();
    w32(RACE_PHASE, 3);
    turbo(1);
    tick();
    assert(r8(CAR + 0x55u) == 0);
    turbo(0);
    tick();
    turbo(1);
    tick();
    assert(r8(CAR + 0x55u) == 10);

    reset_guest(1, 0, ACCEL, 0);
    g_enabled = 0;
    tick();
    assert(actions() == ACCEL);

    reset_guest(3, 3, ACCEL | DRIFT, 20);
    w32(CAR + 0x20u, 0x80100000u);
    w8(0x80100028u, 10);
    turbo(1);
    tick();
    assert(actions() == (ACCEL | DRIFT));
    assert(r8(CAR + 0x55u) == 0);
    g_enabled = 1;
    tick();
    assert(r8(CAR + 0x55u) == 0);
    assert(actions() == (ACCEL | DRIFT));

    turbo(0);
    w8(CAR + 0x40u, ACCEL);
    tick();
    w32(CAR + 0x34u, 0xA0001000u);
    w32(CAR + 0x22Cu, 0x42480000u);
    turbo(1);
    tick();
    assert(r8(CAR + 0x55u) == 10);
    assert(r32(CAR + 0x34u) == 0xA0000000u);
    assert(r32(CAR + 0x22Cu) == 0x42480000u);

    const uint32_t hot_values[] = {
        0x43FA0000u, 0x42C80000u, 0x42A00001u, 0x42A00000u, 0x7FC00000u
    };
    for (uint32_t heat : hot_values) {
        reset_guest(3, 3, ACCEL, 0);
        w32(CAR + 0x20u, 0x80100000u);
        w8(0x80100028u, 13);
        w32(CAR + 0x22Cu, heat);
        w32(CAR + 0x34u, 0xA0001000u);
        w8(CAR + 0x56u, 9);
        tick();
        turbo(1);
        tick();
        assert(r8(CAR + 0x55u) == 0);
        assert(r8(CAR + 0x56u) == 9);
        assert(r32(CAR + 0x34u) == 0xA0001000u);
        assert(r32(CAR + 0x22Cu) == heat);
        assert(actions() == ACCEL);

        w32(CAR + 0x22Cu, 0x429FFFFFu);
        turbo(1);
        tick();
        assert(r8(CAR + 0x55u) == 0);
        turbo(0);
        tick();
        turbo(1);
        tick();
        assert(r8(CAR + 0x55u) == 13);
        assert(r8(CAR + 0x56u) == 5);
    }

    reset_guest(4, 3, DRIFT, 0);
    turbo(1);
    tick();
    assert(actions() == DRIFT);
    assert(r8(CAR + 0x55u) == 0);

    free(rdram);
    puts("turbo_boost: all assertions passed");
    return 0;
}

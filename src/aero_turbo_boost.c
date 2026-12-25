#include <stdint.h>
#include <string.h>

#include "recomp.h"
#include "aero_region.h"
#include "aero_player.h"
#include "aero_port_seams.h"

#define RACE_PHASE AERO_ADDR(0x8013FF88u, 0x8013D008u)
#define RACE_STEP  AERO_ADDR(0x8013FF38u, 0x8013CFB8u)

#define PHASE_SETUP     1u
#define PHASE_COUNTDOWN 2u
#define PHASE_RACING    3u
#define STEP_AFTER_SET  3u

#define CONTROL_MODE_RACE    1u
#define CONTROL_MODE_RESPAWN 2u

#define CONTROL_ACCEL 0x80u
#define CONTROL_BRAKE 0x40u

#define P1_PAD_BUTTONS AERO_ADDR(0x8010CAB2u, 0x80109BA2u)
#define N64_R          0x0010u
#define CAR_CONTROL_MODE 0x02u
#define CAR_SETTINGS    0x20u
#define CAR_FLAGS       0x34u
#define CAR_CONTROLS    0x40u
#define CAR_BOOST_TIMER 0x55u
#define CAR_EFFECT_TIMER 0x56u
#define CAR_HEAT         0x22Cu
#define TURBO_HEAT_MAX   80.0f
#define SETTINGS_TURBO_DURATION 0x28u
#define TURBO_PENDING_FLAG 0x00001000u

extern int aero_easy_turbo_enabled_for_player(int player);

static int g_button_down[2] = {1, 1};

static int valid_car(uint32_t car) {
    return car >= 0x80000000u && car <= 0x807FFDD0u && (car & 3u) == 0;
}

int aero_turbo_boost_start(uint8_t* rdram, gpr car) {
    car = (gpr)(int32_t)car;
    if (rdram == NULL || !valid_car((uint32_t)car)) return 0;
    const uint32_t mode = MEM_BU(CAR_CONTROL_MODE, car);
    if (mode != CONTROL_MODE_RACE && mode != CONTROL_MODE_RESPAWN) return 0;
    if (MEM_BU(CAR_BOOST_TIMER, car) != 0) return 0;
    const uint32_t heat_bits = (uint32_t)MEM_W(CAR_HEAT, car);
    float heat;
    memcpy(&heat, &heat_bits, sizeof(heat));
    if (!(heat < TURBO_HEAT_MAX)) return 0;
    const gpr settings = MEM_W(CAR_SETTINGS, car);
    const uint32_t settings_address = (uint32_t)settings;
    if (settings_address < 0x80000000u || settings_address > 0x807FFFD7u) return 0;

    MEM_W(CAR_FLAGS, car) = (int32_t)((uint32_t)MEM_W(CAR_FLAGS, car) & ~TURBO_PENDING_FLAG);
    MEM_B(CAR_EFFECT_TIMER, car) = 5;
    MEM_B(CAR_BOOST_TIMER, car) = MEM_BU(SETTINGS_TURBO_DURATION, settings);
    return 1;
}

int aero_turbo_boost_tick(uint8_t* rdram, gpr car) {
    if (rdram == NULL) {
        g_button_down[0] = g_button_down[1] = 1;
        return 0;
    }
    car = (gpr)(int32_t)car;
    if (!valid_car((uint32_t)car)) {
        g_button_down[0] = g_button_down[1] = 1;
        return 0;
    }
    const int player = aero_car_player(rdram, car);
    if (player < 0) return 0;
    const uint16_t pad = (uint16_t)MEM_HU(0, (gpr)(int32_t)(P1_PAD_BUTTONS + player * 8));
    const int button_down = (pad & N64_R) != 0;
    const int pressed = button_down && !g_button_down[player];
    g_button_down[player] = button_down;
    if (!aero_easy_turbo_enabled_for_player(player)) return 0;

    const uint32_t phase = (uint32_t)MEM_W(0, (gpr)(int32_t)RACE_PHASE);
    const uint32_t step = (uint32_t)MEM_W(0, (gpr)(int32_t)RACE_STEP);
    if (phase == PHASE_SETUP || phase == PHASE_COUNTDOWN) {
        uint8_t actions = (uint8_t)MEM_BU(CAR_CONTROLS, car);
        if ((actions & CONTROL_ACCEL) == 0) return 0;
        if (phase == PHASE_SETUP || step < STEP_AFTER_SET) {
            actions |= CONTROL_BRAKE;
        } else {
            actions &= (uint8_t)~CONTROL_BRAKE;
        }
        MEM_B(CAR_CONTROLS, car) = actions;
        return 0;
    }
    if (phase != PHASE_RACING || !pressed) return 0;
    return aero_turbo_boost_start(rdram, car);
}

#include <stdint.h>
#include <string.h>

#include "recomp.h"
#include "aero_region.h"
#include "aero_player.h"
#include "aero_port_seams.h"
#include "aero_guest.h"

#define PLAYER_PAD_SIZE  8
#define PAD_BUTTON_R     0x0010u
#define COOLDOWN_FRAMES  5
#define TURBO_HEAT_MAX   80.0f

extern int aero_easy_turbo_enabled_for_player(int player);

static int g_button_down[2] = {1, 1};

static int valid_car(uint32_t car) {
    return aero_is_guest_word_record(car, CAR_HEAT + 4);
}

int aero_turbo_boost_start(uint8_t* rdram, gpr car) {
    car = (gpr)(int32_t)car;
    if (rdram == NULL || !valid_car((uint32_t)car)) return 0;
    const uint32_t mode = MEM_BU(CAR_CONTROL_MODE, car);
    if (mode != CONTROL_MODE_RACE && mode != CONTROL_MODE_FINISHED) return 0;
    if (MEM_BU(CAR_BOOST_TIMER, car) != 0) return 0;
    const uint32_t heat_bits = (uint32_t)MEM_W(CAR_HEAT, car);
    float heat;
    memcpy(&heat, &heat_bits, sizeof(heat));
    if (!(heat < TURBO_HEAT_MAX)) return 0;
    const gpr settings = MEM_W(CAR_SETTINGS, car);
    const uint32_t settings_address = (uint32_t)settings;
    if (!aero_is_guest_record(settings_address, SETTINGS_BOOST_FRAMES + 1)) return 0;

    MEM_W(CAR_FLAGS, car) = (int32_t)((uint32_t)MEM_W(CAR_FLAGS, car) & ~CAR_FLAG_BOOST_ARMED);
    MEM_B(CAR_BOOST_COOLDOWN, car) = COOLDOWN_FRAMES;
    MEM_B(CAR_BOOST_TIMER, car) = MEM_BU(SETTINGS_BOOST_FRAMES, settings);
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
    const uint16_t pad = (uint16_t)POINTEE_HU((gpr)(int32_t)(PLAYER_BUTTONS_HELD + player * PLAYER_PAD_SIZE));
    const int button_down = (pad & PAD_BUTTON_R) != 0;
    const int pressed = button_down && !g_button_down[player];
    g_button_down[player] = button_down;
    if (!aero_easy_turbo_enabled_for_player(player)) return 0;

    const uint32_t phase = (uint32_t)GLOBAL_W(SCENE_PHASE);
    const uint32_t step = (uint32_t)GLOBAL_W(RACE_COUNTDOWN_STEP);
    if (phase == PHASE_SETUP || phase == PHASE_COUNTDOWN) {
        uint8_t actions = (uint8_t)MEM_BU(CAR_CONTROLS, car);
        if ((actions & CONTROLS_ACCELERATE) == 0) return 0;
        if (phase == PHASE_SETUP || step < COUNTDOWN_GO) {
            actions |= CONTROLS_BRAKE;
        } else {
            actions &= (uint8_t)~CONTROLS_BRAKE;
        }
        MEM_B(CAR_CONTROLS, car) = actions;
        return 0;
    }
    if (phase != PHASE_RACING || !pressed) return 0;
    return aero_turbo_boost_start(rdram, car);
}

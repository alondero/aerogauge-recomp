#include "aero_driving_assists.h"

#include <stdatomic.h>

#include "aero_guest_math.h"
#include "aero_player.h"
#include "aero_port_seams.h"
#include "aero_race.h"
#include "aero_settings.h"

enum { PLAYER_COUNT = 2 };

#define DIGITAL_PEDAL 0.5f

typedef struct {
    _Atomic float throttle;
    _Atomic float brake;
} Triggers;

static Triggers triggers[PLAYER_COUNT];
static AeroPedals pedals[PLAYER_COUNT] = {{1.0f, 1.0f}, {1.0f, 1.0f}};
static AeroThrottleTap taps[PLAYER_COUNT];

static AeroCoach coach;
static atomic_uint learned_lessons;
static atomic_uint restored_lessons;
static atomic_int restore_pending;
static atomic_int shown_hint;
static _Atomic float shown_progress;
static atomic_uint shown_buttons;
static atomic_uint shown_tick;
static atomic_int easy_turbo;

void aero_assists_set_triggers(int player, float throttle, float brake) {
    if (player < 0 || player >= PLAYER_COUNT) return;
    atomic_store_explicit(&triggers[player].throttle, throttle, memory_order_relaxed);
    atomic_store_explicit(&triggers[player].brake, brake, memory_order_relaxed);
}

void aero_assists_set_easy_turbo(int enabled) { atomic_store_explicit(&easy_turbo, enabled, memory_order_relaxed); }

AeroPedals aero_analog_pedals(int player) {
    return player >= 0 && player < PLAYER_COUNT ? pedals[player] : (AeroPedals){1.0f, 1.0f};
}

static float trigger(const _Atomic float* value, int is_time_attack) {
    const float amount = aero_pedal_amount(atomic_load_explicit(value, memory_order_relaxed));
    if (!is_time_attack) return amount;
    return amount >= DIGITAL_PEDAL ? 1.0f : 0.0f;
}

static uint8_t press_pedals(uint8_t* rdram, int player, uint8_t controls) {
    pedals[player] = (AeroPedals){1.0f, 1.0f};
    if (aero_setting_int(AERO_SETTING_ANALOG_TRIGGERS) == 0) return controls;
    const int is_time_attack = aero_race_mode(rdram) == RACE_MODE_TIME_ATTACK;
    const float throttle = trigger(&triggers[player].throttle, is_time_attack);
    const float brake = trigger(&triggers[player].brake, is_time_attack);
    if ((controls & CONTROLS_ACCELERATE) == 0 && throttle > 0.0f) {
        pedals[player].throttle = throttle;
        controls |= CONTROLS_ACCELERATE;
    }
    if ((controls & CONTROLS_BRAKE) == 0 && brake > 0.0f) {
        pedals[player].brake = brake;
        controls |= CONTROLS_BRAKE;
    }
    return controls;
}

static uint8_t hold_throttle(uint8_t* rdram, gpr car, int player, uint8_t controls) {
    static const AeroSetting settings[PLAYER_COUNT] = {AERO_SETTING_AUTO_ACCELERATE_P1, AERO_SETTING_AUTO_ACCELERATE_P2};
    const AeroThrottleGate gate = {
        .enabled = aero_setting_int(settings[player]) != 0,
        .scene = GLOBAL_W(SCENE_CURRENT),
        .phase = GLOBAL_W(SCENE_PHASE),
        .race_mode = aero_race_mode(rdram),
        .control_mode = MEM_BU(CAR_CONTROL_MODE, car),
        .braking = (controls & CONTROLS_BRAKE) != 0,
    };
    const int lifts = gate.enabled && aero_throttle_tap_lifts(&taps[player], (controls & CONTROLS_ACCELERATE) != 0);
    if (!aero_holds_throttle(&gate)) return controls;
    pedals[player].throttle = 1.0f;
    return lifts ? controls & (uint8_t)~CONTROLS_ACCELERATE : controls | CONTROLS_ACCELERATE;
}

uint8_t aero_assists_controls(uint8_t* rdram, gpr car, int player, uint8_t controls) {
    return hold_throttle(rdram, car, player, press_pedals(rdram, player, controls));
}

void aero_assists_restore_lessons(unsigned learned) {
    atomic_store(&learned_lessons, learned);
    atomic_store(&restored_lessons, learned);
    atomic_store(&restore_pending, 1);
}

unsigned aero_assists_learned_lessons(void) { return atomic_load(&learned_lessons); }

AeroCoachDisplay aero_assists_coach_display(void) {
    const unsigned buttons = atomic_load_explicit(&shown_buttons, memory_order_relaxed);
    return (AeroCoachDisplay){
        .view = {(AeroHint)atomic_load_explicit(&shown_hint, memory_order_acquire),
                 atomic_load_explicit(&shown_progress, memory_order_relaxed)},
        .accelerate_button = (uint16_t)(buttons >> 16),
        .brake_button = (uint16_t)buttons,
        .tick = atomic_load_explicit(&shown_tick, memory_order_relaxed),
    };
}

static float countdown_progress(uint8_t* rdram) {
    enum { READY_FRAME = 105, GO_FRAME = 195 };
    const int32_t elapsed = (int32_t)((uint32_t)MEM_W(RACE_CLOCK, RACE_STATE) -
                                      (uint32_t)MEM_H(RACE_START_DELAY, RACE_STATE));
    return (float)(elapsed - READY_FRAME) / (float)(GO_FRAME - READY_FRAME);
}

static int is_sliding(uint8_t* rdram, gpr car) { return (MEM_W(CAR_FLAGS, car) & CAR_FLAG_SLIDING) != 0; }

static int has_boost_start(uint8_t* rdram, gpr car) {
    const float strongest_cruise = 1.5f * 1.5f;
    return MEM_BU(CAR_BOOST_TIMER, car) == 0 &&
           aero_guest_load_f32(rdram, car, CAR_THRUST) >
               strongest_cruise * aero_guest_load_f32(rdram, MEM_W(CAR_SETTINGS, car), SETTINGS_THRUST);
}

int aero_assists_is_coaching(void) { return aero_setting_int(AERO_SETTING_FLIGHT_COACH) != FLIGHT_COACH_OFF; }

void aero_assists_watch(uint8_t* rdram, gpr car, uint16_t accelerate_button, uint16_t brake_button) {
    if (atomic_exchange(&restore_pending, 0) != 0) aero_coach_restore(&coach, atomic_load(&restored_lessons));
    const int32_t mode = aero_race_mode(rdram);
    const int32_t phase = GLOBAL_W(SCENE_PHASE);
    const int coached = GLOBAL_W(SCENE_CURRENT) == SCENE_RACE && mode >= RACE_MODE_TIME_ATTACK && mode < RACE_MODE_VERSUS;
    static int was_counting_down;
    static int starts_next;
    const int counting_down = coached && phase == PHASE_COUNTDOWN;
    if (counting_down && !was_counting_down) aero_coach_begin_race(&coach);
    if (counting_down) starts_next = 1;
    was_counting_down = counting_down;

    const uint8_t controls = MEM_BU(CAR_CONTROLS, car);
    const int live = coached && phase == PHASE_RACING && MEM_BU(CAR_CONTROL_MODE, car) == CONTROL_MODE_RACE;
    const AeroCoachCar now = {
        .live = live,
        .counting_down = counting_down,
        .at_go = GLOBAL_W(RACE_COUNTDOWN_STEP) == COUNTDOWN_GO,
        .countdown = counting_down ? countdown_progress(rdram) : 0.0f,
        .boost_started = live && starts_next && has_boost_start(rdram, car),
        .drifting = MEM_BU(CAR_DRIFT_FRAMES, car) != 0,
        .sliding = is_sliding(rdram, car),
        .boosting = MEM_BU(CAR_BOOST_TIMER, car) != 0,
        .over_water = (MEM_W(CAR_FLAGS, car) & CAR_FLAG_OVER_WATER) != 0,
        .braking = (controls & CONTROLS_BRAKE) != 0,
        .easy_turbo = atomic_load_explicit(&easy_turbo, memory_order_relaxed),
        .heat = aero_guest_load_f32(rdram, car, CAR_HEAT),
    };
    if (live) starts_next = 0;
    const AeroCoachView view = aero_coach_advance(&coach, &now, aero_setting_int(AERO_SETTING_FLIGHT_COACH));
    atomic_store(&learned_lessons, aero_coach_learned(&coach));
    atomic_store_explicit(&shown_buttons, (unsigned)accelerate_button << 16 | brake_button, memory_order_relaxed);
    atomic_fetch_add_explicit(&shown_tick, 1, memory_order_relaxed);
    atomic_store_explicit(&shown_progress, view.progress, memory_order_relaxed);
    atomic_store_explicit(&shown_hint, view.hint, memory_order_release);
}

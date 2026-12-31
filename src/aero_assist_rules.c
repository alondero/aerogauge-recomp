#include "aero_assist_rules.h"

#include "aero_car_layout.h"
#include "aero_race_layout.h"
#include "aero_settings.h"

#define PEDAL_DEAD_ZONE  0.05f
#define PEDAL_FULL       0.95f

#define HEAT_WARNING     75.0f
#define HEAT_LIMIT       80.0f
#define HEAT_RECOVERED   50.0f
#define HEAT_WORTH_NOTING 10.0f

enum {
    THROTTLE_LIFT_FRAMES = 3,
    FLASH_FRAMES = 40,
    LAUNCH_RELEASE_FRAMES = 20,
    WATER_HINT_FRAMES = 75,
    WATER_LESSON_FRAMES = 15,
};

float aero_pedal_amount(float raw) {
    if (!(raw >= PEDAL_DEAD_ZONE)) return 0.0f;
    if (raw >= PEDAL_FULL) return 1.0f;
    return (raw - PEDAL_DEAD_ZONE) / (PEDAL_FULL - PEDAL_DEAD_ZONE);
}

int aero_holds_throttle(const AeroThrottleGate* gate) {
    if (!gate->enabled || gate->scene != SCENE_RACE) return 0;
    if (gate->race_mode < RACE_MODE_TIME_ATTACK || gate->race_mode > RACE_MODE_VERSUS) return 0;
    if (gate->phase == PHASE_COUNTDOWN) return gate->control_mode == CONTROL_MODE_COUNTDOWN;
    return gate->phase == PHASE_RACING && gate->control_mode == CONTROL_MODE_RACE && !gate->braking;
}

int aero_throttle_tap_lifts(AeroThrottleTap* tap, int button_down) {
    if (tap->button_was_down && !button_down) tap->lift_frames = THROTTLE_LIFT_FRAMES;
    tap->button_was_down = button_down;
    if (tap->lift_frames == 0) return 0;
    --tap->lift_frames;
    return 1;
}

static int is_learned(const AeroCoach* coach, AeroLesson lesson) {
    return coach->successes[lesson] >= AERO_LESSON_REPEATS;
}

static int teaches(const AeroCoach* coach, AeroLesson lesson, int coach_mode) {
    return coach_mode == FLIGHT_COACH_FULL || (coach_mode == FLIGHT_COACH_HINTS && !is_learned(coach, lesson));
}

static void succeed(AeroCoach* coach, AeroLesson lesson, AeroHint flash, int coach_mode) {
    if (flash != AERO_HINT_NONE && teaches(coach, lesson, coach_mode)) {
        coach->flash = flash;
        coach->flash_frames = FLASH_FRAMES;
    }
    if (!is_learned(coach, lesson)) ++coach->successes[lesson];
}

static void watch_heat(AeroCoach* coach, float heat, int coach_mode) {
    if (heat > HEAT_LIMIT) coach->burnt_out = 1;
    if (heat >= HEAT_WARNING) {
        coach->was_hot = 1;
    } else if (coach->was_hot && heat < HEAT_RECOVERED) {
        if (!coach->burnt_out) succeed(coach, AERO_LESSON_HEAT, AERO_HINT_NONE, coach_mode);
        coach->was_hot = 0;
        coach->burnt_out = 0;
    }
}

static void watch_water(AeroCoach* coach, const AeroCoachCar* car, int coach_mode) {
    if (!car->over_water) {
        if (coach->water_frames >= WATER_LESSON_FRAMES) {
            succeed(coach, AERO_LESSON_WATER, AERO_HINT_NONE, coach_mode);
        }
        coach->water_frames = 0;
    } else if (coach->water_frames > 0 || car->heat >= HEAT_WORTH_NOTING) {
        ++coach->water_frames;
    }
}

static AeroCoachView coach_launch(AeroCoach* coach, const AeroCoachCar* car, int coach_mode) {
    const AeroHint hint = car->at_go ? AERO_HINT_RELEASE_FOR_LAUNCH : AERO_HINT_HOLD_FOR_LAUNCH;
    const int shown = teaches(coach, AERO_LESSON_LAUNCH, coach_mode) && car->countdown > 0.0f;
    coach->launching = 1;
    coach->go_frames = 0;
    return (AeroCoachView){shown ? hint : AERO_HINT_NONE, car->countdown < 1.0f ? car->countdown : 1.0f};
}

static AeroHint coach_heat(const AeroCoach* coach, const AeroCoachCar* car, int coach_mode) {
    if (coach->water_frames > 0 && coach->water_frames <= WATER_HINT_FRAMES &&
        teaches(coach, AERO_LESSON_WATER, coach_mode)) return AERO_HINT_WATER_COOLING;
    if (car->heat < HEAT_WARNING || !teaches(coach, AERO_LESSON_HEAT, coach_mode)) return AERO_HINT_NONE;
    return car->heat > HEAT_LIMIT ? AERO_HINT_OVERHEATED : AERO_HINT_HOT;
}

static AeroHint coach_turbo(const AeroCoach* coach, const AeroCoachCar* car, int coach_mode) {
    if (!car->drifting || car->boosting || car->heat >= HEAT_LIMIT) return AERO_HINT_NONE;
    if (!teaches(coach, AERO_LESSON_TURBO, coach_mode)) return AERO_HINT_NONE;
    if (car->easy_turbo) return AERO_HINT_PRESS_TURBO;
    return car->sliding ? AERO_HINT_TAP_THROTTLE : AERO_HINT_SLIDE;
}

void aero_coach_begin_race(AeroCoach* coach) {
    AeroCoach fresh = {0};
    for (int i = 0; i < AERO_LESSON_COUNT; ++i) fresh.successes[i] = coach->successes[i];
    *coach = fresh;
}

AeroCoachView aero_coach_advance(AeroCoach* coach, const AeroCoachCar* car, int coach_mode) {
    const AeroCoachView nothing = {AERO_HINT_NONE, 0.0f};
    if (coach_mode == FLIGHT_COACH_OFF) return nothing;
    if (car->counting_down) return coach_launch(coach, car, coach_mode);
    if (!car->live) return nothing;

    if (car->boost_started) succeed(coach, AERO_LESSON_LAUNCH, AERO_HINT_LAUNCHED, coach_mode);
    if (car->boosting && !coach->was_boosting) succeed(coach, AERO_LESSON_TURBO, AERO_HINT_TURBO, coach_mode);
    coach->was_boosting = car->boosting != 0;
    watch_heat(coach, car->heat, coach_mode);
    watch_water(coach, car, coach_mode);
    if (coach->launching && ++coach->go_frames > LAUNCH_RELEASE_FRAMES) coach->launching = 0;

    const float heat = car->heat < HEAT_LIMIT ? car->heat / HEAT_LIMIT : 1.0f;
    if (coach->launching && car->braking && teaches(coach, AERO_LESSON_LAUNCH, coach_mode)) {
        return (AeroCoachView){AERO_HINT_RELEASE_FOR_LAUNCH, 1.0f};
    }
    if (coach->flash_frames > 0) {
        --coach->flash_frames;
        return (AeroCoachView){coach->flash, heat};
    }
    const AeroHint about_heat = coach_heat(coach, car, coach_mode);
    return (AeroCoachView){about_heat != AERO_HINT_NONE ? about_heat : coach_turbo(coach, car, coach_mode), heat};
}

unsigned aero_coach_learned(const AeroCoach* coach) {
    unsigned learned = 0;
    for (int i = 0; i < AERO_LESSON_COUNT; ++i) learned |= (unsigned)is_learned(coach, (AeroLesson)i) << i;
    return learned;
}

void aero_coach_restore(AeroCoach* coach, unsigned learned) {
    for (int i = 0; i < AERO_LESSON_COUNT; ++i) {
        coach->successes[i] = (learned >> i & 1) != 0 ? AERO_LESSON_REPEATS : 0;
    }
}

#include <cmath>
#include <cstdio>
#include <limits>

#include "aero_assist_rules.h"
#include "aero_car_layout.h"
#include "aero_race_layout.h"
#include "aero_settings.h"

static int failures = 0;

static void expect(bool condition, const char* what) {
    if (condition) return;
    std::fprintf(stderr, "FAIL: %s\n", what);
    ++failures;
}

static void test_pedals() {
    expect(aero_pedal_amount(0.0f) == 0.0f && aero_pedal_amount(0.049f) == 0.0f, "a resting trigger is released");
    expect(aero_pedal_amount(std::numeric_limits<float>::quiet_NaN()) == 0.0f, "an invalid trigger is released");
    expect(aero_pedal_amount(-1.0f) == 0.0f, "a negative trigger is released");
    float previous = 0.0f;
    float largest_step = 0.0f;
    for (int i = 50; i <= 950; ++i) {
        const float amount = aero_pedal_amount(float(i) / 1000.0f);
        expect(amount >= previous, "squeezing further never lets go");
        largest_step = std::fmax(largest_step, amount - previous);
        previous = amount;
    }
    expect(largest_step < 0.002f, "the pedal moves smoothly");
    expect(aero_pedal_amount(0.95f) == 1.0f && aero_pedal_amount(1.0f) == 1.0f, "a full squeeze is the button");
}

static void test_auto_accelerate() {
    for (int scene = 0; scene <= SCENE_SAVE; ++scene)
        for (int phase = 0; phase <= PHASE_LEAVE; ++phase)
            for (int mode = 0; mode < RACE_MODE_COUNT; ++mode)
                for (int control = CONTROL_MODE_COUNTDOWN; control <= CONTROL_MODE_WRECKED; ++control)
                    for (int braking = 0; braking < 2; ++braking) {
                        AeroThrottleGate gate{1, scene, phase, mode, control, braking};
                        const bool playing = scene == SCENE_RACE && mode <= RACE_MODE_VERSUS;
                        const bool launch = phase == PHASE_COUNTDOWN && control == CONTROL_MODE_COUNTDOWN;
                        const bool driving = phase == PHASE_RACING && control == CONTROL_MODE_RACE && !braking;
                        expect(aero_holds_throttle(&gate) == (playing && (launch || driving)),
                               "the throttle is held only while a player drives");
                        gate.enabled = 0;
                        expect(!aero_holds_throttle(&gate), "auto-accelerate can be turned off");
                    }
    AeroThrottleTap tap{};
    expect(!aero_throttle_tap_lifts(&tap, 0) && !aero_throttle_tap_lifts(&tap, 1), "pressing does not lift");
    int lifted = 0;
    for (int i = 0; i < 20; ++i) lifted += aero_throttle_tap_lifts(&tap, 0);
    expect(lifted == 3, "a tap lifts the throttle for a moment");
}

static AeroCoachCar driving(float heat = 0.0f) {
    AeroCoachCar car{};
    car.live = 1;
    car.heat = heat;
    return car;
}

static AeroHint after(AeroCoach& coach, const AeroCoachCar& car, int frames = 1, int mode = FLIGHT_COACH_HINTS) {
    AeroHint hint = AERO_HINT_NONE;
    for (int i = 0; i < frames; ++i) hint = aero_coach_advance(&coach, &car, mode).hint;
    return hint;
}

static void test_launch() {
    AeroCoach coach{};
    for (int race = 1; race <= 4; ++race) {
        aero_coach_begin_race(&coach);
        AeroCoachCar car{};
        car.counting_down = 1;
        car.countdown = -0.5f;
        expect(after(coach, car) == AERO_HINT_NONE, "nothing shows before Ready");
        car.countdown = 0.5f;
        const AeroCoachView view = aero_coach_advance(&coach, &car, FLIGHT_COACH_HINTS);
        expect(view.hint == (race <= 3 ? AERO_HINT_HOLD_FOR_LAUNCH : AERO_HINT_NONE), "the launch tip retires");
        expect(view.progress == 0.5f, "the launch bar follows the countdown");
        car.at_go = 1;
        car.countdown = 1.2f;
        expect(aero_coach_advance(&coach, &car, FLIGHT_COACH_FULL).hint == AERO_HINT_RELEASE_FOR_LAUNCH,
               "GO asks for the brake to be released");
        car = driving();
        car.boost_started = 1;
        expect(after(coach, car) == (race <= 2 ? AERO_HINT_LAUNCHED : race == 3 ? AERO_HINT_LAUNCHED : AERO_HINT_NONE),
               "a boost start is confirmed");
        car.boost_started = 0;
        after(coach, car, 100);
    }
    expect(aero_coach_learned(&coach) == 1u << AERO_LESSON_LAUNCH, "three boost starts teach the launch");
}

static void test_turbo() {
    AeroCoach coach{};
    for (int boost = 1; boost <= 4; ++boost) {
        const bool taught = boost > 3;
        AeroCoachCar car = driving();
        expect(after(coach, car) == AERO_HINT_NONE, "driving straight shows nothing");
        car.drifting = 1;
        expect(after(coach, car) == (taught ? AERO_HINT_NONE : AERO_HINT_SLIDE), "a drift asks for a slide");
        car.sliding = 1;
        expect(after(coach, car) == (taught ? AERO_HINT_NONE : AERO_HINT_TAP_THROTTLE), "a slide asks for a tap");
        car.easy_turbo = 1;
        expect(after(coach, car) == (taught ? AERO_HINT_NONE : AERO_HINT_PRESS_TURBO), "Easy Turbo asks for its button");
        car.boosting = 1;
        expect(after(coach, car) == (taught ? AERO_HINT_NONE : AERO_HINT_TURBO), "a Turbo is confirmed");
        after(coach, car, 100);
        expect(coach.successes[AERO_LESSON_TURBO] == (boost < 3 ? boost : 3), "a long Turbo counts once");
        after(coach, driving());
    }
    AeroCoachCar car = driving();
    car.drifting = 1;
    expect(after(coach, car, 1, FLIGHT_COACH_FULL) == AERO_HINT_SLIDE, "Full keeps teaching");
    expect(after(coach, car, 1, FLIGHT_COACH_OFF) == AERO_HINT_NONE, "Off never teaches");
    car.heat = 80.0f;
    expect(after(coach, car, 1, FLIGHT_COACH_FULL) == AERO_HINT_HOT, "a hot engine outranks the Turbo tip");
}

static void test_heat() {
    AeroCoach coach{};
    expect(after(coach, driving(74.9f)) == AERO_HINT_NONE, "a warm engine is fine");
    expect(after(coach, driving(75.0f)) == AERO_HINT_HOT, "a hot engine is a warning");
    AeroCoachCar wet = driving(76.0f);
    wet.over_water = 1;
    expect(after(coach, wet) == AERO_HINT_WATER_COOLING, "water outranks the heat warning");
    expect(after(coach, wet, 200) == AERO_HINT_HOT, "the water tip is brief");
    after(coach, driving(10.0f));
    expect(coach.successes[AERO_LESSON_HEAT] == 1 && coach.successes[AERO_LESSON_WATER] == 1, "cooling down counts");
    expect(after(coach, driving(500.0f)) == AERO_HINT_OVERHEATED, "a burnt engine is named");
    after(coach, driving(10.0f));
    expect(coach.successes[AERO_LESSON_HEAT] == 1, "a burnt engine teaches nothing");
    wet.heat = 0.0f;
    expect(after(coach, wet, 60) == AERO_HINT_NONE, "water means nothing to a cold engine");
    AeroCoachCar parked{};
    parked.heat = 90.0f;
    expect(after(coach, parked) == AERO_HINT_NONE, "nothing shows outside a live race");
}

static void test_memory() {
    AeroCoach coach{};
    for (unsigned learned = 0; learned < 1u << AERO_LESSON_COUNT; ++learned) {
        aero_coach_restore(&coach, learned);
        aero_coach_begin_race(&coach);
        expect(aero_coach_learned(&coach) == learned, "learned lessons survive a restart");
    }
}

int main() {
    test_pedals();
    test_auto_accelerate();
    test_launch();
    test_turbo();
    test_heat();
    test_memory();
    return failures == 0 ? 0 : 1;
}

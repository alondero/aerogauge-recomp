#ifndef AERO_ASSIST_RULES_H
#define AERO_ASSIST_RULES_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

float aero_pedal_amount(float raw);

typedef struct {
    int enabled;
    int scene;
    int phase;
    int race_mode;
    int control_mode;
    int braking;
} AeroThrottleGate;

int aero_holds_throttle(const AeroThrottleGate* gate);

typedef struct {
    int button_was_down;
    int lift_frames;
} AeroThrottleTap;

int aero_throttle_tap_lifts(AeroThrottleTap* tap, int button_down);

typedef enum {
    AERO_LESSON_LAUNCH,
    AERO_LESSON_TURBO,
    AERO_LESSON_HEAT,
    AERO_LESSON_WATER,
    AERO_LESSON_COUNT
} AeroLesson;

enum { AERO_LESSON_REPEATS = 3 };

typedef enum {
    AERO_HINT_NONE,
    AERO_HINT_HOLD_FOR_LAUNCH,
    AERO_HINT_RELEASE_FOR_LAUNCH,
    AERO_HINT_LAUNCHED,
    AERO_HINT_SLIDE,
    AERO_HINT_TAP_THROTTLE,
    AERO_HINT_PRESS_TURBO,
    AERO_HINT_TURBO,
    AERO_HINT_HOT,
    AERO_HINT_OVERHEATED,
    AERO_HINT_WATER_COOLING
} AeroHint;

typedef struct {
    int live;
    int counting_down;
    int at_go;
    float countdown;
    int boost_started;
    int drifting;
    int sliding;
    int boosting;
    int over_water;
    int braking;
    int easy_turbo;
    float heat;
} AeroCoachCar;

typedef struct {
    uint8_t successes[AERO_LESSON_COUNT];
    uint8_t was_boosting;
    uint8_t was_hot;
    uint8_t burnt_out;
    uint8_t launching;
    int go_frames;
    int flash_frames;
    int water_frames;
    AeroHint flash;
} AeroCoach;

typedef struct {
    AeroHint hint;
    float progress;
} AeroCoachView;

void aero_coach_begin_race(AeroCoach* coach);
AeroCoachView aero_coach_advance(AeroCoach* coach, const AeroCoachCar* car, int coach_mode);
unsigned aero_coach_learned(const AeroCoach* coach);
void aero_coach_restore(AeroCoach* coach, unsigned learned);

#ifdef __cplusplus
}
#endif

#endif

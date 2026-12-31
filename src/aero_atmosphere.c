#include "aero_atmosphere.h"

#include <stdatomic.h>

#include "aero_guest_math.h"
#include "aero_race.h"
#include "aero_settings.h"

static _Atomic float draw_distance = 1.0f;
static int replaced;

void aero_haze_set_draw_distance(float scale) {
    atomic_store_explicit(&draw_distance, scale, memory_order_relaxed);
}

AeroHaze aero_haze_course_fog(uint8_t* rdram, gpr record) {
    AeroHaze retail;
    for (int i = 0; i < COLOR_SIZE; ++i) retail.color[i] = MEM_BU(FOG_COLOR + i, record);
    retail.near = MEM_W(FOG_NEAR, record);
    retail.far = MEM_W(FOG_FAR, record);
    const int style = aero_setting_int(AERO_SETTING_ATMOSPHERIC_HAZE);
    replaced = style != HAZE_ORIGINAL;
    return aero_haze_for_course(style, MEM_B(SETUP_COURSE, RACE_SETUP), retail,
                                atomic_load_explicit(&draw_distance, memory_order_relaxed));
}

static int is_race_shown(uint8_t* rdram) {
    const int32_t phase = GLOBAL_W(SCENE_PHASE);
    return GLOBAL_W(SCENE_REQUESTED) == SCENE_RACE &&
           (phase == PHASE_COUNTDOWN || phase == PHASE_RACING || phase == PHASE_PAUSED);
}

void aero_haze_tick(uint8_t* rdram) {
    if (!replaced && aero_setting_int(AERO_SETTING_ATMOSPHERIC_HAZE) == HAZE_ORIGINAL) return;
    if (!is_race_shown(rdram)) return;
    const gpr fog = ADD32(RENDER_STATE, RENDER_FOG);
    const AeroHaze haze = aero_haze_course_fog(rdram, ADD32(COURSE_FOG, MEM_B(SETUP_COURSE, RACE_SETUP) * FOG_SIZE));
    for (int i = 0; i < COLOR_SIZE; ++i) MEM_B(FOG_COLOR + i, fog) = (int8_t)haze.color[i];
    MEM_W(FOG_NEAR, fog) = haze.near;
    MEM_W(FOG_FAR, fog) = haze.far;
}

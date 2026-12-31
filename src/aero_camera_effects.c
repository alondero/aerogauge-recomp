#include "aero_camera_effects.h"

#include <stdatomic.h>

#include "aero_camera_math.h"
#include "aero_race.h"
#include "aero_settings.h"

enum { PLAYER_COUNT = 2, CAMERAS_PER_PLAYER = 2 };

#define RETAIL_CULL_COSINE 0.5f

typedef struct {
    AeroCameraMotion motion;
    uint32_t clock;
    int touching;
} PlayerView;

static PlayerView views[PLAYER_COUNT];
static atomic_int look_behind[PLAYER_COUNT];
static _Atomic float output_aspect = 4.0f / 3.0f;
static float cull_cosine = RETAIL_CULL_COSINE;

void aero_camera_set_output_aspect(float aspect) {
    atomic_store_explicit(&output_aspect, aspect, memory_order_relaxed);
}

void aero_camera_set_look_behind(int player, int held) {
    if (player >= 0 && player < PLAYER_COUNT) atomic_store_explicit(&look_behind[player], held, memory_order_relaxed);
}

int aero_camera_is_race_view(uint8_t* rdram) {
    const int32_t mode = aero_race_mode(rdram);
    const int32_t phase = GLOBAL_W(SCENE_PHASE);
    return mode >= RACE_MODE_TIME_ATTACK && mode <= RACE_MODE_VERSUS &&
           (phase == PHASE_COUNTDOWN || phase == PHASE_RACING);
}

float aero_camera_chase_scale(uint8_t* rdram) {
    const float scale = aero_setting(AERO_SETTING_CAMERA_CHASE_DISTANCE);
    return scale != 1.0f && aero_camera_is_race_view(rdram) ? scale : 1.0f;
}

float aero_camera_chase_rise(uint8_t* rdram) {
    const float rise = aero_setting(AERO_SETTING_CAMERA_CHASE_HEIGHT);
    return rise != 0.0f && aero_camera_is_race_view(rdram) ? rise : 0.0f;
}

float aero_camera_cull_cosine(void) { return cull_cosine; }

static float share(AeroSetting setting) { return aero_setting(setting) / 100.0f; }

static AeroCameraPoint point(AeroVector value) { return (AeroCameraPoint){value.x, value.y, value.z}; }

static int any_effect(int looking_behind) {
    return looking_behind || aero_setting(AERO_SETTING_CAMERA_BASE_FOV) != AERO_CAMERA_RETAIL_FOV ||
           aero_setting_int(AERO_SETTING_CAMERA_DYNAMIC_FOV) != 0 ||
           aero_setting(AERO_SETTING_CAMERA_SHAKE_STRENGTH) != 0.0f ||
           aero_setting(AERO_SETTING_CAMERA_BANK_FOLLOW) != 0.0f ||
           aero_setting_int(AERO_SETTING_CAMERA_ULTRAWIDE_FOV_SCALING) != 0;
}

static float impact_severity(uint8_t* rdram, gpr car, PlayerView* view) {
    const float hardest_speed = 200.0f, lightest = 0.3f, scrape = 0.25f, car_share = 0.7f;
    const uint32_t flags = (uint32_t)MEM_W(CAR_FLAGS, car);
    const uint32_t wall = flags >> CAR_WALL_CONTACT_SHIFT & CAR_CONTACT_MASK;
    const uint32_t other = flags >> CAR_OTHER_CAR_CONTACT_SHIFT & CAR_CONTACT_MASK;
    const int hit_wall = wall != CONTACT_NONE && wall != CONTACT_UNDERSIDE;
    const int hit_car = other != CONTACT_NONE && other != CONTACT_UNDERSIDE;
    const int first = !view->touching;
    view->touching = hit_wall || hit_car;
    if (!view->touching) return 0.0f;
    if (!first) return scrape;
    const float severity = lightest + aero_guest_load_f32(rdram, car, CAR_IMPACT_SPEED) / hardest_speed;
    return hit_wall ? severity : severity * car_share;
}

static void look_back(uint8_t* rdram, gpr camera, gpr car) {
    const AeroVector position = aero_guest_load_vector(rdram, car, CAR_POSITION);
    const AeroVector ahead = aero_guest_load_vector(rdram, car, CAR_FORWARD_AXIS);
    const AeroVector up = aero_guest_load_vector(rdram, car, CAR_SUPPORT_PLANE);
    const float away = -aero_guest_load_f32(rdram, camera, RACE_CAMERA_EYE_OFFSET + CAMERA_OFFSET_FORWARD);
    const float rise = aero_guest_load_f32(rdram, camera, RACE_CAMERA_EYE_OFFSET + CAMERA_OFFSET_UP);
    const float reach = aero_guest_load_f32(rdram, camera, RACE_CAMERA_TARGET_OFFSET + CAMERA_OFFSET_FORWARD);
    const AeroVector eye = {
        position.x + ahead.x * away + up.x * rise, position.y + ahead.y * away + up.y * rise,
        position.z + ahead.z * away + up.z * rise,
    };
    aero_guest_store_vector(rdram, camera, RACE_CAMERA_EYE, eye);
    aero_guest_store_vector(rdram, camera, RACE_CAMERA_TARGET, (AeroVector){
        eye.x - ahead.x * (away + reach), eye.y - ahead.y * (away + reach), eye.z - ahead.z * (away + reach),
    });
    aero_guest_store_vector(rdram, camera, RACE_CAMERA_UP, up);
}

static void shake_view(uint8_t* rdram, gpr camera, const AeroCameraMotion* motion, uint32_t clock) {
    const AeroCameraPoint offset = aero_camera_shake_offset(motion, clock);
    if (offset.x == 0.0f && offset.y == 0.0f) return;
    AeroVector eye = aero_guest_load_vector(rdram, camera, RACE_CAMERA_EYE);
    AeroVector target = aero_guest_load_vector(rdram, camera, RACE_CAMERA_TARGET);
    const AeroVector up = aero_guest_load_vector(rdram, camera, RACE_CAMERA_UP);
    AeroVector side = {
        (target.y - eye.y) * up.z - (target.z - eye.z) * up.y, (target.z - eye.z) * up.x - (target.x - eye.x) * up.z,
        (target.x - eye.x) * up.y - (target.y - eye.y) * up.x,
    };
    const float length = sqrtf(side.x * side.x + side.y * side.y + side.z * side.z);
    if (!(length > 0.0f)) return;
    const float across = offset.x / length;
    const AeroVector move = {
        side.x * across + up.x * offset.y, side.y * across + up.y * offset.y, side.z * across + up.z * offset.y,
    };
    eye = (AeroVector){eye.x + move.x, eye.y + move.y, eye.z + move.z};
    target = (AeroVector){target.x - move.x, target.y - move.y, target.z - move.z};
    aero_guest_store_vector(rdram, camera, RACE_CAMERA_EYE, eye);
    aero_guest_store_vector(rdram, camera, RACE_CAMERA_TARGET, target);
}

static AeroCameraPoint view_direction(uint8_t* rdram, gpr camera) {
    const AeroVector eye = aero_guest_load_vector(rdram, camera, RACE_CAMERA_EYE);
    const AeroVector target = aero_guest_load_vector(rdram, camera, RACE_CAMERA_TARGET);
    return (AeroCameraPoint){target.x - eye.x, target.y - eye.y, target.z - eye.z};
}

static float set_field_of_view(uint8_t* rdram, gpr camera, float retail, const AeroCameraMotion* motion,
                               float aspect) {
    const float base = aero_camera_base_field_of_view(retail, aero_setting(AERO_SETTING_CAMERA_BASE_FOV));
    const float widening = motion->speed_widening + motion->boost_widening;
    float field_of_view = base == retail && widening == 0.0f ? retail : aero_camera_field_of_view(base, widening);
    if (aero_setting_int(AERO_SETTING_CAMERA_ULTRAWIDE_FOV_SCALING) != 0) {
        field_of_view = aero_camera_wide_field_of_view(field_of_view, aspect);
    }
    aero_guest_store_f32(rdram, camera, RACE_CAMERA_SCENE + SCENE_CAMERA_FIELD_OF_VIEW, field_of_view);
    return field_of_view;
}

AeroRetailView aero_camera_begin_view(uint8_t* rdram, gpr camera) {
    AeroRetailView retail = {0};
    const int32_t player = (int32_t)SUB32(camera, CAMERAS) / RACE_CAMERA_SIZE / CAMERAS_PER_PLAYER;
    if (player < 0 || player >= PLAYER_COUNT) return retail;
    const int held = atomic_load_explicit(&look_behind[player], memory_order_relaxed);
    if (!any_effect(held) || !aero_camera_is_race_view(rdram)) return retail;

    PlayerView* view = &views[player];
    const gpr car = MEM_W(RACE_CAMERA_CAR, camera);
    const uint32_t clock = (uint32_t)MEM_W(RACE_CLOCK, RACE_STATE);
    if (clock < view->clock) *view = (PlayerView){0};
    view->clock = clock;

    retail.changed = 1;
    retail.field_of_view = aero_guest_load_f32(rdram, camera, RACE_CAMERA_SCENE + SCENE_CAMERA_FIELD_OF_VIEW);
    retail.up = aero_guest_load_vector(rdram, camera, RACE_CAMERA_UP);

    const int looking_back = held && GLOBAL_W(SCENE_PHASE) == PHASE_RACING;
    if (looking_back) look_back(rdram, camera, car);
    const AeroCameraPoint forward = view_direction(rdram, camera);
    const AeroCameraPoint up = point(aero_guest_load_vector(rdram, camera, RACE_CAMERA_UP));
    const AeroCameraPoint car_up = point(aero_guest_load_vector(rdram, car, CAR_BODY_UP_AXIS));
    const AeroCameraDrive drive = {
        .speed = aero_guest_load_f32(rdram, car, CAR_SPEED),
        .boosting = MEM_BU(CAR_BOOST_TIMER, car) != 0,
        .impact = impact_severity(rdram, car, view),
        .roll = looking_back ? 0.0f
            : aero_camera_followed_roll(forward, up, car_up, share(AERO_SETTING_CAMERA_BANK_FOLLOW)),
        .widening_strength = aero_setting_int(AERO_SETTING_CAMERA_DYNAMIC_FOV) != 0
            ? share(AERO_SETTING_CAMERA_DYNAMIC_FOV_STRENGTH) : 0.0f,
        .shake_strength = share(AERO_SETTING_CAMERA_SHAKE_STRENGTH),
    };
    aero_camera_advance(&view->motion, &drive);
    if (!looking_back && view->motion.roll != 0.0f) {
        const AeroCameraPoint rolled = aero_camera_roll_up(forward, up, view->motion.roll);
        aero_guest_store_vector(rdram, camera, RACE_CAMERA_UP, (AeroVector){rolled.x, rolled.y, rolled.z});
    }
    shake_view(rdram, camera, &view->motion, clock);
    const float aspect = atomic_load_explicit(&output_aspect, memory_order_relaxed);
    const float field_of_view = set_field_of_view(rdram, camera, retail.field_of_view, &view->motion, aspect);
    cull_cosine = aero_camera_cull_cosine_for(field_of_view, aspect);
    return retail;
}

void aero_camera_end_view(uint8_t* rdram, gpr camera, AeroRetailView retail) {
    cull_cosine = RETAIL_CULL_COSINE;
    if (!retail.changed) return;
    aero_guest_store_f32(rdram, camera, RACE_CAMERA_SCENE + SCENE_CAMERA_FIELD_OF_VIEW, retail.field_of_view);
    aero_guest_store_vector(rdram, camera, RACE_CAMERA_UP, retail.up);
}

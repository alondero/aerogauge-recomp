#include "aero_camera_math.h"

#include <math.h>

#define DEGREES_PER_RADIAN 57.29577951308232f
#define WIDESCREEN_ASPECT  (16.0f / 9.0f)
#define ORIGINAL_ASPECT    (4.0f / 3.0f)

static float clamp(float value, float low, float high) {
    return value < low ? low : value > high ? high : value;
}

static float dot(AeroCameraPoint a, AeroCameraPoint b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

static AeroCameraPoint cross(AeroCameraPoint a, AeroCameraPoint b) {
    return (AeroCameraPoint){a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

static int normalize(AeroCameraPoint* value) {
    const float length = sqrtf(dot(*value, *value));
    if (!(length > 1e-6f)) return 0;
    *value = (AeroCameraPoint){value->x / length, value->y / length, value->z / length};
    return 1;
}

float aero_camera_damp(float value, float target, float rate) {
    const float settled = 0.005f;
    const float next = value + (target - value) * (1.0f - expf(-rate / AERO_CAMERA_FRAMES_PER_SECOND));
    return isfinite(next) && fabsf(target - next) > settled ? next : target;
}

float aero_camera_speed_widening(float speed) {
    if (!isfinite(speed) || speed <= 0.0f) return 0.0f;
    const float share = clamp(speed / AERO_CAMERA_FULL_SPEED, 0.0f, 1.0f);
    return AERO_CAMERA_SPEED_WIDENING * share * share;
}

void aero_camera_advance(AeroCameraMotion* motion, const AeroCameraDrive* drive) {
    const float speed_rate = 4.0f, punch_rate = 11.0f, release_rate = 3.5f, roll_rate = 6.0f;
    const float impact_decay = 0.8f, silent = 0.02f, turbo_shake = 0.3f;
    const float widening = clamp(drive->widening_strength, 0.0f, 1.0f);
    const float shake = clamp(drive->shake_strength, 0.0f, 1.0f);

    motion->speed_widening = aero_camera_damp(motion->speed_widening,
                                              aero_camera_speed_widening(drive->speed) * widening, speed_rate);
    motion->boost_widening = aero_camera_damp(motion->boost_widening,
                                              drive->boosting ? AERO_CAMERA_BOOST_WIDENING * widening : 0.0f,
                                              drive->boosting ? punch_rate : release_rate);

    const float impact = isfinite(drive->impact) ? clamp(drive->impact, 0.0f, 1.0f) * shake : 0.0f;
    const float fading = motion->impact_shake * impact_decay;
    motion->impact_shake = shake == 0.0f ? 0.0f : impact > fading ? impact : fading < silent ? 0.0f : fading;
    motion->boost_shake = shake == 0.0f ? 0.0f
        : aero_camera_damp(motion->boost_shake, drive->boosting ? turbo_shake * shake : 0.0f, release_rate);
    motion->roll = aero_camera_damp(motion->roll, isfinite(drive->roll) ? drive->roll : 0.0f, roll_rate);
}

float aero_camera_field_of_view(float base, float widening) {
    if (!isfinite(base)) base = AERO_CAMERA_RETAIL_FOV;
    if (!isfinite(widening) || widening < 0.0f) widening = 0.0f;
    return clamp(base + widening, AERO_CAMERA_LOWEST_FOV, AERO_CAMERA_HIGHEST_FOV);
}

float aero_camera_base_field_of_view(float retail, float chosen) {
    if (!isfinite(chosen) || chosen == AERO_CAMERA_RETAIL_FOV) return retail;
    return retail == AERO_CAMERA_RETAIL_FOV ? chosen : retail * chosen / AERO_CAMERA_RETAIL_FOV;
}

static float half_tangent(float field_of_view) { return tanf(field_of_view * 0.5f / DEGREES_PER_RADIAN); }

float aero_camera_wide_field_of_view(float field_of_view, float aspect) {
    if (!isfinite(aspect) || aspect <= WIDESCREEN_ASPECT) return field_of_view;
    const float trim = sqrtf(WIDESCREEN_ASPECT / aspect);
    return 2.0f * atanf(half_tangent(field_of_view) * trim) * DEGREES_PER_RADIAN;
}

float aero_camera_horizontal_field_of_view(float field_of_view, float aspect) {
    return 2.0f * atanf(half_tangent(field_of_view) * aspect) * DEGREES_PER_RADIAN;
}

float aero_camera_cull_cosine_for(float field_of_view, float aspect) {
    const float retail = 0.5f, margin = 1.15f;
    const float vertical = half_tangent(field_of_view) * margin;
    const float horizontal = vertical * (aspect > ORIGINAL_ASPECT ? aspect : ORIGINAL_ASPECT);
    const float corner = 1.0f / sqrtf(1.0f + vertical * vertical + horizontal * horizontal);
    return corner < retail ? corner : retail;
}

AeroCameraPoint aero_camera_shake_offset(const AeroCameraMotion* motion, unsigned frame) {
    const float reach = 0.16f;
    const float amount = motion->impact_shake + motion->boost_shake * 0.35f;
    if (amount == 0.0f) return (AeroCameraPoint){0.0f, 0.0f, 0.0f};
    const float time = (float)(frame % 3600u);
    return (AeroCameraPoint){
        reach * amount * (0.6f * sinf(time * 2.3f) + 0.4f * sinf(time * 4.1f + 1.7f)),
        reach * amount * (0.6f * sinf(time * 2.9f + 0.9f) + 0.4f * sinf(time * 5.3f)),
        0.0f,
    };
}

float aero_camera_followed_roll(AeroCameraPoint forward, AeroCameraPoint up, AeroCameraPoint car_up, float strength) {
    const float steepest = 1.0471976f, upside_down = 1.5707964f;
    if (!normalize(&forward)) return 0.0f;
    const float along = dot(cross(up, car_up), forward);
    const float level = dot(up, car_up) - dot(up, forward) * dot(car_up, forward);
    const float angle = atan2f(along, level);
    if (!isfinite(angle)) return 0.0f;
    const float size = fabsf(angle);
    const float kept = size <= upside_down ? 1.0f : 2.0f - size / upside_down;
    return clamp(angle, -steepest, steepest) * kept * clamp(strength, 0.0f, 1.0f);
}

AeroCameraPoint aero_camera_roll_up(AeroCameraPoint forward, AeroCameraPoint up, float roll) {
    if (roll == 0.0f || !normalize(&forward)) return up;
    const AeroCameraPoint side = cross(forward, up);
    const float cosine = cosf(roll), sine = sinf(roll);
    const float along = dot(forward, up) * (1.0f - cosine);
    return (AeroCameraPoint){
        up.x * cosine + side.x * sine + forward.x * along,
        up.y * cosine + side.y * sine + forward.y * along,
        up.z * cosine + side.z * sine + forward.z * along,
    };
}

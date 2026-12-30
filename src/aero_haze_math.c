#include "aero_haze_math.h"

#include <math.h>

#include "aero_settings.h"

#define NEAR_PLANE      5.0f
#define RETAIL_FAR      500.0f
#define OPAQUE_FAR      2000.0f
#define DEPTH_PER_MILLE 500.0f
#define FARTHEST_DEPTH  1000.0f

enum { NARROWEST_RANGE = 4, WIDEST_RANGE = 128 };

typedef struct {
    float start;
    float opacity;
} HazeStyle;

typedef struct {
    float base;
    float slope;
} DepthCurve;

static const uint8_t horizon_colors[AERO_HAZE_COURSES][3] = {
    {140, 130, 148}, {150, 172, 205}, {34, 12, 62}, {165, 166, 196}, {34, 12, 62}, {165, 166, 196},
};

static DepthCurve depth_curve(float far_scale) {
    const float far = far_scale > 1.0f ? RETAIL_FAR * far_scale : RETAIL_FAR;
    if (far_scale == 0.0f) return (DepthCurve){1.0f, 2.0f * NEAR_PLANE};
    return (DepthCurve){(far + NEAR_PLANE) / (far - NEAR_PLANE), 2.0f * far * NEAR_PLANE / (far - NEAR_PLANE)};
}

static float haze_depth(float distance, float far_scale) {
    const DepthCurve curve = depth_curve(far_scale);
    return DEPTH_PER_MILLE * (1.0f + curve.base - curve.slope / distance);
}

static int reaches_far_plane(float far_scale) {
    return far_scale != 0.0f && RETAIL_FAR * far_scale <= OPAQUE_FAR;
}

static int32_t divisible_range(float range) {
    int32_t chosen = NARROWEST_RANGE;
    while (chosen < WIDEST_RANGE && (float)(chosen * 2) <= range) chosen *= 2;
    if (chosen < WIDEST_RANGE && range / (float)chosen > sqrtf(2.0f)) chosen *= 2;
    return chosen;
}

AeroHaze aero_haze_for_course(int style, int32_t course, AeroHaze retail, float far_scale) {
    static const HazeStyle subtle = {280.0f, 0.5f};
    static const HazeStyle cinematic = {160.0f, 0.8f};
    if (style == HAZE_OFF) {
        retail.near = AERO_HAZE_CLEAR_NEAR;
        retail.far = AERO_HAZE_CLEAR_NEAR + NARROWEST_RANGE;
        return retail;
    }
    if ((style != HAZE_SUBTLE && style != HAZE_CINEMATIC) || course < 0 || course >= AERO_HAZE_COURSES) return retail;
    const HazeStyle look = style == HAZE_SUBTLE ? subtle : cinematic;
    const float opacity = reaches_far_plane(far_scale) ? 1.0f : look.opacity;
    AeroHaze haze = {{0, 0, 0, 255}, 0, 0};
    for (int i = 0; i < 3; ++i) haze.color[i] = horizon_colors[course][i];
    const int32_t range = divisible_range((FARTHEST_DEPTH - haze_depth(look.start, far_scale)) / opacity);
    haze.near = (int32_t)lroundf(FARTHEST_DEPTH - opacity * (float)range);
    haze.far = haze.near + range;
    return haze;
}

float aero_haze_opacity(AeroHaze haze, float distance, float far_scale) {
    const float opacity = (haze_depth(distance, far_scale) - (float)haze.near) / (float)(haze.far - haze.near);
    return opacity < 0.0f ? 0.0f : opacity > 1.0f ? 1.0f : opacity;
}

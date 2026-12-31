#ifndef AERO_HAZE_MATH_H
#define AERO_HAZE_MATH_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { AERO_HAZE_COURSES = 6, AERO_HAZE_CLEAR_NEAR = 1000 };

typedef struct {
    uint8_t color[4];
    int32_t near;
    int32_t far;
} AeroHaze;

AeroHaze aero_haze_for_course(int style, int32_t course, AeroHaze retail, float far_scale);
float aero_haze_opacity(AeroHaze haze, float distance, float far_scale);

#ifdef __cplusplus
}
#endif

#endif

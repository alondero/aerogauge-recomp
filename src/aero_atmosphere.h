#ifndef AERO_ATMOSPHERE_H
#define AERO_ATMOSPHERE_H

#include "aero_haze_math.h"
#include "recomp.h"

#ifdef __cplusplus
extern "C" {
#endif

void aero_haze_set_draw_distance(float scale);
AeroHaze aero_haze_course_fog(uint8_t* rdram, gpr record);
void aero_haze_tick(uint8_t* rdram);

#ifdef __cplusplus
}
#endif

#endif

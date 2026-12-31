#ifndef AERO_POST_PROCESS_H
#define AERO_POST_PROCESS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    float speed;
    float boost;
    int race_active;
    int split_screen;
} AeroPostProcessTelemetry;

typedef struct {
    float bloom;
    float speed_blur;
    float vignette;
    float grade;
} AeroPostProcess;

float aero_post_process_speed(float car_speed);
float aero_post_process_boost(float previous, int boosting);
AeroPostProcess aero_post_process_for(AeroPostProcessTelemetry telemetry);
int aero_post_process_is_off(AeroPostProcess effects);
uint32_t aero_post_process_pack(AeroPostProcess effects);

#ifdef __cplusplus
}
#endif

#endif

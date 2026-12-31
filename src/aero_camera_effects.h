#ifndef AERO_CAMERA_EFFECTS_H
#define AERO_CAMERA_EFFECTS_H

#include "aero_guest_math.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int changed;
    float field_of_view;
    AeroVector up;
} AeroRetailView;

void aero_camera_set_output_aspect(float aspect);
void aero_camera_set_look_behind(int player, int held);

int aero_camera_is_race_view(uint8_t* rdram);
float aero_camera_chase_scale(uint8_t* rdram);
float aero_camera_chase_rise(uint8_t* rdram);
AeroRetailView aero_camera_begin_view(uint8_t* rdram, gpr camera);
void aero_camera_end_view(uint8_t* rdram, gpr camera, AeroRetailView retail);
float aero_camera_cull_cosine(void);

#ifdef __cplusplus
}
#endif

#endif

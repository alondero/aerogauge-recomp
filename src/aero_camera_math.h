#ifndef AERO_CAMERA_MATH_H
#define AERO_CAMERA_MATH_H

#ifdef __cplusplus
extern "C" {
#endif

#define AERO_CAMERA_RETAIL_FOV        80.0f
#define AERO_CAMERA_LOWEST_FOV        50.0f
#define AERO_CAMERA_HIGHEST_FOV       125.0f
#define AERO_CAMERA_SPEED_WIDENING    15.0f
#define AERO_CAMERA_BOOST_WIDENING    8.0f
#define AERO_CAMERA_FULL_SPEED        250.0f
#define AERO_CAMERA_FRAMES_PER_SECOND 30.0f

typedef struct { float x, y, z; } AeroCameraPoint;

typedef struct {
    float speed_widening;
    float boost_widening;
    float impact_shake;
    float boost_shake;
    float roll;
} AeroCameraMotion;

typedef struct {
    float speed;
    int boosting;
    float impact;
    float roll;
    float widening_strength;
    float shake_strength;
} AeroCameraDrive;

float aero_camera_damp(float value, float target, float rate);
float aero_camera_speed_widening(float speed);
void aero_camera_advance(AeroCameraMotion* motion, const AeroCameraDrive* drive);
float aero_camera_field_of_view(float base, float widening);
float aero_camera_base_field_of_view(float retail, float chosen);
float aero_camera_wide_field_of_view(float field_of_view, float aspect);
float aero_camera_horizontal_field_of_view(float field_of_view, float aspect);
float aero_camera_cull_cosine_for(float field_of_view, float aspect);
AeroCameraPoint aero_camera_shake_offset(const AeroCameraMotion* motion, unsigned frame);
float aero_camera_followed_roll(AeroCameraPoint forward, AeroCameraPoint up, AeroCameraPoint car_up, float strength);
AeroCameraPoint aero_camera_roll_up(AeroCameraPoint forward, AeroCameraPoint up, float roll);

#ifdef __cplusplus
}
#endif

#endif

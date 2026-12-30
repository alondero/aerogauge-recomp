#ifndef AERO_CAR_STATE_H
#define AERO_CAR_STATE_H

#include "aero_car_layout.h"
#include "aero_guest_math.h"
#include "aero_sim_rate.h"

typedef struct { AeroVector side, up, forward; } AeroCarAxes;

static inline float aero_dot(AeroVector first, AeroVector second) {
    return first.x * second.x + first.y * second.y + first.z * second.z;
}

static inline AeroVector aero_scale_vector(AeroVector value, float scale) {
    return (AeroVector){value.x * scale, value.y * scale, value.z * scale};
}

static inline AeroVector aero_cross(AeroVector first, AeroVector second) {
    return (AeroVector){first.y * second.z - first.z * second.y, first.z * second.x - first.x * second.z,
                        first.x * second.y - first.y * second.x};
}

typedef struct {
    AeroVector normal;
    float distance;
} AeroPlane;

static inline float aero_vector_length(AeroVector value) {
    return sqrtf(aero_dot(value, value));
}

static inline AeroVector aero_add_vectors(AeroVector a, AeroVector b) {
    return (AeroVector){a.x + b.x, a.y + b.y, a.z + b.z};
}

static inline AeroVector aero_subtract_vectors(AeroVector a, AeroVector b) {
    return (AeroVector){a.x - b.x, a.y - b.y, a.z - b.z};
}

static inline AeroPlane aero_load_plane(uint8_t* rdram, gpr address) {
    return (AeroPlane){aero_load_vector(rdram, address),
                       aero_guest_load_f32(rdram, address, PLANE_DISTANCE)};
}

static inline void aero_store_plane(uint8_t* rdram, gpr address, AeroPlane plane) {
    aero_store_vector(rdram, address, plane.normal);
    aero_guest_store_f32(rdram, address, PLANE_DISTANCE, plane.distance);
}

static inline void aero_add_to_field(uint8_t* rdram, gpr base, int32_t offset, float amount) {
    aero_guest_store_f32(rdram, base, offset, aero_guest_load_f32(rdram, base, offset) + amount);
}

static inline float aero_clamp_unit(float value) {
    if (1.0f < value) value = 1.0f;
    return value < -1.0f ? -1.0f : value;
}

static inline float aero_car_f32(uint8_t* rdram, gpr car, int32_t offset) {
    return aero_guest_load_f32(rdram, car, offset);
}

static inline int aero_is_car_in_tube(uint8_t* rdram, gpr car) {
    return MEM_H(CAR_FLAGS_2, car) < 0;
}

static inline int16_t aero_route_coordinate(uint8_t* rdram, gpr point, int32_t axis) {
    return ELEMENT_H(point, ROUTE_POINT_AXES + axis);
}

static inline void aero_car_call(uint8_t* rdram, recomp_context* ctx, uint32_t function, gpr argument) {
    aero_guest_call(rdram, ctx, function, argument, ctx->r5, ctx->r6, ctx->r7);
}

static inline void aero_sim_approach(uint8_t* rdram, recomp_context* ctx, gpr value, float target,
                                     int32_t retail_steps) {
    const gpr goal = aero_float_to_word(target);
    if (aero_sim_step.count == 1) {
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_approach_in_steps), value, goal, retail_steps, ctx->r7);
    } else {
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_approach_by_ratio), value, goal,
                        aero_float_to_word(aero_sim_approach_ratio(retail_steps)), ctx->r7);
    }
}

recomp_func_t aero_find_ground_below;
recomp_func_t aero_rotate_car;

#endif

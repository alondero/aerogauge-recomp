#ifndef AERO_CAR_STATE_H
#define AERO_CAR_STATE_H

#include "aero_guest_math.h"
#include "aero_sim_rate.h"

#define NORMALIZE_VECTOR   AERO_ADDR(0x80024240u, 0x80024DE0u)
#define APPROACH_IN_STEPS  AERO_ADDR(0x800254F0u, 0x80026130u)
#define APPROACH_BY_RATIO  AERO_ADDR(0x80025578u, 0x800261B8u)
#define RACE_CLOCK_WORD  AERO_GUEST(0x8013FC88u, 0x8013CD08u)
#define COURSE_PATH AERO_GUEST(0x8013FF68u, 0x8013CFE8u)
#define RACE_TRACK_BYTE  AERO_GUEST(0x8013FF9Bu, 0x8013D01Bu)

enum {
    CAR_STATUS = 0x00,
    CAR_ZONE_FLAGS = 0x01,
    CAR_CONTROL_MODE = 0x02,
    CAR_INPUT_CALLBACK = 0x04,
    CAR_RANK = 0x08,
    CAR_CRAFT = 0x09,
    CAR_FIELD_0A = 0x0A,
    CAR_FIELD_0B = 0x0B,
    CAR_SLOT = 0x0C,
    CAR_LIGHTS = 0x10,
    CAR_SETTINGS = 0x20,
    CAR_COLLISION_DAMAGE = 0x24,
    CAR_DAMAGE = 0x28,
    CAR_DAMAGE_PERCENT = 0x2C,
    CAR_IMPACT_SPEED = 0x30,
    CAR_FLAGS = 0x34,
    CAR_FLAGS_1 = 0x35,
    CAR_FLAGS_2 = 0x36,
    CAR_BRAKE_DRAG_LIMIT = 0x38,
    CAR_CONTROLS = 0x40,
    CAR_WAYPOINT_INDEX = 0x42,
    CAR_WAYPOINTS = 0x44,
    CAR_SECTION = 0x48,
    CAR_LINE_TARGET = 0x4C,
    CAR_TIMER = 0x50,
    CAR_FIELD_54 = 0x54,
    CAR_BOOST_TIMER = 0x55,
    CAR_EFFECT_TIMER = 0x56,
    CAR_ACCELERATING = 0x57,
    CAR_BRAKE_FRAMES = 0x58,
    CAR_DRIFT_FRAMES = 0x59,
    CAR_AIR_BRAKE = 0x5A,
    CAR_STEER = 0x5C,
    CAR_PITCH = 0x60,
    CAR_FIELD_64 = 0x64,
    CAR_TURN_RATE = 0x68,
    CAR_FIELD_6C = 0x6C,
    CAR_SIDE_SPEED = 0x70,
    CAR_RISE_SPEED = 0x74,
    CAR_FORWARD_SPEED = 0x78,
    CAR_SPEED = 0x7C,
    CAR_LEAN = 0x80,
    CAR_NOSE = 0x84,
    CAR_SHAKE = 0x88,
    CAR_LEAN_RATE = 0x8C,
    CAR_NOSE_RATE = 0x90,
    CAR_FIELDS_80 = 0x80,
    CAR_FIELDS_80_COUNT = 6,
    CAR_POSITION = 0x98,
    CAR_VELOCITY = 0xA4,
    CAR_SPIN = 0xB0,
    CAR_SPIN_STEP = 0xBC,
    CAR_THRUST = 0xC8,
    CAR_SIDE_DRAG = 0xD0,
    CAR_LIFT_DRAG = 0xD4,
    CAR_FORWARD_DRAG = 0xD8,
    CAR_HOVER_HEIGHT = 0xDC,
    CAR_HOVER_DAMPING = 0xE0,
    CAR_SURFACE_SIDE = 0xE8,
    CAR_SURFACE_FORWARD = 0xF4,
    CAR_ORIENTATION = 0x100,
    CAR_SIDE_AXIS = 0x140,
    CAR_UP_AXIS = 0x14C,
    CAR_FORWARD_AXIS = 0x158,
    CAR_BODY_ORIENTATION = 0x164,
    CAR_BODY_AXES = 0x1A4,
    CAR_BODY_UP_AXIS = 0x1B0,
    CAR_SUPPORT_PLANE = 0x1C8,
    CAR_SUPPORT_NORMAL_Y = 0x1CC,
    CAR_PITCH_ANGLE = 0x1D8,
    CAR_YAW_ANGLE = 0x1DC,
    CAR_ROLL_ANGLE = 0x1E0,
    CAR_SURFACE_NORMAL = 0x1E4,
    CAR_CLEARANCE = 0x1FC,
    CAR_GROUND_POINT = 0x200,
    CAR_GROUND_PLANE = 0x20C,
    CAR_GROUND_NORMAL = 0x21C,
    CAR_GROUND_HEIGHT = 0x228,
    CAR_HEAT = 0x22C,
    CAR_WATER_HEIGHT = 0x230,
    CAR_ROUTE_DIRECTION = 0x234,
    CAR_ROUTE_SIDE_PLANE = 0x240,
    CAR_ROUTE_RISE_PLANE = 0x250,
    CAR_BOUNDING_SPHERE = 0x268,
    CAR_BOUNDS_RADIUS = 0x274,
    CAR_WALL_NORMAL = 0x278,
    CAR_OTHER_CAR_NORMAL = 0x284,
    CAR_SECTION_NORMAL = 0x290,
    CAR_CONTACT_NORMAL = 0x29C,

    CAR_NODE_SIZE = 0xB8,

    SETTINGS_FORWARD_DRAG = 0x04,
    SETTINGS_THRUST = 0x08,
    SETTINGS_STEER_LIMIT = 0x14,
    SETTINGS_DRIFT_STEER = 0x18,
    SETTINGS_SIDE_DRAG = 0x1C,
    SETTINGS_HEAT_RATE = 0x20,
    SETTINGS_COOLING = 0x24,

    PLANE_SIZE = 0x10,
    PLANE_DISTANCE = 0x0C,
};

#define CAR_NODES   AERO_BRANCH(0x498, 0x48C)
#define CAR_SHADOW  AERO_BRANCH(0x830, 0x824)

#define CAR_FLAG_GROUNDED    0x80000000u
#define CAR_FLAG_AT_SPEED    0x20000000u
#define CAR_FLAG_WRECKED     0x00020000u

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
    return (AeroPlane){aero_guest_load_vector(rdram, address, 0),
                       aero_guest_load_f32(rdram, address, PLANE_DISTANCE)};
}

static inline void aero_store_plane(uint8_t* rdram, gpr address, AeroPlane plane) {
    aero_guest_store_vector(rdram, address, 0, plane.normal);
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

static inline void aero_car_call(uint8_t* rdram, recomp_context* ctx, uint32_t function, gpr argument) {
    aero_guest_call(rdram, ctx, function, argument, ctx->r5, ctx->r6, ctx->r7);
}

static inline void aero_sim_approach(uint8_t* rdram, recomp_context* ctx, gpr value, float target,
                                     int32_t retail_steps) {
    const gpr goal = aero_float_to_word(target);
    if (aero_sim_step.count == 1) {
        aero_guest_call(rdram, ctx, APPROACH_IN_STEPS, value, goal, retail_steps, ctx->r7);
    } else {
        aero_guest_call(rdram, ctx, APPROACH_BY_RATIO, value, goal,
                        aero_float_to_word(aero_sim_approach_ratio(retail_steps)), ctx->r7);
    }
}

recomp_func_t aero_find_ground_below;
recomp_func_t aero_rotate_car;

#endif

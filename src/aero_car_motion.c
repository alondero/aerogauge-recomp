#include "aero_car_state.h"
#include "aero_control_tape.h"
#include "aero_port_seams.h"

#define START_GRIDS       AERO_GUEST(0x8008F6C0u, 0x8008D620u)
#define PLAYBACK_CONTROLS AERO_GUEST(0x8008FA00u, 0x8008D960u)
#define COURSE_ROUTES     AERO_GUEST(0x8008FA08u, 0x8008D968u)
#define WORLD_UP          AERO_GUEST(0x8008FA70u, 0x8008D9D0u)

#define CONTROL_COUNTDOWN AERO_ADDR(0x8005CD40u, 0x8005D36Cu)
#define CONTROL_RACE      AERO_ADDR(0x8005CED4u, 0x8005D520u)
#define CONTROL_RESPAWN   AERO_ADDR(0x8005D04Cu, 0x8005D6A8u)

enum {
    FLAG_NEAR_GROUND = INT32_MIN,
    FLAG_FAST = 0x20000000,
    WALL_CONTACT_SHIFT = 26,
    CAR_CONTACT_SHIFT = 23,
    CONTACT_MASK = 7,
    CONTACT_FROM_ABOVE = 5,

    SETTING_TOP_SPEED = 0x00,
    SETTING_WALL_FRICTION = 0x2C,

    CONTROLS_BUTTONS = 0x00,
    CONTROLS_PITCH = 0x01,
    CONTROLS_BUTTON_MASK = 0xF0,
    CONTROLS_STEERING_MASK = 0x0FC0,
    CONTROLS_PITCH_MASK = 0x3F,

    GRID_PLACE_SIZE = 6,

    ROUTE_POINT_SIZE = 8,
    ROUTE_NEXT = 0,
    ROUTE_POSITION = 2,
};

static float load(uint8_t* rdram, gpr base, int32_t offset) {
    return aero_guest_load_f32(rdram, base, offset);
}

static void store(uint8_t* rdram, gpr base, int32_t offset, float value) {
    aero_guest_store_f32(rdram, base, offset, value);
}

static int has_wall_contact(uint8_t* rdram, gpr car) {
    const uint32_t contact = (uint32_t)MEM_W(CAR_FLAGS, car) >> WALL_CONTACT_SHIFT & CONTACT_MASK;
    return contact != 0 && contact != CONTACT_FROM_ABOVE;
}

static int has_car_contact(uint8_t* rdram, gpr car) {
    return ((uint32_t)MEM_W(CAR_FLAGS, car) >> CAR_CONTACT_SHIFT & CONTACT_MASK) != 0;
}

static float contact_push(uint8_t* rdram, gpr car, int32_t axis) {
    const float strength = 9000.0f;
    if (!aero_sim_is_first_step()) return 0.0f;
    if (!has_wall_contact(rdram, car) && !has_car_contact(rdram, car)) return 0.0f;
    const int32_t normal = has_wall_contact(rdram, car) ? CAR_WALL_NORMAL : CAR_OTHER_CAR_NORMAL;
    return aero_sim_impulse(strength * aero_dot(aero_guest_load_vector(rdram, car, axis),
                                                aero_guest_load_vector(rdram, car, normal)));
}

static float lean_strength(uint8_t* rdram, gpr car) {
    const int32_t flags = MEM_W(CAR_FLAGS, car);
    const int is_drifting = MEM_BU(CAR_DRIFT_FRAMES, car) != 0;
    if ((flags & FLAG_NEAR_GROUND) == 0 && (flags & FLAG_FAST) != 0) return is_drifting ? 90.0f : 50.0f;
    return is_drifting ? 30.0f : 20.0f;
}

static float nose_strength(uint8_t* rdram, gpr car) {
    const int is_drifting = MEM_BU(CAR_DRIFT_FRAMES, car) != 0;
    const int is_near_ground = (MEM_W(CAR_FLAGS, car) & FLAG_NEAR_GROUND) != 0;
    if (is_near_ground || load(rdram, car, CAR_FORWARD_SPEED) < 30.0f) return is_drifting ? 15.0f : 10.0f;
    return is_drifting ? 40.0f : 25.0f;
}

static float step_sprung_angle(uint8_t* rdram, gpr car, int32_t angle, int32_t rate, float push) {
    const float stiffness = -30.0f;
    const float damping = -7.0f;
    const double step_rate = aero_sim_rate();
    float torque = 0.0f;
    torque += push;
    torque += stiffness * load(rdram, car, angle);
    torque += damping * load(rdram, car, rate);
    store(rdram, car, rate, (float)((double)load(rdram, car, rate) + (double)torque / step_rate));
    store(rdram, car, angle, (float)((double)load(rdram, car, angle) + (double)load(rdram, car, rate) / step_rate));
    return load(rdram, car, angle);
}

static void step_lean(uint8_t* rdram, gpr car) {
    float push = (float)((double)load(rdram, car, CAR_STEER) * 30.0 / 20.0) * lean_strength(rdram, car);
    push -= contact_push(rdram, car, CAR_SIDE_AXIS);
    float lean = step_sprung_angle(rdram, car, CAR_LEAN, CAR_LEAN_RATE, push);
    if (180.0f <= lean) lean -= 360.0f;
    if (lean < -180.0f) lean += 360.0f;
    store(rdram, car, CAR_LEAN, lean);
}

static void step_nose(uint8_t* rdram, gpr car) {
    float push = (float)((double)load(rdram, car, CAR_PITCH) * 1.5) * nose_strength(rdram, car);
    push += contact_push(rdram, car, CAR_FORWARD_AXIS);
    step_sprung_angle(rdram, car, CAR_NOSE, CAR_NOSE_RATE, push);
}

static void step_shake(uint8_t* rdram, gpr car) {
    const float reach = 0.5f;
    if (!aero_sim_is_first_step()) return;
    const float shake = load(rdram, car, CAR_SHAKE);
    if (MEM_BU(CAR_AIR_BRAKE, car) == 0) store(rdram, car, CAR_SHAKE, 0.0f);
    else if (shake == reach || shake == 0.0f) store(rdram, car, CAR_SHAKE, -reach);
    else if (shake == -reach) store(rdram, car, CAR_SHAKE, reach);
}

void aero_step_car_attitude(uint8_t* rdram, recomp_context* ctx) {
    step_lean(rdram, ctx->r4);
    step_nose(rdram, ctx->r4);
    step_shake(rdram, ctx->r4);
}

static void limit_speed(uint8_t* rdram, gpr car) {
    const gpr settings = MEM_W(CAR_SETTINGS, car);
    const float speed = aero_vector_length(aero_guest_load_vector(rdram, car, CAR_VELOCITY));
    if (!(load(rdram, settings, SETTING_TOP_SPEED) < speed)) return;
    for (int32_t axis = 0; axis < 12; axis += 4) {
        const float scale = load(rdram, settings, SETTING_TOP_SPEED) / speed;
        store(rdram, car, CAR_VELOCITY + axis, load(rdram, car, CAR_VELOCITY + axis) * scale);
    }
}

static void rub_against_wall(uint8_t* rdram, gpr car) {
    const gpr settings = MEM_W(CAR_SETTINGS, car);
    if (!has_wall_contact(rdram, car) || !aero_sim_is_first_step()) return;
    for (int32_t axis = 0; axis < 12; axis += 4) {
        const float friction = load(rdram, settings, SETTING_WALL_FRICTION);
        store(rdram, car, CAR_VELOCITY + axis, load(rdram, car, CAR_VELOCITY + axis) * friction);
    }
}

void aero_integrate_car_motion(uint8_t* rdram, recomp_context* ctx) {
    const float step_rate = aero_sim_rate();
    const float step_seconds = 1.0f / step_rate;
    const gpr car = ctx->r4;
    const gpr torque = ctx->r6;
    const AeroVector force = aero_guest_load_vector(rdram, ctx->r5, 0);
    const AeroVector velocity = aero_guest_load_vector(rdram, car, CAR_VELOCITY);
    aero_guest_store_vector(rdram, car, CAR_VELOCITY,
                            aero_add_vectors(velocity, aero_scale_vector(force, step_seconds)));
    limit_speed(rdram, car);
    rub_against_wall(rdram, car);
    for (int32_t axis = 0; axis < 12; axis += 4) {
        aero_add_to_field(rdram, car, CAR_SPIN + axis, load(rdram, torque, axis) / step_rate);
    }
    for (int32_t axis = 0; axis < 12; axis += 4) {
        store(rdram, car, CAR_SPIN_STEP + axis, load(rdram, car, CAR_SPIN + axis) / step_rate);
    }
}

void aero_place_car_on_grid(uint8_t* rdram, recomp_context* ctx) {
    const gpr car = ctx->r4;
    const int32_t place = MEM_BU(CAR_RANK, car) * GRID_PLACE_SIZE;
    for (int32_t axis = 0; axis < 3; ++axis) {
        const gpr grid = MEM_W(MEM_B(0, RACE_TRACK_BYTE) * 4, START_GRIDS);
        store(rdram, car, CAR_POSITION + axis * 4, (float)((double)MEM_H(axis * 2, ADD32(grid, place)) * 0.1));
    }
}

void aero_extract_axes(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x20, AXES = 3, AXIS_SIZE = 0x0C, MATRIX_ROW_SIZE = 0x10 };
    const gpr axes = ctx->r4;
    const gpr matrix = ctx->r5;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    for (int32_t i = 0; i < AXES; ++i) {
        const gpr axis = ADD32(axes, i * AXIS_SIZE);
        const gpr row = ADD32(matrix, i * MATRIX_ROW_SIZE);
        for (int32_t offset = 0; offset < AXIS_SIZE; offset += 4) store(rdram, axis, offset, load(rdram, row, offset));
        aero_guest_call(rdram, ctx, AERO_NORMALIZE, axis, ADD32(axis, 4), ADD32(axis, 8), ctx->r7);
    }
    ctx->r29 = caller_stack;
}

typedef struct { float polar, heading, distance; } Bearing;

static AeroVector offset_from_car(uint8_t* rdram, gpr car, gpr point) {
    const double units = 10.0;
    const AeroVector target = aero_guest_load_vector(rdram, point, 0);
    const AeroVector position = aero_guest_load_vector(rdram, car, CAR_POSITION);
    return (AeroVector){(float)((double)target.x - units * (double)position.x),
                        (float)((double)target.y - units * (double)position.y),
                        (float)((double)target.z - units * (double)position.z)};
}

static Bearing bearing_from_car(uint8_t* rdram, gpr car, gpr point) {
    const double degrees_per_radian = 57.29577951308232;
    const AeroVector offset = offset_from_car(rdram, car, point);
    const float distance = aero_vector_length(offset);
    if (distance == 0.0f) return (Bearing){0.0f, 0.0f, 0.0f};

    const float across = aero_dot(aero_guest_load_vector(rdram, car, CAR_SIDE_AXIS), offset);
    const float above = aero_dot(aero_guest_load_vector(rdram, car, CAR_UP_AXIS), offset);
    const float ahead = aero_dot(aero_guest_load_vector(rdram, car, CAR_FORWARD_AXIS), offset);
    float cosine = above / distance;
    if (1.0f < cosine) cosine = 1.0f;
    if (cosine < -1.0f) cosine = -1.0f;
    const float elevation = aero_arctangent(cosine / sqrtf(1.0f - cosine * cosine));
    const float polar = (float)(AERO_PI / 2.0 - (double)elevation);
    float heading = (float)((double)aero_direction_angle(across, ahead) * degrees_per_radian);
    if (180.0f < heading) heading -= 360.0f;
    return (Bearing){(float)((double)polar * degrees_per_radian), heading, distance};
}

void aero_find_bearing(uint8_t* rdram, recomp_context* ctx) {
    enum { DISTANCE_ARGUMENT = 0x10 };
    const gpr polar = ctx->r6;
    const gpr heading = ctx->r7;
    const Bearing bearing = bearing_from_car(rdram, ctx->r4, ctx->r5);
    if (polar != 0) store(rdram, polar, 0, bearing.polar);
    if (heading != 0) store(rdram, heading, 0, bearing.heading);
    const gpr distance = MEM_W(DISTANCE_ARGUMENT, ctx->r29);
    if (distance != 0) store(rdram, distance, 0, bearing.distance);
}

void aero_play_back_controls(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x18 };
    const uint32_t modes[] = {CONTROL_COUNTDOWN, CONTROL_RACE, CONTROL_RESPAWN};
    const gpr car = ctx->r4;
    const gpr recording = MEM_W(0, PLAYBACK_CONTROLS);
    if (recording == 0) return;
    const uint8_t mode = MEM_BU(CAR_CONTROL_MODE, car);
    const uint16_t frame = MEM_HU(0, ADD32(recording, (uint32_t)MEM_W(0, RACE_CLOCK_WORD) * 2));
    MEM_H(CAR_CONTROLS, car) = (int16_t)(frame & ~AERO_TAPE_TURBO_START);
    if ((frame & AERO_TAPE_TURBO_START) != 0) aero_turbo_boost_start(rdram, car);
    if (mode >= sizeof(modes) / sizeof(modes[0])) return;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    aero_guest_call(rdram, ctx, modes[mode], car, ctx->r5, ctx->r6, ctx->r7);
    ctx->r29 = caller_stack;
}

void aero_clear_controls(uint8_t* rdram, recomp_context* ctx) {
    const gpr controls = ctx->r4;
    MEM_B(CONTROLS_BUTTONS, controls) = (int8_t)(MEM_BU(CONTROLS_BUTTONS, controls) & ~CONTROLS_BUTTON_MASK);
    MEM_H(CONTROLS_BUTTONS, controls) = (int16_t)(MEM_HU(CONTROLS_BUTTONS, controls) & ~CONTROLS_STEERING_MASK);
    MEM_B(CONTROLS_PITCH, controls) = (int8_t)(MEM_BU(CONTROLS_PITCH, controls) & ~CONTROLS_PITCH_MASK);
}

static AeroVector route_position(uint8_t* rdram, gpr point) {
    return (AeroVector){MEM_H(ROUTE_POSITION, point), MEM_H(ROUTE_POSITION + 2, point),
                        MEM_H(ROUTE_POSITION + 4, point)};
}

static AeroVector route_direction(uint8_t* rdram, gpr point, gpr next) {
    float steps[3];
    for (int32_t axis = 0; axis < 3; ++axis) {
        steps[axis] = (float)(MEM_H(ROUTE_POSITION + axis * 2, next) - MEM_H(ROUTE_POSITION + axis * 2, point));
    }
    const AeroVector direction = {steps[0], steps[1], steps[2]};
    const float length = aero_vector_length(direction);
    if (length == 0.0f) return direction;
    return (AeroVector){direction.x / length, direction.y / length, direction.z / length};
}

static AeroPlane plane_through(AeroVector normal, AeroVector position) {
    return (AeroPlane){normal, (float)((double)aero_dot(normal, position) * -0.1)};
}

void aero_follow_route_section(uint8_t* rdram, recomp_context* ctx) {
    const gpr car = ctx->r4;
    const gpr route = MEM_W(MEM_B(0, RACE_TRACK_BYTE) * 4, COURSE_ROUTES);
    const gpr point = ADD32(route, MEM_HU(CAR_WAYPOINT_INDEX, car) * ROUTE_POINT_SIZE);
    const gpr next = ADD32(route, MEM_HU(ROUTE_NEXT, point) * ROUTE_POINT_SIZE);
    const AeroVector direction = route_direction(rdram, point, next);
    aero_guest_store_vector(rdram, car, CAR_ROUTE_DIRECTION, direction);

    const AeroVector side = aero_cross(aero_guest_load_vector(rdram, WORLD_UP, 0), direction);
    aero_store_plane(rdram, ADD32(car, CAR_ROUTE_SIDE_PLANE), plane_through(side, route_position(rdram, point)));
    const AeroVector rise = aero_cross(direction, side);
    aero_store_plane(rdram, ADD32(car, CAR_ROUTE_RISE_PLANE), plane_through(rise, route_position(rdram, point)));
}

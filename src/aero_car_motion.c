#include "aero_car_state.h"
#include "aero_control_tape.h"
#include "aero_port_seams.h"

enum {
    GRID_PLACE_SIZE = 6,
};

static float load(uint8_t* rdram, gpr base, int32_t offset) {
    return aero_guest_load_f32(rdram, base, offset);
}

static void store(uint8_t* rdram, gpr base, int32_t offset, float value) {
    aero_guest_store_f32(rdram, base, offset, value);
}

static int has_wall_contact(uint8_t* rdram, gpr car) {
    const uint32_t contact = (uint32_t)MEM_W(CAR_FLAGS, car) >> CAR_WALL_CONTACT_SHIFT & CAR_CONTACT_MASK;
    return contact != CONTACT_NONE && contact != CONTACT_UNDERSIDE;
}

static int has_car_contact(uint8_t* rdram, gpr car) {
    return ((uint32_t)MEM_W(CAR_FLAGS, car) >> CAR_OTHER_CAR_CONTACT_SHIFT & CAR_CONTACT_MASK) != 0;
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
    const uint32_t flags = (uint32_t)MEM_W(CAR_FLAGS, car);
    const int is_drifting = MEM_BU(CAR_DRIFT_FRAMES, car) != 0;
    if ((flags & CAR_FLAG_GROUNDED) == 0 && (flags & CAR_FLAG_AT_SPEED) != 0) return is_drifting ? 90.0f : 50.0f;
    return is_drifting ? 30.0f : 20.0f;
}

static float nose_strength(uint8_t* rdram, gpr car) {
    const int is_drifting = MEM_BU(CAR_DRIFT_FRAMES, car) != 0;
    const int is_grounded = (MEM_W(CAR_FLAGS, car) & CAR_FLAG_GROUNDED) != 0;
    if (is_grounded || load(rdram, car, CAR_FORWARD_SPEED) < 30.0f) return is_drifting ? 15.0f : 10.0f;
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
    if (!(load(rdram, settings, SETTINGS_TOP_SPEED) < speed)) return;
    for (int32_t axis = 0; axis < VECTOR_SIZE; axis += 4) {
        const float scale = load(rdram, settings, SETTINGS_TOP_SPEED) / speed;
        store(rdram, car, CAR_VELOCITY + axis, load(rdram, car, CAR_VELOCITY + axis) * scale);
    }
}

static void rub_against_wall(uint8_t* rdram, gpr car) {
    const gpr settings = MEM_W(CAR_SETTINGS, car);
    if (!has_wall_contact(rdram, car) || !aero_sim_is_first_step()) return;
    for (int32_t axis = 0; axis < VECTOR_SIZE; axis += 4) {
        const float friction = load(rdram, settings, SETTINGS_WALL_FRICTION);
        store(rdram, car, CAR_VELOCITY + axis, load(rdram, car, CAR_VELOCITY + axis) * friction);
    }
}

void aero_integrate_car_motion(uint8_t* rdram, recomp_context* ctx) {
    const float step_rate = aero_sim_rate();
    const float step_seconds = 1.0f / step_rate;
    const gpr car = ctx->r4;
    const gpr torque = ctx->r6;
    const AeroVector force = aero_load_vector(rdram, ctx->r5);
    const AeroVector velocity = aero_guest_load_vector(rdram, car, CAR_VELOCITY);
    aero_guest_store_vector(rdram, car, CAR_VELOCITY,
                            aero_add_vectors(velocity, aero_scale_vector(force, step_seconds)));
    limit_speed(rdram, car);
    rub_against_wall(rdram, car);
    for (int32_t axis = 0; axis < VECTOR_SIZE; axis += 4) {
        aero_add_to_field(rdram, car, CAR_SPIN + axis, load(rdram, torque, axis) / step_rate);
    }
    for (int32_t axis = 0; axis < VECTOR_SIZE; axis += 4) {
        store(rdram, car, CAR_SPIN_STEP + axis, load(rdram, car, CAR_SPIN + axis) / step_rate);
    }
}

void aero_place_car_on_grid(uint8_t* rdram, recomp_context* ctx) {
    const gpr car = ctx->r4;
    const int32_t place = MEM_BU(CAR_RANK, car) * GRID_PLACE_SIZE;
    for (int32_t axis = 0; axis < 3; ++axis) {
        const gpr grid = ELEMENT_W(START_GRIDS, MEM_B(SETUP_COURSE, RACE_SETUP));
        store(rdram, car, CAR_POSITION + axis * 4, (float)((double)ELEMENT_H(ADD32(grid, place), axis) * 0.1));
    }
}

void aero_extract_axes(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x20, AXES = 3 };
    const gpr axes = ctx->r4;
    const gpr matrix = ctx->r5;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    for (int32_t i = 0; i < AXES; ++i) {
        const gpr axis = ADD32(axes, i * VECTOR_SIZE);
        const gpr row = ADD32(matrix, i * MATRIX_ROW_SIZE);
        for (int32_t offset = 0; offset < VECTOR_SIZE; offset += 4) {
            store(rdram, axis, offset, load(rdram, row, offset));
        }
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_normalize_components), axis, ADD32(axis, VECTOR_Y),
                        ADD32(axis, VECTOR_Z),
                        ctx->r7);
    }
    ctx->r29 = caller_stack;
}

typedef struct { float polar, heading, distance; } Bearing;

static AeroVector offset_from_car(uint8_t* rdram, gpr car, gpr point) {
    const double units = 10.0;
    const AeroVector target = aero_load_vector(rdram, point);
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
    const gpr polar = ctx->r6;
    const gpr heading = ctx->r7;
    const Bearing bearing = bearing_from_car(rdram, ctx->r4, ctx->r5);
    if (polar != 0) STORE_POINTEE_F32(polar, bearing.polar);
    if (heading != 0) STORE_POINTEE_F32(heading, bearing.heading);
    const gpr distance = MEM_W(STACK_ARGUMENT(4), ctx->r29);
    if (distance != 0) STORE_POINTEE_F32(distance, bearing.distance);
}

void aero_play_back_controls(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x18 };
    const uint32_t modes[] = {AERO_ENTRY(aero_control_countdown), AERO_ENTRY(aero_control_race),
                              AERO_ENTRY(aero_control_finished)};
    const gpr car = ctx->r4;
    const gpr recording = GLOBAL_W(PLAYBACK_GHOST);
    if (recording == 0) return;
    const uint8_t mode = MEM_BU(CAR_CONTROL_MODE, car);
    const uint16_t frame = POINTEE_HU(ELEMENT_ADDRESS_H(recording, (uint32_t)MEM_W(RACE_CLOCK, RACE_STATE)));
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
    MEM_H(CONTROLS_BUTTONS, controls) =
        (int16_t)(MEM_HU(CONTROLS_BUTTONS, controls) & ~(CONTROLS_STICK_MASK << CONTROLS_STEER_SHIFT));
    MEM_B(CONTROLS_PITCH, controls) = (int8_t)(MEM_BU(CONTROLS_PITCH, controls) & ~CONTROLS_STICK_MASK);
}

static AeroVector route_position(uint8_t* rdram, gpr point) {
    return (AeroVector){aero_route_coordinate(rdram, point, 0), aero_route_coordinate(rdram, point, 1),
                        aero_route_coordinate(rdram, point, 2)};
}

static AeroVector route_direction(uint8_t* rdram, gpr point, gpr next) {
    float steps[3];
    for (int32_t axis = 0; axis < 3; ++axis) {
        steps[axis] = (float)(aero_route_coordinate(rdram, next, axis) - aero_route_coordinate(rdram, point, axis));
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
    const gpr route = ELEMENT_W(COURSE_ROUTES, MEM_B(SETUP_COURSE, RACE_SETUP));
    const gpr point = ADD32(route, MEM_HU(CAR_WAYPOINT, car) * ROUTE_POINT_SIZE);
    const gpr next = ADD32(route, MEM_HU(ROUTE_POINT_NEXT, point) * ROUTE_POINT_SIZE);
    const AeroVector direction = route_direction(rdram, point, next);
    aero_guest_store_vector(rdram, car, CAR_ROUTE_DIRECTION, direction);

    const AeroVector side = aero_cross(aero_load_vector(rdram, WORLD_UP), direction);
    aero_store_plane(rdram, ADD32(car, CAR_ROUTE_SIDE_PLANE), plane_through(side, route_position(rdram, point)));
    const AeroVector rise = aero_cross(direction, side);
    aero_store_plane(rdram, ADD32(car, CAR_ROUTE_RISE_PLANE), plane_through(rise, route_position(rdram, point)));
}

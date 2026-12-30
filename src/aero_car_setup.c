#include "aero_car_state.h"
#include "aero_race.h"

enum {
    UPDATE_FLAGS_KEPT = 0x1F,
    FLAGS_1_KEPT = 0x20,
    FLAGS_2_KEPT = 0x0F,

    INITIALIZED_NODE_COUNT = 8,
    MATERIAL_SOLID_CAR = 0x1890,
    MATERIAL_GHOST_CAR = 0x1892,
    GHOST_ALPHA = 100,

    AXIS_COUNT = 3,

    CRAFT_RADIUS_SIZE = 0x10,
    CRAFT_RADIUS = 0x0C,

    PART_RANGE_SIZE = 2,
    PART_RANGE_COUNT = 1,
};

static void clear_floats(uint8_t* rdram, gpr car, int32_t offset, int count) {
    for (int i = 0; i < count; ++i) aero_guest_store_f32(rdram, car, FIELD_ELEMENT_W(offset, i), 0.0f);
}

static void reset_car_flags(uint8_t* rdram, gpr car) {
    MEM_B(CAR_FLAGS, car) = (int8_t)CAR_FLAGS_BYTE(CAR_FLAG_GROUNDED | CAR_FLAG_WAS_GROUNDED);
    MEM_B(CAR_FLAGS_1, car) = MEM_BU(CAR_FLAGS_1, car) & FLAGS_1_KEPT;
    MEM_B(CAR_FLAGS_2, car) = MEM_BU(CAR_FLAGS_2, car) & FLAGS_2_KEPT;
}

static void reset_car_state(uint8_t* rdram, gpr car) {
    reset_car_flags(rdram, car);
    MEM_W(CAR_TIMER, car) = 0;
    for (int offset = CAR_FIELD_54; offset <= CAR_AIR_BRAKE; ++offset) MEM_B(offset, car) = 0;
    clear_floats(rdram, car, CAR_LINE_ERROR, 1);
    clear_floats(rdram, car, CAR_STEER, (CAR_SPEED - CAR_STEER) / 4);
    clear_floats(rdram, car, CAR_LEAN, (CAR_POSITION - CAR_LEAN) / 4);
    clear_floats(rdram, car, CAR_THRUST, 1);
    aero_guest_store_f32(rdram, car, CAR_SIDE_DRAG, 0.408f);
    aero_guest_store_f32(rdram, car, CAR_LIFT_DRAG, 0.408f);
    MEM_W(CAR_FORWARD_DRAG, car) = MEM_W(SETTINGS_FORWARD_DRAG, MEM_W(CAR_SETTINGS, car));
    aero_guest_store_f32(rdram, car, CAR_HOVER_HEIGHT, 1.3f);
    aero_guest_store_f32(rdram, car, CAR_HOVER_DAMPING, 0.15f);
}

void aero_reset_car_state(uint8_t* rdram, recomp_context* ctx) {
    reset_car_state(rdram, ctx->r4);
}

static void set_brake_drag_limit(uint8_t* rdram, gpr car) {
    const float drag = aero_guest_load_f32(rdram, MEM_W(CAR_SETTINGS, car), SETTINGS_FORWARD_DRAG);
    aero_guest_store_f32(rdram, car, CAR_BRAKE_DRAG_LIMIT, drag * 5.0f);
}

void aero_set_brake_drag_limit(uint8_t* rdram, recomp_context* ctx) {
    set_brake_drag_limit(rdram, ctx->r4);
}

void aero_place_bounding_sphere(uint8_t* rdram, recomp_context* ctx) {
    const gpr car = ctx->r4;
    const gpr radius = ADD32(CRAFT_RADII, MEM_B(CAR_CRAFT, car) * CRAFT_RADIUS_SIZE);
    for (int axis = 0; axis < VECTOR_SIZE; axis += 4) {
        MEM_W(CAR_BOUNDING_SPHERE + axis, car) = MEM_W(CAR_POSITION + axis, car);
    }
    MEM_W(CAR_BOUNDS_RADIUS, car) = MEM_W(CRAFT_RADIUS, radius);
}

static void reset_orientation(uint8_t* rdram, recomp_context* ctx, gpr car, int32_t matrix, int32_t axes) {
    MEM_W(STACK_ARGUMENT(4), ctx->r29) = 0;
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_matrix_rotate), ADD32(car, matrix), aero_float_to_word(180.0f), 0,
                    aero_float_to_word(1.0f));
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_extract_axes), ADD32(car, axes), ADD32(car, matrix), ctx->r6, ctx->r7);
}

void aero_reset_car_orientation(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x28 };
    const gpr car = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    reset_orientation(rdram, ctx, car, CAR_ORIENTATION, CAR_SIDE_AXIS);
    reset_orientation(rdram, ctx, car, CAR_BODY_ORIENTATION, CAR_BODY_SIDE_AXIS);
    ctx->r29 = caller_stack;
}

static void point_surface_up(uint8_t* rdram, gpr car, int32_t offset) {
    aero_guest_store_vector(rdram, car, offset, (AeroVector){0.0f, 1.0f, 0.0f});
}

static void reset_surface(uint8_t* rdram, gpr car) {
    point_surface_up(rdram, car, CAR_SUPPORT_PLANE);
    clear_floats(rdram, car, CAR_SUPPORT_PLANE + PLANE_DISTANCE, 1);
    clear_floats(rdram, car, CAR_PITCH_ANGLE, 3);
    point_surface_up(rdram, car, CAR_SURFACE_NORMAL);
    clear_floats(rdram, car, CAR_SPEED, 1);
    clear_floats(rdram, car, CAR_COLLISION_DAMAGE, 4);
    aero_guest_store_f32(rdram, car, CAR_CLEARANCE, 1.0f);
}

static void settle_ground_normal(uint8_t* rdram, recomp_context* ctx, gpr car) {
    ctx->r4 = car;
    aero_find_ground_below(rdram, ctx);
    clear_floats(rdram, car, CAR_HEAT, 1);
    clear_floats(rdram, car, CAR_WATER_HEIGHT, 1);
    for (int axis = 0; axis < VECTOR_SIZE; axis += 4) {
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_approach_in_steps), ADD32(car, CAR_GROUND_NORMAL + axis),
                        MEM_W(CAR_GROUND_PLANE + axis, car), 1, ctx->r7);
    }
}

static void place_at_first_waypoint(uint8_t* rdram, recomp_context* ctx, gpr car) {
    MEM_H(CAR_WAYPOINT, car) = 0;
    const int32_t waypoints = MEM_W(COURSE_TABLE_WAYPOINTS, GLOBAL_W(COURSE_TABLES));
    MEM_W(CAR_WAYPOINT_RECORD, car) = waypoints;
    MEM_W(CAR_WAYPOINTS, car) = waypoints;
    aero_car_call(rdram, ctx, AERO_ENTRY(aero_follow_route_section), car);
}

static void initialize_nodes(uint8_t* rdram, recomp_context* ctx, gpr car) {
    const int32_t index = (int32_t)((uint32_t)car - (uint32_t)CARS) / CAR_STRIDE;
    const gpr name = ELEMENT_ADDRESS_W(CAR_NODE_NAMES, index);
    for (int node = 0; node < INITIALIZED_NODE_COUNT; ++node) {
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_init_node), ADD32(car, CAR_NODES + node * NODE_SIZE),
                        POINTEE_W(name), ctx->r6, ctx->r7);
    }
}

void aero_initialize_car(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x38 };
    const gpr car = ctx->r4;
    const gpr arguments = ctx->r29;
    const int32_t light_slot = MEM_W(STACK_ARGUMENT(6), arguments);
    MEM_B(CAR_STATUS, car) = (int8_t)CAR_STATUS_MODE_STARTING;
    MEM_B(CAR_UPDATE_FLAGS, car) =
        (int8_t)((MEM_BU(CAR_UPDATE_FLAGS, car) & UPDATE_FLAGS_KEPT) | CAR_UPDATE_REBUILD_MODEL);
    MEM_B(CAR_CONTROL_MODE, car) = CONTROL_MODE_COUNTDOWN;
    MEM_W(CAR_INPUT_CALLBACK, car) = (int32_t)ctx->r5;
    MEM_B(CAR_RANK, car) = (int8_t)ctx->r7;
    MEM_B(CAR_CRAFT, car) = (int8_t)MEM_W(STACK_ARGUMENT(4), arguments);
    MEM_B(CAR_PAINT, car) = (int8_t)MEM_W(STACK_ARGUMENT(5), arguments);
    MEM_W(CAR_SETTINGS, car) = (int32_t)ctx->r6;
    MEM_B(CAR_CAMERA_NODE, car) = (int8_t)MEM_W(STACK_ARGUMENT(7), arguments);
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    reset_car_state(rdram, car);
    set_brake_drag_limit(rdram, car);
    aero_car_call(rdram, ctx, AERO_ENTRY(aero_clear_controls), ADD32(car, CAR_CONTROLS));
    place_at_first_waypoint(rdram, ctx, car);
    reset_surface(rdram, car);
    settle_ground_normal(rdram, ctx, car);
    aero_car_call(rdram, ctx, AERO_ENTRY(aero_place_car_on_grid), car);
    clear_floats(rdram, car, CAR_VELOCITY, (CAR_SPIN_STEP - CAR_VELOCITY) / 4);
    clear_floats(rdram, car, CAR_WALL_NORMAL, 12);
    ctx->r4 = car;
    aero_reset_car_orientation(rdram, ctx);
    initialize_nodes(rdram, ctx, car);
    MEM_W(CAR_LIGHT_SLOT, car) = light_slot;
    aero_car_call(rdram, ctx, AERO_ENTRY(aero_reset_car_lights), car);
    const gpr body = ADD32(car, CAR_NODES);
    MEM_H(NODE_FLAGS, body) = (int16_t)(MEM_HU(NODE_FLAGS, body) | NODE_FLAG_LIT);
    MEM_B(NODE_LIGHT, body) = (int8_t)light_slot;
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_init_car_shadow), ADD32(car, CAR_SHADOW), MEM_B(CAR_CRAFT, car),
                    ctx->r6, ctx->r7);
    aero_car_call(rdram, ctx, AERO_ENTRY(aero_init_car_effects), car);
    ctx->r29 = caller_stack;
}

static void add_node_flags(uint8_t* rdram, gpr node, uint32_t flags) {
    MEM_H(NODE_FLAGS, node) = (int16_t)(MEM_HU(NODE_FLAGS, node) | flags);
}

static void set_node_scale(uint8_t* rdram, gpr node, float scale) {
    aero_guest_store_vector(rdram, node, NODE_SCALE, (AeroVector){scale, scale, scale});
}

static void clear_node_matrix(uint8_t* rdram, recomp_context* ctx, gpr node) {
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_copy_matrix), IDENTITY_MATRIX, ADD32(node, NODE_MATRIX), ctx->r6,
                    ctx->r7);
}

static void initialize_body_node(uint8_t* rdram, recomp_context* ctx, gpr car, gpr node) {
    const int is_ghost = (MEM_BU(CAR_STATUS, car) & CAR_STATUS_GHOST) != 0;
    MEM_H(NODE_MATERIAL, node) = is_ghost ? MATERIAL_GHOST_CAR : MATERIAL_SOLID_CAR;
    add_node_flags(rdram, node, NODE_FLAG_DRAWN | NODE_FLAG_CUSTOM_COLOR | NODE_FLAG_TEXTURED | NODE_FLAG_HAS_MATRIX);
    for (int channel = 0; channel < 3; ++channel) MEM_B(NODE_COLOR + channel, node) = (int8_t)0xFF;
    MEM_B(NODE_COLOR + COLOR_ALPHA, node) = (int8_t)(is_ghost ? GHOST_ALPHA : 0xFF);
    clear_node_matrix(rdram, ctx, node);
    set_node_scale(rdram, node, MEM_B(CAR_CRAFT, car) == 0 ? 0.0075f : 0.005f);
}

static void initialize_part_node(uint8_t* rdram, recomp_context* ctx, gpr node) {
    add_node_flags(rdram, node, NODE_FLAG_HAS_MATRIX);
    clear_node_matrix(rdram, ctx, node);
    set_node_scale(rdram, node, 1.0f);
}

void aero_initialize_car_nodes(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x58 };
    const gpr car = ctx->r4;
    const gpr part_count = ADD32(CRAFT_PART_RANGES, MEM_B(CAR_CRAFT, car) * PART_RANGE_SIZE + PART_RANGE_COUNT);
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    for (int part = 0; part < POINTEE_BU(part_count); ++part) {
        const gpr node = ADD32(car, CAR_NODES + part * NODE_SIZE);
        const int32_t following = (int32_t)ADD32(node, NODE_SIZE);
        if (part == 0) initialize_body_node(rdram, ctx, car, node);
        else initialize_part_node(rdram, ctx, node);
        const int has_sibling = part != 0 && part + 1 != POINTEE_BU(part_count);
        MEM_W(NODE_CHILD, node) = part == 0 ? following : 0;
        MEM_W(NODE_NEXT, node) = has_sibling ? following : 0;
    }
    ctx->r29 = caller_stack;
}

#define DEGREES_PER_RADIAN  57.29577951308232
#define QUARTER_TURN        1.5707963267948966

enum {
    CORNER_SLOT_SIZE = 0x10,
    PLANE_VALUES = 4,
};

typedef struct { uint32_t first, count; } AeroSurfaceRange;
typedef struct { float lowest_up, steep_up, body_limit, reach; } AeroSupportLimits;

static AeroSurfaceRange waypoint_surfaces(uint8_t* rdram, gpr car) {
    const gpr ranges = MEM_W(COURSE_TABLE_TRIANGLE_RANGES, GLOBAL_W(COURSE_TABLES));
    const gpr range = ADD32(ranges, MEM_HU(CAR_WAYPOINT, car) * TRIANGLE_RANGE_SIZE);
    return (AeroSurfaceRange){MEM_HU(TRIANGLE_RANGE_FIRST, range), MEM_HU(TRIANGLE_RANGE_COUNT, range)};
}

static gpr surface_plane(uint32_t index) {
    return ADD32(SURFACE_PLANES, index * PLANE_SIZE);
}

static gpr surface_triangle(uint8_t* rdram, uint32_t index) {
    return ADD32(MEM_W(COURSE_TABLE_TRIANGLES, GLOBAL_W(COURSE_TABLES)), index * TRIANGLE_SIZE);
}

static gpr corner_slot(int corner) {
    return ADD32(EDGE_CORNERS, corner % TRIANGLE_CORNERS * CORNER_SLOT_SIZE);
}

static void store_corner(uint8_t* rdram, gpr triangle, int corner, int is_scaled) {
    for (int axis = 0; axis < AXIS_COUNT; ++axis) {
        const int32_t units = ELEMENT_H(triangle, corner * AXIS_COUNT + axis);
        STORE_ELEMENT_F32(corner_slot(corner), axis, is_scaled ? (float)(units * 0.1) : (float)units);
    }
}

static float test_edge(uint8_t* rdram, recomp_context* ctx, uint32_t test, int corner, gpr direction, gpr point) {
    aero_guest_call(rdram, ctx, test, corner_slot(corner), corner_slot(corner + 1), direction, point);
    return ctx->f0.fl;
}

static int is_inside_triangle(uint8_t* rdram, recomp_context* ctx, uint32_t test, gpr triangle, gpr direction,
                              gpr point, double margin, int is_scaled) {
    store_corner(rdram, triangle, 0, is_scaled);
    store_corner(rdram, triangle, 1, is_scaled);
    if ((double)test_edge(rdram, ctx, test, 0, direction, point) < margin) return 0;
    store_corner(rdram, triangle, 2, is_scaled);
    if ((double)test_edge(rdram, ctx, test, 1, direction, point) < margin) return 0;
    return !((double)test_edge(rdram, ctx, test, 2, direction, point) < margin);
}

static int can_support(uint8_t* rdram, gpr car, gpr plane, AeroVector point, const AeroSupportLimits* limits,
                       int has_support) {
    if (aero_guest_load_f32(rdram, plane, VECTOR_Y) < limits->lowest_up) return 0;
    const AeroVector normal = aero_load_vector(rdram, plane);
    const float along = aero_dot(normal, point);
    const float height = (float)((double)along + (double)aero_guest_load_f32(rdram, plane, PLANE_DISTANCE) * 10.0);
    if (limits->reach < height || (double)height < -5.0) return 0;
    if (has_support) {
        const float match = aero_dot(aero_guest_load_vector(rdram, car, CAR_SUPPORT_PLANE), normal);
        if (0.999847695 < (double)match) return 0;
    }
    if (!(normal.y <= limits->steep_up)) return 1;
    return !(aero_dot(aero_guest_load_vector(rdram, car, CAR_BODY_UP_AXIS), normal) <= limits->body_limit);
}

static void add_support_plane(uint8_t* rdram, gpr car, gpr plane, int is_repeated) {
    float sum[PLANE_VALUES];
    for (int i = 0; i < PLANE_VALUES; ++i) {
        sum[i] = aero_guest_load_f32(rdram, car, FIELD_ELEMENT_W(CAR_SUPPORT_PLANE, i)) + ELEMENT_F32(plane, i);
    }
    const float length = sqrtf(sum[0] * sum[0] + sum[1] * sum[1] + sum[2] * sum[2]);
    if (length != 0.0f) {
        const float scale = (float)(1.0 / (double)length);
        for (int i = 0; i < PLANE_VALUES; ++i) sum[i] = sum[i] * scale;
    }
    if (is_repeated) sum[3] = (float)((double)sum[3] - 0.4);
    for (int i = 0; i < PLANE_VALUES; ++i) {
        aero_guest_store_f32(rdram, car, FIELD_ELEMENT_W(CAR_SUPPORT_PLANE, i), sum[i]);
    }
}

void aero_find_support_plane(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0xC8, POINT = 0x94 };
    static const AeroSupportLimits tube = {-1.0f, 1.0f, 0.17364818f, 160.0f};
    static const AeroSupportLimits level = {0.5f, 0.8660254f, 0.72727734f, 45.0f};
    const gpr car = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr point = ADD32(ctx->r29, POINT);
    clear_floats(rdram, car, CAR_SUPPORT_PLANE, PLANE_VALUES);
    const AeroSupportLimits* limits = aero_is_car_in_tube(rdram, car) ? &tube : &level;
    const AeroSurfaceRange range = waypoint_surfaces(rdram, car);
    for (int axis = 0; axis < VECTOR_SIZE; axis += 4) {
        const double position = aero_guest_load_f32(rdram, car, CAR_POSITION + axis);
        aero_guest_store_f32(rdram, point, axis, (float)(position * 10.0));
    }
    int found = 0;
    for (uint32_t index = range.first; index != range.first + range.count; ++index) {
        const gpr plane = surface_plane(index);
        if (!can_support(rdram, car, plane, aero_load_vector(rdram, point), limits, found != 0)) continue;
        const gpr triangle = surface_triangle(rdram, index);
        for (int axis = 0; axis < VECTOR_SIZE; axis += 4) {
            const double normal = aero_guest_load_f32(rdram, plane, axis);
            aero_guest_store_f32(rdram, EDGE_DIRECTION, axis, (float)(normal * -1.0));
        }
        if (!is_inside_triangle(rdram, ctx, AERO_ENTRY(aero_edge_distance), triangle, EDGE_DIRECTION, point, -5.0, 0))
            continue;
        add_support_plane(rdram, car, plane, found != 0);
        ++found;
    }
    ctx->r29 = caller_stack;
    ctx->r2 = found;
}

static int is_below_car(uint8_t* rdram, gpr car, gpr plane, float reach) {
    if (aero_guest_load_f32(rdram, plane, VECTOR_Y) <= 0.0f) return 0;
    const AeroVector normal = aero_load_vector(rdram, plane);
    const float height = aero_dot(normal, aero_guest_load_vector(rdram, car, CAR_POSITION)) +
                         aero_guest_load_f32(rdram, plane, PLANE_DISTANCE);
    return !(height < 0.0f) && !(normal.y * reach < height);
}

static int is_ground_plane(uint8_t* rdram, gpr car, gpr plane) {
    for (int i = 0; i < PLANE_VALUES; ++i) {
        const float ground = aero_guest_load_f32(rdram, car, FIELD_ELEMENT_W(CAR_GROUND_PLANE, i));
        if (ground != ELEMENT_F32(plane, i)) return 0;
    }
    return 1;
}

static void copy_words(uint8_t* rdram, gpr target, gpr source, int count) {
    for (int i = 0; i < count; ++i) ELEMENT_W(target, i) = ELEMENT_W(source, i);
}

static float project_down(uint8_t* rdram, recomp_context* ctx, gpr out, gpr plane, gpr car, gpr direction) {
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_project_onto_plane), out, plane, ADD32(car, CAR_POSITION), direction);
    return ctx->f0.fl;
}

void aero_find_ground_below(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0xA8, DIRECTION = 0x84, POINT = 0x90 };
    const float reach = 18.0f;
    const gpr car = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr direction = ADD32(ctx->r29, DIRECTION);
    const gpr point = ADD32(ctx->r29, POINT);
    const gpr ground_plane = ADD32(car, CAR_GROUND_PLANE);
    aero_store_vector(rdram, direction, (AeroVector){0.0f, -reach, 0.0f});
    const gpr waypoint = MEM_W(CAR_WAYPOINT_RECORD, car);
    const gpr floor = ADD32(waypoint, WAYPOINT_FLOOR);
    copy_words(rdram, ground_plane, floor, PLANE_VALUES);
    const float height = project_down(rdram, ctx, ADD32(car, CAR_GROUND_POINT), floor, car, direction);
    aero_guest_store_f32(rdram, car, CAR_GROUND_HEIGHT, height);
    const int searches = aero_race_mode(rdram) == RACE_MODE_VERSUS ||
                         (MEM_BU(CAR_STATUS, car) & CAR_STATUS_CULLED) == 0;
    const AeroSurfaceRange range = searches ? waypoint_surfaces(rdram, car) : (AeroSurfaceRange){0, 0};
    for (uint32_t index = range.first; index < range.first + range.count; ++index) {
        const gpr plane = surface_plane(index);
        if (!is_below_car(rdram, car, plane, reach) || is_ground_plane(rdram, car, plane)) continue;
        if (!is_inside_triangle(rdram, ctx, AERO_ENTRY(aero_edge_side), surface_triangle(rdram, index), direction,
                                ADD32(car, CAR_POSITION), 0.0, 1)) continue;
        const float distance = project_down(rdram, ctx, point, plane, car, direction);
        if (!(distance < aero_guest_load_f32(rdram, car, CAR_GROUND_HEIGHT))) continue;
        copy_words(rdram, ADD32(car, CAR_GROUND_POINT), point, AXIS_COUNT);
        copy_words(rdram, ground_plane, plane, PLANE_VALUES);
        aero_guest_store_f32(rdram, car, CAR_GROUND_HEIGHT, distance);
    }
    ctx->r29 = caller_stack;
}

static float normalize(AeroVector* value) {
    const float length = sqrtf(aero_dot(*value, *value));
    if (length != 0.0f) *value = aero_scale_vector(*value, 1.0f / length);
    return length;
}

static double arcsine(float sine) {
    return aero_arctangent(sine / sqrtf(1.0f - sine * sine));
}

static double arccosine_degrees(float cosine) {
    return (QUARTER_TURN - arcsine(cosine)) * DEGREES_PER_RADIAN;
}

static AeroVector car_reference_normal(uint8_t* rdram, gpr car) {
    const AeroVector upward = {0.0f, 1.0f, 0.0f};
    AeroVector normal = upward;
    if (((uint32_t)MEM_W(CAR_FLAGS, car) & CAR_FLAG_GROUNDED) != 0) {
        normal = aero_guest_load_vector(rdram, car, CAR_SURFACE_NORMAL);
    } else if (aero_is_car_in_tube(rdram, car)) {
        normal = aero_guest_load_vector(rdram, car, CAR_ROUTE_RISE_PLANE);
    }
    return normalize(&normal) == 0.0f ? upward : normal;
}

static float pitch_angle(AeroVector forward, AeroVector normal) {
    const double angle = arcsine(aero_clamp_unit(aero_dot(forward, normal)));
    return (float)-(((QUARTER_TURN - angle) - QUARTER_TURN) * DEGREES_PER_RADIAN);
}

static float roll_angle(AeroVector up, AeroVector forward, AeroVector side) {
    const float toward_side = aero_clamp_unit(aero_dot(up, side));
    const double angle = arccosine_degrees(aero_clamp_unit(aero_dot(up, aero_cross(forward, side))));
    return (float)((double)toward_side < 0.0 ? -angle : angle);
}

static float yaw_angle(AeroVector line, AeroVector normal, AeroVector side) {
    const AeroVector line_side = aero_cross(normal, line);
    const float facing = aero_clamp_unit(aero_dot(line_side, side));
    const float turned = aero_clamp_unit(aero_dot(aero_cross(line_side, normal), side));
    if (0.0f < turned) return (float)arccosine_degrees(facing);
    return turned < 0.0f ? (float)-arccosine_degrees(facing) : 0.0f;
}

void aero_measure_car_angles(uint8_t* rdram, recomp_context* ctx) {
    const gpr car = ctx->r4;
    const AeroVector normal = car_reference_normal(rdram, car);
    const AeroVector forward = aero_guest_load_vector(rdram, car, CAR_FORWARD_AXIS);
    AeroVector side = aero_cross(normal, forward);
    const float length = sqrtf(aero_dot(side, side));
    float roll = 0.0f;
    if (length != 0.0f) {
        side = (AeroVector){side.x / length, side.y / length, side.z / length};
        roll = roll_angle(aero_guest_load_vector(rdram, car, CAR_UP_AXIS), forward, side);
    }
    const float yaw = yaw_angle(aero_guest_load_vector(rdram, car, CAR_ROUTE_DIRECTION), normal, side);
    aero_guest_store_f32(rdram, car, CAR_PITCH_ANGLE, pitch_angle(forward, normal));
    aero_guest_store_f32(rdram, car, CAR_ROLL_ANGLE, roll);
    aero_guest_store_f32(rdram, car, CAR_YAW_ANGLE, yaw);
}

void aero_update_surface_axes(uint8_t* rdram, recomp_context* ctx) {
    const gpr car = ctx->r4;
    const AeroVector normal = aero_guest_load_vector(rdram, car, CAR_SURFACE_NORMAL);
    AeroVector side = aero_cross(normal, aero_guest_load_vector(rdram, car, CAR_FORWARD_AXIS));
    if (normalize(&side) == 0.0f) return;
    AeroVector forward = aero_cross(side, normal);
    normalize(&forward);
    aero_guest_store_vector(rdram, car, CAR_SURFACE_SIDE, side);
    aero_guest_store_vector(rdram, car, CAR_SURFACE_FORWARD, forward);
}

static void rotate_about(uint8_t* rdram, recomp_context* ctx, gpr car, gpr out, int32_t angle, int32_t axis) {
    MEM_W(STACK_ARGUMENT(4), ctx->r29) = MEM_W(axis + VECTOR_Z, car);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_matrix_rotate_unit_axis), out, MEM_W(angle, car), MEM_W(axis, car),
                    MEM_W(axis + VECTOR_Y, car));
}

static void multiply(uint8_t* rdram, recomp_context* ctx, gpr first, gpr second, gpr out) {
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_matrix_concatenate), first, second, out, ctx->r7);
}

typedef struct { int32_t pitch, roll, yaw; } AeroTurnFields;

static gpr compose_turn(uint8_t* rdram, recomp_context* ctx, gpr car, AeroTurnFields angles) {
    enum { COMBINED = 0x38, ROLL = 0x78, YAW = 0xB8, PITCH = 0xF8 };
    const gpr combined = ADD32(ctx->r29, COMBINED);
    const gpr roll = ADD32(ctx->r29, ROLL);
    const gpr yaw = ADD32(ctx->r29, YAW);
    const gpr pitch = ADD32(ctx->r29, PITCH);
    rotate_about(rdram, ctx, car, pitch, angles.pitch, CAR_SIDE_AXIS);
    rotate_about(rdram, ctx, car, roll, angles.roll, CAR_FORWARD_AXIS);
    rotate_about(rdram, ctx, car, yaw, angles.yaw, CAR_UP_AXIS);
    multiply(rdram, ctx, roll, pitch, combined);
    multiply(rdram, ctx, combined, yaw, combined);
    return combined;
}

void aero_rotate_car(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x138 };
    static const AeroTurnFields turn = {CAR_SPIN_STEP + VECTOR_X, CAR_SPIN_STEP + VECTOR_Z, CAR_SPIN_STEP + VECTOR_Y};
    static const AeroTurnFields lean = {CAR_NOSE, CAR_LEAN, CAR_SHAKE};
    const gpr car = ctx->r4;
    const gpr orientation = ADD32(car, CAR_ORIENTATION);
    const gpr body = ADD32(car, CAR_BODY_ORIENTATION);
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    multiply(rdram, ctx, orientation, compose_turn(rdram, ctx, car, turn), orientation);
    multiply(rdram, ctx, orientation, compose_turn(rdram, ctx, car, lean), body);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_extract_axes), ADD32(car, CAR_SIDE_AXIS), orientation, ctx->r6,
                    ctx->r7);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_extract_axes), ADD32(car, CAR_BODY_SIDE_AXIS), body, ctx->r6, ctx->r7);
    ctx->r29 = caller_stack;
}

void aero_place_car_model(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x18 };
    const gpr car = ctx->r4;
    const gpr node = ADD32(car, CAR_NODES);
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    aero_rotate_car(rdram, ctx);
    ctx->r29 = caller_stack;
    for (int axis = 0; axis < AXIS_COUNT; ++axis) {
        const float position =
            (float)((double)aero_guest_load_f32(rdram, car, FIELD_ELEMENT_W(CAR_POSITION, axis)) * 5.0);
        const float scale = aero_guest_load_f32(rdram, node, FIELD_ELEMENT_W(NODE_SCALE, axis));
        const AeroVector direction = aero_guest_load_vector(rdram, car, CAR_BODY_ORIENTATION + MATRIX_ELEMENT(axis, 0));
        aero_guest_store_vector(rdram, node, NODE_MATRIX + MATRIX_ELEMENT(axis, 0),
                                aero_scale_vector(direction, scale));
        aero_guest_store_f32(rdram, node, NODE_MATRIX + MATRIX_ELEMENT(axis, 3), 0.0f);
        aero_guest_store_f32(rdram, node, FIELD_ELEMENT_W(NODE_POSITION, axis), position);
        aero_guest_store_f32(rdram, node, NODE_MATRIX + MATRIX_ELEMENT(3, axis), position);
    }
    aero_guest_store_f32(rdram, node, NODE_MATRIX + MATRIX_ELEMENT(3, 3), 1.0f);
    MEM_H(NODE_FLAGS, node) = (int16_t)(MEM_HU(NODE_FLAGS, node) | NODE_FLAG_HAS_MATRIX);
}

static int is_behind_plane(uint8_t* rdram, gpr plane, AeroVector point) {
    return aero_dot(aero_load_vector(rdram, plane), point) +
               aero_guest_load_f32(rdram, plane, PLANE_DISTANCE) < 0.0f;
}

static int32_t branch_plane(uint8_t kind) {
    switch (kind) {
    case WAYPOINT_KIND_CEILING_FORK:
    case WAYPOINT_KIND_CEILING_MERGE: return WAYPOINT_CEILING;
    case WAYPOINT_KIND_WALL_FORK:
    case WAYPOINT_KIND_WALL_MERGE: return WAYPOINT_WALL_1;
    default: return 0;
    }
}

void aero_advance_car_waypoint(uint8_t* rdram, recomp_context* ctx) {
    const gpr car = ctx->r4;
    const gpr waypoint = MEM_W(CAR_WAYPOINT_RECORD, car);
    const AeroVector position = aero_guest_load_vector(rdram, car, CAR_POSITION);
    const int32_t branch = branch_plane(MEM_BU(WAYPOINT_KIND, waypoint));
    int32_t following = 0;
    if (is_behind_plane(rdram, ADD32(waypoint, WAYPOINT_NEXT_PLANE), position)) following = WAYPOINT_NEXT;
    else if (is_behind_plane(rdram, ADD32(waypoint, WAYPOINT_PREVIOUS_PLANE), position)) following = WAYPOINT_PREVIOUS;
    else if (branch != 0 && is_behind_plane(rdram, ADD32(waypoint, branch), position)) following = WAYPOINT_BRANCH;
    if (following != 0) MEM_H(CAR_WAYPOINT, car) = MEM_H(following, waypoint);
    ctx->r2 = following != 0;
}

void aero_measure_car_speed(uint8_t* rdram, recomp_context* ctx) {
    const gpr car = ctx->r4;
    const AeroVector velocity = aero_guest_load_vector(rdram, car, CAR_VELOCITY);
    const float side = aero_dot(velocity, aero_guest_load_vector(rdram, car, CAR_SIDE_AXIS));
    const float rise = aero_dot(velocity, aero_guest_load_vector(rdram, car, CAR_UP_AXIS));
    const float forward = aero_dot(velocity, aero_guest_load_vector(rdram, car, CAR_FORWARD_AXIS));
    aero_guest_store_f32(rdram, car, CAR_SIDE_SPEED, side);
    aero_guest_store_f32(rdram, car, CAR_RISE_SPEED, rise);
    aero_guest_store_f32(rdram, car, CAR_FORWARD_SPEED, forward);
    aero_guest_store_f32(rdram, car, CAR_SPEED, sqrtf(side * side + forward * forward));
}

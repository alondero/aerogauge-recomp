#include "aero_car_state.h"
#include "aero_race.h"

#define COURSE_TABLES        AERO_GUEST(0x8013FF68u, 0x8013CFE8u)
#define CRAFT_RADII          AERO_GUEST(0x80098290u, 0x80095B00u)
#define CRAFT_PART_COUNTS    AERO_GUEST(0x80098618u, 0x80095E88u)
#define IDENTITY_MATRIX      AERO_GUEST(0x80097130u, 0x80094A10u)
#define CAR_NODE_SETTINGS    AERO_GUEST(0x8008F6D8u, 0x8008D638u)

#define INIT_CAR_SHADOW      AERO_ADDR(0x80011820u, 0x80011E00u)
#define INIT_CAR_EFFECTS     AERO_ADDR(0x80013FA8u, 0x800147F8u)
#define INIT_NODE            AERO_ADDR(0x800204E0u, 0x80020E30u)
#define COPY_MATRIX          AERO_ADDR(0x800241F0u, 0x80024D90u)
#define MATRIX_ROTATE        AERO_ADDR(0x8006B7F0u, 0x8006C630u)
#define UPDATE_CAR_HEADING   AERO_ADDR(0x8005C354u, 0x8005C8B0u)
#define AXES_FROM_MATRIX     AERO_ADDR(0x8005C410u, 0x8005C988u)
#define ATTACH_CAR_MODEL     AERO_ADDR(0x8005D1D0u, 0x8005D850u)
#define PLACE_CAR            AERO_ADDR(0x8005E820u, 0x8005F020u)
#define RESET_CONTROLS       AERO_ADDR(0x8005EAB0u, 0x8005F2B0u)

enum {
    STATUS_ACTIVE = 0x80,
    STATUS_GHOST = 0x20,
    ZONE_FLAGS_SET = 0x80,
    ZONE_FLAGS_KEPT = 0x1F,
    FLAGS_INITIAL = 0xC0,
    FLAGS_1_KEPT = 0x20,
    FLAGS_2_KEPT = 0x0F,

    CAR_NODE_COUNT = 8,
    NODE_FLAGS = 0x04,
    NODE_MATERIAL = 0x06,
    NODE_LIGHT = 0x0A,
    NODE_COLOR = 0x34,
    NODE_SCALE = 0x50,
    NODE_MATRIX = 0x5C,
    NODE_CHILD = 0xA0,
    NODE_NEXT = 0xA4,
    NODE_DRAWN = 0x01,
    NODE_HAS_MATRIX = 0x02,
    NODE_LIT = 0x04,
    NODE_CUSTOM_COLOR = 0x10,
    NODE_GENERATED_TEXTURE = 0x20,
    MATERIAL_SOLID_CAR = 0x1890,
    MATERIAL_GHOST_CAR = 0x1892,
    GHOST_ALPHA = 100,

    CRAFT_RADIUS_SIZE = 0x10,
    CRAFT_RADIUS = 0x0C,
};

static void clear_floats(uint8_t* rdram, gpr car, int32_t offset, int count) {
    for (int i = 0; i < count; ++i) aero_guest_store_f32(rdram, car, offset + i * 4, 0.0f);
}

static void reset_car_flags(uint8_t* rdram, gpr car) {
    MEM_B(CAR_FLAGS, car) = (int8_t)FLAGS_INITIAL;
    MEM_B(CAR_FLAGS_1, car) = MEM_BU(CAR_FLAGS_1, car) & FLAGS_1_KEPT;
    MEM_B(CAR_FLAGS_2, car) = MEM_BU(CAR_FLAGS_2, car) & FLAGS_2_KEPT;
}

static void reset_car_state(uint8_t* rdram, gpr car) {
    reset_car_flags(rdram, car);
    MEM_W(CAR_TIMER, car) = 0;
    for (int offset = CAR_FIELD_54; offset <= CAR_AIR_BRAKE; ++offset) MEM_B(offset, car) = 0;
    clear_floats(rdram, car, CAR_LINE_TARGET, 1);
    clear_floats(rdram, car, CAR_STEER, (CAR_SPEED - CAR_STEER) / 4);
    clear_floats(rdram, car, CAR_FIELDS_80, CAR_FIELDS_80_COUNT);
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
    for (int axis = 0; axis < 12; axis += 4) MEM_W(CAR_BOUNDING_SPHERE + axis, car) = MEM_W(CAR_POSITION + axis, car);
    MEM_W(CAR_BOUNDING_SPHERE + 12, car) = MEM_W(CRAFT_RADIUS, radius);
}

static void reset_orientation(uint8_t* rdram, recomp_context* ctx, gpr car, int32_t matrix, int32_t axes) {
    MEM_W(0x10, ctx->r29) = 0;
    aero_guest_call(rdram, ctx, MATRIX_ROTATE, ADD32(car, matrix), aero_float_to_word(180.0f), 0,
                    aero_float_to_word(1.0f));
    aero_guest_call(rdram, ctx, AXES_FROM_MATRIX, ADD32(car, axes), ADD32(car, matrix), ctx->r6, ctx->r7);
}

void aero_reset_car_orientation(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x28 };
    const gpr car = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    reset_orientation(rdram, ctx, car, CAR_ORIENTATION, CAR_SIDE_AXIS);
    reset_orientation(rdram, ctx, car, CAR_BODY_ORIENTATION, CAR_BODY_AXES);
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
    for (int axis = 0; axis < 12; axis += 4) {
        aero_guest_call(rdram, ctx, APPROACH_IN_STEPS, ADD32(car, CAR_GROUND_NORMAL + axis),
                        MEM_W(CAR_GROUND_PLANE + axis, car), 1, ctx->r7);
    }
}

static void place_at_first_waypoint(uint8_t* rdram, recomp_context* ctx, gpr car) {
    MEM_H(CAR_WAYPOINT_INDEX, car) = 0;
    const int32_t waypoints = MEM_W(4, MEM_W(0, COURSE_TABLES));
    MEM_W(CAR_SECTION, car) = waypoints;
    MEM_W(CAR_WAYPOINTS, car) = waypoints;
    aero_car_call(rdram, ctx, PLACE_CAR, car);
}

static void initialize_nodes(uint8_t* rdram, recomp_context* ctx, gpr car) {
    const int32_t index = (int32_t)((uint32_t)car - (uint32_t)CARS) / CAR_STRIDE;
    const gpr settings = ADD32(CAR_NODE_SETTINGS, index * 4);
    for (int node = 0; node < CAR_NODE_COUNT; ++node) {
        aero_guest_call(rdram, ctx, INIT_NODE, ADD32(car, CAR_NODES + node * CAR_NODE_SIZE), MEM_W(0, settings),
                        ctx->r6, ctx->r7);
    }
}

void aero_initialize_car(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x38 };
    const gpr car = ctx->r4;
    const gpr arguments = ctx->r29;
    const int32_t slot = MEM_W(0x18, arguments);
    MEM_B(CAR_STATUS, car) = (int8_t)STATUS_ACTIVE;
    MEM_B(CAR_ZONE_FLAGS, car) = (int8_t)((MEM_BU(CAR_ZONE_FLAGS, car) & ZONE_FLAGS_KEPT) | ZONE_FLAGS_SET);
    MEM_B(CAR_CONTROL_MODE, car) = 0;
    MEM_W(CAR_INPUT_CALLBACK, car) = (int32_t)ctx->r5;
    MEM_B(CAR_RANK, car) = (int8_t)ctx->r7;
    MEM_B(CAR_CRAFT, car) = (int8_t)MEM_W(0x10, arguments);
    MEM_B(CAR_FIELD_0A, car) = (int8_t)MEM_W(0x14, arguments);
    MEM_W(CAR_SETTINGS, car) = (int32_t)ctx->r6;
    MEM_B(CAR_FIELD_0B, car) = (int8_t)MEM_W(0x1C, arguments);
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    reset_car_state(rdram, car);
    set_brake_drag_limit(rdram, car);
    aero_car_call(rdram, ctx, RESET_CONTROLS, ADD32(car, CAR_CONTROLS));
    place_at_first_waypoint(rdram, ctx, car);
    reset_surface(rdram, car);
    settle_ground_normal(rdram, ctx, car);
    aero_car_call(rdram, ctx, UPDATE_CAR_HEADING, car);
    clear_floats(rdram, car, CAR_VELOCITY, 6);
    clear_floats(rdram, car, CAR_WALL_NORMAL, 12);
    ctx->r4 = car;
    aero_reset_car_orientation(rdram, ctx);
    initialize_nodes(rdram, ctx, car);
    MEM_W(CAR_SLOT, car) = slot;
    aero_car_call(rdram, ctx, ATTACH_CAR_MODEL, car);
    const gpr body = ADD32(car, CAR_NODES);
    MEM_H(NODE_FLAGS, body) = (int16_t)(MEM_HU(NODE_FLAGS, body) | NODE_LIT);
    MEM_B(NODE_LIGHT, body) = (int8_t)slot;
    aero_guest_call(rdram, ctx, INIT_CAR_SHADOW, ADD32(car, CAR_SHADOW), MEM_B(CAR_CRAFT, car), ctx->r6, ctx->r7);
    aero_car_call(rdram, ctx, INIT_CAR_EFFECTS, car);
    ctx->r29 = caller_stack;
}

static void add_node_flags(uint8_t* rdram, gpr node, uint32_t flags) {
    MEM_H(NODE_FLAGS, node) = (int16_t)(MEM_HU(NODE_FLAGS, node) | flags);
}

static void set_node_scale(uint8_t* rdram, gpr node, float scale) {
    aero_guest_store_vector(rdram, node, NODE_SCALE, (AeroVector){scale, scale, scale});
}

static void clear_node_matrix(uint8_t* rdram, recomp_context* ctx, gpr node) {
    aero_guest_call(rdram, ctx, COPY_MATRIX, IDENTITY_MATRIX, ADD32(node, NODE_MATRIX), ctx->r6, ctx->r7);
}

static void initialize_body_node(uint8_t* rdram, recomp_context* ctx, gpr car, gpr node) {
    const int is_ghost = (MEM_BU(CAR_STATUS, car) & STATUS_GHOST) != 0;
    MEM_H(NODE_MATERIAL, node) = is_ghost ? MATERIAL_GHOST_CAR : MATERIAL_SOLID_CAR;
    add_node_flags(rdram, node, NODE_DRAWN | NODE_CUSTOM_COLOR | NODE_GENERATED_TEXTURE | NODE_HAS_MATRIX);
    for (int channel = 0; channel < 3; ++channel) MEM_B(NODE_COLOR + channel, node) = (int8_t)0xFF;
    MEM_B(NODE_COLOR + 3, node) = (int8_t)(is_ghost ? GHOST_ALPHA : 0xFF);
    clear_node_matrix(rdram, ctx, node);
    set_node_scale(rdram, node, MEM_B(CAR_CRAFT, car) == 0 ? 0.0075f : 0.005f);
}

static void initialize_part_node(uint8_t* rdram, recomp_context* ctx, gpr node) {
    add_node_flags(rdram, node, NODE_HAS_MATRIX);
    clear_node_matrix(rdram, ctx, node);
    set_node_scale(rdram, node, 1.0f);
}

void aero_initialize_car_nodes(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x58 };
    const gpr car = ctx->r4;
    const gpr part_count = ADD32(CRAFT_PART_COUNTS, MEM_B(CAR_CRAFT, car) * 2 + 1);
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    for (int part = 0; part < MEM_BU(0, part_count); ++part) {
        const gpr node = ADD32(car, CAR_NODES + part * CAR_NODE_SIZE);
        const int32_t following = (int32_t)ADD32(node, CAR_NODE_SIZE);
        if (part == 0) initialize_body_node(rdram, ctx, car, node);
        else initialize_part_node(rdram, ctx, node);
        const int has_sibling = part != 0 && part + 1 != MEM_BU(0, part_count);
        MEM_W(NODE_CHILD, node) = part == 0 ? following : 0;
        MEM_W(NODE_NEXT, node) = has_sibling ? following : 0;
    }
    ctx->r29 = caller_stack;
}

#define SURFACE_PLANES      AERO_GUEST(0x8010CAD0u, 0x80109BC0u)
#define EDGE_DIRECTION      AERO_GUEST(0x8019EE20u, 0x8019BE20u)
#define EDGE_CORNERS        AERO_GUEST(0x8019EE30u, 0x8019BE30u)

#define PROJECT_ONTO_PLANE  AERO_ADDR(0x80009620u, 0x80009BC0u)
#define EDGE_DISTANCE       AERO_ADDR(0x8000970Cu, 0x80009CB4u)
#define EDGE_SIDE           AERO_ADDR(0x8000983Cu, 0x80009DF8u)
#define MULTIPLY_MATRIX     AERO_ADDR(0x80024370u, 0x80024F00u)
#define ROTATE_UNIT_AXIS    AERO_ADDR(0x80025170u, 0x80025DA0u)

#define DEGREES_PER_RADIAN  57.29577951308232
#define QUARTER_TURN        1.5707963267948966

enum {
    TABLE_TRIANGLES = 0x08,
    TABLE_WAYPOINT_SURFACES = 0x0C,
    WAYPOINT_SURFACES_SIZE = 4,
    TRIANGLE_SIZE = 18,
    CORNER_COUNT = 3,
    CORNER_SLOT_SIZE = 0x10,

    STATUS_OFF_COURSE = 0x04,

    ZONE_KIND = 0x00,
    ZONE_GROUND_PLANE = 0x04,
    ZONE_NEXT_PLANE = 0x14,
    ZONE_PREVIOUS_PLANE = 0x24,
    ZONE_NEXT = 0x34,
    ZONE_PREVIOUS = 0x36,
    ZONE_LEFT_PLANE = 0x38,
    ZONE_RIGHT_PLANE = 0x48,
    ZONE_BRANCH = 0x88,
    ZONE_BRANCH_LEFT = 2,
    ZONE_MERGE_LEFT = 3,
    ZONE_BRANCH_RIGHT = 4,
    ZONE_MERGE_RIGHT = 5,

    CAR_LEAN_ROLL = 0x80,
    CAR_LEAN_PITCH = 0x84,
    CAR_LEAN_YAW = 0x88,
    CAR_TURN_PITCH = 0xBC,
    CAR_TURN_YAW = 0xC0,
    CAR_TURN_ROLL = 0xC4,

    NODE_TRANSLATION = 0x38,
    MATRIX_ROW_SIZE = 0x10,
};

typedef struct { uint32_t first, count; } AeroSurfaceRange;
typedef struct { float lowest_up, steep_up, body_limit, reach; } AeroSupportLimits;

static AeroSurfaceRange waypoint_surfaces(uint8_t* rdram, gpr car) {
    const gpr ranges = MEM_W(TABLE_WAYPOINT_SURFACES, MEM_W(0, COURSE_TABLES));
    const gpr range = ADD32(ranges, MEM_HU(CAR_WAYPOINT_INDEX, car) * WAYPOINT_SURFACES_SIZE);
    return (AeroSurfaceRange){MEM_HU(2, range), MEM_HU(0, range)};
}

static gpr surface_plane(uint32_t index) {
    return ADD32(SURFACE_PLANES, index * PLANE_SIZE);
}

static gpr surface_triangle(uint8_t* rdram, uint32_t index) {
    return ADD32(MEM_W(TABLE_TRIANGLES, MEM_W(0, COURSE_TABLES)), index * TRIANGLE_SIZE);
}

static gpr corner_slot(int corner) {
    return ADD32(EDGE_CORNERS, corner % CORNER_COUNT * CORNER_SLOT_SIZE);
}

static void store_corner(uint8_t* rdram, gpr triangle, int corner, int is_scaled) {
    for (int axis = 0; axis < 3; ++axis) {
        const int32_t units = MEM_H(corner * 6 + axis * 2, triangle);
        aero_guest_store_f32(rdram, corner_slot(corner), axis * 4, is_scaled ? (float)(units * 0.1) : (float)units);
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
    if (aero_guest_load_f32(rdram, plane, 4) < limits->lowest_up) return 0;
    const AeroVector normal = aero_guest_load_vector(rdram, plane, 0);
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
    float sum[4];
    for (int i = 0; i < 4; ++i) {
        sum[i] = aero_guest_load_f32(rdram, car, CAR_SUPPORT_PLANE + i * 4) + aero_guest_load_f32(rdram, plane, i * 4);
    }
    const float length = sqrtf(sum[0] * sum[0] + sum[1] * sum[1] + sum[2] * sum[2]);
    if (length != 0.0f) {
        const float scale = (float)(1.0 / (double)length);
        for (int i = 0; i < 4; ++i) sum[i] = sum[i] * scale;
    }
    if (is_repeated) sum[3] = (float)((double)sum[3] - 0.4);
    for (int i = 0; i < 4; ++i) aero_guest_store_f32(rdram, car, CAR_SUPPORT_PLANE + i * 4, sum[i]);
}

void aero_find_support_plane(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0xC8, POINT = 0x94 };
    static const AeroSupportLimits banked = {-1.0f, 1.0f, 0.17364818f, 160.0f};
    static const AeroSupportLimits level = {0.5f, 0.8660254f, 0.72727734f, 45.0f};
    const gpr car = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr point = ADD32(ctx->r29, POINT);
    for (int i = 0; i < 4; ++i) aero_guest_store_f32(rdram, car, CAR_SUPPORT_PLANE + i * 4, 0.0f);
    const AeroSupportLimits* limits = MEM_H(CAR_FLAGS_2, car) < 0 ? &banked : &level;
    const AeroSurfaceRange range = waypoint_surfaces(rdram, car);
    for (int axis = 0; axis < 12; axis += 4) {
        const double position = aero_guest_load_f32(rdram, car, CAR_POSITION + axis);
        aero_guest_store_f32(rdram, point, axis, (float)(position * 10.0));
    }
    int found = 0;
    for (uint32_t index = range.first; index != range.first + range.count; ++index) {
        const gpr plane = surface_plane(index);
        if (!can_support(rdram, car, plane, aero_guest_load_vector(rdram, point, 0), limits, found != 0)) continue;
        const gpr triangle = surface_triangle(rdram, index);
        for (int axis = 0; axis < 12; axis += 4) {
            const double normal = aero_guest_load_f32(rdram, plane, axis);
            aero_guest_store_f32(rdram, EDGE_DIRECTION, axis, (float)(normal * -1.0));
        }
        if (!is_inside_triangle(rdram, ctx, EDGE_DISTANCE, triangle, EDGE_DIRECTION, point, -5.0, 0)) continue;
        add_support_plane(rdram, car, plane, found != 0);
        ++found;
    }
    ctx->r29 = caller_stack;
    ctx->r2 = found;
}

static int is_below_car(uint8_t* rdram, gpr car, gpr plane, float reach) {
    if (aero_guest_load_f32(rdram, plane, 4) <= 0.0f) return 0;
    const AeroVector normal = aero_guest_load_vector(rdram, plane, 0);
    const float height = aero_dot(normal, aero_guest_load_vector(rdram, car, CAR_POSITION)) +
                         aero_guest_load_f32(rdram, plane, PLANE_DISTANCE);
    return !(height < 0.0f) && !(normal.y * reach < height);
}

static int is_ground_plane(uint8_t* rdram, gpr car, gpr plane) {
    for (int i = 0; i < 4; ++i) {
        const float ground = aero_guest_load_f32(rdram, car, CAR_GROUND_PLANE + i * 4);
        if (ground != aero_guest_load_f32(rdram, plane, i * 4)) return 0;
    }
    return 1;
}

static void copy_words(uint8_t* rdram, gpr target, gpr source, int count) {
    for (int i = 0; i < count; ++i) MEM_W(i * 4, target) = MEM_W(i * 4, source);
}

static float project_down(uint8_t* rdram, recomp_context* ctx, gpr out, gpr plane, gpr car, gpr direction) {
    aero_guest_call(rdram, ctx, PROJECT_ONTO_PLANE, out, plane, ADD32(car, CAR_POSITION), direction);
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
    aero_guest_store_vector(rdram, direction, 0, (AeroVector){0.0f, -reach, 0.0f});
    const gpr zone = MEM_W(CAR_SECTION, car);
    const gpr zone_plane = ADD32(zone, ZONE_GROUND_PLANE);
    copy_words(rdram, ground_plane, zone_plane, 4);
    const float height = project_down(rdram, ctx, ADD32(car, CAR_GROUND_POINT), zone_plane, car, direction);
    aero_guest_store_f32(rdram, car, CAR_GROUND_HEIGHT, height);
    const int searches = aero_race_mode(rdram) == MODE_VERSUS || (MEM_BU(CAR_STATUS, car) & STATUS_OFF_COURSE) == 0;
    const AeroSurfaceRange range = searches ? waypoint_surfaces(rdram, car) : (AeroSurfaceRange){0, 0};
    for (uint32_t index = range.first; index < range.first + range.count; ++index) {
        const gpr plane = surface_plane(index);
        if (!is_below_car(rdram, car, plane, reach) || is_ground_plane(rdram, car, plane)) continue;
        if (!is_inside_triangle(rdram, ctx, EDGE_SIDE, surface_triangle(rdram, index), direction,
                                ADD32(car, CAR_POSITION), 0.0, 1)) continue;
        const float distance = project_down(rdram, ctx, point, plane, car, direction);
        if (!(distance < aero_guest_load_f32(rdram, car, CAR_GROUND_HEIGHT))) continue;
        copy_words(rdram, ADD32(car, CAR_GROUND_POINT), point, 3);
        copy_words(rdram, ground_plane, plane, 4);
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
    } else if (MEM_H(CAR_FLAGS_2, car) < 0) {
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
    MEM_W(0x10, ctx->r29) = MEM_W(axis + 8, car);
    aero_guest_call(rdram, ctx, ROTATE_UNIT_AXIS, out, MEM_W(angle, car), MEM_W(axis, car), MEM_W(axis + 4, car));
}

static void multiply(uint8_t* rdram, recomp_context* ctx, gpr first, gpr second, gpr out) {
    aero_guest_call(rdram, ctx, MULTIPLY_MATRIX, first, second, out, ctx->r7);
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
    static const AeroTurnFields turn = {CAR_TURN_PITCH, CAR_TURN_ROLL, CAR_TURN_YAW};
    static const AeroTurnFields lean = {CAR_LEAN_PITCH, CAR_LEAN_ROLL, CAR_LEAN_YAW};
    const gpr car = ctx->r4;
    const gpr orientation = ADD32(car, CAR_ORIENTATION);
    const gpr body = ADD32(car, CAR_BODY_ORIENTATION);
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    multiply(rdram, ctx, orientation, compose_turn(rdram, ctx, car, turn), orientation);
    multiply(rdram, ctx, orientation, compose_turn(rdram, ctx, car, lean), body);
    aero_guest_call(rdram, ctx, AXES_FROM_MATRIX, ADD32(car, CAR_SIDE_AXIS), orientation, ctx->r6, ctx->r7);
    aero_guest_call(rdram, ctx, AXES_FROM_MATRIX, ADD32(car, CAR_BODY_AXES), body, ctx->r6, ctx->r7);
    ctx->r29 = caller_stack;
}

void aero_place_car_model(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x18 };
    const gpr car = ctx->r4;
    const gpr node = ADD32(car, CAR_NODES);
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    aero_rotate_car(rdram, ctx);
    ctx->r29 = caller_stack;
    for (int axis = 0; axis < 3; ++axis) {
        const float position = (float)((double)aero_guest_load_f32(rdram, car, CAR_POSITION + axis * 4) * 5.0);
        const float scale = aero_guest_load_f32(rdram, node, NODE_SCALE + axis * 4);
        const int32_t row = axis * MATRIX_ROW_SIZE;
        const AeroVector direction = aero_guest_load_vector(rdram, car, CAR_BODY_ORIENTATION + row);
        aero_guest_store_vector(rdram, node, NODE_MATRIX + row, aero_scale_vector(direction, scale));
        aero_guest_store_f32(rdram, node, NODE_MATRIX + row + 12, 0.0f);
        aero_guest_store_f32(rdram, node, NODE_TRANSLATION + axis * 4, position);
        aero_guest_store_f32(rdram, node, NODE_MATRIX + 3 * MATRIX_ROW_SIZE + axis * 4, position);
    }
    aero_guest_store_f32(rdram, node, NODE_MATRIX + 3 * MATRIX_ROW_SIZE + 12, 1.0f);
    MEM_H(NODE_FLAGS, node) = (int16_t)(MEM_HU(NODE_FLAGS, node) | NODE_HAS_MATRIX);
}

static int is_behind_plane(uint8_t* rdram, gpr plane, AeroVector point) {
    return aero_dot(aero_guest_load_vector(rdram, plane, 0), point) +
               aero_guest_load_f32(rdram, plane, PLANE_DISTANCE) < 0.0f;
}

static int32_t branch_plane(uint8_t kind) {
    switch (kind) {
    case ZONE_BRANCH_LEFT:
    case ZONE_MERGE_LEFT: return ZONE_LEFT_PLANE;
    case ZONE_BRANCH_RIGHT:
    case ZONE_MERGE_RIGHT: return ZONE_RIGHT_PLANE;
    default: return 0;
    }
}

void aero_advance_car_waypoint(uint8_t* rdram, recomp_context* ctx) {
    const gpr car = ctx->r4;
    const gpr zone = MEM_W(CAR_SECTION, car);
    const AeroVector position = aero_guest_load_vector(rdram, car, CAR_POSITION);
    const int32_t side_plane = branch_plane(MEM_BU(ZONE_KIND, zone));
    int32_t following = 0;
    if (is_behind_plane(rdram, ADD32(zone, ZONE_NEXT_PLANE), position)) following = ZONE_NEXT;
    else if (is_behind_plane(rdram, ADD32(zone, ZONE_PREVIOUS_PLANE), position)) following = ZONE_PREVIOUS;
    else if (side_plane != 0 && is_behind_plane(rdram, ADD32(zone, side_plane), position)) following = ZONE_BRANCH;
    if (following != 0) MEM_H(CAR_WAYPOINT_INDEX, car) = MEM_H(following, zone);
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

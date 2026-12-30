#include "aero_car_state.h"

enum {
    STORED_CORNER_SIZE = 0x10,

    WALL_LIMIT = 4,
};

static float load(uint8_t* rdram, gpr base, int32_t offset) {
    return aero_guest_load_f32(rdram, base, offset);
}

static void store(uint8_t* rdram, gpr base, int32_t offset, float value) {
    aero_guest_store_f32(rdram, base, offset, value);
}

static float inverse(float length) {
    return (float)(1.0 / (double)length);
}

static float plane_distance(uint8_t* rdram, gpr plane, gpr point) {
    const AeroPlane value = aero_load_plane(rdram, plane);
    const AeroVector position = aero_load_vector(rdram, point);
    return value.distance + value.normal.x * position.x + value.normal.y * position.y + value.normal.z * position.z;
}

static int32_t impact_level(float speed) {
    if (speed < 28.0f) return CONTACT_LIGHT;
    if (speed < 50.0f) return CONTACT_MEDIUM;
    if (speed < 140.0f) return CONTACT_HARD;
    return CONTACT_SEVERE;
}

void aero_impact_level(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    ctx->r2 = impact_level(ctx->f12.fl);
}

static AeroPlane edge_plane(AeroVector from, AeroVector to, AeroVector direction) {
    AeroVector normal = aero_cross(aero_subtract_vectors(to, from), direction);
    const float length = aero_vector_length(normal);
    if (length != 0.0f) normal = aero_scale_vector(normal, inverse(length));
    return (AeroPlane){normal, -aero_dot(from, normal)};
}

void aero_make_edge_plane(uint8_t* rdram, recomp_context* ctx) {
    aero_store_plane(rdram, ctx->r4, edge_plane(aero_load_vector(rdram, ctx->r5),
                                                aero_load_vector(rdram, ctx->r6),
                                                aero_load_vector(rdram, ctx->r7)));
}

static AeroPlane normalized_plane(AeroPlane plane) {
    const float scale = inverse(aero_vector_length(plane.normal));
    return (AeroPlane){aero_scale_vector(plane.normal, scale), plane.distance * scale};
}

static AeroPlane sum_of_planes(AeroPlane first, AeroPlane second) {
    return normalized_plane((AeroPlane){aero_add_vectors(first.normal, second.normal),
                                        first.distance + second.distance});
}

static AeroPlane difference_of_planes(AeroPlane first, AeroPlane second) {
    return normalized_plane((AeroPlane){aero_subtract_vectors(second.normal, first.normal),
                                        second.distance - first.distance});
}

void aero_add_planes(uint8_t* rdram, recomp_context* ctx) {
    aero_store_plane(rdram, ctx->r4, sum_of_planes(aero_load_plane(rdram, ctx->r5), aero_load_plane(rdram, ctx->r6)));
}

void aero_subtract_planes(uint8_t* rdram, recomp_context* ctx) {
    aero_store_plane(rdram, ctx->r4,
                     difference_of_planes(aero_load_plane(rdram, ctx->r5), aero_load_plane(rdram, ctx->r6)));
}

typedef enum { SIDE_EDGE, SIDE_BETWEEN_EDGES, SIDE_OVER_SURFACE } SideKind;
typedef struct { SideKind kind; uint8_t first, second; } Side;

static gpr side_plane(int32_t index) {
    return ADD32(SIDE_PLANES, index * PLANE_SIZE);
}

static gpr stored_corner(int32_t index) {
    return ADD32(CORNERS, index * STORED_CORNER_SIZE);
}

static void store_corner(uint8_t* rdram, gpr triangle, int32_t index) {
    const gpr corner = ADD32(triangle, index * TRIANGLE_CORNER_SIZE);
    for (int32_t axis = 0; axis < 3; ++axis) {
        STORE_ELEMENT_F32(stored_corner(index), axis, (float)ELEMENT_H(corner, axis));
    }
}

static AeroPlane make_side_plane(uint8_t* rdram, const Side* side) {
    if (side->kind == SIDE_EDGE) {
        return edge_plane(aero_load_vector(rdram, stored_corner(side->first)),
                          aero_load_vector(rdram, stored_corner(side->second)),
                          aero_load_vector(rdram, MOVE_DIRECTION));
    }
    const AeroPlane first = aero_load_plane(rdram, side_plane(side->first));
    const AeroPlane second = aero_load_plane(rdram, side_plane(side->second));
    return side->kind == SIDE_BETWEEN_EDGES ? sum_of_planes(first, second) : difference_of_planes(first, second);
}

static int is_inside_triangle(uint8_t* rdram, gpr triangle, float radius) {
    enum { SIDE_COUNT = 12 };
    static const Side k_sides[SIDE_COUNT] = {
        {SIDE_EDGE, 0, 1},          {SIDE_EDGE, 1, 2},          {SIDE_EDGE, 2, 0},
        {SIDE_BETWEEN_EDGES, 1, 2}, {SIDE_BETWEEN_EDGES, 2, 3}, {SIDE_BETWEEN_EDGES, 3, 1},
        {SIDE_OVER_SURFACE, 0, 1},  {SIDE_OVER_SURFACE, 0, 2},  {SIDE_OVER_SURFACE, 0, 3},
        {SIDE_OVER_SURFACE, 0, 4},  {SIDE_OVER_SURFACE, 0, 5},  {SIDE_OVER_SURFACE, 0, 6},
    };
    store_corner(rdram, triangle, 0);
    for (int32_t i = 0; i < SIDE_COUNT; ++i) {
        const gpr plane = side_plane(i + 1);
        if (k_sides[i].kind == SIDE_EDGE && k_sides[i].second != 0) store_corner(rdram, triangle, k_sides[i].second);
        aero_store_plane(rdram, plane, make_side_plane(rdram, &k_sides[i]));
        const float distance = plane_distance(rdram, plane, END_POSITION);
        STORE_ELEMENT_F32(SIDE_DISTANCES, i + 1, distance);
        if (distance < -radius) return 0;
    }
    return 1;
}

static float start_move(uint8_t* rdram, gpr motion) {
    for (int32_t axis = 0; axis < VECTOR_SIZE; axis += 4) store(rdram, MOVE_DIRECTION, axis, load(rdram, motion, axis));
    const AeroVector direction = aero_load_vector(rdram, MOVE_DIRECTION);
    const float length = aero_vector_length(direction);
    STORE_GLOBAL_F32(MOTION_LENGTH, length);
    if (length != 0.0f) {
        aero_store_vector(rdram, MOVE_DIRECTION, aero_scale_vector(direction, inverse(length)));
    }
    return length;
}

static float approach_surface(uint8_t* rdram, uint32_t index) {
    AeroPlane surface = aero_load_plane(rdram, ADD32(SURFACE_PLANES, index * PLANE_SIZE));
    surface.distance = (float)((double)surface.distance * 10.0);
    aero_store_plane(rdram, side_plane(0), surface);
    const float approach = aero_dot(aero_load_vector(rdram, MOVE_DIRECTION), surface.normal);
    STORE_GLOBAL_F32(APPROACH_SPEED, approach);
    return approach;
}

static int does_sphere_hit(uint8_t* rdram, uint32_t index, gpr start, gpr motion, float radius) {
    const gpr triangle = ADD32(MEM_W(COURSE_TABLE_TRIANGLES, GLOBAL_W(COURSE_TABLES)), index * TRIANGLE_SIZE);
    if (start_move(rdram, motion) == 0.0f) return 0;
    const float approach = approach_surface(rdram, index);
    if (0.0f <= approach) return 0;

    STORE_ELEMENT_F32(SIDE_DISTANCES, 0, -approach * radius);
    for (int32_t axis = 0; axis < VECTOR_SIZE; axis += 4) {
        store(rdram, END_POSITION, axis, load(rdram, start, axis) + load(rdram, motion, axis));
    }
    const float end_distance = plane_distance(rdram, side_plane(0), END_POSITION);
    STORE_GLOBAL_F32(END_DISTANCE, end_distance);
    if (radius < end_distance) return 0;
    const float start_distance = plane_distance(rdram, side_plane(0), start);
    STORE_GLOBAL_F32(START_DISTANCE, start_distance);
    if (start_distance <= radius) return 0;
    return is_inside_triangle(rdram, triangle, radius);
}

void aero_does_sphere_hit_triangle(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = does_sphere_hit(rdram, (uint32_t)ctx->r4, ctx->r5, ctx->r6, aero_word_to_float(ctx->r7));
}

static void store_car_motion(uint8_t* rdram, gpr car) {
    const float step_seconds = 1.0f / aero_sim_rate();
    for (int32_t axis = 0; axis < VECTOR_SIZE; axis += 4) {
        const float step = load(rdram, car, CAR_VELOCITY + axis) * step_seconds;
        store(rdram, CAR_MOTION, axis, (float)((double)step * 10.0));
    }
}

static int is_car_moving(uint8_t* rdram) {
    return aero_vector_length(aero_load_vector(rdram, CAR_MOTION)) != 0.0f;
}

static AeroVector push_off_triangle(uint8_t* rdram, recomp_context* ctx, gpr car, uint32_t index, AeroVector end,
                                    float radius) {
    const double clearance = 1.0 + 0.01 / aero_sim_step.count;
    const gpr plane = ADD32(SURFACE_PLANES, index * PLANE_SIZE);
    const gpr normal = ADD32(car, CAR_WALL_NORMAL);
    for (int32_t axis = 0; axis < VECTOR_SIZE; axis += 4) {
        aero_add_to_field(rdram, normal, axis, load(rdram, plane, axis));
    }
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_normalize_vector), normal, ctx->r5, ctx->r6, ctx->r7);
    const float depth = (float)((double)radius * clearance - (double)GLOBAL_F32(END_DISTANCE));
    return aero_add_vectors(end, aero_scale_vector(aero_load_vector(rdram, plane), depth));
}

static void bounce_car(uint8_t* rdram, gpr car) {
    for (int32_t axis = 0; axis < VECTOR_SIZE; axis += 4) {
        store(rdram, car, CAR_VELOCITY + axis,
              (float)((double)(load(rdram, CAR_MOTION, axis) * aero_sim_rate()) * 0.1));
    }
}

static int32_t classify_impact(uint8_t* rdram, gpr car) {
    const float facing = aero_dot(aero_guest_load_vector(rdram, car, CAR_BODY_UP_AXIS),
                                  aero_guest_load_vector(rdram, car, CAR_WALL_NORMAL));
    const double level = aero_is_car_in_tube(rdram, car) ? -0.087155742 : 0.707106781;
    if (!((double)facing < level)) return CONTACT_UNDERSIDE;
    MEM_B(CAR_BOOST_TIMER, car) = 0;
    return impact_level(load(rdram, car, CAR_IMPACT_SPEED));
}

static AeroVector bounds_center(uint8_t* rdram, gpr car) {
    const double units = 10.0;
    const AeroVector center = aero_guest_load_vector(rdram, car, CAR_BOUNDING_SPHERE);
    return (AeroVector){(float)((double)center.x * units), (float)((double)center.y * units),
                        (float)((double)center.z * units)};
}

static int32_t hit_section_walls(uint8_t* rdram, recomp_context* ctx, gpr car, gpr start, float radius) {
    enum { PASS_LIMIT = 11 };
    const gpr section = ADD32(MEM_W(COURSE_TABLE_TRIANGLE_RANGES, GLOBAL_W(COURSE_TABLES)),
                              MEM_HU(CAR_WAYPOINT, car) * TRIANGLE_RANGE_SIZE);
    const AeroVector origin = aero_load_vector(rdram, start);
    AeroVector end = aero_add_vectors(origin, aero_load_vector(rdram, CAR_MOTION));
    int32_t hits = 0;
    int is_moving = 1;
    int is_clear = 0;
    for (int32_t pass = 0; pass < PASS_LIMIT && !is_clear; ++pass) {
        is_clear = 1;
        for (int32_t i = 0; i < MEM_HU(TRIANGLE_RANGE_COUNT, section) && is_moving; ++i) {
            const uint32_t index = (uint32_t)(MEM_HU(TRIANGLE_RANGE_FIRST, section) + i);
            GLOBAL_W(TRIANGLE_INDEX) = (int32_t)index;
            if (!does_sphere_hit(rdram, index, start, CAR_MOTION, radius)) continue;
            POINTEE_W(ELEMENT_ADDRESS_W(HIT_TRIANGLES, hits)) = GLOBAL_W(TRIANGLE_INDEX);
            ++hits;
            is_clear = 0;
            end = push_off_triangle(rdram, ctx, car, index, end, radius);
            aero_store_vector(rdram, CAR_MOTION, aero_subtract_vectors(end, origin));
            is_moving = is_car_moving(rdram);
        }
        is_moving = 1;
    }
    return hits;
}

static int32_t collide_with_walls(uint8_t* rdram, recomp_context* ctx, gpr car) {
    enum { START = 0xC8 };
    if ((MEM_W(CAR_STATUS, car) & CAR_UPDATE_IN_WORD(CAR_UPDATE_NO_WALLS)) != 0) return CONTACT_NONE;
    aero_guest_store_vector(rdram, car, CAR_WALL_NORMAL, (AeroVector){0.0f, 0.0f, 0.0f});
    store_car_motion(rdram, car);
    if (!is_car_moving(rdram)) return CONTACT_NONE;

    const gpr start = ADD32(ctx->r29, START);
    aero_store_vector(rdram, start, bounds_center(rdram, car));
    const float radius = (float)((double)load(rdram, car, CAR_BOUNDS_RADIUS) * 10.0);
    const int32_t hits = hit_section_walls(rdram, ctx, car, start, radius);
    if (hits == 0) return CONTACT_NONE;
    GLOBAL_W(HIT_COUNT) = hits;
    bounce_car(rdram, car);
    return classify_impact(rdram, car);
}

void aero_collide_with_walls(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0xE8 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    ctx->r2 = collide_with_walls(rdram, ctx, ctx->r4);
    ctx->r29 = caller_stack;
}

typedef struct { AeroVector center; float radius; } Sphere;

static float height_above_plane(uint8_t* rdram, gpr plane, AeroVector position) {
    const AeroPlane value = aero_load_plane(rdram, plane);
    return aero_dot(value.normal, position) + value.distance;
}

static float required_height(uint8_t* rdram, gpr plane, Sphere sphere) {
    if (aero_sim_step.count == 1) return sphere.radius;
    const float height = height_above_plane(rdram, plane, sphere.center);
    if (!(height < sphere.radius)) return sphere.radius;
    return height + aero_sim_amount(sphere.radius - height);
}

static int keep_above_plane(uint8_t* rdram, gpr plane, Sphere sphere, gpr velocity, float* height) {
    const float step_rate = aero_sim_rate();
    const double clearance = 0.01 / aero_sim_step.count;
    const float required = required_height(rdram, plane, sphere);
    const AeroVector speed = aero_load_vector(rdram, velocity);
    const AeroVector step = {speed.x / step_rate, speed.y / step_rate, speed.z / step_rate};
    AeroVector position = aero_add_vectors(sphere.center, step);
    *height = height_above_plane(rdram, plane, position);
    if (!(*height < required)) return 0;

    const float depth = (float)((double)(required - *height) + clearance);
    const AeroVector normal = aero_load_vector(rdram, plane);
    position = aero_add_vectors(position, aero_scale_vector(normal, depth));
    aero_store_vector(rdram, velocity, aero_scale_vector(aero_subtract_vectors(position, sphere.center), step_rate));
    *height = height_above_plane(rdram, plane, position);
    return 1;
}

void aero_keep_above_plane(uint8_t* rdram, recomp_context* ctx) {
    const gpr height_out = ctx->r7;
    const Sphere sphere = {aero_load_vector(rdram, ctx->r5), load(rdram, ctx->r5, PLANE_DISTANCE)};
    float height;
    ctx->r2 = keep_above_plane(rdram, ctx->r4, sphere, ctx->r6, &height);
    if (height_out != 0) STORE_POINTEE_F32(height_out, height);
}

static void add_boundary_normal(uint8_t* rdram, gpr car, gpr plane) {
    const gpr normal = ADD32(car, CAR_BOUNDARY_NORMAL);
    for (int32_t axis = 0; axis < VECTOR_SIZE; axis += 4) {
        aero_add_to_field(rdram, normal, axis, load(rdram, plane, axis));
    }
    for (int32_t axis = 0; axis < VECTOR_SIZE; axis += 4) {
        const float length = aero_vector_length(aero_load_vector(rdram, normal));
        store(rdram, normal, axis, load(rdram, normal, axis) / length);
    }
}

static const uint8_t* waypoint_walls(uint8_t kind) {
    static const uint8_t k_open[WALL_LIMIT] = {WAYPOINT_WALL_1, WAYPOINT_WALL_2, WAYPOINT_CEILING};
    static const uint8_t k_ceiling_junction[WALL_LIMIT] = {WAYPOINT_WALL_1, WAYPOINT_WALL_2, WAYPOINT_WALL_3,
                                                                 WAYPOINT_WALL_4};
    static const uint8_t k_wall_junction[WALL_LIMIT] = {WAYPOINT_WALL_2, WAYPOINT_WALL_3, WAYPOINT_WALL_4,
                                                                 WAYPOINT_CEILING};
    if (kind == WAYPOINT_KIND_CEILING_FORK || kind == WAYPOINT_KIND_CEILING_MERGE) return k_ceiling_junction;
    if (kind == WAYPOINT_KIND_WALL_FORK || kind == WAYPOINT_KIND_WALL_MERGE) return k_wall_junction;
    return k_open;
}

static int stay_inside_section(uint8_t* rdram, gpr car) {
    const gpr velocity = ADD32(car, CAR_VELOCITY);
    const float radius = (float)((double)load(rdram, car, CAR_BOUNDS_RADIUS) * 0.5);
    const Sphere sphere = {aero_guest_load_vector(rdram, car, CAR_BOUNDING_SPHERE), radius};
    float height;
    aero_guest_store_vector(rdram, car, CAR_BOUNDARY_NORMAL, (AeroVector){0.0f, 0.0f, 0.0f});
    keep_above_plane(rdram, ADD32(MEM_W(CAR_WAYPOINT_RECORD, car), WAYPOINT_FLOOR), sphere, velocity, &height);

    const uint8_t* walls = waypoint_walls(MEM_BU(WAYPOINT_KIND, MEM_W(CAR_WAYPOINT_RECORD, car)));
    int is_touching = 0;
    for (int32_t i = 0; i < WALL_LIMIT && walls[i] != 0; ++i) {
        const gpr plane = ADD32(MEM_W(CAR_WAYPOINT_RECORD, car), walls[i]);
        if (!keep_above_plane(rdram, plane, sphere, velocity, &height)) continue;
        add_boundary_normal(rdram, car, plane);
        is_touching = 1;
    }
    return is_touching;
}

void aero_stay_inside_section(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = stay_inside_section(rdram, ctx->r4);
}

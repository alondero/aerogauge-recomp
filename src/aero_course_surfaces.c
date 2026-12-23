#include "aero_guest_math.h"

#define SURFACE_PLANES AERO_GUEST(0x8010CAD0u, 0x80109BC0u)

enum {
    TRIANGLE_SIZE = 0x12,
    PLANE_SIZE = 0x10,
    PLANE_DISTANCE = 0x0C,
    PLANE_LIMIT = 13000,
};

static AeroVector subtract(AeroVector a, AeroVector b) {
    return (AeroVector){a.x - b.x, a.y - b.y, a.z - b.z};
}

static AeroVector scale(AeroVector a, float factor) {
    return (AeroVector){a.x * factor, a.y * factor, a.z * factor};
}

static float dot(AeroVector a, AeroVector b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

static AeroVector cross(AeroVector a, AeroVector b) {
    return (AeroVector){a.y * b.z - b.y * a.z, a.z * b.x - b.z * a.x, a.x * b.y - b.x * a.y};
}

static float length(AeroVector a) {
    return sqrtf(dot(a, a));
}

void aero_project_onto_plane(uint8_t* rdram, recomp_context* ctx) {
    const gpr out = ctx->r4;
    const gpr plane = ctx->r5;
    const gpr origin = ctx->r6;
    const gpr direction = ctx->r7;
    const AeroVector normal = aero_guest_load_vector(rdram, plane, 0);
    const float approach = dot(normal, aero_guest_load_vector(rdram, direction, 0));
    if (approach == 0.0f) {
        ctx->f0.fl = -1.0f;
        return;
    }
    const float height = dot(normal, aero_guest_load_vector(rdram, origin, 0)) +
                         aero_guest_load_f32(rdram, plane, PLANE_DISTANCE);
    const float travel = -height / approach;
    for (int axis = 0; axis < 12; axis += 4) {
        aero_guest_store_f32(rdram, out, axis, aero_guest_load_f32(rdram, origin, axis) +
                                                   aero_guest_load_f32(rdram, direction, axis) * travel);
    }
    ctx->f0.fl = length(subtract(aero_guest_load_vector(rdram, out, 0), aero_guest_load_vector(rdram, origin, 0)));
}

typedef struct {
    AeroVector start, outward, point;
} EdgeTest;

static EdgeTest edge_arguments(uint8_t* rdram, recomp_context* ctx) {
    const AeroVector start = aero_guest_load_vector(rdram, ctx->r4, 0);
    const AeroVector end = aero_guest_load_vector(rdram, ctx->r5, 0);
    const AeroVector normal = aero_guest_load_vector(rdram, ctx->r6, 0);
    return (EdgeTest){start, cross(subtract(end, start), normal), aero_guest_load_vector(rdram, ctx->r7, 0)};
}

void aero_edge_distance(uint8_t* rdram, recomp_context* ctx) {
    EdgeTest test = edge_arguments(rdram, ctx);
    const float size = length(test.outward);
    if (size != 0.0f) test.outward = scale(test.outward, 1.0f / size);
    ctx->f0.fl = dot(test.outward, subtract(test.point, test.start));
}

void aero_edge_side(uint8_t* rdram, recomp_context* ctx) {
    const EdgeTest test = edge_arguments(rdram, ctx);
    ctx->f0.fl = dot(test.outward, subtract(test.point, test.start));
}

static void store_plane(uint8_t* rdram, gpr plane, const AeroVector corners[3]) {
    const AeroVector first = subtract(corners[1], corners[0]);
    const AeroVector second = subtract(corners[2], corners[1]);
    AeroVector normal = cross(first, second);
    const float size = length(normal);
    if (size == 0.0f) return;
    normal = scale(normal, (float)(1.0 / (double)size));
    aero_guest_store_vector(rdram, plane, 0, normal);
    aero_guest_store_f32(rdram, plane, PLANE_DISTANCE, -dot(normal, corners[0]));
}

void aero_plane_from_triangle(uint8_t* rdram, recomp_context* ctx) {
    const AeroVector corners[] = {
        {aero_word_to_float(ctx->r5), aero_word_to_float(ctx->r6), aero_word_to_float(ctx->r7)},
        aero_guest_load_vector(rdram, ctx->r29, 0x10),
        aero_guest_load_vector(rdram, ctx->r29, 0x1C),
    };
    store_plane(rdram, ctx->r4, corners);
    ctx->r2 = 0;
}

static AeroVector load_corner(uint8_t* rdram, gpr corner) {
    return (AeroVector){(float)(MEM_H(0, corner) * 0.1), (float)(MEM_H(2, corner) * 0.1),
                        (float)(MEM_H(4, corner) * 0.1)};
}

void aero_build_surface_planes(uint8_t* rdram, recomp_context* ctx) {
    gpr triangle = ctx->r4;
    for (int32_t index = 0;; ++index, triangle = ADD32(triangle, TRIANGLE_SIZE)) {
        AeroVector corners[3];
        for (int i = 0; i < 3; ++i) corners[i] = load_corner(rdram, ADD32(triangle, i * 6));
        if (length(corners[0]) == 0.0f && length(corners[1]) == 0.0f && length(corners[2]) == 0.0f) break;
        if (index < PLANE_LIMIT) store_plane(rdram, ADD32(SURFACE_PLANES, index * PLANE_SIZE), corners);
    }
    ctx->r2 = 0;
}

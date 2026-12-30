#include "aero_camera_effects.h"
#include "aero_car_layout.h"
#include "aero_guest_math.h"

int aero_force_full_lod_enabled(void);

recomp_func_t aero_normalize_vector, aero_approach_in_steps, aero_update_node_matrix_5;

enum {
    PART_COUNT = 31,
    CRAFT_RANGE_SIZE = 2,
    CRAFT_FIRST_PART = 0,
    CRAFT_PART_COUNT = 1,
    CRAFT_PALETTES_SIZE = 24,

    PART_SIZE = 12,
    PART_ROTATION = 6,
    PART_ROTATION_Z = PART_ROTATION + 4,
    PART_VALUES = 6,
    DOUBLE_SIZE = 8,
    LEFT_FLAP = 1,
    RIGHT_FLAP = 2,

    FORMAT_CI8 = 3,

    SYSTEM_MEMORY_SIZE = 0x400,
    CAR_MEMORY_SIZE = 0x700000,
};

#define NODE_ROTATION_Z     (NODE_ROTATION + VECTOR_Z)
#define CAR_RENDER_POSITION (CAR_NODES + NODE_POSITION)
#define CAMERA_NODES        (RACE_CAMERA_SCENE + SCENE_CAMERA_NODES)
#define LOWEST_CAR_ADDRESS  ((uint32_t)RDRAM_SEGMENT + SYSTEM_MEMORY_SIZE)
#define CAR_MEMORY_END      ((uint32_t)RDRAM_SEGMENT + CAR_MEMORY_SIZE)

static float read_float(uint8_t* rdram, gpr base, unsigned offset) {
    return aero_guest_load_f32(rdram, base, offset);
}

static void write_float(uint8_t* rdram, gpr base, unsigned offset, float value) {
    aero_guest_store_f32(rdram, base, offset, value);
}

static double flap_angle(uint8_t* rdram, int index) {
    return aero_guest_load_f64(rdram, FLAP_ANGLES, index * DOUBLE_SIZE);
}

static int distant_mode(uint8_t* rdram) {
    return MEM_B(SETUP_MODE, RACE_SETUP) == RACE_MODE_VERSUS;
}

static int use_distant_detail(uint8_t* rdram, gpr car, int force_full) {
    return !force_full && ((MEM_BU(CAR_STATUS, car) & CAR_STATUS_DISTANT_DETAIL) || distant_mode(rdram));
}

static void set_distant_detail(uint8_t* rdram, gpr car, int distant) {
    const unsigned old_status = MEM_BU(CAR_STATUS, car);
    const unsigned status = (old_status & ~CAR_STATUS_DISTANT_DETAIL) | (distant ? CAR_STATUS_DISTANT_DETAIL : 0);
    if (status != old_status) {
        MEM_BU(CAR_STATUS, car) = status;
        MEM_BU(CAR_UPDATE_FLAGS, car) |= CAR_UPDATE_REBUILD_MODEL;
    }
}

static float normalize(uint8_t* rdram, recomp_context* ctx, gpr vector) {
    ctx->r4 = vector;
    aero_normalize_vector(rdram, ctx);
    return ctx->f0.fl;
}

void aero_update_car_visibility(uint8_t* rdram, recomp_context* ctx) {
    const gpr camera = ctx->r4;
    const gpr car_count = ADD32(RACE_STATE, RACE_CAR_COUNT);
    if (!POINTEE_BU(car_count)) return;

    const int force_full = aero_force_full_lod_enabled();
    const float far_distance = GLOBAL_F32(CAR_DRAW_DISTANCE);
    const gpr stack = ctx->r29;
    ctx->r29 = SUB32(stack, AERO_BRANCH(0xA8, 0xA0));
    const gpr to_car = ADD32(ctx->r29, AERO_BRANCH(0x90, 0x88));
    const gpr forward = SUB32(to_car, VECTOR_SIZE);
    gpr car = CARS;

    for (unsigned i = 0; i < POINTEE_BU(car_count); ++i, car = ADD32(car, CAR_STRIDE)) {
        for (unsigned axis = 0; axis < VECTOR_SIZE; axis += 4) {
            write_float(rdram, to_car, axis,
                read_float(rdram, car, CAR_RENDER_POSITION + axis) -
                read_float(rdram, camera, RACE_CAMERA_SCENE + SCENE_CAMERA_EYE + axis));
        }
        const float distance = normalize(rdram, ctx, to_car);
        for (unsigned axis = 0; axis < VECTOR_SIZE; axis += 4) {
            write_float(rdram, forward, axis,
                read_float(rdram, camera, RACE_CAMERA_SCENE + SCENE_CAMERA_TARGET + axis) -
                read_float(rdram, camera, RACE_CAMERA_SCENE + SCENE_CAMERA_EYE + axis));
        }
        normalize(rdram, ctx, forward);
        int culled = (!force_full && far_distance < distance) || distance < 10.0f;
        if (!culled) {
            const float dot = (POINTEE_F32(to_car) * POINTEE_F32(forward) +
                               read_float(rdram, to_car, VECTOR_Y) * read_float(rdram, forward, VECTOR_Y)) +
                               read_float(rdram, to_car, VECTOR_Z) * read_float(rdram, forward, VECTOR_Z);
            culled = dot < aero_camera_cull_cosine();
        }
        gpr primary_node = 0;
        if (culled) {
            MEM_BU(CAR_STATUS, car) |= (AERO_IS_JP && MEM_W(RACE_CAMERA_CAR, camera) == (int32_t)car)
                ? CAR_STATUS_OWN_CAMERA_CULLED : CAR_STATUS_CULLED;
        } else {
            MEM_BU(CAR_STATUS, car) &= ~(AERO_IS_JP ? CAR_STATUS_CULLED | CAR_STATUS_OWN_CAMERA_CULLED
                                                      : CAR_STATUS_CULLED);
            if (!distant_mode(rdram)) {
                set_distant_detail(rdram, car, !force_full && 150.0f < distance);
            }
            primary_node = ADD32(car, CAR_NODES);
        }

        MEM_W(FIELD_ELEMENT_W(CAMERA_NODES, MEM_BU(CAR_CAMERA_NODE, car)), camera) = (int32_t)primary_node;
        if (!AERO_IS_JP) {
            const unsigned index = (uint32_t)ELEMENT_W(SECOND_NODE_SLOTS, i);
            MEM_W(FIELD_ELEMENT_W(CAMERA_NODES, index), camera) =
                culled ? 0 : (int32_t)ADD32(car, CAR_DAMAGE_NODES);
        }
    }
    ctx->r29 = stack;
}

void aero_rebuild_car_model(uint8_t* rdram, recomp_context* ctx) {
    const uint32_t address = (uint32_t)ctx->r4;
    if ((address & 3) || address < LOWEST_CAR_ADDRESS ||
        address > CAR_MEMORY_END - (uint32_t)CAR_STRIDE) return;

    const gpr car = (gpr)(int32_t)address;
    const unsigned craft = MEM_BU(CAR_CRAFT, car);
    if (craft >= CRAFT_COUNT) return;
    const gpr craft_parts = CRAFT_PART_RANGES;
    const unsigned first_part = MEM_BU(craft * CRAFT_RANGE_SIZE + CRAFT_FIRST_PART, craft_parts);
    const unsigned part_count = MEM_BU(craft * CRAFT_RANGE_SIZE + CRAFT_PART_COUNT, craft_parts);
    if (first_part >= PART_COUNT || part_count > PART_COUNT - first_part) return;

    const int force_full = aero_force_full_lod_enabled();
    if (force_full) set_distant_detail(rdram, car, 0);
    const int distant = use_distant_detail(rdram, car, force_full);
    const gpr meshes = distant ? DISTANT_MODEL_PART_LISTS : MODEL_PART_LISTS;
    const gpr transforms = distant ? DISTANT_MODEL_PARTS : MODEL_PARTS;
    const gpr palettes = distant ? DISTANT_MODEL_PALETTES : MODEL_PALETTES;
    const gpr root = ADD32(car, CAR_NODES);
    if (!(MEM_BU(CAR_UPDATE_FLAGS, car) & CAR_UPDATE_REBUILD_MODEL) &&
        (!part_count || MEM_W(NODE_DISPLAY_LISTS, root) == ELEMENT_W(meshes, first_part))) return;

    for (unsigned i = 0; i < part_count; ++i) {
        const unsigned part = first_part + i;
        const gpr node = ADD32(root, i * NODE_SIZE);
        for (unsigned value = 0; value < PART_VALUES; ++value) {
            write_float(rdram, node, FIELD_ELEMENT_W(NODE_POSITION, value),
                        (float)MEM_H(FIELD_ELEMENT_H(part * PART_SIZE, value), transforms));
        }
        MEM_W(NODE_DISPLAY_LISTS, node) = ELEMENT_W(meshes, part);
        if (i == 0) {
            MEM_W(NODE_IMAGE, node) = 0;
            MEM_W(NODE_IMAGE_FORMAT, node) = FORMAT_CI8;
            MEM_H(NODE_IMAGE_WIDTH, node) = 0;
            MEM_H(NODE_IMAGE_HEIGHT, node) = 0;
            const int paint = MEM_B(CAR_PAINT, car);
            MEM_W(NODE_PALETTE, node) = MEM_W(FIELD_ELEMENT_W((int)craft * CRAFT_PALETTES_SIZE, paint), palettes);
            MEM_W(NODE_PALETTE_MODE, node) = 1;
            MEM_BU(NODE_WRAP_S, node) = 0;
            MEM_BU(NODE_WRAP_T, node) = 0;
        }
    }
    MEM_BU(CAR_UPDATE_FLAGS, car) &= ~CAR_UPDATE_REBUILD_MODEL;
}

void aero_update_car_animation(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x18, STEPS = 5 };
    const gpr car = ctx->r4;
    const gpr stack = ctx->r29;
    ctx->r29 = SUB32(stack, FRAME);
    ctx->r4 = ADD32(car, CAR_FLAP_STEER);
    ctx->r5 = (gpr)MEM_W(CAR_STEER, car);
    ctx->r6 = STEPS;
    aero_approach_in_steps(rdram, ctx);

    const unsigned craft = MEM_BU(CAR_CRAFT, car);
    const float amount = -read_float(rdram, car, CAR_FLAP_STEER) / 20.0f;
    const unsigned first = CAR_NODES + LEFT_FLAP * NODE_SIZE + NODE_ROTATION_Z;
    const unsigned second = first + NODE_SIZE;
    switch (craft) {
    case 0:
        write_float(rdram, car, first, -amount * 45.0f);
        break;
    case 1: {
        const int distant = use_distant_detail(rdram, car, aero_force_full_lod_enabled());
        const gpr transforms = distant ? DISTANT_MODEL_PARTS : MODEL_PARTS;
        if (amount > 0.0f) {
            write_float(rdram, car, first,
                        (float)(MEM_H(LEFT_FLAP * PART_SIZE + PART_ROTATION_Z, transforms) +
                                amount * flap_angle(rdram, 0)));
        } else if (amount < 0.0f) {
            write_float(rdram, car, second,
                        (float)(MEM_H(RIGHT_FLAP * PART_SIZE + PART_ROTATION_Z, transforms) +
                                amount * flap_angle(rdram, 1)));
        }
        break;
    }
    case 2:
        if (amount > 0.0f) {
            write_float(rdram, car, first, (float)(amount * flap_angle(rdram, 2)));
        } else if (amount < 0.0f) {
            write_float(rdram, car, second, (float)(amount * flap_angle(rdram, 3)));
        }
        break;
    case 3:
        if (amount > 0.0f) {
            write_float(rdram, car, first, (float)(amount * flap_angle(rdram, 4)));
            write_float(rdram, car, second, (float)(amount * 25.0));
        } else if (amount < 0.0f) {
            write_float(rdram, car, first + 2 * NODE_SIZE,
                        (float)(amount * flap_angle(rdram, 5)));
            write_float(rdram, car, second + 2 * NODE_SIZE, (float)(amount * 25.0));
        }
        break;
    case 4:
        if (amount > 0.0f) write_float(rdram, car, first, (float)(amount * 15.0));
        if (amount < 0.0f) write_float(rdram, car, second, (float)(amount * 15.0));
        break;
    case 5: case 6: case 7: case 8: case 9:
        if (amount > 0.0f) write_float(rdram, car, first, amount * 40.0f);
        if (amount < 0.0f) write_float(rdram, car, second, amount * 40.0f);
        break;
    }

    const unsigned matrix_count = craft == 3 ? 4 : 2;
    for (unsigned i = 0; i < matrix_count; ++i) {
        ctx->r4 = ADD32(car, CAR_NODES + (LEFT_FLAP + i) * NODE_SIZE);
        aero_update_node_matrix_5(rdram, ctx);
    }
    ctx->r29 = stack;
}

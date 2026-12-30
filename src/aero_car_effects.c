#include "aero_car_layout.h"
#include "aero_game_random.h"
#include "aero_guest_math.h"

enum {
    FORMAT_I8 = 8,
    WRAP_CLAMP = 2,

    FLAME_COUNT = 4,
    NOZZLE_COUNT = 2,
    RING_COUNT = 3,
    SPARK_COUNT = 5,
    SPRAY_COUNT = 8,
    DAMAGE_COUNT = 3,
};

typedef struct {
    uint8_t red, green, blue, alpha;
} Color;

typedef struct {
    uint32_t image;
    int16_t width, height;
} Texture;

static gpr car_part(gpr car, int32_t offset) {
    return ADD32(car, offset);
}

static gpr node_at(gpr car, int32_t first, int32_t index) {
    return ADD32(car_part(car, first), index * NODE_SIZE);
}

static gpr particle_at(gpr car, int32_t first, int32_t index) {
    return ADD32(car_part(car, first), index * PARTICLE_SIZE);
}

static AeroVector add(AeroVector a, AeroVector b) {
    return (AeroVector){a.x + b.x, a.y + b.y, a.z + b.z};
}

static AeroVector subtract(AeroVector a, AeroVector b) {
    return (AeroVector){a.x - b.x, a.y - b.y, a.z - b.z};
}

static AeroVector scale(AeroVector a, float factor) {
    return (AeroVector){a.x * factor, a.y * factor, a.z * factor};
}

static float widen_scale(float value, double factor) {
    return (float)((double)value * factor);
}

static float add_scaled(float base, float value, double factor) {
    return (float)((double)base + (double)value * factor);
}

static int32_t whole(float value) {
    return aero_japan ? (int32_t)(int64_t)value : (int32_t)value;
}

static float to_degrees(float radians) {
    return (float)((double)radians * 57.29577951308232);
}

static uint32_t race_frame(uint8_t* rdram) {
    return (uint32_t)MEM_W(RACE_CLOCK, RACE_STATE);
}

static uint32_t car_flags(uint8_t* rdram, gpr car) {
    return (uint32_t)MEM_W(CAR_FLAGS, car);
}

static int is_visible(uint8_t* rdram, gpr car) {
    return MEM_B(SETUP_MODE, RACE_SETUP) == RACE_MODE_VERSUS ||
           (MEM_W(CAR_STATUS, car) & CAR_STATUS_IN_WORD(CAR_STATUS_CULLED)) == 0;
}

static void change_flags(uint8_t* rdram, gpr node, uint32_t set, uint32_t clear) {
    MEM_H(NODE_FLAGS, node) = (int16_t)((MEM_HU(NODE_FLAGS, node) | set) & ~clear);
}

static void show(uint8_t* rdram, gpr node) {
    change_flags(rdram, node, 0, NODE_FLAG_HIDDEN);
}

static void hide_nodes(uint8_t* rdram, gpr car, int32_t first, int32_t count) {
    for (int32_t i = 0; i < count; ++i) change_flags(rdram, node_at(car, first, i), NODE_FLAG_HIDDEN, 0);
}

static void set_color(uint8_t* rdram, gpr node, Color color) {
    MEM_B(NODE_COLOR, node) = (int8_t)color.red;
    MEM_B(NODE_COLOR + COLOR_GREEN, node) = (int8_t)color.green;
    MEM_B(NODE_COLOR + COLOR_BLUE, node) = (int8_t)color.blue;
    MEM_B(NODE_COLOR + COLOR_ALPHA, node) = (int8_t)color.alpha;
    change_flags(rdram, node, NODE_FLAG_CUSTOM_COLOR, 0);
}

static void set_scroll(uint8_t* rdram, gpr node, int32_t scroll, int16_t tile) {
    MEM_H(NODE_LOAD_S, node) = (int16_t)scroll;
    for (int32_t i = 2; i < 8; i += 2) MEM_H(NODE_LOAD_S + i, node) = 0;
    MEM_H(NODE_TILE_WIDTH, node) = tile;
    MEM_H(NODE_TILE_HEIGHT, node) = tile;
}

static void set_texture(uint8_t* rdram, gpr node, Texture texture) {
    MEM_W(NODE_IMAGE, node) = (int32_t)texture.image;
    MEM_W(NODE_IMAGE_FORMAT, node) = FORMAT_I8;
    MEM_H(NODE_IMAGE_WIDTH, node) = texture.width;
    MEM_H(NODE_IMAGE_HEIGHT, node) = texture.height;
    MEM_W(NODE_PALETTE, node) = 0;
    MEM_W(NODE_PALETTE_MODE, node) = 0;
    MEM_B(NODE_WRAP_S, node) = WRAP_CLAMP;
    MEM_B(NODE_WRAP_T, node) = WRAP_CLAMP;
}

static void init_effect_node(uint8_t* rdram, recomp_context* ctx, gpr node, gpr name, int16_t material, gpr list) {
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_init_node), node, name, 0, 0);
    const AeroMatrix identity = aero_guest_load_matrix(rdram, IDENTITY_MATRIX);
    aero_guest_store_matrix(rdram, ADD32(node, NODE_MATRIX), &identity);
    change_flags(rdram, node, NODE_FLAG_DRAWN | NODE_FLAG_HAS_MATRIX, 0);
    MEM_H(NODE_MATERIAL, node) = material;
    MEM_W(NODE_DISPLAY_LISTS, node) = (int32_t)list;
}

static void link_next(uint8_t* rdram, gpr node, int32_t index, int32_t count) {
    if (index + 1 < count) MEM_W(NODE_NEXT, node) = (int32_t)ADD32(node, NODE_SIZE);
}

static void reset_state(uint8_t* rdram, gpr particle) {
    for (int32_t i = 0; i < 6; i += 2) MEM_H(i, particle) = 0;
    aero_guest_store_vector(rdram, particle, PARTICLE_VECTOR, (AeroVector){0.0f, 0.0f, 0.0f});
}

void aero_reset_effect_state(uint8_t* rdram, recomp_context* ctx) {
    reset_state(rdram, ctx->r4);
}

void aero_init_car_shadow(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x18, MATERIAL = 2 };
    const gpr node = ctx->r4;
    const uint32_t craft = (uint32_t)ctx->r5;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    init_effect_node(rdram, ctx, node, NAME_SHADOW, MATERIAL, 0);
    set_color(rdram, node, (Color){255, 255, 255, 255});
    MEM_W(NODE_DISPLAY_LISTS, node) = ELEMENT_W(CRAFT_SHADOW_LISTS, craft);
    ctx->r29 = caller_stack;
}

static float shadow_alpha(double height) {
    const float alpha = (float)((1.0 - (height - 0.3)) * 100.0 + 100.0);
    if (alpha < 60.0f) return 60.0f;
    return 220.0f < alpha ? 220.0f : alpha;
}

static float shadow_scale(double height) {
    const float size = (float)((1.0 - (height - 0.3)) * 0.15 + 0.85);
    if (1.1 < (double)size) return 1.1f;
    return (double)size < 0.8 ? 0.8f : size;
}

static AeroVector shadow_rotation(uint8_t* rdram, gpr car) {
    const AeroVector heading = aero_guest_load_vector(rdram, car, CAR_FORWARD_AXIS);
    const AeroVector normal = aero_guest_load_vector(rdram, car, CAR_GROUND_NORMAL);
    const float bank = -(1.0f < normal.x ? 1.0f : normal.x);
    return (AeroVector){
        to_degrees(aero_direction_angle(normal.z, normal.y)),
        to_degrees(aero_direction_angle(heading.x, heading.z)),
        to_degrees(aero_arctangent(bank / sqrtf(1.0f - bank * bank))),
    };
}

void aero_update_car_shadow(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x58 };
    const gpr car = ctx->r4;
    const gpr node = car_part(car, CAR_SHADOW);
    if (!is_visible(rdram, car)) {
        change_flags(rdram, node, NODE_FLAG_HIDDEN, 0);
        return;
    }
    const double height = (double)aero_guest_load_f32(rdram, car, CAR_GROUND_HEIGHT);
    show(rdram, node);
    set_color(rdram, node, (Color){255, 255, 255, (uint8_t)whole(shadow_alpha(height))});
    aero_guest_store_vector(rdram, node, NODE_SCALE,
                            scale(aero_load_vector(rdram, car_part(car, CAR_NODES + NODE_SCALE)),
                                  shadow_scale(height)));
    aero_guest_store_vector(rdram, node, NODE_ROTATION, shadow_rotation(rdram, car));
    const AeroVector ground = aero_guest_load_vector(rdram, car, CAR_GROUND_POINT);
    aero_guest_store_vector(rdram, node, NODE_POSITION,
                            (AeroVector){widen_scale(ground.x, 5.0), widen_scale(ground.y, 5.0),
                                         widen_scale(ground.z, 5.0)});
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_update_node_matrix_2), node, 0, 0, 0);
    ctx->r29 = caller_stack;
}

static const Color k_grounded_flame = {240, 100, 30, 110};
static const Color k_airborne_flame = {100, 240, 250, 210};
enum { FLAME_MATERIAL = 0x182, REPAIR_MATERIAL = 0x187, SPARK_MATERIAL = 0x107, SPRAY_MATERIAL = 0x87 };

static void init_flames(uint8_t* rdram, recomp_context* ctx, gpr car) {
    reset_state(rdram, car_part(car, CAR_FLAME_PARTICLE));
    for (int32_t i = 0; i < FLAME_COUNT; ++i) {
        const gpr node = node_at(car, CAR_FLAMES, i);
        const int core = i % 2 != 0;
        init_effect_node(rdram, ctx, node, NAME_FLAME, FLAME_MATERIAL, core ? LIST_FLAME_CORE : LIST_FLAME);
        MEM_B(NODE_BILLBOARD, node) = 1;
        set_color(rdram, node, core ? (Color){255, 255, 255, 255} : k_grounded_flame);
        change_flags(rdram, node, NODE_FLAG_HIDDEN, 0);
        link_next(rdram, node, i, FLAME_COUNT);
    }
}

static void init_boost_flames(uint8_t* rdram, recomp_context* ctx, gpr car) {
    for (int32_t i = 0; i < NOZZLE_COUNT; ++i) {
        const gpr node = node_at(car, CAR_BOOST_FLAMES, i);
        init_effect_node(rdram, ctx, node, NAME_BOOST_FLAME, FLAME_MATERIAL, LIST_BOOST_FLAME);
        set_color(rdram, node, (Color){240, 100, 30, 100});
        link_next(rdram, node, i, NOZZLE_COUNT);
    }
}

static void init_repair_rings(uint8_t* rdram, recomp_context* ctx, gpr car) {
    for (int32_t i = 0; i < RING_COUNT; ++i) {
        const gpr node = node_at(car, CAR_REPAIR_RINGS, i);
        init_effect_node(rdram, ctx, node, NAME_REPAIR_RING, REPAIR_MATERIAL, LIST_REPAIR_RING);
        link_next(rdram, node, i, RING_COUNT);
    }
}

static void init_repair_glow(uint8_t* rdram, recomp_context* ctx, gpr car) {
    init_effect_node(rdram, ctx, car_part(car, CAR_REPAIR_GLOW), NAME_REPAIR_GLOW, REPAIR_MATERIAL, LIST_REPAIR_GLOW);
}

static void init_sparks(uint8_t* rdram, recomp_context* ctx, gpr car) {
    for (int32_t i = 0; i < SPARK_COUNT; ++i) {
        const gpr node = node_at(car, CAR_IMPACT_NODES, i);
        reset_state(rdram, particle_at(car, CAR_IMPACT_PARTICLES, i));
        init_effect_node(rdram, ctx, node, NAME_SPARK, SPARK_MATERIAL, LIST_SPARK);
        MEM_B(NODE_BILLBOARD, node) = 1;
        change_flags(rdram, node, NODE_FLAG_TEXTURED, 0);
        set_texture(rdram, node, (Texture){(uint32_t)IMAGE_SPARK, 320, 64});
        set_scroll(rdram, node, 0, 64);
        link_next(rdram, node, i, SPARK_COUNT);
    }
}

static void init_spray(uint8_t* rdram, recomp_context* ctx, gpr car) {
    for (int32_t i = 0; i < SPRAY_COUNT; ++i) {
        const gpr node = node_at(car, CAR_SPRAY_NODES, i);
        reset_state(rdram, particle_at(car, CAR_SPRAY_PARTICLES, i));
        init_effect_node(rdram, ctx, node, NAME_SPRAY, SPRAY_MATERIAL, LIST_SPRAY);
        MEM_B(NODE_BILLBOARD, node) = 1;
        change_flags(rdram, node, NODE_FLAG_HIDDEN, 0);
        set_texture(rdram, node, (Texture){(uint32_t)IMAGE_SPRAY, 128, 32});
        link_next(rdram, node, i, SPRAY_COUNT);
    }
}

static void init_damage(uint8_t* rdram, recomp_context* ctx, gpr car) {
    for (int32_t i = 0; i < DAMAGE_COUNT; ++i) {
        const gpr node = node_at(car, CAR_DAMAGE_NODES, i);
        init_effect_node(rdram, ctx, node, NAME_DAMAGE, SPARK_MATERIAL, LIST_DAMAGE);
        MEM_B(NODE_BILLBOARD, node) = 1;
        change_flags(rdram, node, NODE_FLAG_TEXTURED, 0);
        set_texture(rdram, node, (Texture){(uint32_t)IMAGE_SPARK, 320, 64});
        set_scroll(rdram, node, 0, 64);
        set_color(rdram, node, (Color){100, 240, 250, 255});
        link_next(rdram, node, i, DAMAGE_COUNT);
    }
}

static void with_frame(uint8_t* rdram, recomp_context* ctx, void (*body)(uint8_t*, recomp_context*, gpr)) {
    enum { FRAME = 0x40 };
    const gpr car = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    body(rdram, ctx, car);
    ctx->r29 = caller_stack;
}

void aero_init_nozzle_flames(uint8_t* rdram, recomp_context* ctx) { with_frame(rdram, ctx, init_flames); }
void aero_init_boost_flames(uint8_t* rdram, recomp_context* ctx) { with_frame(rdram, ctx, init_boost_flames); }
void aero_init_repair_rings(uint8_t* rdram, recomp_context* ctx) { with_frame(rdram, ctx, init_repair_rings); }
void aero_init_repair_glow(uint8_t* rdram, recomp_context* ctx) { with_frame(rdram, ctx, init_repair_glow); }
void aero_init_hit_sparks(uint8_t* rdram, recomp_context* ctx) { with_frame(rdram, ctx, init_sparks); }
void aero_init_water_spray(uint8_t* rdram, recomp_context* ctx) { with_frame(rdram, ctx, init_spray); }
void aero_init_damage_sparks(uint8_t* rdram, recomp_context* ctx) { with_frame(rdram, ctx, init_damage); }

static void init_all_effects(uint8_t* rdram, recomp_context* ctx, gpr car) {
    init_flames(rdram, ctx, car);
    init_boost_flames(rdram, ctx, car);
    init_repair_rings(rdram, ctx, car);
    init_repair_glow(rdram, ctx, car);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_init_impact_effects), car, 0, 0, 0);
    init_spray(rdram, ctx, car);
    init_damage(rdram, ctx, car);
}

void aero_init_car_effects(uint8_t* rdram, recomp_context* ctx) { with_frame(rdram, ctx, init_all_effects); }

static int is_grounded(uint8_t* rdram, gpr car) {
    return (int32_t)car_flags(rdram, car) < 0;
}

static void fade_channels(uint8_t* rdram, gpr node, int grounded, int channels) {
    static const int8_t steps[] = {7, -7, -11, -5};
    const Color goal = grounded ? k_grounded_flame : k_airborne_flame;
    const uint8_t goals[] = {goal.red, goal.green, goal.blue, goal.alpha};
    for (int i = 0; i < channels; ++i) {
        const uint8_t level = MEM_BU(NODE_COLOR + i, node);
        if (level != goals[i]) MEM_B(NODE_COLOR + i, node) = (int8_t)(level + (grounded ? steps[i] : -steps[i]));
    }
}

static AeroVector nozzle_offset(uint8_t* rdram, gpr car, int32_t nozzle) {
    const int32_t index = MEM_B(CAR_CRAFT, car) * NOZZLE_COUNT + nozzle;
    return aero_guest_load_vector(rdram, NOZZLES, index * VECTOR_SIZE);
}

static float car_thrust(uint8_t* rdram, gpr car) {
    return aero_guest_load_f32(rdram, car, CAR_THRUST) /
           aero_guest_load_f32(rdram, MEM_W(CAR_SETTINGS, car), SETTINGS_THRUST);
}

static float flame_thrust(uint8_t* rdram, gpr car) {
    float thrust = car_thrust(rdram, car);
    if (0.55 < (double)thrust) thrust = (float)((double)(aero_game_random_next(rdram) % 6) * 0.01 + 0.5);
    return (double)thrust < 0.0 ? 0.0f : thrust;
}

static AeroVector flame_position(uint8_t* rdram, gpr car, int32_t nozzle, float length) {
    const AeroVector offset = nozzle_offset(rdram, car, nozzle);
    const float back = (float)((double)offset.z * 0.5 + (double)(50.0f * length));
    AeroVector position = aero_load_vector(rdram, car_part(car, CAR_NODES + NODE_POSITION));
    position = add(position, scale(aero_guest_load_vector(rdram, car, CAR_BODY_SIDE_AXIS), widen_scale(offset.x, 0.5)));
    position = add(position, scale(aero_guest_load_vector(rdram, car, CAR_BODY_UP_AXIS), widen_scale(offset.y, 0.5)));
    return subtract(position, scale(aero_guest_load_vector(rdram, car, CAR_BODY_FORWARD_AXIS), back));
}

static void update_flames(uint8_t* rdram, gpr car) {
    const float thrust = flame_thrust(rdram, car);
    const float outer = widen_scale(thrust, 0.035);
    const float core = widen_scale(thrust, 0.0025);
    for (int32_t i = 0; i < FLAME_COUNT; ++i) {
        const gpr node = node_at(car, CAR_FLAMES, i);
        float length = core;
        float width = core;
        if (i % 2 == 0) {
            const int grounded = is_grounded(rdram, car);
            length = MEM_BU(CAR_BOOST_TIMER, car) & 1 ? widen_scale(outer, 1.3) : outer;
            width = grounded ? widen_scale(length, 0.8) : length;
            fade_channels(rdram, node, grounded, 4);
        }
        aero_guest_store_vector(rdram, node, NODE_SCALE, (AeroVector){width, width, length});
        aero_guest_store_vector(rdram, node, NODE_POSITION, flame_position(rdram, car, i / 2, length));
        show(rdram, node);
    }
}

void aero_update_nozzle_flames(uint8_t* rdram, recomp_context* ctx) {
    update_flames(rdram, ctx->r4);
}

static float boost_flame_length(uint8_t* rdram, gpr car) {
    const double base = is_grounded(rdram, car) ? 1.0 : 1.4;
    const float length = (float)((double)(race_frame(rdram) % 3) * 0.001 / 0.005 + base);
    return MEM_BU(CAR_BOOST_TIMER, car) != 0 ? length * 3.0f : length;
}

static AeroMatrix translated(AeroMatrix matrix, AeroVector offset) {
    for (int row = 0; row < 4; ++row) {
        matrix.m[row][0] += matrix.m[row][3] * offset.x;
        matrix.m[row][1] += matrix.m[row][3] * offset.y;
        matrix.m[row][2] += matrix.m[row][3] * offset.z;
    }
    return matrix;
}

static AeroMatrix concatenated(const AeroMatrix* first, const AeroMatrix* second) {
    AeroMatrix out;
    for (int row = 0; row < 4; ++row) {
        const float* left = first->m[row];
        for (int column = 0; column < 4; ++column) {
            out.m[row][column] = left[0] * second->m[0][column] + left[1] * second->m[1][column] +
                                 left[2] * second->m[2][column] + left[3] * second->m[3][column];
        }
    }
    return out;
}

static void place_on_car(uint8_t* rdram, gpr car, gpr node, const AeroMatrix* local) {
    const AeroMatrix model = aero_guest_load_matrix(rdram, car_part(car, CAR_NODES + NODE_MATRIX));
    const AeroMatrix placed = concatenated(local, &model);
    aero_guest_store_matrix(rdram, ADD32(node, NODE_MATRIX), &placed);
}

static void update_boost_flames(uint8_t* rdram, recomp_context* ctx, gpr car) {
    enum { FRAME = 0x1E0, MATRIX_SLOT = 0xB8, SPIN_PERIOD = 90 };
    const float spin = (float)(race_frame(rdram) % SPIN_PERIOD);
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr matrix = ADD32(ctx->r29, MATRIX_SLOT);
    const float length = boost_flame_length(rdram, car);
    aero_guest_store_f32(rdram, ctx->r29, STACK_ARGUMENT(4), 1.0f);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_matrix_rotate), matrix, aero_float_to_word(spin), 0, 0);
    AeroMatrix flame = aero_guest_load_matrix(rdram, matrix);
    ctx->r29 = caller_stack;
    for (int column = 0; column < 4; ++column) flame.m[2][column] *= length;
    for (int32_t i = 0; i < NOZZLE_COUNT; ++i) {
        const gpr node = node_at(car, CAR_BOOST_FLAMES, i);
        const AeroVector offset = scale(nozzle_offset(rdram, car, i), 100.0f);
        const AeroMatrix local = translated(flame, (AeroVector){offset.x, offset.y, 600.0f - offset.z});
        place_on_car(rdram, car, node, &local);
        fade_channels(rdram, node, is_grounded(rdram, car), 3);
        show(rdram, node);
    }
}

void aero_update_boost_flames(uint8_t* rdram, recomp_context* ctx) {
    update_boost_flames(rdram, ctx, ctx->r4);
}

void aero_hide_nozzle_flames(uint8_t* rdram, recomp_context* ctx) {
    hide_nodes(rdram, ctx->r4, CAR_FLAMES, FLAME_COUNT);
}

void aero_hide_boost_flames(uint8_t* rdram, recomp_context* ctx) {
    hide_nodes(rdram, ctx->r4, CAR_BOOST_FLAMES, NOZZLE_COUNT);
}

static void update_exhaust(uint8_t* rdram, recomp_context* ctx, gpr car) {
    int boosting = 0;
    double thrust = 0.0;
    if (is_visible(rdram, car) && MEM_B(CAR_CRAFT, car) != 0) {
        boosting = (car_flags(rdram, car) & CAR_FLAG_AT_SPEED) != 0;
        thrust = (double)car_thrust(rdram, car);
    }
    if (0.0 < thrust) update_flames(rdram, car);
    else hide_nodes(rdram, car, CAR_FLAMES, FLAME_COUNT);
    if (boosting && 0.4 < thrust) update_boost_flames(rdram, ctx, car);
    else hide_nodes(rdram, car, CAR_BOOST_FLAMES, NOZZLE_COUNT);
}

void aero_update_car_exhaust(uint8_t* rdram, recomp_context* ctx) {
    with_frame(rdram, ctx, update_exhaust);
}

static float model_scale(uint8_t* rdram, gpr car) {
    return POINTEE_F32(car_part(car, CAR_NODES + NODE_SCALE));
}

static void place_scaled(uint8_t* rdram, gpr car, gpr node, AeroVector size, AeroVector offset) {
    const AeroMatrix sized = aero_scale_matrix(size.x, size.y, size.z);
    const AeroMatrix moved = aero_translation_matrix(offset.x, offset.y, offset.z);
    const AeroMatrix local = concatenated(&sized, &moved);
    place_on_car(rdram, car, node, &local);
}

static void update_repair_rings(uint8_t* rdram, gpr car) {
    enum { PERIOD = 30, SPACING = 10 };
    const double model = (double)model_scale(rdram, car);
    for (int32_t i = 0; i < RING_COUNT; ++i) {
        const gpr node = node_at(car, CAR_REPAIR_RINGS, i);
        const uint32_t step = (race_frame(rdram) - (uint32_t)i * SPACING) % PERIOD;
        const float size = (float)((double)step * 0.0002666666666666667 / model);
        const float height = (float)((30.0 - (double)step * 1.5) / model);
        place_scaled(rdram, car, node, (AeroVector){size, size, size}, (AeroVector){0.0f, 0.0f, height});
        set_color(rdram, node, (Color){10, 240, 30, (uint8_t)(255 - step * 6)});
        show(rdram, node);
    }
}

static void update_repair_glow(uint8_t* rdram, gpr car) {
    const gpr node = car_part(car, CAR_REPAIR_GLOW);
    const float wave = aero_cosine((float)((double)(int32_t)race_frame(rdram) * 0.20943951023931953));
    const float alpha = (float)((double)(1.0f - wave) * 255.0 * 0.5);
    const double model = (double)model_scale(rdram, car);
    const float width = (float)(0.01 / model);
    set_color(rdram, node, (Color){10, 240, 30, (uint8_t)aero_float_to_u32(alpha)});
    place_scaled(rdram, car, node, (AeroVector){width, width, (float)(0.014 / model)},
                 (AeroVector){1.0f, (float)(-4.0 / model), (float)(-1.0 / model)});
    show(rdram, node);
}

static void hide_repair(uint8_t* rdram, gpr car) {
    hide_nodes(rdram, car, CAR_REPAIR_RINGS, RING_COUNT + 1);
}

static void update_repair(uint8_t* rdram, gpr car) {
    if (MEM_HU(CAR_FLAGS, car) & CAR_FLAGS_HALF(CAR_FLAG_REPAIRING)) {
        update_repair_rings(rdram, car);
        update_repair_glow(rdram, car);
    } else {
        hide_repair(rdram, car);
    }
}

void aero_update_repair_rings(uint8_t* rdram, recomp_context* ctx) { update_repair_rings(rdram, ctx->r4); }
void aero_update_repair_glow(uint8_t* rdram, recomp_context* ctx) { update_repair_glow(rdram, ctx->r4); }
void aero_hide_repair_effect(uint8_t* rdram, recomp_context* ctx) { hide_repair(rdram, ctx->r4); }
void aero_update_repair_effect(uint8_t* rdram, recomp_context* ctx) { update_repair(rdram, ctx->r4); }

static void start_spark(uint8_t* rdram, gpr car, int32_t index) {
    enum { LIFE = 7, START_AGE = 10 };
    const gpr particle = particle_at(car, CAR_IMPACT_PARTICLES, index);
    MEM_H(PARTICLE_LIFE, particle) = LIFE;
    MEM_H(PARTICLE_AGE, particle) = START_AGE;
    for (int32_t axis = 0; axis < VECTOR_SIZE; axis += 4) {
        MEM_W(PARTICLE_VECTOR + axis, particle) = MEM_W(CAR_WALL_NORMAL + axis, car);
    }
}

static float random_spark_offset(uint8_t* rdram) {
    const int32_t distance = aero_game_random_next(rdram);
    const int32_t direction = aero_game_random_direction(rdram);
    return (float)((double)direction * ((double)(distance % 7) + 1.0));
}

static AeroVector spark_shift(uint8_t* rdram, gpr car, int32_t axis, float distance, gpr particle, float recoil) {
    return add(scale(aero_guest_load_vector(rdram, car, axis), distance),
               scale(aero_guest_load_vector(rdram, particle, PARTICLE_VECTOR), recoil));
}

static AeroVector spark_position(uint8_t* rdram, gpr car, gpr particle) {
    AeroVector position = aero_load_vector(rdram, car_part(car, CAR_NODES + NODE_POSITION));
    const float across = random_spark_offset(rdram);
    position = add(position, spark_shift(rdram, car, CAR_BODY_SIDE_AXIS, across, particle, -2.0f));
    const float up = random_spark_offset(rdram);
    position = add(position, spark_shift(rdram, car, CAR_BODY_UP_AXIS, up, particle, -2.0f));
    const float along = (float)(aero_game_random_next(rdram) % 3 - 5);
    return subtract(position, spark_shift(rdram, car, CAR_BODY_FORWARD_AXIS, along, particle, 2.0f));
}

static void draw_spark(uint8_t* rdram, gpr car, int32_t index) {
    enum { TINT_COUNT = 4, TINT_SIZE = 3 * 4 };
    const gpr particle = particle_at(car, CAR_IMPACT_PARTICLES, index);
    const gpr node = node_at(car, CAR_IMPACT_NODES, index);
    const gpr tint = ADD32(SPARK_TINTS, aero_game_random_next(rdram) % TINT_COUNT * TINT_SIZE);
    aero_guest_store_vector(rdram, node, NODE_POSITION, spark_position(rdram, car, particle));
    const float size = (float)((double)(aero_game_random_next(rdram) % 40) * 0.0001 + 0.004);
    aero_guest_store_vector(rdram, node, NODE_SCALE, (AeroVector){size, size, 0.0f});
    set_color(rdram, node, (Color){(uint8_t)ELEMENT_W(tint, COLOR_RED), (uint8_t)ELEMENT_W(tint, COLOR_GREEN),
                                   (uint8_t)ELEMENT_W(tint, COLOR_BLUE), 255});
    MEM_H(PARTICLE_DAMAGE, particle) = (int16_t)whole(aero_guest_load_f32(rdram, car, CAR_COLLISION_DAMAGE));
    const int16_t age = (int16_t)(MEM_H(PARTICLE_AGE, particle) - 2);
    MEM_H(PARTICLE_AGE, particle) = age > 0 ? age : 1;
    show(rdram, node);
}

static void hide_spark(uint8_t* rdram, gpr car, int32_t index) {
    change_flags(rdram, node_at(car, CAR_IMPACT_NODES, index), NODE_FLAG_HIDDEN, 0);
}

void aero_start_hit_spark(uint8_t* rdram, recomp_context* ctx) { start_spark(rdram, ctx->r4, (uint8_t)ctx->r5); }
void aero_draw_hit_spark(uint8_t* rdram, recomp_context* ctx) { draw_spark(rdram, ctx->r4, (uint8_t)ctx->r5); }
void aero_hide_hit_spark(uint8_t* rdram, recomp_context* ctx) { hide_spark(rdram, ctx->r4, (uint8_t)ctx->r5); }

void aero_update_hit_sparks(uint8_t* rdram, recomp_context* ctx) {
    const gpr car = ctx->r4;
    uint32_t hit = CONTACT_NONE;
    if (is_visible(rdram, car) && (MEM_W(CAR_STATUS, car) & CAR_STATUS_IN_WORD(CAR_STATUS_FINISHED)) == 0) {
        hit = car_flags(rdram, car) >> CAR_WALL_CONTACT_SHIFT & CAR_CONTACT_MASK;
    }
    for (int32_t i = 0; i < SPARK_COUNT; ++i) {
        const gpr particle = particle_at(car, CAR_IMPACT_PARTICLES, i);
        if (hit != CONTACT_NONE && hit != CONTACT_UNDERSIDE) start_spark(rdram, car, i);
        if (MEM_H(PARTICLE_LIFE, particle) != 0) {
            draw_spark(rdram, car, i);
            MEM_H(PARTICLE_LIFE, particle) = (int16_t)(MEM_H(PARTICLE_LIFE, particle) - 1);
        } else {
            hide_spark(rdram, car, i);
        }
    }
}

static void start_spray(uint8_t* rdram, gpr car, int32_t index) {
    const gpr particle = particle_at(car, CAR_SPRAY_PARTICLES, index);
    MEM_H(PARTICLE_LIFE, particle) = 1;
    MEM_H(PARTICLE_AGE, particle) = (int16_t)(index / 2 * 4);
}

static AeroVector spray_scale(uint8_t* rdram, gpr car, int32_t age) {
    const float speed = 0.0f < aero_guest_load_f32(rdram, car, CAR_FORWARD_SPEED)
        ? aero_guest_load_f32(rdram, car, CAR_SPEED) : 0.0f;
    const double pace = (double)speed * 3.6;
    float narrowing = (float)(pace * 1.5e-05);
    float stretch = (float)(pace * 2e-05);
    if (0.0004 < (double)narrowing) narrowing = 0.0004f;
    if (0.0007 < (double)stretch) stretch = 0.0007f;
    const double growth = (double)(age + 1);
    return (AeroVector){(float)(growth * (0.0007 - (double)narrowing)),
                        (float)(growth * (0.0002 + (double)stretch)), 1.0f};
}

static float spray_side_offset(uint8_t* rdram, gpr car, int32_t age) {
    const double height = (double)aero_guest_load_f32(rdram, car, CAR_GROUND_HEIGHT);
    float narrowing = (float)(height + height);
    if (6.0 < (double)narrowing) narrowing = 6.0f;
    const float width = ELEMENT_F32(SPRAY_WIDTHS, MEM_B(CAR_CRAFT, car)) - narrowing;
    return (float)((double)width + 0.03 * (double)age * 5.0);
}

static AeroVector spray_position(uint8_t* rdram, gpr car, int32_t index, int32_t age) {
    const AeroVector ground = aero_guest_load_vector(rdram, car, CAR_GROUND_POINT);
    const AeroVector forward = aero_guest_load_vector(rdram, car, CAR_SURFACE_FORWARD);
    const float water = aero_guest_load_f32(rdram, car, CAR_WATER_HEIGHT);
    const double behind = -((0.5 + 0.18 * (double)age) * 5.0);
    const AeroVector center = {
        add_scaled(widen_scale(ground.x, 5.0), forward.x, behind),
        add_scaled(add_scaled(widen_scale(ground.y, 5.0), water, 5.0), forward.y, behind),
        add_scaled(widen_scale(ground.z, 5.0), forward.z, behind),
    };
    const float side = spray_side_offset(rdram, car, age) * (index % 2 != 0 ? 1.0f : -1.0f);
    return add(center, scale(aero_guest_load_vector(rdram, car, CAR_SURFACE_SIDE), side));
}

static uint8_t spray_alpha(uint8_t* rdram, gpr car) {
    const uint32_t height = (uint32_t)whole(aero_guest_load_f32(rdram, car, CAR_GROUND_HEIGHT));
    const int32_t fade = (int32_t)(height * 50);
    return (uint8_t)(255 - (fade < 256 ? fade : 255));
}

static void draw_spray(uint8_t* rdram, gpr car, int32_t index) {
    enum { PICTURES = 4, PICTURE_WIDTH = 32 };
    const int32_t age = MEM_H(PARTICLE_AGE, particle_at(car, CAR_SPRAY_PARTICLES, index));
    const gpr node = node_at(car, CAR_SPRAY_NODES, index);
    aero_guest_store_vector(rdram, node, NODE_SCALE, spray_scale(rdram, car, age));
    aero_guest_store_vector(rdram, node, NODE_POSITION, spray_position(rdram, car, index, age));
    set_scroll(rdram, node, aero_game_random_next(rdram) % PICTURES * PICTURE_WIDTH, PICTURE_WIDTH);
    set_color(rdram, node, (Color){255, 255, 255, spray_alpha(rdram, car)});
    change_flags(rdram, node, NODE_FLAG_TEXTURED, NODE_FLAG_HIDDEN);
}

static void hide_spray(uint8_t* rdram, gpr car) {
    for (int32_t i = 0; i < SPRAY_COUNT; ++i) {
        const gpr node = node_at(car, CAR_SPRAY_NODES, i);
        MEM_W(NODE_MATRIX_POINTER, node) = 0;
        change_flags(rdram, node, NODE_FLAG_HIDDEN, NODE_FLAG_HAS_MATRIX);
        reset_state(rdram, particle_at(car, CAR_SPRAY_PARTICLES, i));
    }
}

static void update_spray(uint8_t* rdram, gpr car) {
    enum { LIFETIME = 16 };
    if (!is_visible(rdram, car) || (car_flags(rdram, car) & CAR_FLAG_OVER_WATER) == 0) {
        hide_spray(rdram, car);
        return;
    }
    for (int32_t i = 0; i < SPRAY_COUNT; ++i) {
        const gpr particle = particle_at(car, CAR_SPRAY_PARTICLES, i);
        const int32_t age = MEM_H(PARTICLE_AGE, particle);
        if (MEM_H(PARTICLE_LIFE, particle) == 1) {
            MEM_H(PARTICLE_AGE, particle) = (int16_t)(age < LIFETIME ? age + 1 : 0);
        }
        else start_spray(rdram, car, i);
        draw_spray(rdram, car, i);
    }
}

void aero_start_water_spray(uint8_t* rdram, recomp_context* ctx) { start_spray(rdram, ctx->r4, (uint8_t)ctx->r5); }
void aero_draw_water_spray(uint8_t* rdram, recomp_context* ctx) { draw_spray(rdram, ctx->r4, (uint8_t)ctx->r5); }
void aero_hide_water_spray(uint8_t* rdram, recomp_context* ctx) { hide_spray(rdram, ctx->r4); }
void aero_update_water_spray(uint8_t* rdram, recomp_context* ctx) { update_spray(rdram, ctx->r4); }

static int damage_sparks_allowed(uint8_t* rdram, gpr car) {
    const int hidden = aero_japan ? (MEM_W(CAR_STATUS, car) & CAR_STATUS_IN_WORD(CAR_STATUS_OWN_CAMERA_CULLED)) != 0
                                  : !is_visible(rdram, car);
    if (hidden || (car_flags(rdram, car) & CAR_FLAG_WRECKED) != 0) return 0;
    if ((MEM_W(CAR_STATUS, car) & CAR_STATUS_IN_WORD(CAR_STATUS_COMPUTER)) != 0) return 0;
    if (aero_guest_load_f32(rdram, car, CAR_DAMAGE_PERCENT) < 60.0f) return 0;
    return aero_game_random_next(rdram) % 2 == 0;
}

static void update_damage(uint8_t* rdram, gpr car) {
    enum { PICTURES = 5, PICTURE_WIDTH = 64 };
    if (!damage_sparks_allowed(rdram, car)) {
        hide_nodes(rdram, car, CAR_DAMAGE_NODES, DAMAGE_COUNT);
        return;
    }
    const float distance = (float)((double)(aero_game_random_next(rdram) % 3) * 0.5 * 0.5);
    const double behind = -((double)distance * 5.0);
    for (int32_t i = 0; i < DAMAGE_COUNT; ++i) {
        const gpr node = node_at(car, CAR_DAMAGE_NODES, i);
        const AeroVector model = aero_load_vector(rdram, car_part(car, CAR_NODES + NODE_POSITION));
        const AeroVector axis = aero_guest_load_vector(rdram, car, CAR_BODY_FORWARD_AXIS);
        aero_guest_store_vector(rdram, node, NODE_POSITION,
                                (AeroVector){add_scaled(model.x, axis.x, behind), add_scaled(model.y, axis.y, behind),
                                             add_scaled(model.z, axis.z, behind)});
        aero_guest_store_vector(rdram, node, NODE_SCALE, (AeroVector){0.0105f, 0.0105f, 1.0f});
        set_scroll(rdram, node, aero_game_random_next(rdram) % PICTURES * PICTURE_WIDTH, PICTURE_WIDTH);
        change_flags(rdram, node, NODE_FLAG_TEXTURED, NODE_FLAG_HIDDEN);
    }
}

void aero_update_damage_sparks(uint8_t* rdram, recomp_context* ctx) { update_damage(rdram, ctx->r4); }

static void update_all_effects(uint8_t* rdram, recomp_context* ctx, gpr car) {
    update_exhaust(rdram, ctx, car);
    update_repair(rdram, car);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_update_impact_effects), car, 0, 0, 0);
    if (car_flags(rdram, car) & CAR_FLAG_WRECKED)
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_update_wreck_sprites), car, 0, 0, 0);
    else update_spray(rdram, car);
    update_damage(rdram, car);
}

void aero_update_car_effects(uint8_t* rdram, recomp_context* ctx) { with_frame(rdram, ctx, update_all_effects); }

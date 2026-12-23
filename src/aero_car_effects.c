#include "aero_game_random.h"
#include "aero_guest_math.h"

#define RACE_STATE      AERO_GUEST(0x8013FC88u, 0x8013CD08u)
#define RACE_MODE       AERO_GUEST(0x8013FF90u, 0x8013D010u)
#define NOZZLES         AERO_GUEST(0x80082CC0u, 0x80082870u)
#define SPARK_TINTS     AERO_GUEST(0x8008B090u, 0x8008AC40u)
#define SPRAY_WIDTHS    AERO_GUEST(0x8008B0E0u, 0x8008AC90u)
#define SHADOW_LISTS    AERO_GUEST(0x8008F700u, 0x8008D660u)
#define IDENTITY_MATRIX AERO_GUEST(0x80097130u, 0x80094A10u)

#define NAME_SHADOW       AERO_GUEST(0x80096300u, 0x80093BE0u)
#define NAME_FLAME        AERO_GUEST(0x80096360u, 0x80093C40u)
#define NAME_BOOST_FLAME  AERO_GUEST(0x80096368u, 0x80093C48u)
#define NAME_REPAIR_RING  AERO_GUEST(0x800963D0u, 0x80093CB0u)
#define NAME_REPAIR_GLOW  AERO_GUEST(0x800963D8u, 0x80093CB8u)
#define NAME_SPARK        AERO_GUEST(0x80096410u, 0x80093CF0u)
#define NAME_SPRAY        AERO_GUEST(0x80096430u, 0x80093D10u)
#define NAME_DAMAGE       AERO_GUEST(0x80096490u, 0x80093D70u)

#define LIST_FLAME        AERO_GUEST(0x8008AF00u, 0x8008AAB0u)
#define LIST_FLAME_CORE   AERO_GUEST(0x8008AF20u, 0x8008AAD0u)
#define LIST_BOOST_FLAME  AERO_GUEST(0x8008AF40u, 0x8008AAF0u)
#define LIST_REPAIR_RING  AERO_GUEST(0x8008AF70u, 0x8008AB20u)
#define LIST_REPAIR_GLOW  AERO_GUEST(0x8008AFA0u, 0x8008AB50u)
#define LIST_SPRAY        AERO_GUEST(0x8008AFD0u, 0x8008AB80u)
#define LIST_SPARK        AERO_GUEST(0x8008B000u, 0x8008ABB0u)
#define LIST_DAMAGE       AERO_GUEST(0x8008ADE8u, 0x8008A998u)

#define IMAGE_SPARK AERO_GUEST(0x010AAF68u, 0x010A98A8u)
#define IMAGE_SPRAY AERO_GUEST(0x010B9288u, 0x010B7BC8u)

#define INIT_NODE           AERO_ADDR(0x800204E0u, 0x80020E30u)
#define UPDATE_NODE_MATRIX  AERO_ADDR(0x800207F4u, 0x80021180u)
#define ROTATE_MATRIX       AERO_ADDR(0x8006B7F0u, 0x8006C630u)
#define UPDATE_WATER_SPLASH AERO_ADDR(0x8001412Cu, 0x8001497Cu)
#define INIT_DEBRIS         AERO_ADDR(0x80014420u, 0x80014CB0u)
#define UPDATE_DEBRIS       AERO_ADDR(0x80014534u, 0x80014DC4u)

enum {
    JAPAN_FIELD_SHIFT = 0x0C,

    CAR_STATUS = 0x00,
    CAR_CRAFT = 0x09,
    CAR_SETUP = 0x20,
    CAR_FIELD_24 = 0x24,
    CAR_SPEED = 0x2C,
    CAR_EVENTS = 0x34,
    CAR_FIELD_55 = 0x55,
    CAR_FIELD_78 = 0x78,
    CAR_FIELD_7C = 0x7C,
    CAR_THRUST = 0xC8,
    CAR_SPRAY_SIDE = 0xE8,
    CAR_SPRAY_FORWARD = 0xF4,
    CAR_HEADING = 0x158,
    CAR_AXIS_X = 0x1A4,
    CAR_AXIS_Y = 0x1B0,
    CAR_AXIS_Z = 0x1BC,
    CAR_GROUND_POINT = 0x200,
    CAR_GROUND_NORMAL = 0x21C,
    CAR_GROUND_HEIGHT = 0x228,
    CAR_WATER_HEIGHT = 0x230,
    CAR_HIT_DIRECTION = 0x278,
    CAR_SPARK_STATES = 0x2B8,
    CAR_SPRAY_STATES = 0x380,
    CAR_FLAME_STATE = 0x484,
    CAR_MODEL_POSITION = 0x4D0,
    CAR_MODEL_SCALE = 0x4E8,
    CAR_MODEL_MATRIX = 0x4F4,
    CAR_SHADOW = 0x830,
    CAR_FLAMES = 0x8E8,
    CAR_BOOST_FLAMES = 0xBC8,
    CAR_REPAIR_RINGS = 0xD38,
    CAR_REPAIR_GLOW = 0xF60,
    CAR_SPARKS = 0x1018,
    CAR_SPRAY = 0x1748,
    CAR_DAMAGE = 0x1E78,

    STATUS_HIDDEN = 0x04000000,
    STATUS_HIDDEN_JAPAN = 0x02000000,
    STATUS_NO_SPARKS = 0x08000000,
    STATUS_NO_DAMAGE = 0x10000000,

    EVENT_HIGH_REPAIR = 0x0001,
    EVENT_IN_WATER = 0x00020000,
    EVENT_SPRAY = 0x00100000,
    EVENT_HIT_SHIFT = 26,
    EVENT_HIT_MASK = 7,
    EVENT_BOOST = 0x20000000,
    EVENT_HOT_FLAME = INT32_MIN,

    MODE_VERSUS = 5,

    NODE_FLAGS = 0x04,
    NODE_MATERIAL = 0x06,
    NODE_BILLBOARD = 0x08,
    NODE_IMAGE = 0x0C,
    NODE_IMAGE_FORMAT = 0x10,
    NODE_IMAGE_WIDTH = 0x14,
    NODE_IMAGE_HEIGHT = 0x16,
    NODE_OVERLAY = 0x18,
    NODE_OVERLAY_FORMAT = 0x1C,
    NODE_WRAP_S = 0x20,
    NODE_WRAP_T = 0x21,
    NODE_SCROLL_S = 0x24,
    NODE_TILE_WIDTH = 0x30,
    NODE_TILE_HEIGHT = 0x32,
    NODE_COLOR = 0x34,
    NODE_ALPHA = 0x37,
    NODE_POSITION = 0x38,
    NODE_ROTATION = 0x44,
    NODE_SCALE = 0x50,
    NODE_MATRIX = 0x5C,
    NODE_MATRIX_SOURCE = 0x9C,
    NODE_NEXT = 0xA4,
    NODE_LIST = 0xAC,
    NODE_SIZE = 0xB8,

    NODE_DRAWN = 0x0001,
    NODE_HAS_MATRIX = 0x0002,
    NODE_CUSTOM_COLOR = 0x0010,
    NODE_TEXTURED = 0x0020,
    NODE_HIDDEN = 0x0100,

    STATE_SIZE = 0x14,
    STATE_LIFE = 0x00,
    STATE_AGE = 0x02,
    STATE_FIELD_04 = 0x04,
    STATE_DIRECTION = 0x08,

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

static gpr car_part(gpr car, int32_t usa_offset) {
    return ADD32(car, usa_offset - (aero_japan ? JAPAN_FIELD_SHIFT : 0));
}

static gpr node_at(gpr car, int32_t first, int32_t index) {
    return ADD32(car_part(car, first), index * NODE_SIZE);
}

static gpr state_at(gpr car, int32_t first, int32_t index) {
    return ADD32(car_part(car, first), index * STATE_SIZE);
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
    return (uint32_t)MEM_W(0, RACE_STATE);
}

static uint32_t events(uint8_t* rdram, gpr car) {
    return (uint32_t)MEM_W(CAR_EVENTS, car);
}

static int is_visible(uint8_t* rdram, gpr car) {
    return MEM_B(0, RACE_MODE) == MODE_VERSUS || (MEM_W(CAR_STATUS, car) & STATUS_HIDDEN) == 0;
}

static void change_flags(uint8_t* rdram, gpr node, uint32_t set, uint32_t clear) {
    MEM_H(NODE_FLAGS, node) = (int16_t)((MEM_HU(NODE_FLAGS, node) | set) & ~clear);
}

static void show(uint8_t* rdram, gpr node) {
    change_flags(rdram, node, 0, NODE_HIDDEN);
}

static void hide_nodes(uint8_t* rdram, gpr car, int32_t first, int32_t count) {
    for (int32_t i = 0; i < count; ++i) change_flags(rdram, node_at(car, first, i), NODE_HIDDEN, 0);
}

static void set_color(uint8_t* rdram, gpr node, Color color) {
    MEM_B(NODE_COLOR, node) = (int8_t)color.red;
    MEM_B(NODE_COLOR + 1, node) = (int8_t)color.green;
    MEM_B(NODE_COLOR + 2, node) = (int8_t)color.blue;
    MEM_B(NODE_COLOR + 3, node) = (int8_t)color.alpha;
    change_flags(rdram, node, NODE_CUSTOM_COLOR, 0);
}

static void set_scroll(uint8_t* rdram, gpr node, int32_t scroll, int16_t tile) {
    MEM_H(NODE_SCROLL_S, node) = (int16_t)scroll;
    for (int32_t i = 2; i < 8; i += 2) MEM_H(NODE_SCROLL_S + i, node) = 0;
    MEM_H(NODE_TILE_WIDTH, node) = tile;
    MEM_H(NODE_TILE_HEIGHT, node) = tile;
}

static void set_texture(uint8_t* rdram, gpr node, Texture texture) {
    enum { FORMAT_RGBA = 8, WRAP_CLAMP = 2 };
    MEM_W(NODE_IMAGE, node) = (int32_t)texture.image;
    MEM_W(NODE_IMAGE_FORMAT, node) = FORMAT_RGBA;
    MEM_H(NODE_IMAGE_WIDTH, node) = texture.width;
    MEM_H(NODE_IMAGE_HEIGHT, node) = texture.height;
    MEM_W(NODE_OVERLAY, node) = 0;
    MEM_W(NODE_OVERLAY_FORMAT, node) = 0;
    MEM_B(NODE_WRAP_S, node) = WRAP_CLAMP;
    MEM_B(NODE_WRAP_T, node) = WRAP_CLAMP;
}

static void init_effect_node(uint8_t* rdram, recomp_context* ctx, gpr node, gpr name, int16_t material, gpr list) {
    aero_guest_call(rdram, ctx, INIT_NODE, node, name, 0, 0);
    const AeroMatrix identity = aero_guest_load_matrix(rdram, IDENTITY_MATRIX);
    aero_guest_store_matrix(rdram, ADD32(node, NODE_MATRIX), &identity);
    change_flags(rdram, node, NODE_DRAWN | NODE_HAS_MATRIX, 0);
    MEM_H(NODE_MATERIAL, node) = material;
    MEM_W(NODE_LIST, node) = (int32_t)list;
}

static void link_next(uint8_t* rdram, gpr node, int32_t index, int32_t count) {
    if (index + 1 < count) MEM_W(NODE_NEXT, node) = (int32_t)ADD32(node, NODE_SIZE);
}

static void reset_state(uint8_t* rdram, gpr state) {
    for (int32_t i = 0; i < 6; i += 2) MEM_H(i, state) = 0;
    aero_guest_store_vector(rdram, state, STATE_DIRECTION, (AeroVector){0.0f, 0.0f, 0.0f});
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
    MEM_W(NODE_LIST, node) = MEM_W(craft * 4, SHADOW_LISTS);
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
    const AeroVector heading = aero_guest_load_vector(rdram, car, CAR_HEADING);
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
        change_flags(rdram, node, NODE_HIDDEN, 0);
        return;
    }
    const double height = (double)aero_guest_load_f32(rdram, car, CAR_GROUND_HEIGHT);
    show(rdram, node);
    set_color(rdram, node, (Color){255, 255, 255, (uint8_t)whole(shadow_alpha(height))});
    aero_guest_store_vector(rdram, node, NODE_SCALE,
                            scale(aero_guest_load_vector(rdram, car_part(car, CAR_MODEL_SCALE), 0),
                                  shadow_scale(height)));
    aero_guest_store_vector(rdram, node, NODE_ROTATION, shadow_rotation(rdram, car));
    const AeroVector ground = aero_guest_load_vector(rdram, car, CAR_GROUND_POINT);
    aero_guest_store_vector(rdram, node, NODE_POSITION,
                            (AeroVector){widen_scale(ground.x, 5.0), widen_scale(ground.y, 5.0),
                                         widen_scale(ground.z, 5.0)});
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    aero_guest_call(rdram, ctx, UPDATE_NODE_MATRIX, node, 0, 0, 0);
    ctx->r29 = caller_stack;
}

static const Color k_hot_flame = {240, 100, 30, 110};
static const Color k_cold_flame = {100, 240, 250, 210};
enum { FLAME_MATERIAL = 0x182, REPAIR_MATERIAL = 0x187, SPARK_MATERIAL = 0x107, SPRAY_MATERIAL = 0x87 };

static void init_flames(uint8_t* rdram, recomp_context* ctx, gpr car) {
    reset_state(rdram, car_part(car, CAR_FLAME_STATE));
    for (int32_t i = 0; i < FLAME_COUNT; ++i) {
        const gpr node = node_at(car, CAR_FLAMES, i);
        const int core = i % 2 != 0;
        init_effect_node(rdram, ctx, node, NAME_FLAME, FLAME_MATERIAL, core ? LIST_FLAME_CORE : LIST_FLAME);
        MEM_B(NODE_BILLBOARD, node) = 1;
        set_color(rdram, node, core ? (Color){255, 255, 255, 255} : k_hot_flame);
        change_flags(rdram, node, NODE_HIDDEN, 0);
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
        const gpr node = node_at(car, CAR_SPARKS, i);
        reset_state(rdram, state_at(car, CAR_SPARK_STATES, i));
        init_effect_node(rdram, ctx, node, NAME_SPARK, SPARK_MATERIAL, LIST_SPARK);
        MEM_B(NODE_BILLBOARD, node) = 1;
        change_flags(rdram, node, NODE_TEXTURED, 0);
        set_texture(rdram, node, (Texture){(uint32_t)IMAGE_SPARK, 320, 64});
        set_scroll(rdram, node, 0, 64);
        link_next(rdram, node, i, SPARK_COUNT);
    }
}

static void init_spray(uint8_t* rdram, recomp_context* ctx, gpr car) {
    for (int32_t i = 0; i < SPRAY_COUNT; ++i) {
        const gpr node = node_at(car, CAR_SPRAY, i);
        reset_state(rdram, state_at(car, CAR_SPRAY_STATES, i));
        init_effect_node(rdram, ctx, node, NAME_SPRAY, SPRAY_MATERIAL, LIST_SPRAY);
        MEM_B(NODE_BILLBOARD, node) = 1;
        change_flags(rdram, node, NODE_HIDDEN, 0);
        set_texture(rdram, node, (Texture){(uint32_t)IMAGE_SPRAY, 128, 32});
        link_next(rdram, node, i, SPRAY_COUNT);
    }
}

static void init_damage(uint8_t* rdram, recomp_context* ctx, gpr car) {
    for (int32_t i = 0; i < DAMAGE_COUNT; ++i) {
        const gpr node = node_at(car, CAR_DAMAGE, i);
        init_effect_node(rdram, ctx, node, NAME_DAMAGE, SPARK_MATERIAL, LIST_DAMAGE);
        MEM_B(NODE_BILLBOARD, node) = 1;
        change_flags(rdram, node, NODE_TEXTURED, 0);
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
    aero_guest_call(rdram, ctx, INIT_DEBRIS, car, 0, 0, 0);
    init_spray(rdram, ctx, car);
    init_damage(rdram, ctx, car);
}

void aero_init_car_effects(uint8_t* rdram, recomp_context* ctx) { with_frame(rdram, ctx, init_all_effects); }

static int has_hot_flame(uint8_t* rdram, gpr car) {
    return (int32_t)events(rdram, car) < 0;
}

static void fade_channels(uint8_t* rdram, gpr node, int hot, int channels) {
    static const int8_t steps[] = {7, -7, -11, -5};
    const Color goal = hot ? k_hot_flame : k_cold_flame;
    const uint8_t goals[] = {goal.red, goal.green, goal.blue, goal.alpha};
    for (int i = 0; i < channels; ++i) {
        const uint8_t level = MEM_BU(NODE_COLOR + i, node);
        if (level != goals[i]) MEM_B(NODE_COLOR + i, node) = (int8_t)(level + (hot ? steps[i] : -steps[i]));
    }
}

static AeroVector nozzle_offset(uint8_t* rdram, gpr car, int32_t nozzle) {
    enum { VECTOR_SIZE = 12 };
    const int32_t index = MEM_B(CAR_CRAFT, car) * NOZZLE_COUNT + nozzle;
    return aero_guest_load_vector(rdram, NOZZLES, index * VECTOR_SIZE);
}

static float car_thrust(uint8_t* rdram, gpr car) {
    enum { SETUP_FULL_THRUST = 8 };
    return aero_guest_load_f32(rdram, car, CAR_THRUST) /
           aero_guest_load_f32(rdram, MEM_W(CAR_SETUP, car), SETUP_FULL_THRUST);
}

static float flame_thrust(uint8_t* rdram, gpr car) {
    float thrust = car_thrust(rdram, car);
    if (0.55 < (double)thrust) thrust = (float)((double)(aero_game_random_next(rdram) % 6) * 0.01 + 0.5);
    return (double)thrust < 0.0 ? 0.0f : thrust;
}

static AeroVector flame_position(uint8_t* rdram, gpr car, int32_t nozzle, float length) {
    const AeroVector offset = nozzle_offset(rdram, car, nozzle);
    const float back = (float)((double)offset.z * 0.5 + (double)(50.0f * length));
    AeroVector position = aero_guest_load_vector(rdram, car_part(car, CAR_MODEL_POSITION), 0);
    position = add(position, scale(aero_guest_load_vector(rdram, car, CAR_AXIS_X), widen_scale(offset.x, 0.5)));
    position = add(position, scale(aero_guest_load_vector(rdram, car, CAR_AXIS_Y), widen_scale(offset.y, 0.5)));
    return subtract(position, scale(aero_guest_load_vector(rdram, car, CAR_AXIS_Z), back));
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
            const int hot = has_hot_flame(rdram, car);
            length = MEM_BU(CAR_FIELD_55, car) & 1 ? widen_scale(outer, 1.3) : outer;
            width = hot ? widen_scale(length, 0.8) : length;
            fade_channels(rdram, node, hot, 4);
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
    const double base = has_hot_flame(rdram, car) ? 1.0 : 1.4;
    const float length = (float)((double)(race_frame(rdram) % 3) * 0.001 / 0.005 + base);
    return MEM_BU(CAR_FIELD_55, car) != 0 ? length * 3.0f : length;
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
    const AeroMatrix model = aero_guest_load_matrix(rdram, car_part(car, CAR_MODEL_MATRIX));
    const AeroMatrix placed = concatenated(local, &model);
    aero_guest_store_matrix(rdram, ADD32(node, NODE_MATRIX), &placed);
}

static void update_boost_flames(uint8_t* rdram, recomp_context* ctx, gpr car) {
    enum { FRAME = 0x1E0, MATRIX_SLOT = 0xB8, SPIN_PERIOD = 90 };
    const float spin = (float)(race_frame(rdram) % SPIN_PERIOD);
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr matrix = ADD32(ctx->r29, MATRIX_SLOT);
    const float length = boost_flame_length(rdram, car);
    aero_guest_store_f32(rdram, ctx->r29, 0x10, 1.0f);
    aero_guest_call(rdram, ctx, ROTATE_MATRIX, matrix, aero_float_to_word(spin), 0, 0);
    AeroMatrix flame = aero_guest_load_matrix(rdram, matrix);
    ctx->r29 = caller_stack;
    for (int column = 0; column < 4; ++column) flame.m[2][column] *= length;
    for (int32_t i = 0; i < NOZZLE_COUNT; ++i) {
        const gpr node = node_at(car, CAR_BOOST_FLAMES, i);
        const AeroVector offset = scale(nozzle_offset(rdram, car, i), 100.0f);
        const AeroMatrix local = translated(flame, (AeroVector){offset.x, offset.y, 600.0f - offset.z});
        place_on_car(rdram, car, node, &local);
        fade_channels(rdram, node, has_hot_flame(rdram, car), 3);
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
        boosting = (events(rdram, car) & EVENT_BOOST) != 0;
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
    return aero_guest_load_f32(rdram, car_part(car, CAR_MODEL_SCALE), 0);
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
    if (MEM_HU(CAR_EVENTS, car) & EVENT_HIGH_REPAIR) {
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
    const gpr state = state_at(car, CAR_SPARK_STATES, index);
    MEM_H(STATE_LIFE, state) = 7;
    MEM_H(STATE_AGE, state) = 10;
    for (int32_t i = 0; i < 12; i += 4) MEM_W(STATE_DIRECTION + i, state) = MEM_W(CAR_HIT_DIRECTION + i, car);
}

static float random_spark_offset(uint8_t* rdram) {
    const int32_t distance = aero_game_random_next(rdram);
    const int32_t direction = aero_game_random_direction(rdram);
    return (float)((double)direction * ((double)(distance % 7) + 1.0));
}

static AeroVector spark_shift(uint8_t* rdram, gpr car, int32_t axis, float distance, gpr state, float recoil) {
    return add(scale(aero_guest_load_vector(rdram, car, axis), distance),
               scale(aero_guest_load_vector(rdram, state, STATE_DIRECTION), recoil));
}

static AeroVector spark_position(uint8_t* rdram, gpr car, gpr state) {
    AeroVector position = aero_guest_load_vector(rdram, car_part(car, CAR_MODEL_POSITION), 0);
    const float across = random_spark_offset(rdram);
    position = add(position, spark_shift(rdram, car, CAR_AXIS_X, across, state, -2.0f));
    const float up = random_spark_offset(rdram);
    position = add(position, spark_shift(rdram, car, CAR_AXIS_Y, up, state, -2.0f));
    const float along = (float)(aero_game_random_next(rdram) % 3 - 5);
    return subtract(position, spark_shift(rdram, car, CAR_AXIS_Z, along, state, 2.0f));
}

static void draw_spark(uint8_t* rdram, gpr car, int32_t index) {
    enum { TINT_COUNT = 4, TINT_SIZE = 12 };
    const gpr state = state_at(car, CAR_SPARK_STATES, index);
    const gpr node = node_at(car, CAR_SPARKS, index);
    const gpr tint = ADD32(SPARK_TINTS, aero_game_random_next(rdram) % TINT_COUNT * TINT_SIZE);
    aero_guest_store_vector(rdram, node, NODE_POSITION, spark_position(rdram, car, state));
    const float size = (float)((double)(aero_game_random_next(rdram) % 40) * 0.0001 + 0.004);
    aero_guest_store_vector(rdram, node, NODE_SCALE, (AeroVector){size, size, 0.0f});
    set_color(rdram, node, (Color){(uint8_t)MEM_W(0, tint), (uint8_t)MEM_W(4, tint), (uint8_t)MEM_W(8, tint), 255});
    MEM_H(STATE_FIELD_04, state) = (int16_t)whole(aero_guest_load_f32(rdram, car, CAR_FIELD_24));
    const int16_t age = (int16_t)(MEM_H(STATE_AGE, state) - 2);
    MEM_H(STATE_AGE, state) = age > 0 ? age : 1;
    show(rdram, node);
}

static void hide_spark(uint8_t* rdram, gpr car, int32_t index) {
    change_flags(rdram, node_at(car, CAR_SPARKS, index), NODE_HIDDEN, 0);
}

void aero_start_hit_spark(uint8_t* rdram, recomp_context* ctx) { start_spark(rdram, ctx->r4, (uint8_t)ctx->r5); }
void aero_draw_hit_spark(uint8_t* rdram, recomp_context* ctx) { draw_spark(rdram, ctx->r4, (uint8_t)ctx->r5); }
void aero_hide_hit_spark(uint8_t* rdram, recomp_context* ctx) { hide_spark(rdram, ctx->r4, (uint8_t)ctx->r5); }

void aero_update_hit_sparks(uint8_t* rdram, recomp_context* ctx) {
    enum { HIT_WITHOUT_SPARKS = 5 };
    const gpr car = ctx->r4;
    uint32_t hit = 0;
    if (is_visible(rdram, car) && (MEM_W(CAR_STATUS, car) & STATUS_NO_SPARKS) == 0) {
        hit = events(rdram, car) >> EVENT_HIT_SHIFT & EVENT_HIT_MASK;
    }
    for (int32_t i = 0; i < SPARK_COUNT; ++i) {
        const gpr state = state_at(car, CAR_SPARK_STATES, i);
        if (hit != 0 && hit != HIT_WITHOUT_SPARKS) start_spark(rdram, car, i);
        if (MEM_H(STATE_LIFE, state) != 0) {
            draw_spark(rdram, car, i);
            MEM_H(STATE_LIFE, state) = (int16_t)(MEM_H(STATE_LIFE, state) - 1);
        } else {
            hide_spark(rdram, car, i);
        }
    }
}

static void start_spray(uint8_t* rdram, gpr car, int32_t index) {
    const gpr state = state_at(car, CAR_SPRAY_STATES, index);
    MEM_H(STATE_LIFE, state) = 1;
    MEM_H(STATE_AGE, state) = (int16_t)(index / 2 * 4);
}

static AeroVector spray_scale(uint8_t* rdram, gpr car, int32_t age) {
    const float speed = 0.0f < aero_guest_load_f32(rdram, car, CAR_FIELD_78)
        ? aero_guest_load_f32(rdram, car, CAR_FIELD_7C) : 0.0f;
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
    const float width = aero_guest_load_f32(rdram, SPRAY_WIDTHS, MEM_B(CAR_CRAFT, car) * 4) - narrowing;
    return (float)((double)width + 0.03 * (double)age * 5.0);
}

static AeroVector spray_position(uint8_t* rdram, gpr car, int32_t index, int32_t age) {
    const AeroVector ground = aero_guest_load_vector(rdram, car, CAR_GROUND_POINT);
    const AeroVector forward = aero_guest_load_vector(rdram, car, CAR_SPRAY_FORWARD);
    const float water = aero_guest_load_f32(rdram, car, CAR_WATER_HEIGHT);
    const double behind = -((0.5 + 0.18 * (double)age) * 5.0);
    const AeroVector center = {
        add_scaled(widen_scale(ground.x, 5.0), forward.x, behind),
        add_scaled(add_scaled(widen_scale(ground.y, 5.0), water, 5.0), forward.y, behind),
        add_scaled(widen_scale(ground.z, 5.0), forward.z, behind),
    };
    const float side = spray_side_offset(rdram, car, age) * (index % 2 != 0 ? 1.0f : -1.0f);
    return add(center, scale(aero_guest_load_vector(rdram, car, CAR_SPRAY_SIDE), side));
}

static uint8_t spray_alpha(uint8_t* rdram, gpr car) {
    const uint32_t height = (uint32_t)whole(aero_guest_load_f32(rdram, car, CAR_GROUND_HEIGHT));
    const int32_t fade = (int32_t)(height * 50);
    return (uint8_t)(255 - (fade < 256 ? fade : 255));
}

static void draw_spray(uint8_t* rdram, gpr car, int32_t index) {
    enum { PICTURES = 4, PICTURE_WIDTH = 32 };
    const int32_t age = MEM_H(STATE_AGE, state_at(car, CAR_SPRAY_STATES, index));
    const gpr node = node_at(car, CAR_SPRAY, index);
    aero_guest_store_vector(rdram, node, NODE_SCALE, spray_scale(rdram, car, age));
    aero_guest_store_vector(rdram, node, NODE_POSITION, spray_position(rdram, car, index, age));
    set_scroll(rdram, node, aero_game_random_next(rdram) % PICTURES * PICTURE_WIDTH, PICTURE_WIDTH);
    set_color(rdram, node, (Color){255, 255, 255, spray_alpha(rdram, car)});
    change_flags(rdram, node, NODE_TEXTURED, NODE_HIDDEN);
}

static void hide_spray(uint8_t* rdram, gpr car) {
    for (int32_t i = 0; i < SPRAY_COUNT; ++i) {
        const gpr node = node_at(car, CAR_SPRAY, i);
        MEM_W(NODE_MATRIX_SOURCE, node) = 0;
        change_flags(rdram, node, NODE_HIDDEN, NODE_HAS_MATRIX);
        reset_state(rdram, state_at(car, CAR_SPRAY_STATES, i));
    }
}

static void update_spray(uint8_t* rdram, gpr car) {
    enum { LIFETIME = 16 };
    if (!is_visible(rdram, car) || (events(rdram, car) & EVENT_SPRAY) == 0) {
        hide_spray(rdram, car);
        return;
    }
    for (int32_t i = 0; i < SPRAY_COUNT; ++i) {
        const gpr state = state_at(car, CAR_SPRAY_STATES, i);
        const int32_t age = MEM_H(STATE_AGE, state);
        if (MEM_H(STATE_LIFE, state) == 1) MEM_H(STATE_AGE, state) = (int16_t)(age < LIFETIME ? age + 1 : 0);
        else start_spray(rdram, car, i);
        draw_spray(rdram, car, i);
    }
}

void aero_start_water_spray(uint8_t* rdram, recomp_context* ctx) { start_spray(rdram, ctx->r4, (uint8_t)ctx->r5); }
void aero_draw_water_spray(uint8_t* rdram, recomp_context* ctx) { draw_spray(rdram, ctx->r4, (uint8_t)ctx->r5); }
void aero_hide_water_spray(uint8_t* rdram, recomp_context* ctx) { hide_spray(rdram, ctx->r4); }
void aero_update_water_spray(uint8_t* rdram, recomp_context* ctx) { update_spray(rdram, ctx->r4); }

static int damage_sparks_allowed(uint8_t* rdram, gpr car) {
    const int hidden = aero_japan ? (MEM_W(CAR_STATUS, car) & STATUS_HIDDEN_JAPAN) != 0 : !is_visible(rdram, car);
    if (hidden || (events(rdram, car) & EVENT_IN_WATER) != 0) return 0;
    if ((MEM_W(CAR_STATUS, car) & STATUS_NO_DAMAGE) != 0) return 0;
    if (aero_guest_load_f32(rdram, car, CAR_SPEED) < 60.0f) return 0;
    return aero_game_random_next(rdram) % 2 == 0;
}

static void update_damage(uint8_t* rdram, gpr car) {
    enum { PICTURES = 5, PICTURE_WIDTH = 64 };
    if (!damage_sparks_allowed(rdram, car)) {
        hide_nodes(rdram, car, CAR_DAMAGE, DAMAGE_COUNT);
        return;
    }
    const float distance = (float)((double)(aero_game_random_next(rdram) % 3) * 0.5 * 0.5);
    const double behind = -((double)distance * 5.0);
    for (int32_t i = 0; i < DAMAGE_COUNT; ++i) {
        const gpr node = node_at(car, CAR_DAMAGE, i);
        const AeroVector model = aero_guest_load_vector(rdram, car_part(car, CAR_MODEL_POSITION), 0);
        const AeroVector axis = aero_guest_load_vector(rdram, car, CAR_AXIS_Z);
        aero_guest_store_vector(rdram, node, NODE_POSITION,
                                (AeroVector){add_scaled(model.x, axis.x, behind), add_scaled(model.y, axis.y, behind),
                                             add_scaled(model.z, axis.z, behind)});
        aero_guest_store_vector(rdram, node, NODE_SCALE, (AeroVector){0.0105f, 0.0105f, 1.0f});
        set_scroll(rdram, node, aero_game_random_next(rdram) % PICTURES * PICTURE_WIDTH, PICTURE_WIDTH);
        change_flags(rdram, node, NODE_TEXTURED, NODE_HIDDEN);
    }
}

void aero_update_damage_sparks(uint8_t* rdram, recomp_context* ctx) { update_damage(rdram, ctx->r4); }

static void update_all_effects(uint8_t* rdram, recomp_context* ctx, gpr car) {
    update_exhaust(rdram, ctx, car);
    update_repair(rdram, car);
    aero_guest_call(rdram, ctx, UPDATE_DEBRIS, car, 0, 0, 0);
    if (events(rdram, car) & EVENT_IN_WATER) aero_guest_call(rdram, ctx, UPDATE_WATER_SPLASH, car, 0, 0, 0);
    else update_spray(rdram, car);
    update_damage(rdram, car);
}

void aero_update_car_effects(uint8_t* rdram, recomp_context* ctx) { with_frame(rdram, ctx, update_all_effects); }

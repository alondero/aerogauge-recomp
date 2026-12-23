#include "aero_guest_math.h"

#define RACE_MODE            AERO_GUEST(0x8013FF90u, 0x8013D010u)
#define ROOT_MATRIX          AERO_GUEST(0x80097130u, 0x80094A10u)
#define IMPACT_NODE_NAME     AERO_GUEST(0x800964C0u, 0x80093DA0u)
#define FLAME_COLORS         AERO_GUEST(0x8008B11Cu, 0x8008ACCCu)
#define SPARK_COLORS         AERO_GUEST(0x8008B13Cu, 0x8008ACECu)
#define SPARK_DIRECTIONS     AERO_GUEST(0x8008B150u, 0x8008AD00u)
#define SPARK_NARROW_RATIO   AERO_GUEST(0x800964F8u, 0x80093DD8u)
#define SPARK_UP             AERO_GUEST(0x8008B1A4u, 0x8008AD54u)
#define SPARK_DIRECTION_NEXT AERO_GUEST(0x8008B1B0u, 0x8008AD60u)

#define CLEAR_PARTICLE AERO_ADDR(0x800114A0u, 0x80011A3Cu)
#define INIT_NODE      AERO_ADDR(0x800204E0u, 0x80020E30u)
#define RESET_NODE     AERO_ADDR(0x80020504u, 0x80020E54u)

#define CAR_CONTACT_NORMAL   AERO_BRANCH(0x2A8, 0x278)
#define CAR_IMPACT_PARTICLES AERO_BRANCH(0x2B8, 0x2AC)
#define CAR_WRECK_PARTICLES  AERO_BRANCH(0x380, 0x374)
#define CAR_RENDER_POSITION  AERO_BRANCH(0x4D0, 0x4C4)
#define CAR_IMPACT_NODES     AERO_BRANCH(0x1018, 0x100C)
#define CAR_WRECK_NODES      AERO_BRANCH(0x1748, 0x173C)

enum {
    CAR_STATUS = 0x00,
    CAR_COLLISION_DAMAGE = 0x24,
    CAR_FLAGS = 0x34,
    CAR_AXIS_X = 0x140,
    CAR_AXIS_Y = 0x14C,
    CAR_AXIS_Z = 0x158,
    CAR_FIELD_1BC = 0x1BC,
    CAR_FIELD_200 = 0x200,

    STATUS_CULLED = 0x04,
    STATUS_FIELD_08 = 0x08,
    STATUS_WRECK_SPRITES = 0x40,

    CONTACT_NONE = 0,
    CONTACT_IGNORED = 5,
    CONTACT_SECONDARY = 6,

    MODE_VERSUS = 5,

    EFFECT_COUNT = 10,
    FIRST_SPARK = 4,

    PARTICLE_SIZE = 0x14,
    PARTICLE_LIFE = 0x00,
    PARTICLE_DISTANCE = 0x04,
    PARTICLE_VECTOR = 0x08,

    NODE_SIZE = 0xB8,
    NODE_FLAGS = 0x04,
    NODE_MATERIAL = 0x06,
    NODE_BILLBOARD = 0x08,
    NODE_TEXTURE = 0x0C,
    NODE_COLOR = 0x34,
    NODE_POSITION = 0x38,
    NODE_SCALE = 0x50,
    NODE_MATRIX = 0x5C,
    NODE_NEXT = 0xA4,
    NODE_DISPLAY_LIST = 0xAC,

    NODE_DRAWN = 0x01,
    NODE_HAS_MATRIX = 0x02,
    NODE_CUSTOM_COLOR = 0x10,
    NODE_GENERATED_TEXTURE = 0x20,
    NODE_HIDDEN = 0x100,

    TEXTURE_IMAGE = 0x00,
    TEXTURE_FORMAT = 0x04,
    TEXTURE_WIDTH = 0x08,
    TEXTURE_HEIGHT = 0x0A,
    TEXTURE_FIELD_0C = 0x0C,
    TEXTURE_FIELD_10 = 0x10,
    TEXTURE_WRAP_S = 0x14,
    TEXTURE_WRAP_T = 0x15,
    TEXTURE_LOAD_LEFT = 0x18,
    TEXTURE_LOAD_TOP = 0x1A,
    TEXTURE_TILE_LEFT = 0x1C,
    TEXTURE_TILE_TOP = 0x1E,
    TEXTURE_TILE_WIDTH = 0x24,
    TEXTURE_TILE_HEIGHT = 0x26,
    TEXTURE_CLAMP = 2,
    TEXTURE_FORMAT_SPRITE = 8,

    FLASH_LIFE = 3,
    FLAME_LIFE = 8,
    SPARK_LIFE = 15,
};

typedef struct {
    int32_t mesh;
    int32_t image;
    int16_t width, height;
} SpriteSheet;

static float load(uint8_t* rdram, gpr base, int32_t offset) {
    return aero_guest_load_f32(rdram, base, offset);
}

static void store(uint8_t* rdram, gpr base, int32_t offset, float value) {
    aero_guest_store_f32(rdram, base, offset, value);
}

static gpr element(gpr base, int32_t index, int32_t size) {
    return ADD32(base, index * size);
}

static int32_t random_below(uint8_t* rdram, recomp_context* ctx, int32_t limit) {
    return (int32_t)aero_guest_result(rdram, ctx, AERO_ADDR(0x800113A0u, 0x80011940u), 0, 0, 0, 0) % limit;
}

static void set_node_flags(uint8_t* rdram, gpr node, uint32_t flags) {
    MEM_H(NODE_FLAGS, node) = (int16_t)(MEM_HU(NODE_FLAGS, node) | flags);
}

static void show_node(uint8_t* rdram, gpr node) {
    MEM_H(NODE_FLAGS, node) = (int16_t)(MEM_HU(NODE_FLAGS, node) & ~NODE_HIDDEN);
}

static void set_color(uint8_t* rdram, gpr node, uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha) {
    MEM_B(NODE_COLOR, node) = red;
    MEM_B(NODE_COLOR + 1, node) = green;
    MEM_B(NODE_COLOR + 2, node) = blue;
    MEM_B(NODE_COLOR + 3, node) = alpha;
}

static void set_sprite_sheet(uint8_t* rdram, gpr node, SpriteSheet sheet) {
    const gpr texture = ADD32(node, NODE_TEXTURE);
    MEM_W(NODE_DISPLAY_LIST, node) = sheet.mesh;
    MEM_W(TEXTURE_IMAGE, texture) = sheet.image;
    MEM_W(TEXTURE_FORMAT, texture) = TEXTURE_FORMAT_SPRITE;
    MEM_H(TEXTURE_WIDTH, texture) = sheet.width;
    MEM_H(TEXTURE_HEIGHT, texture) = sheet.height;
    MEM_W(TEXTURE_FIELD_0C, texture) = 0;
    MEM_W(TEXTURE_FIELD_10, texture) = 0;
    MEM_B(TEXTURE_WRAP_S, texture) = TEXTURE_CLAMP;
    MEM_B(TEXTURE_WRAP_T, texture) = TEXTURE_CLAMP;
}

static void start_sprite(uint8_t* rdram, gpr node, SpriteSheet sheet) {
    set_sprite_sheet(rdram, node, sheet);
    set_node_flags(rdram, node, NODE_GENERATED_TEXTURE);
    show_node(rdram, node);
}

static void set_sprite_tile(uint8_t* rdram, gpr node, int32_t left, int16_t size) {
    const gpr texture = ADD32(node, NODE_TEXTURE);
    MEM_H(TEXTURE_LOAD_LEFT, texture) = (int16_t)left;
    MEM_H(TEXTURE_LOAD_TOP, texture) = 0;
    MEM_H(TEXTURE_TILE_LEFT, texture) = 0;
    MEM_H(TEXTURE_TILE_TOP, texture) = 0;
    MEM_H(TEXTURE_TILE_WIDTH, texture) = size;
    MEM_H(TEXTURE_TILE_HEIGHT, texture) = size;
}

static void copy_vector(uint8_t* rdram, gpr to, int32_t to_offset, gpr from, int32_t from_offset) {
    for (int axis = 0; axis < 12; axis += 4) MEM_W(to_offset + axis, to) = MEM_W(from_offset + axis, from);
}

static AeroVector add_scaled(AeroVector start, AeroVector direction, double amount) {
    return (AeroVector){(float)((double)start.x + (double)direction.x * amount),
                        (float)((double)start.y + (double)direction.y * amount),
                        (float)((double)start.z + (double)direction.z * amount)};
}

static void place_node(uint8_t* rdram, gpr node, gpr car, AeroVector first, double first_amount,
                       int32_t second, double second_amount) {
    const AeroVector start = aero_guest_load_vector(rdram, car, CAR_RENDER_POSITION);
    const AeroVector moved = add_scaled(start, first, first_amount);
    aero_guest_store_vector(rdram, node, NODE_POSITION,
                            add_scaled(moved, aero_guest_load_vector(rdram, car, second), second_amount));
}

static void init_effect_node(uint8_t* rdram, gpr node, int32_t material) {
    MEM_B(NODE_BILLBOARD, node) = 1;
    MEM_H(NODE_MATERIAL, node) = (int16_t)material;
}

static void init_wreck_sprites(uint8_t* rdram, recomp_context* ctx, gpr car) {
    enum { FRAME = 0x40, MATERIAL = 0x187 };
    const SpriteSheet sheet = {(int32_t)AERO_ADDR(0x8008AFD0u, 0x8008AB80u), AERO_BRANCH(0x010B9288, 0x010B7BC8),
                               0x80, 0x20};
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    for (int32_t i = 0; i < EFFECT_COUNT; ++i) {
        const gpr node = element(ADD32(car, CAR_WRECK_NODES), i, NODE_SIZE);
        aero_guest_call(rdram, ctx, CLEAR_PARTICLE, element(ADD32(car, CAR_WRECK_PARTICLES), i, PARTICLE_SIZE),
                        0, 0, 0);
        aero_guest_call(rdram, ctx, RESET_NODE, node, 0, 0, 0);
        const AeroMatrix root = aero_guest_load_matrix(rdram, ROOT_MATRIX);
        aero_guest_store_matrix(rdram, ADD32(node, NODE_MATRIX), &root);
        set_node_flags(rdram, node, NODE_HAS_MATRIX | NODE_DRAWN);
        init_effect_node(rdram, node, MATERIAL);
        set_sprite_sheet(rdram, node, sheet);
        if (i < EFFECT_COUNT - 1) MEM_W(NODE_NEXT, node) = (int32_t)ADD32(node, NODE_SIZE);
    }
    ctx->r29 = caller_stack;
}

void aero_init_wreck_sprites(uint8_t* rdram, recomp_context* ctx) {
    init_wreck_sprites(rdram, ctx, ctx->r4);
}

static AeroVector wreck_sprite_offset(uint8_t* rdram, gpr car, int32_t index) {
    enum { DEGREES_APART = 36 };
    const double lift = 5.0;
    const double radius = 12.5;
    const float angle = (float)((double)(index * DEGREES_APART) * 0.017453292519943295);
    const AeroVector up = aero_guest_load_vector(rdram, car, CAR_FIELD_200);
    const AeroVector center = {(float)((double)up.x * lift), (float)((double)up.y * lift),
                               (float)((double)up.z * lift)};
    const AeroVector forward = add_scaled(center, aero_guest_load_vector(rdram, car, CAR_AXIS_Z),
                                          radius * (double)aero_cosine(angle));
    return add_scaled(forward, aero_guest_load_vector(rdram, car, CAR_AXIS_X), radius * (double)aero_sine(angle));
}

void aero_update_wreck_sprites(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x70, TILE_FRAMES = 4, TILE_SIZE = 32, ALPHA = 0x7F };
    const float scale = 0.008f;
    const gpr car = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    if ((MEM_BU(CAR_STATUS, car) & STATUS_WRECK_SPRITES) == 0) {
        init_wreck_sprites(rdram, ctx, car);
        MEM_B(CAR_STATUS, car) = MEM_BU(CAR_STATUS, car) | STATUS_WRECK_SPRITES;
    }
    for (int32_t i = 0; i < EFFECT_COUNT; ++i) {
        const gpr node = element(ADD32(car, CAR_WRECK_NODES), i, NODE_SIZE);
        set_node_flags(rdram, node, NODE_GENERATED_TEXTURE);
        const int32_t frame = random_below(rdram, ctx, TILE_FRAMES);
        set_sprite_tile(rdram, node, frame * TILE_SIZE, TILE_SIZE);
        aero_guest_store_vector(rdram, node, NODE_POSITION, wreck_sprite_offset(rdram, car, i));
        const float height = (float)((double)(float)(i % 2 + 1) * 0.008);
        aero_guest_store_vector(rdram, node, NODE_SCALE, (AeroVector){scale, height, scale});
        set_color(rdram, node, 0xFF, 0xFF, 0xFF, ALPHA);
        set_node_flags(rdram, node, NODE_CUSTOM_COLOR);
        show_node(rdram, node);
    }
    ctx->r29 = caller_stack;
}

void aero_init_impact_effects(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x40, MATERIAL = 0x107 };
    const gpr car = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    for (int32_t i = 0; i < EFFECT_COUNT; ++i) {
        const gpr node = element(ADD32(car, CAR_IMPACT_NODES), i, NODE_SIZE);
        aero_guest_call(rdram, ctx, CLEAR_PARTICLE, element(ADD32(car, CAR_IMPACT_PARTICLES), i, PARTICLE_SIZE),
                        0, 0, 0);
        aero_guest_call(rdram, ctx, INIT_NODE, node, IMPACT_NODE_NAME, 0, 0);
        init_effect_node(rdram, node, MATERIAL);
        const AeroMatrix root = aero_guest_load_matrix(rdram, ROOT_MATRIX);
        aero_guest_store_matrix(rdram, ADD32(node, NODE_MATRIX), &root);
        set_node_flags(rdram, node, NODE_DRAWN | NODE_HAS_MATRIX | NODE_CUSTOM_COLOR | NODE_HIDDEN);
        set_color(rdram, node, 0xFF, 0xFF, 0xFF, 0xFF);
        if (i < EFFECT_COUNT - 1) MEM_W(NODE_NEXT, node) = (int32_t)ADD32(node, NODE_SIZE);
    }
    ctx->r29 = caller_stack;
}

static void update_impact_flash(uint8_t* rdram, gpr node, gpr particle, gpr car, int32_t contact) {
    enum { TILE_SIZE = 0x20, ALPHA_STEP = 77, ALPHA_BASE = 23 };
    if (MEM_H(PARTICLE_LIFE, particle) == 0) {
        if (contact != CONTACT_NONE) {
            const SpriteSheet sheet = {(int32_t)AERO_ADDR(0x8008AEB8u, 0x8008AA68u),
                                       AERO_BRANCH(0x010B8198, 0x010B6AD8), 0x80, 0x20};
            MEM_H(PARTICLE_LIFE, particle) = FLASH_LIFE;
            copy_vector(rdram, particle, PARTICLE_VECTOR, car, CAR_CONTACT_NORMAL);
            start_sprite(rdram, node, sheet);
            set_sprite_tile(rdram, node, 0, TILE_SIZE);
        } else {
            set_node_flags(rdram, node, NODE_HIDDEN);
        }
    }
    const int32_t life = MEM_H(PARTICLE_LIFE, particle);
    if (life <= 0) return;

    place_node(rdram, node, car, aero_guest_load_vector(rdram, particle, PARTICLE_VECTOR), -5.0, CAR_FIELD_1BC, 5.0);
    const float scale = (float)((double)(float)(FLASH_LIFE + 1 - life) * 0.0125) / 3.0f;
    aero_guest_store_vector(rdram, node, NODE_SCALE, (AeroVector){scale, scale, 1.0f});
    set_node_flags(rdram, node, NODE_CUSTOM_COLOR);
    set_color(rdram, node, 0xFF, 0xFF, 0xFF, (uint8_t)(life * ALPHA_STEP + ALPHA_BASE));
    MEM_H(PARTICLE_LIFE, particle) = (int16_t)(life - 1);
}

void aero_update_impact_flash(uint8_t* rdram, recomp_context* ctx) {
    update_impact_flash(rdram, ctx->r4, ctx->r5, ctx->r6, (int32_t)ctx->r7);
}

static void update_impact_flame(uint8_t* rdram, recomp_context* ctx, gpr node, gpr particle, gpr car, int32_t contact) {
    enum { FRAME = 0x18, DISTANCE_RANGE = 20, TILE_SIZE = 0x40 };
    const float scale = 0.01f;
    if (MEM_H(PARTICLE_LIFE, particle) == 0) {
        if (contact != CONTACT_NONE && 0.0 < (double)load(rdram, car, CAR_COLLISION_DAMAGE)) {
            const gpr caller_stack = aero_guest_enter(ctx, FRAME);
            MEM_H(PARTICLE_LIFE, particle) = (int16_t)(random_below(rdram, ctx, FLAME_LIFE) + FLAME_LIFE);
            MEM_H(PARTICLE_DISTANCE, particle) = (int16_t)random_below(rdram, ctx, DISTANCE_RANGE);
            ctx->r29 = caller_stack;
            copy_vector(rdram, particle, PARTICLE_VECTOR, car, CAR_CONTACT_NORMAL);
        } else {
            set_node_flags(rdram, node, NODE_HIDDEN);
        }
    }
    const int32_t life = MEM_H(PARTICLE_LIFE, particle);
    if (life <= 0) return;
    if (life <= FLAME_LIFE) {
        if (life == FLAME_LIFE) {
            const SpriteSheet sheet = {(int32_t)AERO_ADDR(0x8008ADE8u, 0x8008A998u),
                                       (int32_t)AERO_ADDR(0x80082DB8u, 0x80082968u), 0x200, 0x40};
            start_sprite(rdram, node, sheet);
        }
        const float distance = (float)MEM_H(PARTICLE_DISTANCE, particle);
        place_node(rdram, node, car, aero_guest_load_vector(rdram, particle, PARTICLE_VECTOR),
                   -((double)(19.0f - distance) / 6.0 * 5.0), CAR_AXIS_Z, (double)distance / 6.0 * 5.0);
        aero_guest_store_vector(rdram, node, NODE_SCALE, (AeroVector){scale, scale, scale});
        const int32_t age = FLAME_LIFE - life;
        const gpr color = ADD32(FLAME_COLORS, age * 4);
        set_color(rdram, node, MEM_BU(0, color), MEM_BU(1, color), MEM_BU(2, color), MEM_BU(3, color));
        set_sprite_tile(rdram, node, age * TILE_SIZE, TILE_SIZE);
        set_node_flags(rdram, node, NODE_CUSTOM_COLOR | NODE_GENERATED_TEXTURE);
    }
    MEM_H(PARTICLE_LIFE, particle) = (int16_t)(life - 1);
}

void aero_update_impact_flame(uint8_t* rdram, recomp_context* ctx) {
    update_impact_flame(rdram, ctx, ctx->r4, ctx->r5, ctx->r6, (int32_t)ctx->r7);
}

static float dot(AeroVector a, AeroVector b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

static AeroVector cross(AeroVector a, AeroVector b) {
    return (AeroVector){a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

static void launch_spark(uint8_t* rdram, gpr node, gpr particle, gpr car) {
    enum { DIRECTION_COUNT = 8, DIRECTION_SIZE = 12, LIFE_STEP = 3, LIFE_VARIANTS = 3 };
    const double speed = 5.0;
    const AeroVector tangent = cross(aero_guest_load_vector(rdram, SPARK_UP, 0),
                                     aero_guest_load_vector(rdram, car, CAR_CONTACT_NORMAL));
    const int32_t index = MEM_W(0, SPARK_DIRECTION_NEXT);
    const AeroVector direction = aero_guest_load_vector(rdram, ADD32(SPARK_DIRECTIONS, index * DIRECTION_SIZE), 0);
    MEM_H(PARTICLE_LIFE, particle) = (int16_t)(index % LIFE_VARIANTS * LIFE_STEP + SPARK_LIFE);

    const AeroVector position = aero_guest_load_vector(rdram, car, CAR_RENDER_POSITION);
    aero_guest_store_vector(rdram, node, NODE_POSITION,
                            add_scaled(position, aero_guest_load_vector(rdram, car, CAR_AXIS_Z), speed));

    const AeroVector normal = aero_guest_load_vector(rdram, car, CAR_CONTACT_NORMAL);
    const AeroVector outward = {(float)((double)(direction.z * normal.x) * speed),
                                (float)((double)(direction.z * normal.y) * speed),
                                (float)((double)(direction.z * normal.z) * speed)};
    const AeroVector sideways = {direction.x * tangent.x, direction.x * tangent.y + direction.y,
                                 direction.x * tangent.z};
    aero_guest_store_vector(rdram, particle, PARTICLE_VECTOR, add_scaled(outward, sideways, speed));
    MEM_W(0, SPARK_DIRECTION_NEXT) = (int32_t)((uint32_t)index + 1) % DIRECTION_COUNT;
}

static float slow_spark(float velocity, double gravity) {
    return (float)((double)velocity + ((double)-velocity * 0.2 - gravity));
}

static void move_spark(uint8_t* rdram, gpr node, gpr particle) {
    const AeroVector position = aero_guest_load_vector(rdram, node, NODE_POSITION);
    const AeroVector velocity = aero_guest_load_vector(rdram, particle, PARTICLE_VECTOR);
    const AeroVector moved = {position.x + velocity.x, position.y + velocity.y, position.z + velocity.z};
    const AeroVector slowed = {slow_spark(velocity.x, 0.0), slow_spark(velocity.y, 0.32688833333333334),
                               slow_spark(velocity.z, 0.0)};
    aero_guest_store_vector(rdram, node, NODE_POSITION, moved);
    aero_guest_store_vector(rdram, particle, PARTICLE_VECTOR, slowed);
}

static void update_impact_spark(uint8_t* rdram, recomp_context* ctx, gpr node, gpr particle, gpr car, int32_t contact) {
    enum { FRAME = 0x38, TILE_SIZE = 0x30, COLOR_COUNT = 3, FADE_FRAMES = 8 };
    if (MEM_H(PARTICLE_LIFE, particle) == 0) {
        if (contact != CONTACT_NONE &&
            -0.5 < (double)dot(aero_guest_load_vector(rdram, car, CAR_CONTACT_NORMAL),
                               aero_guest_load_vector(rdram, car, CAR_AXIS_Y))) {
            launch_spark(rdram, node, particle, car);
        } else {
            set_node_flags(rdram, node, NODE_HIDDEN);
        }
    }
    const int32_t life = MEM_H(PARTICLE_LIFE, particle);
    if (life <= 0) return;
    if (life <= SPARK_LIFE) {
        if (life == SPARK_LIFE) {
            const SpriteSheet sheet = {(int32_t)AERO_ADDR(0x8008AE50u, 0x8008AA00u),
                                       AERO_BRANCH(0x010B04A8, 0x010AEDE8), TILE_SIZE, TILE_SIZE};
            start_sprite(rdram, node, sheet);
            set_sprite_tile(rdram, node, 0, TILE_SIZE);
        }
        move_spark(rdram, node, particle);

        const gpr caller_stack = aero_guest_enter(ctx, FRAME);
        const int32_t alpha = life < FADE_FRAMES ? life * 0xFF / (FADE_FRAMES - 1) : 0xFF;
        const gpr color = ADD32(SPARK_COLORS, random_below(rdram, ctx, COLOR_COUNT) * 4);
        ctx->r29 = caller_stack;
        set_node_flags(rdram, node, NODE_CUSTOM_COLOR);
        set_color(rdram, node, MEM_BU(0, color), MEM_BU(1, color), MEM_BU(2, color), (uint8_t)alpha);

        const int wide = MEM_H(PARTICLE_LIFE, particle) % 2 == 0;
        const double scale = 0.0014000000000000002;
        const double height = wide ? aero_guest_load_f64(rdram, SPARK_NARROW_RATIO, 0) : 1.0;
        store(rdram, node, NODE_SCALE, (float)((wide ? 1.0 : 0.4) * scale));
        store(rdram, node, NODE_SCALE + 4, (float)(height * scale));
        store(rdram, node, NODE_SCALE + 8, 0.0014f);
    }
    MEM_H(PARTICLE_LIFE, particle) = (int16_t)(MEM_H(PARTICLE_LIFE, particle) - 1);
}

void aero_update_impact_spark(uint8_t* rdram, recomp_context* ctx) {
    update_impact_spark(rdram, ctx, ctx->r4, ctx->r5, ctx->r6, (int32_t)ctx->r7);
}

static int32_t visible_contact(uint8_t* rdram, gpr car) {
    const uint32_t flags = (uint32_t)MEM_W(CAR_FLAGS, car);
    const uint8_t status = MEM_BU(CAR_STATUS, car);
    const int culled = MEM_B(0, RACE_MODE) != MODE_VERSUS && (status & STATUS_CULLED) != 0;
    if (!AERO_IS_JP && (flags >> 23 & 7) != 0) return CONTACT_SECONDARY;
    if (culled || (status & STATUS_FIELD_08) != 0) return CONTACT_NONE;
    const int32_t primary = flags >> 26 & 7;
    return primary == CONTACT_IGNORED ? CONTACT_NONE : primary;
}

void aero_update_impact_effects(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x40 };
    const gpr car = ctx->r4;
    const int32_t contact = visible_contact(rdram, car);
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    for (int32_t i = 0; i < EFFECT_COUNT; ++i) {
        const gpr node = element(ADD32(car, CAR_IMPACT_NODES), i, NODE_SIZE);
        const gpr particle = element(ADD32(car, CAR_IMPACT_PARTICLES), i, PARTICLE_SIZE);
        if (i == 0) update_impact_flash(rdram, node, particle, car, contact);
        else if (i < FIRST_SPARK) update_impact_flame(rdram, ctx, node, particle, car, contact);
        else update_impact_spark(rdram, ctx, node, particle, car, contact);
    }
    ctx->r29 = caller_stack;
}

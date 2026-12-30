#include "aero_car_layout.h"
#include "aero_guest_math.h"

#define CAR_RENDER_POSITION (CAR_NODES + NODE_POSITION)
#define IN_IMAGE(node_field) ((node_field) - NODE_IMAGE)

enum {
    EFFECT_COUNT = 10,
    FIRST_SPARK = 4,

    FORMAT_I8 = 8,
    WRAP_CLAMP = 2,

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
    return (int32_t)aero_guest_result(rdram, ctx, AERO_ENTRY(aero_game_random), 0, 0, 0, 0) % limit;
}

static void set_node_flags(uint8_t* rdram, gpr node, uint32_t flags) {
    MEM_H(NODE_FLAGS, node) = (int16_t)(MEM_HU(NODE_FLAGS, node) | flags);
}

static void show_node(uint8_t* rdram, gpr node) {
    MEM_H(NODE_FLAGS, node) = (int16_t)(MEM_HU(NODE_FLAGS, node) & ~NODE_FLAG_HIDDEN);
}

static void set_color(uint8_t* rdram, gpr node, uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha) {
    MEM_B(NODE_COLOR + COLOR_RED, node) = red;
    MEM_B(NODE_COLOR + COLOR_GREEN, node) = green;
    MEM_B(NODE_COLOR + COLOR_BLUE, node) = blue;
    MEM_B(NODE_COLOR + COLOR_ALPHA, node) = alpha;
}

static void set_sprite_sheet(uint8_t* rdram, gpr node, SpriteSheet sheet) {
    const gpr image = ADD32(node, NODE_IMAGE);
    MEM_W(NODE_DISPLAY_LISTS, node) = sheet.mesh;
    MEM_W(IN_IMAGE(NODE_IMAGE), image) = sheet.image;
    MEM_W(IN_IMAGE(NODE_IMAGE_FORMAT), image) = FORMAT_I8;
    MEM_H(IN_IMAGE(NODE_IMAGE_WIDTH), image) = sheet.width;
    MEM_H(IN_IMAGE(NODE_IMAGE_HEIGHT), image) = sheet.height;
    MEM_W(IN_IMAGE(NODE_PALETTE), image) = 0;
    MEM_W(IN_IMAGE(NODE_PALETTE_MODE), image) = 0;
    MEM_B(IN_IMAGE(NODE_WRAP_S), image) = WRAP_CLAMP;
    MEM_B(IN_IMAGE(NODE_WRAP_T), image) = WRAP_CLAMP;
}

static void start_sprite(uint8_t* rdram, gpr node, SpriteSheet sheet) {
    set_sprite_sheet(rdram, node, sheet);
    set_node_flags(rdram, node, NODE_FLAG_TEXTURED);
    show_node(rdram, node);
}

static void set_sprite_tile(uint8_t* rdram, gpr node, int32_t left, int16_t size) {
    const gpr image = ADD32(node, NODE_IMAGE);
    MEM_H(IN_IMAGE(NODE_LOAD_S), image) = (int16_t)left;
    MEM_H(IN_IMAGE(NODE_LOAD_T), image) = 0;
    MEM_H(IN_IMAGE(NODE_TILE_S), image) = 0;
    MEM_H(IN_IMAGE(NODE_TILE_T), image) = 0;
    MEM_H(IN_IMAGE(NODE_TILE_WIDTH), image) = size;
    MEM_H(IN_IMAGE(NODE_TILE_HEIGHT), image) = size;
}

static void copy_vector(uint8_t* rdram, gpr to, int32_t to_offset, gpr from, int32_t from_offset) {
    for (int axis = 0; axis < VECTOR_SIZE; axis += 4) MEM_W(to_offset + axis, to) = MEM_W(from_offset + axis, from);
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
    MEM_B(NODE_BILLBOARD, node) = BILLBOARD_FACING;
    MEM_H(NODE_MATERIAL, node) = (int16_t)material;
}

static void init_wreck_sprites(uint8_t* rdram, recomp_context* ctx, gpr car) {
    enum { FRAME = 0x40, MATERIAL = 0x187 };
    const SpriteSheet sheet = {(int32_t)LIST_SPRAY, (int32_t)IMAGE_SPRAY, 0x80, 0x20};
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    for (int32_t i = 0; i < EFFECT_COUNT; ++i) {
        const gpr node = element(ADD32(car, CAR_SPRAY_NODES), i, NODE_SIZE);
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_reset_effect_state),
                        element(ADD32(car, CAR_SPRAY_PARTICLES), i, PARTICLE_SIZE), 0, 0, 0);
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_reset_node), node, 0, 0, 0);
        const AeroMatrix root = aero_guest_load_matrix(rdram, IDENTITY_MATRIX);
        aero_guest_store_matrix(rdram, ADD32(node, NODE_MATRIX), &root);
        set_node_flags(rdram, node, NODE_FLAG_HAS_MATRIX | NODE_FLAG_DRAWN);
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
    const AeroVector up = aero_guest_load_vector(rdram, car, CAR_GROUND_POINT);
    const AeroVector center = {(float)((double)up.x * lift), (float)((double)up.y * lift),
                               (float)((double)up.z * lift)};
    const AeroVector forward = add_scaled(center, aero_guest_load_vector(rdram, car, CAR_FORWARD_AXIS),
                                          radius * (double)aero_cosine(angle));
    return add_scaled(forward, aero_guest_load_vector(rdram, car, CAR_SIDE_AXIS), radius * (double)aero_sine(angle));
}

void aero_update_wreck_sprites(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x70, TILE_FRAMES = 4, TILE_SIZE = 32, ALPHA = 0x7F };
    const float scale = 0.008f;
    const gpr car = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    if ((MEM_BU(CAR_STATUS, car) & CAR_STATUS_WRECK_SPRITES) == 0) {
        init_wreck_sprites(rdram, ctx, car);
        MEM_B(CAR_STATUS, car) = MEM_BU(CAR_STATUS, car) | CAR_STATUS_WRECK_SPRITES;
    }
    for (int32_t i = 0; i < EFFECT_COUNT; ++i) {
        const gpr node = element(ADD32(car, CAR_SPRAY_NODES), i, NODE_SIZE);
        set_node_flags(rdram, node, NODE_FLAG_TEXTURED);
        const int32_t frame = random_below(rdram, ctx, TILE_FRAMES);
        set_sprite_tile(rdram, node, frame * TILE_SIZE, TILE_SIZE);
        aero_guest_store_vector(rdram, node, NODE_POSITION, wreck_sprite_offset(rdram, car, i));
        const float height = (float)((double)(float)(i % 2 + 1) * 0.008);
        aero_guest_store_vector(rdram, node, NODE_SCALE, (AeroVector){scale, height, scale});
        set_color(rdram, node, 0xFF, 0xFF, 0xFF, ALPHA);
        set_node_flags(rdram, node, NODE_FLAG_CUSTOM_COLOR);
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
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_reset_effect_state),
                        element(ADD32(car, CAR_IMPACT_PARTICLES), i, PARTICLE_SIZE), 0, 0, 0);
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_init_node), node, IMPACT_NODE_NAME, 0, 0);
        init_effect_node(rdram, node, MATERIAL);
        const AeroMatrix root = aero_guest_load_matrix(rdram, IDENTITY_MATRIX);
        aero_guest_store_matrix(rdram, ADD32(node, NODE_MATRIX), &root);
        set_node_flags(rdram, node, NODE_FLAG_DRAWN | NODE_FLAG_HAS_MATRIX | NODE_FLAG_CUSTOM_COLOR | NODE_FLAG_HIDDEN);
        set_color(rdram, node, 0xFF, 0xFF, 0xFF, 0xFF);
        if (i < EFFECT_COUNT - 1) MEM_W(NODE_NEXT, node) = (int32_t)ADD32(node, NODE_SIZE);
    }
    ctx->r29 = caller_stack;
}

static void update_impact_flash(uint8_t* rdram, gpr node, gpr particle, gpr car, int32_t contact) {
    enum { TILE_SIZE = 0x20, ALPHA_STEP = 77, ALPHA_BASE = 23 };
    if (MEM_H(PARTICLE_LIFE, particle) == 0) {
        if (contact != CONTACT_NONE) {
            const SpriteSheet sheet = {(int32_t)LIST_IMPACT_FLASH, (int32_t)IMAGE_IMPACT_FLASH, 0x80, 0x20};
            MEM_H(PARTICLE_LIFE, particle) = FLASH_LIFE;
            copy_vector(rdram, particle, PARTICLE_VECTOR, car, CAR_IMPACT_NORMAL);
            start_sprite(rdram, node, sheet);
            set_sprite_tile(rdram, node, 0, TILE_SIZE);
        } else {
            set_node_flags(rdram, node, NODE_FLAG_HIDDEN);
        }
    }
    const int32_t life = MEM_H(PARTICLE_LIFE, particle);
    if (life <= 0) return;

    place_node(rdram, node, car, aero_guest_load_vector(rdram, particle, PARTICLE_VECTOR), -5.0, CAR_BODY_FORWARD_AXIS,
               5.0);
    const float scale = (float)((double)(float)(FLASH_LIFE + 1 - life) * 0.0125) / 3.0f;
    aero_guest_store_vector(rdram, node, NODE_SCALE, (AeroVector){scale, scale, 1.0f});
    set_node_flags(rdram, node, NODE_FLAG_CUSTOM_COLOR);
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
            copy_vector(rdram, particle, PARTICLE_VECTOR, car, CAR_IMPACT_NORMAL);
        } else {
            set_node_flags(rdram, node, NODE_FLAG_HIDDEN);
        }
    }
    const int32_t life = MEM_H(PARTICLE_LIFE, particle);
    if (life <= 0) return;
    if (life <= FLAME_LIFE) {
        if (life == FLAME_LIFE) {
            const SpriteSheet sheet = {(int32_t)LIST_DAMAGE, (int32_t)IMAGE_IMPACT_FLAME, 0x200, 0x40};
            start_sprite(rdram, node, sheet);
        }
        const float distance = (float)MEM_H(PARTICLE_DISTANCE, particle);
        place_node(rdram, node, car, aero_guest_load_vector(rdram, particle, PARTICLE_VECTOR),
                   -((double)(19.0f - distance) / 6.0 * 5.0), CAR_FORWARD_AXIS, (double)distance / 6.0 * 5.0);
        aero_guest_store_vector(rdram, node, NODE_SCALE, (AeroVector){scale, scale, scale});
        const int32_t age = FLAME_LIFE - life;
        const gpr color = ELEMENT_ADDRESS_W(FLAME_COLORS, age);
        set_color(rdram, node, MEM_BU(COLOR_RED, color), MEM_BU(COLOR_GREEN, color), MEM_BU(COLOR_BLUE, color),
                  MEM_BU(COLOR_ALPHA, color));
        set_sprite_tile(rdram, node, age * TILE_SIZE, TILE_SIZE);
        set_node_flags(rdram, node, NODE_FLAG_CUSTOM_COLOR | NODE_FLAG_TEXTURED);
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
    enum { DIRECTION_COUNT = 8, LIFE_STEP = 3, LIFE_VARIANTS = 3 };
    const double speed = 5.0;
    const AeroVector tangent = cross(aero_load_vector(rdram, SPARK_UP),
                                     aero_guest_load_vector(rdram, car, CAR_IMPACT_NORMAL));
    const int32_t index = GLOBAL_W(SPARK_DIRECTION_NEXT);
    const AeroVector direction = aero_load_vector(rdram, ADD32(SPARK_DIRECTIONS, index * VECTOR_SIZE));
    MEM_H(PARTICLE_LIFE, particle) = (int16_t)(index % LIFE_VARIANTS * LIFE_STEP + SPARK_LIFE);

    const AeroVector position = aero_guest_load_vector(rdram, car, CAR_RENDER_POSITION);
    aero_guest_store_vector(rdram, node, NODE_POSITION,
                            add_scaled(position, aero_guest_load_vector(rdram, car, CAR_FORWARD_AXIS), speed));

    const AeroVector normal = aero_guest_load_vector(rdram, car, CAR_IMPACT_NORMAL);
    const AeroVector outward = {(float)((double)(direction.z * normal.x) * speed),
                                (float)((double)(direction.z * normal.y) * speed),
                                (float)((double)(direction.z * normal.z) * speed)};
    const AeroVector sideways = {direction.x * tangent.x, direction.x * tangent.y + direction.y,
                                 direction.x * tangent.z};
    aero_guest_store_vector(rdram, particle, PARTICLE_VECTOR, add_scaled(outward, sideways, speed));
    GLOBAL_W(SPARK_DIRECTION_NEXT) = (int32_t)((uint32_t)index + 1) % DIRECTION_COUNT;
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
            -0.5 < (double)dot(aero_guest_load_vector(rdram, car, CAR_IMPACT_NORMAL),
                               aero_guest_load_vector(rdram, car, CAR_UP_AXIS))) {
            launch_spark(rdram, node, particle, car);
        } else {
            set_node_flags(rdram, node, NODE_FLAG_HIDDEN);
        }
    }
    const int32_t life = MEM_H(PARTICLE_LIFE, particle);
    if (life <= 0) return;
    if (life <= SPARK_LIFE) {
        if (life == SPARK_LIFE) {
            const SpriteSheet sheet = {(int32_t)LIST_IMPACT_SPARK, (int32_t)IMAGE_IMPACT_SPARK, TILE_SIZE, TILE_SIZE};
            start_sprite(rdram, node, sheet);
            set_sprite_tile(rdram, node, 0, TILE_SIZE);
        }
        move_spark(rdram, node, particle);

        const gpr caller_stack = aero_guest_enter(ctx, FRAME);
        const int32_t alpha = life < FADE_FRAMES ? life * 0xFF / (FADE_FRAMES - 1) : 0xFF;
        const gpr color = ELEMENT_ADDRESS_W(SPARK_COLORS, random_below(rdram, ctx, COLOR_COUNT));
        ctx->r29 = caller_stack;
        set_node_flags(rdram, node, NODE_FLAG_CUSTOM_COLOR);
        set_color(rdram, node, MEM_BU(COLOR_RED, color), MEM_BU(COLOR_GREEN, color), MEM_BU(COLOR_BLUE, color),
                  (uint8_t)alpha);

        const int wide = MEM_H(PARTICLE_LIFE, particle) % 2 == 0;
        const double scale = 0.0014000000000000002;
        const double height = wide ? GLOBAL_F64(SPARK_NARROW_RATIO) : 1.0;
        store(rdram, node, NODE_SCALE + VECTOR_X, (float)((wide ? 1.0 : 0.4) * scale));
        store(rdram, node, NODE_SCALE + VECTOR_Y, (float)(height * scale));
        store(rdram, node, NODE_SCALE + VECTOR_Z, 0.0014f);
    }
    MEM_H(PARTICLE_LIFE, particle) = (int16_t)(MEM_H(PARTICLE_LIFE, particle) - 1);
}

void aero_update_impact_spark(uint8_t* rdram, recomp_context* ctx) {
    update_impact_spark(rdram, ctx, ctx->r4, ctx->r5, ctx->r6, (int32_t)ctx->r7);
}

static int32_t visible_contact(uint8_t* rdram, gpr car) {
    const uint32_t flags = (uint32_t)MEM_W(CAR_FLAGS, car);
    const uint8_t status = MEM_BU(CAR_STATUS, car);
    const int culled = MEM_B(SETUP_MODE, RACE_SETUP) != RACE_MODE_VERSUS && (status & CAR_STATUS_CULLED) != 0;
    if (!AERO_IS_JP && (flags >> CAR_OTHER_CAR_CONTACT_SHIFT & CAR_CONTACT_MASK) != 0) return CONTACT_OTHER_CAR;
    if (culled || (status & CAR_STATUS_FINISHED) != 0) return CONTACT_NONE;
    const int32_t primary = flags >> CAR_WALL_CONTACT_SHIFT & CAR_CONTACT_MASK;
    return primary == CONTACT_UNDERSIDE ? CONTACT_NONE : primary;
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

#include "aero_game_random.h"
#include "aero_guest_math.h"

enum {
    FRAME = 0x20,

    BUTTON_C_RIGHT = 0x0001,
    BUTTON_C_LEFT = 0x0002,
    BUTTON_C_DOWN = 0x0004,
    BUTTON_C_UP = 0x0008,
    BUTTON_RIGHT = 0x0100,
    BUTTON_LEFT = 0x0200,
    BUTTON_DOWN = 0x0400,
    BUTTON_UP = 0x0800,
    BUTTON_Z = 0x2000,
    BUTTON_B = 0x4000,

    VALUE_PAD = 0,
    STEP_PAD = 1,
    PLACE_PAD = 2,
    COLOR_PAD = 3,
};

void aero_game_random(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = aero_game_random_next(rdram);
}

void aero_game_random_signed(uint8_t* rdram, recomp_context* ctx) {
    const int positive = aero_game_random_coin(rdram);
    const int32_t value = aero_game_random_next(rdram);
    ctx->r2 = positive ? value : -value;
}

void aero_game_random_sign(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = aero_game_random_direction(rdram);
}

void aero_seed_game_random(uint8_t* rdram, recomp_context* ctx) {
    GLOBAL_W(AERO_GAME_RANDOM_STATE) = (int32_t)ctx->r4;
}

static float masked_fraction(gpr value, uint32_t mask) {
    return (float)((uint32_t)value & mask) / 4095.0f;
}

void aero_quarter_fraction(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    ctx->f0.fl = masked_fraction(ctx->r4, 0x3FF);
}

void aero_half_fraction(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    ctx->f0.fl = masked_fraction(ctx->r4, 0x7FF);
}

typedef struct {
    uint32_t pressed, held;
} PadState;

static PadState read_pad(uint8_t* rdram, recomp_context* ctx, int32_t pad) {
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const uint32_t pressed = (uint32_t)aero_guest_result(rdram, ctx, AERO_ENTRY(aero_pad_pressed), pad, 0, 0, 0);
    const uint32_t held = (uint32_t)aero_guest_result(rdram, ctx, AERO_ENTRY(aero_pad_held), pad, 0, 0, 0);
    ctx->r29 = caller_stack;
    return (PadState){pressed, held};
}

void aero_tune_color(uint8_t* rdram, recomp_context* ctx) {
    static const struct { uint16_t button; uint8_t channel; int8_t change; } keys[] = {
        {BUTTON_DOWN, COLOR_RED, -1},     {BUTTON_UP, COLOR_RED, 1},
        {BUTTON_RIGHT, COLOR_GREEN, 1},   {BUTTON_LEFT, COLOR_GREEN, -1},
        {BUTTON_C_DOWN, COLOR_BLUE, -1},  {BUTTON_C_UP, COLOR_BLUE, 1},
        {BUTTON_C_RIGHT, COLOR_ALPHA, 1}, {BUTTON_C_LEFT, COLOR_ALPHA, -1},
    };
    const gpr color = ctx->r4;
    const uint32_t held = read_pad(rdram, ctx, COLOR_PAD).held;
    for (unsigned i = 0; i < sizeof(keys) / sizeof(keys[0]); ++i) {
        if (held & keys[i].button) {
            MEM_B(keys[i].channel, color) = (int8_t)(MEM_BU(keys[i].channel, color) + keys[i].change);
        }
    }
}

static void adjust(uint8_t* rdram, gpr value, int32_t offset, double change) {
    aero_guest_store_f32(rdram, value, offset, (float)((double)aero_guest_load_f32(rdram, value, offset) + change));
}

void aero_tune_depth(uint8_t* rdram, recomp_context* ctx) {
    const gpr position = ctx->r4;
    const uint32_t held = read_pad(rdram, ctx, PLACE_PAD).held;
    if (held & BUTTON_RIGHT) adjust(rdram, position, VECTOR_Z, 1.0);
    if (held & BUTTON_LEFT) adjust(rdram, position, VECTOR_Z, -1.0);
}

void aero_tune_tenths(uint8_t* rdram, recomp_context* ctx) {
    const gpr value = ctx->r4;
    const uint32_t pressed = read_pad(rdram, ctx, VALUE_PAD).pressed;
    if (pressed & BUTTON_B) adjust(rdram, value, 0, 0.1);
    if (pressed & BUTTON_Z) adjust(rdram, value, 0, -0.1);
}

void aero_tune_presets(uint8_t* rdram, recomp_context* ctx) {
    static const AeroVector off = {0.0f, 0.0f, 0.0f};
    static const AeroVector first = {1.0f, 0.5f, 2.25f};
    static const AeroVector second = {1.4f, 0.7f, 2.65f};
    const gpr values = ctx->r4;
    const uint32_t pressed = read_pad(rdram, ctx, PLACE_PAD).pressed;
    if (pressed & BUTTON_C_LEFT) {
        aero_store_vector(rdram, values, first);
        aero_guest_store_vector(rdram, values, VECTOR_SIZE, second);
    }
    if (pressed & BUTTON_C_UP) {
        aero_store_vector(rdram, values, off);
        aero_guest_store_vector(rdram, values, VECTOR_SIZE, second);
    }
    if (pressed & BUTTON_C_RIGHT) {
        aero_store_vector(rdram, values, first);
        aero_guest_store_vector(rdram, values, VECTOR_SIZE, off);
    }
}

void aero_tune_by_step(uint8_t* rdram, recomp_context* ctx) {
    const gpr value = ctx->r4;
    const float step = aero_word_to_float(ctx->r5);
    const uint32_t held = read_pad(rdram, ctx, STEP_PAD).held;
    if (held & BUTTON_C_LEFT) STORE_POINTEE_F32(value, POINTEE_F32(value) + step);
    if (held & BUTTON_C_RIGHT) STORE_POINTEE_F32(value, POINTEE_F32(value) - step);
}

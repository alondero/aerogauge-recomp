#include "aero_guest_sdk.h"

void aero_clear_memory(uint8_t* rdram, recomp_context* ctx) {
    const int32_t bytes = (int32_t)ctx->r5;
    for (int32_t i = 0; i < bytes; ++i) MEM_B(i, ctx->r4) = 0;
}

void aero_copy_memory(uint8_t* rdram, recomp_context* ctx) {
    const uint32_t bytes = (uint32_t)ctx->r6;
    for (uint32_t i = 0; i < bytes; ++i) MEM_B(0, ADD32(ctx->r4, i)) = MEM_B(0, ADD32(ctx->r5, i));
    ctx->r2 = ctx->r4;
}

void aero_copy_audio_bytes(uint8_t* rdram, recomp_context* ctx) {
    const int32_t bytes = (int32_t)ctx->r6;
    for (int32_t i = 0; i < bytes; ++i) MEM_B(i, ctx->r5) = MEM_B(i, ctx->r4);
}

void aero_text_length(uint8_t* rdram, recomp_context* ctx) {
    int32_t length = 0;
    while (MEM_BU(length, ctx->r4) != 0) ++length;
    ctx->r2 = length;
}

void aero_find_character(uint8_t* rdram, recomp_context* ctx) {
    const uint8_t wanted = (uint8_t)ctx->r5;
    gpr position = ctx->r4;
    while (MEM_BU(0, position) != wanted) {
        if (MEM_BU(0, position) == 0) {
            ctx->r2 = 0;
            return;
        }
        position = ADD32(position, 1);
    }
    ctx->r2 = position;
}

static uint64_t join_words(gpr high, gpr low) { return (uint64_t)(uint32_t)high << 32 | (uint32_t)low; }
static uint64_t first_operand(const recomp_context* ctx) { return join_words(ctx->r4, ctx->r5); }
static uint64_t second_operand(const recomp_context* ctx) { return join_words(ctx->r6, ctx->r7); }

static void return_wide(recomp_context* ctx, uint64_t value) {
    ctx->r2 = S32(value >> 32);
    ctx->r3 = S32(value);
}

void aero_shift_right_u64(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    return_wide(ctx, first_operand(ctx) >> (second_operand(ctx) & 63));
}

void aero_shift_left_u64(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    return_wide(ctx, first_operand(ctx) << (second_operand(ctx) & 63));
}

void aero_multiply_u64(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    return_wide(ctx, first_operand(ctx) * second_operand(ctx));
}

static uint64_t checked_divisor(uint64_t divisor, uint32_t trap) {
    if (divisor == 0) do_break(trap);
    return divisor;
}

void aero_remainder_u64(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    const uint64_t divisor = checked_divisor(second_operand(ctx), AERO_ADDR(0x8006C590u, 0x8006D3D0u));
    return_wide(ctx, first_operand(ctx) % divisor);
}

void aero_divide_u64(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    const uint64_t divisor = checked_divisor(second_operand(ctx), AERO_ADDR(0x8006C5CCu, 0x8006D40Cu));
    return_wide(ctx, first_operand(ctx) / divisor);
}

void aero_modulo_u64(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    const uint64_t divisor = checked_divisor(second_operand(ctx), AERO_ADDR(0x8006C634u, 0x8006D474u));
    return_wide(ctx, first_operand(ctx) % divisor);
}

void aero_divide_s64(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    const int64_t value = (int64_t)first_operand(ctx);
    const int64_t divisor =
        (int64_t)checked_divisor(second_operand(ctx), AERO_ADDR(0x8006C674u, 0x8006D4B4u));
    if (divisor == -1 && value == INT64_MIN) do_break(AERO_ADDR(0x8006C690u, 0x8006D4D0u));
    return_wide(ctx, (uint64_t)(value / divisor));
}

static void store_wide(uint8_t* rdram, gpr address, uint64_t value) {
    MEM_W(0, address) = (int32_t)(value >> 32);
    MEM_W(4, address) = (int32_t)value;
}

void aero_divide_with_remainder(uint8_t* rdram, recomp_context* ctx) {
    const uint64_t value = second_operand(ctx);
    const uint64_t divisor = checked_divisor((uint64_t)(int64_t)MEM_H(0x12, ctx->r29), AERO_ADDR(0x8006C6FCu, 0x8006D53Cu));
    store_wide(rdram, ctx->r4, value / divisor);
    store_wide(rdram, ctx->r5, value % divisor);
}

void aero_u64_to_double(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    const uint64_t value = first_operand(ctx);
    const double converted = (double)(int64_t)value;
    ctx->f0.d = (int64_t)value < 0 ? converted + 4294967296.0 : converted;
}

void aero_u64_to_float(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    const uint64_t value = first_operand(ctx);
    const float converted = (float)(int64_t)value;
    ctx->f0.fl = (int64_t)value < 0 ? converted + 4294967296.0f : converted;
}

void aero_modulo_s64(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    const int64_t value = (int64_t)first_operand(ctx);
    const int64_t divisor = (int64_t)second_operand(ctx);
    if (divisor == 0) do_break(AERO_ADDR(0x8006C764u, 0x8006D5A4u));
    if (divisor == -1 && value == INT64_MIN) do_break(AERO_ADDR(0x8006C780u, 0x8006D5C0u));
    int64_t remainder = divisor == -1 ? 0 : value % divisor;
    if (remainder != 0 && (remainder < 0) != (divisor < 0)) remainder += divisor;
    return_wide(ctx, (uint64_t)remainder);
}

void aero_shift_right_s64(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    return_wide(ctx, (uint64_t)((int64_t)first_operand(ctx) >> (second_operand(ctx) & 63)));
}

void aero_double_to_s64(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    return_wide(ctx, (uint64_t)(int64_t)ctx->f12.d);
}

void aero_float_to_s64(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    return_wide(ctx, (uint64_t)(int64_t)ctx->f12.fl);
}

static uint64_t positive_or_largest(int64_t value) { return value < 0 ? UINT64_MAX : (uint64_t)value; }

void aero_double_to_u64(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    return_wide(ctx, positive_or_largest((int64_t)ctx->f12.d));
}

void aero_float_to_u64(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    return_wide(ctx, positive_or_largest((int64_t)ctx->f12.fl));
}

void aero_s64_to_double(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    ctx->f0.d = (double)(int64_t)first_operand(ctx);
}

void aero_s64_to_float(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    ctx->f0.fl = (float)(int64_t)first_operand(ctx);
}

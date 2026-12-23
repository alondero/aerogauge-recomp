#include "sdk_kernel.h"
#include "../aero_guest_math.h"

#define MATRIX_IDENTITY AERO_ADDR(0x8006C330u, 0x8006D0F0u)
#define COSINE          AERO_ADDR(0x8006AC80u, 0x8006B710u)
#define SINE            AERO_ADDR(0x80066D50u, 0x800677E0u)

static float call_with_float(uint8_t* rdram, recomp_context* ctx, uint32_t function, float value) {
    ctx->f12.fl = value;
    LOOKUP_FUNC(function)(rdram, ctx);
    return ctx->f0.fl;
}

static uint16_t depth_normalizer(float depth_sum) {
    enum { LARGEST = 0xFFFF };
    const double sum = depth_sum;
    if (sum <= 2.0) return LARGEST;
    const uint16_t normalizer = (uint16_t)aero_double_to_u32(131072.0 / sum);
    return normalizer != 0 ? normalizer : 1;
}

void sdk_guPerspectiveF(uint8_t* rdram, recomp_context* ctx) {
    enum { ELEMENTS = 16 };
    const gpr matrix = ctx->r4;
    const gpr normalizer = ctx->r5;
    const float field_of_view = aero_word_to_float(ctx->r6);
    const float aspect = aero_word_to_float(ctx->r7);
    const float near = aero_guest_load_f32(rdram, ctx->r29, 0x10);
    const float far = aero_guest_load_f32(rdram, ctx->r29, 0x14);
    const float scale = aero_guest_load_f32(rdram, ctx->r29, 0x18);
    const gpr caller_stack = aero_guest_enter(ctx, 0x30);
    sdk_call(rdram, ctx, MATRIX_IDENTITY);
    const float half_angle = (float)(field_of_view * (3.1415926 / 180.0)) / 2.0f;
    const float cosine = call_with_float(rdram, ctx, COSINE, half_angle);
    const float sine = call_with_float(rdram, ctx, SINE, half_angle);
    const float cotangent = cosine / sine;
    aero_guest_store_f32(rdram, matrix, 0x2C, -1.0f);
    aero_guest_store_f32(rdram, matrix, 0x14, cotangent);
    aero_guest_store_f32(rdram, matrix, 0x28, (near + far) / (near - far));
    aero_guest_store_f32(rdram, matrix, 0x00, cotangent / aspect);
    aero_guest_store_f32(rdram, matrix, 0x3C, 0.0f);
    aero_guest_store_f32(rdram, matrix, 0x38, 2.0f * near * far / (near - far));
    for (int32_t i = 0; i < ELEMENTS; ++i) {
        aero_guest_store_f32(rdram, matrix, i * 4, aero_guest_load_f32(rdram, matrix, i * 4) * scale);
    }
    if (normalizer != 0) MEM_H(0, normalizer) = (int16_t)depth_normalizer(near + far);
    ctx->r29 = caller_stack;
}

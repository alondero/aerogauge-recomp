#include "sdk_kernel.h"
#include "../aero_guest_math.h"

#define MATRIX_ELEMENT(row, column) (((row) * 4 + (column)) * 4)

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
    enum { ELEMENTS = 16, ELEMENT_SIZE = 4 };
    const gpr matrix = ctx->r4;
    const gpr normalizer = ctx->r5;
    const float field_of_view = aero_word_to_float(ctx->r6);
    const float aspect = aero_word_to_float(ctx->r7);
    const float near = aero_guest_load_f32(rdram, ctx->r29, STACK_ARGUMENT(4));
    const float far = aero_guest_load_f32(rdram, ctx->r29, STACK_ARGUMENT(5));
    const float scale = aero_guest_load_f32(rdram, ctx->r29, STACK_ARGUMENT(6));
    const gpr caller_stack = aero_guest_enter(ctx, 0x30);
    sdk_call(rdram, ctx, AERO_ENTRY(aero_matrix_identity));
    const float half_angle = (float)(field_of_view * (3.1415926 / 180.0)) / 2.0f;
    const float cosine = call_with_float(rdram, ctx, AERO_ENTRY(aero_cosf), half_angle);
    const float sine = call_with_float(rdram, ctx, AERO_ENTRY(aero_sinf), half_angle);
    const float cotangent = cosine / sine;
    aero_guest_store_f32(rdram, matrix, MATRIX_ELEMENT(2, 3), -1.0f);
    aero_guest_store_f32(rdram, matrix, MATRIX_ELEMENT(1, 1), cotangent);
    aero_guest_store_f32(rdram, matrix, MATRIX_ELEMENT(2, 2), (near + far) / (near - far));
    aero_guest_store_f32(rdram, matrix, MATRIX_ELEMENT(0, 0), cotangent / aspect);
    aero_guest_store_f32(rdram, matrix, MATRIX_ELEMENT(3, 3), 0.0f);
    aero_guest_store_f32(rdram, matrix, MATRIX_ELEMENT(3, 2), 2.0f * near * far / (near - far));
    for (int32_t i = 0; i < ELEMENTS; ++i) {
        const int32_t element = i * ELEMENT_SIZE;
        aero_guest_store_f32(rdram, matrix, element, aero_guest_load_f32(rdram, matrix, element) * scale);
    }
    if (normalizer != 0) POINTEE_H(normalizer) = (int16_t)depth_normalizer(near + far);
    ctx->r29 = caller_stack;
}

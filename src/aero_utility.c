#include <math.h>

#include "aero_guest_math.h"

#define NEXT_CHARACTER(text) ELEMENT_ADDRESS_B(text, 1)

static const double SETTLED_STEP = 1.0 / 65536.0;

static int approach(uint8_t* rdram, gpr value, float target, float steps) {
    const float current = POINTEE_F32(value);
    const float step = (target - current) / steps;
    if ((double)(step >= 0.0f ? step : -step) < SETTLED_STEP) return 1;
    STORE_POINTEE_F32(value, current + step);
    return 0;
}

void aero_approach_in_steps(uint8_t* rdram, recomp_context* ctx) {
    const float target = aero_word_to_float(ctx->r5);
    if ((int32_t)ctx->r6 < 2) {
        STORE_POINTEE_F32(ctx->r4, target);
        ctx->r2 = 1;
        return;
    }
    ctx->r2 = approach(rdram, ctx->r4, target, (float)(int32_t)ctx->r6);
}

void aero_approach_by_ratio(uint8_t* rdram, recomp_context* ctx) {
    const float target = aero_word_to_float(ctx->r5);
    const float ratio = aero_word_to_float(ctx->r6);
    if ((double)ratio <= 1.0) {
        STORE_POINTEE_F32(ctx->r4, target);
        ctx->r2 = 1;
        return;
    }
    ctx->r2 = approach(rdram, ctx->r4, target, ratio);
}

void aero_approach_integer(uint8_t* rdram, recomp_context* ctx) {
    const int32_t target = (int32_t)ctx->r5;
    const int32_t steps = (int32_t)ctx->r6;
    if (steps < 2) {
        POINTEE_W(ctx->r4) = target;
        ctx->r2 = 1;
        return;
    }
    const int32_t current = POINTEE_W(ctx->r4);
    const int32_t distance = (int32_t)((uint32_t)target - (uint32_t)current);
    ctx->r2 = distance == 0;
    if (distance == 0) return;
    const int32_t step = distance > 0 && distance <= steps ? 1 : distance / steps;
    POINTEE_W(ctx->r4) = (int32_t)((uint32_t)current + (uint32_t)step);
}

static int32_t bounded_step(int32_t distance, int32_t steps) {
    if (distance > 0 && distance <= steps) return 1;
    if (distance < 0 && distance >= -steps) return -1;
    return distance / steps;
}

void aero_approach_unsigned_byte(uint8_t* rdram, recomp_context* ctx) {
    const gpr value = ctx->r4;
    const int32_t target = (uint8_t)ctx->r5;
    const int32_t steps = (int32_t)ctx->r6;
    const int32_t current = POINTEE_BU(value);
    ctx->r2 = steps < 2 || target == current;
    if (steps < 2) POINTEE_B(value) = (int8_t)target;
    else if (target != current) POINTEE_B(value) = (int8_t)(current + bounded_step(target - current, steps));
}

void aero_approach_signed_byte(uint8_t* rdram, recomp_context* ctx) {
    const gpr value = ctx->r4;
    const int32_t target = (int8_t)ctx->r5;
    const int32_t steps = (int32_t)ctx->r6;
    const int32_t current = POINTEE_B(value);
    ctx->r2 = steps < 2 || target == current;
    if (steps < 2) POINTEE_B(value) = (int8_t)target;
    else if (target != current) POINTEE_B(value) = (int8_t)(current + bounded_step(target - current, steps));
}

static void approach_vector(uint8_t* rdram, recomp_context* ctx, recomp_func_t* approach_component) {
    enum { FRAME = 0x20 };
    const gpr value = ctx->r4;
    const gpr target = ctx->r5;
    const gpr rate = ctx->r6;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    uint32_t settled = 0;
    for (int32_t axis = 0; axis < 3; ++axis) {
        ctx->r4 = ADD32(value, axis * WORD_SIZE);
        ctx->r5 = ELEMENT_W(target, axis);
        ctx->r6 = rate;
        approach_component(rdram, ctx);
        if (ctx->r2 != 0) settled |= 1u << axis;
    }
    ctx->r2 = settled;
    ctx->r29 = caller_stack;
}

void aero_approach_vector_in_steps(uint8_t* rdram, recomp_context* ctx) {
    approach_vector(rdram, ctx, aero_approach_in_steps);
}

void aero_approach_vector_by_ratio(uint8_t* rdram, recomp_context* ctx) {
    approach_vector(rdram, ctx, aero_approach_by_ratio);
}

static void scale_component(uint8_t* rdram, gpr component, float scale) {
    STORE_POINTEE_F32(component, POINTEE_F32(component) * scale);
}

void aero_normalize_component_pointers(uint8_t* rdram, recomp_context* ctx) {
    const float x = POINTEE_F32(ctx->r4);
    const float y = POINTEE_F32(ctx->r5);
    const float z = POINTEE_F32(ctx->r6);
    const float length = sqrtf(z * z + (x * x + y * y));
    if (length == 0.0f) return;
    const float scale = 1.0f / length;
    scale_component(rdram, ctx->r4, scale);
    scale_component(rdram, ctx->r5, scale);
    scale_component(rdram, ctx->r6, scale);
}

void aero_single_bit_index(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    const uint32_t mask = (uint32_t)ctx->r4 & 0xFFFF;
    ctx->r2 = 0;
    if (mask == 0 || (mask & (mask - 1)) != 0) return;
    while ((mask >> ctx->r2 & 1) == 0) ++ctx->r2;
}

void aero_copy_string(uint8_t* rdram, recomp_context* ctx) {
    gpr out = ctx->r4;
    for (gpr in = ctx->r5; POINTEE_BU(in) != 0; in = NEXT_CHARACTER(in)) {
        POINTEE_B(out) = POINTEE_BU(in);
        out = NEXT_CHARACTER(out);
    }
    POINTEE_B(out) = 0;
}

void aero_copy_characters(uint8_t* rdram, recomp_context* ctx) {
    const uint32_t count = (uint32_t)ctx->r6;
    for (uint32_t i = 0; i < count; ++i) POINTEE_B(ADD32(ctx->r4, i)) = POINTEE_BU(ADD32(ctx->r5, i));
    POINTEE_B(ADD32(ctx->r4, count)) = 0;
}

void aero_compare_strings(uint8_t* rdram, recomp_context* ctx) {
    gpr first = ctx->r4;
    gpr second = ctx->r5;
    while (POINTEE_BU(first) == POINTEE_BU(second)) {
        if (POINTEE_BU(first) == 0) {
            ctx->r2 = 0;
            return;
        }
        first = NEXT_CHARACTER(first);
        second = NEXT_CHARACTER(second);
    }
    ctx->r2 = (gpr)(int64_t)(POINTEE_BU(first) - POINTEE_BU(second));
}

static void swap_words(uint8_t* rdram, gpr words, int32_t first, int32_t second) {
    const int32_t held = ELEMENT_W(words, first);
    ELEMENT_W(words, first) = ELEMENT_W(words, second);
    ELEMENT_W(words, second) = held;
}

static void sort_words(uint8_t* rdram, recomp_context* ctx, gpr words, int32_t left, int32_t right,
                       uint32_t compare) {
    while (left < right) {
        int32_t last = left;
        swap_words(rdram, words, left, (int32_t)((uint32_t)left + (uint32_t)right) / 2);
        for (int32_t i = left + 1; i <= right; ++i) {
            aero_guest_call(rdram, ctx, compare, ELEMENT_W(words, i), ELEMENT_W(words, left), ctx->r6, ctx->r7);
            if ((int32_t)ctx->r2 < 0) swap_words(rdram, words, ++last, i);
        }
        swap_words(rdram, words, left, last);
        sort_words(rdram, ctx, words, left, last - 1, compare);
        left = last + 1;
    }
}

void aero_sort_words(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x40 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    sort_words(rdram, ctx, ctx->r4, (int32_t)ctx->r5, (int32_t)ctx->r6, (uint32_t)ctx->r7);
    ctx->r29 = caller_stack;
}

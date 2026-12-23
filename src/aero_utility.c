#include <math.h>

#include "aero_guest_math.h"

static const double SETTLED_STEP = 1.0 / 65536.0;

static int approach(uint8_t* rdram, gpr value, float target, float steps) {
    const float current = aero_guest_load_f32(rdram, value, 0);
    const float step = (target - current) / steps;
    if ((double)(step >= 0.0f ? step : -step) < SETTLED_STEP) return 1;
    aero_guest_store_f32(rdram, value, 0, current + step);
    return 0;
}

void aero_approach_in_steps(uint8_t* rdram, recomp_context* ctx) {
    const float target = aero_word_to_float(ctx->r5);
    if ((int32_t)ctx->r6 < 2) {
        aero_guest_store_f32(rdram, ctx->r4, 0, target);
        ctx->r2 = 1;
        return;
    }
    ctx->r2 = approach(rdram, ctx->r4, target, (float)(int32_t)ctx->r6);
}

void aero_approach_by_ratio(uint8_t* rdram, recomp_context* ctx) {
    const float target = aero_word_to_float(ctx->r5);
    const float ratio = aero_word_to_float(ctx->r6);
    if ((double)ratio <= 1.0) {
        aero_guest_store_f32(rdram, ctx->r4, 0, target);
        ctx->r2 = 1;
        return;
    }
    ctx->r2 = approach(rdram, ctx->r4, target, ratio);
}

void aero_approach_integer(uint8_t* rdram, recomp_context* ctx) {
    const int32_t target = (int32_t)ctx->r5;
    const int32_t steps = (int32_t)ctx->r6;
    if (steps < 2) {
        MEM_W(0, ctx->r4) = target;
        ctx->r2 = 1;
        return;
    }
    const int32_t current = MEM_W(0, ctx->r4);
    const int32_t distance = (int32_t)((uint32_t)target - (uint32_t)current);
    ctx->r2 = distance == 0;
    if (distance == 0) return;
    const int32_t step = distance > 0 && distance <= steps ? 1 : distance / steps;
    MEM_W(0, ctx->r4) = (int32_t)((uint32_t)current + (uint32_t)step);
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
    const int32_t current = MEM_BU(0, value);
    ctx->r2 = steps < 2 || target == current;
    if (steps < 2) MEM_B(0, value) = (int8_t)target;
    else if (target != current) MEM_B(0, value) = (int8_t)(current + bounded_step(target - current, steps));
}

void aero_approach_signed_byte(uint8_t* rdram, recomp_context* ctx) {
    const gpr value = ctx->r4;
    const int32_t target = (int8_t)ctx->r5;
    const int32_t steps = (int32_t)ctx->r6;
    const int32_t current = MEM_B(0, value);
    ctx->r2 = steps < 2 || target == current;
    if (steps < 2) MEM_B(0, value) = (int8_t)target;
    else if (target != current) MEM_B(0, value) = (int8_t)(current + bounded_step(target - current, steps));
}

static void approach_vector(uint8_t* rdram, recomp_context* ctx, recomp_func_t* approach_component) {
    enum { FRAME = 0x20 };
    const gpr value = ctx->r4;
    const gpr target = ctx->r5;
    const gpr rate = ctx->r6;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    uint32_t settled = 0;
    for (int32_t axis = 0; axis < 3; ++axis) {
        ctx->r4 = ADD32(value, axis * 4);
        ctx->r5 = MEM_W(axis * 4, target);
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
    aero_guest_store_f32(rdram, component, 0, aero_guest_load_f32(rdram, component, 0) * scale);
}

void aero_normalize_component_pointers(uint8_t* rdram, recomp_context* ctx) {
    const float x = aero_guest_load_f32(rdram, ctx->r4, 0);
    const float y = aero_guest_load_f32(rdram, ctx->r5, 0);
    const float z = aero_guest_load_f32(rdram, ctx->r6, 0);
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
    for (gpr in = ctx->r5; MEM_BU(0, in) != 0; in = ADD32(in, 1)) {
        MEM_B(0, out) = MEM_BU(0, in);
        out = ADD32(out, 1);
    }
    MEM_B(0, out) = 0;
}

void aero_copy_characters(uint8_t* rdram, recomp_context* ctx) {
    const uint32_t count = (uint32_t)ctx->r6;
    for (uint32_t i = 0; i < count; ++i) MEM_B(0, ADD32(ctx->r4, i)) = MEM_BU(0, ADD32(ctx->r5, i));
    MEM_B(0, ADD32(ctx->r4, count)) = 0;
}

void aero_compare_strings(uint8_t* rdram, recomp_context* ctx) {
    gpr first = ctx->r4;
    gpr second = ctx->r5;
    while (MEM_BU(0, first) == MEM_BU(0, second)) {
        if (MEM_BU(0, first) == 0) {
            ctx->r2 = 0;
            return;
        }
        first = ADD32(first, 1);
        second = ADD32(second, 1);
    }
    ctx->r2 = (gpr)(int64_t)(MEM_BU(0, first) - MEM_BU(0, second));
}

static void swap_words(uint8_t* rdram, gpr words, int32_t first, int32_t second) {
    const int32_t held = MEM_W(first * 4, words);
    MEM_W(first * 4, words) = MEM_W(second * 4, words);
    MEM_W(second * 4, words) = held;
}

static void sort_words(uint8_t* rdram, recomp_context* ctx, gpr words, int32_t left, int32_t right,
                       uint32_t compare) {
    while (left < right) {
        int32_t last = left;
        swap_words(rdram, words, left, (int32_t)((uint32_t)left + (uint32_t)right) / 2);
        for (int32_t i = left + 1; i <= right; ++i) {
            aero_guest_call(rdram, ctx, compare, MEM_W(i * 4, words), MEM_W(left * 4, words), ctx->r6, ctx->r7);
            if ((int32_t)ctx->r2 < 0) swap_words(rdram, words, ++last, i);
        }
        swap_words(rdram, words, left, last);
        sort_words(rdram, ctx, words, left, last - 1, compare);
        left = last + 1;
    }
}

void aero_sort_words(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x40);
    sort_words(rdram, ctx, ctx->r4, (int32_t)ctx->r5, (int32_t)ctx->r6, (uint32_t)ctx->r7);
    ctx->r29 = caller_stack;
}

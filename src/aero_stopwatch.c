#include "aero_guest_sdk.h"

enum { TIME_SIZE = 8 };

typedef struct {
    gpr high, low;
} Time;

static Time read_time(uint8_t* rdram, recomp_context* ctx) {
    LOOKUP_FUNC(AERO_ENTRY(osGetTime))(rdram, ctx);
    return (Time){ctx->r2, ctx->r3};
}

static gpr start_time(gpr watch) { return ADD32(START_TIMES, S32((uint32_t)watch * TIME_SIZE)); }

static void restart_stopwatch(uint8_t* rdram, recomp_context* ctx, gpr watch) {
    const Time now = read_time(rdram, ctx);
    POINTEE_W(start_time(watch)) = (int32_t)now.high;
    MEM_W(U64_LOW, start_time(watch)) = (int32_t)now.low;
}

void aero_restart_stopwatch(uint8_t* rdram, recomp_context* ctx) {
    const gpr watch = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    restart_stopwatch(rdram, ctx, watch);
    ctx->r29 = caller_stack;
}

void aero_read_stopwatch(uint8_t* rdram, recomp_context* ctx) {
    enum { MICROSECONDS = 1000000 };
    const gpr watch = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x30);
    if (GLOBAL_W(STOPWATCH_UNUSED) != 0) {
        GLOBAL_W(STOPWATCH_UNUSED) = 0;
        restart_stopwatch(rdram, ctx, watch);
    }
    const Time now = read_time(rdram, ctx);
    const gpr start = start_time(watch);
    const uint64_t started = (uint64_t)(uint32_t)POINTEE_W(start) << 32 | (uint32_t)MEM_W(U64_LOW, start);
    const uint64_t elapsed = ((uint64_t)(uint32_t)now.high << 32 | (uint32_t)now.low) - started;
    aero_guest_call(rdram, ctx, AERO_ENTRY_JP(aero_multiply_u64), S32(elapsed >> 32), S32(elapsed), 0, MICROSECONDS);
    aero_guest_call(rdram, ctx, AERO_ENTRY_JP(aero_divide_u64), ctx->r2, ctx->r3, GLOBAL_W(COUNTER_CLOCK_RATE),
                    MEM_W(U64_LOW, COUNTER_CLOCK_RATE));
    ctx->r29 = caller_stack;
}

void aero_read_time_twice(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    read_time(rdram, ctx);
    read_time(rdram, ctx);
    ctx->r29 = caller_stack;
}

void aero_time_matrix_work(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x70, MATRIX = 0x30, ANGLE = 0x42C80000, AXIS_Y = 0x3DCCCCCD };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr matrix = ADD32(ctx->r29, MATRIX);
    MEM_W(STACK_ARGUMENT(4), ctx->r29) = 0;
    aero_guest_call(rdram, ctx, AERO_ENTRY_JP(aero_matrix_rotate), matrix, ANGLE, 0, AXIS_Y);
    aero_guest_call(rdram, ctx, AERO_ENTRY_JP(aero_matrix_concatenate), matrix, matrix, matrix, ctx->r7);
    for (int i = 0; i < 2; ++i) {
        ctx->r4 = 0;
        LOOKUP_FUNC(AERO_ENTRY_JP(aero_sins))(rdram, ctx);
    }
    LOOKUP_FUNC(AERO_ENTRY_JP(aero_read_time_twice))(rdram, ctx);
    ctx->r29 = caller_stack;
}

void aero_ignore_time_reading(uint8_t* rdram, recomp_context* ctx) { (void)rdram; (void)ctx; }

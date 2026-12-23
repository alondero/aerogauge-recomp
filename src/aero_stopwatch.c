#include "aero_guest_sdk.h"

#define MULTIPLY_U64      0x8006D4E8u
#define DIVIDE_U64        0x8006D3E8u
#define START_TIMES       ((gpr)(int32_t)0x801A1240u)
#define STOPWATCH_UNUSED  ((gpr)(int32_t)0x80090D68u)
#define CLOCK_RATE        ((gpr)(int32_t)0x800915C0u)

typedef struct {
    gpr high, low;
} Time;

static Time read_time(uint8_t* rdram, recomp_context* ctx) {
    LOOKUP_FUNC(SDK_OS_GET_TIME)(rdram, ctx);
    return (Time){ctx->r2, ctx->r3};
}

static gpr start_time(gpr watch) { return ADD32(START_TIMES, S32((uint32_t)watch << 3)); }

static void restart_stopwatch(uint8_t* rdram, recomp_context* ctx, gpr watch) {
    const Time now = read_time(rdram, ctx);
    MEM_W(0, start_time(watch)) = (int32_t)now.high;
    MEM_W(4, start_time(watch)) = (int32_t)now.low;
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
    if (MEM_W(0, STOPWATCH_UNUSED) != 0) {
        MEM_W(0, STOPWATCH_UNUSED) = 0;
        restart_stopwatch(rdram, ctx, watch);
    }
    const Time now = read_time(rdram, ctx);
    const gpr start = start_time(watch);
    const uint64_t started = (uint64_t)(uint32_t)MEM_W(0, start) << 32 | (uint32_t)MEM_W(4, start);
    const uint64_t elapsed = ((uint64_t)(uint32_t)now.high << 32 | (uint32_t)now.low) - started;
    aero_guest_call(rdram, ctx, MULTIPLY_U64, S32(elapsed >> 32), S32(elapsed), 0, MICROSECONDS);
    aero_guest_call(rdram, ctx, DIVIDE_U64, ctx->r2, ctx->r3, MEM_W(0, CLOCK_RATE), MEM_W(4, CLOCK_RATE));
    ctx->r29 = caller_stack;
}

void aero_read_time_twice(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    read_time(rdram, ctx);
    read_time(rdram, ctx);
    ctx->r29 = caller_stack;
}

void aero_ignore_time_reading(uint8_t* rdram, recomp_context* ctx) { (void)rdram; (void)ctx; }

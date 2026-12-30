#include "sdk_kernel.h"

enum {
    STACK_HEADROOM = 0x10,
    INITIAL_STATUS_REGISTER = 0xFF03,
    INITIAL_RCP_MASK = 0x3F,
};

void sdk_osCreateThread(uint8_t* rdram, recomp_context* ctx) {
    const gpr thread = ctx->r4;
    const int64_t argument = (int32_t)ctx->r7;
    const int64_t stack = MEM_W(STACK_ARGUMENT(4), ctx->r29);
    const int32_t priority = MEM_W(STACK_ARGUMENT(5), ctx->r29);
    const gpr caller_stack = aero_guest_enter(ctx, 0x28);
    MEM_W(THREAD_ID, thread) = (int32_t)ctx->r5;
    MEM_W(THREAD_PRIORITY, thread) = priority;
    MEM_W(THREAD_NEXT, thread) = 0;
    MEM_W(THREAD_QUEUE, thread) = 0;
    MEM_W(THREAD_PROGRAM_COUNTER, thread) = (int32_t)ctx->r6;
    sdk_store_u64(rdram, thread, THREAD_ARGUMENT, (uint64_t)argument);
    sdk_store_u64(rdram, thread, THREAD_STACK_POINTER, (uint64_t)(stack - STACK_HEADROOM));
    sdk_store_u64(rdram, thread, THREAD_RETURN_ADDRESS, THREAD_CLEANUP);
    MEM_W(THREAD_STATUS_REGISTER, thread) = INITIAL_STATUS_REGISTER;
    MEM_W(THREAD_RCP_MASK, thread) = INITIAL_RCP_MASK;
    MEM_W(THREAD_FLOAT_STATUS, thread) = DEFAULT_FLOAT_STATUS;
    MEM_W(THREAD_FLOAT_USED, thread) = 0;
    MEM_H(THREAD_STATE, thread) = THREAD_STOPPED;
    MEM_H(THREAD_FLAGS, thread) = 0;
    const gpr status = disable_interrupts(rdram, ctx);
    MEM_W(THREAD_NEXT_ACTIVE, thread) = GLOBAL_W(ACTIVE_THREADS);
    GLOBAL_W(ACTIVE_THREADS) = (int32_t)thread;
    restore_interrupts(rdram, ctx, status);
    ctx->r29 = caller_stack;
}

static void enqueue_thread(uint8_t* rdram, recomp_context* ctx, gpr queue, gpr thread) {
    sdk_call_2(rdram, ctx, AERO_ENTRY(aero_enqueue_thread), queue, thread);
}

static void make_runnable(uint8_t* rdram, recomp_context* ctx, gpr thread) {
    MEM_H(THREAD_STATE, thread) = THREAD_RUNNABLE;
    enqueue_thread(rdram, ctx, RUN_QUEUE, thread);
}

static void resume_stopped_thread(uint8_t* rdram, recomp_context* ctx, gpr thread) {
    const gpr queue = MEM_W(THREAD_QUEUE, thread);
    if (queue == 0 || queue == RUN_QUEUE) {
        make_runnable(rdram, ctx, thread);
        return;
    }
    MEM_H(THREAD_STATE, thread) = THREAD_WAITING;
    enqueue_thread(rdram, ctx, MEM_W(THREAD_QUEUE, thread), thread);
    const gpr first = sdk_call_1(rdram, ctx, AERO_ENTRY(aero_pop_thread), MEM_W(THREAD_QUEUE, thread));
    enqueue_thread(rdram, ctx, RUN_QUEUE, first);
}

static void yield_to_higher_priority(uint8_t* rdram, recomp_context* ctx) {
    const gpr running = GLOBAL_W(RUNNING_THREAD);
    const gpr next = GLOBAL_W(RUN_QUEUE);
    if (MEM_W(THREAD_PRIORITY, running) >= MEM_W(THREAD_PRIORITY, next)) return;
    suspend_running_thread(rdram, ctx, RUN_QUEUE, THREAD_RUNNABLE);
}

void sdk_osStartThread(uint8_t* rdram, recomp_context* ctx) {
    const gpr thread = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x28);
    const gpr status = disable_interrupts(rdram, ctx);
    const uint16_t state = MEM_HU(THREAD_STATE, thread);
    if (state == THREAD_STOPPED) resume_stopped_thread(rdram, ctx, thread);
    if (state == THREAD_WAITING) make_runnable(rdram, ctx, thread);
    if (GLOBAL_W(RUNNING_THREAD) == 0) sdk_call(rdram, ctx, AERO_ENTRY(aero_dispatch_next_thread));
    else yield_to_higher_priority(rdram, ctx);
    restore_interrupts(rdram, ctx, status);
    ctx->r29 = caller_stack;
}

void sdk_osSetThreadPri(uint8_t* rdram, recomp_context* ctx) {
    gpr thread = ctx->r4;
    const int32_t priority = (int32_t)ctx->r5;
    const gpr caller_stack = aero_guest_enter(ctx, 0x28);
    const gpr status = disable_interrupts(rdram, ctx);
    if (thread == 0) thread = GLOBAL_W(RUNNING_THREAD);
    if (MEM_W(THREAD_PRIORITY, thread) != priority) {
        MEM_W(THREAD_PRIORITY, thread) = priority;
        if (thread != (gpr)GLOBAL_W(RUNNING_THREAD) && MEM_HU(THREAD_STATE, thread) != THREAD_STOPPED) {
            sdk_call_2(rdram, ctx, AERO_ENTRY(aero_dequeue_thread), MEM_W(THREAD_QUEUE, thread), thread);
            enqueue_thread(rdram, ctx, MEM_W(THREAD_QUEUE, thread), thread);
        }
        yield_to_higher_priority(rdram, ctx);
    }
    restore_interrupts(rdram, ctx, status);
    ctx->r29 = caller_stack;
}

void sdk_osGetThreadPri(uint8_t* rdram, recomp_context* ctx) {
    const gpr thread = ctx->r4 != 0 ? ctx->r4 : (gpr)GLOBAL_W(RUNNING_THREAD);
    ctx->r2 = MEM_W(THREAD_PRIORITY, thread);
}

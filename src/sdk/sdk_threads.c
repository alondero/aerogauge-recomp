#include "sdk_kernel.h"

#define ACTIVE_THREADS AERO_GUEST(0x8009487Cu, 0x8009234Cu)
#define THREAD_CLEANUP AERO_GUEST(0x800711A0u, 0x80071370u)

enum {
    CONTEXT_ARGUMENT = 0x38,
    CONTEXT_STACK = 0xF0,
    CONTEXT_RETURN = 0x100,
    CONTEXT_STATUS = 0x118,
    CONTEXT_COUNTER = 0x11C,
    CONTEXT_RCP_MASK = 0x128,
    CONTEXT_FLOAT_STATUS = 0x12C,
    THREAD_FLOAT_USED = 0x18,

    STACK_HEADROOM = 0x10,
    INITIAL_STATUS = 0xFF03,
    INITIAL_RCP_MASK = 0x3F,
    INITIAL_FLOAT_STATUS = 0x01000800,
};

void sdk_osCreateThread(uint8_t* rdram, recomp_context* ctx) {
    const gpr thread = ctx->r4;
    const int64_t argument = (int32_t)ctx->r7;
    const int64_t stack = MEM_W(0x10, ctx->r29);
    const int32_t priority = MEM_W(0x14, ctx->r29);
    const gpr caller_stack = aero_guest_enter(ctx, 0x28);
    MEM_W(THREAD_ID, thread) = (int32_t)ctx->r5;
    MEM_W(THREAD_PRIORITY, thread) = priority;
    MEM_W(THREAD_NEXT, thread) = 0;
    MEM_W(THREAD_QUEUE, thread) = 0;
    MEM_W(CONTEXT_COUNTER, thread) = (int32_t)ctx->r6;
    sdk_store_u64(rdram, thread, CONTEXT_ARGUMENT, (uint64_t)argument);
    sdk_store_u64(rdram, thread, CONTEXT_STACK, (uint64_t)(stack - STACK_HEADROOM));
    sdk_store_u64(rdram, thread, CONTEXT_RETURN, THREAD_CLEANUP);
    MEM_W(CONTEXT_STATUS, thread) = INITIAL_STATUS;
    MEM_W(CONTEXT_RCP_MASK, thread) = INITIAL_RCP_MASK;
    MEM_W(CONTEXT_FLOAT_STATUS, thread) = INITIAL_FLOAT_STATUS;
    MEM_W(THREAD_FLOAT_USED, thread) = 0;
    MEM_H(THREAD_STATE, thread) = THREAD_STOPPED;
    MEM_H(THREAD_FLAGS, thread) = 0;
    const gpr status = disable_interrupts(rdram, ctx);
    MEM_W(THREAD_NEXT_ACTIVE, thread) = MEM_W(0, ACTIVE_THREADS);
    MEM_W(0, ACTIVE_THREADS) = (int32_t)thread;
    restore_interrupts(rdram, ctx, status);
    ctx->r29 = caller_stack;
}

static void enqueue_thread(uint8_t* rdram, recomp_context* ctx, gpr queue, gpr thread) {
    sdk_call_2(rdram, ctx, ENQUEUE_THREAD, queue, thread);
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
    const gpr first = sdk_call_1(rdram, ctx, POP_THREAD, MEM_W(THREAD_QUEUE, thread));
    enqueue_thread(rdram, ctx, RUN_QUEUE, first);
}

static void yield_to_higher_priority(uint8_t* rdram, recomp_context* ctx) {
    const gpr running = MEM_W(0, RUNNING_THREAD);
    const gpr next = MEM_W(0, RUN_QUEUE);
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
    if (MEM_W(0, RUNNING_THREAD) == 0) sdk_call(rdram, ctx, DISPATCH_THREAD);
    else yield_to_higher_priority(rdram, ctx);
    restore_interrupts(rdram, ctx, status);
    ctx->r29 = caller_stack;
}

void sdk_osSetThreadPri(uint8_t* rdram, recomp_context* ctx) {
    gpr thread = ctx->r4;
    const int32_t priority = (int32_t)ctx->r5;
    const gpr caller_stack = aero_guest_enter(ctx, 0x28);
    const gpr status = disable_interrupts(rdram, ctx);
    if (thread == 0) thread = MEM_W(0, RUNNING_THREAD);
    if (MEM_W(THREAD_PRIORITY, thread) != priority) {
        MEM_W(THREAD_PRIORITY, thread) = priority;
        if (thread != (gpr)MEM_W(0, RUNNING_THREAD) && MEM_HU(THREAD_STATE, thread) != THREAD_STOPPED) {
            sdk_call_2(rdram, ctx, DEQUEUE_THREAD, MEM_W(THREAD_QUEUE, thread), thread);
            enqueue_thread(rdram, ctx, MEM_W(THREAD_QUEUE, thread), thread);
        }
        yield_to_higher_priority(rdram, ctx);
    }
    restore_interrupts(rdram, ctx, status);
    ctx->r29 = caller_stack;
}

void sdk_osGetThreadPri(uint8_t* rdram, recomp_context* ctx) {
    const gpr thread = ctx->r4 != 0 ? ctx->r4 : (gpr)MEM_W(0, RUNNING_THREAD);
    ctx->r2 = MEM_W(THREAD_PRIORITY, thread);
}

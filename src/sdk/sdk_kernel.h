#ifndef SDK_KERNEL_H
#define SDK_KERNEL_H

#include "../aero_guest_sdk.h"

#define DISABLE_INTERRUPTS AERO_ADDR(0x80070860u, 0x80070A40u)
#define RESTORE_INTERRUPTS AERO_ADDR(0x80070880u, 0x80070A60u)
#define SUSPEND_THREAD     AERO_ADDR(0x80070ECCu, 0x8007109Cu)
#define ENQUEUE_THREAD     AERO_ADDR(0x80070FCCu, 0x8007119Cu)
#define POP_THREAD         AERO_ADDR(0x80071014u, 0x800711E4u)
#define DEQUEUE_THREAD     AERO_ADDR(0x800707F0u, 0x800709D0u)
#define DISPATCH_THREAD    AERO_ADDR(0x80071024u, 0x800711F4u)
#define MULTIPLY_U64       AERO_ADDR(0x8006C6A8u, 0x8006D4E8u)
#define DIVIDE_U64         AERO_ADDR(0x8006C5A8u, 0x8006D3E8u)

#define RUN_QUEUE          AERO_GUEST(0x80094878u, 0x80092348u)
#define RUNNING_THREAD     AERO_GUEST(0x80094880u, 0x80092350u)
#define CLOCK_RATE         AERO_GUEST(0x80094820u, 0x800915C0u)
#define VIDEO_CLOCK        AERO_GUEST(0x80094828u, 0x800923E8u)

enum {
    THREAD_NEXT = 0x00,
    THREAD_PRIORITY = 0x04,
    THREAD_QUEUE = 0x08,
    THREAD_NEXT_ACTIVE = 0x0C,
    THREAD_STATE = 0x10,
    THREAD_FLAGS = 0x12,
    THREAD_ID = 0x14,
    THREAD_STOPPED = 1,
    THREAD_RUNNABLE = 2,
    THREAD_WAITING = 8,

    MANAGER_ACTIVE = 0x00,
    MANAGER_THREAD = 0x04,
    MANAGER_COMMAND_QUEUE = 0x08,
    MANAGER_EVENT_QUEUE = 0x0C,
    MANAGER_ACCESS_QUEUE = 0x10,
    MANAGER_DMA = 0x14,
    MANAGER_DEVICE_DMA = 0x18,
    MANAGER_STACK_SIZE = 0x1000,

    PRIORITY_UNCHANGED = -1,
};

static inline gpr sdk_call(uint8_t* rdram, recomp_context* ctx, uint32_t function) {
    LOOKUP_FUNC(function)(rdram, ctx);
    return ctx->r2;
}

static inline gpr sdk_call_1(uint8_t* rdram, recomp_context* ctx, uint32_t function, gpr argument) {
    ctx->r4 = argument;
    return sdk_call(rdram, ctx, function);
}

static inline gpr sdk_call_2(uint8_t* rdram, recomp_context* ctx, uint32_t function, gpr first, gpr second) {
    ctx->r5 = second;
    return sdk_call_1(rdram, ctx, function, first);
}

static inline gpr sdk_call_3(uint8_t* rdram, recomp_context* ctx, uint32_t function, gpr first, gpr second,
                             gpr third) {
    ctx->r6 = third;
    return sdk_call_2(rdram, ctx, function, first, second);
}

static inline gpr disable_interrupts(uint8_t* rdram, recomp_context* ctx) {
    return sdk_call(rdram, ctx, DISABLE_INTERRUPTS);
}

static inline void restore_interrupts(uint8_t* rdram, recomp_context* ctx, gpr status) {
    sdk_call_1(rdram, ctx, RESTORE_INTERRUPTS, status);
}

static inline void suspend_running_thread(uint8_t* rdram, recomp_context* ctx, gpr queue, int16_t state) {
    MEM_H(THREAD_STATE, MEM_W(0, RUNNING_THREAD)) = state;
    sdk_call_1(rdram, ctx, SUSPEND_THREAD, queue);
}

static inline uint64_t sdk_wide_result(const recomp_context* ctx) {
    return (uint64_t)(uint32_t)ctx->r2 << 32 | (uint32_t)ctx->r3;
}

static inline uint64_t sdk_load_u64(uint8_t* rdram, gpr base, int32_t offset) {
    return (uint64_t)(uint32_t)MEM_W(offset, base) << 32 | (uint32_t)MEM_W(offset + 4, base);
}

static inline void sdk_store_u64(uint8_t* rdram, gpr base, int32_t offset, uint64_t value) {
    MEM_W(offset, base) = (int32_t)(value >> 32);
    MEM_W(offset + 4, base) = (int32_t)value;
}

static inline uint64_t microseconds_to_cycles(uint8_t* rdram, recomp_context* ctx, int32_t microseconds) {
    enum { MICROSECONDS_PER_SECOND = 1000000 };
    const uint64_t rate = sdk_load_u64(rdram, CLOCK_RATE, 0);
    aero_guest_call(rdram, ctx, MULTIPLY_U64, 0, microseconds, S32(rate >> 32), S32(rate));
    aero_guest_call(rdram, ctx, DIVIDE_U64, ctx->r2, ctx->r3, 0, MICROSECONDS_PER_SECOND);
    return sdk_wide_result(ctx);
}

typedef struct {
    gpr timer, queue, message;
} Delay;

static inline void wait_cycles(uint8_t* rdram, recomp_context* ctx, Delay delay, uint64_t cycles) {
    sdk_store_u64(rdram, ctx->r29, 0x10, 0);
    MEM_W(0x18, ctx->r29) = (int32_t)delay.queue;
    MEM_W(0x1C, ctx->r29) = (int32_t)delay.message;
    aero_guest_call(rdram, ctx, SDK_OS_SET_TIMER, delay.timer, ctx->r5, S32(cycles >> 32), S32(cycles));
}

static inline int32_t raise_priority(uint8_t* rdram, recomp_context* ctx, int32_t wanted) {
    const int32_t current = (int32_t)sdk_call_1(rdram, ctx, SDK_OS_GET_THREAD_PRI, 0);
    if (current >= wanted) return PRIORITY_UNCHANGED;
    sdk_call_2(rdram, ctx, SDK_OS_SET_THREAD_PRI, 0, wanted);
    return current;
}

static inline void return_to_priority(uint8_t* rdram, recomp_context* ctx, int32_t previous) {
    if (previous != PRIORITY_UNCHANGED) sdk_call_2(rdram, ctx, SDK_OS_SET_THREAD_PRI, 0, previous);
}

typedef struct {
    gpr thread, stack;
    uint32_t entry;
    gpr manager;
    int32_t priority;
} ManagerThread;

static inline void create_manager_thread(uint8_t* rdram, recomp_context* ctx, ManagerThread manager) {
    MEM_W(0x10, ctx->r29) = (int32_t)ADD32(manager.stack, MANAGER_STACK_SIZE);
    MEM_W(0x14, ctx->r29) = manager.priority;
    aero_guest_call(rdram, ctx, SDK_OS_CREATE_THREAD, manager.thread, 0, (gpr)(int32_t)manager.entry, manager.manager);
}

#endif

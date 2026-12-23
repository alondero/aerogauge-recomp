#include "aero_guest_sdk.h"

#define DISABLE_INTERRUPTS AERO_ADDR(0x80070860u, 0x80070A40u)
#define RESTORE_INTERRUPTS AERO_ADDR(0x80070880u, 0x80070A60u)
#define SUSPEND_THREAD     AERO_ADDR(0x80070ECCu, 0x8007109Cu)
#define DISPATCH_THREAD    AERO_ADDR(0x80071024u, 0x800711F4u)
#define SET_COMPARE        AERO_ADDR(0x8007B830u, 0x8007B3C0u)
#define FORMAT_ARGUMENTS   AERO_ADDR(0x800766C0u, 0x800769E0u)
#define DISCARD_TEXT       AERO_GUEST(0x8006CD00u, 0x8006DDE0u)

#define INTERRUPT_MASK     AERO_GUEST(0x80094830u, 0x800915CCu)
#define CARTRIDGE_MANAGER  AERO_GUEST(0x80094840u, 0x80092320u)
#define RUN_QUEUE          AERO_GUEST(0x80094878u, 0x80092348u)
#define ACTIVE_THREADS     AERO_GUEST(0x8009487Cu, 0x8009234Cu)
#define RUNNING_THREAD     AERO_GUEST(0x80094880u, 0x80092350u)
#define TIMER_LIST         AERO_GUEST(0x80094BE0u, 0x80092720u)
#define VIDEO_STATE        AERO_GUEST(0x80094C50u, 0x800923E0u)
#define CARTRIDGE_READY    AERO_GUEST(0x80094C60u, 0x80092730u)
#define TASK_COPY          AERO_GUEST(0x801AC0D0u, 0x801A8EC0u)
#define SYSTEM_TIME        AERO_GUEST(0x801AD330u, 0x801AB150u)
#define LAST_TIMER_COUNT   AERO_GUEST(0x801AD340u, 0x801AB160u)
#define CARTRIDGE_MESSAGES AERO_GUEST(0x801AD490u, 0x801AB170u)
#define CARTRIDGE_QUEUE    AERO_GUEST(0x801AD498u, 0x801AB178u)

enum {
    THREAD_NEXT = 0x00,
    THREAD_PRIORITY = 0x04,
    THREAD_QUEUE = 0x08,
    THREAD_NEXT_ACTIVE = 0x0C,
    THREAD_STATE = 0x10,
    LIST_END_PRIORITY = -1,
    THREAD_STOPPED = 1,
    THREAD_RUNNABLE = 2,

    TIMER_NEXT = 0x00,
    TIMER_PREVIOUS = 0x04,
    TIMER_INTERVAL = 0x08,
    TIMER_REMAINING = 0x10,
    TIMER_QUEUE = 0x18,
    TIMER_MESSAGE = 0x1C,

    MANAGER_ACTIVE = 0x00,
    MANAGER_COMMAND_QUEUE = 0x08,
};

static gpr disable_interrupts(uint8_t* rdram, recomp_context* ctx) {
    LOOKUP_FUNC(DISABLE_INTERRUPTS)(rdram, ctx);
    return ctx->r2;
}

static void restore_interrupts(uint8_t* rdram, recomp_context* ctx, gpr status) {
    ctx->r4 = status;
    LOOKUP_FUNC(RESTORE_INTERRUPTS)(rdram, ctx);
}

static void dequeue_thread(uint8_t* rdram, gpr queue, gpr thread) {
    gpr previous = queue;
    for (gpr waiting = MEM_W(THREAD_NEXT, previous); waiting != 0; waiting = MEM_W(THREAD_NEXT, previous)) {
        if (waiting == thread) {
            MEM_W(THREAD_NEXT, previous) = MEM_W(THREAD_NEXT, thread);
            return;
        }
        previous = waiting;
    }
}

void aero_dequeue_thread(uint8_t* rdram, recomp_context* ctx) { dequeue_thread(rdram, ctx->r4, ctx->r5); }

void aero_enqueue_thread(uint8_t* rdram, recomp_context* ctx) {
    const gpr queue = ctx->r4;
    const gpr thread = ctx->r5;
    const int32_t priority = MEM_W(THREAD_PRIORITY, thread);
    gpr previous = queue;
    gpr waiting = MEM_W(THREAD_NEXT, queue);
    while (MEM_W(THREAD_PRIORITY, waiting) >= priority) {
        previous = waiting;
        waiting = MEM_W(THREAD_NEXT, waiting);
    }
    MEM_W(THREAD_NEXT, thread) = MEM_W(THREAD_NEXT, previous);
    MEM_W(THREAD_NEXT, previous) = (int32_t)thread;
    MEM_W(THREAD_QUEUE, thread) = (int32_t)queue;
}

void aero_pop_thread(uint8_t* rdram, recomp_context* ctx) {
    const gpr queue = ctx->r4;
    const gpr thread = MEM_W(THREAD_NEXT, queue);
    MEM_W(THREAD_NEXT, queue) = MEM_W(THREAD_NEXT, thread);
    ctx->r2 = thread;
}

static void remove_active_thread(uint8_t* rdram, gpr thread) {
    gpr active = MEM_W(0, ACTIVE_THREADS);
    if (active == thread) {
        MEM_W(0, ACTIVE_THREADS) = MEM_W(THREAD_NEXT_ACTIVE, active);
        return;
    }
    while (aero_japan || MEM_W(THREAD_PRIORITY, active) != LIST_END_PRIORITY) {
        const gpr next = MEM_W(THREAD_NEXT_ACTIVE, active);
        if (aero_japan && next == 0) return;
        if (next == thread) {
            MEM_W(THREAD_NEXT_ACTIVE, active) = MEM_W(THREAD_NEXT_ACTIVE, thread);
            return;
        }
        active = next;
    }
}

void aero_destroy_thread(uint8_t* rdram, recomp_context* ctx) {
    gpr thread = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x38);
    const gpr status = disable_interrupts(rdram, ctx);
    if (thread == 0) thread = MEM_W(0, RUNNING_THREAD);
    else if (MEM_HU(THREAD_STATE, thread) != THREAD_STOPPED) {
        dequeue_thread(rdram, MEM_W(THREAD_QUEUE, thread), thread);
    }
    remove_active_thread(rdram, thread);
    if (thread == (gpr)MEM_W(0, RUNNING_THREAD)) LOOKUP_FUNC(DISPATCH_THREAD)(rdram, ctx);
    restore_interrupts(rdram, ctx, status);
    ctx->r29 = caller_stack;
}

void aero_yield_thread(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x28);
    const gpr status = disable_interrupts(rdram, ctx);
    MEM_H(THREAD_STATE, MEM_W(0, RUNNING_THREAD)) = THREAD_RUNNABLE;
    ctx->r4 = RUN_QUEUE;
    LOOKUP_FUNC(SUSPEND_THREAD)(rdram, ctx);
    restore_interrupts(rdram, ctx, status);
    ctx->r29 = caller_stack;
}

void aero_enable_interrupt_sources(uint8_t* rdram, recomp_context* ctx) {
    const int32_t sources = (int32_t)ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x28);
    const gpr status = disable_interrupts(rdram, ctx);
    MEM_W(0, INTERRUPT_MASK) = MEM_W(0, INTERRUPT_MASK) | sources;
    restore_interrupts(rdram, ctx, status);
    ctx->r29 = caller_stack;
}

void aero_disable_interrupt_sources(uint8_t* rdram, recomp_context* ctx) {
    enum { ALWAYS_ENABLED = 0x401 };
    const int32_t sources = (int32_t)ctx->r4 & ~ALWAYS_ENABLED;
    const gpr caller_stack = aero_guest_enter(ctx, 0x28);
    const gpr status = disable_interrupts(rdram, ctx);
    MEM_W(0, INTERRUPT_MASK) = MEM_W(0, INTERRUPT_MASK) & ~sources;
    restore_interrupts(rdram, ctx, status);
    ctx->r29 = caller_stack;
}

static uint64_t load_u64(uint8_t* rdram, gpr base, int32_t offset) {
    return (uint64_t)(uint32_t)MEM_W(offset, base) << 32 | (uint32_t)MEM_W(offset + 4, base);
}

static void store_u64(uint8_t* rdram, gpr base, int32_t offset, uint64_t value) {
    MEM_W(offset + 4, base) = (int32_t)value;
    MEM_W(offset, base) = (int32_t)(value >> 32);
}

void aero_init_timer_list(uint8_t* rdram, recomp_context* ctx) {
    enum { SYSTEM_TIME_WORDS = 4 };
    (void)ctx;
    for (int32_t i = 0; i < SYSTEM_TIME_WORDS; ++i) MEM_W(i * 4, SYSTEM_TIME) = 0;
    const gpr list = MEM_W(0, TIMER_LIST);
    MEM_W(TIMER_PREVIOUS, list) = (int32_t)list;
    MEM_W(TIMER_NEXT, list) = (int32_t)list;
    store_u64(rdram, list, TIMER_REMAINING, 0);
    store_u64(rdram, list, TIMER_INTERVAL, 0);
    MEM_W(TIMER_QUEUE, list) = 0;
    MEM_W(TIMER_MESSAGE, list) = 0;
}

static uint64_t insert_timer(uint8_t* rdram, recomp_context* ctx, gpr timer) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x38);
    ctx->r4 = timer;
    const gpr status = disable_interrupts(rdram, ctx);
    const gpr list = MEM_W(0, TIMER_LIST);
    gpr next = MEM_W(TIMER_NEXT, list);
    uint64_t remaining = load_u64(rdram, timer, TIMER_REMAINING);
    while (next != list && remaining > load_u64(rdram, next, TIMER_REMAINING)) {
        remaining -= load_u64(rdram, next, TIMER_REMAINING);
        next = MEM_W(TIMER_NEXT, next);
    }
    store_u64(rdram, timer, TIMER_REMAINING, remaining);
    if (next != (gpr)MEM_W(0, TIMER_LIST)) {
        store_u64(rdram, next, TIMER_REMAINING, load_u64(rdram, next, TIMER_REMAINING) - remaining);
    }
    MEM_W(TIMER_NEXT, timer) = (int32_t)next;
    MEM_W(TIMER_PREVIOUS, timer) = MEM_W(TIMER_PREVIOUS, next);
    MEM_W(TIMER_NEXT, MEM_W(TIMER_PREVIOUS, next)) = (int32_t)timer;
    MEM_W(TIMER_PREVIOUS, next) = (int32_t)timer;
    restore_interrupts(rdram, ctx, status);
    ctx->r29 = caller_stack;
    return remaining;
}

void aero_insert_timer(uint8_t* rdram, recomp_context* ctx) {
    const uint64_t remaining = insert_timer(rdram, ctx, ctx->r4);
    ctx->r2 = S32(remaining >> 32);
    ctx->r3 = S32(remaining);
}

static void unlink_timer(uint8_t* rdram, gpr timer) {
    MEM_W(TIMER_NEXT, MEM_W(TIMER_PREVIOUS, timer)) = MEM_W(TIMER_NEXT, timer);
    MEM_W(TIMER_PREVIOUS, MEM_W(TIMER_NEXT, timer)) = MEM_W(TIMER_PREVIOUS, timer);
    MEM_W(TIMER_NEXT, timer) = 0;
    MEM_W(TIMER_PREVIOUS, timer) = 0;
}

static uint32_t take_elapsed_count(uint8_t* rdram, recomp_context* ctx) {
    LOOKUP_FUNC(SDK_OS_GET_COUNT)(rdram, ctx);
    const uint32_t count = (uint32_t)ctx->r2;
    const uint32_t elapsed = count - (uint32_t)MEM_W(0, LAST_TIMER_COUNT);
    MEM_W(0, LAST_TIMER_COUNT) = (int32_t)count;
    return elapsed;
}

static void run_timers(uint8_t* rdram, recomp_context* ctx) {
    if (MEM_W(TIMER_NEXT, MEM_W(0, TIMER_LIST)) == MEM_W(0, TIMER_LIST)) return;
    for (;;) {
        const gpr list = MEM_W(0, TIMER_LIST);
        const gpr timer = MEM_W(TIMER_NEXT, list);
        if (timer == list) {
            ctx->r4 = 0;
            LOOKUP_FUNC(SET_COMPARE)(rdram, ctx);
            MEM_W(0, LAST_TIMER_COUNT) = 0;
            return;
        }
        const uint32_t elapsed = take_elapsed_count(rdram, ctx);
        const uint64_t remaining = load_u64(rdram, timer, TIMER_REMAINING);
        if (remaining > elapsed) {
            store_u64(rdram, timer, TIMER_REMAINING, remaining - elapsed);
            ctx->r4 = MEM_W(TIMER_REMAINING, timer);
            ctx->r5 = MEM_W(TIMER_REMAINING + 4, timer);
            LOOKUP_FUNC(SDK_OS_SET_TIME)(rdram, ctx);
            return;
        }
        unlink_timer(rdram, timer);
        const gpr queue = MEM_W(TIMER_QUEUE, timer);
        if (queue != 0) {
            aero_guest_call(rdram, ctx, SDK_OS_SEND_MESG, queue, MEM_W(TIMER_MESSAGE, timer), OS_MESG_NOBLOCK,
                            ctx->r7);
        }
        const uint64_t interval = load_u64(rdram, timer, TIMER_INTERVAL);
        if (interval != 0) {
            store_u64(rdram, timer, TIMER_REMAINING, interval);
            insert_timer(rdram, ctx, timer);
        }
    }
}

void aero_run_timers(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x28);
    run_timers(rdram, ctx);
    ctx->r29 = caller_stack;
}

void aero_current_video_state(uint8_t* rdram, recomp_context* ctx) { ctx->r2 = MEM_W(0, VIDEO_STATE); }

void aero_cartridge_command_queue(uint8_t* rdram, recomp_context* ctx) {
    const int active = MEM_W(MANAGER_ACTIVE, CARTRIDGE_MANAGER) != 0;
    ctx->r2 = active ? MEM_W(MANAGER_COMMAND_QUEUE, CARTRIDGE_MANAGER) : 0;
}

enum { LARGEST_BLOCK = 32 };

static void move_block(uint8_t* rdram, gpr source, gpr target, uint32_t size) {
    int8_t bytes[LARGEST_BLOCK];
    for (uint32_t i = 0; i < size; ++i) bytes[i] = MEM_B(i, source);
    for (uint32_t i = 0; i < size; ++i) MEM_B(i, target) = bytes[i];
}

static uint32_t block_size(uint32_t count, int aligned) {
    static const uint8_t k_sizes[] = {LARGEST_BLOCK, 16, 4};
    for (size_t i = 0; aligned && i < sizeof(k_sizes); ++i) {
        if (count >= k_sizes[i]) return k_sizes[i];
    }
    return 1;
}

static void move_memory(uint8_t* rdram, gpr source, gpr target, uint32_t count) {
    const int backward = (int64_t)source < (int64_t)target && (int64_t)target < (int64_t)ADD32(source, count);
    const int aligned = count >= 16 && (source & 3) == (target & 3);
    const uint32_t misalignment = (backward ? source + count : 0 - source) & 3;
    uint32_t size = aligned && misalignment != 0 ? misalignment : block_size(count, aligned);
    uint32_t moved = 0;
    while (moved < count) {
        const uint32_t offset = backward ? count - moved - size : moved;
        move_block(rdram, ADD32(source, offset), ADD32(target, offset), size);
        moved += size;
        size = block_size(count - moved, aligned);
    }
}

void aero_move_memory(uint8_t* rdram, recomp_context* ctx) {
    const gpr target = ctx->r5;
    if (target != ctx->r4) move_memory(rdram, ctx->r4, target, (uint32_t)ctx->r6);
    ctx->r2 = target;
}

void aero_copy_task_for_hardware(uint8_t* rdram, recomp_context* ctx) {
    enum { TASK_SIZE = 0x40 };
    static const uint8_t k_pointers[] = {0x10, 0x18, 0x20, 0x28, 0x2C, 0x30, 0x38};
    const gpr caller_stack = aero_guest_enter(ctx, AERO_ADDR(0x20, 0x18));
    aero_guest_call(rdram, ctx, AERO_ADDR(0x80078360u, 0x80078BD0u), ctx->r4, TASK_COPY, TASK_SIZE, ctx->r7);
    for (size_t i = 0; i < sizeof(k_pointers); ++i) {
        const gpr address = MEM_W(k_pointers[i], TASK_COPY);
        if (address == 0) continue;
        ctx->r4 = address;
        LOOKUP_FUNC(SDK_OS_VIRTUAL_TO_PHYSICAL)(rdram, ctx);
        MEM_W(k_pointers[i], TASK_COPY) = (int32_t)ctx->r2;
    }
    ctx->r2 = TASK_COPY;
    ctx->r29 = caller_stack;
}

static void release_cartridge(uint8_t* rdram, recomp_context* ctx) {
    aero_guest_call(rdram, ctx, SDK_OS_SEND_MESG, CARTRIDGE_QUEUE, 0, OS_MESG_NOBLOCK, ctx->r7);
}

static void create_cartridge_lock(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    MEM_W(0, CARTRIDGE_READY) = 1;
    aero_guest_call(rdram, ctx, SDK_OS_CREATE_MESG_QUEUE, CARTRIDGE_QUEUE, CARTRIDGE_MESSAGES, 1, ctx->r7);
    release_cartridge(rdram, ctx);
    ctx->r29 = caller_stack;
}

void aero_create_cartridge_lock(uint8_t* rdram, recomp_context* ctx) { create_cartridge_lock(rdram, ctx); }

void aero_acquire_cartridge(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x20, MESSAGE = 0x1C };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    if (MEM_W(0, CARTRIDGE_READY) == 0) create_cartridge_lock(rdram, ctx);
    aero_guest_call(rdram, ctx, SDK_OS_RECV_MESG, CARTRIDGE_QUEUE, ADD32(ctx->r29, MESSAGE), OS_MESG_BLOCK, ctx->r7);
    ctx->r29 = caller_stack;
}

void aero_release_cartridge(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    release_cartridge(rdram, ctx);
    ctx->r29 = caller_stack;
}

void aero_discard_text(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    if (aero_japan) ctx->r2 = 1;
}

void aero_print_debug_text(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x20 };
    if (!aero_japan) return;
    const gpr format = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr arguments = ADD32(caller_stack, 4);
    MEM_W(0, arguments) = (int32_t)ctx->r5;
    MEM_W(4, arguments) = (int32_t)ctx->r6;
    MEM_W(8, arguments) = (int32_t)ctx->r7;
    aero_guest_call(rdram, ctx, FORMAT_ARGUMENTS, DISCARD_TEXT, 0, format, arguments);
    ctx->r29 = caller_stack;
}

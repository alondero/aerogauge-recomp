#include "sdk/sdk_kernel.h"

enum { LIST_END_PRIORITY = -1 };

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
    gpr active = GLOBAL_W(ACTIVE_THREADS);
    if (active == thread) {
        GLOBAL_W(ACTIVE_THREADS) = MEM_W(THREAD_NEXT_ACTIVE, active);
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
    if (thread == 0) thread = GLOBAL_W(RUNNING_THREAD);
    else if (MEM_HU(THREAD_STATE, thread) != THREAD_STOPPED) {
        dequeue_thread(rdram, MEM_W(THREAD_QUEUE, thread), thread);
    }
    remove_active_thread(rdram, thread);
    if (thread == (gpr)GLOBAL_W(RUNNING_THREAD)) LOOKUP_FUNC(AERO_ENTRY(aero_dispatch_next_thread))(rdram, ctx);
    restore_interrupts(rdram, ctx, status);
    ctx->r29 = caller_stack;
}

void aero_yield_thread(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x28);
    const gpr status = disable_interrupts(rdram, ctx);
    MEM_H(THREAD_STATE, GLOBAL_W(RUNNING_THREAD)) = THREAD_RUNNABLE;
    ctx->r4 = RUN_QUEUE;
    LOOKUP_FUNC(AERO_ENTRY(aero_suspend_running_thread))(rdram, ctx);
    restore_interrupts(rdram, ctx, status);
    ctx->r29 = caller_stack;
}

void aero_enable_interrupt_sources(uint8_t* rdram, recomp_context* ctx) {
    const int32_t sources = (int32_t)ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x28);
    const gpr status = disable_interrupts(rdram, ctx);
    GLOBAL_W(INTERRUPT_MASK) = GLOBAL_W(INTERRUPT_MASK) | sources;
    restore_interrupts(rdram, ctx, status);
    ctx->r29 = caller_stack;
}

void aero_disable_interrupt_sources(uint8_t* rdram, recomp_context* ctx) {
    enum { ALWAYS_ENABLED = 0x401 };
    const int32_t sources = (int32_t)ctx->r4 & ~ALWAYS_ENABLED;
    const gpr caller_stack = aero_guest_enter(ctx, 0x28);
    const gpr status = disable_interrupts(rdram, ctx);
    GLOBAL_W(INTERRUPT_MASK) = GLOBAL_W(INTERRUPT_MASK) & ~sources;
    restore_interrupts(rdram, ctx, status);
    ctx->r29 = caller_stack;
}

static void store_low_word_first(uint8_t* rdram, gpr base, int32_t offset, uint64_t value) {
    MEM_W(offset + U64_LOW, base) = (int32_t)value;
    MEM_W(offset, base) = (int32_t)(value >> 32);
}

void aero_init_timer_list(uint8_t* rdram, recomp_context* ctx) {
    enum { SYSTEM_TIME_WORDS = 4 };
    (void)ctx;
    for (int32_t i = 0; i < SYSTEM_TIME_WORDS; ++i) ELEMENT_W(SYSTEM_TIME, i) = 0;
    const gpr list = GLOBAL_W(TIMER_LIST);
    MEM_W(TIMER_PREVIOUS, list) = (int32_t)list;
    MEM_W(TIMER_NEXT, list) = (int32_t)list;
    store_low_word_first(rdram, list, TIMER_REMAINING, 0);
    store_low_word_first(rdram, list, TIMER_INTERVAL, 0);
    MEM_W(TIMER_QUEUE, list) = 0;
    MEM_W(TIMER_MESSAGE, list) = 0;
}

static uint64_t insert_timer(uint8_t* rdram, recomp_context* ctx, gpr timer) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x38);
    ctx->r4 = timer;
    const gpr status = disable_interrupts(rdram, ctx);
    const gpr list = GLOBAL_W(TIMER_LIST);
    gpr next = MEM_W(TIMER_NEXT, list);
    uint64_t remaining = sdk_load_u64(rdram, timer, TIMER_REMAINING);
    while (next != list && remaining > sdk_load_u64(rdram, next, TIMER_REMAINING)) {
        remaining -= sdk_load_u64(rdram, next, TIMER_REMAINING);
        next = MEM_W(TIMER_NEXT, next);
    }
    store_low_word_first(rdram, timer, TIMER_REMAINING, remaining);
    if (next != (gpr)GLOBAL_W(TIMER_LIST)) {
        store_low_word_first(rdram, next, TIMER_REMAINING, sdk_load_u64(rdram, next, TIMER_REMAINING) - remaining);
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
    LOOKUP_FUNC(AERO_ENTRY(osGetCount))(rdram, ctx);
    const uint32_t count = (uint32_t)ctx->r2;
    const uint32_t elapsed = count - (uint32_t)GLOBAL_W(LAST_TIMER_COUNT);
    GLOBAL_W(LAST_TIMER_COUNT) = (int32_t)count;
    return elapsed;
}

static void run_timers(uint8_t* rdram, recomp_context* ctx) {
    if (MEM_W(TIMER_NEXT, GLOBAL_W(TIMER_LIST)) == GLOBAL_W(TIMER_LIST)) return;
    for (;;) {
        const gpr list = GLOBAL_W(TIMER_LIST);
        const gpr timer = MEM_W(TIMER_NEXT, list);
        if (timer == list) {
            ctx->r4 = 0;
            LOOKUP_FUNC(AERO_ENTRY(aero_set_timer_compare))(rdram, ctx);
            GLOBAL_W(LAST_TIMER_COUNT) = 0;
            return;
        }
        const uint32_t elapsed = take_elapsed_count(rdram, ctx);
        const uint64_t remaining = sdk_load_u64(rdram, timer, TIMER_REMAINING);
        if (remaining > elapsed) {
            store_low_word_first(rdram, timer, TIMER_REMAINING, remaining - elapsed);
            ctx->r4 = MEM_W(TIMER_REMAINING, timer);
            ctx->r5 = MEM_W(TIMER_REMAINING + U64_LOW, timer);
            LOOKUP_FUNC(AERO_ENTRY(osSetTime))(rdram, ctx);
            return;
        }
        unlink_timer(rdram, timer);
        const gpr queue = MEM_W(TIMER_QUEUE, timer);
        if (queue != 0) {
            aero_guest_call(rdram, ctx, AERO_ENTRY(osSendMesg), queue, MEM_W(TIMER_MESSAGE, timer), OS_MESG_NOBLOCK,
                            ctx->r7);
        }
        const uint64_t interval = sdk_load_u64(rdram, timer, TIMER_INTERVAL);
        if (interval != 0) {
            store_low_word_first(rdram, timer, TIMER_REMAINING, interval);
            insert_timer(rdram, ctx, timer);
        }
    }
}

void aero_run_timers(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x28);
    run_timers(rdram, ctx);
    ctx->r29 = caller_stack;
}

void aero_current_video_state(uint8_t* rdram, recomp_context* ctx) { ctx->r2 = GLOBAL_W(VI_CURRENT_STATE); }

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
    static const uint8_t k_pointers[] = {
        TASK_CODE, TASK_CODE_DATA, TASK_DRAM_STACK, TASK_OUTPUT_BUFFER,
        TASK_OUTPUT_BUFFER_SIZE, TASK_DATA, TASK_YIELD_DATA,
    };
    const gpr caller_stack = aero_guest_enter(ctx, AERO_BRANCH(0x20, 0x18));
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_move_memory), ctx->r4, TASK_COPY, TASK_SIZE, ctx->r7);
    for (size_t i = 0; i < sizeof(k_pointers); ++i) {
        const gpr address = MEM_W(k_pointers[i], TASK_COPY);
        if (address == 0) continue;
        ctx->r4 = address;
        LOOKUP_FUNC(AERO_ENTRY(osVirtualToPhysical))(rdram, ctx);
        MEM_W(k_pointers[i], TASK_COPY) = (int32_t)ctx->r2;
    }
    ctx->r2 = TASK_COPY;
    ctx->r29 = caller_stack;
}

static void release_cartridge(uint8_t* rdram, recomp_context* ctx) {
    aero_guest_call(rdram, ctx, AERO_ENTRY(osSendMesg), CARTRIDGE_QUEUE, 0, OS_MESG_NOBLOCK, ctx->r7);
}

static void create_cartridge_lock(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    GLOBAL_W(CARTRIDGE_READY) = 1;
    aero_guest_call(rdram, ctx, AERO_ENTRY(osCreateMesgQueue), CARTRIDGE_QUEUE, CARTRIDGE_MESSAGES, 1, ctx->r7);
    release_cartridge(rdram, ctx);
    ctx->r29 = caller_stack;
}

void aero_create_cartridge_lock(uint8_t* rdram, recomp_context* ctx) { create_cartridge_lock(rdram, ctx); }

void aero_acquire_cartridge(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x20, MESSAGE = 0x1C };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    if (GLOBAL_W(CARTRIDGE_READY) == 0) create_cartridge_lock(rdram, ctx);
    aero_guest_call(rdram, ctx, AERO_ENTRY(osRecvMesg), CARTRIDGE_QUEUE, ADD32(ctx->r29, MESSAGE), OS_MESG_BLOCK,
                    ctx->r7);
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
    const gpr arguments = ADD32(caller_stack, STACK_ARGUMENT(1));
    ELEMENT_W(arguments, 0) = (int32_t)ctx->r5;
    ELEMENT_W(arguments, 1) = (int32_t)ctx->r6;
    ELEMENT_W(arguments, 2) = (int32_t)ctx->r7;
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_format_arguments), AERO_GUEST_ENTRY(aero_discard_text), 0, format,
                    arguments);
    ctx->r29 = caller_stack;
}

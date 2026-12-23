#include "aero_scheduler.h"

#define SET_INTERRUPT_MASK AERO_ADDR(0x8006AB10u, 0x8006B5A0u)
#define FINISH_TASK        AERO_ADDR(0x8006502Cu, 0x800659BCu)
#define APPEND_TASK        AERO_ADDR(0x800650D8u, 0x80065A6Cu)
#define START_TASKS        AERO_ADDR(0x80065140u, 0x80065AD8u)
#define YIELD_TASK         AERO_ADDR(0x80065204u, 0x80065BA4u)
#define CHOOSE_TASKS       AERO_ADDR(0x80065240u, 0x80065BE8u)
#define SCHEDULER_ENTRY    AERO_ADDR(0x80064C1Cu, 0x80065588u)
#define VIDEO_MODES        AERO_GUEST(0x800936A0u, 0x80091600u)

enum {
    SC_RETRACE_MESSAGE = 0x00,
    SC_RESET_MESSAGE = 0x20,
    SC_EVENT_QUEUE = 0x40,
    SC_EVENTS = 0x58,
    SC_TASK_QUEUE = 0x78,
    SC_TASK_MESSAGES = 0x90,
    SC_THREAD = 0xB0,
    SC_CLIENTS = 0x260,
    SC_AUDIO_HEAD = 0x264,
    SC_GRAPHICS_HEAD = 0x268,
    SC_AUDIO_TAIL = 0x26C,
    SC_GRAPHICS_TAIL = 0x270,
    SC_SIGNAL_TASK = 0x274,
    SC_DISPLAY_TASK = 0x278,
    SC_RETRACES = 0x27C,
    SC_AUDIO_WAITING = 0x280,

    CLIENT_NEXT = 0x00,
    CLIENT_QUEUE = 0x04,

    TASK_NEXT = 0x00,
    TASK_STATE = 0x04,
    TASK_FLAGS = 0x08,
    TASK_LIST = 0x10,

    STATE_NEEDS_DISPLAY = 0x01,
    STATE_NEEDS_SIGNAL = 0x02,
    STATE_YIELD = 0x10,
    STATE_YIELDED = 0x20,
    FLAGS_UNIT_MASK = 7,

    DISPLAY_FREE = 1,
    SIGNAL_FREE = 2,

    EVENT_RETRACE = 0x29A,
    EVENT_SIGNAL_DONE = 0x29B,
    EVENT_DISPLAY_DONE = 0x29C,
    EVENT_RESET = 0x29D,

    MESSAGE_RETRACE = 1,
    MESSAGE_RESET = 4,

    HARDWARE_SIGNAL = 4,
    HARDWARE_DISPLAY = 9,
    HARDWARE_RESET = 14,

    QUEUE_LENGTH = 8,
    THREAD_ID = 4,
    VIDEO_MANAGER_PRIORITY = 254,
    VIDEO_MODE_SIZE = 0x50,
};

static void watch_event(uint8_t* rdram, recomp_context* ctx, int hardware_event, gpr queue, int message) {
    aero_guest_call(rdram, ctx, SDK_OS_SET_EVENT_MESG, hardware_event, queue, message, 0);
}

void aero_create_scheduler(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x28, STACK = 0x10, PRIORITY = 0x14, RETRACE_INTERVAL = 0x10 };
    static const uint16_t k_cleared[] = {SC_SIGNAL_TASK, SC_DISPLAY_TASK, SC_CLIENTS, SC_RETRACES, SC_AUDIO_HEAD,
                                         SC_GRAPHICS_HEAD, SC_AUDIO_TAIL, SC_GRAPHICS_TAIL};
    const gpr scheduler = ctx->r4;
    const gpr stack = ctx->r5;
    const gpr priority = ctx->r6;
    const uint8_t mode = (uint8_t)ctx->r7;
    const gpr events = ADD32(scheduler, SC_EVENT_QUEUE);
    const gpr thread = ADD32(scheduler, SC_THREAD);
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);

    for (unsigned i = 0; i < sizeof(k_cleared) / sizeof(k_cleared[0]); ++i) MEM_W(k_cleared[i], scheduler) = 0;
    MEM_H(SC_RETRACE_MESSAGE, scheduler) = MESSAGE_RETRACE;
    MEM_H(SC_RESET_MESSAGE, scheduler) = MESSAGE_RESET;
    aero_guest_call(rdram, ctx, SDK_OS_CREATE_MESG_QUEUE, events, ADD32(scheduler, SC_EVENTS), QUEUE_LENGTH, 0);
    aero_guest_call(rdram, ctx, SDK_OS_CREATE_MESG_QUEUE, ADD32(scheduler, SC_TASK_QUEUE),
                    ADD32(scheduler, SC_TASK_MESSAGES), QUEUE_LENGTH, 0);

    aero_guest_call(rdram, ctx, SDK_OS_CREATE_VI_MANAGER, VIDEO_MANAGER_PRIORITY, 0, 0, 0);
    aero_guest_call(rdram, ctx, SDK_OS_VI_SET_MODE, ADD32(VIDEO_MODES, mode * VIDEO_MODE_SIZE), 0, 0, 0);
    aero_guest_call(rdram, ctx, SDK_OS_VI_BLACK, 1, 0, 0, 0);
    watch_event(rdram, ctx, HARDWARE_SIGNAL, events, EVENT_SIGNAL_DONE);
    watch_event(rdram, ctx, HARDWARE_DISPLAY, events, EVENT_DISPLAY_DONE);
    watch_event(rdram, ctx, HARDWARE_RESET, events, EVENT_RESET);
    aero_guest_call(rdram, ctx, SDK_OS_VI_SET_EVENT, events, EVENT_RETRACE,
                    MEM_BU(RETRACE_INTERVAL + 3, caller_stack), 0);

    MEM_W(STACK, ctx->r29) = (int32_t)stack;
    MEM_W(PRIORITY, ctx->r29) = (int32_t)priority;
    aero_guest_call(rdram, ctx, SDK_OS_CREATE_THREAD, thread, THREAD_ID, (gpr)(int32_t)SCHEDULER_ENTRY, scheduler);
    aero_guest_call(rdram, ctx, SDK_OS_START_THREAD, thread, 0, 0, 0);
    ctx->r29 = caller_stack;
}

static gpr set_interrupt_mask(uint8_t* rdram, recomp_context* ctx, gpr mask) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    const gpr previous = aero_guest_result(rdram, ctx, SET_INTERRUPT_MASK, mask, 0, 0, 0);
    ctx->r29 = caller_stack;
    return previous;
}

void aero_link_client(uint8_t* rdram, recomp_context* ctx, gpr scheduler, gpr client, gpr queue) {
    const gpr mask = set_interrupt_mask(rdram, ctx, 1);
    MEM_W(CLIENT_QUEUE, client) = (int32_t)queue;
    MEM_W(CLIENT_NEXT, client) = MEM_W(SC_CLIENTS, scheduler);
    MEM_W(SC_CLIENTS, scheduler) = (int32_t)client;
    set_interrupt_mask(rdram, ctx, mask);
}

void aero_unlink_client(uint8_t* rdram, recomp_context* ctx, gpr scheduler, gpr client) {
    gpr current = MEM_W(SC_CLIENTS, scheduler);
    gpr link = ADD32(scheduler, SC_CLIENTS);
    const gpr mask = set_interrupt_mask(rdram, ctx, 1);
    while (current != 0 && current != client) {
        link = ADD32(current, CLIENT_NEXT);
        current = MEM_W(CLIENT_NEXT, current);
    }
    if (current != 0) MEM_W(0, link) = MEM_W(CLIENT_NEXT, client);
    set_interrupt_mask(rdram, ctx, mask);
}

void aero_add_scheduler_client(uint8_t* rdram, recomp_context* ctx) {
    aero_link_client(rdram, ctx, ctx->r4, ctx->r5, ctx->r6);
}

void aero_remove_scheduler_client(uint8_t* rdram, recomp_context* ctx) {
    aero_unlink_client(rdram, ctx, ctx->r4, ctx->r5);
}

void aero_get_scheduler_queue(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    ctx->r2 = ADD32(ctx->r4, SC_TASK_QUEUE);
}

static void notify_clients(uint8_t* rdram, recomp_context* ctx, gpr scheduler, int32_t message) {
    for (gpr client = MEM_W(SC_CLIENTS, scheduler); client != 0; client = MEM_W(CLIENT_NEXT, client)) {
        aero_guest_call(rdram, ctx, SDK_OS_SEND_MESG, MEM_W(CLIENT_QUEUE, client), ADD32(scheduler, message),
                        OS_MESG_NOBLOCK, 0);
    }
}

static void start_next_tasks(uint8_t* rdram, recomp_context* ctx, gpr scheduler) {
    enum { FRAME = 0x20, DISPLAY = 0x18, SIGNAL = 0x1C };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr stack = ctx->r29;
    MEM_W(SIGNAL, stack) = 0;
    MEM_W(DISPLAY, stack) = 0;
    const int32_t available = (MEM_W(SC_SIGNAL_TASK, scheduler) == 0 ? SIGNAL_FREE : 0) |
                              (MEM_W(SC_DISPLAY_TASK, scheduler) == 0 ? DISPLAY_FREE : 0);
    const int32_t remaining = (int32_t)aero_guest_result(rdram, ctx, CHOOSE_TASKS, scheduler, ADD32(stack, SIGNAL),
                                                         ADD32(stack, DISPLAY), available);
    if (remaining != available) {
        aero_guest_call(rdram, ctx, START_TASKS, scheduler, MEM_W(SIGNAL, stack), MEM_W(DISPLAY, stack), 0);
    }
    ctx->r29 = caller_stack;
}

static void handle_retrace(uint8_t* rdram, recomp_context* ctx, gpr scheduler) {
    enum { FRAME = 0x20, MESSAGE = 0x1C };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr message = ADD32(ctx->r29, MESSAGE);
    const gpr tasks = ADD32(scheduler, SC_TASK_QUEUE);
    MEM_W(SC_RETRACES, scheduler) = (int32_t)((uint32_t)MEM_W(SC_RETRACES, scheduler) + 1);
    while (aero_guest_result(rdram, ctx, SDK_OS_RECV_MESG, tasks, message, OS_MESG_NOBLOCK, 0) != (gpr)-1) {
        aero_guest_call(rdram, ctx, APPEND_TASK, scheduler, MEM_W(0, message), 0, 0);
    }
    if (MEM_W(SC_AUDIO_WAITING, scheduler) != 0 && MEM_W(SC_SIGNAL_TASK, scheduler) != 0) {
        aero_guest_call(rdram, ctx, YIELD_TASK, scheduler, 0, 0, 0);
    } else {
        start_next_tasks(rdram, ctx, scheduler);
    }
    notify_clients(rdram, ctx, scheduler, SC_RETRACE_MESSAGE);
    ctx->r29 = caller_stack;
}

static void finish_unit(uint8_t* rdram, recomp_context* ctx, gpr scheduler, gpr task, int32_t unit) {
    MEM_W(TASK_STATE, task) = MEM_W(TASK_STATE, task) & ~unit;
    aero_guest_call(rdram, ctx, FINISH_TASK, scheduler, task, 0, 0);
}

static void requeue_yielded_task(uint8_t* rdram, gpr scheduler, gpr task) {
    const int32_t needs_both = STATE_NEEDS_SIGNAL | STATE_NEEDS_DISPLAY;
    MEM_W(TASK_STATE, task) = MEM_W(TASK_STATE, task) | STATE_YIELDED;
    if ((MEM_W(TASK_FLAGS, task) & FLAGS_UNIT_MASK) != needs_both) return;
    MEM_W(TASK_NEXT, task) = MEM_W(SC_GRAPHICS_HEAD, scheduler);
    MEM_W(SC_GRAPHICS_HEAD, scheduler) = (int32_t)task;
    if (MEM_W(SC_GRAPHICS_TAIL, scheduler) == 0) MEM_W(SC_GRAPHICS_TAIL, scheduler) = (int32_t)task;
}

static void handle_signal_done(uint8_t* rdram, recomp_context* ctx, gpr scheduler) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    const gpr task = MEM_W(SC_SIGNAL_TASK, scheduler);
    MEM_W(SC_SIGNAL_TASK, scheduler) = 0;
    if ((MEM_W(TASK_STATE, task) & STATE_YIELD) != 0 &&
        aero_guest_result(rdram, ctx, SDK_OS_SP_TASK_YIELDED, ADD32(task, TASK_LIST), 0, 0, 0) != 0) {
        requeue_yielded_task(rdram, scheduler, task);
    } else {
        finish_unit(rdram, ctx, scheduler, task, STATE_NEEDS_SIGNAL);
    }
    start_next_tasks(rdram, ctx, scheduler);
    ctx->r29 = caller_stack;
}

static void handle_display_done(uint8_t* rdram, recomp_context* ctx, gpr scheduler) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    const gpr task = MEM_W(SC_DISPLAY_TASK, scheduler);
    MEM_W(SC_DISPLAY_TASK, scheduler) = 0;
    finish_unit(rdram, ctx, scheduler, task, STATE_NEEDS_DISPLAY);
    start_next_tasks(rdram, ctx, scheduler);
    ctx->r29 = caller_stack;
}

void aero_handle_retrace(uint8_t* rdram, recomp_context* ctx) { handle_retrace(rdram, ctx, ctx->r4); }
void aero_handle_signal_done(uint8_t* rdram, recomp_context* ctx) { handle_signal_done(rdram, ctx, ctx->r4); }
void aero_handle_display_done(uint8_t* rdram, recomp_context* ctx) { handle_display_done(rdram, ctx, ctx->r4); }

void aero_run_scheduler(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x58, EVENT = 0x54 };
    const gpr scheduler = ctx->r4;
    aero_guest_enter(ctx, FRAME);
    const gpr event = ADD32(ctx->r29, EVENT);
    for (;;) {
        aero_guest_call(rdram, ctx, SDK_OS_RECV_MESG, ADD32(scheduler, SC_EVENT_QUEUE), event, OS_MESG_BLOCK, 0);
        switch (MEM_W(0, event)) {
            case EVENT_RETRACE: handle_retrace(rdram, ctx, scheduler); break;
            case EVENT_SIGNAL_DONE: handle_signal_done(rdram, ctx, scheduler); break;
            case EVENT_DISPLAY_DONE: handle_display_done(rdram, ctx, scheduler); break;
            case EVENT_RESET: notify_clients(rdram, ctx, scheduler, SC_RESET_MESSAGE); break;
            default: break;
        }
    }
}

void aero_poll_framebuffer(uint8_t* rdram, recomp_context* ctx) {
    const gpr framebuffer = ctx->r4;
    if (framebuffer != 0) {
        const gpr caller_stack = aero_guest_enter(ctx, 0x20);
        aero_guest_call(rdram, ctx, SDK_OS_VI_GET_CURRENT_FRAMEBUFFER, framebuffer, 0, 0, 0);
        aero_guest_call(rdram, ctx, SDK_OS_VI_GET_NEXT_FRAMEBUFFER, framebuffer, 0, 0, 0);
        ctx->r29 = caller_stack;
    }
    ctx->r2 = framebuffer;
}

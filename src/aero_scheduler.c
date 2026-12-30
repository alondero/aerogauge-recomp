#include "aero_scheduler.h"
#include "sdk/sdk_kernel.h"

enum {
    EVENT_RETRACE = 0x29A,
    EVENT_RSP_DONE = 0x29B,
    EVENT_RDP_DONE = 0x29C,
    EVENT_RESET = 0x29D,

    QUEUE_LENGTH = 8,
    SCHEDULER_THREAD_ID = 4,
    VIDEO_MANAGER_PRIORITY = 254,
};

static void watch_event(uint8_t* rdram, recomp_context* ctx, int hardware_event, gpr queue, int message) {
    aero_guest_call(rdram, ctx, AERO_ENTRY(osSetEventMesg), hardware_event, queue, message, 0);
}

void aero_create_scheduler(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x28 };
    static const uint16_t k_cleared[] = {
        SCHEDULER_RSP_TASK, SCHEDULER_RDP_TASK, SCHEDULER_CLIENTS, SCHEDULER_RETRACES,
        SCHEDULER_AUDIO_HEAD, SCHEDULER_GRAPHICS_HEAD, SCHEDULER_AUDIO_TAIL, SCHEDULER_GRAPHICS_TAIL,
    };
    const gpr scheduler = ctx->r4;
    const gpr stack = ctx->r5;
    const gpr priority = ctx->r6;
    const uint8_t mode = (uint8_t)ctx->r7;
    const gpr events = ADD32(scheduler, SCHEDULER_EVENT_QUEUE);
    const gpr thread = ADD32(scheduler, SCHEDULER_THREAD);
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);

    for (unsigned i = 0; i < sizeof(k_cleared) / sizeof(k_cleared[0]); ++i) MEM_W(k_cleared[i], scheduler) = 0;
    MEM_H(SCHEDULER_RETRACE_MESSAGE, scheduler) = MESSAGE_RETRACE;
    MEM_H(SCHEDULER_RESET_MESSAGE, scheduler) = MESSAGE_RESET;
    aero_guest_call(rdram, ctx, AERO_ENTRY(osCreateMesgQueue), events, ADD32(scheduler, SCHEDULER_EVENTS),
                    QUEUE_LENGTH, 0);
    aero_guest_call(rdram, ctx, AERO_ENTRY(osCreateMesgQueue), ADD32(scheduler, SCHEDULER_TASK_QUEUE),
                    ADD32(scheduler, SCHEDULER_TASK_MESSAGES), QUEUE_LENGTH, 0);

    aero_guest_call(rdram, ctx, AERO_ENTRY(osCreateViManager), VIDEO_MANAGER_PRIORITY, 0, 0, 0);
    aero_guest_call(rdram, ctx, AERO_ENTRY(osViSetMode), ADD32(VIDEO_MODES, mode * MODE_SIZE), 0, 0, 0);
    aero_guest_call(rdram, ctx, AERO_ENTRY(osViBlack), 1, 0, 0, 0);
    watch_event(rdram, ctx, OS_EVENT_SP, events, EVENT_RSP_DONE);
    watch_event(rdram, ctx, OS_EVENT_DP, events, EVENT_RDP_DONE);
    watch_event(rdram, ctx, OS_EVENT_RESET, events, EVENT_RESET);
    aero_guest_call(rdram, ctx, AERO_ENTRY(osViSetEvent), events, EVENT_RETRACE,
                    MEM_BU(STACK_ARGUMENT_BYTE(4), caller_stack), 0);

    MEM_W(STACK_ARGUMENT(4), ctx->r29) = (int32_t)stack;
    MEM_W(STACK_ARGUMENT(5), ctx->r29) = (int32_t)priority;
    aero_guest_call(rdram, ctx, AERO_ENTRY(osCreateThread), thread, SCHEDULER_THREAD_ID,
                    (gpr)(int32_t)AERO_ENTRY(aero_run_scheduler), scheduler);
    aero_guest_call(rdram, ctx, AERO_ENTRY(osStartThread), thread, 0, 0, 0);
    ctx->r29 = caller_stack;
}

static gpr set_interrupt_mask(uint8_t* rdram, recomp_context* ctx, gpr mask) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    const gpr previous = aero_guest_result(rdram, ctx, AERO_ENTRY(aero_set_interrupt_mask), mask, 0, 0, 0);
    ctx->r29 = caller_stack;
    return previous;
}

void aero_link_client(uint8_t* rdram, recomp_context* ctx, gpr scheduler, gpr client, gpr queue) {
    const gpr mask = set_interrupt_mask(rdram, ctx, INTERRUPT_NONE);
    MEM_W(CLIENT_QUEUE, client) = (int32_t)queue;
    MEM_W(CLIENT_NEXT, client) = MEM_W(SCHEDULER_CLIENTS, scheduler);
    MEM_W(SCHEDULER_CLIENTS, scheduler) = (int32_t)client;
    set_interrupt_mask(rdram, ctx, mask);
}

void aero_unlink_client(uint8_t* rdram, recomp_context* ctx, gpr scheduler, gpr client) {
    gpr current = MEM_W(SCHEDULER_CLIENTS, scheduler);
    gpr link = ADD32(scheduler, SCHEDULER_CLIENTS);
    const gpr mask = set_interrupt_mask(rdram, ctx, INTERRUPT_NONE);
    while (current != 0 && current != client) {
        link = ADD32(current, CLIENT_NEXT);
        current = MEM_W(CLIENT_NEXT, current);
    }
    if (current != 0) POINTEE_W(link) = MEM_W(CLIENT_NEXT, client);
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
    ctx->r2 = ADD32(ctx->r4, SCHEDULER_TASK_QUEUE);
}

static void notify_clients(uint8_t* rdram, recomp_context* ctx, gpr scheduler, int32_t message) {
    for (gpr client = MEM_W(SCHEDULER_CLIENTS, scheduler); client != 0; client = MEM_W(CLIENT_NEXT, client)) {
        aero_guest_call(rdram, ctx, AERO_ENTRY(osSendMesg), MEM_W(CLIENT_QUEUE, client), ADD32(scheduler, message),
                        OS_MESG_NOBLOCK, 0);
    }
}

static void start_next_tasks(uint8_t* rdram, recomp_context* ctx, gpr scheduler) {
    enum { FRAME = 0x20, RDP_TASK = 0x18, RSP_TASK = 0x1C };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr stack = ctx->r29;
    MEM_W(RSP_TASK, stack) = 0;
    MEM_W(RDP_TASK, stack) = 0;
    const int32_t available = (MEM_W(SCHEDULER_RSP_TASK, scheduler) == 0 ? RSP_FREE : 0) |
                              (MEM_W(SCHEDULER_RDP_TASK, scheduler) == 0 ? RDP_FREE : 0);
    const int32_t remaining = (int32_t)aero_guest_result(rdram, ctx, AERO_ENTRY(aero_schedule_rcp_tasks), scheduler,
                                                         ADD32(stack, RSP_TASK), ADD32(stack, RDP_TASK), available);
    if (remaining != available) {
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_start_rcp_tasks), scheduler, MEM_W(RSP_TASK, stack),
                        MEM_W(RDP_TASK, stack), 0);
    }
    ctx->r29 = caller_stack;
}

static void handle_retrace(uint8_t* rdram, recomp_context* ctx, gpr scheduler) {
    enum { FRAME = 0x20, MESSAGE = 0x1C };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr message = ADD32(ctx->r29, MESSAGE);
    const gpr tasks = ADD32(scheduler, SCHEDULER_TASK_QUEUE);
    MEM_W(SCHEDULER_RETRACES, scheduler) = (int32_t)((uint32_t)MEM_W(SCHEDULER_RETRACES, scheduler) + 1);
    while (aero_guest_result(rdram, ctx, AERO_ENTRY(osRecvMesg), tasks, message, OS_MESG_NOBLOCK, 0) != (gpr)-1) {
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_append_rcp_task), scheduler, POINTEE_W(message), 0, 0);
    }
    if (MEM_W(SCHEDULER_AUDIO_WAITING, scheduler) != 0 && MEM_W(SCHEDULER_RSP_TASK, scheduler) != 0) {
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_yield_rcp_task), scheduler, 0, 0, 0);
    } else {
        start_next_tasks(rdram, ctx, scheduler);
    }
    notify_clients(rdram, ctx, scheduler, SCHEDULER_RETRACE_MESSAGE);
    ctx->r29 = caller_stack;
}

static void finish_unit(uint8_t* rdram, recomp_context* ctx, gpr scheduler, gpr task, int32_t unit) {
    MEM_W(RCP_TASK_STATE, task) = MEM_W(RCP_TASK_STATE, task) & ~unit;
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_finish_rcp_task), scheduler, task, 0, 0);
}

static void requeue_yielded_task(uint8_t* rdram, gpr scheduler, gpr task) {
    const int32_t needs_both = RCP_NEEDS_RSP | RCP_NEEDS_RDP;
    MEM_W(RCP_TASK_STATE, task) = MEM_W(RCP_TASK_STATE, task) | RCP_STATE_YIELDED;
    if ((MEM_W(RCP_TASK_FLAGS, task) & RCP_TYPE_MASK) != needs_both) return;
    MEM_W(RCP_TASK_NEXT, task) = MEM_W(SCHEDULER_GRAPHICS_HEAD, scheduler);
    MEM_W(SCHEDULER_GRAPHICS_HEAD, scheduler) = (int32_t)task;
    if (MEM_W(SCHEDULER_GRAPHICS_TAIL, scheduler) == 0) {
        MEM_W(SCHEDULER_GRAPHICS_TAIL, scheduler) = (int32_t)task;
    }
}

static void handle_rsp_done(uint8_t* rdram, recomp_context* ctx, gpr scheduler) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    const gpr task = MEM_W(SCHEDULER_RSP_TASK, scheduler);
    MEM_W(SCHEDULER_RSP_TASK, scheduler) = 0;
    if ((MEM_W(RCP_TASK_STATE, task) & RCP_STATE_YIELD) != 0 &&
        aero_guest_result(rdram, ctx, AERO_ENTRY(osSpTaskYielded), ADD32(task, RCP_TASK_LIST), 0, 0, 0) != 0) {
        requeue_yielded_task(rdram, scheduler, task);
    } else {
        finish_unit(rdram, ctx, scheduler, task, RCP_NEEDS_RSP);
    }
    start_next_tasks(rdram, ctx, scheduler);
    ctx->r29 = caller_stack;
}

static void handle_rdp_done(uint8_t* rdram, recomp_context* ctx, gpr scheduler) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    const gpr task = MEM_W(SCHEDULER_RDP_TASK, scheduler);
    MEM_W(SCHEDULER_RDP_TASK, scheduler) = 0;
    finish_unit(rdram, ctx, scheduler, task, RCP_NEEDS_RDP);
    start_next_tasks(rdram, ctx, scheduler);
    ctx->r29 = caller_stack;
}

void aero_handle_retrace(uint8_t* rdram, recomp_context* ctx) { handle_retrace(rdram, ctx, ctx->r4); }
void aero_handle_rsp_done(uint8_t* rdram, recomp_context* ctx) { handle_rsp_done(rdram, ctx, ctx->r4); }
void aero_handle_rdp_done(uint8_t* rdram, recomp_context* ctx) { handle_rdp_done(rdram, ctx, ctx->r4); }

void aero_run_scheduler(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x58, EVENT = 0x54 };
    const gpr scheduler = ctx->r4;
    aero_guest_enter(ctx, FRAME);
    const gpr event = ADD32(ctx->r29, EVENT);
    for (;;) {
        aero_guest_call(rdram, ctx, AERO_ENTRY(osRecvMesg), ADD32(scheduler, SCHEDULER_EVENT_QUEUE), event,
                        OS_MESG_BLOCK, 0);
        switch (POINTEE_W(event)) {
            case EVENT_RETRACE: handle_retrace(rdram, ctx, scheduler); break;
            case EVENT_RSP_DONE: handle_rsp_done(rdram, ctx, scheduler); break;
            case EVENT_RDP_DONE: handle_rdp_done(rdram, ctx, scheduler); break;
            case EVENT_RESET: notify_clients(rdram, ctx, scheduler, SCHEDULER_RESET_MESSAGE); break;
            default: break;
        }
    }
}

void aero_poll_framebuffer(uint8_t* rdram, recomp_context* ctx) {
    const gpr framebuffer = ctx->r4;
    if (framebuffer != 0) {
        const gpr caller_stack = aero_guest_enter(ctx, 0x20);
        aero_guest_call(rdram, ctx, AERO_ENTRY(osViGetCurrentFramebuffer), framebuffer, 0, 0, 0);
        aero_guest_call(rdram, ctx, AERO_ENTRY(osViGetNextFramebuffer), framebuffer, 0, 0, 0);
        ctx->r29 = caller_stack;
    }
    ctx->r2 = framebuffer;
}

#include "aero_guest_sdk.h"

#define FIRST_FRAME_PENDING AERO_GUEST(0x80092DE4u, 0x80090D44u)
#define DISPLAY_BUSY        AERO_GUEST(0x80092DDCu, 0x80090D3Cu)
#define DISPLAY_IDLE_TICKS  AERO_GUEST(0x80092DE0u, 0x80090D40u)
#define WRITEBACK_ALL       AERO_ADDR(0x8006CCD0u, 0x8006DDB0u)

enum {
    SC_AUDIO_HEAD = 0x264,
    SC_GRAPHICS_HEAD = 0x268,
    SC_AUDIO_TAIL = 0x26C,
    SC_GRAPHICS_TAIL = 0x270,
    SC_SIGNAL_TASK = 0x274,
    SC_DISPLAY_TASK = 0x278,
    SC_DO_AUDIO = 0x280,

    TASK_NEXT = 0x00,
    TASK_STATE = 0x04,
    TASK_FLAGS = 0x08,
    TASK_FRAMEBUFFER = 0x0C,
    TASK_LIST = 0x10,
    TASK_TYPE = 0x10,
    TASK_OUTPUT_BUFFER = 0x38,
    TASK_OUTPUT_SIZE_POINTER = 0x3C,
    TASK_REPLY_QUEUE = 0x50,
    TASK_REPLY_MESSAGE = 0x54,

    TASK_GRAPHICS = 1,
    TASK_AUDIO = 2,

    STATE_NEEDS_RCP = 3,
    STATE_YIELD = 0x10,
    STATE_YIELDED = 0x20,

    FLAGS_LAST_TASK = 0x20,
    FLAGS_SWAP_BUFFER = 0x40,
};

void aero_finish_rcp_task(uint8_t* rdram, recomp_context* ctx) {
    const gpr task = ctx->r5;
    if ((MEM_W(TASK_STATE, task) & STATE_NEEDS_RCP) != 0) {
        ctx->r2 = 0;
        return;
    }
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    aero_guest_call(rdram, ctx, SDK_OS_JAM_MESG, MEM_W(TASK_REPLY_QUEUE, task), MEM_W(TASK_REPLY_MESSAGE, task),
                    OS_MESG_BLOCK, 0);
    const int32_t swap = FLAGS_SWAP_BUFFER | FLAGS_LAST_TASK;
    if (MEM_W(TASK_TYPE, task) == TASK_GRAPHICS && (MEM_W(TASK_FLAGS, task) & swap) == swap) {
        if (MEM_W(0, FIRST_FRAME_PENDING) != 0) {
            aero_guest_call(rdram, ctx, SDK_OS_VI_BLACK, 0, 0, 0, 0);
            MEM_W(0, FIRST_FRAME_PENDING) = 0;
        }
        aero_guest_call(rdram, ctx, SDK_OS_VI_SWAP_BUFFER, MEM_W(TASK_FRAMEBUFFER, task), 0, 0, 0);
    }
    ctx->r2 = 1;
    ctx->r29 = caller_stack;
}

void aero_append_rcp_task(uint8_t* rdram, recomp_context* ctx) {
    const gpr scheduler = ctx->r4;
    const gpr task = ctx->r5;
    const int audio = MEM_W(TASK_TYPE, task) == TASK_AUDIO;
    const int32_t head = audio ? SC_AUDIO_HEAD : SC_GRAPHICS_HEAD;
    const int32_t tail = audio ? SC_AUDIO_TAIL : SC_GRAPHICS_TAIL;
    const gpr last = MEM_W(tail, scheduler);
    if (last != 0) MEM_W(TASK_NEXT, last) = (int32_t)task;
    else MEM_W(head, scheduler) = (int32_t)task;
    MEM_W(tail, scheduler) = (int32_t)task;
    if (audio) MEM_W(SC_DO_AUDIO, scheduler) = 1;
    MEM_W(TASK_NEXT, task) = 0;
    MEM_W(TASK_STATE, task) = MEM_W(TASK_FLAGS, task) & STATE_NEEDS_RCP;
}

void aero_start_rcp_tasks(uint8_t* rdram, recomp_context* ctx) {
    const gpr scheduler = ctx->r4;
    const gpr signal_task = ctx->r5;
    const gpr display_task = ctx->r6;
    const gpr caller_stack = aero_guest_enter(ctx, 0x28);
    if (signal_task != 0) {
        const gpr list = ADD32(signal_task, TASK_LIST);
        if (MEM_W(TASK_TYPE, signal_task) == TASK_AUDIO) LOOKUP_FUNC(WRITEBACK_ALL)(rdram, ctx);
        MEM_W(TASK_STATE, signal_task) = MEM_W(TASK_STATE, signal_task) & ~(STATE_YIELD | STATE_YIELDED);
        aero_guest_call(rdram, ctx, SDK_OS_SP_TASK_LOAD, list, 0, 0, 0);
        aero_guest_call(rdram, ctx, SDK_OS_SP_TASK_START_GO, list, 0, 0, 0);
        MEM_W(SC_SIGNAL_TASK, scheduler) = (int32_t)signal_task;
        if (signal_task == display_task) MEM_W(SC_DISPLAY_TASK, scheduler) = (int32_t)display_task;
    }
    if (display_task != 0 && display_task != signal_task) {
        const gpr size = MEM_W(TASK_OUTPUT_SIZE_POINTER, display_task);
        aero_guest_call(rdram, ctx, SDK_OS_DP_SET_NEXT_BUFFER, MEM_W(TASK_OUTPUT_BUFFER, display_task), 0,
                        MEM_W(0, size), MEM_W(4, size));
        MEM_W(0, DISPLAY_BUSY) = 1;
        MEM_W(0, DISPLAY_IDLE_TICKS) = 0;
        MEM_W(SC_DISPLAY_TASK, scheduler) = (int32_t)display_task;
    }
    ctx->r29 = caller_stack;
}

void aero_yield_rcp_task(uint8_t* rdram, recomp_context* ctx) {
    const gpr task = MEM_W(SC_SIGNAL_TASK, ctx->r4);
    if (MEM_W(TASK_TYPE, task) != TASK_GRAPHICS) return;
    MEM_W(TASK_STATE, task) = MEM_W(TASK_STATE, task) | STATE_YIELD;
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    LOOKUP_FUNC(SDK_OS_SP_TASK_YIELD)(rdram, ctx);
    ctx->r29 = caller_stack;
}

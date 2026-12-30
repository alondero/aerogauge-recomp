#include "sdk/sdk_kernel.h"

void aero_finish_rcp_task(uint8_t* rdram, recomp_context* ctx) {
    const gpr task = ctx->r5;
    if ((MEM_W(RCP_TASK_STATE, task) & RCP_NEEDS_BOTH) != 0) {
        ctx->r2 = 0;
        return;
    }
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    aero_guest_call(rdram, ctx, AERO_ENTRY(osJamMesg), MEM_W(RCP_TASK_REPLY_QUEUE, task),
                    MEM_W(RCP_TASK_REPLY_MESSAGE, task), OS_MESG_BLOCK, 0);
    const int32_t swap = RCP_FLAG_SWAP_BUFFER | RCP_FLAG_LAST_TASK;
    if (MEM_W(RCP_TASK_LIST + TASK_TYPE, task) == TASK_GRAPHICS && (MEM_W(RCP_TASK_FLAGS, task) & swap) == swap) {
        if (GLOBAL_W(FIRST_FRAME_PENDING) != 0) {
            aero_guest_call(rdram, ctx, AERO_ENTRY(osViBlack), 0, 0, 0, 0);
            GLOBAL_W(FIRST_FRAME_PENDING) = 0;
        }
        aero_guest_call(rdram, ctx, AERO_ENTRY(osViSwapBuffer), MEM_W(RCP_TASK_FRAMEBUFFER, task), 0, 0, 0);
    }
    ctx->r2 = 1;
    ctx->r29 = caller_stack;
}

void aero_append_rcp_task(uint8_t* rdram, recomp_context* ctx) {
    const gpr scheduler = ctx->r4;
    const gpr task = ctx->r5;
    const int audio = MEM_W(RCP_TASK_LIST + TASK_TYPE, task) == TASK_AUDIO;
    const int32_t head = audio ? SCHEDULER_AUDIO_HEAD : SCHEDULER_GRAPHICS_HEAD;
    const int32_t tail = audio ? SCHEDULER_AUDIO_TAIL : SCHEDULER_GRAPHICS_TAIL;
    const gpr last = MEM_W(tail, scheduler);
    if (last != 0) MEM_W(RCP_TASK_NEXT, last) = (int32_t)task;
    else MEM_W(head, scheduler) = (int32_t)task;
    MEM_W(tail, scheduler) = (int32_t)task;
    if (audio) MEM_W(SCHEDULER_AUDIO_WAITING, scheduler) = 1;
    MEM_W(RCP_TASK_NEXT, task) = 0;
    MEM_W(RCP_TASK_STATE, task) = MEM_W(RCP_TASK_FLAGS, task) & RCP_NEEDS_BOTH;
}

void aero_start_rcp_tasks(uint8_t* rdram, recomp_context* ctx) {
    const gpr scheduler = ctx->r4;
    const gpr rsp_task = ctx->r5;
    const gpr rdp_task = ctx->r6;
    const gpr caller_stack = aero_guest_enter(ctx, 0x28);
    if (rsp_task != 0) {
        const gpr list = ADD32(rsp_task, RCP_TASK_LIST);
        if (MEM_W(RCP_TASK_LIST + TASK_TYPE, rsp_task) == TASK_AUDIO)
            LOOKUP_FUNC(AERO_ENTRY(aero_write_back_data_cache))(rdram, ctx);
        MEM_W(RCP_TASK_STATE, rsp_task) = MEM_W(RCP_TASK_STATE, rsp_task) & ~(RCP_STATE_YIELD | RCP_STATE_YIELDED);
        aero_guest_call(rdram, ctx, AERO_ENTRY(osSpTaskLoad), list, 0, 0, 0);
        aero_guest_call(rdram, ctx, AERO_ENTRY(osSpTaskStartGo), list, 0, 0, 0);
        MEM_W(SCHEDULER_RSP_TASK, scheduler) = (int32_t)rsp_task;
        if (rsp_task == rdp_task) MEM_W(SCHEDULER_RDP_TASK, scheduler) = (int32_t)rdp_task;
    }
    if (rdp_task != 0 && rdp_task != rsp_task) {
        const gpr output_size = MEM_W(RCP_TASK_LIST + TASK_OUTPUT_BUFFER_SIZE, rdp_task);
        aero_guest_call(rdram, ctx, AERO_ENTRY(osDpSetNextBuffer),
                        MEM_W(RCP_TASK_LIST + TASK_OUTPUT_BUFFER, rdp_task), 0,
                        POINTEE_W(output_size), MEM_W(U64_LOW, output_size));
        GLOBAL_W(DISPLAY_BUSY) = 1;
        GLOBAL_W(DISPLAY_IDLE_TICKS) = 0;
        MEM_W(SCHEDULER_RDP_TASK, scheduler) = (int32_t)rdp_task;
    }
    ctx->r29 = caller_stack;
}

void aero_yield_rcp_task(uint8_t* rdram, recomp_context* ctx) {
    const gpr task = MEM_W(SCHEDULER_RSP_TASK, ctx->r4);
    if (MEM_W(RCP_TASK_LIST + TASK_TYPE, task) != TASK_GRAPHICS) return;
    MEM_W(RCP_TASK_STATE, task) = MEM_W(RCP_TASK_STATE, task) | RCP_STATE_YIELD;
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    LOOKUP_FUNC(AERO_ENTRY(osSpTaskYield))(rdram, ctx);
    ctx->r29 = caller_stack;
}

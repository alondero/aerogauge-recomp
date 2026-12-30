#include "aero_port_seams.h"
#include "sdk/sdk_kernel.h"

static void pop_task(uint8_t* rdram, gpr scheduler, int32_t head, int32_t tail) {
    const int32_t next = MEM_W(RCP_TASK_NEXT, MEM_W(head, scheduler));
    MEM_W(head, scheduler) = next;
    if (next == 0) {
        MEM_W(tail, scheduler) = 0;
    }
}

static uint32_t assign_resources(uint8_t* rdram, gpr scheduler, gpr rsp_task, gpr rdp_task,
                                 uint32_t available) {
    const int32_t do_audio = MEM_W(SCHEDULER_AUDIO_WAITING, scheduler);
    const gpr graphics = MEM_W(SCHEDULER_GRAPHICS_HEAD, scheduler);
    const int32_t audio = MEM_W(SCHEDULER_AUDIO_HEAD, scheduler);

    if (do_audio != 0 && (available & RSP_FREE) != 0) {
        if (graphics != 0 && (MEM_W(RCP_TASK_FLAGS, graphics) & RCP_FLAG_PARALLEL) != 0) {
            POINTEE_W(rsp_task) = (int32_t)graphics;
        } else {
            POINTEE_W(rsp_task) = audio;
            MEM_W(SCHEDULER_AUDIO_WAITING, scheduler) = 0;
            pop_task(rdram, scheduler, SCHEDULER_AUDIO_HEAD, SCHEDULER_AUDIO_TAIL);
        }
        return available & ~(uint32_t)RSP_FREE;
    }
    if (graphics == 0) return available;

    const uint32_t state = (uint32_t)MEM_W(RCP_TASK_STATE, graphics);
    switch (MEM_W(RCP_TASK_FLAGS, graphics) & RCP_TYPE_MASK) {
        case RCP_NEEDS_BOTH:
            if ((state & RCP_STATE_YIELDED) != 0) {
                if ((available & RSP_FREE) == 0) return available;
                POINTEE_W(rsp_task) = (int32_t)graphics;
                available &= ~(uint32_t)RSP_FREE;
                if ((MEM_W(RCP_TASK_STATE, graphics) & RCP_NEEDS_RDP) != 0) {
                    POINTEE_W(rdp_task) = (int32_t)graphics;
                    available &= ~(uint32_t)RDP_FREE;
                }
            } else {
                if (available != (RSP_FREE | RDP_FREE)) return available;
                POINTEE_W(rdp_task) = (int32_t)graphics;
                POINTEE_W(rsp_task) = (int32_t)graphics;
                available = 0;
            }
            pop_task(rdram, scheduler, SCHEDULER_GRAPHICS_HEAD, SCHEDULER_GRAPHICS_TAIL);
            return available;
        case RCP_NEEDS_RSP:
        case RCP_NEEDS_RSP | RCP_FLAG_LIST_IN_RDRAM:
        case RCP_NEEDS_BOTH | RCP_FLAG_LIST_IN_RDRAM:
            if ((state & RCP_NEEDS_RSP) != 0) {
                if ((available & RSP_FREE) == 0) return available;
                POINTEE_W(rsp_task) = (int32_t)graphics;
                return available & ~(uint32_t)RSP_FREE;
            }
            if ((state & RCP_NEEDS_RDP) == 0 || (available & RDP_FREE) == 0) return available;
            POINTEE_W(rdp_task) = (int32_t)graphics;
            pop_task(rdram, scheduler, SCHEDULER_GRAPHICS_HEAD, SCHEDULER_GRAPHICS_TAIL);
            return available & ~(uint32_t)RDP_FREE;
        default:
            return available;
    }
}

void aero_schedule_rcp_tasks(uint8_t* rdram, recomp_context* ctx) {
    const gpr scheduler = ctx->r4;
    const gpr rsp_task = ctx->r5;
    const gpr rdp_task = ctx->r6;
    uint32_t available = (uint32_t)ctx->r7;
    aero_audio_sched_schedule(rdram, scheduler);
    for (;;) {
        const uint32_t remaining =
            assign_resources(rdram, scheduler, rsp_task, rdp_task, available);
        if (remaining == available) break;
        available = remaining;
    }
    ctx->r2 = (gpr)(int32_t)available;
}

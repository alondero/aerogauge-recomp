#include "aero_guest.h"
#include "aero_port_seams.h"

enum {
    SC_AUDIO_HEAD = 0x264,
    SC_GRAPHICS_HEAD = 0x268,
    SC_AUDIO_TAIL = 0x26C,
    SC_GRAPHICS_TAIL = 0x270,
    SC_DO_AUDIO = 0x280,

    TASK_NEXT = 0x00,
    TASK_STATE = 0x04,
    TASK_FLAGS = 0x08,

    RCP_DP = 1,
    RCP_SP = 2,

    STATE_NEEDS_DP = 1,
    STATE_NEEDS_SP = 2,
    STATE_YIELDED = 0x20,

    FLAGS_TYPE_MASK = 7,
    FLAGS_PARALLEL = 0x10,
};

static void pop_task(uint8_t* rdram, gpr scheduler, int32_t head, int32_t tail) {
    const int32_t next = MEM_W(TASK_NEXT, MEM_W(head, scheduler));
    MEM_W(head, scheduler) = next;
    if (next == 0) {
        MEM_W(tail, scheduler) = 0;
    }
}

static uint32_t assign_resources(uint8_t* rdram, gpr scheduler, gpr sp_task, gpr dp_task,
                                 uint32_t available) {
    const int32_t do_audio = MEM_W(SC_DO_AUDIO, scheduler);
    const gpr graphics = MEM_W(SC_GRAPHICS_HEAD, scheduler);
    const int32_t audio = MEM_W(SC_AUDIO_HEAD, scheduler);

    if (do_audio != 0 && (available & RCP_SP) != 0) {
        if (graphics != 0 && (MEM_W(TASK_FLAGS, graphics) & FLAGS_PARALLEL) != 0) {
            MEM_W(0, sp_task) = (int32_t)graphics;
        } else {
            MEM_W(0, sp_task) = audio;
            MEM_W(SC_DO_AUDIO, scheduler) = 0;
            pop_task(rdram, scheduler, SC_AUDIO_HEAD, SC_AUDIO_TAIL);
        }
        return available & ~(uint32_t)RCP_SP;
    }
    if (graphics == 0) return available;

    const uint32_t state = (uint32_t)MEM_W(TASK_STATE, graphics);
    switch (MEM_W(TASK_FLAGS, graphics) & FLAGS_TYPE_MASK) {
        case 3:
            if ((state & STATE_YIELDED) != 0) {
                if ((available & RCP_SP) == 0) return available;
                MEM_W(0, sp_task) = (int32_t)graphics;
                available &= ~(uint32_t)RCP_SP;
                if ((MEM_W(TASK_STATE, graphics) & STATE_NEEDS_DP) != 0) {
                    MEM_W(0, dp_task) = (int32_t)graphics;
                    available &= ~(uint32_t)RCP_DP;
                }
            } else {
                if (available != (RCP_SP | RCP_DP)) return available;
                MEM_W(0, dp_task) = (int32_t)graphics;
                MEM_W(0, sp_task) = (int32_t)graphics;
                available = 0;
            }
            pop_task(rdram, scheduler, SC_GRAPHICS_HEAD, SC_GRAPHICS_TAIL);
            return available;
        case 2:
        case 6:
        case 7:
            if ((state & STATE_NEEDS_SP) != 0) {
                if ((available & RCP_SP) == 0) return available;
                MEM_W(0, sp_task) = (int32_t)graphics;
                return available & ~(uint32_t)RCP_SP;
            }
            if ((state & STATE_NEEDS_DP) == 0 || (available & RCP_DP) == 0) return available;
            MEM_W(0, dp_task) = (int32_t)graphics;
            pop_task(rdram, scheduler, SC_GRAPHICS_HEAD, SC_GRAPHICS_TAIL);
            return available & ~(uint32_t)RCP_DP;
        default:
            return available;
    }
}

void aero_schedule_rcp_tasks(uint8_t* rdram, recomp_context* ctx) {
    const gpr scheduler = ctx->r4;
    const gpr sp_task = ctx->r5;
    const gpr dp_task = ctx->r6;
    uint32_t available = (uint32_t)ctx->r7;
    aero_audio_sched_schedule(rdram, scheduler);
    for (;;) {
        const uint32_t remaining =
            assign_resources(rdram, scheduler, sp_task, dp_task, available);
        if (remaining == available) break;
        available = remaining;
    }
    ctx->r2 = (gpr)(int32_t)available;
}

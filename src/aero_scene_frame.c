#include "aero_guest.h"
#include "aero_port_seams.h"

#define SCENE_CURRENT   AERO_GUEST(0x8013FF80u, 0x8013D000u)
#define SCENE_REQUESTED AERO_GUEST(0x8013FF84u, 0x8013D004u)

enum { SCENE_FRAME_SIZE = 0x18 };

void aero_run_scene_frame(uint8_t* rdram, recomp_context* ctx) {
    aero_haptics_frame(rdram);
    aero_warp_tick(rdram, ctx);
    aero_savestate_tick(rdram);

    const gpr caller_stack = ctx->r29;
    ctx->r29 = ADD32(caller_stack, -SCENE_FRAME_SIZE);

    const int32_t requested = MEM_W(0, SCENE_REQUESTED);
    if (MEM_W(0, SCENE_CURRENT) != requested) {
        MEM_W(0, SCENE_CURRENT) = requested;
    }
    AERO_CALL(0x80015F2Cu, 0x800168A0u);

    switch (MEM_W(0, SCENE_CURRENT)) {
        case 2:
            AERO_CALL(0x8000CCF0u, 0x8000D400u);
            break;
        case 3:
        case 4:
        case 6:
        case 7:
            AERO_CALL(0x80015D70u, 0x800166E4u);
            break;
        case 5:
            AERO_CALL(0x80015FD0u, 0x80016940u);
            break;
        case 8:
            AERO_CALL(0x80015D70u, 0x800166E4u);
            if (ctx->r2 != 0) {
                AERO_CALL(0x8001E4A4u, 0x8001ED1Cu);
            }
            break;
        default:
            break;
    }
    ctx->r29 = caller_stack;
}

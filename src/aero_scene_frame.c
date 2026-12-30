#include "aero_atmosphere.h"
#include "aero_guest.h"
#include "aero_port_seams.h"
#include "aero_race_options.h"

enum { SCENE_FRAME_SIZE = 0x18 };

void aero_run_scene_frame(uint8_t* rdram, recomp_context* ctx) {
    aero_haptics_frame(rdram);
    aero_warp_tick(rdram, ctx);
    aero_savestate_tick(rdram);
    aero_race_options_tick();
    aero_haze_tick(rdram);

    const gpr caller_stack = ctx->r29;
    ctx->r29 = ADD32(caller_stack, -SCENE_FRAME_SIZE);

    const int32_t requested = GLOBAL_W(SCENE_REQUESTED);
    if (GLOBAL_W(SCENE_CURRENT) != requested) {
        GLOBAL_W(SCENE_CURRENT) = requested;
    }
    AERO_CALL(aero_load_common_assets);

    switch (GLOBAL_W(SCENE_CURRENT)) {
        case SCENE_SEQUENCE:
            AERO_CALL(aero_update_sequence);
            break;
        case SCENE_TITLE:
        case SCENE_MAIN_MENU:
        case SCENE_AFTER_RACE:
        case SCENE_PAK_MENU:
            AERO_CALL(aero_load_scene_overlay);
            break;
        case SCENE_RACE:
            AERO_CALL(aero_run_race_scene);
            break;
        case SCENE_TRIAL_MENU:
            AERO_CALL(aero_load_scene_overlay);
            if (ctx->r2 != 0) {
                AERO_CALL(aero_play_song_16);
            }
            break;
        default:
            break;
    }
    ctx->r29 = caller_stack;
}

#include "aero_scene_effects.h"

#include <stdatomic.h>

#include "aero_display_list.h"
#include "aero_post_process.h"
#include "aero_race.h"
#include "rt64_extended_gbi.h"

enum { VIEW_COUNT = 2 };

static atomic_int renderer_support;
static float boosts[VIEW_COUNT];

void aero_scene_effects_set_supported(int supported) {
    atomic_store_explicit(&renderer_support, supported, memory_order_relaxed);
}

int aero_scene_effects_supported(void) {
    return atomic_load_explicit(&renderer_support, memory_order_relaxed);
}

static AeroPostProcessTelemetry read_telemetry(uint8_t* rdram, int view) {
    const int32_t phase = GLOBAL_W(SCENE_PHASE);
    const gpr car = aero_car(view);
    boosts[view] = aero_post_process_boost(boosts[view], MEM_BU(CAR_BOOST_TIMER, car) != 0);
    return (AeroPostProcessTelemetry){
        .speed = aero_post_process_speed(aero_guest_load_f32(rdram, car, CAR_SPEED)),
        .boost = boosts[view],
        .race_active = phase == PHASE_COUNTDOWN || phase == PHASE_RACING,
        .split_screen = aero_race_mode(rdram) == RACE_MODE_VERSUS,
    };
}

void aero_scene_effects_finish_view(uint8_t* rdram, gpr holder, int view) {
    if (!aero_scene_effects_supported()) return;
    if (view < 0 || view >= VIEW_COUNT || GLOBAL_W(SCENE_CURRENT) != SCENE_RACE) return;
    const AeroPostProcess effects = aero_post_process_for(read_telemetry(rdram, view));
    if (aero_post_process_is_off(effects)) return;
    aero_guest_emit(rdram, holder, PARAM(RT64_HOOK_OPCODE, 8, 24) | PARAM(RT64_HOOK_MAGIC_NUMBER, 24, 0),
                    PARAM(RT64_HOOK_OP_ENABLE, 4, 28) | PARAM(RT64_EXTENDED_OPCODE, 8, 0));
    aero_guest_emit(rdram, holder, PARAM(RT64_EXTENDED_OPCODE, 8, 24) | PARAM(G_EX_SCENEEFFECTS_V1, 24, 0),
                    aero_post_process_pack(effects));
}

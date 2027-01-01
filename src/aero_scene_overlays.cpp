#include "aero_scene_overlays.h"

#include "aero_craft_light.h"
#include "aero_gfx_commands.h"
#include "aero_guest.h"
#include "aero_port_seams.h"
#include "aero_scene_effects.h"
#include "rt64_extended_gbi.h"

extern "C" void aero_scene_overlays_finish_view(uint8_t* rdram, gpr holder, gpr scene_camera, int view) {
    constexpr int kViews = 2;
    if (!aero_scene_effects_supported() || view < 0 || view >= kViews || GLOBAL_W(SCENE_CURRENT) != SCENE_RACE) return;
    const uint32_t lists[] = {aero::craft_light::reflections(rdram, scene_camera, view),
                              aero::fx::overlay_list(rdram, scene_camera, view)};
    if (lists[0] == 0 && lists[1] == 0) return;
    aero_guest_emit(rdram, holder, PARAM(RT64_HOOK_OPCODE, 8, 24) | PARAM(RT64_HOOK_MAGIC_NUMBER, 24, 0),
                    PARAM(RT64_HOOK_OP_ENABLE, 4, 28) | PARAM(RT64_EXTENDED_OPCODE, 8, 0));
    for (uint32_t list : lists)
        if (list != 0) aero_guest_emit(rdram, holder, GFX_CALL_LIST, list);
}

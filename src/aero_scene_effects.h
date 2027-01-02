#ifndef AERO_SCENE_EFFECTS_H
#define AERO_SCENE_EFFECTS_H

#include "recomp.h"

#ifdef __cplusplus
extern "C" {
#endif

void aero_scene_effects_set_supported(int supported);
int aero_scene_effects_supported(void);
void aero_scene_effects_finish_view(uint8_t* rdram, gpr holder, int view);

#ifdef __cplusplus
}
#endif

#endif

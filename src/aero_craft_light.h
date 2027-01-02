#pragma once

#include <cstdint>

#include "recomp.h"

namespace aero::craft_light {

uint32_t reflections(uint8_t* rdram, gpr scene_camera, int view);

}

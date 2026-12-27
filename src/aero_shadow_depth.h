#ifndef AERO_SHADOW_DEPTH_H
#define AERO_SHADOW_DEPTH_H

#include <stdint.h>

#include "ultramodern/ultra64.h"

struct AeroShadowDepthResult {
    uint32_t course_modes = 0;
    uint32_t car_modes = 0;
    uint32_t patched_passes = 0;
    uint32_t unpatched_passes = 0;

    bool operator==(const AeroShadowDepthResult&) const = default;
};

AeroShadowDepthResult aero_patch_racer_shadow_depth(uint8_t* rdram, uint32_t rdram_size,
                                                    const OSTask* task);

#endif

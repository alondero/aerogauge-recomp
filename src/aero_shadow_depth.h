#ifndef AERO_SHADOW_DEPTH_H
#define AERO_SHADOW_DEPTH_H

#include <stdint.h>

#include "ultramodern/ultra64.h"

void aero_patch_racer_shadow_depth(uint8_t* rdram, uint32_t rdram_size,
                                   const OSTask* task);

#endif

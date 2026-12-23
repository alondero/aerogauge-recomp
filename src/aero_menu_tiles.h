#ifndef AERO_MENU_TILES_H
#define AERO_MENU_TILES_H

#include "aero_guest_math.h"
#include "aero_menu_sprite.h"

enum { STEP_WHOLE_TEXEL = 0x04000400 };

static inline uint32_t aero_load_color(uint8_t* rdram, gpr color) {
    return aero_rgba(MEM_BU(0, color), MEM_BU(1, color), MEM_BU(2, color), MEM_BU(3, color));
}

void aero_begin_solid_intensity(AeroDisplayList* list, uint32_t rgba);

#endif

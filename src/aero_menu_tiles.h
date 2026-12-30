#ifndef AERO_MENU_TILES_H
#define AERO_MENU_TILES_H

#include "aero_guest_math.h"
#include "aero_menu_sprite.h"

static inline uint32_t aero_load_color(uint8_t* rdram, gpr color) {
    return aero_rgba(MEM_BU(MENU_COLOR_RED, color), MEM_BU(MENU_COLOR_GREEN, color), MEM_BU(MENU_COLOR_BLUE, color),
                     MEM_BU(MENU_COLOR_ALPHA, color));
}

void aero_begin_solid_intensity(AeroDisplayList* list, uint32_t rgba);

#endif

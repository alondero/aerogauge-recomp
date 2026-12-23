#ifndef AERO_DISPLAY_LIST_H
#define AERO_DISPLAY_LIST_H

#include "aero_guest_sdk.h"

typedef struct {
    uint8_t* rdram;
    gpr cursor;
} AeroDisplayList;

static inline void aero_gfx(AeroDisplayList* list, uint32_t w0, uint32_t w1) {
    uint8_t* rdram = list->rdram;
    MEM_W(0, list->cursor) = (int32_t)w0;
    MEM_W(4, list->cursor) = (int32_t)w1;
    list->cursor = ADD32(list->cursor, 8);
}

static inline uint32_t aero_rectangle_corner(int32_t x, int32_t y) {
    return ((uint32_t)x << 2 & 0xFFF) << 12 | ((uint32_t)y << 2 & 0xFFF);
}

static inline uint32_t aero_rgba(uint32_t red, uint32_t green, uint32_t blue, uint32_t alpha) {
    return red << 24 | green << 16 | blue << 8 | alpha;
}

static inline void aero_gfx_pipe_sync(AeroDisplayList* list) {
    aero_gfx(list, 0xE7000000u, 0);
}

static inline void aero_gfx_texture_rectangle(AeroDisplayList* list, int32_t left, int32_t top, int32_t right,
                                              int32_t bottom, uint32_t texture, uint32_t step) {
    aero_gfx(list, 0xE4000000u | aero_rectangle_corner(right, bottom), aero_rectangle_corner(left, top));
    aero_gfx(list, 0xB4000000u, texture);
    aero_gfx(list, 0xB3000000u, step);
}

#endif

#ifndef AERO_DISPLAY_LIST_H
#define AERO_DISPLAY_LIST_H

#include "aero_gfx_commands.h"
#include "aero_guest_sdk.h"

typedef struct {
    uint8_t* rdram;
    gpr cursor;
} AeroDisplayList;

static inline void aero_gfx(AeroDisplayList* list, uint32_t w0, uint32_t w1) {
    uint8_t* rdram = list->rdram;
    POINTEE_W(list->cursor) = (int32_t)w0;
    MEM_W(DISPLAY_COMMAND_ARGUMENT, list->cursor) = (int32_t)w1;
    list->cursor = ADD32(list->cursor, DISPLAY_COMMAND_SIZE);
}

static inline uint32_t aero_rectangle_corner(int32_t x, int32_t y) {
    return ((uint32_t)x << 2 & 0xFFF) << 12 | ((uint32_t)y << 2 & 0xFFF);
}

static inline void aero_gfx_pipe_sync(AeroDisplayList* list) {
    aero_gfx(list, GFX_PIPE_SYNC, 0);
}

static inline void aero_gfx_texture_rectangle(AeroDisplayList* list, int32_t left, int32_t top, int32_t right,
                                              int32_t bottom, uint32_t texture, uint32_t step) {
    aero_gfx(list, GFX_TEXTURE_RECTANGLE | aero_rectangle_corner(right, bottom), aero_rectangle_corner(left, top));
    aero_gfx(list, GFX_TEXTURE_ORIGIN, texture);
    aero_gfx(list, GFX_TEXTURE_STEP, step);
}

static inline void aero_emit_scissor(uint8_t* rdram, gpr holder, int32_t left, int32_t top, int32_t right,
                                     int32_t bottom) {
    aero_guest_emit(rdram, holder, GFX_SET_SCISSOR | aero_rectangle_corner(left, top),
                    aero_rectangle_corner(right, bottom));
}

static inline void aero_gfx_sample_bilinear(AeroDisplayList* list) {
    aero_gfx(list, GFX_SET_TEXTURE_PERSPECTIVE, 0);
    aero_gfx(list, GFX_SET_TEXTURE_LOD, 0);
    aero_gfx(list, GFX_SET_TEXTURE_FILTER, TEXTURE_FILTER_BILINEAR);
    aero_gfx(list, GFX_SET_TEXTURE_CONVERSION, TEXTURE_CONVERSION_FILTER);
}

#endif

#ifndef AERO_MENU_TILE_H
#define AERO_MENU_TILE_H

#include "aero_menu_sprite.h"

#define TEXTURE_WRAPPED TEXTURE_REPEATED_ACROSS

#define MENU_LENGTH(values)        ((int)(sizeof(values) / sizeof((values)[0])))

typedef struct { AeroListFrame list; gpr record; } AeroSpriteFrame;

static inline AeroSpriteFrame aero_open_sprite_list(uint8_t* rdram, recomp_context* ctx, gpr target) {
    enum { FRAME = 0x30, RECORD = -0x18, HOLDER = LIST_HOLDER };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr holder = ADD32(caller_stack, HOLDER);
    POINTEE_W(holder) = POINTEE_W(target);
    return (AeroSpriteFrame){{caller_stack, target, holder}, ADD32(caller_stack, RECORD)};
}

static inline AeroDisplayList aero_resume_list(uint8_t* rdram, AeroListFrame frame) {
    return (AeroDisplayList){rdram, POINTEE_W(frame.holder)};
}

static inline void aero_finish_list(recomp_context* ctx, AeroDisplayList list, AeroListFrame frame) {
    uint8_t* rdram = list.rdram;
    POINTEE_W(frame.target) = (int32_t)list.cursor;
    ctx->r29 = frame.caller_stack;
}

static inline void aero_gfx_prim_color(AeroDisplayList* list, uint32_t rgba) {
    aero_gfx(list, GFX_SET_PRIMITIVE_COLOR, rgba);
}

static inline void aero_gfx_begin_tinted(AeroDisplayList* list, uint32_t render_mode, uint32_t combine_first,
                                         uint32_t combine_second) {
    aero_gfx_blend_mode(list, render_mode, GFX_SET_COMBINE | combine_first, combine_second);
}

static inline void aero_gfx_sample_untinted(AeroDisplayList* list) {
    aero_gfx(list, GFX_SET_TEXTURE_PERSPECTIVE, TEXTURE_PERSPECTIVE_OFF);
    aero_gfx(list, GFX_SET_TEXTURE_LOD, TEXTURE_LOD_OFF);
    aero_gfx(list, GFX_SET_TEXTURE_FILTER, TEXTURE_FILTER_BILINEAR);
    aero_gfx(list, GFX_SET_TEXTURE_CONVERSION, TEXTURE_CONVERSION_FILTER);
    aero_gfx(list, GFX_SET_TEXTURE_PALETTE_MODE, PALETTE_MODE_OFF);
}

static inline void aero_gfx_enable_palette(AeroDisplayList* list) {
    aero_gfx(list, GFX_SET_TEXTURE_PALETTE_MODE, PALETTE_MODE_RGBA16);
}

static inline void aero_gfx_load_palette(AeroDisplayList* list, AeroRegional palette) {
    aero_gfx_load_colors(list, (uint32_t)aero_regional(palette), SMALL_PALETTE_COLORS);
}

static inline void aero_gfx_load_picture(AeroDisplayList* list, AeroTextureFormat format, int bits, uint32_t pixels,
                                         int32_t width, int32_t height) {
    aero_gfx_texture(list, &(AeroTexture){format, bits, pixels, TEXTURE_CLAMPED, width, 0, 0, width - 1, height - 1});
}

static inline void aero_gfx_unit_rectangle(AeroDisplayList* list, AeroRect area) {
    aero_gfx_texture_rectangle(list, area.left, area.top, area.right, area.bottom, 0, STEP_ONE_TEXEL);
}

static inline gpr aero_sprite_slot(gpr sprites, int slot) {
    return ADD32(sprites, slot * SPRITE_SIZE);
}

static inline int aero_is_menu_pressed(uint8_t* rdram, uint32_t buttons) {
    return (GLOBAL_HU(MENU_PRESSED) & buttons) != 0;
}

static inline uint8_t aero_next_phase(uint8_t* rdram, gpr phase, int32_t period) {
    const uint8_t next = POINTEE_BU(phase) + 1;
    POINTEE_B(phase) = next == period ? 0 : next;
    return next;
}

#endif

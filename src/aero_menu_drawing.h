#ifndef AERO_MENU_DRAWING_H
#define AERO_MENU_DRAWING_H

#include "aero_guest_math.h"
#include "aero_menu_sprite.h"

enum {
    PLAYER_2_VOICE = 5,
    SOUND_DENIED = 0x29,

    STICK_ACROSS = 30,
    STICK_ALONG = 50,

    SHOWN_CRAFT_WIDTH = 38,
    SHOWN_CRAFT_HEIGHT = 25,
    STORED_CRAFT_WIDTH = 40,
};

typedef struct {
    AeroTextureFormat format;
    int bits;
    AeroRegional pixels;
    int16_t width, height;
} AeroPicture;

typedef struct { int across, along; } AeroMenuStick;

void aero_draw_mode_heading(uint8_t* rdram, recomp_context* ctx);
void aero_draw_palette_picture(uint8_t* rdram, recomp_context* ctx);

static inline void aero_draw_menu_part(uint8_t* rdram, recomp_context* ctx, recomp_func_t* part, gpr holder) {
    ctx->r4 = holder;
    part(rdram, ctx);
}

static inline void aero_draw_record(uint8_t* rdram, recomp_context* ctx, uint32_t draw, gpr holder, gpr record) {
    aero_menu_call(rdram, ctx, draw, holder, record, ctx->r6);
}

static inline AeroDisplayList aero_begin_tile(uint8_t* rdram, recomp_context* ctx, uint32_t begin, gpr holder,
                                              gpr color) {
    aero_menu_call(rdram, ctx, begin, holder, color, ctx->r6);
    return (AeroDisplayList){rdram, POINTEE_W(holder)};
}

static inline void aero_store_list(AeroDisplayList list, gpr holder) {
    uint8_t* rdram = list.rdram;
    POINTEE_W(holder) = (int32_t)list.cursor;
}

static inline void aero_close_tile(recomp_context* ctx, AeroListFrame frame, AeroDisplayList* list) {
    aero_gfx_pipe_sync(list);
    aero_store_list(*list, frame.holder);
    aero_close_list(list->rdram, ctx, frame);
}

static inline void aero_gfx_load_part(AeroDisplayList* list, const AeroPicture* picture, AeroRect part) {
    const AeroTexture texture = {picture->format, picture->bits, (uint32_t)aero_regional(picture->pixels),
                                 TEXTURE_CLAMPED, picture->width, part.left, part.top, part.right - 1,
                                 part.bottom - 1};
    aero_gfx_texture(list, &texture);
}

static inline void aero_gfx_load_picture(AeroDisplayList* list, const AeroPicture* picture) {
    aero_gfx_load_part(list, picture, (AeroRect){0, 0, picture->width, picture->height});
}

static inline void aero_gfx_fill_area(AeroDisplayList* list, AeroRect area) {
    aero_gfx_texture_rectangle(list, area.left, area.top, area.right, area.bottom, 0, ONE_TEXEL_STEP);
}

static inline void aero_gfx_draw_picture(AeroDisplayList* list, const AeroPicture* picture, AeroRect area) {
    aero_gfx_load_picture(list, picture);
    aero_gfx_fill_area(list, area);
}

static inline void aero_gfx_draw_columns(AeroDisplayList* list, const AeroPicture* picture, int columns, int left,
                                         int top) {
    for (int column = 0; column < picture->width; column += columns) {
        aero_gfx_load_part(list, picture, (AeroRect){column, 0, column + columns, picture->height});
        aero_gfx_texture_rectangle(list, left + column, top, left + column + columns, top + picture->height,
                                   TEXTURE_ACROSS(column), ONE_TEXEL_STEP);
    }
}

static inline void aero_draw_tinted_picture_part(uint8_t* rdram, recomp_context* ctx, uint32_t begin, gpr color,
                                                 const AeroPicture* picture, AeroRect area) {
    const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, 0);
    AeroDisplayList list = aero_begin_tile(rdram, ctx, begin, frame.holder, color);
    aero_gfx_draw_picture(&list, picture, area);
    aero_close_tile(ctx, frame, &list);
}

static inline void aero_gfx_begin_tinted(AeroDisplayList* list, int blended) {
    aero_gfx_pipe_sync(list);
    aero_gfx(list, GFX_SET_CYCLE_TYPE, CYCLE_TYPE_ONE);
    aero_gfx(list, GFX_SET_RENDER_MODE, blended ? RENDER_BLENDED : RENDER_SOLID);
    aero_gfx(list, GFX_TINT_COLOR, blended ? GFX_KEEP_TEXTURE_ALPHA : GFX_USE_TINT_ALPHA);
}

static inline void aero_gfx_sample_texels(AeroDisplayList* list) {
    aero_gfx(list, GFX_SET_TEXTURE_PERSPECTIVE, TEXTURE_PERSPECTIVE_OFF);
    aero_gfx(list, GFX_SET_TEXTURE_LOD, TEXTURE_LOD_OFF);
    aero_gfx(list, GFX_SET_TEXTURE_FILTER, TEXTURE_FILTER_BILINEAR);
    aero_gfx(list, GFX_SET_TEXTURE_CONVERSION, TEXTURE_CONVERSION_FILTER);
    aero_gfx(list, GFX_SET_TEXTURE_PALETTE_MODE, PALETTE_MODE_OFF);
}

static inline void aero_set_text_color(uint8_t* rdram, recomp_context* ctx, uint32_t rgba) {
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_text_color), rgba >> 24, rgba >> 16 & 0xFF, rgba >> 8 & 0xFF,
                    rgba & 0xFF);
}

static inline void aero_draw_text_at(uint8_t* rdram, recomp_context* ctx, gpr holder, int32_t x, int32_t y, gpr text,
                                     gpr font) {
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_set_text_position), x, y, font);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_draw_text), holder, text, font);
}

static inline int aero_step_counter(uint8_t* rdram, gpr counter, uint8_t period) {
    const uint8_t next = POINTEE_BU(counter) + 1;
    POINTEE_B(counter) = next == period ? 0 : (int8_t)next;
    return next == period;
}

static inline int aero_is_accept_pressed(uint8_t* rdram) {
    return (GLOBAL_HU(MENU_PRESSED) & (MENU_BUTTON_A | MENU_BUTTON_Z)) != 0;
}

static inline int aero_is_cancel_pressed(uint8_t* rdram) {
    return (GLOBAL_HU(MENU_PRESSED) & MENU_BUTTON_B) != 0;
}

static inline void aero_set_black_fade(uint8_t* rdram) {
    aero_store_color(rdram, MENU_FADE_COLOR, 0x000000FFu);
    aero_store_rect(rdram, MENU_SCREEN_RECT, (AeroRect){0, 0, 319, 239});
}

static inline uint8_t aero_fade_menu(uint8_t* rdram, recomp_context* ctx, gpr finished, int32_t seconds,
                                     int fade_in) {
    const uint8_t result = (uint8_t)aero_menu_fade(rdram, ctx, seconds, fade_in);
    POINTEE_B(finished) = (int8_t)result;
    return result;
}

#endif

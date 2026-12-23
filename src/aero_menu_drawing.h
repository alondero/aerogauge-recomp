#ifndef AERO_MENU_DRAWING_H
#define AERO_MENU_DRAWING_H

#include "aero_guest_math.h"
#include "aero_menu_sprite.h"

#define MENU_SHADE_COLOR     AERO_GUEST(0x8019EDE4u, 0x8019BDE4u)
#define MENU_EXIT_RECT       AERO_GUEST(0x8019EDF8u, 0x8019BDF8u)
#define MENU_STICK_X         AERO_GUEST(0x8019EE08u, 0x8019BE08u)
#define MENU_STICK_Y         AERO_GUEST(0x8019EE10u, 0x8019BE10u)
#define REQUESTED_SCENE      AERO_GUEST(0x8013FF84u, 0x8013D004u)
#define RACE_SETUP           AERO_GUEST(0x8013FF90u, 0x8013D010u)
#define GAME_MODE            AERO_GUEST(0x8008F290u, 0x8008D1F0u)
#define TIME_FONT            AERO_GUEST(0x8008C31Cu, 0x8008BEBCu)

#define BEGIN_SOLID_TILE     AERO_ADDR(0x800557F4u, 0x80056260u)
#define BEGIN_BLENDED_TILE   AERO_ADDR(0x800558FCu, 0x80056368u)
#define BEGIN_CUTOUT_TILE    AERO_ADDR(0x80055674u, 0x800561A0u)
#define SET_TEXT_POSITION    AERO_ADDR(0x8001F6B4u, 0x8001FF64u)
#define SET_TEXT_COLOR       AERO_ADDR(0x8001F75Cu, 0x80020014u)
#define DRAW_TEXT            AERO_ADDR(0x8001F790u, 0x80020048u)
#define FORMAT_TEXT          AERO_ADDR(0x8006BA04u, 0x8006D324u)
#define COPY_STRING          AERO_ADDR(0x80025920u, 0x80026600u)
#define SPLIT_RACE_TIME      AERO_ADDR(0x80016238u, 0x80016BCCu)

#define RECORD_ASSET(address) {(address), (address) - 0x7D50u}
#define TRIAL_ASSET(address)  {(address), (address) - 0x8260u}
#define BORDER_ASSET(address) {(address), (address) - 0x8280u}
#define SHARED_ASSET(address) {(address), (address)}

enum {
    ONE_TEXEL_STEP = 0x04000400,
    MIRRORED_TEXEL_STEP = (int32_t)0xFC000400u,

    SECONDS_FIFTH = 0x3E4CCCCD,
    SECONDS_ONE = 0x3F800000,

    PLAYER_2_VOICE = 5,
    SOUND_CANCEL = 0x26,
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

void aero_draw_menu_borders(uint8_t* rdram, recomp_context* ctx);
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
    return (AeroDisplayList){rdram, MEM_W(0, holder)};
}

static inline void aero_store_list(AeroDisplayList list, gpr holder) {
    uint8_t* rdram = list.rdram;
    MEM_W(0, holder) = (int32_t)list.cursor;
}

static inline void aero_close_tile(recomp_context* ctx, AeroListFrame frame, AeroDisplayList* list) {
    aero_gfx_pipe_sync(list);
    aero_store_list(*list, frame.holder);
    aero_close_list(list->rdram, ctx, frame);
}

static inline void aero_gfx_scissor(AeroDisplayList* list, AeroRect area) {
    aero_gfx(list, 0xED000000u | aero_rectangle_corner(area.left, area.top),
             aero_rectangle_corner(area.right, area.bottom));
}

static inline void aero_gfx_full_scissor(AeroDisplayList* list) {
    aero_gfx_scissor(list, (AeroRect){0, 8, 319, 231});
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
                                   (uint32_t)column << 21, ONE_TEXEL_STEP);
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
    aero_gfx(list, 0xBA001402u, 0);
    aero_gfx(list, 0xB900031Du, blended ? 0x00504240u : 0x0F0A4000u);
    aero_gfx(list, 0xFC11FE23u, blended ? 0xFFFFF3F9u : 0xFFFFF7FBu);
}

static inline void aero_gfx_sample_texels(AeroDisplayList* list) {
    aero_gfx(list, 0xBA001301u, 0);
    aero_gfx(list, 0xBA001001u, 0);
    aero_gfx(list, 0xBA000C02u, 0x2000u);
    aero_gfx(list, 0xBA000903u, 0xC00u);
    aero_gfx(list, 0xBA000E02u, 0);
}

static inline void aero_set_text_color(uint8_t* rdram, recomp_context* ctx, uint32_t rgba) {
    aero_guest_call(rdram, ctx, SET_TEXT_COLOR, rgba >> 24, rgba >> 16 & 0xFF, rgba >> 8 & 0xFF, rgba & 0xFF);
}

static inline void aero_draw_text_at(uint8_t* rdram, recomp_context* ctx, gpr holder, int32_t x, int32_t y, gpr text,
                                     gpr font) {
    aero_menu_call(rdram, ctx, SET_TEXT_POSITION, x, y, font);
    aero_menu_call(rdram, ctx, DRAW_TEXT, holder, text, font);
}

static inline int aero_step_counter(uint8_t* rdram, gpr counter, uint8_t period) {
    const uint8_t next = MEM_BU(0, counter) + 1;
    MEM_B(0, counter) = next == period ? 0 : (int8_t)next;
    return next == period;
}

static inline int aero_is_accept_pressed(uint8_t* rdram) {
    return (MEM_HU(0, MENU_PRESSED) & (MENU_BUTTON_A | MENU_BUTTON_Z)) != 0;
}

static inline int aero_is_cancel_pressed(uint8_t* rdram) {
    return (MEM_HU(0, MENU_PRESSED) & MENU_BUTTON_B) != 0;
}

static inline void aero_set_black_fade(uint8_t* rdram) {
    aero_store_color(rdram, MENU_FADE_COLOR, 0x000000FFu);
    aero_store_rect(rdram, MENU_SCREEN_RECT, (AeroRect){0, 0, 319, 239});
}

static inline uint8_t aero_fade_menu(uint8_t* rdram, recomp_context* ctx, gpr finished, int32_t seconds,
                                     int fade_in) {
    const uint8_t result = (uint8_t)aero_menu_fade(rdram, ctx, seconds, fade_in);
    MEM_B(0, finished) = (int8_t)result;
    return result;
}

#endif

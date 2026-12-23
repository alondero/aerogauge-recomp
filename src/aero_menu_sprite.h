#ifndef AERO_MENU_SPRITE_H
#define AERO_MENU_SPRITE_H

#include "aero_display_list.h"

#define MENU_FADE_COLOR      AERO_GUEST(0x8019EDDCu, 0x8019BDDCu)
#define MENU_BLINK_COLOR     AERO_GUEST(0x8019EDE0u, 0x8019BDE0u)
#define MENU_SCREEN_RECT     AERO_GUEST(0x8019EDE8u, 0x8019BDE8u)
#define MENU_BLINK_RECT      AERO_GUEST(0x8019EDF0u, 0x8019BDF0u)
#define MENU_LAST_DIRECTION  AERO_GUEST(0x8019EE00u, 0x8019BE00u)
#define MENU_PRESSED         AERO_GUEST(0x8019EE02u, 0x8019BE02u)
#define MENU_PRESSED_2       AERO_GUEST(0x8019EE04u, 0x8019BE04u)
#define MENU_DIRECTION       AERO_GUEST(0x8008F640u, 0x8008D5A0u)
#define MUSIC_VOLUME_LEVEL   AERO_GUEST(0x80109BDCu, 0x80106CCCu)
#define SOUND_VOICES         AERO_GUEST(0x80109C28u, 0x80106D18u)

#define START_MUSIC          AERO_ADDR(0x800005C0u, 0x800005C0u)
#define STOP_MUSIC           AERO_ADDR(0x80000610u, 0x8000060Cu)
#define PLAY_SOUND           AERO_ADDR(0x800013C0u, 0x800014A0u)
#define FADE_MUSIC           AERO_ADDR(0x800048B0u, 0x80004ACCu)
#define SELECT_SEQUENCE      AERO_ADDR(0x8000CDF8u, 0x8000D500u)
#define FADE_COLOR           AERO_ADDR(0x80052E60u, 0x80054190u)
#define FLASH_COLOR          AERO_ADDR(0x80052F84u, 0x800542C8u)
#define BLINK_RECT           AERO_ADDR(0x80053318u, 0x800546B4u)
#define DRAW_BACKGROUND      AERO_ADDR(0x80053394u, 0x80054730u)
#define DRAW_SPRITE          AERO_ADDR(0x80053E7Cu, 0x800552B4u)
#define DRAW_BLENDED_SPRITE  AERO_ADDR(0x80054290u, 0x800556FCu)
#define DRAW_TILE            AERO_ADDR(0x80054AB8u, 0x80055B44u)
#define DRAW_BLENDED_TILE    AERO_ADDR(0x80054DC8u, 0x800556FCu)
#define BEGIN_PALETTE_TILE   AERO_ADDR(0x800555B4u, 0x800560E0u)
#define FILL_RECT            AERO_ADDR(0x80055A04u, 0x80056470u)
#define IS_ANY_BUTTON        AERO_ADDR(0x80055B14u, 0x80056580u)
#define BEGIN_INTENSITY_TILE AERO_ADDR(0x80057844u, 0x80057A10u)
#define READ_MENU_PADS       AERO_ADDR(0x80057930u, 0x80057B00u)
#define KEEP_MENU_DIRECTION  AERO_ADDR(0x80057AA0u, 0x80057C70u)

enum {
    MENU_BUTTON_A = 0x8000,
    MENU_BUTTON_B = 0x4000,
    MENU_BUTTON_Z = 0x2000,
    MENU_BUTTON_START = 0x1000,

    DIRECTION_UP = -2,
    DIRECTION_LEFT = -1,
    DIRECTION_RIGHT = 1,
    DIRECTION_DOWN = 2,

    MENU_VOICE = 4,
    SOUND_MOVE = 0x28,
    SOUND_ACCEPT = 0x2A,
    MUSIC_FULL_VOLUME = 0x6E14,
    MUSIC_LOGOS = 0x14,
    MUSIC_STANDINGS = 0x10,

    VOICE_SIZE = 0x18,
    VOICE_VOLUME = 0x0C,
    VOICE_PITCH = 0x14,

    SPRITE_SIZE = 0x14,
    SPRITE_WIDTH = 0x00,
    SPRITE_HEIGHT = 0x02,
    SPRITE_TILE_WIDTH = 0x04,
    SPRITE_TILE_HEIGHT = 0x06,
    SPRITE_X = 0x08,
    SPRITE_Y = 0x0A,
    SPRITE_PIXELS = 0x0C,
    SPRITE_PALETTE = 0x10,

    SCENE_SEQUENCE = 2,
    SCENE_TITLE = 3,
    SCENE_MAIN_MENU = 4,
    SCENE_RACE = 5,
    SCENE_PAK_MENU = 7,
    SCENE_SETUP_WORD = 8,
    SCENE_SAVE = 9,

    LIST_FRAME_ARGUMENTS = 0x2C,
};

typedef struct { uint32_t us, jp; } AeroRegional;

typedef struct {
    uint16_t width, height, tile_width, tile_height;
    int16_t x, y;
    AeroRegional pixels, palette;
} AeroSprite;

typedef struct { int16_t left, top, right, bottom; } AeroRect;

typedef enum { TEXTURE_PALETTE = 2, TEXTURE_INTENSITY_ALPHA = 3, TEXTURE_INTENSITY = 4 } AeroTextureFormat;

typedef struct {
    AeroTextureFormat format;
    int bits;
    uint32_t pixels, modes;
    int32_t image_width, left, top, right, bottom;
} AeroTexture;

#define TEXTURE_CLAMPED 0x00080200u

typedef struct { gpr caller_stack, target, holder; } AeroListFrame;

static inline gpr aero_regional(AeroRegional address) {
    return (gpr)(int32_t)AERO_ADDR(address.us, address.jp);
}

static inline void aero_menu_call(uint8_t* rdram, recomp_context* ctx, uint32_t function, gpr a0, gpr a1, gpr a2) {
    aero_guest_call(rdram, ctx, function, a0, a1, a2, ctx->r7);
}

static inline gpr aero_menu_query(uint8_t* rdram, recomp_context* ctx, uint32_t function, gpr a0, gpr a1, gpr a2) {
    return aero_guest_result(rdram, ctx, function, a0, a1, a2, ctx->r7);
}

static inline AeroListFrame aero_open_sized_list(uint8_t* rdram, recomp_context* ctx, gpr target, int32_t frame) {
    const gpr caller_stack = aero_guest_enter(ctx, frame);
    const gpr holder = ADD32(caller_stack, -4);
    MEM_W(0, holder) = MEM_W(0, target);
    return (AeroListFrame){caller_stack, target, holder};
}

static inline AeroListFrame aero_open_list(uint8_t* rdram, recomp_context* ctx, gpr target, int32_t locals) {
    return aero_open_sized_list(rdram, ctx, target, LIST_FRAME_ARGUMENTS + 4 + locals);
}

static inline void aero_close_list(uint8_t* rdram, recomp_context* ctx, AeroListFrame frame) {
    MEM_W(0, frame.target) = MEM_W(0, frame.holder);
    ctx->r29 = frame.caller_stack;
}

static inline void aero_store_sprite(uint8_t* rdram, gpr record, const AeroSprite* sprite) {
    MEM_H(SPRITE_WIDTH, record) = (int16_t)sprite->width;
    MEM_H(SPRITE_HEIGHT, record) = (int16_t)sprite->height;
    MEM_H(SPRITE_TILE_WIDTH, record) = (int16_t)sprite->tile_width;
    MEM_H(SPRITE_TILE_HEIGHT, record) = (int16_t)sprite->tile_height;
    MEM_H(SPRITE_X, record) = sprite->x;
    MEM_H(SPRITE_Y, record) = sprite->y;
    MEM_W(SPRITE_PIXELS, record) = (int32_t)aero_regional(sprite->pixels);
    MEM_W(SPRITE_PALETTE, record) = (int32_t)aero_regional(sprite->palette);
}

static inline void aero_draw_sprite(uint8_t* rdram, recomp_context* ctx, uint32_t draw, gpr holder,
                                    const AeroSprite* sprite) {
    enum { FRAME = 0x30, RECORD = 0x18 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr record = ADD32(ctx->r29, RECORD);
    aero_store_sprite(rdram, record, sprite);
    aero_menu_call(rdram, ctx, draw, holder, record, 0);
    ctx->r29 = caller_stack;
}

static inline void aero_store_rect(uint8_t* rdram, gpr record, AeroRect rect) {
    MEM_H(0, record) = rect.left;
    MEM_H(2, record) = rect.top;
    MEM_H(4, record) = rect.right;
    MEM_H(6, record) = rect.bottom;
}

static inline void aero_store_color(uint8_t* rdram, gpr record, uint32_t rgba) {
    for (int i = 0; i < 4; ++i) MEM_B(i, record) = (int8_t)(rgba >> (24 - i * 8));
}

static inline void aero_play_menu_sound(uint8_t* rdram, recomp_context* ctx, uint32_t sound) {
    aero_menu_call(rdram, ctx, PLAY_SOUND, sound, MENU_VOICE, 0);
}

static inline int aero_menu_fade(uint8_t* rdram, recomp_context* ctx, int32_t seconds, int fade_in) {
    return (uint8_t)aero_menu_query(rdram, ctx, FADE_COLOR, MENU_FADE_COLOR, seconds, fade_in);
}

static inline void aero_fill_menu_screen(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    aero_menu_call(rdram, ctx, FILL_RECT, holder, MENU_FADE_COLOR, MENU_SCREEN_RECT);
}

static inline int aero_fade_music_out(uint8_t* rdram, recomp_context* ctx, float seconds) {
    ctx->f12.fl = seconds;
    return (uint8_t)aero_guest_result(rdram, ctx, FADE_MUSIC, ctx->r4, 0, 0, MUSIC_FULL_VOLUME);
}

static inline void aero_gfx_palette(AeroDisplayList* list, uint32_t palette) {
    aero_gfx(list, 0xFD100000u, palette);
    aero_gfx(list, 0xE8000000u, 0);
    aero_gfx(list, 0xF5000100u, 0x07000000u);
    aero_gfx(list, 0xE6000000u, 0);
    aero_gfx(list, 0xF0000000u, 0x0703C000u);
    aero_gfx_pipe_sync(list);
    aero_gfx(list, 0xBA000E02u, 0x8000u);
}

static inline void aero_gfx_texture(AeroDisplayList* list, const AeroTexture* texture) {
    const int packed = texture->bits == 4;
    const uint32_t format = (uint32_t)texture->format << 21;
    const uint32_t bytes = 1u << 19;
    const int32_t row_bytes = (texture->right - texture->left + 1) >> packed;
    const uint32_t line = ((uint32_t)(row_bytes + 7) >> 3 & 0x1FF) << 9;
    const uint32_t load_left = ((uint32_t)texture->left << (packed ? 1 : 2) & 0xFFF) << 12;
    const uint32_t load_right = ((uint32_t)texture->right << (packed ? 1 : 2) & 0xFFF) << 12;
    aero_gfx(list, 0xFD000000u | format | bytes | (((uint32_t)(texture->image_width >> packed) - 1) & 0xFFF),
             texture->pixels);
    aero_gfx(list, 0xF5000000u | format | bytes | line, 0x07000000u | texture->modes);
    aero_gfx(list, 0xE6000000u, 0);
    aero_gfx(list, 0xF4000000u | load_left | aero_rectangle_corner(0, texture->top),
             0x07000000u | load_right | aero_rectangle_corner(0, texture->bottom));
    aero_gfx_pipe_sync(list);
    aero_gfx(list, 0xF5000000u | format | (packed ? 0 : bytes) | line, texture->modes);
    aero_gfx(list, 0xF2000000u | aero_rectangle_corner(texture->left, texture->top),
             aero_rectangle_corner(texture->right, texture->bottom));
}

#endif

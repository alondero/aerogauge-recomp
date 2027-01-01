#ifndef AERO_MENU_SPRITE_H
#define AERO_MENU_SPRITE_H

#include "aero_display_list.h"
#include "aero_sprite_layout.h"
#if defined(AERO_PROBE_MEM)
#include "aero_log.h"
#endif

enum {
    MENU_BUTTON_A = 0x8000,
    MENU_BUTTON_B = 0x4000,
    MENU_BUTTON_Z = 0x2000,
    MENU_BUTTON_START = 0x1000,

    DIRECTION_UP = -2,
    DIRECTION_RIGHT = -1,
    DIRECTION_LEFT = 1,
    DIRECTION_DOWN = 2,

    MENU_VOICE = 4,
    SOUND_MOVE = 0x28,
    SOUND_CANCEL = 0x26,
    SOUND_ACCEPT = 0x2A,
    MUSIC_LOGOS = 0x14,
    MUSIC_STANDINGS = 0x10,

    VOICE_SIZE = 0x18,
    VOICE_VOLUME = 0x0C,
    VOICE_PITCH = 0x14,

    RECT_SIZE = 0x08,
    RECT_LEFT = 0x00,
    RECT_TOP = 0x02,
    RECT_RIGHT = 0x04,
    RECT_BOTTOM = 0x06,

    MENU_COLOR_SIZE = 4,
    MENU_COLOR_RED = 0,
    MENU_COLOR_GREEN = 1,
    MENU_COLOR_BLUE = 2,
    MENU_COLOR_ALPHA = 3,

    LIST_FRAME_ARGUMENTS = 0x2C,
    SECONDS_FIFTH = 0x3E4CCCCD,
    SECONDS_ONE = 0x3F800000,

    LIST_HOLDER = -4,
    LIST_HOLDER_SIZE = 4,

    PAK_STATE_IDLE = 0,
    PAK_STATE_OPEN = 1,
    PAK_STATE_READ_HEADERS = 2,
    PAK_STATE_CREATE_NOTE = 3,
    PAK_STATE_SAVE_GHOST = 4,
    PAK_STATE_LOAD_GHOST = 5,
    PAK_STATE_DELETE_NOTE = 6,
    PAK_STATE_NOTE_CREATED = 8,
    PAK_STATE_NO_ROOM = 9,
};

#define GFX_TINT_COLOR                      0xFC11FE23u
#define GFX_KEEP_TEXTURE_ALPHA              0xFFFFF3F9u
#define GFX_USE_TINT_ALPHA                  0xFFFFF7FBu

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

#define TEXTURE_CLAMPED          0x00080200u
#define TEXTURE_REPEATED_ACROSS  0x00080040u
#define TEXTURE_REPEATED_DOWN_16 0x00010200u
#define TEXTURE_REPEATED_DOWN_8  0x0000C200u

enum {
    ONE_TEXEL_STEP = 0x04000400,
    MIRRORED_TEXEL_STEP = (int32_t)0xFC000400u,
    MIRRORED_DOWN_TEXEL_STEP = 0x0400FC00,

    SMALL_PALETTE_COLORS = 16,
    LARGE_PALETTE_COLORS = 256,

    PERSPECTIVE_NEAR = STACK_ARGUMENT(4),
    PERSPECTIVE_FAR = STACK_ARGUMENT(5),
    PERSPECTIVE_SCALE = STACK_ARGUMENT(6),
};

typedef struct { gpr caller_stack, target, holder; } AeroListFrame;

static inline gpr aero_regional(AeroRegional address) {
    return (gpr)(int32_t)AERO_ADDR(address.us, address.jp);
}

#define AERO_ASSET_ADDRESS(asset) ((uint32_t)aero_regional((AeroRegional)asset))

static inline void aero_menu_call(uint8_t* rdram, recomp_context* ctx, uint32_t function, gpr a0, gpr a1, gpr a2) {
    aero_guest_call(rdram, ctx, function, a0, a1, a2, ctx->r7);
}

static inline gpr aero_menu_query(uint8_t* rdram, recomp_context* ctx, uint32_t function, gpr a0, gpr a1, gpr a2) {
    return aero_guest_result(rdram, ctx, function, a0, a1, a2, ctx->r7);
}

static inline int aero_guest_vaddr_valid(int64_t vaddr) {
    const int64_t index = vaddr - (int64_t)0xFFFFFFFF80000000LL;
    return (uint64_t)index < (uint64_t)(512u * 1024u * 1024u);
}

#if defined(AERO_PROBE_MEM)
static inline void aero_probe_vaddr(const char* what, int64_t vaddr) {
    if (!aero_guest_vaddr_valid(vaddr)) {
        AERO_LOG_WARN("probe", "WILD %s vaddr=0x%llx\n", what, (unsigned long long)vaddr);
        aero_log_flush();
    }
}
#else
static inline void aero_probe_vaddr(const char*, int64_t) {}
#endif

static inline AeroListFrame aero_open_sized_list(uint8_t* rdram, recomp_context* ctx, gpr target, int32_t frame) {
    const gpr caller_stack = aero_guest_enter(ctx, frame);
    const gpr holder = ADD32(caller_stack, LIST_HOLDER);
    aero_probe_vaddr("open-list-target", (int64_t)target);
    aero_probe_vaddr("open-list-stack", (int64_t)caller_stack);
    {
        const int32_t cursor = POINTEE_W(target);
        aero_probe_vaddr("open-list-cursor", (int64_t)cursor);
        POINTEE_W(holder) = cursor;
    }
    return (AeroListFrame){caller_stack, target, holder};
}

static inline AeroListFrame aero_open_list(uint8_t* rdram, recomp_context* ctx, gpr target, int32_t locals) {
    return aero_open_sized_list(rdram, ctx, target, LIST_FRAME_ARGUMENTS + LIST_HOLDER_SIZE + locals);
}

static inline void aero_close_list(uint8_t* rdram, recomp_context* ctx, AeroListFrame frame) {
    POINTEE_W(frame.target) = POINTEE_W(frame.holder);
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
    MEM_H(RECT_LEFT, record) = rect.left;
    MEM_H(RECT_TOP, record) = rect.top;
    MEM_H(RECT_RIGHT, record) = rect.right;
    MEM_H(RECT_BOTTOM, record) = rect.bottom;
}

static inline void aero_store_color(uint8_t* rdram, gpr record, uint32_t rgba) {
    for (int i = 0; i < MENU_COLOR_SIZE; ++i) MEM_B(i, record) = (int8_t)(rgba >> (24 - i * 8));
}

static inline void aero_play_menu_sound(uint8_t* rdram, recomp_context* ctx, uint32_t sound) {
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_play_effect), sound, MENU_VOICE, 0);
}

static inline int aero_menu_fade(uint8_t* rdram, recomp_context* ctx, int32_t seconds, int fade_in) {
    return (uint8_t)aero_menu_query(rdram, ctx, AERO_ENTRY(aero_fade_color), MENU_FADE_COLOR, seconds, fade_in);
}

static inline void aero_fill_menu_screen(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_fill_rect), holder, MENU_FADE_COLOR, MENU_SCREEN_RECT);
}

static inline int aero_fade_music_out(uint8_t* rdram, recomp_context* ctx, float seconds) {
    ctx->f12.fl = seconds;
    return (uint8_t)aero_guest_result(rdram, ctx, AERO_ENTRY(aero_fade_sequence), ctx->r4, 0, 0, MUSIC_FULL_VOLUME);
}

static inline void aero_gfx_scissor(AeroDisplayList* list, AeroRect area) {
    aero_gfx(list, GFX_SET_SCISSOR | aero_rectangle_corner(area.left, area.top),
             aero_rectangle_corner(area.right, area.bottom));
}

static inline void aero_gfx_full_scissor(AeroDisplayList* list) {
    aero_gfx_scissor(list, (AeroRect){0, 8, 319, 231});
}

static inline void aero_gfx_load_colors(AeroDisplayList* list, uint32_t palette, uint32_t colors) {
    aero_gfx(list, GFX_SET_PALETTE_IMAGE, palette);
    aero_gfx(list, GFX_TILE_SYNC, 0);
    aero_gfx(list, GFX_SET_PALETTE_TILE, GFX_LOADING_TILE);
    aero_gfx(list, GFX_LOAD_SYNC, 0);
    aero_gfx(list, GFX_LOAD_PALETTE, GFX_LOADING_TILE | (colors - 1) << 14);
    aero_gfx_pipe_sync(list);
}

static inline void aero_gfx_palette(AeroDisplayList* list, uint32_t palette) {
    aero_gfx(list, GFX_SET_PALETTE_IMAGE, palette);
    aero_gfx(list, GFX_TILE_SYNC, 0);
    aero_gfx(list, GFX_SET_PALETTE_TILE, GFX_LOADING_TILE);
    aero_gfx(list, GFX_LOAD_SYNC, 0);
    aero_gfx(list, GFX_LOAD_PALETTE, GFX_LOADING_TILE | (SMALL_PALETTE_COLORS - 1) << 14);
    aero_gfx_pipe_sync(list);
    aero_gfx(list, GFX_SET_TEXTURE_PALETTE_MODE, PALETTE_MODE_RGBA16);
}

static inline void aero_gfx_blend_mode(AeroDisplayList* list, uint32_t render_mode, uint32_t combine_first,
                                       uint32_t combine_second) {
    aero_gfx_pipe_sync(list);
    aero_gfx(list, GFX_SET_CYCLE_TYPE, CYCLE_TYPE_ONE);
    aero_gfx(list, GFX_SET_RENDER_MODE, render_mode);
    aero_gfx(list, combine_first, combine_second);
}

static inline void aero_gfx_texture(AeroDisplayList* list, const AeroTexture* texture) {
    const int packed = texture->bits == 4;
    const uint32_t format = (uint32_t)texture->format << 21;
    const uint32_t bytes = 1u << 19;
    const int32_t row_bytes = (texture->right - texture->left + 1) >> packed;
    const uint32_t line = ((uint32_t)(row_bytes + 7) >> 3 & 0x1FF) << 9;
    const uint32_t load_left = ((uint32_t)texture->left << (packed ? 1 : 2) & 0xFFF) << 12;
    const uint32_t load_right = ((uint32_t)texture->right << (packed ? 1 : 2) & 0xFFF) << 12;
    aero_gfx(list, GFX_SET_TEXTURE_IMAGE | format | bytes | (((uint32_t)(texture->image_width >> packed) - 1) & 0xFFF),
             texture->pixels);
    aero_gfx(list, GFX_SET_TILE | format | bytes | line, GFX_LOADING_TILE | texture->modes);
    aero_gfx(list, GFX_LOAD_SYNC, 0);
    aero_gfx(list, GFX_LOAD_TILE | load_left | aero_rectangle_corner(0, texture->top),
             GFX_LOADING_TILE | load_right | aero_rectangle_corner(0, texture->bottom));
    aero_gfx_pipe_sync(list);
    aero_gfx(list, GFX_SET_TILE | format | (packed ? 0 : bytes) | line, texture->modes);
    aero_gfx(list, GFX_SET_TILE_SIZE | aero_rectangle_corner(texture->left, texture->top),
             aero_rectangle_corner(texture->right, texture->bottom));
}

#endif

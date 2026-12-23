#ifndef AERO_MENU_TILE_H
#define AERO_MENU_TILE_H

#include "aero_menu_sprite.h"

#define BEGIN_BLENDED_PALETTE_TILE AERO_ADDR(0x80055674u, 0x800561A0u)
#define BEGIN_SOLID_TINTED_TILE    AERO_ADDR(0x800557F4u, 0x80056260u)
#define BEGIN_BLENDED_TINTED_TILE  AERO_ADDR(0x800558FCu, 0x80056368u)
#define DRAW_DEEP_SPRITE           AERO_ADDR(0x80053788u, 0x80054B5Cu)
#define DRAW_DEEP_TILE             AERO_ADDR(0x80053B7Cu, 0x80054F88u)
#define DRAW_CRAFT_PICTURE         AERO_ADDR(0x8004A584u, 0x8004B638u)
#define STOP_SOUND                 AERO_ADDR(0x80001418u, 0x800014F8u)

#define RENDER_SOLID               0x0F0A4000u
#define RENDER_BLENDED             0x00504240u
#define STEP_ONE_TEXEL             0x04000400u
#define STEP_MIRRORED              0xFC000400u
#define TEXTURE_WRAPPED            0x00080040u

#define ASSET_7D50(address)        {(address), (address) - 0x7D50u}
#define ASSET_8260(address)        {(address), (address) - 0x8260u}
#define ASSET_8270(address)        {(address), (address) - 0x8270u}
#define ASSET_8280(address)        {(address), (address) - 0x8280u}

#define MENU_LENGTH(values)        ((int)(sizeof(values) / sizeof((values)[0])))

typedef struct { AeroListFrame list; gpr record; } AeroSpriteFrame;

static inline AeroSpriteFrame aero_open_sprite_list(uint8_t* rdram, recomp_context* ctx, gpr target) {
    enum { FRAME = 0x30, RECORD = -0x18, HOLDER = -4 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr holder = ADD32(caller_stack, HOLDER);
    MEM_W(0, holder) = MEM_W(0, target);
    return (AeroSpriteFrame){{caller_stack, target, holder}, ADD32(caller_stack, RECORD)};
}

static inline AeroDisplayList aero_resume_list(uint8_t* rdram, AeroListFrame frame) {
    return (AeroDisplayList){rdram, MEM_W(0, frame.holder)};
}

static inline void aero_finish_list(recomp_context* ctx, AeroDisplayList list, AeroListFrame frame) {
    uint8_t* rdram = list.rdram;
    MEM_W(0, frame.target) = (int32_t)list.cursor;
    ctx->r29 = frame.caller_stack;
}

static inline void aero_gfx_scissor(AeroDisplayList* list, AeroRect area) {
    aero_gfx(list, 0xED000000u | aero_rectangle_corner(area.left, area.top),
             aero_rectangle_corner(area.right, area.bottom));
}

static inline void aero_gfx_full_scissor(AeroDisplayList* list) {
    aero_gfx_scissor(list, (AeroRect){0, 8, 319, 231});
}

static inline void aero_gfx_prim_color(AeroDisplayList* list, uint32_t rgba) {
    aero_gfx(list, 0xFA000000u, rgba);
}

static inline void aero_gfx_begin_tinted(AeroDisplayList* list, uint32_t render_mode, uint32_t combine_first,
                                         uint32_t combine_second) {
    aero_gfx_pipe_sync(list);
    aero_gfx(list, 0xBA001402u, 0);
    aero_gfx(list, 0xB900031Du, render_mode);
    aero_gfx(list, 0xFC000000u | combine_first, combine_second);
}

static inline void aero_gfx_sample_untinted(AeroDisplayList* list) {
    aero_gfx(list, 0xBA001301u, 0);
    aero_gfx(list, 0xBA001001u, 0);
    aero_gfx(list, 0xBA000C02u, 0x2000u);
    aero_gfx(list, 0xBA000903u, 0xC00u);
    aero_gfx(list, 0xBA000E02u, 0);
}

static inline void aero_gfx_enable_palette(AeroDisplayList* list) {
    aero_gfx(list, 0xBA000E02u, 0x8000u);
}

static inline void aero_gfx_load_palette(AeroDisplayList* list, AeroRegional palette) {
    aero_gfx(list, 0xFD100000u, (uint32_t)aero_regional(palette));
    aero_gfx(list, 0xE8000000u, 0);
    aero_gfx(list, 0xF5000100u, 0x07000000u);
    aero_gfx(list, 0xE6000000u, 0);
    aero_gfx(list, 0xF0000000u, 0x0703C000u);
    aero_gfx_pipe_sync(list);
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
    return (MEM_HU(0, MENU_PRESSED) & buttons) != 0;
}

static inline uint8_t aero_next_phase(uint8_t* rdram, gpr phase, int32_t period) {
    const uint8_t next = MEM_BU(0, phase) + 1;
    MEM_B(0, phase) = next == period ? 0 : next;
    return next;
}

#endif

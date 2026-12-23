#include "aero_menu_drawing.h"

#define TOP_BORDER_SPRITE     AERO_GUEST(0x8019EDB0u, 0x8019BDB0u)
#define BOTTOM_BORDER_SPRITE  AERO_GUEST(0x8019EDC8u, 0x8019BDC8u)
#define VERSUS_PANEL_PALETTE  0x0100A268u
#define VERSUS_PANEL_PIXELS   0x0100A1A8u

void aero_draw_versus_base_panels(uint8_t* rdram, recomp_context* ctx) {
    static const AeroTexture k_panel = {TEXTURE_PALETTE, 4, VERSUS_PANEL_PIXELS, 0x00080040u, 16, 0, 0, 15, 22};
    static const AeroRect k_areas[] = {{22, 196, 157, 219}, {162, 196, 297, 219}};
    const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, 0x40);
    aero_menu_call(rdram, ctx, BEGIN_PALETTE_TILE, frame.holder, ctx->r5, ctx->r6);
    AeroDisplayList list = {rdram, MEM_W(0, frame.holder)};
    aero_gfx_palette(&list, VERSUS_PANEL_PALETTE);
    aero_gfx_texture(&list, &k_panel);
    for (int i = 0; i < 2; ++i) aero_gfx_fill_area(&list, k_areas[i]);
    aero_store_list(list, frame.holder);
    aero_close_list(rdram, ctx, frame);
}

void aero_draw_menu_borders(uint8_t* rdram, recomp_context* ctx) {
    const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, 0);
    aero_draw_record(rdram, ctx, DRAW_BACKGROUND, frame.holder, TOP_BORDER_SPRITE);
    aero_draw_record(rdram, ctx, DRAW_BACKGROUND, frame.holder, BOTTOM_BORDER_SPRITE);
    aero_close_list(rdram, ctx, frame);
}

void aero_begin_rail_tile(uint8_t* rdram, recomp_context* ctx) {
    static const AeroRegional k_pixels = BORDER_ASSET(0x80389178u);
    static const AeroRegional k_palette = BORDER_ASSET(0x803891C0u);
    const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, 0x28);
    aero_menu_call(rdram, ctx, BEGIN_PALETTE_TILE, frame.holder, ctx->r5, ctx->r6);
    AeroDisplayList list = {rdram, MEM_W(0, frame.holder)};
    aero_gfx(&list, 0xBA000E02u, 0x8000u);
    aero_gfx(&list, 0xFD100000u, (uint32_t)aero_regional(k_palette));
    aero_gfx(&list, 0xE8000000u, 0);
    aero_gfx(&list, 0xF5000100u, 0x07000000u);
    aero_gfx(&list, 0xE6000000u, 0);
    aero_gfx(&list, 0xF0000000u, 0x0703C000u);
    aero_gfx_pipe_sync(&list);
    const AeroTexture rail = {TEXTURE_PALETTE, 4, (uint32_t)aero_regional(k_pixels), 0x0000C200u, 16, 0, 0, 15, 7};
    aero_gfx_texture(&list, &rail);
    aero_store_list(list, frame.holder);
    aero_close_list(rdram, ctx, frame);
}

void aero_draw_palette_picture(uint8_t* rdram, recomp_context* ctx) {
    const gpr record = ctx->r5;
    const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, 0x38);
    aero_menu_call(rdram, ctx, BEGIN_PALETTE_TILE, frame.holder, record, ctx->r6);
    AeroDisplayList list = {rdram, MEM_W(0, frame.holder)};
    aero_gfx(&list, 0xFD100000u, (uint32_t)MEM_W(SPRITE_PALETTE, record));
    aero_gfx(&list, 0xE8000000u, 0);
    aero_gfx(&list, 0xF5000100u, 0x07000000u);
    aero_gfx(&list, 0xE6000000u, 0);
    aero_gfx(&list, 0xF0000000u, 0x073FC000u);
    aero_gfx_pipe_sync(&list);
    aero_gfx(&list, 0xBA000E02u, 0x8000u);

    const int32_t width = MEM_HU(SPRITE_WIDTH, record);
    const AeroTexture texture = {TEXTURE_PALETTE, 8, (uint32_t)MEM_W(SPRITE_PIXELS, record), TEXTURE_CLAMPED, width,
                                 0, 0, width - 1, MEM_HU(SPRITE_HEIGHT, record) - 1};
    aero_gfx_texture(&list, &texture);
    const int32_t left = MEM_H(SPRITE_X, record);
    const int32_t top = MEM_H(SPRITE_Y, record);
    aero_gfx_texture_rectangle(&list, left, top, left + MEM_HU(SPRITE_TILE_WIDTH, record),
                               top + MEM_HU(SPRITE_TILE_HEIGHT, record), 0, ONE_TEXEL_STEP);
    aero_close_tile(ctx, frame, &list);
}

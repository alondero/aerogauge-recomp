#include "aero_menu_drawing.h"

void aero_draw_versus_base_panels(uint8_t* rdram, recomp_context* ctx) {
    static const AeroTexture k_panel = {TEXTURE_PALETTE, 4, IMAGE_FOOTER_PANEL_ADDRESS, TEXTURE_REPEATED_ACROSS,
                                         16, 0, 0, 15, 22};
    static const AeroRect k_areas[] = {{22, 196, 157, 219}, {162, 196, 297, 219}};
    const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, 0x40);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_begin_palette_tile), frame.holder, ctx->r5, ctx->r6);
    AeroDisplayList list = {rdram, POINTEE_W(frame.holder)};
    aero_gfx_palette(&list, PALETTE_FOOTER_PANEL_ADDRESS);
    aero_gfx_texture(&list, &k_panel);
    for (int i = 0; i < 2; ++i) aero_gfx_fill_area(&list, k_areas[i]);
    aero_store_list(list, frame.holder);
    aero_close_list(rdram, ctx, frame);
}

void aero_draw_mode_heading(uint8_t* rdram, recomp_context* ctx) {
    const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, 0);
    aero_draw_record(rdram, ctx, AERO_ENTRY(aero_draw_background), frame.holder, MODE_BADGE_SPRITE);
    aero_draw_record(rdram, ctx, AERO_ENTRY(aero_draw_background), frame.holder, MODE_TITLE_SPRITE);
    aero_close_list(rdram, ctx, frame);
}

void aero_begin_rail_tile(uint8_t* rdram, recomp_context* ctx) {
    static const AeroRegional k_pixels = IMAGE_MENU_RAIL;
    static const AeroRegional k_palette = PALETTE_MENU_RAIL;
    const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, 0x28);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_begin_palette_tile), frame.holder, ctx->r5, ctx->r6);
    AeroDisplayList list = {rdram, POINTEE_W(frame.holder)};
    aero_gfx(&list, GFX_SET_TEXTURE_PALETTE_MODE, PALETTE_MODE_RGBA16);
    aero_gfx_load_colors(&list, (uint32_t)aero_regional(k_palette), SMALL_PALETTE_COLORS);
    const AeroTexture rail = {TEXTURE_PALETTE, 4, (uint32_t)aero_regional(k_pixels), TEXTURE_REPEATED_DOWN_8,
                              16, 0, 0, 15, 7};
    aero_gfx_texture(&list, &rail);
    aero_store_list(list, frame.holder);
    aero_close_list(rdram, ctx, frame);
}

void aero_draw_palette_picture(uint8_t* rdram, recomp_context* ctx) {
    const gpr record = ctx->r5;
    const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, 0x38);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_begin_palette_tile), frame.holder, record, ctx->r6);
    AeroDisplayList list = {rdram, POINTEE_W(frame.holder)};
    aero_gfx_load_colors(&list, (uint32_t)MEM_W(SPRITE_PALETTE, record), LARGE_PALETTE_COLORS);
    aero_gfx(&list, GFX_SET_TEXTURE_PALETTE_MODE, PALETTE_MODE_RGBA16);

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

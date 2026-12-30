#include "aero_menu_carousel.h"

void aero_draw_footer_panel(uint8_t* rdram, recomp_context* ctx) {
    enum { WIDTH = 16, HEIGHT = 23, TOP = 196 };
    const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, 0);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_begin_palette_tile), frame.holder, ctx->r5, ctx->r6);
    AeroDisplayList list = {rdram, POINTEE_W(frame.holder)};
    const int left = GLOBAL_W(MENU_MODE) == MENU_MODE_RECORDS ? 106 : 22;
    const int right = 217;
    aero_gfx_palette(&list, PALETTE_FOOTER_PANEL_ADDRESS);
    aero_gfx_texture(&list, &(AeroTexture){TEXTURE_PALETTE, 4, IMAGE_FOOTER_PANEL_ADDRESS, TEXTURE_REPEATED_ACROSS,
                                           WIDTH, 0, 0, WIDTH - 1, HEIGHT - 1});
    aero_gfx_texture_rectangle(&list, left, TOP, right, TOP + HEIGHT, 0, ONE_TEXEL_STEP);
    aero_gfx_pipe_sync(&list);
    POINTEE_W(frame.holder) = (int32_t)list.cursor;
    aero_close_list(rdram, ctx, frame);
}

static void draw_footer(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_draw_background), holder, MENU_LOGO_SPRITE, ctx->r6);
    ctx->r4 = holder;
    aero_draw_footer_panel(rdram, ctx);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_draw_menu_sprite), holder, MENU_CORNER_SPRITE, ctx->r6);
}

static int is_button_help_shown(uint8_t* rdram, int32_t mode) {
    if (mode != MENU_MODE_TIME_ATTACK) return mode == MENU_MODE_OPTIONS || mode == MENU_MODE_RECORDS;
    if (GLOBAL_W(SCENE_CURRENT) == SCENE_TRIAL_MENU && GLOBAL_BU(GHOST_SAVE_PAGE_PENDING) == 0) return 1;
    return GLOBAL_W(MENU_PHASE) == MENU_PHASE_GHOST && GLOBAL_BU(PAK_RECORDS_SHOWN) != 0;
}

static void draw_button_help(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    const int32_t mode = GLOBAL_W(MENU_MODE);
    if (!is_button_help_shown(rdram, mode)) return;
    const int16_t x = mode == MENU_MODE_RECORDS ? 113 : 34;
    aero_draw_sprite(rdram, ctx, AERO_ENTRY(aero_draw_menu_sprite), holder,
                     &(AeroSprite){96, 16, 96, 16, x, 200, IMAGE_FOOTER_BUTTON_HELP, PALETTE_FOOTER_BUTTON_HELP});
}

void aero_draw_menu_footer(uint8_t* rdram, recomp_context* ctx) {
    const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, 0);
    const int32_t phase = GLOBAL_W(MENU_PHASE);
    if (GLOBAL_W(MENU_MODE) != MENU_MODE_VERSUS) {
        draw_footer(rdram, ctx, frame.holder);
        draw_button_help(rdram, ctx, frame.holder);
    } else if (phase == MENU_PHASE_COURSE || phase == MENU_PHASE_LAUNCH) {
        draw_footer(rdram, ctx, frame.holder);
    } else {
        aero_menu_call(rdram, ctx, AERO_ENTRY(aero_draw_versus_base_panels), frame.holder, ctx->r5, ctx->r6);
        aero_menu_call(rdram, ctx, AERO_ENTRY(aero_draw_background), frame.holder, MENU_LOGO_SPRITE, ctx->r6);
    }
    aero_close_list(rdram, ctx, frame);
}

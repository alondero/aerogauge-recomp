#include "aero_menu_carousel.h"

#define SCENE                AERO_GUEST(0x8013FF80u, 0x8013D000u)
#define SETUP_WORD_SHOWN     AERO_GUEST(0x8008F1C0u, 0x8008D120u)
#define PAK_RECORDS_SHOWN    AERO_GUEST(0x8019E2E0u, 0x8019B2E0u)
#define FOOTER_BAR           AERO_GUEST(0x8019ED80u, 0x8019BD80u)
#define FOOTER_BACK_LABEL    AERO_GUEST(0x8019ED98u, 0x8019BD98u)

#define DRAW_VERSUS_FOOTER   AERO_ADDR(0x8004A0E8u, 0x8004B188u)

enum { MODE_4 = 4, MODE_5 = 5 };

void aero_draw_footer_button(uint8_t* rdram, recomp_context* ctx) {
    enum { WIDTH = 16, HEIGHT = 23, TOP = 196, REPEATED_ACROSS = 0x00080040 };
    const uint32_t pixels = 0x0100A1A8u;
    const uint32_t palette = 0x0100A268u;
    const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, 0);
    aero_menu_call(rdram, ctx, BEGIN_PALETTE_TILE, frame.holder, ctx->r5, ctx->r6);
    AeroDisplayList list = {rdram, MEM_W(0, frame.holder)};
    const int left = MEM_W(0, MENU_MODE) == MODE_5 ? 106 : 22;
    const int right = 217;
    aero_gfx_palette(&list, palette);
    aero_gfx_texture(&list, &(AeroTexture){TEXTURE_PALETTE, 4, pixels, REPEATED_ACROSS, WIDTH, 0, 0, WIDTH - 1,
                                           HEIGHT - 1});
    aero_gfx_texture_rectangle(&list, left, TOP, right, TOP + HEIGHT, 0, UNIT_TEXTURE_STEP);
    aero_gfx_pipe_sync(&list);
    MEM_W(0, frame.holder) = (int32_t)list.cursor;
    aero_close_list(rdram, ctx, frame);
}

static void draw_labelled_bar(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    aero_menu_call(rdram, ctx, DRAW_BACKGROUND, holder, FOOTER_BAR, ctx->r6);
    ctx->r4 = holder;
    aero_draw_footer_button(rdram, ctx);
    aero_menu_call(rdram, ctx, DRAW_SPRITE, holder, FOOTER_BACK_LABEL, ctx->r6);
}

static int is_badge_shown(uint8_t* rdram, int32_t mode) {
    if (mode != MODE_TRIAL) return mode == MODE_4 || mode == MODE_5;
    if (MEM_W(0, SCENE) == SCENE_SETUP_WORD && MEM_BU(0, SETUP_WORD_SHOWN) == 0) return 1;
    return MEM_W(0, MENU_PHASE) == PHASE_PAK_RECORDS && MEM_BU(0, PAK_RECORDS_SHOWN) != 0;
}

static void draw_mode_badge(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    const int32_t mode = MEM_W(0, MENU_MODE);
    if (!is_badge_shown(rdram, mode)) return;
    const int16_t x = mode == MODE_5 ? 113 : 34;
    aero_draw_sprite(rdram, ctx, DRAW_SPRITE, holder,
                     &(AeroSprite){96, 16, 96, 16, x, 200, {0x8039F930u, 0x803976D0u}, {0x8039FC38u, 0x803979D8u}});
}

void aero_draw_menu_footer(uint8_t* rdram, recomp_context* ctx) {
    const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, 0);
    const int32_t phase = MEM_W(0, MENU_PHASE);
    if (MEM_W(0, MENU_MODE) != MODE_VERSUS) {
        draw_labelled_bar(rdram, ctx, frame.holder);
        draw_mode_badge(rdram, ctx, frame.holder);
    } else if (phase == PHASE_COURSE || phase == PHASE_CRAFT) {
        draw_labelled_bar(rdram, ctx, frame.holder);
    } else {
        aero_menu_call(rdram, ctx, DRAW_VERSUS_FOOTER, frame.holder, ctx->r5, ctx->r6);
        aero_menu_call(rdram, ctx, DRAW_BACKGROUND, frame.holder, FOOTER_BAR, ctx->r6);
    }
    aero_close_list(rdram, ctx, frame);
}

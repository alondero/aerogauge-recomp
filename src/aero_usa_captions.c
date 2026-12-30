#include "aero_hud_draw.h"
#include "aero_race.h"

#define PANEL_LAST_BYTE 7u
#define PANEL_TILE_LINE 0x00000200u
#define PANEL_TILE_WRAP 0x00080040u
#define PANEL_LOAD_AREA 0x0001E058u
#define PANEL_TILE_AREA 0x0003C058u

enum {
    SCREEN_WIDTH = 0x140,
    FULL_WIDTH = 0x120,
    RESTING_TEXT_X = 0x20,
    FADE_START = 0x32,
    LEVEL_LOW_BYTE = 1,
    COURSE_TITLE_SIZE = 4,
};

void aero_find_place_needed(uint8_t* rdram, recomp_context* ctx) {
    enum { LONG_SEASON = 4, SHORT_SEASON = 3, POINTS_FOR_WIN = 10 };
    const int32_t rounds = MEM_B(SETUP_DIFFICULTY, RACE_SETUP) != 0 ? LONG_SEASON : SHORT_SEASON;
    const int32_t round = MEM_B(SETUP_COURSE, RACE_SETUP);
    if (round >= rounds) {
        ctx->r2 = 0;
        return;
    }
    const int32_t earned = MEM_BU(MEM_B(SETUP_CRAFT, RACE_SETUP), CRAFT_TOTAL_POINTS);
    const int32_t needed = MEM_BU(round, COURSE_QUALIFY) - earned;
    if (needed <= 0) ctx->r2 = 0;
    else if (needed > POINTS_FOR_WIN) ctx->r2 = (gpr)-1;
    else ctx->r2 = MEM_BU(needed, SAFE_POSITIONS);
}

void aero_draw_caption_panel(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x68, HOLDER = 0x64, WIDTH = 0x10, HEIGHT = 0x14 };
    static const uint32_t k_load_texture[][2] = {
        {GFX_SET_TEXTURE_IMAGE | IMAGE_RGBA16, PALETTE_FOOTER_PANEL_ADDRESS},
        {GFX_TILE_SYNC, 0},
        {GFX_SET_TILE | PALETTE_LOAD_ADDRESS, GFX_LOADING_TILE},
        {GFX_LOAD_SYNC, 0},
        {GFX_LOAD_PALETTE, GFX_LOADING_TILE | PALETTE_LAST_COLOR(15)},
        {GFX_PIPE_SYNC, 0},
        {GFX_SET_TEXTURE_PALETTE_MODE, PALETTE_MODE_RGBA16},
        {GFX_SET_TEXTURE_IMAGE | GFX_TEXELS_PALETTE8 | PANEL_LAST_BYTE, IMAGE_FOOTER_PANEL_ADDRESS},
        {GFX_SET_TILE | GFX_TEXELS_PALETTE8 | PANEL_TILE_LINE, GFX_LOADING_TILE | PANEL_TILE_WRAP},
        {GFX_LOAD_SYNC, 0},
        {GFX_LOAD_TILE, GFX_LOADING_TILE | PANEL_LOAD_AREA},
        {GFX_PIPE_SYNC, 0},
        {GFX_SET_TILE | GFX_TEXELS_PALETTE4 | PANEL_TILE_LINE, PANEL_TILE_WRAP},
        {GFX_SET_TILE_SIZE, PANEL_TILE_AREA},
    };
    const gpr alpha = ctx->r5;
    const int32_t left = (int32_t)ctx->r6;
    const int32_t top = (int32_t)ctx->r7;
    const int32_t right = SUB32(ADD32(left, MEM_W(WIDTH, ctx->r29)), 1);
    const int32_t bottom = SUB32(ADD32(top, MEM_W(HEIGHT, ctx->r29)), 1);
    HudDraw draw = hud_begin(rdram, ctx, ctx->r4, FRAME, HOLDER);
    aero_guest_call(rdram, ctx, AERO_ENTRY_US(aero_begin_white_sprites), draw.holder, alpha, left, top);
    for (size_t i = 0; i < sizeof(k_load_texture) / sizeof(k_load_texture[0]); ++i) {
        hud_emit(&draw, k_load_texture[i][0], k_load_texture[i][1]);
    }
    AeroDisplayList list = {rdram, POINTEE_W(draw.holder)};
    aero_gfx_texture_rectangle(&list, left, top, right, bottom, 0, STEP_ONE_TEXEL);
    aero_gfx_pipe_sync(&list);
    POINTEE_W(draw.holder) = (int32_t)list.cursor;
    hud_end(&draw);
}

void aero_draw_course_caption(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x28, HOLDER = 0x24, SUFFIX = 0x10 };
    const int32_t course = (int32_t)ctx->r5;
    const int32_t course_number = (int32_t)((uint32_t)course + 1);
    const gpr suffix = ctx->r6;
    HudDraw draw = hud_begin(rdram, ctx, ctx->r4, FRAME, HOLDER);
    MEM_W(SUFFIX, ctx->r29) = (int32_t)suffix;
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_format_text), CAPTION_TEXT, COURSE_FORMAT, course_number,
                    MEM_W((uint32_t)course * COURSE_TITLE_SIZE, COURSE_TITLE_TEXTS));
    hud_print(&draw, CAPTION_TEXT, FONT_LARGE);
    hud_end(&draw);
}

void aero_reset_final_position(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    GLOBAL_H(CAPTION_GLOW) = 0x7F;
    GLOBAL_H(CAPTION_ALPHA) = 0xFF;
    GLOBAL_H(ARROW_SPREAD) = (int16_t)(SCREEN_WIDTH + 1 - MEM_HU(HUD_MESSAGE + HUD_ANCHOR_X, GLOBAL_W(PLAYER_PANELS)));
    GLOBAL_H(CAPTION_WIDTH) = 0;
    GLOBAL_H(CAPTION_TEXT_X) = SCREEN_WIDTH;
}

static void fade_level(uint8_t* rdram, gpr level, int16_t step) {
    const int16_t faded = (int16_t)(POINTEE_H(level) - step);
    POINTEE_H(level) = faded < 0 ? 0 : faded;
}

static void animate_demo_position(uint8_t* rdram) {
    enum { ARRIVAL_GLOW = 200, WIDTH_STEP = 0x30, TEXT_STEP = 0x40, GLOW_STEP = 0x15, ALPHA_STEP = 0x1A };
    const int32_t spread = GLOBAL_H(ARROW_SPREAD);
    const int32_t width = GLOBAL_H(CAPTION_WIDTH);
    const int32_t text_x = GLOBAL_H(CAPTION_TEXT_X);
    if (spread > 0) {
        GLOBAL_H(ARROW_SPREAD) = (int16_t)(spread - (spread + 2) / 3);
        if (GLOBAL_H(ARROW_SPREAD) == 0) GLOBAL_H(CAPTION_GLOW) = ARRIVAL_GLOW;
    } else if (width < FULL_WIDTH) {
        GLOBAL_H(CAPTION_WIDTH) = (int16_t)(width + WIDTH_STEP > FULL_WIDTH ? FULL_WIDTH : width + WIDTH_STEP);
    } else if (width == FULL_WIDTH && text_x > RESTING_TEXT_X) {
        const int32_t moved = text_x - TEXT_STEP;
        GLOBAL_H(CAPTION_TEXT_X) = (int16_t)(moved < RESTING_TEXT_X ? RESTING_TEXT_X : moved);
    } else if (GLOBAL_W(FINISH_WAIT) < FADE_START && GLOBAL_H(CAPTION_GLOW) > 0) {
        fade_level(rdram, CAPTION_GLOW, GLOW_STEP);
        fade_level(rdram, CAPTION_ALPHA, ALPHA_STEP);
    }
}

static void draw_arrow(HudDraw* draw, int32_t direction) {
    enum { RISE = 0x14 };
    uint8_t* rdram = draw->rdram;
    const gpr panel = GLOBAL_W(PLAYER_PANELS);
    hud_sprite(draw, PICTURE_GOAL, MEM_HU(HUD_MESSAGE + HUD_ANCHOR_X, panel) + direction * GLOBAL_H(ARROW_SPREAD),
               MEM_HU(HUD_MESSAGE + HUD_ANCHOR_Y, panel) - RISE);
}

void aero_draw_final_position(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x58, HOLDER = 0x54, TEXT = 0x38, WIDTH = 0x10, HEIGHT = 0x14 };
    enum { PANEL_X = 0x10, PANEL_Y = 0xBE, PANEL_HEIGHT = 0x17, TEXT_Y = 0xC3 };
    HudDraw draw = hud_begin(rdram, ctx, ctx->r4, FRAME, HOLDER);
    animate_demo_position(rdram);
    hud_pipe_sync(&draw);
    hud_render_mode(&draw, RENDER_SOLID);
    MEM_W(WIDTH, ctx->r29) = GLOBAL_H(CAPTION_WIDTH);
    MEM_W(HEIGHT, ctx->r29) = PANEL_HEIGHT;
    aero_guest_call(rdram, ctx, AERO_ENTRY_US(aero_draw_caption_panel), draw.holder, GLOBAL_H(CAPTION_ALPHA), PANEL_X,
                    PANEL_Y);
    hud_text_position(&draw, GLOBAL_H(CAPTION_TEXT_X), TEXT_Y);
    hud_text_color(&draw, 255, 255, 255, MEM_BU(LEVEL_LOW_BYTE, CAPTION_ALPHA));
    hud_print_format(&draw, TEXT, POSITION_FORMAT, GLOBAL_BU(PLAYER_RANK), FONT_LARGE);
    hud_pipe_sync(&draw);
    hud_render_mode(&draw, RENDER_BLENDED);
    hud_modulate_primitive(&draw);
    hud_primitive_color(&draw, 0xFFFFFF00u | MEM_BU(LEVEL_LOW_BYTE, CAPTION_GLOW));
    draw_arrow(&draw, 1);
    draw_arrow(&draw, -1);
    hud_end(&draw);
}

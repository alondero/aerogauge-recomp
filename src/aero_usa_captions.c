#include "aero_hud_draw.h"
#include "aero_race.h"

#define USA_ONLY(address) ((gpr)(int32_t)(address))
#define RIVAL_POINTS       USA_ONLY(0x8019ED3Au)
#define QUALIFYING_POINTS  USA_ONLY(0x80097988u)
#define SAFE_POSITIONS     USA_ONLY(0x8008213Cu)
#define COURSE_NAMES       USA_ONLY(0x80082124u)
#define CAPTION_TEXT       USA_ONLY(0x8013F7E0u)
#define COURSE_FORMAT      USA_ONLY(0x80095538u)
#define POSITION_FORMAT    USA_ONLY(0x80096CC4u)
#define RACE_CLOCK         USA_ONLY(0x8008B20Cu)
#define PLAYER_RANK        USA_ONLY(0x8013FCE0u)
#define CAPTION_GLOW       USA_ONLY(0x8008B7DCu)
#define CAPTION_ALPHA      USA_ONLY(0x8008B7E0u)
#define ARROW_SPREAD       USA_ONLY(0x8008B7E4u)
#define CAPTION_WIDTH      USA_ONLY(0x8008B7E8u)
#define CAPTION_TEXT_X     USA_ONLY(0x8008B7ECu)
#define ARROW_SPRITE       USA_ONLY(0x80082B9Cu)
#define BEGIN_SPRITES      0x8000DEDCu
#define DRAW_CAPTION_PANEL 0x8000DBC0u

enum {
    PANEL_ARROW_X = 0xFC,
    PANEL_ARROW_Y = 0xFE,
    SCREEN_WIDTH = 0x140,
    FULL_WIDTH = 0x120,
    RESTING_TEXT_X = 0x20,
    FADE_START = 0x32,
};

void aero_find_safe_position(uint8_t* rdram, recomp_context* ctx) {
    enum { LONG_SEASON = 4, SHORT_SEASON = 3, POINTS_FOR_WIN = 10 };
    const int32_t rounds = MEM_B(SETUP_COURSE_GROUP, RACE_SETUP) != 0 ? LONG_SEASON : SHORT_SEASON;
    const int32_t round = MEM_B(SETUP_TRACK, RACE_SETUP);
    if (round >= rounds) {
        ctx->r2 = 0;
        return;
    }
    const int32_t earned = MEM_BU(MEM_B(SETUP_CRAFT, RACE_SETUP), RIVAL_POINTS);
    const int32_t needed = MEM_BU(round, QUALIFYING_POINTS) - earned;
    if (needed <= 0) ctx->r2 = 0;
    else if (needed > POINTS_FOR_WIN) ctx->r2 = (gpr)-1;
    else ctx->r2 = MEM_BU(needed, SAFE_POSITIONS);
}

void aero_draw_caption_panel(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x68, HOLDER = 0x64, WIDTH = 0x10, HEIGHT = 0x14 };
    static const uint32_t k_load_texture[][2] = {
        {0xFD100000u, 0x0100A268u}, {0xE8000000u, 0}, {0xF5000100u, 0x07000000u}, {0xE6000000u, 0},
        {0xF0000000u, 0x0703C000u}, {0xE7000000u, 0}, {0xBA000E02u, 0x8000u},     {0xFD480007u, 0x0100A1A8u},
        {0xF5480200u, 0x07080040u}, {0xE6000000u, 0}, {0xF4000000u, 0x0701E058u}, {0xE7000000u, 0},
        {0xF5400200u, 0x00080040u}, {0xF2000000u, 0x0003C058u},
    };
    const gpr alpha = ctx->r5;
    const int32_t left = (int32_t)ctx->r6;
    const int32_t top = (int32_t)ctx->r7;
    const int32_t right = SUB32(ADD32(left, MEM_W(WIDTH, ctx->r29)), 1);
    const int32_t bottom = SUB32(ADD32(top, MEM_W(HEIGHT, ctx->r29)), 1);
    HudDraw draw = hud_begin(rdram, ctx, ctx->r4, FRAME, HOLDER);
    aero_guest_call(rdram, ctx, BEGIN_SPRITES, draw.holder, alpha, left, top);
    for (size_t i = 0; i < sizeof(k_load_texture) / sizeof(k_load_texture[0]); ++i) {
        hud_emit(&draw, k_load_texture[i][0], k_load_texture[i][1]);
    }
    AeroDisplayList list = {rdram, MEM_W(0, draw.holder)};
    aero_gfx_texture_rectangle(&list, left, top, right, bottom, 0, 0x04000400u);
    aero_gfx_pipe_sync(&list);
    MEM_W(0, draw.holder) = (int32_t)list.cursor;
    hud_end(&draw);
}

void aero_draw_course_caption(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x28, HOLDER = 0x24, SUFFIX = 0x10 };
    const int32_t course = (int32_t)ctx->r5;
    const gpr suffix = ctx->r6;
    HudDraw draw = hud_begin(rdram, ctx, ctx->r4, FRAME, HOLDER);
    MEM_W(SUFFIX, ctx->r29) = (int32_t)suffix;
    aero_guest_call(rdram, ctx, SPRINTF, CAPTION_TEXT, COURSE_FORMAT, ADD32(course, 1),
                    MEM_W((uint32_t)course * 4, COURSE_NAMES));
    hud_print(&draw, CAPTION_TEXT, FONT_LARGE);
    hud_end(&draw);
}

void aero_reset_demo_position(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    MEM_H(0, CAPTION_GLOW) = 0x7F;
    MEM_H(0, CAPTION_ALPHA) = 0xFF;
    MEM_H(0, ARROW_SPREAD) = (int16_t)(SCREEN_WIDTH + 1 - MEM_HU(PANEL_ARROW_X, MEM_W(0, PLAYER_PANELS)));
    MEM_H(0, CAPTION_WIDTH) = 0;
    MEM_H(0, CAPTION_TEXT_X) = SCREEN_WIDTH;
}

static void fade_level(uint8_t* rdram, gpr level, int16_t step) {
    const int16_t faded = (int16_t)(MEM_H(0, level) - step);
    MEM_H(0, level) = faded < 0 ? 0 : faded;
}

static void animate_demo_position(uint8_t* rdram) {
    enum { ARRIVAL_GLOW = 200, WIDTH_STEP = 0x30, TEXT_STEP = 0x40, GLOW_STEP = 0x15, ALPHA_STEP = 0x1A };
    const int32_t spread = MEM_H(0, ARROW_SPREAD);
    const int32_t width = MEM_H(0, CAPTION_WIDTH);
    const int32_t text_x = MEM_H(0, CAPTION_TEXT_X);
    if (spread > 0) {
        MEM_H(0, ARROW_SPREAD) = (int16_t)(spread - (spread + 2) / 3);
        if (MEM_H(0, ARROW_SPREAD) == 0) MEM_H(0, CAPTION_GLOW) = ARRIVAL_GLOW;
    } else if (width < FULL_WIDTH) {
        MEM_H(0, CAPTION_WIDTH) = (int16_t)(width + WIDTH_STEP > FULL_WIDTH ? FULL_WIDTH : width + WIDTH_STEP);
    } else if (width == FULL_WIDTH && text_x > RESTING_TEXT_X) {
        const int32_t moved = text_x - TEXT_STEP;
        MEM_H(0, CAPTION_TEXT_X) = (int16_t)(moved < RESTING_TEXT_X ? RESTING_TEXT_X : moved);
    } else if (MEM_W(0, RACE_CLOCK) < FADE_START && MEM_H(0, CAPTION_GLOW) > 0) {
        fade_level(rdram, CAPTION_GLOW, GLOW_STEP);
        fade_level(rdram, CAPTION_ALPHA, ALPHA_STEP);
    }
}

static void draw_arrow(HudDraw* draw, int32_t direction) {
    enum { RISE = 0x14 };
    uint8_t* rdram = draw->rdram;
    const gpr panel = MEM_W(0, PLAYER_PANELS);
    hud_sprite(draw, ARROW_SPRITE, MEM_HU(PANEL_ARROW_X, panel) + direction * MEM_H(0, ARROW_SPREAD),
               MEM_HU(PANEL_ARROW_Y, panel) - RISE);
}

void aero_draw_demo_position(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x58, HOLDER = 0x54, TEXT = 0x38, WIDTH = 0x10, HEIGHT = 0x14 };
    enum { PANEL_X = 0x10, PANEL_Y = 0xBE, PANEL_HEIGHT = 0x17, TEXT_Y = 0xC3 };
    enum { RENDER_FILL = 0x0F0A4000, RENDER_OVERLAY = 0x00504240 };
    HudDraw draw = hud_begin(rdram, ctx, ctx->r4, FRAME, HOLDER);
    animate_demo_position(rdram);
    hud_pipe_sync(&draw);
    hud_render_mode(&draw, RENDER_FILL);
    MEM_W(WIDTH, ctx->r29) = MEM_H(0, CAPTION_WIDTH);
    MEM_W(HEIGHT, ctx->r29) = PANEL_HEIGHT;
    aero_guest_call(rdram, ctx, DRAW_CAPTION_PANEL, draw.holder, MEM_H(0, CAPTION_ALPHA), PANEL_X, PANEL_Y);
    hud_text_position(&draw, MEM_H(0, CAPTION_TEXT_X), TEXT_Y);
    hud_text_color(&draw, 255, 255, 255, MEM_BU(1, CAPTION_ALPHA));
    hud_print_format(&draw, TEXT, POSITION_FORMAT, MEM_BU(0, PLAYER_RANK), FONT_LARGE);
    hud_pipe_sync(&draw);
    hud_render_mode(&draw, RENDER_OVERLAY);
    hud_modulate_primitive(&draw);
    hud_primitive_color(&draw, 0xFFFFFF00u | MEM_BU(1, CAPTION_GLOW));
    draw_arrow(&draw, 1);
    draw_arrow(&draw, -1);
    hud_end(&draw);
}

#include "recomp.h"
#include "aero_region.h"
#include "rt64_extended_gbi.h"
#include "aero_course_record_layout.h"
#include "aero_guest_assets.h"
#include "aero_hud_draw.h"
#include "aero_race.h"
#include "aero_render_layout.h"
#include <stdbool.h>
#include <string.h>

extern uint32_t aero_ws_get_output_aspect_bits(void);

#define INTRO_BASE_WIDTH_QP (320 * 4)
#define INTRO_MAX_DX_QP (INT16_MAX - INTRO_BASE_WIDTH_QP)
#define INTRO_MAX_EXTRA ((float)INTRO_MAX_DX_QP / 4.0f)
#define INTRO_HEIGHT_QP (240 * 4)

#define COMBINE_TEXTURE_BY_ENVIRONMENT_ALPHA 0xFFFCFA7Du
#define BANNER_PIXELS_IMAGE (GFX_SET_TEXTURE_IMAGE | GFX_TEXELS_PALETTE8 | 7u)
#define BANNER_LINE_SIZE    0x00000200u
#define BANNER_WRAP         0x00080040u
#define BANNER_LOAD_AREA    0x0001E058u
#define BANNER_AREA         0x0003C058u

extern recomp_func_t aero_draw_character;
extern recomp_func_t aero_draw_championship_results;
extern recomp_func_t aero_draw_minimap;
extern recomp_func_t aero_draw_no_controller;
extern recomp_func_t aero_draw_race_clock;
extern recomp_func_t aero_draw_race_outcome;
extern recomp_func_t aero_draw_text;
extern recomp_func_t aero_format_text;
extern recomp_func_t aero_present_players;
extern recomp_func_t aero_set_text_color;
extern recomp_func_t aero_set_text_position;
extern recomp_func_t aero_find_needed_place;

enum {
    CAPTION_START_FRAME = 2,
    CAPTION_START_X = 230,
    CAPTION_MIN_X = -500,
    CAPTION_MAX_SCROLL = 500,
    CAPTION_Y = 185,
    LONG_CAPTION_OFFSET = 30,
    CAPTION_OPAQUE = 255,
    CAPTION_FADE_STEP = 25,
    CAPTION_FADE_STEP_JAPAN = 8,
    CAPTION_FADE_FRAME_JAPAN = 150,
    CAPTION_FADE_FRAME_CHAMPIONSHIP = 171,
    CAPTION_FADE_DELAY = 96,
    CAPTION_HIDE_DELAY = 106,
    CAPTION_HIDE_FRAME_JAPAN = 181,
    FADE_OUT_FRAME = 150,
    FADE_IN_FRAME = 180,

    ALPHA_LOW_BYTE = 3,
    RECTANGLE_ORIGIN = DISPLAY_COMMAND_SIZE + DISPLAY_COMMAND_ARGUMENT,
    RECTANGLE_STEP = 2 * DISPLAY_COMMAND_SIZE + DISPLAY_COMMAND_ARGUMENT,
    RECTANGLE_EXTRA_SIZE = 2 * DISPLAY_COMMAND_SIZE,

    INTRO_CALL_HOLDER = 0x18,
    INTRO_GLYPH_LIST = 0x20,
    INTRO_CALL_FRAME = INTRO_GLYPH_LIST + 0x80,
};

typedef struct {
    uint8_t* rdram;
    recomp_context* ctx;
    gpr cursor;
} IntroDraw;

static gpr call_guest(IntroDraw* draw, recomp_func_t* function,
                      gpr a0, gpr a1, gpr a2, gpr a3, gpr a4) {
    uint8_t* rdram = draw->rdram;
    recomp_context* ctx = draw->ctx;
    gpr sp = ctx->r29;
    ctx->r29 = sp - INTRO_CALL_FRAME;
    ctx->r4 = a0;
    ctx->r5 = a1;
    ctx->r6 = a2;
    ctx->r7 = a3;
    MEM_W(STACK_ARGUMENT(4), ctx->r29) = (int32_t)a4;
    function(rdram, ctx);
    ctx->r29 = sp;
    return ctx->r2;
}

static void draw_guest(IntroDraw* draw, recomp_func_t* function, gpr text, gpr font) {
    uint8_t* rdram = draw->rdram;
    gpr holder = draw->ctx->r29 - INTRO_CALL_FRAME + INTRO_CALL_HOLDER;
    POINTEE_W(holder) = (int32_t)draw->cursor;
    call_guest(draw, function, holder, text, font, 0, 0);
    draw->cursor = POINTEE_W(holder);
}

static void emit(IntroDraw* draw, uint32_t w0, uint32_t w1) {
    uint8_t* rdram = draw->rdram;
    POINTEE_W(draw->cursor) = w0;
    MEM_W(DISPLAY_COMMAND_ARGUMENT, draw->cursor) = w1;
    draw->cursor += DISPLAY_COMMAND_SIZE;
}

static uint32_t xy(int x, int y) {
    return ((uint32_t)x & 0xffffu) << 16 | ((uint32_t)y & 0xffffu);
}

static void extended_op(IntroDraw* draw, unsigned op, unsigned arg) {
    emit(draw, (RT64_EXTENDED_OPCODE << 24) | op, arg);
}

static float intro_extra(uint8_t* rdram) {
    const char* enabled = getenv("AERO_WS_INTRO");
    if ((enabled && atoi(enabled) == 0) ||
        GLOBAL_W(SCENE_CURRENT) != SCENE_RACE) {
        return 0;
    }
    uint32_t bits = aero_ws_get_output_aspect_bits();
    float aspect;
    memcpy(&aspect, &bits, sizeof(aspect));
    if (!isfinite(aspect) || aspect <= 4.0f / 3.0f) {
        return 0;
    }
    float extra = 120.0f * aspect - 160.0f;
    return fminf(extra, INTRO_MAX_EXTRA);
}

static int intro_dx(float extra) {
    return (int)ceilf(extra * 4.0f);
}

static void intro_open(IntroDraw* draw, int dx) {
    emit(draw, (RT64_HOOK_OPCODE << 24) | RT64_HOOK_MAGIC_NUMBER,
         (RT64_HOOK_OP_ENABLE << 28) | RT64_EXTENDED_OPCODE);
    extended_op(draw, G_EX_PUSHSCISSOR_V1, 0);
    extended_op(draw, G_EX_SETSCISSOR_V1, (G_EX_ORIGIN_NONE << 2) | (G_EX_ORIGIN_NONE << 14));
    emit(draw, xy(-dx, 0), xy(INTRO_BASE_WIDTH_QP + dx, INTRO_HEIGHT_QP));
    extended_op(draw, G_EX_SETRECTASPECT_V1, G_EX_ASPECT_ADJUST);
}

static void intro_close(IntroDraw* draw) {
    extended_op(draw, G_EX_SETRECTASPECT_V1, G_EX_ASPECT_AUTO);
    extended_op(draw, G_EX_POPSCISSOR_V1, 0);
}

static void extended_rect(IntroDraw* draw, int x0, int y0, int x1, int y1,
                          unsigned tile, uint32_t st, uint32_t delta) {
    extended_op(draw, G_EX_TEXRECT_V1, tile | (G_EX_ORIGIN_NONE << 3) | (G_EX_ORIGIN_NONE << 15));
    emit(draw, xy(x0, y0), xy(x1, y1));
    emit(draw, st, delta);
}

static void draw_strip(IntroDraw* draw, int dx, int x0, int y0, int x1, int y1) {
    if (dx > 0) {
        extended_rect(draw, -dx, y0, INTRO_BASE_WIDTH_QP + dx, y1, 0, 0, STEP_ONE_TEXEL);
    } else {
        emit(draw, GFX_TEXTURE_RECTANGLE | (x1 << 12) | y1, (x0 << 12) | y0);
        emit(draw, GFX_TEXTURE_ORIGIN, 0);
        emit(draw, GFX_TEXTURE_STEP, STEP_ONE_TEXEL);
    }
    emit(draw, GFX_PIPE_SYNC, 0);
}

static void draw_banner(IntroDraw* draw, unsigned alpha, int dx) {
    emit(draw, GFX_PIPE_SYNC, 0);
    emit(draw, GFX_SET_CYCLE_TYPE, CYCLE_TYPE_ONE);
    emit(draw, GFX_SET_RENDER_MODE, RENDER_BLENDED);
    emit(draw, GFX_SET_ENVIRONMENT_COLOR, WHITE_WITHOUT_ALPHA | (alpha & 0xff));
    emit(draw, GFX_SET_COMBINE | COMBINE_WITHOUT_MULTIPLY, COMBINE_TEXTURE_BY_ENVIRONMENT_ALPHA);
    emit(draw, GFX_SET_TEXTURE_PERSPECTIVE, 0);
    emit(draw, GFX_SET_TEXTURE_LOD, 0);
    emit(draw, GFX_SET_TEXTURE_FILTER, TEXTURE_FILTER_BILINEAR);
    emit(draw, GFX_SET_TEXTURE_CONVERSION, TEXTURE_CONVERSION_FILTER);

    emit(draw, GFX_SET_TEXTURE_IMAGE | IMAGE_RGBA16, PALETTE_FOOTER_PANEL_ADDRESS);
    emit(draw, GFX_TILE_SYNC, 0);
    emit(draw, GFX_SET_TILE | PALETTE_LOAD_ADDRESS, PALETTE_TILE);
    emit(draw, GFX_LOAD_SYNC, 0);
    emit(draw, GFX_LOAD_PALETTE, PALETTE_TILE | PALETTE_LAST_COLOR(15));
    emit(draw, GFX_PIPE_SYNC, 0);
    emit(draw, GFX_SET_TEXTURE_PALETTE_MODE, PALETTE_MODE_RGBA16);
    emit(draw, BANNER_PIXELS_IMAGE, IMAGE_FOOTER_PANEL_ADDRESS);
    emit(draw, GFX_SET_TILE | GFX_TEXELS_PALETTE8 | BANNER_LINE_SIZE, PALETTE_TILE | BANNER_WRAP);
    emit(draw, GFX_LOAD_SYNC, 0);
    emit(draw, GFX_LOAD_TILE, PALETTE_TILE | BANNER_LOAD_AREA);
    emit(draw, GFX_PIPE_SYNC, 0);
    emit(draw, GFX_SET_TILE | GFX_TEXELS_PALETTE4 | BANNER_LINE_SIZE, BANNER_WRAP);
    emit(draw, GFX_SET_TILE_SIZE, BANNER_AREA);
    draw_strip(draw, dx, 16 * 4, 180 * 4, 303 * 4, 203 * 4);
}

static void draw_ticker_text(IntroDraw* draw, gpr text, float extra, int origin) {
    uint8_t* rdram = draw->rdram;
    gpr font = FONT_LARGE;
    if (extra <= 0) {
        draw_guest(draw, aero_draw_text, text, font);
        return;
    }

    gpr pen = TEXT_CURSOR_X;
    gpr advance = TEXT_ADVANCE;
    emit(draw, GFX_PIPE_SYNC, 0);
    emit(draw, GFX_SET_CYCLE_TYPE, CYCLE_TYPE_ONE);
    emit(draw, GFX_SET_TEXTURE_SCALE, TEXTURE_SCALE_ONE_SIXTEENTH);
    emit(draw, GFX_SET_TEXTURE_PALETTE_MODE, PALETTE_MODE_OFF);
    emit(draw, GFX_SET_TEXTURE_PERSPECTIVE, 0);
    emit(draw, GFX_SET_RENDER_MODE, RENDER_BLENDED);
    emit(draw, COMBINE_TEXTURE_BY_PRIMITIVE_COLORS, COMBINE_TEXTURE_BY_PRIMITIVE_ALPHAS);
    emit(draw, GFX_SET_ALPHA_COMPARE, ALPHA_COMPARE_OFF);
    emit(draw, GFX_SET_ALPHA_DITHER, ALPHA_DITHER_OFF);

    float ratio = 1.0f + extra / 160.0f;
    float shift = extra + 90.0f + (origin - CAPTION_START_X) * (ratio - 1.0f);
    gpr frame = draw->ctx->r29 - INTRO_CALL_FRAME;
    gpr holder = frame + INTRO_CALL_HOLDER;
    gpr glyph_list = frame + INTRO_GLYPH_LIST;
    for (unsigned ch; (ch = POINTEE_BU(text)) != 0; ++text) {
        int x = POINTEE_W(pen);
        POINTEE_W(holder) = (int32_t)glyph_list;
        gpr glyph = call_guest(draw, aero_draw_character, holder,
                               (gpr)x, GLOBAL_W(TEXT_CURSOR_Y), ch, font);
        if (!glyph) {
            continue;
        }

        gpr end = POINTEE_W(holder);
        for (gpr command = glyph_list; command < end; command += DISPLAY_COMMAND_SIZE) {
            uint32_t w0 = POINTEE_W(command);
            uint32_t w1 = MEM_W(DISPLAY_COMMAND_ARGUMENT, command);
            if (w0 >> 24 != GFX_TEXTURE_RECTANGLE >> 24) {
                emit(draw, w0, w1);
                continue;
            }
            int left = (int)lroundf((x + shift) * 4);
            int width = (((w0 >> 12) & 4095) - ((w1 >> 12) & 4095)) & 4095;
            extended_rect(draw, left, w1 & 4095, left + width, w0 & 4095,
                          (w1 >> 24) & 7, MEM_W(RECTANGLE_ORIGIN, command), MEM_W(RECTANGLE_STEP, command));
            command += RECTANGLE_EXTRA_SIZE;
        }

        int spacing = POINTEE_W(advance);
        int width = spacing < 0 ? MEM_H(GLYPH_WIDTH, glyph) : spacing;
        POINTEE_W(pen) = ADD32(x, width);
    }
}

static void set_text_position(IntroDraw* draw, int x) {
    call_guest(draw, aero_set_text_position, (gpr)x, CAPTION_Y, 0, 0, 0);
}

static void set_text_color(IntroDraw* draw, unsigned r, unsigned g, unsigned b, unsigned alpha) {
    call_guest(draw, aero_set_text_color, r, g, b, alpha & 0xff, 0);
}

static void draw_ticker(IntroDraw* draw) {
    uint8_t* rdram = draw->rdram;
    gpr race = RACE_STATE;
    gpr setup = RACE_SETUP;
    gpr alpha = INTRO_CAPTION_ALPHA;
    float extra = intro_extra(rdram);
    int32_t frame = MEM_W(RACE_CLOCK, race);
    int mode = MEM_B(SETUP_MODE, setup);
    int32_t elapsed = AERO_IS_JP ? 0 : SUB32(frame, MEM_H(RACE_START_DELAY, race));
    int origin;
    if (AERO_IS_JP) {
        int32_t scroll = ADD32(frame, frame);
        origin = SUB32(CAPTION_START_X, scroll < CAPTION_MAX_SCROLL ? scroll : CAPTION_MAX_SCROLL);
    } else {
        int32_t scroll = ADD32(ADD32(frame, frame), frame);
        origin = SUB32(CAPTION_START_X, scroll);
        if (origin < CAPTION_MIN_X) {
            origin = CAPTION_MIN_X;
        }
    }

    if (frame == CAPTION_START_FRAME) {
        POINTEE_W(alpha) = CAPTION_OPAQUE;
        if (!AERO_IS_JP) {
            gpr result = mode == RACE_MODE_CHAMPIONSHIP ? call_guest(draw, aero_find_needed_place, 0, 0, 0, 0, 0) : 0;
            GLOBAL_W(SAFE_POSITION) = (int32_t)result;
        }
    }
    if (AERO_IS_JP) {
        set_text_position(draw, origin);
    }

    unsigned flags = MEM_HU(RACE_FLAGS, race);
    if (mode == RACE_MODE_CHAMPIONSHIP) {
        if (frame == FADE_OUT_FRAME) {
            MEM_B(RENDER_FADE_OUT, RENDER_STATE) = FADE_FRAMES;
        }
        if (frame == FADE_IN_FRAME && !(flags & RACE_FLAG_SKIPPED)) {
            MEM_B(RENDER_FADE_IN, RENDER_STATE) = FADE_FRAMES;
        }
    }

    int32_t opacity = POINTEE_W(alpha);
    if (AERO_IS_JP) {
        if (mode == RACE_MODE_CHAMPIONSHIP_QUALIFYING) {
            if ((uint32_t)frame >= CAPTION_FADE_FRAME_JAPAN) {
                opacity = SUB32(opacity, CAPTION_FADE_STEP_JAPAN);
            }
            POINTEE_W(alpha) = opacity > 0 ? opacity : 0;
        }
    } else {
        bool championship_start = mode == RACE_MODE_CHAMPIONSHIP && !(flags & RACE_FLAG_SKIPPED);
        if (championship_start ? (uint32_t)frame >= CAPTION_FADE_FRAME_CHAMPIONSHIP : elapsed >= CAPTION_FADE_DELAY) {
            opacity = SUB32(opacity, CAPTION_FADE_STEP);
            POINTEE_W(alpha) = opacity > 0 ? opacity : 0;
        }
        set_text_position(draw, origin);
    }

    int dx = intro_dx(extra);
    if (dx > 0) {
        intro_open(draw, dx);
    }
    set_text_color(draw, 206, 206, 206, MEM_BU(ALPHA_LOW_BYTE, alpha));
    if (AERO_IS_JP) {
        static const uint32_t captions[][2] = {
            [COURSE_CANYON_RUSH] = {(uint32_t)CANYON_RUSH_QUALIFY_CAPTION, (uint32_t)CANYON_RUSH_FINAL_CAPTION},
            [COURSE_BIKINI_ISLAND] = {(uint32_t)BIKINI_ISLAND_QUALIFY_CAPTION, (uint32_t)BIKINI_ISLAND_FINAL_CAPTION},
            [COURSE_CHINATOWN] = {(uint32_t)CHINATOWN_QUALIFY_CAPTION, (uint32_t)CHINATOWN_FINAL_CAPTION},
            [COURSE_NEO_ARENA] = {(uint32_t)NEO_ARENA_QUALIFY_CAPTION, (uint32_t)NEO_ARENA_FINAL_CAPTION},
            [COURSE_CHINATOWN_JAM] = {(uint32_t)CHINATOWN_JAM_QUALIFY_CAPTION, (uint32_t)CHINATOWN_JAM_FINAL_CAPTION},
        };
        unsigned course = MEM_BU(SETUP_COURSE, setup);
        if ((uint32_t)frame < CAPTION_HIDE_FRAME_JAPAN && course < sizeof(captions) / sizeof(captions[0])) {
            draw_banner(draw, POINTEE_W(alpha), dx);
            if (course == COURSE_CHINATOWN || course == COURSE_CHINATOWN_JAM) {
                set_text_position(draw, origin - LONG_CAPTION_OFFSET);
            }
            if (mode == RACE_MODE_CHAMPIONSHIP || mode == RACE_MODE_CHAMPIONSHIP_QUALIFYING) {
                draw_ticker_text(draw, (gpr)(int32_t)captions[course][mode == RACE_MODE_CHAMPIONSHIP], extra, origin);
            }
        }
    } else if (elapsed < CAPTION_HIDE_DELAY) {
        draw_banner(draw, POINTEE_W(alpha), dx);
        if (mode == RACE_MODE_CHAMPIONSHIP || mode == RACE_MODE_CHAMPIONSHIP_QUALIFYING) {
            int course = MEM_B(SETUP_COURSE, setup);
            gpr text = CAPTION_TEXT;
            call_guest(draw, aero_format_text, text, COURSE_FORMAT, course + 1,
                       ELEMENT_W(COURSE_TITLE_TEXTS, course),
                       mode == RACE_MODE_CHAMPIONSHIP ? ROUND_FINAL : ROUND_QUALIFY);
            draw_ticker_text(draw, text, extra, origin);
        }
        if (mode == RACE_MODE_CHAMPIONSHIP) {
            set_text_color(draw, 181, 96, 20, MEM_BU(ALPHA_LOW_BYTE, alpha));
            int result = GLOBAL_W(SAFE_POSITION);
            gpr text = SAFE_POSITION_TEXT;
            gpr format = NO_SAFE_POSITION;
            if (result > 0) {
                format = SAFE_POSITION_FORMAT;
            }
            call_guest(draw, aero_format_text, text, format, (gpr)result, 0, 0);
            draw_ticker_text(draw, text, extra, origin);
        }
    }
    if (dx > 0) {
        intro_close(draw);
    }
}

static void draw_fade(IntroDraw* draw, unsigned alpha, int dx) {
    uint8_t* rdram = draw->rdram;
    gpr rgb = SOLID_COLORS;
    if (dx > 0) {
        intro_open(draw, dx);
    }
    emit(draw, GFX_PIPE_SYNC, 0);
    emit(draw, GFX_SET_CYCLE_TYPE, CYCLE_TYPE_ONE);
    emit(draw, GFX_SET_RENDER_MODE, RENDER_CLOUD);
    emit(draw, GFX_SET_ALPHA_DITHER, ALPHA_DITHER_OFF);
    emit(draw, GFX_SET_COMBINE | COMBINE_WITHOUT_MULTIPLY, COMBINE_PRIMITIVE_COLOR);
    emit(draw, GFX_SET_PRIMITIVE_COLOR, ((uint32_t)MEM_BU(COLOR_RED, rgb) << 24)
         | ((uint32_t)MEM_BU(COLOR_GREEN, rgb) << 16) | ((uint32_t)MEM_BU(COLOR_BLUE, rgb) << 8) | alpha);
    if (dx > 0) {
        draw_strip(draw, dx, 0, 0, 0, INTRO_HEIGHT_QP);
        intro_close(draw);
    } else {
        draw_strip(draw, 0, 0, 8 * 4, 319 * 4, 231 * 4);
    }
}

static void draw_intro_overlays(IntroDraw* draw, gpr state) {
    uint8_t* rdram = draw->rdram;
    int mode = MEM_B(SETUP_MODE, RACE_SETUP);
    int phase = GLOBAL_W(SCENE_PHASE);
    emit(draw, GFX_SET_SCISSOR | aero_rectangle_corner(16, 8), aero_rectangle_corner(303, 231));
    if ((mode == RACE_MODE_CHAMPIONSHIP || mode == RACE_MODE_CHAMPIONSHIP_QUALIFYING) &&
        (phase == PHASE_COUNTDOWN || (!AERO_IS_JP && phase == PHASE_NONE))) {
        draw_ticker(draw);
    }

    unsigned flags = MEM_HU(RACE_FLAGS, RACE_STATE);
    if (flags & RACE_FLAG_DEMO) {
        mode = MEM_B(SETUP_MODE, RACE_SETUP);
        if (mode == RACE_MODE_NORMAL_ENDING || mode == RACE_MODE_PERFECT_ENDING) {
            draw_guest(draw, aero_draw_championship_results, 0, 0);
        } else if (mode == RACE_MODE_ATTRACT_DEMO && !call_guest(draw, aero_present_players, 0, 0, 0, 0, 0)) {
            draw_guest(draw, aero_draw_no_controller, 0, 0);
        }
    } else if (flags & RACE_FLAG_PAUSABLE) {
        draw_guest(draw, aero_draw_race_clock, 0, 0);
        draw_guest(draw, aero_draw_minimap, 0, 0);
    }

    int fade_in = MEM_B(RENDER_FADE_IN, state);
    if (fade_in >= 0) {
        draw_fade(draw, (unsigned)(fade_in * 255.0f / FADE_FRAMES) & 0xff, intro_dx(intro_extra(rdram)));
        MEM_B(RENDER_FADE_IN, state) = fade_in - 1;
    }
    int fade_out = MEM_B(RENDER_FADE_OUT, state);
    if (fade_out >= 0) {
        float alpha = (1.0f - fade_out / (float)FADE_FRAMES) * 255.0f;
        draw_fade(draw, (alpha < 0 ? 255 : (unsigned)alpha) & 0xff, intro_dx(intro_extra(rdram)));
        MEM_B(RENDER_FADE_OUT, state) = fade_out - 1;
    }

    if (GLOBAL_W(SCENE_PHASE) == PHASE_EXIT) {
        draw_guest(draw, aero_draw_race_outcome, 0, 0);
    }
}

void aero_intro_draw_ticker(uint8_t* rdram, recomp_context* ctx) {
    gpr holder = ctx->r4;
    IntroDraw draw = {rdram, ctx, POINTEE_W(holder)};
    draw_ticker(&draw);
    POINTEE_W(holder) = (int32_t)draw.cursor;
}

void aero_intro_draw_banner(uint8_t* rdram, recomp_context* ctx) {
    gpr holder = ctx->r4;
    IntroDraw draw = {rdram, ctx, POINTEE_W(holder)};
    draw_banner(&draw, (unsigned)ctx->r5, 0);
    POINTEE_W(holder) = (int32_t)draw.cursor;
}

void aero_intro_draw_overlays(uint8_t* rdram, recomp_context* ctx) {
    gpr holder = ctx->r4;
    IntroDraw draw = {rdram, ctx, POINTEE_W(holder)};
    draw_intro_overlays(&draw, ctx->r5);
    POINTEE_W(holder) = (int32_t)draw.cursor;
}

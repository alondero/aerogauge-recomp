#include "aero_results_screen.h"

#define FINAL_COURSE_REACHED USA_ONLY(0x8008EB54u)
#define RULE_PHASE           AERO_GUEST(0x8008EB50u, 0x8008CAB0u)
#define RULE_RED             AERO_GUEST(0x8008EB48u, 0x8008CAA8u)
#define RULE_GREEN           AERO_GUEST(0x8008EB4Cu, 0x8008CAACu)
#define RULES_BELOW_CUT      AERO_GUEST(0x8019E1F5u, 0x8019B1F5u)
#define PLACE_LABEL_PIXELS   AERO_GUEST(0x8008EAF0u, 0x8008CA50u)
#define PLACE_LABEL_PALETTES AERO_GUEST(0x8008EB10u, 0x8008CA70u)
#define MARKER_ROWS          AERO_GUEST(0x8008EB58u, 0x8008CAB4u)
#define TIME_RED             AERO_GUEST(0x8008EB68u, 0x8008CAC4u)
#define TIME_GREEN           AERO_GUEST(0x8008EB6Cu, 0x8008CAC8u)
#define TIME_PHASE           AERO_GUEST(0x8008EB70u, 0x8008CACCu)
#define PLACE_PALETTE        AERO_GUEST(0x8008EB74u, 0x8008CAD0u)
#define PLACE_PIXELS         AERO_GUEST(0x8008EB78u, 0x8008CAD4u)
#define BANNER_RED           AERO_GUEST(0x8008EB80u, 0x8008CADCu)
#define BANNER_GREEN         AERO_GUEST(0x8008EB84u, 0x8008CAE0u)
#define BANNER_BLUE          AERO_GUEST(0x8008EB88u, 0x8008CAE4u)
#define BANNER_PHASE         AERO_GUEST(0x8008EB8Cu, 0x8008CAE8u)
#define PLAYER_ROW_PHASE     AERO_GUEST(0x8008EBACu, 0x8008CB08u)
#define CRAFT_PIXELS         AERO_GUEST(0x8008EEB0u, 0x8008CE10u)
#define CRAFT_PALETTES       AERO_GUEST(0x8008EED8u, 0x8008CE38u)
#define CRAFT_VIEWPORT       AERO_GUEST(0x8008EAE0u, 0x8008CA40u)
#define RACE_ABANDONED       AERO_GUEST(0x8013FC8Eu, 0x8013CD0Eu)
#define COURSE_RECORDS       AERO_GUEST(0x8008B4E8u, 0x8008B098u)
#define TIME_FONT            AERO_GUEST(0x8008C6A0u, 0x8008C240u)
#define PLACE_FONT           AERO_GUEST(0x8008C5F0u, 0x8008C190u)
#define MISSING_TIME_TEXT    AERO_GUEST(0x80097330u, 0x80094BA0u)
#define CRAFT_ROTATION       AERO_GUEST(0x80097378u, 0x80094BE8u)
#define UNFINISHED_TEXT      AERO_GUEST(0x8009735Cu, 0x80094BCCu)

#define SET_TEXT_POSITION    AERO_ADDR(0x8001F6B4u, 0x8001FF64u)
#define SET_TEXT_COLOR       AERO_ADDR(0x8001F75Cu, 0x80020014u)
#define DRAW_TEXT            AERO_ADDR(0x8001F790u, 0x80020048u)
#define FORMAT_TEXT          AERO_ADDR(0x8006BA04u, 0x8006D324u)
#define SPLIT_RACE_TIME      AERO_ADDR(0x80016238u, 0x80016BCCu)
#define DRAW_CRAFT_PICTURE   AERO_ADDR(0x8004A584u, 0x8004B638u)
#define DRAW_CRAFT_MODEL     AERO_ADDR(0x80021B38u, 0x80022538u)
#define DRAW_LARGE_PLACE     AERO_ADDR(0x80037DA0u, 0x800389B8u)

#define USA_ONLY(address)    ((gpr)(int32_t)(address))

enum {
    LEFT_COLUMN_X = 0x1C,
    RIGHT_COLUMN_X = 0x43,
    ROW_SPACING = 19,
    QUALIFY_ROW_LIMIT = 7,
    TEXT_OFFSET = -0x1C,
    COURSE_RECORD_SIZE = 0x60,
    COURSE_NAME_WIDTH = 37,
    PLACE_PICTURE_SIZE = 0x18,
    UNSET_WORD = 0x30,
    REVEAL_LAST_FRAME = 0x1C,
    BANNER_PERIOD = 45,
    BANNER_STEP = 0x11,
    ROW_BLINK_PERIOD = 20,
    ROW_BLINK_SHOWN = 10,
    CLEAR_RENDER_MODE = 0x00504240,
    SOLID_RENDER_MODE = 0x0F0A4000,
    STEP_ONE_TEXEL = 0x04000400,
};

static const AeroCombine k_textured_blend = {0x11FE23u, 0xFFFFF3F9u};
static const AeroCombine k_plain_blend = {0x11FE23u, 0xFFFFF7FBu};
static const AeroRegional k_race_time_format = {0x8009733Cu, 0x80094BACu};
static const AeroRegional k_player_time_format = {0x8009734Cu, 0x80094BBCu};
static const AeroRegional k_total_time_format = {0x80097368u, 0x80094BD8u};

void aero_begin_tinted_tile(AeroDisplayList* list, uint32_t render_mode, AeroCombine combine, uint32_t color) {
    aero_gfx_pipe_sync(list);
    aero_gfx(list, 0xBA001402u, 0);
    aero_gfx(list, 0xB900031Du, render_mode);
    aero_gfx(list, 0xFC000000u | combine.first, combine.second);
    aero_gfx(list, 0xFA000000u, color);
    aero_gfx(list, 0xBA001301u, 0);
    aero_gfx(list, 0xBA001001u, 0);
    aero_gfx(list, 0xBA000C02u, 0x2000u);
    aero_gfx(list, 0xBA000903u, 0xC00u);
}

void aero_choose_text_color(uint8_t* rdram, recomp_context* ctx, uint32_t red, uint32_t green, uint32_t blue) {
    aero_guest_call(rdram, ctx, SET_TEXT_COLOR, red, green, blue, 0xFF);
}

void aero_draw_text_at(uint8_t* rdram, recomp_context* ctx, gpr holder, int32_t x, int32_t y, gpr text, gpr font) {
    aero_menu_call(rdram, ctx, SET_TEXT_POSITION, x, y, ctx->r6);
    aero_menu_call(rdram, ctx, DRAW_TEXT, holder, text, font);
}

float aero_jitter_text_row(float line, int row) {
    if (row == 0) return (float)((double)line + 0.03);
    if (row == 1 || row == 4 || row == 6) return (float)((double)line - 0.03);
    return line;
}

static void print_race_time(uint8_t* rdram, recomp_context* ctx, gpr text, gpr minutes, gpr format, gpr time) {
    const gpr seconds = ADD32(minutes, -4);
    const gpr milliseconds = ADD32(minutes, -8);
    aero_guest_call(rdram, ctx, SPLIT_RACE_TIME, minutes, seconds, milliseconds, time);
    MEM_W(0x10, ctx->r29) = MEM_W(0, milliseconds);
    aero_guest_call(rdram, ctx, FORMAT_TEXT, text, format, MEM_W(0, minutes), MEM_W(0, seconds));
}

static int32_t staggered_row(int32_t top, int32_t spacing, int row) {
    return top + row * spacing - row / 2;
}

static int32_t label_row(int row) {
    return 0x29 + row * ROW_SPACING + (row & 1);
}

static int32_t label_column(int row) {
    return row & 1 ? RIGHT_COLUMN_X : LEFT_COLUMN_X;
}

static AeroDisplayList begin_drawing(uint8_t* rdram, gpr holder) {
    return (AeroDisplayList){rdram, MEM_W(0, holder)};
}

static void end_drawing(AeroDisplayList list, gpr holder) {
    uint8_t* rdram = list.rdram;
    MEM_W(0, holder) = (int32_t)list.cursor;
}

void aero_draw_course_badge(uint8_t* rdram, recomp_context* ctx) {
    static const AeroRegional k_pixels = RESULTS_ASSET(0x80363DC8u);
    static const AeroRegional k_palette = RESULTS_ASSET(0x80363E50u);
    const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, 0);
    aero_menu_call(rdram, ctx, BEGIN_PALETTE_TILE, frame.holder, 0, 0);
    AeroDisplayList list = begin_drawing(rdram, frame.holder);
    aero_gfx_palette(&list, (uint32_t)aero_regional(k_palette));
    aero_gfx_texture(&list, &(AeroTexture){TEXTURE_PALETTE, 4, (uint32_t)aero_regional(k_pixels), TEXTURE_CLAMPED,
                                           16, 0, 0, 15, 15});
    aero_gfx_texture_rectangle(&list, 0, 8, 137, 197, 0, STEP_ONE_TEXEL);
    aero_gfx_pipe_sync(&list);
    end_drawing(list, frame.holder);
    aero_close_list(rdram, ctx, frame);
}

void aero_draw_race_heading(uint8_t* rdram, recomp_context* ctx) {
    static const AeroSprite k_heading = {
        112, 11, 112, 11, 0xB6, 0x16, RESULTS_ASSET(0x80360AB8u), RESULTS_ASSET(0x80360D28u)};
    const AeroListFrame list = aero_open_list(rdram, ctx, ctx->r4, 0);
    aero_draw_sprite(rdram, ctx, DRAW_SPRITE, list.holder, &k_heading);
    aero_close_list(rdram, ctx, list);
}

static void draw_table_sprite(uint8_t* rdram, recomp_context* ctx, uint32_t draw, gpr holder, AeroSprite sprite,
                              gpr pixels, gpr palettes, int32_t index) {
    const uint32_t pixel_data = (uint32_t)MEM_W(0, ADD32(pixels, index * 4));
    const uint32_t palette = (uint32_t)MEM_W(0, ADD32(palettes, index * 4));
    sprite.pixels = (AeroRegional){pixel_data, pixel_data};
    sprite.palette = (AeroRegional){palette, palette};
    aero_draw_sprite(rdram, ctx, draw, holder, &sprite);
}

static void draw_place_label(uint8_t* rdram, recomp_context* ctx, gpr holder, int row, int32_t place) {
    const AeroSprite sprite = {32, 9, 32, 9, label_column(row), label_row(row), {0, 0}, {0, 0}};
    draw_table_sprite(rdram, ctx, DRAW_BLENDED_SPRITE, holder, sprite, PLACE_LABEL_PIXELS, PLACE_LABEL_PALETTES, place);
}

void aero_draw_place_labels(uint8_t* rdram, recomp_context* ctx) {
    const AeroListFrame list = aero_open_list(rdram, ctx, ctx->r4, 0);
    for (int row = 0; row < RACER_ROWS; ++row) draw_place_label(rdram, ctx, list.holder, row, row);
    aero_close_list(rdram, ctx, list);
}

void aero_draw_rank_labels(uint8_t* rdram, recomp_context* ctx) {
    static const AeroSprite k_first = {
        32, 9, 32, 9, LEFT_COLUMN_X, 0x29, RESULTS_ASSET(0x80361258u), RESULTS_ASSET(0x803612F0u)};
    const AeroListFrame list = aero_open_list(rdram, ctx, ctx->r4, 0);
    aero_draw_sprite(rdram, ctx, DRAW_BLENDED_SPRITE, list.holder, &k_first);
    for (int row = 1; row < RACER_ROWS; ++row) {
        draw_place_label(rdram, ctx, list.holder, row, MEM_BU(STANDING_RANK, ADD32(STANDINGS, row)));
    }
    aero_close_list(rdram, ctx, list);
}

void aero_draw_craft_frames(uint8_t* rdram, recomp_context* ctx) {
    AeroSprite sprite = {48, 25, 38, 25, 0, 0, RESULTS_ASSET(0x80361AC8u), RESULTS_ASSET(0x80361D28u)};
    const AeroListFrame list = aero_open_list(rdram, ctx, ctx->r4, 0);
    for (int row = 0; row < RACER_ROWS; ++row) {
        sprite.x = row & 1 ? 0x58 : 0x30;
        sprite.y = staggered_row(0x23, 17, row);
        aero_draw_sprite(rdram, ctx, DRAW_TILE, list.holder, &sprite);
    }
    aero_close_list(rdram, ctx, list);
}

static int is_below_cut(uint8_t* rdram, int row) {
    if (row >= QUALIFY_ROW_LIMIT) return 0;
    if (MEM_BU(STANDING_TOTAL + 1, ADD32(STANDINGS, row)) >= aero_course_qualify_points(rdram)) return 0;
    return aero_japan || MEM_BU(0, FINAL_COURSE_REACHED) == 0;
}

void aero_draw_row_rules(uint8_t* rdram, recomp_context* ctx) {
    enum { RULE_COLOR = 0x7171718C, RULE_ALPHA = 0x8C, TOP = 0x2E, HEIGHT = 5, RIGHT = 293 };
    enum { SPILLED_S1 = -8 };
    static const AeroRegional k_pixels = RESULTS_ASSET(0x8035A000u);
    const gpr holder = ctx->r4;
    const int championship = (uint8_t)ctx->r5 != 0;
    MEM_W(SPILLED_S1, ctx->r29) = (int32_t)ctx->r17;
    AeroDisplayList list = begin_drawing(rdram, holder);
    aero_begin_tinted_tile(&list, CLEAR_RENDER_MODE, k_textured_blend, RULE_COLOR);
    aero_gfx(&list, 0xBA000E02u, 0);
    aero_gfx_texture(&list, &(AeroTexture){TEXTURE_INTENSITY_ALPHA, 4, (uint32_t)aero_regional(k_pixels),
                                           TEXTURE_CLAMPED, 16, 0, 0, 15, 4});
    if (!aero_japan && MEM_B(SETUP_COURSE, RACE_SETUP) == aero_final_course(rdram)) MEM_B(0, FINAL_COURSE_REACHED) = 1;
    if (championship) {
        aero_step_color_pulse(rdram, (ColorPulse){RULE_PHASE, RULE_RED, RULE_GREEN, -3, 11});
    }

    int below_cut = 0;
    for (int row = 0; row < RACER_ROWS; ++row) {
        uint32_t color = RULE_COLOR;
        if (championship && is_below_cut(rdram, row) && !below_cut) {
            color = aero_rgba(MEM_BU(0, RULE_RED), MEM_BU(0, RULE_GREEN), 0, RULE_ALPHA);
            below_cut = 1;
        }
        const int32_t top = TOP + row * ROW_SPACING;
        aero_gfx(&list, 0xFA000000u, color);
        aero_gfx_texture_rectangle(&list, row & 1 ? 0x80 : 0x58, top, RIGHT, top + HEIGHT, 0, STEP_ONE_TEXEL);
    }
    MEM_B(0, RULES_BELOW_CUT) = (int8_t)below_cut;
    aero_gfx_pipe_sync(&list);
    if (championship) aero_advance_phase(rdram, RULE_PHASE, PULSE_PERIOD);
    end_drawing(list, holder);
}

static int revealed_rows(uint8_t frames) {
    if (frames >= REVEAL_LAST_FRAME) return RACER_ROWS;
    return frames < 7 ? 0 : (frames - 4) / 3;
}

void aero_reveal_craft_pictures(uint8_t* rdram, recomp_context* ctx) {
    const gpr order = ctx->r5;
    const int rows = revealed_rows(MEM_BU(0, ROWS_REVEALED_FRAMES));
    const AeroListFrame list = aero_open_list(rdram, ctx, ctx->r4, 0);
    for (int row = 0; row < rows; ++row) {
        const AeroSprite sprite = {40, 25, 38, 25, row & 1 ? 0x55 : 0x2D, label_row(row) - 8, {0, 0}, {0, 0}};
        draw_table_sprite(rdram, ctx, DRAW_CRAFT_PICTURE, list.holder, sprite, CRAFT_PIXELS, CRAFT_PALETTES,
                          MEM_BU(0, ADD32(order, row)));
    }
    aero_close_list(rdram, ctx, list);
    const uint8_t frames = MEM_BU(0, ROWS_REVEALED_FRAMES);
    if (frames < REVEAL_LAST_FRAME) MEM_B(0, ROWS_REVEALED_FRAMES) = frames + 1;
}

void aero_draw_player_marker(uint8_t* rdram, recomp_context* ctx) {
    AeroSprite sprite = {32, 10, 29, 10, 0x91, 0, RESULTS_ASSET(0x80361858u), RESULTS_ASSET(0x80361900u)};
    const AeroListFrame list = aero_open_list(rdram, ctx, ctx->r4, 0);
    const uint8_t row = MEM_B(SETUP_PLACE, RACE_SETUP) - 1;
    sprite.y = MEM_H(0, ADD32(MARKER_ROWS, row * 2));
    aero_draw_sprite(rdram, ctx, DRAW_TILE, list.holder, &sprite);
    aero_close_list(rdram, ctx, list);
}

void aero_draw_race_times(uint8_t* rdram, recomp_context* ctx) {
    enum { LEFT = 0xB2, PLAIN = 0xD0, LOCALS = 0x78, MINUTES = -0x20 };
    const AeroListFrame list = aero_open_list(rdram, ctx, ctx->r4, LOCALS);
    const gpr minutes = ADD32(list.holder, MINUTES);
    const gpr text = ADD32(list.holder, TEXT_OFFSET);
    aero_step_color_pulse(rdram, (ColorPulse){TIME_PHASE, TIME_RED, TIME_GREEN, 3, -11});
    float line = 1.25f;
    for (int row = 0; row < RACER_ROWS; ++row) {
        line = aero_jitter_text_row(line, row);
        if (row + 1 == MEM_B(SETUP_PLACE, RACE_SETUP)) {
            aero_choose_text_color(rdram, ctx, MEM_BU(0, TIME_RED), MEM_BU(0, TIME_GREEN), 0);
        } else {
            aero_choose_text_color(rdram, ctx, PLAIN, PLAIN, PLAIN);
        }
        const int32_t time = MEM_W(ORDER_TIMES, ADD32(RACE_ORDER, row * 4));
        if (time == TIME_MISSING) aero_menu_call(rdram, ctx, FORMAT_TEXT, text, MISSING_TIME_TEXT, 0);
        else print_race_time(rdram, ctx, text, minutes, aero_regional(k_race_time_format), time);
        aero_draw_text_at(rdram, ctx, list.holder, LEFT, (int32_t)((line + 1.0f) * 16.0f), text, TIME_FONT);
        line = (float)((double)line + 1.2);
    }
    aero_advance_phase(rdram, TIME_PHASE, PULSE_PERIOD);
    aero_close_list(rdram, ctx, list);
}

static int is_race_finished(uint8_t* rdram) {
    return MEM_BU(RESULT_RACE_LAPS, RACE_RESULT) < MEM_BU(RESULT_CURRENT_LAP, RACE_RESULT);
}

static int32_t reached_lap(int32_t race_laps, int32_t current_lap) {
    int32_t lap = (int8_t)race_laps;
    while (lap >= 0 && lap != current_lap) --lap;
    return lap;
}

static uint32_t estimate_from_best_lap(uint8_t* rdram, int32_t reached, int32_t race_laps) {
    uint32_t best = 1000000000u;
    for (int32_t lap = 1; lap < reached; ++lap) {
        const uint32_t time = (uint32_t)MEM_W(RESULT_LAP_TIMES, ADD32(RACE_RESULT, lap * 4));
        if (time < best) best = time;
    }
    return best * (uint32_t)race_laps;
}

static uint32_t unfinished_race_time(uint8_t* rdram, recomp_context* ctx) {
    enum { SECOND_LAP = 2, FIRST_PLACE = 1 };
    if (MEM_B(0, RACE_ABANDONED) != -1) return (uint32_t)MEM_W(RESULT_ELAPSED_TIME, RACE_RESULT);
    const int32_t race_laps = MEM_BU(RESULT_RACE_LAPS, RACE_RESULT);
    const int32_t reached = reached_lap(race_laps, MEM_BU(RESULT_CURRENT_LAP, RACE_RESULT));
    if (reached < SECOND_LAP) {
        const int32_t delay = (int32_t)aero_random(rdram) % 1234567;
        const int32_t course = MEM_B(SETUP_COURSE, RACE_SETUP);
        return (uint32_t)MEM_W(0, ADD32(COURSE_RECORDS, course * COURSE_RECORD_SIZE)) + (uint32_t)delay;
    }
    if (MEM_BU(RESULT_PLACE, RACE_RESULT) == FIRST_PLACE) {
        aero_estimate_finish_time(rdram, ctx);
        return (uint32_t)ctx->r2;
    }
    const uint32_t estimate = estimate_from_best_lap(rdram, reached, race_laps);
    return estimate - (uint32_t)((int32_t)aero_random(rdram) % 1000000);
}

static int32_t player_race_time(uint8_t* rdram, recomp_context* ctx) {
    if (is_race_finished(rdram)) {
        return MEM_W(MEM_BU(RESULT_PLACE, RACE_RESULT) == 1 ? RESULT_TOTAL_TIME : RESULT_ELAPSED_TIME, RACE_RESULT);
    }
    if (MEM_W(0, SHOWN_TIME) == 0) MEM_W(0, SHOWN_TIME) = (int32_t)unfinished_race_time(rdram, ctx);
    return MEM_W(0, SHOWN_TIME);
}

void aero_draw_player_time(uint8_t* rdram, recomp_context* ctx) {
    enum { COLOR = -0x34, RECT = -0x3C, MINUTES = -0x24, LOCALS = 0x40, LEFT = 0xAC, TOP = 0x76 };
    const AeroListFrame list = aero_open_list(rdram, ctx, ctx->r4, LOCALS);
    const gpr color = ADD32(list.holder, COLOR);
    const gpr rect = ADD32(list.holder, RECT);
    const gpr text = ADD32(list.holder, TEXT_OFFSET);
    aero_store_color(rdram, color, 0xFF6308FFu);
    aero_store_rect(rdram, rect, (AeroRect){0x95, 0x77, 0x125, 0x80});
    aero_menu_call(rdram, ctx, FILL_RECT, list.holder, color, rect);
    aero_draw_piece(rdram, ctx, aero_draw_time_backdrop, list.holder, 0);
    aero_choose_text_color(rdram, ctx, 0xFF, 0xFF, 0xFF);
    print_race_time(rdram, ctx, text, ADD32(list.holder, MINUTES), aero_regional(k_player_time_format),
                    player_race_time(rdram, ctx));
    aero_draw_text_at(rdram, ctx, list.holder, LEFT, TOP, text, TIME_FONT);
    aero_close_list(rdram, ctx, list);
}

void aero_draw_player_place(uint8_t* rdram, recomp_context* ctx) {
    const int championship = (uint8_t)ctx->r5 != 0;
    const AeroListFrame list = aero_open_list(rdram, ctx, ctx->r4, 8);
    uint16_t offset = MEM_HU(UNSET_WORD, ctx->r29);
    if (championship) {
        for (int row = 0; row < RACER_ROWS; ++row) {
            const gpr standing = ADD32(STANDINGS, row);
            if (!aero_is_player_craft(rdram, MEM_BU(STANDING_CRAFT, standing))) continue;
            offset = MEM_BU(STANDING_RANK, standing) * PLACE_PICTURE_SIZE;
        }
    } else {
        offset = (MEM_B(SETUP_PLACE, RACE_SETUP) - 1) * PLACE_PICTURE_SIZE;
    }
    MEM_W(0x10, ctx->r29) = offset + PLACE_PICTURE_SIZE;
    aero_guest_call(rdram, ctx, DRAW_LARGE_PLACE, list.holder, PLACE_PALETTE, PLACE_PIXELS, offset);
    aero_close_list(rdram, ctx, list);
}

static void step_banner_color(uint8_t* rdram) {
    const gpr channels[] = {BANNER_RED, BANNER_GREEN, BANNER_BLUE};
    const uint8_t phase = MEM_BU(0, BANNER_PHASE);
    if (phase >= BANNER_PERIOD) return;
    const int falling = phase / PULSE_HALF;
    const int rising = (falling + 1) % 3;
    MEM_B(0, channels[falling]) = MEM_BU(0, channels[falling]) - BANNER_STEP;
    MEM_B(0, channels[rising]) = MEM_BU(0, channels[rising]) + BANNER_STEP;
}

void aero_draw_winner_banner(uint8_t* rdram, recomp_context* ctx) {
    static const AeroRegional k_pixels = RESULTS_ASSET(0x80359608u);
    const gpr holder = ctx->r4;
    AeroDisplayList list = begin_drawing(rdram, holder);
    step_banner_color(rdram);
    const uint32_t color = aero_rgba(MEM_BU(0, BANNER_RED), MEM_BU(0, BANNER_GREEN), MEM_BU(0, BANNER_BLUE), 0xFF);
    aero_begin_tinted_tile(&list, CLEAR_RENDER_MODE, k_plain_blend, color);
    aero_gfx(&list, 0xBA000E02u, 0);
    aero_gfx_texture(&list, &(AeroTexture){TEXTURE_INTENSITY, 4, (uint32_t)aero_regional(k_pixels), TEXTURE_CLAMPED,
                                           96, 0, 0, 95, 52});
    aero_gfx_texture_rectangle(&list, 207, 58, 288, 113, 0, STEP_ONE_TEXEL);
    aero_gfx_pipe_sync(&list);
    aero_advance_phase(rdram, BANNER_PHASE, BANNER_PERIOD);
    end_drawing(list, holder);
}

typedef struct { gpr caller_stack, targets[3], lists[3]; } CraftLists;

static CraftLists open_craft_lists(uint8_t* rdram, recomp_context* ctx, int32_t frame_size) {
    CraftLists frame = {.targets = {ctx->r4, ctx->r5, ctx->r6}};
    frame.caller_stack = aero_guest_enter(ctx, frame_size);
    for (int i = 0; i < 3; ++i) {
        frame.lists[i] = ADD32(frame.caller_stack, -4 - i * 4);
        MEM_W(0, frame.lists[i]) = MEM_W(0, frame.targets[i]);
    }
    return frame;
}

static void close_craft_lists(uint8_t* rdram, recomp_context* ctx, CraftLists frame) {
    for (int i = 0; i < 3; ++i) MEM_W(0, frame.targets[i]) = MEM_W(0, frame.lists[i]);
    ctx->r29 = frame.caller_stack;
}

static void draw_craft_models(uint8_t* rdram, recomp_context* ctx, CraftLists frame, int with_winner) {
    ctx->r4 = frame.lists[0];
    ctx->r5 = frame.lists[1];
    ctx->r6 = frame.lists[2];
    ctx->r7 = with_winner;
    aero_draw_result_craft(rdram, ctx);
}

void aero_draw_first_place_panel(uint8_t* rdram, recomp_context* ctx) {
    static const AeroSprite k_label = {
        48, 47, 35, 47, 0x92, 0x87, RESULTS_ASSET(0x80364190u), RESULTS_ASSET(0x80364600u)};
    const CraftLists frame = open_craft_lists(rdram, ctx, 0x38);
    aero_draw_sprite(rdram, ctx, DRAW_TILE, frame.lists[0], &k_label);
    aero_menu_call(rdram, ctx, DRAW_BACKGROUND, frame.lists[0], ADD32(RESULTS_SPRITES, SPRITE_TROPHY * SPRITE_SIZE), 0);
    draw_craft_models(rdram, ctx, frame, 0);
    close_craft_lists(rdram, ctx, frame);
}

void aero_draw_other_place_panel(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x68, TEXT = 0x40, MINUTES = 0x3C, LEFT = 0x91, TOP = 0xA1 };
    static const AeroSprite k_label = {
        112, 40, 112, 20, 0x8D, 0x8D, RESULTS_ASSET(0x80366750u), RESULTS_ASSET(0x80367018u)};
    const CraftLists frame = open_craft_lists(rdram, ctx, FRAME);
    const gpr text = ADD32(ctx->r29, TEXT);
    aero_draw_sprite(rdram, ctx, DRAW_SPRITE, frame.lists[0], &k_label);
    aero_choose_text_color(rdram, ctx, 0xFF, 0xFF, 0xFF);
    if (is_race_finished(rdram)) {
        print_race_time(rdram, ctx, text, ADD32(ctx->r29, MINUTES), aero_regional(k_total_time_format),
                        MEM_W(RESULT_TOTAL_TIME, RACE_RESULT));
    } else {
        aero_menu_call(rdram, ctx, FORMAT_TEXT, text, UNFINISHED_TEXT, 0);
    }
    aero_draw_text_at(rdram, ctx, frame.lists[0], LEFT, TOP, text, PLACE_FONT);
    draw_craft_models(rdram, ctx, frame, 1);
    close_craft_lists(rdram, ctx, frame);
}

enum {
    MODEL_FRAME = 0x160,
    MODEL_ROTATION = 0x60,
    MODEL_SHADOW = 0x6C,
    MODEL_POSITION = 0x78,
    MODEL_FRONT = 0x84,
    MODEL_NORMAL = 0x92,
    MODEL_PROJECTION = 0xD4,
    MODEL_SCALE = 0x96,
    MATRIX_SIZE = 0x40,
};

static void store_model_camera(uint8_t* rdram, recomp_context* ctx, CraftLists frame) {
    const gpr locals = ctx->r29;
    const gpr projection = ADD32(locals, MODEL_PROJECTION);
    aero_guest_emit(rdram, frame.lists[0], 0xE7000000u, 0);
    aero_guest_emit(rdram, frame.lists[0], 0xBA001402u, 0);
    aero_guest_emit(rdram, frame.lists[0], 0xBA001301u, 0x00080000u);
    aero_guest_emit(rdram, frame.lists[0], 0x03800010u, (uint32_t)CRAFT_VIEWPORT);
    aero_guest_emit(rdram, frame.lists[0], 0xED208078u, 0x004AC31Cu);
    aero_guest_store_f32(rdram, locals, 0x10, 5.0f);
    aero_guest_store_f32(rdram, locals, 0x14, 500.0f);
    aero_guest_store_f32(rdram, locals, 0x18, 3.0f);
    aero_guest_call(rdram, ctx, AERO_PERSPECTIVE_F, projection, ADD32(locals, MODEL_NORMAL),
                    aero_float_to_word(55.0f), aero_float_to_word(1.0f));
    const AeroMatrix view = aero_look_at_matrix((AeroVector){55.0f, 15.0f, 70.0f}, (AeroVector){0.0f, 0.0f, 0.0f},
                                                (AeroVector){0.0f, 1.0f, 0.0f});
    const AeroMatrix perspective = aero_guest_load_matrix(rdram, projection);
    const AeroMatrix combined = aero_multiply_matrix(&view, &perspective);
    const gpr matrix = MEM_W(0, frame.lists[1]);
    aero_store_fixed_matrix(rdram, matrix, &combined);
    aero_guest_emit(rdram, frame.lists[0], 0xBC00000Eu, MEM_HU(MODEL_NORMAL, locals));
    aero_guest_emit(rdram, frame.lists[0], 0x01030040u, (uint32_t)matrix);
    MEM_W(0, frame.lists[1]) = (int32_t)ADD32(matrix, MATRIX_SIZE);
}

static void draw_craft_model(uint8_t* rdram, recomp_context* ctx, CraftLists frame, int32_t craft, int32_t position,
                             int shadowed, int32_t color) {
    const gpr locals = ctx->r29;
    MEM_W(0x10, locals) = (int32_t)ADD32(locals, position);
    MEM_W(0x14, locals) = (int32_t)ADD32(locals, MODEL_ROTATION);
    MEM_W(0x18, locals) = shadowed ? (int32_t)ADD32(locals, MODEL_SHADOW) : 0;
    MEM_W(0x1C, locals) = 0;
    MEM_W(0x20, locals) = shadowed;
    MEM_W(0x24, locals) = color;
    MEM_W(0x28, locals) = MODEL_SCALE;
    aero_guest_call(rdram, ctx, DRAW_CRAFT_MODEL, frame.lists[0], frame.lists[1], frame.lists[2], craft);
}

static void draw_front_craft(uint8_t* rdram, recomp_context* ctx, CraftLists frame, int32_t craft, int32_t color) {
    static const AeroVector k_positions[CRAFT_COUNT] = {
        {0.0f, -1.0f, 4.0f}, {0.0f, 0.0f, 0.0f},  {0.0f, -2.0f, 4.0f}, {0.0f, 0.0f, 0.0f},  {0.0f, -1.0f, 0.0f},
        {0.0f, -2.0f, 5.0f}, {0.0f, -2.0f, 6.0f}, {0.0f, -2.0f, 8.0f}, {0.0f, -2.0f, 1.0f}, {0.0f, -1.0f, 4.0f},
    };
    if (craft >= 0 && craft < CRAFT_COUNT) aero_guest_store_vector(rdram, ctx->r29, MODEL_FRONT, k_positions[craft]);
    draw_craft_model(rdram, ctx, frame, craft, MODEL_FRONT, 0, color);
}

static void draw_rear_craft(uint8_t* rdram, recomp_context* ctx, CraftLists frame) {
    static const AeroVector k_positions[CRAFT_COUNT] = {
        {-30.0f, -60.0f, -69.0f}, {-33.0f, -60.0f, -73.0f}, {-33.0f, -62.0f, -72.0f}, {-33.0f, -57.0f, -68.0f},
        {-32.0f, -60.0f, -73.0f}, {-32.0f, -60.0f, -73.0f}, {-35.0f, -64.0f, -72.0f}, {-37.0f, -63.0f, -67.0f},
        {-32.0f, -59.0f, -69.0f}, {-31.0f, -58.0f, -72.0f},
    };
    const int32_t craft = MEM_B(SETUP_CRAFT, RACE_SETUP);
    if (craft >= 0 && craft < CRAFT_COUNT) aero_guest_store_vector(rdram, ctx->r29, MODEL_POSITION, k_positions[craft]);
    AeroVector shadow = aero_guest_load_vector(rdram, ctx->r29, MODEL_POSITION);
    shadow.y = (float)((double)shadow.y - 5.0);
    aero_guest_store_vector(rdram, ctx->r29, MODEL_SHADOW, shadow);
    draw_front_craft(rdram, ctx, frame, MEM_BU(0, RACE_ORDER), 0);
    draw_craft_model(rdram, ctx, frame, MEM_B(SETUP_CRAFT, RACE_SETUP), MODEL_POSITION, 1,
                     MEM_B(SETUP_COLOR, RACE_SETUP));
}

void aero_draw_result_craft(uint8_t* rdram, recomp_context* ctx) {
    const int with_winner = (uint8_t)ctx->r7 != 0;
    const CraftLists frame = open_craft_lists(rdram, ctx, MODEL_FRAME);
    for (int axis = 0; axis < 12; axis += 4) MEM_W(MODEL_ROTATION + axis, ctx->r29) = MEM_W(axis, CRAFT_ROTATION);
    store_model_camera(rdram, ctx, frame);
    if (with_winner) {
        draw_rear_craft(rdram, ctx, frame);
    } else {
        draw_front_craft(rdram, ctx, frame, MEM_B(SETUP_CRAFT, RACE_SETUP), MEM_B(SETUP_COLOR, RACE_SETUP));
    }
    aero_guest_emit(rdram, frame.lists[0], 0xED000020u, 0x004FC39Cu);
    close_craft_lists(rdram, ctx, frame);
}

void aero_draw_course_panel(uint8_t* rdram, recomp_context* ctx) {
    enum { MAP_ROWS = 112, MAP_STRIP = 56, MAP_TOP = 60 };
    static const AeroRegional k_map = RESULTS_ASSET(0x80356AD8u);
    static const AeroRegional k_names = RESULTS_ASSET(0x80358A60u);
    const gpr holder = ctx->r4;
    const uint16_t name = MEM_B(SETUP_COURSE, RACE_SETUP) * COURSE_NAME_WIDTH;
    AeroDisplayList list = begin_drawing(rdram, holder);
    aero_begin_tinted_tile(&list, SOLID_RENDER_MODE, k_plain_blend, 0xB4B4B4FFu);
    aero_gfx(&list, 0xBA000E02u, 0);
    for (int32_t row = 0; row < MAP_ROWS; row += MAP_STRIP) {
        aero_gfx_texture(&list, &(AeroTexture){TEXTURE_INTENSITY, 4, (uint32_t)aero_regional(k_map), TEXTURE_CLAMPED,
                                               144, 0, row, 143, row + MAP_STRIP - 1});
        aero_gfx_texture_rectangle(&list, 153, row + MAP_TOP, 285, row + MAP_TOP + MAP_STRIP, row * 32,
                                   STEP_ONE_TEXEL);
    }
    aero_gfx_texture(&list, &(AeroTexture){TEXTURE_INTENSITY, 4, (uint32_t)aero_regional(k_names), TEXTURE_CLAMPED,
                                           192, name, 0, name + COURSE_NAME_WIDTH - 1, 30});
    aero_gfx_texture_rectangle(&list, 200, 120, 237, 151, (uint32_t)name << 21, STEP_ONE_TEXEL);
    aero_gfx_pipe_sync(&list);
    end_drawing(list, holder);
}

void aero_draw_results_backdrop(uint8_t* rdram, recomp_context* ctx) {
    enum { WIDTH = 64, STRIP = 32, LEFT = 0x18, TOP = 8, BOTTOM = 197 };
    static const AeroRegional k_pixels = RESULTS_PICTURE(0x803B98E8u);
    const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, 0);
    aero_menu_call(rdram, ctx, BEGIN_INTENSITY_TILE, frame.holder, 0, 0);
    AeroDisplayList list = begin_drawing(rdram, frame.holder);
    for (int32_t column = 0; column < WIDTH; column += STRIP) {
        aero_gfx_texture(&list, &(AeroTexture){TEXTURE_INTENSITY, 8, (uint32_t)aero_regional(k_pixels),
                                               TEXTURE_CLAMPED, WIDTH, column, 0, column + STRIP - 1, 115});
        aero_gfx_texture_rectangle(&list, column + LEFT, TOP, column + LEFT + STRIP, BOTTOM, (uint32_t)column << 21,
                                   STEP_ONE_TEXEL);
    }
    aero_gfx_pipe_sync(&list);
    end_drawing(list, frame.holder);
    aero_close_list(rdram, ctx, frame);
}

void aero_draw_time_backdrop(uint8_t* rdram, recomp_context* ctx) {
    enum { ROWS = 62, STRIP = 31, TOP = 117 };
    static const AeroRegional k_pixels = RESULTS_PICTURE(0x803B73C8u);
    const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, 0);
    aero_menu_call(rdram, ctx, BEGIN_INTENSITY_TILE, frame.holder, 0, 0);
    AeroDisplayList list = begin_drawing(rdram, frame.holder);
    for (int32_t row = 0; row < ROWS; row += STRIP) {
        aero_gfx_texture(&list, &(AeroTexture){TEXTURE_INTENSITY, 8, (uint32_t)aero_regional(k_pixels),
                                               TEXTURE_CLAMPED, 88, 0, row, 87, row + STRIP - 1});
        aero_gfx_texture_rectangle(&list, 137, row + TOP, 223, row + TOP + STRIP, row * 32, STEP_ONE_TEXEL);
    }
    aero_gfx_pipe_sync(&list);
    end_drawing(list, frame.holder);
    aero_close_list(rdram, ctx, frame);
}

void aero_draw_place_backdrop(uint8_t* rdram, recomp_context* ctx) {
    enum { TEXTURE_WRAPPED = 0x00010200 };
    static const AeroRegional k_pixels = RESULTS_PICTURE(0x803BB5F0u);
    const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, 0);
    aero_menu_call(rdram, ctx, BEGIN_INTENSITY_TILE, frame.holder, 0, 0);
    AeroDisplayList list = begin_drawing(rdram, frame.holder);
    aero_gfx_texture(&list, &(AeroTexture){TEXTURE_INTENSITY, 8, (uint32_t)aero_regional(k_pixels), TEXTURE_WRAPPED,
                                           128, 0, 0, 127, 15});
    aero_gfx_texture_rectangle(&list, 169, 27, 293, 67, 0, STEP_ONE_TEXEL);
    end_drawing(list, frame.holder);
    aero_close_list(rdram, ctx, frame);
}

static int32_t player_row_top(uint8_t* rdram, int32_t missing) {
    for (int row = 0; row < RACER_ROWS; ++row) {
        if (aero_is_player_craft(rdram, MEM_BU(STANDING_CRAFT, ADD32(STANDINGS, row)))) return row * ROW_SPACING + 0x24;
    }
    return missing;
}

void aero_blink_player_row(uint8_t* rdram, recomp_context* ctx) {
    AeroSprite sprite = {128, 11, 128, 11, 0xA4, 0, RESULTS_ASSET(0x80365BE0u), RESULTS_ASSET(0x80365EA8u)};
    const AeroListFrame list = aero_open_list(rdram, ctx, ctx->r4, 8);
    if (MEM_BU(0, PLAYER_ROW_PHASE) < ROW_BLINK_SHOWN) {
        sprite.y = player_row_top(rdram, MEM_HU(UNSET_WORD, ctx->r29));
        aero_draw_sprite(rdram, ctx, DRAW_SPRITE, list.holder, &sprite);
    }
    aero_advance_phase(rdram, PLAYER_ROW_PHASE, ROW_BLINK_PERIOD);
    aero_close_list(rdram, ctx, list);
}

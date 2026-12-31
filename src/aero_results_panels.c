#include "aero_render_layout.h"
#include "aero_race_options.h"
#include "aero_results_screen.h"

enum {
    LEFT_COLUMN_X = 0x1C,
    RIGHT_COLUMN_X = 0x43,
    ROW_SPACING = 19,
    QUALIFY_ROW_LIMIT = 7,
    TEXT_OFFSET = -0x1C,
    NEXT_ROW = 1,
    FIRST_PLACE = 1,
    ROUND_DIGIT_WIDTH = 37,
    PLACE_PICTURE_SIZE = 0x18,
    UNSET_WORD = 0x30,
    REVEAL_LAST_FRAME = 0x1C,
    BANNER_PERIOD = 45,
    BANNER_STEP = 0x11,
    ROW_BLINK_PERIOD = 20,
    ROW_BLINK_SHOWN = 10,
};

static const AeroCombine k_textured_blend = {0x11FE23u, 0xFFFFF3F9u};
static const AeroCombine k_plain_blend = {0x11FE23u, 0xFFFFF7FBu};
static const AeroRegional k_race_time_format = TEXT_RACE_TIME_FORMAT;
static const AeroRegional k_winner_time_format = TEXT_WINNER_TIME_FORMAT;
static const AeroRegional k_player_time_format = TEXT_PLAYER_TIME_FORMAT;

void aero_begin_tinted_tile(AeroDisplayList* list, uint32_t render_mode, AeroCombine combine, uint32_t color) {
    aero_gfx_pipe_sync(list);
    aero_gfx(list, GFX_SET_CYCLE_TYPE, CYCLE_TYPE_ONE);
    aero_gfx(list, GFX_SET_RENDER_MODE, render_mode);
    aero_gfx(list, GFX_SET_COMBINE | combine.first, combine.second);
    aero_gfx(list, GFX_SET_PRIMITIVE_COLOR, color);
    aero_gfx_sample_bilinear(list);
}

void aero_choose_text_color(uint8_t* rdram, recomp_context* ctx, uint32_t red, uint32_t green, uint32_t blue) {
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_text_color), red, green, blue, 0xFF);
}

void aero_draw_text_at(uint8_t* rdram, recomp_context* ctx, gpr holder, int32_t x, int32_t y, gpr text, gpr font) {
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_set_text_position), x, y, ctx->r6);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_draw_text), holder, text, font);
}

float aero_jitter_text_row(float line, int row) {
    if (row == 0) return (float)((double)line + 0.03);
    if (row == 1 || row == 4 || row == 6) return (float)((double)line - 0.03);
    return line;
}

static void print_race_time(uint8_t* rdram, recomp_context* ctx, gpr text, gpr minutes, gpr format, gpr time) {
    enum { SECONDS = -4, MILLISECONDS = -8 };
    const gpr seconds = ADD32(minutes, SECONDS);
    const gpr milliseconds = ADD32(minutes, MILLISECONDS);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_split_race_time), minutes, seconds, milliseconds, time);
    MEM_W(STACK_ARGUMENT(4), ctx->r29) = POINTEE_W(milliseconds);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_format_text), text, format, POINTEE_W(minutes), POINTEE_W(seconds));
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
    return (AeroDisplayList){rdram, POINTEE_W(holder)};
}

static void end_drawing(AeroDisplayList list, gpr holder) {
    uint8_t* rdram = list.rdram;
    POINTEE_W(holder) = (int32_t)list.cursor;
}

void aero_draw_results_table_panel(uint8_t* rdram, recomp_context* ctx) {
    static const AeroRegional k_pixels = IMAGE_PANEL_SHADE;
    static const AeroRegional k_palette = PALETTE_PANEL_SHADE;
    const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, 0);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_begin_palette_tile), frame.holder, 0, 0);
    AeroDisplayList list = begin_drawing(rdram, frame.holder);
    aero_gfx_palette(&list, (uint32_t)aero_regional(k_palette));
    aero_gfx_texture(&list, &(AeroTexture){TEXTURE_PALETTE, 4, (uint32_t)aero_regional(k_pixels), TEXTURE_CLAMPED,
                                           16, 0, 0, 15, 15});
    aero_gfx_texture_rectangle(&list, 0, 8, 137, 197, 0, STEP_ONE_TEXEL);
    aero_gfx_pipe_sync(&list);
    end_drawing(list, frame.holder);
    aero_close_list(rdram, ctx, frame);
}

void aero_draw_best_lap_heading(uint8_t* rdram, recomp_context* ctx) {
    static const AeroSprite k_heading = {
        112, 11, 112, 11, 0xB6, 0x16, IMAGE_BEST_LAP_BOX, PALETTE_BEST_LAP_BOX};
    const AeroListFrame list = aero_open_list(rdram, ctx, ctx->r4, 0);
    aero_draw_sprite(rdram, ctx, AERO_ENTRY(aero_draw_menu_sprite), list.holder, &k_heading);
    aero_close_list(rdram, ctx, list);
}

static void draw_table_sprite(uint8_t* rdram, recomp_context* ctx, uint32_t draw, gpr holder, AeroSprite sprite,
                              gpr pixels, gpr palettes, int32_t index) {
    const uint32_t pixel_data = (uint32_t)POINTEE_W(ELEMENT_ADDRESS_W(pixels, index));
    const uint32_t palette = (uint32_t)POINTEE_W(ELEMENT_ADDRESS_W(palettes, index));
    sprite.pixels = (AeroRegional){pixel_data, pixel_data};
    sprite.palette = (AeroRegional){palette, palette};
    aero_draw_sprite(rdram, ctx, draw, holder, &sprite);
}

static void draw_place_label(uint8_t* rdram, recomp_context* ctx, gpr holder, int row, int32_t place) {
    const AeroSprite sprite = {32, 9, 32, 9, label_column(row), label_row(row), {0, 0}, {0, 0}};
    draw_table_sprite(rdram, ctx, AERO_ENTRY(aero_draw_blended_sprite), holder, sprite, PLACE_LABEL_PIXELS,
                      PLACE_LABEL_PALETTES, place);
}

void aero_draw_place_labels(uint8_t* rdram, recomp_context* ctx) {
    const AeroListFrame list = aero_open_list(rdram, ctx, ctx->r4, 0);
    for (int row = 0; row < RACER_COUNT; ++row) draw_place_label(rdram, ctx, list.holder, row, row);
    aero_close_list(rdram, ctx, list);
}

void aero_draw_rank_labels(uint8_t* rdram, recomp_context* ctx) {
    static const AeroSprite k_first = {
        32, 9, 32, 9, LEFT_COLUMN_X, 0x29, IMAGE_PLACE_1, PALETTE_PLACE_1};
    const AeroListFrame list = aero_open_list(rdram, ctx, ctx->r4, 0);
    aero_draw_sprite(rdram, ctx, AERO_ENTRY(aero_draw_blended_sprite), list.holder, &k_first);
    for (int row = 1; row < RACER_COUNT; ++row) {
        draw_place_label(rdram, ctx, list.holder, row, MEM_BU(STANDING_RANK, ADD32(CHAMPIONSHIP_STANDINGS, row)));
    }
    aero_close_list(rdram, ctx, list);
}

void aero_draw_craft_frames(uint8_t* rdram, recomp_context* ctx) {
    AeroSprite sprite = {48, 25, 38, 25, 0, 0, IMAGE_CRAFT_FRAME, PALETTE_CRAFT_FRAME};
    const AeroListFrame list = aero_open_list(rdram, ctx, ctx->r4, 0);
    for (int row = 0; row < RACER_COUNT; ++row) {
        sprite.x = row & 1 ? 0x58 : 0x30;
        sprite.y = staggered_row(0x23, 17, row);
        aero_draw_sprite(rdram, ctx, AERO_ENTRY(aero_draw_palette_tile), list.holder, &sprite);
    }
    aero_close_list(rdram, ctx, list);
}

static int is_below_cut(uint8_t* rdram, int row) {
    if (row >= QUALIFY_ROW_LIMIT) return 0;
    if (MEM_BU(STANDING_TOTAL + NEXT_ROW, ADD32(CHAMPIONSHIP_STANDINGS, row)) >= aero_course_qualify_points(rdram)) {
        return 0;
    }
    return aero_japan || GLOBAL_BU(FINAL_COURSE_REACHED) == 0;
}

void aero_draw_row_rules(uint8_t* rdram, recomp_context* ctx) {
    enum { RULE_COLOR = 0x7171718C, RULE_ALPHA = 0x8C, TOP = 0x2E, HEIGHT = 5, RIGHT = 293 };
    enum { SPILLED_S1 = -8 };
    static const AeroRegional k_pixels = IMAGE_ROW_RULE;
    const gpr holder = ctx->r4;
    const int championship = (uint8_t)ctx->r5 != 0;
    MEM_W(SPILLED_S1, ctx->r29) = (int32_t)ctx->r17;
    AeroDisplayList list = begin_drawing(rdram, holder);
    aero_begin_tinted_tile(&list, RENDER_BLENDED, k_textured_blend, RULE_COLOR);
    aero_gfx(&list, GFX_SET_TEXTURE_PALETTE_MODE, 0);
    aero_gfx_texture(&list, &(AeroTexture){TEXTURE_INTENSITY_ALPHA, 4, (uint32_t)aero_regional(k_pixels),
                                           TEXTURE_CLAMPED, 16, 0, 0, 15, 4});
    if (!aero_japan && MEM_B(SETUP_COURSE, RACE_SETUP) == aero_final_course(rdram)) GLOBAL_B(FINAL_COURSE_REACHED) = 1;
    if (championship) {
        aero_step_color_pulse(rdram, (ColorPulse){RULE_PHASE, RULE_RED, RULE_GREEN, -3, 11});
    }

    int below_cut = 0;
    for (int row = 0; row < RACER_COUNT; ++row) {
        uint32_t color = RULE_COLOR;
        if (championship && is_below_cut(rdram, row) && !below_cut) {
            color = aero_rgba(GLOBAL_BU(RULE_RED), GLOBAL_BU(RULE_GREEN), 0, RULE_ALPHA);
            below_cut = 1;
        }
        const int32_t top = TOP + row * ROW_SPACING;
        aero_gfx(&list, GFX_SET_PRIMITIVE_COLOR, color);
        aero_gfx_texture_rectangle(&list, row & 1 ? 0x80 : 0x58, top, RIGHT, top + HEIGHT, 0, STEP_ONE_TEXEL);
    }
    GLOBAL_B(RULES_BELOW_CUT) = (int8_t)below_cut;
    aero_gfx_pipe_sync(&list);
    if (championship) aero_advance_phase(rdram, RULE_PHASE, PULSE_PERIOD);
    end_drawing(list, holder);
}

static int revealed_rows(uint8_t frames) {
    if (frames >= REVEAL_LAST_FRAME) return RACER_COUNT;
    return frames < 7 ? 0 : (frames - 4) / 3;
}

void aero_reveal_craft_pictures(uint8_t* rdram, recomp_context* ctx) {
    const gpr order = ctx->r5;
    const int rows = revealed_rows(GLOBAL_BU(ROWS_REVEALED_FRAMES));
    const AeroListFrame list = aero_open_list(rdram, ctx, ctx->r4, 0);
    for (int row = 0; row < rows; ++row) {
        const AeroSprite sprite = {40, 25, 38, 25, row & 1 ? 0x55 : 0x2D, label_row(row) - 8, {0, 0}, {0, 0}};
        draw_table_sprite(rdram, ctx, AERO_ENTRY(aero_draw_palette_picture), list.holder, sprite, CRAFT_PIXELS,
                          CRAFT_PALETTES, POINTEE_BU(ADD32(order, row)));
    }
    aero_close_list(rdram, ctx, list);
    const uint8_t frames = GLOBAL_BU(ROWS_REVEALED_FRAMES);
    if (frames < REVEAL_LAST_FRAME) GLOBAL_B(ROWS_REVEALED_FRAMES) = frames + 1;
}

void aero_draw_player_marker(uint8_t* rdram, recomp_context* ctx) {
    AeroSprite sprite = {32, 10, 29, 10, 0x91, 0, IMAGE_PLAYER_ROW_ARROW, PALETTE_PLAYER_ROW_ARROW};
    const AeroListFrame list = aero_open_list(rdram, ctx, ctx->r4, 0);
    const uint8_t row = MEM_B(SETUP_START_POSITION, RACE_SETUP) - 1;
    sprite.y = POINTEE_H(ELEMENT_ADDRESS_H(MARKER_ROWS, row));
    aero_draw_sprite(rdram, ctx, AERO_ENTRY(aero_draw_palette_tile), list.holder, &sprite);
    aero_close_list(rdram, ctx, list);
}

void aero_draw_race_times(uint8_t* rdram, recomp_context* ctx) {
    enum { LEFT = 0xB2, PLAIN = 0xD0, LOCALS = 0x78, MINUTES = -0x20 };
    const AeroListFrame list = aero_open_list(rdram, ctx, ctx->r4, LOCALS);
    const gpr minutes = ADD32(list.holder, MINUTES);
    const gpr text = ADD32(list.holder, TEXT_OFFSET);
    aero_step_color_pulse(rdram, (ColorPulse){TIME_PHASE, TIME_RED, TIME_GREEN, 3, -11});
    float line = 1.25f;
    for (int row = 0; row < RACER_COUNT; ++row) {
        line = aero_jitter_text_row(line, row);
        if (row + 1 == MEM_B(SETUP_START_POSITION, RACE_SETUP)) {
            aero_choose_text_color(rdram, ctx, GLOBAL_BU(TIME_RED), GLOBAL_BU(TIME_GREEN), 0);
        } else {
            aero_choose_text_color(rdram, ctx, PLAIN, PLAIN, PLAIN);
        }
        const int32_t time = MEM_W(ORDER_TIMES, ELEMENT_ADDRESS_W(RACE_ORDER, row));
        if (time == TIME_MISSING) aero_menu_call(rdram, ctx, AERO_ENTRY(aero_format_text), text, MISSING_TIME_TEXT, 0);
        else print_race_time(rdram, ctx, text, minutes, aero_regional(k_race_time_format), time);
        aero_draw_text_at(rdram, ctx, list.holder, LEFT, (int32_t)((line + 1.0f) * 16.0f), text, FONT_NUMBER);
        line = (float)((double)line + 1.2);
    }
    aero_advance_phase(rdram, TIME_PHASE, PULSE_PERIOD);
    aero_close_list(rdram, ctx, list);
}

static int is_race_finished(uint8_t* rdram) {
    return MEM_BU(RESULT_LAPS, RACE_RESULT) < MEM_BU(RESULT_LAP, RACE_RESULT);
}

static int32_t reached_lap(int32_t race_laps, int32_t current_lap) {
    int32_t lap = (int8_t)race_laps;
    while (lap >= 0 && lap != current_lap) --lap;
    return lap;
}

static uint32_t estimate_from_best_lap(uint8_t* rdram, int32_t reached, int32_t race_laps) {
    uint32_t best = 1000000000u;
    for (int32_t lap = 1; lap < reached; ++lap) {
        const uint32_t time = (uint32_t)MEM_W(RESULT_LAP_TIMES, ELEMENT_ADDRESS_W(RACE_RESULT, lap));
        if (time < best) best = time;
    }
    return best * (uint32_t)race_laps;
}

static uint32_t unfinished_winner_time(uint8_t* rdram, recomp_context* ctx) {
    enum { SECOND_LAP = 2, LAP_DELAY = 1234567, WINNER_LEAD = 1000000 };
    if (MEM_B(RACE_WINNER, RACE_STATE) != RACE_WINNER_NONE) {
        return (uint32_t)MEM_W(RESULT_RIVAL_TOTAL_TIME, RACE_RESULT);
    }
    const int32_t race_laps = MEM_BU(RESULT_LAPS, RACE_RESULT);
    const int32_t reached = reached_lap(race_laps, MEM_BU(RESULT_LAP, RACE_RESULT));
    if (reached < SECOND_LAP) {
        const int32_t delay = (int32_t)aero_random(rdram) % LAP_DELAY;
        const int32_t course = MEM_B(SETUP_COURSE, RACE_SETUP);
        const uint32_t third_time = (uint32_t)POINTEE_W(ADD32(COURSE_THIRD_RACE_TIMES, course * COURSE_RECORD_SIZE));
        return aero_race_scale_to_length(rdram, third_time) + (uint32_t)delay;
    }
    if (MEM_BU(RESULT_RANK, RACE_RESULT) == FIRST_PLACE) {
        aero_estimate_finish_time(rdram, ctx);
        return (uint32_t)ctx->r2;
    }
    const uint32_t estimate = estimate_from_best_lap(rdram, reached, aero_race_full_laps(rdram, race_laps));
    return estimate - (uint32_t)((int32_t)aero_random(rdram) % WINNER_LEAD);
}

static int32_t winner_race_time(uint8_t* rdram, recomp_context* ctx) {
    if (is_race_finished(rdram)) {
        const int player_won = MEM_BU(RESULT_RANK, RACE_RESULT) == FIRST_PLACE;
        return MEM_W(player_won ? RESULT_TOTAL_TIME : RESULT_RIVAL_TOTAL_TIME, RACE_RESULT);
    }
    if (GLOBAL_W(SHOWN_TIME) == 0) GLOBAL_W(SHOWN_TIME) = (int32_t)unfinished_winner_time(rdram, ctx);
    return GLOBAL_W(SHOWN_TIME);
}

void aero_draw_winner_time(uint8_t* rdram, recomp_context* ctx) {
    enum { COLOR = -0x34, RECT = -0x3C, MINUTES = -0x24, LOCALS = 0x40, LEFT = 0xAC, TOP = 0x76 };
    const AeroListFrame list = aero_open_list(rdram, ctx, ctx->r4, LOCALS);
    const gpr color = ADD32(list.holder, COLOR);
    const gpr rect = ADD32(list.holder, RECT);
    const gpr text = ADD32(list.holder, TEXT_OFFSET);
    aero_store_color(rdram, color, 0xFF6308FFu);
    aero_store_rect(rdram, rect, (AeroRect){0x95, 0x77, 0x125, 0x80});
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_fill_rect), list.holder, color, rect);
    aero_draw_piece(rdram, ctx, aero_draw_time_backdrop, list.holder, 0);
    aero_choose_text_color(rdram, ctx, 0xFF, 0xFF, 0xFF);
    print_race_time(rdram, ctx, text, ADD32(list.holder, MINUTES), aero_regional(k_winner_time_format),
                    winner_race_time(rdram, ctx));
    aero_draw_text_at(rdram, ctx, list.holder, LEFT, TOP, text, FONT_NUMBER);
    aero_close_list(rdram, ctx, list);
}

void aero_draw_player_place(uint8_t* rdram, recomp_context* ctx) {
    const int championship = (uint8_t)ctx->r5 != 0;
    const AeroListFrame list = aero_open_list(rdram, ctx, ctx->r4, 8);
    uint16_t offset = MEM_HU(UNSET_WORD, ctx->r29);
    if (championship) {
        for (int row = 0; row < RACER_COUNT; ++row) {
            const gpr standing = ADD32(CHAMPIONSHIP_STANDINGS, row);
            if (!aero_is_player_craft(rdram, MEM_BU(STANDING_CRAFT, standing))) continue;
            offset = MEM_BU(STANDING_RANK, standing) * PLACE_PICTURE_SIZE;
        }
    } else {
        offset = (MEM_B(SETUP_START_POSITION, RACE_SETUP) - 1) * PLACE_PICTURE_SIZE;
    }
    MEM_W(STACK_ARGUMENT(4), ctx->r29) = offset + PLACE_PICTURE_SIZE;
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_draw_large_digits), list.holder, PLACE_PALETTE, PLACE_PIXELS, offset);
    aero_close_list(rdram, ctx, list);
}

static void step_banner_color(uint8_t* rdram) {
    const gpr channels[] = {BANNER_RED, BANNER_GREEN, BANNER_BLUE};
    const uint8_t phase = GLOBAL_BU(BANNER_PHASE);
    if (phase >= BANNER_PERIOD) return;
    const int falling = phase / PULSE_HALF;
    const int rising = (falling + 1) % 3;
    POINTEE_B(channels[falling]) = POINTEE_BU(channels[falling]) - BANNER_STEP;
    POINTEE_B(channels[rising]) = POINTEE_BU(channels[rising]) + BANNER_STEP;
}

void aero_draw_winner_glow(uint8_t* rdram, recomp_context* ctx) {
    static const AeroRegional k_pixels = IMAGE_WINNER_GLOW;
    const gpr holder = ctx->r4;
    AeroDisplayList list = begin_drawing(rdram, holder);
    step_banner_color(rdram);
    const uint32_t color = aero_rgba(GLOBAL_BU(BANNER_RED), GLOBAL_BU(BANNER_GREEN), GLOBAL_BU(BANNER_BLUE), 0xFF);
    aero_begin_tinted_tile(&list, RENDER_BLENDED, k_plain_blend, color);
    aero_gfx(&list, GFX_SET_TEXTURE_PALETTE_MODE, 0);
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
        frame.lists[i] = ELEMENT_ADDRESS_W(frame.caller_stack, -1 - i);
        POINTEE_W(frame.lists[i]) = POINTEE_W(frame.targets[i]);
    }
    return frame;
}

static void close_craft_lists(uint8_t* rdram, recomp_context* ctx, CraftLists frame) {
    for (int i = 0; i < 3; ++i) POINTEE_W(frame.targets[i]) = POINTEE_W(frame.lists[i]);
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
        48, 47, 35, 47, 0x92, 0x87, IMAGE_SKY_STEP_EMBLEM, PALETTE_SKY_STEP_EMBLEM};
    const CraftLists frame = open_craft_lists(rdram, ctx, 0x38);
    aero_draw_sprite(rdram, ctx, AERO_ENTRY(aero_draw_palette_tile), frame.lists[0], &k_label);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_draw_background), frame.lists[0],
                   ADD32(RESULTS_SPRITES, SPRITE_KANJI * SPRITE_SIZE), 0);
    draw_craft_models(rdram, ctx, frame, 0);
    close_craft_lists(rdram, ctx, frame);
}

void aero_draw_other_place_panel(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x68, TEXT = 0x40, MINUTES = 0x3C, LEFT = 0x91, TOP = 0xA1 };
    static const AeroSprite k_label = {
        112, 40, 112, 20, 0x8D, 0x8D, IMAGE_YOUR_MACHINE_LABEL, PALETTE_YOUR_MACHINE_LABEL};
    const CraftLists frame = open_craft_lists(rdram, ctx, FRAME);
    const gpr text = ADD32(ctx->r29, TEXT);
    aero_draw_sprite(rdram, ctx, AERO_ENTRY(aero_draw_menu_sprite), frame.lists[0], &k_label);
    aero_choose_text_color(rdram, ctx, 0xFF, 0xFF, 0xFF);
    if (is_race_finished(rdram)) {
        print_race_time(rdram, ctx, text, ADD32(ctx->r29, MINUTES), aero_regional(k_player_time_format),
                        MEM_W(RESULT_TOTAL_TIME, RACE_RESULT));
    } else {
        aero_menu_call(rdram, ctx, AERO_ENTRY(aero_format_text), text, UNFINISHED_TEXT, 0);
    }
    aero_draw_text_at(rdram, ctx, frame.lists[0], LEFT, TOP, text, FONT_PLACE);
    draw_craft_models(rdram, ctx, frame, 1);
    close_craft_lists(rdram, ctx, frame);
}

enum {
    MODEL_FRAME = 0x160,
    MODEL_ROTATION = 0x60,
    MODEL_SHADOW = 0x6C,
    MODEL_POSITION = 0x78,
    MODEL_FRONT = 0x84,
    MODEL_PERSPECTIVE_SCALE = 0x92,
    MODEL_PROJECTION = 0xD4,
    MODEL_ALPHA = 0x96,
};

static void store_model_camera(uint8_t* rdram, recomp_context* ctx, CraftLists frame) {
    enum { NEAR_PLANE = STACK_ARGUMENT(4), FAR_PLANE = STACK_ARGUMENT(5), SCALE = STACK_ARGUMENT(6) };
    const gpr locals = ctx->r29;
    const gpr projection = ADD32(locals, MODEL_PROJECTION);
    aero_guest_emit(rdram, frame.lists[0], GFX_PIPE_SYNC, 0);
    aero_guest_emit(rdram, frame.lists[0], GFX_SET_CYCLE_TYPE, CYCLE_TYPE_ONE);
    aero_guest_emit(rdram, frame.lists[0], GFX_SET_TEXTURE_PERSPECTIVE, TEXTURE_PERSPECTIVE_ON);
    aero_guest_emit(rdram, frame.lists[0], GFX_SET_VIEWPORT, (uint32_t)CRAFT_VIEWPORT);
    aero_emit_scissor(rdram, frame.lists[0], 130, 30, 299, 199);
    aero_guest_store_f32(rdram, locals, NEAR_PLANE, 5.0f);
    aero_guest_store_f32(rdram, locals, FAR_PLANE, 500.0f);
    aero_guest_store_f32(rdram, locals, SCALE, 3.0f);
    aero_guest_call(rdram, ctx, AERO_ENTRY(guPerspectiveF), projection, ADD32(locals, MODEL_PERSPECTIVE_SCALE),
                    aero_float_to_word(55.0f), aero_float_to_word(1.0f));
    const AeroMatrix view = aero_look_at_matrix((AeroVector){55.0f, 15.0f, 70.0f}, (AeroVector){0.0f, 0.0f, 0.0f},
                                                (AeroVector){0.0f, 1.0f, 0.0f});
    const AeroMatrix perspective = aero_guest_load_matrix(rdram, projection);
    const AeroMatrix combined = aero_multiply_matrix(&view, &perspective);
    const gpr matrix = POINTEE_W(frame.lists[1]);
    aero_store_fixed_matrix(rdram, matrix, &combined);
    aero_guest_emit(rdram, frame.lists[0], GFX_SET_PERSPECTIVE_SCALE, MEM_HU(MODEL_PERSPECTIVE_SCALE, locals));
    aero_guest_emit(rdram, frame.lists[0], GFX_LOAD_PROJECTION_MATRIX, (uint32_t)matrix);
    POINTEE_W(frame.lists[1]) = (int32_t)ADD32(matrix, MATRIX_SIZE);
}

static void draw_craft_model(uint8_t* rdram, recomp_context* ctx, CraftLists frame, int32_t craft, int32_t position,
                             int shadowed, int32_t paint) {
    const gpr locals = ctx->r29;
    MEM_W(DRAW_MODEL_POSITION, locals) = (int32_t)ADD32(locals, position);
    MEM_W(DRAW_MODEL_ROTATION, locals) = (int32_t)ADD32(locals, MODEL_ROTATION);
    MEM_W(DRAW_MODEL_SHADOW_POSITION, locals) = shadowed ? (int32_t)ADD32(locals, MODEL_SHADOW) : 0;
    MEM_W(DRAW_MODEL_FLAGS, locals) = 0;
    MEM_W(DRAW_MODEL_HAS_SHADOW, locals) = shadowed;
    MEM_W(DRAW_MODEL_PAINT, locals) = paint;
    MEM_W(DRAW_MODEL_ALPHA, locals) = MODEL_ALPHA;
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_draw_car_model), frame.lists[0], frame.lists[1], frame.lists[2], craft);
}

static void draw_front_craft(uint8_t* rdram, recomp_context* ctx, CraftLists frame, int32_t craft, int32_t paint) {
    static const AeroVector k_positions[CRAFT_COUNT] = {
        {0.0f, -1.0f, 4.0f}, {0.0f, 0.0f, 0.0f},  {0.0f, -2.0f, 4.0f}, {0.0f, 0.0f, 0.0f},  {0.0f, -1.0f, 0.0f},
        {0.0f, -2.0f, 5.0f}, {0.0f, -2.0f, 6.0f}, {0.0f, -2.0f, 8.0f}, {0.0f, -2.0f, 1.0f}, {0.0f, -1.0f, 4.0f},
    };
    if (craft >= 0 && craft < CRAFT_COUNT) aero_guest_store_vector(rdram, ctx->r29, MODEL_FRONT, k_positions[craft]);
    draw_craft_model(rdram, ctx, frame, craft, MODEL_FRONT, 0, paint);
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
    draw_front_craft(rdram, ctx, frame, GLOBAL_BU(RACE_ORDER), 0);
    draw_craft_model(rdram, ctx, frame, MEM_B(SETUP_CRAFT, RACE_SETUP), MODEL_POSITION, 1,
                     MEM_B(SETUP_PAINT, RACE_SETUP));
}

void aero_draw_result_craft(uint8_t* rdram, recomp_context* ctx) {
    const int with_winner = (uint8_t)ctx->r7 != 0;
    const CraftLists frame = open_craft_lists(rdram, ctx, MODEL_FRAME);
    for (int axis = 0; axis < VECTOR_SIZE; axis += 4)
        MEM_W(MODEL_ROTATION + axis, ctx->r29) = MEM_W(axis, RESULTS_CRAFT_ROTATION);
    store_model_camera(rdram, ctx, frame);
    if (with_winner) {
        draw_rear_craft(rdram, ctx, frame);
    } else {
        draw_front_craft(rdram, ctx, frame, MEM_B(SETUP_CRAFT, RACE_SETUP), MEM_B(SETUP_PAINT, RACE_SETUP));
    }
    aero_emit_scissor(rdram, frame.lists[0], 0, 8, 319, 231);
    close_craft_lists(rdram, ctx, frame);
}

void aero_draw_round_number(uint8_t* rdram, recomp_context* ctx) {
    enum { EMBLEM_ROWS = 112, EMBLEM_STRIP = 56, EMBLEM_TOP = 60 };
    static const AeroRegional k_emblem = IMAGE_ROUND_EMBLEM;
    static const AeroRegional k_digits = IMAGE_ROUND_DIGITS;
    const gpr holder = ctx->r4;
    const uint16_t digit = MEM_B(SETUP_COURSE, RACE_SETUP) * ROUND_DIGIT_WIDTH;
    AeroDisplayList list = begin_drawing(rdram, holder);
    aero_begin_tinted_tile(&list, RENDER_SOLID, k_plain_blend, 0xB4B4B4FFu);
    aero_gfx(&list, GFX_SET_TEXTURE_PALETTE_MODE, 0);
    for (int32_t row = 0; row < EMBLEM_ROWS; row += EMBLEM_STRIP) {
        aero_gfx_texture(&list, &(AeroTexture){TEXTURE_INTENSITY, 4, (uint32_t)aero_regional(k_emblem), TEXTURE_CLAMPED,
                                               144, 0, row, 143, row + EMBLEM_STRIP - 1});
        aero_gfx_texture_rectangle(&list, 153, row + EMBLEM_TOP, 285, row + EMBLEM_TOP + EMBLEM_STRIP, row * 32,
                                   STEP_ONE_TEXEL);
    }
    aero_gfx_texture(&list, &(AeroTexture){TEXTURE_INTENSITY, 4, (uint32_t)aero_regional(k_digits), TEXTURE_CLAMPED,
                                           192, digit, 0, digit + ROUND_DIGIT_WIDTH - 1, 30});
    aero_gfx_texture_rectangle(&list, 200, 120, 237, 151, (uint32_t)digit << 21, STEP_ONE_TEXEL);
    aero_gfx_pipe_sync(&list);
    end_drawing(list, holder);
}

void aero_draw_results_backdrop(uint8_t* rdram, recomp_context* ctx) {
    enum { WIDTH = 64, STRIP = 32, LEFT = 0x18, TOP = 8, BOTTOM = 197 };
    static const AeroRegional k_pixels = IMAGE_LEFT_EDGE_SHADE;
    const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, 0);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_begin_black_intensity_tile), frame.holder, 0, 0);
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
    static const AeroRegional k_pixels = IMAGE_STRIPED_SHADE;
    const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, 0);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_begin_black_intensity_tile), frame.holder, 0, 0);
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
    static const AeroRegional k_pixels = IMAGE_CENTER_GLOW_STRIP;
    const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, 0);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_begin_black_intensity_tile), frame.holder, 0, 0);
    AeroDisplayList list = begin_drawing(rdram, frame.holder);
    aero_gfx_texture(&list, &(AeroTexture){TEXTURE_INTENSITY, 8, (uint32_t)aero_regional(k_pixels), TEXTURE_WRAPPED,
                                           128, 0, 0, 127, 15});
    aero_gfx_texture_rectangle(&list, 169, 27, 293, 67, 0, STEP_ONE_TEXEL);
    end_drawing(list, frame.holder);
    aero_close_list(rdram, ctx, frame);
}

static int32_t player_row_top(uint8_t* rdram, int32_t missing) {
    for (int row = 0; row < RACER_COUNT; ++row) {
        if (aero_is_player_craft(rdram, MEM_BU(STANDING_CRAFT, ADD32(CHAMPIONSHIP_STANDINGS, row))))
            return row * ROW_SPACING + 0x24;
    }
    return missing;
}

void aero_blink_lose_banner(uint8_t* rdram, recomp_context* ctx) {
    AeroSprite sprite = {128, 11, 128, 11, 0xA4, 0, IMAGE_YOU_LOSE_BANNER, PALETTE_YOU_LOSE_BANNER};
    const AeroListFrame list = aero_open_list(rdram, ctx, ctx->r4, 8);
    if (GLOBAL_BU(PLAYER_ROW_PHASE) < ROW_BLINK_SHOWN) {
        sprite.y = player_row_top(rdram, MEM_HU(UNSET_WORD, ctx->r29));
        aero_draw_sprite(rdram, ctx, AERO_ENTRY(aero_draw_menu_sprite), list.holder, &sprite);
    }
    aero_advance_phase(rdram, PLAYER_ROW_PHASE, ROW_BLINK_PERIOD);
    aero_close_list(rdram, ctx, list);
}

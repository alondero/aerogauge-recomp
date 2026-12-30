#include "aero_record_page.h"
#include "aero_results_screen.h"

#define WINNER_COLOR         0xFFC800FFu
#define LOSER_COLOR          0x646464FFu
#define PLAIN_COLOR          0x969696FFu

enum {
    NO_WINNER = 0,
    FIRST_PLAYER_WON = 1,
};

typedef enum {
    VERSUS_SPRITE_GLPS_STRIP, VERSUS_SPRITE_MODE, VERSUS_SPRITE_BADGE = 3, VERSUS_SPRITE_PLAYER_1,
    VERSUS_SPRITE_PLAYER_2, VERSUS_SPRITE_FINAL_LAP_2, VERSUS_SPRITE_FINAL_LAP_1,
} VersusSprite;

typedef struct {
    int32_t current_lap, lap_times, total_time;
    float first_line;
    int32_t unused_top, total_top;
    TimeFormats lap, total;
} VersusColumn;

static void draw_player_panels(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    static const AeroRegional k_banner = IMAGE_VERSUS_BANNER;
    static const AeroRegional k_frame = IMAGE_FADING_SHADE;
    static const AeroRect k_banner_rects[] = {{41, 37, 134, 101}, {41, 133, 134, 197}};
    static const AeroRect k_frame_rects[] = {{37, 37, 133, 101}, {37, 133, 133, 197}};
    enum { UPSIDE_DOWN = 0xFA00, MIRRORED = 95 * 32 };
    const AeroListFrame frame = aero_open_list(rdram, ctx, holder, 0);
    AeroDisplayList list = aero_resume_list(rdram, frame);
    aero_gfx_begin_tinted(&list, RENDER_SOLID, 0x11FE23u, 0xFFFFF7FBu);
    aero_gfx_sample_untinted(&list);
    aero_gfx_load_picture(&list, TEXTURE_INTENSITY, 4, (uint32_t)aero_regional(k_banner), 96, 16);
    for (int player = 0; player < 2; ++player) {
        const uint8_t winner = MEM_BU(RESULT_RANK, RACE_RESULT);
        const int won = (winner == FIRST_PLAYER_WON) == (player == 0);
        const AeroRect area = k_banner_rects[player];
        aero_gfx_prim_color(&list, winner == NO_WINNER ? PLAIN_COLOR : won ? WINNER_COLOR : LOSER_COLOR);
        aero_gfx_texture_rectangle(&list, area.left, area.top, area.right, area.bottom, UPSIDE_DOWN, STEP_ONE_TEXEL);
    }
    POINTEE_W(frame.holder) = (int32_t)list.cursor;

    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_begin_black_intensity_tile), frame.holder, 0, 0);
    list = aero_resume_list(rdram, frame);
    aero_gfx_load_picture(&list, TEXTURE_INTENSITY, 8, (uint32_t)aero_regional(k_frame), 96, 42);
    for (int player = 0; player < 2; ++player) {
        const AeroRect area = k_frame_rects[player];
        aero_gfx_texture_rectangle(&list, area.left, area.top, area.right, area.bottom, (uint32_t)MIRRORED << 16,
                                   STEP_MIRRORED);
    }
    aero_gfx_pipe_sync(&list);
    aero_finish_list(ctx, list, frame);
}

void aero_draw_versus_panels(uint8_t* rdram, recomp_context* ctx) {
    draw_player_panels(rdram, ctx, ctx->r4);
}

static void draw_row_labels(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    enum { LEFT = 142, RIGHT = 174, HEIGHT = 9, SPACING = 12 };
    static const int32_t k_first_tops[] = {38, 134};
    static const AeroRegional k_total = IMAGE_TOTAL_TIME_LABEL;
    static const AeroRect k_total_rects[] = {{87, 103, 167, 113}, {87, 199, 167, 209}};
    const AeroListFrame frame = aero_open_list(rdram, ctx, holder, 0);
    AeroDisplayList list;
    for (int player = 0; player < 2; ++player) {
        for (int row = 0; row < LAP_ROWS; ++row) {
            const uint32_t pixels = (uint32_t)ELEMENT_W(ROW_NUMBER_PICTURES, row);
            const int32_t top = k_first_tops[player] + row * SPACING;
            aero_menu_call(rdram, ctx, AERO_ENTRY(aero_begin_blended_intensity_tile), frame.holder, ROW_NUMBER_COLOR,
                           0);
            list = aero_resume_list(rdram, frame);
            aero_gfx_load_picture(&list, TEXTURE_INTENSITY_ALPHA, 8, pixels, 32, HEIGHT);
            aero_gfx_texture_rectangle(&list, LEFT, top, RIGHT, top + HEIGHT, 0, STEP_ONE_TEXEL);
            POINTEE_W(frame.holder) = (int32_t)list.cursor;
        }
    }
    for (int player = 0; player < 2; ++player) {
        aero_menu_call(rdram, ctx, AERO_ENTRY(aero_begin_blended_intensity_tile), frame.holder, ROW_NUMBER_COLOR, 0);
        list = aero_resume_list(rdram, frame);
        aero_gfx_load_picture(&list, TEXTURE_INTENSITY_ALPHA, 8, (uint32_t)aero_regional(k_total), 80, 10);
        aero_gfx_unit_rectangle(&list, k_total_rects[player]);
        POINTEE_W(frame.holder) = (int32_t)list.cursor;
    }
    aero_close_list(rdram, ctx, frame);
}

void aero_draw_versus_row_labels(uint8_t* rdram, recomp_context* ctx) {
    draw_row_labels(rdram, ctx, ctx->r4);
}

static void draw_column_times(uint8_t* rdram, recomp_context* ctx, gpr holder, gpr locals,
                              const VersusColumn* column) {
    enum { LEFT = 0xB4, LONG_LEFT = 0xA4, UNUSED_SPACING = 12 };
    float line = column->first_line;
    for (int lap = 1; lap <= LAP_ROWS; ++lap) {
        if (MEM_BU(RESULT_LAPS, RACE_RESULT) < lap) {
            aero_draw_unused_lap(rdram, ctx, holder, VERSUS_RESULTS_UNUSED_LAP_COLOR,
                                 column->unused_top + (lap - 1) * UNUSED_SPACING);
        } else {
            if (lap < MEM_BU(column->current_lap, RACE_RESULT)) {
                aero_format_record_time(rdram, ctx, locals, column->lap.time,
                                        MEM_W(column->lap_times, ELEMENT_ADDRESS_W(RACE_RESULT, lap)));
            } else {
                aero_format_missing_time(rdram, ctx, locals, column->lap.missing);
            }
            aero_draw_record_text(rdram, ctx, holder, LEFT, (int32_t)((line + 1.0f) * 16.0f),
                                  ADD32(locals, TIME_TEXT));
        }
        line = (float)((double)line + 0.75);
    }

    if (MEM_BU(RESULT_LAPS, RACE_RESULT) >= MEM_BU(column->current_lap, RACE_RESULT)) {
        aero_draw_record_text(rdram, ctx, holder, LONG_LEFT, column->total_top, aero_regional(column->total.missing));
        return;
    }
    aero_format_record_time(rdram, ctx, locals, column->total.time, MEM_W(column->total_time, RACE_RESULT));
    const int fits = (uint32_t)MEM_W(column->total_time, RACE_RESULT) < TEN_MINUTES;
    aero_draw_record_text(rdram, ctx, holder, fits ? LEFT : LONG_LEFT, column->total_top, ADD32(locals, TIME_TEXT));
}

static void draw_times(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    static const VersusColumn k_players[] = {
        {RESULT_LAP, RESULT_LAP_TIMES, RESULT_TOTAL_TIME, 1.25f, 0x29, 0x66,
         {TEXT_VERSUS_LAP_1_FORMAT, TEXT_VERSUS_LAP_1_MISSING},
         {TEXT_VERSUS_TOTAL_1_FORMAT, TEXT_VERSUS_TOTAL_1_MISSING}},
        {RESULT_RIVAL_LAP, RESULT_RIVAL_LAP_TIMES, RESULT_RIVAL_TOTAL_TIME, 7.25f, 0x89, 0xC6,
         {TEXT_VERSUS_LAP_2_FORMAT, TEXT_VERSUS_LAP_2_MISSING},
         {TEXT_VERSUS_TOTAL_2_FORMAT, TEXT_VERSUS_TOTAL_2_MISSING}},
    };
    enum { STACK_LOCALS = 0x70 };
    const AeroListFrame list = aero_open_list(rdram, ctx, holder, STACK_LOCALS);
    const gpr locals = ADD32(list.holder, -TIME_LOCALS);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_text_color), 0xFF, 0xFF, 0xFF, 0xFF);
    for (int player = 0; player < 2; ++player) {
        draw_column_times(rdram, ctx, list.holder, locals, &k_players[player]);
    }
    aero_close_list(rdram, ctx, list);
}

void aero_draw_versus_times(uint8_t* rdram, recomp_context* ctx) {
    draw_times(rdram, ctx, ctx->r4);
}

void aero_draw_unused_versus_lap(uint8_t* rdram, recomp_context* ctx) {
    aero_draw_unused_lap(rdram, ctx, ctx->r4, VERSUS_RESULTS_UNUSED_LAP_COLOR, (uint16_t)ctx->r5);
}

static void draw_pulsing_heading(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    static const AeroRegional k_pixels = IMAGE_PUSH_ANY_BUTTON_SMALL;
    const AeroListFrame frame = aero_open_list(rdram, ctx, holder, 0);
    aero_step_color_pulse(rdram, (ColorPulse){HEADING_PHASE, HEADING_COLOR, ADD32(HEADING_COLOR, COLOR_GREEN), 3, -11});
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_begin_solid_intensity_tile), frame.holder, HEADING_COLOR, 0);
    AeroDisplayList list = aero_resume_list(rdram, frame);
    aero_gfx_load_picture(&list, TEXTURE_INTENSITY, 4, (uint32_t)aero_regional(k_pixels), 128, 10);
    aero_gfx_unit_rectangle(&list, (AeroRect){103, 117, 217, 127});
    aero_gfx_pipe_sync(&list);
    aero_advance_phase(rdram, HEADING_PHASE, PULSE_PERIOD);
    aero_finish_list(ctx, list, frame);
}

void aero_draw_versus_heading(uint8_t* rdram, recomp_context* ctx) {
    draw_pulsing_heading(rdram, ctx, ctx->r4);
}

static void draw_outcome_labels(uint8_t* rdram, gpr holder) {
    static const struct { uint32_t color; AeroRegional pixels; int32_t height; } k_labels[] = {
        {WINNER_COLOR, IMAGE_WIN_LABEL, 21},
        {PLAIN_COLOR, IMAGE_LOSE_LABEL, 22},
    };
    static const AeroRect k_places[] = {{25, 34, 84, 55}, {25, 129, 87, 151}};
    AeroDisplayList list = {rdram, POINTEE_W(holder)};
    aero_gfx_begin_tinted(&list, RENDER_BLENDED, 0x11FE23u, 0xFFFFF3F9u);
    aero_gfx_prim_color(&list, k_labels[0].color);
    aero_gfx_sample_untinted(&list);
    for (int label = 0; label < 2; ++label) {
        const int beside_first = (MEM_BU(RESULT_RANK, RACE_RESULT) == FIRST_PLAYER_WON) == (label == 0);
        if (label != 0) aero_gfx_prim_color(&list, k_labels[label].color);
        aero_gfx_load_picture(&list, TEXTURE_INTENSITY_ALPHA, 8, (uint32_t)aero_regional(k_labels[label].pixels), 64,
                              k_labels[label].height);
        aero_gfx_unit_rectangle(&list, k_places[!beside_first]);
    }
    aero_gfx_pipe_sync(&list);
    POINTEE_W(holder) = (int32_t)list.cursor;
}

void aero_draw_versus_outcome(uint8_t* rdram, recomp_context* ctx) {
    draw_outcome_labels(rdram, ctx->r4);
}

static void place_sprite(uint8_t* rdram, VersusSprite slot, const AeroSprite* sprite) {
    aero_store_sprite(rdram, aero_sprite_slot(VERSUS_SPRITES, slot), sprite);
}

static void layout_versus_results(uint8_t* rdram) {
    static const struct { VersusSprite slot; AeroSprite sprite; } k_fixed[] = {
        {VERSUS_SPRITE_GLPS_STRIP, {96, 4, 96, 4, 46, 22, IMAGE_GLPS_STRIP, PALETTE_GLPS_STRIP}},
        {VERSUS_SPRITE_MODE, {80, 6, 80, 6, 191, 22, IMAGE_VERSUS_MODE_LABEL, PALETTE_VERSUS_MODE_LABEL}},
        {VERSUS_SPRITE_BADGE, {32, 21, 32, 21, 40, 198, IMAGE_GLPS_BADGE, PALETTE_GLPS_BADGE}},
        {VERSUS_SPRITE_PLAYER_1, {48, 18, 44, 18, 29, 56, IMAGE_SIDE_1_LABEL, PALETTE_SIDE_1_LABEL}},
        {VERSUS_SPRITE_PLAYER_2, {48, 18, 44, 18, 29, 152, IMAGE_SIDE_2_LABEL, PALETTE_SIDE_2_LABEL}},
    };
    static const struct { uint8_t laps; int16_t y; } k_lap_rows[] = {{2, 53}, {3, 65}, {5, 89}};
    enum { PLAYER_SPACING = 96 };
    for (int i = 0; i < MENU_LENGTH(k_fixed); ++i) place_sprite(rdram, k_fixed[i].slot, &k_fixed[i].sprite);
    for (int i = 0; i < MENU_LENGTH(k_lap_rows); ++i) {
        if (MEM_BU(RESULT_LAPS, RACE_RESULT) != k_lap_rows[i].laps) continue;
        AeroSprite sprite = {64, 6, 64, 6, 87, k_lap_rows[i].y, IMAGE_FINAL_LAP_LABEL, PALETTE_FINAL_LAP_LABEL};
        place_sprite(rdram, VERSUS_SPRITE_FINAL_LAP_1, &sprite);
        sprite.y += PLAYER_SPACING;
        place_sprite(rdram, VERSUS_SPRITE_FINAL_LAP_2, &sprite);
    }
}

void aero_layout_versus_results(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    layout_versus_results(rdram);
}

static void draw_placed_sprite(uint8_t* rdram, recomp_context* ctx, uint32_t draw, gpr holder, VersusSprite slot) {
    aero_menu_call(rdram, ctx, draw, holder, aero_sprite_slot(VERSUS_SPRITES, slot), 0);
}

void aero_draw_versus_results(uint8_t* rdram, recomp_context* ctx) {
    const AeroListFrame list = aero_open_list(rdram, ctx, ctx->r4, 0);
    layout_versus_results(rdram);
    draw_player_panels(rdram, ctx, list.holder);
    draw_placed_sprite(rdram, ctx, AERO_ENTRY(aero_draw_menu_sprite), list.holder, VERSUS_SPRITE_GLPS_STRIP);
    draw_placed_sprite(rdram, ctx, AERO_ENTRY(aero_draw_menu_sprite), list.holder, VERSUS_SPRITE_MODE);
    draw_placed_sprite(rdram, ctx, AERO_ENTRY(aero_draw_menu_sprite), list.holder, VERSUS_SPRITE_BADGE);
    draw_placed_sprite(rdram, ctx, AERO_ENTRY(aero_draw_palette_tile), list.holder, VERSUS_SPRITE_PLAYER_1);
    draw_placed_sprite(rdram, ctx, AERO_ENTRY(aero_draw_palette_tile), list.holder, VERSUS_SPRITE_PLAYER_2);
    draw_row_labels(rdram, ctx, list.holder);
    draw_placed_sprite(rdram, ctx, AERO_ENTRY(aero_draw_blended_sprite), list.holder, VERSUS_SPRITE_FINAL_LAP_1);
    draw_placed_sprite(rdram, ctx, AERO_ENTRY(aero_draw_blended_sprite), list.holder, VERSUS_SPRITE_FINAL_LAP_2);
    if (MEM_BU(RESULT_RANK, RACE_RESULT) != NO_WINNER) draw_outcome_labels(rdram, list.holder);
    ctx->r4 = list.holder;
    aero_draw_corner_marks(rdram, ctx);
    draw_times(rdram, ctx, list.holder);
    draw_pulsing_heading(rdram, ctx, list.holder);
    aero_close_list(rdram, ctx, list);
}

#include "aero_record_page.h"
#include "aero_results_screen.h"

#define ROW_NUMBER_PIXELS    AERO_GUEST(0x8008EDB0u, 0x8008CD10u)
#define ROW_NUMBER_COLOR     AERO_GUEST(0x8008EE30u, 0x8008CD90u)
#define UNUSED_LAP_COLOR     AERO_GUEST(0x8008EE34u, 0x8008CD94u)
#define HEADING_PHASE        AERO_GUEST(0x8008EE38u, 0x8008CD98u)
#define HEADING_COLOR        AERO_GUEST(0x8008EE3Cu, 0x8008CD9Cu)
#define VERSUS_SPRITES       AERO_GUEST(0x8019E400u, 0x8019B400u)

#define SET_TEXT_COLOR       AERO_ADDR(0x8001F75Cu, 0x80020014u)

#define WINNER_COLOR         0xFFC800FFu
#define LOSER_COLOR          0x646464FFu
#define DRAW_COLOR           0x969696FFu

enum {
    RESULT_LAP_2 = 0x02,
    RESULT_LAP_TIMES_2 = 0x20,
    RESULT_TOTAL_TIME_2 = 0x40,

    NO_WINNER = 0,
    FIRST_PLAYER_WON = 1,
};

typedef enum {
    VERSUS_SPRITE_FRAME, VERSUS_SPRITE_HEADING, VERSUS_SPRITE_BUTTON = 3, VERSUS_SPRITE_PLAYER_1,
    VERSUS_SPRITE_PLAYER_2, VERSUS_SPRITE_LAPS_2, VERSUS_SPRITE_LAPS_1,
} VersusSprite;

typedef struct {
    int32_t current_lap, lap_times, total_time;
    float first_line;
    int32_t unused_top, total_top;
    TimeFormats lap, total;
} VersusColumn;

static void draw_player_panels(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    static const AeroRegional k_banner = {0x803567D0u, 0x8034EA80u};
    static const AeroRegional k_frame = ASSET_8260(0x803B8920u);
    static const AeroRect k_banner_rects[] = {{41, 37, 134, 101}, {41, 133, 134, 197}};
    static const AeroRect k_frame_rects[] = {{37, 37, 133, 101}, {37, 133, 133, 197}};
    enum { UPSIDE_DOWN = 0xFA00, MIRRORED = 95 * 32 };
    const AeroListFrame frame = aero_open_list(rdram, ctx, holder, 0);
    AeroDisplayList list = aero_resume_list(rdram, frame);
    aero_gfx_begin_tinted(&list, RENDER_SOLID, 0x11FE23u, 0xFFFFF7FBu);
    aero_gfx_sample_untinted(&list);
    aero_gfx_load_picture(&list, TEXTURE_INTENSITY, 4, (uint32_t)aero_regional(k_banner), 96, 16);
    for (int player = 0; player < 2; ++player) {
        const uint8_t winner = MEM_BU(RESULT_PLACE, RACE_RESULT);
        const int won = (winner == FIRST_PLAYER_WON) == (player == 0);
        const AeroRect area = k_banner_rects[player];
        aero_gfx_prim_color(&list, winner == NO_WINNER ? DRAW_COLOR : won ? WINNER_COLOR : LOSER_COLOR);
        aero_gfx_texture_rectangle(&list, area.left, area.top, area.right, area.bottom, UPSIDE_DOWN, STEP_ONE_TEXEL);
    }
    MEM_W(0, frame.holder) = (int32_t)list.cursor;

    aero_menu_call(rdram, ctx, BEGIN_INTENSITY_TILE, frame.holder, 0, 0);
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
    static const AeroRegional k_total = ASSET_7D50(0x8035CAF8u);
    static const AeroRect k_total_rects[] = {{87, 103, 167, 113}, {87, 199, 167, 209}};
    const AeroListFrame frame = aero_open_list(rdram, ctx, holder, 0);
    AeroDisplayList list;
    for (int player = 0; player < 2; ++player) {
        for (int row = 0; row < LAP_ROWS; ++row) {
            const uint32_t pixels = (uint32_t)MEM_W(0, ADD32(ROW_NUMBER_PIXELS, row * 4));
            const int32_t top = k_first_tops[player] + row * SPACING;
            aero_menu_call(rdram, ctx, BEGIN_BLENDED_TINTED_TILE, frame.holder, ROW_NUMBER_COLOR, 0);
            list = aero_resume_list(rdram, frame);
            aero_gfx_load_picture(&list, TEXTURE_INTENSITY_ALPHA, 8, pixels, 32, HEIGHT);
            aero_gfx_texture_rectangle(&list, LEFT, top, RIGHT, top + HEIGHT, 0, STEP_ONE_TEXEL);
            MEM_W(0, frame.holder) = (int32_t)list.cursor;
        }
    }
    for (int player = 0; player < 2; ++player) {
        aero_menu_call(rdram, ctx, BEGIN_BLENDED_TINTED_TILE, frame.holder, ROW_NUMBER_COLOR, 0);
        list = aero_resume_list(rdram, frame);
        aero_gfx_load_picture(&list, TEXTURE_INTENSITY_ALPHA, 8, (uint32_t)aero_regional(k_total), 80, 10);
        aero_gfx_unit_rectangle(&list, k_total_rects[player]);
        MEM_W(0, frame.holder) = (int32_t)list.cursor;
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
        if (MEM_BU(RESULT_RACE_LAPS, RACE_RESULT) < lap) {
            aero_draw_unused_lap(rdram, ctx, holder, UNUSED_LAP_COLOR,
                                 column->unused_top + (lap - 1) * UNUSED_SPACING);
        } else {
            if (lap < MEM_BU(column->current_lap, RACE_RESULT)) {
                aero_format_record_time(rdram, ctx, locals, column->lap.time,
                                        MEM_W(column->lap_times, ADD32(RACE_RESULT, lap * 4)));
            } else {
                aero_format_missing_time(rdram, ctx, locals, column->lap.missing);
            }
            aero_draw_record_text(rdram, ctx, holder, LEFT, (int32_t)((line + 1.0f) * 16.0f),
                                  ADD32(locals, TIME_TEXT));
        }
        line = (float)((double)line + 0.75);
    }

    if (MEM_BU(RESULT_RACE_LAPS, RACE_RESULT) >= MEM_BU(column->current_lap, RACE_RESULT)) {
        aero_draw_record_text(rdram, ctx, holder, LONG_LEFT, column->total_top, aero_regional(column->total.missing));
        return;
    }
    aero_format_record_time(rdram, ctx, locals, column->total.time, MEM_W(column->total_time, RACE_RESULT));
    const int fits = (uint32_t)MEM_W(column->total_time, RACE_RESULT) < TEN_MINUTES;
    aero_draw_record_text(rdram, ctx, holder, fits ? LEFT : LONG_LEFT, column->total_top, ADD32(locals, TIME_TEXT));
}

static void draw_times(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    static const VersusColumn k_players[] = {
        {RESULT_CURRENT_LAP, RESULT_LAP_TIMES, RESULT_TOTAL_TIME, 1.25f, 0x29, 0x66,
         {{0x800975C0u, 0x80094E30u}, {0x800975D0u, 0x80094E40u}},
         {{0x800975DCu, 0x80094E4Cu}, {0x800975ECu, 0x80094E5Cu}}},
        {RESULT_LAP_2, RESULT_LAP_TIMES_2, RESULT_TOTAL_TIME_2, 7.25f, 0x89, 0xC6,
         {{0x800975F8u, 0x80094E68u}, {0x80097608u, 0x80094E78u}},
         {{0x80097614u, 0x80094E84u}, {0x80097624u, 0x80094E94u}}},
    };
    enum { STACK_LOCALS = 0x70 };
    const AeroListFrame list = aero_open_list(rdram, ctx, holder, STACK_LOCALS);
    const gpr locals = ADD32(list.holder, -TIME_LOCALS);
    aero_guest_call(rdram, ctx, SET_TEXT_COLOR, 0xFF, 0xFF, 0xFF, 0xFF);
    for (int player = 0; player < 2; ++player) {
        draw_column_times(rdram, ctx, list.holder, locals, &k_players[player]);
    }
    aero_close_list(rdram, ctx, list);
}

void aero_draw_versus_times(uint8_t* rdram, recomp_context* ctx) {
    draw_times(rdram, ctx, ctx->r4);
}

void aero_draw_unused_versus_lap(uint8_t* rdram, recomp_context* ctx) {
    aero_draw_unused_lap(rdram, ctx, ctx->r4, UNUSED_LAP_COLOR, (uint16_t)ctx->r5);
}

static void draw_pulsing_heading(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    static const AeroRegional k_pixels = {0x80356548u, 0x8034E7F8u};
    const AeroListFrame frame = aero_open_list(rdram, ctx, holder, 0);
    aero_step_color_pulse(rdram, (ColorPulse){HEADING_PHASE, HEADING_COLOR, ADD32(HEADING_COLOR, 1), 3, -11});
    aero_menu_call(rdram, ctx, BEGIN_SOLID_TINTED_TILE, frame.holder, HEADING_COLOR, 0);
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
        {WINNER_COLOR, ASSET_7D50(0x8035CE20u), 21},
        {DRAW_COLOR, ASSET_7D50(0x8035C570u), 22},
    };
    static const AeroRect k_places[] = {{25, 34, 84, 55}, {25, 129, 87, 151}};
    AeroDisplayList list = {rdram, MEM_W(0, holder)};
    aero_gfx_begin_tinted(&list, RENDER_BLENDED, 0x11FE23u, 0xFFFFF3F9u);
    aero_gfx_prim_color(&list, k_labels[0].color);
    aero_gfx_sample_untinted(&list);
    for (int label = 0; label < 2; ++label) {
        const int beside_first = (MEM_BU(RESULT_PLACE, RACE_RESULT) == FIRST_PLAYER_WON) == (label == 0);
        if (label != 0) aero_gfx_prim_color(&list, k_labels[label].color);
        aero_gfx_load_picture(&list, TEXTURE_INTENSITY_ALPHA, 8, (uint32_t)aero_regional(k_labels[label].pixels), 64,
                              k_labels[label].height);
        aero_gfx_unit_rectangle(&list, k_places[!beside_first]);
    }
    aero_gfx_pipe_sync(&list);
    MEM_W(0, holder) = (int32_t)list.cursor;
}

void aero_draw_versus_outcome(uint8_t* rdram, recomp_context* ctx) {
    draw_outcome_labels(rdram, ctx->r4);
}

static void place_sprite(uint8_t* rdram, VersusSprite slot, const AeroSprite* sprite) {
    aero_store_sprite(rdram, aero_sprite_slot(VERSUS_SPRITES, slot), sprite);
}

static void layout_versus_results(uint8_t* rdram) {
    static const struct { VersusSprite slot; AeroSprite sprite; } k_fixed[] = {
        {VERSUS_SPRITE_FRAME, {96, 4, 96, 4, 46, 22, ASSET_7D50(0x80360268u), ASSET_7D50(0x80360330u)}},
        {VERSUS_SPRITE_HEADING, {80, 6, 80, 6, 191, 22, ASSET_7D50(0x80364CA8u), ASSET_7D50(0x80364DA0u)}},
        {VERSUS_SPRITE_BUTTON, {32, 21, 32, 21, 40, 198, ASSET_8280(0x803960D0u), ASSET_8280(0x80396228u)}},
        {VERSUS_SPRITE_PLAYER_1, {48, 18, 44, 18, 29, 56, ASSET_8260(0x803A0AD0u), ASSET_8260(0x803A0C88u)}},
        {VERSUS_SPRITE_PLAYER_2, {48, 18, 44, 18, 29, 152, ASSET_8260(0x803A0CB0u), ASSET_8260(0x803A0E68u)}},
    };
    static const struct { uint8_t laps; int16_t y; } k_lap_rows[] = {{2, 53}, {3, 65}, {5, 89}};
    enum { PLAYER_SPACING = 96 };
    for (int i = 0; i < MENU_LENGTH(k_fixed); ++i) place_sprite(rdram, k_fixed[i].slot, &k_fixed[i].sprite);
    for (int i = 0; i < MENU_LENGTH(k_lap_rows); ++i) {
        if (MEM_BU(RESULT_RACE_LAPS, RACE_RESULT) != k_lap_rows[i].laps) continue;
        AeroSprite sprite = {64, 6, 64, 6, 87, k_lap_rows[i].y, ASSET_7D50(0x803609C8u), ASSET_7D50(0x80360A90u)};
        place_sprite(rdram, VERSUS_SPRITE_LAPS_1, &sprite);
        sprite.y += PLAYER_SPACING;
        place_sprite(rdram, VERSUS_SPRITE_LAPS_2, &sprite);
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
    draw_placed_sprite(rdram, ctx, DRAW_SPRITE, list.holder, VERSUS_SPRITE_FRAME);
    draw_placed_sprite(rdram, ctx, DRAW_SPRITE, list.holder, VERSUS_SPRITE_HEADING);
    draw_placed_sprite(rdram, ctx, DRAW_SPRITE, list.holder, VERSUS_SPRITE_BUTTON);
    draw_placed_sprite(rdram, ctx, DRAW_TILE, list.holder, VERSUS_SPRITE_PLAYER_1);
    draw_placed_sprite(rdram, ctx, DRAW_TILE, list.holder, VERSUS_SPRITE_PLAYER_2);
    draw_row_labels(rdram, ctx, list.holder);
    draw_placed_sprite(rdram, ctx, DRAW_BLENDED_SPRITE, list.holder, VERSUS_SPRITE_LAPS_1);
    draw_placed_sprite(rdram, ctx, DRAW_BLENDED_SPRITE, list.holder, VERSUS_SPRITE_LAPS_2);
    if (MEM_BU(RESULT_PLACE, RACE_RESULT) != NO_WINNER) draw_outcome_labels(rdram, list.holder);
    ctx->r4 = list.holder;
    aero_draw_corner_marks(rdram, ctx);
    draw_times(rdram, ctx, list.holder);
    draw_pulsing_heading(rdram, ctx, list.holder);
    aero_close_list(rdram, ctx, list);
}

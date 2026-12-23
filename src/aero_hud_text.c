#include "aero_guest_math.h"
#include "aero_hud_draw.h"
#include "aero_race.h"

#define TEXT_X         AERO_GUEST(0x8008C8DCu, 0x8008C47Cu)
#define TEXT_Y         AERO_GUEST(0x8008C8E0u, 0x8008C480u)
#define TEXT_COLOR     AERO_GUEST(0x8008C8E4u, 0x8008C484u)
#define TEXT_FIELD_18  AERO_GUEST(0x8008C8F4u, 0x8008C494u)
#define TEXT_FIELD_1C  AERO_GUEST(0x8008C8F8u, 0x8008C498u)
#define TEXT_STEP_X    AERO_GUEST(0x8008C900u, 0x8008C4A0u)
#define TEXT_STEP_Y    AERO_GUEST(0x8008C908u, 0x8008C4A8u)
#define TEXT_ADVANCE   AERO_GUEST(0x8008C910u, 0x8008C4B0u)

#define PAUSE_SELECTION AERO_GUEST(0x8016C2A8u, 0x801692C8u)
#define PAUSE_COLORS    AERO_GUEST(0x8008B7F0u, 0x8008B390u)
#define PAUSE_TITLE     AERO_GUEST(0x80096D10u, 0x800945E0u)
#define PAUSE_CONTINUE  AERO_GUEST(0x80096D18u, 0x800945E8u)
#define PAUSE_RETRY     AERO_GUEST(0x80096D24u, 0x800945F4u)
#define PAUSE_RETIRE    AERO_GUEST(0x80096D2Cu, 0x800945FCu)

#define COURSE_NAMES    AERO_GUEST(0x8008B800u, 0x8008B3A0u)
#define ROUNDS_FINISHED AERO_GUEST(0x8016C420u, 0x80169440u)
#define RANK_POINTS     AERO_GUEST(0x80097980u, 0x800951F0u)

#define ROUND_LABEL     AERO_GUEST(0x80096D84u, 0x80094664u)
#define ROUND_FORMAT    AERO_GUEST(0x80096D8Cu, 0x8009466Cu)
#define QUALIFY_LABEL   AERO_GUEST(0x80096D90u, 0x80094670u)
#define TIME_LABEL      AERO_GUEST(0x80096D98u, 0x80094678u)
#define QUALIFY_FORMAT  AERO_GUEST(0x80096DA0u, 0x80094680u)
#define QUALIFY_NO_TIME AERO_GUEST(0x80096DB0u, 0x80094690u)
#define POSITION_LABEL  AERO_GUEST(0x80096DBCu, 0x8009469Cu)
#define GRID_FORMAT     AERO_GUEST(0x80096DC4u, 0x800946A4u)
#define FINAL_LABEL     AERO_GUEST(0x80096DC8u, 0x800946A8u)
#define LAP_1_FORMAT    AERO_GUEST(0x80096DD0u, 0x800946B0u)
#define LAP_1_NO_TIME   AERO_GUEST(0x80096DE0u, 0x800946C0u)
#define LAP_2_FORMAT    AERO_GUEST(0x80096DECu, 0x800946CCu)
#define LAP_2_NO_TIME   AERO_GUEST(0x80096DFCu, 0x800946DCu)
#define LAP_3_FORMAT    AERO_GUEST(0x80096E08u, 0x800946E8u)
#define LAP_3_NO_TIME   AERO_GUEST(0x80096E18u, 0x800946F8u)
#define TOTAL_LABEL     AERO_GUEST(0x80096E24u, 0x80094704u)
#define TOTAL_FORMAT    AERO_GUEST(0x80096E2Cu, 0x8009470Cu)
#define TOTAL_NO_TIME   AERO_GUEST(0x80096E3Cu, 0x8009471Cu)
#define RANK_FORMAT     AERO_GUEST(0x80096E48u, 0x80094728u)
#define POINTS_HEADING  AERO_GUEST(0x80096E4Cu, 0x8009472Cu)
#define POINTS_FORMAT   AERO_GUEST(0x80096E60u, 0x80094740u)
#define STANDING_FORMAT AERO_GUEST(0x80096E74u, 0x80094754u)

#define DRAW_CHARACTER    AERO_ADDR(0x8001F998u, 0x8002025Cu)
#define CHAMPIONSHIP_RANK AERO_ADDR(0x8000FB10u, 0x8000FFE0u)
#define CHAMPIONSHIP_SUM  AERO_ADDR(0x8000FB90u, 0x80010080u)

enum {
    ADVANCE_BY_GLYPH = -1,
    WIDE_ADVANCE = 19,

    ROUND_COUNT = 5,
    ROW_SIZE = 0x2C,
    ROW_QUALIFYING_TIME = 0x00,
    ROW_GRID_POSITION = 0x04,
    ROW_LAP_TIMES = 0x0C,
    ROW_TOTAL_TIME = 0x24,
    ROW_RANK = 0x28,
};

void aero_set_text_fields(uint8_t* rdram, recomp_context* ctx) {
    MEM_W(0, TEXT_FIELD_18) = (int32_t)ctx->r4;
    MEM_W(0, TEXT_FIELD_1C) = (int32_t)ctx->r5;
}

void aero_set_text_position(uint8_t* rdram, recomp_context* ctx) {
    MEM_W(0, TEXT_X) = (int32_t)ctx->r4;
    MEM_W(0, TEXT_Y) = (int32_t)ctx->r5;
}

void aero_move_text_position(uint8_t* rdram, recomp_context* ctx) {
    MEM_W(0, TEXT_X) = (int32_t)ADD32(MEM_W(0, TEXT_X), ctx->r4);
    MEM_W(0, TEXT_Y) = (int32_t)ADD32(MEM_W(0, TEXT_Y), ctx->r5);
}

void aero_set_text_advance(uint8_t* rdram, recomp_context* ctx) {
    MEM_W(0, TEXT_ADVANCE) = (int32_t)ctx->r4;
}

void aero_set_text_scale(uint8_t* rdram, recomp_context* ctx) {
    const double scale_x = ctx->f12.d;
    const double scale_y = ctx->f14.d;
    if (scale_x > 0.0) aero_guest_store_f64(rdram, TEXT_STEP_X, 0, 1.0 / scale_x);
    if (scale_y > 0.0) aero_guest_store_f64(rdram, TEXT_STEP_Y, 0, 1.0 / scale_y);
}

void aero_set_text_color(uint8_t* rdram, recomp_context* ctx) {
    MEM_B(0, TEXT_COLOR) = (int8_t)ctx->r4;
    MEM_B(4, TEXT_COLOR) = (int8_t)ctx->r5;
    MEM_B(8, TEXT_COLOR) = (int8_t)ctx->r6;
    MEM_B(12, TEXT_COLOR) = (int8_t)ctx->r7;
}

static void advance_text(uint8_t* rdram, gpr glyph) {
    enum { GLYPH_WIDTH = 8 };
    const int32_t advance = MEM_W(0, TEXT_ADVANCE);
    MEM_W(0, TEXT_X) = (int32_t)ADD32(MEM_W(0, TEXT_X), advance < 0 ? MEM_H(GLYPH_WIDTH, glyph) : advance);
}

void aero_draw_text(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x78, HOLDER = 0x74, FONT = 0x10 };
    const gpr font = ctx->r6;
    gpr text = ctx->r5;
    HudDraw draw = hud_begin(rdram, ctx, ctx->r4, FRAME, HOLDER);
    hud_pipe_sync(&draw);
    hud_emit(&draw, 0xBA001402u, 0);
    hud_emit(&draw, 0xBB000001u, 0x08000800u);
    hud_emit(&draw, 0xBA000E02u, 0);
    hud_emit(&draw, 0xBA001301u, 0);
    hud_render_mode(&draw, 0x00504240u);
    hud_modulate_primitive(&draw);
    hud_emit(&draw, 0xB9000002u, 0);
    hud_emit(&draw, 0xBA000402u, 0x30);
    for (uint32_t character = MEM_BU(0, text); character != 0; character = MEM_BU(0, text)) {
        MEM_W(FONT, ctx->r29) = (int32_t)font;
        aero_guest_call(rdram, ctx, DRAW_CHARACTER, draw.holder, MEM_W(0, TEXT_X), MEM_W(0, TEXT_Y), character);
        const gpr glyph = ctx->r2;
        if (glyph != 0) advance_text(rdram, glyph);
        text = ADD32(text, 1);
    }
    hud_end(&draw);
}

static void set_pause_color(uint8_t* rdram, recomp_context* ctx, int32_t index) {
    const gpr color = ADD32(PAUSE_COLORS, index * 4);
    aero_guest_call(rdram, ctx, AERO_ADDR(0x8001F75Cu, 0x80020014u), MEM_BU(0, color), MEM_BU(1, color),
                    MEM_BU(2, color), MEM_BU(3, color));
}

void aero_set_pause_color(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x18 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    set_pause_color(rdram, ctx, (int32_t)ctx->r4);
    ctx->r29 = caller_stack;
}

static void draw_text_at(HudDraw* draw, int32_t x, int32_t y, gpr text, gpr font) {
    hud_text_position(draw, x, y);
    hud_print(draw, text, font);
}

static void draw_pause_choice(HudDraw* draw, int32_t choice, int32_t x, int32_t y, gpr text) {
    uint8_t* rdram = draw->rdram;
    enum { COLOR_SELECTED = 0, COLOR_NORMAL = 1 };
    set_pause_color(rdram, draw->ctx, MEM_H(0, PAUSE_SELECTION) == choice ? COLOR_SELECTED : COLOR_NORMAL);
    draw_text_at(draw, x, y, text, FONT_LARGE);
}

void aero_draw_pause_menu(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x30, HOLDER = 0x2C, LINE = 16, CHOICE_CONTINUE = 0, CHOICE_RETRY = 1, CHOICE_RETIRE = 2 };
    int32_t y = (int32_t)((uint32_t)ctx->r5 * LINE + LINE);
    HudDraw draw = hud_begin(rdram, ctx, ctx->r4, FRAME, HOLDER);
    hud_text_white(&draw);
    hud_text_full_size(&draw);
    draw_text_at(&draw, 134, y, PAUSE_TITLE, FONT_LARGE);
    y += LINE;
    draw_pause_choice(&draw, CHOICE_CONTINUE, 119, y, PAUSE_CONTINUE);
    y += LINE;
    if (aero_race_mode(rdram) == MODE_TIME_TRIAL) {
        draw_pause_choice(&draw, CHOICE_RETRY, 134, y, PAUSE_RETRY);
        y += LINE;
    }
    draw_pause_choice(&draw, CHOICE_RETIRE, 129, y, PAUSE_RETIRE);
    hud_end(&draw);
}

typedef struct {
    gpr format;
    gpr missing;
} TimeText;

static void draw_result_time(HudDraw* draw, int32_t y, gpr row, int32_t offset, TimeText labels) {
    enum { TEXT = 0x38, X = 140 };
    static const HudTimeSlots slots = {0x30, 0x2C, 0x28};
    uint8_t* rdram = draw->rdram;
    const gpr text = hud_stack(draw, TEXT);
    hud_text_position(draw, X, y);
    const int32_t time = MEM_W(offset, row);
    if (time != 0) {
        hud_split_time(draw, &slots, time);
        hud_format_time(draw, &slots, text, labels.format);
    } else {
        aero_guest_call(rdram, draw->ctx, SPRINTF, text, labels.missing, draw->ctx->r6, 0);
    }
    hud_print(draw, text, FONT_MESSAGE);
}

static void draw_wide_label(HudDraw* draw, int32_t y, gpr text) {
    hud_text_advance(draw, WIDE_ADVANCE);
    draw_text_at(draw, 28, y, text, FONT_MESSAGE);
    hud_text_advance(draw, ADVANCE_BY_GLYPH);
}

void aero_draw_round_results(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x90, HOLDER = 0x88, TEXT = 0x38, LEFT = 28, TIMES = 140, RANKS = 276, LAP_COUNT = 3 };
    const int32_t round = (int32_t)ctx->r5;
    const int32_t index = round >= 1 && round <= ROUND_COUNT ? round - 1 : 0;
    const gpr row = ADD32(CHAMPIONSHIP_ROWS, index * ROW_SIZE);
    const int32_t alpha = (uint8_t)ctx->r6;
    HudDraw draw = hud_begin(rdram, ctx, ctx->r4, FRAME, HOLDER);
    hud_text_color(&draw, 255, 255, 255, alpha);
    hud_text_full_size(&draw);
    draw_text_at(&draw, LEFT, 64, ROUND_LABEL, FONT_SMALL);
    hud_text_position(&draw, 91, 61);
    hud_print_format(&draw, TEXT, ROUND_FORMAT, round, FONT_MESSAGE);
    hud_text_position(&draw, LEFT, 72);
    hud_print(&draw, MEM_W(index * 4, COURSE_NAMES), FONT_MESSAGE);

    draw_text_at(&draw, LEFT, 104, QUALIFY_LABEL, FONT_MESSAGE);
    draw_text_at(&draw, TIMES, 96, TIME_LABEL, FONT_SMALL);
    draw_result_time(&draw, 104, row, ROW_QUALIFYING_TIME, (TimeText){QUALIFY_FORMAT, QUALIFY_NO_TIME});
    draw_text_at(&draw, 252, 96, POSITION_LABEL, FONT_SMALL);
    hud_text_position(&draw, RANKS, 104);
    hud_print_format(&draw, TEXT, GRID_FORMAT, MEM_B(ROW_GRID_POSITION, row), FONT_MESSAGE);

    draw_wide_label(&draw, 118, FINAL_LABEL);
    const TimeText laps[LAP_COUNT] = {
        {LAP_1_FORMAT, LAP_1_NO_TIME}, {LAP_2_FORMAT, LAP_2_NO_TIME}, {LAP_3_FORMAT, LAP_3_NO_TIME},
    };
    for (int32_t lap = 0; lap < LAP_COUNT; ++lap) {
        draw_result_time(&draw, 118 + lap * 14, row, ROW_LAP_TIMES + lap * 4, laps[lap]);
    }
    draw_wide_label(&draw, 160, TOTAL_LABEL);
    draw_result_time(&draw, 160, row, ROW_TOTAL_TIME, (TimeText){TOTAL_FORMAT, TOTAL_NO_TIME});
    hud_text_position(&draw, RANKS, 160);
    hud_print_format(&draw, TEXT, RANK_FORMAT, MEM_B(ROW_RANK, row), FONT_MESSAGE);
    hud_end(&draw);
}

void aero_draw_championship_points(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x70, HOLDER = 0x6C, TEXT = 0x58, THIRD_VALUE = 0x10, LINE = 14 };
    const int32_t alpha = (uint8_t)ctx->r6;
    HudDraw draw = hud_begin(rdram, ctx, ctx->r4, FRAME, HOLDER);
    const gpr text = hud_stack(&draw, TEXT);
    hud_text_color(&draw, 255, 255, 255, alpha);
    hud_text_full_size(&draw);
    draw_text_at(&draw, 52, 64, POINTS_HEADING, FONT_SMALL);
    int32_t round = 1;
    for (; round <= MEM_W(0, ROUNDS_FINISHED); ++round) {
        hud_text_position(&draw, 88, 58 + round * LINE);
        const int32_t rank = MEM_B((round - 1) * ROW_SIZE + ROW_RANK, CHAMPIONSHIP_ROWS);
        MEM_W(THIRD_VALUE, ctx->r29) = MEM_BU(rank - 1, RANK_POINTS);
        aero_guest_call(rdram, ctx, SPRINTF, text, POINTS_FORMAT, round, rank);
        hud_print(&draw, text, FONT_MESSAGE);
    }
    hud_text_position(&draw, 32, 58 + round * LINE);
    const int32_t rank = (int32_t)aero_guest_result(rdram, ctx, CHAMPIONSHIP_RANK, 0, 0, 0, 0);
    const gpr points = aero_guest_result(rdram, ctx, CHAMPIONSHIP_SUM, 0, 0, 0, 0);
    aero_guest_call(rdram, ctx, SPRINTF, text, STANDING_FORMAT, ADD32(rank, 1), points);
    hud_print(&draw, text, FONT_MESSAGE);
    hud_end(&draw);
}

#include "aero_hud_draw.h"
#include "aero_port_seams.h"
#include "aero_race_options.h"

#define MESSAGE_COLOR 0xFFFFFFC8u
#define ARROW_TINT   0xFFFF0096u

enum {
    PANEL_PICTURE = HUD_MESSAGE_PICTURE - HUD_MESSAGE,
    PANEL_TURN = HUD_WRONG_WAY_TURN - HUD_WRONG_WAY,
    PANEL_ARROW = HUD_WRONG_WAY_ARROW - HUD_WRONG_WAY,
    PANEL_MESSAGE_X = HUD_LAP_MESSAGE_X - HUD_LAP_TIMES,
    PANEL_MESSAGE_Y = HUD_LAP_MESSAGE_Y - HUD_LAP_TIMES,
    PANEL_LABEL = HUD_LAP_TIMES_LABEL - HUD_LAP_TIMES,

    LINE_HEIGHT = 8,
    TIME_COLUMN = 21,
    TRIAL_LAPS_SHOWN = 5,
    MESSAGE_LETTER_WIDTH = 8,
    LAP_TEXT_SLOT = 0x6C,

    RESULTS_PAGE_FRAMES = 300,
    RESULTS_FADE_FRAMES = 30,
    RESULTS_FADE_OUT = 210,
    RESULTS_FADE_END = 240,
};

typedef struct {
    uint8_t* rdram;
    recomp_context* ctx;
    gpr caller_stack;
    gpr holder;
    gpr cursor;
} MessageDraw;

typedef struct {
    int32_t minutes, seconds, fraction;
} LapTimeSlots;

static const LapTimeSlots k_lap_time = {0x88, 0x84, 0x80};
static const LapTimeSlots k_message_time = {0x54, 0x50, 0x4C};

static MessageDraw open_message(uint8_t* rdram, recomp_context* ctx,
                                int32_t frame_size, int32_t cursor_slot) {
    MessageDraw draw = {rdram, ctx, ctx->r29, ctx->r4, 0};
    ctx->r29 = ADD32(ctx->r29, -frame_size);
    draw.cursor = ADD32(ctx->r29, cursor_slot);
    POINTEE_W(draw.cursor) = POINTEE_W(draw.holder);
    return draw;
}

static void close_message(MessageDraw* draw) {
    uint8_t* rdram = draw->rdram;
    POINTEE_W(draw->holder) = POINTEE_W(draw->cursor);
    draw->ctx->r29 = draw->caller_stack;
    aero_ws_message_end(rdram, POINTEE_W(draw->cursor));
}

static void emit(MessageDraw* draw, uint32_t w0, uint32_t w1) {
    aero_guest_emit(draw->rdram, draw->cursor, w0, w1);
}

static void set_color(MessageDraw* draw, int red, int green, int blue, int alpha) {
    aero_guest_call(draw->rdram, draw->ctx, AERO_ENTRY(aero_set_text_color),
                    red, green, blue, alpha);
}

static void set_white(MessageDraw* draw) {
    set_color(draw, 255, 255, 255, 255);
}

static void set_lap_color(MessageDraw* draw, int best) {
    if (best) {
        set_color(draw, 220, 130, 25, 255);
    } else {
        set_white(draw);
    }
}

static void set_position(MessageDraw* draw, int32_t x, int32_t y) {
    draw->ctx->r4 = (gpr)(int64_t)x;
    draw->ctx->r5 = (gpr)(int64_t)y;
    LOOKUP_FUNC(AERO_ENTRY(aero_set_text_position))(draw->rdram, draw->ctx);
}

static void move_position(MessageDraw* draw, int32_t x, int32_t y) {
    draw->ctx->r4 = (gpr)(int64_t)x;
    draw->ctx->r5 = (gpr)(int64_t)y;
    LOOKUP_FUNC(AERO_ENTRY(aero_move_text_position))(draw->rdram, draw->ctx);
}

static void draw_text(MessageDraw* draw, gpr text, gpr font) {
    draw->ctx->r4 = draw->cursor;
    draw->ctx->r5 = text;
    draw->ctx->r6 = font;
    LOOKUP_FUNC(AERO_ENTRY(aero_draw_text))(draw->rdram, draw->ctx);
}

static void draw_sprite(MessageDraw* draw, uint16_t x, uint16_t y, gpr sprite, int flipped) {
    uint8_t* rdram = draw->rdram;
    MEM_W(STACK_ARGUMENT(4), draw->ctx->r29) = flipped;
    aero_guest_call(rdram, draw->ctx, AERO_ENTRY(aero_draw_hud_sprite),
                    draw->cursor, x, y, sprite);
}

static void split_time(MessageDraw* draw, const LapTimeSlots* slots, int32_t time) {
    const gpr stack = draw->ctx->r29;
    aero_guest_call(draw->rdram, draw->ctx, AERO_ENTRY(aero_split_race_time),
                    ADD32(stack, slots->minutes), ADD32(stack, slots->seconds),
                    ADD32(stack, slots->fraction), time);
}

static gpr format_time(MessageDraw* draw, const LapTimeSlots* slots, gpr format) {
    uint8_t* rdram = draw->rdram;
    const gpr stack = draw->ctx->r29;
    const gpr text = ADD32(stack, LAP_TEXT_SLOT);
    MEM_W(STACK_ARGUMENT(4), stack) = MEM_W(slots->fraction, stack);
    aero_guest_call(rdram, draw->ctx, AERO_ENTRY(aero_format_text),
                    text, format, MEM_W(slots->minutes, stack), MEM_W(slots->seconds, stack));
    return text;
}

static int skip_pressed(MessageDraw* draw) {
    draw->ctx->r4 = 0;
    LOOKUP_FUNC(AERO_ENTRY(aero_pad_pressed))(draw->rdram, draw->ctx);
    return draw->ctx->r2 != 0;
}

void aero_draw_race_message(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x40, CURSOR = 0x3C };
    const gpr panel = ctx->r5;
    aero_ws_message_begin(rdram, POINTEE_W(ctx->r4));
    MessageDraw draw = open_message(rdram, ctx, FRAME, CURSOR);
    if (MEM_W(PANEL_PICTURE, panel) != 0) {
        emit(&draw, GFX_PIPE_SYNC, 0);
        emit(&draw, GFX_SET_RENDER_MODE, RENDER_BLENDED);
        emit(&draw, COMBINE_TEXTURE_BY_PRIMITIVE_COLORS, COMBINE_TEXTURE_BY_PRIMITIVE_ALPHAS);
        emit(&draw, GFX_SET_PRIMITIVE_COLOR, MESSAGE_COLOR);
        draw_sprite(&draw, MEM_HU(HUD_ANCHOR_X, panel), MEM_HU(HUD_ANCHOR_Y, panel),
                    MEM_W(PANEL_PICTURE, panel), 0);
    }
    close_message(&draw);
}

void aero_draw_wrong_way(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x40, CURSOR = 0x3C, TEXT_X = 106, BLINK_MASK = 0x3F };
    const gpr panel = ctx->r5;
    aero_ws_message_begin(rdram, POINTEE_W(ctx->r4));
    MessageDraw draw = open_message(rdram, ctx, FRAME, CURSOR);
    set_color(&draw, 255, 255, 0, (MEM_H(HUD_ANCHOR_OFFSET_X, panel) & BLINK_MASK) != 0 ? 255 : 127);
    set_position(&draw, TEXT_X, MEM_HU(HUD_ANCHOR_Y, panel));
    draw_text(&draw, WRONG_WAY_TEXT, FONT_SMALL);
    emit(&draw, GFX_PIPE_SYNC, 0);
    emit(&draw, GFX_SET_PRIMITIVE_COLOR, ARROW_TINT);
    emit(&draw, GFX_SET_RENDER_MODE, RENDER_CLOUD_FIRST);

    const unsigned turn = MEM_BU(PANEL_TURN, panel);
    if (turn == WRONG_WAY_TURN_RIGHT || turn == WRONG_WAY_TURN_LEFT) {
        draw_sprite(&draw, MEM_HU(HUD_ANCHOR_X, panel), MEM_HU(HUD_ANCHOR_Y, panel),
                    MEM_W(PANEL_ARROW, panel), (turn == WRONG_WAY_TURN_LEFT) != aero_mirror_active(rdram));
    }
    close_message(&draw);
}

static void select_outcome_text(MessageDraw* draw, int32_t text_slot, int32_t column_slot) {
    uint8_t* rdram = draw->rdram;
    const gpr stack = draw->ctx->r29;
    const int32_t outcome = GLOBAL_W(RACE_OUTCOME);
    if (MEM_B(SETUP_MODE, RACE_SETUP) == RACE_MODE_VERSUS) {
        if (AERO_IS_JP) {
            MEM_W(text_slot, stack) = (int32_t)DRAWN_GAME_TEXT;
            MEM_H(column_slot, stack) = 13;
        } else {
            const int both_out_of_time = outcome == OUTCOME_TIME_UP && GLOBAL_W(RACE_OUTCOME_2) == OUTCOME_TIME_UP;
            MEM_W(text_slot, stack) = (int32_t)(both_out_of_time ? TIME_OVER_TEXT : GAME_OVER_TEXT);
            MEM_H(column_slot, stack) = 14;
        }
    } else if (outcome == OUTCOME_QUIT || outcome == OUTCOME_WRECKED) {
        MEM_W(text_slot, stack) = (int32_t)RETIRE_TEXT;
        MEM_H(column_slot, stack) = 15;
    } else if (outcome == OUTCOME_TIME_UP) {
        MEM_W(text_slot, stack) = (int32_t)TIME_UP_TEXT;
        MEM_H(column_slot, stack) = 15;
    }
}

void aero_draw_race_outcome(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x28, CURSOR = 0x24, COLUMN_SLOT = 0x1E, TEXT_SLOT = 0x20, LEFT = 12, TOP = 112 };
    aero_ws_message_begin(rdram, POINTEE_W(ctx->r4));
    MessageDraw draw = open_message(rdram, ctx, FRAME, CURSOR);
    select_outcome_text(&draw, TEXT_SLOT, COLUMN_SLOT);
    set_color(&draw, 200, 200, 200, 255);
    set_position(&draw, MEM_H(COLUMN_SLOT, ctx->r29) * MESSAGE_LETTER_WIDTH + LEFT, TOP);
    draw_text(&draw, MEM_W(TEXT_SLOT, ctx->r29), FONT_LARGE);
    close_message(&draw);
}

static int32_t laps_scrolled_away(uint8_t* rdram, gpr racer, int32_t laps) {
    const int32_t lap = MEM_BU(RACER_LAP, racer);
    if (!aero_race_is_custom_length() || laps <= AERO_LAPS_SHOWN || lap <= AERO_LAPS_SHOWN) return 0;
    return (lap < laps ? lap : laps) - AERO_LAPS_SHOWN;
}

static gpr lap_number_text(MessageDraw* draw, int32_t number, gpr labels) {
    uint8_t* rdram = draw->rdram;
    if (!aero_race_is_custom_length() || number <= AERO_LAPS_SHOWN) return ELEMENT_W(labels, number);
    const gpr text = ADD32(draw->ctx->r29, LAP_TEXT_SLOT);
    aero_guest_call(rdram, draw->ctx, AERO_ENTRY(aero_format_text), text, HUD_PANELS_RANK_FORMAT, number, 0);
    return text;
}

static void draw_lap_labels(MessageDraw* draw, gpr panel, gpr racer, int32_t laps) {
    uint8_t* rdram = draw->rdram;
    const int32_t scrolled = laps_scrolled_away(rdram, racer, laps);
    for (int32_t lap = 0; lap < aero_race_shown_laps(laps); ++lap) {
        const int32_t slot = lap + 1 + (scrolled > 0 && MEM_BU(RACER_LAP, racer) <= laps);
        set_lap_color(draw, (MEM_BU(RACER_BEST_LAPS, racer) >> (slot & 31)) & 1);
        set_position(draw, MEM_HU(HUD_ANCHOR_X, panel), MEM_HU(HUD_ANCHOR_Y, panel) + lap * LINE_HEIGHT + 2);
        draw_text(draw, lap_number_text(draw, scrolled + lap + 1, LAPS_LEFT_LABELS), FONT_LAP_LABEL);
    }
}

static int best_lap_flash(uint8_t* rdram, gpr racer, int32_t lap) {
    return lap + 1 == MEM_BU(RACER_LAP, racer) &&
           MEM_B(RACER_MESSAGE_TIMER, racer) > 20 && (MEM_W(RACE_CLOCK, RACE_STATE) & 1) != 0;
}

static void draw_race_lap_times(MessageDraw* draw, gpr panel, gpr racer, int32_t laps) {
    uint8_t* rdram = draw->rdram;
    if (MEM_BU(RACER_LAP, racer) == 0) {
        split_time(draw, &k_lap_time, MEM_W(FIELD_ELEMENT_W(RACER_LAP_TIMES, 1), racer));
        const gpr text = format_time(draw, &k_lap_time, RUNNING_LAP_FORMAT);
        set_white(draw);
        set_position(draw, MEM_HU(HUD_ANCHOR_X, panel) + TIME_COLUMN, MEM_HU(HUD_ANCHOR_Y, panel) + 2);
        draw_text(draw, text, FONT_TIME);
        return;
    }
    const int32_t scrolled = laps_scrolled_away(rdram, racer, laps);
    const int skips_first = scrolled > 0 && MEM_BU(RACER_LAP, racer) <= laps;
    for (int32_t lap = 1; lap + scrolled <= MEM_BU(RACER_LAP, racer) && lap <= aero_race_shown_laps(laps); ++lap) {
        const int32_t slot = lap + skips_first;
        split_time(draw, &k_lap_time, MEM_W(FIELD_ELEMENT_W(RACER_LAP_TIMES, slot), racer));
        const gpr text = format_time(draw, &k_lap_time, LAP_TIME_FORMAT);
        const int best = (MEM_BU(RACER_BEST_LAPS, racer) >> (slot & 31)) & 1;
        set_lap_color(draw, best && !best_lap_flash(rdram, racer, scrolled + lap));
        set_position(draw, MEM_HU(HUD_ANCHOR_X, panel) + TIME_COLUMN,
                     MEM_HU(HUD_ANCHOR_Y, panel) + lap * LINE_HEIGHT - 6);
        draw_text(draw, text, FONT_TIME);
    }
}

static void draw_trial_lap_times(MessageDraw* draw, gpr panel, gpr racer) {
    uint8_t* rdram = draw->rdram;
    int32_t laps = MEM_BU(RACER_LAP, racer) - 1;
    if (laps > TRIAL_LAPS_SHOWN) laps = TRIAL_LAPS_SHOWN;
    for (int32_t lap = 1; lap <= laps; ++lap) {
        split_time(draw, &k_lap_time, MEM_W(FIELD_ELEMENT_W(RACER_LAP_TIMES, lap), racer));
        const gpr text = format_time(draw, &k_lap_time, TRIAL_LAP_FORMAT);
        set_lap_color(draw, (MEM_BU(RACER_BEST_LAPS, racer) >> lap) & 1);
        if (lap == MEM_BU(RACER_RANKED_LAP, racer) &&
            (MEM_B(RACER_MESSAGE_TIMER, racer) & 1) != 0) {
            set_color(draw, 0, 0, 255, 255);
        }
        set_position(draw, MEM_HU(HUD_ANCHOR_X, panel) + TIME_COLUMN,
                     MEM_HU(HUD_ANCHOR_Y, panel) + lap * LINE_HEIGHT - 6);
        draw_text(draw, text, FONT_TIME);
    }
}

static int message_blink_visible(int32_t timer) {
    return timer > 0 && timer % 20 >= 11;
}

static void draw_laps_left(MessageDraw* draw, gpr panel, gpr racer, int32_t laps) {
    uint8_t* rdram = draw->rdram;
    set_color(draw, 0, 200, 0, 255);
    const int32_t remaining = laps - MEM_BU(RACER_LAP, racer) + 1;
    if (remaining <= 0 || !message_blink_visible(MEM_B(RACER_MESSAGE_TIMER, racer))) return;

    set_position(draw, MEM_H(PANEL_MESSAGE_X, panel), MEM_H(PANEL_MESSAGE_Y, panel));
    if (remaining == 1) {
        draw_text(draw, FINAL_LAP_TEXT, FONT_MESSAGE);
        return;
    }
    draw_text(draw, lap_number_text(draw, remaining, LAPS_LEFT_LABELS), FONT_MESSAGE);
    move_position(draw, 4, 3);
    draw_text(draw, LAPS_TEXT, FONT_SMALL);
    move_position(draw, 4, 0);
    draw_text(draw, LEFT_TEXT, FONT_SMALL);
}

static gpr format_lap_ordinal(MessageDraw* draw, gpr racer, int32_t lap) {
    uint8_t* rdram = draw->rdram;
    switch (lap) {
        case 1: return format_time(draw, &k_message_time, FIRST_LAP_TEXT);
        case 2: return format_time(draw, &k_message_time, SECOND_LAP_TEXT);
        case 3: return format_time(draw, &k_message_time, THIRD_LAP_TEXT);
        default: break;
    }
    const gpr stack = draw->ctx->r29;
    const gpr text = ADD32(stack, LAP_TEXT_SLOT);
    MEM_W(STACK_ARGUMENT(4), stack) = MEM_W(k_message_time.seconds, stack);
    MEM_W(STACK_ARGUMENT(5), stack) = MEM_W(k_message_time.fraction, stack);
    aero_guest_call(rdram, draw->ctx, AERO_ENTRY(aero_format_text),
                    text, LAP_ORDINAL_FORMAT,
                    AERO_IS_JP ? MEM_BU(RACER_LAP, racer) : lap,
                    MEM_W(k_message_time.minutes, stack));
    return text;
}

static void draw_finished_lap(MessageDraw* draw, gpr panel, gpr racer) {
    uint8_t* rdram = draw->rdram;
    set_color(draw, 0, 200, 0, 255);
    const int32_t lap = MEM_BU(RACER_LAP, racer) - 1;
    if (lap <= 0 || !message_blink_visible(MEM_B(RACER_MESSAGE_TIMER, racer))) return;

    split_time(draw, &k_message_time, MEM_W(RACER_LAP_TIMES, racer));
    set_position(draw, MEM_H(PANEL_MESSAGE_X, panel) - 32, MEM_H(PANEL_MESSAGE_Y, panel));
    draw_text(draw, format_lap_ordinal(draw, racer, lap), FONT_MESSAGE);
    set_position(draw, MEM_H(PANEL_MESSAGE_X, panel), MEM_H(PANEL_MESSAGE_Y, panel) + 16);
    draw_text(draw, format_time(draw, &k_message_time, FINISHED_LAP_FORMAT),
              FONT_MESSAGE);
}

static int time_trial_layout(uint8_t* rdram) {
    return MEM_B(SETUP_MODE, RACE_SETUP) == RACE_MODE_TIME_ATTACK && MEM_BU(SETUP_ENDLESS_LAPS, RACE_SETUP) == 1;
}

void aero_draw_lap_times(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x98, CURSOR = 0x94, LABEL_LEFT = 57 };
    const gpr panel = ctx->r5;
    const gpr racer = ctx->r6;
    const int32_t laps = time_trial_layout(rdram) ? TRIAL_LAPS_SHOWN : GLOBAL_B(RACE_LAP_COUNT);
    MessageDraw draw = open_message(rdram, ctx, FRAME, CURSOR);
    emit(&draw, GFX_PIPE_SYNC, 0);
    emit(&draw, GFX_SET_PRIMITIVE_COLOR, HUD_WHITE);
    emit(&draw, GFX_SET_RENDER_MODE, RENDER_BLENDED);
    if (MEM_W(PANEL_LABEL, panel) != 0) {
        draw_sprite(&draw, MEM_HU(HUD_ANCHOR_X, panel) - LABEL_LEFT, MEM_HU(HUD_ANCHOR_Y, panel),
                    MEM_W(PANEL_LABEL, panel), 0);
    }
    set_white(&draw);
    draw_lap_labels(&draw, panel, racer, laps);

    if (time_trial_layout(rdram)) {
        draw_trial_lap_times(&draw, panel, racer);
        aero_ws_message_begin(rdram, POINTEE_W(draw.cursor));
        draw_finished_lap(&draw, panel, racer);
    } else {
        draw_race_lap_times(&draw, panel, racer, laps);
        aero_ws_message_begin(rdram, POINTEE_W(draw.cursor));
        draw_laps_left(&draw, panel, racer, laps);
    }
    close_message(&draw);
}

static int results_alpha(MessageDraw* draw) {
    uint8_t* rdram = draw->rdram;
    const int32_t tick = GLOBAL_W(RESULTS_TICK);
    if (GLOBAL_W(CHAMPIONSHIP_LAST_ROUND) < GLOBAL_W(CHAMPIONSHIP_RESULTS_PAGE)) {
        if (skip_pressed(draw)) {
            MEM_H(SETUP_DEMO_SECONDS, RACE_SETUP) = 0;
        }
        return tick < RESULTS_FADE_FRAMES ? tick * 255 / RESULTS_FADE_FRAMES : 255;
    }
    if (tick < RESULTS_FADE_FRAMES) return tick * 255 / RESULTS_FADE_FRAMES;
    if (tick < RESULTS_FADE_OUT) {
        if (skip_pressed(draw)) {
            MEM_W(RACE_CLOCK, RACE_STATE) = (int32_t)((uint32_t)MEM_W(RACE_CLOCK, RACE_STATE) -
                (uint32_t)GLOBAL_W(RESULTS_TICK) + RESULTS_FADE_OUT);
        }
        return 255;
    }
    if (tick < RESULTS_FADE_END) return (RESULTS_FADE_END - tick) * 255 / RESULTS_FADE_FRAMES;
    return 0;
}

void aero_draw_championship_results(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x60, CURSOR = 0x58, LEFT = 16, TOP = 8, RIGHT = 304, BOTTOM = 232, COLOR = 7, SHADE_ALPHA = 128 };
    enum { SCISSOR_TOP = 32, SCISSOR_RIGHT = 303, SCISSOR_BOTTOM = 207 };
    aero_ws_message_begin(rdram, POINTEE_W(ctx->r4));
    MessageDraw draw = open_message(rdram, ctx, FRAME, CURSOR);
    if (MEM_W(RACE_CLOCK, RACE_STATE) == 1) {
        AERO_CALL(aero_reset_championship_rounds);
    }
    const uint32_t clock = (uint32_t)MEM_W(RACE_CLOCK, RACE_STATE);
    GLOBAL_W(CHAMPIONSHIP_RESULTS_PAGE) = (int32_t)(clock / RESULTS_PAGE_FRAMES);
    GLOBAL_W(RESULTS_TICK) = (int32_t)(clock % RESULTS_PAGE_FRAMES);
    const int alpha = results_alpha(&draw) & 0xFF;

    aero_emit_scissor(rdram, draw.cursor, LEFT, SCISSOR_TOP, SCISSOR_RIGHT, SCISSOR_BOTTOM);
    MEM_W(STACK_ARGUMENT(4), ctx->r29) = BOTTOM;
    MEM_W(STACK_ARGUMENT(5), ctx->r29) = COLOR;
    MEM_W(STACK_ARGUMENT(6), ctx->r29) = SHADE_ALPHA;
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_draw_solid_rectangle), draw.cursor, LEFT, TOP, RIGHT);

    const int32_t page = GLOBAL_W(CHAMPIONSHIP_RESULTS_PAGE);
    ctx->r4 = draw.cursor;
    ctx->r5 = page;
    if (page > 0 && GLOBAL_W(CHAMPIONSHIP_LAST_ROUND) >= page) {
        ctx->r6 = alpha;
        AERO_CALL(aero_draw_round_results);
    } else if (page != 0) {
        ctx->r6 = 255;
        AERO_CALL(aero_draw_championship_points);
    }
    close_message(&draw);
    GLOBAL_W(RESULTS_TICK) = GLOBAL_W(RESULTS_TICK) + 1;
}

#include "aero_guest.h"
#include "aero_port_seams.h"

#define RACE_CLOCK     AERO_GUEST(0x8013FC88u, 0x8013CD08u)
#define RACE_LAPS      AERO_GUEST(0x8013FC8Fu, 0x8013CD0Fu)
#define RACE_OUTCOME   AERO_GUEST(0x8013FF3Cu, 0x8013CFBCu)
#define RACE_OUTCOME_2 AERO_GUEST(0x8013FF40u, 0x8013CFC0u)
#define RACE_MODE      AERO_GUEST(0x8013FF90u, 0x8013D010u)
#define RACE_EXIT_WAIT AERO_GUEST(0x8013FF92u, 0x8013D012u)
#define RACE_VARIANT   AERO_GUEST(0x8013FFA8u, 0x8013D028u)

#define RESULTS_ROUNDS AERO_GUEST(0x8016C420u, 0x80169440u)
#define RESULTS_PAGE   AERO_GUEST(0x8016C424u, 0x80169444u)
#define RESULTS_TICK   AERO_GUEST(0x8016C428u, 0x80169448u)

#define FONT_LAP_LABEL AERO_GUEST(0x80082B40u, 0x80082710u)
#define FONT_LARGE     AERO_GUEST(0x8008BEBCu, 0x8008BA5Cu)
#define FONT_MESSAGE   AERO_GUEST(0x8008C31Cu, 0x8008BEBCu)
#define FONT_SMALL     AERO_GUEST(0x8008C540u, 0x8008C0E0u)
#define FONT_TIME      AERO_GUEST(0x8008C8D4u, 0x8008C474u)

#define LAP_LABELS       AERO_GUEST(0x8008B700u, 0x8008B2B0u)
#define LAPS_LEFT_LABELS AERO_GUEST(0x8008B6FCu, 0x8008B2ACu)

enum {
    PANEL_X = 0x00,
    PANEL_Y = 0x02,
    PANEL_BLINK = 0x08,
    PANEL_ARROW = 0x0C,
    PANEL_MESSAGE_X = 0x0C,
    PANEL_MESSAGE_Y = 0x0E,
    PANEL_SPRITE = 0x10,

    TIMING_LAP = 0x00,
    TIMING_BEST_LAPS = 0x01,
    TIMING_LAP_TIMES = 0x04,
    TIMING_HIGHLIGHT_LAP = 0x20,
    TIMING_MESSAGE_TIMER = 0x4C,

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
    MEM_W(0, draw.cursor) = MEM_W(0, draw.holder);
    return draw;
}

static void close_message(MessageDraw* draw) {
    uint8_t* rdram = draw->rdram;
    MEM_W(0, draw->holder) = MEM_W(0, draw->cursor);
    draw->ctx->r29 = draw->caller_stack;
    aero_ws_message_end(rdram, MEM_W(0, draw->cursor));
}

static void emit(MessageDraw* draw, uint32_t w0, uint32_t w1) {
    aero_guest_emit(draw->rdram, draw->cursor, w0, w1);
}

static void set_color(MessageDraw* draw, int red, int green, int blue, int alpha) {
    aero_guest_call(draw->rdram, draw->ctx, AERO_ADDR(0x8001F75Cu, 0x80020014u),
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
    LOOKUP_FUNC(AERO_ADDR(0x8001F6B4u, 0x8001FF64u))(draw->rdram, draw->ctx);
}

static void move_position(MessageDraw* draw, int32_t x, int32_t y) {
    draw->ctx->r4 = (gpr)(int64_t)x;
    draw->ctx->r5 = (gpr)(int64_t)y;
    LOOKUP_FUNC(AERO_ADDR(0x8001F6C8u, 0x8001FF78u))(draw->rdram, draw->ctx);
}

static void draw_text(MessageDraw* draw, gpr text, gpr font) {
    draw->ctx->r4 = draw->cursor;
    draw->ctx->r5 = text;
    draw->ctx->r6 = font;
    LOOKUP_FUNC(AERO_ADDR(0x8001F790u, 0x80020048u))(draw->rdram, draw->ctx);
}

static void draw_sprite(MessageDraw* draw, uint16_t x, uint16_t y, gpr sprite, int flipped) {
    uint8_t* rdram = draw->rdram;
    MEM_W(0x10, draw->ctx->r29) = flipped;
    aero_guest_call(rdram, draw->ctx, AERO_ADDR(0x80019D0Cu, 0x8001A750u),
                    draw->cursor, x, y, sprite);
}

static void split_time(MessageDraw* draw, const LapTimeSlots* slots, int32_t time) {
    const gpr stack = draw->ctx->r29;
    aero_guest_call(draw->rdram, draw->ctx, AERO_ADDR(0x80016238u, 0x80016BCCu),
                    ADD32(stack, slots->minutes), ADD32(stack, slots->seconds),
                    ADD32(stack, slots->fraction), time);
}

static gpr format_time(MessageDraw* draw, const LapTimeSlots* slots, gpr format) {
    uint8_t* rdram = draw->rdram;
    const gpr stack = draw->ctx->r29;
    const gpr text = ADD32(stack, 0x6C);
    MEM_W(0x10, stack) = MEM_W(slots->fraction, stack);
    aero_guest_call(rdram, draw->ctx, AERO_ADDR(0x8006BA04u, 0x8006D324u),
                    text, format, MEM_W(slots->minutes, stack), MEM_W(slots->seconds, stack));
    return text;
}

static int skip_pressed(MessageDraw* draw) {
    draw->ctx->r4 = 0;
    LOOKUP_FUNC(AERO_ADDR(0x80009460u, 0x800099E0u))(draw->rdram, draw->ctx);
    return draw->ctx->r2 != 0;
}

void aero_draw_race_message(uint8_t* rdram, recomp_context* ctx) {
    const gpr panel = ctx->r5;
    aero_ws_message_begin(rdram, MEM_W(0, ctx->r4));
    MessageDraw draw = open_message(rdram, ctx, 0x40, 0x3C);
    if (MEM_W(PANEL_SPRITE, panel) != 0) {
        emit(&draw, 0xE7000000u, 0);
        emit(&draw, 0xB900031Du, 0x00504240u);
        emit(&draw, 0xFC119623u, 0xFF2FFFFFu);
        emit(&draw, 0xFA000000u, 0xFFFFFFC8u);
        draw_sprite(&draw, MEM_HU(PANEL_X, panel), MEM_HU(PANEL_Y, panel),
                    MEM_W(PANEL_SPRITE, panel), 0);
    }
    close_message(&draw);
}

void aero_draw_wrong_way(uint8_t* rdram, recomp_context* ctx) {
    const gpr panel = ctx->r5;
    aero_ws_message_begin(rdram, MEM_W(0, ctx->r4));
    MessageDraw draw = open_message(rdram, ctx, 0x40, 0x3C);
    set_color(&draw, 255, 255, 0, (MEM_H(PANEL_BLINK, panel) & 0x3F) != 0 ? 255 : 127);
    set_position(&draw, 106, MEM_HU(PANEL_Y, panel));
    draw_text(&draw, AERO_GUEST(0x80096C98u, 0x80094578u), FONT_SMALL);
    emit(&draw, 0xE7000000u, 0);
    emit(&draw, 0xFA000000u, 0xFFFF0096u);
    emit(&draw, 0xB900031Du, 0x00404340u);

    const unsigned arrow = MEM_BU(PANEL_ARROW, panel);
    if (arrow == 1 || arrow == 2) {
        draw_sprite(&draw, MEM_HU(PANEL_X, panel), MEM_HU(PANEL_Y, panel),
                    MEM_W(PANEL_SPRITE, panel), arrow == 2);
    }
    close_message(&draw);
}

static void select_outcome_text(MessageDraw* draw, int32_t text_slot, int32_t column_slot) {
    uint8_t* rdram = draw->rdram;
    const gpr stack = draw->ctx->r29;
    const int32_t outcome = MEM_W(0, RACE_OUTCOME);
    if (MEM_B(0, RACE_MODE) == 5) {
        if (AERO_IS_JP) {
            MEM_W(text_slot, stack) = (int32_t)0x80094488u;
            MEM_H(column_slot, stack) = 13;
        } else {
            const int both_retired = outcome == 4 && MEM_W(0, RACE_OUTCOME_2) == 4;
            MEM_W(text_slot, stack) = (int32_t)(both_retired ? 0x80096BA8u : 0x80096BB4u);
            MEM_H(column_slot, stack) = 14;
        }
    } else if (outcome == 2 || outcome == 3) {
        MEM_W(text_slot, stack) = (int32_t)AERO_GUEST(0x80096BC0u, 0x80094494u);
        MEM_H(column_slot, stack) = 15;
    } else if (outcome == 4) {
        MEM_W(text_slot, stack) = (int32_t)AERO_GUEST(0x80096BC8u, 0x8009449Cu);
        MEM_H(column_slot, stack) = 15;
    }
}

void aero_draw_race_outcome(uint8_t* rdram, recomp_context* ctx) {
    enum { COLUMN_SLOT = 0x1E, TEXT_SLOT = 0x20 };
    aero_ws_message_begin(rdram, MEM_W(0, ctx->r4));
    MessageDraw draw = open_message(rdram, ctx, 0x28, 0x24);
    select_outcome_text(&draw, TEXT_SLOT, COLUMN_SLOT);
    set_color(&draw, 200, 200, 200, 255);
    set_position(&draw, MEM_H(COLUMN_SLOT, ctx->r29) * 8 + 12, 112);
    draw_text(&draw, MEM_W(TEXT_SLOT, ctx->r29), FONT_LARGE);
    close_message(&draw);
}

static void draw_lap_labels(MessageDraw* draw, gpr panel, gpr timing, int32_t laps) {
    uint8_t* rdram = draw->rdram;
    for (int32_t lap = 0; lap < laps; ++lap) {
        set_lap_color(draw, (MEM_BU(TIMING_BEST_LAPS, timing) >> ((lap + 1) & 31)) & 1);
        set_position(draw, MEM_HU(PANEL_X, panel), MEM_HU(PANEL_Y, panel) + lap * 8 + 2);
        draw_text(draw, MEM_W(lap * 4, LAP_LABELS), FONT_LAP_LABEL);
    }
}

static int best_lap_flash(uint8_t* rdram, gpr timing, int32_t lap) {
    return lap + 1 == MEM_BU(TIMING_LAP, timing) &&
           MEM_B(TIMING_MESSAGE_TIMER, timing) > 20 && (MEM_W(0, RACE_CLOCK) & 1) != 0;
}

static void draw_race_lap_times(MessageDraw* draw, gpr panel, gpr timing, int32_t laps) {
    uint8_t* rdram = draw->rdram;
    if (MEM_BU(TIMING_LAP, timing) == 0) {
        split_time(draw, &k_lap_time, MEM_W(TIMING_LAP_TIMES + 4, timing));
        const gpr text = format_time(draw, &k_lap_time, AERO_GUEST(0x80096C08u, 0x800944E8u));
        set_white(draw);
        set_position(draw, MEM_HU(PANEL_X, panel) + 21, MEM_HU(PANEL_Y, panel) + 2);
        draw_text(draw, text, FONT_TIME);
        return;
    }
    for (int32_t lap = 1; lap <= MEM_BU(TIMING_LAP, timing) && lap <= laps; ++lap) {
        split_time(draw, &k_lap_time, MEM_W(TIMING_LAP_TIMES + lap * 4, timing));
        const gpr text = format_time(draw, &k_lap_time, AERO_GUEST(0x80096C18u, 0x800944F8u));
        const int best = (MEM_BU(TIMING_BEST_LAPS, timing) >> (lap & 31)) & 1;
        set_lap_color(draw, best && !best_lap_flash(rdram, timing, lap));
        set_position(draw, MEM_HU(PANEL_X, panel) + 21, MEM_HU(PANEL_Y, panel) + lap * 8 - 6);
        draw_text(draw, text, FONT_TIME);
    }
}

static void draw_trial_lap_times(MessageDraw* draw, gpr panel, gpr timing) {
    uint8_t* rdram = draw->rdram;
    int32_t laps = MEM_BU(TIMING_LAP, timing) - 1;
    if (laps > 5) laps = 5;
    for (int32_t lap = 1; lap <= laps; ++lap) {
        split_time(draw, &k_lap_time, MEM_W(TIMING_LAP_TIMES + lap * 4, timing));
        const gpr text = format_time(draw, &k_lap_time, AERO_GUEST(0x80096C44u, 0x80094524u));
        set_lap_color(draw, (MEM_BU(TIMING_BEST_LAPS, timing) >> lap) & 1);
        if (lap == MEM_BU(TIMING_HIGHLIGHT_LAP, timing) &&
            (MEM_B(TIMING_MESSAGE_TIMER, timing) & 1) != 0) {
            set_color(draw, 0, 0, 255, 255);
        }
        set_position(draw, MEM_HU(PANEL_X, panel) + 21, MEM_HU(PANEL_Y, panel) + lap * 8 - 6);
        draw_text(draw, text, FONT_TIME);
    }
}

static int message_blink_visible(int32_t timer) {
    return timer > 0 && timer % 20 >= 11;
}

static void draw_laps_left(MessageDraw* draw, gpr panel, gpr timing, int32_t laps) {
    uint8_t* rdram = draw->rdram;
    set_color(draw, 0, 200, 0, 255);
    const int32_t remaining = laps - MEM_BU(TIMING_LAP, timing) + 1;
    if (remaining <= 0 || !message_blink_visible(MEM_B(TIMING_MESSAGE_TIMER, timing))) return;

    set_position(draw, MEM_H(PANEL_MESSAGE_X, panel), MEM_H(PANEL_MESSAGE_Y, panel));
    if (remaining == 1) {
        draw_text(draw, AERO_GUEST(0x80096C28u, 0x80094508u), FONT_MESSAGE);
        return;
    }
    draw_text(draw, MEM_W(remaining * 4, LAPS_LEFT_LABELS), FONT_MESSAGE);
    move_position(draw, 4, 3);
    draw_text(draw, AERO_GUEST(0x80096C34u, 0x80094514u), FONT_SMALL);
    move_position(draw, 4, 0);
    draw_text(draw, AERO_GUEST(0x80096C3Cu, 0x8009451Cu), FONT_SMALL);
}

static gpr format_lap_ordinal(MessageDraw* draw, gpr timing, int32_t lap) {
    uint8_t* rdram = draw->rdram;
    switch (lap) {
        case 1: return format_time(draw, &k_message_time, AERO_GUEST(0x80096C54u, 0x80094534u));
        case 2: return format_time(draw, &k_message_time, AERO_GUEST(0x80096C60u, 0x80094540u));
        case 3: return format_time(draw, &k_message_time, AERO_GUEST(0x80096C6Cu, 0x8009454Cu));
        default: break;
    }
    const gpr stack = draw->ctx->r29;
    const gpr text = ADD32(stack, 0x6C);
    MEM_W(0x10, stack) = MEM_W(k_message_time.seconds, stack);
    MEM_W(0x14, stack) = MEM_W(k_message_time.fraction, stack);
    aero_guest_call(rdram, draw->ctx, AERO_ADDR(0x8006BA04u, 0x8006D324u),
                    text, AERO_GUEST(0x80096C78u, 0x80094558u),
                    AERO_IS_JP ? MEM_BU(TIMING_LAP, timing) : lap,
                    MEM_W(k_message_time.minutes, stack));
    return text;
}

static void draw_finished_lap(MessageDraw* draw, gpr panel, gpr timing) {
    uint8_t* rdram = draw->rdram;
    set_color(draw, 0, 200, 0, 255);
    const int32_t lap = MEM_BU(TIMING_LAP, timing) - 1;
    if (lap <= 0 || !message_blink_visible(MEM_B(TIMING_MESSAGE_TIMER, timing))) return;

    split_time(draw, &k_message_time, MEM_W(TIMING_LAP_TIMES, timing));
    set_position(draw, MEM_H(PANEL_MESSAGE_X, panel) - 32, MEM_H(PANEL_MESSAGE_Y, panel));
    draw_text(draw, format_lap_ordinal(draw, timing, lap), FONT_MESSAGE);
    set_position(draw, MEM_H(PANEL_MESSAGE_X, panel), MEM_H(PANEL_MESSAGE_Y, panel) + 16);
    draw_text(draw, format_time(draw, &k_message_time, AERO_GUEST(0x80096C84u, 0x80094564u)),
              FONT_MESSAGE);
}

static int time_trial_layout(uint8_t* rdram) {
    return MEM_B(0, RACE_MODE) == 0 && MEM_BU(0, RACE_VARIANT) == 1;
}

void aero_draw_lap_times(uint8_t* rdram, recomp_context* ctx) {
    const gpr panel = ctx->r5;
    const gpr timing = ctx->r6;
    const int32_t laps = time_trial_layout(rdram) ? 5 : MEM_B(0, RACE_LAPS);
    MessageDraw draw = open_message(rdram, ctx, 0x98, 0x94);
    emit(&draw, 0xE7000000u, 0);
    emit(&draw, 0xFA000000u, 0xFFFFFFFFu);
    emit(&draw, 0xB900031Du, 0x00504240u);
    if (MEM_W(PANEL_SPRITE, panel) != 0) {
        draw_sprite(&draw, MEM_HU(PANEL_X, panel) - 57, MEM_HU(PANEL_Y, panel),
                    MEM_W(PANEL_SPRITE, panel), 0);
    }
    set_white(&draw);
    draw_lap_labels(&draw, panel, timing, laps);

    if (time_trial_layout(rdram)) {
        draw_trial_lap_times(&draw, panel, timing);
        aero_ws_message_begin(rdram, MEM_W(0, draw.cursor));
        draw_finished_lap(&draw, panel, timing);
    } else {
        draw_race_lap_times(&draw, panel, timing, laps);
        aero_ws_message_begin(rdram, MEM_W(0, draw.cursor));
        draw_laps_left(&draw, panel, timing, laps);
    }
    close_message(&draw);
}

static int results_alpha(MessageDraw* draw) {
    uint8_t* rdram = draw->rdram;
    const int32_t tick = MEM_W(0, RESULTS_TICK);
    if (MEM_W(0, RESULTS_ROUNDS) < MEM_W(0, RESULTS_PAGE)) {
        if (skip_pressed(draw)) {
            MEM_H(0, RACE_EXIT_WAIT) = 0;
        }
        return tick < RESULTS_FADE_FRAMES ? tick * 255 / RESULTS_FADE_FRAMES : 255;
    }
    if (tick < RESULTS_FADE_FRAMES) return tick * 255 / RESULTS_FADE_FRAMES;
    if (tick < RESULTS_FADE_OUT) {
        if (skip_pressed(draw)) {
            MEM_W(0, RACE_CLOCK) = (int32_t)((uint32_t)MEM_W(0, RACE_CLOCK) -
                (uint32_t)MEM_W(0, RESULTS_TICK) + RESULTS_FADE_OUT);
        }
        return 255;
    }
    if (tick < RESULTS_FADE_END) return (RESULTS_FADE_END - tick) * 255 / RESULTS_FADE_FRAMES;
    return 0;
}

void aero_draw_championship_results(uint8_t* rdram, recomp_context* ctx) {
    aero_ws_message_begin(rdram, MEM_W(0, ctx->r4));
    MessageDraw draw = open_message(rdram, ctx, 0x60, 0x58);
    if (MEM_W(0, RACE_CLOCK) == 1) {
        AERO_CALL(0x8001C268u, 0x8001CA04u);
    }
    const uint32_t clock = (uint32_t)MEM_W(0, RACE_CLOCK);
    MEM_W(0, RESULTS_PAGE) = (int32_t)(clock / RESULTS_PAGE_FRAMES);
    MEM_W(0, RESULTS_TICK) = (int32_t)(clock % RESULTS_PAGE_FRAMES);
    const int alpha = results_alpha(&draw) & 0xFF;

    emit(&draw, 0xED040080u, 0x004BC33Cu);
    MEM_W(0x10, ctx->r29) = 232;
    MEM_W(0x14, ctx->r29) = 7;
    MEM_W(0x18, ctx->r29) = 128;
    aero_guest_call(rdram, ctx, AERO_ADDR(0x80020EFCu, 0x800218E8u), draw.cursor, 16, 8, 304);

    const int32_t page = MEM_W(0, RESULTS_PAGE);
    ctx->r4 = draw.cursor;
    ctx->r5 = page;
    if (page > 0 && MEM_W(0, RESULTS_ROUNDS) >= page) {
        ctx->r6 = alpha;
        AERO_CALL(0x8001C29Cu, 0x8001CA38u);
    } else if (page != 0) {
        ctx->r6 = 255;
        AERO_CALL(0x8001C758u, 0x8001CF10u);
    }
    close_message(&draw);
    MEM_W(0, RESULTS_TICK) = MEM_W(0, RESULTS_TICK) + 1;
}

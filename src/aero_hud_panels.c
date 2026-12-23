#include "aero_hud_draw.h"
#include "aero_guest_math.h"
#include "aero_race.h"

#define CLOCK_PANEL       AERO_GUEST(0x8013FBD8u, 0x8013CC58u)
#define COURSE_MARKERS    AERO_GUEST(0x8013FBE8u, 0x8013CC68u)
#define FILL_COLOR        AERO_GUEST(0x8008B714u, 0x8008B2C4u)
#define FRAME_WIPES       AERO_GUEST(0x8008B724u, 0x8008B2D4u)
#define FONT_CLOCK        AERO_GUEST(0x8008C8CCu, 0x8008C46Cu)
#define FONT_CLOCK_SMALL  AERO_GUEST(0x8008C8D4u, 0x8008C474u)
#define CLOCK_FORMAT      AERO_GUEST(0x80096BE4u, 0x800944C4u)
#define CLOCK_SPLIT_UPPER AERO_GUEST(0x80096BF4u, 0x800944D4u)
#define CLOCK_SPLIT_LOWER AERO_GUEST(0x80096C00u, 0x800944E0u)
#define SPEED_FORMAT      AERO_GUEST(0x80096C94u, 0x80094574u)
#define RANK_FORMAT       AERO_GUEST(0x80096CA4u, 0x80094584u)
#define CAR_COUNT_FORMAT  AERO_GUEST(0x80096CA8u, 0x80094588u)

#define DRAW_FRAME_WIPE     AERO_ADDR(0x80021078u, 0x80021A64u)
#define DRAW_LAP_TIMES      AERO_ADDR(0x8001A020u, 0x8001AA6Cu)
#define DRAW_RACE_MESSAGE   AERO_ADDR(0x8001AB94u, 0x8001B628u)
#define DRAW_WRONG_WAY      AERO_ADDR(0x8001AC64u, 0x8001B6FCu)
#define DRAW_SPEED          AERO_ADDR(0x8001A750u, 0x8001B1BCu)
#define DRAW_SPEED_GAUGE    AERO_ADDR(0x8001A7FCu, 0x8001B290u)
#define DRAW_RANK           AERO_ADDR(0x8001ADC4u, 0x8001B858u)
#define DRAW_VIEW_SELECTOR  AERO_ADDR(0x8001B004u, 0x8001BAACu)
#define DRAW_ENERGY_GAUGE   AERO_ADDR(0x8001B35Cu, 0x8001BE04u)
#define DRAW_FILL_RECTANGLE AERO_ADDR(0x8001A9D4u, 0x8001B468u)
#define LOAD_SPRITE_TEXTURE AERO_ADDR(0x8001B58Cu, 0x8001C050u)
#define DRAW_DEMO_POSITION  0x8001BB20u

enum {
    RENDER_OPAQUE = 0x0C084000,
    RENDER_FILL = 0x0F0A4000,
    RENDER_BLEND = 0x00404240,
    RENDER_BLEND_EDGE = 0x00404340,
    RENDER_OVERLAY = 0x00504240,
    RENDER_OVERLAY_EDGE = 0x00504340,

    PANEL_SPEED_GAUGE = 0x04,
    PANEL_SPEED_TEXT = 0x24,
    PANEL_MESSAGE = 0xFC,
    PANEL_WRONG_WAY = 0x110,
    PANEL_WRONG_WAY_ACTIVE = 0x11C,
    PANEL_LAP_TIMES = 0x124,
    PANEL_RANK = 0x138,
    PANEL_VIEW_SELECTOR = 0x164,
    PANEL_ENERGY = 0x17C,

    RACE_FLAG_RESET_WIPES = 0x0020,
    WIPE_SIZE = 0x20,
    WIPE_COUNT = 2,
    WIPE_STEP = 0x1C,

    RACER_RANK_CHANGE = 0x50,
};

static gpr player_panel(uint8_t* rdram, int32_t player) {
    return MEM_W(player * 4, PLAYER_PANELS);
}

static void draw_element(HudDraw* draw, uint32_t function, int32_t player, int32_t element) {
    uint8_t* rdram = draw->rdram;
    const gpr panel = player_panel(rdram, player);
    aero_guest_call(rdram, draw->ctx, function, draw->holder, ADD32(panel, element), panel, 0);
}

static void draw_racer_element(HudDraw* draw, uint32_t function, int32_t player, int32_t element) {
    uint8_t* rdram = draw->rdram;
    aero_guest_call(rdram, draw->ctx, function, draw->holder, ADD32(player_panel(rdram, player), element),
                    aero_racer(player), 0);
}

static void draw_player_panel(HudDraw* draw, int32_t player, int with_selector) {
    uint8_t* rdram = draw->rdram;
    draw_racer_element(draw, DRAW_LAP_TIMES, player, PANEL_LAP_TIMES);
    draw_element(draw, DRAW_SPEED_GAUGE, player, PANEL_SPEED_GAUGE);
    draw_element(draw, DRAW_SPEED, player, PANEL_SPEED_TEXT);
    if (MEM_BU(PANEL_WRONG_WAY_ACTIVE, player_panel(rdram, player)) != 0 &&
        aero_race_outcome(rdram, player) == OUTCOME_NONE) {
        draw_element(draw, DRAW_WRONG_WAY, player, PANEL_WRONG_WAY);
    }
    draw_racer_element(draw, DRAW_RANK, player, PANEL_RANK);
    if (with_selector) draw_element(draw, DRAW_VIEW_SELECTOR, player, PANEL_VIEW_SELECTOR);
    draw_element(draw, DRAW_ENERGY_GAUGE, player, PANEL_ENERGY);
}

static int shows_demo_position(uint8_t* rdram) {
    const int32_t phase = MEM_W(0, SCENE_PHASE);
    return !AERO_IS_JP && aero_race_mode(rdram) == MODE_3 && (phase == PHASE_FINISHED || phase == 0);
}

void aero_draw_race_hud(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x58, HOLDER = 0x54 };
    HudDraw draw = hud_begin(rdram, ctx, ctx->r4, FRAME, HOLDER);
    draw_element(&draw, DRAW_RACE_MESSAGE, 0, PANEL_MESSAGE);
    if (aero_race_mode(rdram) == MODE_VERSUS) draw_element(&draw, DRAW_RACE_MESSAGE, 1, PANEL_MESSAGE);
    hud_text_white(&draw);
    hud_text_full_size(&draw);

    if ((MEM_HU(RACE_FLAGS, RACE_STATE) & RACE_FLAG_RESET_WIPES) != 0) {
        aero_clear_race_flags(rdram, RACE_FLAG_RESET_WIPES);
        for (int32_t i = 0; i < WIPE_COUNT; ++i) MEM_W(i * WIPE_SIZE + WIPE_STEP, FRAME_WIPES) = 0;
    }
    if ((MEM_HU(RACE_FLAGS, RACE_STATE) & RACE_FLAG_PAUSABLE) != 0) {
        const int versus = aero_race_mode(rdram) == MODE_VERSUS;
        draw_player_panel(&draw, 0, !versus);
        if (versus) draw_player_panel(&draw, 1, 0);
    } else if (shows_demo_position(rdram)) {
        aero_guest_call(rdram, ctx, DRAW_DEMO_POSITION, draw.holder, 0, 0, 0);
    }
    for (int32_t i = 0; i < WIPE_COUNT; ++i) {
        aero_guest_call(rdram, ctx, DRAW_FRAME_WIPE, draw.holder, ADD32(FRAME_WIPES, i * WIPE_SIZE), 0, 0);
    }
    hud_end(&draw);
}

static void draw_split_clock(HudDraw* draw, const HudTimeSlots* time) {
    uint8_t* rdram = draw->rdram;
    enum { UPPER_TEXT = 0x3C, LOWER_TEXT = 0x34, LINE_HEIGHT = 8 };
    const gpr upper = hud_stack(draw, UPPER_TEXT);
    const gpr stack = draw->ctx->r29;
    aero_guest_call(rdram, draw->ctx, SPRINTF, upper, CLOCK_SPLIT_UPPER, MEM_W(time->minutes, stack),
                    MEM_W(time->seconds, stack));
    hud_print(draw, upper, FONT_CLOCK);
    aero_guest_call(rdram, draw->ctx, AERO_ADDR(0x8001F6C8u, 0x8001FF78u), 0, LINE_HEIGHT, 0, 0);
    hud_print_format(draw, LOWER_TEXT, CLOCK_SPLIT_LOWER, MEM_W(time->milliseconds, stack), FONT_CLOCK_SMALL);
}

void aero_draw_race_clock(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x58, HOLDER = 0x54, TEXT = 0x3C, KIND = 0, X = 2, Y = 4, LABEL = 8, SINGLE_LINE = 0, SPLIT = 1 };
    static const HudTimeSlots slots = {0x50, 0x4C, 0x48};
    HudDraw draw = hud_begin(rdram, ctx, ctx->r4, FRAME, HOLDER);
    hud_split_time(&draw, &slots, MEM_W(RACE_ELAPSED, RACE_STATE));
    if ((MEM_HU(RACE_FLAGS, RACE_STATE) & RACE_FLAG_TIME_WARNING) != 0) {
        hud_text_color(&draw, 181, 96, 20, 255);
    } else {
        hud_text_white(&draw);
    }
    hud_pipe_sync(&draw);
    hud_primitive_color(&draw, 0xFFFFFFFFu);
    hud_render_mode(&draw, AERO_BRANCH(RENDER_OVERLAY, RENDER_BLEND));
    hud_text_position(&draw, MEM_HU(X, CLOCK_PANEL), MEM_HU(Y, CLOCK_PANEL));

    const uint32_t kind = MEM_BU(KIND, CLOCK_PANEL);
    if (kind == SINGLE_LINE) {
        const gpr text = hud_stack(&draw, TEXT);
        hud_format_time(&draw, &slots, text, CLOCK_FORMAT);
        hud_print(&draw, text, FONT_CLOCK);
        const gpr label = MEM_W(LABEL, CLOCK_PANEL);
        if (label != 0) hud_sprite(&draw, label, MEM_HU(X, CLOCK_PANEL) - 63, MEM_HU(Y, CLOCK_PANEL) + 7);
    } else if (kind == SPLIT) {
        draw_split_clock(&draw, &slots);
    }
    hud_end(&draw);
}

void aero_draw_course_markers(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x50, HOLDER = 0x48, X = 0, Y = 2, SPRITE = 4, CARS_START = 8 };
    enum { CAR_SIZE = 12, CAR_X = 0, CAR_Y = 2, CAR_COLOR = 4, CAR_SPRITE = 8 };
    HudDraw draw = hud_begin(rdram, ctx, ctx->r4, FRAME, HOLDER);
    hud_pipe_sync(&draw);
    hud_render_mode(&draw, RENDER_BLEND);
    hud_modulate_primitive(&draw);
    hud_primitive_color(&draw, 0xFFFFFFFFu);
    hud_sprite(&draw, MEM_W(SPRITE, COURSE_MARKERS), MEM_HU(X, COURSE_MARKERS), MEM_HU(Y, COURSE_MARKERS));
    for (int32_t i = MEM_BU(RACE_CAR_COUNT, RACE_STATE) - 1; i >= 0; --i) {
        const gpr marker = ADD32(COURSE_MARKERS, CARS_START + i * CAR_SIZE);
        hud_primitive_color(&draw, hud_load_color(rdram, ADD32(marker, CAR_COLOR)));
        hud_sprite(&draw, MEM_W(CAR_SPRITE, marker), MEM_HU(CAR_X, marker), MEM_HU(CAR_Y, marker));
    }
    hud_end(&draw);
}

void aero_draw_hud_sprite(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x70, HOLDER = 0x6C, FLIPPED = 0x10, S = 4, T = 6, WIDTH = 8, HEIGHT = 10 };
    const int flipped = MEM_W(FLIPPED, ctx->r29) != 0;
    const int32_t left = (uint16_t)ctx->r5;
    const int32_t top = (uint16_t)ctx->r6;
    const gpr sprite = ctx->r7;
    const int32_t right = left + MEM_H(WIDTH, sprite);
    const int32_t bottom = top + MEM_H(HEIGHT, sprite);
    HudDraw draw = hud_begin(rdram, ctx, ctx->r4, FRAME, HOLDER);
    hud_pipe_sync(&draw);
    hud_emit(&draw, 0xBA001402u, 0);
    hud_emit(&draw, 0xB6000000u, 0x001F3205u);
    hud_emit(&draw, 0xB7000000u, 0x00002000u);
    hud_emit(&draw, 0xBB000001u, AERO_BRANCH(0x80008000u, 0x08000800u));
    hud_emit(&draw, 0xBA000E02u, 0);
    hud_emit(&draw, 0xBA001301u, 0);
    hud_modulate_primitive(&draw);
    hud_emit(&draw, 0xB9000002u, 0);
    hud_emit(&draw, 0xBA000402u, 0x30);
    aero_guest_call(rdram, ctx, LOAD_SPRITE_TEXTURE, draw.holder, sprite, 0, 0);

    AeroDisplayList list = {rdram, MEM_W(0, draw.holder)};
    const uint32_t s = MEM_H(S, sprite) + (flipped ? MEM_H(WIDTH, sprite) : 0);
    const uint32_t t = MEM_H(T, sprite);
    aero_gfx_texture_rectangle(&list, left, top, right, bottom, s << 21 | (t << 5 & 0xFFFF),
                               flipped ? 0xFC000400u : 0x04000400u);
    aero_gfx_pipe_sync(&list);
    MEM_W(0, draw.holder) = (int32_t)list.cursor;
    hud_end(&draw);
}

void aero_draw_speed(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x28, HOLDER = 0x24, TEXT = 0x18, X = 2, Y = 4, SPEED = 0x10 };
    const gpr panel = ctx->r5;
    HudDraw draw = hud_begin(rdram, ctx, ctx->r4, FRAME, HOLDER);
    hud_text_color(&draw, 181, 96, 20, 255);
    hud_text_position(&draw, MEM_HU(X, panel) - 60, MEM_HU(Y, panel) + 19);
    const int32_t kilometers_per_hour = aero_double_to_integer((double)aero_guest_load_f32(rdram, panel, SPEED) * 3.6);
    hud_print_format(&draw, TEXT, SPEED_FORMAT, kilometers_per_hour, FONT_CLOCK);
    hud_end(&draw);
}

static void fill_rectangle(HudDraw* draw, uint32_t x, uint32_t y, int32_t width, int32_t height) {
    uint8_t* rdram = draw->rdram;
    MEM_W(0x10, draw->ctx->r29) = height;
    aero_guest_call(rdram, draw->ctx, DRAW_FILL_RECTANGLE, draw->holder, (uint16_t)x, (uint16_t)y, width);
}

void aero_draw_speed_gauge(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x48, HOLDER = 0x44, LENGTH = 112, THICKNESS = 6 };
    enum { X = 0, Y = 2, BAR_X = 0x0C, BAR_Y = 0x0E, PERCENT = 0x12, COLOR = 0x14, FRONT = 0x18, BACK = 0x1C };
    const gpr gauge = ctx->r5;
    const gpr frame_color = ctx->r6;
    HudDraw draw = hud_begin(rdram, ctx, ctx->r4, FRAME, HOLDER);
    const uint16_t bar_x = (uint16_t)(MEM_HU(X, gauge) + MEM_H(BAR_X, gauge));
    const uint16_t bar_y = (uint16_t)(MEM_HU(Y, gauge) + MEM_H(BAR_Y, gauge));
    hud_pipe_sync(&draw);
    hud_render_mode(&draw, RENDER_OPAQUE);
    hud_primitive_color(&draw, 0xFFFFFFFFu);
    hud_sprite(&draw, MEM_W(BACK, gauge), bar_x, bar_y);
    for (int32_t i = 0; i < 4; ++i) MEM_B(i * 4, FILL_COLOR) = MEM_B(COLOR + i, gauge);
    fill_rectangle(&draw, bar_x, bar_y, (int16_t)(MEM_H(PERCENT, gauge) * LENGTH / 100), THICKNESS);
    hud_pipe_sync(&draw);
    hud_render_mode(&draw, RENDER_OVERLAY_EDGE);
    hud_primitive_color(&draw, hud_load_color(rdram, frame_color));
    hud_sprite(&draw, MEM_W(FRONT, gauge), MEM_HU(X, gauge), MEM_HU(Y, gauge));
    hud_end(&draw);
}

static void begin_flat_fill(AeroDisplayList* list) {
    aero_gfx(list, 0xBB000000u, 0x08000800u);
    aero_gfx(list, 0xBA000E02u, 0);
    aero_gfx(list, 0xBA001301u, 0);
    aero_gfx(list, 0xB900031Du, RENDER_FILL);
    aero_gfx(list, 0xFCFFFFFFu, 0xFFFDF6FBu);
    aero_gfx(list, 0xB9000002u, 0);
    aero_gfx(list, 0xBA000402u, 0x30);
}

void aero_fill_hud_rectangle(uint8_t* rdram, recomp_context* ctx) {
    enum { HEIGHT = 0x10 };
    const gpr holder = ctx->r4;
    const int32_t left = (uint16_t)ctx->r5;
    const int32_t top = (uint16_t)ctx->r6;
    const int32_t right = left + (int16_t)ctx->r7;
    AeroDisplayList list = {rdram, MEM_W(0, holder)};
    aero_gfx_pipe_sync(&list);
    aero_gfx(&list, 0xBA001402u, 0);
    begin_flat_fill(&list);
    aero_gfx(&list, 0xFA000000u, aero_rgba(MEM_BU(0, FILL_COLOR), MEM_BU(4, FILL_COLOR), MEM_BU(8, FILL_COLOR),
                                           MEM_BU(12, FILL_COLOR)));
    aero_gfx_texture_rectangle(&list, left, top, right, top + (int16_t)MEM_W(HEIGHT, ctx->r29), 0, 0x04000400u);
    MEM_W(0, holder) = (int32_t)list.cursor;
}

static void set_rank_color(HudDraw* draw, int32_t change) {
    if (change % 2 == 0) hud_text_white(draw);
    else if (change > 0) hud_text_color(draw, 0, 21, 174, 255);
    else hud_text_color(draw, 181, 96, 20, 255);
}

void aero_draw_rank(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x48, HOLDER = 0x44, TEXT = 0x40 };
    enum { X = 0, Y = 2, RANK_FONT = 0x0C, COUNT_FONT = 0x10, SEPARATOR = 0x14, LABEL = 0x18 };
    const int32_t mode = aero_race_mode(rdram);
    if (mode == MODE_TIME_TRIAL && MEM_BU(SETUP_GHOST_MODE, RACE_SETUP) == 0) return;
    if (mode == MODE_4 || mode == MODE_2) return;
    const gpr panel = ctx->r5;
    const gpr racer = ctx->r6;
    HudDraw draw = hud_begin(rdram, ctx, ctx->r4, FRAME, HOLDER);
    set_rank_color(&draw, MEM_B(RACER_RANK_CHANGE, racer));
    hud_text_position(&draw, MEM_HU(X, panel), MEM_HU(Y, panel));
    const gpr text = hud_stack(&draw, TEXT);
    aero_guest_call(rdram, ctx, SPRINTF, text, RANK_FORMAT, MEM_BU(RACER_RANK, racer), 0);
    hud_print(&draw, text, MEM_W(RANK_FONT, panel));
    hud_text_white(&draw);
    hud_text_position(&draw, MEM_HU(X, panel) + 42, MEM_HU(Y, panel) + 16);
    aero_guest_call(rdram, ctx, SPRINTF, text, CAR_COUNT_FORMAT, MEM_BU(RACE_CAR_COUNT, RACE_STATE), 0);
    hud_print(&draw, text, MEM_W(COUNT_FONT, panel));
    hud_pipe_sync(&draw);
    hud_primitive_color(&draw, 0xFFFFFFFFu);
    hud_render_mode(&draw, RENDER_OVERLAY);
    hud_sprite(&draw, MEM_W(SEPARATOR, panel), MEM_HU(X, panel) + 30, MEM_HU(Y, panel) + 16);
    const gpr label = MEM_W(LABEL, panel);
    if (label != 0) hud_sprite(&draw, label, MEM_HU(X, panel) + 31, MEM_HU(Y, panel) + 4);
    hud_end(&draw);
}

static void draw_selector_cursor(HudDraw* draw, gpr selector, int32_t selected_offset) {
    enum { WIDTH = 29, HEIGHT = 5, SPACING = 7, BLINK_STEP = 85 };
    uint8_t* rdram = draw->rdram;
    AeroDisplayList list = {rdram, MEM_W(0, draw->holder)};
    aero_gfx_pipe_sync(&list);
    begin_flat_fill(&list);
    const uint32_t level = ((uint32_t)MEM_W(RACE_CLOCK, RACE_STATE) & 3) * BLINK_STEP;
    aero_gfx(&list, 0xFA000000u, aero_rgba(level, level, 255, 255));
    const int32_t left = MEM_HU(0, selector) + 3;
    const int32_t top = MEM_HU(2, selector) + MEM_B(selected_offset, selector) * SPACING + 3;
    aero_gfx_texture_rectangle(&list, left, top, left + WIDTH, top + HEIGHT, 0, 0x04000400u);
    aero_gfx_pipe_sync(&list);
    MEM_W(0, draw->holder) = (int32_t)list.cursor;
}

void aero_draw_view_selector(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x90, HOLDER = 0x8C, X = 0, Y = 2, SELECTED = 0x0C, BACK = 0x10, FRONT = 0x14 };
    const gpr selector = ctx->r5;
    HudDraw draw = hud_begin(rdram, ctx, ctx->r4, FRAME, HOLDER);
    hud_pipe_sync(&draw);
    hud_render_mode(&draw, RENDER_OPAQUE);
    hud_modulate_primitive(&draw);
    hud_primitive_color(&draw, 0xFFFFFFFFu);
    hud_sprite(&draw, MEM_W(BACK, selector), MEM_HU(X, selector) + 2, MEM_HU(Y, selector) + 3);
    draw_selector_cursor(&draw, selector, SELECTED);
    hud_render_mode(&draw, RENDER_BLEND);
    hud_modulate_primitive(&draw);
    hud_primitive_color(&draw, 0xFFFFFFFFu);
    hud_sprite(&draw, MEM_W(FRONT, selector), MEM_HU(X, selector), MEM_HU(Y, selector));
    hud_end(&draw);
}

void aero_draw_energy_gauge(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x58, HOLDER = 0x54, WIDTH = 6, HEIGHT = 43 };
    enum { FRONT_X = 0x04, LABEL_X = 0x08, BAR_X = 0x0C, ENERGY = 0x10, FRONT = 0x14, LABEL = 0x18, BACK = 0x1C };
    const gpr gauge = ctx->r5;
    const gpr label_color = ctx->r6;
    HudDraw draw = hud_begin(rdram, ctx, ctx->r4, FRAME, HOLDER);
    hud_pipe_sync(&draw);
    hud_render_mode(&draw, RENDER_OPAQUE);
    hud_modulate_primitive(&draw);
    hud_primitive_color(&draw, 0xFFFFFFFFu);
    hud_sprite(&draw, MEM_W(BACK, gauge), MEM_HU(BAR_X, gauge), MEM_HU(BAR_X + 2, gauge));
    const int32_t level = aero_double_to_integer((double)aero_guest_load_f32(rdram, gauge, ENERGY) * (double)HEIGHT / 100.0);
    fill_rectangle(&draw, MEM_HU(BAR_X, gauge), MEM_HU(BAR_X + 2, gauge) - (uint32_t)level + HEIGHT, WIDTH, level);
    hud_pipe_sync(&draw);
    hud_primitive_color(&draw, 0xFFFFFFFFu);
    hud_render_mode(&draw, RENDER_BLEND_EDGE);
    hud_sprite(&draw, MEM_W(FRONT, gauge), MEM_HU(FRONT_X, gauge), MEM_HU(FRONT_X + 2, gauge));
    hud_pipe_sync(&draw);
    hud_render_mode(&draw, RENDER_BLEND_EDGE);
    hud_primitive_color(&draw, hud_load_color(rdram, label_color));
    hud_sprite(&draw, MEM_W(LABEL, gauge), MEM_HU(LABEL_X, gauge), MEM_HU(LABEL_X + 2, gauge));
    hud_end(&draw);
}

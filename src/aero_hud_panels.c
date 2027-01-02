#include "aero_hud_draw.h"
#include "aero_guest_math.h"
#include "aero_hud_capture.h"
#include "aero_hud_telemetry.h"
#include "aero_race.h"
#include "aero_race_options.h"

#define TEXT_AMBER 181, 96, 20, 255
#define TEXT_BLUE  0, 21, 174, 255

enum {
    RENDER_OPAQUE = 0x0C084000,

    FRAME_WIPE_SIZE = 0x20,
    FRAME_WIPE_COUNT = 2,
    FRAME_WIPE_STEP = 0x1C,
    FILL_COLOR_STRIDE = 4,
};

static gpr player_panel(uint8_t* rdram, int32_t player) {
    return ELEMENT_W(PLAYER_PANELS, player);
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
    draw_racer_element(draw, AERO_ENTRY(aero_draw_lap_times), player, HUD_LAP_TIMES);
    draw_element(draw, AERO_ENTRY(aero_draw_damage_gauge), player, HUD_DAMAGE);
    draw_element(draw, AERO_ENTRY(aero_draw_speed), player, HUD_SPEEDOMETER);
    if (MEM_BU(HUD_WRONG_WAY_TURN, player_panel(rdram, player)) != 0 &&
        aero_race_outcome(rdram, player) == OUTCOME_NONE) {
        draw_element(draw, AERO_ENTRY(aero_draw_wrong_way), player, HUD_WRONG_WAY);
    }
    draw_racer_element(draw, AERO_ENTRY(aero_draw_rank), player, HUD_RANK);
    if (with_selector) draw_element(draw, AERO_ENTRY(aero_draw_view_selector), player, HUD_VIEW_SELECTOR);
    draw_element(draw, AERO_ENTRY(aero_draw_temperature_gauge), player, HUD_TEMPERATURE);
}

static int shows_demo_position(uint8_t* rdram) {
    const int32_t phase = GLOBAL_W(SCENE_PHASE);
    return !AERO_IS_JP && aero_race_mode(rdram) == RACE_MODE_CHAMPIONSHIP &&
           (phase == PHASE_FINISHED || phase == PHASE_NONE);
}

void aero_draw_race_hud(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x58, HOLDER = 0x54 };
    HudDraw draw = hud_begin(rdram, ctx, ctx->r4, FRAME, HOLDER);
    draw_element(&draw, AERO_ENTRY(aero_draw_race_message), 0, HUD_MESSAGE);
    if (aero_race_mode(rdram) == RACE_MODE_VERSUS)
        draw_element(&draw, AERO_ENTRY(aero_draw_race_message), 1, HUD_MESSAGE);
    hud_text_white(&draw);
    hud_text_full_size(&draw);

    if ((MEM_HU(RACE_FLAGS, RACE_STATE) & RACE_FLAG_RESET_WIPES) != 0) {
        aero_clear_race_flags(rdram, RACE_FLAG_RESET_WIPES);
        for (int32_t i = 0; i < FRAME_WIPE_COUNT; ++i) MEM_W(i * FRAME_WIPE_SIZE + FRAME_WIPE_STEP, FRAME_WIPES) = 0;
    }
    if ((MEM_HU(RACE_FLAGS, RACE_STATE) & RACE_FLAG_PAUSABLE) != 0) {
        const int versus = aero_race_mode(rdram) == RACE_MODE_VERSUS;
        if (aero_hud_is_classic()) {
            draw_player_panel(&draw, 0, !versus);
            if (versus) draw_player_panel(&draw, 1, 0);
        } else {
            aero_hud_capture(rdram);
        }
    } else if (shows_demo_position(rdram)) {
        aero_guest_call(rdram, ctx, AERO_ENTRY_US(aero_draw_final_position), draw.holder, 0, 0, 0);
    }
    for (int32_t i = 0; i < FRAME_WIPE_COUNT; ++i) {
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_draw_frame_wipe), draw.holder,
                        ADD32(FRAME_WIPES, i * FRAME_WIPE_SIZE), 0, 0);
    }
    hud_end(&draw);
}

static void draw_split_clock(HudDraw* draw, const HudTimeSlots* time) {
    uint8_t* rdram = draw->rdram;
    enum { UPPER_TEXT = 0x3C, LOWER_TEXT = 0x34, LINE_HEIGHT = 8 };
    const gpr upper = hud_stack(draw, UPPER_TEXT);
    const gpr stack = draw->ctx->r29;
    aero_guest_call(rdram, draw->ctx, AERO_ENTRY(aero_format_text), upper, CLOCK_SPLIT_UPPER,
                    MEM_W(time->minutes, stack), MEM_W(time->seconds, stack));
    hud_print(draw, upper, FONT_CLOCK);
    aero_guest_call(rdram, draw->ctx, AERO_ENTRY(aero_move_text_position), 0, LINE_HEIGHT, 0, 0);
    hud_print_format(draw, LOWER_TEXT, CLOCK_SPLIT_LOWER, MEM_W(time->milliseconds, stack), FONT_TIME);
}

void aero_draw_race_clock(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x58, HOLDER = 0x54, TEXT = 0x3C, LABEL_LEFT = 63, LABEL_DOWN = 7 };
    static const HudTimeSlots slots = {0x50, 0x4C, 0x48};
    if (!aero_hud_is_classic()) return;
    HudDraw draw = hud_begin(rdram, ctx, ctx->r4, FRAME, HOLDER);
    hud_split_time(&draw, &slots, MEM_W(RACE_ELAPSED, RACE_STATE));
    if ((MEM_HU(RACE_FLAGS, RACE_STATE) & RACE_FLAG_TIME_WARNING) != 0) {
        hud_text_color(&draw, TEXT_AMBER);
    } else {
        hud_text_white(&draw);
    }
    hud_pipe_sync(&draw);
    hud_primitive_color(&draw, HUD_WHITE);
    hud_render_mode(&draw, AERO_BRANCH(RENDER_BLENDED, RENDER_BLENDED_FIRST_CYCLE));
    hud_text_position(&draw, MEM_HU(CLOCK_X, CLOCK_PANEL), MEM_HU(CLOCK_Y, CLOCK_PANEL));

    const uint32_t split = MEM_BU(CLOCK_SPLIT, CLOCK_PANEL);
    if (split == 0) {
        const gpr text = hud_stack(&draw, TEXT);
        hud_format_time(&draw, &slots, text, CLOCK_FORMAT);
        hud_print(&draw, text, FONT_CLOCK);
        const gpr label = MEM_W(CLOCK_LABEL, CLOCK_PANEL);
        if (label != 0)
            hud_sprite(&draw, label, MEM_HU(CLOCK_X, CLOCK_PANEL) - LABEL_LEFT,
                       MEM_HU(CLOCK_Y, CLOCK_PANEL) + LABEL_DOWN);
    } else if (split == 1) {
        draw_split_clock(&draw, &slots);
    }
    hud_end(&draw);
}

void aero_draw_minimap(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x50, HOLDER = 0x48 };
    if (!aero_hud_is_classic()) return;
    HudDraw draw = hud_begin(rdram, ctx, ctx->r4, FRAME, HOLDER);
    hud_pipe_sync(&draw);
    hud_render_mode(&draw, RENDER_BLENDED_FIRST_CYCLE);
    hud_modulate_primitive(&draw);
    hud_primitive_color(&draw, HUD_WHITE);
    hud_turned_sprite(&draw, MEM_W(MINIMAP_PICTURE, MINIMAP), MEM_HU(MINIMAP_X, MINIMAP),
                      MEM_HU(MINIMAP_Y, MINIMAP), aero_mirror_active(rdram));
    for (int32_t i = MEM_BU(RACE_CAR_COUNT, RACE_STATE) - 1; i >= 0; --i) {
        const gpr marker = ADD32(MINIMAP, MINIMAP_MARKERS + i * MINIMAP_MARKER_SIZE);
        hud_primitive_color(&draw, hud_load_color(rdram, ADD32(marker, MINIMAP_MARKER_COLOR)));
        hud_sprite(&draw, MEM_W(MINIMAP_MARKER_PICTURE, marker), MEM_HU(MINIMAP_MARKER_X, marker),
                   MEM_HU(MINIMAP_MARKER_Y, marker));
    }
    hud_end(&draw);
}

void aero_draw_hud_sprite(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x70, HOLDER = 0x6C, S = 4, T = 6, WIDTH = 8, HEIGHT = 10 };
    const int flipped = MEM_W(STACK_ARGUMENT(4), ctx->r29) != 0;
    const int32_t left = (uint16_t)ctx->r5;
    const int32_t top = (uint16_t)ctx->r6;
    const gpr sprite = ctx->r7;
    const int32_t right = left + MEM_H(WIDTH, sprite);
    const int32_t bottom = top + MEM_H(HEIGHT, sprite);
    HudDraw draw = hud_begin(rdram, ctx, ctx->r4, FRAME, HOLDER);
    hud_pipe_sync(&draw);
    hud_emit(&draw, GFX_SET_CYCLE_TYPE, CYCLE_TYPE_ONE);
    hud_emit(&draw, GFX_CLEAR_GEOMETRY_MODE, GEOMETRY_ALL_FLAGS);
    hud_emit(&draw, GFX_SET_GEOMETRY_MODE, GEOMETRY_CULL_BACK);
    hud_emit(&draw, GFX_SET_TEXTURE_SCALE, AERO_BRANCH(TEXTURE_SCALE_HALF, TEXTURE_SCALE_THIRTY_SECOND));
    hud_emit(&draw, GFX_SET_TEXTURE_PALETTE_MODE, PALETTE_MODE_OFF);
    hud_emit(&draw, GFX_SET_TEXTURE_PERSPECTIVE, 0);
    hud_modulate_primitive(&draw);
    hud_emit(&draw, GFX_SET_ALPHA_COMPARE, ALPHA_COMPARE_OFF);
    hud_emit(&draw, GFX_SET_ALPHA_DITHER, ALPHA_DITHER_OFF);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_load_sprite_texture), draw.holder, sprite, 0, 0);

    AeroDisplayList list = {rdram, POINTEE_W(draw.holder)};
    const uint32_t s = MEM_H(S, sprite) + (flipped ? MEM_H(WIDTH, sprite) : 0);
    const uint32_t t = MEM_H(T, sprite);
    aero_gfx_texture_rectangle(&list, left, top, right, bottom, s << 21 | (t << 5 & 0xFFFF),
                               flipped ? STEP_MIRRORED : STEP_ONE_TEXEL);
    aero_gfx_pipe_sync(&list);
    POINTEE_W(draw.holder) = (int32_t)list.cursor;
    hud_end(&draw);
}

void aero_draw_speed(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x28, HOLDER = 0x24, TEXT = 0x18, TEXT_LEFT = 60, TEXT_DOWN = 19 };
    enum {
        X = HUD_SPEEDOMETER_X - HUD_SPEEDOMETER,
        Y = HUD_SPEEDOMETER_Y - HUD_SPEEDOMETER,
        SPEED = HUD_SPEED - HUD_SPEEDOMETER,
    };
    const gpr panel = ctx->r5;
    HudDraw draw = hud_begin(rdram, ctx, ctx->r4, FRAME, HOLDER);
    hud_text_color(&draw, TEXT_AMBER);
    hud_text_position(&draw, MEM_HU(X, panel) - TEXT_LEFT, MEM_HU(Y, panel) + TEXT_DOWN);
    const int32_t kilometers_per_hour = aero_double_to_integer((double)aero_guest_load_f32(rdram, panel, SPEED) * 3.6);
    hud_print_format(&draw, TEXT, SPEED_FORMAT, kilometers_per_hour, FONT_CLOCK);
    hud_end(&draw);
}

static void fill_rectangle(HudDraw* draw, uint32_t x, uint32_t y, int32_t width, int32_t height) {
    uint8_t* rdram = draw->rdram;
    MEM_W(STACK_ARGUMENT(4), draw->ctx->r29) = height;
    aero_guest_call(rdram, draw->ctx, AERO_ENTRY(aero_fill_hud_rectangle), draw->holder, (uint16_t)x, (uint16_t)y,
                    width);
}

void aero_draw_damage_gauge(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x48, HOLDER = 0x44, LENGTH = 112, THICKNESS = 6 };
    enum {
        X = HUD_ANCHOR_X,
        Y = HUD_ANCHOR_Y,
        BAR_X = HUD_DAMAGE_BAR_X - HUD_DAMAGE,
        BAR_Y = HUD_DAMAGE_BAR_Y - HUD_DAMAGE,
        PERCENT = HUD_DAMAGE_SHOWN - HUD_DAMAGE,
        COLOR = HUD_DAMAGE_COLOR - HUD_DAMAGE,
        PICTURE = HUD_DAMAGE_FRAME - HUD_DAMAGE,
        BAR = HUD_DAMAGE_BAR - HUD_DAMAGE,
    };
    const gpr gauge = ctx->r5;
    const gpr frame_color = ctx->r6;
    HudDraw draw = hud_begin(rdram, ctx, ctx->r4, FRAME, HOLDER);
    const uint16_t bar_x = (uint16_t)(MEM_HU(X, gauge) + MEM_H(BAR_X, gauge));
    const uint16_t bar_y = (uint16_t)(MEM_HU(Y, gauge) + MEM_H(BAR_Y, gauge));
    hud_pipe_sync(&draw);
    hud_render_mode(&draw, RENDER_OPAQUE);
    hud_primitive_color(&draw, HUD_WHITE);
    hud_sprite(&draw, MEM_W(BAR, gauge), bar_x, bar_y);
    for (int32_t i = 0; i < COLOR_SIZE; ++i) MEM_B(i * FILL_COLOR_STRIDE, FILL_COLOR) = MEM_B(COLOR + i, gauge);
    fill_rectangle(&draw, bar_x, bar_y, (int16_t)(MEM_H(PERCENT, gauge) * LENGTH / 100), THICKNESS);
    hud_pipe_sync(&draw);
    hud_render_mode(&draw, RENDER_CLOUD);
    hud_primitive_color(&draw, hud_load_color(rdram, frame_color));
    hud_sprite(&draw, MEM_W(PICTURE, gauge), MEM_HU(X, gauge), MEM_HU(Y, gauge));
    hud_end(&draw);
}

static void begin_flat_fill(AeroDisplayList* list) {
    aero_gfx(list, GFX_DISABLE_TEXTURE, TEXTURE_SCALE_THIRTY_SECOND);
    aero_gfx(list, GFX_SET_TEXTURE_PALETTE_MODE, PALETTE_MODE_OFF);
    aero_gfx(list, GFX_SET_TEXTURE_PERSPECTIVE, 0);
    aero_gfx(list, GFX_SET_RENDER_MODE, RENDER_SOLID);
    aero_gfx(list, GFX_SET_COMBINE | COMBINE_WITHOUT_MULTIPLY, COMBINE_PRIMITIVE_COLOR);
    aero_gfx(list, GFX_SET_ALPHA_COMPARE, ALPHA_COMPARE_OFF);
    aero_gfx(list, GFX_SET_ALPHA_DITHER, ALPHA_DITHER_OFF);
}

static uint32_t fill_component(uint8_t* rdram, int32_t component) {
    return MEM_BU(component * FILL_COLOR_STRIDE, FILL_COLOR);
}

void aero_fill_hud_rectangle(uint8_t* rdram, recomp_context* ctx) {
    const gpr holder = ctx->r4;
    const int32_t left = (uint16_t)ctx->r5;
    const int32_t top = (uint16_t)ctx->r6;
    const int32_t right = left + (int16_t)ctx->r7;
    AeroDisplayList list = {rdram, POINTEE_W(holder)};
    aero_gfx_pipe_sync(&list);
    aero_gfx(&list, GFX_SET_CYCLE_TYPE, CYCLE_TYPE_ONE);
    begin_flat_fill(&list);
    aero_gfx(&list, GFX_SET_PRIMITIVE_COLOR,
             aero_rgba(fill_component(rdram, COLOR_RED), fill_component(rdram, COLOR_GREEN),
                       fill_component(rdram, COLOR_BLUE), fill_component(rdram, COLOR_ALPHA)));
    aero_gfx_texture_rectangle(&list, left, top, right, top + (int16_t)MEM_W(STACK_ARGUMENT(4), ctx->r29), 0,
                               STEP_ONE_TEXEL);
    POINTEE_W(holder) = (int32_t)list.cursor;
}

static void set_rank_color(HudDraw* draw, int32_t change) {
    if (change % 2 == 0) hud_text_white(draw);
    else if (change > 0) hud_text_color(draw, TEXT_BLUE);
    else hud_text_color(draw, TEXT_AMBER);
}

void aero_draw_rank(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x48, HOLDER = 0x44, TEXT = 0x40 };
    enum {
        X = HUD_ANCHOR_X,
        Y = HUD_ANCHOR_Y,
        RANK_FONT = HUD_RANK_FONT - HUD_RANK,
        COUNT_FONT = HUD_RANK_COUNT_FONT - HUD_RANK,
        SEPARATOR = HUD_RANK_SEPARATOR - HUD_RANK,
        LABEL = HUD_RANK_LABEL - HUD_RANK,
    };
    const int32_t mode = aero_race_mode(rdram);
    if (mode == RACE_MODE_TIME_ATTACK && MEM_BU(SETUP_GHOST_SOURCE, RACE_SETUP) == GHOST_SOURCE_NONE) return;
    if (mode == RACE_MODE_CHAMPIONSHIP_QUALIFYING || mode == RACE_MODE_SINGLE_QUALIFYING) return;
    const gpr panel = ctx->r5;
    const gpr racer = ctx->r6;
    HudDraw draw = hud_begin(rdram, ctx, ctx->r4, FRAME, HOLDER);
    set_rank_color(&draw, MEM_B(RACER_RANK_CHANGE, racer));
    hud_text_position(&draw, MEM_HU(X, panel), MEM_HU(Y, panel));
    const gpr text = hud_stack(&draw, TEXT);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_format_text), text, HUD_PANELS_RANK_FORMAT, MEM_BU(RACER_RANK, racer),
                    0);
    hud_print(&draw, text, MEM_W(RANK_FONT, panel));
    hud_text_white(&draw);
    hud_text_position(&draw, MEM_HU(X, panel) + 42, MEM_HU(Y, panel) + 16);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_format_text), text, CAR_COUNT_FORMAT,
                    MEM_BU(RACE_CAR_COUNT, RACE_STATE), 0);
    hud_print(&draw, text, MEM_W(COUNT_FONT, panel));
    hud_pipe_sync(&draw);
    hud_primitive_color(&draw, HUD_WHITE);
    hud_render_mode(&draw, RENDER_BLENDED);
    hud_sprite(&draw, MEM_W(SEPARATOR, panel), MEM_HU(X, panel) + 30, MEM_HU(Y, panel) + 16);
    const gpr label = MEM_W(LABEL, panel);
    if (label != 0) hud_sprite(&draw, label, MEM_HU(X, panel) + 31, MEM_HU(Y, panel) + 4);
    hud_end(&draw);
}

static void draw_selector_cursor(HudDraw* draw, gpr selector, int32_t selected_offset) {
    enum { WIDTH = 29, HEIGHT = 5, SPACING = 7, INSET = 3, BLINK_STEP = 85 };
    uint8_t* rdram = draw->rdram;
    AeroDisplayList list = {rdram, POINTEE_W(draw->holder)};
    aero_gfx_pipe_sync(&list);
    begin_flat_fill(&list);
    const uint32_t level = ((uint32_t)MEM_W(RACE_CLOCK, RACE_STATE) & 3) * BLINK_STEP;
    aero_gfx(&list, GFX_SET_PRIMITIVE_COLOR, aero_rgba(level, level, 255, 255));
    const int32_t left = MEM_HU(HUD_ANCHOR_X, selector) + INSET;
    const int32_t top = MEM_HU(HUD_ANCHOR_Y, selector) + MEM_B(selected_offset, selector) * SPACING + INSET;
    aero_gfx_texture_rectangle(&list, left, top, left + WIDTH, top + HEIGHT, 0, STEP_ONE_TEXEL);
    aero_gfx_pipe_sync(&list);
    POINTEE_W(draw->holder) = (int32_t)list.cursor;
}

void aero_draw_view_selector(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x90, HOLDER = 0x8C };
    enum {
        X = HUD_ANCHOR_X,
        Y = HUD_ANCHOR_Y,
        SELECTED = HUD_SELECTED_VIEW - HUD_VIEW_SELECTOR,
        BACKGROUND = HUD_VIEW_BACKGROUND - HUD_VIEW_SELECTOR,
        LABELS = HUD_VIEW_LABELS - HUD_VIEW_SELECTOR,
    };
    const gpr selector = ctx->r5;
    HudDraw draw = hud_begin(rdram, ctx, ctx->r4, FRAME, HOLDER);
    hud_pipe_sync(&draw);
    hud_render_mode(&draw, RENDER_OPAQUE);
    hud_modulate_primitive(&draw);
    hud_primitive_color(&draw, HUD_WHITE);
    hud_sprite(&draw, MEM_W(BACKGROUND, selector), MEM_HU(X, selector) + 2, MEM_HU(Y, selector) + 3);
    draw_selector_cursor(&draw, selector, SELECTED);
    hud_render_mode(&draw, RENDER_BLENDED_FIRST_CYCLE);
    hud_modulate_primitive(&draw);
    hud_primitive_color(&draw, HUD_WHITE);
    hud_sprite(&draw, MEM_W(LABELS, selector), MEM_HU(X, selector), MEM_HU(Y, selector));
    hud_end(&draw);
}

void aero_draw_temperature_gauge(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x58, HOLDER = 0x54, WIDTH = 6, HEIGHT = 43 };
    enum {
        FRAME_X = HUD_TEMPERATURE_FRAME_X - HUD_TEMPERATURE,
        LABEL_X = HUD_TEMPERATURE_LABEL_X - HUD_TEMPERATURE,
        BAR_X = HUD_TEMPERATURE_BAR_X - HUD_TEMPERATURE,
        HEAT = HUD_HEAT - HUD_TEMPERATURE,
        PICTURE = HUD_TEMPERATURE_FRAME - HUD_TEMPERATURE,
        LABEL = HUD_TEMPERATURE_LABEL - HUD_TEMPERATURE,
        BAR = HUD_TEMPERATURE_BAR - HUD_TEMPERATURE,
        X_TO_Y = HUD_ANCHOR_Y - HUD_ANCHOR_X,
    };
    const gpr gauge = ctx->r5;
    const gpr label_color = ctx->r6;
    HudDraw draw = hud_begin(rdram, ctx, ctx->r4, FRAME, HOLDER);
    hud_pipe_sync(&draw);
    hud_render_mode(&draw, RENDER_OPAQUE);
    hud_modulate_primitive(&draw);
    hud_primitive_color(&draw, HUD_WHITE);
    hud_sprite(&draw, MEM_W(BAR, gauge), MEM_HU(BAR_X, gauge), MEM_HU(BAR_X + X_TO_Y, gauge));
    const int32_t level =
        aero_double_to_integer((double)aero_guest_load_f32(rdram, gauge, HEAT) * (double)HEIGHT / 100.0);
    fill_rectangle(&draw, MEM_HU(BAR_X, gauge), MEM_HU(BAR_X + X_TO_Y, gauge) - (uint32_t)level + HEIGHT, WIDTH, level);
    hud_pipe_sync(&draw);
    hud_primitive_color(&draw, HUD_WHITE);
    hud_render_mode(&draw, RENDER_CLOUD_FIRST);
    hud_sprite(&draw, MEM_W(PICTURE, gauge), MEM_HU(FRAME_X, gauge), MEM_HU(FRAME_X + X_TO_Y, gauge));
    hud_pipe_sync(&draw);
    hud_render_mode(&draw, RENDER_CLOUD_FIRST);
    hud_primitive_color(&draw, hud_load_color(rdram, label_color));
    hud_sprite(&draw, MEM_W(LABEL, gauge), MEM_HU(LABEL_X, gauge), MEM_HU(LABEL_X + X_TO_Y, gauge));
    hud_end(&draw);
}

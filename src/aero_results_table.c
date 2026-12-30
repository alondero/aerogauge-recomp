#include "aero_results_screen.h"

enum {
    ROW_SPACING = 19,
    SLIDE_FRAMES = 10,
    SLIDE_PIXELS = 13,
    PANEL_REST_X = 0xA5,
    PANEL_TOP = 0x16,
};

static const AeroCombine k_usa_name_blend = {0x11FE23u, 0xFFFFF3F9u};
static const AeroCombine k_japan_name_blend = {0x119623u, 0xFF2FFFFFu};
static const double k_slide_columns = 1.625;
static const float k_points_rest_column = 23.0f;

static const AeroSprite k_points_heading = {
    144, 10, 130, 10, PANEL_REST_X, PANEL_TOP, IMAGE_POINT_DATA_HEADING, PALETTE_POINT_DATA_HEADING};
static const AeroSprite k_names_heading = {
    128, 10, 128, 10, PANEL_REST_X, PANEL_TOP, IMAGE_MACHINE_NAME_HEADING, PALETTE_MACHINE_NAME_HEADING};

static int is_row_dimmed(uint8_t* rdram, int row) {
    return MEM_BU(STANDING_TOTAL, ADD32(CHAMPIONSHIP_STANDINGS, row)) < aero_course_qualify_points(rdram);
}

static void draw_name_tile(uint8_t* rdram, gpr holder, gpr sprite, gpr color) {
    const int32_t width = MEM_HU(SPRITE_WIDTH, sprite);
    const int32_t left = MEM_H(SPRITE_X, sprite);
    const int32_t top = MEM_H(SPRITE_Y, sprite);
    AeroDisplayList list = {rdram, POINTEE_W(holder)};
    aero_begin_tinted_tile(&list, RENDER_BLENDED, aero_japan ? k_japan_name_blend : k_usa_name_blend,
                           aero_rgba(MEM_BU(COLOR_RED, color), MEM_BU(COLOR_GREEN, color), MEM_BU(COLOR_BLUE, color),
                                     MEM_BU(COLOR_ALPHA, color)));
    aero_gfx_palette(&list, (uint32_t)MEM_W(SPRITE_PALETTE, sprite));
    aero_gfx_texture(&list, &(AeroTexture){TEXTURE_PALETTE, 4, (uint32_t)MEM_W(SPRITE_PIXELS, sprite),
                                           TEXTURE_CLAMPED, width, 0, 0, width - 1,
                                           MEM_HU(SPRITE_HEIGHT, sprite) - 1});
    aero_gfx_texture_rectangle(&list, left, top, left + MEM_HU(SPRITE_TILE_WIDTH, sprite),
                               top + MEM_HU(SPRITE_TILE_HEIGHT, sprite), 0, STEP_ONE_TEXEL);
    aero_gfx_pipe_sync(&list);
    POINTEE_W(holder) = (int32_t)list.cursor;
}

void aero_draw_tinted_name(uint8_t* rdram, recomp_context* ctx) {
    draw_name_tile(rdram, ctx->r4, ctx->r5, ctx->r6);
}

static void draw_names(uint8_t* rdram, recomp_context* ctx, gpr target, int16_t left) {
    enum { RECORD_SPACE = 0x18, TOP = 0x26 };
    const AeroListFrame list = aero_open_list(rdram, ctx, target, RECORD_SPACE);
    const gpr record = ADD32(list.holder, -RECORD_SPACE);
    aero_step_color_pulse(rdram, (ColorPulse){NAMES_PHASE, PLAYER_NAME_COLOR,
                                              ADD32(PLAYER_NAME_COLOR, COLOR_GREEN), 3, -11});
    for (int row = 0; row < RACER_COUNT; ++row) {
        const uint8_t craft = MEM_BU(STANDING_CRAFT, ADD32(CHAMPIONSHIP_STANDINGS, row));
        const uint32_t pixels = (uint32_t)POINTEE_W(ELEMENT_ADDRESS_W(CRAFT_NAME_PIXELS, craft));
        const uint32_t palette = (uint32_t)POINTEE_W(ELEMENT_ADDRESS_W(CRAFT_NAME_PALETTES, craft));
        aero_store_sprite(rdram, record, &(AeroSprite){128, 8, aero_japan ? 128 : 127, 8, left, TOP + row * ROW_SPACING,
                                                       {pixels, pixels}, {palette, palette}});
        if (aero_is_player_craft(rdram, craft)) {
            draw_name_tile(rdram, list.holder, record, PLAYER_NAME_COLOR);
        } else if (is_row_dimmed(rdram, row)) {
            draw_name_tile(rdram, list.holder, record, DIMMED_NAME_COLOR);
        } else {
            aero_menu_call(rdram, ctx,
                           AERO_BRANCH(AERO_ENTRY_US(aero_draw_blended_tile), AERO_ENTRY_JP(aero_draw_blended_sprite)),
                           list.holder, record, 0);
        }
    }
    aero_advance_phase(rdram, NAMES_PHASE, PULSE_PERIOD);
    aero_close_list(rdram, ctx, list);
}

void aero_draw_standings_names(uint8_t* rdram, recomp_context* ctx) {
    draw_names(rdram, ctx, ctx->r4, (int16_t)ctx->r5);
}

static void set_points_color(uint8_t* rdram, recomp_context* ctx, int row) {
    if (aero_is_player_craft(rdram, MEM_BU(STANDING_CRAFT, ADD32(CHAMPIONSHIP_STANDINGS, row)))) {
        aero_choose_text_color(rdram, ctx, GLOBAL_BU(POINTS_RED), GLOBAL_BU(POINTS_GREEN), 0);
    } else {
        const uint32_t shade = is_row_dimmed(rdram, row) ? 0x96 : 0xFF;
        aero_choose_text_color(rdram, ctx, shade, shade, shade);
    }
}

static void draw_points(uint8_t* rdram, recomp_context* ctx, gpr target, int16_t left, float column) {
    enum { TEXT_SPACE = 4, TOP = 0x25, TOTAL_LABEL_X = 0x42, TOTAL_LABEL_Y = 5 };
    AeroSprite round_label = {
        32, 10, aero_japan ? 32 : 25, 10, left, 0, IMAGE_RACE_POINT_LABEL, PALETTE_RACE_POINT_LABEL};
    AeroSprite total_label = {
        32, 5, 32, 5, left + TOTAL_LABEL_X, 0, IMAGE_TOTAL_LABEL, PALETTE_TOTAL_LABEL};
    const AeroListFrame list = aero_open_list(rdram, ctx, target, TEXT_SPACE);
    const gpr text = ADD32(list.holder, -TEXT_SPACE);
    const int32_t round_x = aero_float_to_integer(8.0f * column + 12.0f);
    const int32_t total_x = aero_float_to_integer((column + 8.0f) * 8.0f + 12.0f);
    aero_step_color_pulse(rdram, (ColorPulse){POINTS_PHASE, POINTS_RED, POINTS_GREEN, 3, -11});
    float line = 1.25f;
    for (int row = 0; row < RACER_COUNT; ++row) {
        const gpr standing = ADD32(CHAMPIONSHIP_STANDINGS, row);
        line = aero_jitter_text_row(line, row);
        round_label.y = TOP + row * ROW_SPACING;
        total_label.y = round_label.y + TOTAL_LABEL_Y;
        set_points_color(rdram, ctx, row);
        aero_draw_sprite(rdram, ctx,
                         AERO_BRANCH(AERO_ENTRY_US(aero_draw_blended_tile), AERO_ENTRY_JP(aero_draw_blended_sprite)),
                         list.holder, &round_label);
        aero_menu_call(rdram, ctx, AERO_ENTRY(aero_format_text), text, ROUND_TEXT_FORMAT,
                       MEM_BU(STANDING_ROUND, standing));
        const int32_t text_y = (int32_t)((line + 1.0f) * 16.0f);
        aero_draw_text_at(rdram, ctx, list.holder, round_x, text_y, text, FONT_NUMBER);
        aero_draw_sprite(rdram, ctx, AERO_ENTRY(aero_draw_blended_sprite), list.holder, &total_label);
        aero_menu_call(rdram, ctx, AERO_ENTRY(aero_format_text), text, TOTAL_TEXT_FORMAT,
                       MEM_BU(STANDING_TOTAL, standing));
        aero_draw_text_at(rdram, ctx, list.holder, total_x, text_y, text, FONT_NUMBER);
        line = (float)((double)line + 1.2);
    }
    aero_advance_phase(rdram, POINTS_PHASE, PULSE_PERIOD);
    aero_close_list(rdram, ctx, list);
}

void aero_draw_standings_points(uint8_t* rdram, recomp_context* ctx) {
    draw_points(rdram, ctx, ctx->r4, (int16_t)ctx->r5, aero_word_to_float(ctx->r6));
}

static void draw_movements(uint8_t* rdram, recomp_context* ctx, gpr target) {
    enum { FRAME = 0x60, RECORD_SPACE = 0x18, LEFT = 0x8E, TOP = 0x25 };
    static const struct { AeroRegional pixels, palette; } k_marks[] = {
        [MOVEMENT_LEVEL] = {IMAGE_RANK_LEVEL_MARK, PALETTE_RANK_LEVEL_MARK},
        [MOVEMENT_UP] = {IMAGE_RANK_UP_MARK, PALETTE_RANK_UP_MARK},
        [MOVEMENT_DOWN] = {IMAGE_RANK_DOWN_MARK, PALETTE_RANK_DOWN_MARK},
    };
    const AeroListFrame list = aero_open_sized_list(rdram, ctx, target, FRAME);
    const gpr record = ADD32(list.holder, -RECORD_SPACE);
    for (int row = 0; row < RACER_COUNT; ++row) {
        const uint8_t movement = MEM_BU(STANDING_MOVEMENT, ADD32(CHAMPIONSHIP_STANDINGS, row));
        if (movement <= MOVEMENT_DOWN) {
            aero_store_sprite(rdram, record, &(AeroSprite){32, 10, 19, 10, LEFT, TOP + row * ROW_SPACING,
                                                           k_marks[movement].pixels, k_marks[movement].palette});
        }
        aero_menu_call(rdram, ctx, AERO_ENTRY(aero_draw_palette_tile), list.holder, record, 0);
    }
    aero_close_list(rdram, ctx, list);
}

void aero_draw_rank_movements(uint8_t* rdram, recomp_context* ctx) {
    draw_movements(rdram, ctx, ctx->r4);
}

static void begin_panel_slide(uint8_t* rdram, recomp_context* ctx, int names, int16_t points_x, int16_t names_x,
                              float column) {
    GLOBAL_B(NAMES_SHOWN) = (int8_t)names;
    GLOBAL_H(POINTS_PANEL_X) = points_x;
    GLOBAL_H(NAMES_PANEL_X) = names_x;
    STORE_GLOBAL_F32(POINTS_COLUMN, column);
    GLOBAL_B(PANEL_SLIDE_FRAME) = 0;
    aero_play_menu_sound(rdram, ctx, SOUND_MOVE);
}

static void choose_panel(uint8_t* rdram, recomp_context* ctx) {
    const int32_t direction = GLOBAL_B(MENU_DIRECTION);
    if (GLOBAL_B(MENU_LAST_DIRECTION) == direction) return;
    const int names = GLOBAL_BU(NAMES_SHOWN) != 0;
    if (direction == DIRECTION_RIGHT && names) begin_panel_slide(rdram, ctx, 0, 0x128, 0xA4, 39.25f);
    else if (direction == DIRECTION_LEFT && !names) begin_panel_slide(rdram, ctx, 1, 0xA6, 0x22, 23.0f);
}

static void draw_heading(uint8_t* rdram, recomp_context* ctx, uint32_t draw, gpr holder, const AeroSprite* sprite) {
    enum { HOLDER_AFTER_RECORD = 0x14 };
    const gpr record = ADD32(holder, -HOLDER_AFTER_RECORD);
    aero_store_sprite(rdram, record, sprite);
    aero_menu_call(rdram, ctx, draw, holder, record, 0);
}

static void slide_panels(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    AeroSprite points = k_points_heading;
    AeroSprite names = k_names_heading;
    points.x = GLOBAL_H(POINTS_PANEL_X) - 1;
    draw_heading(rdram, ctx, AERO_ENTRY(aero_draw_palette_tile), holder, &points);
    draw_points(rdram, ctx, holder, GLOBAL_H(POINTS_PANEL_X), GLOBAL_F32(POINTS_COLUMN));
    names.x = GLOBAL_H(NAMES_PANEL_X) + 1;
    draw_heading(rdram, ctx, AERO_ENTRY(aero_draw_menu_sprite), holder, &names);
    draw_names(rdram, ctx, holder, GLOBAL_H(NAMES_PANEL_X));

    const int32_t direction = GLOBAL_BU(NAMES_SHOWN) != 0 ? 1 : -1;
    const float column = GLOBAL_F32(POINTS_COLUMN);
    GLOBAL_H(POINTS_PANEL_X) = GLOBAL_H(POINTS_PANEL_X) + direction * SLIDE_PIXELS;
    GLOBAL_H(NAMES_PANEL_X) = GLOBAL_H(NAMES_PANEL_X) + direction * SLIDE_PIXELS;
    STORE_GLOBAL_F32(POINTS_COLUMN, (float)((double)column + direction * k_slide_columns));
    GLOBAL_B(PANEL_SLIDE_FRAME) = GLOBAL_BU(PANEL_SLIDE_FRAME) + 1;
}

void aero_draw_standings_panel(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x40 };
    const int accepts_input = (uint8_t)ctx->r5 != 0 && (uint8_t)ctx->r6 != 0;
    const AeroListFrame list = aero_open_sized_list(rdram, ctx, ctx->r4, FRAME);
    if (accepts_input) choose_panel(rdram, ctx);
    draw_movements(rdram, ctx, list.holder);
    aero_emit_scissor(rdram, list.holder, 164, 22, 294, 182);
    if (GLOBAL_BU(PANEL_SLIDE_FRAME) < SLIDE_FRAMES) {
        slide_panels(rdram, ctx, list.holder);
    } else if (GLOBAL_BU(NAMES_SHOWN) == 0) {
        draw_heading(rdram, ctx, AERO_ENTRY(aero_draw_palette_tile), list.holder, &k_points_heading);
        draw_points(rdram, ctx, list.holder, PANEL_REST_X + 1, k_points_rest_column);
    } else {
        draw_heading(rdram, ctx, AERO_ENTRY(aero_draw_menu_sprite), list.holder, &k_names_heading);
        draw_names(rdram, ctx, list.holder, PANEL_REST_X - 1);
    }
    aero_emit_scissor(rdram, list.holder, 0, 8, 319, 231);
    aero_close_list(rdram, ctx, list);
}

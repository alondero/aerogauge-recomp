#include "aero_results_screen.h"

#define PANEL_SLIDE_FRAME AERO_GUEST(0x8008EB90u, 0x8008CAECu)
#define POINTS_PANEL_X    AERO_GUEST(0x8019E1F6u, 0x8019B1F6u)
#define NAMES_PANEL_X     AERO_GUEST(0x8019E1F8u, 0x8019B1F8u)
#define POINTS_COLUMN     AERO_GUEST(0x8019E1FCu, 0x8019B1FCu)
#define POINTS_RED        AERO_GUEST(0x8008EB94u, 0x8008CAF0u)
#define POINTS_GREEN      AERO_GUEST(0x8008EB98u, 0x8008CAF4u)
#define POINTS_PHASE      AERO_GUEST(0x8008EB9Cu, 0x8008CAF8u)
#define NAMES_PHASE       AERO_GUEST(0x8008EBA0u, 0x8008CAFCu)
#define PLAYER_NAME_COLOR AERO_GUEST(0x8008EBA4u, 0x8008CB00u)
#define DIMMED_NAME_COLOR AERO_GUEST(0x8008EBA8u, 0x8008CB04u)
#define NAME_PIXELS       AERO_GUEST(0x8008EF60u, 0x8008CEC0u)
#define NAME_PALETTES     AERO_GUEST(0x8008EF88u, 0x8008CEE8u)
#define POINTS_FONT       AERO_GUEST(0x8008C6A0u, 0x8008C240u)
#define ROUND_TEXT_FORMAT AERO_GUEST(0x80097384u, 0x80094BF4u)
#define TOTAL_TEXT_FORMAT AERO_GUEST(0x8009738Cu, 0x80094BFCu)
#define FORMAT_TEXT       AERO_ADDR(0x8006BA04u, 0x8006D324u)

enum {
    ROW_SPACING = 19,
    SLIDE_FRAMES = 10,
    SLIDE_PIXELS = 13,
    PANEL_REST_X = 0xA5,
    PANEL_TOP = 0x16,
    CLEAR_RENDER_MODE = 0x00504240,
};

static const AeroCombine k_usa_name_blend = {0x11FE23u, 0xFFFFF3F9u};
static const AeroCombine k_japan_name_blend = {0x119623u, 0xFF2FFFFFu};
static const double k_slide_columns = 1.625;
static const float k_points_rest_column = 23.0f;

static const AeroSprite k_points_heading = {
    144, 10, 130, 10, PANEL_REST_X, PANEL_TOP, RESULTS_ASSET(0x8035FF68u), RESULTS_ASSET(0x80360240u)};
static const AeroSprite k_names_heading = {
    128, 10, 128, 10, PANEL_REST_X, PANEL_TOP, RESULTS_ASSET(0x8035FCB8u), RESULTS_ASSET(0x8035FF40u)};

static int is_row_dimmed(uint8_t* rdram, int row) {
    return MEM_BU(STANDING_TOTAL, ADD32(STANDINGS, row)) < aero_course_qualify_points(rdram);
}

static void draw_name_tile(uint8_t* rdram, gpr holder, gpr sprite, gpr color) {
    const int32_t width = MEM_HU(SPRITE_WIDTH, sprite);
    const int32_t left = MEM_H(SPRITE_X, sprite);
    const int32_t top = MEM_H(SPRITE_Y, sprite);
    AeroDisplayList list = {rdram, MEM_W(0, holder)};
    aero_begin_tinted_tile(&list, CLEAR_RENDER_MODE, aero_japan ? k_japan_name_blend : k_usa_name_blend,
                           aero_rgba(MEM_BU(0, color), MEM_BU(1, color), MEM_BU(2, color), MEM_BU(3, color)));
    aero_gfx_palette(&list, (uint32_t)MEM_W(SPRITE_PALETTE, sprite));
    aero_gfx_texture(&list, &(AeroTexture){TEXTURE_PALETTE, 4, (uint32_t)MEM_W(SPRITE_PIXELS, sprite),
                                           TEXTURE_CLAMPED, width, 0, 0, width - 1,
                                           MEM_HU(SPRITE_HEIGHT, sprite) - 1});
    aero_gfx_texture_rectangle(&list, left, top, left + MEM_HU(SPRITE_TILE_WIDTH, sprite),
                               top + MEM_HU(SPRITE_TILE_HEIGHT, sprite), 0, 0x04000400u);
    aero_gfx_pipe_sync(&list);
    MEM_W(0, holder) = (int32_t)list.cursor;
}

void aero_draw_tinted_name(uint8_t* rdram, recomp_context* ctx) {
    draw_name_tile(rdram, ctx->r4, ctx->r5, ctx->r6);
}

static void draw_names(uint8_t* rdram, recomp_context* ctx, gpr target, int16_t left) {
    enum { RECORD_SPACE = 0x18, TOP = 0x26 };
    const AeroListFrame list = aero_open_list(rdram, ctx, target, RECORD_SPACE);
    const gpr record = ADD32(list.holder, -RECORD_SPACE);
    aero_step_color_pulse(rdram, (ColorPulse){NAMES_PHASE, PLAYER_NAME_COLOR, ADD32(PLAYER_NAME_COLOR, 1), 3, -11});
    for (int row = 0; row < RACER_ROWS; ++row) {
        const uint8_t craft = MEM_BU(STANDING_CRAFT, ADD32(STANDINGS, row));
        const uint32_t pixels = (uint32_t)MEM_W(0, ADD32(NAME_PIXELS, craft * 4));
        const uint32_t palette = (uint32_t)MEM_W(0, ADD32(NAME_PALETTES, craft * 4));
        aero_store_sprite(rdram, record, &(AeroSprite){128, 8, aero_japan ? 128 : 127, 8, left, TOP + row * ROW_SPACING,
                                                       {pixels, pixels}, {palette, palette}});
        if (aero_is_player_craft(rdram, craft)) {
            draw_name_tile(rdram, list.holder, record, PLAYER_NAME_COLOR);
        } else if (is_row_dimmed(rdram, row)) {
            draw_name_tile(rdram, list.holder, record, DIMMED_NAME_COLOR);
        } else {
            aero_menu_call(rdram, ctx, DRAW_BLENDED_TILE, list.holder, record, 0);
        }
    }
    aero_advance_phase(rdram, NAMES_PHASE, PULSE_PERIOD);
    aero_close_list(rdram, ctx, list);
}

void aero_draw_standings_names(uint8_t* rdram, recomp_context* ctx) {
    draw_names(rdram, ctx, ctx->r4, (int16_t)ctx->r5);
}

static void set_points_color(uint8_t* rdram, recomp_context* ctx, int row) {
    if (aero_is_player_craft(rdram, MEM_BU(STANDING_CRAFT, ADD32(STANDINGS, row)))) {
        aero_choose_text_color(rdram, ctx, MEM_BU(0, POINTS_RED), MEM_BU(0, POINTS_GREEN), 0);
    } else {
        const uint32_t shade = is_row_dimmed(rdram, row) ? 0x96 : 0xFF;
        aero_choose_text_color(rdram, ctx, shade, shade, shade);
    }
}

static void draw_points(uint8_t* rdram, recomp_context* ctx, gpr target, int16_t left, float column) {
    enum { TEXT_SPACE = 4, TOP = 0x25, TOTAL_LABEL_X = 0x42, TOTAL_LABEL_Y = 5 };
    AeroSprite round_label = {
        32, 10, aero_japan ? 32 : 25, 10, left, 0, RESULTS_ASSET(0x80360D50u), RESULTS_ASSET(0x80360DF8u)};
    AeroSprite total_label = {
        32, 5, 32, 5, left + TOTAL_LABEL_X, 0, RESULTS_ASSET(0x80364C28u), RESULTS_ASSET(0x80364C80u)};
    const AeroListFrame list = aero_open_list(rdram, ctx, target, TEXT_SPACE);
    const gpr text = ADD32(list.holder, -TEXT_SPACE);
    const int32_t round_x = aero_float_to_integer(8.0f * column + 12.0f);
    const int32_t total_x = aero_float_to_integer((column + 8.0f) * 8.0f + 12.0f);
    aero_step_color_pulse(rdram, (ColorPulse){POINTS_PHASE, POINTS_RED, POINTS_GREEN, 3, -11});
    float line = 1.25f;
    for (int row = 0; row < RACER_ROWS; ++row) {
        const gpr standing = ADD32(STANDINGS, row);
        line = aero_jitter_text_row(line, row);
        round_label.y = TOP + row * ROW_SPACING;
        total_label.y = round_label.y + TOTAL_LABEL_Y;
        set_points_color(rdram, ctx, row);
        aero_draw_sprite(rdram, ctx, DRAW_BLENDED_TILE, list.holder, &round_label);
        aero_menu_call(rdram, ctx, FORMAT_TEXT, text, ROUND_TEXT_FORMAT, MEM_BU(STANDING_ROUND, standing));
        const int32_t text_y = (int32_t)((line + 1.0f) * 16.0f);
        aero_draw_text_at(rdram, ctx, list.holder, round_x, text_y, text, POINTS_FONT);
        aero_draw_sprite(rdram, ctx, DRAW_BLENDED_SPRITE, list.holder, &total_label);
        aero_menu_call(rdram, ctx, FORMAT_TEXT, text, TOTAL_TEXT_FORMAT, MEM_BU(STANDING_TOTAL, standing));
        aero_draw_text_at(rdram, ctx, list.holder, total_x, text_y, text, POINTS_FONT);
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
        [MOVEMENT_LEVEL] = {RESULTS_ASSET(0x803619F8u), RESULTS_ASSET(0x80361AA0u)},
        [MOVEMENT_UP] = {RESULTS_ASSET(0x80361D40u), RESULTS_ASSET(0x80361DE8u)},
        [MOVEMENT_DOWN] = {RESULTS_ASSET(0x80361928u), RESULTS_ASSET(0x803619D0u)},
    };
    const AeroListFrame list = aero_open_sized_list(rdram, ctx, target, FRAME);
    const gpr record = ADD32(list.holder, -RECORD_SPACE);
    for (int row = 0; row < RACER_ROWS; ++row) {
        const uint8_t movement = MEM_BU(STANDING_MOVEMENT, ADD32(STANDINGS, row));
        if (movement <= MOVEMENT_DOWN) {
            aero_store_sprite(rdram, record, &(AeroSprite){32, 10, 19, 10, LEFT, TOP + row * ROW_SPACING,
                                                           k_marks[movement].pixels, k_marks[movement].palette});
        }
        aero_menu_call(rdram, ctx, DRAW_TILE, list.holder, record, 0);
    }
    aero_close_list(rdram, ctx, list);
}

void aero_draw_rank_movements(uint8_t* rdram, recomp_context* ctx) {
    draw_movements(rdram, ctx, ctx->r4);
}

static void begin_panel_slide(uint8_t* rdram, recomp_context* ctx, int names, int16_t points_x, int16_t names_x,
                              float column) {
    MEM_B(0, NAMES_SHOWN) = (int8_t)names;
    MEM_H(0, POINTS_PANEL_X) = points_x;
    MEM_H(0, NAMES_PANEL_X) = names_x;
    aero_guest_store_f32(rdram, POINTS_COLUMN, 0, column);
    MEM_B(0, PANEL_SLIDE_FRAME) = 0;
    aero_play_menu_sound(rdram, ctx, SOUND_MOVE);
}

static void choose_panel(uint8_t* rdram, recomp_context* ctx) {
    const int32_t direction = MEM_B(0, MENU_DIRECTION);
    if (MEM_B(0, MENU_LAST_DIRECTION) == direction) return;
    const int names = MEM_BU(0, NAMES_SHOWN) != 0;
    if (direction == DIRECTION_LEFT && names) begin_panel_slide(rdram, ctx, 0, 0x128, 0xA4, 39.25f);
    else if (direction == DIRECTION_RIGHT && !names) begin_panel_slide(rdram, ctx, 1, 0xA6, 0x22, 23.0f);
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
    points.x = MEM_H(0, POINTS_PANEL_X) - 1;
    draw_heading(rdram, ctx, DRAW_TILE, holder, &points);
    draw_points(rdram, ctx, holder, MEM_H(0, POINTS_PANEL_X), aero_guest_load_f32(rdram, POINTS_COLUMN, 0));
    names.x = MEM_H(0, NAMES_PANEL_X) + 1;
    draw_heading(rdram, ctx, DRAW_SPRITE, holder, &names);
    draw_names(rdram, ctx, holder, MEM_H(0, NAMES_PANEL_X));

    const int32_t direction = MEM_BU(0, NAMES_SHOWN) != 0 ? 1 : -1;
    const float column = aero_guest_load_f32(rdram, POINTS_COLUMN, 0);
    MEM_H(0, POINTS_PANEL_X) = MEM_H(0, POINTS_PANEL_X) + direction * SLIDE_PIXELS;
    MEM_H(0, NAMES_PANEL_X) = MEM_H(0, NAMES_PANEL_X) + direction * SLIDE_PIXELS;
    aero_guest_store_f32(rdram, POINTS_COLUMN, 0, (float)((double)column + direction * k_slide_columns));
    MEM_B(0, PANEL_SLIDE_FRAME) = MEM_BU(0, PANEL_SLIDE_FRAME) + 1;
}

void aero_draw_standings_panel(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x40 };
    const int accepts_input = (uint8_t)ctx->r5 != 0 && (uint8_t)ctx->r6 != 0;
    const AeroListFrame list = aero_open_sized_list(rdram, ctx, ctx->r4, FRAME);
    if (accepts_input) choose_panel(rdram, ctx);
    draw_movements(rdram, ctx, list.holder);
    aero_guest_emit(rdram, list.holder, 0xED290058u, 0x004982D8u);
    if (MEM_BU(0, PANEL_SLIDE_FRAME) < SLIDE_FRAMES) {
        slide_panels(rdram, ctx, list.holder);
    } else if (MEM_BU(0, NAMES_SHOWN) == 0) {
        draw_heading(rdram, ctx, DRAW_TILE, list.holder, &k_points_heading);
        draw_points(rdram, ctx, list.holder, PANEL_REST_X + 1, k_points_rest_column);
    } else {
        draw_heading(rdram, ctx, DRAW_SPRITE, list.holder, &k_names_heading);
        draw_names(rdram, ctx, list.holder, PANEL_REST_X - 1);
    }
    aero_guest_emit(rdram, list.holder, 0xED000020u, 0x004FC39Cu);
    aero_close_list(rdram, ctx, list);
}

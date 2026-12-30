#include "aero_championship_layout.h"
#include "aero_guest_math.h"
#include "aero_hud_draw.h"
#include "aero_race.h"
#include "aero_race_options.h"

enum {
    ADVANCE_BY_GLYPH = -1,
    WIDE_ADVANCE = 19,

    COLOR_COMPONENT_STRIDE = 4,

    FONT_CHARACTERS = 0x00,
    FONT_GLYPHS = 0x04,

    TEXTURE_PIXELS = 0x00,
    TEXTURE_FORMAT = 0x04,
    TEXTURE_WIDTH = 0x08,
    TEXTURE_CLAMP_X = 0x14,
    TEXTURE_CLAMP_Y = 0x15,
};

void aero_set_text_fields(uint8_t* rdram, recomp_context* ctx) {
    GLOBAL_W(TEXT_FIELD_18) = (int32_t)ctx->r4;
    GLOBAL_W(TEXT_FIELD_1C) = (int32_t)ctx->r5;
}

void aero_set_text_position(uint8_t* rdram, recomp_context* ctx) {
    GLOBAL_W(TEXT_CURSOR_X) = (int32_t)ctx->r4;
    GLOBAL_W(TEXT_CURSOR_Y) = (int32_t)ctx->r5;
}

void aero_move_text_position(uint8_t* rdram, recomp_context* ctx) {
    GLOBAL_W(TEXT_CURSOR_X) = (int32_t)ADD32(GLOBAL_W(TEXT_CURSOR_X), ctx->r4);
    GLOBAL_W(TEXT_CURSOR_Y) = (int32_t)ADD32(GLOBAL_W(TEXT_CURSOR_Y), ctx->r5);
}

void aero_set_text_advance(uint8_t* rdram, recomp_context* ctx) {
    GLOBAL_W(TEXT_ADVANCE) = (int32_t)ctx->r4;
}

void aero_set_text_scale(uint8_t* rdram, recomp_context* ctx) {
    const double scale_x = ctx->f12.d;
    const double scale_y = ctx->f14.d;
    if (scale_x > 0.0) STORE_GLOBAL_F64(TEXT_STEP_X, 1.0 / scale_x);
    if (scale_y > 0.0) STORE_GLOBAL_F64(TEXT_STEP_Y, 1.0 / scale_y);
}

void aero_set_text_color(uint8_t* rdram, recomp_context* ctx) {
    MEM_B(COLOR_RED * COLOR_COMPONENT_STRIDE, TEXT_COLOR) = (int8_t)ctx->r4;
    MEM_B(COLOR_GREEN * COLOR_COMPONENT_STRIDE, TEXT_COLOR) = (int8_t)ctx->r5;
    MEM_B(COLOR_BLUE * COLOR_COMPONENT_STRIDE, TEXT_COLOR) = (int8_t)ctx->r6;
    MEM_B(COLOR_ALPHA * COLOR_COMPONENT_STRIDE, TEXT_COLOR) = (int8_t)ctx->r7;
}

static int32_t advance_width(uint8_t* rdram, gpr glyph, int32_t advance) {
    return advance < 0 ? MEM_H(GLYPH_WIDTH, glyph) : advance;
}

static void advance_text(uint8_t* rdram, gpr glyph) {
    const int32_t advance = GLOBAL_W(TEXT_ADVANCE);
    GLOBAL_W(TEXT_CURSOR_X) = (int32_t)ADD32(GLOBAL_W(TEXT_CURSOR_X), advance_width(rdram, glyph, advance));
}

typedef struct {
    int32_t left, top, width, height;
    uint32_t texture_width;
    uint32_t format, texel_size;
    float bytes_per_texel;
    uint32_t sampling;
    gpr pixels;
} CharacterTile;

static uint32_t size_mask(uint8_t* rdram, recomp_context* ctx, uint8_t addressing, int32_t size) {
    enum { CLAMPED = 2 };
    if (addressing == CLAMPED) return 0;
    ctx->r4 = size;
    LOOKUP_FUNC(AERO_ENTRY(aero_single_bit_index))(rdram, ctx);
    return ctx->r2 & 0xF;
}

static CharacterTile load_character_tile(uint8_t* rdram, recomp_context* ctx, gpr glyph) {
    enum { FORMAT_SIZE = 12, FORMAT_BYTES_PER_TEXEL = 0x00, FORMAT_KIND = 0x04, FORMAT_TEXEL_SIZE = 0x08 };
    const gpr texture = MEM_W(GLYPH_TEXTURE, glyph);
    const uint32_t format_index = MEM_W(TEXTURE_FORMAT, texture);
    const gpr format = ADD32(TEXTURE_FORMATS, format_index * FORMAT_SIZE);
    const uint8_t clamp_x = MEM_BU(TEXTURE_CLAMP_X, texture);
    const uint8_t clamp_y = MEM_BU(TEXTURE_CLAMP_Y, texture);
    CharacterTile tile = {
        .left = MEM_H(GLYPH_LEFT, glyph),
        .top = MEM_H(GLYPH_TOP, glyph),
        .width = MEM_H(GLYPH_WIDTH, glyph),
        .height = MEM_H(GLYPH_HEIGHT, glyph),
        .texture_width = MEM_HU(TEXTURE_WIDTH, texture),
        .format = (MEM_W(FORMAT_KIND, format) & 7) << 21,
        .texel_size = (MEM_W(FORMAT_TEXEL_SIZE, format) & 3) << 19,
        .bytes_per_texel = aero_guest_load_f32(rdram, format, FORMAT_BYTES_PER_TEXEL),
    };
    const uint32_t mask_x = size_mask(rdram, ctx, clamp_x, tile.width);
    const uint32_t mask_y = size_mask(rdram, ctx, clamp_y, tile.height);
    tile.sampling = (clamp_y & 3) << 18 | mask_y << 14 | (clamp_x & 3) << 8 | mask_x << 4;
    return tile;
}

static uint32_t tile_line(int32_t bytes) { return ((uint32_t)((bytes + 7) >> 3) & 0x1FF) << 9; }

static uint32_t character_tile(const CharacterTile* tile) {
    return GFX_SET_TILE | tile->format | tile->texel_size |
           tile_line(aero_float_to_integer((float)tile->width * tile->bytes_per_texel));
}

static uint32_t tile_corner(int32_t horizontal_quarters, int32_t y) {
    return ((uint32_t)horizontal_quarters & 0xFFF) << 12 | ((uint32_t)y * 4 & 0xFFF);
}

static void upload_character(AeroDisplayList* list, uint8_t* rdram, gpr glyph, const CharacterTile* tile,
                             int half_byte_texels) {
    enum { TEXEL_SIZE_BYTE = 1 << 19 };
    const uint32_t texel_size = half_byte_texels ? TEXEL_SIZE_BYTE : tile->texel_size;
    const uint32_t width = half_byte_texels ? tile->texture_width >> 1 : tile->texture_width;
    const int32_t quarters = half_byte_texels ? 2 : 4;
    const uint32_t descriptor = half_byte_texels
                                    ? GFX_SET_TILE | tile->format | TEXEL_SIZE_BYTE | tile_line(tile->width >> 1)
                                    : character_tile(tile);
    aero_gfx(list, GFX_SET_TEXTURE_IMAGE | tile->format | texel_size | ((width - 1) & 0xFFF),
             MEM_W(TEXTURE_PIXELS, MEM_W(GLYPH_TEXTURE, glyph)));
    aero_gfx(list, descriptor, GFX_LOADING_TILE | tile->sampling);
    aero_gfx(list, GFX_LOAD_SYNC, 0);
    aero_gfx(list, GFX_LOAD_TILE | tile_corner(tile->left * quarters, tile->top),
             GFX_LOADING_TILE | tile_corner((tile->left + tile->width - 1) * quarters, tile->top + tile->height - 1));
}

static void upload_supported_character(AeroDisplayList* list, uint8_t* rdram, gpr glyph, const CharacterTile* tile,
                                       uint32_t format_index) {
    enum { FORMAT_COUNT = 10, HALF_BYTE_FORMATS = 1 << 4 | 1 << 7 | 1 << 9 };
    if (format_index < FORMAT_COUNT) {
        upload_character(list, rdram, glyph, tile, HALF_BYTE_FORMATS >> format_index & 1);
    }
}

static uint32_t text_step(uint8_t* rdram) {
    const double texels = 1024.0;
    const uint32_t horizontal = aero_double_to_u32(GLOBAL_F64(TEXT_STEP_X) * texels);
    const uint32_t vertical = aero_double_to_u32(GLOBAL_F64(TEXT_STEP_Y) * texels);
    return horizontal << 16 | (vertical & 0xFFFF);
}

static uint32_t text_color(uint8_t* rdram) {
    return aero_rgba(MEM_BU(COLOR_RED * COLOR_COMPONENT_STRIDE, TEXT_COLOR),
                     MEM_BU(COLOR_GREEN * COLOR_COMPONENT_STRIDE, TEXT_COLOR),
                     MEM_BU(COLOR_BLUE * COLOR_COMPONENT_STRIDE, TEXT_COLOR),
                     MEM_BU(COLOR_ALPHA * COLOR_COMPONENT_STRIDE, TEXT_COLOR));
}

void aero_draw_character(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0xE0 };
    const gpr holder = ctx->r4;
    const int32_t x = (int32_t)ctx->r5;
    const int32_t y = (int32_t)ctx->r6;
    const gpr font = MEM_W(STACK_ARGUMENT(4), ctx->r29);
    AeroDisplayList list = {rdram, POINTEE_W(holder)};
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    ctx->r4 = MEM_W(FONT_CHARACTERS, font);
    ctx->r5 = ctx->r7 & 0xFF;
    LOOKUP_FUNC(AERO_ENTRY(aero_find_character))(rdram, ctx);
    if (ctx->r2 != 0) {
        const uint32_t index = (uint32_t)ctx->r2 - (uint32_t)MEM_W(FONT_CHARACTERS, font);
        const gpr glyph = ADD32(MEM_W(FONT_GLYPHS, font), index * GLYPH_SIZE);
        const uint32_t format_index = MEM_W(TEXTURE_FORMAT, MEM_W(GLYPH_TEXTURE, glyph));
        const CharacterTile tile = load_character_tile(rdram, ctx, glyph);
        aero_gfx(&list, GFX_SET_PRIMITIVE_COLOR, text_color(rdram));
        upload_supported_character(&list, rdram, glyph, &tile, format_index);
        aero_gfx_pipe_sync(&list);
        aero_gfx(&list, character_tile(&tile), tile.sampling);
        aero_gfx(&list, GFX_SET_TILE_SIZE | aero_rectangle_corner(tile.left, tile.top),
                 aero_rectangle_corner(tile.left + tile.width - 1, tile.top + tile.height - 1));
        aero_gfx_texture_rectangle(&list, x, y, (int32_t)((uint32_t)x + (uint32_t)tile.width),
                                   (int32_t)((uint32_t)y + (uint32_t)tile.height),
                                   (uint32_t)tile.left << 21 | ((uint32_t)tile.top << 5 & 0xFFFF), text_step(rdram));
        aero_gfx_pipe_sync(&list);
        POINTEE_W(holder) = (int32_t)list.cursor;
        ctx->r2 = glyph;
    }
    ctx->r29 = caller_stack;
}

void aero_draw_text(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x78, HOLDER = 0x74, CHARACTER_SIZE = 1 };
    const gpr font = ctx->r6;
    gpr text = ctx->r5;
    HudDraw draw = hud_begin(rdram, ctx, ctx->r4, FRAME, HOLDER);
    hud_pipe_sync(&draw);
    hud_emit(&draw, GFX_SET_CYCLE_TYPE, CYCLE_TYPE_ONE);
    hud_emit(&draw, GFX_SET_TEXTURE_SCALE, TEXTURE_SCALE_THIRTY_SECOND);
    hud_emit(&draw, GFX_SET_TEXTURE_PALETTE_MODE, PALETTE_MODE_OFF);
    hud_emit(&draw, GFX_SET_TEXTURE_PERSPECTIVE, 0);
    hud_render_mode(&draw, RENDER_BLENDED);
    hud_modulate_primitive(&draw);
    hud_emit(&draw, GFX_SET_ALPHA_COMPARE, ALPHA_COMPARE_OFF);
    hud_emit(&draw, GFX_SET_ALPHA_DITHER, ALPHA_DITHER_OFF);
    for (uint32_t character = POINTEE_BU(text); character != 0; character = POINTEE_BU(text)) {
        MEM_W(STACK_ARGUMENT(4), ctx->r29) = (int32_t)font;
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_draw_character), draw.holder, GLOBAL_W(TEXT_CURSOR_X),
                        GLOBAL_W(TEXT_CURSOR_Y), character);
        const gpr glyph = ctx->r2;
        if (glyph != 0) advance_text(rdram, glyph);
        text = ADD32(text, CHARACTER_SIZE);
    }
    hud_end(&draw);
}

static void set_pause_color(uint8_t* rdram, recomp_context* ctx, int32_t index) {
    const gpr color = ADD32(PAUSE_COLORS, index * COLOR_SIZE);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_text_color), ELEMENT_BU(color, COLOR_RED),
                    ELEMENT_BU(color, COLOR_GREEN), ELEMENT_BU(color, COLOR_BLUE), ELEMENT_BU(color, COLOR_ALPHA));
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
    set_pause_color(rdram, draw->ctx, GLOBAL_H(PAUSE_CHOICE) == choice ? COLOR_SELECTED : COLOR_NORMAL);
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
    draw_pause_choice(&draw, CHOICE_CONTINUE, 119, y, PAUSE_CONTINUE_TEXT);
    y += LINE;
    if (aero_race_offers_retry(rdram)) {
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
        aero_guest_call(rdram, draw->ctx, AERO_ENTRY(aero_format_text), text, labels.missing, draw->ctx->r6, 0);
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
    const int32_t index = round >= 1 && round <= ROW_COUNT ? round - 1 : 0;
    const gpr row = ADD32(CHAMPIONSHIP_ROWS, index * ROW_SIZE);
    const int32_t alpha = (uint8_t)ctx->r6;
    HudDraw draw = hud_begin(rdram, ctx, ctx->r4, FRAME, HOLDER);
    hud_text_color(&draw, 255, 255, 255, alpha);
    hud_text_full_size(&draw);
    draw_text_at(&draw, LEFT, 64, ROUND_LABEL, FONT_SMALL);
    hud_text_position(&draw, 91, 61);
    hud_print_format(&draw, TEXT, ROUND_FORMAT, round, FONT_MESSAGE);
    hud_text_position(&draw, LEFT, 72);
    hud_print(&draw, ELEMENT_W(COURSE_NAMES, index), FONT_MESSAGE);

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
        draw_result_time(&draw, 118 + lap * 14, row, FIELD_ELEMENT_W(ROW_LAP_TIMES, lap + 1), laps[lap]);
    }
    draw_wide_label(&draw, 160, TOTAL_LABEL);
    draw_result_time(&draw, 160, row, ROW_TOTAL_TIME, (TimeText){TOTAL_FORMAT, TOTAL_NO_TIME});
    hud_text_position(&draw, RANKS, 160);
    hud_print_format(&draw, TEXT, HUD_TEXT_RANK_FORMAT, MEM_B(ROW_RANK, row), FONT_MESSAGE);
    hud_end(&draw);
}

void aero_draw_championship_points(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x70, HOLDER = 0x6C, TEXT = 0x58, LINE = 14 };
    const int32_t alpha = (uint8_t)ctx->r6;
    HudDraw draw = hud_begin(rdram, ctx, ctx->r4, FRAME, HOLDER);
    const gpr text = hud_stack(&draw, TEXT);
    hud_text_color(&draw, 255, 255, 255, alpha);
    hud_text_full_size(&draw);
    draw_text_at(&draw, 52, 64, POINTS_HEADING, FONT_SMALL);
    int32_t round = 1;
    for (; round <= GLOBAL_W(CHAMPIONSHIP_LAST_ROUND); ++round) {
        hud_text_position(&draw, 88, 58 + round * LINE);
        const int32_t index = round - 1;
        const int32_t rank = MEM_B(index * ROW_SIZE + ROW_RANK, CHAMPIONSHIP_ROWS);
        MEM_W(STACK_ARGUMENT(4), ctx->r29) = ELEMENT_BU(PLACE_POINTS, rank - 1);
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_format_text), text, POINTS_FORMAT, round, rank);
        hud_print(&draw, text, FONT_MESSAGE);
    }
    hud_text_position(&draw, 32, 58 + round * LINE);
    const int32_t rank = (int32_t)aero_guest_result(rdram, ctx, AERO_ENTRY(aero_player_championship_rank), 0, 0, 0, 0);
    const gpr points = aero_guest_result(rdram, ctx, AERO_ENTRY(aero_player_championship_points), 0, 0, 0, 0);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_format_text), text, STANDING_FORMAT,
                    (int32_t)((uint32_t)rank + 1), points);
    hud_print(&draw, text, FONT_MESSAGE);
    hud_end(&draw);
}

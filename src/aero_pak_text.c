#include "aero_pak_text.h"

#include <stdlib.h>

#include "aero_guest_math.h"
#include "aero_menu_sprite.h"
#include "aero_pak_access.h"

#define COLOR_OPAQUE_WHITE 0xFFFFFFFFu

enum {
    GLYPH_BLANK = 0x0F,
    GLYPH_ZERO = 0x10,
    GLYPH_PERIOD = 0x3C,
    TEXT_END = 0xFF,

    GLYPH_WIDTH = 10,
    GLYPH_HEIGHT = 14,
    GLYPHS_PER_COLUMN = 16,
    FONT_IMAGE_WIDTH = 112,
    GLYPH_PIXEL_BITS = 4,
    PALETTE_COLOR_COUNT = 16,

    PLACE_COUNT = 5,

    TEXT_PALETTE = STACK_ARGUMENT(4),
    TEXT_STRING = STACK_ARGUMENT(5),
    GLYPH_FONT = STACK_ARGUMENT(4),
    GLYPH_PALETTE = STACK_ARGUMENT(5),
    NAME_NOTE_INDEX = STACK_ARGUMENT_BYTE(5),
    NAME_PAK = STACK_ARGUMENT(6),
    NUMBER_DIGITS = STACK_ARGUMENT_BYTE(5),
    NUMBER_VALUE = STACK_ARGUMENT_HALF(6),

    POINTER_PAD = 0x00,
    POINTER_X = 0x04,
    POINTER_Y = 0x08,
    POINTER_SPEED_X = 0x10,
    POINTER_SPEED_Y = 0x14,
    POINTER_RANGE_X = 0x18,
    POINTER_RANGE_Y = 0x20,
    POINTER_GLYPH = 0x2A,

    RANGE_LOWEST = 0x00,
    RANGE_HIGHEST = 0x04,

    PAD_STICK_X = 2,
    PAD_STICK_Y = 3,
    STICK_DEAD_ZONE = 5,
};

void aero_gfx_begin_pak_text(AeroDisplayList* list) {
    static const uint32_t k_commands[][2] = {
        {GFX_PIPE_SYNC, 0},
        {GFX_SET_CYCLE_TYPE, CYCLE_TYPE_ONE},
        {GFX_SET_RENDER_MODE, RENDER_BLENDED},
        {COMBINE_TEXTURE_BY_PRIMITIVE_COLORS, COMBINE_TEXTURE_BY_PRIMITIVE_ALPHAS},
        {GFX_SET_TEXTURE_PERSPECTIVE, TEXTURE_PERSPECTIVE_OFF},
        {GFX_SET_TEXTURE_LOD, TEXTURE_LOD_OFF},
        {GFX_SET_TEXTURE_FILTER, TEXTURE_FILTER_BILINEAR},
        {GFX_SET_TEXTURE_CONVERSION, TEXTURE_CONVERSION_FILTER},
        {GFX_SET_TEXTURE_PALETTE_MODE, PALETTE_MODE_RGBA16},
        {GFX_SET_PRIMITIVE_COLOR, COLOR_OPAQUE_WHITE},
        {GFX_SET_COLOR_DITHER, COLOR_DITHER_OFF},
        {GFX_SET_COLOR_DITHER, COLOR_DITHER_BAYER},
        {GFX_SET_ALPHA_COMPARE, ALPHA_COMPARE_OFF},
        {GFX_SET_ALPHA_DITHER, ALPHA_DITHER_OFF},
    };
    for (unsigned i = 0; i < sizeof(k_commands) / sizeof(k_commands[0]); ++i) {
        aero_gfx(list, k_commands[i][0], k_commands[i][1]);
    }
}

void aero_gfx_pak_text_alpha(AeroDisplayList* list, uint32_t alpha) {
    aero_gfx(list, GFX_SET_PRIMITIVE_COLOR, aero_rgba(255, 255, 255, (uint8_t)alpha));
}

static void draw_glyph(AeroDisplayList* list, uint16_t x, uint16_t y, uint16_t glyph, gpr font, gpr palette) {
    const int32_t left = glyph / GLYPHS_PER_COLUMN * GLYPH_WIDTH;
    const int32_t top = glyph % GLYPHS_PER_COLUMN * GLYPH_HEIGHT;
    const AeroTexture texture = {
        TEXTURE_PALETTE,        GLYPH_PIXEL_BITS,      (uint32_t)font, TEXTURE_CLAMPED, FONT_IMAGE_WIDTH, left, top,
        left + GLYPH_WIDTH - 1, top + GLYPH_HEIGHT - 1};
    aero_gfx(list, GFX_SET_TEXTURE_IMAGE | IMAGE_RGBA16, (uint32_t)palette);
    aero_gfx(list, GFX_TILE_SYNC, 0);
    aero_gfx(list, GFX_SET_TILE | PALETTE_LOAD_ADDRESS, GFX_LOADING_TILE);
    aero_gfx(list, GFX_LOAD_SYNC, 0);
    aero_gfx(list, GFX_LOAD_PALETTE, GFX_LOADING_TILE | PALETTE_LAST_COLOR(PALETTE_COLOR_COUNT - 1));
    aero_gfx_pipe_sync(list);
    aero_gfx_texture(list, &texture);
    aero_gfx_texture_rectangle(list, x, y, x + GLYPH_WIDTH, y + GLYPH_HEIGHT,
                               TEXTURE_ACROSS(left) | (uint16_t)TEXTURE_DOWN(top), STEP_ONE_TEXEL);
    aero_gfx_pipe_sync(list);
}

void aero_gfx_pak_glyph(AeroDisplayList* list, uint16_t x, uint16_t y, uint16_t glyph, gpr palette) {
    draw_glyph(list, x, y, glyph, PAK_FONT, palette);
}

void aero_gfx_pak_text(AeroDisplayList* list, PakTextStyle style, gpr text) {
    uint8_t* rdram = list->rdram;
    uint16_t x = style.x;
    for (uint16_t i = 0; MEM_BU(i, text) != TEXT_END; ++i) {
        aero_gfx_pak_glyph(list, x, style.y, MEM_BU(i, text), style.palette);
        x += style.spacing;
    }
}

void aero_gfx_pak_number(AeroDisplayList* list, PakTextStyle style, uint8_t digits, uint16_t value) {
    uint8_t* rdram = list->rdram;
    uint16_t glyphs[PLACE_COUNT];
    for (int i = 0; i < PLACE_COUNT; ++i) {
        const uint16_t place = ELEMENT_HU(PLACE_VALUES, i);
        if (place == 0) do_break(PAK_NUMBER_ZERO_TRAP);
        glyphs[i] = value / place + GLYPH_ZERO;
        value %= place;
    }
    for (int i = 0; i < PLACE_COUNT - 1 && glyphs[i] == GLYPH_ZERO; ++i) glyphs[i] = GLYPH_BLANK;
    uint16_t x = style.x;
    for (uint16_t i = PLACE_COUNT - digits; i < PLACE_COUNT; ++i) {
        aero_gfx_pak_glyph(list, x, style.y, glyphs[i], style.palette);
        x += style.spacing;
    }
}

void aero_gfx_pak_note_name(AeroDisplayList* list, PakTextStyle style, gpr note) {
    uint8_t* rdram = list->rdram;
    uint16_t x = style.x;
    for (int i = 0; i < NOTE_NAME_LENGTH && MEM_BU(NOTE_NAME + i, note) != 0; ++i) {
        aero_gfx_pak_glyph(list, x, style.y, MEM_BU(NOTE_NAME + i, note), style.palette);
        x += style.spacing;
    }
    if (MEM_BU(NOTE_SUFFIX, note) == 0) return;
    aero_gfx_pak_glyph(list, x, style.y, GLYPH_PERIOD, style.palette);
    aero_gfx_pak_glyph(list, x + style.spacing / 2, style.y, MEM_BU(NOTE_SUFFIX, note), style.palette);
}

static AeroDisplayList open_list(uint8_t* rdram, gpr holder) {
    return (AeroDisplayList){rdram, POINTEE_W(holder)};
}

static void close_list(AeroDisplayList list, gpr holder) {
    uint8_t* rdram = list.rdram;
    POINTEE_W(holder) = (int32_t)list.cursor;
}

static PakTextStyle text_style_argument(uint8_t* rdram, recomp_context* ctx) {
    return (PakTextStyle){(uint16_t)ctx->r5, (uint16_t)ctx->r6, (uint16_t)ctx->r7, MEM_W(TEXT_PALETTE, ctx->r29)};
}

void aero_begin_pak_text(uint8_t* rdram, recomp_context* ctx) {
    AeroDisplayList list = open_list(rdram, ctx->r4);
    aero_gfx_begin_pak_text(&list);
    close_list(list, ctx->r4);
}

void aero_set_pak_text_alpha(uint8_t* rdram, recomp_context* ctx) {
    AeroDisplayList list = open_list(rdram, ctx->r4);
    aero_gfx_pak_text_alpha(&list, (uint32_t)ctx->r5);
    close_list(list, ctx->r4);
}

void aero_draw_pak_glyph(uint8_t* rdram, recomp_context* ctx) {
    AeroDisplayList list = open_list(rdram, ctx->r4);
    draw_glyph(&list, (uint16_t)ctx->r5, (uint16_t)ctx->r6, (uint16_t)ctx->r7, MEM_W(GLYPH_FONT, ctx->r29),
               MEM_W(GLYPH_PALETTE, ctx->r29));
    close_list(list, ctx->r4);
}

void aero_draw_pak_text(uint8_t* rdram, recomp_context* ctx) {
    AeroDisplayList list = open_list(rdram, ctx->r4);
    aero_gfx_pak_text(&list, text_style_argument(rdram, ctx), MEM_W(TEXT_STRING, ctx->r29));
    close_list(list, ctx->r4);
}

void aero_draw_pak_note_name(uint8_t* rdram, recomp_context* ctx) {
    AeroDisplayList list = open_list(rdram, ctx->r4);
    const gpr note = aero_pak_note(MEM_W(NAME_PAK, ctx->r29), MEM_BU(NAME_NOTE_INDEX, ctx->r29));
    aero_gfx_pak_note_name(&list, text_style_argument(rdram, ctx), note);
    close_list(list, ctx->r4);
}

void aero_draw_pak_number(uint8_t* rdram, recomp_context* ctx) {
    AeroDisplayList list = open_list(rdram, ctx->r4);
    aero_gfx_pak_number(&list, text_style_argument(rdram, ctx), MEM_BU(NUMBER_DIGITS, ctx->r29),
                        MEM_HU(NUMBER_VALUE, ctx->r29));
    close_list(list, ctx->r4);
}

static float move_pointer(float position, float change, float lowest, float highest) {
    float moved = position + change;
    if (moved < lowest) moved = 0.0f;
    return highest < moved ? highest : moved;
}

static void move_pointer_axis(uint8_t* rdram, gpr pointer, int stick_field, int position, int speed, int range,
                              float sign) {
    const int8_t stick = MEM_B(stick_field, MEM_W(POINTER_PAD, pointer));
    if (abs(stick) < STICK_DEAD_ZONE) return;
    const float change = sign * ((float)stick * aero_guest_load_f32(rdram, pointer, speed));
    aero_guest_store_f32(rdram, pointer, position,
                         move_pointer(aero_guest_load_f32(rdram, pointer, position), change,
                                      aero_guest_load_f32(rdram, pointer, range + RANGE_LOWEST),
                                      aero_guest_load_f32(rdram, pointer, range + RANGE_HIGHEST)));
}

void aero_draw_stick_pointer(uint8_t* rdram, recomp_context* ctx) {
    const gpr pointer = ctx->r5;
    AeroDisplayList list = open_list(rdram, ctx->r4);
    aero_gfx_begin_pak_text(&list);
    move_pointer_axis(rdram, pointer, PAD_STICK_X, POINTER_X, POINTER_SPEED_X, POINTER_RANGE_X, 1.0f);
    move_pointer_axis(rdram, pointer, PAD_STICK_Y, POINTER_Y, POINTER_SPEED_Y, POINTER_RANGE_Y, -1.0f);
    const uint32_t x = aero_float_to_u32(aero_guest_load_f32(rdram, pointer, POINTER_X));
    const uint32_t y = aero_float_to_u32(aero_guest_load_f32(rdram, pointer, POINTER_Y));
    aero_gfx_pak_glyph(&list, (uint16_t)x, (uint16_t)y, MEM_HU(POINTER_GLYPH, pointer), PAK_TEXT_PALETTE);
    close_list(list, ctx->r4);
}

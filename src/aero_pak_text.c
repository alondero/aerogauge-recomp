#include "aero_pak_text.h"

#include <stdlib.h>

#include "aero_guest_math.h"
#include "aero_menu_sprite.h"
#include "aero_pak_access.h"

#define PAK_FONT       AERO_GUEST(0x8008FB08u, 0x8008DA68u)
#define PLACE_VALUES   AERO_GUEST(0x80092D64u, 0x80090CC4u)
#define DIVISION_TRAP  AERO_ADDR(0x80063594u, 0x80063F04u)

enum {
    GLYPH_BLANK = 0x0F,
    GLYPH_ZERO = 0x10,
    GLYPH_PERIOD = 0x3C,
    TEXT_END = 0xFF,

    GLYPH_WIDTH = 10,
    GLYPH_HEIGHT = 14,
    GLYPHS_PER_COLUMN = 16,
    FONT_IMAGE_WIDTH = 112,

    PLACE_COUNT = 5,

    POINTER_PAD = 0x00,
    POINTER_X = 0x04,
    POINTER_Y = 0x08,
    POINTER_SPEED_X = 0x10,
    POINTER_SPEED_Y = 0x14,
    POINTER_LEFT = 0x18,
    POINTER_RIGHT = 0x1C,
    POINTER_TOP = 0x20,
    POINTER_BOTTOM = 0x24,
    POINTER_GLYPH = 0x28,

    PAD_STICK_X = 2,
    PAD_STICK_Y = 3,
    STICK_DEAD_ZONE = 5,
};

void aero_gfx_begin_pak_text(AeroDisplayList* list) {
    static const uint32_t k_commands[][2] = {
        {0xE7000000u, 0}, {0xBA001402u, 0}, {0xB900031Du, 0x00504240u}, {0xFC119623u, 0xFF2FFFFFu},
        {0xBA001301u, 0}, {0xBA001001u, 0}, {0xBA000C02u, 0x2000u}, {0xBA000903u, 0x0C00u},
        {0xBA000E02u, 0x8000u}, {0xFA000000u, UINT32_MAX}, {0xBA000602u, 0xC0u}, {0xBA000602u, 0x40u},
        {0xB9000002u, 0}, {0xBA000402u, 0x30u},
    };
    for (unsigned i = 0; i < sizeof(k_commands) / sizeof(k_commands[0]); ++i) {
        aero_gfx(list, k_commands[i][0], k_commands[i][1]);
    }
}

void aero_gfx_pak_text_alpha(AeroDisplayList* list, uint32_t alpha) {
    aero_gfx(list, 0xFA000000u, aero_rgba(255, 255, 255, alpha & 0xFF));
}

static void draw_glyph(AeroDisplayList* list, uint16_t x, uint16_t y, uint16_t glyph, gpr font, gpr palette) {
    const int32_t left = glyph / GLYPHS_PER_COLUMN * GLYPH_WIDTH;
    const int32_t top = glyph % GLYPHS_PER_COLUMN * GLYPH_HEIGHT;
    const AeroTexture texture = {TEXTURE_PALETTE, 4, (uint32_t)font, TEXTURE_CLAMPED, FONT_IMAGE_WIDTH, left, top,
                                 left + GLYPH_WIDTH - 1, top + GLYPH_HEIGHT - 1};
    aero_gfx(list, 0xFD100000u, (uint32_t)palette);
    aero_gfx(list, 0xE8000000u, 0);
    aero_gfx(list, 0xF5000100u, 0x07000000u);
    aero_gfx(list, 0xE6000000u, 0);
    aero_gfx(list, 0xF0000000u, 0x0703C000u);
    aero_gfx_pipe_sync(list);
    aero_gfx_texture(list, &texture);
    aero_gfx_texture_rectangle(list, x, y, x + GLYPH_WIDTH, y + GLYPH_HEIGHT,
                               (uint32_t)left << 21 | ((uint32_t)top << 5 & 0xFFFF), 0x04000400u);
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
        const uint16_t place = MEM_HU(i * 2, PLACE_VALUES);
        if (place == 0) do_break(DIVISION_TRAP);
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
    return (AeroDisplayList){rdram, MEM_W(0, holder)};
}

static void close_list(AeroDisplayList list, gpr holder) {
    uint8_t* rdram = list.rdram;
    MEM_W(0, holder) = (int32_t)list.cursor;
}

static PakTextStyle text_style_argument(uint8_t* rdram, recomp_context* ctx) {
    return (PakTextStyle){(uint16_t)ctx->r5, (uint16_t)ctx->r6, (uint16_t)ctx->r7, MEM_W(0x10, ctx->r29)};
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
    draw_glyph(&list, (uint16_t)ctx->r5, (uint16_t)ctx->r6, (uint16_t)ctx->r7, MEM_W(0x10, ctx->r29),
               MEM_W(0x14, ctx->r29));
    close_list(list, ctx->r4);
}

void aero_draw_pak_text(uint8_t* rdram, recomp_context* ctx) {
    AeroDisplayList list = open_list(rdram, ctx->r4);
    aero_gfx_pak_text(&list, text_style_argument(rdram, ctx), MEM_W(0x14, ctx->r29));
    close_list(list, ctx->r4);
}

void aero_draw_pak_note_name(uint8_t* rdram, recomp_context* ctx) {
    AeroDisplayList list = open_list(rdram, ctx->r4);
    const gpr note = aero_pak_note(MEM_W(0x18, ctx->r29), MEM_BU(0x17, ctx->r29));
    aero_gfx_pak_note_name(&list, text_style_argument(rdram, ctx), note);
    close_list(list, ctx->r4);
}

void aero_draw_pak_number(uint8_t* rdram, recomp_context* ctx) {
    AeroDisplayList list = open_list(rdram, ctx->r4);
    aero_gfx_pak_number(&list, text_style_argument(rdram, ctx), MEM_BU(0x17, ctx->r29), MEM_HU(0x1A, ctx->r29));
    close_list(list, ctx->r4);
}

static float move_pointer(float position, float change, float lowest, float highest) {
    float moved = position + change;
    if (moved < lowest) moved = 0.0f;
    return highest < moved ? highest : moved;
}

static void move_pointer_axis(uint8_t* rdram, gpr pointer, int stick_field, int position, int speed, int lowest,
                              float sign) {
    const int8_t stick = MEM_B(stick_field, MEM_W(POINTER_PAD, pointer));
    if (abs(stick) < STICK_DEAD_ZONE) return;
    const float change = sign * ((float)stick * aero_guest_load_f32(rdram, pointer, speed));
    aero_guest_store_f32(rdram, pointer, position,
                         move_pointer(aero_guest_load_f32(rdram, pointer, position), change,
                                      aero_guest_load_f32(rdram, pointer, lowest),
                                      aero_guest_load_f32(rdram, pointer, lowest + 4)));
}

void aero_draw_stick_pointer(uint8_t* rdram, recomp_context* ctx) {
    const gpr pointer = ctx->r5;
    AeroDisplayList list = open_list(rdram, ctx->r4);
    aero_gfx_begin_pak_text(&list);
    move_pointer_axis(rdram, pointer, PAD_STICK_X, POINTER_X, POINTER_SPEED_X, POINTER_LEFT, 1.0f);
    move_pointer_axis(rdram, pointer, PAD_STICK_Y, POINTER_Y, POINTER_SPEED_Y, POINTER_TOP, -1.0f);
    const uint32_t x = aero_float_to_u32(aero_guest_load_f32(rdram, pointer, POINTER_X));
    const uint32_t y = aero_float_to_u32(aero_guest_load_f32(rdram, pointer, POINTER_Y));
    aero_gfx_pak_glyph(&list, (uint16_t)x, (uint16_t)y, MEM_HU(POINTER_GLYPH + 2, pointer), PAK_TEXT_PALETTE);
    close_list(list, ctx->r4);
}

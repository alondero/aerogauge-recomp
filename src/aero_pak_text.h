#ifndef AERO_PAK_TEXT_H
#define AERO_PAK_TEXT_H

#include "aero_display_list.h"

#define PAK_TEXT_PALETTE AERO_GUEST(0x80092C10u, 0x80090B70u)

typedef struct {
    uint16_t x, y, spacing;
    gpr palette;
} PakTextStyle;

void aero_gfx_begin_pak_text(AeroDisplayList* list);
void aero_gfx_pak_text_alpha(AeroDisplayList* list, uint32_t alpha);
void aero_gfx_pak_glyph(AeroDisplayList* list, uint16_t x, uint16_t y, uint16_t glyph, gpr palette);
void aero_gfx_pak_text(AeroDisplayList* list, PakTextStyle style, gpr text);
void aero_gfx_pak_number(AeroDisplayList* list, PakTextStyle style, uint8_t digits, uint16_t value);
void aero_gfx_pak_note_name(AeroDisplayList* list, PakTextStyle style, gpr note);

#endif

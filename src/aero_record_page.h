#ifndef AERO_RECORD_PAGE_H
#define AERO_RECORD_PAGE_H

#include "aero_menu_tile.h"

enum {
    LAP_ROWS = 5,
    POINT_SIZE = 4,
    POINT_X = 0,
    POINT_Y = 2,
    TEN_MINUTES = 600000000,

    TIME_LOCALS = 0x2C,
    TIME_MILLISECONDS = 0x00,
    TIME_SECONDS = 0x04,
    TIME_MINUTES = 0x08,
    TIME_TEXT = 0x10,
};

typedef struct { AeroRegional time, missing; } TimeFormats;

void aero_format_record_time(uint8_t* rdram, recomp_context* ctx, gpr locals, AeroRegional format, int32_t time);
void aero_format_missing_time(uint8_t* rdram, recomp_context* ctx, gpr locals, AeroRegional format);
void aero_draw_record_text(uint8_t* rdram, recomp_context* ctx, gpr holder, int32_t x, int32_t y, gpr text);
void aero_draw_unused_lap(uint8_t* rdram, recomp_context* ctx, gpr holder, gpr color, int32_t top);
void aero_draw_corner_marks(uint8_t* rdram, recomp_context* ctx);

#endif

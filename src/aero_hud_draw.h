#ifndef AERO_HUD_DRAW_H
#define AERO_HUD_DRAW_H

#include "aero_display_list.h"
#include "aero_guest_math.h"

#define HUD_WHITE                           0xFFFFFFFFu

#define GFX_DISABLE_TEXTURE                 0xBB000000u
#define TEXTURE_SCALE(scale)                ((scale) << 16 | (scale))
#define TEXTURE_SCALE_HALF                  TEXTURE_SCALE(0x8000u)
#define TEXTURE_SCALE_THIRTY_SECOND         TEXTURE_SCALE(0x0800u)

enum {
    GLYPH_TEXTURE = 0x00,
    GLYPH_LEFT = 0x04,
    GLYPH_TOP = 0x06,
    GLYPH_WIDTH = 0x08,
    GLYPH_HEIGHT = 0x0A,
    GLYPH_SIZE = 0x0C,
};

typedef struct {
    int32_t minutes;
    int32_t seconds;
    int32_t milliseconds;
} HudTimeSlots;

typedef struct {
    uint8_t* rdram;
    recomp_context* ctx;
    gpr caller_stack;
    gpr caller_holder;
    gpr holder;
} HudDraw;

static inline HudDraw hud_begin(uint8_t* rdram, recomp_context* ctx, gpr caller_holder, int32_t frame_size,
                                int32_t holder_slot) {
    HudDraw draw = {rdram, ctx, 0, caller_holder, 0};
    draw.caller_stack = aero_guest_enter(ctx, frame_size);
    draw.holder = ADD32(ctx->r29, holder_slot);
    POINTEE_W(draw.holder) = POINTEE_W(caller_holder);
    return draw;
}

static inline void hud_end(HudDraw* draw) {
    uint8_t* rdram = draw->rdram;
    POINTEE_W(draw->caller_holder) = POINTEE_W(draw->holder);
    draw->ctx->r29 = draw->caller_stack;
}

static inline gpr hud_stack(const HudDraw* draw, int32_t slot) {
    return ADD32(draw->ctx->r29, slot);
}

static inline void hud_emit(HudDraw* draw, uint32_t w0, uint32_t w1) {
    aero_guest_emit(draw->rdram, draw->holder, w0, w1);
}

static inline void hud_pipe_sync(HudDraw* draw) {
    hud_emit(draw, GFX_PIPE_SYNC, 0);
}

static inline void hud_render_mode(HudDraw* draw, uint32_t mode) {
    hud_emit(draw, GFX_SET_RENDER_MODE, mode);
}

static inline void hud_primitive_color(HudDraw* draw, uint32_t color) {
    hud_emit(draw, GFX_SET_PRIMITIVE_COLOR, color);
}

static inline void hud_modulate_primitive(HudDraw* draw) {
    hud_emit(draw, COMBINE_TEXTURE_BY_PRIMITIVE_COLORS, COMBINE_TEXTURE_BY_PRIMITIVE_ALPHAS);
}

static inline uint32_t hud_load_color(uint8_t* rdram, gpr color) {
    return aero_rgba(ELEMENT_BU(color, COLOR_RED), ELEMENT_BU(color, COLOR_GREEN), ELEMENT_BU(color, COLOR_BLUE),
                     ELEMENT_BU(color, COLOR_ALPHA));
}

static inline void hud_text_color(HudDraw* draw, int32_t red, int32_t green, int32_t blue, int32_t alpha) {
    aero_guest_call(draw->rdram, draw->ctx, AERO_ENTRY(aero_set_text_color), red, green, blue, alpha);
}

static inline void hud_text_white(HudDraw* draw) {
    hud_text_color(draw, 255, 255, 255, 255);
}

static inline void hud_text_position(HudDraw* draw, int32_t x, int32_t y) {
    aero_guest_call(draw->rdram, draw->ctx, AERO_ENTRY(aero_set_text_position), x, y, draw->ctx->r6,
                    draw->ctx->r7);
}

static inline void hud_text_advance(HudDraw* draw, int32_t advance) {
    aero_guest_call(draw->rdram, draw->ctx, AERO_ENTRY(aero_set_text_advance), advance, draw->ctx->r5,
                    draw->ctx->r6, draw->ctx->r7);
}

static inline void hud_text_full_size(HudDraw* draw) {
    draw->ctx->f12.d = 1.0;
    draw->ctx->f14.d = 1.0;
    aero_guest_call(draw->rdram, draw->ctx, AERO_ENTRY(aero_set_text_scale), draw->ctx->r4, draw->ctx->r5,
                    draw->ctx->r6, draw->ctx->r7);
}

static inline void hud_print(HudDraw* draw, gpr text, gpr font) {
    aero_guest_call(draw->rdram, draw->ctx, AERO_ENTRY(aero_draw_text), draw->holder, text, font, 0);
}

static inline void hud_format_time(HudDraw* draw, const HudTimeSlots* slots, gpr text, gpr format) {
    uint8_t* rdram = draw->rdram;
    const gpr stack = draw->ctx->r29;
    MEM_W(STACK_ARGUMENT(4), stack) = MEM_W(slots->milliseconds, stack);
    aero_guest_call(rdram, draw->ctx, AERO_ENTRY(aero_format_text), text, format, MEM_W(slots->minutes, stack),
                    MEM_W(slots->seconds, stack));
}

static inline void hud_print_format(HudDraw* draw, int32_t text_slot, gpr format, gpr value, gpr font) {
    const gpr text = hud_stack(draw, text_slot);
    aero_guest_call(draw->rdram, draw->ctx, AERO_ENTRY(aero_format_text), text, format, value, draw->ctx->r7);
    hud_print(draw, text, font);
}

static inline void hud_split_time(HudDraw* draw, const HudTimeSlots* slots, int32_t time) {
    aero_guest_call(draw->rdram, draw->ctx, AERO_ENTRY(aero_split_race_time), hud_stack(draw, slots->minutes),
                    hud_stack(draw, slots->seconds), hud_stack(draw, slots->milliseconds), time);
}

static inline void hud_turned_sprite(HudDraw* draw, gpr sprite, uint32_t x, uint32_t y, int turned) {
    uint8_t* rdram = draw->rdram;
    MEM_W(STACK_ARGUMENT(4), draw->ctx->r29) = turned;
    aero_guest_call(rdram, draw->ctx, AERO_ENTRY(aero_draw_hud_sprite), draw->holder, (uint16_t)x, (uint16_t)y,
                    sprite);
}

static inline void hud_sprite(HudDraw* draw, gpr sprite, uint32_t x, uint32_t y) {
    hud_turned_sprite(draw, sprite, x, y, 0);
}

#endif

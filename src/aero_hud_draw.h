#ifndef AERO_HUD_DRAW_H
#define AERO_HUD_DRAW_H

#include "aero_display_list.h"

#define FONT_LARGE   AERO_GUEST(0x8008BEBCu, 0x8008BA5Cu)
#define FONT_MESSAGE AERO_GUEST(0x8008C31Cu, 0x8008BEBCu)
#define FONT_SMALL   AERO_GUEST(0x8008C540u, 0x8008C0E0u)
#define SPRINTF      AERO_ADDR(0x8006BA04u, 0x8006D324u)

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
    MEM_W(0, draw.holder) = MEM_W(0, caller_holder);
    return draw;
}

static inline void hud_end(HudDraw* draw) {
    uint8_t* rdram = draw->rdram;
    MEM_W(0, draw->caller_holder) = MEM_W(0, draw->holder);
    draw->ctx->r29 = draw->caller_stack;
}

static inline gpr hud_stack(const HudDraw* draw, int32_t slot) {
    return ADD32(draw->ctx->r29, slot);
}

static inline void hud_emit(HudDraw* draw, uint32_t w0, uint32_t w1) {
    aero_guest_emit(draw->rdram, draw->holder, w0, w1);
}

static inline void hud_pipe_sync(HudDraw* draw) {
    hud_emit(draw, 0xE7000000u, 0);
}

static inline void hud_render_mode(HudDraw* draw, uint32_t mode) {
    hud_emit(draw, 0xB900031Du, mode);
}

static inline void hud_primitive_color(HudDraw* draw, uint32_t color) {
    hud_emit(draw, 0xFA000000u, color);
}

static inline void hud_modulate_primitive(HudDraw* draw) {
    hud_emit(draw, 0xFC119623u, 0xFF2FFFFFu);
}

static inline uint32_t hud_load_color(uint8_t* rdram, gpr color) {
    return aero_rgba(MEM_BU(0, color), MEM_BU(1, color), MEM_BU(2, color), MEM_BU(3, color));
}

static inline void hud_text_color(HudDraw* draw, int32_t red, int32_t green, int32_t blue, int32_t alpha) {
    aero_guest_call(draw->rdram, draw->ctx, AERO_ADDR(0x8001F75Cu, 0x80020014u), red, green, blue, alpha);
}

static inline void hud_text_white(HudDraw* draw) {
    hud_text_color(draw, 255, 255, 255, 255);
}

static inline void hud_text_position(HudDraw* draw, int32_t x, int32_t y) {
    aero_guest_call(draw->rdram, draw->ctx, AERO_ADDR(0x8001F6B4u, 0x8001FF64u), x, y, draw->ctx->r6,
                    draw->ctx->r7);
}

static inline void hud_text_advance(HudDraw* draw, int32_t advance) {
    aero_guest_call(draw->rdram, draw->ctx, AERO_ADDR(0x8001F6F4u, 0x8001FFA4u), advance, draw->ctx->r5,
                    draw->ctx->r6, draw->ctx->r7);
}

static inline void hud_text_full_size(HudDraw* draw) {
    draw->ctx->f12.d = 1.0;
    draw->ctx->f14.d = 1.0;
    aero_guest_call(draw->rdram, draw->ctx, AERO_ADDR(0x8001F700u, 0x8001FFB0u), draw->ctx->r4, draw->ctx->r5,
                    draw->ctx->r6, draw->ctx->r7);
}

static inline void hud_print(HudDraw* draw, gpr text, gpr font) {
    aero_guest_call(draw->rdram, draw->ctx, AERO_ADDR(0x8001F790u, 0x80020048u), draw->holder, text, font, 0);
}

static inline void hud_format_time(HudDraw* draw, const HudTimeSlots* slots, gpr text, gpr format) {
    uint8_t* rdram = draw->rdram;
    const gpr stack = draw->ctx->r29;
    MEM_W(0x10, stack) = MEM_W(slots->milliseconds, stack);
    aero_guest_call(rdram, draw->ctx, SPRINTF, text, format, MEM_W(slots->minutes, stack),
                    MEM_W(slots->seconds, stack));
}

static inline void hud_print_format(HudDraw* draw, int32_t text_slot, gpr format, gpr value, gpr font) {
    const gpr text = hud_stack(draw, text_slot);
    aero_guest_call(draw->rdram, draw->ctx, SPRINTF, text, format, value, draw->ctx->r7);
    hud_print(draw, text, font);
}

static inline void hud_split_time(HudDraw* draw, const HudTimeSlots* slots, int32_t time) {
    aero_guest_call(draw->rdram, draw->ctx, AERO_ADDR(0x80016238u, 0x80016BCCu), hud_stack(draw, slots->minutes),
                    hud_stack(draw, slots->seconds), hud_stack(draw, slots->milliseconds), time);
}

static inline void hud_sprite(HudDraw* draw, gpr sprite, uint32_t x, uint32_t y) {
    uint8_t* rdram = draw->rdram;
    MEM_W(0x10, draw->ctx->r29) = 0;
    aero_guest_call(rdram, draw->ctx, AERO_ADDR(0x80019D0Cu, 0x8001A750u), draw->holder, (uint16_t)x, (uint16_t)y,
                    sprite);
}

#endif

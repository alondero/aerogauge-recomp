#include "aero_display_list.h"
#include "aero_guest_math.h"
#include "aero_menu_sprite.h"

enum {
    CREDITS_ROWS = 0x00,
    CREDITS_FAST = 0x04,
    CREDITS_FIRST_LINE = 0x08,
    CREDITS_SCROLL_Y = 0x0C,
    CREDITS_LINE_COUNT = 0x10,
    CREDITS_FONT = 0x14,
    CREDITS_BACKDROP_LEVEL = 0x18,
    CREDITS_STARTED = 0x1C,

    FONT_METRICS = 0x04,
    METRICS_LINE_HEIGHT = 0x0A,

    CREDITS_MUSIC = 2,
    BACKDROP_LEVEL_LIMIT = 120,
    SCROLL_AREA_HEIGHT = 224,
    CREDIT_LINE_SIZE = 4,
};

static int32_t line_height(uint8_t* rdram) {
    const gpr font = MEM_W(CREDITS_FONT, CREDITS);
    return MEM_H(METRICS_LINE_HEIGHT, MEM_W(FONT_METRICS, font));
}

static float scroll_y(uint8_t* rdram) {
    return aero_guest_load_f32(rdram, CREDITS, CREDITS_SCROLL_Y);
}

static void set_scroll_y(uint8_t* rdram, float y) {
    aero_guest_store_f32(rdram, CREDITS, CREDITS_SCROLL_Y, y);
}

static void start_credits(uint8_t* rdram, recomp_context* ctx) {
    GLOBAL_H(MUSIC_VOLUME_LEVEL) = MUSIC_FULL_VOLUME;
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_play_music_slot), CREDITS_MUSIC, 0, 0, 0);
    MEM_W(CREDITS_FAST, CREDITS) = 0;
    MEM_W(CREDITS_FIRST_LINE, CREDITS) = 0;
    set_scroll_y(rdram, 232.0f);
    MEM_W(CREDITS_ROWS, CREDITS) = SCROLL_AREA_HEIGHT / line_height(rdram) + 1;
    MEM_B(CREDITS_BACKDROP_LEVEL, CREDITS) = 100;
    MEM_W(CREDITS_STARTED, CREDITS) = 1;
}

static void adjust_backdrop(uint8_t* rdram, uint32_t held) {
    if (held & MENU_BUTTON_A) {
        const uint8_t level = MEM_BU(CREDITS_BACKDROP_LEVEL, CREDITS);
        if (level < BACKDROP_LEVEL_LIMIT) MEM_B(CREDITS_BACKDROP_LEVEL, CREDITS) = level + 1;
    }
    if (held & MENU_BUTTON_B) {
        const uint8_t level = MEM_BU(CREDITS_BACKDROP_LEVEL, CREDITS);
        if (level > 0) MEM_B(CREDITS_BACKDROP_LEVEL, CREDITS) = level - 1;
    }
}

static void scroll_credits(uint8_t* rdram, uint32_t held) {
    double speed = 10.0;
    if (MEM_W(CREDITS_FAST, CREDITS) == 0) {
        adjust_backdrop(rdram, held);
        speed = 0.5;
    }
    set_scroll_y(rdram, (float)((double)scroll_y(rdram) - speed));
    if (scroll_y(rdram) < (float)-line_height(rdram)) {
        MEM_W(CREDITS_FIRST_LINE, CREDITS) = (int32_t)((uint32_t)MEM_W(CREDITS_FIRST_LINE, CREDITS) + 1);
        set_scroll_y(rdram, scroll_y(rdram) + (float)line_height(rdram));
    }
}

void aero_update_credits(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x20 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const uint32_t pressed = (uint32_t)aero_guest_result(rdram, ctx, AERO_ENTRY(aero_pad_pressed), 0, 0, 0, 0);
    const uint32_t held = (uint32_t)aero_guest_result(rdram, ctx, AERO_ENTRY(aero_pad_held), 0, 0, 0, 0);
    if (MEM_W(CREDITS_STARTED, CREDITS) == 0) start_credits(rdram, ctx);
    if (pressed & MENU_BUTTON_START) MEM_W(CREDITS_FAST, CREDITS) = MEM_W(CREDITS_FAST, CREDITS) ^ 1;
    scroll_credits(rdram, held);
    if (MEM_W(CREDITS_FIRST_LINE, CREDITS) >= MEM_W(CREDITS_LINE_COUNT, CREDITS)) {
        ctx->f12.fl = 2.0f;
        if (aero_guest_result(rdram, ctx, AERO_ENTRY(aero_fade_sequence), ctx->r4, 0, 0, MUSIC_FULL_VOLUME) != 0) {
            MEM_W(CREDITS_STARTED, CREDITS) = 0;
            aero_guest_call(rdram, ctx, AERO_ENTRY(aero_return_to_logos), 0, 0, 0, 0);
        }
    }
    ctx->r29 = caller_stack;
}

static void begin_credits(uint8_t* rdram, gpr holder) {
    AeroDisplayList list = {rdram, POINTEE_W(holder)};
    aero_gfx(&list, GFX_SET_SCISSOR | aero_rectangle_corner(16, 8), aero_rectangle_corner(303, 231));
    aero_gfx_pipe_sync(&list);
    aero_gfx(&list, GFX_SET_CYCLE_TYPE, CYCLE_TYPE_ONE);
    aero_gfx(&list, GFX_SET_RENDER_MODE, 0x0C084000u);
    POINTEE_W(holder) = (int32_t)list.cursor;
}

static int32_t whole_pixels(float value) {
    return aero_japan ? (int32_t)(int64_t)value : (int32_t)value;
}

static void draw_credit_lines(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    enum { TEXT_X = 19 };
    const int32_t rows = whole_pixels((238.0f - scroll_y(rdram)) / (float)line_height(rdram));
    int32_t line = MEM_W(CREDITS_FIRST_LINE, CREDITS);
    for (int32_t row = 0; row < rows && line < MEM_W(CREDITS_LINE_COUNT, CREDITS); ++row, ++line) {
        const int32_t offset = (int32_t)((uint32_t)line_height(rdram) * (uint32_t)row);
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_text_position), TEXT_X,
                        whole_pixels((float)offset + scroll_y(rdram)), 0, 0);
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_draw_text), holder,
                        MEM_W((uint32_t)line * CREDIT_LINE_SIZE, CREDIT_LINES), MEM_W(CREDITS_FONT, CREDITS), 0);
    }
}

void aero_draw_credits(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x80, LIST_SLOT = 0x7C };
    const gpr cursor = ctx->r5;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr holder = ADD32(ctx->r29, LIST_SLOT);
    POINTEE_W(holder) = POINTEE_W(cursor);
    begin_credits(rdram, holder);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_text_color), 255, 230, 230, 255);
    ctx->f12.d = 1.0;
    ctx->f14.d = 1.0;
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_text_scale), 0, 0, 0, 0);
    draw_credit_lines(rdram, ctx, holder);
    if (MEM_W(CREDITS_FAST, CREDITS) == 0) {
        const gpr picture = aero_guest_result(rdram, ctx, AERO_ENTRY(aero_last_framebuffer), 0, 0, 0, 0);
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_draw_backdrop), holder, picture,
                        MEM_BU(CREDITS_BACKDROP_LEVEL, CREDITS), 0);
    }
    POINTEE_W(cursor) = POINTEE_W(holder);
    ctx->r29 = caller_stack;
}

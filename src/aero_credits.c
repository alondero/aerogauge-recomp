#include "aero_display_list.h"
#include "aero_guest_math.h"

#define CREDITS      AERO_GUEST(0x80082814u, 0x800823E4u)
#define CREDIT_LINES AERO_GUEST(0x800821F0u, 0x80081F60u)
#define MUSIC_VOLUME AERO_GUEST(0x80109BDCu, 0x80106CCCu)

#define PLAY_MUSIC        AERO_ADDR(0x800005C0u, 0x800005C0u)
#define FADE_MUSIC        AERO_ADDR(0x800048B0u, 0x80004ACCu)
#define PAD_HELD          AERO_ADDR(0x80009438u, 0x800099B4u)
#define PAD_PRESSED       AERO_ADDR(0x80009460u, 0x800099E0u)
#define FRAME_BUFFER      AERO_ADDR(0x8001E8A4u, 0x8001F144u)
#define SET_TEXT_POSITION AERO_ADDR(0x8001F6B4u, 0x8001FF64u)
#define SET_TEXT_SCALE    AERO_ADDR(0x8001F700u, 0x8001FFB0u)
#define SET_TEXT_COLOR    AERO_ADDR(0x8001F75Cu, 0x80020014u)
#define DRAW_TEXT         AERO_ADDR(0x8001F790u, 0x80020048u)
#define DRAW_BACKDROP     AERO_ADDR(0x80023930u, 0x800244A0u)
#define LEAVE_TO_TITLE    AERO_ADDR(0x800265A0u, 0x80026E00u)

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

    BUTTON_START = 0x1000,
    BUTTON_B = 0x4000,
    BUTTON_A = 0x8000,

    CREDITS_MUSIC = 2,
    MUSIC_FULL_VOLUME = 0x6E14,
    BACKDROP_LEVEL_LIMIT = 120,
    SCROLL_AREA_HEIGHT = 224,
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
    MEM_H(0, MUSIC_VOLUME) = MUSIC_FULL_VOLUME;
    aero_guest_call(rdram, ctx, PLAY_MUSIC, CREDITS_MUSIC, 0, 0, 0);
    MEM_W(CREDITS_FAST, CREDITS) = 0;
    MEM_W(CREDITS_FIRST_LINE, CREDITS) = 0;
    set_scroll_y(rdram, 232.0f);
    MEM_W(CREDITS_ROWS, CREDITS) = SCROLL_AREA_HEIGHT / line_height(rdram) + 1;
    MEM_B(CREDITS_BACKDROP_LEVEL, CREDITS) = 100;
    MEM_W(CREDITS_STARTED, CREDITS) = 1;
}

static void adjust_backdrop(uint8_t* rdram, uint32_t held) {
    if (held & BUTTON_A) {
        const uint8_t level = MEM_BU(CREDITS_BACKDROP_LEVEL, CREDITS);
        if (level < BACKDROP_LEVEL_LIMIT) MEM_B(CREDITS_BACKDROP_LEVEL, CREDITS) = level + 1;
    }
    if (held & BUTTON_B) {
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
    const uint32_t pressed = (uint32_t)aero_guest_result(rdram, ctx, PAD_PRESSED, 0, 0, 0, 0);
    const uint32_t held = (uint32_t)aero_guest_result(rdram, ctx, PAD_HELD, 0, 0, 0, 0);
    if (MEM_W(CREDITS_STARTED, CREDITS) == 0) start_credits(rdram, ctx);
    if (pressed & BUTTON_START) MEM_W(CREDITS_FAST, CREDITS) = MEM_W(CREDITS_FAST, CREDITS) ^ 1;
    scroll_credits(rdram, held);
    if (MEM_W(CREDITS_FIRST_LINE, CREDITS) >= MEM_W(CREDITS_LINE_COUNT, CREDITS)) {
        ctx->f12.fl = 2.0f;
        if (aero_guest_result(rdram, ctx, FADE_MUSIC, ctx->r4, 0, 0, MUSIC_FULL_VOLUME) != 0) {
            MEM_W(CREDITS_STARTED, CREDITS) = 0;
            aero_guest_call(rdram, ctx, LEAVE_TO_TITLE, 0, 0, 0, 0);
        }
    }
    ctx->r29 = caller_stack;
}

static void begin_credits(uint8_t* rdram, gpr holder) {
    AeroDisplayList list = {rdram, MEM_W(0, holder)};
    aero_gfx(&list, 0xED040020u, 0x004BC39Cu);
    aero_gfx_pipe_sync(&list);
    aero_gfx(&list, 0xBA001402u, 0);
    aero_gfx(&list, 0xB900031Du, 0x0C084000u);
    MEM_W(0, holder) = (int32_t)list.cursor;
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
        aero_guest_call(rdram, ctx, SET_TEXT_POSITION, TEXT_X, whole_pixels((float)offset + scroll_y(rdram)), 0, 0);
        aero_guest_call(rdram, ctx, DRAW_TEXT, holder, MEM_W((uint32_t)line * 4, CREDIT_LINES),
                        MEM_W(CREDITS_FONT, CREDITS), 0);
    }
}

void aero_draw_credits(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x80, LIST_SLOT = 0x7C };
    const gpr cursor = ctx->r5;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr holder = ADD32(ctx->r29, LIST_SLOT);
    MEM_W(0, holder) = MEM_W(0, cursor);
    begin_credits(rdram, holder);
    aero_guest_call(rdram, ctx, SET_TEXT_COLOR, 255, 230, 230, 255);
    ctx->f12.d = 1.0;
    ctx->f14.d = 1.0;
    aero_guest_call(rdram, ctx, SET_TEXT_SCALE, 0, 0, 0, 0);
    draw_credit_lines(rdram, ctx, holder);
    if (MEM_W(CREDITS_FAST, CREDITS) == 0) {
        const gpr picture = aero_guest_result(rdram, ctx, FRAME_BUFFER, 0, 0, 0, 0);
        aero_guest_call(rdram, ctx, DRAW_BACKDROP, holder, picture, MEM_BU(CREDITS_BACKDROP_LEVEL, CREDITS), 0);
    }
    MEM_W(0, cursor) = MEM_W(0, holder);
    ctx->r29 = caller_stack;
}

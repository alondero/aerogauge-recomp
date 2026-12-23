#include "aero_ghost_save.h"

#define SLOT_BLINK_TICK      AERO_GUEST(0x8008F200u, 0x8008D160u)
#define CHOICE_BLINK_TICK    AERO_GUEST(0x8008F1E8u, 0x8008D148u)
#define CHOICE_TEXT_COLOR    AERO_GUEST(0x8008F1C8u, 0x8008D128u)
#define CHOICE_SHADE_COLOR   AERO_GUEST(0x8008F1ECu, 0x8008D14Cu)
#define SAVE_CHOICE_RECT     AERO_GUEST(0x8008F1F0u, 0x8008D150u)
#define SKIP_CHOICE_RECT     AERO_GUEST(0x8008F1F8u, 0x8008D158u)
#define EMPTY_SHADE_COLOR    AERO_GUEST(0x8008F204u, 0x8008D164u)
#define SLOT_CRAFT_POSITION  AERO_GUEST(0x8008F208u, 0x8008D168u)
#define SLOT_CRAFT_ROTATION  AERO_GUEST(0x8008F214u, 0x8008D174u)
#define SLOT_VIEWPORT        AERO_GUEST(0x8008ED50u, 0x8008CCB0u)
#define SLOT_TIME_FORMAT     AERO_GUEST(0x800978A0u, 0x80095110u)
#define DRAW_CRAFT_MODEL     AERO_ADDR(0x80021B38u, 0x80022538u)

enum { TICK_VISIBLE = 8, TICK_PERIOD = 16 };

static int is_tick_visible(uint8_t* rdram, gpr tick) {
    return MEM_BU(0, tick) < TICK_VISIBLE;
}

void aero_draw_save_choices(uint8_t* rdram, recomp_context* ctx) {
    static const AeroPicture k_labels[] = {
        {TEXTURE_INTENSITY, 4, SHARED_ASSET(0x803388E8u), 160, 13},
        {TEXTURE_INTENSITY, 4, SHARED_ASSET(0x80339118u), 160, 13},
    };
    static const AeroRect k_areas[] = {{29, 61, 181, 74}, {29, 76, 181, 89}};
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, ctx->r4, 0x78);
    AeroDisplayList list = aero_begin_tile(rdram, ctx, BEGIN_SOLID_TILE, frame.holder, CHOICE_TEXT_COLOR);
    aero_gfx_draw_picture(&list, &k_labels[0], k_areas[0]);
    aero_gfx_pipe_sync(&list);
    aero_gfx_draw_picture(&list, &k_labels[1], k_areas[1]);
    aero_close_tile(ctx, frame, &list);
}

static void shade_choice(uint8_t* rdram, recomp_context* ctx, gpr holder, gpr area) {
    aero_menu_call(rdram, ctx, FILL_RECT, holder, CHOICE_SHADE_COLOR, area);
}

void aero_shade_save_choice(uint8_t* rdram, recomp_context* ctx) {
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, ctx->r4, 0x28);
    const uint8_t choice = MEM_BU(0, SAVE_CHOICE);
    if (choice == CHOICE_SKIP) {
        if (is_tick_visible(rdram, CHOICE_BLINK_TICK)) shade_choice(rdram, ctx, frame.holder, SAVE_CHOICE_RECT);
        shade_choice(rdram, ctx, frame.holder, SKIP_CHOICE_RECT);
    } else if (choice == CHOICE_SAVE) {
        shade_choice(rdram, ctx, frame.holder, SAVE_CHOICE_RECT);
        if (is_tick_visible(rdram, CHOICE_BLINK_TICK)) shade_choice(rdram, ctx, frame.holder, SKIP_CHOICE_RECT);
    } else if (aero_is_slot_choice(choice)) {
        shade_choice(rdram, ctx, frame.holder, SAVE_CHOICE_RECT);
    }
    AeroDisplayList list = {rdram, MEM_W(0, frame.holder)};
    aero_close_tile(ctx, frame, &list);
    aero_step_counter(rdram, CHOICE_BLINK_TICK, TICK_PERIOD);
}

void aero_draw_save_slots(uint8_t* rdram, recomp_context* ctx) {
    static const AeroPicture k_slots = {TEXTURE_INTENSITY, 4, SHARED_ASSET(0x803384F0u), 96, 26};
    static const AeroPicture k_cursors[] = {
        {TEXTURE_INTENSITY, 4, SHARED_ASSET(0x80333D08u), 48, 19},
        {TEXTURE_INTENSITY, 4, SHARED_ASSET(0x80333ED8u), 48, 19},
    };
    static const AeroRect k_cursor_areas[] = {{54, 94, 102, 113}, {102, 94, 150, 113}};
    const uint8_t is_active = (uint8_t)ctx->r5;
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, ctx->r4, 0xA0);
    AeroDisplayList list = aero_begin_tile(rdram, ctx, BEGIN_SOLID_TILE, frame.holder, CHOICE_TEXT_COLOR);
    aero_gfx_draw_picture(&list, &k_slots, (AeroRect){54, 93, 150, 114});
    const uint8_t choice = MEM_BU(0, SAVE_CHOICE);
    if (is_active && aero_is_slot_choice(choice)) {
        const int slot = choice - CHOICE_FIRST_SLOT;
        aero_gfx_load_picture(&list, &k_cursors[slot]);
        if (is_tick_visible(rdram, SLOT_BLINK_TICK)) aero_gfx_fill_area(&list, k_cursor_areas[slot]);
    }
    aero_close_tile(ctx, frame, &list);
    aero_step_counter(rdram, SLOT_BLINK_TICK, TICK_PERIOD);
}

void aero_draw_slot_panel(uint8_t* rdram, recomp_context* ctx) {
    static const AeroPicture k_panel = {TEXTURE_INTENSITY, 4, SHARED_ASSET(0x80339948u), 144, 54};
    aero_draw_tinted_picture_part(rdram, ctx, BEGIN_SOLID_TILE, SLOT_PANEL_COLOR, &k_panel,
                                  (AeroRect){31, 124, 175, 178});
}

void aero_draw_slot_details(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x50, MILLISECONDS = 0x24, SECONDS = 0x28, MINUTES = 0x2C, TEXT = 0x30 };
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, ctx->r4, FRAME);
    const gpr locals = ctx->r29;
    const gpr text = ADD32(locals, TEXT);
    const gpr sprites[] = {SLOT_COURSE_SPRITE, SLOT_CRAFT_SPRITE};
    for (int i = 0; i < 2; ++i) {
        ctx->r5 = sprites[i];
        aero_draw_menu_part(rdram, ctx, aero_draw_palette_picture, frame.holder);
    }
    aero_set_text_color(rdram, ctx, 0xFFFFFFFFu);
    aero_guest_call(rdram, ctx, SPLIT_RACE_TIME, ADD32(locals, MINUTES), ADD32(locals, SECONDS),
                    ADD32(locals, MILLISECONDS), MEM_W(0, SLOT_TIME));
    MEM_W(0x10, locals) = MEM_W(MILLISECONDS, locals);
    aero_guest_call(rdram, ctx, FORMAT_TEXT, text, SLOT_TIME_FORMAT, MEM_W(MINUTES, locals), MEM_W(SECONDS, locals));
    aero_draw_text_at(rdram, ctx, frame.holder, 73, 140, text, TIME_FONT);
    aero_close_list(rdram, ctx, frame);
}

void aero_draw_empty_slot(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0xA8, SHADE_AREA = 0x80, SHADE_COLOR = 0x88, LEFT = 81, TOP = 126, SHOWN_WIDTH = 43, STRIP = 25 };
    static const AeroPicture k_no_data = {TEXTURE_INTENSITY_ALPHA, 8, SHARED_ASSET(0x80335ED8u), 48, 50};
    static const AeroRect k_shades[] = {{32, 126, 80, 176}, {124, 126, 174, 176}};
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, ctx->r4, FRAME);
    const gpr area = ADD32(ctx->r29, SHADE_AREA);
    const gpr color = ADD32(ctx->r29, SHADE_COLOR);
    MEM_W(0, color) = MEM_W(0, EMPTY_SHADE_COLOR);
    AeroDisplayList list = aero_begin_tile(rdram, ctx, BEGIN_BLENDED_TILE, frame.holder, SLOT_PANEL_COLOR);
    for (int row = 0; row < k_no_data.height; row += STRIP) {
        aero_gfx_load_part(&list, &k_no_data, (AeroRect){0, row, k_no_data.width, row + STRIP});
        aero_gfx_texture_rectangle(&list, LEFT, TOP + row, LEFT + SHOWN_WIDTH, TOP + row + STRIP, (uint32_t)row << 5,
                                   ONE_TEXEL_STEP);
    }
    aero_store_list(list, frame.holder);
    for (int i = 0; i < 2; ++i) {
        aero_store_rect(rdram, area, k_shades[i]);
        aero_menu_call(rdram, ctx, FILL_RECT, frame.holder, color, area);
    }
    list.cursor = MEM_W(0, frame.holder);
    aero_close_tile(ctx, frame, &list);
}

static void begin_slot_view(uint8_t* rdram, recomp_context* ctx, gpr display, gpr matrices) {
    enum { MATRIX_SIZE = 0x40, NORMAL = 0x5A, PROJECTION = 0x9C };
    static const AeroVector k_eye = {50.0f, 45.0f, -65.0f};
    static const AeroVector k_origin = {0.0f, 0.0f, 0.0f};
    static const AeroVector k_up = {0.0f, 1.0f, 0.0f};
    const gpr locals = ctx->r29;
    AeroDisplayList list = {rdram, MEM_W(0, display)};
    aero_gfx_pipe_sync(&list);
    aero_gfx(&list, 0xBA001402u, 0);
    aero_gfx(&list, 0xBA001301u, 0x00080000u);
    aero_gfx(&list, 0x03800010u, (uint32_t)SLOT_VIEWPORT);
    aero_gfx(&list, 0xED1D00C8u, 0x004F434Cu);
    aero_store_list(list, display);

    aero_guest_store_f32(rdram, locals, 0x10, 5.0f);
    aero_guest_store_f32(rdram, locals, 0x14, 500.0f);
    aero_guest_store_f32(rdram, locals, 0x18, 3.0f);
    aero_guest_call(rdram, ctx, AERO_PERSPECTIVE_F, ADD32(locals, PROJECTION), ADD32(locals, NORMAL),
                    aero_float_to_word(55.0f), aero_float_to_word(4.0f / 3.0f));
    const AeroMatrix perspective = aero_guest_load_matrix(rdram, ADD32(locals, PROJECTION));
    const AeroMatrix camera = aero_look_at_matrix(k_eye, k_origin, k_up);
    const AeroMatrix combined = aero_multiply_matrix(&camera, &perspective);
    const gpr matrix = MEM_W(0, matrices);
    aero_store_fixed_matrix(rdram, matrix, &combined);
    aero_guest_emit(rdram, display, 0xBC00000Eu, MEM_HU(NORMAL, locals));
    aero_guest_emit(rdram, display, 0x01030040u, (uint32_t)matrix);
    MEM_W(0, matrices) = (int32_t)ADD32(matrix, MATRIX_SIZE);
}

void aero_draw_slot_craft(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x128, LISTS = 3, SHADED = 2, FULL_BRIGHTNESS = 100 };
    const gpr targets[LISTS] = {ctx->r4, ctx->r5, ctx->r6};
    gpr holders[LISTS];
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr locals = ctx->r29;
    for (int i = 0; i < LISTS; ++i) {
        holders[i] = ADD32(caller_stack, -4 * (i + 1));
        MEM_W(0, holders[i]) = MEM_W(0, targets[i]);
    }
    begin_slot_view(rdram, ctx, holders[0], holders[1]);
    const int32_t arguments[] = {(int32_t)SLOT_CRAFT_POSITION, (int32_t)SLOT_CRAFT_ROTATION, 0, SHADED, 0,
                                 MEM_BU(0, SLOT_PAINT), FULL_BRIGHTNESS};
    for (int i = 0; i < 7; ++i) MEM_W(0x10 + i * 4, locals) = arguments[i];
    aero_guest_call(rdram, ctx, DRAW_CRAFT_MODEL, holders[0], holders[1], holders[2], MEM_BU(0, SLOT_CRAFT));

    AeroDisplayList list = {rdram, MEM_W(0, holders[0])};
    aero_gfx_full_scissor(&list);
    aero_store_list(list, holders[0]);
    for (int i = 0; i < LISTS; ++i) MEM_W(0, targets[i]) = MEM_W(0, holders[i]);
    ctx->r29 = caller_stack;
}

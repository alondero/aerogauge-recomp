#include "aero_ghost_save.h"

enum { TICK_VISIBLE = 8, TICK_PERIOD = 16 };

static int is_tick_visible(uint8_t* rdram, gpr tick) {
    return POINTEE_BU(tick) < TICK_VISIBLE;
}

void aero_draw_save_choices(uint8_t* rdram, recomp_context* ctx) {
    static const AeroPicture k_labels[] = {
        {TEXTURE_INTENSITY, 4, IMAGE_DO_NOT_SAVE_GHOST, 160, 13},
        {TEXTURE_INTENSITY, 4, IMAGE_SAVE_GHOST, 160, 13},
    };
    static const AeroRect k_areas[] = {{29, 61, 181, 74}, {29, 76, 181, 89}};
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, ctx->r4, 0x78);
    AeroDisplayList list =
        aero_begin_tile(rdram, ctx, AERO_ENTRY(aero_begin_solid_intensity_tile), frame.holder, CHOICE_TEXT_COLOR);
    aero_gfx_draw_picture(&list, &k_labels[0], k_areas[0]);
    aero_gfx_pipe_sync(&list);
    aero_gfx_draw_picture(&list, &k_labels[1], k_areas[1]);
    aero_close_tile(ctx, frame, &list);
}

static void shade_choice(uint8_t* rdram, recomp_context* ctx, gpr holder, gpr area) {
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_fill_rect), holder, CHOICE_SHADE_COLOR, area);
}

void aero_shade_save_choice(uint8_t* rdram, recomp_context* ctx) {
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, ctx->r4, 0x28);
    const uint8_t choice = GLOBAL_BU(SAVE_CHOICE);
    if (choice == CHOICE_SKIP) {
        if (is_tick_visible(rdram, CHOICE_BLINK_TICK)) shade_choice(rdram, ctx, frame.holder, SAVE_CHOICE_RECT);
        shade_choice(rdram, ctx, frame.holder, SKIP_CHOICE_RECT);
    } else if (choice == CHOICE_SAVE) {
        shade_choice(rdram, ctx, frame.holder, SAVE_CHOICE_RECT);
        if (is_tick_visible(rdram, CHOICE_BLINK_TICK)) shade_choice(rdram, ctx, frame.holder, SKIP_CHOICE_RECT);
    } else if (aero_is_slot_choice(choice)) {
        shade_choice(rdram, ctx, frame.holder, SAVE_CHOICE_RECT);
    }
    AeroDisplayList list = {rdram, POINTEE_W(frame.holder)};
    aero_close_tile(ctx, frame, &list);
    aero_step_counter(rdram, CHOICE_BLINK_TICK, TICK_PERIOD);
}

void aero_draw_save_slots(uint8_t* rdram, recomp_context* ctx) {
    static const AeroPicture k_slots = {TEXTURE_INTENSITY, 4, IMAGE_SAVE_SLOT_CHOICES, 96, 26};
    static const AeroPicture k_cursors[] = {
        {TEXTURE_INTENSITY, 4, IMAGE_DATA_1_LIT, 48, 19},
        {TEXTURE_INTENSITY, 4, IMAGE_DATA_2_LIT, 48, 19},
    };
    static const AeroRect k_cursor_areas[] = {{54, 94, 102, 113}, {102, 94, 150, 113}};
    const uint8_t is_active = (uint8_t)ctx->r5;
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, ctx->r4, 0xA0);
    AeroDisplayList list =
        aero_begin_tile(rdram, ctx, AERO_ENTRY(aero_begin_solid_intensity_tile), frame.holder, CHOICE_TEXT_COLOR);
    aero_gfx_draw_picture(&list, &k_slots, (AeroRect){54, 93, 150, 114});
    const uint8_t choice = GLOBAL_BU(SAVE_CHOICE);
    if (is_active && aero_is_slot_choice(choice)) {
        const int slot = choice - CHOICE_FIRST_SLOT;
        aero_gfx_load_picture(&list, &k_cursors[slot]);
        if (is_tick_visible(rdram, SLOT_BLINK_TICK)) aero_gfx_fill_area(&list, k_cursor_areas[slot]);
    }
    aero_close_tile(ctx, frame, &list);
    aero_step_counter(rdram, SLOT_BLINK_TICK, TICK_PERIOD);
}

void aero_draw_slot_panel(uint8_t* rdram, recomp_context* ctx) {
    static const AeroPicture k_panel = {TEXTURE_INTENSITY, 4, IMAGE_SAVED_GHOST_PANEL, 144, 54};
    aero_draw_tinted_picture_part(rdram, ctx, AERO_ENTRY(aero_begin_solid_intensity_tile), GHOST_SLOT_COLOR, &k_panel,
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
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_split_race_time), ADD32(locals, MINUTES), ADD32(locals, SECONDS),
                    ADD32(locals, MILLISECONDS), GLOBAL_W(SLOT_TIME));
    MEM_W(STACK_ARGUMENT(4), locals) = MEM_W(MILLISECONDS, locals);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_format_text), text, SLOT_TIME_FORMAT, MEM_W(MINUTES, locals),
                    MEM_W(SECONDS, locals));
    aero_draw_text_at(rdram, ctx, frame.holder, 73, 140, text, FONT_MESSAGE);
    aero_close_list(rdram, ctx, frame);
}

void aero_draw_empty_slot(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0xA8, SHADE_AREA = 0x80, SHADE_COLOR = 0x88, LEFT = 81, TOP = 126, SHOWN_WIDTH = 43, STRIP = 25 };
    static const AeroPicture k_no_data = {TEXTURE_INTENSITY_ALPHA, 8, IMAGE_NO_DATA, 48, 50};
    static const AeroRect k_shades[] = {{32, 126, 80, 176}, {124, 126, 174, 176}};
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, ctx->r4, FRAME);
    const gpr area = ADD32(ctx->r29, SHADE_AREA);
    const gpr color = ADD32(ctx->r29, SHADE_COLOR);
    POINTEE_W(color) = GLOBAL_W(EMPTY_SHADE_COLOR);
    AeroDisplayList list =
        aero_begin_tile(rdram, ctx, AERO_ENTRY(aero_begin_blended_intensity_tile), frame.holder, GHOST_SLOT_COLOR);
    for (int row = 0; row < k_no_data.height; row += STRIP) {
        aero_gfx_load_part(&list, &k_no_data, (AeroRect){0, row, k_no_data.width, row + STRIP});
        aero_gfx_texture_rectangle(&list, LEFT, TOP + row, LEFT + SHOWN_WIDTH, TOP + row + STRIP, TEXTURE_DOWN(row),
                                   ONE_TEXEL_STEP);
    }
    aero_store_list(list, frame.holder);
    for (int i = 0; i < 2; ++i) {
        aero_store_rect(rdram, area, k_shades[i]);
        aero_menu_call(rdram, ctx, AERO_ENTRY(aero_fill_rect), frame.holder, color, area);
    }
    list.cursor = POINTEE_W(frame.holder);
    aero_close_tile(ctx, frame, &list);
}

static void begin_slot_view(uint8_t* rdram, recomp_context* ctx, gpr display, gpr matrices) {
    enum { NORMAL = 0x5A, PROJECTION = 0x9C };
    static const AeroVector k_eye = {50.0f, 45.0f, -65.0f};
    static const AeroVector k_origin = {0.0f, 0.0f, 0.0f};
    static const AeroVector k_up = {0.0f, 1.0f, 0.0f};
    const gpr locals = ctx->r29;
    AeroDisplayList list = {rdram, POINTEE_W(display)};
    aero_gfx_pipe_sync(&list);
    aero_gfx(&list, GFX_SET_CYCLE_TYPE, CYCLE_TYPE_ONE);
    aero_gfx(&list, GFX_SET_TEXTURE_PERSPECTIVE, TEXTURE_PERSPECTIVE_ON);
    aero_gfx(&list, GFX_SET_VIEWPORT, (uint32_t)SLOT_VIEWPORT);
    aero_gfx_scissor(&list, (AeroRect){116, 50, 317, 211});
    aero_store_list(list, display);

    aero_guest_store_f32(rdram, locals, PERSPECTIVE_NEAR, 5.0f);
    aero_guest_store_f32(rdram, locals, PERSPECTIVE_FAR, 500.0f);
    aero_guest_store_f32(rdram, locals, PERSPECTIVE_SCALE, 3.0f);
    aero_guest_call(rdram, ctx, AERO_ENTRY(guPerspectiveF), ADD32(locals, PROJECTION), ADD32(locals, NORMAL),
                    aero_float_to_word(55.0f), aero_float_to_word(4.0f / 3.0f));
    const AeroMatrix perspective = aero_guest_load_matrix(rdram, ADD32(locals, PROJECTION));
    const AeroMatrix camera = aero_look_at_matrix(k_eye, k_origin, k_up);
    const AeroMatrix combined = aero_multiply_matrix(&camera, &perspective);
    const gpr matrix = POINTEE_W(matrices);
    aero_store_fixed_matrix(rdram, matrix, &combined);
    aero_guest_emit(rdram, display, GFX_SET_PERSPECTIVE_SCALE, MEM_HU(NORMAL, locals));
    aero_guest_emit(rdram, display, GFX_LOAD_PROJECTION_MATRIX, (uint32_t)matrix);
    POINTEE_W(matrices) = (int32_t)ADD32(matrix, MATRIX_SIZE);
}

void aero_draw_slot_craft(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x128, SLOT_CRAFT_ALPHA = 100, DRAW_MODEL_ARGUMENTS = 7 };
    const gpr targets[SCENE_LISTS] = {ctx->r4, ctx->r5, ctx->r6};
    gpr holders[SCENE_LISTS];
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr locals = ctx->r29;
    for (int i = 0; i < SCENE_LISTS; ++i) {
        holders[i] = ADD32(caller_stack, LIST_HOLDER - i * LIST_HOLDER_SIZE);
        POINTEE_W(holders[i]) = POINTEE_W(targets[i]);
    }
    begin_slot_view(rdram, ctx, holders[SCENE_DISPLAY], holders[SCENE_MATRICES]);
    const int32_t arguments[DRAW_MODEL_ARGUMENTS] = {
        (int32_t)SLOT_CRAFT_POSITION, (int32_t)SLOT_CRAFT_ROTATION, 0, DRAW_MODEL_FLAG_TRANSLUCENT, 0,
        GLOBAL_BU(SLOT_PAINT),        SLOT_CRAFT_ALPHA,
    };
    for (int i = 0; i < DRAW_MODEL_ARGUMENTS; ++i) MEM_W(DRAW_MODEL_POSITION + i * WORD_SIZE, locals) = arguments[i];
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_draw_car_model), holders[SCENE_DISPLAY], holders[SCENE_MATRICES],
                    holders[SCENE_LIGHTS], GLOBAL_BU(SLOT_CRAFT));

    AeroDisplayList list = {rdram, POINTEE_W(holders[SCENE_DISPLAY])};
    aero_gfx_full_scissor(&list);
    aero_store_list(list, holders[SCENE_DISPLAY]);
    for (int i = 0; i < SCENE_LISTS; ++i) POINTEE_W(targets[i]) = POINTEE_W(holders[i]);
    ctx->r29 = caller_stack;
}

#include "aero_course_record_layout.h"
#include "aero_menu_picture.h"

enum {
    LAP_RECORD_NAMES = LAP_RECORDS + RECORD_NAMES,
    RACE_RECORD_NAMES = RACE_RECORDS + RECORD_NAMES,
    NAME_LETTER_COUNT = 3,
    LAP_RECORD_PAGE = 1,

    LETTER_COUNT = 42,
    END_LETTER = 41,
    LETTER_REPEAT_PERIOD = 4,
    NAME_ENTRY_OPEN_FRAMES = 31,

    PLACE_DIGIT_WIDTH = 24,
    FIXED_LABEL_COUNT = 4,
};

static int32_t race_mode(uint8_t* rdram) {
    return MEM_B(SETUP_MODE, RACE_SETUP);
}

static void draw_menu_sprite(uint8_t* rdram, recomp_context* ctx, uint32_t draw, gpr holder, gpr sprite) {
    aero_menu_call(rdram, ctx, draw, holder, sprite, ctx->r6);
}

static gpr page_sprite(int slot) {
    return ADD32(RECORD_SPRITES, slot * SPRITE_SIZE);
}

static void set_guest_color(uint8_t* rdram, recomp_context* ctx, gpr color) {
    aero_set_menu_text_color(rdram, ctx, MEM_BU(COLOR_RED, color), MEM_BU(COLOR_GREEN, color),
                             MEM_BU(COLOR_BLUE, color));
}

void aero_draw_record_backdrop(uint8_t* rdram, recomp_context* ctx) {
    static const AeroPicture k_backdrop = {TEXTURE_INTENSITY, 4, IMAGE_TURBINE_RING, 128, 115};
    const gpr holder = ctx->r4;
    AeroDisplayList list = {rdram, POINTEE_W(holder)};
    aero_gfx_pipe_sync(&list);
    aero_gfx(&list, GFX_SET_CYCLE_TYPE, CYCLE_TYPE_ONE);
    aero_gfx(&list, GFX_SET_RENDER_MODE, RENDER_BLENDED);
    if (aero_japan) aero_gfx(&list, 0xFC119623u, 0xFF2FFFFFu);
    else aero_gfx(&list, 0xFC11FE23u, 0xFFFFF3F9u);
    aero_gfx(&list, GFX_SET_PRIMITIVE_COLOR,
             GLOBAL_BU(NAME_ENTRY_NEEDED) != 0
                 ? aero_rgba(MEM_BU(COLOR_RED, RECORD_ENTRY_BACKDROP_COLOR),
                             MEM_BU(COLOR_GREEN, RECORD_ENTRY_BACKDROP_COLOR),
                             MEM_BU(COLOR_BLUE, RECORD_ENTRY_BACKDROP_COLOR),
                             MEM_BU(COLOR_ALPHA, RECORD_ENTRY_BACKDROP_COLOR))
                 : 0xB4B4B4FFu);
    aero_gfx_sample_bilinear(&list);
    aero_gfx(&list, GFX_SET_TEXTURE_PALETTE_MODE, 0);
    aero_gfx_draw_columns(&list, &k_backdrop, 64, 24, 30);
    aero_store_list(list, holder);
}

void aero_draw_record_strips(uint8_t* rdram, recomp_context* ctx) {
    enum { STRIP_HEIGHT = 31, TOP = 30, BOTTOM = 145 };
    static const AeroPicture k_strip = {TEXTURE_INTENSITY, 8, IMAGE_STRIPED_SHADE, 88, STRIP_HEIGHT};
    const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, 0);
    AeroDisplayList list =
        aero_begin_tile(rdram, ctx, AERO_ENTRY(aero_begin_black_intensity_tile), frame.holder, ctx->r5);
    for (int row = 0; row < RECORD_PLACES; ++row) {
        const int top = TOP + row * STRIP_HEIGHT;
        const int bottom = row == RECORD_PLACES - 1 ? BOTTOM : top + STRIP_HEIGHT;
        aero_gfx_load_image(&list, &k_strip, TEXTURE_CLAMPED, (AeroRect){0, 0, k_strip.width, k_strip.height});
        aero_gfx_texture_rectangle(&list, 24, top, 110, bottom, (uint32_t)row << 5, ONE_TEXEL_STEP);
    }
    aero_gfx_pipe_sync(&list);
    aero_store_list(list, frame.holder);
    aero_close_list(rdram, ctx, frame);
}

void aero_draw_record_row_labels(uint8_t* rdram, recomp_context* ctx) {
    enum { LEFT = 142, TOP = 126, SPACING = 14, WIDTH = 32, HEIGHT = 9 };
    static const AeroPicture k_footer = {TEXTURE_INTENSITY_ALPHA, 8, IMAGE_TOTAL_TIME_LABEL, 80, 10};
    const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, 0);
    AeroDisplayList list;
    for (int row = 0; row < RECORD_PLACES; ++row) {
        const int shows_laps =
            race_mode(rdram) == RACE_MODE_TIME_ATTACK && GLOBAL_BU(FREE_LAPS_CHOSEN) == LAP_RECORD_PAGE;
        const gpr pictures = shows_laps ? LAP_ROW_LABEL_PICTURES : ROW_NUMBER_PICTURES;
        const uint32_t pixels = (uint32_t)ELEMENT_W(pictures, row);
        const AeroPicture label = {TEXTURE_INTENSITY_ALPHA, 8, {pixels, pixels}, WIDTH, HEIGHT};
        const int top = TOP + row * SPACING;
        list =
            aero_begin_tile(rdram, ctx, AERO_ENTRY(aero_begin_blended_intensity_tile), frame.holder, ROW_LABEL_COLOR);
        aero_gfx_draw_picture(&list, &label, (AeroRect){LEFT, top, LEFT + WIDTH, top + HEIGHT});
        aero_store_list(list, frame.holder);
    }
    list = aero_begin_tile(rdram, ctx, AERO_ENTRY(aero_begin_blended_intensity_tile), frame.holder, ROW_LABEL_COLOR);
    aero_gfx_draw_picture(&list, &k_footer, (AeroRect){87, 200, 167, 210});
    aero_gfx_pipe_sync(&list);
    aero_store_list(list, frame.holder);
    aero_close_list(rdram, ctx, frame);
}

static void draw_large_digits(uint8_t* rdram, recomp_context* ctx, gpr target, gpr color, gpr rect, uint16_t left,
                              uint16_t right) {
    static const AeroPicture k_digits = {TEXTURE_INTENSITY_ALPHA, 4, IMAGE_LAP_DIGITS, 192, 30};
    const AeroListFrame frame = aero_open_list(rdram, ctx, target, 0);
    AeroDisplayList list =
        aero_begin_tile(rdram, ctx, AERO_ENTRY(aero_begin_blended_intensity_tile), frame.holder, color);
    aero_gfx_load_image(&list, &k_digits, TEXTURE_CLAMPED, (AeroRect){left, 0, right, k_digits.height});
    aero_gfx_texture_rectangle(&list, MEM_H(RECT_LEFT, rect), MEM_H(RECT_TOP, rect), MEM_H(RECT_RIGHT, rect),
                               MEM_H(RECT_BOTTOM, rect),
                               (uint32_t)left << 21, ONE_TEXEL_STEP);
    aero_gfx_pipe_sync(&list);
    aero_store_list(list, frame.holder);
    aero_close_list(rdram, ctx, frame);
}

void aero_draw_large_digits(uint8_t* rdram, recomp_context* ctx) {
    draw_large_digits(rdram, ctx, ctx->r4, ctx->r5, ctx->r6, (uint16_t)ctx->r7,
                      MEM_HU(STACK_ARGUMENT_HALF(4), ctx->r29));
}

static void draw_large_place(uint8_t* rdram, recomp_context* ctx, gpr target) {
    const AeroListFrame frame = aero_open_list(rdram, ctx, target, 0);
    const uint16_t left = (uint16_t)((MEM_B(SETUP_START_POSITION, RACE_SETUP) - 1) * PLACE_DIGIT_WIDTH);
    draw_large_digits(rdram, ctx, frame.holder, PLACE_COLOR, PLACE_RECT, left, left + PLACE_DIGIT_WIDTH);
    aero_close_list(rdram, ctx, frame);
}

void aero_draw_large_place(uint8_t* rdram, recomp_context* ctx) {
    draw_large_place(rdram, ctx, ctx->r4);
}

static void move_letter_cursor(uint8_t* rdram) {
    const int32_t direction = GLOBAL_B(MENU_DIRECTION);
    const int is_moving = direction == DIRECTION_RIGHT || direction == DIRECTION_LEFT;
    const uint8_t frames = is_moving ? GLOBAL_BU(LETTER_REPEAT_FRAMES) + 1 : 0;
    GLOBAL_B(LETTER_REPEAT_FRAMES) = frames == LETTER_REPEAT_PERIOD ? 0 : (int8_t)frames;
    if (frames != LETTER_REPEAT_PERIOD || GLOBAL_BU(RECORD_NAME_LENGTH) >= NAME_LETTER_COUNT) return;
    const int8_t letter = (int8_t)(GLOBAL_B(LETTER_INDEX) - direction);
    if (letter == LETTER_COUNT) GLOBAL_B(LETTER_INDEX) = 0;
    else GLOBAL_B(LETTER_INDEX) = direction == DIRECTION_LEFT && letter == -1 ? END_LETTER : letter;
}

static gpr course_record(uint8_t* rdram, int32_t names, int row) {
    return ADD32(COURSE_RECORDS, MEM_B(SETUP_COURSE, RACE_SETUP) * COURSE_RECORD_SIZE + names + row * RECORD_NAME_SIZE);
}

static void store_entered_name(uint8_t* rdram, recomp_context* ctx, gpr name) {
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_copy_string), name, ENTERED_NAME, ctx->r6);
    GLOBAL_B(RECORD_COURSE) = MEM_B(SETUP_COURSE, RACE_SETUP);
}

static void save_entered_name(uint8_t* rdram, recomp_context* ctx) {
    POINTEE_B(ADD32(ENTERED_NAME, GLOBAL_BU(RECORD_NAME_LENGTH))) = 0;
    if ((GLOBAL_BU(NAME_ENTRY_NEEDED) & NAME_FOR_LAPS) != 0) {
        for (int row = 0; row < RECORD_PLACES; ++row) {
            const gpr name = course_record(rdram, LAP_RECORD_NAMES, row);
            if (aero_menu_query(rdram, ctx, AERO_ENTRY(aero_compare_strings), name, GLOBAL_W(PLACEHOLDER_NAME),
                                ctx->r6) != 0)
                continue;
            aero_menu_call(rdram, ctx, AERO_ENTRY(aero_clear_memory), course_record(rdram, LAP_RECORD_NAMES, row),
                           RECORD_NAME_SIZE, ctx->r6);
            store_entered_name(rdram, ctx, course_record(rdram, LAP_RECORD_NAMES, row));
            aero_add_to_byte(rdram, NEW_RECORDS, KIND_LAP, 1);
        }
    }
    if ((GLOBAL_BU(NAME_ENTRY_NEEDED) & NAME_FOR_RACE) != 0) {
        store_entered_name(rdram, ctx, course_record(rdram, RACE_RECORD_NAMES, GLOBAL_BU(NEW_RACE_RECORD_ROW)));
        GLOBAL_B(NEW_RACE_RECORDS) = 1;
    }
    aero_play_menu_sound(rdram, ctx, SOUND_ACCEPT);
    GLOBAL_B(NAME_ENTRY_DONE) = 1;
}

static void enter_letter(uint8_t* rdram, recomp_context* ctx, uint8_t length) {
    const int8_t letter = GLOBAL_B(LETTER_INDEX);
    POINTEE_B(ADD32(ENTERED_NAME, length)) = POINTEE_BU(ADD32(NAME_LETTERS, letter));
    POINTEE_B(ADD32(ENTERED_LETTERS, length)) = letter;
    GLOBAL_B(RECORD_NAME_LENGTH) = length + 1;
    aero_play_menu_sound(rdram, ctx, SOUND_MOVE);
}

static void erase_letter(uint8_t* rdram, recomp_context* ctx) {
    const uint8_t length = GLOBAL_BU(RECORD_NAME_LENGTH);
    if (length != 0) {
        POINTEE_B(ADD32(ENTERED_NAME, length)) = 0;
        GLOBAL_B(RECORD_NAME_LENGTH) = length - 1;
        GLOBAL_B(LETTER_INDEX) = POINTEE_B(ELEMENT_ADDRESS_B(ENTERED_LETTERS, length - 1));
    } else if (GLOBAL_B(LETTER_INDEX) != END_LETTER) {
        GLOBAL_B(LETTER_INDEX) = END_LETTER;
    } else {
        return;
    }
    aero_play_menu_sound(rdram, ctx, SOUND_CANCEL);
}

static void read_name_input(uint8_t* rdram, recomp_context* ctx) {
    const uint16_t pressed = GLOBAL_HU(MENU_PRESSED);
    if (aero_is_menu_accept(pressed)) {
        const uint8_t length = GLOBAL_BU(RECORD_NAME_LENGTH);
        GLOBAL_H(MENU_PRESSED) = 0;
        if (GLOBAL_B(LETTER_INDEX) == END_LETTER || length == NAME_LETTER_COUNT) save_entered_name(rdram, ctx);
        else if (length < NAME_LETTER_COUNT) enter_letter(rdram, ctx, length);
    } else if ((pressed & MENU_BUTTON_B) != 0) {
        GLOBAL_H(MENU_PRESSED) = 0;
        erase_letter(rdram, ctx);
    }
}

static void draw_new_record_bars(uint8_t* rdram, recomp_context* ctx, gpr holder, gpr buffer) {
    AeroSprite row_bar = {112, 9, 112, 9, 33, 0, IMAGE_NEW_LAP_RECORD_BAR, PALETTE_NEW_LAP_RECORD_BAR};
    static const AeroSprite k_race_bar = {
        64, 10, 64, 10, 33, 200, IMAGE_NEW_RACE_RECORD_BAR, PALETTE_NEW_RACE_RECORD_BAR};
    if ((GLOBAL_BU(NAME_ENTRY_NEEDED) & NAME_FOR_LAPS) != 0 && GLOBAL_BU(PULSE_PHASE) < BLINK_HALF) {
        for (int row = 0; row < RECORD_PLACES; ++row) {
            if ((GLOBAL_BU(NEW_LAP_RECORDS) >> row & 1) == 0) continue;
            row_bar.y = 126 + row * 14;
            aero_draw_buffered_sprite(rdram, ctx, AERO_ENTRY(aero_draw_menu_sprite), holder, buffer, &row_bar);
        }
    }
    if ((GLOBAL_BU(NAME_ENTRY_NEEDED) & NAME_FOR_RACE) != 0 && GLOBAL_BU(PULSE_PHASE) < BLINK_HALF) {
        aero_draw_buffered_sprite(rdram, ctx, AERO_ENTRY(aero_draw_menu_sprite), holder, buffer, &k_race_bar);
    }
}

static void draw_name_panel(uint8_t* rdram, recomp_context* ctx, gpr holder, gpr buffer) {
    static const AeroSprite k_panel = {112, 19, 109, 19, 147, 73, IMAGE_NAME_ENTRY_PANEL, PALETTE_NAME_ENTRY_PANEL};
    static const AeroSprite k_left_end = {
        120, 19, 40, 19, 49, 53, IMAGE_NAME_ENTRY_EMBLEM, PALETTE_NAME_ENTRY_EMBLEM};
    static const AeroSprite k_right_end = {120, 19, 40, 19, 165, 53, IMAGE_NAME_ENTRY_SCENERY,
                                           PALETTE_NAME_ENTRY_SCENERY};
    aero_draw_buffered_sprite(rdram, ctx, AERO_ENTRY(aero_draw_palette_tile), holder, buffer, &k_panel);
    aero_draw_buffered_sprite(rdram, ctx, AERO_ENTRY(aero_draw_background), holder, buffer, &k_left_end);
    aero_draw_buffered_sprite(rdram, ctx, AERO_ENTRY(aero_draw_background), holder, buffer, &k_right_end);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_draw_name_entry_title), holder, ctx->r5, ctx->r6);
}

static void draw_name_letter(uint8_t* rdram, recomp_context* ctx, gpr holder, gpr buffer, gpr letter, int position) {
    static const int16_t k_columns[NAME_LETTER_COUNT + 1] = {192, 212, 232, 252};
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_copy_characters), buffer, letter, 1);
    aero_draw_text_at(rdram, ctx, holder, k_columns[position], 75, buffer, FONT_NOTICE);
}

static void draw_entered_name(uint8_t* rdram, recomp_context* ctx, gpr holder, gpr buffer) {
    const uint8_t length = GLOBAL_BU(RECORD_NAME_LENGTH);
    if (length > NAME_LETTER_COUNT) return;
    if (length > 0) aero_set_menu_text_color(rdram, ctx, 0xFF, 0xFF, 0xFF);
    for (int i = 0; i < length; ++i) draw_name_letter(rdram, ctx, holder, buffer, ADD32(ENTERED_NAME, i), i);
    set_guest_color(rdram, ctx, COOL_PULSE_COLOR);
    if (GLOBAL_BU(NAME_ENTRY_DONE) != 0) return;
    const int32_t letter = length == NAME_LETTER_COUNT ? END_LETTER : GLOBAL_B(LETTER_INDEX);
    draw_name_letter(rdram, ctx, holder, buffer, ADD32(NAME_LETTERS, letter), length);
}

static void run_name_entry(uint8_t* rdram, recomp_context* ctx, gpr target) {
    enum { LOCALS = 0x18, SPRITE_BUFFER = 0x18, TEXT_BUFFER = 0x2C };
    const AeroListFrame frame = aero_open_list(rdram, ctx, target, LOCALS);
    const gpr sprite = ADD32(ctx->r29, SPRITE_BUFFER);
    if (GLOBAL_BU(NAME_ENTRY_OPEN) == 0) {
        move_letter_cursor(rdram);
        if (GLOBAL_BU(NAME_ENTRY_DONE) == 0) read_name_input(rdram, ctx);
    }
    draw_new_record_bars(rdram, ctx, frame.holder, sprite);
    if (GLOBAL_BU(NAME_ENTRY_DONE) != 0) {
        aero_menu_call(rdram, ctx, AERO_ENTRY(aero_draw_record_heading), frame.holder, ctx->r5, ctx->r6);
    }
    draw_name_panel(rdram, ctx, frame.holder, sprite);
    if (GLOBAL_BU(NAME_ENTRY_FRAMES) >= NAME_ENTRY_OPEN_FRAMES) {
        draw_entered_name(rdram, ctx, frame.holder, ADD32(ctx->r29, TEXT_BUFFER));
    }
    aero_close_list(rdram, ctx, frame);
}

void aero_run_name_entry(uint8_t* rdram, recomp_context* ctx) {
    run_name_entry(rdram, ctx, ctx->r4);
}

static void draw_course_number(uint8_t* rdram, recomp_context* ctx, gpr holder, gpr text) {
    aero_set_menu_text_color(rdram, ctx, 0xFF, 0xFF, 0xFF);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_format_text), text, COURSE_NUMBER_FORMAT,
                   MEM_B(SETUP_COURSE, RACE_SETUP) + 1);
    const int32_t top = GLOBAL_BU(NAME_ENTRY_NEEDED) != 0 ? 85 : 83;
    aero_draw_text_at(rdram, ctx, holder, 123, top, text, FONT_NUMBER);
}

static void draw_page_heading(uint8_t* rdram, recomp_context* ctx, gpr holder, gpr text) {
    if (race_mode(rdram) != RACE_MODE_TIME_ATTACK || GLOBAL_BU(FREE_LAPS_CHOSEN) != LAP_RECORD_PAGE) {
        draw_menu_sprite(rdram, ctx, AERO_ENTRY(aero_draw_blended_sprite), holder,
                         page_sprite(RECORD_SPRITE_FINAL_LAP));
    }
    const int32_t mode = race_mode(rdram);
    if (mode == RACE_MODE_CHAMPIONSHIP || mode == RACE_MODE_CHAMPIONSHIP_QUALIFYING) {
        draw_menu_sprite(rdram, ctx, AERO_ENTRY(aero_draw_blended_sprite), holder, page_sprite(RECORD_SPRITE_ROUND));
        draw_course_number(rdram, ctx, holder, text);
    } else if (mode != RACE_MODE_SINGLE_RACE && mode != RACE_MODE_SINGLE_QUALIFYING) {
        return;
    }
    if (GLOBAL_BU(NAME_ENTRY_DONE) == 0) {
        draw_menu_sprite(rdram, ctx, AERO_ENTRY(aero_draw_blended_sprite), holder,
                         page_sprite(RECORD_SPRITE_POSITION_PLATE));
    }
    draw_large_place(rdram, ctx, holder);
}

static void step_page_pulse(uint8_t* rdram) {
    static const int8_t k_warm_change[] = {3, -11, 0};
    static const int8_t k_cool_change[] = {-17, -10, 11};
    enum { BACKDROP_CHANGE = -6, BACKDROP_LEVEL = 0xB4, COLOR_CHANNELS = 3 };
    const uint8_t phase = GLOBAL_BU(PULSE_PHASE);
    const int rising = phase < BLINK_HALF ? 1 : -1;
    for (int channel = 0; phase < BLINK_PERIOD && channel < COLOR_CHANNELS; ++channel) {
        aero_add_to_byte(rdram, COOL_PULSE_COLOR, channel, rising * k_cool_change[channel]);
        if (k_warm_change[channel] != 0) {
            aero_add_to_byte(rdram, WARM_PULSE_COLOR, channel, rising * k_warm_change[channel]);
        }
        aero_add_to_byte(rdram, RECORD_ENTRY_BACKDROP_COLOR, channel, BACKDROP_CHANGE);
    }
    if (!aero_step_counter(rdram, PULSE_PHASE, BLINK_PERIOD)) return;
    for (int channel = 0; channel < COLOR_CHANNELS; ++channel)
        MEM_B(channel, RECORD_ENTRY_BACKDROP_COLOR) = (int8_t)BACKDROP_LEVEL;
}

void aero_run_record_page(uint8_t* rdram, recomp_context* ctx) {
    enum { LOCALS = 8, TEXT = 0x18 };
    const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, LOCALS);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_layout_record_page), ctx->r4, ctx->r5, ctx->r6);
    aero_draw_menu_part(rdram, ctx, aero_draw_record_backdrop, frame.holder);
    aero_draw_menu_part(rdram, ctx, aero_draw_record_strips, frame.holder);
    for (int slot = 0; slot < FIXED_LABEL_COUNT; ++slot) {
        draw_menu_sprite(rdram, ctx, AERO_ENTRY(aero_draw_menu_sprite), frame.holder, page_sprite(slot));
    }
    aero_draw_menu_part(rdram, ctx, aero_draw_record_row_labels, frame.holder);
    draw_page_heading(rdram, ctx, frame.holder, ADD32(ctx->r29, TEXT));
    if (GLOBAL_BU(NAME_ENTRY_NEEDED) != 0) run_name_entry(rdram, ctx, frame.holder);
    else aero_menu_call(rdram, ctx, AERO_ENTRY(aero_draw_record_heading), frame.holder, ctx->r5, ctx->r6);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_draw_corner_marks), frame.holder, ctx->r5, ctx->r6);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_draw_record_times), frame.holder, ctx->r5, ctx->r6);
    step_page_pulse(rdram);
    aero_close_list(rdram, ctx, frame);
}

#include "aero_menu_picture.h"

#define COURSE_RECORDS       AERO_GUEST(0x8008B4B0u, 0x8008B060u)
#define NAME_FONT            AERO_GUEST(0x8008C0ECu, 0x8008BC8Cu)
#define COURSE_NUMBER_FONT   AERO_GUEST(0x8008C6A0u, 0x8008C240u)
#define ROW_LABEL_PICTURES   AERO_GUEST(0x8008EDB0u, 0x8008CD10u)
#define LAP_ROW_LABEL_PICTURES AERO_GUEST(0x8008EDE0u, 0x8008CD40u)
#define BACKDROP_COLOR       AERO_GUEST(0x8008EDC4u, 0x8008CD24u)
#define WARM_PULSE_COLOR     AERO_GUEST(0x8008EDC8u, 0x8008CD28u)
#define COOL_PULSE_COLOR     AERO_GUEST(0x8008EDCCu, 0x8008CD2Cu)
#define PULSE_PHASE          AERO_GUEST(0x8008EDD0u, 0x8008CD30u)
#define NAME_LENGTH          AERO_GUEST(0x8008EDD4u, 0x8008CD34u)
#define ENTERED_NAME         AERO_GUEST(0x8008EDD8u, 0x8008CD38u)
#define PLACEHOLDER_NAME     AERO_GUEST(0x8008EDDCu, 0x8008CD3Cu)
#define ROW_LABEL_COLOR      AERO_GUEST(0x8008EE14u, 0x8008CD74u)
#define PLACE_COLOR          AERO_GUEST(0x8008EE18u, 0x8008CD78u)
#define PLACE_RECT           AERO_GUEST(0x8008EE1Cu, 0x8008CD7Cu)
#define LETTER_INDEX         AERO_GUEST(0x8008EE24u, 0x8008CD84u)
#define ENTERED_LETTERS      AERO_GUEST(0x8008EE28u, 0x8008CD88u)
#define NAME_LETTERS         AERO_GUEST(0x80097028u, 0x80094908u)
#define COURSE_NUMBER_FORMAT AERO_GUEST(0x80097564u, 0x80094DD4u)
#define NEW_RECORDS          AERO_GUEST(0x8019E0F4u, 0x8019B0F4u)
#define NEW_BEST_LAPS        AERO_GUEST(0x8019E0F5u, 0x8019B0F5u)
#define NAME_ENTRY_NEEDED    AERO_GUEST(0x8019E350u, 0x8019B350u)
#define NAME_ENTRY_OPENING   AERO_GUEST(0x8019E351u, 0x8019B351u)
#define NAME_ENTRY_FRAMES    AERO_GUEST(0x8019E352u, 0x8019B352u)
#define NAME_ENTRY_DONE      AERO_GUEST(0x8019E353u, 0x8019B353u)
#define PAGE_SPRITES         AERO_GUEST(0x8019E358u, 0x8019B358u)
#define NEW_LAP_RECORDS      AERO_GUEST(0x8019E3F8u, 0x8019B3F8u)
#define NEW_RACE_RECORD_ROW  AERO_GUEST(0x8019E3F9u, 0x8019B3F9u)
#define LETTER_REPEAT_FRAMES AERO_GUEST(0x8019E3FAu, 0x8019B3FAu)
#define CHANGED_COURSE       AERO_GUEST(0x8019FC10u, 0x8019CC10u)

#define COPY_STRING          AERO_ADDR(0x80025920u, 0x80026600u)
#define COPY_CHARACTERS      AERO_ADDR(0x8002594Cu, 0x8002662Cu)
#define COMPARE_STRINGS      AERO_ADDR(0x800259C0u, 0x800266A0u)
#define CLEAR_MEMORY         AERO_ADDR(0x8006C4A0u, 0x8006D260u)
#define DRAW_NAME_ENTRY_TITLE AERO_ADDR(0x80038BF4u, 0x80039848u)
#define DRAW_CORNER_MARKS    AERO_ADDR(0x80038FD0u, 0x80039C28u)
#define DRAW_RECORD_TIMES    AERO_ADDR(0x800390B0u, 0x80039D0Cu)
#define DRAW_RECORD_HEADING  AERO_ADDR(0x80039670u, 0x8003A370u)
#define LAYOUT_RECORD_PAGE   AERO_ADDR(0x80039D9Cu, 0x8003AAACu)

enum {
    RACE_MODE_TIME_ATTACK = 0,
    RACE_MODE_SINGLE_RACE = 1,
    RACE_MODE_SINGLE_START = 2,
    RACE_MODE_CHAMPIONSHIP = 3,
    RACE_MODE_CHAMPIONSHIP_START = 4,

    LAP_RECORD_PAGE = 1,
    RECORD_ROWS = 5,
    COURSE_RECORD_SIZE = 0x60,
    LAP_RECORD_NAMES = 0x19,
    RACE_RECORD_NAMES = 0x49,
    NAME_SIZE = 4,
    NAME_LETTER_COUNT = 3,

    NAME_FOR_LAPS = 1,
    NAME_FOR_RACE = 2,

    LETTER_COUNT = 42,
    END_LETTER = 41,
    LETTER_REPEAT_PERIOD = 4,
    NAME_ENTRY_OPEN_FRAMES = 31,

    PLACE_DIGIT_WIDTH = 24,
    FIXED_LABEL_COUNT = 4,
    COURSE_LABEL_SLOT = 4,
    PLACE_LABEL_SLOT = 5,
    MODE_LABEL_SLOT = 7,
};

static int32_t race_mode(uint8_t* rdram) {
    return MEM_B(SETUP_MODE, RACE_SETUP);
}

static void draw_menu_sprite(uint8_t* rdram, recomp_context* ctx, uint32_t draw, gpr holder, gpr sprite) {
    aero_menu_call(rdram, ctx, draw, holder, sprite, ctx->r6);
}

static gpr page_sprite(int slot) {
    return ADD32(PAGE_SPRITES, slot * SPRITE_SIZE);
}

static void set_guest_color(uint8_t* rdram, recomp_context* ctx, gpr color) {
    aero_set_menu_text_color(rdram, ctx, MEM_BU(0, color), MEM_BU(1, color), MEM_BU(2, color));
}

void aero_draw_record_backdrop(uint8_t* rdram, recomp_context* ctx) {
    static const AeroPicture k_backdrop = {TEXTURE_INTENSITY, 4, {0x803891D8u, 0x80380F58u}, 128, 115};
    const gpr holder = ctx->r4;
    AeroDisplayList list = {rdram, MEM_W(0, holder)};
    aero_gfx_pipe_sync(&list);
    aero_gfx(&list, 0xBA001402u, 0);
    aero_gfx(&list, 0xB900031Du, 0x00504240u);
    if (aero_japan) aero_gfx(&list, 0xFC119623u, 0xFF2FFFFFu);
    else aero_gfx(&list, 0xFC11FE23u, 0xFFFFF3F9u);
    aero_gfx(&list, 0xFA000000u,
             MEM_BU(0, NAME_ENTRY_NEEDED) != 0
                 ? aero_rgba(MEM_BU(0, BACKDROP_COLOR), MEM_BU(1, BACKDROP_COLOR), MEM_BU(2, BACKDROP_COLOR),
                             MEM_BU(3, BACKDROP_COLOR))
                 : 0xB4B4B4FFu);
    aero_gfx(&list, 0xBA001301u, 0);
    aero_gfx(&list, 0xBA001001u, 0);
    aero_gfx(&list, 0xBA000C02u, 0x2000u);
    aero_gfx(&list, 0xBA000903u, 0x0C00u);
    aero_gfx(&list, 0xBA000E02u, 0);
    aero_gfx_draw_columns(&list, &k_backdrop, 64, 24, 30);
    aero_store_list(list, holder);
}

void aero_draw_record_strips(uint8_t* rdram, recomp_context* ctx) {
    enum { STRIP_HEIGHT = 31, TOP = 30, BOTTOM = 145 };
    static const AeroPicture k_strip = {TEXTURE_INTENSITY, 8, {0x803B73C8u, 0x803AF168u}, 88, STRIP_HEIGHT};
    const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, 0);
    AeroDisplayList list = aero_begin_tile(rdram, ctx, BEGIN_INTENSITY_TILE, frame.holder, ctx->r5);
    for (int row = 0; row < RECORD_ROWS; ++row) {
        const int top = TOP + row * STRIP_HEIGHT;
        const int bottom = row == RECORD_ROWS - 1 ? BOTTOM : top + STRIP_HEIGHT;
        aero_gfx_load_image(&list, &k_strip, TEXTURE_CLAMPED, (AeroRect){0, 0, k_strip.width, k_strip.height});
        aero_gfx_texture_rectangle(&list, 24, top, 110, bottom, (uint32_t)row << 5, ONE_TEXEL_STEP);
    }
    aero_gfx_pipe_sync(&list);
    aero_store_list(list, frame.holder);
    aero_close_list(rdram, ctx, frame);
}

void aero_draw_record_row_labels(uint8_t* rdram, recomp_context* ctx) {
    enum { LEFT = 142, TOP = 126, SPACING = 14, WIDTH = 32, HEIGHT = 9 };
    static const AeroPicture k_footer = {TEXTURE_INTENSITY_ALPHA, 8, RECORD_ASSET(0x8035CAF8u), 80, 10};
    const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, 0);
    AeroDisplayList list;
    for (int row = 0; row < RECORD_ROWS; ++row) {
        const int shows_laps = race_mode(rdram) == RACE_MODE_TIME_ATTACK && MEM_BU(0, COURSE_PAGE) == LAP_RECORD_PAGE;
        const gpr pictures = shows_laps ? LAP_ROW_LABEL_PICTURES : ROW_LABEL_PICTURES;
        const uint32_t pixels = (uint32_t)MEM_W(row * 4, pictures);
        const AeroPicture label = {TEXTURE_INTENSITY_ALPHA, 8, {pixels, pixels}, WIDTH, HEIGHT};
        const int top = TOP + row * SPACING;
        list = aero_begin_tile(rdram, ctx, BEGIN_BLENDED_TILE, frame.holder, ROW_LABEL_COLOR);
        aero_gfx_draw_picture(&list, &label, (AeroRect){LEFT, top, LEFT + WIDTH, top + HEIGHT});
        aero_store_list(list, frame.holder);
    }
    list = aero_begin_tile(rdram, ctx, BEGIN_BLENDED_TILE, frame.holder, ROW_LABEL_COLOR);
    aero_gfx_draw_picture(&list, &k_footer, (AeroRect){87, 200, 167, 210});
    aero_gfx_pipe_sync(&list);
    aero_store_list(list, frame.holder);
    aero_close_list(rdram, ctx, frame);
}

static void draw_large_digits(uint8_t* rdram, recomp_context* ctx, gpr target, gpr color, gpr rect, uint16_t left,
                              uint16_t right) {
    static const AeroPicture k_digits = {TEXTURE_INTENSITY_ALPHA, 4, RECORD_ASSET(0x8035A030u), 192, 30};
    const AeroListFrame frame = aero_open_list(rdram, ctx, target, 0);
    AeroDisplayList list = aero_begin_tile(rdram, ctx, BEGIN_BLENDED_TILE, frame.holder, color);
    aero_gfx_load_image(&list, &k_digits, TEXTURE_CLAMPED, (AeroRect){left, 0, right, k_digits.height});
    aero_gfx_texture_rectangle(&list, MEM_H(0, rect), MEM_H(2, rect), MEM_H(4, rect), MEM_H(6, rect),
                               (uint32_t)left << 21, ONE_TEXEL_STEP);
    aero_gfx_pipe_sync(&list);
    aero_store_list(list, frame.holder);
    aero_close_list(rdram, ctx, frame);
}

void aero_draw_large_digits(uint8_t* rdram, recomp_context* ctx) {
    draw_large_digits(rdram, ctx, ctx->r4, ctx->r5, ctx->r6, (uint16_t)ctx->r7, MEM_HU(0x12, ctx->r29));
}

static void draw_large_place(uint8_t* rdram, recomp_context* ctx, gpr target) {
    const AeroListFrame frame = aero_open_list(rdram, ctx, target, 0);
    const uint16_t left = (uint16_t)((MEM_B(SETUP_PLACE, RACE_SETUP) - 1) * PLACE_DIGIT_WIDTH);
    draw_large_digits(rdram, ctx, frame.holder, PLACE_COLOR, PLACE_RECT, left, left + PLACE_DIGIT_WIDTH);
    aero_close_list(rdram, ctx, frame);
}

void aero_draw_large_place(uint8_t* rdram, recomp_context* ctx) {
    draw_large_place(rdram, ctx, ctx->r4);
}

static void move_letter_cursor(uint8_t* rdram) {
    const int32_t direction = MEM_B(0, MENU_DIRECTION);
    const int is_moving = direction == DIRECTION_LEFT || direction == DIRECTION_RIGHT;
    const uint8_t frames = is_moving ? MEM_BU(0, LETTER_REPEAT_FRAMES) + 1 : 0;
    MEM_B(0, LETTER_REPEAT_FRAMES) = frames == LETTER_REPEAT_PERIOD ? 0 : (int8_t)frames;
    if (frames != LETTER_REPEAT_PERIOD || MEM_BU(0, NAME_LENGTH) >= NAME_LETTER_COUNT) return;
    const int8_t letter = (int8_t)(MEM_B(0, LETTER_INDEX) - direction);
    if (letter == LETTER_COUNT) MEM_B(0, LETTER_INDEX) = 0;
    else MEM_B(0, LETTER_INDEX) = direction == DIRECTION_RIGHT && letter == -1 ? END_LETTER : letter;
}

static gpr course_record(uint8_t* rdram, int32_t names, int row) {
    return ADD32(COURSE_RECORDS, MEM_B(SETUP_COURSE, RACE_SETUP) * COURSE_RECORD_SIZE + names + row * NAME_SIZE);
}

static void store_entered_name(uint8_t* rdram, recomp_context* ctx, gpr name) {
    aero_menu_call(rdram, ctx, COPY_STRING, name, ENTERED_NAME, ctx->r6);
    MEM_B(0, CHANGED_COURSE) = MEM_B(SETUP_COURSE, RACE_SETUP);
}

static void save_entered_name(uint8_t* rdram, recomp_context* ctx) {
    MEM_B(0, ADD32(ENTERED_NAME, MEM_BU(0, NAME_LENGTH))) = 0;
    if ((MEM_BU(0, NAME_ENTRY_NEEDED) & NAME_FOR_LAPS) != 0) {
        for (int row = 0; row < RECORD_ROWS; ++row) {
            const gpr name = course_record(rdram, LAP_RECORD_NAMES, row);
            if (aero_menu_query(rdram, ctx, COMPARE_STRINGS, name, MEM_W(0, PLACEHOLDER_NAME), ctx->r6) != 0) continue;
            aero_menu_call(rdram, ctx, CLEAR_MEMORY, course_record(rdram, LAP_RECORD_NAMES, row), NAME_SIZE, ctx->r6);
            store_entered_name(rdram, ctx, course_record(rdram, LAP_RECORD_NAMES, row));
            aero_add_to_byte(rdram, NEW_RECORDS, 0, 1);
        }
    }
    if ((MEM_BU(0, NAME_ENTRY_NEEDED) & NAME_FOR_RACE) != 0) {
        store_entered_name(rdram, ctx, course_record(rdram, RACE_RECORD_NAMES, MEM_BU(0, NEW_RACE_RECORD_ROW)));
        MEM_B(0, NEW_BEST_LAPS) = 1;
    }
    aero_play_menu_sound(rdram, ctx, SOUND_ACCEPT);
    MEM_B(0, NAME_ENTRY_DONE) = 1;
}

static void enter_letter(uint8_t* rdram, recomp_context* ctx, uint8_t length) {
    const int8_t letter = MEM_B(0, LETTER_INDEX);
    MEM_B(0, ADD32(ENTERED_NAME, length)) = MEM_BU(0, ADD32(NAME_LETTERS, letter));
    MEM_B(0, ADD32(ENTERED_LETTERS, length)) = letter;
    MEM_B(0, NAME_LENGTH) = length + 1;
    aero_play_menu_sound(rdram, ctx, SOUND_MOVE);
}

static void erase_letter(uint8_t* rdram, recomp_context* ctx) {
    const uint8_t length = MEM_BU(0, NAME_LENGTH);
    if (length != 0) {
        MEM_B(0, ADD32(ENTERED_NAME, length)) = 0;
        MEM_B(0, NAME_LENGTH) = length - 1;
        MEM_B(0, LETTER_INDEX) = MEM_B(0, ADD32(ENTERED_LETTERS, length - 1));
    } else if (MEM_B(0, LETTER_INDEX) != END_LETTER) {
        MEM_B(0, LETTER_INDEX) = END_LETTER;
    } else {
        return;
    }
    aero_play_menu_sound(rdram, ctx, SOUND_CANCEL);
}

static void read_name_input(uint8_t* rdram, recomp_context* ctx) {
    const uint16_t pressed = MEM_HU(0, MENU_PRESSED);
    if (aero_is_menu_accept(pressed)) {
        const uint8_t length = MEM_BU(0, NAME_LENGTH);
        MEM_H(0, MENU_PRESSED) = 0;
        if (MEM_B(0, LETTER_INDEX) == END_LETTER || length == NAME_LETTER_COUNT) save_entered_name(rdram, ctx);
        else if (length < NAME_LETTER_COUNT) enter_letter(rdram, ctx, length);
    } else if ((pressed & MENU_BUTTON_B) != 0) {
        MEM_H(0, MENU_PRESSED) = 0;
        erase_letter(rdram, ctx);
    }
}

static void draw_new_record_bars(uint8_t* rdram, recomp_context* ctx, gpr holder, gpr buffer) {
    AeroSprite row_bar = {112, 9, 112, 9, 33, 0, RECORD_ASSET(0x80363670u), RECORD_ASSET(0x80363870u)};
    static const AeroSprite k_race_bar = {64, 10, 64, 10, 33, 200, RECORD_ASSET(0x80363898u), RECORD_ASSET(0x803639E0u)};
    if ((MEM_BU(0, NAME_ENTRY_NEEDED) & NAME_FOR_LAPS) != 0 && MEM_BU(0, PULSE_PHASE) < BLINK_HALF) {
        for (int row = 0; row < RECORD_ROWS; ++row) {
            if ((MEM_BU(0, NEW_LAP_RECORDS) >> row & 1) == 0) continue;
            row_bar.y = 126 + row * 14;
            aero_draw_buffered_sprite(rdram, ctx, DRAW_SPRITE, holder, buffer, &row_bar);
        }
    }
    if ((MEM_BU(0, NAME_ENTRY_NEEDED) & NAME_FOR_RACE) != 0 && MEM_BU(0, PULSE_PHASE) < BLINK_HALF) {
        aero_draw_buffered_sprite(rdram, ctx, DRAW_SPRITE, holder, buffer, &k_race_bar);
    }
}

static void draw_name_panel(uint8_t* rdram, recomp_context* ctx, gpr holder, gpr buffer) {
    static const AeroSprite k_panel = {112, 19, 109, 19, 147, 73, RECORD_ASSET(0x80361E10u), RECORD_ASSET(0x80362240u)};
    static const AeroSprite k_left_end = {120, 19, 40, 19, 49, 53, RECORD_ASSET(0x8035D368u), RECORD_ASSET(0x8035DC58u)};
    static const AeroSprite k_right_end = {120, 19, 40, 19, 165, 53, RECORD_ASSET(0x8035DC90u),
                                           RECORD_ASSET(0x8035E580u)};
    aero_draw_buffered_sprite(rdram, ctx, DRAW_TILE, holder, buffer, &k_panel);
    aero_draw_buffered_sprite(rdram, ctx, DRAW_BACKGROUND, holder, buffer, &k_left_end);
    aero_draw_buffered_sprite(rdram, ctx, DRAW_BACKGROUND, holder, buffer, &k_right_end);
    aero_menu_call(rdram, ctx, DRAW_NAME_ENTRY_TITLE, holder, ctx->r5, ctx->r6);
}

static void draw_name_letter(uint8_t* rdram, recomp_context* ctx, gpr holder, gpr buffer, gpr letter, int position) {
    static const int16_t k_columns[NAME_LETTER_COUNT + 1] = {192, 212, 232, 252};
    aero_menu_call(rdram, ctx, COPY_CHARACTERS, buffer, letter, 1);
    aero_draw_text_at(rdram, ctx, holder, k_columns[position], 75, buffer, NAME_FONT);
}

static void draw_entered_name(uint8_t* rdram, recomp_context* ctx, gpr holder, gpr buffer) {
    const uint8_t length = MEM_BU(0, NAME_LENGTH);
    if (length > NAME_LETTER_COUNT) return;
    if (length > 0) aero_set_menu_text_color(rdram, ctx, 0xFF, 0xFF, 0xFF);
    for (int i = 0; i < length; ++i) draw_name_letter(rdram, ctx, holder, buffer, ADD32(ENTERED_NAME, i), i);
    set_guest_color(rdram, ctx, COOL_PULSE_COLOR);
    if (MEM_BU(0, NAME_ENTRY_DONE) != 0) return;
    const int32_t letter = length == NAME_LETTER_COUNT ? END_LETTER : MEM_B(0, LETTER_INDEX);
    draw_name_letter(rdram, ctx, holder, buffer, ADD32(NAME_LETTERS, letter), length);
}

static void run_name_entry(uint8_t* rdram, recomp_context* ctx, gpr target) {
    enum { LOCALS = 0x18, SPRITE_BUFFER = 0x18, TEXT_BUFFER = 0x2C };
    const AeroListFrame frame = aero_open_list(rdram, ctx, target, LOCALS);
    const gpr sprite = ADD32(ctx->r29, SPRITE_BUFFER);
    if (MEM_BU(0, NAME_ENTRY_OPENING) == 0) {
        move_letter_cursor(rdram);
        if (MEM_BU(0, NAME_ENTRY_DONE) == 0) read_name_input(rdram, ctx);
    }
    draw_new_record_bars(rdram, ctx, frame.holder, sprite);
    if (MEM_BU(0, NAME_ENTRY_DONE) != 0) {
        aero_menu_call(rdram, ctx, DRAW_RECORD_HEADING, frame.holder, ctx->r5, ctx->r6);
    }
    draw_name_panel(rdram, ctx, frame.holder, sprite);
    if (MEM_BU(0, NAME_ENTRY_FRAMES) >= NAME_ENTRY_OPEN_FRAMES) {
        draw_entered_name(rdram, ctx, frame.holder, ADD32(ctx->r29, TEXT_BUFFER));
    }
    aero_close_list(rdram, ctx, frame);
}

void aero_run_name_entry(uint8_t* rdram, recomp_context* ctx) {
    run_name_entry(rdram, ctx, ctx->r4);
}

static void draw_course_number(uint8_t* rdram, recomp_context* ctx, gpr holder, gpr text) {
    aero_set_menu_text_color(rdram, ctx, 0xFF, 0xFF, 0xFF);
    aero_menu_call(rdram, ctx, FORMAT_TEXT, text, COURSE_NUMBER_FORMAT, MEM_B(SETUP_COURSE, RACE_SETUP) + 1);
    const int32_t top = MEM_BU(0, NAME_ENTRY_NEEDED) != 0 ? 85 : 83;
    aero_draw_text_at(rdram, ctx, holder, 123, top, text, COURSE_NUMBER_FONT);
}

static void draw_page_heading(uint8_t* rdram, recomp_context* ctx, gpr holder, gpr text) {
    if (race_mode(rdram) != RACE_MODE_TIME_ATTACK || MEM_BU(0, COURSE_PAGE) != LAP_RECORD_PAGE) {
        draw_menu_sprite(rdram, ctx, DRAW_BLENDED_SPRITE, holder, page_sprite(MODE_LABEL_SLOT));
    }
    const int32_t mode = race_mode(rdram);
    if (mode == RACE_MODE_CHAMPIONSHIP || mode == RACE_MODE_CHAMPIONSHIP_START) {
        draw_menu_sprite(rdram, ctx, DRAW_BLENDED_SPRITE, holder, page_sprite(COURSE_LABEL_SLOT));
        draw_course_number(rdram, ctx, holder, text);
    } else if (mode != RACE_MODE_SINGLE_RACE && mode != RACE_MODE_SINGLE_START) {
        return;
    }
    if (MEM_BU(0, NAME_ENTRY_DONE) == 0) {
        draw_menu_sprite(rdram, ctx, DRAW_BLENDED_SPRITE, holder, page_sprite(PLACE_LABEL_SLOT));
    }
    draw_large_place(rdram, ctx, holder);
}

static void step_page_pulse(uint8_t* rdram) {
    static const int8_t k_warm_change[] = {3, -11, 0};
    static const int8_t k_cool_change[] = {-17, -10, 11};
    enum { BACKDROP_CHANGE = -6, BACKDROP_LEVEL = 0xB4, COLOR_CHANNELS = 3 };
    const uint8_t phase = MEM_BU(0, PULSE_PHASE);
    const int rising = phase < BLINK_HALF ? 1 : -1;
    for (int channel = 0; phase < BLINK_PERIOD && channel < COLOR_CHANNELS; ++channel) {
        aero_add_to_byte(rdram, COOL_PULSE_COLOR, channel, rising * k_cool_change[channel]);
        if (k_warm_change[channel] != 0) {
            aero_add_to_byte(rdram, WARM_PULSE_COLOR, channel, rising * k_warm_change[channel]);
        }
        aero_add_to_byte(rdram, BACKDROP_COLOR, channel, BACKDROP_CHANGE);
    }
    if (!aero_step_counter(rdram, PULSE_PHASE, BLINK_PERIOD)) return;
    for (int channel = 0; channel < COLOR_CHANNELS; ++channel) MEM_B(channel, BACKDROP_COLOR) = (int8_t)BACKDROP_LEVEL;
}

void aero_run_record_page(uint8_t* rdram, recomp_context* ctx) {
    enum { LOCALS = 8, TEXT = 0x18 };
    const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, LOCALS);
    aero_menu_call(rdram, ctx, LAYOUT_RECORD_PAGE, ctx->r4, ctx->r5, ctx->r6);
    aero_draw_menu_part(rdram, ctx, aero_draw_record_backdrop, frame.holder);
    aero_draw_menu_part(rdram, ctx, aero_draw_record_strips, frame.holder);
    for (int slot = 0; slot < FIXED_LABEL_COUNT; ++slot) {
        draw_menu_sprite(rdram, ctx, DRAW_SPRITE, frame.holder, page_sprite(slot));
    }
    aero_draw_menu_part(rdram, ctx, aero_draw_record_row_labels, frame.holder);
    draw_page_heading(rdram, ctx, frame.holder, ADD32(ctx->r29, TEXT));
    if (MEM_BU(0, NAME_ENTRY_NEEDED) != 0) run_name_entry(rdram, ctx, frame.holder);
    else aero_menu_call(rdram, ctx, DRAW_RECORD_HEADING, frame.holder, ctx->r5, ctx->r6);
    aero_menu_call(rdram, ctx, DRAW_CORNER_MARKS, frame.holder, ctx->r5, ctx->r6);
    aero_menu_call(rdram, ctx, DRAW_RECORD_TIMES, frame.holder, ctx->r5, ctx->r6);
    step_page_pulse(rdram);
    aero_close_list(rdram, ctx, frame);
}

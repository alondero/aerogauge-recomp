#include "aero_audio_library.h"
#include "aero_menu_sprite.h"
#include "aero_menu_tiles.h"
#include "aero_pak_access.h"

enum {
    STICK_THRESHOLD = 0x28,
    OPTIONS_VOICE = 5,
    MUSIC_OPTIONS = 0x12,

    RESET_RECORDS = 1,
    RESET_SOUND = 2,
    FORMAT_FIRST_NOTICE = 1,

    SOUND_LEVEL_DEFAULT = 0xFA,
    SOUND_LEVEL_MINIMUM = 0xA4,
    SOUND_LEVEL_RANGE = 100,
    VOLUME_MAXIMUM = 0x7FFF,
    VOLUME_DEFAULT = (SOUND_LEVEL_DEFAULT - SOUND_LEVEL_MINIMUM) * VOLUME_MAXIMUM / SOUND_LEVEL_RANGE,
    ENGINE_SLOT_COUNT = 2,
    EFFECT_VOLUME_SIZE = 2,
    MUSIC_SLIDER = 0,
    EFFECTS_SLIDER = 1,

    OPTION_HEADING = 0,
    OPTION_CONTROLLER_CONFIG = 1,
    OPTION_SOUND_CONTROL = 2,
    OPTION_DIFFICULTY_LABEL = 3,
    OPTION_DIFFICULTY_CHOICES = 4,
    OPTION_DIFFICULTY_LEVEL = 5,
    OPTION_HANDICAP_LABEL = 6,
    OPTION_HANDICAP_ON = 7,
    OPTION_HANDICAP_OFF = 8,
    OPTION_HANDICAP_ANSWER = 9,
    OPTION_RESET_RECORDS = 10,
    OPTION_RESET_SOUND = 11,
    OPTION_CONFIRM_QUESTION = 12,
    OPTION_CONFIRM_CHOICES = 13,
    OPTION_CONFIRM_ANSWER = 14,
    OPTION_SELECTED_ITEM = 15,
    OPTION_EXIT = 16,
    DIFFICULTY_LEVELS = 3,
    HANDICAP_ANSWERS = 2,
    OPTION_ITEMS = 6,

    OPTIONS_PAGES = 3,
    BADGE_PALETTE_OFFSET = 0x970,
    TITLE_PALETTE_OFFSET = 0x3C8,

    MENU_PLAYERS = 2,
    PLAYER_DIRECTION_SIZE = 4,
};

typedef struct { int index; AeroSprite sprite; } AeroOptionSprite;
typedef struct { AeroRegional badge, title; } AeroModePictures;

static gpr option_sprite(int index) {
    return ADD32(OPTIONS_SPRITES, index * SPRITE_SIZE);
}

static void play_options_sound(uint8_t* rdram, recomp_context* ctx, uint32_t sound) {
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_play_effect), sound, OPTIONS_VOICE, 0);
}

static void restore_default_sound(uint8_t* rdram) {
    ELEMENT_H(VOLUME_SLIDERS, MUSIC_SLIDER) = SOUND_LEVEL_DEFAULT;
    ELEMENT_H(VOLUME_SLIDERS, EFFECTS_SLIDER) = SOUND_LEVEL_DEFAULT;
    MEM_H(MUSIC_VOLUME, SOUND_SETTINGS) = VOLUME_DEFAULT;
    GLOBAL_H(MUSIC_VOLUME_LEVEL) = VOLUME_DEFAULT;
    for (int slot = 0; slot < EFFECT_SLOT_COUNT; ++slot) {
        const int16_t volume = slot < ENGINE_SLOT_COUNT ? VOLUME_DEFAULT * 9 / 10 : VOLUME_DEFAULT;
        MEM_H(EFFECT_VOLUMES + slot * EFFECT_VOLUME_SIZE, SOUND_SETTINGS) = volume;
        MEM_H(slot * EFFECT_SLOT_SIZE + EFFECT_VOLUME, EFFECT_SLOTS) =
            slot == OPTIONS_VOICE ? MUSIC_FULL_VOLUME : volume;
    }
}

static void read_across_direction(uint8_t* rdram) {
    const int32_t stick = GLOBAL_W(MENU_STICK_X);
    GLOBAL_B(OPTIONS_ACROSS) = 0;
    GLOBAL_W(OPTIONS_STICK_X) = stick;
    if (stick >= -STICK_THRESHOLD && stick <= STICK_THRESHOLD) return;
    GLOBAL_B(OPTIONS_ACROSS) = stick > 0 ? 1 : -1;
    GLOBAL_B(OPTIONS_ALONG) = 0;
}

static void move_confirm_answer(uint8_t* rdram, recomp_context* ctx) {
    const int8_t across = GLOBAL_B(OPTIONS_ACROSS);
    if (GLOBAL_B(MENU_SETUP_LAST_ACROSS) == across) return;
    if (across != 0) {
        GLOBAL_B(CONFIRM_ANSWER) = GLOBAL_B(CONFIRM_ANSWER) ^ 1;
        play_options_sound(rdram, ctx, SOUND_MOVE);
    }
    GLOBAL_B(MENU_SETUP_LAST_ACROSS) = GLOBAL_B(OPTIONS_ACROSS);
}

static int accept_reset(uint8_t* rdram, recomp_context* ctx, int still_open) {
    const int8_t subject = GLOBAL_B(CONFIRMED_RESET);
    if (subject == RESET_RECORDS) {
        GLOBAL_B(FORMAT_STEP) = FORMAT_FIRST_NOTICE;
    } else if (subject == RESET_SOUND) {
        restore_default_sound(rdram);
        GLOBAL_B(FORMAT_STEP) = 0;
        GLOBAL_B(CONFIRMED_RESET) = 0;
        still_open = 0;
    }
    play_options_sound(rdram, ctx, SOUND_ACCEPT);
    return still_open;
}

void aero_read_reset_confirmation(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x20 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    int still_open = GLOBAL_BU(CONFIRMED_RESET);
    read_across_direction(rdram);
    move_confirm_answer(rdram, ctx);
    const uint16_t pressed = GLOBAL_HU(MENU_PRESSED);
    const int accepts = (pressed & (MENU_BUTTON_A | MENU_BUTTON_Z)) != 0;
    if (accepts && GLOBAL_B(CONFIRM_ANSWER) != 0) {
        still_open = accept_reset(rdram, ctx, still_open);
    } else if (accepts || (pressed & MENU_BUTTON_B) != 0) {
        still_open = 0;
        play_options_sound(rdram, ctx, SOUND_CANCEL);
    }
    ctx->r29 = caller_stack;
    ctx->r2 = still_open;
}

static const AeroOptionSprite k_option_sprites[] = {
    {OPTION_HEADING, {64, 39, 64, 39, 34, 62, IMAGE_OPTION_SELECT_HEADING, PALETTE_OPTION_SELECT_HEADING}},
    {OPTION_CONTROLLER_CONFIG, {176, 11, 176, 11, 103, 51, IMAGE_CONTROLLER_CONFIG_DIM, PALETTE_CONTROLLER_CONFIG_DIM}},
    {OPTION_SOUND_CONTROL, {176, 11, 176, 11, 103, 62, IMAGE_SOUND_CONTROL_DIM, PALETTE_SOUND_CONTROL_DIM}},
    {OPTION_DIFFICULTY_LABEL, {176, 11, 176, 11, 103, 73, IMAGE_DIFFICULTY_LEVEL_DIM, PALETTE_DIFFICULTY_LEVEL_DIM}},
    {OPTION_DIFFICULTY_CHOICES,
     {176, 23, 176, 23, 104, 87, IMAGE_DIFFICULTY_CHOICES_DIM, PALETTE_DIFFICULTY_CHOICES_DIM}},
    {OPTION_HANDICAP_LABEL, {176, 11, 176, 11, 103, 118, IMAGE_VERSUS_HANDICAP_DIM, PALETTE_VERSUS_HANDICAP_DIM}},
    {OPTION_HANDICAP_ON, {48, 13, 48, 13, 104, 131, IMAGE_ON_DIM, PALETTE_ON_DIM}},
    {OPTION_HANDICAP_OFF, {48, 13, 48, 13, 231, 131, IMAGE_OFF_DIM, PALETTE_OFF_DIM}},
    {OPTION_RESET_RECORDS, {176, 11, 176, 11, 103, 153, IMAGE_RESET_RECORDS_DIM, PALETTE_RESET_RECORDS_DIM}},
    {OPTION_RESET_SOUND, {176, 11, 176, 11, 103, 164, IMAGE_RESET_SOUND_DIM, PALETTE_RESET_SOUND_DIM}},
    {OPTION_CONFIRM_QUESTION, {128, 16, 128, 16, 93, 89, IMAGE_RESET_QUESTION, PALETTE_RESET_QUESTION}},
    {OPTION_CONFIRM_CHOICES, {128, 28, 128, 28, 93, 108, IMAGE_YES_NO_DIM, PALETTE_YES_NO_DIM}},
    {OPTION_EXIT, {80, 12, 80, 12, 120, 180, IMAGE_EXIT_BUTTON, PALETTE_EXIT_BUTTON}},
};

static const AeroSprite k_difficulty_levels[DIFFICULTY_LEVELS] = {
    {64, 23, 64, 23, 104, 87, IMAGE_NOVICE_LIT, PALETTE_NOVICE_LIT},
    {64, 23, 64, 23, 163, 87, IMAGE_INTERMEDIATE_LIT, PALETTE_INTERMEDIATE_LIT},
    {64, 23, 64, 23, 222, 87, IMAGE_EXPERT_LIT, PALETTE_EXPERT_LIT},
};

static const AeroSprite k_handicap_answers[HANDICAP_ANSWERS] = {
    {48, 13, 48, 13, 231, 131, IMAGE_OFF_LIT, PALETTE_OFF_LIT},
    {48, 13, 48, 13, 104, 131, IMAGE_ON_LIT, PALETTE_ON_LIT},
};

static const AeroSprite k_confirm_answers[] = {
    {64, 28, 64, 28, 157, 108, IMAGE_NO_LIT, PALETTE_NO_LIT},
    {64, 28, 64, 28, 93, 108, IMAGE_YES_LIT, PALETTE_YES_LIT},
};

static const AeroSprite k_selected_items[OPTION_ITEMS] = {
    {176, 11, 176, 11, 103, 51, IMAGE_CONTROLLER_CONFIG_LIT, PALETTE_CONTROLLER_CONFIG_LIT},
    {176, 11, 176, 11, 103, 62, IMAGE_SOUND_CONTROL_LIT, PALETTE_SOUND_CONTROL_LIT},
    {176, 11, 176, 11, 103, 73, IMAGE_DIFFICULTY_LEVEL_LIT, PALETTE_DIFFICULTY_LEVEL_LIT},
    {176, 11, 176, 11, 103, 118, IMAGE_VERSUS_HANDICAP_LIT, PALETTE_VERSUS_HANDICAP_LIT},
    {176, 11, 176, 11, 103, 153, IMAGE_RESET_RECORDS_LIT, PALETTE_RESET_RECORDS_LIT},
    {176, 11, 176, 11, 103, 164, IMAGE_RESET_SOUND_LIT, PALETTE_RESET_SOUND_LIT},
};

void aero_set_up_options_menu(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x18 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    if (GLOBAL_B(PAGE_ACCEPTED) != 0) {
        GLOBAL_B(PAGE_ACCEPTED) = 0;
    } else {
        GLOBAL_H(MUSIC_VOLUME_LEVEL) = MUSIC_FULL_VOLUME;
        aero_menu_call(rdram, ctx, AERO_ENTRY(aero_play_music_slot), MUSIC_OPTIONS, 0, ctx->r6);
    }
    GLOBAL_B(CONFIRMED_RESET) = 0;
    aero_store_color(rdram, MENU_FADE_COLOR, 0x000000FFu);
    aero_store_color(rdram, MENU_SHADE_COLOR, 0x0000008Cu);
    aero_store_color(rdram, MENU_PANEL_COLOR, 0x006BA5FFu);
    aero_store_color(rdram, FORMAT_NOTICE_COLOR, 0xFFFFFFFFu);
    aero_store_rect(rdram, MENU_SCREEN_RECT, (AeroRect){0, 0, 319, 239});
    aero_store_rect(rdram, MENU_EXIT_RECT, (AeroRect){120, 180, 200, 192});
    aero_store_rect(rdram, PANEL_RECT, (AeroRect){35, 101, 97, 175});
    aero_store_rect(rdram, DIFFICULTY_RECT, (AeroRect){104, 87, 290, 110});
    aero_store_rect(rdram, HANDICAP_RECT, (AeroRect){104, 131, 290, 144});
    for (size_t i = 0; i < sizeof(k_option_sprites) / sizeof(k_option_sprites[0]); ++i) {
        aero_store_sprite(rdram, option_sprite(k_option_sprites[i].index), &k_option_sprites[i].sprite);
    }
    ctx->r29 = caller_stack;
}

void aero_place_option_sprites(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    const uint32_t difficulty = (uint32_t)(int32_t)GLOBAL_B(DIFFICULTY_CHOICE);
    const uint32_t handicap = (uint32_t)(int32_t)GLOBAL_B(HANDICAP_CHOICE);
    const uint32_t item = (uint32_t)GLOBAL_W(OPTIONS_ITEM);
    if (difficulty < DIFFICULTY_LEVELS) {
        aero_store_sprite(rdram, option_sprite(OPTION_DIFFICULTY_LEVEL), &k_difficulty_levels[difficulty]);
    }
    if (handicap < HANDICAP_ANSWERS) {
        aero_store_sprite(rdram, option_sprite(OPTION_HANDICAP_ANSWER), &k_handicap_answers[handicap]);
    }
    if (GLOBAL_B(CONFIRMED_RESET) != 0) {
        aero_store_sprite(rdram, option_sprite(OPTION_CONFIRM_ANSWER),
                          &k_confirm_answers[GLOBAL_B(CONFIRM_ANSWER) != 0]);
    }
    if (item < OPTION_ITEMS) aero_store_sprite(rdram, option_sprite(OPTION_SELECTED_ITEM), &k_selected_items[item]);
}

void aero_set_up_menu_logo(uint8_t* rdram, recomp_context* ctx) {
    static const AeroSprite logo = {128, 28, 64, 28, 173, 18, IMAGE_MENU_LOGO, PALETTE_MENU_LOGO};
    static const AeroSprite corner = {80, 39, 80, 39, 217, 180, IMAGE_MENU_CORNER, PALETTE_MENU_CORNER};
    (void)ctx;
    aero_store_sprite(rdram, MENU_LOGO_SPRITE, &logo);
    if (GLOBAL_W(MENU_MODE) == MENU_MODE_VERSUS && GLOBAL_W(MENU_PHASE) != MENU_PHASE_COURSE) return;
    aero_store_sprite(rdram, MENU_CORNER_SPRITE, &corner);
}

static void set_race_mode(uint8_t* rdram, uint32_t mode) {
    static const int8_t race_modes[MENU_MODE_OPTIONS] = {
        [MENU_MODE_CHAMPIONSHIP] = RACE_MODE_CHAMPIONSHIP_QUALIFYING,
        [MENU_MODE_SINGLE_RACE] = RACE_MODE_SINGLE_QUALIFYING,
        [MENU_MODE_TIME_ATTACK] = RACE_MODE_TIME_ATTACK,
        [MENU_MODE_VERSUS] = RACE_MODE_VERSUS,
    };
    if (mode < MENU_MODE_OPTIONS) MEM_B(SETUP_MODE, RACE_SETUP) = race_modes[mode];
}

static const AeroModePictures* mode_pictures(uint8_t* rdram, uint32_t mode) {
    static const AeroModePictures modes[MENU_MODE_COUNT] = {
        {IMAGE_BADGE_GRAND_PRIX, IMAGE_TITLE_GRAND_PRIX},
        {IMAGE_BADGE_SINGLE_MATCH, IMAGE_TITLE_SINGLE_MATCH},
        {IMAGE_BADGE_TIME_ATTACK, IMAGE_TITLE_TIME_ATTACK},
        {IMAGE_BADGE_VERSUS, IMAGE_TITLE_VERSUS},
        [5] = {IMAGE_BADGE_RECORD_VIEW, IMAGE_TITLE_RECORD_VIEW},
    };
    static const AeroModePictures options[OPTIONS_PAGES] = {
        {IMAGE_BADGE_OPTION, IMAGE_TITLE_OPTION},
        {IMAGE_BADGE_CONTROLLER_CONFIG, IMAGE_TITLE_CONTROLLER_CONFIG},
        {IMAGE_BADGE_SOUND_CONTROL, IMAGE_TITLE_SOUND_CONTROL},
    };
    const uint32_t page = (uint32_t)GLOBAL_W(OPTIONS_PAGE);
    if (mode == MENU_MODE_OPTIONS) return page < OPTIONS_PAGES ? &options[page] : NULL;
    return mode < MENU_MODE_COUNT ? &modes[mode] : NULL;
}

static AeroRegional regional_offset(AeroRegional address, uint32_t offset) {
    return (AeroRegional){address.us + offset, address.jp + offset};
}

void aero_set_up_mode_heading(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    const uint32_t mode = (uint32_t)GLOBAL_W(MENU_MODE);
    set_race_mode(rdram, mode);
    const AeroModePictures* pictures = mode_pictures(rdram, mode);
    if (pictures == NULL) return;
    const AeroSprite badge = {56, 43, 28, 43, 23, 16, pictures->badge,
                              regional_offset(pictures->badge, BADGE_PALETTE_OFFSET)};
    const AeroSprite title = {96, 10, 96, 10, 75, 20, pictures->title,
                              regional_offset(pictures->title, TITLE_PALETTE_OFFSET)};
    aero_store_sprite(rdram, MODE_BADGE_SPRITE, &badge);
    aero_store_sprite(rdram, MODE_TITLE_SPRITE, &title);
}

void aero_is_any_button(uint8_t* rdram, recomp_context* ctx) {
    enum {
        PAD_TRIGGER_L = 0x20,
        PAD_TRIGGER_R = 0x10,
        PAD_C_BUTTONS = 0x0F,
        ANY_BUTTON = MENU_BUTTON_A | MENU_BUTTON_B | MENU_BUTTON_Z | MENU_BUTTON_START | PAD_TRIGGER_L |
                     PAD_TRIGGER_R | PAD_C_BUTTONS,
    };
    (void)rdram;
    ctx->r2 = ((uint32_t)ctx->r4 & ANY_BUTTON) != 0;
}

static int32_t query_pad(uint8_t* rdram, recomp_context* ctx, uint32_t query, int player) {
    return (int32_t)aero_menu_query(rdram, ctx, query, player, ctx->r5, ctx->r6);
}

static int8_t stick_direction(uint8_t* rdram, int player) {
    const int32_t x = ELEMENT_W(MENU_STICK_X, player);
    if (x > STICK_THRESHOLD) return DIRECTION_RIGHT;
    if (x < -STICK_THRESHOLD) return DIRECTION_LEFT;
    const int32_t y = ELEMENT_W(MENU_STICK_Y, player);
    if (y > STICK_THRESHOLD) return DIRECTION_UP;
    return y < -STICK_THRESHOLD ? DIRECTION_DOWN : 0;
}

static void read_menu_pad(uint8_t* rdram, recomp_context* ctx, int player) {
    const gpr direction = ADD32(MENU_DIRECTION, player * PLAYER_DIRECTION_SIZE);
    POINTEE_B(direction) = 0;
    ELEMENT_W(MENU_STICK_X, player) = query_pad(rdram, ctx, AERO_ENTRY(aero_pad_stick_x), player);
    ELEMENT_W(MENU_STICK_Y, player) = query_pad(rdram, ctx, AERO_ENTRY(aero_pad_stick_y), player);
    ELEMENT_H(MENU_PRESSED, player) = (int16_t)query_pad(rdram, ctx, AERO_ENTRY(aero_pad_pressed), player);
    const int8_t chosen = stick_direction(rdram, player);
    if (chosen != 0) POINTEE_B(direction) = chosen;
}

static int has_second_player(uint8_t* rdram, recomp_context* ctx) {
    return query_pad(rdram, ctx, AERO_ENTRY(aero_present_players), (int32_t)ctx->r4) == MENU_PLAYERS;
}

void aero_read_menu_pads(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x18 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    read_menu_pad(rdram, ctx, 0);
    if (has_second_player(rdram, ctx)) read_menu_pad(rdram, ctx, 1);
    ctx->r29 = caller_stack;
}

static void keep_direction(uint8_t* rdram, int player) {
    MEM_B(player, MENU_LAST_DIRECTION) = MEM_B(player * PLAYER_DIRECTION_SIZE, MENU_DIRECTION);
}

void aero_keep_menu_direction(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x18 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    keep_direction(rdram, 0);
    if (has_second_player(rdram, ctx)) keep_direction(rdram, 1);
    ctx->r29 = caller_stack;
}

enum {
    NOTICE_LEFT = 80,
    NOTICE_WIDTH = 160,
    NOTICE_LINES_2 = 32,
    NOTICE_LINES_3 = 48,
    NOTICE_CODE_LEFT = 113,
    UPPER_NOTICE_TOP = 80,
    MIDDLE_NOTICE_TOP = 96,
    LOWER_NOTICE_TOP = 112,
    PROMPT_TOP = 56,

    SAVE_NOTICE_FRAMES = 75,
    SAVE_NOTICE_LAST_FRAME = SAVE_NOTICE_FRAMES - 1,

    SAVE_READ_FAILED = 0x1F,
    SAVE_WRITE_FAILED = 0x20,
    SAVE_MEMORY_MISSING = 0x21,
    SAVE_CONTENTS_WRONG = 0x22,

    ERROR_NO_PAGES = 0x15,
    ERROR_READ = 0x16,
    ERROR_WRITE = 0x17,
    ERROR_OTHER_CONTENTS = 0x18,
    ERROR_ASK_OVERWRITE = 0x19,
    ERROR_NEVER_RAISED = 0x1A,
    ERROR_NO_NOTES_USA = 0x1B,

    PROMPT_PICTURES = 3,
    PROMPT_PAGES = 3,
};

typedef struct { uint32_t pixels; int16_t top, height; } AeroNotice;

static void draw_notice(AeroDisplayList* list, AeroNotice notice) {
    const AeroTexture texture = {TEXTURE_INTENSITY, 4, notice.pixels, TEXTURE_CLAMPED, NOTICE_WIDTH, 0, 0,
                                 NOTICE_WIDTH - 1, notice.height - 1};
    aero_gfx_texture(list, &texture);
    aero_gfx_texture_rectangle(list, NOTICE_LEFT, notice.top, NOTICE_LEFT + NOTICE_WIDTH, notice.top + notice.height,
                               0, ONE_TEXEL_STEP);
}

static void draw_notices(AeroDisplayList* list, const AeroNotice* notices, int count) {
    for (int i = 0; i < count; ++i) draw_notice(list, notices[i]);
}

static AeroDisplayList begin_notice(uint8_t* rdram, gpr holder) {
    AeroDisplayList list = {rdram, POINTEE_W(holder)};
    aero_begin_solid_intensity(&list, aero_load_color(rdram, NOTICE_COLOR));
    return list;
}

static void draw_code(uint8_t* rdram, recomp_context* ctx, gpr holder, gpr text, gpr format, uint8_t code, int y) {
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_text_color), 0xFF, 0xFF, 0, 0xFF);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_format_text), text, format, code);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_set_text_position), NOTICE_CODE_LEFT, y, ctx->r6);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_draw_text), holder, text, FONT_SMALL);
}

static void set_notice_length(uint8_t* rdram, uint8_t frames) {
    if (GLOBAL_BU(SAVE_NOTICE_LENGTH) == 0) GLOBAL_B(SAVE_NOTICE_LENGTH) = (int8_t)frames;
}

static void reset_records(uint8_t* rdram, recomp_context* ctx) {
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_rewrite_save), 0, ctx->r5, ctx->r6);
}

static uint8_t advance_notice_frame(uint8_t* rdram) {
    const uint8_t next = (uint8_t)(GLOBAL_BU(SAVE_NOTICE_FRAME) + 1);
    const uint8_t frame = next == GLOBAL_BU(SAVE_NOTICE_LENGTH) ? 0 : next;
    GLOBAL_B(SAVE_NOTICE_FRAME) = (int8_t)frame;
    return frame;
}

static uint32_t usa_save_notice(uint8_t* rdram, recomp_context* ctx, uint8_t error) {
    switch (error) {
    case SAVE_READ_FAILED:
    case SAVE_WRITE_FAILED:
        set_notice_length(rdram, SAVE_NOTICE_FRAMES);
        return NOTICE_SAVE_ACCESS_FAILED_US;
    case SAVE_MEMORY_MISSING:
        set_notice_length(rdram, SAVE_NOTICE_FRAMES);
        return NOTICE_SAVE_MISSING_US;
    case SAVE_CONTENTS_WRONG:
        set_notice_length(rdram, 1);
        reset_records(rdram, ctx);
        return 0;
    default: return 0;
    }
}

static uint32_t japan_save_notice(uint8_t* rdram, recomp_context* ctx, uint8_t error, uint32_t previous) {
    switch (error) {
    case SAVE_READ_FAILED:
    case SAVE_WRITE_FAILED:
        set_notice_length(rdram, SAVE_NOTICE_FRAMES);
        return NOTICE_SAVE_ACCESS_FAILED_JP;
    case SAVE_MEMORY_MISSING:
        set_notice_length(rdram, SAVE_NOTICE_FRAMES);
        return NOTICE_SAVE_MISSING_JP;
    case SAVE_CONTENTS_WRONG:
        set_notice_length(rdram, SAVE_NOTICE_FRAMES);
        if (GLOBAL_BU(SAVE_NOTICE_FRAME) == SAVE_NOTICE_LAST_FRAME) reset_records(rdram, ctx);
        return GLOBAL_BU(SAVE_NOTICE_FRAME) < SAVE_NOTICE_LAST_FRAME - 1 ? NOTICE_SAVE_DAMAGED_JP
                                                                         : NOTICE_FORMATTING_SAVE_JP;
    default: return previous;
    }
}

void aero_draw_save_error(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x68, PICTURE_SLOT = 0x50, TEXT = 0x54, CODE_TOP = 145 };
    const uint8_t error = (uint8_t)ctx->r5;
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, ctx->r4, FRAME);
    AeroDisplayList list = begin_notice(rdram, frame.holder);
    POINTEE_W(frame.holder) = (int32_t)list.cursor;
    const uint32_t picture =
        AERO_IS_JP ? japan_save_notice(rdram, ctx, error, (uint32_t)MEM_W(PICTURE_SLOT, ctx->r29))
                   : usa_save_notice(rdram, ctx, error);
    if (AERO_IS_JP || picture != 0) {
        list.cursor = POINTEE_W(frame.holder);
        draw_notice(&list, (AeroNotice){picture, MIDDLE_NOTICE_TOP, NOTICE_LINES_2});
        aero_gfx_pipe_sync(&list);
        POINTEE_W(frame.holder) = (int32_t)list.cursor;
    }
    if (AERO_IS_JP && (error == SAVE_READ_FAILED || error == SAVE_WRITE_FAILED || error == SAVE_CONTENTS_WRONG)) {
        draw_code(rdram, ctx, frame.holder, ADD32(ctx->r29, TEXT), SAVE_ERROR_CODE_FORMAT, error, CODE_TOP);
    }
    aero_close_list(rdram, ctx, frame);
    ctx->r2 = advance_notice_frame(rdram);
}

static void finish_notice(uint8_t* rdram, recomp_context* ctx, AeroListFrame frame, AeroDisplayList* list) {
    aero_gfx_pipe_sync(list);
    POINTEE_W(frame.holder) = (int32_t)list->cursor;
    aero_close_list(rdram, ctx, frame);
}

void aero_draw_pak_notice(uint8_t* rdram, recomp_context* ctx) {
    enum { PAK_NOTICES = PAK_STATE_DELETE_NOTE + 1, PREVIOUS_PICTURE_FROM_HOLDER = -4 };
    static const AeroRegional pictures[PAK_NOTICES] = {
        [PAK_STATE_OPEN] = NOTICE_CHECKING_PAK,       [PAK_STATE_READ_HEADERS] = NOTICE_CHECKING_PAK,
        [PAK_STATE_CREATE_NOTE] = NOTICE_CREATING_NOTE, [PAK_STATE_SAVE_GHOST] = NOTICE_SAVING_GHOST,
        [PAK_STATE_LOAD_GHOST] = NOTICE_LOADING_GHOST, [PAK_STATE_DELETE_NOTE] = NOTICE_DELETING_NOTE,
    };
    static const AeroNotice saved = {NOTICE_DATA_SAVED_US, MIDDLE_NOTICE_TOP, NOTICE_LINES_2};
    static const AeroNotice ask_delete[] = {
        {NOTICE_ASK_DELETE_DATA_US, 80, NOTICE_LINES_3},
        {NOTICE_YES_NO_BUTTONS_US, 128, NOTICE_LINES_2},
    };
    const uint8_t state = (uint8_t)ctx->r5;
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, ctx->r4, AERO_BRANCH(0xF8, 0x78));
    AeroDisplayList list = begin_notice(rdram, frame.holder);
    if (!AERO_IS_JP && state == PAK_STATE_NOTE_CREATED) {
        draw_notice(&list, saved);
    } else if (!AERO_IS_JP && state == PAK_STATE_NO_ROOM) {
        draw_notices(&list, ask_delete, 2);
    } else {
        const int is_known = state > PAK_STATE_IDLE && state < PAK_NOTICES;
        const uint32_t previous = (uint32_t)MEM_W(PREVIOUS_PICTURE_FROM_HOLDER, frame.holder);
        const uint32_t first = is_known ? (uint32_t)aero_regional(pictures[state]) : previous;
        const uint32_t keep_inserted = AERO_ASSET_ADDRESS(NOTICE_KEEP_PAK_INSERTED);
        draw_notice(&list, (AeroNotice){first, UPPER_NOTICE_TOP, NOTICE_LINES_2});
        draw_notice(&list, (AeroNotice){keep_inserted, LOWER_NOTICE_TOP, NOTICE_LINES_2});
    }
    finish_notice(rdram, ctx, frame, &list);
}

typedef struct { uint32_t first, second; } AeroNoticePair;

static AeroNoticePair usa_error_pictures(uint8_t code) {
    switch (code) {
    case PAK_MISSING:
    case PAK_CHANGED:
    case PAK_INCONSISTENT:
    case PAK_NOT_RESPONDING:
    case PAK_NOTE_NOT_FOUND:
    case PAK_WRONG_DEVICE:
    case ERROR_NEVER_RAISED: return (AeroNoticePair){NOTICE_NO_PAK_US, NOTICE_NOTHING_CAN_BE_SAVED_US};
    case PAK_BAD_DATA:
    case ERROR_READ:
    case ERROR_WRITE: return (AeroNoticePair){NOTICE_PAK_ACCESS_FAILED_US, 0};
    case PAK_DAMAGED: return (AeroNoticePair){NOTICE_NO_PAK_WARNING_US, 0};
    case ERROR_NO_PAGES: return (AeroNoticePair){NOTICE_PAK_FULL_US, NOTICE_PAGES_NEEDED_US};
    case ERROR_OTHER_CONTENTS: return (AeroNoticePair){NOTICE_PAK_DATA_DAMAGED_US, 0};
    case ERROR_ASK_OVERWRITE: return (AeroNoticePair){NOTICE_ASK_OVERWRITE_US, NOTICE_YES_NO_BUTTONS_US};
    case ERROR_NO_NOTES_USA:
        return (AeroNoticePair){NOTICE_TOO_FEW_NOTES_US, NOTICE_DATA_WILL_NOT_BE_SAVED_US};
    default: return (AeroNoticePair){0, 0};
    }
}

static AeroNoticePair japan_error_pictures(uint8_t code, uint32_t previous) {
    switch (code) {
    case PAK_MISSING:
    case PAK_CHANGED:
    case PAK_INCONSISTENT:
    case PAK_NOT_RESPONDING:
    case PAK_NOTE_NOT_FOUND:
    case PAK_DAMAGED:
    case PAK_WRONG_DEVICE:
    case ERROR_NEVER_RAISED: return (AeroNoticePair){NOTICE_PAK_NOT_RECOGNIZED_JP, 0};
    case PAK_BAD_DATA:
    case ERROR_READ:
    case ERROR_WRITE: return (AeroNoticePair){NOTICE_PAK_ACCESS_FAILED_JP, 0};
    case ERROR_NO_PAGES: return (AeroNoticePair){NOTICE_PAK_FULL_JP, 0};
    case ERROR_OTHER_CONTENTS: return (AeroNoticePair){NOTICE_PAK_DATA_DAMAGED_JP, 0};
    case ERROR_ASK_OVERWRITE: return (AeroNoticePair){NOTICE_ASK_OVERWRITE_JP, NOTICE_YES_NO_BUTTONS_JP};
    default: return (AeroNoticePair){previous, 0};
    }
}

static int shows_error_code(uint8_t code) {
    return code == PAK_BAD_DATA || code == ERROR_READ || code == ERROR_WRITE || code == ERROR_OTHER_CONTENTS;
}

static void draw_error_pictures(AeroDisplayList* list, AeroNoticePair pictures) {
    if (pictures.second == 0) {
        draw_notice(list, (AeroNotice){pictures.first, MIDDLE_NOTICE_TOP, NOTICE_LINES_2});
        return;
    }
    draw_notice(list, (AeroNotice){pictures.first, UPPER_NOTICE_TOP, NOTICE_LINES_2});
    draw_notice(list, (AeroNotice){pictures.second, LOWER_NOTICE_TOP, NOTICE_LINES_2});
}

void aero_draw_pak_error(uint8_t* rdram, recomp_context* ctx) {
    enum { TEXT_FROM_HOLDER = -0x10, PICTURE_FROM_HOLDER = -0x14, TARGET_FROM_HOLDER = 4, CODE_TOP = 129 };
    static const AeroNotice japan_repair_prompt[] = {
        {NOTICE_PAK_PROBLEM_JP, PROMPT_TOP, NOTICE_LINES_3},
        {NOTICE_A_AFTER_RECONNECTING_JP, PROMPT_TOP + NOTICE_LINES_3, NOTICE_LINES_2},
        {NOTICE_B_TO_REPAIR_JP, PROMPT_TOP + NOTICE_LINES_3 + NOTICE_LINES_2, NOTICE_LINES_2},
    };
    const uint8_t code = (uint8_t)ctx->r5;
    const int asks_repair = AERO_IS_JP && (uint8_t)ctx->r6 != 0 && code == PAK_DAMAGED;
    AeroListFrame frame = aero_open_sized_list(rdram, ctx, ctx->r4, AERO_BRANCH(0xC0, 0x110));
    AeroDisplayList list = begin_notice(rdram, frame.holder);
    MEM_W(TARGET_FROM_HOLDER, frame.holder) = (int32_t)frame.target;
    if (asks_repair) {
        draw_notices(&list, japan_repair_prompt, PROMPT_PICTURES);
    } else {
        const uint32_t previous = (uint32_t)MEM_W(PICTURE_FROM_HOLDER, frame.holder);
        draw_error_pictures(&list, AERO_IS_JP ? japan_error_pictures(code, previous) : usa_error_pictures(code));
    }
    POINTEE_W(frame.holder) = (int32_t)list.cursor;
    if (shows_error_code(code)) {
        draw_code(rdram, ctx, frame.holder, ADD32(frame.holder, TEXT_FROM_HOLDER), PAK_ERROR_CODE_FORMAT, code,
                  CODE_TOP);
    }
    list.cursor = POINTEE_W(frame.holder);
    frame.target = MEM_W(TARGET_FROM_HOLDER, frame.holder);
    finish_notice(rdram, ctx, frame, &list);
}

void aero_draw_pak_prompt(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x140 };
    static const AeroNotice pages[PROMPT_PAGES][PROMPT_PICTURES] = {
        {{NOTICE_PAK_PROBLEM_US, 56, NOTICE_LINES_3},
         {NOTICE_B_TO_FIX_DATA_US, 104, NOTICE_LINES_2},
         {NOTICE_A_TO_CONTINUE_UNSAVED_US, 136, NOTICE_LINES_2}},
        {{NOTICE_REPAIR_MAY_LOSE_DATA_US, 56, NOTICE_LINES_3},
         {NOTICE_ASK_PROCEED_US, 104, NOTICE_LINES_2},
         {NOTICE_YES_NO_BUTTONS_US, 136, NOTICE_LINES_2}},
        {{NOTICE_CONTINUING_UNSAVED_US, MIDDLE_NOTICE_TOP, NOTICE_LINES_2}},
    };
    static const uint8_t picture_counts[PROMPT_PAGES] = {3, 3, 1};
    const uint8_t page = (uint8_t)ctx->r5;
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, ctx->r4, FRAME);
    AeroDisplayList list = begin_notice(rdram, frame.holder);
    if (page < PROMPT_PAGES) draw_notices(&list, pages[page], picture_counts[page]);
    finish_notice(rdram, ctx, frame, &list);
}

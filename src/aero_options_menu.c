#include "aero_menu_drawing.h"
#include "aero_options_page.h"

enum {
    ITEM_CONTROLLER_CONFIG = 0,
    ITEM_SOUND_CONTROL = 1,
    ITEM_DIFFICULTY = 2,
    ITEM_HANDICAP = 3,
    ITEM_RESET_RECORDS = 4,
    ITEM_RESET_SOUND = 5,
    ITEM_EXIT = 6,


    RESET_NOTHING = 0,
    RESET_RECORDS = 1,
    RESET_SOUND = 2,

    FORMAT_IDLE = 0,
    FORMAT_FIRST_NOTICE = 1,
    FORMAT_LAST_NOTICE = 2,
    FORMAT_NOW = 3,

    SPRITE_STRIDE = 0x14,
    SPRITE_DIFFICULTY_LEVEL = 5,
    SPRITE_BACKGROUND = 9,
    SPRITE_CONFIRM_TITLE = 12,
    SPRITE_CONFIRM_ANSWERS = 13,
    SPRITE_CONFIRM_BACKGROUND = 14,
    SPRITE_EXIT_BACKGROUND = 15,

    BLINK_HALF = 15,
    BLINK_PERIOD = 30,
};

typedef enum { LEAVE_MENU = 0, STAY_IN_MENU = 1 } MenuResult;

static void play_options_sound(uint8_t* rdram, recomp_context* ctx, uint32_t sound) {
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_play_effect), sound, PLAYER_2_VOICE, 0);
}

static void read_options_stick(uint8_t* rdram) {
    const int32_t x = GLOBAL_W(MENU_STICK_X);
    const int32_t y = GLOBAL_W(MENU_STICK_Y);
    const int across = x > STICK_ACROSS ? 1 : x < -STICK_ACROSS ? -1 : 0;
    GLOBAL_W(OPTIONS_STICK_X) = x;
    GLOBAL_W(OPTIONS_STICK_Y) = y;
    GLOBAL_B(OPTIONS_ACROSS) = (int8_t)across;
    GLOBAL_B(OPTIONS_ALONG) = across != 0 ? 0 : y > STICK_ALONG ? 2 : y < -STICK_ALONG ? -2 : 0;
}

static void step_difficulty(uint8_t* rdram, int across) {
    const int difficulty = GLOBAL_B(DIFFICULTY_CHOICE);
    const int next = across > 0 ? (difficulty == DIFFICULTY_EXPERT ? 0 : difficulty + 1)
                                : (difficulty == 0 ? DIFFICULTY_EXPERT : difficulty - 1);
    GLOBAL_B(DIFFICULTY_CHOICE) = (int8_t)next;
    MEM_B(SETUP_DIFFICULTY, RACE_SETUP) = (int8_t)next;
}

static void toggle_handicap(uint8_t* rdram) {
    const int8_t handicap = GLOBAL_B(HANDICAP_CHOICE) ^ 1;
    GLOBAL_B(HANDICAP_CHOICE) = handicap;
    MEM_B(SETUP_HANDICAP, RACE_SETUP) = handicap;
}

static void change_option(uint8_t* rdram, recomp_context* ctx) {
    const int32_t item = GLOBAL_W(OPTIONS_ITEM);
    const int across = GLOBAL_B(OPTIONS_ACROSS);
    if (item != ITEM_DIFFICULTY && item != ITEM_HANDICAP) return;
    if (GLOBAL_B(MENU_SETUP_LAST_ACROSS) == across) return;
    if (across != 0) {
        if (item == ITEM_DIFFICULTY) step_difficulty(rdram, across);
        else toggle_handicap(rdram);
        play_options_sound(rdram, ctx, SOUND_MOVE);
    }
    GLOBAL_B(MENU_SETUP_LAST_ACROSS) = GLOBAL_B(OPTIONS_ACROSS);
}

static void change_item(uint8_t* rdram, recomp_context* ctx) {
    const int along = GLOBAL_B(OPTIONS_ALONG);
    if (GLOBAL_B(OPTIONS_MENU_LAST_ALONG) == along) return;
    if (along != 0) {
        const int32_t item = GLOBAL_W(OPTIONS_ITEM);
        if (along > 0) GLOBAL_W(OPTIONS_ITEM) = item == 0 ? ITEM_EXIT : (int32_t)((uint32_t)item - 1);
        else GLOBAL_W(OPTIONS_ITEM) = item == ITEM_EXIT ? 0 : (int32_t)((uint32_t)item + 1);
        play_options_sound(rdram, ctx, SOUND_MOVE);
    }
    GLOBAL_B(OPTIONS_MENU_LAST_ALONG) = GLOBAL_B(OPTIONS_ALONG);
}

static MenuResult accept_item(uint8_t* rdram, recomp_context* ctx) {
    switch (GLOBAL_W(OPTIONS_ITEM)) {
    case ITEM_CONTROLLER_CONFIG:
    case ITEM_SOUND_CONTROL:
        GLOBAL_B(PAGE_ACCEPTED) = 1;
        play_options_sound(rdram, ctx, SOUND_ACCEPT);
        return LEAVE_MENU;
    case ITEM_RESET_RECORDS:
    case ITEM_RESET_SOUND:
        GLOBAL_B(CONFIRMED_RESET) = GLOBAL_W(OPTIONS_ITEM) == ITEM_RESET_RECORDS ? RESET_RECORDS : RESET_SOUND;
        GLOBAL_B(CONFIRM_ANSWER) = 0;
        play_options_sound(rdram, ctx, SOUND_ACCEPT);
        return STAY_IN_MENU;
    case ITEM_EXIT:
        play_options_sound(rdram, ctx, SOUND_CANCEL);
        return LEAVE_MENU;
    default:
        return STAY_IN_MENU;
    }
}

static MenuResult read_options_input(uint8_t* rdram, recomp_context* ctx) {
    read_options_stick(rdram);
    change_option(rdram, ctx);
    change_item(rdram, ctx);
    if (aero_is_accept_pressed(rdram)) return accept_item(rdram, ctx);
    if (!aero_is_cancel_pressed(rdram)) return STAY_IN_MENU;
    play_options_sound(rdram, ctx, SOUND_CANCEL);
    return LEAVE_MENU;
}

void aero_read_options_input(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    const MenuResult result = read_options_input(rdram, ctx);
    ctx->r2 = result;
    ctx->r29 = caller_stack;
}

static void draw_option_sprite(uint8_t* rdram, recomp_context* ctx, uint32_t draw, gpr holder, int index) {
    aero_draw_record(rdram, ctx, draw, holder, ADD32(OPTIONS_SPRITES, index * SPRITE_STRIDE));
}

static void shade_area(uint8_t* rdram, recomp_context* ctx, gpr holder, gpr area) {
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_fill_rect), holder, MENU_SHADE_COLOR, area);
}

static void draw_exit_item(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    if (GLOBAL_W(OPTIONS_ITEM) != ITEM_EXIT) {
        draw_option_sprite(rdram, ctx, AERO_ENTRY(aero_draw_background), holder, SPRITE_EXIT_BACKGROUND);
        shade_area(rdram, ctx, holder, MENU_EXIT_RECT);
        return;
    }
    const uint8_t phase = GLOBAL_BU(OPTIONS_MENU_EXIT_BLINK_PHASE);
    if (phase >= BLINK_HALF && phase < BLINK_PERIOD) shade_area(rdram, ctx, holder, MENU_EXIT_RECT);
}

void aero_draw_options_menu(uint8_t* rdram, recomp_context* ctx) {
    static const uint8_t k_labels[] = {1, 2, 3, 4, 6, 7, 8, 10, 11, 16};
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, ctx->r4, 0x28);
    const gpr holder = frame.holder;
    draw_option_sprite(rdram, ctx, AERO_ENTRY(aero_draw_menu_sprite), holder, 0);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_fill_rect), holder, MENU_PANEL_COLOR, PANEL_RECT);
    for (size_t i = 0; i < sizeof(k_labels); ++i)
        draw_option_sprite(rdram, ctx, AERO_ENTRY(aero_draw_menu_sprite), holder, k_labels[i]);
    draw_option_sprite(rdram, ctx, AERO_ENTRY(aero_draw_blended_background), holder, SPRITE_DIFFICULTY_LEVEL);
    draw_option_sprite(rdram, ctx, AERO_ENTRY(aero_draw_background), holder, SPRITE_BACKGROUND);
    if (GLOBAL_W(OPTIONS_ITEM) != ITEM_DIFFICULTY) shade_area(rdram, ctx, holder, DIFFICULTY_RECT);
    if (GLOBAL_W(OPTIONS_ITEM) != ITEM_HANDICAP) shade_area(rdram, ctx, holder, HANDICAP_RECT);
    draw_exit_item(rdram, ctx, holder);
    if (GLOBAL_B(CONFIRMED_RESET) != RESET_NOTHING) {
        shade_area(rdram, ctx, holder, MENU_SCREEN_RECT);
        draw_option_sprite(rdram, ctx, AERO_ENTRY(aero_draw_menu_sprite), holder, SPRITE_CONFIRM_TITLE);
        draw_option_sprite(rdram, ctx, AERO_ENTRY(aero_draw_menu_sprite), holder, SPRITE_CONFIRM_ANSWERS);
        draw_option_sprite(rdram, ctx, AERO_ENTRY(aero_draw_background), holder, SPRITE_CONFIRM_BACKGROUND);
    }
    aero_step_counter(rdram, OPTIONS_MENU_EXIT_BLINK_PHASE, BLINK_PERIOD);
    aero_close_list(rdram, ctx, frame);
}

static void draw_format_notice(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    static const AeroPicture k_notice = {TEXTURE_INTENSITY, 4, IMAGE_FORMATTING_NOTICE, 160, 32};
    AeroDisplayList list =
        aero_begin_tile(rdram, ctx, AERO_ENTRY(aero_begin_solid_intensity_tile), holder, FORMAT_NOTICE_COLOR);
    aero_gfx_draw_picture(&list, &k_notice, (AeroRect){80, 96, 240, 128});
    aero_gfx_pipe_sync(&list);
    aero_store_list(list, holder);
}

static void step_record_format(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    const uint8_t step = GLOBAL_BU(FORMAT_STEP);
    if (step == FORMAT_NOW) {
        aero_menu_call(rdram, ctx, AERO_ENTRY(aero_rewrite_save), 0, ctx->r5, ctx->r6);
        GLOBAL_B(FORMAT_STEP) = FORMAT_IDLE;
        GLOBAL_B(CONFIRMED_RESET) = RESET_NOTHING;
    } else if (step == FORMAT_FIRST_NOTICE || step == FORMAT_LAST_NOTICE) {
        draw_format_notice(rdram, ctx, holder);
        GLOBAL_B(FORMAT_STEP) = (int8_t)(step + 1);
    }
}

static void leave_options_menu(uint8_t* rdram) {
    const int32_t item = GLOBAL_W(OPTIONS_ITEM);
    const int opens_page = item == ITEM_CONTROLLER_CONFIG || item == ITEM_SOUND_CONTROL;
    GLOBAL_B(OPTIONS_MENU_SETUP_PENDING) = 1;
    GLOBAL_B(OPTIONS_MENU_MENU_FADED_IN) = 0;
    if (opens_page && GLOBAL_B(PAGE_ACCEPTED) != 0) {
        GLOBAL_W(OPTIONS_PAGE) = item == ITEM_CONTROLLER_CONFIG ? PAGE_CONTROLLER_CONFIG : PAGE_SOUND_CONTROL;
        return;
    }
    if (opens_page) GLOBAL_W(OPTIONS_PAGE) = PAGE_OPTIONS;
    GLOBAL_W(OPTIONS_ITEM) = ITEM_CONTROLLER_CONFIG;
    GLOBAL_W(SCENE_REQUESTED) = SCENE_TITLE;
}

static void update_menu_fade(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    if (GLOBAL_BU(OPTIONS_MENU_MENU_FADED_IN) == 0) {
        aero_fade_menu(rdram, ctx, OPTIONS_MENU_MENU_FADED_IN, SECONDS_FIFTH, 1);
        aero_fill_menu_screen(rdram, ctx, holder);
    }
    if (GLOBAL_BU(OPTIONS_MENU_MENU_ACTIVE) == 0) {
        if (GLOBAL_W(OPTIONS_ITEM) != ITEM_CONTROLLER_CONFIG) aero_fade_music_out(rdram, ctx, 0.1f);
        if (aero_fade_menu(rdram, ctx, OPTIONS_MENU_MENU_ACTIVE, SECONDS_FIFTH, 0)) leave_options_menu(rdram);
        aero_fill_menu_screen(rdram, ctx, holder);
    }
}

static void update_options_input(uint8_t* rdram, recomp_context* ctx) {
    if (GLOBAL_BU(OPTIONS_MENU_MENU_ACTIVE) == 0) return;
    if (GLOBAL_B(CONFIRMED_RESET) != RESET_NOTHING) {
        GLOBAL_B(CONFIRMED_RESET) =
            (int8_t)aero_menu_query(rdram, ctx, AERO_ENTRY(aero_read_reset_confirmation), ctx->r4, ctx->r5, ctx->r6);
    } else {
        GLOBAL_B(OPTIONS_MENU_MENU_ACTIVE) = (int8_t)read_options_input(rdram, ctx);
    }
}

void aero_run_options_menu(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x78 };
    const gpr target = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    if (GLOBAL_BU(OPTIONS_MENU_SETUP_PENDING) != 0) {
        aero_menu_call(rdram, ctx, AERO_ENTRY(aero_set_up_options_menu), ctx->r4, ctx->r5, ctx->r6);
        GLOBAL_B(OPTIONS_MENU_SETUP_PENDING) = 0;
    }
    update_options_input(rdram, ctx);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_place_option_sprites), ctx->r4, ctx->r5, ctx->r6);
    ctx->r29 = caller_stack;

    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, target, FRAME);
    aero_draw_menu_part(rdram, ctx, aero_draw_options_menu, frame.holder);
    if (GLOBAL_BU(OPTIONS_MENU_MENU_ACTIVE) != 0 && GLOBAL_B(CONFIRMED_RESET) != RESET_NOTHING) {
        step_record_format(rdram, ctx, frame.holder);
    }
    update_menu_fade(rdram, ctx, frame.holder);
    aero_close_list(rdram, ctx, frame);
}

void aero_run_options_scene(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    switch ((OptionsPage)GLOBAL_W(OPTIONS_PAGE)) {
    case PAGE_OPTIONS:
        aero_run_options_menu(rdram, ctx);
        break;
    case PAGE_CONTROLLER_CONFIG:
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_run_controller_setup), ctx->r4, ctx->r5, ctx->r6, ctx->r7);
        break;
    case PAGE_SOUND_CONTROL:
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_run_options_screen), ctx->r4, ctx->r5, ctx->r6, ctx->r7);
        break;
    }
    ctx->r29 = caller_stack;
}

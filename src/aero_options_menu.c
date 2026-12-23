#include "aero_menu_drawing.h"

#define OPTIONS_PAGE          AERO_GUEST(0x8008F240u, 0x8008D1A0u)
#define OPTIONS_ITEM          AERO_GUEST(0x8008F244u, 0x8008D1A4u)
#define DIFFICULTY_CHOICE     AERO_GUEST(0x8008F248u, 0x8008D1A8u)
#define HANDICAP_CHOICE       AERO_GUEST(0x8008F24Cu, 0x8008D1ACu)
#define PAGE_ACCEPTED         AERO_GUEST(0x8008F250u, 0x8008D1B0u)
#define SETUP_PENDING         AERO_GUEST(0x8008F254u, 0x8008D1B4u)
#define MENU_FADED_IN         AERO_GUEST(0x8008F258u, 0x8008D1B8u)
#define MENU_ACTIVE           AERO_GUEST(0x8008F25Cu, 0x8008D1BCu)
#define EXIT_BLINK_PHASE      AERO_GUEST(0x8008F260u, 0x8008D1C0u)
#define OPTIONS_SPRITES       AERO_GUEST(0x8019EA68u, 0x8019BA68u)
#define PANEL_COLOR           AERO_GUEST(0x8019EBBCu, 0x8019BBBCu)
#define FORMAT_NOTICE_COLOR   AERO_GUEST(0x8019EBC0u, 0x8019BBC0u)
#define PANEL_RECT            AERO_GUEST(0x8019EBC8u, 0x8019BBC8u)
#define DIFFICULTY_RECT       AERO_GUEST(0x8019EBD0u, 0x8019BBD0u)
#define HANDICAP_RECT         AERO_GUEST(0x8019EBD8u, 0x8019BBD8u)
#define OPTIONS_STICK_X       AERO_GUEST(0x8019EBE0u, 0x8019BBE0u)
#define OPTIONS_STICK_Y       AERO_GUEST(0x8019EBE4u, 0x8019BBE4u)
#define OPTIONS_ACROSS        AERO_GUEST(0x8019EBE8u, 0x8019BBE8u)
#define OPTIONS_ALONG         AERO_GUEST(0x8019EBE9u, 0x8019BBE9u)
#define LAST_ACROSS           AERO_GUEST(0x8019EBEAu, 0x8019BBEAu)
#define LAST_ALONG            AERO_GUEST(0x8019EBEBu, 0x8019BBEBu)
#define CONFIRMED_RESET       AERO_GUEST(0x8019EBECu, 0x8019BBECu)
#define CONFIRM_ANSWER        AERO_GUEST(0x8019EBEDu, 0x8019BBEDu)
#define FORMAT_STEP           AERO_GUEST(0x8019EBEEu, 0x8019BBEEu)

#define RUN_CONTROLLER_CONFIG AERO_ADDR(0x8002E5E0u, 0x8002F030u)
#define RUN_SOUND_CONTROL     AERO_ADDR(0x8003C040u, 0x8003CDE0u)
#define READ_CONFIRM_INPUT    AERO_ADDR(0x80052294u, 0x800535CCu)
#define SETUP_OPTIONS         AERO_ADDR(0x800525A4u, 0x800538D8u)
#define PLACE_OPTION_SPRITES  AERO_ADDR(0x80052A58u, 0x80053D84u)
#define DRAW_SHADOWED_SPRITE  AERO_ADDR(0x80053788u, 0x80054B5Cu)
#define RESET_ALL_RECORDS     AERO_ADDR(0x800623E8u, 0x80062D30u)

enum {
    SETUP_DIFFICULTY = 0x04,
    SETUP_HANDICAP = 0x1A,

    ITEM_CONTROLLER_CONFIG = 0,
    ITEM_SOUND_CONTROL = 1,
    ITEM_DIFFICULTY = 2,
    ITEM_HANDICAP = 3,
    ITEM_RESET_RECORDS = 4,
    ITEM_RESET_SOUND = 5,
    ITEM_EXIT = 6,

    DIFFICULTY_EXPERT = 2,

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

typedef enum { PAGE_OPTIONS = 0, PAGE_CONTROLLER_CONFIG = 1, PAGE_SOUND_CONTROL = 2 } OptionsPage;
typedef enum { LEAVE_MENU = 0, STAY_IN_MENU = 1 } MenuResult;

static void play_options_sound(uint8_t* rdram, recomp_context* ctx, uint32_t sound) {
    aero_menu_call(rdram, ctx, PLAY_SOUND, sound, PLAYER_2_VOICE, 0);
}

static void read_options_stick(uint8_t* rdram) {
    const int32_t x = MEM_W(0, MENU_STICK_X);
    const int32_t y = MEM_W(0, MENU_STICK_Y);
    const int across = x > STICK_ACROSS ? 1 : x < -STICK_ACROSS ? -1 : 0;
    MEM_W(0, OPTIONS_STICK_X) = x;
    MEM_W(0, OPTIONS_STICK_Y) = y;
    MEM_B(0, OPTIONS_ACROSS) = (int8_t)across;
    MEM_B(0, OPTIONS_ALONG) = across != 0 ? 0 : y > STICK_ALONG ? 2 : y < -STICK_ALONG ? -2 : 0;
}

static void step_difficulty(uint8_t* rdram, int across) {
    const int difficulty = MEM_B(0, DIFFICULTY_CHOICE);
    const int next = across > 0 ? (difficulty == DIFFICULTY_EXPERT ? 0 : difficulty + 1)
                                : (difficulty == 0 ? DIFFICULTY_EXPERT : difficulty - 1);
    MEM_B(0, DIFFICULTY_CHOICE) = (int8_t)next;
    MEM_B(SETUP_DIFFICULTY, RACE_SETUP) = (int8_t)next;
}

static void toggle_handicap(uint8_t* rdram) {
    const int8_t handicap = MEM_B(0, HANDICAP_CHOICE) ^ 1;
    MEM_B(0, HANDICAP_CHOICE) = handicap;
    MEM_B(SETUP_HANDICAP, RACE_SETUP) = handicap;
}

static void change_option(uint8_t* rdram, recomp_context* ctx) {
    const int32_t item = MEM_W(0, OPTIONS_ITEM);
    const int across = MEM_B(0, OPTIONS_ACROSS);
    if (item != ITEM_DIFFICULTY && item != ITEM_HANDICAP) return;
    if (MEM_B(0, LAST_ACROSS) == across) return;
    if (across != 0) {
        if (item == ITEM_DIFFICULTY) step_difficulty(rdram, across);
        else toggle_handicap(rdram);
        play_options_sound(rdram, ctx, SOUND_MOVE);
    }
    MEM_B(0, LAST_ACROSS) = MEM_B(0, OPTIONS_ACROSS);
}

static void change_item(uint8_t* rdram, recomp_context* ctx) {
    const int along = MEM_B(0, OPTIONS_ALONG);
    if (MEM_B(0, LAST_ALONG) == along) return;
    if (along != 0) {
        const int32_t item = MEM_W(0, OPTIONS_ITEM);
        if (along > 0) MEM_W(0, OPTIONS_ITEM) = item == 0 ? ITEM_EXIT : (int32_t)((uint32_t)item - 1);
        else MEM_W(0, OPTIONS_ITEM) = item == ITEM_EXIT ? 0 : (int32_t)((uint32_t)item + 1);
        play_options_sound(rdram, ctx, SOUND_MOVE);
    }
    MEM_B(0, LAST_ALONG) = MEM_B(0, OPTIONS_ALONG);
}

static MenuResult accept_item(uint8_t* rdram, recomp_context* ctx) {
    switch (MEM_W(0, OPTIONS_ITEM)) {
    case ITEM_CONTROLLER_CONFIG:
    case ITEM_SOUND_CONTROL:
        MEM_B(0, PAGE_ACCEPTED) = 1;
        play_options_sound(rdram, ctx, SOUND_ACCEPT);
        return LEAVE_MENU;
    case ITEM_RESET_RECORDS:
    case ITEM_RESET_SOUND:
        MEM_B(0, CONFIRMED_RESET) = MEM_W(0, OPTIONS_ITEM) == ITEM_RESET_RECORDS ? RESET_RECORDS : RESET_SOUND;
        MEM_B(0, CONFIRM_ANSWER) = 0;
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
    aero_menu_call(rdram, ctx, FILL_RECT, holder, MENU_SHADE_COLOR, area);
}

static void draw_exit_item(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    if (MEM_W(0, OPTIONS_ITEM) != ITEM_EXIT) {
        draw_option_sprite(rdram, ctx, DRAW_BACKGROUND, holder, SPRITE_EXIT_BACKGROUND);
        shade_area(rdram, ctx, holder, MENU_EXIT_RECT);
        return;
    }
    const uint8_t phase = MEM_BU(0, EXIT_BLINK_PHASE);
    if (phase >= BLINK_HALF && phase < BLINK_PERIOD) shade_area(rdram, ctx, holder, MENU_EXIT_RECT);
}

void aero_draw_options_menu(uint8_t* rdram, recomp_context* ctx) {
    static const uint8_t k_labels[] = {1, 2, 3, 4, 6, 7, 8, 10, 11, 16};
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, ctx->r4, 0x28);
    const gpr holder = frame.holder;
    draw_option_sprite(rdram, ctx, DRAW_SPRITE, holder, 0);
    aero_menu_call(rdram, ctx, FILL_RECT, holder, PANEL_COLOR, PANEL_RECT);
    for (size_t i = 0; i < sizeof(k_labels); ++i) draw_option_sprite(rdram, ctx, DRAW_SPRITE, holder, k_labels[i]);
    draw_option_sprite(rdram, ctx, DRAW_SHADOWED_SPRITE, holder, SPRITE_DIFFICULTY_LEVEL);
    draw_option_sprite(rdram, ctx, DRAW_BACKGROUND, holder, SPRITE_BACKGROUND);
    if (MEM_W(0, OPTIONS_ITEM) != ITEM_DIFFICULTY) shade_area(rdram, ctx, holder, DIFFICULTY_RECT);
    if (MEM_W(0, OPTIONS_ITEM) != ITEM_HANDICAP) shade_area(rdram, ctx, holder, HANDICAP_RECT);
    draw_exit_item(rdram, ctx, holder);
    if (MEM_B(0, CONFIRMED_RESET) != RESET_NOTHING) {
        shade_area(rdram, ctx, holder, MENU_SCREEN_RECT);
        draw_option_sprite(rdram, ctx, DRAW_SPRITE, holder, SPRITE_CONFIRM_TITLE);
        draw_option_sprite(rdram, ctx, DRAW_SPRITE, holder, SPRITE_CONFIRM_ANSWERS);
        draw_option_sprite(rdram, ctx, DRAW_BACKGROUND, holder, SPRITE_CONFIRM_BACKGROUND);
    }
    aero_step_counter(rdram, EXIT_BLINK_PHASE, BLINK_PERIOD);
    aero_close_list(rdram, ctx, frame);
}

static void draw_format_notice(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    static const AeroPicture k_notice = {TEXTURE_INTENSITY, 4, {0x01012580u, 0x01010EC0u}, 160, 32};
    AeroDisplayList list = aero_begin_tile(rdram, ctx, BEGIN_SOLID_TILE, holder, FORMAT_NOTICE_COLOR);
    aero_gfx_draw_picture(&list, &k_notice, (AeroRect){80, 96, 240, 128});
    aero_gfx_pipe_sync(&list);
    aero_store_list(list, holder);
}

static void step_record_format(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    const uint8_t step = MEM_BU(0, FORMAT_STEP);
    if (step == FORMAT_NOW) {
        aero_menu_call(rdram, ctx, RESET_ALL_RECORDS, 0, ctx->r5, ctx->r6);
        MEM_B(0, FORMAT_STEP) = FORMAT_IDLE;
        MEM_B(0, CONFIRMED_RESET) = RESET_NOTHING;
    } else if (step == FORMAT_FIRST_NOTICE || step == FORMAT_LAST_NOTICE) {
        draw_format_notice(rdram, ctx, holder);
        MEM_B(0, FORMAT_STEP) = (int8_t)(step + 1);
    }
}

static void leave_options_menu(uint8_t* rdram) {
    const int32_t item = MEM_W(0, OPTIONS_ITEM);
    const int opens_page = item == ITEM_CONTROLLER_CONFIG || item == ITEM_SOUND_CONTROL;
    MEM_B(0, SETUP_PENDING) = 1;
    MEM_B(0, MENU_FADED_IN) = 0;
    if (opens_page && MEM_B(0, PAGE_ACCEPTED) != 0) {
        MEM_W(0, OPTIONS_PAGE) = item == ITEM_CONTROLLER_CONFIG ? PAGE_CONTROLLER_CONFIG : PAGE_SOUND_CONTROL;
        return;
    }
    if (opens_page) MEM_W(0, OPTIONS_PAGE) = PAGE_OPTIONS;
    MEM_W(0, OPTIONS_ITEM) = ITEM_CONTROLLER_CONFIG;
    MEM_W(0, REQUESTED_SCENE) = SCENE_TITLE;
}

static void update_menu_fade(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    if (MEM_BU(0, MENU_FADED_IN) == 0) {
        aero_fade_menu(rdram, ctx, MENU_FADED_IN, SECONDS_FIFTH, 1);
        aero_fill_menu_screen(rdram, ctx, holder);
    }
    if (MEM_BU(0, MENU_ACTIVE) == 0) {
        if (MEM_W(0, OPTIONS_ITEM) != ITEM_CONTROLLER_CONFIG) aero_fade_music_out(rdram, ctx, 0.1f);
        if (aero_fade_menu(rdram, ctx, MENU_ACTIVE, SECONDS_FIFTH, 0)) leave_options_menu(rdram);
        aero_fill_menu_screen(rdram, ctx, holder);
    }
}

static void update_options_input(uint8_t* rdram, recomp_context* ctx) {
    if (MEM_BU(0, MENU_ACTIVE) == 0) return;
    if (MEM_B(0, CONFIRMED_RESET) != RESET_NOTHING) {
        MEM_B(0, CONFIRMED_RESET) =
            (int8_t)aero_menu_query(rdram, ctx, READ_CONFIRM_INPUT, ctx->r4, ctx->r5, ctx->r6);
    } else {
        MEM_B(0, MENU_ACTIVE) = (int8_t)read_options_input(rdram, ctx);
    }
}

void aero_run_options_menu(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x78 };
    const gpr target = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    if (MEM_BU(0, SETUP_PENDING) != 0) {
        aero_menu_call(rdram, ctx, SETUP_OPTIONS, ctx->r4, ctx->r5, ctx->r6);
        MEM_B(0, SETUP_PENDING) = 0;
    }
    update_options_input(rdram, ctx);
    aero_menu_call(rdram, ctx, PLACE_OPTION_SPRITES, ctx->r4, ctx->r5, ctx->r6);
    ctx->r29 = caller_stack;

    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, target, FRAME);
    aero_draw_menu_part(rdram, ctx, aero_draw_options_menu, frame.holder);
    if (MEM_BU(0, MENU_ACTIVE) != 0 && MEM_B(0, CONFIRMED_RESET) != RESET_NOTHING) {
        step_record_format(rdram, ctx, frame.holder);
    }
    update_menu_fade(rdram, ctx, frame.holder);
    aero_close_list(rdram, ctx, frame);
}

void aero_run_options_scene(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    switch ((OptionsPage)MEM_W(0, OPTIONS_PAGE)) {
    case PAGE_OPTIONS:
        aero_run_options_menu(rdram, ctx);
        break;
    case PAGE_CONTROLLER_CONFIG:
        aero_guest_call(rdram, ctx, RUN_CONTROLLER_CONFIG, ctx->r4, ctx->r5, ctx->r6, ctx->r7);
        break;
    case PAGE_SOUND_CONTROL:
        aero_guest_call(rdram, ctx, RUN_SOUND_CONTROL, ctx->r4, ctx->r5, ctx->r6, ctx->r7);
        break;
    }
    ctx->r29 = caller_stack;
}

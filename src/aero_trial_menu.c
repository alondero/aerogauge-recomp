#include "aero_ghost_save.h"

#define SETUP_PENDING        AERO_GUEST(0x8008F224u, 0x8008D184u)
#define MENU_FADED_IN        AERO_GUEST(0x8008F228u, 0x8008D188u)
#define MENU_ACTIVE          AERO_GUEST(0x8008F22Cu, 0x8008D18Cu)
#define MUSIC_FADED_OUT      AERO_GUEST(0x8008F230u, 0x8008D190u)
#define LABEL_BLINK_TICK     AERO_GUEST(0x8008F234u, 0x8008D194u)
#define TRIAL_CHOICE         AERO_GUEST(0x8019E994u, 0x8019B994u)
#define LABEL_COLORS         AERO_GUEST(0x8019E99Cu, 0x8019B99Cu)
#define LABEL_SPRITES        AERO_GUEST(0x8019E9F8u, 0x8019B9F8u)
#define COURSE_ROW_LAYOUTS   AERO_GUEST(0x8008B318u, 0x8008AEC8u)
#define RACE_LAYOUTS         AERO_GUEST(0x80081F30u, 0x80081CC0u)
#define TRIAL_LAYOUTS        AERO_GUEST(0x80081F48u, 0x80081CD8u)

#define DRAW_MODE_HEADER     AERO_ADDR(0x80049BA0u, 0x8004AC40u)
#define DRAW_MENU_RAILS      AERO_ADDR(0x8003D300u, 0x8003E110u)
#define DRAW_COLORED_SPRITE  AERO_ADDR(0x800550D8u, 0x80055E78u)
#define DRAW_PAGE_FADE       AERO_ADDR(0x800419D0u, 0x8004290Cu)

enum {
    CHOICE_RETRY = 0,
    CHOICE_REPLAY = 1,
    CHOICE_MACHINE_SELECT = 2,
    CHOICE_MODE_SELECT = 3,
    CHOICE_COUNT = 4,

    SETUP_MODE = 0x00,
    SETUP_FIELD_02 = 0x02,
    SETUP_COURSE = 0x0B,
    SETUP_MODE_RACE = 0,
    SETUP_MODE_REPLAY = 6,
    REPLAY_FIELD_02 = 200,

    GAME_MODE_TIME_TRIAL = 3,
    COURSE_ROW_SIZE = 0x14,

    LABEL_SPRITE_STRIDE = 0x18,
    LABEL_COLOR_STRIDE = 4,
    LABEL_TICK_BRIGHT = 5,
    LABEL_TICK_PERIOD = 10,

    MUSIC_SLOT_SIZE = 0x20,
    MUSIC_VOLUME_SLOT = 4,
};

typedef enum { LEAVE_MENU = 0, STAY_IN_MENU = 1 } MenuResult;

static gpr label_sprite(int index) {
    return ADD32(LABEL_SPRITES, index * LABEL_SPRITE_STRIDE);
}

static gpr label_color(int index) {
    return ADD32(LABEL_COLORS, index * LABEL_COLOR_STRIDE);
}

void aero_setup_trial_menu(uint8_t* rdram, recomp_context* ctx) {
    static const AeroSprite k_labels[CHOICE_COUNT] = {
        {128, 16, 120, 16, 100, 64, TRIAL_ASSET(0x803B60F0u), {0, 0}},
        {128, 16, 120, 16, 100, 96, TRIAL_ASSET(0x803B5CE8u), {0, 0}},
        {128, 16, 120, 16, 100, 128, TRIAL_ASSET(0x803B54D8u), {0, 0}},
        {128, 16, 120, 16, 100, 160, TRIAL_ASSET(0x803B58E0u), {0, 0}},
    };
    (void)ctx;
    MEM_B(0, TRIAL_CHOICE) = CHOICE_RETRY;
    for (int i = 0; i < CHOICE_COUNT; ++i) aero_store_sprite(rdram, label_sprite(i), &k_labels[i]);
    aero_set_black_fade(rdram);
    MEM_H(MUSIC_VOLUME_SLOT * MUSIC_SLOT_SIZE, MUSIC_VOLUME_LEVEL) = MUSIC_FULL_VOLUME;
}

void aero_color_trial_labels(uint8_t* rdram, recomp_context* ctx) {
    const uint8_t choice = MEM_BU(0, TRIAL_CHOICE);
    const uint32_t chosen_color = MEM_BU(0, LABEL_BLINK_TICK) < LABEL_TICK_BRIGHT ? 0xFFFF00FFu : 0xC8C8C8FFu;
    (void)ctx;
    if (choice < CHOICE_COUNT) {
        for (int i = 0; i < CHOICE_COUNT; ++i) {
            aero_store_color(rdram, label_color(i), i == choice ? chosen_color : 0xB4B4B4FFu);
        }
    }
    aero_step_counter(rdram, LABEL_BLINK_TICK, LABEL_TICK_PERIOD);
}

static MenuResult read_trial_input(uint8_t* rdram, recomp_context* ctx) {
    const int direction = MEM_B(0, MENU_DIRECTION);
    if (MEM_B(0, MENU_LAST_DIRECTION) != direction && (direction == DIRECTION_UP || direction == DIRECTION_DOWN)) {
        const uint8_t choice = MEM_BU(0, TRIAL_CHOICE);
        const int next = direction == DIRECTION_DOWN ? (choice == CHOICE_MODE_SELECT ? CHOICE_RETRY : choice + 1)
                                                     : (choice == CHOICE_RETRY ? CHOICE_MODE_SELECT : choice - 1);
        MEM_B(0, TRIAL_CHOICE) = (int8_t)next;
        aero_play_menu_sound(rdram, ctx, SOUND_MOVE);
    }
    if (!aero_is_accept_pressed(rdram)) return STAY_IN_MENU;
    aero_play_menu_sound(rdram, ctx, SOUND_ACCEPT);
    return LEAVE_MENU;
}

void aero_read_trial_input(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    const MenuResult result = read_trial_input(rdram, ctx);
    ctx->r2 = result;
    ctx->r29 = caller_stack;
}

static void restart_course(uint8_t* rdram) {
    const gpr layouts = MEM_W(0, GAME_MODE) == GAME_MODE_TIME_TRIAL ? TRIAL_LAYOUTS : RACE_LAYOUTS;
    const int course = MEM_B(SETUP_COURSE, RACE_SETUP);
    MEM_W(0, REQUESTED_SCENE) = SCENE_RACE;
    MEM_W(0, ADD32(COURSE_ROW_LAYOUTS, course * COURSE_ROW_SIZE)) = MEM_W(0, ADD32(layouts, course * 4));
}

static void follow_trial_choice(uint8_t* rdram) {
    const uint8_t choice = MEM_BU(0, TRIAL_CHOICE);
    MEM_B(0, SETUP_PENDING) = 1;
    MEM_B(0, MUSIC_FADED_OUT) = 0;
    MEM_B(0, MENU_FADED_IN) = 0;
    if (choice >= CHOICE_COUNT) return;
    if (choice == CHOICE_REPLAY) {
        MEM_B(SETUP_MODE, RACE_SETUP) = SETUP_MODE_REPLAY;
        MEM_H(SETUP_FIELD_02, RACE_SETUP) = REPLAY_FIELD_02;
        restart_course(rdram);
        return;
    }
    MEM_B(0, AFTER_TRIAL_PAGE) = PAGE_GHOST_SAVE;
    if (choice == CHOICE_RETRY) {
        MEM_B(SETUP_MODE, RACE_SETUP) = SETUP_MODE_RACE;
        restart_course(rdram);
    } else {
        MEM_W(0, REQUESTED_SCENE) = choice == CHOICE_MACHINE_SELECT ? SCENE_MAIN_MENU : SCENE_TITLE;
    }
}

static void update_menu_fade(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    if (MEM_BU(0, MENU_FADED_IN) == 0) {
        aero_fade_menu(rdram, ctx, MENU_FADED_IN, SECONDS_FIFTH, 1);
        aero_draw_record(rdram, ctx, DRAW_PAGE_FADE, holder, ctx->r5);
    }
    if (MEM_BU(0, MENU_ACTIVE) != 0) return;
    if (MEM_BU(0, MUSIC_FADED_OUT) == 0) {
        MEM_B(0, MUSIC_FADED_OUT) = (int8_t)aero_fade_music_out(rdram, ctx, 0.9f);
    }
    if (aero_fade_menu(rdram, ctx, MENU_ACTIVE, SECONDS_ONE, 0)) follow_trial_choice(rdram);
    aero_fill_menu_screen(rdram, ctx, holder);
}

void aero_run_trial_menu(uint8_t* rdram, recomp_context* ctx) {
    if (MEM_BU(0, SETUP_PENDING) != 0) {
        aero_setup_trial_menu(rdram, ctx);
        MEM_B(0, SETUP_PENDING) = 0;
    }
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, ctx->r4, 0x28);
    const gpr holder = frame.holder;
    if (MEM_BU(0, MENU_FADED_IN) != 0 && MEM_BU(0, MENU_ACTIVE) != 0) {
        MEM_B(0, MENU_ACTIVE) = (int8_t)read_trial_input(rdram, ctx);
    }
    aero_color_trial_labels(rdram, ctx);
    aero_draw_record(rdram, ctx, DRAW_MODE_HEADER, holder, ctx->r5);
    aero_draw_menu_part(rdram, ctx, aero_draw_menu_borders, holder);
    aero_draw_record(rdram, ctx, DRAW_MENU_RAILS, holder, ctx->r5);
    for (int i = 0; i < CHOICE_COUNT; ++i) {
        aero_menu_call(rdram, ctx, DRAW_COLORED_SPRITE, holder, label_sprite(i), label_color(i));
    }
    update_menu_fade(rdram, ctx, holder);
    aero_close_list(rdram, ctx, frame);
}

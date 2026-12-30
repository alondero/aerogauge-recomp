#include "aero_ghost_save.h"

enum {
    CHOICE_RETRY = 0,
    CHOICE_REPLAY = 1,
    CHOICE_MACHINE_SELECT = 2,
    CHOICE_MODE_SELECT = 3,
    CHOICE_COUNT = 4,

    REPLAY_SECONDS = 200,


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
        {128, 16, 120, 16, 100, 64, IMAGE_TRIAL_RETRY, {0, 0}},
        {128, 16, 120, 16, 100, 96, IMAGE_TRIAL_REPLAY, {0, 0}},
        {128, 16, 120, 16, 100, 128, IMAGE_TRIAL_MACHINE_SELECT, {0, 0}},
        {128, 16, 120, 16, 100, 160, IMAGE_TRIAL_MODE_SELECT, {0, 0}},
    };
    (void)ctx;
    GLOBAL_B(TRIAL_CHOICE) = CHOICE_RETRY;
    for (int i = 0; i < CHOICE_COUNT; ++i) aero_store_sprite(rdram, label_sprite(i), &k_labels[i]);
    aero_set_black_fade(rdram);
    MEM_H(MUSIC_VOLUME_SLOT * MUSIC_SLOT_SIZE, MUSIC_VOLUME_LEVEL) = MUSIC_FULL_VOLUME;
}

void aero_color_trial_labels(uint8_t* rdram, recomp_context* ctx) {
    const uint8_t choice = GLOBAL_BU(TRIAL_CHOICE);
    const uint32_t chosen_color = GLOBAL_BU(LABEL_BLINK_TICK) < LABEL_TICK_BRIGHT ? 0xFFFF00FFu : 0xC8C8C8FFu;
    (void)ctx;
    if (choice < CHOICE_COUNT) {
        for (int i = 0; i < CHOICE_COUNT; ++i) {
            aero_store_color(rdram, label_color(i), i == choice ? chosen_color : 0xB4B4B4FFu);
        }
    }
    aero_step_counter(rdram, LABEL_BLINK_TICK, LABEL_TICK_PERIOD);
}

static MenuResult read_trial_input(uint8_t* rdram, recomp_context* ctx) {
    const int direction = GLOBAL_B(MENU_DIRECTION);
    if (GLOBAL_B(MENU_LAST_DIRECTION) != direction && (direction == DIRECTION_UP || direction == DIRECTION_DOWN)) {
        const uint8_t choice = GLOBAL_BU(TRIAL_CHOICE);
        const int next = direction == DIRECTION_DOWN ? (choice == CHOICE_MODE_SELECT ? CHOICE_RETRY : choice + 1)
                                                     : (choice == CHOICE_RETRY ? CHOICE_MODE_SELECT : choice - 1);
        GLOBAL_B(TRIAL_CHOICE) = (int8_t)next;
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
    const gpr zones = GLOBAL_W(MENU_MODE) == MENU_MODE_VERSUS ? VERSUS_COURSE_SOUND_ZONES : COURSE_SOUND_ZONES;
    const int course = MEM_B(SETUP_COURSE, RACE_SETUP);
    GLOBAL_W(SCENE_REQUESTED) = SCENE_RACE;
    POINTEE_W(ADD32(COURSE_RACE_ROW_SOUND_ZONES, course * COURSE_TABLE_SIZE)) =
        POINTEE_W(ELEMENT_ADDRESS_W(zones, course));
}

static void follow_trial_choice(uint8_t* rdram) {
    const uint8_t choice = GLOBAL_BU(TRIAL_CHOICE);
    GLOBAL_B(TRIAL_MENU_SETUP_PENDING) = 1;
    GLOBAL_B(MUSIC_FADED_OUT) = 0;
    GLOBAL_B(TRIAL_MENU_MENU_FADED_IN) = 0;
    if (choice >= CHOICE_COUNT) return;
    if (choice == CHOICE_REPLAY) {
        MEM_B(SETUP_MODE, RACE_SETUP) = RACE_MODE_REPLAY;
        MEM_H(SETUP_DEMO_SECONDS, RACE_SETUP) = REPLAY_SECONDS;
        restart_course(rdram);
        return;
    }
    GLOBAL_B(GHOST_SAVE_PAGE_PENDING) = PAGE_GHOST_SAVE;
    if (choice == CHOICE_RETRY) {
        MEM_B(SETUP_MODE, RACE_SETUP) = RACE_MODE_TIME_ATTACK;
        restart_course(rdram);
    } else {
        GLOBAL_W(SCENE_REQUESTED) = choice == CHOICE_MACHINE_SELECT ? SCENE_MAIN_MENU : SCENE_TITLE;
    }
}

static void update_menu_fade(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    if (GLOBAL_BU(TRIAL_MENU_MENU_FADED_IN) == 0) {
        aero_fade_menu(rdram, ctx, TRIAL_MENU_MENU_FADED_IN, SECONDS_FIFTH, 1);
        aero_draw_record(rdram, ctx, AERO_ENTRY(aero_cover_craft_select), holder, ctx->r5);
    }
    if (GLOBAL_BU(TRIAL_MENU_MENU_ACTIVE) != 0) return;
    if (GLOBAL_BU(MUSIC_FADED_OUT) == 0) {
        GLOBAL_B(MUSIC_FADED_OUT) = (int8_t)aero_fade_music_out(rdram, ctx, 0.9f);
    }
    if (aero_fade_menu(rdram, ctx, TRIAL_MENU_MENU_ACTIVE, SECONDS_ONE, 0)) follow_trial_choice(rdram);
    aero_fill_menu_screen(rdram, ctx, holder);
}

void aero_run_trial_menu(uint8_t* rdram, recomp_context* ctx) {
    if (GLOBAL_BU(TRIAL_MENU_SETUP_PENDING) != 0) {
        aero_setup_trial_menu(rdram, ctx);
        GLOBAL_B(TRIAL_MENU_SETUP_PENDING) = 0;
    }
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, ctx->r4, 0x28);
    const gpr holder = frame.holder;
    if (GLOBAL_BU(TRIAL_MENU_MENU_FADED_IN) != 0 && GLOBAL_BU(TRIAL_MENU_MENU_ACTIVE) != 0) {
        GLOBAL_B(TRIAL_MENU_MENU_ACTIVE) = (int8_t)read_trial_input(rdram, ctx);
    }
    aero_color_trial_labels(rdram, ctx);
    aero_draw_record(rdram, ctx, AERO_ENTRY(aero_draw_menu_footer), holder, ctx->r5);
    aero_draw_menu_part(rdram, ctx, aero_draw_mode_heading, holder);
    aero_draw_record(rdram, ctx, AERO_ENTRY(aero_draw_option_arrows), holder, ctx->r5);
    for (int i = 0; i < CHOICE_COUNT; ++i) {
        aero_menu_call(rdram, ctx, AERO_ENTRY(aero_draw_intensity_alpha_tile), holder, label_sprite(i), label_color(i));
    }
    update_menu_fade(rdram, ctx, holder);
    aero_close_list(rdram, ctx, frame);
}

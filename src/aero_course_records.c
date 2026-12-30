#include "aero_course_records.h"
#include "aero_race_options.h"
#include "aero_save_layout.h"

enum {
    MUSIC_RECORDS = 0x11,
    BLINK_HALF = 15,
    BLINK_PERIOD = 30,
    BLINK_RED_STEP = 3,
    BLINK_GREEN_STEP = 11,

    NAME_REST_X = 64,
    NAME_RIGHT_X = 304,
    NAME_LEFT_X = -176,
    KIND_REST_X = 127,
    KIND_RIGHT_X = 247,
    KIND_LEFT_X = 7,
};

static int is_course_unlocked(uint8_t* rdram, int course) {
    if (GLOBAL_BU(MENU_UNLOCK_ALL) != 0 || aero_unlocks_everything() || course < COURSE_CHINATOWN_JAM) return 1;
    return (uint32_t)GLOBAL_W(UNLOCKED_COURSES) >> (COURSE_UNLOCK_SHIFT + course) & 1;
}

int aero_neighbor_course(uint8_t* rdram, int course, int step) {
    if (course >= COURSE_COUNT) return course + step;
    do {
        course = (course + step + COURSE_COUNT) % COURSE_COUNT;
    } while (!is_course_unlocked(rdram, course));
    return course;
}

static void setup_records_screen(uint8_t* rdram, recomp_context* ctx) {
    static const AeroSprite k_title = {
        144, 18, 144, 18, 92, 37, IMAGE_COURSE_RECORD_TITLE, PALETTE_COURSE_RECORD_TITLE};
    static const AeroSprite k_exit = {
        80, 12, 80, 12, 120, 180, IMAGE_EXIT_BUTTON, PALETTE_EXIT_BUTTON};
    GLOBAL_W(RECORDS_FOCUS) = FOCUS_COURSE;
    GLOBAL_B(RECORDS_COURSE) = COURSE_CANYON_RUSH;
    GLOBAL_H(ENTERING_NAME_X) = 192;
    GLOBAL_B(RECORDS_KIND) = KIND_LAP;
    GLOBAL_B(RECORDS_SLIDE) = SLIDE_NONE;
    aero_set_black_fade(rdram);
    aero_store_color(rdram, MENU_SHADE_COLOR, 0x0000008Cu);
    aero_store_rect(rdram, MENU_EXIT_RECT, (AeroRect){120, 180, 200, 192});
    aero_store_sprite(rdram, TITLE_SPRITE, &k_title);
    aero_store_sprite(rdram, EXIT_SPRITE, &k_exit);
    GLOBAL_H(MUSIC_VOLUME_LEVEL) = MUSIC_FULL_VOLUME;
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_play_music_slot), MUSIC_RECORDS, 0, ctx->r6);
}

void aero_setup_records_screen(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    setup_records_screen(rdram, ctx);
    ctx->r29 = caller_stack;
}

static void start_slide(uint8_t* rdram, int slide) {
    const int from_right = slide < 0;
    const int is_course = aero_is_course_slide(slide);
    GLOBAL_B(RECORDS_SLIDE) = (int8_t)slide;
    GLOBAL_B(RECORDS_SLIDE_TICK) = 0;
    if (is_course) {
        GLOBAL_H(ENTERING_NAME_X) = from_right ? NAME_RIGHT_X : NAME_LEFT_X;
        GLOBAL_H(LEAVING_NAME_X) = NAME_REST_X;
    } else {
        GLOBAL_H(ENTERING_KIND_X) = from_right ? KIND_RIGHT_X : KIND_LEFT_X;
        GLOBAL_H(LEAVING_KIND_X) = KIND_REST_X;
    }
    STORE_GLOBAL_F32(ENTERING_TIMES_COLUMN, from_right ? 35.125f : -4.875f);
    STORE_GLOBAL_F32(LEAVING_TIMES_COLUMN, 15.125f);
}

static void step_across(uint8_t* rdram, recomp_context* ctx, int across) {
    if (GLOBAL_B(RECORDS_SLIDE) != SLIDE_NONE) return;
    const int32_t focus = GLOBAL_W(RECORDS_FOCUS);
    if (focus == FOCUS_COURSE) {
        GLOBAL_B(RECORDS_COURSE) = (int8_t)aero_neighbor_course(rdram, GLOBAL_BU(RECORDS_COURSE), across);
        start_slide(rdram, across > 0 ? SLIDE_COURSE_LEFT : SLIDE_COURSE_RIGHT);
    } else if (focus == FOCUS_KIND) {
        GLOBAL_B(RECORDS_KIND) = GLOBAL_BU(RECORDS_KIND) ^ 1;
        start_slide(rdram, across > 0 ? SLIDE_KIND_LEFT : SLIDE_KIND_RIGHT);
    } else {
        return;
    }
    aero_play_menu_sound(rdram, ctx, SOUND_MOVE);
}

static void step_along(uint8_t* rdram, recomp_context* ctx, int along) {
    const int32_t focus = GLOBAL_W(RECORDS_FOCUS);
    if (along > 0) GLOBAL_W(RECORDS_FOCUS) = focus == FOCUS_COURSE ? FOCUS_EXIT : (int32_t)((uint32_t)focus - 1);
    else GLOBAL_W(RECORDS_FOCUS) = focus == FOCUS_EXIT ? FOCUS_COURSE : (int32_t)((uint32_t)focus + 1);
    aero_play_menu_sound(rdram, ctx, SOUND_MOVE);
}

static void read_records_stick(uint8_t* rdram) {
    const int32_t x = GLOBAL_W(MENU_STICK_X);
    const int32_t y = GLOBAL_W(MENU_STICK_Y);
    const int across = x > STICK_ACROSS ? 1 : x < -STICK_ACROSS ? -1 : 0;
    GLOBAL_W(RECORDS_STICK_X) = x;
    GLOBAL_W(RECORDS_STICK_Y) = y;
    GLOBAL_B(RECORDS_ACROSS) = (int8_t)across;
    GLOBAL_B(RECORDS_ALONG) = across != 0 ? 0 : y > STICK_ALONG ? 2 : y < -STICK_ALONG ? -2 : 0;
}

static void read_records_input(uint8_t* rdram, recomp_context* ctx) {
    read_records_stick(rdram);
    const int across = GLOBAL_B(RECORDS_ACROSS);
    if (GLOBAL_B(COURSE_RECORDS_LAST_ACROSS) != across) {
        if (across != 0) step_across(rdram, ctx, across);
        GLOBAL_B(COURSE_RECORDS_LAST_ACROSS) = GLOBAL_B(RECORDS_ACROSS);
    }
    const int along = GLOBAL_B(RECORDS_ALONG);
    if (GLOBAL_B(COURSE_RECORDS_LAST_ALONG) != along) {
        if (along != 0) step_along(rdram, ctx, along);
        GLOBAL_B(COURSE_RECORDS_LAST_ALONG) = GLOBAL_B(RECORDS_ALONG);
    }
}

void aero_read_records_input(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    read_records_input(rdram, ctx);
    ctx->r29 = caller_stack;
}

static void update_records_choice(uint8_t* rdram, recomp_context* ctx) {
    read_records_input(rdram, ctx);
    if (aero_is_cancel_pressed(rdram)) {
        GLOBAL_B(COURSE_RECORDS_SCREEN_ACTIVE) = 0;
        aero_play_menu_sound(rdram, ctx, SOUND_CANCEL);
    }
    if (GLOBAL_W(RECORDS_FOCUS) == FOCUS_EXIT && aero_is_accept_pressed(rdram)) {
        GLOBAL_B(COURSE_RECORDS_SCREEN_ACTIVE) = 0;
        aero_play_menu_sound(rdram, ctx, SOUND_CANCEL);
    }
}

void aero_shade_record_choices(uint8_t* rdram, recomp_context* ctx) {
    static const AeroRect k_kind_and_times = {25, 82, 295, 119};
    static const AeroRect k_course = {25, 60, 295, 81};
    static const AeroRect k_course_to_times = {25, 60, 295, 119};
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, ctx->r4, 0x28);
    const int32_t focus = GLOBAL_W(RECORDS_FOCUS);
    const uint8_t phase = GLOBAL_BU(BLINK_PHASE);
    const int blinks = phase >= BLINK_HALF && phase < BLINK_PERIOD;
    if (focus == FOCUS_COURSE || focus == FOCUS_KIND || (focus == FOCUS_EXIT && blinks)) {
        aero_menu_call(rdram, ctx, AERO_ENTRY(aero_fill_rect), frame.holder, MENU_SHADE_COLOR, MENU_EXIT_RECT);
    }
    if (focus == FOCUS_COURSE) aero_store_rect(rdram, CHOICES_SHADE_RECT, k_kind_and_times);
    else if (focus == FOCUS_KIND) aero_store_rect(rdram, CHOICES_SHADE_RECT, k_course);
    else if (focus == FOCUS_EXIT) aero_store_rect(rdram, CHOICES_SHADE_RECT, k_course_to_times);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_fill_rect), frame.holder, CHOICES_SHADE_COLOR, CHOICES_SHADE_RECT);
    AeroDisplayList list = {rdram, POINTEE_W(frame.holder)};
    aero_close_tile(ctx, frame, &list);
}

static void draw_records_screen(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    static recomp_func_t* const k_parts[] = {
        aero_draw_record_place_column, aero_draw_record_connectors,  aero_draw_record_selectors,
        aero_shade_record_choices,     aero_draw_record_heading_bar, aero_draw_record_course_name,
        aero_draw_record_times_bar,    aero_draw_record_kind,        aero_draw_record_ring,
        aero_draw_record_craft_plates, aero_draw_record_crafts,      aero_draw_course_record_times,
    };
    aero_draw_record(rdram, ctx, AERO_ENTRY(aero_draw_menu_sprite), holder, TITLE_SPRITE);
    aero_draw_record(rdram, ctx, AERO_ENTRY(aero_draw_menu_sprite), holder, EXIT_SPRITE);
    for (size_t i = 0; i < sizeof(k_parts) / sizeof(k_parts[0]); ++i) {
        aero_draw_menu_part(rdram, ctx, k_parts[i], holder);
    }
}

static void update_screen_fade(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    if (GLOBAL_BU(SCREEN_FADED_IN) == 0) {
        aero_fade_menu(rdram, ctx, SCREEN_FADED_IN, SECONDS_FIFTH, 1);
        aero_fill_menu_screen(rdram, ctx, holder);
    }
    if (GLOBAL_BU(COURSE_RECORDS_SCREEN_ACTIVE) == 0) {
        aero_fade_music_out(rdram, ctx, 0.1f);
        if (aero_fade_menu(rdram, ctx, COURSE_RECORDS_SCREEN_ACTIVE, SECONDS_FIFTH, 0)) {
            GLOBAL_B(COURSE_RECORDS_SETUP_PENDING) = 1;
            GLOBAL_W(SCENE_REQUESTED) = SCENE_TITLE;
        }
        aero_fill_menu_screen(rdram, ctx, holder);
    }
}

static void advance_records_animation(uint8_t* rdram) {
    if (GLOBAL_B(RECORDS_SLIDE) != SLIDE_NONE) {
        const uint8_t tick = GLOBAL_BU(RECORDS_SLIDE_TICK) + 1;
        GLOBAL_B(RECORDS_SLIDE_TICK) = (int8_t)tick;
        if (tick == SLIDE_FRAMES) GLOBAL_B(RECORDS_SLIDE) = SLIDE_NONE;
    }
    const uint8_t phase = GLOBAL_BU(BLINK_PHASE);
    if (phase < BLINK_PERIOD) {
        const int rising = phase < BLINK_HALF ? 1 : -1;
        GLOBAL_B(RECORDS_BLINK_COLOR) = (int8_t)(GLOBAL_BU(RECORDS_BLINK_COLOR) + rising * BLINK_RED_STEP);
        MEM_B(COLOR_GREEN, RECORDS_BLINK_COLOR) =
            (int8_t)(MEM_BU(COLOR_GREEN, RECORDS_BLINK_COLOR) - rising * BLINK_GREEN_STEP);
    }
    aero_step_counter(rdram, BLINK_PHASE, BLINK_PERIOD);
}

void aero_run_records_screen(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x30 };
    const gpr target = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    if (GLOBAL_BU(COURSE_RECORDS_SETUP_PENDING) != 0) {
        setup_records_screen(rdram, ctx);
        GLOBAL_B(COURSE_RECORDS_SETUP_PENDING) = 0;
    }
    if (GLOBAL_BU(COURSE_RECORDS_SCREEN_ACTIVE) != 0) update_records_choice(rdram, ctx);
    ctx->r29 = caller_stack;

    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, target, FRAME);
    draw_records_screen(rdram, ctx, frame.holder);
    update_screen_fade(rdram, ctx, frame.holder);
    advance_records_animation(rdram);
    aero_close_list(rdram, ctx, frame);
}

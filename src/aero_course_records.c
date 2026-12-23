#include "aero_course_records.h"

#define UNLOCKED_FLAGS        AERO_GUEST(0x8008B4ACu, 0x8008B05Cu)
#define UNLOCK_ALL            AERO_GUEST(0x8008F29Cu, 0x8008D1FCu)
#define LAST_ACROSS           AERO_GUEST(0x8008F130u, 0x8008D090u)
#define LAST_ALONG            AERO_GUEST(0x8008F134u, 0x8008D094u)
#define BLINK_PHASE           AERO_GUEST(0x8008F138u, 0x8008D098u)
#define SETUP_PENDING         AERO_GUEST(0x8008F158u, 0x8008D0B8u)
#define SCREEN_FADED_IN       AERO_GUEST(0x8008F15Cu, 0x8008D0BCu)
#define SCREEN_ACTIVE         AERO_GUEST(0x8008F160u, 0x8008D0C0u)
#define CHOICES_SHADE_COLOR   AERO_GUEST(0x8008F170u, 0x8008D0D0u)
#define TITLE_SPRITE          AERO_GUEST(0x8019E920u, 0x8019B920u)
#define EXIT_SPRITE           AERO_GUEST(0x8019E948u, 0x8019B948u)
#define CHOICES_SHADE_RECT    AERO_GUEST(0x8019E980u, 0x8019B980u)

enum {
    UNLOCKED_COURSES_SHIFT = 26,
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
    if (MEM_BU(0, UNLOCK_ALL) != 0 || course < COURSE_CHINATOWN_JAM) return 1;
    return (uint32_t)MEM_W(0, UNLOCKED_FLAGS) >> (UNLOCKED_COURSES_SHIFT + course) & 1;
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
        144, 18, 144, 18, 92, 37, RECORD_ASSET(0x80355BD8u), RECORD_ASSET(0x803560F0u)};
    static const AeroSprite k_exit = {
        80, 12, 80, 12, 120, 180, RECORD_ASSET(0x8034CB58u), RECORD_ASSET(0x8034CD40u)};
    MEM_W(0, RECORDS_FOCUS) = FOCUS_COURSE;
    MEM_B(0, RECORDS_COURSE) = COURSE_CANYON_RUSH;
    MEM_H(0, ENTERING_NAME_X) = 192;
    MEM_B(0, RECORDS_KIND) = KIND_LAP;
    MEM_B(0, RECORDS_SLIDE) = SLIDE_NONE;
    aero_set_black_fade(rdram);
    aero_store_color(rdram, MENU_SHADE_COLOR, 0x0000008Cu);
    aero_store_rect(rdram, MENU_EXIT_RECT, (AeroRect){120, 180, 200, 192});
    aero_store_sprite(rdram, TITLE_SPRITE, &k_title);
    aero_store_sprite(rdram, EXIT_SPRITE, &k_exit);
    MEM_H(0, MUSIC_VOLUME_LEVEL) = MUSIC_FULL_VOLUME;
    aero_menu_call(rdram, ctx, START_MUSIC, MUSIC_RECORDS, 0, ctx->r6);
}

void aero_setup_records_screen(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    setup_records_screen(rdram, ctx);
    ctx->r29 = caller_stack;
}

static void start_slide(uint8_t* rdram, int slide) {
    const int from_right = slide < 0;
    const int is_course = aero_is_course_slide(slide);
    MEM_B(0, RECORDS_SLIDE) = (int8_t)slide;
    MEM_B(0, RECORDS_SLIDE_TICK) = 0;
    if (is_course) {
        MEM_H(0, ENTERING_NAME_X) = from_right ? NAME_RIGHT_X : NAME_LEFT_X;
        MEM_H(0, LEAVING_NAME_X) = NAME_REST_X;
    } else {
        MEM_H(0, ENTERING_KIND_X) = from_right ? KIND_RIGHT_X : KIND_LEFT_X;
        MEM_H(0, LEAVING_KIND_X) = KIND_REST_X;
    }
    aero_guest_store_f32(rdram, ENTERING_TIMES_COLUMN, 0, from_right ? 35.125f : -4.875f);
    aero_guest_store_f32(rdram, LEAVING_TIMES_COLUMN, 0, 15.125f);
}

static void step_across(uint8_t* rdram, recomp_context* ctx, int across) {
    if (MEM_B(0, RECORDS_SLIDE) != SLIDE_NONE) return;
    const int32_t focus = MEM_W(0, RECORDS_FOCUS);
    if (focus == FOCUS_COURSE) {
        MEM_B(0, RECORDS_COURSE) = (int8_t)aero_neighbor_course(rdram, MEM_BU(0, RECORDS_COURSE), across);
        start_slide(rdram, across > 0 ? SLIDE_COURSE_LEFT : SLIDE_COURSE_RIGHT);
    } else if (focus == FOCUS_KIND) {
        MEM_B(0, RECORDS_KIND) = MEM_BU(0, RECORDS_KIND) ^ 1;
        start_slide(rdram, across > 0 ? SLIDE_KIND_LEFT : SLIDE_KIND_RIGHT);
    } else {
        return;
    }
    aero_play_menu_sound(rdram, ctx, SOUND_MOVE);
}

static void step_along(uint8_t* rdram, recomp_context* ctx, int along) {
    const int32_t focus = MEM_W(0, RECORDS_FOCUS);
    if (along > 0) MEM_W(0, RECORDS_FOCUS) = focus == FOCUS_COURSE ? FOCUS_EXIT : (int32_t)((uint32_t)focus - 1);
    else MEM_W(0, RECORDS_FOCUS) = focus == FOCUS_EXIT ? FOCUS_COURSE : (int32_t)((uint32_t)focus + 1);
    aero_play_menu_sound(rdram, ctx, SOUND_MOVE);
}

static void read_records_stick(uint8_t* rdram) {
    const int32_t x = MEM_W(0, MENU_STICK_X);
    const int32_t y = MEM_W(0, MENU_STICK_Y);
    const int across = x > STICK_ACROSS ? 1 : x < -STICK_ACROSS ? -1 : 0;
    MEM_W(0, RECORDS_STICK_X) = x;
    MEM_W(0, RECORDS_STICK_Y) = y;
    MEM_B(0, RECORDS_ACROSS) = (int8_t)across;
    MEM_B(0, RECORDS_ALONG) = across != 0 ? 0 : y > STICK_ALONG ? 2 : y < -STICK_ALONG ? -2 : 0;
}

static void read_records_input(uint8_t* rdram, recomp_context* ctx) {
    read_records_stick(rdram);
    const int across = MEM_B(0, RECORDS_ACROSS);
    if (MEM_B(0, LAST_ACROSS) != across) {
        if (across != 0) step_across(rdram, ctx, across);
        MEM_B(0, LAST_ACROSS) = MEM_B(0, RECORDS_ACROSS);
    }
    const int along = MEM_B(0, RECORDS_ALONG);
    if (MEM_B(0, LAST_ALONG) != along) {
        if (along != 0) step_along(rdram, ctx, along);
        MEM_B(0, LAST_ALONG) = MEM_B(0, RECORDS_ALONG);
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
        MEM_B(0, SCREEN_ACTIVE) = 0;
        aero_play_menu_sound(rdram, ctx, SOUND_CANCEL);
    }
    if (MEM_W(0, RECORDS_FOCUS) == FOCUS_EXIT && aero_is_accept_pressed(rdram)) {
        MEM_B(0, SCREEN_ACTIVE) = 0;
        aero_play_menu_sound(rdram, ctx, SOUND_CANCEL);
    }
}

void aero_shade_record_choices(uint8_t* rdram, recomp_context* ctx) {
    static const AeroRect k_kind_and_times = {25, 82, 295, 119};
    static const AeroRect k_course = {25, 60, 295, 81};
    static const AeroRect k_course_to_times = {25, 60, 295, 119};
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, ctx->r4, 0x28);
    const int32_t focus = MEM_W(0, RECORDS_FOCUS);
    const uint8_t phase = MEM_BU(0, BLINK_PHASE);
    const int blinks = phase >= BLINK_HALF && phase < BLINK_PERIOD;
    if (focus == FOCUS_COURSE || focus == FOCUS_KIND || (focus == FOCUS_EXIT && blinks)) {
        aero_menu_call(rdram, ctx, FILL_RECT, frame.holder, MENU_SHADE_COLOR, MENU_EXIT_RECT);
    }
    if (focus == FOCUS_COURSE) aero_store_rect(rdram, CHOICES_SHADE_RECT, k_kind_and_times);
    else if (focus == FOCUS_KIND) aero_store_rect(rdram, CHOICES_SHADE_RECT, k_course);
    else if (focus == FOCUS_EXIT) aero_store_rect(rdram, CHOICES_SHADE_RECT, k_course_to_times);
    aero_menu_call(rdram, ctx, FILL_RECT, frame.holder, CHOICES_SHADE_COLOR, CHOICES_SHADE_RECT);
    AeroDisplayList list = {rdram, MEM_W(0, frame.holder)};
    aero_close_tile(ctx, frame, &list);
}

static void draw_records_screen(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    static recomp_func_t* const k_parts[] = {
        aero_draw_record_place_column, aero_draw_record_connectors,  aero_draw_record_selectors,
        aero_shade_record_choices,     aero_draw_record_heading_bar, aero_draw_record_course_name,
        aero_draw_record_times_bar,    aero_draw_record_kind,        aero_draw_record_ring,
        aero_draw_record_craft_plates, aero_draw_record_crafts,      aero_draw_course_record_times,
    };
    aero_draw_record(rdram, ctx, DRAW_SPRITE, holder, TITLE_SPRITE);
    aero_draw_record(rdram, ctx, DRAW_SPRITE, holder, EXIT_SPRITE);
    for (size_t i = 0; i < sizeof(k_parts) / sizeof(k_parts[0]); ++i) {
        aero_draw_menu_part(rdram, ctx, k_parts[i], holder);
    }
}

static void update_screen_fade(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    if (MEM_BU(0, SCREEN_FADED_IN) == 0) {
        aero_fade_menu(rdram, ctx, SCREEN_FADED_IN, SECONDS_FIFTH, 1);
        aero_fill_menu_screen(rdram, ctx, holder);
    }
    if (MEM_BU(0, SCREEN_ACTIVE) == 0) {
        aero_fade_music_out(rdram, ctx, 0.1f);
        if (aero_fade_menu(rdram, ctx, SCREEN_ACTIVE, SECONDS_FIFTH, 0)) {
            MEM_B(0, SETUP_PENDING) = 1;
            MEM_W(0, REQUESTED_SCENE) = SCENE_TITLE;
        }
        aero_fill_menu_screen(rdram, ctx, holder);
    }
}

static void advance_records_animation(uint8_t* rdram) {
    if (MEM_B(0, RECORDS_SLIDE) != SLIDE_NONE) {
        const uint8_t tick = MEM_BU(0, RECORDS_SLIDE_TICK) + 1;
        MEM_B(0, RECORDS_SLIDE_TICK) = (int8_t)tick;
        if (tick == SLIDE_FRAMES) MEM_B(0, RECORDS_SLIDE) = SLIDE_NONE;
    }
    const uint8_t phase = MEM_BU(0, BLINK_PHASE);
    if (phase < BLINK_PERIOD) {
        const int rising = phase < BLINK_HALF ? 1 : -1;
        MEM_B(0, RECORDS_BLINK_COLOR) = (int8_t)(MEM_BU(0, RECORDS_BLINK_COLOR) + rising * BLINK_RED_STEP);
        MEM_B(1, RECORDS_BLINK_COLOR) = (int8_t)(MEM_BU(1, RECORDS_BLINK_COLOR) - rising * BLINK_GREEN_STEP);
    }
    aero_step_counter(rdram, BLINK_PHASE, BLINK_PERIOD);
}

void aero_run_records_screen(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x30 };
    const gpr target = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    if (MEM_BU(0, SETUP_PENDING) != 0) {
        setup_records_screen(rdram, ctx);
        MEM_B(0, SETUP_PENDING) = 0;
    }
    if (MEM_BU(0, SCREEN_ACTIVE) != 0) update_records_choice(rdram, ctx);
    ctx->r29 = caller_stack;

    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, target, FRAME);
    draw_records_screen(rdram, ctx, frame.holder);
    update_screen_fade(rdram, ctx, frame.holder);
    advance_records_animation(rdram);
    aero_close_list(rdram, ctx, frame);
}

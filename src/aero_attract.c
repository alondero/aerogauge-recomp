#include "aero_display_list.h"
#include "aero_guest_math.h"

#define SEQUENCE         AERO_GUEST(0x8013F7A0u, 0x8013C890u)
#define SEQUENCE_STEPS   AERO_GUEST(0x800820D0u, 0x80081E60u)
#define SCENE_REQUESTED  AERO_GUEST(0x8013FF84u, 0x8013D004u)
#define RACE_SETUP       AERO_GUEST(0x8013FF90u, 0x8013D010u)
#define MUSIC_VOLUME     AERO_GUEST(0x80109BDCu, 0x80106CCCu)
#define CLEAR_COLOR      AERO_GUEST(0x8019EDDCu, 0x8019BDDCu)
#define SHOWCASE         AERO_GUEST(0x80082160u, 0x80081ED0u)
#define CRAFT_POSE       AERO_GUEST(0x8013F850u, 0x8013C8D0u)
#define INTRO_DEMO       AERO_GUEST(0x80082150u, 0x80081EC0u)
#define DEMO_TRACKS      AERO_GUEST(0x800821B0u, 0x80081F20u)
#define DEMO_INDEX       AERO_GUEST(0x800821C0u, 0x80081F30u)
#define BLINK_FRAME      AERO_GUEST(0x800821C4u, 0x80081F34u)
#define ENDING_A_STARTED AERO_GUEST(0x800821D0u, 0x80081F40u)
#define ENDING_B_STARTED AERO_GUEST(0x800821E0u, 0x80081F50u)
#define UNLOCKED_CRAFTS  AERO_GUEST(0x8008B4A8u, 0x8008B058u)
#define SHOWCASE_LOCKED  AERO_GUEST(0x8008F29Cu, 0x8008D1FCu)
#define STANDINGS        AERO_GUEST(0x8019ED50u, 0x8019BD50u)
#define NO_CONTROLLER    AERO_GUEST(0x80095590u, 0x80093170u)
#define FONT_NOTICE      AERO_GUEST(0x8008C0ECu, 0x8008BC8Cu)

#define PLAY_MUSIC          AERO_ADDR(0x800005C0u, 0x800005C0u)
#define STOP_MUSIC          AERO_ADDR(0x80000610u, 0x8000060Cu)
#define FADE_MUSIC          AERO_ADDR(0x800048B0u, 0x80004ACCu)
#define PAD_PRESSED         AERO_ADDR(0x80009460u, 0x800099E0u)
#define LOAD_SCENE_OVERLAY  AERO_ADDR(0x80015D70u, 0x800166E4u)
#define CLEAR_FRAME_BUFFERS AERO_ADDR(0x8001EC78u, 0x8001F524u)
#define OPEN_FRAME          AERO_ADDR(0x8001EDBCu, 0x8001F668u)
#define SET_TEXT_POSITION   AERO_ADDR(0x8001F6B4u, 0x8001FF64u)
#define SET_TEXT_COLOR      AERO_ADDR(0x8001F75Cu, 0x80020014u)
#define DRAW_TEXT           AERO_ADDR(0x8001F790u, 0x80020048u)
#define DRAW_CRAFT          AERO_ADDR(0x80021B38u, 0x80022538u)
#define MATRIX_LOOK_AT      AERO_ADDR(0x8006BCF0u, 0x8006CAB0u)
#define MATRIX_MULTIPLY     AERO_ADDR(0x8006C0C0u, 0x8006CE80u)
#define MATRIX_TO_FIXED     AERO_ADDR(0x8006C230u, 0x8006CFF0u)
#define LEAVE_TO_TITLE      AERO_ADDR(0x800265A0u, 0x80026E00u)

enum {
    SEQUENCE_CURRENT = 0x00,
    SEQUENCE_REQUESTED = 0x04,
    SEQUENCE_FIELD_08 = 0x08,
    SEQUENCE_FIELD_0C = 0x0C,
    SEQUENCE_FIELD_10 = 0x10,
    SEQUENCE_FIELD_11 = 0x11,
    SEQUENCE_FIELD_12 = 0x12,

    STEP_SIZE = 8,
    STEP_UPDATE = 0,
    STEP_DRAW = 4,
    SEQUENCE_STEP_TITLE = 0,
    SEQUENCE_STEP_CREDITS = 6,

    SCENE_AFTER_SEQUENCE = 3,
    SCENE_RACE = 5,

    SETUP_MODE = 0x00,
    SETUP_FIELD_02 = 0x02,
    SETUP_COURSE_GROUP = 0x04,
    SETUP_CRAFT = 0x05,
    SETUP_FIELD_07 = 0x07,
    SETUP_FIELD_09 = 0x09,
    SETUP_TRACK = 0x0B,
    MODE_ATTRACT_DEMO = 7,
    MODE_ENDING_A = 9,
    MODE_ENDING_B = 10,

    MUSIC_FULL_VOLUME = 0x6E14,

    SHOWCASE_TOTAL_FRAMES = 0x00,
    SHOWCASE_SKIPPED = 0x04,
    SHOWCASE_FRAME = 0x08,
    SHOWCASE_STEP = 0x0C,
    SHOWCASE_STARTED = 0x10,
    SHOWCASE_DETAILED = 0x14,
    SHOWCASE_MIRRORED = 0x18,
    SHOWCASE_CRAFT = 0x1C,
    SHOWCASE_MOVE = 0x20,
    SHOWCASE_DISTANCE = 0x28,
    SHOWCASE_VIEWPORT = 0x30,
    SHOWCASE_CENTER_X = 0x38,
    SHOWCASE_LABEL_X = 0x40,
    SHOWCASE_LABEL_Y = 0x44,

    CRAFT_COUNT = 10,
    SHOWCASE_MOVES = 4,
    MOVE_FRAMES = 0x71,

    POSITION_X = 0x00,
    POSITION_Y = 0x04,
    CRAFT_ORIGIN = 0x10,
    CRAFT_ROTATION = 0x20,

    SPRITE_WIDTH = 0x00,
    SPRITE_HEIGHT = 0x02,
    SPRITE_DRAWN_WIDTH = 0x04,
    SPRITE_DRAWN_HEIGHT = 0x06,
    SPRITE_X = 0x08,
    SPRITE_Y = 0x0A,
    SPRITE_IMAGE = 0x0C,
    SPRITE_PALETTE = 0x10,

    CRAFT_NAME_WIDTH = 192,
    CRAFT_NAME_HEIGHT = 16,

    STANDINGS_SLOTS = 8,
    STANDINGS_RANKS = 0x08,
    STANDINGS_POINTS = 0x18,
};

static gpr sequence_step(uint8_t* rdram, int32_t handler) {
    return MEM_W((uint32_t)MEM_W(SEQUENCE_CURRENT, SEQUENCE) * STEP_SIZE + handler, SEQUENCE_STEPS);
}

static void request_scene(uint8_t* rdram, int32_t scene) {
    MEM_W(0, SCENE_REQUESTED) = scene;
}

static void request_step(uint8_t* rdram, int32_t step) {
    MEM_W(SEQUENCE_REQUESTED, SEQUENCE) = step;
}

void aero_update_sequence(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x18 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    if (MEM_W(SEQUENCE_REQUESTED, SEQUENCE) != MEM_W(SEQUENCE_CURRENT, SEQUENCE)) {
        MEM_W(SEQUENCE_CURRENT, SEQUENCE) = MEM_W(SEQUENCE_REQUESTED, SEQUENCE);
        MEM_B(SEQUENCE_FIELD_10, SEQUENCE) = 0;
    }
    const gpr update = sequence_step(rdram, STEP_UPDATE);
    if (update != 0) aero_guest_call(rdram, ctx, (uint32_t)update, SEQUENCE, ctx->r5, ctx->r6, ctx->r7);
    else request_scene(rdram, SCENE_AFTER_SEQUENCE);
    ctx->r29 = caller_stack;
}

void aero_draw_sequence(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x18, CLEAR_COLOR_PAIR = 0x00010001 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr draw = sequence_step(rdram, STEP_DRAW);
    if (draw != 0) aero_guest_call(rdram, ctx, (uint32_t)draw, ctx->r4, ctx->r5, ctx->r6, ctx->r7);
    else aero_guest_call(rdram, ctx, CLEAR_FRAME_BUFFERS, ctx->r4, ctx->r5, CLEAR_COLOR_PAIR, ctx->r7);
    ctx->r29 = caller_stack;
}

static void set_sequence_fields(uint8_t* rdram, int32_t field_08, int8_t field_10) {
    MEM_W(SEQUENCE_FIELD_08, SEQUENCE) = field_08;
    MEM_W(SEQUENCE_FIELD_0C, SEQUENCE) = 0;
    MEM_B(SEQUENCE_FIELD_10, SEQUENCE) = field_10;
    MEM_B(SEQUENCE_FIELD_11, SEQUENCE) = 0;
    MEM_B(SEQUENCE_FIELD_12, SEQUENCE) = 0;
}

void aero_reset_sequence(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    set_sequence_fields(rdram, 0, 0);
}

void aero_invalidate_sequence(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    set_sequence_fields(rdram, -1, 1);
}

void aero_request_sequence_step(uint8_t* rdram, recomp_context* ctx) {
    request_step(rdram, (int32_t)ctx->r4);
}

void aero_set_sequence_flag(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    MEM_B(SEQUENCE_FIELD_10, SEQUENCE) = 1;
}

void aero_is_sequence_step(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = (int32_t)ctx->r4 == MEM_W(SEQUENCE_CURRENT, SEQUENCE);
}

static void start_attract_demo(uint8_t* rdram, gpr index_word, gpr tracks, int32_t track_count) {
    const int32_t index = MEM_W(0, index_word);
    MEM_B(SETUP_MODE, RACE_SETUP) = MODE_ATTRACT_DEMO;
    MEM_B(SETUP_FIELD_07, RACE_SETUP) = 0;
    MEM_B(SETUP_FIELD_09, RACE_SETUP) = 8;
    const int8_t track = (int8_t)MEM_W((uint32_t)index * 4, tracks);
    MEM_B(SETUP_CRAFT, RACE_SETUP) = 1;
    MEM_H(SETUP_FIELD_02, RACE_SETUP) = 60;
    MEM_B(SETUP_TRACK, RACE_SETUP) = track;
    request_scene(rdram, SCENE_RACE);
    MEM_W(0, index_word) = index + 1 == track_count ? 0 : (int32_t)((uint32_t)index + 1);
}

void aero_run_intro_demo(uint8_t* rdram, recomp_context* ctx) {
    enum { INTRO_DEMO_INDEX = 0x00, INTRO_DEMO_TRACKS = 0x04, INTRO_DEMO_STARTED = 0x0C, TRACKS = 2 };
    (void)ctx;
    if (MEM_BU(INTRO_DEMO_STARTED, INTRO_DEMO) == 0) {
        start_attract_demo(rdram, ADD32(INTRO_DEMO, INTRO_DEMO_INDEX), ADD32(INTRO_DEMO, INTRO_DEMO_TRACKS), TRACKS);
        MEM_B(INTRO_DEMO_STARTED, INTRO_DEMO) = 1;
    } else {
        request_step(rdram, SEQUENCE_STEP_TITLE);
        request_scene(rdram, SCENE_AFTER_SEQUENCE);
        MEM_B(INTRO_DEMO_STARTED, INTRO_DEMO) = 0;
    }
}

void aero_run_title_demo(uint8_t* rdram, recomp_context* ctx) {
    enum { TRACKS = 4 };
    (void)ctx;
    start_attract_demo(rdram, DEMO_INDEX, DEMO_TRACKS, TRACKS);
}

static int fade_music(uint8_t* rdram, recomp_context* ctx, float step) {
    ctx->f12.fl = step;
    return aero_guest_result(rdram, ctx, FADE_MUSIC, ctx->r4, 0, 0, MUSIC_FULL_VOLUME) != 0;
}

static void start_showcase(uint8_t* rdram, recomp_context* ctx) {
    aero_guest_call(rdram, ctx, STOP_MUSIC, 0, 0, 0, 0);
    aero_guest_call(rdram, ctx, LOAD_SCENE_OVERLAY, 0, 0, 0, 0);
    MEM_W(0, CLEAR_COLOR) = 0x000000FF;
    MEM_H(0, MUSIC_VOLUME) = MUSIC_FULL_VOLUME;
    aero_guest_call(rdram, ctx, PLAY_MUSIC, 0, 0, 0, 0);
    MEM_W(SHOWCASE_SKIPPED, SHOWCASE) = 0;
    MEM_W(SHOWCASE_STEP, SHOWCASE) = 0;
    MEM_W(SHOWCASE_FRAME, SHOWCASE) = 0;
    MEM_W(SHOWCASE_TOTAL_FRAMES, SHOWCASE) = 0;
    MEM_W(SHOWCASE_STARTED, SHOWCASE) = 1;
}

void aero_update_showcase(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x18, CYCLE_FRAMES = 0x3CF, SKIPPED_MOVE_FRAME = 0x28A, LAST_FRAME = 0x777 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    if (MEM_W(SHOWCASE_STARTED, SHOWCASE) == 0) start_showcase(rdram, ctx);
    if (aero_guest_result(rdram, ctx, PAD_PRESSED, 0, 0, 0, 0) != 0) MEM_W(SHOWCASE_SKIPPED, SHOWCASE) = 1;
    const int32_t frame = MEM_W(SHOWCASE_FRAME, SHOWCASE);
    if (frame == CYCLE_FRAMES) {
        MEM_W(SHOWCASE_FRAME, SHOWCASE) = 0;
        MEM_W(SHOWCASE_STEP, SHOWCASE) = 0;
    } else if (frame == SKIPPED_MOVE_FRAME) {
        MEM_W(SHOWCASE_STEP, SHOWCASE) = (int32_t)((uint32_t)MEM_W(SHOWCASE_STEP, SHOWCASE) + 1);
    }
    const int leaving = MEM_W(SHOWCASE_SKIPPED, SHOWCASE) != 0 || MEM_W(SHOWCASE_TOTAL_FRAMES, SHOWCASE) >= LAST_FRAME;
    if (leaving && fade_music(rdram, ctx, 0.5f)) {
        aero_guest_call(rdram, ctx, STOP_MUSIC, 0, 0, 0, 0);
        request_step(rdram, SEQUENCE_STEP_TITLE);
        const int skipped = MEM_W(SHOWCASE_SKIPPED, SHOWCASE) != 0;
        MEM_W(SHOWCASE_STARTED, SHOWCASE) = 0;
        if (skipped) request_scene(rdram, SCENE_AFTER_SEQUENCE);
        else aero_guest_call(rdram, ctx, LEAVE_TO_TITLE, 0, 0, 0, 0);
    }
    ctx->r29 = caller_stack;
}

static uint8_t next_craft(uint8_t craft) {
    return (uint8_t)(craft + 1) == CRAFT_COUNT ? 0 : (uint8_t)(craft + 1);
}

static uint8_t next_unlocked_craft(uint8_t* rdram, uint8_t craft) {
    enum { UNLOCKED_SHIFT = 22 };
    if (MEM_BU(0, SHOWCASE_LOCKED) != 0) return craft;
    const uint32_t unlocked = (uint32_t)MEM_W(0, UNLOCKED_CRAFTS) >> UNLOCKED_SHIFT;
    for (;;) {
        if (unlocked >> (craft & 31) & 1) return craft;
        craft = next_craft(craft);
    }
}

static int32_t square(int32_t value) {
    return (int32_t)((uint32_t)value * (uint32_t)value);
}

static void place_craft(uint8_t* rdram, AeroVector position, AeroVector rotation) {
    aero_guest_store_vector(rdram, CRAFT_POSE, 0, position);
    aero_guest_store_vector(rdram, CRAFT_POSE, CRAFT_ROTATION, rotation);
}

static float craft_coordinate(uint8_t* rdram, int32_t axis) {
    return aero_guest_load_f32(rdram, CRAFT_POSE, axis);
}

static void set_craft_coordinate(uint8_t* rdram, int32_t axis, float value) {
    aero_guest_store_f32(rdram, CRAFT_POSE, axis, value);
}

static void set_showcase_half(uint8_t* rdram, int32_t field, int32_t value) {
    MEM_H(field, SHOWCASE) = (int16_t)value;
}

static int32_t glide(uint8_t* rdram, int32_t field, int32_t change) {
    const int16_t value = (int16_t)((uint32_t)MEM_H(field, SHOWCASE) + (uint32_t)change);
    MEM_H(field, SHOWCASE) = value;
    return value;
}

static void glide_down_to(uint8_t* rdram, int32_t field, int32_t change, int32_t target) {
    if (glide(rdram, field, change) <= target) set_showcase_half(rdram, field, target);
}

static void glide_up_to(uint8_t* rdram, int32_t field, int32_t change, int32_t target) {
    if (glide(rdram, field, change) >= target) set_showcase_half(rdram, field, target);
}

static float camera_distance(uint8_t* rdram) {
    return aero_guest_load_f32(rdram, SHOWCASE, SHOWCASE_DISTANCE);
}

static void set_camera_distance(uint8_t* rdram, float distance) {
    aero_guest_store_f32(rdram, SHOWCASE, SHOWCASE_DISTANCE, distance);
}

typedef struct {
    int32_t step;
    uint8_t craft;
} ShowcaseMove;

enum { EXIT_START = 0x38, FAST_EXIT_END = 0x43, SLOW_EXIT_END = 0x65, LONG_ENTRY = 0x33 };

static int is_leaving(const ShowcaseMove* move, int32_t end) {
    return move->step >= EXIT_START && move->step < end;
}

static int is_wide_craft(const ShowcaseMove* move) {
    return move->craft >= 5 && move->craft < 8;
}

static int is_mirrored(uint8_t* rdram) {
    return MEM_BU(SHOWCASE_MIRRORED, SHOWCASE) != 0;
}

static void slide_craft_away(uint8_t* rdram, const ShowcaseMove* move, float direction) {
    if (!is_leaving(move, FAST_EXIT_END)) return;
    const float distance = (float)square(move->step - EXIT_START);
    set_craft_coordinate(rdram, POSITION_X, craft_coordinate(rdram, POSITION_X) + distance * direction);
}

static void enter_from_side(uint8_t* rdram, const ShowcaseMove* move) {
    enum { ENTRY_FRAMES = 0x15, LABEL_X = 60 };
    if (move->step == 0) {
        MEM_B(SHOWCASE_MIRRORED, SHOWCASE) = MEM_BU(SHOWCASE_MIRRORED, SHOWCASE) ^ 1;
        set_showcase_half(rdram, SHOWCASE_CENTER_X, 640);
        set_showcase_half(rdram, SHOWCASE_LABEL_Y, 180);
        set_camera_distance(rdram, 100.0f);
        const float side = is_mirrored(rdram) ? -1.0f : 1.0f;
        place_craft(rdram, (AeroVector){100.0f * side, 0.0f, 0.0f}, (AeroVector){0.0f, -90.0f * side, 0.0f});
        set_showcase_half(rdram, SHOWCASE_LABEL_X, is_mirrored(rdram) ? -100 : 400);
    }
    if (move->step < ENTRY_FRAMES) {
        const int32_t travel = square(move->step);
        const float stop = is_wide_craft(move) ? 6.0f : 0.0f;
        const float x = craft_coordinate(rdram, POSITION_X);
        const int32_t label_travel = (int32_t)((uint32_t)travel << 1);
        if (is_mirrored(rdram)) {
            set_craft_coordinate(rdram, POSITION_X, x + (float)travel > stop ? stop : x + (float)travel);
            glide_up_to(rdram, SHOWCASE_LABEL_X, label_travel, LABEL_X);
        } else {
            set_craft_coordinate(rdram, POSITION_X, x - (float)travel < 0.0f - stop ? 0.0f - stop : x - (float)travel);
            glide_down_to(rdram, SHOWCASE_LABEL_X, (int32_t)(0u - (uint32_t)label_travel), LABEL_X);
        }
    }
    slide_craft_away(rdram, move, is_mirrored(rdram) ? 1.0f : -1.0f);
}

static void rise_from_below(uint8_t* rdram, const ShowcaseMove* move) {
    if (move->step == 0) {
        place_craft(rdram, (AeroVector){0.0f, -70.0f, 0.0f}, (AeroVector){-90.0f, 180.0f, 0.0f});
        set_showcase_half(rdram, SHOWCASE_LABEL_Y, -50);
        set_camera_distance(rdram, 130.0f);
        set_showcase_half(rdram, SHOWCASE_CENTER_X, is_mirrored(rdram) ? 880 : 400);
        set_showcase_half(rdram, SHOWCASE_LABEL_X, is_mirrored(rdram) ? 20 : 100);
    }
    const int mirrored = is_mirrored(rdram);
    if (move->step < LONG_ENTRY) {
        const int32_t travel = square(move->step);
        const float stop = is_wide_craft(move) ? 12.0f : 6.0f;
        const float y = craft_coordinate(rdram, POSITION_Y) + (float)travel;
        set_craft_coordinate(rdram, POSITION_Y, y > stop ? stop : y);
        glide_up_to(rdram, SHOWCASE_LABEL_Y, travel, 190);
    }
    slide_craft_away(rdram, move, mirrored ? -1.0f : 1.0f);
}

static float approach_craft(uint8_t* rdram, int32_t travel, float closest) {
    const float distance = camera_distance(rdram) - (float)travel;
    return distance < closest ? closest : distance;
}

static void zoom_in_tilted(uint8_t* rdram, const ShowcaseMove* move) {
    if (move->step == 0) {
        const int mirrored = is_mirrored(rdram);
        const float side = mirrored ? -1.0f : 1.0f;
        place_craft(rdram, (AeroVector){0.0f, 5.0f, 0.0f}, (AeroVector){20.0f, 35.0f * side, 20.0f * side});
        set_showcase_half(rdram, SHOWCASE_LABEL_Y, 190);
        set_showcase_half(rdram, SHOWCASE_CENTER_X, mirrored ? 760 : 520);
        set_showcase_half(rdram, SHOWCASE_LABEL_X, mirrored ? 400 : -200);
        set_camera_distance(rdram, 540.0f);
    }
    if (move->step < LONG_ENTRY) {
        const int32_t travel = square(move->step);
        set_camera_distance(rdram, approach_craft(rdram, (int32_t)((uint32_t)travel << 1),
                                                  move->craft == 3 ? 100.0f : 90.0f));
        if (is_mirrored(rdram)) glide_down_to(rdram, SHOWCASE_LABEL_X, (int32_t)(0u - (uint32_t)travel), 20);
        else glide_up_to(rdram, SHOWCASE_LABEL_X, travel, 100);
    }
    if (is_leaving(move, FAST_EXIT_END)) {
        const double drop = (double)square(move->step - EXIT_START) / 1.5;
        slide_craft_away(rdram, move, is_mirrored(rdram) ? -1.0f : 1.0f);
        set_craft_coordinate(rdram, POSITION_Y, (float)((double)craft_coordinate(rdram, POSITION_Y) - drop));
    }
}

static void zoom_in_and_out(uint8_t* rdram, const ShowcaseMove* move) {
    if (move->step == 0) {
        const float side = is_mirrored(rdram) ? -1.0f : 1.0f;
        set_showcase_half(rdram, SHOWCASE_CENTER_X, 640);
        set_showcase_half(rdram, SHOWCASE_LABEL_X, 60);
        set_showcase_half(rdram, SHOWCASE_LABEL_Y, 300);
        place_craft(rdram, (AeroVector){2.0f * side, 3.0f, 0.0f}, (AeroVector){0.0f, -215.0f * side, 30.0f * side});
        set_camera_distance(rdram, 540.0f);
    }
    if (move->step < LONG_ENTRY) {
        const int32_t travel = square(move->step);
        const int long_craft = move->craft == 3 || move->craft == 6;
        set_camera_distance(rdram, approach_craft(rdram, travel, long_craft ? 110.0f : 90.0f));
        glide_down_to(rdram, SHOWCASE_LABEL_Y, -(travel / 4), 180);
    }
    if (is_leaving(move, SLOW_EXIT_END)) {
        const int32_t travel = square(move->step - EXIT_START);
        const float distance = camera_distance(rdram) + (float)travel;
        set_camera_distance(rdram, (double)distance >= 540.0 ? 540.0f : distance);
        const float drift = (float)(travel / 2);
        const float x = craft_coordinate(rdram, POSITION_X);
        set_craft_coordinate(rdram, POSITION_X, is_mirrored(rdram) ? x - drift : x + drift);
    }
}

typedef struct {
    uint32_t color, combine_high, combine_low;
} SpriteTint;

static void begin_tinted(AeroDisplayList* list, SpriteTint tint) {
    aero_gfx_pipe_sync(list);
    aero_gfx(list, 0xBA001402u, 0);
    aero_gfx(list, 0xB900031Du, 0x00504240u);
    aero_gfx(list, 0xFB000000u, tint.color);
    aero_gfx(list, tint.combine_high, tint.combine_low);
    aero_gfx(list, 0xBA001301u, 0);
    aero_gfx(list, 0xBA001001u, 0);
    aero_gfx(list, 0xBA000C02u, 0x2000);
    aero_gfx(list, 0xBA000903u, 0xC00);
}

static void begin_sprites(AeroDisplayList* list) {
    begin_tinted(list, (SpriteTint){0x0B0A64F0u, 0xFC129A25u, 0xFF37FFFFu});
}

void aero_begin_white_sprites(uint8_t* rdram, recomp_context* ctx) {
    AeroDisplayList list = {rdram, MEM_W(0, ctx->r4)};
    begin_tinted(&list, (SpriteTint){0xFFFFFF00u | (uint8_t)ctx->r5, 0xFCFFFFFFu, 0xFFFCFA7Du});
    MEM_W(0, ctx->r4) = (int32_t)list.cursor;
}

void aero_begin_sprites(uint8_t* rdram, recomp_context* ctx) {
    AeroDisplayList list = {rdram, MEM_W(0, ctx->r4)};
    begin_sprites(&list);
    MEM_W(0, ctx->r4) = (int32_t)list.cursor;
}

static void load_sprite_palette(AeroDisplayList* list, gpr palette) {
    aero_gfx(list, 0xFD100000u, (uint32_t)palette);
    aero_gfx(list, 0xE8000000u, 0);
    aero_gfx(list, 0xF5000100u, 0x07000000u);
    aero_gfx(list, 0xE6000000u, 0);
    aero_gfx(list, 0xF0000000u, 0x0703C000u);
    aero_gfx_pipe_sync(list);
    aero_gfx(list, 0xBA000E02u, 0x8000);
}

static uint32_t sprite_line(uint8_t* rdram, gpr sprite) {
    return ((uint32_t)((MEM_HU(SPRITE_WIDTH, sprite) >> 1) + 7) >> 3 & 0x1FF) << 9;
}

static uint32_t sprite_extent(uint8_t* rdram, gpr sprite, unsigned width_shift) {
    return ((uint32_t)(MEM_HU(SPRITE_WIDTH, sprite) - 1) << width_shift & 0xFFF) << 12 |
           ((uint32_t)(MEM_HU(SPRITE_HEIGHT, sprite) - 1) << 2 & 0xFFF);
}

static void draw_sprite(AeroDisplayList* list, gpr sprite) {
    uint8_t* rdram = list->rdram;
    begin_sprites(list);
    load_sprite_palette(list, MEM_W(SPRITE_PALETTE, sprite));
    aero_gfx(list, 0xFD480000u | ((uint32_t)((MEM_HU(SPRITE_WIDTH, sprite) >> 1) - 1) & 0xFFF),
             (uint32_t)MEM_W(SPRITE_IMAGE, sprite));
    aero_gfx(list, 0xF5480000u | sprite_line(rdram, sprite), 0x07080200u);
    aero_gfx(list, 0xE6000000u, 0);
    aero_gfx(list, 0xF4000000u, 0x07000000u | sprite_extent(rdram, sprite, 1));
    aero_gfx_pipe_sync(list);
    aero_gfx(list, 0xF5400000u | sprite_line(rdram, sprite), 0x00080200u);
    aero_gfx(list, 0xF2000000u, sprite_extent(rdram, sprite, 2));
    const int32_t left = MEM_H(SPRITE_X, sprite);
    const int32_t top = MEM_H(SPRITE_Y, sprite);
    aero_gfx_texture_rectangle(list, left, top, left + MEM_HU(SPRITE_DRAWN_WIDTH, sprite),
                               top + MEM_HU(SPRITE_DRAWN_HEIGHT, sprite), 0, 0x04000400u);
    aero_gfx_pipe_sync(list);
}

void aero_draw_sprite(uint8_t* rdram, recomp_context* ctx) {
    AeroDisplayList list = {rdram, MEM_W(0, ctx->r4)};
    draw_sprite(&list, ctx->r5);
    MEM_W(0, ctx->r4) = (int32_t)list.cursor;
}

static void draw_craft_name(uint8_t* rdram, recomp_context* ctx, gpr holder, uint8_t craft, int16_t x, int16_t y) {
    enum { FRAME = 0x38, SPRITE_SLOT = 0x20, NAME_IMAGES = 0x010063C8, NAME_SIZE = 0x630, NAME_PALETTE = 0x608 };
    AeroDisplayList list = {rdram, MEM_W(0, holder)};
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr sprite = ADD32(ctx->r29, SPRITE_SLOT);
    if (craft < CRAFT_COUNT) {
        const int32_t image = NAME_IMAGES + craft * NAME_SIZE;
        MEM_H(SPRITE_WIDTH, sprite) = MEM_H(SPRITE_DRAWN_WIDTH, sprite) = CRAFT_NAME_WIDTH;
        MEM_H(SPRITE_HEIGHT, sprite) = MEM_H(SPRITE_DRAWN_HEIGHT, sprite) = CRAFT_NAME_HEIGHT;
        MEM_H(SPRITE_X, sprite) = x;
        MEM_H(SPRITE_Y, sprite) = y;
        MEM_W(SPRITE_IMAGE, sprite) = image;
        MEM_W(SPRITE_PALETTE, sprite) = image + NAME_PALETTE;
    }
    draw_sprite(&list, sprite);
    aero_gfx(&list, 0xED000020u, 0x004FC39Cu);
    MEM_W(0, holder) = (int32_t)list.cursor;
    ctx->r29 = caller_stack;
}

void aero_draw_craft_name(uint8_t* rdram, recomp_context* ctx) {
    draw_craft_name(rdram, ctx, ctx->r4, (uint8_t)ctx->r5, (int16_t)ctx->r6, (int16_t)ctx->r7);
}

static void begin_craft_view(uint8_t* rdram, recomp_context* ctx, gpr list_holder, gpr matrix_holder) {
    enum { NORMAL_SLOT = 0x7A, COMBINED_SLOT = 0x7C, PERSPECTIVE_SLOT = 0xBC, VIEW_SLOT = 0xFC, MATRIX_BYTES = 0x40 };
    AeroDisplayList list = {rdram, MEM_W(0, list_holder)};
    aero_gfx_pipe_sync(&list);
    aero_gfx(&list, 0xBA001402u, 0);
    aero_gfx(&list, 0xBA001301u, 0x00080000u);
    aero_gfx(&list, 0x03800010u, (uint32_t)ADD32(SHOWCASE, SHOWCASE_VIEWPORT));
    MEM_W(0, list_holder) = (int32_t)list.cursor;

    aero_guest_store_f32(rdram, ctx->r29, 0x10, 5.0f);
    aero_guest_store_f32(rdram, ctx->r29, 0x14, 500.0f);
    aero_guest_store_f32(rdram, ctx->r29, 0x18, 3.0f);
    aero_guest_call(rdram, ctx, AERO_PERSPECTIVE_F, ADD32(ctx->r29, PERSPECTIVE_SLOT), ADD32(ctx->r29, NORMAL_SLOT),
                    aero_float_to_word(55.0f), aero_float_to_word(1.3333334f));
    const float distance = camera_distance(rdram);
    aero_guest_store_vector(rdram, ctx->r29, 0x10, (AeroVector){0.0f, 0.0f, 0.0f});
    aero_guest_store_vector(rdram, ctx->r29, 0x1C, (AeroVector){0.0f, 1.0f, 0.0f});
    const gpr view = ADD32(ctx->r29, VIEW_SLOT);
    const gpr combined = ADD32(ctx->r29, COMBINED_SLOT);
    aero_guest_call(rdram, ctx, MATRIX_LOOK_AT, view, 0, 0, aero_float_to_word(distance));
    aero_guest_call(rdram, ctx, MATRIX_MULTIPLY, view, ADD32(ctx->r29, PERSPECTIVE_SLOT), combined, 0);
    aero_guest_call(rdram, ctx, MATRIX_TO_FIXED, combined, MEM_W(0, matrix_holder), 0, 0);

    list.cursor = MEM_W(0, list_holder);
    aero_gfx(&list, 0xBC00000Eu, MEM_HU(NORMAL_SLOT, ctx->r29));
    aero_gfx(&list, 0x01030040u, (uint32_t)MEM_W(0, matrix_holder));
    MEM_W(0, list_holder) = (int32_t)list.cursor;
    MEM_W(0, matrix_holder) = (int32_t)ADD32(MEM_W(0, matrix_holder), MATRIX_BYTES);
}

static void draw_craft(uint8_t* rdram, recomp_context* ctx, const gpr holders[3], uint8_t craft, int detailed) {
    MEM_W(0x10, ctx->r29) = (int32_t)CRAFT_POSE;
    MEM_W(0x14, ctx->r29) = (int32_t)ADD32(CRAFT_POSE, CRAFT_ROTATION);
    MEM_W(0x18, ctx->r29) = (int32_t)ADD32(CRAFT_POSE, CRAFT_ORIGIN);
    MEM_W(0x1C, ctx->r29) = 0;
    MEM_W(0x20, ctx->r29) = 0;
    MEM_W(0x24, ctx->r29) = detailed;
    MEM_W(0x28, ctx->r29) = 0xFF;
    aero_guest_call(rdram, ctx, DRAW_CRAFT, holders[0], holders[1], holders[2], craft);
}

static void draw_showcase_craft(uint8_t* rdram, recomp_context* ctx, const gpr cursors[3], const ShowcaseMove* move,
                                uint8_t kind) {
    enum { FRAME = 0x148, VERTEX_SLOT = 0x13C, MATRIX_SLOT = 0x140, LIST_SLOT = 0x144, STYLE_SWAP_FRAME = 0x380 };
    static void (*const moves[SHOWCASE_MOVES])(uint8_t*, const ShowcaseMove*) = {
        enter_from_side, zoom_in_tilted, rise_from_below, zoom_in_and_out,
    };
    aero_guest_store_vector(rdram, CRAFT_POSE, CRAFT_ORIGIN, (AeroVector){0.0f, 0.0f, 0.0f});
    if (MEM_W(SHOWCASE_FRAME, SHOWCASE) == STYLE_SWAP_FRAME) {
        MEM_B(SHOWCASE_DETAILED, SHOWCASE) = MEM_BU(SHOWCASE_DETAILED, SHOWCASE) ^ 1;
    }
    const int detailed = MEM_BU(SHOWCASE_DETAILED, SHOWCASE) != 0;
    if (kind < SHOWCASE_MOVES) moves[kind](rdram, move);

    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr holders[3] = {ADD32(ctx->r29, LIST_SLOT), ADD32(ctx->r29, MATRIX_SLOT), ADD32(ctx->r29, VERTEX_SLOT)};
    for (int i = 0; i < 3; ++i) MEM_W(0, holders[i]) = MEM_W(0, cursors[i]);
    begin_craft_view(rdram, ctx, holders[0], holders[1]);
    draw_craft(rdram, ctx, holders, move->craft, detailed);
    draw_craft_name(rdram, ctx, holders[0], move->craft, MEM_H(SHOWCASE_LABEL_X, SHOWCASE),
                    MEM_H(SHOWCASE_LABEL_Y, SHOWCASE));
    for (int i = 0; i < 3; ++i) MEM_W(0, cursors[i]) = MEM_W(0, holders[i]);
    ctx->r29 = caller_stack;
}

void aero_draw_showcase_craft(uint8_t* rdram, recomp_context* ctx) {
    const gpr cursors[3] = {ctx->r4, ctx->r5, ctx->r6};
    const ShowcaseMove move = {(int32_t)ctx->r7, MEM_BU(0x13, ctx->r29)};
    draw_showcase_craft(rdram, ctx, cursors, &move, MEM_BU(0x17, ctx->r29));
}

static void set_showcase_craft(uint8_t* rdram, uint8_t craft) {
    MEM_B(SHOWCASE_CRAFT, SHOWCASE) = (int8_t)craft;
}

static void advance_showcase(uint8_t* rdram) {
    MEM_W(SHOWCASE_STEP, SHOWCASE) = 0;
    const uint8_t move = (uint8_t)(MEM_BU(SHOWCASE_MOVE, SHOWCASE) + 1);
    MEM_B(SHOWCASE_MOVE, SHOWCASE) = move >= SHOWCASE_MOVES ? 0 : (int8_t)move;
    const uint8_t craft = (uint8_t)(MEM_BU(SHOWCASE_CRAFT, SHOWCASE) + 1);
    set_showcase_craft(rdram, next_unlocked_craft(rdram, craft >= CRAFT_COUNT ? 0 : craft));
}

void aero_draw_showcase(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x38, LIST_SLOT = 0x34, SHOWN_FRAMES = 0x381 };
    const gpr list_cursor = ctx->r5;
    const gpr matrix_cursor = ctx->r6;
    const gpr vertex_cursor = ctx->r7;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr holder = ADD32(ctx->r29, LIST_SLOT);
    MEM_W(0, holder) = MEM_W(0, list_cursor);
    aero_guest_call(rdram, ctx, OPEN_FRAME, ctx->r4, holder, ctx->r6, ctx->r7);
    if (MEM_W(SHOWCASE_FRAME, SHOWCASE) == 0) {
        MEM_B(SHOWCASE_MOVE, SHOWCASE) = 0;
        set_showcase_craft(rdram, next_unlocked_craft(rdram, next_craft(MEM_BU(SHOWCASE_CRAFT, SHOWCASE))));
        MEM_B(SHOWCASE_MIRRORED, SHOWCASE) = 1;
    }
    if (MEM_W(SHOWCASE_TOTAL_FRAMES, SHOWCASE) == 0) MEM_B(SHOWCASE_DETAILED, SHOWCASE) = 0;
    if (MEM_W(SHOWCASE_FRAME, SHOWCASE) < SHOWN_FRAMES) {
        if (MEM_W(SHOWCASE_STEP, SHOWCASE) >= MOVE_FRAMES) {
            advance_showcase(rdram);
        } else {
            const gpr cursors[3] = {holder, matrix_cursor, vertex_cursor};
            const ShowcaseMove move = {MEM_W(SHOWCASE_STEP, SHOWCASE), MEM_BU(SHOWCASE_CRAFT, SHOWCASE)};
            draw_showcase_craft(rdram, ctx, cursors, &move, MEM_BU(SHOWCASE_MOVE, SHOWCASE));
            MEM_W(SHOWCASE_STEP, SHOWCASE) = (int32_t)((uint32_t)MEM_W(SHOWCASE_STEP, SHOWCASE) + 1);
        }
    }
    MEM_W(SHOWCASE_FRAME, SHOWCASE) = (int32_t)((uint32_t)MEM_W(SHOWCASE_FRAME, SHOWCASE) + 1);
    MEM_W(SHOWCASE_TOTAL_FRAMES, SHOWCASE) = (int32_t)((uint32_t)MEM_W(SHOWCASE_TOTAL_FRAMES, SHOWCASE) + 1);
    MEM_W(0, list_cursor) = MEM_W(0, holder);
    ctx->r29 = caller_stack;
}

void aero_draw_no_controller(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x20, LIST_SLOT = 0x1C, BLINK_PERIOD = 60, BLINK_SHOWN = 30 };
    const gpr list = ctx->r4;
    if (MEM_BU(0, BLINK_FRAME) < BLINK_SHOWN) {
        const gpr caller_stack = aero_guest_enter(ctx, FRAME);
        const gpr holder = ADD32(ctx->r29, LIST_SLOT);
        MEM_W(0, holder) = MEM_W(0, list);
        aero_guest_call(rdram, ctx, SET_TEXT_COLOR, 0xFF, 0, 0, 0xFF);
        aero_guest_call(rdram, ctx, SET_TEXT_POSITION, 32, 112, 0, 0);
        aero_guest_call(rdram, ctx, DRAW_TEXT, holder, NO_CONTROLLER, FONT_NOTICE, 0);
        MEM_W(0, list) = MEM_W(0, holder);
        ctx->r29 = caller_stack;
    }
    const uint8_t frame = (uint8_t)(MEM_BU(0, BLINK_FRAME) + 1);
    MEM_B(0, BLINK_FRAME) = frame == BLINK_PERIOD ? 0 : (int8_t)frame;
}

static void start_ending_race(uint8_t* rdram, int8_t mode) {
    const int32_t group = MEM_B(SETUP_COURSE_GROUP, RACE_SETUP);
    MEM_B(SETUP_MODE, RACE_SETUP) = mode;
    MEM_B(SETUP_FIELD_09, RACE_SETUP) = 1;
    MEM_B(SETUP_TRACK, RACE_SETUP) = group == 0 ? 3 : 4;
    MEM_H(SETUP_FIELD_02, RACE_SETUP) = 80;
    request_scene(rdram, SCENE_RACE);
}

static void run_ending_race(uint8_t* rdram, recomp_context* ctx, int8_t mode, gpr started) {
    enum { FRAME = 0x18 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    aero_guest_call(rdram, ctx, PAD_PRESSED, 0, 0, 0, 0);
    if (MEM_W(0, started) == 0) {
        MEM_W(0, started) = 1;
        start_ending_race(rdram, mode);
    } else if (fade_music(rdram, ctx, 1.0f)) {
        MEM_W(0, started) = 0;
        request_step(rdram, SEQUENCE_STEP_CREDITS);
    }
    ctx->r29 = caller_stack;
}

void aero_run_ending_race_a(uint8_t* rdram, recomp_context* ctx) {
    run_ending_race(rdram, ctx, MODE_ENDING_A, ENDING_A_STARTED);
}

void aero_run_ending_race_b(uint8_t* rdram, recomp_context* ctx) {
    run_ending_race(rdram, ctx, MODE_ENDING_B, ENDING_B_STARTED);
}

void aero_draw_ending_race_a(uint8_t* rdram, recomp_context* ctx) { (void)rdram; (void)ctx; }
void aero_draw_ending_race_b(uint8_t* rdram, recomp_context* ctx) { (void)rdram; (void)ctx; }

static int32_t player_standing(uint8_t* rdram, int32_t column) {
    const int32_t craft = MEM_B(SETUP_CRAFT, RACE_SETUP);
    for (int slot = 0; slot < STANDINGS_SLOTS; ++slot) {
        if (MEM_BU(slot, STANDINGS) == craft) return MEM_BU(column + slot, STANDINGS);
    }
    return -1;
}

void aero_player_championship_rank(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = player_standing(rdram, STANDINGS_RANKS);
}

void aero_player_championship_points(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = player_standing(rdram, STANDINGS_POINTS);
}

void aero_sprite_hook_1(uint8_t* rdram, recomp_context* ctx) { (void)rdram; (void)ctx; }
void aero_sprite_hook_2(uint8_t* rdram, recomp_context* ctx) { (void)rdram; (void)ctx; }

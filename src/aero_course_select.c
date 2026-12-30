#include "aero_course_record_layout.h"
#include "aero_craft_preview.h"
#include "aero_menu_carousel.h"
#include "aero_pak_access.h"
#include "aero_save_layout.h"

enum {
    REPAIR_ASKED = 0,
    REPAIR_ASKED_AGAIN = 1,
    REPAIR_DECLINED = 2,
    REPAIR_DONE = 3,
    REPAIR_FRAMES = 30,

    REPAIR_RECONNECTED_JP = 1,
    REPAIR_DONE_JP = 2,
};

enum {
    PART_MAP_LABEL,
    PART_HEADING,
    PART_BUTTON_HELP,
    PART_MOVE_STICK_HINT,
    PART_CAROUSEL_FRAME,
    PART_PICTURE_GRID,
    PART_LENGTH,
    PART_LAP_CHOICES,
    PART_LAP_COUNT,
    PART_LAP_PROMPT,
    PART_NAME,
    PART_PICTURE,
    PART_DECISION_PROMPT,
    PART_MARK_LABEL,
    PART_COUNT,
};

typedef struct { AeroRegional pixels, palette; } AeroImage;

static const AeroCarousel k_course_carousel = {
    SETUP_COURSE_PAIR, COURSES_UNLOCKED_PAIR, COURSE_CAROUSEL_COLUMNS_PAIR, COURSE_PIXELS_PAIR,
    COURSE_PALETTES_PAIR, COURSE_CAROUSEL_SLOTS_PAIR, COURSE_SCROLL_TICK_PAIR, COURSE_COUNT, 3, 6, 161,
    {23, 161, 193, 186},
};

static const AeroArrowPair k_course_arrows = {
    COURSE_LEFT_ARROW_EDGES_PAIR, COURSE_RIGHT_ARROW_EDGES_PAIR, COURSE_SCROLL_TICK_PAIR, 86, 141, 162,
};

static int current_course(uint8_t* rdram) {
    return MEM_BU(SETUP_COURSE, RACE_SETUP);
}

static gpr course_part(int part) {
    return ADD32(COURSE_SPRITES, part * SPRITE_SIZE);
}

static AeroSprite with_image(AeroSprite sprite, AeroImage image) {
    sprite.pixels = image.pixels;
    sprite.palette = image.palette;
    return sprite;
}

static void store_course_parts(uint8_t* rdram, int course) {
    static const AeroImage lengths[COURSE_COUNT] = {
        {IMAGE_LENGTH_CANYON_RUSH, PALETTE_LENGTH_CANYON_RUSH},
        {IMAGE_LENGTH_BIKINI_ISLAND, PALETTE_LENGTH_BIKINI_ISLAND},
        {IMAGE_LENGTH_CHINATOWN, PALETTE_LENGTH_CHINATOWN},
        {IMAGE_LENGTH_NEO_ARENA, PALETTE_LENGTH_NEO_ARENA},
        {IMAGE_LENGTH_CHINATOWN_JAM, PALETTE_LENGTH_CHINATOWN_JAM},
        {IMAGE_LENGTH_NEO_SPEED_WAY, PALETTE_LENGTH_NEO_SPEED_WAY},
    };
    static const AeroImage names[COURSE_COUNT] = {
        {IMAGE_NAME_CANYON_RUSH, PALETTE_NAME_CANYON_RUSH},
        {IMAGE_NAME_BIKINI_ISLAND, PALETTE_NAME_BIKINI_ISLAND},
        {IMAGE_NAME_CHINATOWN, PALETTE_NAME_CHINATOWN},
        {IMAGE_NAME_NEO_ARENA, PALETTE_NAME_NEO_ARENA},
        {IMAGE_NAME_CHINATOWN_JAM, PALETTE_NAME_CHINATOWN_JAM},
        {IMAGE_NAME_NEO_SPEED_WAY, PALETTE_NAME_NEO_SPEED_WAY},
    };
    static const AeroImage views[COURSE_COUNT] = {
        {IMAGE_VIEW_CANYON_RUSH, PALETTE_VIEW_CANYON_RUSH},
        {IMAGE_VIEW_BIKINI_ISLAND, PALETTE_VIEW_BIKINI_ISLAND},
        {IMAGE_VIEW_CHINATOWN, PALETTE_VIEW_CHINATOWN},
        {IMAGE_VIEW_NEO_ARENA, PALETTE_VIEW_NEO_ARENA},
        {IMAGE_VIEW_CHINATOWN_JAM, PALETTE_VIEW_CHINATOWN_JAM},
        {IMAGE_VIEW_NEO_SPEED_WAY, PALETTE_VIEW_NEO_SPEED_WAY},
    };
    static const AeroSprite maps[COURSE_COUNT] = {
        {112, 81, 112, 27, 175, 51, IMAGE_MAP_CANYON_RUSH, PALETTE_MAP_CANYON_RUSH},
        {112, 81, 112, 27, 175, 51, IMAGE_MAP_BIKINI_ISLAND, PALETTE_MAP_BIKINI_ISLAND},
        {64, 80, 32, 80, 180, 51, IMAGE_MAP_CHINATOWN, PALETTE_MAP_CHINATOWN},
        {112, 81, 112, 27, 175, 51, IMAGE_MAP_NEO_ARENA, PALETTE_MAP_NEO_ARENA},
        {64, 80, 32, 80, 180, 51, IMAGE_MAP_CHINATOWN_JAM, PALETTE_MAP_CHINATOWN_JAM},
        {64, 64, 32, 64, 186, 60, IMAGE_MAP_NEO_SPEED_WAY, PALETTE_MAP_NEO_SPEED_WAY},
    };
    const AeroSprite length = with_image((AeroSprite){64, 16, 64, 16, 241, 124, {0, 0}, {0, 0}}, lengths[course]);
    const AeroSprite name = with_image((AeroSprite){192, 9, 192, 9, 39, 205, {0, 0}, {0, 0}}, names[course]);
    const AeroSprite view =
        with_image((AeroSprite){112, 80, 112, 16, 175, 52, {0, 0}, {0, 0}}, views[course]);
    const int is_confirmed = GLOBAL_BU(COURSE_CONFIRMED) != 0;
    aero_store_sprite(rdram, course_part(PART_LENGTH), &length);
    aero_store_sprite(rdram, course_part(PART_NAME), &name);
    aero_store_sprite(rdram, course_part(PART_PICTURE), is_confirmed ? &maps[course] : &view);
}

static void store_lap_count(uint8_t* rdram, int course) {
    enum { LAPS_3, LAPS_2, LAPS_5, LAP_COUNTS };
    static const AeroImage counts[LAP_COUNTS] = {
        [LAPS_3] = {IMAGE_LAP_COUNT_3, PALETTE_LAP_COUNT_3},
        [LAPS_2] = {IMAGE_LAP_COUNT_2, PALETTE_LAP_COUNT_2},
        [LAPS_5] = {IMAGE_LAP_COUNT_5, PALETTE_LAP_COUNT_5},
    };
    static const uint8_t course_laps[COURSE_COUNT] = {LAPS_3, LAPS_3, LAPS_3, LAPS_2, LAPS_2, LAPS_5};
    const AeroImage image = course < COURSE_COUNT ? counts[course_laps[course]] : (AeroImage){{0, 0}, {0, 0}};
    const int16_t x = GLOBAL_W(MENU_MODE) == MENU_MODE_TIME_ATTACK ? 221 : 249;
    const AeroSprite sprite = with_image((AeroSprite){16, 17, 16, 17, x, 160, {0, 0}, {0, 0}}, image);
    aero_store_sprite(rdram, course_part(PART_LAP_COUNT), &sprite);
}

static void store_course_layout(uint8_t* rdram) {
    static const struct { int part; AeroSprite sprite; } fixed[] = {
        {PART_MAP_LABEL, {64, 19, 57, 19, 83, 49, IMAGE_COURSE_MAP_LABEL, PALETTE_COURSE_MAP_LABEL}},
        {PART_HEADING, {96, 32, 48, 32, 25, 88, IMAGE_COURSE_SELECT_HEADING, PALETTE_COURSE_SELECT_HEADING}},
        {PART_BUTTON_HELP, {96, 14, 96, 14, 23, 121, IMAGE_BUTTON_HELP, PALETTE_BUTTON_HELP}},
        {PART_MOVE_STICK_HINT, {64, 13, 52, 13, 24, 144, IMAGE_MOVE_STICK_HINT, PALETTE_MOVE_STICK_HINT}},
        {PART_CAROUSEL_FRAME, {128, 50, 64, 50, 72, 143, IMAGE_CAROUSEL_FRAME, PALETTE_CAROUSEL_FRAME}},
        {PART_PICTURE_GRID, {176, 88, 176, 22, 127, 49, IMAGE_COURSE_PICTURE_GRID, PALETTE_COURSE_PICTURE_GRID}},
        {PART_LAP_CHOICES, {80, 32, 80, 32, 217, 147, IMAGE_LAP_CHOICES, PALETTE_LAP_CHOICES}},
        {PART_DECISION_PROMPT, {80, 24, 80, 24, 25, 160, IMAGE_DECISION_PROMPT, PALETTE_DECISION_PROMPT}},
        {PART_MARK_LABEL, {64, 6, 64, 6, 26, 187, IMAGE_COURSE_MARK_LABEL, PALETTE_COURSE_MARK_LABEL}},
    };
    static const AeroImage prompts[] = {
        {IMAGE_LAP_SELECT_PROMPT, PALETTE_LAP_SELECT_PROMPT},
        {IMAGE_LAP_DECISION_PROMPT, PALETTE_LAP_DECISION_PROMPT},
    };
    const int course = current_course(rdram);
    const int is_confirmed = GLOBAL_BU(COURSE_SELECT_CHOICE_CONFIRMED) != 0;
    const AeroSprite lap_prompt =
        with_image((AeroSprite){48, 46, 48, 46, 196, 147, {0, 0}, {0, 0}}, prompts[is_confirmed]);
    for (size_t i = 0; i < sizeof(fixed) / sizeof(fixed[0]); ++i) {
        aero_store_sprite(rdram, course_part(fixed[i].part), &fixed[i].sprite);
    }
    aero_store_sprite(rdram, course_part(PART_LAP_PROMPT), &lap_prompt);
    store_lap_count(rdram, course);
    if (course < COURSE_COUNT) store_course_parts(rdram, course);
}

void aero_layout_course_select(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    store_course_layout(rdram);
}

static void stop_scrolling(uint8_t* rdram) {
    GLOBAL_B(SCROLL_DIRECTION_2) = 0;
    GLOBAL_B(COURSE_SELECT_SCROLL_DIRECTION) = 0;
}

static void repair_saved_courses(uint8_t* rdram) {
    enum { KEPT_BESIDE_COURSES = 0x03, COURSES_BYTE_SHIFT = 2, KEPT_BESIDE_COUNT = 0xFC7F, COUNT_HALF_SHIFT = 7 };
    const uint32_t record = (uint32_t)GLOBAL_W(UNLOCKED_COURSES);
    const uint32_t count = record >> COURSE_UNLOCK_COUNT_SHIFT & COURSE_UNLOCK_COUNT_MASK;
    if ((record >> COURSE_UNLOCK_SHIFT & STARTING_COURSES) == STARTING_COURSES && count >= STARTING_COURSE_COUNT &&
        count <= UNLOCKABLE_COURSE_COUNT) {
        return;
    }
    aero_repair_save_byte(rdram, UNLOCKED_COURSES, KEPT_BESIDE_COURSES, STARTING_COURSES << COURSES_BYTE_SHIFT);
    aero_repair_save_half(rdram, UNLOCKED_COURSES, KEPT_BESIDE_COUNT, STARTING_COURSE_COUNT << COUNT_HALF_SHIFT);
    GLOBAL_B(NEW_UNLOCKS) = (int8_t)(GLOBAL_BU(NEW_UNLOCKS) + 1);
}

static void init_course_select(uint8_t* rdram) {
    GLOBAL_B(PAK_RECORDS_SHOWN) = 0;
    GLOBAL_B(CHOICE_TICK) = 0;
    stop_scrolling(rdram);
    aero_store_color(rdram, MENU_FADE_COLOR, 0x000000FFu);
    aero_store_color(rdram, DIM_COLOR, 0x00000096u);
    aero_store_rect(rdram, MENU_SCREEN_RECT, (AeroRect){0, 0, 319, 239});
    repair_saved_courses(rdram);
    for (int i = 0; i < COURSE_COUNT; ++i) MEM_B(i, COURSE_SELECT_CAROUSEL_SLOTS) = 0;
    aero_load_unlocked(rdram, UNLOCKED_COURSES, COURSE_UNLOCK_SHIFT, COURSES_UNLOCKED, COURSE_COUNT);
}

void aero_init_course_select(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    init_course_select(rdram);
}

static void read_buttons(uint8_t* rdram, gpr pressed_buttons) {
    const uint16_t pressed = POINTEE_HU(pressed_buttons);
    if (pressed & MENU_ACCEPT_BUTTONS) GLOBAL_B(ACCEPT_PRESSED) = 1;
    else if (pressed & MENU_BUTTON_B) GLOBAL_B(COURSE_SELECT_CANCEL_PRESSED) = 1;
}

static void clear_buttons(uint8_t* rdram) {
    GLOBAL_B(COURSE_SELECT_CANCEL_PRESSED) = 0;
    GLOBAL_B(ACCEPT_PRESSED) = 0;
}

static void step_course(uint8_t* rdram, recomp_context* ctx, int player) {
    const gpr last_direction = player == 0 ? MENU_LAST_DIRECTION : MENU_LAST_DIRECTION_2;
    const gpr direction = player == 0 ? MENU_DIRECTION : MENU_DIRECTION_2;
    const int step = POINTEE_B(direction);
    if (GLOBAL_BU(COURSE_CAROUSEL_LOCKED) != 0 || POINTEE_B(last_direction) == step || !aero_is_step(step)) return;
    aero_step_selection(rdram, ADD32(RACE_SETUP, SETUP_COURSE), COURSES_UNLOCKED, COURSE_COUNT, step);
    GLOBAL_B(FREE_LAPS_CHOSEN) = 0;
    MEM_B(SETUP_ENDLESS_LAPS, RACE_SETUP) = 0;
    aero_play_player_sound(rdram, ctx, SOUND_MOVE, player);
    POINTEE_B(player == 0 ? COURSE_SELECT_SCROLL_DIRECTION : SCROLL_DIRECTION_2) = POINTEE_B(direction);
}

void aero_read_course_input(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x18 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    clear_buttons(rdram);
    step_course(rdram, ctx, 0);
    if (GLOBAL_W(MENU_MODE) == MENU_MODE_VERSUS) {
        step_course(rdram, ctx, 1);
        read_buttons(rdram, MENU_PRESSED_2);
    }
    read_buttons(rdram, MENU_PRESSED);
    ctx->r29 = caller_stack;
}

static void choose_laps(uint8_t* rdram, recomp_context* ctx) {
    const int step = GLOBAL_B(MENU_DIRECTION);
    if (GLOBAL_BU(COURSE_SELECT_CHOICE_CONFIRMED) != 0 || GLOBAL_B(MENU_LAST_DIRECTION) == step || !aero_is_step(step))
        return;
    const int free_laps = step == STEP_NEXT;
    if (GLOBAL_BU(FREE_LAPS_CHOSEN) == !free_laps) {
        GLOBAL_B(CHOICE_TICK) = 0;
        GLOBAL_B(FREE_LAPS_CHOSEN) = (int8_t)free_laps;
        MEM_B(SETUP_ENDLESS_LAPS, RACE_SETUP) = (int8_t)free_laps;
        MEM_B(SETUP_GHOST_SOURCE, RACE_SETUP) = 0;
        aero_play_menu_sound(rdram, ctx, SOUND_MOVE);
    }
    GLOBAL_B(COURSE_SELECT_SCROLL_DIRECTION) = GLOBAL_B(MENU_DIRECTION);
}

void aero_read_lap_choice_input(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x18 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    clear_buttons(rdram);
    choose_laps(rdram, ctx);
    read_buttons(rdram, MENU_PRESSED);
    ctx->r29 = caller_stack;
}

static int is_pak_damaged(uint8_t* rdram) {
    return GLOBAL_BU(PAK_CHECKED) != 0 && GLOBAL_HU(GHOST_PAK_ERROR) == PAK_DAMAGED;
}

void aero_read_pak_check_input(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    clear_buttons(rdram);
    if (!is_pak_damaged(rdram)) read_buttons(rdram, MENU_PRESSED);
}

void aero_draw_course_ring(uint8_t* rdram, recomp_context* ctx) {
    enum { PULSE_FRAMES = 30, GREEN_STEP = 6, BLUE_STEP = 9, FULL_GREEN = 0x5A, FULL_BLUE = 0x87 };
    const gpr color = COURSE_SELECT_RING_COLOR;
    const int tick = GLOBAL_BU(COURSE_SELECT_RING_TICK);
    if (tick < PULSE_FRAMES && tick % 2 == 0) {
        MEM_B(MENU_COLOR_GREEN, color) = (int8_t)(MEM_BU(MENU_COLOR_GREEN, color) - GREEN_STEP);
        MEM_B(MENU_COLOR_BLUE, color) = (int8_t)(MEM_BU(MENU_COLOR_BLUE, color) - BLUE_STEP);
    }
    aero_advance_tick(rdram, COURSE_SELECT_RING_TICK, PULSE_FRAMES);
    if (tick + 1 == PULSE_FRAMES) {
        MEM_B(MENU_COLOR_GREEN, color) = FULL_GREEN;
        MEM_B(MENU_COLOR_BLUE, color) = (int8_t)FULL_BLUE;
    }
    uint8_t shown[MENU_COLOR_SIZE];
    for (int i = 0; i < MENU_COLOR_SIZE; ++i) shown[i] = MEM_BU(i, color);
    aero_draw_turbine_ring(rdram, ctx->r4, shown, 179, 45, 102);
}

static int course_scroll_direction(uint8_t* rdram) {
    const int direction = GLOBAL_B(COURSE_SELECT_SCROLL_DIRECTION);
    const int direction_2 = GLOBAL_B(SCROLL_DIRECTION_2);
    if (direction == STEP_PREVIOUS || direction_2 == STEP_PREVIOUS) return STEP_PREVIOUS;
    return direction == STEP_NEXT || direction_2 == STEP_NEXT ? STEP_NEXT : 0;
}

void aero_draw_course_carousel(uint8_t* rdram, recomp_context* ctx) {
    aero_draw_carousel(rdram, ctx, &k_course_carousel, ctx->r4, GLOBAL_BU(COURSE_CAROUSEL_LOCKED) != 0);
}

void aero_scroll_course_carousel(uint8_t* rdram, recomp_context* ctx) {
    aero_draw_scrolling_carousel(rdram, ctx, &k_course_carousel, ctx->r4, course_scroll_direction(rdram));
}

static void draw_course_part(uint8_t* rdram, recomp_context* ctx, uint32_t draw, gpr holder, int part) {
    aero_menu_call(rdram, ctx, draw, holder, course_part(part), ctx->r6);
}

void aero_draw_lap_choice(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x40, RECORD = 0x28, BLINK_PERIOD = 4, BLINK_LENGTH = 30 };
    static const AeroSprite choices[] = {
        {32, 21, 32, 21, 219, 158, IMAGE_LIMITED_LAPS_LIT, PALETTE_LIMITED_LAPS_LIT},
        {32, 21, 32, 21, 263, 158, IMAGE_FREE_LAPS_LIT, PALETTE_FREE_LAPS_LIT},
    };
    static const AeroRect dimmed[] = {{263, 158, 295, 179}, {219, 158, 251, 179}};
    static const AeroRect both = {219, 158, 295, 179};
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, ctx->r4, FRAME);
    const gpr record = ADD32(ctx->r29, RECORD);
    draw_course_part(rdram, ctx, AERO_ENTRY(aero_draw_menu_sprite), frame.holder, PART_LAP_CHOICES);

    const int32_t phase = GLOBAL_W(MENU_PHASE);
    if (phase == MENU_PHASE_TRIAL_CHOICE || phase == MENU_PHASE_PAK_CHECK) {
        const int choice = GLOBAL_BU(FREE_LAPS_CHOSEN);
        if (choice <= 1) {
            aero_store_sprite(rdram, record, &choices[choice]);
            aero_store_rect(rdram, DIM_RECT, dimmed[choice]);
        }
    } else {
        aero_store_rect(rdram, DIM_RECT, both);
    }
    if (phase == MENU_PHASE_TRIAL_CHOICE) {
        if (GLOBAL_BU(CHOICE_TICK) % BLINK_PERIOD < BLINK_PERIOD / 2) {
            aero_menu_call(rdram, ctx, AERO_ENTRY(aero_draw_menu_sprite), frame.holder, record, ctx->r6);
        }
        const int tick = GLOBAL_BU(CHOICE_TICK);
        if (tick < BLINK_LENGTH) GLOBAL_B(CHOICE_TICK) = (int8_t)(tick + 1);
        else aero_menu_call(rdram, ctx, AERO_ENTRY(aero_draw_menu_sprite), frame.holder, record, ctx->r6);
    }
    draw_course_part(rdram, ctx, AERO_ENTRY(aero_draw_blended_sprite), frame.holder, PART_LAP_COUNT);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_fill_rect), frame.holder, DIM_COLOR, DIM_RECT);
    aero_close_list(rdram, ctx, frame);
}

void aero_draw_course_laps(uint8_t* rdram, recomp_context* ctx) {
    static const AeroSprite panel = {80, 21, 80, 21, 217, 158, IMAGE_LAP_COUNT_PANEL, PALETTE_LAP_COUNT_PANEL};
    const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, 0);
    draw_course_part(rdram, ctx, AERO_ENTRY(aero_draw_menu_sprite), frame.holder, PART_LAP_CHOICES);
    aero_draw_sprite(rdram, ctx, AERO_ENTRY(aero_draw_menu_sprite), frame.holder, &panel);
    draw_course_part(rdram, ctx, AERO_ENTRY(aero_draw_blended_sprite), frame.holder, PART_LAP_COUNT);
    aero_close_list(rdram, ctx, frame);
}

void aero_draw_course_arrows(uint8_t* rdram, recomp_context* ctx) {
    const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, 0);
    if (GLOBAL_W(MENU_PHASE) == MENU_PHASE_COURSE) {
        const int direction = course_scroll_direction(rdram);
        if (direction != 0 && aero_bounce_arrows(rdram, &k_course_arrows, direction)) stop_scrolling(rdram);
    }
    AeroDisplayList list = aero_begin_arrows(rdram, ctx, frame.holder);
    aero_draw_arrow_pair(&list, &k_course_arrows);
    POINTEE_W(frame.holder) = (int32_t)list.cursor;
    aero_close_list(rdram, ctx, frame);
}

void aero_draw_course_view_shade(uint8_t* rdram, recomp_context* ctx) {
    enum { WIDTH = 16, HEIGHT = 48 };
    const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, 0);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_begin_black_intensity_tile), frame.holder, ctx->r5, ctx->r6);
    AeroDisplayList list = {rdram, POINTEE_W(frame.holder)};
    aero_gfx_texture(&list, &(AeroTexture){TEXTURE_INTENSITY, 8, AERO_ASSET_ADDRESS(IMAGE_COURSE_VIEW_SHADE),
                                           TEXTURE_REPEATED_ACROSS, WIDTH, 0, 0, WIDTH - 1, HEIGHT - 1});
    aero_gfx_texture_rectangle(&list, 178, 45, 295, 93, 0, ONE_TEXEL_STEP);
    aero_gfx_texture_rectangle(&list, 178, 107, 295, 155, TEXTURE_DOWN(HEIGHT - 1),
                               MIRRORED_DOWN_TEXEL_STEP);
    aero_gfx_pipe_sync(&list);
    POINTEE_W(frame.holder) = (int32_t)list.cursor;
    aero_close_list(rdram, ctx, frame);
}

void aero_draw_course_shade(uint8_t* rdram, recomp_context* ctx) {
    aero_draw_intensity_image(rdram, ctx, ctx->r4, (AeroRegional)IMAGE_FADING_SHADE, 96, 42, TEXTURE_CLAMPED,
                              (AeroRect){23, 144, 119, 186});
}

static void check_pak(uint8_t* rdram, recomp_context* ctx) {
    enum { WAIT_FRAMES = 30, CREATE_WAIT_FRAMES = 60 };
    if (GLOBAL_BU(PAK_REQUESTED) != 0) {
        GLOBAL_B(PAK_REQUESTED) =
            (int8_t)aero_menu_query(rdram, ctx, AERO_ENTRY(aero_step_ghost_pak), 0, PAK_CHECKED, ctx->r6);
        return;
    }
    const uint8_t tick = (uint8_t)(GLOBAL_BU(PAK_WAIT_TICK) + 1);
    GLOBAL_B(PAK_WAIT_TICK) = (int8_t)tick;
    if (tick == (GLOBAL_BU(GHOST_PAK_STATE) == PAK_STATE_CREATE_NOTE ? CREATE_WAIT_FRAMES : WAIT_FRAMES)) {
        GLOBAL_B(PAK_REQUESTED) = 1;
        GLOBAL_B(PAK_WAIT_TICK) = 0;
    }
}

static void read_pak(uint8_t* rdram, recomp_context* ctx) {
    if (GLOBAL_BU(PAK_REQUESTED) == 0) {
        GLOBAL_B(PAK_REQUESTED) = 1;
        GLOBAL_B(GHOST_PAK_STATE) = PAK_STATE_OPEN;
        return;
    }
    GLOBAL_H(GHOST_PAK_ERROR) =
        (int16_t)aero_menu_query(rdram, ctx, AERO_ENTRY(aero_check_ghost_pak), 0, ctx->r5, ctx->r6);
    if (GLOBAL_HU(GHOST_PAK_ERROR) != 0) {
        GLOBAL_B(PAK_CHECKED) = 1;
        GLOBAL_B(PAK_HEADERS_READ) = 0;
    }
    GLOBAL_B(PAK_REQUESTED) = 0;
    GLOBAL_B(PAK_RELOAD) = 0;
}

static void read_input(uint8_t* rdram, recomp_context* ctx) {
    const int32_t phase = GLOBAL_W(MENU_PHASE);
    if (phase == MENU_PHASE_COURSE) {
        aero_read_course_input(rdram, ctx);
    } else if (phase == MENU_PHASE_TRIAL_CHOICE) {
        aero_read_lap_choice_input(rdram, ctx);
    } else if (phase == MENU_PHASE_PAK_CHECK) {
        aero_read_pak_check_input(rdram, ctx);
        if (GLOBAL_HU(GHOST_PAK_ERROR) != 0) return;
        if (GLOBAL_BU(PAK_HEADERS_READ) == 0) check_pak(rdram, ctx);
        else if (GLOBAL_BU(PAK_RELOAD) != 0) read_pak(rdram, ctx);
    }
}

static void draw_part(uint8_t* rdram, recomp_context* ctx, recomp_func_t* part, gpr holder) {
    ctx->r4 = holder;
    part(rdram, ctx);
}

static int is_past_course(uint8_t* rdram) {
    const int32_t phase = GLOBAL_W(MENU_PHASE);
    return phase == MENU_PHASE_TRIAL_CHOICE || phase == MENU_PHASE_PAK_CHECK;
}

static void draw_course_prompts(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    if (GLOBAL_BU(COURSE_CONFIRMED) == 0) {
        draw_part(rdram, ctx, aero_draw_course_arrows, holder);
    } else if (is_past_course(rdram) || aero_blink_shown(rdram, COURSE_SELECT_PROMPT_TICK)) {
        draw_course_part(rdram, ctx, AERO_ENTRY(aero_draw_blended_sprite), holder, PART_DECISION_PROMPT);
    }
    if (is_past_course(rdram)) {
        const int is_held = GLOBAL_BU(COURSE_SELECT_CHOICE_CONFIRMED) != 0 &&
                            GLOBAL_W(MENU_PHASE) == MENU_PHASE_PAK_CHECK;
        if (is_held || aero_blink_shown(rdram, COURSE_SELECT_PROMPT_TICK)) {
            draw_course_part(rdram, ctx, AERO_ENTRY(aero_draw_blended_sprite), holder, PART_LAP_PROMPT);
        }
    }
    if (GLOBAL_BU(COURSE_SELECT_SCREEN_SHOWN) != 0 && GLOBAL_BU(SCREEN_FINISHED) == 0) {
        draw_course_part(rdram, ctx, AERO_ENTRY(aero_draw_blended_sprite), holder, PART_NAME);
    }
}

static void draw_course_screen(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    draw_course_part(rdram, ctx, AERO_ENTRY(aero_draw_palette_tile), holder, PART_MAP_LABEL);
    draw_course_part(rdram, ctx, AERO_ENTRY(aero_draw_background), holder, PART_HEADING);
    draw_course_part(rdram, ctx, AERO_ENTRY(aero_draw_background), holder, PART_BUTTON_HELP);
    draw_part(rdram, ctx, aero_draw_course_ring, holder);
    draw_part(rdram, ctx, aero_draw_course_view_shade, holder);
    draw_course_part(rdram, ctx,
                     GLOBAL_BU(COURSE_CONFIRMED) != 0 ? AERO_ENTRY(aero_draw_blended_sprite)
                                                      : AERO_ENTRY(aero_draw_background),
                     holder, PART_PICTURE);
    draw_course_part(rdram, ctx, AERO_ENTRY(aero_draw_blended_sprite), holder, PART_PICTURE_GRID);
    if (GLOBAL_BU(COURSE_CONFIRMED) != 0)
        draw_course_part(rdram, ctx, AERO_ENTRY(aero_draw_menu_sprite), holder, PART_LENGTH);

    const int is_scrolling = GLOBAL_B(COURSE_SELECT_SCROLL_DIRECTION) != 0 || GLOBAL_B(SCROLL_DIRECTION_2) != 0;
    if (is_scrolling && GLOBAL_BU(COURSE_CAROUSEL_LOCKED) == 0)
        draw_part(rdram, ctx, aero_scroll_course_carousel, holder);
    else draw_part(rdram, ctx, aero_draw_course_carousel, holder);
    draw_course_part(rdram, ctx, AERO_ENTRY(aero_draw_blended_sprite), holder, PART_CAROUSEL_FRAME);
    draw_part(rdram, ctx, aero_draw_course_shade, holder);
    draw_course_part(rdram, ctx, AERO_ENTRY(aero_draw_palette_tile), holder, PART_MOVE_STICK_HINT);
    draw_course_part(rdram, ctx, AERO_ENTRY(aero_draw_menu_sprite), holder, PART_MARK_LABEL);
    draw_course_prompts(rdram, ctx, holder);
}

static void set_repair_stage(uint8_t* rdram, recomp_context* ctx, int stage) {
    GLOBAL_B(COURSE_SELECT_REPAIR_STAGE) = (int8_t)stage;
    aero_play_menu_sound(rdram, ctx, SOUND_ACCEPT);
}

static int is_repair_over(uint8_t* rdram, int frames) {
    const uint8_t tick = (uint8_t)(GLOBAL_BU(REPAIR_TICK) + 1);
    GLOBAL_B(REPAIR_TICK) = (int8_t)tick;
    return tick == frames;
}

static void restart_pak_check(uint8_t* rdram) {
    GLOBAL_B(PAK_HEADERS_READ) = 0;
    GLOBAL_B(GHOST_PAK_STATE) = PAK_STATE_OPEN;
    GLOBAL_H(GHOST_PAK_ERROR) = 0;
    GLOBAL_B(PAK_REQUESTED) = 0;
    GLOBAL_B(COURSE_SELECT_REPAIR_STAGE) = REPAIR_ASKED;
    GLOBAL_B(REPAIR_TICK) = 0;
}

static void ask_pak_repair_us(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    aero_menu_call(rdram, ctx, AERO_ENTRY_US(aero_draw_pak_prompt), holder, GLOBAL_BU(COURSE_SELECT_REPAIR_STAGE),
                   ctx->r6);
    const int stage = GLOBAL_BU(COURSE_SELECT_REPAIR_STAGE);
    if (stage == REPAIR_DECLINED) {
        if (!is_repair_over(rdram, REPAIR_FRAMES)) return;
        GLOBAL_B(PAK_HEADERS_READ) = 0;
        GLOBAL_B(GHOST_PAK_STATE) = PAK_STATE_OPEN;
        GLOBAL_B(PAK_REQUESTED) = 0;
        GLOBAL_B(SCREEN_FINISHED) = 1;
        GLOBAL_B(REPAIR_TICK) = 0;
    } else if (stage == REPAIR_DONE) {
        if (is_repair_over(rdram, REPAIR_FRAMES)) restart_pak_check(rdram);
    } else if (stage <= REPAIR_ASKED_AGAIN) {
        const uint16_t pressed = GLOBAL_HU(MENU_PRESSED);
        const int is_first = stage == REPAIR_ASKED;
        if (pressed & MENU_BUTTON_A) {
            if (!is_first) aero_menu_call(rdram, ctx, AERO_ENTRY(aero_repair_save_pak), ctx->r4, ctx->r5, ctx->r6);
            set_repair_stage(rdram, ctx, is_first ? REPAIR_DECLINED : REPAIR_DONE);
        } else if (pressed & MENU_BUTTON_B) {
            set_repair_stage(rdram, ctx, is_first ? REPAIR_ASKED_AGAIN : REPAIR_DECLINED);
        }
    }
}

static void ask_pak_repair_jp(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    enum { ERROR_LOW_BYTE = 1 };
    const int stage = GLOBAL_BU(COURSE_SELECT_REPAIR_STAGE);
    if (stage == REPAIR_ASKED) {
        aero_menu_call(rdram, ctx, AERO_ENTRY(aero_draw_pak_error), holder, MEM_BU(ERROR_LOW_BYTE, GHOST_PAK_ERROR), 1);
        const uint16_t pressed = GLOBAL_HU(MENU_PRESSED);
        if (pressed & MENU_BUTTON_A) {
            set_repair_stage(rdram, ctx, REPAIR_RECONNECTED_JP);
        } else if (pressed & MENU_BUTTON_B) {
            aero_menu_call(rdram, ctx, AERO_ENTRY(aero_repair_save_pak), ctx->r4, ctx->r5, ctx->r6);
            set_repair_stage(rdram, ctx, REPAIR_DONE_JP);
        }
    } else if (stage <= REPAIR_DONE_JP &&
               is_repair_over(rdram, stage == REPAIR_RECONNECTED_JP ? REPAIR_FRAMES / 2 : REPAIR_FRAMES)) {
        restart_pak_check(rdram);
    }
}

static void draw_pak_status(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    enum { ERROR_DELAY = 6, CREATE_SHOWN_FROM = 5, CREATE_SHOWN_UNTIL = 60 };
    const int result = GLOBAL_HU(GHOST_PAK_ERROR);
    if (is_pak_damaged(rdram)) {
        if (aero_japan) ask_pak_repair_jp(rdram, ctx, holder);
        else ask_pak_repair_us(rdram, ctx, holder);
    } else if (result != 0) {
        if (GLOBAL_BU(PAK_ERROR_TICK) >= ERROR_DELAY) {
            aero_menu_call(rdram, ctx, AERO_ENTRY(aero_draw_pak_error), holder, (uint8_t)result, 0);
        }
    } else if (GLOBAL_BU(PAK_HEADERS_READ) == 0) {
        const int state = GLOBAL_BU(GHOST_PAK_STATE);
        const int tick = GLOBAL_BU(PAK_WAIT_TICK);
        const int is_create_shown = tick >= CREATE_SHOWN_FROM && tick < CREATE_SHOWN_UNTIL;
        if (state != PAK_STATE_IDLE && (state != PAK_STATE_CREATE_NOTE || is_create_shown)) {
            aero_menu_call(rdram, ctx, AERO_ENTRY(aero_draw_pak_notice), holder, state, ctx->r6);
        }
    }
}

static void confirm_course(uint8_t* rdram) {
    GLOBAL_B(COURSE_CONFIRMED) = 1;
    GLOBAL_B(COURSE_CAROUSEL_LOCKED) = 1;
    stop_scrolling(rdram);
}

static void reopen_course(uint8_t* rdram) {
    GLOBAL_B(COURSE_CONFIRMED) = 0;
    GLOBAL_B(COURSE_CAROUSEL_LOCKED) = 0;
}

static void answer_course(uint8_t* rdram, recomp_context* ctx, int has_lap_choice) {
    const int is_confirmed = GLOBAL_BU(COURSE_CONFIRMED) != 0;
    if (GLOBAL_BU(ACCEPT_PRESSED) != 0) {
        if (!is_confirmed) {
            confirm_course(rdram);
        } else if (has_lap_choice) {
            GLOBAL_B(COURSE_SELECT_CHOICE_CONFIRMED) = 0;
            GLOBAL_W(MENU_PHASE) = MENU_PHASE_TRIAL_CHOICE;
        } else {
            GLOBAL_B(SCREEN_FINISHED) = 1;
        }
        aero_play_menu_sound(rdram, ctx, SOUND_ACCEPT);
    } else if (GLOBAL_BU(COURSE_SELECT_CANCEL_PRESSED) != 0) {
        if (is_confirmed) reopen_course(rdram);
        else GLOBAL_B(MENU_LEAVING) = 1;
        aero_play_menu_sound(rdram, ctx, SOUND_CANCEL);
    }
}

static void answer_lap_choice(uint8_t* rdram, recomp_context* ctx) {
    const int is_confirmed = GLOBAL_BU(COURSE_SELECT_CHOICE_CONFIRMED) != 0;
    if (GLOBAL_BU(ACCEPT_PRESSED) != 0) {
        if (!is_confirmed) GLOBAL_B(COURSE_SELECT_CHOICE_CONFIRMED) = 1;
        else if (GLOBAL_BU(FREE_LAPS_CHOSEN) == 0) GLOBAL_W(MENU_PHASE) = MENU_PHASE_PAK_CHECK;
        else GLOBAL_B(SCREEN_FINISHED) = 1;
        aero_play_menu_sound(rdram, ctx, SOUND_ACCEPT);
    } else if (GLOBAL_BU(COURSE_SELECT_CANCEL_PRESSED) != 0) {
        if (is_confirmed) {
            GLOBAL_B(COURSE_SELECT_CHOICE_CONFIRMED) = 0;
        } else {
            reopen_course(rdram);
            GLOBAL_W(MENU_PHASE) = MENU_PHASE_COURSE;
            stop_scrolling(rdram);
        }
        GLOBAL_B(CHOICE_TICK) = 0;
        aero_play_menu_sound(rdram, ctx, SOUND_CANCEL);
    }
}

static void finish_pak_check(uint8_t* rdram) {
    enum { ERROR_FRAMES = 75 };
    if (GLOBAL_HU(GHOST_PAK_ERROR) == 0) {
        if (GLOBAL_BU(GHOST_PAK_STATE) == PAK_STATE_IDLE) GLOBAL_B(SCREEN_FINISHED) = 1;
    } else if (!is_pak_damaged(rdram)) {
        const uint8_t tick = (uint8_t)(GLOBAL_BU(PAK_ERROR_TICK) + 1);
        GLOBAL_B(PAK_ERROR_TICK) = (int8_t)tick;
        if (tick == ERROR_FRAMES) GLOBAL_B(SCREEN_FINISHED) = 1;
    }
}

static void run_lap_choice(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    draw_part(rdram, ctx, aero_draw_lap_choice, holder);
    if (GLOBAL_W(MENU_PHASE) == MENU_PHASE_PAK_CHECK) draw_pak_status(rdram, ctx, holder);
    if (GLOBAL_BU(SCREEN_FINISHED) != 0) return;
    const int32_t phase = GLOBAL_W(MENU_PHASE);
    if (phase == MENU_PHASE_COURSE) answer_course(rdram, ctx, 1);
    else if (phase == MENU_PHASE_TRIAL_CHOICE) answer_lap_choice(rdram, ctx);
    else if (phase == MENU_PHASE_PAK_CHECK) finish_pak_check(rdram);
}

static void reset_course_screen(uint8_t* rdram, int next_phase) {
    GLOBAL_W(MENU_PHASE) = next_phase;
    GLOBAL_B(UNREAD_COURSE_SELECT_FLAG) = 0;
    GLOBAL_B(SCREEN_FINISHED) = 0;
    GLOBAL_B(COURSE_SELECT_SCREEN_SHOWN) = 0;
    GLOBAL_B(PAK_RELOAD) = 1;
    GLOBAL_B(INIT_PENDING) = 1;
    GLOBAL_B(COURSE_SELECT_CHOICE_CONFIRMED) = 0;
}

static void go_to_ghost_select(uint8_t* rdram, recomp_context* ctx) {
    reset_course_screen(rdram, MENU_PHASE_GHOST);
    GLOBAL_B(PAK_ERROR_TICK) = 0;
    GLOBAL_B(PAK_REQUESTED) = 0;
    if (!aero_japan) GLOBAL_B(COURSE_SELECT_REPAIR_STAGE) = REPAIR_ASKED;
    if (GLOBAL_HU(GHOST_PAK_ERROR) != 0) {
        aero_menu_call(rdram, ctx, AERO_ENTRY(aero_reset_ghost_headers), ctx->r4, ctx->r5, ctx->r6);
        GLOBAL_B(PAK_HEADERS_READ) = 0;
    }
    GLOBAL_B(PAK_CHECKED) = 0;
}

static void go_to_launch(uint8_t* rdram) {
    reset_course_screen(rdram, MENU_PHASE_LAUNCH);
    reopen_course(rdram);
    GLOBAL_B(PAK_CHECKED) = 0;
}

static void fade_course_screen(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    if (GLOBAL_BU(COURSE_SELECT_SCREEN_SHOWN) == 0) {
        GLOBAL_B(COURSE_SELECT_SCREEN_SHOWN) = (int8_t)aero_fade_screen(rdram, ctx, 0.2f, 1);
        draw_part(rdram, ctx, aero_cover_craft_select, holder);
    }
    if (GLOBAL_BU(MENU_LEAVING) != 0) {
        if (aero_fade_screen(rdram, ctx, 0.2f, 0) != 0) {
            reset_course_screen(rdram, MENU_PHASE_CRAFT);
            reopen_course(rdram);
        }
        draw_part(rdram, ctx, aero_cover_craft_select, holder);
    }
    if (GLOBAL_BU(SCREEN_FINISHED) != 0) {
        const int picks_ghost = GLOBAL_W(MENU_MODE) == MENU_MODE_TIME_ATTACK && GLOBAL_BU(FREE_LAPS_CHOSEN) == 0;
        if (aero_fade_screen(rdram, ctx, picks_ghost ? 0.2f : 0.6f, 0) != 0) {
            if (picks_ghost) go_to_ghost_select(rdram, ctx);
            else go_to_launch(rdram);
        }
        draw_part(rdram, ctx, aero_cover_craft_select, holder);
    }
}

void aero_run_course_select(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x38 };
    const AeroPreviewPools pools = aero_open_preview(rdram, ctx, FRAME);
    const gpr holder = pools.holders[POOL_DISPLAY];
    store_course_layout(rdram);
    if (GLOBAL_BU(INIT_PENDING) != 0) {
        init_course_select(rdram);
        GLOBAL_B(INIT_PENDING) = 0;
    }
    if (GLOBAL_BU(SCREEN_FINISHED) == 0) read_input(rdram, ctx);
    draw_course_screen(rdram, ctx, holder);
    if (GLOBAL_W(MENU_MODE) == MENU_MODE_TIME_ATTACK) {
        run_lap_choice(rdram, ctx, holder);
    } else {
        draw_part(rdram, ctx, aero_draw_course_laps, holder);
        if (GLOBAL_BU(SCREEN_FINISHED) == 0) answer_course(rdram, ctx, 0);
    }
    fade_course_screen(rdram, ctx, holder);
    aero_advance_tick(rdram, COURSE_SELECT_PROMPT_TICK, BLINK_FRAMES);
    aero_close_preview(rdram, ctx, &pools);
}

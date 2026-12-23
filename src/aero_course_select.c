#include "aero_craft_preview.h"
#include "aero_menu_carousel.h"

#define SAVE_COURSES        AERO_GUEST(0x8008B4ACu, 0x8008B05Cu)
#define PAK_STEP            AERO_GUEST(0x8008F090u, 0x8008CFF0u)
#define PAK_CHECKED         AERO_GUEST(0x8008F094u, 0x8008CFF4u)
#define PAK_RESULT          AERO_GUEST(0x8008F098u, 0x8008CFF8u)
#define PROMPT_TICK         AERO_GUEST(0x8008F0D0u, 0x8008D030u)
#define CHOICE_TICK         AERO_GUEST(0x8008F0D4u, 0x8008D034u)
#define COURSES_UNLOCKED    AERO_GUEST(0x8008F0D8u, 0x8008D038u)
#define SCREEN_SHOWN        AERO_GUEST(0x8008F0ECu, 0x8008D04Cu)
#define SCREEN_FINISHED     AERO_GUEST(0x8008F0F0u, 0x8008D050u)
#define INIT_PENDING        AERO_GUEST(0x8008F0F4u, 0x8008D054u)
#define SELECT_FLAG_F8      AERO_GUEST(0x8008F0F8u, 0x8008D058u)
#define PAK_REQUESTED       AERO_GUEST(0x8008F0FCu, 0x8008D05Cu)
#define PAK_RELOAD          AERO_GUEST(0x8008F100u, 0x8008D060u)
#define PAK_ERROR_TICK      AERO_GUEST(0x8008F104u, 0x8008D064u)
#define PAK_WAIT_TICK       AERO_GUEST(0x8008F108u, 0x8008D068u)
#define REPAIR_STAGE        AERO_GUEST(0x8008F10Cu, 0x8008D06Cu)
#define REPAIR_TICK         AERO_GUEST(0x8008F110u, 0x8008D070u)
#define EMBLEM_TICK         AERO_GUEST(0x8008F114u, 0x8008D074u)
#define EMBLEM_COLOR        AERO_GUEST(0x8008F118u, 0x8008D078u)
#define PAK_READY           AERO_GUEST(0x80092DB0u, 0x80090D10u)
#define PAK_RECORDS_SHOWN   AERO_GUEST(0x8019E2E0u, 0x8019B2E0u)

#define WITHOUT_PAK         AERO_GUEST(0x8019E7E0u, 0x8019B7E0u)
#define CAROUSEL_LOCKED     AERO_GUEST(0x8019E7E1u, 0x8019B7E1u)
#define COURSE_CONFIRMED    AERO_GUEST(0x8019E7E2u, 0x8019B7E2u)
#define COURSE_SPRITES      AERO_GUEST(0x8019E7E8u, 0x8019B7E8u)
#define DIM_COLOR           AERO_GUEST(0x8019E900u, 0x8019B900u)
#define DIM_RECT            AERO_GUEST(0x8019E908u, 0x8019B908u)
#define CAROUSEL_SLOTS      AERO_GUEST(0x8019E910u, 0x8019B910u)
#define ACCEPT_PRESSED      AERO_GUEST(0x8019E916u, 0x8019B916u)
#define CANCEL_PRESSED      AERO_GUEST(0x8019E917u, 0x8019B917u)
#define CHOICE_CONFIRMED    AERO_GUEST(0x8019E918u, 0x8019B918u)
#define SCROLL_DIRECTION    AERO_GUEST(0x8019E919u, 0x8019B919u)
#define SCROLL_DIRECTION_2  AERO_GUEST(0x8019E91Au, 0x8019B91Au)

#define DRAW_PAK_STATUS     AERO_ADDR(0x80055DE8u, 0x80056900u)
#define DRAW_PAK_ERROR      AERO_ADDR(0x800564B0u, 0x80056C2Cu)
#define DRAW_REPAIR_PROMPT  0x800569BCu
#define STEP_PAK_CHECK      AERO_ADDR(0x80063990u, 0x80064310u)
#define READ_PAK_RECORDS    AERO_ADDR(0x80063C54u, 0x800645B4u)
#define REPAIR_PAK          AERO_ADDR(0x80063D64u, 0x800646C0u)
#define RESET_PAK_RECORDS   AERO_ADDR(0x80064940u, 0x8006529Cu)

enum {
    COURSE_COUNT = 6,

    SAVE_COURSE_SHIFT = 26,
    SAVE_COURSE_DEFAULTS = 0xF,
    SAVE_LEVEL_SHIFT = 23,
    SAVE_LEVEL_MASK = 7,
    SAVE_LEVEL_FIRST = 4,
    SAVE_LEVEL_LAST = 6,

    PAK_STEP_READING = 1,
    PAK_STEP_MISSING = 3,
    PAK_BROKEN = 10,

    REPAIR_ASKED = 0,
    REPAIR_ASKED_AGAIN = 1,
    REPAIR_DECLINED = 2,
    REPAIR_DONE = 3,
    REPAIR_FRAMES = 30,

    REPAIR_DECLINED_JP = 1,
    REPAIR_DONE_JP = 2,
};

enum {
    PART_TITLE,
    PART_PANEL,
    PART_PANEL_TITLE,
    PART_COURSE_LABEL,
    PART_BRACKETS,
    PART_STRIPES,
    PART_NAME,
    PART_CHOICES,
    PART_SELECTION,
    PART_CONFIRM,
    PART_CAPTION,
    PART_PICTURE,
    PART_PROMPT,
    PART_PROMPT_LABEL,
    PART_COUNT,
};

typedef struct { AeroRegional pixels, palette; } AeroImage;

static const AeroCarousel k_course_carousel = {
    {0x8013FF9Bu, 0x8013D01Bu}, {0x8008F0D8u, 0x8008D038u}, {0x8008F0E0u, 0x8008D040u}, {0x8008F09Cu, 0x8008CFFCu},
    {0x8008F0B4u, 0x8008D014u}, {0x8019E910u, 0x8019B910u}, {0x8008F0CCu, 0x8008D02Cu}, COURSE_COUNT, 3, 6, 161,
    {23, 161, 193, 186},
};

static const AeroArrowPair k_course_arrows = {
    {0x8008F124u, 0x8008D084u}, {0x8008F11Cu, 0x8008D07Cu}, {0x8008F0CCu, 0x8008D02Cu}, 86, 141, 162,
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
    static const AeroImage names[COURSE_COUNT] = {
        {{0x8038BED0u, 0x80383C50u}, {0x8038C0F8u, 0x80383E78u}},
        {{0x8038F2A0u, 0x80387020u}, {0x8038F4C8u, 0x80387248u}},
        {{0x80390CA0u, 0x80388A20u}, {0x80390EC8u, 0x80388C48u}},
        {{0x8038D8A0u, 0x80385620u}, {0x8038DAC8u, 0x80385848u}},
        {{0x80391EB8u, 0x80389C38u}, {0x803920E0u, 0x80389E60u}},
        {{0x803930E0u, 0x8038AE60u}, {0x80393308u, 0x8038B088u}},
    };
    static const AeroImage captions[COURSE_COUNT] = {
        {{0x01004E68u, 0x01004E68u}, {0x010051D0u, 0x010051D0u}},
        {{0x01005588u, 0x01005588u}, {0x010058F0u, 0x010058F0u}},
        {{0x01005918u, 0x01005918u}, {0x01005C80u, 0x01005C80u}},
        {{0x010051F8u, 0x010051F8u}, {0x01005560u, 0x01005560u}},
        {{0x01005CA8u, 0x01005CA8u}, {0x01006010u, 0x01006010u}},
        {{0x01006038u, 0x01006038u}, {0x010063A0u, 0x010063A0u}},
    };
    static const AeroImage photographs[COURSE_COUNT] = {
        {{0x803A7678u, 0x8039F418u}, {0x803A9980u, 0x803A1720u}},
        {{0x803AE5A8u, 0x803A6348u}, {0x803B08B0u, 0x803A8650u}},
        {{0x803B0AB8u, 0x803A8858u}, {0x803B2DC0u, 0x803AAB60u}},
        {{0x803A9B88u, 0x803A1928u}, {0x803ABE90u, 0x803A3C30u}},
        {{0x803B2FC8u, 0x803AAD68u}, {0x803B52D0u, 0x803AD070u}},
        {{0x803AC098u, 0x803A3E38u}, {0x803AE3A0u, 0x803A6140u}},
    };
    static const AeroSprite maps[COURSE_COUNT] = {
        {112, 81, 112, 27, 175, 51, {0x8038C120u, 0x80383EA0u}, {0x8038D2E0u, 0x80385060u}},
        {112, 81, 112, 27, 175, 51, {0x8038F4F0u, 0x80387270u}, {0x803906B0u, 0x80388430u}},
        {64, 80, 32, 80, 180, 51, {0x80390EF0u, 0x80388C70u}, {0x803918F8u, 0x80389678u}},
        {112, 81, 112, 27, 175, 51, {0x8038DAF0u, 0x80385870u}, {0x8038ECB0u, 0x80386A30u}},
        {64, 80, 32, 80, 180, 51, {0x80392108u, 0x80389E88u}, {0x80392B10u, 0x8038A890u}},
        {64, 64, 32, 64, 186, 60, {0x80393330u, 0x8038B0B0u}, {0x80393B38u, 0x8038B8B8u}},
    };
    const AeroSprite name = with_image((AeroSprite){64, 16, 64, 16, 241, 124, {0, 0}, {0, 0}}, names[course]);
    const AeroSprite caption = with_image((AeroSprite){192, 9, 192, 9, 39, 205, {0, 0}, {0, 0}}, captions[course]);
    const AeroSprite photograph =
        with_image((AeroSprite){112, 80, 112, 16, 175, 52, {0, 0}, {0, 0}}, photographs[course]);
    const int is_confirmed = MEM_BU(0, COURSE_CONFIRMED) != 0;
    aero_store_sprite(rdram, course_part(PART_NAME), &name);
    aero_store_sprite(rdram, course_part(PART_CAPTION), &caption);
    aero_store_sprite(rdram, course_part(PART_PICTURE), is_confirmed ? &maps[course] : &photograph);
}

static void store_selection_part(uint8_t* rdram, int course) {
    enum { LEVELS = 3 };
    static const AeroImage levels[LEVELS] = {
        {{0x80397F78u, 0x8038FD08u}, {0x80398008u, 0x8038FD98u}},
        {{0x80397EC0u, 0x8038FC50u}, {0x80397F50u, 0x8038FCE0u}},
        {{0x80398030u, 0x8038FDC0u}, {0x803980C0u, 0x8038FE50u}},
    };
    static const uint8_t course_levels[COURSE_COUNT] = {0, 0, 0, 1, 1, 2};
    const AeroImage image = course < COURSE_COUNT ? levels[course_levels[course]] : (AeroImage){{0, 0}, {0, 0}};
    const int16_t x = MEM_W(0, MENU_MODE) == MODE_TRIAL ? 221 : 249;
    const AeroSprite sprite = with_image((AeroSprite){16, 17, 16, 17, x, 160, {0, 0}, {0, 0}}, image);
    aero_store_sprite(rdram, course_part(PART_SELECTION), &sprite);
}

static void store_course_layout(uint8_t* rdram) {
    static const struct { int part; AeroSprite sprite; } fixed[] = {
        {PART_TITLE, {64, 19, 57, 19, 83, 49, {0x8038AEA0u, 0x80382C20u}, {0x8038B108u, 0x80382E88u}}},
        {PART_PANEL, {96, 32, 48, 32, 25, 88, {0x8038B210u, 0x80382F90u}, {0x8038BE18u, 0x80383B98u}}},
        {PART_PANEL_TITLE, {96, 14, 96, 14, 23, 121, {0x8039A860u, 0x803925F0u}, {0x8039ADA8u, 0x80392B38u}}},
        {PART_COURSE_LABEL, {64, 13, 52, 13, 24, 144, {0x803A0900u, 0x803986A0u}, {0x803A0AA8u, 0x80398848u}}},
        {PART_BRACKETS, {128, 50, 64, 50, 72, 143, {0x8039FC60u, 0x80397A00u}, {0x803A08E8u, 0x80398688u}}},
        {PART_STRIPES, {176, 88, 176, 22, 127, 49, {0x80387318u, 0x8037F098u}, {0x80389160u, 0x80380EE0u}}},
        {PART_CHOICES, {80, 32, 80, 32, 217, 147, {0x803980E8u, 0x8038FE78u}, {0x803985F0u, 0x80390380u}}},
        {PART_PROMPT, {80, 24, 80, 24, 25, 160, {0x80394128u, 0x8038BEA8u}, {0x803944F0u, 0x8038C270u}}},
        {PART_PROMPT_LABEL, {64, 6, 64, 6, 26, 187, {0x8038B130u, 0x80382EB0u}, {0x8038B1F8u, 0x80382F78u}}},
    };
    static const AeroImage confirms[] = {
        {{0x80398618u, 0x803903A8u}, {0x80398A70u, 0x80390800u}},
        {{0x80395830u, 0x8038D5B0u}, {0x80395C88u, 0x8038DA08u}},
    };
    const int course = current_course(rdram);
    const int is_confirmed = MEM_BU(0, CHOICE_CONFIRMED) != 0;
    const AeroSprite confirm =
        with_image((AeroSprite){48, 46, 48, 46, 196, 147, {0, 0}, {0, 0}}, confirms[is_confirmed]);
    for (size_t i = 0; i < sizeof(fixed) / sizeof(fixed[0]); ++i) {
        aero_store_sprite(rdram, course_part(fixed[i].part), &fixed[i].sprite);
    }
    aero_store_sprite(rdram, course_part(PART_CONFIRM), &confirm);
    store_selection_part(rdram, course);
    if (course < COURSE_COUNT) store_course_parts(rdram, course);
}

void aero_layout_course_select(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    store_course_layout(rdram);
}

static void stop_scrolling(uint8_t* rdram) {
    MEM_B(0, SCROLL_DIRECTION_2) = 0;
    MEM_B(0, SCROLL_DIRECTION) = 0;
}

static void repair_saved_courses(uint8_t* rdram) {
    const uint32_t record = (uint32_t)MEM_W(0, SAVE_COURSES);
    const uint32_t level = record >> SAVE_LEVEL_SHIFT & SAVE_LEVEL_MASK;
    if ((record >> SAVE_COURSE_SHIFT & SAVE_COURSE_DEFAULTS) == SAVE_COURSE_DEFAULTS && level >= SAVE_LEVEL_FIRST &&
        level <= SAVE_LEVEL_LAST) {
        return;
    }
    aero_repair_save_byte(rdram, SAVE_COURSES, 0x03, SAVE_COURSE_DEFAULTS << 2);
    aero_repair_save_half(rdram, SAVE_COURSES, 0xFC7F, SAVE_LEVEL_FIRST << 7);
    MEM_B(0, SAVE_REPAIRS) = (int8_t)(MEM_BU(0, SAVE_REPAIRS) + 1);
}

static void init_course_select(uint8_t* rdram) {
    MEM_B(0, PAK_RECORDS_SHOWN) = 0;
    MEM_B(0, CHOICE_TICK) = 0;
    stop_scrolling(rdram);
    aero_store_color(rdram, MENU_FADE_COLOR, 0x000000FFu);
    aero_store_color(rdram, DIM_COLOR, 0x00000096u);
    aero_store_rect(rdram, MENU_SCREEN_RECT, (AeroRect){0, 0, 319, 239});
    repair_saved_courses(rdram);
    for (int i = 0; i < COURSE_COUNT; ++i) MEM_B(i, CAROUSEL_SLOTS) = 0;
    aero_load_unlocked(rdram, SAVE_COURSES, SAVE_COURSE_SHIFT, COURSES_UNLOCKED, COURSE_COUNT);
}

void aero_init_course_select(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    init_course_select(rdram);
}

static void read_buttons(uint8_t* rdram, gpr pressed_buttons) {
    const uint16_t pressed = MEM_HU(0, pressed_buttons);
    if (pressed & MENU_ACCEPT_BUTTONS) MEM_B(0, ACCEPT_PRESSED) = 1;
    else if (pressed & MENU_BUTTON_B) MEM_B(0, CANCEL_PRESSED) = 1;
}

static void clear_buttons(uint8_t* rdram) {
    MEM_B(0, CANCEL_PRESSED) = 0;
    MEM_B(0, ACCEPT_PRESSED) = 0;
}

static void step_course(uint8_t* rdram, recomp_context* ctx, int player) {
    const gpr last_direction = player == 0 ? MENU_LAST_DIRECTION : MENU_LAST_DIRECTION_2;
    const gpr direction = player == 0 ? MENU_DIRECTION : MENU_DIRECTION_2;
    const int step = MEM_B(0, direction);
    if (MEM_BU(0, CAROUSEL_LOCKED) != 0 || MEM_B(0, last_direction) == step || !aero_is_step(step)) return;
    aero_step_selection(rdram, ADD32(RACE_SETUP, SETUP_COURSE), COURSES_UNLOCKED, COURSE_COUNT, step);
    MEM_B(0, WITHOUT_PAK) = 0;
    MEM_B(SETUP_VARIANT, RACE_SETUP) = 0;
    aero_play_player_sound(rdram, ctx, SOUND_MOVE, player);
    MEM_B(0, player == 0 ? SCROLL_DIRECTION : SCROLL_DIRECTION_2) = MEM_B(0, direction);
}

void aero_read_course_input(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x18 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    clear_buttons(rdram);
    step_course(rdram, ctx, 0);
    if (MEM_W(0, MENU_MODE) == MODE_VERSUS) {
        step_course(rdram, ctx, 1);
        read_buttons(rdram, MENU_PRESSED_2);
    }
    read_buttons(rdram, MENU_PRESSED);
    ctx->r29 = caller_stack;
}

static void choose_records(uint8_t* rdram, recomp_context* ctx) {
    const int step = MEM_B(0, MENU_DIRECTION);
    if (MEM_BU(0, CHOICE_CONFIRMED) != 0 || MEM_B(0, MENU_LAST_DIRECTION) == step || !aero_is_step(step)) return;
    const int without_pak = step == STEP_NEXT;
    if (MEM_BU(0, WITHOUT_PAK) == !without_pak) {
        MEM_B(0, CHOICE_TICK) = 0;
        MEM_B(0, WITHOUT_PAK) = (int8_t)without_pak;
        MEM_B(SETUP_VARIANT, RACE_SETUP) = (int8_t)without_pak;
        MEM_B(SETUP_GHOST, RACE_SETUP) = 0;
        aero_play_menu_sound(rdram, ctx, SOUND_MOVE);
    }
    MEM_B(0, SCROLL_DIRECTION) = MEM_B(0, MENU_DIRECTION);
}

void aero_read_record_choice_input(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x18 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    clear_buttons(rdram);
    choose_records(rdram, ctx);
    read_buttons(rdram, MENU_PRESSED);
    ctx->r29 = caller_stack;
}

static int is_pak_broken(uint8_t* rdram) {
    return MEM_BU(0, PAK_CHECKED) != 0 && MEM_HU(0, PAK_RESULT) == PAK_BROKEN;
}

void aero_read_pak_check_input(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    clear_buttons(rdram);
    if (!is_pak_broken(rdram)) read_buttons(rdram, MENU_PRESSED);
}

void aero_draw_course_emblem(uint8_t* rdram, recomp_context* ctx) {
    enum { PULSE_FRAMES = 30, GREEN = 1, BLUE = 2, FULL_GREEN = 0x5A, FULL_BLUE = 0x87 };
    const gpr color = EMBLEM_COLOR;
    const int tick = MEM_BU(0, EMBLEM_TICK);
    if (tick < PULSE_FRAMES && tick % 2 == 0) {
        MEM_B(GREEN, color) = (int8_t)(MEM_BU(GREEN, color) - 6);
        MEM_B(BLUE, color) = (int8_t)(MEM_BU(BLUE, color) - 9);
    }
    aero_advance_tick(rdram, EMBLEM_TICK, PULSE_FRAMES);
    if (tick + 1 == PULSE_FRAMES) {
        MEM_B(GREEN, color) = FULL_GREEN;
        MEM_B(BLUE, color) = (int8_t)FULL_BLUE;
    }
    uint8_t shown[4];
    for (int i = 0; i < 4; ++i) shown[i] = MEM_BU(i, color);
    aero_draw_machine_emblem(rdram, ctx->r4, shown, 179, 45, 102);
}

static int course_scroll_direction(uint8_t* rdram) {
    const int direction = MEM_B(0, SCROLL_DIRECTION);
    const int direction_2 = MEM_B(0, SCROLL_DIRECTION_2);
    if (direction == STEP_PREVIOUS || direction_2 == STEP_PREVIOUS) return STEP_PREVIOUS;
    return direction == STEP_NEXT || direction_2 == STEP_NEXT ? STEP_NEXT : 0;
}

void aero_draw_course_carousel(uint8_t* rdram, recomp_context* ctx) {
    aero_draw_carousel(rdram, ctx, &k_course_carousel, ctx->r4, MEM_BU(0, CAROUSEL_LOCKED) != 0);
}

void aero_scroll_course_carousel(uint8_t* rdram, recomp_context* ctx) {
    aero_draw_scrolling_carousel(rdram, ctx, &k_course_carousel, ctx->r4, course_scroll_direction(rdram));
}

static void draw_course_part(uint8_t* rdram, recomp_context* ctx, uint32_t draw, gpr holder, int part) {
    aero_menu_call(rdram, ctx, draw, holder, course_part(part), ctx->r6);
}

void aero_draw_record_choice(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x40, RECORD = 0x28, BLINK_PERIOD = 4, BLINK_LENGTH = 30 };
    static const AeroSprite choices[] = {
        {32, 21, 32, 21, 219, 158, {0x80398A88u, 0x80390818u}, {0x80398BE0u, 0x80390970u}},
        {32, 21, 32, 21, 263, 158, {0x80398C08u, 0x80390998u}, {0x80398D60u, 0x80390AF0u}},
    };
    static const AeroRect dimmed[] = {{263, 158, 295, 179}, {219, 158, 251, 179}};
    static const AeroRect both = {219, 158, 295, 179};
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, ctx->r4, FRAME);
    const gpr record = ADD32(ctx->r29, RECORD);
    draw_course_part(rdram, ctx, DRAW_SPRITE, frame.holder, PART_CHOICES);

    const int32_t phase = MEM_W(0, MENU_PHASE);
    if (phase == PHASE_TRIAL_CHOICE || phase == PHASE_PAK_CHECK) {
        const int choice = MEM_BU(0, WITHOUT_PAK);
        if (choice <= 1) {
            aero_store_sprite(rdram, record, &choices[choice]);
            aero_store_rect(rdram, DIM_RECT, dimmed[choice]);
        }
    } else {
        aero_store_rect(rdram, DIM_RECT, both);
    }
    if (phase == PHASE_TRIAL_CHOICE) {
        if (MEM_BU(0, CHOICE_TICK) % BLINK_PERIOD < BLINK_PERIOD / 2) {
            aero_menu_call(rdram, ctx, DRAW_SPRITE, frame.holder, record, ctx->r6);
        }
        const int tick = MEM_BU(0, CHOICE_TICK);
        if (tick < BLINK_LENGTH) MEM_B(0, CHOICE_TICK) = (int8_t)(tick + 1);
        else aero_menu_call(rdram, ctx, DRAW_SPRITE, frame.holder, record, ctx->r6);
    }
    draw_course_part(rdram, ctx, DRAW_BLENDED_SPRITE, frame.holder, PART_SELECTION);
    aero_menu_call(rdram, ctx, FILL_RECT, frame.holder, DIM_COLOR, DIM_RECT);
    aero_close_list(rdram, ctx, frame);
}

void aero_draw_course_level(uint8_t* rdram, recomp_context* ctx) {
    static const AeroSprite level = {80, 21, 80, 21, 217, 158, {0x80398D88u, 0x80390B18u}, {0x803990D8u, 0x80390E68u}};
    const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, 0);
    draw_course_part(rdram, ctx, DRAW_SPRITE, frame.holder, PART_CHOICES);
    aero_draw_sprite(rdram, ctx, DRAW_SPRITE, frame.holder, &level);
    draw_course_part(rdram, ctx, DRAW_BLENDED_SPRITE, frame.holder, PART_SELECTION);
    aero_close_list(rdram, ctx, frame);
}

void aero_draw_course_arrows(uint8_t* rdram, recomp_context* ctx) {
    const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, 0);
    if (MEM_W(0, MENU_PHASE) == PHASE_COURSE) {
        const int direction = course_scroll_direction(rdram);
        if (direction != 0 && aero_bounce_arrows(rdram, &k_course_arrows, direction)) stop_scrolling(rdram);
    }
    AeroDisplayList list = aero_begin_arrows(rdram, ctx, frame.holder);
    aero_draw_arrow_pair(&list, &k_course_arrows);
    MEM_W(0, frame.holder) = (int32_t)list.cursor;
    aero_close_list(rdram, ctx, frame);
}

void aero_draw_course_columns(uint8_t* rdram, recomp_context* ctx) {
    enum { WIDTH = 16, HEIGHT = 48, REPEATED_ACROSS = 0x00080040, LAST_ROW = (HEIGHT - 1) << 5 };
    const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, 0);
    aero_menu_call(rdram, ctx, BEGIN_INTENSITY_TILE, frame.holder, ctx->r5, ctx->r6);
    AeroDisplayList list = {rdram, MEM_W(0, frame.holder)};
    aero_gfx_texture(&list, &(AeroTexture){TEXTURE_INTENSITY, 8, AERO_ADDR(0x803BBDF8u, 0x803B3B98u), REPEATED_ACROSS,
                                           WIDTH, 0, 0, WIDTH - 1, HEIGHT - 1});
    aero_gfx_texture_rectangle(&list, 178, 45, 295, 93, 0, UNIT_TEXTURE_STEP);
    aero_gfx_texture_rectangle(&list, 178, 107, 295, 155, LAST_ROW, MIRRORED_Y_TEXTURE_STEP);
    aero_gfx_pipe_sync(&list);
    MEM_W(0, frame.holder) = (int32_t)list.cursor;
    aero_close_list(rdram, ctx, frame);
}

void aero_draw_course_shade(uint8_t* rdram, recomp_context* ctx) {
    aero_draw_intensity_image(rdram, ctx, ctx->r4, (AeroRegional){0x803B8920u, 0x803B06C0u}, 96, 42, TEXTURE_CLAMPED,
                              (AeroRect){23, 144, 119, 186});
}

static void check_pak(uint8_t* rdram, recomp_context* ctx) {
    enum { WAIT_FRAMES = 30, MISSING_WAIT_FRAMES = 60 };
    if (MEM_BU(0, PAK_REQUESTED) != 0) {
        MEM_B(0, PAK_REQUESTED) = (int8_t)aero_menu_query(rdram, ctx, STEP_PAK_CHECK, 0, PAK_CHECKED, ctx->r6);
        return;
    }
    const uint8_t tick = (uint8_t)(MEM_BU(0, PAK_WAIT_TICK) + 1);
    MEM_B(0, PAK_WAIT_TICK) = (int8_t)tick;
    if (tick == (MEM_BU(0, PAK_STEP) == PAK_STEP_MISSING ? MISSING_WAIT_FRAMES : WAIT_FRAMES)) {
        MEM_B(0, PAK_REQUESTED) = 1;
        MEM_B(0, PAK_WAIT_TICK) = 0;
    }
}

static void read_pak(uint8_t* rdram, recomp_context* ctx) {
    if (MEM_BU(0, PAK_REQUESTED) == 0) {
        MEM_B(0, PAK_REQUESTED) = 1;
        MEM_B(0, PAK_STEP) = PAK_STEP_READING;
        return;
    }
    MEM_H(0, PAK_RESULT) = (int16_t)aero_menu_query(rdram, ctx, READ_PAK_RECORDS, 0, ctx->r5, ctx->r6);
    if (MEM_HU(0, PAK_RESULT) != 0) {
        MEM_B(0, PAK_CHECKED) = 1;
        MEM_B(0, PAK_READY) = 0;
    }
    MEM_B(0, PAK_REQUESTED) = 0;
    MEM_B(0, PAK_RELOAD) = 0;
}

static void read_input(uint8_t* rdram, recomp_context* ctx) {
    const int32_t phase = MEM_W(0, MENU_PHASE);
    if (phase == PHASE_COURSE) {
        aero_read_course_input(rdram, ctx);
    } else if (phase == PHASE_TRIAL_CHOICE) {
        aero_read_record_choice_input(rdram, ctx);
    } else if (phase == PHASE_PAK_CHECK) {
        aero_read_pak_check_input(rdram, ctx);
        if (MEM_HU(0, PAK_RESULT) != 0) return;
        if (MEM_BU(0, PAK_READY) == 0) check_pak(rdram, ctx);
        else if (MEM_BU(0, PAK_RELOAD) != 0) read_pak(rdram, ctx);
    }
}

static void draw_part(uint8_t* rdram, recomp_context* ctx, recomp_func_t* part, gpr holder) {
    ctx->r4 = holder;
    part(rdram, ctx);
}

static int is_past_course(uint8_t* rdram) {
    const int32_t phase = MEM_W(0, MENU_PHASE);
    return phase == PHASE_TRIAL_CHOICE || phase == PHASE_PAK_CHECK;
}

static void draw_course_prompts(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    if (MEM_BU(0, COURSE_CONFIRMED) == 0) {
        draw_part(rdram, ctx, aero_draw_course_arrows, holder);
    } else if (is_past_course(rdram) || aero_blink_shown(rdram, PROMPT_TICK)) {
        draw_course_part(rdram, ctx, DRAW_BLENDED_SPRITE, holder, PART_PROMPT);
    }
    if (is_past_course(rdram)) {
        const int is_held = MEM_BU(0, CHOICE_CONFIRMED) != 0 && MEM_W(0, MENU_PHASE) == PHASE_PAK_CHECK;
        if (is_held || aero_blink_shown(rdram, PROMPT_TICK)) {
            draw_course_part(rdram, ctx, DRAW_BLENDED_SPRITE, holder, PART_CONFIRM);
        }
    }
    if (MEM_BU(0, SCREEN_SHOWN) != 0 && MEM_BU(0, SCREEN_FINISHED) == 0) {
        draw_course_part(rdram, ctx, DRAW_BLENDED_SPRITE, holder, PART_CAPTION);
    }
}

static void draw_course_screen(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    draw_course_part(rdram, ctx, DRAW_TILE, holder, PART_TITLE);
    draw_course_part(rdram, ctx, DRAW_BACKGROUND, holder, PART_PANEL);
    draw_course_part(rdram, ctx, DRAW_BACKGROUND, holder, PART_PANEL_TITLE);
    draw_part(rdram, ctx, aero_draw_course_emblem, holder);
    draw_part(rdram, ctx, aero_draw_course_columns, holder);
    draw_course_part(rdram, ctx, MEM_BU(0, COURSE_CONFIRMED) != 0 ? DRAW_BLENDED_SPRITE : DRAW_BACKGROUND, holder,
                     PART_PICTURE);
    draw_course_part(rdram, ctx, DRAW_BLENDED_SPRITE, holder, PART_STRIPES);
    if (MEM_BU(0, COURSE_CONFIRMED) != 0) draw_course_part(rdram, ctx, DRAW_SPRITE, holder, PART_NAME);

    const int is_scrolling = MEM_B(0, SCROLL_DIRECTION) != 0 || MEM_B(0, SCROLL_DIRECTION_2) != 0;
    if (is_scrolling && MEM_BU(0, CAROUSEL_LOCKED) == 0) draw_part(rdram, ctx, aero_scroll_course_carousel, holder);
    else draw_part(rdram, ctx, aero_draw_course_carousel, holder);
    draw_course_part(rdram, ctx, DRAW_BLENDED_SPRITE, holder, PART_BRACKETS);
    draw_part(rdram, ctx, aero_draw_course_shade, holder);
    draw_course_part(rdram, ctx, DRAW_TILE, holder, PART_COURSE_LABEL);
    draw_course_part(rdram, ctx, DRAW_SPRITE, holder, PART_PROMPT_LABEL);
    draw_course_prompts(rdram, ctx, holder);
}

static void set_repair_stage(uint8_t* rdram, recomp_context* ctx, int stage) {
    MEM_B(0, REPAIR_STAGE) = (int8_t)stage;
    aero_play_menu_sound(rdram, ctx, SOUND_ACCEPT);
}

static int is_repair_over(uint8_t* rdram, int frames) {
    const uint8_t tick = (uint8_t)(MEM_BU(0, REPAIR_TICK) + 1);
    MEM_B(0, REPAIR_TICK) = (int8_t)tick;
    return tick == frames;
}

static void restart_pak_check(uint8_t* rdram) {
    MEM_B(0, PAK_READY) = 0;
    MEM_B(0, PAK_STEP) = PAK_STEP_READING;
    MEM_H(0, PAK_RESULT) = 0;
    MEM_B(0, PAK_REQUESTED) = 0;
    MEM_B(0, REPAIR_STAGE) = REPAIR_ASKED;
    MEM_B(0, REPAIR_TICK) = 0;
}

static void ask_pak_repair_us(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    aero_menu_call(rdram, ctx, DRAW_REPAIR_PROMPT, holder, MEM_BU(0, REPAIR_STAGE), ctx->r6);
    const int stage = MEM_BU(0, REPAIR_STAGE);
    if (stage == REPAIR_DECLINED) {
        if (!is_repair_over(rdram, REPAIR_FRAMES)) return;
        MEM_B(0, PAK_READY) = 0;
        MEM_B(0, PAK_STEP) = PAK_STEP_READING;
        MEM_B(0, PAK_REQUESTED) = 0;
        MEM_B(0, SCREEN_FINISHED) = 1;
        MEM_B(0, REPAIR_TICK) = 0;
    } else if (stage == REPAIR_DONE) {
        if (is_repair_over(rdram, REPAIR_FRAMES)) restart_pak_check(rdram);
    } else if (stage <= REPAIR_ASKED_AGAIN) {
        const uint16_t pressed = MEM_HU(0, MENU_PRESSED);
        const int is_first = stage == REPAIR_ASKED;
        if (pressed & MENU_BUTTON_A) {
            if (!is_first) aero_menu_call(rdram, ctx, REPAIR_PAK, ctx->r4, ctx->r5, ctx->r6);
            set_repair_stage(rdram, ctx, is_first ? REPAIR_DECLINED : REPAIR_DONE);
        } else if (pressed & MENU_BUTTON_B) {
            set_repair_stage(rdram, ctx, is_first ? REPAIR_ASKED_AGAIN : REPAIR_DECLINED);
        }
    }
}

static void ask_pak_repair_jp(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    const int stage = MEM_BU(0, REPAIR_STAGE);
    if (stage == REPAIR_ASKED) {
        aero_menu_call(rdram, ctx, DRAW_PAK_ERROR, holder, MEM_BU(1, PAK_RESULT), 1);
        const uint16_t pressed = MEM_HU(0, MENU_PRESSED);
        if (pressed & MENU_BUTTON_A) {
            set_repair_stage(rdram, ctx, REPAIR_DECLINED_JP);
        } else if (pressed & MENU_BUTTON_B) {
            aero_menu_call(rdram, ctx, REPAIR_PAK, ctx->r4, ctx->r5, ctx->r6);
            set_repair_stage(rdram, ctx, REPAIR_DONE_JP);
        }
    } else if (stage <= REPAIR_DONE_JP &&
               is_repair_over(rdram, stage == REPAIR_DECLINED_JP ? REPAIR_FRAMES / 2 : REPAIR_FRAMES)) {
        restart_pak_check(rdram);
    }
}

static void draw_pak_status(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    enum { ERROR_DELAY = 6, MISSING_SHOWN_FROM = 5, MISSING_SHOWN_UNTIL = 60 };
    const int result = MEM_HU(0, PAK_RESULT);
    if (is_pak_broken(rdram)) {
        if (aero_japan) ask_pak_repair_jp(rdram, ctx, holder);
        else ask_pak_repair_us(rdram, ctx, holder);
    } else if (result != 0) {
        if (MEM_BU(0, PAK_ERROR_TICK) >= ERROR_DELAY) {
            aero_menu_call(rdram, ctx, DRAW_PAK_ERROR, holder, (uint8_t)result, 0);
        }
    } else if (MEM_BU(0, PAK_READY) == 0) {
        const int step = MEM_BU(0, PAK_STEP);
        const int tick = MEM_BU(0, PAK_WAIT_TICK);
        const int is_missing_shown = tick >= MISSING_SHOWN_FROM && tick < MISSING_SHOWN_UNTIL;
        if (step != 0 && (step != PAK_STEP_MISSING || is_missing_shown)) {
            aero_menu_call(rdram, ctx, DRAW_PAK_STATUS, holder, step, ctx->r6);
        }
    }
}

static void confirm_course(uint8_t* rdram) {
    MEM_B(0, COURSE_CONFIRMED) = 1;
    MEM_B(0, CAROUSEL_LOCKED) = 1;
    stop_scrolling(rdram);
}

static void reopen_course(uint8_t* rdram) {
    MEM_B(0, COURSE_CONFIRMED) = 0;
    MEM_B(0, CAROUSEL_LOCKED) = 0;
}

static void answer_course(uint8_t* rdram, recomp_context* ctx, int has_record_choice) {
    const int is_confirmed = MEM_BU(0, COURSE_CONFIRMED) != 0;
    if (MEM_BU(0, ACCEPT_PRESSED) != 0) {
        if (!is_confirmed) {
            confirm_course(rdram);
        } else if (has_record_choice) {
            MEM_B(0, CHOICE_CONFIRMED) = 0;
            MEM_W(0, MENU_PHASE) = PHASE_TRIAL_CHOICE;
        } else {
            MEM_B(0, SCREEN_FINISHED) = 1;
        }
        aero_play_menu_sound(rdram, ctx, SOUND_ACCEPT);
    } else if (MEM_BU(0, CANCEL_PRESSED) != 0) {
        if (is_confirmed) reopen_course(rdram);
        else MEM_B(0, MENU_LEAVING) = 1;
        aero_play_menu_sound(rdram, ctx, SOUND_CANCEL);
    }
}

static void answer_record_choice(uint8_t* rdram, recomp_context* ctx) {
    const int is_confirmed = MEM_BU(0, CHOICE_CONFIRMED) != 0;
    if (MEM_BU(0, ACCEPT_PRESSED) != 0) {
        if (!is_confirmed) MEM_B(0, CHOICE_CONFIRMED) = 1;
        else if (MEM_BU(0, WITHOUT_PAK) == 0) MEM_W(0, MENU_PHASE) = PHASE_PAK_CHECK;
        else MEM_B(0, SCREEN_FINISHED) = 1;
        aero_play_menu_sound(rdram, ctx, SOUND_ACCEPT);
    } else if (MEM_BU(0, CANCEL_PRESSED) != 0) {
        if (is_confirmed) {
            MEM_B(0, CHOICE_CONFIRMED) = 0;
        } else {
            reopen_course(rdram);
            MEM_W(0, MENU_PHASE) = PHASE_COURSE;
            stop_scrolling(rdram);
        }
        MEM_B(0, CHOICE_TICK) = 0;
        aero_play_menu_sound(rdram, ctx, SOUND_CANCEL);
    }
}

static void finish_pak_check(uint8_t* rdram) {
    enum { ERROR_FRAMES = 75 };
    if (MEM_HU(0, PAK_RESULT) == 0) {
        if (MEM_BU(0, PAK_STEP) == 0) MEM_B(0, SCREEN_FINISHED) = 1;
    } else if (!is_pak_broken(rdram)) {
        const uint8_t tick = (uint8_t)(MEM_BU(0, PAK_ERROR_TICK) + 1);
        MEM_B(0, PAK_ERROR_TICK) = (int8_t)tick;
        if (tick == ERROR_FRAMES) MEM_B(0, SCREEN_FINISHED) = 1;
    }
}

static void run_trial_choice(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    draw_part(rdram, ctx, aero_draw_record_choice, holder);
    if (MEM_W(0, MENU_PHASE) == PHASE_PAK_CHECK) draw_pak_status(rdram, ctx, holder);
    if (MEM_BU(0, SCREEN_FINISHED) != 0) return;
    const int32_t phase = MEM_W(0, MENU_PHASE);
    if (phase == PHASE_COURSE) answer_course(rdram, ctx, 1);
    else if (phase == PHASE_TRIAL_CHOICE) answer_record_choice(rdram, ctx);
    else if (phase == PHASE_PAK_CHECK) finish_pak_check(rdram);
}

static void reset_course_screen(uint8_t* rdram, int next_phase) {
    MEM_W(0, MENU_PHASE) = next_phase;
    MEM_B(0, SELECT_FLAG_F8) = 0;
    MEM_B(0, SCREEN_FINISHED) = 0;
    MEM_B(0, SCREEN_SHOWN) = 0;
    MEM_B(0, PAK_RELOAD) = 1;
    MEM_B(0, INIT_PENDING) = 1;
    MEM_B(0, CHOICE_CONFIRMED) = 0;
}

static void go_to_pak_records(uint8_t* rdram, recomp_context* ctx) {
    reset_course_screen(rdram, PHASE_PAK_RECORDS);
    MEM_B(0, PAK_ERROR_TICK) = 0;
    MEM_B(0, PAK_REQUESTED) = 0;
    if (!aero_japan) MEM_B(0, REPAIR_STAGE) = REPAIR_ASKED;
    if (MEM_HU(0, PAK_RESULT) != 0) {
        aero_menu_call(rdram, ctx, RESET_PAK_RECORDS, ctx->r4, ctx->r5, ctx->r6);
        MEM_B(0, PAK_READY) = 0;
    }
    MEM_B(0, PAK_CHECKED) = 0;
}

static void go_to_craft_select(uint8_t* rdram) {
    reset_course_screen(rdram, PHASE_CRAFT);
    reopen_course(rdram);
    MEM_B(0, PAK_CHECKED) = 0;
}

static void fade_course_screen(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    if (MEM_BU(0, SCREEN_SHOWN) == 0) {
        MEM_B(0, SCREEN_SHOWN) = (int8_t)aero_fade_screen(rdram, ctx, 0.2f, 1);
        draw_part(rdram, ctx, aero_cover_craft_select, holder);
    }
    if (MEM_BU(0, MENU_LEAVING) != 0) {
        if (aero_fade_screen(rdram, ctx, 0.2f, 0) != 0) {
            reset_course_screen(rdram, PHASE_MODES);
            reopen_course(rdram);
        }
        draw_part(rdram, ctx, aero_cover_craft_select, holder);
    }
    if (MEM_BU(0, SCREEN_FINISHED) != 0) {
        const int has_records = MEM_W(0, MENU_MODE) == MODE_TRIAL && MEM_BU(0, WITHOUT_PAK) == 0;
        if (aero_fade_screen(rdram, ctx, has_records ? 0.2f : 0.6f, 0) != 0) {
            if (has_records) go_to_pak_records(rdram, ctx);
            else go_to_craft_select(rdram);
        }
        draw_part(rdram, ctx, aero_cover_craft_select, holder);
    }
}

void aero_run_course_select(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x38 };
    const AeroPreviewPools pools = aero_open_preview(rdram, ctx, FRAME);
    const gpr holder = pools.holders[0];
    store_course_layout(rdram);
    if (MEM_BU(0, INIT_PENDING) != 0) {
        init_course_select(rdram);
        MEM_B(0, INIT_PENDING) = 0;
    }
    if (MEM_BU(0, SCREEN_FINISHED) == 0) read_input(rdram, ctx);
    draw_course_screen(rdram, ctx, holder);
    if (MEM_W(0, MENU_MODE) == MODE_TRIAL) {
        run_trial_choice(rdram, ctx, holder);
    } else {
        draw_part(rdram, ctx, aero_draw_course_level, holder);
        if (MEM_BU(0, SCREEN_FINISHED) == 0) answer_course(rdram, ctx, 0);
    }
    fade_course_screen(rdram, ctx, holder);
    aero_advance_tick(rdram, PROMPT_TICK, BLINK_FRAMES);
    aero_close_preview(rdram, ctx, &pools);
}

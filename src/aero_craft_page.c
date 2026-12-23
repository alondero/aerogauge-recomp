#include "aero_guest_math.h"
#include "aero_menu_tile.h"

#define RACE_SETUP             AERO_GUEST(0x8013FF90u, 0x8013D010u)
#define SCENE_REQUESTED        AERO_GUEST(0x8013FF84u, 0x8013D004u)
#define GAME_MODE              AERO_GUEST(0x8008F290u, 0x8008D1F0u)
#define SETUP_PAGE             AERO_GUEST(0x8008F294u, 0x8008D1F4u)
#define EXTRAS_UNLOCKED        AERO_GUEST(0x8008F29Cu, 0x8008D1FCu)
#define UNLOCKED_CRAFT         AERO_GUEST(0x8008B4A8u, 0x8008B058u)
#define NEW_UNLOCKS            AERO_GUEST(0x8019E0F6u, 0x8019B0F6u)

#define MODEL_VIEWPORT         AERO_GUEST(0x8008EE60u, 0x8008CDC0u)
#define MODEL_ROTATION         AERO_GUEST(0x8008EE80u, 0x8008CDE0u)
#define SCROLL_FRAME           AERO_GUEST(0x8008EE8Cu, 0x8008CDECu)
#define CAROUSEL_LEFTS         AERO_GUEST(0x8008EE90u, 0x8008CDF0u)
#define LEAVING_TO_TITLE       AERO_GUEST(0x8008EE9Cu, 0x8008CDFCu)
#define FIRST_FADE_PENDING     AERO_GUEST(0x8008EEA0u, 0x8008CE00u)
#define AVAILABLE_CRAFT        AERO_GUEST(0x8008EEA4u, 0x8008CE04u)
#define CRAFT_PIXELS           AERO_GUEST(0x8008EEB0u, 0x8008CE10u)
#define CRAFT_PALETTES         AERO_GUEST(0x8008EED8u, 0x8008CE38u)
#define MENU_RESTART_PENDING   AERO_GUEST(0x8008EF00u, 0x8008CE60u)
#define PAGE_FADED_IN          AERO_GUEST(0x8008EF04u, 0x8008CE64u)
#define PAGE_KEPT              AERO_GUEST(0x8008EF08u, 0x8008CE68u)
#define CRAFT_CONFIRMED        AERO_GUEST(0x8008EF0Cu, 0x8008CE6Cu)
#define CRAFT_CHOSEN           AERO_GUEST(0x8008EF10u, 0x8008CE70u)
#define PAGE_SETUP_PENDING     AERO_GUEST(0x8008EF14u, 0x8008CE74u)
#define MUSIC_FADED            AERO_GUEST(0x8008EF18u, 0x8008CE78u)
#define MODEL_POSITION         AERO_GUEST(0x8008EF1Cu, 0x8008CE7Cu)
#define MODEL_SCALE            AERO_GUEST(0x8008EF28u, 0x8008CE88u)
#define NAMEPLATE_PHASE        AERO_GUEST(0x8008EF34u, 0x8008CE94u)
#define NAMEPLATE_COLOR        AERO_GUEST(0x8008EF38u, 0x8008CE98u)
#define NEXT_ARROW_LEFT        AERO_GUEST(0x8008EF3Cu, 0x8008CE9Cu)
#define NEXT_ARROW_RIGHT       AERO_GUEST(0x8008EF40u, 0x8008CEA0u)
#define PREVIOUS_ARROW_LEFT    AERO_GUEST(0x8008EF44u, 0x8008CEA4u)
#define PREVIOUS_ARROW_RIGHT   AERO_GUEST(0x8008EF48u, 0x8008CEA8u)

#define PAGE_SPRITES           AERO_GUEST(0x8019E5E0u, 0x8019B5E0u)
#define CRAFT_IS_CHOSEN        AERO_GUEST(0x8019E6A8u, 0x8019B6A8u)
#define SCROLL_DIRECTION       AERO_GUEST(0x8019E6A9u, 0x8019B6A9u)
#define PAGE_FIELD_CC          AERO_GUEST(0x8019E6ACu, 0x8019B6ACu)
#define LIGHT_POSITIONS        AERO_GUEST(0x8019E6D8u, 0x8019B6D8u)
#define SHOWN_CRAFT            AERO_GUEST(0x8019E6F0u, 0x8019B6F0u)
#define COURSE_PAGE_FIELD_1    AERO_GUEST(0x8019E7E1u, 0x8019B7E1u)
#define COURSE_PAGE_FIELD_2    AERO_GUEST(0x8019E7E2u, 0x8019B7E2u)

#define DRAW_CRAFT_MODEL       AERO_ADDR(0x80021B38u, 0x80022538u)
#define RUN_GHOST_SELECT       AERO_ADDR(0x80032BB0u, 0x80033710u)
#define DRAW_TITLE             AERO_ADDR(0x80041278u, 0x8004218Cu)
#define DRAW_SHADE             AERO_ADDR(0x8004149Cu, 0x800423BCu)
#define DRAW_SIDE              AERO_ADDR(0x80041618u, 0x80042540u)
#define DRAW_PROMPT            AERO_ADDR(0x8004184Cu, 0x80042780u)
#define CYCLE_CRAFT_PAINT      AERO_ADDR(0x80041964u, 0x8004289Cu)
#define COVER_CRAFT_SELECT     AERO_ADDR(0x800419D0u, 0x8004290Cu)
#define STEP_CRAFT             AERO_ADDR(0x80041AF4u, 0x80042A34u)
#define DRAW_CRAFT_LAUNCH      AERO_ADDR(0x80041D2Cu, 0x80042C84u)
#define RUN_VERSUS_SELECT      AERO_ADDR(0x80042994u, 0x80043910u)
#define RUN_COURSE_SELECT      AERO_ADDR(0x800464E0u, 0x80047560u)
#define DRAW_MENU_BACKGROUND   AERO_ADDR(0x80049BA0u, 0x8004AC40u)
#define DRAW_MENU_HEADING      AERO_ADDR(0x8004A364u, 0x8004B410u)
#define RUN_RECORDS_MENU       AERO_ADDR(0x8004A890u, 0x8004B970u)
#define RUN_SETTINGS_MENU      AERO_ADDR(0x80051720u, 0x80052A40u)
#define LAYOUT_MENU_BACKGROUND AERO_ADDR(0x80057200u, 0x800573C0u)
#define LAYOUT_MENU_HEADING    AERO_ADDR(0x80057308u, 0x800574C8u)

#define FADE_SECONDS           0x3E4CCCCD

enum {
    SETUP_CRAFT = 0x05,
    SETUP_COLOR = 0x07,
    SETUP_NEEDED_PLACE = 0x0C,

    GAME_TIME_ATTACK = 0,
    GAME_VERSUS = 3,
    GAME_SETTINGS = 4,
    GAME_RECORDS = 5,

    PAGE_CRAFT = 0,
    PAGE_COURSE = 1,
    PAGE_FIELD_2 = 2,
    PAGE_GHOST = 3,
    PAGE_LAUNCH = 4,
    PAGE_FIELD_5 = 5,

    CRAFT_COUNT = 10,
    CRAFT_PICTURE_TOP = 0x91,
    CAROUSEL_SLOTS = 6,
    CAROUSEL_CHOSEN_SLOTS = 5,
    CAROUSEL_CENTER = 3,

    CRAFT_BITS_SHIFT = 22,
    CRAFT_COUNT_SHIFT = 18,
    STARTING_CRAFT = 0x3E,
    STARTING_CRAFT_COUNT = 5,

    SOUND_BACK = 0x26,
    MUSIC_SELECT = 0x13,
    PITCH_NORMAL = 0x3F800000,

    MENU_FRAME = 0x28,
    CRAFT_PAGE_FRAME = 0x30,

    ARROW_FRAMES = 4,
    PREVIOUS_LEFT = 0xBD,
    PREVIOUS_RIGHT = 0xDD,
    NEXT_LEFT = 0xF5,
    NEXT_RIGHT = 0x115,
};

typedef struct { gpr caller_stack, targets[3], lists[3]; } AeroListTrio;

static AeroListTrio reserve_lists(recomp_context* ctx, int32_t frame_size) {
    AeroListTrio trio = {0, {ctx->r4, ctx->r5, ctx->r6}, {0}};
    trio.caller_stack = aero_guest_enter(ctx, frame_size);
    for (int i = 0; i < 3; ++i) trio.lists[i] = ADD32(trio.caller_stack, -4 - i * 4);
    return trio;
}

static void load_lists(uint8_t* rdram, const AeroListTrio* trio) {
    for (int i = 0; i < 3; ++i) MEM_W(0, trio->lists[i]) = MEM_W(0, trio->targets[i]);
}

static void close_lists(uint8_t* rdram, recomp_context* ctx, const AeroListTrio* trio) {
    for (int i = 0; i < 3; ++i) MEM_W(0, trio->targets[i]) = MEM_W(0, trio->lists[i]);
    ctx->r29 = trio->caller_stack;
}

static void call_with_lists(uint8_t* rdram, recomp_context* ctx, uint32_t function, const AeroListTrio* trio) {
    aero_menu_call(rdram, ctx, function, trio->lists[0], trio->lists[1], trio->lists[2]);
}

static void call_with_list(uint8_t* rdram, recomp_context* ctx, uint32_t function, gpr list) {
    aero_menu_call(rdram, ctx, function, list, ctx->r5, ctx->r6);
}

static int is_available(uint8_t* rdram, int32_t craft) {
    return MEM_BU(craft, AVAILABLE_CRAFT) == 1;
}

static void restore_starting_craft(uint8_t* rdram) {
    const uint32_t unlocked = (uint32_t)MEM_W(0, UNLOCKED_CRAFT);
    const uint32_t kept = unlocked & ((1u << CRAFT_COUNT_SHIFT) - 1);
    MEM_W(0, UNLOCKED_CRAFT) = (int32_t)(kept | (uint32_t)STARTING_CRAFT << CRAFT_BITS_SHIFT |
                                         (uint32_t)STARTING_CRAFT_COUNT << CRAFT_COUNT_SHIFT);
    MEM_B(0, NEW_UNLOCKS) = MEM_BU(0, NEW_UNLOCKS) + 1;
}

static void validate_unlocked_craft(uint8_t* rdram) {
    const uint32_t unlocked = (uint32_t)MEM_W(0, UNLOCKED_CRAFT);
    const uint32_t count = unlocked >> CRAFT_COUNT_SHIFT & 0xF;
    const int has_starting_craft = (unlocked >> CRAFT_BITS_SHIFT & STARTING_CRAFT) == STARTING_CRAFT;
    if (!has_starting_craft || count < STARTING_CRAFT_COUNT || count > CRAFT_COUNT) restore_starting_craft(rdram);
}

static void find_available_craft(uint8_t* rdram) {
    const int everything = MEM_BU(0, EXTRAS_UNLOCKED) != 0;
    for (int craft = 0; craft < CRAFT_COUNT; ++craft) {
        const uint32_t unlocked = (uint32_t)MEM_W(0, UNLOCKED_CRAFT) >> CRAFT_BITS_SHIFT;
        MEM_B(craft, AVAILABLE_CRAFT) = everything || (unlocked >> craft & 1) != 0;
    }
}

static void setup_craft_select(uint8_t* rdram) {
    enum { UNLIMITED_PLACE = 6 };
    static const AeroSprite k_sprites[] = {
        {96, 31, 48, 31, 75, 42, ASSET_8270(0x803993F0u), ASSET_8270(0x80399F98u)},
        {144, 14, 140, 14, 26, 74, ASSET_8270(0x8039A010u), ASSET_8270(0x8039A7F8u)},
        {96, 78, 48, 78, 26, 111, ASSET_8260(0x803A2968u), ASSET_8260(0x803A3810u)},
        {80, 7, 80, 7, 133, 119, ASSET_8260(0x8039E688u), ASSET_8260(0x8039E7A8u)},
        {16, 7, 16, 7, 122, 119, ASSET_8260(0x8039E7D0u), ASSET_8260(0x8039E810u)},
        {80, 10, 80, 10, 218, 116, ASSET_8280(0x80395F10u), ASSET_8280(0x803960A8u)},
        {64, 13, 64, 13, 128, 129, ASSET_8260(0x803A0900u), ASSET_8260(0x803A0AA8u)},
        {128, 50, 64, 50, 176, 128, ASSET_8260(0x8039FC60u), ASSET_8260(0x803A08E8u)},
        {96, 12, 96, 12, 128, 178, ASSET_8280(0x80395CA0u), ASSET_8280(0x80395EE8u)},
        {64, 4, 64, 4, 130, 172, ASSET_8270(0x80399310u), ASSET_8270(0x803993D8u)},
    };
    if (MEM_W(0, GAME_MODE) == GAME_TIME_ATTACK) MEM_B(SETUP_NEEDED_PLACE, RACE_SETUP) = UNLIMITED_PLACE;
    MEM_B(0, CRAFT_IS_CHOSEN) = 0;
    MEM_B(0, NEW_UNLOCKS) = 0;
    for (int i = 0; i < MENU_LENGTH(k_sprites); ++i) {
        aero_store_sprite(rdram, aero_sprite_slot(PAGE_SPRITES, i), &k_sprites[i]);
    }
    aero_store_color(rdram, MENU_FADE_COLOR, 0x000000FFu);
    aero_store_rect(rdram, MENU_SCREEN_RECT, (AeroRect){0, 0, 319, 239});
    MEM_W(0, PAGE_FIELD_CC) = 0;
    aero_guest_store_vector(rdram, LIGHT_POSITIONS, 0, (AeroVector){15.0f, 0.0f, -100.0f});
    aero_guest_store_vector(rdram, LIGHT_POSITIONS, 0xC, (AeroVector){-15.0f, 0.0f, -100.0f});
    for (int slot = 0; slot < CAROUSEL_SLOTS; ++slot) MEM_B(slot, SHOWN_CRAFT) = 0;
    validate_unlocked_craft(rdram);
    find_available_craft(rdram);
    MEM_B(0, SCROLL_DIRECTION) = 0;
}

void aero_setup_craft_select(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    setup_craft_select(rdram);
}

static void turn_model(uint8_t* rdram) {
    const float angle = (float)((double)aero_guest_load_f32(rdram, MODEL_ROTATION, 4) + 1.0);
    aero_guest_store_f32(rdram, MODEL_ROTATION, 4, (double)angle == 360.0 ? 0.0f : angle);
}

static void draw_model(uint8_t* rdram, recomp_context* ctx, gpr commands, gpr matrices, gpr vertices) {
    enum { FRAME = 0x128, PERSPECTIVE_NORMAL = 0x5A, PROJECTION = 0x9C, VERTICES = 0x11C, MATRICES = 0x120,
           COMMANDS = 0x124, MATRIX_SIZE = 0x40, MODEL_BRIGHTNESS = 0x96 };
    static const float k_field_of_view = 55.0f, k_aspect = 4.0f / 3.0f, k_near = 5.0f, k_far = 500.0f, k_scale = 3.8f;
    turn_model(rdram);
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr frame = ctx->r29;
    const gpr holder = ADD32(frame, COMMANDS);
    MEM_W(COMMANDS, frame) = MEM_W(0, commands);
    MEM_W(MATRICES, frame) = MEM_W(0, matrices);
    MEM_W(VERTICES, frame) = MEM_W(0, vertices);

    AeroDisplayList list = {rdram, MEM_W(0, holder)};
    aero_gfx_pipe_sync(&list);
    aero_gfx(&list, 0xBA001402u, 0);
    aero_gfx(&list, 0xBA001301u, 0x00080000u);
    aero_gfx(&list, 0x03800010u, (uint32_t)MODEL_VIEWPORT);
    aero_gfx_scissor(&list, (AeroRect){100, 8, 319, 172});
    MEM_W(0, holder) = (int32_t)list.cursor;

    aero_guest_store_f32(rdram, frame, 0x10, k_near);
    aero_guest_store_f32(rdram, frame, 0x14, k_far);
    aero_guest_store_f32(rdram, frame, 0x18, k_scale);
    aero_guest_call(rdram, ctx, AERO_PERSPECTIVE_F, ADD32(frame, PROJECTION), ADD32(frame, PERSPECTIVE_NORMAL),
                    aero_float_to_word(k_field_of_view), aero_float_to_word(k_aspect));
    const AeroMatrix view = aero_look_at_matrix((AeroVector){70.0f, 28.0f, 56.0f}, (AeroVector){0.0f, -3.0f, 0.0f},
                                                (AeroVector){0.0f, 1.0f, 0.0f});
    const AeroMatrix projection = aero_guest_load_matrix(rdram, ADD32(frame, PROJECTION));
    const AeroMatrix combined = aero_multiply_matrix(&view, &projection);
    aero_store_fixed_matrix(rdram, MEM_W(MATRICES, frame), &combined);

    list = (AeroDisplayList){rdram, MEM_W(0, holder)};
    aero_gfx(&list, 0xBC00000Eu, MEM_HU(PERSPECTIVE_NORMAL, frame));
    aero_gfx(&list, 0x01030040u, (uint32_t)MEM_W(MATRICES, frame));
    MEM_W(0, holder) = (int32_t)list.cursor;
    MEM_W(MATRICES, frame) = ADD32(MEM_W(MATRICES, frame), MATRIX_SIZE);

    MEM_W(0x10, frame) = (int32_t)MODEL_POSITION;
    MEM_W(0x14, frame) = (int32_t)MODEL_ROTATION;
    MEM_W(0x18, frame) = (int32_t)MODEL_SCALE;
    MEM_W(0x1C, frame) = 0;
    MEM_W(0x20, frame) = 1;
    MEM_W(0x24, frame) = MEM_B(SETUP_COLOR, RACE_SETUP);
    MEM_W(0x28, frame) = MODEL_BRIGHTNESS;
    aero_guest_call(rdram, ctx, DRAW_CRAFT_MODEL, holder, ADD32(frame, MATRICES), ADD32(frame, VERTICES),
                    MEM_B(SETUP_CRAFT, RACE_SETUP));
    list = (AeroDisplayList){rdram, MEM_W(0, holder)};
    aero_gfx_full_scissor(&list);

    MEM_W(0, commands) = (int32_t)list.cursor;
    MEM_W(0, matrices) = MEM_W(MATRICES, frame);
    MEM_W(0, vertices) = MEM_W(VERTICES, frame);
    ctx->r29 = caller_stack;
}

void aero_draw_selected_craft_model(uint8_t* rdram, recomp_context* ctx) {
    draw_model(rdram, ctx, ctx->r4, ctx->r5, ctx->r6);
}

static void pulse_nameplate(uint8_t* rdram) {
    enum { PERIOD = 30, GREEN_START = 0x5A, BLUE_START = 0x87, GREEN_STEP = 6, BLUE_STEP = 9 };
    const uint8_t phase = MEM_BU(0, NAMEPLATE_PHASE);
    if (phase < PERIOD && phase % 2 == 0) {
        MEM_B(1, NAMEPLATE_COLOR) = MEM_BU(1, NAMEPLATE_COLOR) - GREEN_STEP;
        MEM_B(2, NAMEPLATE_COLOR) = MEM_BU(2, NAMEPLATE_COLOR) - BLUE_STEP;
    }
    if (aero_next_phase(rdram, NAMEPLATE_PHASE, PERIOD) == PERIOD) {
        MEM_B(1, NAMEPLATE_COLOR) = GREEN_START;
        MEM_B(2, NAMEPLATE_COLOR) = (int8_t)BLUE_START;
    }
}

static void draw_nameplate(uint8_t* rdram, gpr holder) {
    enum { IMAGE_WIDTH = 128, HALF_WIDTH = 64, LAST_ROW = 114, LEFT = 9, TOP = 91, BOTTOM = 195 };
    static const AeroRegional k_combine_first = {0x11FE23u, 0x119623u};
    static const AeroRegional k_combine_second = {0xFFFFF3F9u, 0xFF2FFFFFu};
    static const AeroRegional k_pixels = ASSET_8280(0x803891D8u);
    pulse_nameplate(rdram);
    AeroDisplayList list = {rdram, MEM_W(0, holder)};
    aero_gfx_begin_tinted(&list, RENDER_BLENDED, (uint32_t)aero_regional(k_combine_first),
                          (uint32_t)aero_regional(k_combine_second));
    aero_gfx_prim_color(&list, (uint32_t)MEM_W(0, NAMEPLATE_COLOR));
    aero_gfx_sample_untinted(&list);
    for (int32_t x = 0; x < IMAGE_WIDTH; x += HALF_WIDTH) {
        aero_gfx_texture(&list, &(AeroTexture){TEXTURE_INTENSITY, 4, (uint32_t)aero_regional(k_pixels),
                                               TEXTURE_CLAMPED, IMAGE_WIDTH, x, 0, x + HALF_WIDTH - 1, LAST_ROW});
        aero_gfx_texture_rectangle(&list, x + LEFT, TOP, x + LEFT + HALF_WIDTH, BOTTOM, (uint32_t)x << 21,
                                   STEP_ONE_TEXEL);
    }
    MEM_W(0, holder) = (int32_t)list.cursor;
}

void aero_draw_craft_nameplate(uint8_t* rdram, recomp_context* ctx) {
    draw_nameplate(rdram, ctx->r4);
}

static void draw_maker_logo(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    enum { LOGO_A, LOGO_B, LOGO_C, LOGO_D, LOGO_E };
    static const struct { AeroRegional pixels, palette; } k_logos[] = {
        [LOGO_A] = {ASSET_8260(0x803A4478u), ASSET_8260(0x803A4978u)},
        [LOGO_B] = {ASSET_8260(0x803A3A28u), ASSET_8260(0x803A3F28u)},
        [LOGO_C] = {ASSET_8260(0x803A3F50u), ASSET_8260(0x803A4450u)},
        [LOGO_D] = {ASSET_8260(0x803A49A0u), ASSET_8260(0x803A4EA0u)},
        [LOGO_E] = {ASSET_8260(0x803A4EC8u), ASSET_8260(0x803A53C8u)},
    };
    static const uint8_t k_craft_logos[CRAFT_COUNT] = {
        LOGO_A, LOGO_B, LOGO_C, LOGO_A, LOGO_D, LOGO_E, LOGO_E, LOGO_C, LOGO_B, LOGO_D,
    };
    const AeroSpriteFrame frame = aero_open_sprite_list(rdram, ctx, holder);
    const uint8_t craft = MEM_BU(SETUP_CRAFT, RACE_SETUP);
    AeroSprite sprite = {48, 53, 48, 53, 43, 122, {0, 0}, {0, 0}};
    if (craft < CRAFT_COUNT) {
        sprite.pixels = k_logos[k_craft_logos[craft]].pixels;
        sprite.palette = k_logos[k_craft_logos[craft]].palette;
    }
    aero_store_sprite(rdram, frame.record, &sprite);
    aero_menu_call(rdram, ctx, DRAW_BLENDED_SPRITE, frame.list.holder, frame.record, 0);
    aero_close_list(rdram, ctx, frame.list);
}

void aero_draw_craft_maker_logo(uint8_t* rdram, recomp_context* ctx) {
    draw_maker_logo(rdram, ctx, ctx->r4);
}

static void draw_craft_picture(uint8_t* rdram, recomp_context* ctx, gpr holder, int32_t craft, int slot,
                               int32_t offset) {
    const uint32_t pixels = (uint32_t)MEM_W(craft * 4, CRAFT_PIXELS);
    const uint32_t palette = (uint32_t)MEM_W(craft * 4, CRAFT_PALETTES);
    const int16_t left = (int16_t)(MEM_HU(slot * 2, CAROUSEL_LEFTS) + offset);
    const AeroSprite sprite = {40, 25, 38, 25, left, CRAFT_PICTURE_TOP, {pixels, pixels}, {palette, palette}};
    aero_draw_sprite(rdram, ctx, DRAW_CRAFT_PICTURE, holder, &sprite);
}

static int fill_slots_before(uint8_t* rdram, recomp_context* ctx, gpr holder, int32_t craft, int slot) {
    for (; craft >= 0 && slot >= 0; craft = (int8_t)(craft - 1)) {
        if (!is_available(rdram, craft)) continue;
        if (slot != 0) draw_craft_picture(rdram, ctx, holder, craft, slot, 0);
        MEM_B(slot, SHOWN_CRAFT) = (int8_t)craft;
        --slot;
    }
    return slot;
}

static int fill_slots_after(uint8_t* rdram, recomp_context* ctx, gpr holder, int32_t craft, int slot, int slots) {
    for (; craft < CRAFT_COUNT && slot < slots; craft = (int8_t)(craft + 1)) {
        if (!is_available(rdram, craft)) continue;
        if (slot < slots - 1) draw_craft_picture(rdram, ctx, holder, craft, slot, 0);
        MEM_B(slot, SHOWN_CRAFT) = (int8_t)craft;
        ++slot;
    }
    return slot;
}

static void draw_carousel(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    const AeroListFrame list = aero_open_list(rdram, ctx, holder, 0);
    int slots = CAROUSEL_CHOSEN_SLOTS;
    if (MEM_BU(0, CRAFT_IS_CHOSEN) == 0) {
        slots = CAROUSEL_SLOTS;
        const int32_t previous = (int8_t)(MEM_B(SETUP_CRAFT, RACE_SETUP) - 1);
        const int slot = fill_slots_before(rdram, ctx, list.holder, previous, CAROUSEL_CENTER - 1);
        fill_slots_before(rdram, ctx, list.holder, CRAFT_COUNT - 1, slot);
    }
    const int slot = fill_slots_after(rdram, ctx, list.holder, MEM_B(SETUP_CRAFT, RACE_SETUP), CAROUSEL_CENTER, slots);
    fill_slots_after(rdram, ctx, list.holder, 0, slot, slots);
    aero_close_list(rdram, ctx, list);
}

void aero_draw_craft_carousel(uint8_t* rdram, recomp_context* ctx) {
    draw_carousel(rdram, ctx, ctx->r4);
}

static void draw_scrolling_carousel(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    enum { SCROLL_STEP = 11 };
    const AeroListFrame frame = aero_open_list(rdram, ctx, holder, 0);
    const int32_t direction = MEM_B(0, SCROLL_DIRECTION);
    const int16_t unset_offset = MEM_H(-8, frame.caller_stack);
    const int32_t distance = (MEM_BU(0, SCROLL_FRAME) + 1) * SCROLL_STEP;
    const int32_t offset = direction == 1 || direction == -1 ? direction * distance : unset_offset;
    AeroDisplayList list = aero_resume_list(rdram, frame);
    aero_gfx_scissor(&list, (AeroRect){127, 145, 297, 170});
    MEM_W(0, frame.holder) = (int32_t)list.cursor;
    for (int slot = 0; slot < CAROUSEL_SLOTS; ++slot) {
        draw_craft_picture(rdram, ctx, frame.holder, MEM_BU(slot, SHOWN_CRAFT), slot, offset);
    }
    list = aero_resume_list(rdram, frame);
    aero_gfx_full_scissor(&list);
    aero_finish_list(ctx, list, frame);
}

void aero_draw_scrolling_carousel(uint8_t* rdram, recomp_context* ctx) {
    draw_scrolling_carousel(rdram, ctx, ctx->r4);
}

static void draw_craft_description(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    enum { DESCRIPTION_SIZE = 0x630, PALETTE_OFFSET = 0x608 };
    static const uint32_t k_descriptions = 0x010063C8u;
    const AeroSpriteFrame frame = aero_open_sprite_list(rdram, ctx, holder);
    const uint8_t craft = MEM_BU(SETUP_CRAFT, RACE_SETUP);
    if (craft < CRAFT_COUNT) {
        const uint32_t pixels = k_descriptions + craft * DESCRIPTION_SIZE;
        const uint32_t palette = pixels + PALETTE_OFFSET;
        const AeroSprite sprite = {192, 16, 192, 16, 39, 200, {pixels, pixels}, {palette, palette}};
        aero_store_sprite(rdram, frame.record, &sprite);
    }
    aero_menu_call(rdram, ctx, DRAW_BLENDED_SPRITE, frame.list.holder, frame.record, 0);
    aero_close_list(rdram, ctx, frame.list);
}

void aero_draw_craft_description(uint8_t* rdram, recomp_context* ctx) {
    draw_craft_description(rdram, ctx, ctx->r4);
}

static void draw_craft_panel(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    static const AeroRegional k_palette = ASSET_8270(0x803992F8u);
    static const AeroRegional k_pixels = ASSET_8270(0x80399100u);
    const AeroListFrame frame = aero_open_list(rdram, ctx, holder, 0);
    aero_menu_call(rdram, ctx, BEGIN_PALETTE_TILE, frame.holder, 0, 0);
    AeroDisplayList list = aero_resume_list(rdram, frame);
    aero_gfx_enable_palette(&list);
    aero_gfx_load_palette(&list, k_palette);
    aero_gfx_texture(&list, &(AeroTexture){TEXTURE_PALETTE, 4, (uint32_t)aero_regional(k_pixels), TEXTURE_WRAPPED,
                                           16, 0, 0, 15, 61});
    aero_gfx_unit_rectangle(&list, (AeroRect){115, 51, 297, 113});
    aero_finish_list(ctx, list, frame);
}

void aero_draw_craft_panel(uint8_t* rdram, recomp_context* ctx) {
    draw_craft_panel(rdram, ctx, ctx->r4);
}

typedef struct { gpr left, right; int16_t rest_left, rest_right; } ArrowPlace;

static void rest_arrow(uint8_t* rdram, const ArrowPlace* arrow) {
    MEM_H(0, arrow->left) = arrow->rest_left;
    MEM_H(0, arrow->right) = arrow->rest_right;
}

static void nudge_arrow(uint8_t* rdram, const ArrowPlace* arrow, int32_t direction) {
    const uint8_t frame = MEM_BU(0, SCROLL_FRAME);
    if (frame < ARROW_FRAMES) {
        const int32_t step = frame < ARROW_FRAMES / 2 ? direction : -direction;
        MEM_H(0, arrow->left) = (int16_t)(MEM_HU(0, arrow->left) + step);
        MEM_H(0, arrow->right) = (int16_t)(MEM_HU(0, arrow->right) + step);
    }
    if (aero_next_phase(rdram, SCROLL_FRAME, ARROW_FRAMES) == ARROW_FRAMES) {
        rest_arrow(rdram, arrow);
        MEM_B(0, SCROLL_DIRECTION) = 0;
    }
}

static void move_arrows(uint8_t* rdram) {
    const ArrowPlace previous = {PREVIOUS_ARROW_LEFT, PREVIOUS_ARROW_RIGHT, PREVIOUS_LEFT, PREVIOUS_RIGHT};
    const ArrowPlace next = {NEXT_ARROW_LEFT, NEXT_ARROW_RIGHT, NEXT_LEFT, NEXT_RIGHT};
    const int32_t direction = MEM_B(0, SCROLL_DIRECTION);
    if (direction == 1) {
        nudge_arrow(rdram, &previous, -1);
        rest_arrow(rdram, &next);
    } else if (direction == -1) {
        nudge_arrow(rdram, &next, 1);
        rest_arrow(rdram, &previous);
    }
}

static void draw_arrows(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    enum { TOP = 146, BOTTOM = 169, WIDTH = 32, HEIGHT = 23, MIRRORED = 31 * 32 };
    static const AeroRegional k_palette = ASSET_8260(0x8039F908u);
    static const AeroRegional k_pixels = ASSET_8260(0x8039F790u);
    const AeroListFrame frame = aero_open_list(rdram, ctx, holder, 0);
    move_arrows(rdram);
    aero_menu_call(rdram, ctx, BEGIN_BLENDED_PALETTE_TILE, frame.holder, 0, 0);
    AeroDisplayList list = aero_resume_list(rdram, frame);
    aero_gfx_palette(&list, (uint32_t)aero_regional(k_palette));
    aero_gfx_load_picture(&list, TEXTURE_PALETTE, 4, (uint32_t)aero_regional(k_pixels), WIDTH, HEIGHT);
    aero_gfx_texture_rectangle(&list, MEM_HU(0, PREVIOUS_ARROW_LEFT), TOP, MEM_HU(0, PREVIOUS_ARROW_RIGHT), BOTTOM, 0,
                               STEP_ONE_TEXEL);
    aero_gfx_texture_rectangle(&list, MEM_HU(0, NEXT_ARROW_LEFT), TOP, MEM_HU(0, NEXT_ARROW_RIGHT), BOTTOM,
                               (uint32_t)MIRRORED << 16, STEP_MIRRORED);
    aero_finish_list(ctx, list, frame);
}

void aero_draw_craft_arrows(uint8_t* rdram, recomp_context* ctx) {
    draw_arrows(rdram, ctx, ctx->r4);
}

static void draw_page_sprite(uint8_t* rdram, recomp_context* ctx, uint32_t draw, gpr holder, int sprite) {
    aero_menu_call(rdram, ctx, draw, holder, aero_sprite_slot(PAGE_SPRITES, sprite), 0);
}

static void draw_craft_page(uint8_t* rdram, recomp_context* ctx, const AeroListTrio* trio) {
    const gpr holder = trio->lists[0];
    draw_craft_panel(rdram, ctx, holder);
    call_with_list(rdram, ctx, DRAW_TITLE, holder);
    draw_page_sprite(rdram, ctx, DRAW_DEEP_SPRITE, holder, 0);
    draw_page_sprite(rdram, ctx, DRAW_DEEP_TILE, holder, 1);
    draw_nameplate(rdram, holder);
    call_with_list(rdram, ctx, DRAW_SIDE, holder);
    draw_page_sprite(rdram, ctx, DRAW_BLENDED_SPRITE, holder, 2);
    draw_maker_logo(rdram, ctx, holder);
    draw_page_sprite(rdram, ctx, DRAW_SPRITE, holder, 4);
    draw_page_sprite(rdram, ctx, DRAW_SPRITE, holder, 3);
    draw_page_sprite(rdram, ctx, DRAW_SPRITE, holder, 5);
    if (MEM_B(0, SCROLL_DIRECTION) != 0) draw_scrolling_carousel(rdram, ctx, holder);
    else draw_carousel(rdram, ctx, holder);
    draw_page_sprite(rdram, ctx, DRAW_BLENDED_SPRITE, holder, 7);
    call_with_list(rdram, ctx, DRAW_SHADE, holder);
    draw_page_sprite(rdram, ctx, DRAW_BLENDED_SPRITE, holder, 6);
    draw_page_sprite(rdram, ctx, DRAW_SPRITE, holder, 8);
    draw_page_sprite(rdram, ctx, DRAW_SPRITE, holder, 9);
    if (MEM_BU(0, PAGE_FADED_IN) != 0) draw_craft_description(rdram, ctx, holder);
    if (MEM_BU(0, CRAFT_CHOSEN) != 0) call_with_list(rdram, ctx, DRAW_PROMPT, holder);
    else draw_arrows(rdram, ctx, holder);
    call_with_list(rdram, ctx, CYCLE_CRAFT_PAINT, holder);
    draw_model(rdram, ctx, holder, trio->lists[1], trio->lists[2]);
}

static gpr fade_page(uint8_t* rdram, recomp_context* ctx, int fade_in) {
    return aero_menu_query(rdram, ctx, FADE_COLOR, MENU_FADE_COLOR, FADE_SECONDS, fade_in);
}

static void reset_craft_page(uint8_t* rdram) {
    aero_guest_store_f32(rdram, MODEL_ROTATION, 8, 0.0f);
    aero_guest_store_f32(rdram, MODEL_ROTATION, 4, 0.0f);
    MEM_B(0, MUSIC_FADED) = 0;
    MEM_B(0, CRAFT_CHOSEN) = 0;
    MEM_B(0, CRAFT_CONFIRMED) = 0;
    MEM_B(0, PAGE_FADED_IN) = 0;
    MEM_B(0, PAGE_SETUP_PENDING) = 1;
    MEM_B(0, PAGE_KEPT) = 1;
    MEM_B(0, CRAFT_IS_CHOSEN) = 0;
}

static void read_craft_buttons(uint8_t* rdram, recomp_context* ctx) {
    if (aero_is_menu_pressed(rdram, MENU_BUTTON_A | MENU_BUTTON_Z)) {
        if (MEM_BU(0, CRAFT_CHOSEN) == 0) {
            MEM_B(0, CRAFT_CHOSEN) = 1;
            MEM_B(0, CRAFT_IS_CHOSEN) = 1;
            MEM_B(0, SCROLL_DIRECTION) = 0;
        } else {
            MEM_B(0, CRAFT_CONFIRMED) = 1;
        }
        aero_play_menu_sound(rdram, ctx, SOUND_ACCEPT);
    } else if (aero_is_menu_pressed(rdram, MENU_BUTTON_B)) {
        if (MEM_BU(0, CRAFT_CHOSEN) != 0) {
            MEM_B(0, CRAFT_CHOSEN) = 0;
            MEM_B(0, CRAFT_IS_CHOSEN) = 0;
        } else {
            MEM_B(0, PAGE_KEPT) = 0;
        }
        aero_play_menu_sound(rdram, ctx, SOUND_BACK);
    }
}

static void fade_craft_page_in(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    MEM_B(0, PAGE_FADED_IN) = (int8_t)fade_page(rdram, ctx, 1);
    if (MEM_BU(0, FIRST_FADE_PENDING) != 0) call_with_list(rdram, ctx, COVER_CRAFT_SELECT, holder);
    else aero_fill_menu_screen(rdram, ctx, holder);
    if (MEM_BU(0, PAGE_FADED_IN) != 0) MEM_B(0, FIRST_FADE_PENDING) = 0;
}

static void leave_for_next_page(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    if (fade_page(rdram, ctx, 0) != 0) {
        reset_craft_page(rdram);
        if (MEM_W(0, GAME_MODE) == GAME_TIME_ATTACK) {
            MEM_W(0, SETUP_PAGE) = PAGE_LAUNCH;
        } else {
            MEM_B(0, COURSE_PAGE_FIELD_1) = 0;
            MEM_B(0, COURSE_PAGE_FIELD_2) = 0;
            MEM_W(0, SETUP_PAGE) = PAGE_COURSE;
        }
    }
    call_with_list(rdram, ctx, COVER_CRAFT_SELECT, holder);
}

static void leave_for_title(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    if (MEM_BU(0, MUSIC_FADED) == 0) MEM_B(0, MUSIC_FADED) = (int8_t)aero_fade_music_out(rdram, ctx, 0.1f);
    const gpr finished = fade_page(rdram, ctx, 0);
    MEM_W(0, LEAVING_TO_TITLE) = (int32_t)finished;
    if (finished != 0) {
        reset_craft_page(rdram);
        MEM_W(0, SCENE_REQUESTED) = SCENE_TITLE;
    }
    aero_fill_menu_screen(rdram, ctx, holder);
}

void aero_run_craft_select(uint8_t* rdram, recomp_context* ctx) {
    const AeroListTrio trio = reserve_lists(ctx, CRAFT_PAGE_FRAME);
    if (MEM_BU(0, PAGE_SETUP_PENDING) != 0) {
        setup_craft_select(rdram);
        MEM_B(0, PAGE_SETUP_PENDING) = 0;
    }
    if (MEM_BU(0, CRAFT_CONFIRMED) == 0 && MEM_BU(0, CRAFT_CHOSEN) == 0) {
        call_with_list(rdram, ctx, STEP_CRAFT, ctx->r4);
    }
    load_lists(rdram, &trio);
    draw_craft_page(rdram, ctx, &trio);
    if (MEM_BU(0, CRAFT_CONFIRMED) == 0) {
        read_craft_buttons(rdram, ctx);
        if (MEM_BU(0, PAGE_FADED_IN) == 0) fade_craft_page_in(rdram, ctx, trio.lists[0]);
    } else {
        leave_for_next_page(rdram, ctx, trio.lists[0]);
    }
    if (MEM_BU(0, PAGE_KEPT) == 0) leave_for_title(rdram, ctx, trio.lists[0]);
    close_lists(rdram, ctx, &trio);
}

static void restart_setup_menu(uint8_t* rdram, recomp_context* ctx) {
    enum { PREVIEW_VOICE = 4, OPTION_VOICE = 5 };
    MEM_H(0, MUSIC_VOLUME_LEVEL) = MUSIC_FULL_VOLUME;
    for (int voice = PREVIEW_VOICE; voice <= OPTION_VOICE; ++voice) {
        const gpr record = ADD32(SOUND_VOICES, voice * VOICE_SIZE);
        MEM_H(VOICE_VOLUME, record) = MUSIC_FULL_VOLUME;
        MEM_W(VOICE_PITCH, record) = PITCH_NORMAL;
    }
    aero_menu_call(rdram, ctx, START_MUSIC, MUSIC_SELECT, 0, 0);
    MEM_W(0, SETUP_PAGE) = PAGE_CRAFT;
    MEM_W(0, LEAVING_TO_TITLE) = 0;
    MEM_B(0, MENU_RESTART_PENDING) = 0;
}

static void run_setup_page(uint8_t* rdram, recomp_context* ctx, const AeroListTrio* trio) {
    switch (MEM_W(0, SETUP_PAGE)) {
        case PAGE_CRAFT:
            if (MEM_W(0, GAME_MODE) == GAME_VERSUS) {
                call_with_lists(rdram, ctx, RUN_VERSUS_SELECT, trio);
            } else {
                ctx->r4 = trio->lists[0];
                ctx->r5 = trio->lists[1];
                ctx->r6 = trio->lists[2];
                aero_run_craft_select(rdram, ctx);
            }
            break;
        case PAGE_COURSE:
        case PAGE_FIELD_2:
        case PAGE_FIELD_5: call_with_lists(rdram, ctx, RUN_COURSE_SELECT, trio); break;
        case PAGE_GHOST: call_with_lists(rdram, ctx, RUN_GHOST_SELECT, trio); break;
        case PAGE_LAUNCH: call_with_lists(rdram, ctx, DRAW_CRAFT_LAUNCH, trio); break;
        default: break;
    }
}

void aero_run_race_setup(uint8_t* rdram, recomp_context* ctx) {
    const AeroListTrio trio = reserve_lists(ctx, MENU_FRAME);
    if (MEM_BU(0, MENU_RESTART_PENDING) != 0) restart_setup_menu(rdram, ctx);
    load_lists(rdram, &trio);
    run_setup_page(rdram, ctx, &trio);
    close_lists(rdram, ctx, &trio);
    if (MEM_W(0, LEAVING_TO_TITLE) != 0) MEM_B(0, MENU_RESTART_PENDING) = 1;
}

void aero_run_main_menu(uint8_t* rdram, recomp_context* ctx) {
    const AeroListTrio trio = reserve_lists(ctx, MENU_FRAME);
    load_lists(rdram, &trio);
    call_with_list(rdram, ctx, READ_MENU_PADS, ctx->r4);
    call_with_list(rdram, ctx, LAYOUT_MENU_BACKGROUND, ctx->r4);
    call_with_list(rdram, ctx, LAYOUT_MENU_HEADING, ctx->r4);
    call_with_list(rdram, ctx, DRAW_MENU_BACKGROUND, trio.lists[0]);
    call_with_list(rdram, ctx, DRAW_MENU_HEADING, trio.lists[0]);
    const uint32_t mode = (uint32_t)MEM_W(0, GAME_MODE);
    if (mode <= GAME_VERSUS) {
        ctx->r4 = trio.lists[0];
        ctx->r5 = trio.lists[1];
        ctx->r6 = trio.lists[2];
        aero_run_race_setup(rdram, ctx);
    } else if (mode == GAME_SETTINGS) {
        call_with_lists(rdram, ctx, RUN_SETTINGS_MENU, &trio);
    } else if (mode == GAME_RECORDS) {
        call_with_list(rdram, ctx, RUN_RECORDS_MENU, trio.lists[0]);
    }
    call_with_list(rdram, ctx, KEEP_MENU_DIRECTION, ctx->r4);
    close_lists(rdram, ctx, &trio);
}

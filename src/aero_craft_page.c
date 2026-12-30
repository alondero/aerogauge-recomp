#include "aero_guest_math.h"
#include "aero_menu_tile.h"
#include "aero_race_options.h"
#include "aero_save_layout.h"

#define FADE_SECONDS           0x3E4CCCCD

enum {
    CRAFT_PICTURE_TOP = 0x91,
    CAROUSEL_SLOTS = 6,
    CAROUSEL_CHOSEN_SLOTS = 5,
    CAROUSEL_CENTER = 3,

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

enum {
    PAGE_HEADING,
    PAGE_BUTTON_HELP,
    PAGE_CHART_AXES,
    PAGE_PERFORMANCE_LABEL,
    PAGE_PERFORMANCE_MARKER,
    PAGE_ENTRY_LABEL,
    PAGE_MOVE_STICK_HINT,
    PAGE_CAROUSEL_FRAME,
    PAGE_NOTE,
    PAGE_MARK_LABEL,
    PAGE_SPRITE_COUNT,
};

enum { POOL_DISPLAY = 0, POOL_MATRICES = 1, POOL_LIGHTS = 2, POOLS = 3 };

typedef struct { gpr caller_stack, targets[POOLS], lists[POOLS]; } AeroListTrio;

static AeroListTrio reserve_lists(recomp_context* ctx, int32_t frame_size) {
    AeroListTrio trio = {0, {ctx->r4, ctx->r5, ctx->r6}, {0}};
    trio.caller_stack = aero_guest_enter(ctx, frame_size);
    for (int i = 0; i < POOLS; ++i) trio.lists[i] = ADD32(trio.caller_stack, LIST_HOLDER - i * LIST_HOLDER_SIZE);
    return trio;
}

static void load_lists(uint8_t* rdram, const AeroListTrio* trio) {
    for (int i = 0; i < POOLS; ++i) POINTEE_W(trio->lists[i]) = POINTEE_W(trio->targets[i]);
}

static void close_lists(uint8_t* rdram, recomp_context* ctx, const AeroListTrio* trio) {
    for (int i = 0; i < POOLS; ++i) POINTEE_W(trio->targets[i]) = POINTEE_W(trio->lists[i]);
    ctx->r29 = trio->caller_stack;
}

static void call_with_lists(uint8_t* rdram, recomp_context* ctx, uint32_t function, const AeroListTrio* trio) {
    aero_menu_call(rdram, ctx, function, trio->lists[POOL_DISPLAY], trio->lists[POOL_MATRICES],
                   trio->lists[POOL_LIGHTS]);
}

static void call_with_list(uint8_t* rdram, recomp_context* ctx, uint32_t function, gpr list) {
    aero_menu_call(rdram, ctx, function, list, ctx->r5, ctx->r6);
}

static int is_available(uint8_t* rdram, int32_t craft) {
    return MEM_BU(craft, CRAFTS_AVAILABLE) == 1;
}

static void restore_starting_craft(uint8_t* rdram) {
    const uint32_t unlocked = (uint32_t)GLOBAL_W(UNLOCKED_CRAFTS);
    const uint32_t kept = unlocked & ((1u << CRAFT_UNLOCK_COUNT_SHIFT) - 1);
    GLOBAL_W(UNLOCKED_CRAFTS) = (int32_t)(kept | (uint32_t)STARTING_CRAFTS << CRAFT_UNLOCK_SHIFT |
                                         (uint32_t)STARTING_CRAFT_COUNT << CRAFT_UNLOCK_COUNT_SHIFT);
    GLOBAL_B(NEW_UNLOCKS) = GLOBAL_BU(NEW_UNLOCKS) + 1;
}

static void validate_unlocked_craft(uint8_t* rdram) {
    const uint32_t unlocked = (uint32_t)GLOBAL_W(UNLOCKED_CRAFTS);
    const uint32_t count = unlocked >> CRAFT_UNLOCK_COUNT_SHIFT & CRAFT_UNLOCK_COUNT_MASK;
    const int has_starting_craft = (unlocked >> CRAFT_UNLOCK_SHIFT & STARTING_CRAFTS) == STARTING_CRAFTS;
    if (!has_starting_craft || count < STARTING_CRAFT_COUNT || count > CRAFT_COUNT) restore_starting_craft(rdram);
}

static void find_available_craft(uint8_t* rdram) {
    const int everything = GLOBAL_BU(MENU_UNLOCK_ALL) != 0 || aero_unlocks_everything();
    for (int craft = 0; craft < CRAFT_COUNT; ++craft) {
        const uint32_t unlocked = (uint32_t)GLOBAL_W(UNLOCKED_CRAFTS) >> CRAFT_UNLOCK_SHIFT;
        MEM_B(craft, CRAFTS_AVAILABLE) = everything || (unlocked >> craft & 1) != 0;
    }
}

static void setup_craft_select(uint8_t* rdram) {
    enum { UNLIMITED_PLACE = 6, FIRST_CRAFT = 0x00, SECOND_CRAFT = 0x0C };
    static const AeroSprite k_sprites[PAGE_SPRITE_COUNT] = {
        [PAGE_HEADING] = {96, 31, 48, 31, 75, 42, IMAGE_MACHINE_SELECT_HEADING, PALETTE_MACHINE_SELECT_HEADING},
        [PAGE_BUTTON_HELP] = {144, 14, 140, 14, 26, 74, IMAGE_WIDE_BUTTON_HELP, PALETTE_WIDE_BUTTON_HELP},
        [PAGE_CHART_AXES] = {96, 78, 48, 78, 26, 111, IMAGE_CHART_AXIS_NAMES, PALETTE_CHART_AXIS_NAMES},
        [PAGE_PERFORMANCE_LABEL] = {80, 7, 80, 7, 133, 119, IMAGE_PERFORMANCE_LABEL, PALETTE_PERFORMANCE_LABEL},
        [PAGE_PERFORMANCE_MARKER] = {16, 7, 16, 7, 122, 119, IMAGE_PERFORMANCE_MARKER, PALETTE_PERFORMANCE_MARKER},
        [PAGE_ENTRY_LABEL] = {80, 10, 80, 10, 218, 116, IMAGE_ENTRY_MACHINE_LABEL, PALETTE_ENTRY_MACHINE_LABEL},
        [PAGE_MOVE_STICK_HINT] = {64, 13, 64, 13, 128, 129, IMAGE_MOVE_STICK_HINT, PALETTE_MOVE_STICK_HINT},
        [PAGE_CAROUSEL_FRAME] = {128, 50, 64, 50, 176, 128, IMAGE_CAROUSEL_FRAME, PALETTE_CAROUSEL_FRAME},
        [PAGE_NOTE] = {96, 12, 96, 12, 128, 178, IMAGE_MACHINE_SELECT_NOTE, PALETTE_MACHINE_SELECT_NOTE},
        [PAGE_MARK_LABEL] = {64, 4, 64, 4, 130, 172, IMAGE_MACHINE_MARK_LABEL, PALETTE_MACHINE_MARK_LABEL},
    };
    if (GLOBAL_W(MENU_MODE) == MENU_MODE_CHAMPIONSHIP) MEM_B(SETUP_NEEDED_PLACE, RACE_SETUP) = UNLIMITED_PLACE;
    GLOBAL_B(CRAFT_IS_CHOSEN) = 0;
    GLOBAL_B(NEW_UNLOCKS) = 0;
    for (int i = 0; i < PAGE_SPRITE_COUNT; ++i) {
        aero_store_sprite(rdram, aero_sprite_slot(PAGE_SPRITES, i), &k_sprites[i]);
    }
    aero_store_color(rdram, MENU_FADE_COLOR, 0x000000FFu);
    aero_store_rect(rdram, MENU_SCREEN_RECT, (AeroRect){0, 0, 319, 239});
    GLOBAL_W(LAUNCH_STAGE) = 0;
    aero_guest_store_vector(rdram, LAUNCH_POSITIONS, FIRST_CRAFT, (AeroVector){15.0f, 0.0f, -100.0f});
    aero_guest_store_vector(rdram, LAUNCH_POSITIONS, SECOND_CRAFT, (AeroVector){-15.0f, 0.0f, -100.0f});
    for (int slot = 0; slot < CAROUSEL_SLOTS; ++slot) ELEMENT_B(CRAFT_CAROUSEL_SLOTS, slot) = 0;
    validate_unlocked_craft(rdram);
    find_available_craft(rdram);
    GLOBAL_B(CRAFT_PAGE_SCROLL_DIRECTION) = 0;
}

void aero_setup_craft_select(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    setup_craft_select(rdram);
}

static void turn_model(uint8_t* rdram) {
    const float angle = (float)((double)aero_guest_load_f32(rdram, CRAFT_MODEL_ROTATION, VECTOR_Y) + 1.0);
    aero_guest_store_f32(rdram, CRAFT_MODEL_ROTATION, VECTOR_Y, (double)angle == 360.0 ? 0.0f : angle);
}

static void draw_model(uint8_t* rdram, recomp_context* ctx, gpr commands, gpr matrices, gpr lights) {
    enum { FRAME = 0x128, PERSPECTIVE_NORMAL = 0x5A, PROJECTION = 0x9C, LIGHTS = 0x11C, MATRICES = 0x120,
           COMMANDS = 0x124, OPAQUE_CRAFT_ALPHA = 150 };
    static const float k_field_of_view = 55.0f, k_aspect = 4.0f / 3.0f, k_near = 5.0f, k_far = 500.0f, k_scale = 3.8f;
    turn_model(rdram);
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr frame = ctx->r29;
    const gpr holder = ADD32(frame, COMMANDS);
    MEM_W(COMMANDS, frame) = POINTEE_W(commands);
    MEM_W(MATRICES, frame) = POINTEE_W(matrices);
    MEM_W(LIGHTS, frame) = POINTEE_W(lights);

    AeroDisplayList list = {rdram, POINTEE_W(holder)};
    aero_gfx_pipe_sync(&list);
    aero_gfx(&list, GFX_SET_CYCLE_TYPE, CYCLE_TYPE_ONE);
    aero_gfx(&list, GFX_SET_TEXTURE_PERSPECTIVE, TEXTURE_PERSPECTIVE_ON);
    aero_gfx(&list, GFX_SET_VIEWPORT, (uint32_t)MODEL_VIEWPORT);
    aero_gfx_scissor(&list, (AeroRect){100, 8, 319, 172});
    POINTEE_W(holder) = (int32_t)list.cursor;

    aero_guest_store_f32(rdram, frame, PERSPECTIVE_NEAR, k_near);
    aero_guest_store_f32(rdram, frame, PERSPECTIVE_FAR, k_far);
    aero_guest_store_f32(rdram, frame, PERSPECTIVE_SCALE, k_scale);
    aero_guest_call(rdram, ctx, AERO_ENTRY(guPerspectiveF), ADD32(frame, PROJECTION), ADD32(frame, PERSPECTIVE_NORMAL),
                    aero_float_to_word(k_field_of_view), aero_float_to_word(k_aspect));
    const AeroMatrix view = aero_look_at_matrix((AeroVector){70.0f, 28.0f, 56.0f}, (AeroVector){0.0f, -3.0f, 0.0f},
                                                (AeroVector){0.0f, 1.0f, 0.0f});
    const AeroMatrix projection = aero_guest_load_matrix(rdram, ADD32(frame, PROJECTION));
    const AeroMatrix combined = aero_multiply_matrix(&view, &projection);
    aero_store_fixed_matrix(rdram, MEM_W(MATRICES, frame), &combined);

    list = (AeroDisplayList){rdram, POINTEE_W(holder)};
    aero_gfx(&list, GFX_SET_PERSPECTIVE_SCALE, MEM_HU(PERSPECTIVE_NORMAL, frame));
    aero_gfx(&list, GFX_LOAD_PROJECTION_MATRIX, (uint32_t)MEM_W(MATRICES, frame));
    POINTEE_W(holder) = (int32_t)list.cursor;
    MEM_W(MATRICES, frame) = ADD32(MEM_W(MATRICES, frame), MATRIX_SIZE);

    MEM_W(DRAW_MODEL_POSITION, frame) = (int32_t)CRAFT_MODEL_POSITION;
    MEM_W(DRAW_MODEL_ROTATION, frame) = (int32_t)CRAFT_MODEL_ROTATION;
    MEM_W(DRAW_MODEL_SHADOW_POSITION, frame) = (int32_t)CRAFT_MODEL_SHADOW_POSITION;
    MEM_W(DRAW_MODEL_FLAGS, frame) = 0;
    MEM_W(DRAW_MODEL_HAS_SHADOW, frame) = 1;
    MEM_W(DRAW_MODEL_PAINT, frame) = MEM_B(SETUP_PAINT, RACE_SETUP);
    MEM_W(DRAW_MODEL_ALPHA, frame) = OPAQUE_CRAFT_ALPHA;
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_draw_car_model), holder, ADD32(frame, MATRICES), ADD32(frame, LIGHTS),
                    MEM_B(SETUP_CRAFT, RACE_SETUP));
    list = (AeroDisplayList){rdram, POINTEE_W(holder)};
    aero_gfx_full_scissor(&list);

    POINTEE_W(commands) = (int32_t)list.cursor;
    POINTEE_W(matrices) = MEM_W(MATRICES, frame);
    POINTEE_W(lights) = MEM_W(LIGHTS, frame);
    ctx->r29 = caller_stack;
}

void aero_draw_selected_craft_model(uint8_t* rdram, recomp_context* ctx) {
    draw_model(rdram, ctx, ctx->r4, ctx->r5, ctx->r6);
}

static void pulse_ring(uint8_t* rdram) {
    enum { PERIOD = 30, GREEN_START = 0x5A, BLUE_START = 0x87, GREEN_STEP = 6, BLUE_STEP = 9 };
    const uint8_t phase = GLOBAL_BU(CRAFT_SELECT_RING_PHASE);
    if (phase < PERIOD && phase % 2 == 0) {
        MEM_B(MENU_COLOR_GREEN, CRAFT_SELECT_RING_COLOR) =
            MEM_BU(MENU_COLOR_GREEN, CRAFT_SELECT_RING_COLOR) - GREEN_STEP;
        MEM_B(MENU_COLOR_BLUE, CRAFT_SELECT_RING_COLOR) =
            MEM_BU(MENU_COLOR_BLUE, CRAFT_SELECT_RING_COLOR) - BLUE_STEP;
    }
    if (aero_next_phase(rdram, CRAFT_SELECT_RING_PHASE, PERIOD) == PERIOD) {
        MEM_B(MENU_COLOR_GREEN, CRAFT_SELECT_RING_COLOR) = GREEN_START;
        MEM_B(MENU_COLOR_BLUE, CRAFT_SELECT_RING_COLOR) = (int8_t)BLUE_START;
    }
}

static void draw_ring(uint8_t* rdram, gpr holder) {
    enum { IMAGE_WIDTH = 128, HALF_WIDTH = 64, LAST_ROW = 114, LEFT = 9, TOP = 91, BOTTOM = 195 };
    static const AeroRegional k_combine_first = {GFX_TINT_COLOR - GFX_SET_COMBINE,
                                                   COMBINE_TEXTURE_BY_PRIMITIVE_COLORS - GFX_SET_COMBINE};
    static const AeroRegional k_combine_second = {GFX_KEEP_TEXTURE_ALPHA, COMBINE_TEXTURE_BY_PRIMITIVE_ALPHAS};
    static const AeroRegional k_pixels = IMAGE_TURBINE_RING;
    pulse_ring(rdram);
    AeroDisplayList list = {rdram, POINTEE_W(holder)};
    aero_gfx_begin_tinted(&list, RENDER_BLENDED, (uint32_t)aero_regional(k_combine_first),
                          (uint32_t)aero_regional(k_combine_second));
    aero_gfx_prim_color(&list, (uint32_t)GLOBAL_W(CRAFT_SELECT_RING_COLOR));
    aero_gfx_sample_untinted(&list);
    for (int32_t x = 0; x < IMAGE_WIDTH; x += HALF_WIDTH) {
        aero_gfx_texture(&list, &(AeroTexture){TEXTURE_INTENSITY, 4, (uint32_t)aero_regional(k_pixels),
                                               TEXTURE_CLAMPED, IMAGE_WIDTH, x, 0, x + HALF_WIDTH - 1, LAST_ROW});
        aero_gfx_texture_rectangle(&list, x + LEFT, TOP, x + LEFT + HALF_WIDTH, BOTTOM, TEXTURE_ACROSS(x),
                                   STEP_ONE_TEXEL);
    }
    POINTEE_W(holder) = (int32_t)list.cursor;
}

void aero_draw_craft_ring(uint8_t* rdram, recomp_context* ctx) {
    draw_ring(rdram, ctx->r4);
}

static void draw_performance_chart(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    enum { CONTROL_PAD, INTERCEPTOR, HORNET, SHREDDER, BLACK_LIGHTNING };
    static const struct { AeroRegional pixels, palette; } k_charts[] = {
        [CONTROL_PAD] = {IMAGE_CHART_CONTROL_PAD, PALETTE_CHART_CONTROL_PAD},
        [INTERCEPTOR] = {IMAGE_CHART_INTERCEPTOR, PALETTE_CHART_INTERCEPTOR},
        [HORNET] = {IMAGE_CHART_HORNET, PALETTE_CHART_HORNET},
        [SHREDDER] = {IMAGE_CHART_SHREDDER, PALETTE_CHART_SHREDDER},
        [BLACK_LIGHTNING] = {IMAGE_CHART_BLACK_LIGHTNING, PALETTE_CHART_BLACK_LIGHTNING},
    };
    static const uint8_t k_craft_charts[CRAFT_COUNT] = {
        CONTROL_PAD, INTERCEPTOR, HORNET, CONTROL_PAD, SHREDDER,
        BLACK_LIGHTNING, BLACK_LIGHTNING, HORNET, INTERCEPTOR, SHREDDER,
    };
    const AeroSpriteFrame frame = aero_open_sprite_list(rdram, ctx, holder);
    const uint8_t craft = MEM_BU(SETUP_CRAFT, RACE_SETUP);
    AeroSprite sprite = {48, 53, 48, 53, 43, 122, {0, 0}, {0, 0}};
    if (craft < CRAFT_COUNT) {
        sprite.pixels = k_charts[k_craft_charts[craft]].pixels;
        sprite.palette = k_charts[k_craft_charts[craft]].palette;
    }
    aero_store_sprite(rdram, frame.record, &sprite);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_draw_blended_sprite), frame.list.holder, frame.record, 0);
    aero_close_list(rdram, ctx, frame.list);
}

void aero_draw_craft_chart(uint8_t* rdram, recomp_context* ctx) {
    draw_performance_chart(rdram, ctx, ctx->r4);
}

static void draw_craft_picture(uint8_t* rdram, recomp_context* ctx, gpr holder, int32_t craft, int slot,
                               int32_t offset) {
    const uint32_t pixels = (uint32_t)ELEMENT_W(CRAFT_PIXELS, craft);
    const uint32_t palette = (uint32_t)ELEMENT_W(CRAFT_PALETTES, craft);
    const int16_t left = (int16_t)(ELEMENT_HU(CAROUSEL_LEFTS, slot) + offset);
    const AeroSprite sprite = {40, 25, 38, 25, left, CRAFT_PICTURE_TOP, {pixels, pixels}, {palette, palette}};
    aero_draw_sprite(rdram, ctx, AERO_ENTRY(aero_draw_palette_picture), holder, &sprite);
}

static int fill_slots_before(uint8_t* rdram, recomp_context* ctx, gpr holder, int32_t craft, int slot) {
    for (; craft >= 0 && slot >= 0; craft = (int8_t)(craft - 1)) {
        if (!is_available(rdram, craft)) continue;
        if (slot != 0) draw_craft_picture(rdram, ctx, holder, craft, slot, 0);
        ELEMENT_B(CRAFT_CAROUSEL_SLOTS, slot) = (int8_t)craft;
        --slot;
    }
    return slot;
}

static int fill_slots_after(uint8_t* rdram, recomp_context* ctx, gpr holder, int32_t craft, int slot, int slots) {
    for (; craft < CRAFT_COUNT && slot < slots; craft = (int8_t)(craft + 1)) {
        if (!is_available(rdram, craft)) continue;
        if (slot < slots - 1) draw_craft_picture(rdram, ctx, holder, craft, slot, 0);
        ELEMENT_B(CRAFT_CAROUSEL_SLOTS, slot) = (int8_t)craft;
        ++slot;
    }
    return slot;
}

static void draw_carousel(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    const AeroListFrame list = aero_open_list(rdram, ctx, holder, PAGE_HEADING);
    int slots = CAROUSEL_CHOSEN_SLOTS;
    if (GLOBAL_BU(CRAFT_IS_CHOSEN) == 0) {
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
    enum { SCROLL_STEP = 11, OFFSET_FROM_CALLER = -8 };
    const AeroListFrame frame = aero_open_list(rdram, ctx, holder, PAGE_HEADING);
    const int32_t direction = GLOBAL_B(CRAFT_PAGE_SCROLL_DIRECTION);
    const int16_t unset_offset = MEM_H(OFFSET_FROM_CALLER, frame.caller_stack);
    const int32_t distance = (GLOBAL_BU(SCROLL_FRAME) + 1) * SCROLL_STEP;
    const int is_moving = direction == DIRECTION_LEFT || direction == DIRECTION_RIGHT;
    const int32_t offset = is_moving ? direction * distance : unset_offset;
    AeroDisplayList list = aero_resume_list(rdram, frame);
    aero_gfx_scissor(&list, (AeroRect){127, 145, 297, 170});
    POINTEE_W(frame.holder) = (int32_t)list.cursor;
    for (int slot = 0; slot < CAROUSEL_SLOTS; ++slot) {
        draw_craft_picture(rdram, ctx, frame.holder, ELEMENT_BU(CRAFT_CAROUSEL_SLOTS, slot), slot, offset);
    }
    list = aero_resume_list(rdram, frame);
    aero_gfx_full_scissor(&list);
    aero_finish_list(ctx, list, frame);
}

void aero_draw_scrolling_carousel(uint8_t* rdram, recomp_context* ctx) {
    draw_scrolling_carousel(rdram, ctx, ctx->r4);
}

static void draw_machine_name(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    enum { NAME_SIZE = 0x630, PALETTE_OFFSET = 0x608 };
    const AeroSpriteFrame frame = aero_open_sprite_list(rdram, ctx, holder);
    const uint8_t craft = MEM_BU(SETUP_CRAFT, RACE_SETUP);
    if (craft < CRAFT_COUNT) {
        const uint32_t pixels = IMAGE_MACHINE_NAMES_ADDRESS + craft * NAME_SIZE;
        const uint32_t palette = pixels + PALETTE_OFFSET;
        const AeroSprite sprite = {192, 16, 192, 16, 39, 200, {pixels, pixels}, {palette, palette}};
        aero_store_sprite(rdram, frame.record, &sprite);
    }
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_draw_blended_sprite), frame.list.holder, frame.record, 0);
    aero_close_list(rdram, ctx, frame.list);
}

void aero_draw_selected_craft_name(uint8_t* rdram, recomp_context* ctx) {
    draw_machine_name(rdram, ctx, ctx->r4);
}

static void draw_craft_panel(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    static const AeroRegional k_palette = PALETTE_MACHINE_PANEL;
    static const AeroRegional k_pixels = IMAGE_MACHINE_PANEL;
    const AeroListFrame frame = aero_open_list(rdram, ctx, holder, PAGE_HEADING);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_begin_palette_tile), frame.holder, 0, 0);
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
    POINTEE_H(arrow->left) = arrow->rest_left;
    POINTEE_H(arrow->right) = arrow->rest_right;
}

static void nudge_arrow(uint8_t* rdram, const ArrowPlace* arrow, int32_t direction) {
    const uint8_t frame = GLOBAL_BU(SCROLL_FRAME);
    if (frame < ARROW_FRAMES) {
        const int32_t step = frame < ARROW_FRAMES / 2 ? direction : -direction;
        POINTEE_H(arrow->left) = (int16_t)(POINTEE_HU(arrow->left) + step);
        POINTEE_H(arrow->right) = (int16_t)(POINTEE_HU(arrow->right) + step);
    }
    if (aero_next_phase(rdram, SCROLL_FRAME, ARROW_FRAMES) == ARROW_FRAMES) {
        rest_arrow(rdram, arrow);
        GLOBAL_B(CRAFT_PAGE_SCROLL_DIRECTION) = 0;
    }
}

static void move_arrows(uint8_t* rdram) {
    const ArrowPlace previous = {PREVIOUS_ARROW_LEFT, PREVIOUS_ARROW_RIGHT, PREVIOUS_LEFT, PREVIOUS_RIGHT};
    const ArrowPlace next = {NEXT_ARROW_LEFT, NEXT_ARROW_RIGHT, NEXT_LEFT, NEXT_RIGHT};
    const int32_t direction = GLOBAL_B(CRAFT_PAGE_SCROLL_DIRECTION);
    if (direction == DIRECTION_LEFT) {
        nudge_arrow(rdram, &previous, -1);
        rest_arrow(rdram, &next);
    } else if (direction == DIRECTION_RIGHT) {
        nudge_arrow(rdram, &next, 1);
        rest_arrow(rdram, &previous);
    }
}

static void draw_arrows(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    enum { TOP = 146, BOTTOM = 169, WIDTH = 32, HEIGHT = 23 };
    static const AeroRegional k_palette = PALETTE_CAROUSEL_ARROW;
    static const AeroRegional k_pixels = IMAGE_CAROUSEL_ARROW;
    const AeroListFrame frame = aero_open_list(rdram, ctx, holder, PAGE_HEADING);
    move_arrows(rdram);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_begin_blended_palette_tile), frame.holder, 0, 0);
    AeroDisplayList list = aero_resume_list(rdram, frame);
    aero_gfx_palette(&list, (uint32_t)aero_regional(k_palette));
    aero_gfx_load_picture(&list, TEXTURE_PALETTE, 4, (uint32_t)aero_regional(k_pixels), WIDTH, HEIGHT);
    aero_gfx_texture_rectangle(&list, GLOBAL_HU(PREVIOUS_ARROW_LEFT), TOP, GLOBAL_HU(PREVIOUS_ARROW_RIGHT), BOTTOM, 0,
                               STEP_ONE_TEXEL);
    aero_gfx_texture_rectangle(&list, GLOBAL_HU(NEXT_ARROW_LEFT), TOP, GLOBAL_HU(NEXT_ARROW_RIGHT), BOTTOM,
                               TEXTURE_ACROSS(WIDTH - 1), STEP_MIRRORED);
    aero_finish_list(ctx, list, frame);
}

void aero_draw_craft_arrows(uint8_t* rdram, recomp_context* ctx) {
    draw_arrows(rdram, ctx, ctx->r4);
}

static void draw_page_sprite(uint8_t* rdram, recomp_context* ctx, uint32_t draw, gpr holder, int sprite) {
    aero_menu_call(rdram, ctx, draw, holder, aero_sprite_slot(PAGE_SPRITES, sprite), 0);
}

static void draw_craft_page(uint8_t* rdram, recomp_context* ctx, const AeroListTrio* trio) {
    const gpr holder = trio->lists[POOL_DISPLAY];
    draw_craft_panel(rdram, ctx, holder);
    call_with_list(rdram, ctx, AERO_ENTRY(aero_draw_craft_panel_shade), holder);
    draw_page_sprite(rdram, ctx, AERO_ENTRY(aero_draw_blended_background), holder, PAGE_HEADING);
    draw_page_sprite(rdram, ctx, AERO_ENTRY(aero_draw_background_tile), holder, PAGE_BUTTON_HELP);
    draw_ring(rdram, holder);
    call_with_list(rdram, ctx, AERO_ENTRY(aero_draw_craft_ring_shade), holder);
    draw_page_sprite(rdram, ctx, AERO_ENTRY(aero_draw_blended_sprite), holder, PAGE_CHART_AXES);
    draw_performance_chart(rdram, ctx, holder);
    draw_page_sprite(rdram, ctx, AERO_ENTRY(aero_draw_menu_sprite), holder, PAGE_PERFORMANCE_MARKER);
    draw_page_sprite(rdram, ctx, AERO_ENTRY(aero_draw_menu_sprite), holder, PAGE_PERFORMANCE_LABEL);
    draw_page_sprite(rdram, ctx, AERO_ENTRY(aero_draw_menu_sprite), holder, PAGE_ENTRY_LABEL);
    if (GLOBAL_B(CRAFT_PAGE_SCROLL_DIRECTION) != 0) draw_scrolling_carousel(rdram, ctx, holder);
    else draw_carousel(rdram, ctx, holder);
    draw_page_sprite(rdram, ctx, AERO_ENTRY(aero_draw_blended_sprite), holder, PAGE_CAROUSEL_FRAME);
    call_with_list(rdram, ctx, AERO_ENTRY(aero_draw_craft_select_shade), holder);
    draw_page_sprite(rdram, ctx, AERO_ENTRY(aero_draw_blended_sprite), holder, PAGE_MOVE_STICK_HINT);
    draw_page_sprite(rdram, ctx, AERO_ENTRY(aero_draw_menu_sprite), holder, PAGE_NOTE);
    draw_page_sprite(rdram, ctx, AERO_ENTRY(aero_draw_menu_sprite), holder, PAGE_MARK_LABEL);
    if (GLOBAL_BU(CRAFT_PAGE_PAGE_FADED_IN) != 0) draw_machine_name(rdram, ctx, holder);
    if (GLOBAL_BU(CRAFT_CHOSEN) != 0) call_with_list(rdram, ctx, AERO_ENTRY(aero_draw_craft_select_prompt), holder);
    else draw_arrows(rdram, ctx, holder);
    call_with_list(rdram, ctx, AERO_ENTRY(aero_cycle_craft_paint), holder);
    draw_model(rdram, ctx, holder, trio->lists[POOL_MATRICES], trio->lists[POOL_LIGHTS]);
}

static gpr fade_page(uint8_t* rdram, recomp_context* ctx, int fade_in) {
    return aero_menu_query(rdram, ctx, AERO_ENTRY(aero_fade_color), MENU_FADE_COLOR, FADE_SECONDS, fade_in);
}

static void reset_craft_page(uint8_t* rdram) {
    aero_guest_store_f32(rdram, CRAFT_MODEL_ROTATION, VECTOR_Z, 0.0f);
    aero_guest_store_f32(rdram, CRAFT_MODEL_ROTATION, VECTOR_Y, 0.0f);
    GLOBAL_B(CRAFT_PAGE_MUSIC_FADED) = 0;
    GLOBAL_B(CRAFT_CHOSEN) = 0;
    GLOBAL_B(CRAFT_CONFIRMED) = 0;
    GLOBAL_B(CRAFT_PAGE_PAGE_FADED_IN) = 0;
    GLOBAL_B(PAGE_SETUP_PENDING) = 1;
    GLOBAL_B(PAGE_KEPT) = 1;
    GLOBAL_B(CRAFT_IS_CHOSEN) = 0;
}

static void read_craft_buttons(uint8_t* rdram, recomp_context* ctx) {
    if (aero_is_menu_pressed(rdram, MENU_BUTTON_A | MENU_BUTTON_Z)) {
        if (GLOBAL_BU(CRAFT_CHOSEN) == 0) {
            GLOBAL_B(CRAFT_CHOSEN) = 1;
            GLOBAL_B(CRAFT_IS_CHOSEN) = 1;
            GLOBAL_B(CRAFT_PAGE_SCROLL_DIRECTION) = 0;
        } else {
            GLOBAL_B(CRAFT_CONFIRMED) = 1;
        }
        aero_play_menu_sound(rdram, ctx, SOUND_ACCEPT);
    } else if (aero_is_menu_pressed(rdram, MENU_BUTTON_B)) {
        if (GLOBAL_BU(CRAFT_CHOSEN) != 0) {
            GLOBAL_B(CRAFT_CHOSEN) = 0;
            GLOBAL_B(CRAFT_IS_CHOSEN) = 0;
        } else {
            GLOBAL_B(PAGE_KEPT) = 0;
        }
        aero_play_menu_sound(rdram, ctx, SOUND_CANCEL);
    }
}

static void fade_craft_page_in(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    GLOBAL_B(CRAFT_PAGE_PAGE_FADED_IN) = (int8_t)fade_page(rdram, ctx, 1);
    if (GLOBAL_BU(MENU_LEAVING) != 0) call_with_list(rdram, ctx, AERO_ENTRY(aero_cover_craft_select), holder);
    else aero_fill_menu_screen(rdram, ctx, holder);
    if (GLOBAL_BU(CRAFT_PAGE_PAGE_FADED_IN) != 0) GLOBAL_B(MENU_LEAVING) = 0;
}

static void leave_for_next_page(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    if (fade_page(rdram, ctx, 0) != 0) {
        reset_craft_page(rdram);
        if (GLOBAL_W(MENU_MODE) == MENU_MODE_CHAMPIONSHIP) {
            GLOBAL_W(MENU_PHASE) = MENU_PHASE_LAUNCH;
        } else {
            GLOBAL_B(COURSE_CAROUSEL_LOCKED) = 0;
            GLOBAL_B(COURSE_CONFIRMED) = 0;
            GLOBAL_W(MENU_PHASE) = MENU_PHASE_COURSE;
        }
    }
    call_with_list(rdram, ctx, AERO_ENTRY(aero_cover_craft_select), holder);
}

static void leave_for_title(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    if (GLOBAL_BU(CRAFT_PAGE_MUSIC_FADED) == 0)
        GLOBAL_B(CRAFT_PAGE_MUSIC_FADED) = (int8_t)aero_fade_music_out(rdram, ctx, 0.1f);
    const gpr finished = fade_page(rdram, ctx, 0);
    GLOBAL_W(MENU_FADE_FINISHED) = (int32_t)finished;
    if (finished != 0) {
        reset_craft_page(rdram);
        GLOBAL_W(SCENE_REQUESTED) = SCENE_TITLE;
    }
    aero_fill_menu_screen(rdram, ctx, holder);
}

void aero_run_craft_select(uint8_t* rdram, recomp_context* ctx) {
    const AeroListTrio trio = reserve_lists(ctx, CRAFT_PAGE_FRAME);
    if (GLOBAL_BU(PAGE_SETUP_PENDING) != 0) {
        setup_craft_select(rdram);
        GLOBAL_B(PAGE_SETUP_PENDING) = 0;
    }
    if (GLOBAL_BU(CRAFT_CONFIRMED) == 0 && GLOBAL_BU(CRAFT_CHOSEN) == 0) {
        call_with_list(rdram, ctx, AERO_ENTRY(aero_step_craft), ctx->r4);
    }
    load_lists(rdram, &trio);
    draw_craft_page(rdram, ctx, &trio);
    if (GLOBAL_BU(CRAFT_CONFIRMED) == 0) {
        read_craft_buttons(rdram, ctx);
        if (GLOBAL_BU(CRAFT_PAGE_PAGE_FADED_IN) == 0) fade_craft_page_in(rdram, ctx, trio.lists[POOL_DISPLAY]);
    } else {
        leave_for_next_page(rdram, ctx, trio.lists[POOL_DISPLAY]);
    }
    if (GLOBAL_BU(PAGE_KEPT) == 0) leave_for_title(rdram, ctx, trio.lists[POOL_DISPLAY]);
    close_lists(rdram, ctx, &trio);
}

static void restart_setup_menu(uint8_t* rdram, recomp_context* ctx) {
    enum { PREVIEW_VOICE = 4, OPTION_VOICE = 5 };
    GLOBAL_H(MUSIC_VOLUME_LEVEL) = MUSIC_FULL_VOLUME;
    for (int voice = PREVIEW_VOICE; voice <= OPTION_VOICE; ++voice) {
        const gpr record = ADD32(EFFECT_SLOTS, voice * VOICE_SIZE);
        MEM_H(VOICE_VOLUME, record) = MUSIC_FULL_VOLUME;
        MEM_W(VOICE_PITCH, record) = PITCH_NORMAL;
    }
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_play_music_slot), MUSIC_SELECT, 0, 0);
    GLOBAL_W(MENU_PHASE) = MENU_PHASE_CRAFT;
    GLOBAL_W(MENU_FADE_FINISHED) = 0;
    GLOBAL_B(MENU_RESTART_PENDING) = 0;
}

static void run_setup_page(uint8_t* rdram, recomp_context* ctx, const AeroListTrio* trio) {
    switch (GLOBAL_W(MENU_PHASE)) {
        case MENU_PHASE_CRAFT:
            if (GLOBAL_W(MENU_MODE) == MENU_MODE_VERSUS) {
                call_with_lists(rdram, ctx, AERO_ENTRY(aero_run_versus_select), trio);
            } else {
                ctx->r4 = trio->lists[POOL_DISPLAY];
                ctx->r5 = trio->lists[POOL_MATRICES];
                ctx->r6 = trio->lists[POOL_LIGHTS];
                aero_run_craft_select(rdram, ctx);
            }
            break;
        case MENU_PHASE_COURSE:
        case MENU_PHASE_TRIAL_CHOICE:
        case MENU_PHASE_PAK_CHECK: call_with_lists(rdram, ctx, AERO_ENTRY(aero_run_course_select), trio); break;
        case MENU_PHASE_GHOST: call_with_lists(rdram, ctx, AERO_ENTRY(aero_run_ghost_select), trio); break;
        case MENU_PHASE_LAUNCH: call_with_lists(rdram, ctx, AERO_ENTRY(aero_draw_craft_launch), trio); break;
        default: break;
    }
}

void aero_run_race_setup(uint8_t* rdram, recomp_context* ctx) {
    const AeroListTrio trio = reserve_lists(ctx, MENU_FRAME);
    if (GLOBAL_BU(MENU_RESTART_PENDING) != 0) restart_setup_menu(rdram, ctx);
    load_lists(rdram, &trio);
    run_setup_page(rdram, ctx, &trio);
    close_lists(rdram, ctx, &trio);
    if (GLOBAL_W(MENU_FADE_FINISHED) != 0) GLOBAL_B(MENU_RESTART_PENDING) = 1;
}

void aero_run_main_menu(uint8_t* rdram, recomp_context* ctx) {
    const AeroListTrio trio = reserve_lists(ctx, MENU_FRAME);
    load_lists(rdram, &trio);
    call_with_list(rdram, ctx, AERO_ENTRY(aero_read_menu_pads), ctx->r4);
    call_with_list(rdram, ctx, AERO_ENTRY(aero_set_up_menu_logo), ctx->r4);
    call_with_list(rdram, ctx, AERO_ENTRY(aero_set_up_mode_heading), ctx->r4);
    call_with_list(rdram, ctx, AERO_ENTRY(aero_draw_menu_footer), trio.lists[POOL_DISPLAY]);
    call_with_list(rdram, ctx, AERO_ENTRY(aero_draw_mode_heading), trio.lists[POOL_DISPLAY]);
    const uint32_t mode = (uint32_t)GLOBAL_W(MENU_MODE);
    if (mode <= MENU_MODE_VERSUS) {
        ctx->r4 = trio.lists[POOL_DISPLAY];
        ctx->r5 = trio.lists[POOL_MATRICES];
        ctx->r6 = trio.lists[POOL_LIGHTS];
        aero_run_race_setup(rdram, ctx);
    } else if (mode == MENU_MODE_OPTIONS) {
        call_with_lists(rdram, ctx, AERO_ENTRY(aero_run_options_scene), &trio);
    } else if (mode == MENU_MODE_RECORDS) {
        call_with_list(rdram, ctx, AERO_ENTRY(aero_run_records_screen), trio.lists[POOL_DISPLAY]);
    }
    call_with_list(rdram, ctx, AERO_ENTRY(aero_keep_menu_direction), ctx->r4);
    close_lists(rdram, ctx, &trio);
}

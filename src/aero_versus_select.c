#include "aero_craft_preview.h"
#include "aero_menu_carousel.h"
#include "aero_save_layout.h"

enum {
    PLAYERS = 2,
    CAROUSEL_SLOT_COUNT = 5,
    SELECT_SPRITE_COUNT = 10,

    READY_FLAG_SIZE = 4,
    HOVER_FRAMES = 60,
};

static const AeroSprite k_select_sprites[SELECT_SPRITE_COUNT] = {
    {96, 31, 48, 31, 115, 39, IMAGE_MACHINE_SELECT_HEADING, PALETTE_MACHINE_SELECT_HEADING},
    {96, 14, 96, 14, 112, 70, IMAGE_BUTTON_HELP, PALETTE_BUTTON_HELP},
    {48, 18, 48, 18, 25, 65, IMAGE_SIDE_1_LABEL, PALETTE_SIDE_1_LABEL},
    {48, 18, 48, 18, 253, 65, IMAGE_SIDE_2_LABEL, PALETTE_SIDE_2_LABEL},
    {80, 7, 80, 7, 25, 86, IMAGE_PERFORMANCE_LABEL, PALETTE_PERFORMANCE_LABEL},
    {80, 7, 80, 7, 230, 86, IMAGE_PERFORMANCE_LABEL, PALETTE_PERFORMANCE_LABEL},
    {80, 10, 80, 10, 216, 133, IMAGE_ENTRY_MACHINE_LABEL, PALETTE_ENTRY_MACHINE_LABEL},
    {64, 13, 64, 13, 134, 146, IMAGE_MOVE_STICK_HINT, PALETTE_MOVE_STICK_HINT},
    {96, 3, 96, 3, 112, 196, IMAGE_VERSUS_FOOTER_EDGE, PALETTE_VERSUS_FOOTER_EDGE},
    {32, 21, 26, 21, 147, 181, IMAGE_GLPS_BADGE, PALETTE_GLPS_BADGE},
};

static const AeroCarousel k_carousels[PLAYERS] = {
    {SETUP_CRAFT_PAIR, CRAFTS_AVAILABLE_PAIR, SIDE_1_CAROUSEL_COLUMNS_PAIR, CRAFT_PIXELS_PAIR,
     CRAFT_PALETTES_PAIR, SIDE_1_CAROUSEL_SLOTS_PAIR, SIDE_1_SCROLL_TICK_PAIR, CRAFT_COUNT, 2,
     CAROUSEL_SLOT_COUNT, 162, {23, 162, 149, 187}},
    {SETUP_SECOND_CRAFT_PAIR, CRAFTS_AVAILABLE_PAIR, SIDE_2_CAROUSEL_COLUMNS_PAIR, CRAFT_PIXELS_PAIR,
     CRAFT_PALETTES_PAIR, SIDE_2_CAROUSEL_SLOTS_PAIR, SIDE_2_SCROLL_TICK_PAIR, CRAFT_COUNT, 2,
     CAROUSEL_SLOT_COUNT, 162, {170, 162, 296, 187}},
};

static const AeroArrowPair k_arrows[PLAYERS] = {
    {SIDE_1_LEFT_ARROW_EDGES_PAIR, SIDE_1_RIGHT_ARROW_EDGES_PAIR, SIDE_1_SCROLL_TICK_PAIR, 42, 97, 163},
    {SIDE_2_LEFT_ARROW_EDGES_PAIR, SIDE_2_RIGHT_ARROW_EDGES_PAIR, SIDE_2_SCROLL_TICK_PAIR, 189, 244, 163},
};

static gpr player_ready(int player) {
    return ADD32(PLAYERS_READY, player * READY_FLAG_SIZE);
}

static int is_ready(uint8_t* rdram, int player) {
    return POINTEE_BU(player_ready(player)) != 0;
}

static uint16_t pressed_buttons(uint8_t* rdram, int player) {
    return POINTEE_HU(player == 0 ? MENU_PRESSED : MENU_PRESSED_2);
}

static int crafts_match(uint8_t* rdram) {
    return MEM_B(SETUP_CRAFT, RACE_SETUP) == MEM_B(SETUP_SECOND_CRAFT, RACE_SETUP);
}

static void store_select_layout(uint8_t* rdram) {
    const float side[PLAYERS] = {15.0f, -15.0f};
    for (int i = 0; i < SELECT_SPRITE_COUNT; ++i) {
        aero_store_sprite(rdram, ADD32(SELECT_SPRITES, i * SPRITE_SIZE), &k_select_sprites[i]);
    }
    aero_store_color(rdram, MENU_FADE_COLOR, 0x000000FFu);
    aero_store_rect(rdram, MENU_SCREEN_RECT, (AeroRect){0, 0, 319, 239});
    GLOBAL_W(LAUNCH_STAGE) = 0;
    for (int player = 0; player < PLAYERS; ++player) {
        aero_guest_store_vector(rdram, LAUNCH_POSITIONS, player * PREVIEW_VECTOR,
                                (AeroVector){side[player], 0.0f, -100.0f});
    }
    for (int i = 0; i < CAROUSEL_SLOT_COUNT; ++i) {
        MEM_B(i, VERSUS_SELECT_CAROUSEL_SLOTS) = 0;
        MEM_B(i, CAROUSEL_SLOTS_2) = 0;
    }
    for (int player = 0; player < PLAYERS; ++player) MEM_B(player, SCROLL_DIRECTIONS) = 0;
}

static void repair_saved_crafts(uint8_t* rdram) {
    enum {
        KEPT_BESIDE_CRAFTS = 0x003F,
        CRAFTS_HALF_SHIFT = 6,
        COUNT_BYTE = 1,
        KEPT_BESIDE_COUNT = 0xC3,
        COUNT_BYTE_SHIFT = 2,
    };
    const uint32_t record = (uint32_t)GLOBAL_W(UNLOCKED_CRAFTS);
    const uint32_t count = record >> CRAFT_UNLOCK_COUNT_SHIFT & CRAFT_UNLOCK_COUNT_MASK;
    if ((record >> CRAFT_UNLOCK_SHIFT & STARTING_CRAFTS) == STARTING_CRAFTS && count >= STARTING_CRAFT_COUNT &&
        count <= UNLOCKABLE_CRAFT_COUNT) {
        return;
    }
    aero_repair_save_half(rdram, UNLOCKED_CRAFTS, KEPT_BESIDE_CRAFTS, STARTING_CRAFTS << CRAFTS_HALF_SHIFT);
    aero_repair_save_byte(rdram, ADD32(UNLOCKED_CRAFTS, COUNT_BYTE), KEPT_BESIDE_COUNT,
                          STARTING_CRAFT_COUNT << COUNT_BYTE_SHIFT);
    GLOBAL_B(NEW_UNLOCKS) = (int8_t)(GLOBAL_BU(NEW_UNLOCKS) + 1);
}

static void init_versus_select(uint8_t* rdram) {
    store_select_layout(rdram);
    repair_saved_crafts(rdram);
    aero_load_unlocked(rdram, UNLOCKED_CRAFTS, CRAFT_UNLOCK_SHIFT, CRAFTS_AVAILABLE, CRAFT_COUNT);
}

void aero_init_versus_select(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    init_versus_select(rdram);
}

static void step_player_craft(uint8_t* rdram, recomp_context* ctx, int player) {
    const gpr setup = RACE_SETUP;
    const gpr direction = player == 0 ? MENU_DIRECTION : MENU_DIRECTION_2;
    const gpr last_direction = player == 0 ? MENU_LAST_DIRECTION : MENU_LAST_DIRECTION_2;
    const int step = POINTEE_B(direction);
    if (is_ready(rdram, player) || POINTEE_B(last_direction) == step || !aero_is_step(step)) return;
    aero_step_selection(rdram, ADD32(setup, SETUP_CRAFT + player), CRAFTS_AVAILABLE, CRAFT_COUNT, step);
    const int preferred_paint = player;
    const int other_player = 1 - player;
    const int other_paint = MEM_B(SETUP_PAINT + other_player, setup);
    const int is_taken = other_paint == preferred_paint && crafts_match(rdram);
    MEM_B(SETUP_PAINT + player, setup) = is_taken ? 1 - preferred_paint : preferred_paint;
    aero_play_player_sound(rdram, ctx, SOUND_MOVE, player);
    MEM_B(player, SCROLL_DIRECTIONS) = POINTEE_B(direction);
}

static void read_player_buttons(uint8_t* rdram, recomp_context* ctx, int player) {
    const gpr ready = player_ready(player);
    const uint16_t pressed = pressed_buttons(rdram, player);
    if (pressed & MENU_ACCEPT_BUTTONS) {
        if (POINTEE_BU(ready) == 0) {
            POINTEE_B(ready) = 1;
            aero_play_player_sound(rdram, ctx, SOUND_ACCEPT, player);
        }
    } else if (pressed & MENU_BUTTON_B) {
        if (POINTEE_BU(ready) != 0) {
            POINTEE_B(ready) = 0;
            aero_play_player_sound(rdram, ctx, SOUND_CANCEL, player);
        } else {
            GLOBAL_B(VERSUS_SELECT_CANCEL_PRESSED) = 1;
            if (!is_ready(rdram, 1 - player)) aero_play_player_sound(rdram, ctx, SOUND_CANCEL, player);
        }
    }
}

void aero_read_versus_input(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x18 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    GLOBAL_B(VERSUS_SELECT_CANCEL_PRESSED) = 0;
    for (int player = 0; player < PLAYERS; ++player) step_player_craft(rdram, ctx, player);
    for (int player = 0; player < PLAYERS; ++player) read_player_buttons(rdram, ctx, player);
    ctx->r29 = caller_stack;
}

static void cycle_player_paint(uint8_t* rdram, int player) {
    const gpr setup = RACE_SETUP;
    if (is_ready(rdram, player) || (pressed_buttons(rdram, player) & MENU_BUTTON_R) == 0) return;
    const int other_player = 1 - player;
    int paint = MEM_B(SETUP_PAINT + player, setup);
    if (MEM_B(SETUP_CRAFT + player, setup) == 0) {
        paint = aero_next_paint(paint);
        if (crafts_match(rdram) && paint == MEM_B(SETUP_PAINT + other_player, setup)) paint = aero_next_paint(paint);
    } else if (!crafts_match(rdram)) {
        paint ^= 1;
    }
    MEM_B(SETUP_PAINT + player, setup) = (int8_t)paint;
}

void aero_cycle_versus_paint(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    for (int player = 0; player < PLAYERS; ++player) cycle_player_paint(rdram, player);
}

static void hover_previews(uint8_t* rdram) {
    const int tick = GLOBAL_BU(HOVER_TICK);
    const float swing = aero_sine((float)((double)tick * 6.283185307179586 / 60.0));
    aero_guest_store_f32(rdram, PREVIEW_POSITIONS, VECTOR_Y, swing * 2.0f);
    aero_guest_store_f32(rdram, PREVIEW_POSITIONS, PREVIEW_VECTOR + VECTOR_Y, swing * -2.0f);
    aero_advance_tick(rdram, HOVER_TICK, HOVER_FRAMES);
}

static void place_preview(uint8_t* rdram, int player) {
    static const struct { float x, z; } places[CRAFT_COUNT] = {
        {3.0f, 8.4f}, {4.8f, 2.7f}, {10.9f, 4.5f}, {3.0f, -1.0f}, {7.5f, 1.6f},
        {6.0f, 5.2f}, {3.6f, 9.5f}, {5.6f, 9.1f}, {7.4f, 2.3f}, {5.4f, 2.3f},
    };
    const int craft = MEM_B(SETUP_CRAFT + player, RACE_SETUP);
    if (craft < 0 || craft >= CRAFT_COUNT) return;
    const gpr vectors[] = {PREVIEW_POSITIONS, PREVIEW_SHADOWS};
    for (int i = 0; i < 2; ++i) {
        aero_guest_store_f32(rdram, vectors[i], player * PREVIEW_VECTOR, places[craft].x);
        aero_guest_store_f32(rdram, vectors[i], player * PREVIEW_VECTOR + VECTOR_Z, places[craft].z);
    }
}

void aero_draw_versus_previews(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x138, NORMAL = 0x6A,};
    static const AeroRect views[PLAYERS] = {{0, 60, 159, 179}, {160, 60, 319, 179}};
    hover_previews(rdram);
    for (int player = 0; player < PLAYERS; ++player) place_preview(rdram, player);

    const AeroPreviewPools pools = aero_open_preview(rdram, ctx, FRAME);
    const gpr holder = pools.holders[POOL_DISPLAY];
    aero_guest_emit(rdram, holder, GFX_PIPE_SYNC, 0);
    aero_guest_emit(rdram, holder, GFX_SET_CYCLE_TYPE, CYCLE_TYPE_ONE);
    aero_guest_emit(rdram, holder, GFX_SET_TEXTURE_PERSPECTIVE, TEXTURE_PERSPECTIVE_ON);
    aero_load_preview_camera(rdram, ctx, &pools, ADD32(ctx->r29, NORMAL), 1.25f,
                             (AeroVector){34.0f, 10.0f, 30.0f}, (AeroVector){0.0f, -5.0f, 0.0f});
    for (int player = 0; player < PLAYERS; ++player) {
        AeroDisplayList list = {rdram, POINTEE_W(holder)};
        aero_gfx(&list, GFX_SET_VIEWPORT, (uint32_t)ADD32(PREVIEW_VIEWPORTS, player * VIEWPORT_SIZE));
        aero_gfx_scissor(&list, views[player]);
        POINTEE_W(holder) = (int32_t)list.cursor;
        const int32_t vector = player * PREVIEW_VECTOR;
        const AeroPreviewCraft craft = {ADD32(PREVIEW_POSITIONS, vector), ADD32(PREVIEW_ROTATIONS, vector),
                                        ADD32(PREVIEW_SHADOWS, vector), MEM_B(SETUP_CRAFT + player, RACE_SETUP),
                                        MEM_B(SETUP_PAINT + player, RACE_SETUP), 0};
        aero_draw_preview_craft(rdram, ctx, &pools, &craft);
    }
    AeroDisplayList list = {rdram, POINTEE_W(holder)};
    aero_gfx_full_scissor(&list);
    POINTEE_W(holder) = (int32_t)list.cursor;
    aero_close_preview(rdram, ctx, &pools);
}

static void draw_versus_ring(uint8_t* rdram, gpr target) {
    uint8_t color[MENU_COLOR_SIZE];
    for (int i = 0; i < MENU_COLOR_SIZE; ++i) color[i] = MEM_BU(i, VERSUS_SELECT_RING_COLOR);
    aero_draw_turbine_ring(rdram, target, color, 102, 47, 115);
}

void aero_draw_versus_ring(uint8_t* rdram, recomp_context* ctx) {
    draw_versus_ring(rdram, ctx->r4);
}

void aero_draw_versus_brackets(uint8_t* rdram, recomp_context* ctx) {
    enum { STRIP = 64, WIDTH = 128, HEIGHT = 50, LEFT = 15, RIGHT = 175, TOP = 145, BOTTOM = 195 };
    const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, 0);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_begin_blended_palette_tile), frame.holder, ctx->r5, ctx->r6);
    AeroDisplayList list = {rdram, POINTEE_W(frame.holder)};
    aero_gfx_palette(&list, AERO_ASSET_ADDRESS(PALETTE_CAROUSEL_FRAME));
    for (int s = 0; s < WIDTH; s += STRIP) {
        const int mirrored = LEFT + WIDTH - STRIP - s;
        aero_gfx_texture(&list, &(AeroTexture){TEXTURE_PALETTE, 4, AERO_ASSET_ADDRESS(IMAGE_CAROUSEL_FRAME),
                                               TEXTURE_CLAMPED, WIDTH, s, 0, s + STRIP - 1, HEIGHT - 1});
        aero_gfx_texture_rectangle(&list, mirrored, TOP, mirrored + STRIP, BOTTOM, TEXTURE_ACROSS(s + STRIP - 1),
                                   MIRRORED_TEXEL_STEP);
        aero_gfx_texture_rectangle(&list, RIGHT + s, TOP, RIGHT + s + STRIP, BOTTOM, TEXTURE_ACROSS(s),
                                   ONE_TEXEL_STEP);
    }
    aero_gfx_pipe_sync(&list);
    POINTEE_W(frame.holder) = (int32_t)list.cursor;
    aero_close_list(rdram, ctx, frame);
}

static void draw_craft_chart(uint8_t* rdram, recomp_context* ctx, gpr holder, int craft, int16_t left) {
    enum { CONTROL_PAD, INTERCEPTOR, HORNET, SHREDDER, BLACK_LIGHTNING, NO_CHART, CHARTS };
    static const struct { AeroRegional pixels, palette; } charts[CHARTS] = {
        [CONTROL_PAD] = {IMAGE_SMALL_CHART_CONTROL_PAD, PALETTE_SMALL_CHART_CONTROL_PAD},
        [INTERCEPTOR] = {IMAGE_SMALL_CHART_INTERCEPTOR, PALETTE_SMALL_CHART_INTERCEPTOR},
        [HORNET] = {IMAGE_SMALL_CHART_HORNET, PALETTE_SMALL_CHART_HORNET},
        [SHREDDER] = {IMAGE_SMALL_CHART_SHREDDER, PALETTE_SMALL_CHART_SHREDDER},
        [BLACK_LIGHTNING] = {IMAGE_SMALL_CHART_BLACK_LIGHTNING, PALETTE_SMALL_CHART_BLACK_LIGHTNING},
        [NO_CHART] = {{0, 0}, {0, 0}},
    };
    static const uint8_t craft_charts[CRAFT_COUNT] = {
        CONTROL_PAD, INTERCEPTOR, HORNET, CONTROL_PAD, SHREDDER,
        BLACK_LIGHTNING, BLACK_LIGHTNING, HORNET, INTERCEPTOR, SHREDDER,
    };
    const int chart = craft < CRAFT_COUNT ? craft_charts[craft] : NO_CHART;
    const AeroSprite sprites[] = {
        {32, 36, 32, 36, left + 2, 43, charts[chart].pixels, charts[chart].palette},
        {48, 9, 48, 9, left, 37, IMAGE_CHART_UPPER_AXES, PALETTE_CHART_UPPER_AXES},
        {48, 9, 48, 9, left, 75, IMAGE_CHART_LOWER_AXES, PALETTE_CHART_LOWER_AXES},
    };
    for (int i = 0; i < 3; ++i) aero_draw_sprite(rdram, ctx, AERO_ENTRY(aero_draw_blended_sprite), holder, &sprites[i]);
}

void aero_draw_versus_charts(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x28 };
    static const int16_t left[PLAYERS] = {71, 214};
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, ctx->r4, FRAME);
    for (int player = 0; player < PLAYERS; ++player) {
        draw_craft_chart(rdram, ctx, frame.holder, MEM_BU(SETUP_CRAFT + player, RACE_SETUP), left[player]);
    }
    aero_close_list(rdram, ctx, frame);
}

static void draw_player_carousel(uint8_t* rdram, recomp_context* ctx, gpr target, int player) {
    aero_draw_carousel(rdram, ctx, &k_carousels[player], target, is_ready(rdram, player));
}

static void scroll_player_carousel(uint8_t* rdram, recomp_context* ctx, gpr target, int player) {
    aero_draw_scrolling_carousel(rdram, ctx, &k_carousels[player], target, MEM_B(player, SCROLL_DIRECTIONS));
}

void aero_draw_versus_carousel_1(uint8_t* rdram, recomp_context* ctx) { draw_player_carousel(rdram, ctx, ctx->r4, 0); }
void aero_draw_versus_carousel_2(uint8_t* rdram, recomp_context* ctx) { draw_player_carousel(rdram, ctx, ctx->r4, 1); }

void aero_scroll_versus_carousel_1(uint8_t* rdram, recomp_context* ctx) {
    scroll_player_carousel(rdram, ctx, ctx->r4, 0);
}

void aero_scroll_versus_carousel_2(uint8_t* rdram, recomp_context* ctx) {
    scroll_player_carousel(rdram, ctx, ctx->r4, 1);
}

void aero_draw_versus_names(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x20 };
    static const int16_t left[PLAYERS] = {26, 166};
    const uint16_t tile_width = aero_japan ? 128 : 127;
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, ctx->r4, FRAME);
    AeroSprite names[PLAYERS];
    for (int player = 0; player < PLAYERS; ++player) {
        const int craft = MEM_BU(SETUP_CRAFT + player, RACE_SETUP);
        const uint32_t pixels = (uint32_t)ELEMENT_W(CRAFT_NAME_PIXELS, craft);
        const uint32_t palette = (uint32_t)ELEMENT_W(CRAFT_NAME_PALETTES, craft);
        names[player] = (AeroSprite){128, 8, tile_width, 8, left[player], 204, {pixels, pixels}, {palette, palette}};
    }
    for (int player = 0; player < PLAYERS; ++player) {
        aero_draw_sprite(rdram, ctx,
                         AERO_BRANCH(AERO_ENTRY_US(aero_draw_blended_tile), AERO_ENTRY_JP(aero_draw_blended_sprite)),
                         frame.holder, &names[player]);
    }
    aero_close_list(rdram, ctx, frame);
}

void aero_draw_versus_arrows(uint8_t* rdram, recomp_context* ctx) {
    const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, 0);
    for (int player = 0; player < PLAYERS; ++player) {
        const int direction = MEM_B(player, SCROLL_DIRECTIONS);
        if (is_ready(rdram, player) || !aero_is_step(direction)) continue;
        if (aero_bounce_arrows(rdram, &k_arrows[player], direction)) MEM_B(player, SCROLL_DIRECTIONS) = 0;
    }
    AeroDisplayList list = aero_begin_arrows(rdram, ctx, frame.holder);
    for (int player = 0; player < PLAYERS; ++player) {
        if (!is_ready(rdram, player)) aero_draw_arrow_pair(&list, &k_arrows[player]);
    }
    POINTEE_W(frame.holder) = (int32_t)list.cursor;
    aero_close_list(rdram, ctx, frame);
}

void aero_draw_versus_shade(uint8_t* rdram, recomp_context* ctx) {
    aero_draw_intensity_image(rdram, ctx, ctx->r4, (AeroRegional)IMAGE_CENTER_GLOW_STRIP, 128, 16,
                              TEXTURE_REPEATED_DOWN_16,
                              (AeroRect){97, 45, 221, 214});
}

void aero_draw_versus_ready(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x08, WORD_TILES = 2 };
    static const AeroSprite words[PLAYERS][WORD_TILES] = {
        {{48, 25, 41, 25, 20, 162, IMAGE_SIDE_1_DECISION_LEFT, PALETTE_SIDE_1_DECISION_LEFT},
         {48, 25, 34, 25, 111, 162, IMAGE_SIDE_1_DECISION_RIGHT, PALETTE_SIDE_1_DECISION_RIGHT}},
        {{48, 25, 35, 25, 173, 162, IMAGE_SIDE_2_DECISION_LEFT, PALETTE_SIDE_2_DECISION_LEFT},
         {48, 25, 41, 25, 258, 162, IMAGE_SIDE_2_DECISION_RIGHT, PALETTE_SIDE_2_DECISION_RIGHT}},
    };
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, ctx->r4, FRAME);
    if (aero_blink_shown(rdram, READY_TICK)) {
        for (int player = 0; player < PLAYERS; ++player) {
            if (!is_ready(rdram, player)) continue;
            for (int i = 0; i < WORD_TILES; ++i) {
                aero_draw_sprite(rdram, ctx, AERO_ENTRY(aero_draw_palette_tile), frame.holder, &words[player][i]);
            }
        }
    }
    aero_advance_tick(rdram, READY_TICK, BLINK_FRAMES);
    aero_close_list(rdram, ctx, frame);
}

void aero_cover_versus_select(uint8_t* rdram, recomp_context* ctx) {
    aero_cover_menu_frame(rdram, ctx, ctx->r4, (AeroRect){0, 58, 319, 196}, (AeroRect){146, 196, 172, 202});
}

static void draw_part(uint8_t* rdram, recomp_context* ctx, recomp_func_t* part, gpr holder) {
    ctx->r4 = holder;
    part(rdram, ctx);
}

static void draw_select_sprites(uint8_t* rdram, recomp_context* ctx, gpr holder, int first, int count) {
    const uint32_t draws[SELECT_SPRITE_COUNT] = {
        AERO_ENTRY(aero_draw_blended_background), AERO_ENTRY(aero_draw_background_tile),
        AERO_ENTRY(aero_draw_menu_sprite),        AERO_ENTRY(aero_draw_menu_sprite),
        AERO_ENTRY(aero_draw_menu_sprite),        AERO_ENTRY(aero_draw_menu_sprite),
        AERO_ENTRY(aero_draw_menu_sprite),        AERO_ENTRY(aero_draw_blended_sprite),
        AERO_ENTRY(aero_draw_menu_sprite),        AERO_ENTRY(aero_draw_palette_tile),
    };
    for (int i = first; i < first + count; ++i) {
        aero_menu_call(rdram, ctx, draws[i], holder, ADD32(SELECT_SPRITES, i * SPRITE_SIZE), ctx->r6);
    }
}

static void draw_versus_screen(uint8_t* rdram, recomp_context* ctx, const AeroPreviewPools* pools) {
    enum { HEADING_SPRITES = 2 };
    const gpr holder = pools->holders[POOL_DISPLAY];
    draw_versus_ring(rdram, holder);
    for (int player = 0; player < PLAYERS; ++player) {
        if (MEM_B(player, SCROLL_DIRECTIONS) != 0) scroll_player_carousel(rdram, ctx, holder, player);
        else draw_player_carousel(rdram, ctx, holder, player);
    }
    draw_part(rdram, ctx, aero_draw_versus_brackets, holder);
    draw_part(rdram, ctx, aero_draw_versus_shade, holder);
    draw_select_sprites(rdram, ctx, holder, 0, HEADING_SPRITES);
    draw_part(rdram, ctx, aero_draw_versus_charts, holder);
    draw_select_sprites(rdram, ctx, holder, HEADING_SPRITES, SELECT_SPRITE_COUNT - HEADING_SPRITES);
    if (!is_ready(rdram, 0) || !is_ready(rdram, 1)) draw_part(rdram, ctx, aero_draw_versus_arrows, holder);
    if (is_ready(rdram, 0) || is_ready(rdram, 1)) draw_part(rdram, ctx, aero_draw_versus_ready, holder);
    if (GLOBAL_BU(VERSUS_SELECT_SCREEN_SHOWN) != 0) draw_part(rdram, ctx, aero_draw_versus_names, holder);
    aero_cycle_versus_paint(rdram, ctx);
    ctx->r5 = pools->holders[POOL_MATRICES];
    ctx->r6 = pools->holders[POOL_LIGHTS];
    draw_part(rdram, ctx, aero_draw_versus_previews, holder);
}

static void show_versus_screen(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    if (GLOBAL_BU(VERSUS_SELECT_SCREEN_SHOWN) != 0) return;
    GLOBAL_B(VERSUS_SELECT_SCREEN_SHOWN) = (int8_t)aero_fade_screen(rdram, ctx, 0.2f, 1);
    if (GLOBAL_BU(MENU_LEAVING) != 0) draw_part(rdram, ctx, aero_cover_versus_select, holder);
    else aero_fill_menu_screen(rdram, ctx, holder);
    if (GLOBAL_BU(VERSUS_SELECT_SCREEN_SHOWN) != 0) GLOBAL_B(MENU_LEAVING) = 0;
}

static void choose_crafts(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    const int ready = is_ready(rdram, 0);
    const int ready_2 = is_ready(rdram, 1);
    if (ready) ELEMENT_B(SCROLL_DIRECTIONS, 0) = 0;
    if (ready_2) ELEMENT_B(SCROLL_DIRECTIONS, 1) = 0;
    if (ready && ready_2) {
        GLOBAL_B(BOTH_READY) = 1;
        GLOBAL_B(UNREAD_VERSUS_SELECT_FLAG) = 0;
    }
    if (GLOBAL_BU(VERSUS_SELECT_CANCEL_PRESSED) != 0) {
        if (!ready && !ready_2) GLOBAL_B(VERSUS_SELECT_SCREEN_ACTIVE) = 0;
        if (!aero_japan) GLOBAL_B(VERSUS_SELECT_CANCEL_PRESSED) = 0;
    }
    show_versus_screen(rdram, ctx, holder);
}

static void reset_versus_screen(uint8_t* rdram) {
    GLOBAL_B(VERSUS_SELECT_MUSIC_FADED) = 0;
    GLOBAL_B(BOTH_READY) = 0;
    GLOBAL_B(VERSUS_SELECT_SCREEN_SHOWN) = 0;
    GLOBAL_B(LAYOUT_PENDING) = 1;
    GLOBAL_B(VERSUS_SELECT_SCREEN_ACTIVE) = 1;
}

static void confirm_crafts(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    const int is_accepted = ((GLOBAL_HU(MENU_PRESSED) | GLOBAL_HU(MENU_PRESSED_2)) & MENU_ACCEPT_BUTTONS) != 0;
    if (is_accepted && GLOBAL_BU(VERSUS_SELECT_CHOICE_CONFIRMED) == 0) {
        GLOBAL_B(VERSUS_SELECT_CHOICE_CONFIRMED) = 1;
        aero_play_menu_sound(rdram, ctx, SOUND_ACCEPT);
    }
    if (!is_ready(rdram, 0) || !is_ready(rdram, 1)) {
        GLOBAL_B(VERSUS_SELECT_CHOICE_CONFIRMED) = 0;
        GLOBAL_B(BOTH_READY) = 0;
    }
    if (GLOBAL_BU(VERSUS_SELECT_CHOICE_CONFIRMED) == 0) return;
    if (aero_fade_screen(rdram, ctx, 0.2f, 0) != 0) {
        for (int player = 0; player < PLAYERS; ++player) POINTEE_B(player_ready(player)) = 0;
        GLOBAL_B(VERSUS_SELECT_CHOICE_CONFIRMED) = 0;
        reset_versus_screen(rdram);
        GLOBAL_W(MENU_PHASE) = MENU_PHASE_COURSE;
    }
    draw_part(rdram, ctx, aero_cover_versus_select, holder);
}

static void leave_versus_screen(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    if (GLOBAL_BU(VERSUS_SELECT_MUSIC_FADED) == 0)
        GLOBAL_B(VERSUS_SELECT_MUSIC_FADED) = (int8_t)aero_fade_music_out(rdram, ctx, 0.1f);
    const uint32_t finished = aero_fade_screen(rdram, ctx, 0.2f, 0);
    GLOBAL_W(MENU_FADE_FINISHED) = (int32_t)finished;
    if (finished != 0) {
        reset_versus_screen(rdram);
        GLOBAL_W(SCENE_REQUESTED) = SCENE_TITLE;
    }
    aero_fill_menu_screen(rdram, ctx, holder);
}

void aero_run_versus_select(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x30 };
    const gpr targets[] = {ctx->r4, ctx->r5, ctx->r6};
    if (GLOBAL_BU(LAYOUT_PENDING) != 0) {
        init_versus_select(rdram);
        GLOBAL_B(LAYOUT_PENDING) = 0;
    }
    const int is_input_open = aero_japan || GLOBAL_BU(VERSUS_SELECT_SCREEN_ACTIVE) != 0;
    if (GLOBAL_BU(VERSUS_SELECT_CHOICE_CONFIRMED) == 0 && is_input_open) aero_read_versus_input(rdram, ctx);

    ctx->r4 = targets[0];
    ctx->r5 = targets[1];
    ctx->r6 = targets[2];
    const AeroPreviewPools pools = aero_open_preview(rdram, ctx, FRAME);
    draw_versus_screen(rdram, ctx, &pools);
    if (GLOBAL_BU(BOTH_READY) == 0) choose_crafts(rdram, ctx, pools.holders[POOL_DISPLAY]);
    else confirm_crafts(rdram, ctx, pools.holders[POOL_DISPLAY]);
    if (GLOBAL_BU(VERSUS_SELECT_SCREEN_ACTIVE) == 0) leave_versus_screen(rdram, ctx, pools.holders[POOL_DISPLAY]);
    aero_close_preview(rdram, ctx, &pools);
}

#include "aero_craft_preview.h"
#include "aero_menu_carousel.h"

#define SCENE_REQUEST       AERO_GUEST(0x8013FF84u, 0x8013D004u)
#define SAVE_CRAFTS         AERO_GUEST(0x8008B4A8u, 0x8008B058u)
#define FADE_FINISHED       AERO_GUEST(0x8008EE9Cu, 0x8008CDFCu)
#define CRAFTS_UNLOCKED     AERO_GUEST(0x8008EEA4u, 0x8008CE04u)
#define CAPTION_PIXELS      AERO_GUEST(0x8008EF60u, 0x8008CEC0u)
#define CAPTION_PALETTES    AERO_GUEST(0x8008EF88u, 0x8008CEE8u)
#define PLAYERS_READY       AERO_GUEST(0x8008EFB0u, 0x8008CF10u)
#define CANCEL_PRESSED      AERO_GUEST(0x8008EFB8u, 0x8008CF18u)
#define PREVIEW_VIEWPORTS   AERO_GUEST(0x8008EFE0u, 0x8008CF40u)
#define SCREEN_SHOWN        AERO_GUEST(0x8008F000u, 0x8008CF60u)
#define SCREEN_ACTIVE       AERO_GUEST(0x8008F004u, 0x8008CF64u)
#define BOTH_READY          AERO_GUEST(0x8008F008u, 0x8008CF68u)
#define CHOICE_CONFIRMED    AERO_GUEST(0x8008F00Cu, 0x8008CF6Cu)
#define LAYOUT_PENDING      AERO_GUEST(0x8008F010u, 0x8008CF70u)
#define MUSIC_FADED         AERO_GUEST(0x8008F014u, 0x8008CF74u)
#define HOVER_TICK          AERO_GUEST(0x8008F018u, 0x8008CF78u)
#define PREVIEW_POSITIONS   AERO_GUEST(0x8008F01Cu, 0x8008CF7Cu)
#define PREVIEW_ROTATIONS   AERO_GUEST(0x8008F034u, 0x8008CF94u)
#define PREVIEW_SHADOWS     AERO_GUEST(0x8008F04Cu, 0x8008CFACu)
#define READY_TICK          AERO_GUEST(0x8008F084u, 0x8008CFE4u)
#define EMBLEM_COLOR        AERO_GUEST(0x80097710u, 0x80094F80u)
#define SELECT_SPRITES      AERO_GUEST(0x8019E700u, 0x8019B700u)
#define CAROUSEL_SLOTS      AERO_GUEST(0x8019E7C8u, 0x8019B7C8u)
#define CAROUSEL_SLOTS_2    AERO_GUEST(0x8019E7D0u, 0x8019B7D0u)
#define SCROLL_DIRECTIONS   AERO_GUEST(0x8019E7D5u, 0x8019B7D5u)
#define SELECT_FLAG_D7      AERO_GUEST(0x8019E7D7u, 0x8019B7D7u)
#define LAUNCH_STAGE        AERO_GUEST(0x8019E6ACu, 0x8019B6ACu)
#define LAUNCH_POSITIONS    AERO_GUEST(0x8019E6D8u, 0x8019B6D8u)

#define DRAW_PICTURE        AERO_ADDR(0x80053788u, 0x80054B5Cu)
#define DRAW_HEADING        AERO_ADDR(0x80053B7Cu, 0x80054F88u)

enum {
    PLAYERS = 2,
    CRAFT_COUNT = 10,
    CAROUSEL_SLOT_COUNT = 5,
    SELECT_SPRITE_COUNT = 10,

    SAVE_CRAFT_SHIFT = 22,
    SAVE_CRAFT_DEFAULTS = 0x3E,
    SAVE_LEVEL_SHIFT = 18,
    SAVE_LEVEL_MASK = 0xF,
    SAVE_LEVEL_FIRST = 5,
    SAVE_LEVEL_LAST = 10,

    HOVER_FRAMES = 60,
};

static const AeroSprite k_select_sprites[SELECT_SPRITE_COUNT] = {
    {96, 31, 48, 31, 115, 39, {0x803993F0u, 0x80391180u}, {0x80399F98u, 0x80391D28u}},
    {96, 14, 96, 14, 112, 70, {0x8039A860u, 0x803925F0u}, {0x8039ADA8u, 0x80392B38u}},
    {48, 18, 48, 18, 25, 65, {0x803A0AD0u, 0x80398870u}, {0x803A0C88u, 0x80398A28u}},
    {48, 18, 48, 18, 253, 65, {0x803A0CB0u, 0x80398A50u}, {0x803A0E68u, 0x80398C08u}},
    {80, 7, 80, 7, 25, 86, {0x8039E688u, 0x80396428u}, {0x8039E7A8u, 0x80396548u}},
    {80, 7, 80, 7, 230, 86, {0x8039E688u, 0x80396428u}, {0x8039E7A8u, 0x80396548u}},
    {80, 10, 80, 10, 216, 133, {0x80395F10u, 0x8038DC90u}, {0x803960A8u, 0x8038DE28u}},
    {64, 13, 64, 13, 134, 146, {0x803A0900u, 0x803986A0u}, {0x803A0AA8u, 0x80398848u}},
    {96, 3, 96, 3, 112, 196, {0x8039E838u, 0x803965D8u}, {0x8039E8D0u, 0x80396670u}},
    {32, 21, 26, 21, 147, 181, {0x803960D0u, 0x8038DE50u}, {0x80396228u, 0x8038DFA8u}},
};

static const AeroCarousel k_carousels[PLAYERS] = {
    {{0x8013FF95u, 0x8013D015u}, {0x8008EEA4u, 0x8008CE04u}, {0x8008EFC4u, 0x8008CF24u}, {0x8008EEB0u, 0x8008CE10u},
     {0x8008EED8u, 0x8008CE38u}, {0x8019E7C8u, 0x8019B7C8u}, {0x8008EFBCu, 0x8008CF1Cu}, CRAFT_COUNT, 2,
     CAROUSEL_SLOT_COUNT, 162, {23, 162, 149, 187}},
    {{0x8013FF96u, 0x8013D016u}, {0x8008EEA4u, 0x8008CE04u}, {0x8008EFD0u, 0x8008CF30u}, {0x8008EEB0u, 0x8008CE10u},
     {0x8008EED8u, 0x8008CE38u}, {0x8019E7D0u, 0x8019B7D0u}, {0x8008EFC0u, 0x8008CF20u}, CRAFT_COUNT, 2,
     CAROUSEL_SLOT_COUNT, 162, {170, 162, 296, 187}},
};

static const AeroArrowPair k_arrows[PLAYERS] = {
    {{0x8008F06Cu, 0x8008CFCCu}, {0x8008F064u, 0x8008CFC4u}, {0x8008EFBCu, 0x8008CF1Cu}, 42, 97, 163},
    {{0x8008F07Cu, 0x8008CFDCu}, {0x8008F074u, 0x8008CFD4u}, {0x8008EFC0u, 0x8008CF20u}, 189, 244, 163},
};

static gpr player_ready(int player) {
    return ADD32(PLAYERS_READY, player * 4);
}

static int is_ready(uint8_t* rdram, int player) {
    return MEM_BU(0, player_ready(player)) != 0;
}

static uint16_t pressed_buttons(uint8_t* rdram, int player) {
    return MEM_HU(0, player == 0 ? MENU_PRESSED : MENU_PRESSED_2);
}

static int crafts_match(uint8_t* rdram) {
    return MEM_B(SETUP_CRAFT, RACE_SETUP) == MEM_B(SETUP_CRAFT_2, RACE_SETUP);
}

static void store_select_layout(uint8_t* rdram) {
    const float side[PLAYERS] = {15.0f, -15.0f};
    for (int i = 0; i < SELECT_SPRITE_COUNT; ++i) {
        aero_store_sprite(rdram, ADD32(SELECT_SPRITES, i * SPRITE_SIZE), &k_select_sprites[i]);
    }
    aero_store_color(rdram, MENU_FADE_COLOR, 0x000000FFu);
    aero_store_rect(rdram, MENU_SCREEN_RECT, (AeroRect){0, 0, 319, 239});
    MEM_W(0, LAUNCH_STAGE) = 0;
    for (int player = 0; player < PLAYERS; ++player) {
        aero_guest_store_vector(rdram, LAUNCH_POSITIONS, player * PREVIEW_VECTOR,
                                (AeroVector){side[player], 0.0f, -100.0f});
    }
    for (int i = 0; i < CAROUSEL_SLOT_COUNT; ++i) {
        MEM_B(i, CAROUSEL_SLOTS) = 0;
        MEM_B(i, CAROUSEL_SLOTS_2) = 0;
    }
    for (int player = 0; player < PLAYERS; ++player) MEM_B(player, SCROLL_DIRECTIONS) = 0;
}

static void repair_saved_crafts(uint8_t* rdram) {
    const uint32_t record = (uint32_t)MEM_W(0, SAVE_CRAFTS);
    const uint32_t level = record >> SAVE_LEVEL_SHIFT & SAVE_LEVEL_MASK;
    if ((record >> SAVE_CRAFT_SHIFT & SAVE_CRAFT_DEFAULTS) == SAVE_CRAFT_DEFAULTS && level >= SAVE_LEVEL_FIRST &&
        level <= SAVE_LEVEL_LAST) {
        return;
    }
    aero_repair_save_half(rdram, SAVE_CRAFTS, 0x003F, SAVE_CRAFT_DEFAULTS << 6);
    aero_repair_save_byte(rdram, ADD32(SAVE_CRAFTS, 1), 0xC3, SAVE_LEVEL_FIRST << 2);
    MEM_B(0, SAVE_REPAIRS) = (int8_t)(MEM_BU(0, SAVE_REPAIRS) + 1);
}

static void init_versus_select(uint8_t* rdram) {
    store_select_layout(rdram);
    repair_saved_crafts(rdram);
    aero_load_unlocked(rdram, SAVE_CRAFTS, SAVE_CRAFT_SHIFT, CRAFTS_UNLOCKED, CRAFT_COUNT);
}

void aero_init_versus_select(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    init_versus_select(rdram);
}

static void step_player_craft(uint8_t* rdram, recomp_context* ctx, int player) {
    const gpr setup = RACE_SETUP;
    const gpr direction = player == 0 ? MENU_DIRECTION : MENU_DIRECTION_2;
    const gpr last_direction = player == 0 ? MENU_LAST_DIRECTION : MENU_LAST_DIRECTION_2;
    const int step = MEM_B(0, direction);
    if (is_ready(rdram, player) || MEM_B(0, last_direction) == step || !aero_is_step(step)) return;
    aero_step_selection(rdram, ADD32(setup, SETUP_CRAFT + player), CRAFTS_UNLOCKED, CRAFT_COUNT, step);
    const int preferred_paint = player;
    const int other_paint = MEM_B(SETUP_PAINT + 1 - player, setup);
    const int is_taken = other_paint == preferred_paint && crafts_match(rdram);
    MEM_B(SETUP_PAINT + player, setup) = is_taken ? 1 - preferred_paint : preferred_paint;
    aero_play_player_sound(rdram, ctx, SOUND_MOVE, player);
    MEM_B(player, SCROLL_DIRECTIONS) = MEM_B(0, direction);
}

static void read_player_buttons(uint8_t* rdram, recomp_context* ctx, int player) {
    const gpr ready = player_ready(player);
    const uint16_t pressed = pressed_buttons(rdram, player);
    if (pressed & MENU_ACCEPT_BUTTONS) {
        if (MEM_BU(0, ready) == 0) {
            MEM_B(0, ready) = 1;
            aero_play_player_sound(rdram, ctx, SOUND_ACCEPT, player);
        }
    } else if (pressed & MENU_BUTTON_B) {
        if (MEM_BU(0, ready) != 0) {
            MEM_B(0, ready) = 0;
            aero_play_player_sound(rdram, ctx, SOUND_CANCEL, player);
        } else {
            MEM_B(0, CANCEL_PRESSED) = 1;
            if (!is_ready(rdram, 1 - player)) aero_play_player_sound(rdram, ctx, SOUND_CANCEL, player);
        }
    }
}

void aero_read_versus_input(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x18 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    MEM_B(0, CANCEL_PRESSED) = 0;
    for (int player = 0; player < PLAYERS; ++player) step_player_craft(rdram, ctx, player);
    for (int player = 0; player < PLAYERS; ++player) read_player_buttons(rdram, ctx, player);
    ctx->r29 = caller_stack;
}

static void cycle_player_paint(uint8_t* rdram, int player) {
    const gpr setup = RACE_SETUP;
    if (is_ready(rdram, player) || (pressed_buttons(rdram, player) & MENU_BUTTON_R) == 0) return;
    int paint = MEM_B(SETUP_PAINT + player, setup);
    if (MEM_B(SETUP_CRAFT + player, setup) == 0) {
        paint = aero_next_paint(paint);
        if (crafts_match(rdram) && paint == MEM_B(SETUP_PAINT + 1 - player, setup)) paint = aero_next_paint(paint);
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
    const int tick = MEM_BU(0, HOVER_TICK);
    const float swing = aero_sine((float)((double)tick * 6.283185307179586 / 60.0));
    aero_guest_store_f32(rdram, PREVIEW_POSITIONS, 4, swing * 2.0f);
    aero_guest_store_f32(rdram, PREVIEW_POSITIONS, PREVIEW_VECTOR + 4, swing * -2.0f);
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
        aero_guest_store_f32(rdram, vectors[i], player * PREVIEW_VECTOR + 8, places[craft].z);
    }
}

void aero_draw_versus_previews(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x138, NORMAL = 0x6A, VIEWPORT_SIZE = 0x10 };
    static const AeroRect views[PLAYERS] = {{0, 60, 159, 179}, {160, 60, 319, 179}};
    hover_previews(rdram);
    for (int player = 0; player < PLAYERS; ++player) place_preview(rdram, player);

    const AeroPreviewPools pools = aero_open_preview(rdram, ctx, FRAME);
    const gpr holder = pools.holders[0];
    aero_guest_emit(rdram, holder, 0xE7000000u, 0);
    aero_guest_emit(rdram, holder, 0xBA001402u, 0);
    aero_guest_emit(rdram, holder, 0xBA001301u, 0x00080000u);
    aero_load_preview_camera(rdram, ctx, &pools, ADD32(ctx->r29, NORMAL), 1.25f,
                             (AeroVector){34.0f, 10.0f, 30.0f}, (AeroVector){0.0f, -5.0f, 0.0f});
    for (int player = 0; player < PLAYERS; ++player) {
        AeroDisplayList list = {rdram, MEM_W(0, holder)};
        aero_gfx(&list, 0x03800010u, (uint32_t)ADD32(PREVIEW_VIEWPORTS, player * VIEWPORT_SIZE));
        aero_gfx_scissor(&list, views[player]);
        MEM_W(0, holder) = (int32_t)list.cursor;
        const int32_t vector = player * PREVIEW_VECTOR;
        const AeroPreviewCraft craft = {ADD32(PREVIEW_POSITIONS, vector), ADD32(PREVIEW_ROTATIONS, vector),
                                        ADD32(PREVIEW_SHADOWS, vector), MEM_B(SETUP_CRAFT + player, RACE_SETUP),
                                        MEM_B(SETUP_PAINT + player, RACE_SETUP), 0};
        aero_draw_preview_craft(rdram, ctx, &pools, &craft);
    }
    AeroDisplayList list = {rdram, MEM_W(0, holder)};
    aero_gfx_full_scissor(&list);
    MEM_W(0, holder) = (int32_t)list.cursor;
    aero_close_preview(rdram, ctx, &pools);
}

static void draw_versus_emblem(uint8_t* rdram, gpr target) {
    uint8_t color[4];
    for (int i = 0; i < 4; ++i) color[i] = MEM_BU(i, EMBLEM_COLOR);
    aero_draw_machine_emblem(rdram, target, color, 102, 47, 115);
}

void aero_draw_versus_emblem(uint8_t* rdram, recomp_context* ctx) {
    draw_versus_emblem(rdram, ctx->r4);
}

void aero_draw_versus_brackets(uint8_t* rdram, recomp_context* ctx) {
    enum { STRIP = 64, WIDTH = 128, HEIGHT = 50, LEFT = 15, RIGHT = 175, TOP = 145, BOTTOM = 195 };
    const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, 0);
    aero_menu_call(rdram, ctx, BEGIN_BLENDED_PALETTE_TILE, frame.holder, ctx->r5, ctx->r6);
    AeroDisplayList list = {rdram, MEM_W(0, frame.holder)};
    aero_gfx_palette(&list, AERO_ADDR(0x803A08E8u, 0x80398688u));
    for (int s = 0; s < WIDTH; s += STRIP) {
        const int mirrored = LEFT + WIDTH - STRIP - s;
        aero_gfx_texture(&list, &(AeroTexture){TEXTURE_PALETTE, 4, AERO_ADDR(0x8039FC60u, 0x80397A00u),
                                               TEXTURE_CLAMPED, WIDTH, s, 0, s + STRIP - 1, HEIGHT - 1});
        aero_gfx_texture_rectangle(&list, mirrored, TOP, mirrored + STRIP, BOTTOM, (uint32_t)(s + STRIP - 1) << 21,
                                   MIRRORED_X_TEXTURE_STEP);
        aero_gfx_texture_rectangle(&list, RIGHT + s, TOP, RIGHT + s + STRIP, BOTTOM, (uint32_t)s << 21,
                                   UNIT_TEXTURE_STEP);
    }
    aero_gfx_pipe_sync(&list);
    MEM_W(0, frame.holder) = (int32_t)list.cursor;
    aero_close_list(rdram, ctx, frame);
}

static void draw_craft_labels(uint8_t* rdram, recomp_context* ctx, gpr holder, int craft, int16_t left) {
    enum { BADGES = 5, NO_BADGE = BADGES };
    static const struct { AeroRegional pixels, palette; } badges[BADGES + 1] = {
        {{0x803A2218u, 0x80399FB8u}, {0x803A2460u, 0x8039A200u}},
        {{0x803A1D38u, 0x80399AD8u}, {0x803A1F80u, 0x80399D20u}},
        {{0x803A1FA8u, 0x80399D48u}, {0x803A21F0u, 0x80399F90u}},
        {{0x803A2488u, 0x8039A228u}, {0x803A26D0u, 0x8039A470u}},
        {{0x803A26F8u, 0x8039A498u}, {0x803A2940u, 0x8039A6E0u}},
        {{0, 0}, {0, 0}},
    };
    static const uint8_t craft_badges[CRAFT_COUNT] = {0, 1, 2, 0, 3, 4, 4, 2, 1, 3};
    const int badge = craft < CRAFT_COUNT ? craft_badges[craft] : NO_BADGE;
    const AeroSprite sprites[] = {
        {32, 36, 32, 36, left + 2, 43, badges[badge].pixels, badges[badge].palette},
        {48, 9, 48, 9, left, 37, {0x803A3838u, 0x8039B5D8u}, {0x803A3918u, 0x8039B6B8u}},
        {48, 9, 48, 9, left, 75, {0x803A3930u, 0x8039B6D0u}, {0x803A3A10u, 0x8039B7B0u}},
    };
    for (int i = 0; i < 3; ++i) aero_draw_sprite(rdram, ctx, DRAW_BLENDED_SPRITE, holder, &sprites[i]);
}

void aero_draw_versus_labels(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x28 };
    static const int16_t left[PLAYERS] = {71, 214};
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, ctx->r4, FRAME);
    for (int player = 0; player < PLAYERS; ++player) {
        draw_craft_labels(rdram, ctx, frame.holder, MEM_BU(SETUP_CRAFT + player, RACE_SETUP), left[player]);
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

void aero_draw_versus_captions(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x20 };
    static const int16_t left[PLAYERS] = {26, 166};
    const uint16_t tile_width = aero_japan ? 128 : 127;
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, ctx->r4, FRAME);
    AeroSprite captions[PLAYERS];
    for (int player = 0; player < PLAYERS; ++player) {
        const int craft = MEM_BU(SETUP_CRAFT + player, RACE_SETUP);
        const uint32_t pixels = (uint32_t)MEM_W(craft * 4, CAPTION_PIXELS);
        const uint32_t palette = (uint32_t)MEM_W(craft * 4, CAPTION_PALETTES);
        captions[player] = (AeroSprite){128, 8, tile_width, 8, left[player], 204, {pixels, pixels}, {palette, palette}};
    }
    for (int player = 0; player < PLAYERS; ++player) {
        aero_draw_sprite(rdram, ctx, DRAW_BLENDED_TILE, frame.holder, &captions[player]);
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
    MEM_W(0, frame.holder) = (int32_t)list.cursor;
    aero_close_list(rdram, ctx, frame);
}

void aero_draw_versus_column(uint8_t* rdram, recomp_context* ctx) {
    enum { REPEATED_DOWN = 0x00010200 };
    aero_draw_intensity_image(rdram, ctx, ctx->r4, (AeroRegional){0x803BB5F0u, 0x803B3390u}, 128, 16, REPEATED_DOWN,
                              (AeroRect){97, 45, 221, 214});
}

void aero_draw_versus_ready(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x08, WORD_TILES = 2 };
    static const AeroSprite words[PLAYERS][WORD_TILES] = {
        {{48, 25, 41, 25, 20, 162, {0x80394E10u, 0x8038CB90u}, {0x80395070u, 0x8038CDF0u}},
         {48, 25, 34, 25, 111, 162, {0x80395098u, 0x8038CE18u}, {0x803952F8u, 0x8038D078u}}},
        {{48, 25, 35, 25, 173, 162, {0x80395320u, 0x8038D0A0u}, {0x80395580u, 0x8038D300u}},
         {48, 25, 41, 25, 258, 162, {0x803955A8u, 0x8038D328u}, {0x80395808u, 0x8038D588u}}},
    };
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, ctx->r4, FRAME);
    if (aero_blink_shown(rdram, READY_TICK)) {
        for (int player = 0; player < PLAYERS; ++player) {
            if (!is_ready(rdram, player)) continue;
            for (int i = 0; i < WORD_TILES; ++i) {
                aero_draw_sprite(rdram, ctx, DRAW_TILE, frame.holder, &words[player][i]);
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
        DRAW_PICTURE, DRAW_HEADING, DRAW_SPRITE, DRAW_SPRITE, DRAW_SPRITE,
        DRAW_SPRITE, DRAW_SPRITE, DRAW_BLENDED_SPRITE, DRAW_SPRITE, DRAW_TILE,
    };
    for (int i = first; i < first + count; ++i) {
        aero_menu_call(rdram, ctx, draws[i], holder, ADD32(SELECT_SPRITES, i * SPRITE_SIZE), ctx->r6);
    }
}

static void draw_versus_screen(uint8_t* rdram, recomp_context* ctx, const AeroPreviewPools* pools) {
    enum { HEADING_SPRITES = 2 };
    const gpr holder = pools->holders[0];
    draw_versus_emblem(rdram, holder);
    for (int player = 0; player < PLAYERS; ++player) {
        if (MEM_B(player, SCROLL_DIRECTIONS) != 0) scroll_player_carousel(rdram, ctx, holder, player);
        else draw_player_carousel(rdram, ctx, holder, player);
    }
    draw_part(rdram, ctx, aero_draw_versus_brackets, holder);
    draw_part(rdram, ctx, aero_draw_versus_column, holder);
    draw_select_sprites(rdram, ctx, holder, 0, HEADING_SPRITES);
    draw_part(rdram, ctx, aero_draw_versus_labels, holder);
    draw_select_sprites(rdram, ctx, holder, HEADING_SPRITES, SELECT_SPRITE_COUNT - HEADING_SPRITES);
    if (!is_ready(rdram, 0) || !is_ready(rdram, 1)) draw_part(rdram, ctx, aero_draw_versus_arrows, holder);
    if (is_ready(rdram, 0) || is_ready(rdram, 1)) draw_part(rdram, ctx, aero_draw_versus_ready, holder);
    if (MEM_BU(0, SCREEN_SHOWN) != 0) draw_part(rdram, ctx, aero_draw_versus_captions, holder);
    aero_cycle_versus_paint(rdram, ctx);
    ctx->r5 = pools->holders[1];
    ctx->r6 = pools->holders[2];
    draw_part(rdram, ctx, aero_draw_versus_previews, holder);
}

static void show_versus_screen(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    if (MEM_BU(0, SCREEN_SHOWN) != 0) return;
    MEM_B(0, SCREEN_SHOWN) = (int8_t)aero_fade_screen(rdram, ctx, 0.2f, 1);
    if (MEM_BU(0, MENU_LEAVING) != 0) draw_part(rdram, ctx, aero_cover_versus_select, holder);
    else aero_fill_menu_screen(rdram, ctx, holder);
    if (MEM_BU(0, SCREEN_SHOWN) != 0) MEM_B(0, MENU_LEAVING) = 0;
}

static void choose_crafts(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    const int ready = is_ready(rdram, 0);
    const int ready_2 = is_ready(rdram, 1);
    if (ready) MEM_B(0, SCROLL_DIRECTIONS) = 0;
    if (ready_2) MEM_B(1, SCROLL_DIRECTIONS) = 0;
    if (ready && ready_2) {
        MEM_B(0, BOTH_READY) = 1;
        MEM_B(0, SELECT_FLAG_D7) = 0;
    }
    if (MEM_BU(0, CANCEL_PRESSED) != 0) {
        if (!ready && !ready_2) MEM_B(0, SCREEN_ACTIVE) = 0;
        if (!aero_japan) MEM_B(0, CANCEL_PRESSED) = 0;
    }
    show_versus_screen(rdram, ctx, holder);
}

static void reset_versus_screen(uint8_t* rdram) {
    MEM_B(0, MUSIC_FADED) = 0;
    MEM_B(0, BOTH_READY) = 0;
    MEM_B(0, SCREEN_SHOWN) = 0;
    MEM_B(0, LAYOUT_PENDING) = 1;
    MEM_B(0, SCREEN_ACTIVE) = 1;
}

static void confirm_crafts(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    const int is_accepted = ((MEM_HU(0, MENU_PRESSED) | MEM_HU(0, MENU_PRESSED_2)) & MENU_ACCEPT_BUTTONS) != 0;
    if (is_accepted && MEM_BU(0, CHOICE_CONFIRMED) == 0) {
        MEM_B(0, CHOICE_CONFIRMED) = 1;
        aero_play_menu_sound(rdram, ctx, SOUND_ACCEPT);
    }
    if (!is_ready(rdram, 0) || !is_ready(rdram, 1)) {
        MEM_B(0, CHOICE_CONFIRMED) = 0;
        MEM_B(0, BOTH_READY) = 0;
    }
    if (MEM_BU(0, CHOICE_CONFIRMED) == 0) return;
    if (aero_fade_screen(rdram, ctx, 0.2f, 0) != 0) {
        for (int player = 0; player < PLAYERS; ++player) MEM_B(0, player_ready(player)) = 0;
        MEM_B(0, CHOICE_CONFIRMED) = 0;
        reset_versus_screen(rdram);
        MEM_W(0, MENU_PHASE) = PHASE_COURSE;
    }
    draw_part(rdram, ctx, aero_cover_versus_select, holder);
}

static void leave_versus_screen(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    if (MEM_BU(0, MUSIC_FADED) == 0) MEM_B(0, MUSIC_FADED) = (int8_t)aero_fade_music_out(rdram, ctx, 0.1f);
    const uint32_t finished = aero_fade_screen(rdram, ctx, 0.2f, 0);
    MEM_W(0, FADE_FINISHED) = (int32_t)finished;
    if (finished != 0) {
        reset_versus_screen(rdram);
        MEM_W(0, SCENE_REQUEST) = SCENE_TITLE;
    }
    aero_fill_menu_screen(rdram, ctx, holder);
}

void aero_run_versus_select(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x30 };
    const gpr targets[] = {ctx->r4, ctx->r5, ctx->r6};
    if (MEM_BU(0, LAYOUT_PENDING) != 0) {
        init_versus_select(rdram);
        MEM_B(0, LAYOUT_PENDING) = 0;
    }
    const int is_input_open = aero_japan || MEM_BU(0, SCREEN_ACTIVE) != 0;
    if (MEM_BU(0, CHOICE_CONFIRMED) == 0 && is_input_open) aero_read_versus_input(rdram, ctx);

    ctx->r4 = targets[0];
    ctx->r5 = targets[1];
    ctx->r6 = targets[2];
    const AeroPreviewPools pools = aero_open_preview(rdram, ctx, FRAME);
    draw_versus_screen(rdram, ctx, &pools);
    if (MEM_BU(0, BOTH_READY) == 0) choose_crafts(rdram, ctx, pools.holders[0]);
    else confirm_crafts(rdram, ctx, pools.holders[0]);
    if (MEM_BU(0, SCREEN_ACTIVE) == 0) leave_versus_screen(rdram, ctx, pools.holders[0]);
    aero_close_preview(rdram, ctx, &pools);
}

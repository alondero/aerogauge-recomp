#include "aero_menu_picture.h"

#define CONTROLLER_ASSET(address) RECORD_ASSET(0x80000000u + (address))

#define PLAYER_1_LAYOUT_ROW     AERO_GUEST(0x8008EBB0u, 0x8008CB10u)
#define PLAYER_2_LAYOUT_ROW     AERO_GUEST(0x8008EBB4u, 0x8008CB14u)
#define PLAYER_1_CHOSEN_LAYOUT  AERO_GUEST(0x8008EBB8u, 0x8008CB18u)
#define PLAYER_2_CHOSEN_LAYOUT  AERO_GUEST(0x8008EBBCu, 0x8008CB1Cu)
#define PLAYER_1_LAYOUT         AERO_GUEST(0x8008EBC0u, 0x8008CB20u)
#define PLAYER_2_LAYOUT         AERO_GUEST(0x8008EBC4u, 0x8008CB24u)
#define DEMO_PHASE              AERO_GUEST(0x8008EBC8u, 0x8008CB28u)
#define HIGHLIGHT_PHASE         AERO_GUEST(0x8008EBCCu, 0x8008CB2Cu)
#define SINGLE_LABEL_POSITIONS  AERO_GUEST(0x8008EBD0u, 0x8008CB30u)
#define PLAYER_1_LABEL_POSITIONS AERO_GUEST(0x8008EC18u, 0x8008CB78u)
#define PLAYER_2_LABEL_POSITIONS AERO_GUEST(0x8008EC60u, 0x8008CBC0u)
#define SINGLE_SETUP_PENDING    AERO_GUEST(0x8008ECB8u, 0x8008CC18u)
#define SINGLE_FADED_IN         AERO_GUEST(0x8008ECBCu, 0x8008CC1Cu)
#define SINGLE_ACTIVE           AERO_GUEST(0x8008ECC0u, 0x8008CC20u)
#define SINGLE_CONFIRMING       AERO_GUEST(0x8008ECC4u, 0x8008CC24u)
#define PLAYER_1_CONFIRMING     AERO_GUEST(0x8008ECC8u, 0x8008CC28u)
#define PLAYER_2_CONFIRMING     AERO_GUEST(0x8008ECCCu, 0x8008CC2Cu)
#define VERSUS_SETUP_PENDING    AERO_GUEST(0x8008ECD0u, 0x8008CC30u)
#define VERSUS_FADED_IN         AERO_GUEST(0x8008ECD4u, 0x8008CC34u)
#define VERSUS_ACTIVE           AERO_GUEST(0x8008ECD8u, 0x8008CC38u)
#define DEMO_PAD_Y              AERO_GUEST(0x8008ECDCu, 0x8008CC3Cu)
#define DEMO_CRAFT_ROTATION     AERO_GUEST(0x8008ECE0u, 0x8008CC40u)
#define DEMO_CRAFT_SHADOW       AERO_GUEST(0x8008ECECu, 0x8008CC4Cu)
#define DEMO_CRAFT_POSITION     AERO_GUEST(0x80097440u, 0x80094CB0u)
#define RESTING_CRAFT_ROTATION  AERO_GUEST(0x8009744Cu, 0x80094CBCu)
#define OPTION_PAGE             AERO_GUEST(0x8008F240u, 0x8008D1A0u)
#define PLAYER_1_CONTROLS       AERO_GUEST(0x8008F620u, 0x8008D580u)
#define PLAYER_2_CONTROLS       AERO_GUEST(0x8008F62Cu, 0x8008D58Cu)
#define PLAYER_2_DIRECTION      AERO_GUEST(0x8008F644u, 0x8008D5A4u)
#define PLAYER_2_LAST_DIRECTION AERO_GUEST(0x8019EE01u, 0x8019BE01u)
#define SINGLE_FRAME_RAILS      AERO_GUEST(0x80097998u, 0x80095208u)
#define LAYOUT_CONTROLS         AERO_GUEST(0x800979B0u, 0x80095220u)
#define PLAYER_COUNT            AERO_GUEST(0x8019E210u, 0x8019B210u)
#define CONTROLLER_SPRITES      AERO_GUEST(0x8019E218u, 0x8019B218u)
#define EXIT_SHADE_COLOR        AERO_GUEST(0x8019EDE4u, 0x8019BDE4u)
#define EXIT_SHADE_RECT         AERO_GUEST(0x8019EDF8u, 0x8019BDF8u)

#define TEXTURE_ORIGIN_COMMAND  0xB4000000u

#define PRESENT_PLAYERS         AERO_ADDR(0x80009488u, 0x80009A0Cu)
#define DRAW_VERSUS_RAILS       AERO_ADDR(0x8003D300u, 0x8003E110u)
#define BEGIN_RAIL_TILE         AERO_ADDR(0x8004A3B4u, 0x8004B464u)

enum {
    LAYOUT_COUNT = 6,
    LAYOUT_EXIT = 6,
    LAYOUT_GROUPS = 3,
    LAYOUTS_PER_GROUP = 2,
    LABELS_PER_LAYOUT = 3,
    LABEL_POSITIONS_SIZE = 12,
    LAYOUT_CONTROLS_SIZE = 10,
    LAYOUT_BUTTONS = 4,
    PLAYERS = 2,

    SINGLE_LIST_X = 0xE1,
    VERSUS_LIST_X = 0x88,

    DEMO_HALF = 30,
    DEMO_PERIOD = 60,
    DEMO_CRAFT = 2,
    DEMO_CRAFT_BRIGHTNESS = 0x96,

    RAIL_COUNT = 4,
    RAIL_SIZE = 6,
    RAIL_WIDTH = 16,
};

typedef enum {
    SPRITE_TITLE, SPRITE_CONTROLLER_1, SPRITE_CONTROLLER_2, SPRITE_LIST_TITLE, SPRITE_LIST_HIGHLIGHT, SPRITE_LABEL_1,
    SPRITE_LABEL_2, SPRITE_LABEL_3, SPRITE_LABEL_4, SPRITE_EXIT, CONTROLLER_SPRITE_COUNT,
} ControllerSprite;

typedef struct { gpr row, chosen, confirming, pressed, direction, last_direction; int32_t voice; } LayoutPlayer;

typedef struct { gpr setup_pending, faded_in, active; } SetupPage;

static LayoutPlayer layout_player(int player) {
    if (player == 0) {
        return (LayoutPlayer){PLAYER_1_LAYOUT_ROW, PLAYER_1_CHOSEN_LAYOUT, PLAYER_1_CONFIRMING, MENU_PRESSED,
                              MENU_DIRECTION, MENU_LAST_DIRECTION, MENU_VOICE};
    }
    return (LayoutPlayer){PLAYER_2_LAYOUT_ROW, PLAYER_2_CHOSEN_LAYOUT, PLAYER_2_CONFIRMING, MENU_PRESSED_2,
                          PLAYER_2_DIRECTION, PLAYER_2_LAST_DIRECTION, PLAYER_2_VOICE};
}

static uint8_t layout_row(uint8_t* rdram, int player) {
    return MEM_BU(0, player == 0 ? PLAYER_1_LAYOUT_ROW : PLAYER_2_LAYOUT_ROW);
}

static gpr controller_sprite(ControllerSprite sprite) {
    return ADD32(CONTROLLER_SPRITES, sprite * SPRITE_SIZE);
}

static void play_sound(uint8_t* rdram, recomp_context* ctx, uint32_t sound, int32_t voice) {
    aero_menu_call(rdram, ctx, PLAY_SOUND, sound, voice, 0);
}

static void apply_layout(uint8_t* rdram, gpr controls, gpr saved, uint8_t layout) {
    const gpr entry = ADD32(LAYOUT_CONTROLS, layout * LAYOUT_CONTROLS_SIZE);
    MEM_B(0, controls) = MEM_B(0, entry);
    for (int button = 1; button <= LAYOUT_BUTTONS; ++button) MEM_H(button * 2, controls) = MEM_H(button * 2, entry);
    MEM_B(0, saved) = (int8_t)layout;
}

void aero_apply_player1_layout(uint8_t* rdram, recomp_context* ctx) {
    apply_layout(rdram, PLAYER_1_CONTROLS, PLAYER_1_LAYOUT, (uint8_t)ctx->r4);
}

void aero_apply_player2_layout(uint8_t* rdram, recomp_context* ctx) {
    apply_layout(rdram, PLAYER_2_CONTROLS, PLAYER_2_LAYOUT, (uint8_t)ctx->r4);
}

static void layout_controller_setup(uint8_t* rdram) {
    static const AeroSprite k_title = {176, 7, 176, 7, 72, 45, CONTROLLER_ASSET(0x3505F8u),
                                       CONTROLLER_ASSET(0x350868u)};
    static const AeroSprite k_exit = {80, 12, 80, 12, 120, 180, CONTROLLER_ASSET(0x34CB58u),
                                      CONTROLLER_ASSET(0x34CD40u)};
    static const struct { ControllerSprite slot; AeroSprite sprite; } k_page_sprites[PLAYERS][8] = {
        {
            {SPRITE_CONTROLLER_1, {96, 117, 16, 117, 112, 60, CONTROLLER_ASSET(0x34CD68u),
                                   CONTROLLER_ASSET(0x34F950u)}},
            {SPRITE_LIST_TITLE, {48, 36, 48, 36, 225, 58, CONTROLLER_ASSET(0x350890u), CONTROLLER_ASSET(0x350BF8u)}},
            {SPRITE_LIST_HIGHLIGHT, {48, 28, 48, 28, 229, 60, CONTROLLER_ASSET(0x350C20u),
                                     CONTROLLER_ASSET(0x350EC8u)}},
            {SPRITE_LABEL_1, {64, 21, 64, 21, 47, 59, CONTROLLER_ASSET(0x34FCF8u), CONTROLLER_ASSET(0x34FFA0u)}},
            {SPRITE_LABEL_2, {64, 21, 64, 21, 47, 80, CONTROLLER_ASSET(0x3500E8u), CONTROLLER_ASSET(0x350390u)}},
            {SPRITE_LABEL_3, {64, 21, 64, 21, 47, 154, CONTROLLER_ASSET(0x352370u), CONTROLLER_ASSET(0x352618u)}},
            {SPRITE_LABEL_4, {96, 19, 89, 19, 24, 102, CONTROLLER_ASSET(0x351818u), CONTROLLER_ASSET(0x351BB0u)}},
        },
        {
            {SPRITE_CONTROLLER_1, {96, 117, 16, 117, 37, 60, CONTROLLER_ASSET(0x34CD68u), CONTROLLER_ASSET(0x34F950u)}},
            {SPRITE_CONTROLLER_2, {96, 117, 16, 117, 187, 60, CONTROLLER_ASSET(0x34CD68u),
                                   CONTROLLER_ASSET(0x34F950u)}},
            {SPRITE_LIST_TITLE, {48, 36, 48, 36, 136, 58, CONTROLLER_ASSET(0x350890u), CONTROLLER_ASSET(0x350BF8u)}},
            {SPRITE_LIST_HIGHLIGHT, {48, 28, 48, 28, 140, 60, CONTROLLER_ASSET(0x350C20u),
                                     CONTROLLER_ASSET(0x350EC8u)}},
            {SPRITE_LABEL_1, {16, 16, 16, 16, 92, 95, CONTROLLER_ASSET(0x34FB48u), CONTROLLER_ASSET(0x34FC50u)}},
            {SPRITE_LABEL_2, {16, 16, 16, 16, 242, 95, CONTROLLER_ASSET(0x34FB48u), CONTROLLER_ASSET(0x34FC50u)}},
            {SPRITE_LABEL_3, {16, 16, 16, 16, 105, 53, CONTROLLER_ASSET(0x3515D8u), CONTROLLER_ASSET(0x351660u)}},
            {SPRITE_LABEL_4, {16, 16, 16, 16, 255, 53, CONTROLLER_ASSET(0x351688u), CONTROLLER_ASSET(0x351710u)}},
        },
    };
    aero_store_color(rdram, MENU_FADE_COLOR, 0x000000FFu);
    aero_store_rect(rdram, MENU_SCREEN_RECT, (AeroRect){0, 0, 319, 239});
    aero_store_color(rdram, EXIT_SHADE_COLOR, 0x0000008Cu);
    aero_store_rect(rdram, EXIT_SHADE_RECT, (AeroRect){120, 180, 200, 192});
    aero_store_sprite(rdram, controller_sprite(SPRITE_TITLE), &k_title);
    aero_store_sprite(rdram, controller_sprite(SPRITE_EXIT), &k_exit);
    const int32_t players = MEM_W(0, PLAYER_COUNT);
    if (players == 1 || players == 2) {
        for (int i = 0; i < (players == 1 ? 7 : 8); ++i) {
            aero_store_sprite(rdram, controller_sprite(k_page_sprites[players - 1][i].slot),
                              &k_page_sprites[players - 1][i].sprite);
        }
    }
    MEM_B(0, PLAYER_1_LAYOUT_ROW) = MEM_BU(0, PLAYER_1_LAYOUT);
    MEM_B(0, PLAYER_2_LAYOUT_ROW) = MEM_BU(0, PLAYER_2_LAYOUT);
}

void aero_layout_controller_setup(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    layout_controller_setup(rdram);
}

static void move_layout_cursor(uint8_t* rdram, recomp_context* ctx, int player_number) {
    const LayoutPlayer player = layout_player(player_number);
    const int32_t direction = MEM_B(0, player.direction);
    if (MEM_B(0, player.last_direction) == direction) return;
    const uint8_t row = MEM_BU(0, player.row);
    if (direction == DIRECTION_UP) {
        MEM_B(0, player.row) = row == 0 ? LAYOUT_EXIT : row - 1;
    } else if (direction == DIRECTION_DOWN) {
        MEM_B(0, player.row) = row == LAYOUT_EXIT ? 0 : row + 1;
    } else {
        return;
    }
    play_sound(rdram, ctx, SOUND_MOVE, player.voice);
}

void aero_move_layout_cursor(uint8_t* rdram, recomp_context* ctx) {
    const uint8_t player = (uint8_t)ctx->r4;
    if (player != 1 && player != 2) return;
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    move_layout_cursor(rdram, ctx, player - 1);
    ctx->r29 = caller_stack;
}

static void draw_layout_plates(uint8_t* rdram, recomp_context* ctx, gpr target) {
    enum { PLATE_SPACING = 26, PLATE_TOP = 103, PLATE_RECORD = 0x8C };
    static const AeroRegional k_palette = CONTROLLER_ASSET(0x351078u);
    static const AeroPicture k_background = {TEXTURE_PALETTE, 4, CONTROLLER_ASSET(0x350EF0u), 48, 16};
    AeroSprite plate = {48, 16, 47, 16, 0, 0, CONTROLLER_ASSET(0x3512B8u), CONTROLLER_ASSET(0x351440u)};
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, target, 0xA8);
    AeroDisplayList list = aero_begin_tile(rdram, ctx, BEGIN_PALETTE_TILE, frame.holder, ctx->r5);
    aero_gfx_enable_palette(&list);
    aero_gfx_load_palette(&list, k_palette);
    aero_gfx_load_image(&list, &k_background, 0x00010200u, (AeroRect){0, 0, 48, 16});
    const int32_t players = MEM_W(0, PLAYER_COUNT);
    if (players == 1 || players == 2) {
        plate.x = players == 1 ? SINGLE_LIST_X : VERSUS_LIST_X;
        aero_gfx_fill_area(&list, (AeroRect){plate.x, 94, plate.x + 48, 177});
        aero_store_list(list, frame.holder);
        for (int group = 0; group < LAYOUT_GROUPS; ++group) {
            plate.y = PLATE_TOP + group * PLATE_SPACING;
            aero_draw_buffered_sprite(rdram, ctx, DRAW_TILE, frame.holder, ADD32(ctx->r29, PLATE_RECORD), &plate);
        }
    } else {
        aero_store_list(list, frame.holder);
    }
    aero_close_list(rdram, ctx, frame);
}

void aero_draw_layout_plates(uint8_t* rdram, recomp_context* ctx) {
    draw_layout_plates(rdram, ctx, ctx->r4);
}

static void draw_controller_sprite(uint8_t* rdram, recomp_context* ctx, uint32_t draw, gpr holder,
                                   ControllerSprite sprite) {
    aero_menu_call(rdram, ctx, draw, holder, controller_sprite(sprite), 0);
}

static void draw_single_rails(uint8_t* rdram, recomp_context* ctx, gpr target) {
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, target, 0x30);
    AeroDisplayList list = aero_begin_tile(rdram, ctx, BEGIN_RAIL_TILE, frame.holder, ctx->r5);
    for (int i = 0; i < RAIL_COUNT; ++i) {
        const gpr rail = ADD32(SINGLE_FRAME_RAILS, i * RAIL_SIZE);
        const int32_t left = MEM_H(0, rail);
        const int32_t top = MEM_H(2, rail);
        aero_gfx_texture_rectangle(&list, left, top, left + RAIL_WIDTH, top + MEM_BU(4, rail) * 8, 0,
                                   ONE_TEXEL_STEP);
    }
    aero_gfx_pipe_sync(&list);
    aero_store_list(list, frame.holder);
    aero_close_list(rdram, ctx, frame);
}

void aero_draw_single_rails(uint8_t* rdram, recomp_context* ctx) {
    draw_single_rails(rdram, ctx, ctx->r4);
}

static void blink_exit_shade(uint8_t* rdram, recomp_context* ctx, gpr target) {
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, target, 0x20);
    const uint8_t phase = MEM_BU(0, HIGHLIGHT_PHASE);
    if (phase >= BLINK_HALF && phase < BLINK_PERIOD) {
        aero_menu_call(rdram, ctx, FILL_RECT, frame.holder, EXIT_SHADE_COLOR, EXIT_SHADE_RECT);
    }
    aero_close_list(rdram, ctx, frame);
}

void aero_blink_exit_shade(uint8_t* rdram, recomp_context* ctx) {
    blink_exit_shade(rdram, ctx, ctx->r4);
}

static void draw_exit_shade(uint8_t* rdram, recomp_context* ctx, gpr holder, int is_exit_selected) {
    if (is_exit_selected) blink_exit_shade(rdram, ctx, holder);
    else aero_menu_call(rdram, ctx, FILL_RECT, holder, EXIT_SHADE_COLOR, EXIT_SHADE_RECT);
}

static void draw_controllers(uint8_t* rdram, recomp_context* ctx, gpr target) {
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, target, 0x28);
    const gpr holder = frame.holder;
    draw_controller_sprite(rdram, ctx, DRAW_SPRITE, holder, SPRITE_TITLE);
    draw_controller_sprite(rdram, ctx, DRAW_BACKGROUND, holder, SPRITE_CONTROLLER_1);
    draw_controller_sprite(rdram, ctx, DRAW_SPRITE, holder, SPRITE_LIST_TITLE);
    draw_controller_sprite(rdram, ctx, DRAW_SPRITE, holder, SPRITE_EXIT);
    const int32_t players = MEM_W(0, PLAYER_COUNT);
    if (players == 1) {
        draw_controller_sprite(rdram, ctx, DRAW_SPRITE, holder, SPRITE_LABEL_1);
        draw_controller_sprite(rdram, ctx, DRAW_SPRITE, holder, SPRITE_LABEL_2);
        draw_controller_sprite(rdram, ctx, DRAW_SPRITE, holder, SPRITE_LABEL_3);
        draw_controller_sprite(rdram, ctx, DRAW_TILE, holder, SPRITE_LABEL_4);
        draw_single_rails(rdram, ctx, holder);
        draw_exit_shade(rdram, ctx, holder, layout_row(rdram, 0) == LAYOUT_EXIT);
    } else if (players == 2) {
        draw_controller_sprite(rdram, ctx, DRAW_BACKGROUND, holder, SPRITE_CONTROLLER_2);
        draw_controller_sprite(rdram, ctx, DRAW_BACKGROUND, holder, SPRITE_LABEL_1);
        draw_controller_sprite(rdram, ctx, DRAW_BACKGROUND, holder, SPRITE_LABEL_2);
        draw_controller_sprite(rdram, ctx, DRAW_SPRITE, holder, SPRITE_LABEL_3);
        draw_controller_sprite(rdram, ctx, DRAW_SPRITE, holder, SPRITE_LABEL_4);
        aero_menu_call(rdram, ctx, DRAW_VERSUS_RAILS, holder, ctx->r5, ctx->r6);
        draw_exit_shade(rdram, ctx, holder,
                        layout_row(rdram, 0) == LAYOUT_EXIT || layout_row(rdram, 1) == LAYOUT_EXIT);
    }
    aero_close_list(rdram, ctx, frame);
}

void aero_draw_controllers(uint8_t* rdram, recomp_context* ctx) {
    draw_controllers(rdram, ctx, ctx->r4);
}

static void draw_button_lines(uint8_t* rdram, recomp_context* ctx, gpr target) {
    static const struct {
        AeroRegional palette;
        AeroPicture image;
        uint32_t modes;
        int count;
        AeroRect rects[5];
    } k_lines[] = {
        {CONTROLLER_ASSET(0x3510A0u), {TEXTURE_PALETTE, 4, CONTROLLER_ASSET(0x351090u), 16, 1}, 0x00080040u, 5,
         {{63, 64, 111, 65}, {110, 81, 179, 82}, {63, 85, 172, 86}, {41, 107, 151, 108}, {63, 159, 155, 160}}},
        {CONTROLLER_ASSET(0x351140u), {TEXTURE_PALETTE, 4, CONTROLLER_ASSET(0x3510B8u), 16, 16}, 0x00010200u, 3,
         {{110, 64, 111, 82}, {171, 85, 172, 94}, {178, 81, 179, 100}}},
        {CONTROLLER_ASSET(0x351BF0u), {TEXTURE_PALETTE, 4, CONTROLLER_ASSET(0x351BD8u), 16, 2}, 0x00080040u, 1,
         {{24, 150, 112, 152}}},
        {CONTROLLER_ASSET(0x351CF8u), {TEXTURE_PALETTE, 4, CONTROLLER_ASSET(0x351C08u), 16, 29}, 0x00080200u, 2,
         {{24, 121, 26, 150}, {111, 121, 113, 150}}},
    };
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, target, 0x178);
    AeroDisplayList list = aero_begin_tile(rdram, ctx, BEGIN_CUTOUT_TILE, frame.holder, ctx->r5);
    aero_gfx_enable_palette(&list);
    for (size_t i = 0; i < sizeof(k_lines) / sizeof(k_lines[0]); ++i) {
        const AeroPicture* image = &k_lines[i].image;
        aero_gfx_load_palette(&list, k_lines[i].palette);
        aero_gfx_load_image(&list, image, k_lines[i].modes, (AeroRect){0, 0, image->width, image->height});
        for (int rect = 0; rect < k_lines[i].count; ++rect) aero_gfx_fill_area(&list, k_lines[i].rects[rect]);
    }
    aero_store_list(list, frame.holder);
    aero_close_list(rdram, ctx, frame);
}

void aero_draw_button_lines(uint8_t* rdram, recomp_context* ctx) {
    draw_button_lines(rdram, ctx, ctx->r4);
}

static void store_group_title(uint8_t* rdram, gpr record, int group, int16_t x, int highlighted) {
    static const int16_t k_tops[LAYOUT_GROUPS] = {96, 122, 148};
    static const struct { AeroRegional pixels, palette; } k_titles[LAYOUT_GROUPS][2] = {
        {{CONTROLLER_ASSET(0x351D10u), CONTROLLER_ASSET(0x351DA8u)},
         {CONTROLLER_ASSET(0x351DC0u), CONTROLLER_ASSET(0x351E58u)}},
        {{CONTROLLER_ASSET(0x351E70u), CONTROLLER_ASSET(0x351F08u)},
         {CONTROLLER_ASSET(0x351F20u), CONTROLLER_ASSET(0x351FB8u)}},
        {{CONTROLLER_ASSET(0x351FD0u), CONTROLLER_ASSET(0x352068u)},
         {CONTROLLER_ASSET(0x352080u), CONTROLLER_ASSET(0x352118u)}},
    };
    const AeroSprite sprite = {48, 6, 41, 6, x, k_tops[group], k_titles[group][highlighted].pixels,
                               k_titles[group][highlighted].palette};
    aero_store_sprite(rdram, record, &sprite);
}

static void store_layout_name(uint8_t* rdram, gpr record, uint8_t row, int16_t x) {
    static const int16_t k_tops[LAYOUT_COUNT] = {103, 111, 129, 137, 155, 163};
    static const struct { AeroRegional pixels, palette; } k_names[LAYOUTS_PER_GROUP] = {
        {CONTROLLER_ASSET(0x351738u), CONTROLLER_ASSET(0x351800u)},
        {CONTROLLER_ASSET(0x351458u), CONTROLLER_ASSET(0x351520u)},
    };
    if (row >= LAYOUT_COUNT) return;
    const AeroSprite sprite = {48, 8, 47, 8, x, k_tops[row], k_names[row % LAYOUTS_PER_GROUP].pixels,
                               k_names[row % LAYOUTS_PER_GROUP].palette};
    aero_store_sprite(rdram, record, &sprite);
}

static void draw_records(uint8_t* rdram, recomp_context* ctx, uint32_t draw, gpr holder, gpr records, int count) {
    for (int i = 0; i < count; ++i) {
        aero_menu_call(rdram, ctx, draw, holder, ADD32(records, i * SPRITE_SIZE), 0);
    }
}

static int is_layout_in_group(uint8_t row, int group) {
    return row / LAYOUTS_PER_GROUP == group;
}

static void draw_single_layout_list(uint8_t* rdram, recomp_context* ctx, gpr target) {
    enum { RECORDS = 0x38 };
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, target, 0x90);
    const gpr records = ADD32(ctx->r29, RECORDS);
    const uint8_t row = layout_row(rdram, 0);
    for (int group = 0; group < LAYOUT_GROUPS; ++group) {
        store_group_title(rdram, ADD32(records, group * SPRITE_SIZE), group, SINGLE_LIST_X,
                          is_layout_in_group(row, group));
    }
    store_layout_name(rdram, ADD32(records, LAYOUT_GROUPS * SPRITE_SIZE), row, SINGLE_LIST_X);
    draw_records(rdram, ctx, DRAW_TILE, frame.holder, records, row == LAYOUT_EXIT ? LAYOUT_GROUPS : LAYOUT_GROUPS + 1);
    aero_close_list(rdram, ctx, frame);
}

void aero_draw_single_layout_list(uint8_t* rdram, recomp_context* ctx) {
    draw_single_layout_list(rdram, ctx, ctx->r4);
}

static void draw_versus_layout_list(uint8_t* rdram, recomp_context* ctx, gpr target) {
    enum { RECORDS = 0x2C };
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, target, 0x98);
    const gpr records = ADD32(ctx->r29, RECORDS);
    const uint8_t rows[PLAYERS] = {layout_row(rdram, 0), layout_row(rdram, 1)};
    int count = 0;
    for (; count < LAYOUT_GROUPS; ++count) {
        store_group_title(rdram, ADD32(records, count * SPRITE_SIZE), count, VERSUS_LIST_X,
                          is_layout_in_group(rows[0], count) || is_layout_in_group(rows[1], count));
    }
    for (int player = 0; player < PLAYERS; ++player) {
        if (rows[player] == LAYOUT_EXIT) continue;
        store_layout_name(rdram, ADD32(records, count++ * SPRITE_SIZE), rows[player], VERSUS_LIST_X);
    }
    draw_records(rdram, ctx, DRAW_TILE, frame.holder, records, count);
    aero_close_list(rdram, ctx, frame);
}

void aero_draw_versus_layout_list(uint8_t* rdram, recomp_context* ctx) {
    draw_versus_layout_list(rdram, ctx, ctx->r4);
}

static void draw_layout_cursor(uint8_t* rdram, recomp_context* ctx, gpr holder, gpr record, uint8_t row, int16_t x,
                               int is_player_2) {
    static const int16_t k_tops[LAYOUT_COUNT] = {102, 110, 129, 136, 154, 162};
    static const struct { AeroRegional pixels, palette; } k_arrows[PLAYERS] = {
        {CONTROLLER_ASSET(0x351158u), CONTROLLER_ASSET(0x3511A8u)},
        {CONTROLLER_ASSET(0x3511C0u), CONTROLLER_ASSET(0x351210u)},
    };
    if (row < LAYOUT_COUNT) {
        const AeroSprite sprite = {16, 9, 16, 9, x, k_tops[row], k_arrows[is_player_2].pixels,
                                   k_arrows[is_player_2].palette};
        aero_store_sprite(rdram, record, &sprite);
    }
    aero_menu_call(rdram, ctx, DRAW_BLENDED_SPRITE, holder, record, 0);
}

static void draw_single_layout_cursor(uint8_t* rdram, recomp_context* ctx, gpr target) {
    enum { RECORD = 0x18 };
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, target, 0x30);
    draw_layout_cursor(rdram, ctx, frame.holder, ADD32(ctx->r29, RECORD), layout_row(rdram, 0), 214, 0);
    aero_close_list(rdram, ctx, frame);
}

void aero_draw_single_layout_cursor(uint8_t* rdram, recomp_context* ctx) {
    draw_single_layout_cursor(rdram, ctx, ctx->r4);
}

static void draw_versus_layout_cursors(uint8_t* rdram, recomp_context* ctx, gpr target) {
    static const struct { int32_t record; int16_t x; } k_cursors[PLAYERS] = {{0x30, 125}, {0x1C, 186}};
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, target, 0x48);
    for (int player = 0; player < PLAYERS; ++player) {
        const uint8_t row = layout_row(rdram, player);
        if (row == LAYOUT_EXIT) continue;
        draw_layout_cursor(rdram, ctx, frame.holder, ADD32(ctx->r29, k_cursors[player].record), row,
                           k_cursors[player].x, player);
    }
    aero_close_list(rdram, ctx, frame);
}

void aero_draw_versus_layout_cursors(uint8_t* rdram, recomp_context* ctx) {
    draw_versus_layout_cursors(rdram, ctx, ctx->r4);
}

typedef struct { uint32_t draw; AeroSprite sprites[LABELS_PER_LAYOUT]; } LabelSet;

static void draw_labels(uint8_t* rdram, recomp_context* ctx, gpr holder, const LabelSet* labels, gpr positions) {
    enum { FRAME = 0x58, RECORDS = 0x18 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr records = ADD32(ctx->r29, RECORDS);
    for (int i = 0; i < LABELS_PER_LAYOUT; ++i) {
        AeroSprite sprite = labels->sprites[i];
        if (positions != 0) {
            sprite.x = MEM_H(i * 4, positions);
            sprite.y = MEM_H(i * 4 + 2, positions);
        }
        aero_store_sprite(rdram, ADD32(records, i * SPRITE_SIZE), &sprite);
    }
    draw_records(rdram, ctx, labels->draw, holder, records, LABELS_PER_LAYOUT);
    ctx->r29 = caller_stack;
}

static void draw_single_button_labels(uint8_t* rdram, recomp_context* ctx, gpr target, uint8_t layout) {
    const LabelSet labels = {DRAW_TILE, {
        {64, 8, 57, 8, 0, 0, CONTROLLER_ASSET(0x34FFC8u), CONTROLLER_ASSET(0x3500D0u)},
        {64, 8, 57, 8, 0, 0, CONTROLLER_ASSET(0x3503B8u), CONTROLLER_ASSET(0x3504C0u)},
        {64, 8, 57, 8, 0, 0, CONTROLLER_ASSET(0x3504D8u), CONTROLLER_ASSET(0x3505E0u)},
    }};
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, target, 0x20);
    draw_labels(rdram, ctx, frame.holder, &labels, ADD32(SINGLE_LABEL_POSITIONS, layout * LABEL_POSITIONS_SIZE));
    aero_close_list(rdram, ctx, frame);
}

void aero_draw_single_button_labels(uint8_t* rdram, recomp_context* ctx) {
    draw_single_button_labels(rdram, ctx, ctx->r4, (uint8_t)ctx->r5);
}

static void draw_player_button_labels(uint8_t* rdram, recomp_context* ctx, gpr holder, int player, int confirming) {
    const LabelSet labels = {DRAW_SPRITE, {
        {32, 10, 32, 10, 0, 0, CONTROLLER_ASSET(0x352130u), CONTROLLER_ASSET(0x3521D8u)},
        {32, 10, 32, 10, 0, 0, CONTROLLER_ASSET(0x3521F0u), CONTROLLER_ASSET(0x352298u)},
        {32, 10, 32, 10, 0, 0, CONTROLLER_ASSET(0x3522B0u), CONTROLLER_ASSET(0x352358u)},
    }};
    static const AeroRegional k_blank_pixels = CONTROLLER_ASSET(0x352640u);
    static const AeroRegional k_blank_palette = CONTROLLER_ASSET(0x3526D8u);
    static const int16_t k_blank_columns[PLAYERS][LABELS_PER_LAYOUT] = {{94, 76, 91}, {244, 226, 241}};
    static const int16_t k_blank_rows[LABELS_PER_LAYOUT] = {111, 85, 159};
    const gpr positions = player == 0 ? PLAYER_1_LABEL_POSITIONS : PLAYER_2_LABEL_POSITIONS;
    const uint8_t row = layout_row(rdram, player);
    if (row != LAYOUT_EXIT) {
        draw_labels(rdram, ctx, holder, &labels, ADD32(positions, row * LABEL_POSITIONS_SIZE));
    } else if (confirming) {
        const uint8_t chosen = MEM_BU(0, layout_player(player).chosen);
        draw_labels(rdram, ctx, holder, &labels, ADD32(positions, chosen * LABEL_POSITIONS_SIZE));
    } else {
        LabelSet blanks = {.draw = DRAW_SPRITE};
        for (int i = 0; i < LABELS_PER_LAYOUT; ++i) {
            blanks.sprites[i] = (AeroSprite){32, 9, 32, 9, k_blank_columns[player][i], k_blank_rows[i],
                                             k_blank_pixels, k_blank_palette};
        }
        draw_labels(rdram, ctx, holder, &blanks, 0);
    }
}

static void draw_versus_button_labels(uint8_t* rdram, recomp_context* ctx, gpr target, int confirming_1,
                                      int confirming_2) {
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, target, 0x20);
    draw_player_button_labels(rdram, ctx, frame.holder, 0, confirming_1);
    draw_player_button_labels(rdram, ctx, frame.holder, 1, confirming_2);
    aero_close_list(rdram, ctx, frame);
}

void aero_draw_versus_button_labels(uint8_t* rdram, recomp_context* ctx) {
    draw_versus_button_labels(rdram, ctx, ctx->r4, (uint8_t)ctx->r5 != 0, (uint8_t)ctx->r6 != 0);
}

static void blink_list_highlight(uint8_t* rdram, recomp_context* ctx, gpr target) {
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, target, 0x20);
    if (MEM_BU(0, HIGHLIGHT_PHASE) < BLINK_HALF) {
        draw_controller_sprite(rdram, ctx, DRAW_BLENDED_SPRITE, frame.holder, SPRITE_LIST_HIGHLIGHT);
    }
    aero_close_list(rdram, ctx, frame);
}

void aero_blink_list_highlight(uint8_t* rdram, recomp_context* ctx) {
    blink_list_highlight(rdram, ctx, ctx->r4);
}

void aero_begin_model_view(uint8_t* rdram, recomp_context* ctx, const AeroSceneFrame* frame,
                           const AeroModelView* view) {
    enum { FRAME = 0x70, NORMAL = 0x2E, PROJECTION = 0x30 };
    const AeroVector origin = {0.0f, 0.0f, 0.0f};
    const AeroVector up = {0.0f, 1.0f, 0.0f};
    const gpr display = frame->holders[SCENE_DISPLAY];
    const gpr matrices = frame->holders[SCENE_MATRICES];
    AeroDisplayList list = {rdram, MEM_W(0, display)};
    aero_gfx_pipe_sync(&list);
    aero_gfx(&list, 0xBA001402u, 0);
    aero_gfx(&list, 0xBA001301u, 0x00080000u);
    aero_gfx(&list, 0x03800010u, (uint32_t)aero_regional(view->viewport));
    aero_gfx(&list, view->scissor_first, view->scissor_second);
    aero_store_list(list, display);

    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr projection = ADD32(ctx->r29, PROJECTION);
    aero_guest_store_f32(rdram, ctx->r29, 0x10, 5.0f);
    aero_guest_store_f32(rdram, ctx->r29, 0x14, 500.0f);
    aero_guest_store_f32(rdram, ctx->r29, 0x18, 3.0f);
    aero_guest_call(rdram, ctx, AERO_PERSPECTIVE_F, projection, ADD32(ctx->r29, NORMAL), aero_float_to_word(55.0f),
                    aero_float_to_word(view->aspect));
    const AeroMatrix perspective = aero_guest_load_matrix(rdram, projection);
    const uint16_t normal = MEM_HU(NORMAL, ctx->r29);
    ctx->r29 = caller_stack;

    const AeroMatrix camera = aero_look_at_matrix(view->eye, origin, up);
    const AeroMatrix combined = aero_multiply_matrix(&camera, &perspective);
    const gpr matrix = MEM_W(0, matrices);
    aero_store_fixed_matrix(rdram, matrix, &combined);
    aero_guest_emit(rdram, display, 0xBC00000Eu, normal);
    aero_guest_emit(rdram, display, 0x01030040u, (uint32_t)matrix);
    MEM_W(0, matrices) = (int32_t)ADD32(matrix, MATRIX_SIZE);
}

void aero_draw_craft_model(uint8_t* rdram, recomp_context* ctx, const AeroSceneFrame* frame,
                           const AeroCraftModel* model) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x30);
    MEM_W(0x10, ctx->r29) = (int32_t)model->position;
    MEM_W(0x14, ctx->r29) = (int32_t)model->rotation;
    MEM_W(0x18, ctx->r29) = (int32_t)model->shadow;
    MEM_W(0x1C, ctx->r29) = model->effect;
    MEM_W(0x20, ctx->r29) = 0;
    MEM_W(0x24, ctx->r29) = model->paint;
    MEM_W(0x28, ctx->r29) = model->brightness;
    aero_guest_call(rdram, ctx, DRAW_CRAFT_MODEL, frame->holders[SCENE_DISPLAY], frame->holders[SCENE_MATRICES],
                    frame->holders[SCENE_LIGHTS], model->craft);
    ctx->r29 = caller_stack;
}

static void tilt_demo_craft(uint8_t* rdram, uint8_t row, int phase_half) {
    const float limit = 15.0f;
    if (row >= LAYOUT_COUNT) return;
    const float pitch = aero_guest_load_f32(rdram, DEMO_CRAFT_ROTATION, 0);
    const int raises = row % LAYOUTS_PER_GROUP != phase_half;
    if (raises && pitch < limit) {
        aero_guest_store_f32(rdram, DEMO_CRAFT_ROTATION, 0, (float)((double)pitch + 1.0));
    } else if (!raises && pitch > -limit) {
        aero_guest_store_f32(rdram, DEMO_CRAFT_ROTATION, 0, (float)((double)pitch - 1.0));
    }
}

static void step_steering_demo(uint8_t* rdram) {
    const uint8_t phase = MEM_BU(0, DEMO_PHASE);
    if (phase >= DEMO_PERIOD) return;
    const int half = phase / DEMO_HALF;
    tilt_demo_craft(rdram, layout_row(rdram, 0), half);
    if (phase % 2 == 0) aero_add_to_byte(rdram, DEMO_PAD_Y, 0, half == 0 ? 1 : -1);
}

static void copy_guest_vector(uint8_t* rdram, gpr to, gpr from) {
    for (int32_t i = 0; i < 12; i += 4) MEM_W(i, to) = MEM_W(i, from);
}

static void draw_steering_demo(uint8_t* rdram, recomp_context* ctx, AeroSceneFrame frame, gpr position,
                               gpr resting_rotation) {
    enum { PAD_X = 155, PAD_REST_Y = 107 };
    static const AeroModelView k_view = {
        {0x8008ECA8u, 0x8008CC08u}, 0xED04C1E0u, 0x001A827Cu, 5.0f / 3.0f, {0.0f, 0.0f, -30.0f}};
    copy_guest_vector(rdram, position, DEMO_CRAFT_POSITION);
    copy_guest_vector(rdram, resting_rotation, RESTING_CRAFT_ROTATION);
    const int16_t pad_y = layout_row(rdram, 0) == LAYOUT_EXIT ? PAD_REST_Y : MEM_BU(0, DEMO_PAD_Y);
    const AeroSprite pad = {16, 12, 16, 12, PAD_X, pad_y, CONTROLLER_ASSET(0x351228u), CONTROLLER_ASSET(0x351290u)};
    aero_draw_sprite(rdram, ctx, DRAW_BLENDED_SPRITE, frame.holders[SCENE_DISPLAY], &pad);
    aero_begin_model_view(rdram, ctx, &frame, &k_view);
    step_steering_demo(rdram);
    const AeroCraftModel model = {
        .craft = DEMO_CRAFT,
        .brightness = DEMO_CRAFT_BRIGHTNESS,
        .position = position,
        .rotation = layout_row(rdram, 0) == LAYOUT_EXIT ? resting_rotation : DEMO_CRAFT_ROTATION,
        .shadow = DEMO_CRAFT_SHADOW,
    };
    aero_draw_craft_model(rdram, ctx, &frame, &model);
    aero_step_counter(rdram, DEMO_PHASE, DEMO_PERIOD);
    aero_guest_emit(rdram, frame.holders[SCENE_DISPLAY], FULL_SCISSOR_FIRST, FULL_SCISSOR_SECOND);
}

void aero_draw_steering_demo(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x168, POSITION = 0x8C, RESTING_ROTATION = 0x80 };
    const AeroSceneFrame frame = aero_open_scene(rdram, ctx, FRAME);
    draw_steering_demo(rdram, ctx, frame, ADD32(ctx->r29, POSITION), ADD32(ctx->r29, RESTING_ROTATION));
    aero_close_scene(rdram, ctx, &frame);
}

static void draw_confirm_corners(uint8_t* rdram, recomp_context* ctx, gpr target, int left) {
    enum { LAST_TEXEL = 15, SPAN_X = 64, SPAN_Y = 56, TOP = 72, SIZE = 16, FLIPPED = 0x01000000 };
    static const AeroRegional k_palette = CONTROLLER_ASSET(0x3515C0u);
    static const AeroPicture k_corner = {TEXTURE_PALETTE, 4, CONTROLLER_ASSET(0x351538u), SIZE, SIZE};
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, target, 0x88);
    AeroDisplayList list = aero_begin_tile(rdram, ctx, BEGIN_CUTOUT_TILE, frame.holder, ctx->r5);
    aero_gfx_enable_palette(&list);
    aero_gfx_load_palette(&list, k_palette);
    aero_gfx_load_image(&list, &k_corner, TEXTURE_CLAMPED, (AeroRect){0, 0, SIZE, SIZE});
    for (int corner = 0; corner < 4; ++corner) {
        const uint32_t mirror_x = corner >> 1;
        const uint32_t mirror_y = corner & 1;
        const int x = left + (int)mirror_x * SPAN_X;
        const int y = TOP + (int)mirror_y * SPAN_Y;
        const uint32_t flipped = mirror_x && mirror_y ? FLIPPED : 0;
        aero_gfx(&list, 0xE4000000u | flipped | aero_rectangle_corner(x + SIZE, y + SIZE), aero_rectangle_corner(x, y));
        aero_gfx(&list, TEXTURE_ORIGIN_COMMAND, mirror_x * LAST_TEXEL << 21 | mirror_y * LAST_TEXEL << 5);
        aero_gfx(&list, 0xB3000000u, (mirror_x ? 0xFC00u : 0x0400u) << 16 | (mirror_y ? 0xFC00u : 0x0400u));
    }
    aero_store_list(list, frame.holder);
    ctx->r7 = (int32_t)TEXTURE_ORIGIN_COMMAND;
    aero_close_list(rdram, ctx, frame);
}

void aero_draw_player1_confirm_corners(uint8_t* rdram, recomp_context* ctx) {
    draw_confirm_corners(rdram, ctx, ctx->r4, 45);
}

void aero_draw_player2_confirm_corners(uint8_t* rdram, recomp_context* ctx) {
    draw_confirm_corners(rdram, ctx, ctx->r4, 195);
}

static void accept_layout(uint8_t* rdram, recomp_context* ctx, const LayoutPlayer* player, gpr active) {
    const uint8_t row = MEM_BU(0, player->row);
    if (row == LAYOUT_EXIT) {
        MEM_B(0, active) = 0;
    } else {
        MEM_B(0, player->chosen) = (int8_t)row;
        MEM_B(0, player->row) = LAYOUT_EXIT;
    }
    play_sound(rdram, ctx, SOUND_ACCEPT, player->voice);
}

static void withdraw_layout(uint8_t* rdram, recomp_context* ctx, const LayoutPlayer* player) {
    MEM_B(0, player->confirming) = 0;
    MEM_B(0, player->row) = MEM_BU(0, player->chosen);
    play_sound(rdram, ctx, SOUND_CANCEL, player->voice);
}

static void fade_setup_page_in(uint8_t* rdram, recomp_context* ctx, gpr holder, gpr faded_in) {
    if (MEM_BU(0, faded_in) != 0) return;
    MEM_B(0, faded_in) = (int8_t)aero_menu_fade(rdram, ctx, SECONDS_FIFTH, 1);
    aero_fill_menu_screen(rdram, ctx, holder);
}

static void leave_setup_page(uint8_t* rdram, const SetupPage* page) {
    MEM_B(0, page->setup_pending) = 1;
    MEM_B(0, page->faded_in) = 0;
    MEM_W(0, OPTION_PAGE) = 0;
}

static int fade_setup_page_out(uint8_t* rdram, recomp_context* ctx, gpr active) {
    const uint8_t faded = (uint8_t)aero_menu_fade(rdram, ctx, SECONDS_FIFTH, 0);
    MEM_B(0, active) = (int8_t)faded;
    return faded != 0;
}

static void prepare_setup_page(uint8_t* rdram, gpr setup_pending) {
    if (MEM_BU(0, setup_pending) == 0) return;
    layout_controller_setup(rdram);
    MEM_B(0, setup_pending) = 0;
}

static void read_single_input(uint8_t* rdram, recomp_context* ctx, const LayoutPlayer* player) {
    if (MEM_BU(0, SINGLE_ACTIVE) == 0) return;
    move_layout_cursor(rdram, ctx, 0);
    const uint16_t pressed = MEM_HU(0, player->pressed);
    if ((pressed & MENU_BUTTON_B) != 0) {
        if (MEM_BU(0, player->confirming) != 0) {
            withdraw_layout(rdram, ctx, player);
        } else {
            MEM_B(0, SINGLE_ACTIVE) = 0;
            play_sound(rdram, ctx, SOUND_CANCEL, player->voice);
        }
    } else if (aero_is_menu_accept(pressed)) {
        if (MEM_BU(0, player->row) != LAYOUT_EXIT) MEM_B(0, player->confirming) = 1;
        accept_layout(rdram, ctx, player, SINGLE_ACTIVE);
    }
}

static void draw_single_selection(uint8_t* rdram, recomp_context* ctx, gpr holder, const LayoutPlayer* player) {
    if (MEM_BU(0, player->row) != LAYOUT_EXIT) {
        draw_single_layout_cursor(rdram, ctx, holder);
        draw_single_button_labels(rdram, ctx, holder, MEM_BU(0, player->row));
    } else if (MEM_BU(0, player->confirming) != 0) {
        draw_single_button_labels(rdram, ctx, holder, MEM_BU(0, player->chosen));
    } else {
        return;
    }
    blink_list_highlight(rdram, ctx, holder);
}

void aero_run_single_controller_setup(uint8_t* rdram, recomp_context* ctx) {
    const SetupPage page = {SINGLE_SETUP_PENDING, SINGLE_FADED_IN, SINGLE_ACTIVE};
    const gpr targets[SCENE_LISTS] = {ctx->r4, ctx->r5, ctx->r6};
    LayoutPlayer player = layout_player(0);
    player.confirming = SINGLE_CONFIRMING;
    const gpr caller_stack = aero_guest_enter(ctx, 0x28);
    prepare_setup_page(rdram, page.setup_pending);
    read_single_input(rdram, ctx, &player);
    ctx->r29 = caller_stack;

    ctx->r4 = targets[SCENE_DISPLAY];
    ctx->r5 = targets[SCENE_MATRICES];
    ctx->r6 = targets[SCENE_LIGHTS];
    const AeroSceneFrame frame = aero_open_scene(rdram, ctx, 0x28);
    const gpr holder = frame.holders[SCENE_DISPLAY];
    draw_layout_plates(rdram, ctx, holder);
    draw_controllers(rdram, ctx, holder);
    draw_button_lines(rdram, ctx, holder);
    draw_single_layout_list(rdram, ctx, holder);
    draw_single_selection(rdram, ctx, holder, &player);
    aero_draw_scene_part(rdram, ctx, aero_draw_steering_demo, &frame);
    fade_setup_page_in(rdram, ctx, holder, page.faded_in);
    if (MEM_BU(0, page.active) == 0) {
        if (fade_setup_page_out(rdram, ctx, page.active)) {
            if (MEM_BU(0, player.confirming) != 0) {
                apply_layout(rdram, PLAYER_1_CONTROLS, PLAYER_1_LAYOUT, MEM_BU(0, player.chosen));
                MEM_B(0, player.confirming) = 0;
            }
            leave_setup_page(rdram, &page);
        }
        aero_fill_menu_screen(rdram, ctx, holder);
    }
    aero_close_scene(rdram, ctx, &frame);
}

static void read_versus_input(uint8_t* rdram, recomp_context* ctx, int player_number) {
    const LayoutPlayer player = layout_player(player_number);
    if (MEM_BU(0, player.confirming) != 0) return;
    move_layout_cursor(rdram, ctx, player_number);
    if (!aero_is_menu_accept(MEM_HU(0, player.pressed))) return;
    if (MEM_BU(0, player.row) != LAYOUT_EXIT) {
        MEM_H(0, player.pressed) = 0;
        MEM_B(0, player.confirming) = 1;
    }
    accept_layout(rdram, ctx, &player, VERSUS_ACTIVE);
}

static void read_versus_confirmation(uint8_t* rdram, recomp_context* ctx, gpr holder, int player_number) {
    const LayoutPlayer player = layout_player(player_number);
    if (MEM_BU(0, player.confirming) == 0) return;
    const uint16_t pressed = MEM_HU(0, player.pressed);
    if ((pressed & MENU_BUTTON_B) != 0) withdraw_layout(rdram, ctx, &player);
    else if (aero_is_menu_accept(pressed)) accept_layout(rdram, ctx, &player, VERSUS_ACTIVE);
    if (player_number == 0) aero_draw_menu_part(rdram, ctx, aero_draw_player1_confirm_corners, holder);
    else aero_draw_menu_part(rdram, ctx, aero_draw_player2_confirm_corners, holder);
}

static int is_any_confirming(uint8_t* rdram) {
    return MEM_BU(0, PLAYER_1_CONFIRMING) != 0 || MEM_BU(0, PLAYER_2_CONFIRMING) != 0;
}

static void apply_confirmed_layouts(uint8_t* rdram) {
    if (MEM_BU(0, PLAYER_1_CONFIRMING) != 0) {
        apply_layout(rdram, PLAYER_1_CONTROLS, PLAYER_1_LAYOUT, MEM_BU(0, PLAYER_1_CHOSEN_LAYOUT));
        MEM_B(0, PLAYER_1_CONFIRMING) = 0;
    }
    if (MEM_BU(0, PLAYER_2_CONFIRMING) != 0) {
        apply_layout(rdram, PLAYER_2_CONTROLS, PLAYER_2_LAYOUT, MEM_BU(0, PLAYER_2_CHOSEN_LAYOUT));
        MEM_B(0, PLAYER_2_CONFIRMING) = 0;
    }
}

void aero_run_versus_controller_setup(uint8_t* rdram, recomp_context* ctx) {
    const SetupPage page = {VERSUS_SETUP_PENDING, VERSUS_FADED_IN, VERSUS_ACTIVE};
    const gpr target = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x28);
    prepare_setup_page(rdram, page.setup_pending);
    read_versus_input(rdram, ctx, 0);
    read_versus_input(rdram, ctx, 1);
    ctx->r29 = caller_stack;

    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, target, 0x28);
    draw_layout_plates(rdram, ctx, frame.holder);
    draw_controllers(rdram, ctx, frame.holder);
    draw_versus_layout_list(rdram, ctx, frame.holder);
    draw_versus_layout_cursors(rdram, ctx, frame.holder);
    draw_versus_button_labels(rdram, ctx, frame.holder, MEM_BU(0, PLAYER_1_CONFIRMING) != 0,
                              MEM_BU(0, PLAYER_2_CONFIRMING) != 0);
    if (layout_row(rdram, 0) != LAYOUT_EXIT || layout_row(rdram, 1) != LAYOUT_EXIT || is_any_confirming(rdram)) {
        blink_list_highlight(rdram, ctx, frame.holder);
    }
    if (is_any_confirming(rdram)) {
        read_versus_confirmation(rdram, ctx, frame.holder, 0);
        read_versus_confirmation(rdram, ctx, frame.holder, 1);
    } else if (((MEM_HU(0, MENU_PRESSED) | MEM_HU(0, MENU_PRESSED_2)) & MENU_BUTTON_B) != 0) {
        MEM_B(0, VERSUS_ACTIVE) = 0;
        play_sound(rdram, ctx, SOUND_CANCEL, MENU_VOICE);
    }
    fade_setup_page_in(rdram, ctx, frame.holder, page.faded_in);
    if (MEM_BU(0, page.active) == 0) {
        if (fade_setup_page_out(rdram, ctx, page.active)) {
            apply_confirmed_layouts(rdram);
            leave_setup_page(rdram, &page);
        }
        aero_fill_menu_screen(rdram, ctx, frame.holder);
    }
    aero_close_list(rdram, ctx, frame);
}

void aero_run_controller_setup(uint8_t* rdram, recomp_context* ctx) {
    const AeroSceneFrame frame = aero_open_scene(rdram, ctx, 0x28);
    const int32_t players = (int32_t)aero_menu_query(rdram, ctx, PRESENT_PLAYERS, ctx->r4, ctx->r5, ctx->r6);
    if (players == 1 || players == 2) MEM_W(0, PLAYER_COUNT) = players;
    if (players == 1) aero_draw_scene_part(rdram, ctx, aero_run_single_controller_setup, &frame);
    else if (players == 2) aero_draw_scene_part(rdram, ctx, aero_run_versus_controller_setup, &frame);
    aero_step_counter(rdram, HIGHLIGHT_PHASE, BLINK_PERIOD);
    aero_close_scene(rdram, ctx, &frame);
}

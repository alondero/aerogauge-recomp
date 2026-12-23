#include "aero_menu_sprite.h"
#include "aero_menu_tiles.h"

#define SOUND_LEVELS         AERO_GUEST(0x8008EE40u, 0x8008CDA0u)
#define OPTIONS_PAGE         AERO_GUEST(0x8008F240u, 0x8008D1A0u)
#define OPTIONS_ITEM         AERO_GUEST(0x8008F244u, 0x8008D1A4u)
#define DIFFICULTY_CHOICE    AERO_GUEST(0x8008F248u, 0x8008D1A8u)
#define HANDICAP_CHOICE      AERO_GUEST(0x8008F24Cu, 0x8008D1ACu)
#define PAGE_ACCEPTED        AERO_GUEST(0x8008F250u, 0x8008D1B0u)
#define MENU_MODE            AERO_GUEST(0x8008F290u, 0x8008D1F0u)
#define MENU_PHASE           AERO_GUEST(0x8008F294u, 0x8008D1F4u)
#define RACE_SETUP           AERO_GUEST(0x8013FF90u, 0x8013D010u)
#define SOUND_SETTINGS       AERO_GUEST(0x8019E4A0u, 0x8019B4A0u)
#define OPTIONS_SPRITES      AERO_GUEST(0x8019EA68u, 0x8019BA68u)
#define PANEL_COLOR          AERO_GUEST(0x8019EBBCu, 0x8019BBBCu)
#define FORMAT_NOTICE_COLOR  AERO_GUEST(0x8019EBC0u, 0x8019BBC0u)
#define PANEL_RECT           AERO_GUEST(0x8019EBC8u, 0x8019BBC8u)
#define DIFFICULTY_RECT      AERO_GUEST(0x8019EBD0u, 0x8019BBD0u)
#define HANDICAP_RECT        AERO_GUEST(0x8019EBD8u, 0x8019BBD8u)
#define OPTIONS_STICK_X      AERO_GUEST(0x8019EBE0u, 0x8019BBE0u)
#define OPTIONS_ACROSS       AERO_GUEST(0x8019EBE8u, 0x8019BBE8u)
#define OPTIONS_ALONG        AERO_GUEST(0x8019EBE9u, 0x8019BBE9u)
#define LAST_ACROSS          AERO_GUEST(0x8019EBEAu, 0x8019BBEAu)
#define CONFIRMED_RESET      AERO_GUEST(0x8019EBECu, 0x8019BBECu)
#define CONFIRM_ANSWER       AERO_GUEST(0x8019EBEDu, 0x8019BBEDu)
#define FORMAT_STEP          AERO_GUEST(0x8019EBEEu, 0x8019BBEEu)
#define FOOTER_SPRITES       AERO_GUEST(0x8019ED80u, 0x8019BD80u)
#define BORDER_SPRITES       AERO_GUEST(0x8019EDB0u, 0x8019BDB0u)
#define SHADE_COLOR          AERO_GUEST(0x8019EDE4u, 0x8019BDE4u)
#define EXIT_RECT            AERO_GUEST(0x8019EDF8u, 0x8019BDF8u)
#define PAD_STICKS_X         AERO_GUEST(0x8019EE08u, 0x8019BE08u)
#define PAD_STICKS_Y         AERO_GUEST(0x8019EE10u, 0x8019BE10u)

#define PAD_STICK_X          AERO_ADDR(0x800093E8u, 0x8000995Cu)
#define PAD_STICK_Y          AERO_ADDR(0x80009410u, 0x80009988u)
#define PAD_PRESSED          AERO_ADDR(0x80009460u, 0x800099E0u)
#define PRESENT_PLAYERS      AERO_ADDR(0x80009488u, 0x80009A0Cu)

enum {
    STICK_THRESHOLD = 0x28,
    SOUND_CANCEL = 0x26,
    OPTIONS_VOICE = 5,
    MUSIC_OPTIONS = 0x12,

    RESET_RECORDS = 1,
    RESET_SOUND = 2,
    FORMAT_FIRST_NOTICE = 1,

    SOUND_LEVEL_DEFAULT = 0xFA,
    SOUND_LEVEL_MINIMUM = 0xA4,
    SOUND_LEVEL_RANGE = 100,
    VOLUME_MAXIMUM = 0x7FFF,
    VOLUME_DEFAULT = (SOUND_LEVEL_DEFAULT - SOUND_LEVEL_MINIMUM) * VOLUME_MAXIMUM / SOUND_LEVEL_RANGE,
    SETTINGS_MUSIC_VOLUME = 2,
    SETTINGS_VOICE_VOLUMES = 4,
    VOICE_COUNT = 7,
    ENGINE_VOICE_COUNT = 2,

    OPTION_DIFFICULTY_LEVEL = 5,
    OPTION_HANDICAP_ANSWER = 9,
    OPTION_CONFIRM_ANSWER = 14,
    OPTION_SELECTED_ITEM = 15,
    DIFFICULTY_LEVELS = 3,
    HANDICAP_ANSWERS = 2,
    OPTION_ITEMS = 6,

    MODE_VERSUS = 3,
    MODE_OPTIONS = 4,
    MENU_MODES = 6,
    OPTIONS_PAGES = 3,
    PHASE_CRAFT = 1,
    BORDER_SPRITE_SIZE = 0x18,
    BORDER_BADGE_PALETTE = 0x970,
    BORDER_TITLE_PALETTE = 0x3C8,

    MENU_PLAYERS = 2,
    PLAYER_DIRECTION_SIZE = 4,
};

typedef struct { int index; AeroSprite sprite; } AeroOptionSprite;
typedef struct { AeroRegional badge, title; } AeroBorderPixels;

static gpr option_sprite(int index) {
    return ADD32(OPTIONS_SPRITES, index * SPRITE_SIZE);
}

static void play_options_sound(uint8_t* rdram, recomp_context* ctx, uint32_t sound) {
    aero_menu_call(rdram, ctx, PLAY_SOUND, sound, OPTIONS_VOICE, 0);
}

static void restore_default_sound(uint8_t* rdram) {
    MEM_H(0, SOUND_LEVELS) = SOUND_LEVEL_DEFAULT;
    MEM_H(2, SOUND_LEVELS) = SOUND_LEVEL_DEFAULT;
    MEM_H(SETTINGS_MUSIC_VOLUME, SOUND_SETTINGS) = VOLUME_DEFAULT;
    MEM_H(0, MUSIC_VOLUME_LEVEL) = VOLUME_DEFAULT;
    for (int voice = 0; voice < VOICE_COUNT; ++voice) {
        const int16_t volume = voice < ENGINE_VOICE_COUNT ? VOLUME_DEFAULT * 9 / 10 : VOLUME_DEFAULT;
        MEM_H(SETTINGS_VOICE_VOLUMES + voice * 2, SOUND_SETTINGS) = volume;
        MEM_H(voice * VOICE_SIZE + VOICE_VOLUME, SOUND_VOICES) = voice == OPTIONS_VOICE ? MUSIC_FULL_VOLUME : volume;
    }
}

static void read_across_direction(uint8_t* rdram) {
    const int32_t stick = MEM_W(0, PAD_STICKS_X);
    MEM_B(0, OPTIONS_ACROSS) = 0;
    MEM_W(0, OPTIONS_STICK_X) = stick;
    if (stick >= -STICK_THRESHOLD && stick <= STICK_THRESHOLD) return;
    MEM_B(0, OPTIONS_ACROSS) = stick > 0 ? 1 : -1;
    MEM_B(0, OPTIONS_ALONG) = 0;
}

static void move_confirm_answer(uint8_t* rdram, recomp_context* ctx) {
    const int8_t across = MEM_B(0, OPTIONS_ACROSS);
    if (MEM_B(0, LAST_ACROSS) == across) return;
    if (across != 0) {
        MEM_B(0, CONFIRM_ANSWER) = MEM_B(0, CONFIRM_ANSWER) ^ 1;
        play_options_sound(rdram, ctx, SOUND_MOVE);
    }
    MEM_B(0, LAST_ACROSS) = MEM_B(0, OPTIONS_ACROSS);
}

static int accept_reset(uint8_t* rdram, recomp_context* ctx, int still_open) {
    const int8_t subject = MEM_B(0, CONFIRMED_RESET);
    if (subject == RESET_RECORDS) {
        MEM_B(0, FORMAT_STEP) = FORMAT_FIRST_NOTICE;
    } else if (subject == RESET_SOUND) {
        restore_default_sound(rdram);
        MEM_B(0, FORMAT_STEP) = 0;
        MEM_B(0, CONFIRMED_RESET) = 0;
        still_open = 0;
    }
    play_options_sound(rdram, ctx, SOUND_ACCEPT);
    return still_open;
}

void aero_read_reset_confirmation(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x20 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    int still_open = MEM_BU(0, CONFIRMED_RESET);
    read_across_direction(rdram);
    move_confirm_answer(rdram, ctx);
    const uint16_t pressed = MEM_HU(0, MENU_PRESSED);
    const int accepts = (pressed & (MENU_BUTTON_A | MENU_BUTTON_Z)) != 0;
    if (accepts && MEM_B(0, CONFIRM_ANSWER) != 0) {
        still_open = accept_reset(rdram, ctx, still_open);
    } else if (accepts || (pressed & MENU_BUTTON_B) != 0) {
        still_open = 0;
        play_options_sound(rdram, ctx, SOUND_CANCEL);
    }
    ctx->r29 = caller_stack;
    ctx->r2 = still_open;
}

static const AeroOptionSprite k_option_sprites[] = {
    {0, {64, 39, 64, 39, 34, 62, {0x803C6AC8u, 0x803BE7B8u}, {0x803C6FB0u, 0x803BECA0u}}},
    {1, {176, 11, 176, 11, 103, 51, {0x803C05D8u, 0x803B8378u}, {0x803C09A8u, 0x803B8748u}}},
    {2, {176, 11, 176, 11, 103, 62, {0x803C8328u, 0x803C0018u}, {0x803C86F8u, 0x803C03E8u}}},
    {3, {176, 11, 176, 11, 103, 73, {0x803BF588u, 0x803B7328u}, {0x803BF958u, 0x803B76F8u}}},
    {4, {176, 23, 176, 23, 104, 87, {0x803C09D0u, 0x803B8770u}, {0x803C11C0u, 0x803B8F60u}}},
    {6, {176, 11, 176, 11, 103, 118, {0x803C01E0u, 0x803B7F80u}, {0x803C05B0u, 0x803B8350u}}},
    {7, {48, 13, 48, 13, 104, 131, {0x803C0078u, 0x803B7E18u}, {0x803C01B8u, 0x803B7F58u}}},
    {8, {48, 13, 48, 13, 231, 131, {0x803BFC50u, 0x803B79F0u}, {0x803BFD90u, 0x803B7B30u}}},
    {10, {176, 11, 176, 11, 103, 153, {0x803C7B38u, 0x803BF828u}, {0x803C7F08u, 0x803BFBF8u}}},
    {11, {176, 11, 176, 11, 103, 164, {0x803C7F30u, 0x803BFC20u}, {0x803C8300u, 0x803BFFF0u}}},
    {12, {128, 16, 128, 16, 93, 89, {0x803C7708u, 0x803BF3F8u}, {0x803C7B10u, 0x803BF800u}}},
    {13, {128, 28, 128, 28, 93, 108, {0x803C6FD8u, 0x803BECC8u}, {0x803C76E0u, 0x803BF3D0u}}},
    {16, {80, 12, 80, 12, 120, 180, {0x8034CB58u, 0x80344E08u}, {0x8034CD40u, 0x80344FF0u}}},
};

static const AeroSprite k_difficulty_levels[DIFFICULTY_LEVELS] = {
    {64, 23, 64, 23, 104, 87, {0x803C39A8u, 0x803BB6A8u}, {0x803C3F70u, 0x803BBC70u}},
    {64, 23, 64, 23, 163, 87, {0x803C11E8u, 0x803B8F88u}, {0x803C17B0u, 0x803B9550u}},
    {64, 23, 64, 23, 222, 87, {0x803C2A28u, 0x803BA788u}, {0x803C2FF0u, 0x803BAD50u}},
};

static const AeroSprite k_handicap_answers[HANDICAP_ANSWERS] = {
    {48, 13, 48, 13, 231, 131, {0x803BF980u, 0x803B7720u}, {0x803BFBF8u, 0x803B7998u}},
    {48, 13, 48, 13, 104, 131, {0x803BFDB8u, 0x803B7B58u}, {0x803C0030u, 0x803B7DD0u}},
};

static const AeroSprite k_confirm_answers[] = {
    {64, 28, 64, 28, 157, 108, {0x803C3FD8u, 0x803BBCC8u}, {0x803C46E0u, 0x803BC3D0u}},
    {64, 28, 64, 28, 93, 108, {0x803C62C8u, 0x803BDFB8u}, {0x803C69D0u, 0x803BE6C0u}},
};

static const AeroSprite k_selected_items[OPTION_ITEMS] = {
    {176, 11, 176, 11, 103, 51, {0x803C3058u, 0x803BADB8u}, {0x803C37F0u, 0x803BB550u}},
    {176, 11, 176, 11, 103, 62, {0x803C59D8u, 0x803BD6C8u}, {0x803C6170u, 0x803BDE60u}},
    {176, 11, 176, 11, 103, 73, {0x803C1838u, 0x803B95A8u}, {0x803C1FD0u, 0x803B9D40u}},
    {176, 11, 176, 11, 103, 118, {0x803C2128u, 0x803B9E88u}, {0x803C28C0u, 0x803BA620u}},
    {176, 11, 176, 11, 103, 153, {0x803C47A8u, 0x803BC498u}, {0x803C4F40u, 0x803BCC30u}},
    {176, 11, 176, 11, 103, 164, {0x803C50D8u, 0x803BCDC8u}, {0x803C5870u, 0x803BD560u}},
};

void aero_set_up_options_menu(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x18 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    if (MEM_B(0, PAGE_ACCEPTED) != 0) {
        MEM_B(0, PAGE_ACCEPTED) = 0;
    } else {
        MEM_H(0, MUSIC_VOLUME_LEVEL) = MUSIC_FULL_VOLUME;
        aero_menu_call(rdram, ctx, START_MUSIC, MUSIC_OPTIONS, 0, ctx->r6);
    }
    MEM_B(0, CONFIRMED_RESET) = 0;
    aero_store_color(rdram, MENU_FADE_COLOR, 0x000000FFu);
    aero_store_color(rdram, SHADE_COLOR, 0x0000008Cu);
    aero_store_color(rdram, PANEL_COLOR, 0x006BA5FFu);
    aero_store_color(rdram, FORMAT_NOTICE_COLOR, 0xFFFFFFFFu);
    aero_store_rect(rdram, MENU_SCREEN_RECT, (AeroRect){0, 0, 319, 239});
    aero_store_rect(rdram, EXIT_RECT, (AeroRect){120, 180, 200, 192});
    aero_store_rect(rdram, PANEL_RECT, (AeroRect){35, 101, 97, 175});
    aero_store_rect(rdram, DIFFICULTY_RECT, (AeroRect){104, 87, 290, 110});
    aero_store_rect(rdram, HANDICAP_RECT, (AeroRect){104, 131, 290, 144});
    for (size_t i = 0; i < sizeof(k_option_sprites) / sizeof(k_option_sprites[0]); ++i) {
        aero_store_sprite(rdram, option_sprite(k_option_sprites[i].index), &k_option_sprites[i].sprite);
    }
    ctx->r29 = caller_stack;
}

void aero_place_option_sprites(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    const uint32_t difficulty = (uint32_t)(int32_t)MEM_B(0, DIFFICULTY_CHOICE);
    const uint32_t handicap = (uint32_t)(int32_t)MEM_B(0, HANDICAP_CHOICE);
    const uint32_t item = (uint32_t)MEM_W(0, OPTIONS_ITEM);
    if (difficulty < DIFFICULTY_LEVELS) {
        aero_store_sprite(rdram, option_sprite(OPTION_DIFFICULTY_LEVEL), &k_difficulty_levels[difficulty]);
    }
    if (handicap < HANDICAP_ANSWERS) {
        aero_store_sprite(rdram, option_sprite(OPTION_HANDICAP_ANSWER), &k_handicap_answers[handicap]);
    }
    if (MEM_B(0, CONFIRMED_RESET) != 0) {
        aero_store_sprite(rdram, option_sprite(OPTION_CONFIRM_ANSWER),
                          &k_confirm_answers[MEM_B(0, CONFIRM_ANSWER) != 0]);
    }
    if (item < OPTION_ITEMS) aero_store_sprite(rdram, option_sprite(OPTION_SELECTED_ITEM), &k_selected_items[item]);
}

void aero_set_up_menu_footer(uint8_t* rdram, recomp_context* ctx) {
    static const AeroSprite bar = {128, 28, 64, 28, 173, 18, {0x8039AE10u, 0x80392BA0u}, {0x8039BC18u, 0x803939A8u}};
    static const AeroSprite back = {80, 39, 80, 39, 217, 180, {0x803A7030u, 0x8039EDD0u}, {0x803A7650u, 0x8039F3F0u}};
    (void)ctx;
    aero_store_sprite(rdram, FOOTER_SPRITES, &bar);
    if (MEM_W(0, MENU_MODE) == MODE_VERSUS && MEM_W(0, MENU_PHASE) != PHASE_CRAFT) return;
    aero_store_sprite(rdram, ADD32(FOOTER_SPRITES, BORDER_SPRITE_SIZE), &back);
}

static void set_border_mode(uint8_t* rdram, uint32_t mode) {
    static const int8_t race_modes[MODE_OPTIONS] = {4, 2, 0, 5};
    if (mode < MODE_OPTIONS) MEM_B(0, RACE_SETUP) = race_modes[mode];
}

static const AeroBorderPixels* border_pixels(uint8_t* rdram, uint32_t mode) {
    static const AeroBorderPixels modes[MENU_MODES] = {
        {{0x80396240u, 0x8038DFC0u}, {0x80396C18u, 0x8038E998u}},
        {{0x8039D8C0u, 0x80395650u}, {0x8039E298u, 0x80396028u}},
        {{0x803A53F0u, 0x8039D190u}, {0x803A5E28u, 0x8039DBC8u}},
        {{0x803A6228u, 0x8039DFC8u}, {0x803A6C30u, 0x8039E9D0u}},
        [5] = {{0x8039E8E8u, 0x80396688u}, {0x8039F390u, 0x80397130u}},
    };
    static const AeroBorderPixels options[OPTIONS_PAGES] = {
        {{0x803B64F8u, 0x803AE298u}, {0x803B6FC0u, 0x803AED60u}},
        {{0x80397018u, 0x8038ED98u}, {0x80397AD0u, 0x8038F850u}},
        {{0x803A0E90u, 0x80398C30u}, {0x803A1938u, 0x803996D8u}},
    };
    const uint32_t page = (uint32_t)MEM_W(0, OPTIONS_PAGE);
    if (mode == MODE_OPTIONS) return page < OPTIONS_PAGES ? &options[page] : NULL;
    return mode < MENU_MODES ? &modes[mode] : NULL;
}

static AeroRegional regional_offset(AeroRegional address, uint32_t offset) {
    return (AeroRegional){address.us + offset, address.jp + offset};
}

void aero_set_up_menu_border(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    const uint32_t mode = (uint32_t)MEM_W(0, MENU_MODE);
    set_border_mode(rdram, mode);
    const AeroBorderPixels* pixels = border_pixels(rdram, mode);
    if (pixels == NULL) return;
    const AeroSprite badge = {56, 43, 28, 43, 23, 16, pixels->badge,
                              regional_offset(pixels->badge, BORDER_BADGE_PALETTE)};
    const AeroSprite title = {96, 10, 96, 10, 75, 20, pixels->title,
                              regional_offset(pixels->title, BORDER_TITLE_PALETTE)};
    aero_store_sprite(rdram, BORDER_SPRITES, &badge);
    aero_store_sprite(rdram, ADD32(BORDER_SPRITES, BORDER_SPRITE_SIZE), &title);
}

void aero_is_any_button(uint8_t* rdram, recomp_context* ctx) {
    enum {
        PAD_TRIGGER_L = 0x20,
        PAD_TRIGGER_R = 0x10,
        PAD_C_BUTTONS = 0x0F,
        ANY_BUTTON = MENU_BUTTON_A | MENU_BUTTON_B | MENU_BUTTON_Z | MENU_BUTTON_START | PAD_TRIGGER_L |
                     PAD_TRIGGER_R | PAD_C_BUTTONS,
    };
    (void)rdram;
    ctx->r2 = ((uint32_t)ctx->r4 & ANY_BUTTON) != 0;
}

static int32_t query_pad(uint8_t* rdram, recomp_context* ctx, uint32_t query, int player) {
    return (int32_t)aero_menu_query(rdram, ctx, query, player, ctx->r5, ctx->r6);
}

static int8_t stick_direction(uint8_t* rdram, int player) {
    const int32_t x = MEM_W(player * 4, PAD_STICKS_X);
    if (x > STICK_THRESHOLD) return DIRECTION_LEFT;
    if (x < -STICK_THRESHOLD) return DIRECTION_RIGHT;
    const int32_t y = MEM_W(player * 4, PAD_STICKS_Y);
    if (y > STICK_THRESHOLD) return DIRECTION_UP;
    return y < -STICK_THRESHOLD ? DIRECTION_DOWN : 0;
}

static void read_menu_pad(uint8_t* rdram, recomp_context* ctx, int player) {
    const gpr direction = ADD32(MENU_DIRECTION, player * PLAYER_DIRECTION_SIZE);
    MEM_B(0, direction) = 0;
    MEM_W(player * 4, PAD_STICKS_X) = query_pad(rdram, ctx, PAD_STICK_X, player);
    MEM_W(player * 4, PAD_STICKS_Y) = query_pad(rdram, ctx, PAD_STICK_Y, player);
    MEM_H(player * 2, MENU_PRESSED) = (int16_t)query_pad(rdram, ctx, PAD_PRESSED, player);
    const int8_t chosen = stick_direction(rdram, player);
    if (chosen != 0) MEM_B(0, direction) = chosen;
}

static int has_second_player(uint8_t* rdram, recomp_context* ctx) {
    return query_pad(rdram, ctx, PRESENT_PLAYERS, (int32_t)ctx->r4) == MENU_PLAYERS;
}

void aero_read_menu_pads(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x18 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    read_menu_pad(rdram, ctx, 0);
    if (has_second_player(rdram, ctx)) read_menu_pad(rdram, ctx, 1);
    ctx->r29 = caller_stack;
}

static void keep_direction(uint8_t* rdram, int player) {
    MEM_B(player, MENU_LAST_DIRECTION) = MEM_B(player * PLAYER_DIRECTION_SIZE, MENU_DIRECTION);
}

void aero_keep_menu_direction(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x18 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    keep_direction(rdram, 0);
    if (has_second_player(rdram, ctx)) keep_direction(rdram, 1);
    ctx->r29 = caller_stack;
}

#define NOTICE_COLOR        AERO_GUEST(0x8008F270u, 0x8008D1D0u)
#define RESET_FRAME         AERO_GUEST(0x8008F280u, 0x8008D1E0u)
#define RESET_FRAMES        AERO_GUEST(0x8008F284u, 0x8008D1E4u)

#define SMALL_FONT          AERO_GUEST(0x8008C540u, 0x8008C0E0u)
#define RESET_CODE_FORMAT   AERO_GUEST(0x80095150u, 0x80095150u)
#define ERROR_CODE_FORMAT   AERO_GUEST(0x800978E0u, 0x8009515Cu)

#define SET_TEXT_POSITION   AERO_ADDR(0x8001F6B4u, 0x8001FF64u)
#define SET_TEXT_COLOR      AERO_ADDR(0x8001F75Cu, 0x80020014u)
#define DRAW_TEXT           AERO_ADDR(0x8001F790u, 0x80020048u)
#define FORMAT_TEXT         AERO_ADDR(0x8006BA04u, 0x8006D324u)
#define RESET_ALL_RECORDS   AERO_ADDR(0x800623E8u, 0x80062D30u)

enum {
    NOTICE_LEFT = 80,
    NOTICE_WIDTH = 160,
    NOTICE_LINES_2 = 32,
    NOTICE_LINES_3 = 48,
    NOTICE_CODE_X = 0x71,
    UPPER_NOTICE_TOP = 80,
    MIDDLE_NOTICE_TOP = 96,
    LOWER_NOTICE_TOP = 112,
    PROMPT_TOP = 56,

    RESET_NOTICE_FRAMES = 75,
    RESET_LAST_FRAME = RESET_NOTICE_FRAMES - 1,

    RESET_STARTED = 0x1F,
    RESET_RUNNING = 0x20,
    RESET_FAILED = 0x21,
    RESET_FINISHED = 0x22,

    PAK_ERROR_REPAIRABLE = 0x0A,
    PROMPT_PICTURES = 3,
    PROMPT_PAGES = 3,
};

typedef struct { uint32_t pixels; int16_t top, height; } AeroNotice;

static void draw_notice(AeroDisplayList* list, AeroNotice notice) {
    const AeroTexture texture = {TEXTURE_INTENSITY, 4, notice.pixels, TEXTURE_CLAMPED, NOTICE_WIDTH, 0, 0,
                                 NOTICE_WIDTH - 1, notice.height - 1};
    aero_gfx_texture(list, &texture);
    aero_gfx_texture_rectangle(list, NOTICE_LEFT, notice.top, NOTICE_LEFT + NOTICE_WIDTH, notice.top + notice.height,
                               0, STEP_WHOLE_TEXEL);
}

static void draw_notices(AeroDisplayList* list, const AeroNotice* notices, int count) {
    for (int i = 0; i < count; ++i) draw_notice(list, notices[i]);
}

static AeroDisplayList begin_notice(uint8_t* rdram, gpr holder) {
    AeroDisplayList list = {rdram, MEM_W(0, holder)};
    aero_begin_solid_intensity(&list, aero_load_color(rdram, NOTICE_COLOR));
    return list;
}

static void draw_code(uint8_t* rdram, recomp_context* ctx, gpr holder, gpr text, gpr format, uint8_t code, int y) {
    aero_guest_call(rdram, ctx, SET_TEXT_COLOR, 0xFF, 0xFF, 0, 0xFF);
    aero_menu_call(rdram, ctx, FORMAT_TEXT, text, format, code);
    aero_menu_call(rdram, ctx, SET_TEXT_POSITION, NOTICE_CODE_X, y, ctx->r6);
    aero_menu_call(rdram, ctx, DRAW_TEXT, holder, text, SMALL_FONT);
}

static void set_default_reset_frames(uint8_t* rdram, uint8_t frames) {
    if (MEM_BU(0, RESET_FRAMES) == 0) MEM_B(0, RESET_FRAMES) = (int8_t)frames;
}

static void reset_records(uint8_t* rdram, recomp_context* ctx) {
    aero_menu_call(rdram, ctx, RESET_ALL_RECORDS, 0, ctx->r5, ctx->r6);
}

static uint8_t advance_reset_frame(uint8_t* rdram) {
    const uint8_t next = (uint8_t)(MEM_BU(0, RESET_FRAME) + 1);
    const uint8_t frame = next == MEM_BU(0, RESET_FRAMES) ? 0 : next;
    MEM_B(0, RESET_FRAME) = (int8_t)frame;
    return frame;
}

static uint32_t usa_reset_picture(uint8_t* rdram, recomp_context* ctx, uint8_t state) {
    switch (state) {
    case RESET_STARTED:
    case RESET_RUNNING:
        set_default_reset_frames(rdram, RESET_NOTICE_FRAMES);
        return 0x01011170u;
    case RESET_FAILED:
        set_default_reset_frames(rdram, RESET_NOTICE_FRAMES);
        return 0x01010768u;
    case RESET_FINISHED:
        set_default_reset_frames(rdram, 1);
        reset_records(rdram, ctx);
        return 0;
    default: return 0;
    }
}

static uint32_t japan_reset_picture(uint8_t* rdram, recomp_context* ctx, uint8_t state, uint32_t previous) {
    switch (state) {
    case RESET_STARTED:
    case RESET_RUNNING:
        set_default_reset_frames(rdram, RESET_NOTICE_FRAMES);
        return 0x0100FAB0u;
    case RESET_FAILED:
        set_default_reset_frames(rdram, RESET_NOTICE_FRAMES);
        return 0x0100F0A8u;
    case RESET_FINISHED:
        set_default_reset_frames(rdram, RESET_NOTICE_FRAMES);
        if (MEM_BU(0, RESET_FRAME) == RESET_LAST_FRAME) reset_records(rdram, ctx);
        return MEM_BU(0, RESET_FRAME) < RESET_LAST_FRAME - 1 ? 0x010104B8u : 0x01010EC0u;
    default: return previous;
    }
}

void aero_draw_reset_notice(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x68, PICTURE_SLOT = 0x50, TEXT = 0x54, CODE_Y = 0x91 };
    const uint8_t state = (uint8_t)ctx->r5;
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, ctx->r4, FRAME);
    AeroDisplayList list = begin_notice(rdram, frame.holder);
    MEM_W(0, frame.holder) = (int32_t)list.cursor;
    const uint32_t picture =
        AERO_IS_JP ? japan_reset_picture(rdram, ctx, state, (uint32_t)MEM_W(PICTURE_SLOT, ctx->r29))
                   : usa_reset_picture(rdram, ctx, state);
    if (AERO_IS_JP || picture != 0) {
        list.cursor = MEM_W(0, frame.holder);
        draw_notice(&list, (AeroNotice){picture, MIDDLE_NOTICE_TOP, NOTICE_LINES_2});
        aero_gfx_pipe_sync(&list);
        MEM_W(0, frame.holder) = (int32_t)list.cursor;
    }
    if (AERO_IS_JP && (state == RESET_STARTED || state == RESET_RUNNING || state == RESET_FINISHED)) {
        draw_code(rdram, ctx, frame.holder, ADD32(ctx->r29, TEXT), RESET_CODE_FORMAT, state, CODE_Y);
    }
    aero_close_list(rdram, ctx, frame);
    ctx->r2 = advance_reset_frame(rdram);
}

static void finish_notice(uint8_t* rdram, recomp_context* ctx, AeroListFrame frame, AeroDisplayList* list) {
    aero_gfx_pipe_sync(list);
    MEM_W(0, frame.holder) = (int32_t)list->cursor;
    aero_close_list(rdram, ctx, frame);
}

void aero_draw_pak_notice(uint8_t* rdram, recomp_context* ctx) {
    enum { PAK_NOTICES = 7, PAK_SINGLE_NOTICE = 8, PAK_LONG_NOTICE = 9 };
    static const AeroRegional pictures[PAK_NOTICES] = {
        [1] = {0x80346C10u, 0x803407C8u}, [2] = {0x80346C10u, 0x803407C8u}, [3] = {0x80349430u, 0x80342FE8u},
        [4] = {0x80347618u, 0x803411D0u}, [5] = {0x80348020u, 0x80341BD8u}, [6] = {0x80348A28u, 0x803425E0u},
    };
    static const AeroNotice single = {0x8034B248u, MIDDLE_NOTICE_TOP, NOTICE_LINES_2};
    static const AeroNotice long_pair[] = {{0x8034BC50u, 80, NOTICE_LINES_3}, {0x8034A840u, 128, NOTICE_LINES_2}};
    const uint8_t kind = (uint8_t)ctx->r5;
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, ctx->r4, AERO_BRANCH(0xF8, 0x78));
    AeroDisplayList list = begin_notice(rdram, frame.holder);
    if (!AERO_IS_JP && kind == PAK_SINGLE_NOTICE) {
        draw_notice(&list, single);
    } else if (!AERO_IS_JP && kind == PAK_LONG_NOTICE) {
        draw_notices(&list, long_pair, 2);
    } else {
        const int is_known = kind > 0 && kind < PAK_NOTICES;
        const uint32_t previous = (uint32_t)MEM_W(-4, frame.holder);
        const uint32_t first = is_known ? (uint32_t)aero_regional(pictures[kind]) : previous;
        draw_notice(&list, (AeroNotice){first, UPPER_NOTICE_TOP, NOTICE_LINES_2});
        draw_notice(&list, (AeroNotice){AERO_ADDR(0x80346208u, 0x8033FDC0u), LOWER_NOTICE_TOP, NOTICE_LINES_2});
    }
    finish_notice(rdram, ctx, frame, &list);
}

typedef struct { uint32_t first, second; } AeroNoticePair;

static AeroNoticePair usa_error_pictures(uint8_t code) {
    switch (code) {
    case 0x01: case 0x02: case 0x03: case 0x04: case 0x05: case 0x0B: case 0x1A:
        return (AeroNoticePair){0x80342AE0u, 0x803434E8u};
    case 0x06: case 0x16: case 0x17: return (AeroNoticePair){0x8033B288u, 0};
    case 0x0A: return (AeroNoticePair){0x8033A880u, 0};
    case 0x15: return (AeroNoticePair){0x8033C698u, 0x80340CC8u};
    case 0x18: return (AeroNoticePair){0x8033BC90u, 0};
    case 0x19: return (AeroNoticePair){0x80349E38u, 0x8034A840u};
    case 0x1B: return (AeroNoticePair){0x80344DF8u, 0x80345800u};
    default: return (AeroNoticePair){0, 0};
    }
}

static AeroNoticePair japan_error_pictures(uint8_t code, uint32_t previous) {
    switch (code) {
    case 0x01: case 0x02: case 0x03: case 0x04: case 0x05: case 0x0A: case 0x0B: case 0x1A:
        return (AeroNoticePair){0x8033A880u, 0};
    case 0x06: case 0x16: case 0x17: return (AeroNoticePair){0x8033B288u, 0};
    case 0x15: return (AeroNoticePair){0x8033C698u, 0};
    case 0x18: return (AeroNoticePair){0x8033BC90u, 0};
    case 0x19: return (AeroNoticePair){0x803439F0u, 0x803443F8u};
    default: return (AeroNoticePair){previous, 0};
    }
}

static int shows_error_code(uint8_t code) {
    return code == 0x06 || code == 0x16 || code == 0x17 || code == 0x18;
}

static void draw_error_pictures(AeroDisplayList* list, AeroNoticePair pictures) {
    if (pictures.second == 0) {
        draw_notice(list, (AeroNotice){pictures.first, MIDDLE_NOTICE_TOP, NOTICE_LINES_2});
        return;
    }
    draw_notice(list, (AeroNotice){pictures.first, UPPER_NOTICE_TOP, NOTICE_LINES_2});
    draw_notice(list, (AeroNotice){pictures.second, LOWER_NOTICE_TOP, NOTICE_LINES_2});
}

void aero_draw_pak_error(uint8_t* rdram, recomp_context* ctx) {
    enum { TEXT_FROM_HOLDER = -0x10, PICTURE_FROM_HOLDER = -0x14, TARGET_FROM_HOLDER = 4, CODE_Y = 0x81 };
    static const AeroNotice japan_repair_prompt[] = {
        {0x8033D0A0u, PROMPT_TOP, NOTICE_LINES_3},
        {0x8033E9B0u, PROMPT_TOP + NOTICE_LINES_3, NOTICE_LINES_2},
        {0x8033F3B8u, PROMPT_TOP + NOTICE_LINES_3 + NOTICE_LINES_2, NOTICE_LINES_2},
    };
    const uint8_t code = (uint8_t)ctx->r5;
    const int asks_repair = AERO_IS_JP && (uint8_t)ctx->r6 != 0 && code == PAK_ERROR_REPAIRABLE;
    AeroListFrame frame = aero_open_sized_list(rdram, ctx, ctx->r4, AERO_BRANCH(0xC0, 0x110));
    AeroDisplayList list = begin_notice(rdram, frame.holder);
    MEM_W(TARGET_FROM_HOLDER, frame.holder) = (int32_t)frame.target;
    if (asks_repair) {
        draw_notices(&list, japan_repair_prompt, PROMPT_PICTURES);
    } else {
        const uint32_t previous = (uint32_t)MEM_W(PICTURE_FROM_HOLDER, frame.holder);
        draw_error_pictures(&list, AERO_IS_JP ? japan_error_pictures(code, previous) : usa_error_pictures(code));
    }
    MEM_W(0, frame.holder) = (int32_t)list.cursor;
    if (shows_error_code(code)) {
        draw_code(rdram, ctx, frame.holder, ADD32(frame.holder, TEXT_FROM_HOLDER), ERROR_CODE_FORMAT, code, CODE_Y);
    }
    list.cursor = MEM_W(0, frame.holder);
    frame.target = MEM_W(TARGET_FROM_HOLDER, frame.holder);
    finish_notice(rdram, ctx, frame, &list);
}

void aero_draw_pak_prompt(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x140 };
    static const AeroNotice pages[PROMPT_PAGES][PROMPT_PICTURES] = {
        {{0x8033D0A0u, 56, NOTICE_LINES_3}, {0x8033E9B0u, 104, NOTICE_LINES_2}, {0x803416D0u, 136, NOTICE_LINES_2}},
        {{0x8033F3B8u, 56, NOTICE_LINES_3}, {0x803402C0u, 104, NOTICE_LINES_2}, {0x8034A840u, 136, NOTICE_LINES_2}},
        {{0x803420D8u, MIDDLE_NOTICE_TOP, NOTICE_LINES_2}},
    };
    static const uint8_t picture_counts[PROMPT_PAGES] = {3, 3, 1};
    const uint8_t page = (uint8_t)ctx->r5;
    const AeroListFrame frame = aero_open_sized_list(rdram, ctx, ctx->r4, FRAME);
    AeroDisplayList list = begin_notice(rdram, frame.holder);
    if (page < PROMPT_PAGES) draw_notices(&list, pages[page], picture_counts[page]);
    finish_notice(rdram, ctx, frame, &list);
}

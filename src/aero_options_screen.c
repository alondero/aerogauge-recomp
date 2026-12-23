#include "aero_menu_tile.h"

#define AUDIO_OUTPUT_MODE      AERO_GUEST(0x8019E4A0u, 0x8019B4A0u)
#define MUSIC_VOLUME_OPTION    AERO_GUEST(0x8019E4A2u, 0x8019B4A2u)
#define EFFECT_VOLUME_OPTIONS  AERO_GUEST(0x8019E4A4u, 0x8019B4A4u)
#define SELECTED_ROW           AERO_GUEST(0x8019E4B4u, 0x8019B4B4u)
#define MUSIC_IDLE             AERO_GUEST(0x8019E4B8u, 0x8019B4B8u)
#define SOUND_IDLE             AERO_GUEST(0x8019E4BCu, 0x8019B4BCu)
#define SONG_CURSOR            AERO_GUEST(0x8019E4C0u, 0x8019B4C0u)
#define OPTION_SPRITES         AERO_GUEST(0x8019E4C8u, 0x8019B4C8u)
#define SHADE_COLOR            AERO_GUEST(0x8019E57Cu, 0x8019B57Cu)
#define ROW_RECTS              AERO_GUEST(0x8019E580u, 0x8019B580u)
#define MUSIC_FRAMES           AERO_GUEST(0x8019E5B8u, 0x8019B5B8u)
#define MUSIC_LENGTH           AERO_GUEST(0x8019E5BAu, 0x8019B5BAu)
#define MUSIC_INDEX            AERO_GUEST(0x8019E5BCu, 0x8019B5BCu)
#define SOUND_INDEX            AERO_GUEST(0x8019E5BEu, 0x8019B5BEu)
#define STICK_X                AERO_GUEST(0x8019E5C4u, 0x8019B5C4u)
#define STICK_Y                AERO_GUEST(0x8019E5C8u, 0x8019B5C8u)
#define SOUND_FRAMES           AERO_GUEST(0x8019E5CCu, 0x8019B5CCu)
#define SOUND_LENGTH           AERO_GUEST(0x8019E5CDu, 0x8019B5CDu)
#define HORIZONTAL             AERO_GUEST(0x8019E5CEu, 0x8019B5CEu)
#define VERTICAL               AERO_GUEST(0x8019E5CFu, 0x8019B5CFu)
#define LAST_DIRECTION         AERO_GUEST(0x8019E5D0u, 0x8019B5D0u)
#define MUSIC_REPEAT           AERO_GUEST(0x8019E5D1u, 0x8019B5D1u)
#define SOUND_REPEAT           AERO_GUEST(0x8019E5D2u, 0x8019B5D2u)
#define MUSIC_VOLUME_REPEAT    AERO_GUEST(0x8019E5D3u, 0x8019B5D3u)
#define EFFECT_VOLUME_REPEAT   AERO_GUEST(0x8019E5D4u, 0x8019B5D4u)
#define LAST_STEREO_DIRECTION  AERO_GUEST(0x8019E5D6u, 0x8019B5D6u)
#define EXIT_SHADE_COLOR       AERO_GUEST(0x8019EDE4u, 0x8019BDE4u)
#define EXIT_SHADE_RECT        AERO_GUEST(0x8019EDF8u, 0x8019BDF8u)
#define MENU_STICK_X           AERO_GUEST(0x8019EE08u, 0x8019BE08u)
#define MENU_STICK_Y           AERO_GUEST(0x8019EE10u, 0x8019BE10u)
#define VOLUME_SLIDERS         AERO_GUEST(0x8008EE40u, 0x8008CDA0u)
#define SETUP_PENDING          AERO_GUEST(0x8008EE44u, 0x8008CDA4u)
#define FADED_IN               AERO_GUEST(0x8008EE48u, 0x8008CDA8u)
#define SCREEN_ACTIVE          AERO_GUEST(0x8008EE4Cu, 0x8008CDACu)
#define MUSIC_FADED            AERO_GUEST(0x8008EE50u, 0x8008CDB0u)
#define STEREO_CHOSEN          AERO_GUEST(0x8008EE54u, 0x8008CDB4u)
#define SPEAKER_PHASE          AERO_GUEST(0x8008EE58u, 0x8008CDB8u)
#define EXIT_BLINK_PHASE       AERO_GUEST(0x8008EE5Cu, 0x8008CDBCu)
#define MENU_SUBPAGE           AERO_GUEST(0x8008F240u, 0x8008D1A0u)
#define SONG_LABELS            AERO_GUEST(0x8008F2A0u, 0x8008D200u)
#define SOUND_LABELS           AERO_GUEST(0x8008F3D8u, 0x8008D338u)
#define JINGLE_NUMBERS         AERO_GUEST(0x8008F5DCu, 0x8008D53Cu)
#define JINGLE_LENGTHS         AERO_GUEST(0x8008F5E4u, 0x8008D544u)
#define SHORT_SOUND_NUMBERS    AERO_GUEST(0x8008F5F0u, 0x8008D550u)
#define SHORT_SOUND_LENGTHS    AERO_GUEST(0x8008F608u, 0x8008D568u)
#define ARROW_PLACES           AERO_GUEST(0x8009798Cu, 0x800951FCu)
#define MUSIC_PLAYER           AERO_GUEST(0x80109BD0u, 0x80106CC0u)

#define BEGIN_ARROW_TILE       AERO_ADDR(0x8004A3B4u, 0x8004B464u)
#define AL_SOUNDS_GET_STATE    AERO_ADDR(0x800678B0u, 0x80068340u)

enum {
    ROW_MUSIC, ROW_SOUND, ROW_MUSIC_VOLUME, ROW_EFFECT_VOLUME, ROW_STEREO, ROW_EXIT,
    EXIT_AREA = 5,
    ROW_AREAS = 7,

    OPTION_VOICE = 5,
    SOUND_BACK = 0x26,

    SONG_LAST = 25,
    SONG_COLUMN_STEP = 13,
    SONG_LINE_WIDTH = 0x75,
    SONG_LINE_HEIGHT = 6,
    SONG_LAST_X = 0x41,
    SONG_LAST_Y = 0xC,
    SONG_FIRST_CURSOR_X = 0x69,
    SONG_FIRST_CURSOR_Y = 0x49,
    SONG_REPEAT_FRAMES = 4,
    JINGLE_COUNT = 5,

    SOUND_LAST = 0x2A,
    SOUND_SKIPPED = 3,
    SOUND_QUARTER_PITCH = 2,
    SOUND_HALF_PITCH = 0x18,
    SOUND_REPEAT_FRAMES = 5,
    SHORT_SOUND_COUNT = 23,

    SLIDER_MINIMUM = 0xA4,
    SLIDER_MAXIMUM = 0x108,
    SLIDER_RANGE = 100,
    VOLUME_MAXIMUM = 32767,
    VOICE_COUNT = 7,
    OPTION_VOICE_INDEX = 5,

    LABEL_SIZE = 12,
    LABEL_WIDTH = 0,
    LABEL_X = 2,
    LABEL_PIXELS = 4,
    LABEL_PALETTE = 8,

    MUSIC_MENU = 0x12,
    PLAYER_STATE = 0x2C,
};

#define PITCH_NORMAL   0x3F800000
#define PITCH_HALF     0x3F000000
#define PITCH_QUARTER  0x3E800000
#define FADE_SECONDS   0x3E4CCCCD

static void play_option_sound(uint8_t* rdram, recomp_context* ctx, uint32_t sound) {
    aero_menu_call(rdram, ctx, PLAY_SOUND, sound, OPTION_VOICE, 0);
}

static gpr voice_record(int voice) {
    return ADD32(SOUND_VOICES, voice * VOICE_SIZE);
}

static void set_preview_pitch(uint8_t* rdram, int32_t pitch) {
    MEM_W(VOICE_PITCH, voice_record(MENU_VOICE)) = pitch;
}

static void stop_preview_sound(uint8_t* rdram, recomp_context* ctx) {
    aero_menu_call(rdram, ctx, STOP_SOUND, MENU_VOICE, ctx->r5, 0);
    set_preview_pitch(rdram, PITCH_NORMAL);
}

static gpr fade_preview_music(uint8_t* rdram, recomp_context* ctx, float seconds) {
    ctx->f12.fl = seconds;
    return aero_guest_result(rdram, ctx, FADE_MUSIC, ctx->r4, 0, 0, MEM_HU(0, MUSIC_VOLUME_OPTION));
}

static void setup_options(uint8_t* rdram, recomp_context* ctx) {
    static const AeroSprite k_sprites[] = {
        {96, 23, 96, 23, 112, 42, ASSET_7D50(0x80368670u), ASSET_7D50(0x80368AC8u)},
        {48, 9, 48, 9, 48, 73, ASSET_7D50(0x80367288u), ASSET_7D50(0x80367368u)},
        {112, 16, 112, 16, 48, 110, ASSET_7D50(0x803681C0u), ASSET_7D50(0x80368548u)},
        {80, 9, 80, 9, 49, 133, ASSET_7D50(0x80368F00u), ASSET_7D50(0x80369070u)},
        {32, 24, 32, 24, 128, 131, ASSET_7D50(0x80367390u), ASSET_7D50(0x80367518u)},
        {144, 20, 144, 20, 105, 73, ASSET_7D50(0x80367B28u), ASSET_7D50(0x803680D0u)},
        {112, 16, 112, 16, 48, 159, ASSET_7D50(0x80368AF0u), ASSET_7D50(0x80368E78u)},
        {112, 16, 112, 16, 161, 159, ASSET_7D50(0x80367778u), ASSET_7D50(0x80367B00u)},
        {80, 12, 80, 12, 120, 180, ASSET_7D50(0x8034CB58u), ASSET_7D50(0x8034CD40u)},
    };
    static const AeroRect k_row_rects[] = {
        {47, 71, 273, 109}, {47, 110, 273, 126}, {134, 131, 273, 144},
        {134, 144, 273, 155}, {47, 159, 273, 175}, {47, 131, 134, 155},
    };
    MEM_W(0, MUSIC_IDLE) = 1;
    MEM_W(0, SOUND_IDLE) = 1;
    MEM_W(0, SELECTED_ROW) = ROW_MUSIC;
    MEM_H(0, SONG_CURSOR) = SONG_FIRST_CURSOR_X;
    MEM_H(2, SONG_CURSOR) = SONG_FIRST_CURSOR_Y;
    MEM_H(0, MUSIC_INDEX) = 0;
    MEM_H(0, SOUND_INDEX) = 0;
    aero_store_color(rdram, SHADE_COLOR, 0x000000A0u);
    aero_store_color(rdram, MENU_FADE_COLOR, 0x000000FFu);
    aero_store_color(rdram, EXIT_SHADE_COLOR, 0x0000008Cu);
    aero_store_rect(rdram, MENU_SCREEN_RECT, (AeroRect){0, 0, 319, 239});
    aero_store_rect(rdram, EXIT_SHADE_RECT, (AeroRect){120, 180, 200, 192});
    for (int i = 0; i < MENU_LENGTH(k_row_rects); ++i) {
        aero_store_rect(rdram, ADD32(ROW_RECTS, i * 8), k_row_rects[i]);
    }
    for (int i = 0; i < MENU_LENGTH(k_sprites); ++i) {
        aero_store_sprite(rdram, aero_sprite_slot(OPTION_SPRITES, i), &k_sprites[i]);
    }
    aero_menu_call(rdram, ctx, STOP_MUSIC, 0, ctx->r5, 0);
}

void aero_setup_options(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    setup_options(rdram, ctx);
    ctx->r29 = caller_stack;
}

static void read_direction(uint8_t* rdram) {
    enum { VERTICAL_THRESHOLD = 50, HORIZONTAL_THRESHOLD = 30 };
    const int32_t x = MEM_W(0, MENU_STICK_X);
    const int32_t y = MEM_W(0, MENU_STICK_Y);
    int32_t vertical = y > VERTICAL_THRESHOLD ? 2 : y < -VERTICAL_THRESHOLD ? -2 : 0;
    const int32_t horizontal = x > HORIZONTAL_THRESHOLD ? 1 : x < -HORIZONTAL_THRESHOLD ? -1 : 0;
    if (horizontal != 0) vertical = 0;
    MEM_W(0, STICK_X) = x;
    MEM_W(0, STICK_Y) = y;
    MEM_B(0, VERTICAL) = (int8_t)vertical;
    MEM_B(0, HORIZONTAL) = (int8_t)horizontal;
}

static void select_row(uint8_t* rdram, recomp_context* ctx) {
    enum { TOWARDS_FIRST = 2, TOWARDS_LAST = -2 };
    const int32_t direction = MEM_B(0, VERTICAL);
    if (MEM_B(0, LAST_DIRECTION) == direction) return;
    if (direction != 0) {
        const int32_t row = MEM_W(0, SELECTED_ROW);
        if (direction == TOWARDS_FIRST) MEM_W(0, SELECTED_ROW) = row == ROW_MUSIC ? ROW_EXIT : row - 1;
        if (direction == TOWARDS_LAST) MEM_W(0, SELECTED_ROW) = row == ROW_EXIT ? ROW_MUSIC : row + 1;
        play_option_sound(rdram, ctx, SOUND_MOVE);
    }
    MEM_B(0, LAST_DIRECTION) = MEM_B(0, VERTICAL);
}

static void leave_screen(uint8_t* rdram, recomp_context* ctx) {
    MEM_B(0, SCREEN_ACTIVE) = 0;
    play_option_sound(rdram, ctx, SOUND_BACK);
}

static int is_preview_playing(uint8_t* rdram) {
    const int32_t row = MEM_W(0, SELECTED_ROW);
    if (row == ROW_MUSIC) return MEM_W(0, MUSIC_IDLE) != 1;
    return row == ROW_SOUND && MEM_W(0, SOUND_IDLE) != 1;
}

static uint8_t count_repeat(uint8_t* rdram, gpr counter) {
    const uint8_t frames = MEM_W(0, STICK_X) == 0 ? 0 : MEM_BU(0, counter) + 1;
    MEM_B(0, counter) = frames;
    return frames;
}

static void move_song_cursor(uint8_t* rdram, int32_t song, int32_t x_step, int32_t y_step) {
    MEM_H(0, MUSIC_INDEX) = (int16_t)song;
    MEM_H(0, SONG_CURSOR) = (int16_t)(MEM_H(0, SONG_CURSOR) + x_step);
    MEM_H(2, SONG_CURSOR) = (int16_t)(MEM_H(2, SONG_CURSOR) + y_step);
}

static void select_next_song(uint8_t* rdram) {
    const int32_t song = MEM_H(0, MUSIC_INDEX);
    if (song == 9 || song == 19) {
        move_song_cursor(rdram, song + 1, -SONG_LINE_WIDTH, SONG_LINE_HEIGHT);
    } else if (song == SONG_LAST) {
        MEM_H(0, SONG_CURSOR) = SONG_FIRST_CURSOR_X;
        MEM_H(2, SONG_CURSOR) = SONG_FIRST_CURSOR_Y;
        MEM_H(0, MUSIC_INDEX) = 0;
    } else {
        move_song_cursor(rdram, song + 1, SONG_COLUMN_STEP, 0);
    }
}

static void select_previous_song(uint8_t* rdram) {
    const int32_t song = MEM_H(0, MUSIC_INDEX);
    if (song == 0) {
        move_song_cursor(rdram, SONG_LAST, SONG_LAST_X, SONG_LAST_Y);
    } else if (song == 10 || song == 20) {
        move_song_cursor(rdram, song - 1, SONG_LINE_WIDTH, -SONG_LINE_HEIGHT);
    } else {
        move_song_cursor(rdram, song - 1, -SONG_COLUMN_STEP, 0);
    }
}

static void repeat_song_step(uint8_t* rdram) {
    if (count_repeat(rdram, MUSIC_REPEAT) != SONG_REPEAT_FRAMES) return;
    const int32_t direction = MEM_B(0, HORIZONTAL);
    MEM_B(0, MUSIC_REPEAT) = 0;
    if (direction != 1 && direction != -1) return;
    if (direction == 1) select_next_song(rdram);
    else select_previous_song(rdram);
    MEM_B(0, LAST_DIRECTION) = (int8_t)direction;
}

static void play_selected_song(uint8_t* rdram, recomp_context* ctx) {
    MEM_H(0, MUSIC_VOLUME_LEVEL) = MEM_H(0, MUSIC_VOLUME_OPTION);
    aero_menu_call(rdram, ctx, START_MUSIC, MEM_BU(1, MUSIC_INDEX), 0, 0);
    MEM_H(0, MUSIC_FRAMES) = 0;
    MEM_H(0, MUSIC_LENGTH) = 0;
    const int32_t song = MEM_H(0, MUSIC_INDEX);
    for (int i = 0; i < JINGLE_COUNT; ++i) {
        if (song != MEM_BU(i, JINGLE_NUMBERS)) continue;
        MEM_H(0, MUSIC_LENGTH) = MEM_H(i * 2, JINGLE_LENGTHS);
        break;
    }
    MEM_W(0, MUSIC_IDLE) = 0;
}

static void run_music_row(uint8_t* rdram, recomp_context* ctx) {
    repeat_song_step(rdram);
    if (aero_is_menu_pressed(rdram, MENU_BUTTON_A | MENU_BUTTON_Z)) {
        play_selected_song(rdram, ctx);
    } else if (aero_is_menu_pressed(rdram, MENU_BUTTON_B)) {
        const int audible = MEM_W(0, MUSIC_IDLE) == 0 || MEM_W(PLAYER_STATE, MEM_W(0, MUSIC_PLAYER)) != 0;
        if (audible) MEM_B(0, MUSIC_FADED) = 0;
    }
    if (MEM_B(0, MUSIC_FADED) != 0) return;
    const int8_t faded = (int8_t)fade_preview_music(rdram, ctx, 0.2f);
    MEM_B(0, MUSIC_FADED) = faded;
    if (faded != 0) MEM_W(0, MUSIC_IDLE) = 1;
}

static void repeat_sound_step(uint8_t* rdram) {
    if (count_repeat(rdram, SOUND_REPEAT) != SOUND_REPEAT_FRAMES) return;
    const int32_t direction = MEM_B(0, HORIZONTAL);
    MEM_B(0, SOUND_REPEAT) = 0;
    if (direction != 1 && direction != -1) return;
    const int32_t from = direction == 1 ? SOUND_LAST : 0;
    const int32_t wrapped = SOUND_LAST - from;
    int16_t sound = MEM_H(0, SOUND_INDEX);
    if (sound == from) {
        sound = (int16_t)wrapped;
    } else {
        sound = (int16_t)(sound + direction);
        if (sound == SOUND_SKIPPED) sound = (int16_t)(sound + direction);
    }
    MEM_H(0, SOUND_INDEX) = sound;
    MEM_B(0, LAST_DIRECTION) = (int8_t)direction;
}

static void play_selected_sound(uint8_t* rdram, recomp_context* ctx) {
    aero_menu_call(rdram, ctx, PLAY_SOUND, MEM_BU(1, SOUND_INDEX), MENU_VOICE, 0);
    const int32_t sound = MEM_H(0, SOUND_INDEX);
    set_preview_pitch(rdram, sound == SOUND_QUARTER_PITCH ? PITCH_QUARTER
                             : sound == SOUND_HALF_PITCH  ? PITCH_HALF
                                                          : PITCH_NORMAL);
    MEM_B(0, SOUND_LENGTH) = 0;
    MEM_B(0, SOUND_FRAMES) = 0;
    for (int i = 0; i < SHORT_SOUND_COUNT; ++i) {
        if (sound != MEM_BU(i, SHORT_SOUND_NUMBERS)) continue;
        MEM_B(0, SOUND_LENGTH) = MEM_B(i, SHORT_SOUND_LENGTHS);
        break;
    }
    MEM_W(0, SOUND_IDLE) = 0;
}

static void run_sound_row(uint8_t* rdram, recomp_context* ctx) {
    repeat_sound_step(rdram);
    if (aero_is_menu_pressed(rdram, MENU_BUTTON_A | MENU_BUTTON_Z)) {
        play_selected_sound(rdram, ctx);
    } else if (aero_is_menu_pressed(rdram, MENU_BUTTON_B)) {
        if (MEM_W(0, SOUND_IDLE) == 0) {
            stop_preview_sound(rdram, ctx);
            MEM_W(0, SOUND_IDLE) = 1;
        } else if (aero_menu_query(rdram, ctx, AL_SOUNDS_GET_STATE, MEM_W(0, voice_record(MENU_VOICE)), ctx->r5,
                                   ctx->r6) != 0) {
            stop_preview_sound(rdram, ctx);
        }
    }
}

static void adjust_slider(uint8_t* rdram, uint8_t slider, uint8_t repeat) {
    static const struct { uint8_t last_frame, step; } k_steps[] = {{10, 1}, {16, 2}, {20, 4}, {24, 6}, {29, 8}};
    int32_t step = 10;
    for (int i = MENU_LENGTH(k_steps) - 1; i >= 0 && repeat != 0; --i) {
        if (repeat <= k_steps[i].last_frame) step = k_steps[i].step;
    }
    const gpr position = ADD32(VOLUME_SLIDERS, slider * 2);
    const int32_t direction = MEM_B(0, HORIZONTAL);
    const int32_t moved = MEM_HU(0, position) + direction * step;
    if (moved >= SLIDER_MINIMUM && moved <= SLIDER_MAXIMUM) {
        MEM_H(0, position) = (int16_t)moved;
    } else {
        MEM_H(0, position) = direction == 1 ? SLIDER_MAXIMUM : SLIDER_MINIMUM;
    }
}

void aero_adjust_volume_slider(uint8_t* rdram, recomp_context* ctx) {
    adjust_slider(rdram, (uint8_t)ctx->r4, (uint8_t)ctx->r5);
}

static int32_t slider_volume(uint8_t* rdram, int slider) {
    return (MEM_HU(slider * 2, VOLUME_SLIDERS) - SLIDER_MINIMUM) * VOLUME_MAXIMUM / SLIDER_RANGE;
}

static void run_music_volume_row(uint8_t* rdram) {
    const uint8_t repeat = count_repeat(rdram, MUSIC_VOLUME_REPEAT);
    if (MEM_W(0, STICK_X) != 0) adjust_slider(rdram, 0, repeat);
    const int16_t volume = (int16_t)slider_volume(rdram, 0);
    MEM_H(0, MUSIC_VOLUME_OPTION) = volume;
    MEM_H(0, MUSIC_VOLUME_LEVEL) = volume;
}

static void run_effect_volume_row(uint8_t* rdram) {
    if (MEM_W(0, STICK_X) == 0) {
        MEM_H(0, EFFECT_VOLUME_REPEAT) = 0;
    } else {
        const uint16_t repeat = MEM_HU(0, EFFECT_VOLUME_REPEAT) + 1;
        MEM_H(0, EFFECT_VOLUME_REPEAT) = (int16_t)repeat;
        adjust_slider(rdram, 1, (uint8_t)repeat);
    }
    const int16_t volume = (int16_t)slider_volume(rdram, 1);
    for (int voice = 0; voice < VOICE_COUNT; ++voice) {
        const int16_t scaled = voice < 2 ? (int16_t)(volume * 9 / 10) : volume;
        MEM_H(voice * 2, EFFECT_VOLUME_OPTIONS) = scaled;
        MEM_H(VOICE_VOLUME, voice_record(voice)) = voice == OPTION_VOICE_INDEX ? MUSIC_FULL_VOLUME : scaled;
    }
}

static void run_stereo_row(uint8_t* rdram, recomp_context* ctx) {
    const int32_t direction = MEM_B(0, HORIZONTAL);
    if (MEM_B(0, LAST_STEREO_DIRECTION) != direction) {
        if (direction == 1 || direction == -1) {
            MEM_B(0, STEREO_CHOSEN) = MEM_B(0, STEREO_CHOSEN) ^ 1;
            play_option_sound(rdram, ctx, SOUND_MOVE);
        }
        const int8_t settled = MEM_B(0, HORIZONTAL);
        MEM_B(0, LAST_DIRECTION) = settled;
        MEM_B(0, LAST_STEREO_DIRECTION) = settled;
    }
    MEM_B(0, AUDIO_OUTPUT_MODE) = MEM_B(0, STEREO_CHOSEN) != 0;
}

static void blink_exit(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    enum { SHADED_FROM = 15, PERIOD = 30 };
    const uint8_t phase = MEM_BU(0, EXIT_BLINK_PHASE);
    if (phase >= SHADED_FROM && phase < PERIOD) {
        aero_menu_call(rdram, ctx, FILL_RECT, holder, EXIT_SHADE_COLOR, EXIT_SHADE_RECT);
    }
    aero_next_phase(rdram, EXIT_BLINK_PHASE, PERIOD);
}

void aero_blink_options_exit(uint8_t* rdram, recomp_context* ctx) {
    const AeroListFrame list = aero_open_list(rdram, ctx, ctx->r4, 0);
    blink_exit(rdram, ctx, list.holder);
    aero_close_list(rdram, ctx, list);
}

void aero_run_options_music(uint8_t* rdram, recomp_context* ctx) {
    const AeroListFrame list = aero_open_list(rdram, ctx, ctx->r4, 0);
    run_music_row(rdram, ctx);
    aero_close_list(rdram, ctx, list);
}

void aero_run_options_sound(uint8_t* rdram, recomp_context* ctx) {
    const AeroListFrame list = aero_open_list(rdram, ctx, ctx->r4, 0);
    run_sound_row(rdram, ctx);
    aero_close_list(rdram, ctx, list);
}

void aero_run_options_music_volume(uint8_t* rdram, recomp_context* ctx) {
    const AeroListFrame list = aero_open_list(rdram, ctx, ctx->r4, 0);
    run_music_volume_row(rdram);
    aero_close_list(rdram, ctx, list);
}

void aero_run_options_effect_volume(uint8_t* rdram, recomp_context* ctx) {
    const AeroListFrame list = aero_open_list(rdram, ctx, ctx->r4, 0);
    run_effect_volume_row(rdram);
    aero_close_list(rdram, ctx, list);
}

void aero_run_options_stereo(uint8_t* rdram, recomp_context* ctx) {
    const AeroListFrame list = aero_open_list(rdram, ctx, ctx->r4, 0);
    run_stereo_row(rdram, ctx);
    aero_close_list(rdram, ctx, list);
}

static void run_selected_row(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    switch (MEM_W(0, SELECTED_ROW)) {
        case ROW_MUSIC: run_music_row(rdram, ctx); break;
        case ROW_SOUND: run_sound_row(rdram, ctx); break;
        case ROW_MUSIC_VOLUME: run_music_volume_row(rdram); break;
        case ROW_EFFECT_VOLUME: run_effect_volume_row(rdram); break;
        case ROW_STEREO: run_stereo_row(rdram, ctx); break;
        case ROW_EXIT:
            blink_exit(rdram, ctx, holder);
            if (aero_is_menu_pressed(rdram, MENU_BUTTON_A | MENU_BUTTON_Z)) leave_screen(rdram, ctx);
            break;
        default: break;
    }
}

static void count_preview_lengths(uint8_t* rdram) {
    const uint16_t music_length = MEM_HU(0, MUSIC_LENGTH);
    if (MEM_W(0, MUSIC_IDLE) == 0 && music_length != 0) {
        const uint16_t frames = MEM_HU(0, MUSIC_FRAMES) + 1;
        MEM_H(0, MUSIC_FRAMES) = (int16_t)frames;
        if (frames == music_length) {
            MEM_W(0, MUSIC_IDLE) = 1;
            MEM_H(0, MUSIC_LENGTH) = 0;
        }
    }
    const uint8_t sound_length = MEM_BU(0, SOUND_LENGTH);
    if (MEM_W(0, SOUND_IDLE) == 0 && sound_length != 0) {
        const uint8_t frames = MEM_BU(0, SOUND_FRAMES) + 1;
        MEM_B(0, SOUND_FRAMES) = frames;
        if (frames == sound_length) {
            MEM_W(0, SOUND_IDLE) = 1;
            MEM_B(0, SOUND_LENGTH) = 0;
        }
    }
}

void aero_count_preview_lengths(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    count_preview_lengths(rdram);
}

typedef struct { AeroRegional palette, pixels; int32_t height; uint32_t modes; } OptionTile;

static void load_option_tile(AeroDisplayList* list, const OptionTile* tile) {
    enum { WIDTH = 16 };
    aero_gfx_load_palette(list, tile->palette);
    aero_gfx_texture(list, &(AeroTexture){TEXTURE_PALETTE, 4, (uint32_t)aero_regional(tile->pixels), tile->modes, WIDTH,
                                          0, 0, WIDTH - 1, tile->height - 1});
}

static AeroDisplayList begin_palette_list(uint8_t* rdram, recomp_context* ctx, uint32_t begin, AeroListFrame frame) {
    aero_menu_call(rdram, ctx, begin, frame.holder, 0, 0);
    AeroDisplayList list = aero_resume_list(rdram, frame);
    aero_gfx_enable_palette(&list);
    return list;
}

static void draw_option_panels(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    static const OptionTile k_left = {ASSET_7D50(0x803675F8u), ASSET_7D50(0x80367530u), 24, TEXTURE_WRAPPED};
    static const OptionTile k_right = {ASSET_7D50(0x80369AA8u), ASSET_7D50(0x803699E0u), 24, TEXTURE_WRAPPED};
    const AeroListFrame frame = aero_open_list(rdram, ctx, holder, 0);
    AeroDisplayList list = begin_palette_list(rdram, ctx, BEGIN_PALETTE_TILE, frame);
    load_option_tile(&list, &k_left);
    aero_gfx_unit_rectangle(&list, (AeroRect){48, 71, 272, 95});
    aero_gfx_unit_rectangle(&list, (AeroRect){48, 131, 128, 155});
    load_option_tile(&list, &k_right);
    aero_gfx_unit_rectangle(&list, (AeroRect){160, 131, 272, 155});
    aero_gfx_pipe_sync(&list);
    aero_finish_list(ctx, list, frame);
}

void aero_draw_option_panels(uint8_t* rdram, recomp_context* ctx) {
    draw_option_panels(rdram, ctx, ctx->r4);
}

static void draw_option_labels(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    enum { SONG_NUMBERS = 5, BEHIND_PANELS = 2 };
    static const uint8_t k_order[] = {0, 4, 1, 2, 3, 5, 6, 7, 8};
    const AeroListFrame list = aero_open_list(rdram, ctx, holder, 0);
    for (int i = 0; i < MENU_LENGTH(k_order); ++i) {
        if (i == BEHIND_PANELS) draw_option_panels(rdram, ctx, list.holder);
        aero_menu_call(rdram, ctx, k_order[i] == SONG_NUMBERS ? DRAW_BLENDED_SPRITE : DRAW_SPRITE, list.holder,
                       aero_sprite_slot(OPTION_SPRITES, k_order[i]), 0);
    }
    if (MEM_W(0, SELECTED_ROW) != ROW_EXIT) {
        aero_menu_call(rdram, ctx, FILL_RECT, list.holder, EXIT_SHADE_COLOR, EXIT_SHADE_RECT);
    }
    aero_close_list(rdram, ctx, list);
}

void aero_draw_option_labels(uint8_t* rdram, recomp_context* ctx) {
    draw_option_labels(rdram, ctx, ctx->r4);
}

static void draw_option_arrows(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    enum { ARROW_COUNT = 4, ARROW_SIZE = 6, WIDTH = 16, ROW_HEIGHT = 8 };
    const AeroListFrame frame = aero_open_list(rdram, ctx, holder, 0);
    aero_menu_call(rdram, ctx, BEGIN_ARROW_TILE, frame.holder, 0, 0);
    AeroDisplayList list = aero_resume_list(rdram, frame);
    for (int i = 0; i < ARROW_COUNT; ++i) {
        const gpr place = ADD32(ARROW_PLACES, i * ARROW_SIZE);
        const int32_t left = MEM_H(0, place);
        const int32_t top = MEM_H(2, place);
        aero_gfx_texture_rectangle(&list, left, top, left + WIDTH, top + MEM_BU(4, place) * ROW_HEIGHT, 0,
                                   STEP_ONE_TEXEL);
    }
    aero_gfx_pipe_sync(&list);
    aero_finish_list(ctx, list, frame);
}

void aero_draw_option_arrows(uint8_t* rdram, recomp_context* ctx) {
    draw_option_arrows(rdram, ctx, ctx->r4);
}

static void draw_playing_marks(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    static const OptionTile k_playing = {ASSET_7D50(0x80368198u), ASSET_7D50(0x80368140u), 10, TEXTURE_CLAMPED};
    static const OptionTile k_stopped = {ASSET_7D50(0x80368EE8u), ASSET_7D50(0x80368EA0u), 8, TEXTURE_CLAMPED};
    const AeroListFrame frame = aero_open_list(rdram, ctx, holder, 0);
    AeroDisplayList list = begin_palette_list(rdram, ctx, BEGIN_PALETTE_TILE, frame);
    const int32_t music_idle = MEM_W(0, MUSIC_IDLE);
    if (music_idle == 0) {
        load_option_tile(&list, &k_playing);
        aero_gfx_unit_rectangle(&list, (AeroRect){88, 84, 104, 94});
    } else if (music_idle == 1) {
        load_option_tile(&list, &k_stopped);
        aero_gfx_unit_rectangle(&list, (AeroRect){91, 85, 101, 93});
    }
    if (MEM_W(0, SOUND_IDLE) == 0) {
        load_option_tile(&list, &k_playing);
        aero_gfx_unit_rectangle(&list, (AeroRect){141, 114, 157, 122});
    }
    aero_gfx_pipe_sync(&list);
    aero_finish_list(ctx, list, frame);
}

void aero_draw_playing_marks(uint8_t* rdram, recomp_context* ctx) {
    draw_playing_marks(rdram, ctx, ctx->r4);
}

static void draw_speaker(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    enum { FRAME_LENGTH = 5, PERIOD = 15 };
    static const AeroSprite k_frames[] = {
        {32, 19, 30, 19, 239, 73, ASSET_7D50(0x80369098u), ASSET_7D50(0x80369300u)},
        {32, 19, 30, 19, 239, 73, ASSET_7D50(0x80369348u), ASSET_7D50(0x803695B0u)},
        {32, 19, 30, 19, 239, 73, ASSET_7D50(0x803695F8u), ASSET_7D50(0x80369860u)},
    };
    const AeroSpriteFrame frame = aero_open_sprite_list(rdram, ctx, holder);
    const uint8_t phase = MEM_BU(0, SPEAKER_PHASE);
    if (phase < PERIOD) aero_store_sprite(rdram, frame.record, &k_frames[phase / FRAME_LENGTH]);
    aero_menu_call(rdram, ctx, DRAW_DEEP_TILE, frame.list.holder, frame.record, 0);
    AeroDisplayList list = aero_resume_list(rdram, frame.list);
    aero_gfx_pipe_sync(&list);
    if (MEM_W(0, MUSIC_IDLE) == 0) {
        aero_next_phase(rdram, SPEAKER_PHASE, PERIOD);
    } else {
        MEM_B(0, SPEAKER_PHASE) = 0;
    }
    aero_finish_list(ctx, list, frame.list);
}

void aero_draw_option_speaker(uint8_t* rdram, recomp_context* ctx) {
    draw_speaker(rdram, ctx, ctx->r4);
}

static void draw_song_cursor(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    const AeroListFrame list = aero_open_list(rdram, ctx, holder, 0);
    const AeroSprite sprite = {16, 7, 16, 7, MEM_H(0, SONG_CURSOR), MEM_H(2, SONG_CURSOR), ASSET_7D50(0x803680E8u),
                               ASSET_7D50(0x80368128u)};
    aero_draw_sprite(rdram, ctx, DRAW_BLENDED_SPRITE, list.holder, &sprite);
    aero_close_list(rdram, ctx, list);
}

void aero_draw_song_cursor(uint8_t* rdram, recomp_context* ctx) {
    draw_song_cursor(rdram, ctx, ctx->r4);
}

static void draw_table_label(uint8_t* rdram, recomp_context* ctx, gpr holder, gpr label, int16_t y, uint16_t height) {
    const uint16_t width = (MEM_HU(LABEL_WIDTH, label) + 15) & ~15;
    const uint32_t pixels = (uint32_t)MEM_W(LABEL_PIXELS, label);
    const uint32_t palette = (uint32_t)MEM_W(LABEL_PALETTE, label);
    const AeroSprite sprite = {width, height, width, height, MEM_H(LABEL_X, label), y, {pixels, pixels},
                               {palette, palette}};
    aero_draw_sprite(rdram, ctx, DRAW_SPRITE, holder, &sprite);
}

static void draw_song_label(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    static const AeroSprite k_course_prefix = {
        48, 11, 48, 11, 48, 96, ASSET_7D50(0x803698A8u), ASSET_7D50(0x803699B8u)};
    static const AeroSprite k_jingle_prefix = {
        48, 13, 48, 13, 48, 95, ASSET_7D50(0x80367610u), ASSET_7D50(0x80367750u)};
    const AeroListFrame list = aero_open_list(rdram, ctx, holder, 0);
    const int32_t song = MEM_H(0, MUSIC_INDEX);
    if (song >= 5 && song <= 15 && song % 2 != 0) {
        aero_draw_sprite(rdram, ctx, DRAW_SPRITE, list.holder, &k_course_prefix);
    } else if (song >= 21 && song <= SONG_LAST) {
        aero_draw_sprite(rdram, ctx, DRAW_SPRITE, list.holder, &k_jingle_prefix);
    }
    draw_table_label(rdram, ctx, list.holder, ADD32(SONG_LABELS, MEM_H(0, MUSIC_INDEX) * LABEL_SIZE), 0x60, 11);
    aero_close_list(rdram, ctx, list);
}

void aero_draw_song_label(uint8_t* rdram, recomp_context* ctx) {
    draw_song_label(rdram, ctx, ctx->r4);
}

static void draw_sound_label(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    const AeroListFrame list = aero_open_list(rdram, ctx, holder, 0);
    draw_table_label(rdram, ctx, list.holder, ADD32(SOUND_LABELS, MEM_H(0, SOUND_INDEX) * LABEL_SIZE), 0x6F, 16);
    aero_close_list(rdram, ctx, list);
}

void aero_draw_sound_label(uint8_t* rdram, recomp_context* ctx) {
    draw_sound_label(rdram, ctx, ctx->r4);
}

static void draw_volume_sliders(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    enum { WIDTH = 5, HEIGHT = 10, TOP = 132, SPACING = 12 };
    static const OptionTile k_knob = {ASSET_7D50(0x80369B18u), ASSET_7D50(0x80369AC0u), HEIGHT, TEXTURE_CLAMPED};
    const AeroListFrame frame = aero_open_list(rdram, ctx, holder, 0);
    AeroDisplayList list = begin_palette_list(rdram, ctx, BEGIN_PALETTE_TILE, frame);
    load_option_tile(&list, &k_knob);
    for (int slider = 0; slider < 2; ++slider) {
        const int32_t left = MEM_HU(slider * 2, VOLUME_SLIDERS);
        const int32_t top = TOP + slider * SPACING;
        aero_gfx_texture_rectangle(&list, left, top, left + WIDTH, top + HEIGHT, 0, STEP_ONE_TEXEL);
    }
    aero_finish_list(ctx, list, frame);
}

void aero_draw_volume_sliders(uint8_t* rdram, recomp_context* ctx) {
    draw_volume_sliders(rdram, ctx, ctx->r4);
}

static void draw_output_marks(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    enum { WIDTH = 9, HEIGHT = 12, TOP = 161 };
    static const struct { OptionTile tile; int32_t lefts[2]; } k_marks[] = {
        {{ASSET_7D50(0x803685D8u), ASSET_7D50(0x80368570u), HEIGHT, TEXTURE_CLAMPED}, {111, 223}},
        {{ASSET_7D50(0x80368658u), ASSET_7D50(0x803685F0u), HEIGHT, TEXTURE_CLAMPED}, {148, 260}},
    };
    const AeroListFrame frame = aero_open_list(rdram, ctx, holder, 0);
    AeroDisplayList list = begin_palette_list(rdram, ctx, BEGIN_BLENDED_PALETTE_TILE, frame);
    for (int i = 0; i < MENU_LENGTH(k_marks); ++i) {
        load_option_tile(&list, &k_marks[i].tile);
        const uint8_t output = MEM_BU(0, AUDIO_OUTPUT_MODE);
        if (output > 1) continue;
        const int32_t left = k_marks[i].lefts[output];
        aero_gfx_texture_rectangle(&list, left, TOP, left + WIDTH, TOP + HEIGHT, 0, STEP_ONE_TEXEL);
    }
    aero_gfx_pipe_sync(&list);
    aero_finish_list(ctx, list, frame);
}

void aero_draw_audio_output_marks(uint8_t* rdram, recomp_context* ctx) {
    draw_output_marks(rdram, ctx, ctx->r4);
}

static void shade_row_area(uint8_t* rdram, recomp_context* ctx, gpr holder, int area) {
    aero_menu_call(rdram, ctx, FILL_RECT, holder, SHADE_COLOR, ADD32(ROW_RECTS, area * 8));
}

static void shade_other_rows(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    const AeroListFrame list = aero_open_list(rdram, ctx, holder, 0);
    if (MEM_W(0, SELECTED_ROW) == ROW_EXIT) {
        for (int area = 0; area < ROW_AREAS; ++area) shade_row_area(rdram, ctx, list.holder, area);
    } else {
        for (int area = 0; area < ROW_EXIT; ++area) {
            if (MEM_W(0, SELECTED_ROW) != area) shade_row_area(rdram, ctx, list.holder, area);
        }
        const int32_t row = MEM_W(0, SELECTED_ROW);
        if (row != ROW_MUSIC_VOLUME && row != ROW_EFFECT_VOLUME) shade_row_area(rdram, ctx, list.holder, EXIT_AREA);
    }
    aero_close_list(rdram, ctx, list);
}

void aero_shade_other_options(uint8_t* rdram, recomp_context* ctx) {
    shade_other_rows(rdram, ctx, ctx->r4);
}

static void fade_options_in(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    MEM_B(0, FADED_IN) = (int8_t)aero_menu_fade(rdram, ctx, FADE_SECONDS, 1);
    aero_fill_menu_screen(rdram, ctx, holder);
}

static void fade_options_out(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    if (MEM_W(0, MUSIC_IDLE) == 0 && fade_preview_music(rdram, ctx, 0.1f) != 0) MEM_W(0, MUSIC_IDLE) = 1;
    const int finished = aero_menu_fade(rdram, ctx, FADE_SECONDS, 0);
    MEM_B(0, SCREEN_ACTIVE) = (int8_t)finished;
    if (finished) {
        if (MEM_W(0, SOUND_IDLE) == 0) {
            stop_preview_sound(rdram, ctx);
            MEM_W(0, SOUND_IDLE) = 1;
        }
        MEM_B(0, SETUP_PENDING) = 1;
        MEM_B(0, FADED_IN) = 0;
        MEM_H(0, MUSIC_VOLUME_LEVEL) = MUSIC_FULL_VOLUME;
        aero_menu_call(rdram, ctx, START_MUSIC, MUSIC_MENU, 0, 0);
        MEM_W(0, MENU_SUBPAGE) = 0;
    }
    aero_fill_menu_screen(rdram, ctx, holder);
}

void aero_run_options_screen(uint8_t* rdram, recomp_context* ctx) {
    const gpr target = ctx->r4;
    if (MEM_BU(0, SETUP_PENDING) != 0) {
        aero_setup_options(rdram, ctx);
        MEM_B(0, SETUP_PENDING) = 0;
    }
    const AeroListFrame list = aero_open_list(rdram, ctx, target, 0);
    read_direction(rdram);
    if (MEM_BU(0, SCREEN_ACTIVE) != 0) {
        select_row(rdram, ctx);
        if (!is_preview_playing(rdram) && aero_is_menu_pressed(rdram, MENU_BUTTON_B)) leave_screen(rdram, ctx);
    }
    draw_option_labels(rdram, ctx, list.holder);
    draw_playing_marks(rdram, ctx, list.holder);
    run_selected_row(rdram, ctx, list.holder);
    count_preview_lengths(rdram);
    draw_speaker(rdram, ctx, list.holder);
    draw_song_cursor(rdram, ctx, list.holder);
    draw_song_label(rdram, ctx, list.holder);
    draw_sound_label(rdram, ctx, list.holder);
    draw_volume_sliders(rdram, ctx, list.holder);
    draw_output_marks(rdram, ctx, list.holder);
    draw_option_arrows(rdram, ctx, list.holder);
    shade_other_rows(rdram, ctx, list.holder);
    if (MEM_BU(0, FADED_IN) == 0) fade_options_in(rdram, ctx, list.holder);
    if (MEM_BU(0, SCREEN_ACTIVE) == 0) fade_options_out(rdram, ctx, list.holder);
    aero_close_list(rdram, ctx, list);
}

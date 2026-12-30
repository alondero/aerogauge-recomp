#include "aero_audio_library.h"
#include "aero_menu_tile.h"
#include "aero_options_page.h"

enum {
    ROW_MUSIC,
    ROW_SOUND,
    ROW_MUSIC_VOLUME,
    ROW_EFFECT_VOLUME,
    ROW_OUTPUT,
    ROW_EXIT,
    EXIT_AREA = 5,
    ROW_AREAS = 7,

    STICK_UP = 2,
    STICK_DOWN = -2,
    STICK_RIGHT = 1,
    STICK_LEFT = -1,

    OPTION_VOICE = 5,

    SONG_LAST = 25,
    SONGS_PER_LINE = 10,
    SONG_COLUMN_STEP = 13,
    SONG_LINE_WIDTH = (SONGS_PER_LINE - 1) * SONG_COLUMN_STEP,
    SONG_LINE_HEIGHT = 6,
    SONG_LAST_X = SONG_LAST % SONGS_PER_LINE * SONG_COLUMN_STEP,
    SONG_LAST_Y = SONG_LAST / SONGS_PER_LINE * SONG_LINE_HEIGHT,
    SONG_CURSOR_X = 0,
    SONG_CURSOR_Y = 2,
    SONG_CURSOR_FIRST_X = 105,
    SONG_CURSOR_FIRST_Y = 73,
    SONG_FIRST_REMIX = 5,
    SONG_LAST_REMIX = 15,
    SONG_FIRST_JINGLE = 21,
    SONG_REPEAT_FRAMES = 4,
    JINGLE_COUNT = 5,

    SOUND_LAST = 0x2A,
    SOUND_SKIPPED = 3,
    SOUND_QUARTER_PITCH = 2,
    SOUND_HALF_PITCH = 0x18,
    SOUND_REPEAT_FRAMES = 5,
    SHORT_SOUND_COUNT = 23,

    MUSIC_SLIDER = 0,
    EFFECT_SLIDER = 1,
    SLIDER_COUNT = 2,
    SLIDER_SIZE = 2,
    SLIDER_MINIMUM = 164,
    SLIDER_MAXIMUM = 264,
    SLIDER_RANGE = SLIDER_MAXIMUM - SLIDER_MINIMUM,
    VOLUME_MAXIMUM = 32767,
    VOICE_COUNT = 7,

    LABEL_SIZE = 12,
    LABEL_WIDTH = 0,
    LABEL_X = 2,
    LABEL_PIXELS = 4,
    LABEL_PALETTE = 8,

    MUSIC_MENU = 0x12,
    PLAYER_STATE = 0x2C,
    HALF_LOW_BYTE = 1,
};

typedef enum {
    SPRITE_HEADING,
    SPRITE_MUSIC_LABEL,
    SPRITE_EFFECT_PANEL,
    SPRITE_VOLUME_LABEL,
    SPRITE_VOLUME_NAMES,
    SPRITE_SONG_NUMBERS,
    SPRITE_STEREO_PANEL,
    SPRITE_MONO_PANEL,
    SPRITE_EXIT,
} OptionSprite;

#define PITCH_NORMAL   0x3F800000
#define PITCH_HALF     0x3F000000
#define PITCH_QUARTER  0x3E800000
#define FADE_SECONDS   0x3E4CCCCD

static void play_option_sound(uint8_t* rdram, recomp_context* ctx, uint32_t sound) {
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_play_effect), sound, OPTION_VOICE, 0);
}

static gpr voice_record(int voice) {
    return ADD32(EFFECT_SLOTS, voice * VOICE_SIZE);
}

static void set_preview_pitch(uint8_t* rdram, int32_t pitch) {
    MEM_W(VOICE_PITCH, voice_record(MENU_VOICE)) = pitch;
}

static void stop_preview_sound(uint8_t* rdram, recomp_context* ctx) {
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_stop_effect), MENU_VOICE, ctx->r5, 0);
    set_preview_pitch(rdram, PITCH_NORMAL);
}

static gpr fade_preview_music(uint8_t* rdram, recomp_context* ctx, float seconds) {
    ctx->f12.fl = seconds;
    return aero_guest_result(rdram, ctx, AERO_ENTRY(aero_fade_sequence), ctx->r4, 0, 0, GLOBAL_HU(MUSIC_VOLUME_OPTION));
}

static void setup_options(uint8_t* rdram, recomp_context* ctx) {
    static const AeroSprite k_sprites[] = {
        {96, 23, 96, 23, 112, 42, IMAGE_SOUND_CONSOLE_HEADING, PALETTE_SOUND_CONSOLE_HEADING},
        {48, 9, 48, 9, 48, 73, IMAGE_BGM_LABEL, PALETTE_BGM_LABEL},
        {112, 16, 112, 16, 48, 110, IMAGE_SOUND_EFFECT_PANEL, PALETTE_SOUND_EFFECT_PANEL},
        {80, 9, 80, 9, 49, 133, IMAGE_VOLUME_LABEL, PALETTE_VOLUME_LABEL},
        {32, 24, 32, 24, 128, 131, IMAGE_VOLUME_NAMES, PALETTE_VOLUME_NAMES},
        {144, 20, 144, 20, 105, 73, IMAGE_SONG_NUMBERS, PALETTE_SONG_NUMBERS},
        {112, 16, 112, 16, 48, 159, IMAGE_STEREO_PANEL, PALETTE_STEREO_PANEL},
        {112, 16, 112, 16, 161, 159, IMAGE_MONO_PANEL, PALETTE_MONO_PANEL},
        {80, 12, 80, 12, 120, 180, IMAGE_EXIT_BUTTON, PALETTE_EXIT_BUTTON},
    };
    static const AeroRect k_row_rects[] = {
        {47, 71, 273, 109}, {47, 110, 273, 126}, {134, 131, 273, 144},
        {134, 144, 273, 155}, {47, 159, 273, 175}, {47, 131, 134, 155},
    };
    GLOBAL_W(MUSIC_IDLE) = 1;
    GLOBAL_W(SOUND_IDLE) = 1;
    GLOBAL_W(SELECTED_ROW) = ROW_MUSIC;
    MEM_H(SONG_CURSOR_X, SONG_CURSOR) = SONG_CURSOR_FIRST_X;
    MEM_H(SONG_CURSOR_Y, SONG_CURSOR) = SONG_CURSOR_FIRST_Y;
    GLOBAL_H(MUSIC_INDEX) = 0;
    GLOBAL_H(SOUND_INDEX) = 0;
    aero_store_color(rdram, OPTIONS_SCREEN_SHADE_COLOR, 0x000000A0u);
    aero_store_color(rdram, MENU_FADE_COLOR, 0x000000FFu);
    aero_store_color(rdram, MENU_SHADE_COLOR, 0x0000008Cu);
    aero_store_rect(rdram, MENU_SCREEN_RECT, (AeroRect){0, 0, 319, 239});
    aero_store_rect(rdram, MENU_EXIT_RECT, (AeroRect){120, 180, 200, 192});
    for (int i = 0; i < MENU_LENGTH(k_row_rects); ++i) {
        aero_store_rect(rdram, ADD32(ROW_RECTS, i * RECT_SIZE), k_row_rects[i]);
    }
    for (int i = 0; i < MENU_LENGTH(k_sprites); ++i) {
        aero_store_sprite(rdram, aero_sprite_slot(OPTION_SPRITES, i), &k_sprites[i]);
    }
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_stop_music_slot), 0, ctx->r5, 0);
}

void aero_setup_options(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    setup_options(rdram, ctx);
    ctx->r29 = caller_stack;
}

static void read_direction(uint8_t* rdram) {
    enum { VERTICAL_THRESHOLD = 50, HORIZONTAL_THRESHOLD = 30 };
    const int32_t x = GLOBAL_W(MENU_STICK_X);
    const int32_t y = GLOBAL_W(MENU_STICK_Y);
    int32_t vertical = y > VERTICAL_THRESHOLD ? STICK_UP : y < -VERTICAL_THRESHOLD ? STICK_DOWN : 0;
    const int32_t horizontal = x > HORIZONTAL_THRESHOLD    ? STICK_RIGHT
                               : x < -HORIZONTAL_THRESHOLD ? STICK_LEFT
                                                           : 0;
    if (horizontal != 0) vertical = 0;
    GLOBAL_W(STICK_X) = x;
    GLOBAL_W(STICK_Y) = y;
    GLOBAL_B(VERTICAL) = (int8_t)vertical;
    GLOBAL_B(HORIZONTAL) = (int8_t)horizontal;
}

static void select_row(uint8_t* rdram, recomp_context* ctx) {
    const int32_t direction = GLOBAL_B(VERTICAL);
    if (GLOBAL_B(LAST_DIRECTION) == direction) return;
    if (direction != 0) {
        const int32_t row = GLOBAL_W(SELECTED_ROW);
        if (direction == STICK_UP) GLOBAL_W(SELECTED_ROW) = row == ROW_MUSIC ? ROW_EXIT : row - 1;
        if (direction == STICK_DOWN) GLOBAL_W(SELECTED_ROW) = row == ROW_EXIT ? ROW_MUSIC : row + 1;
        play_option_sound(rdram, ctx, SOUND_MOVE);
    }
    GLOBAL_B(LAST_DIRECTION) = GLOBAL_B(VERTICAL);
}

static void leave_screen(uint8_t* rdram, recomp_context* ctx) {
    GLOBAL_B(OPTIONS_SCREEN_SCREEN_ACTIVE) = 0;
    play_option_sound(rdram, ctx, SOUND_CANCEL);
}

static int is_preview_playing(uint8_t* rdram) {
    const int32_t row = GLOBAL_W(SELECTED_ROW);
    if (row == ROW_MUSIC) return GLOBAL_W(MUSIC_IDLE) != 1;
    return row == ROW_SOUND && GLOBAL_W(SOUND_IDLE) != 1;
}

static uint8_t count_repeat(uint8_t* rdram, gpr counter) {
    const uint8_t frames = GLOBAL_W(STICK_X) == 0 ? 0 : POINTEE_BU(counter) + 1;
    POINTEE_B(counter) = frames;
    return frames;
}

static void move_song_cursor(uint8_t* rdram, int32_t song, int32_t x_step, int32_t y_step) {
    GLOBAL_H(MUSIC_INDEX) = (int16_t)song;
    MEM_H(SONG_CURSOR_X, SONG_CURSOR) = (int16_t)(MEM_H(SONG_CURSOR_X, SONG_CURSOR) + x_step);
    MEM_H(SONG_CURSOR_Y, SONG_CURSOR) = (int16_t)(MEM_H(SONG_CURSOR_Y, SONG_CURSOR) + y_step);
}

static void select_next_song(uint8_t* rdram) {
    const int32_t song = GLOBAL_H(MUSIC_INDEX);
    if (song == SONGS_PER_LINE - 1 || song == 2 * SONGS_PER_LINE - 1) {
        move_song_cursor(rdram, song + 1, -SONG_LINE_WIDTH, SONG_LINE_HEIGHT);
    } else if (song == SONG_LAST) {
        MEM_H(SONG_CURSOR_X, SONG_CURSOR) = SONG_CURSOR_FIRST_X;
        MEM_H(SONG_CURSOR_Y, SONG_CURSOR) = SONG_CURSOR_FIRST_Y;
        GLOBAL_H(MUSIC_INDEX) = 0;
    } else {
        move_song_cursor(rdram, song + 1, SONG_COLUMN_STEP, 0);
    }
}

static void select_previous_song(uint8_t* rdram) {
    const int32_t song = GLOBAL_H(MUSIC_INDEX);
    if (song == 0) {
        move_song_cursor(rdram, SONG_LAST, SONG_LAST_X, SONG_LAST_Y);
    } else if (song == SONGS_PER_LINE || song == 2 * SONGS_PER_LINE) {
        move_song_cursor(rdram, song - 1, SONG_LINE_WIDTH, -SONG_LINE_HEIGHT);
    } else {
        move_song_cursor(rdram, song - 1, -SONG_COLUMN_STEP, 0);
    }
}

static void repeat_song_step(uint8_t* rdram) {
    if (count_repeat(rdram, MUSIC_REPEAT) != SONG_REPEAT_FRAMES) return;
    const int32_t direction = GLOBAL_B(HORIZONTAL);
    GLOBAL_B(MUSIC_REPEAT) = 0;
    if (direction != STICK_RIGHT && direction != STICK_LEFT) return;
    if (direction == STICK_RIGHT) select_next_song(rdram);
    else select_previous_song(rdram);
    GLOBAL_B(LAST_DIRECTION) = (int8_t)direction;
}

static void play_selected_song(uint8_t* rdram, recomp_context* ctx) {
    GLOBAL_H(MUSIC_VOLUME_LEVEL) = GLOBAL_H(MUSIC_VOLUME_OPTION);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_play_music_slot), MEM_BU(HALF_LOW_BYTE, MUSIC_INDEX), 0, 0);
    GLOBAL_H(MUSIC_FRAMES) = 0;
    GLOBAL_H(MUSIC_LENGTH) = 0;
    const int32_t song = GLOBAL_H(MUSIC_INDEX);
    for (int i = 0; i < JINGLE_COUNT; ++i) {
        if (song != MEM_BU(i, JINGLE_NUMBERS)) continue;
        GLOBAL_H(MUSIC_LENGTH) = ELEMENT_H(JINGLE_LENGTHS, i);
        break;
    }
    GLOBAL_W(MUSIC_IDLE) = 0;
}

static void run_music_row(uint8_t* rdram, recomp_context* ctx) {
    repeat_song_step(rdram);
    if (aero_is_menu_pressed(rdram, MENU_BUTTON_A | MENU_BUTTON_Z)) {
        play_selected_song(rdram, ctx);
    } else if (aero_is_menu_pressed(rdram, MENU_BUTTON_B)) {
        const int audible = GLOBAL_W(MUSIC_IDLE) == 0 || MEM_W(PLAYER_STATE, GLOBAL_W(MUSIC_PLAYER)) != 0;
        if (audible) GLOBAL_B(OPTIONS_SCREEN_MUSIC_FADED) = 0;
    }
    if (GLOBAL_B(OPTIONS_SCREEN_MUSIC_FADED) != 0) return;
    const int8_t faded = (int8_t)fade_preview_music(rdram, ctx, 0.2f);
    GLOBAL_B(OPTIONS_SCREEN_MUSIC_FADED) = faded;
    if (faded != 0) GLOBAL_W(MUSIC_IDLE) = 1;
}

static void repeat_sound_step(uint8_t* rdram) {
    if (count_repeat(rdram, SOUND_REPEAT) != SOUND_REPEAT_FRAMES) return;
    const int32_t direction = GLOBAL_B(HORIZONTAL);
    GLOBAL_B(SOUND_REPEAT) = 0;
    if (direction != STICK_RIGHT && direction != STICK_LEFT) return;
    const int32_t from = direction == STICK_RIGHT ? SOUND_LAST : 0;
    const int32_t wrapped = SOUND_LAST - from;
    int16_t sound = GLOBAL_H(SOUND_INDEX);
    if (sound == from) {
        sound = (int16_t)wrapped;
    } else {
        sound = (int16_t)(sound + direction);
        if (sound == SOUND_SKIPPED) sound = (int16_t)(sound + direction);
    }
    GLOBAL_H(SOUND_INDEX) = sound;
    GLOBAL_B(LAST_DIRECTION) = (int8_t)direction;
}

static void play_selected_sound(uint8_t* rdram, recomp_context* ctx) {
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_play_effect), MEM_BU(HALF_LOW_BYTE, SOUND_INDEX), MENU_VOICE, 0);
    const int32_t sound = GLOBAL_H(SOUND_INDEX);
    set_preview_pitch(rdram, sound == SOUND_QUARTER_PITCH ? PITCH_QUARTER
                             : sound == SOUND_HALF_PITCH  ? PITCH_HALF
                                                          : PITCH_NORMAL);
    GLOBAL_B(SOUND_LENGTH) = 0;
    GLOBAL_B(SOUND_FRAMES) = 0;
    for (int i = 0; i < SHORT_SOUND_COUNT; ++i) {
        if (sound != MEM_BU(i, SHORT_SOUND_NUMBERS)) continue;
        GLOBAL_B(SOUND_LENGTH) = MEM_B(i, SHORT_SOUND_LENGTHS);
        break;
    }
    GLOBAL_W(SOUND_IDLE) = 0;
}

static void run_sound_row(uint8_t* rdram, recomp_context* ctx) {
    repeat_sound_step(rdram);
    if (aero_is_menu_pressed(rdram, MENU_BUTTON_A | MENU_BUTTON_Z)) {
        play_selected_sound(rdram, ctx);
    } else if (aero_is_menu_pressed(rdram, MENU_BUTTON_B)) {
        if (GLOBAL_W(SOUND_IDLE) == 0) {
            stop_preview_sound(rdram, ctx);
            GLOBAL_W(SOUND_IDLE) = 1;
        } else if (aero_menu_query(rdram, ctx, AERO_ENTRY(aero_target_sound_state),
                                   MEM_W(EFFECT_PLAYER, voice_record(MENU_VOICE)), ctx->r5, ctx->r6) != 0) {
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
    const gpr position = ADD32(VOLUME_SLIDERS, slider * SLIDER_SIZE);
    const int32_t direction = GLOBAL_B(HORIZONTAL);
    const int32_t moved = POINTEE_HU(position) + direction * step;
    if (moved >= SLIDER_MINIMUM && moved <= SLIDER_MAXIMUM) {
        POINTEE_H(position) = (int16_t)moved;
    } else {
        POINTEE_H(position) = direction == STICK_RIGHT ? SLIDER_MAXIMUM : SLIDER_MINIMUM;
    }
}

void aero_adjust_volume_slider(uint8_t* rdram, recomp_context* ctx) {
    adjust_slider(rdram, (uint8_t)ctx->r4, (uint8_t)ctx->r5);
}

static int32_t slider_volume(uint8_t* rdram, int slider) {
    return (ELEMENT_HU(VOLUME_SLIDERS, slider) - SLIDER_MINIMUM) * VOLUME_MAXIMUM / SLIDER_RANGE;
}

static void run_music_volume_row(uint8_t* rdram) {
    const uint8_t repeat = count_repeat(rdram, MUSIC_VOLUME_REPEAT);
    if (GLOBAL_W(STICK_X) != 0) adjust_slider(rdram, MUSIC_SLIDER, repeat);
    const int16_t volume = (int16_t)slider_volume(rdram, MUSIC_SLIDER);
    GLOBAL_H(MUSIC_VOLUME_OPTION) = volume;
    GLOBAL_H(MUSIC_VOLUME_LEVEL) = volume;
}

static void run_effect_volume_row(uint8_t* rdram) {
    if (GLOBAL_W(STICK_X) == 0) {
        GLOBAL_H(EFFECT_VOLUME_REPEAT) = 0;
    } else {
        const uint16_t repeat = GLOBAL_HU(EFFECT_VOLUME_REPEAT) + 1;
        GLOBAL_H(EFFECT_VOLUME_REPEAT) = (int16_t)repeat;
        adjust_slider(rdram, EFFECT_SLIDER, (uint8_t)repeat);
    }
    const int16_t volume = (int16_t)slider_volume(rdram, EFFECT_SLIDER);
    for (int voice = 0; voice < VOICE_COUNT; ++voice) {
        const int16_t scaled = voice < 2 ? (int16_t)(volume * 9 / 10) : volume;
        ELEMENT_H(EFFECT_VOLUME_OPTIONS, voice) = scaled;
        MEM_H(VOICE_VOLUME, voice_record(voice)) = voice == OPTION_VOICE ? MUSIC_FULL_VOLUME : scaled;
    }
}

static void run_output_row(uint8_t* rdram, recomp_context* ctx) {
    const int32_t direction = GLOBAL_B(HORIZONTAL);
    if (GLOBAL_B(LAST_OUTPUT_DIRECTION) != direction) {
        if (direction == STICK_RIGHT || direction == STICK_LEFT) {
            GLOBAL_B(MONO_CHOSEN) = GLOBAL_B(MONO_CHOSEN) ^ 1;
            play_option_sound(rdram, ctx, SOUND_MOVE);
        }
        const int8_t settled = GLOBAL_B(HORIZONTAL);
        GLOBAL_B(LAST_DIRECTION) = settled;
        GLOBAL_B(LAST_OUTPUT_DIRECTION) = settled;
    }
    MEM_B(SOUND_OUTPUT_MODE, SOUND_SETTINGS) = GLOBAL_B(MONO_CHOSEN) != 0 ? OUTPUT_MONO : OUTPUT_STEREO;
}

static void blink_exit(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    enum { SHADED_FROM = 15, PERIOD = 30 };
    const uint8_t phase = GLOBAL_BU(OPTIONS_SCREEN_EXIT_BLINK_PHASE);
    if (phase >= SHADED_FROM && phase < PERIOD) {
        aero_menu_call(rdram, ctx, AERO_ENTRY(aero_fill_rect), holder, MENU_SHADE_COLOR, MENU_EXIT_RECT);
    }
    aero_next_phase(rdram, OPTIONS_SCREEN_EXIT_BLINK_PHASE, PERIOD);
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
    run_output_row(rdram, ctx);
    aero_close_list(rdram, ctx, list);
}

static void run_selected_row(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    switch (GLOBAL_W(SELECTED_ROW)) {
        case ROW_MUSIC: run_music_row(rdram, ctx); break;
        case ROW_SOUND: run_sound_row(rdram, ctx); break;
        case ROW_MUSIC_VOLUME: run_music_volume_row(rdram); break;
        case ROW_EFFECT_VOLUME: run_effect_volume_row(rdram); break;
        case ROW_OUTPUT: run_output_row(rdram, ctx); break;
        case ROW_EXIT:
            blink_exit(rdram, ctx, holder);
            if (aero_is_menu_pressed(rdram, MENU_BUTTON_A | MENU_BUTTON_Z)) leave_screen(rdram, ctx);
            break;
        default: break;
    }
}

static void count_preview_lengths(uint8_t* rdram) {
    const uint16_t music_length = GLOBAL_HU(MUSIC_LENGTH);
    if (GLOBAL_W(MUSIC_IDLE) == 0 && music_length != 0) {
        const uint16_t frames = GLOBAL_HU(MUSIC_FRAMES) + 1;
        GLOBAL_H(MUSIC_FRAMES) = (int16_t)frames;
        if (frames == music_length) {
            GLOBAL_W(MUSIC_IDLE) = 1;
            GLOBAL_H(MUSIC_LENGTH) = 0;
        }
    }
    const uint8_t sound_length = GLOBAL_BU(SOUND_LENGTH);
    if (GLOBAL_W(SOUND_IDLE) == 0 && sound_length != 0) {
        const uint8_t frames = GLOBAL_BU(SOUND_FRAMES) + 1;
        GLOBAL_B(SOUND_FRAMES) = frames;
        if (frames == sound_length) {
            GLOBAL_W(SOUND_IDLE) = 1;
            GLOBAL_B(SOUND_LENGTH) = 0;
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
    static const OptionTile k_left = {PALETTE_SOUND_PANEL, IMAGE_SOUND_PANEL, 24, TEXTURE_WRAPPED};
    static const OptionTile k_right = {PALETTE_SLIDER_PANEL, IMAGE_SLIDER_PANEL, 24, TEXTURE_WRAPPED};
    const AeroListFrame frame = aero_open_list(rdram, ctx, holder, 0);
    AeroDisplayList list = begin_palette_list(rdram, ctx, AERO_ENTRY(aero_begin_palette_tile), frame);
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
    enum { BEHIND_PANELS = 2 };
    static const uint8_t k_order[] = {SPRITE_HEADING, SPRITE_VOLUME_NAMES, SPRITE_MUSIC_LABEL,
                                      SPRITE_EFFECT_PANEL, SPRITE_VOLUME_LABEL, SPRITE_SONG_NUMBERS,
                                      SPRITE_STEREO_PANEL, SPRITE_MONO_PANEL, SPRITE_EXIT};
    const AeroListFrame list = aero_open_list(rdram, ctx, holder, 0);
    for (int i = 0; i < MENU_LENGTH(k_order); ++i) {
        if (i == BEHIND_PANELS) draw_option_panels(rdram, ctx, list.holder);
        aero_menu_call(rdram, ctx,
                       k_order[i] == SPRITE_SONG_NUMBERS ? AERO_ENTRY(aero_draw_blended_sprite)
                                                  : AERO_ENTRY(aero_draw_menu_sprite),
                       list.holder, aero_sprite_slot(OPTION_SPRITES, k_order[i]), 0);
    }
    if (GLOBAL_W(SELECTED_ROW) != ROW_EXIT) {
        aero_menu_call(rdram, ctx, AERO_ENTRY(aero_fill_rect), list.holder, MENU_SHADE_COLOR, MENU_EXIT_RECT);
    }
    aero_close_list(rdram, ctx, list);
}

void aero_draw_option_labels(uint8_t* rdram, recomp_context* ctx) {
    draw_option_labels(rdram, ctx, ctx->r4);
}

static void draw_option_arrows(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    enum { ARROW_COUNT = 4, ARROW_SIZE = 6, WIDTH = 16, ROW_HEIGHT = 8 };
    enum { ARROW_X = 0, ARROW_Y = 2, ARROW_ROWS = 4 };
    const AeroListFrame frame = aero_open_list(rdram, ctx, holder, 0);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_begin_rail_tile), frame.holder, 0, 0);
    AeroDisplayList list = aero_resume_list(rdram, frame);
    for (int i = 0; i < ARROW_COUNT; ++i) {
        const gpr place = ADD32(ARROW_PLACES, i * ARROW_SIZE);
        const int32_t left = MEM_H(ARROW_X, place);
        const int32_t top = MEM_H(ARROW_Y, place);
        const int32_t height = MEM_BU(ARROW_ROWS, place) * ROW_HEIGHT;
        aero_gfx_texture_rectangle(&list, left, top, left + WIDTH, top + height, 0, STEP_ONE_TEXEL);
    }
    aero_gfx_pipe_sync(&list);
    aero_finish_list(ctx, list, frame);
}

void aero_draw_option_arrows(uint8_t* rdram, recomp_context* ctx) {
    draw_option_arrows(rdram, ctx, ctx->r4);
}

static void draw_playing_marks(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    static const OptionTile k_playing = {PALETTE_PLAYING_MARK, IMAGE_PLAYING_MARK, 10, TEXTURE_CLAMPED};
    static const OptionTile k_stopped = {PALETTE_STOPPED_MARK, IMAGE_STOPPED_MARK, 8, TEXTURE_CLAMPED};
    const AeroListFrame frame = aero_open_list(rdram, ctx, holder, 0);
    AeroDisplayList list = begin_palette_list(rdram, ctx, AERO_ENTRY(aero_begin_palette_tile), frame);
    const int32_t music_idle = GLOBAL_W(MUSIC_IDLE);
    if (music_idle == 0) {
        load_option_tile(&list, &k_playing);
        aero_gfx_unit_rectangle(&list, (AeroRect){88, 84, 104, 94});
    } else if (music_idle == 1) {
        load_option_tile(&list, &k_stopped);
        aero_gfx_unit_rectangle(&list, (AeroRect){91, 85, 101, 93});
    }
    if (GLOBAL_W(SOUND_IDLE) == 0) {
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
        {32, 19, 30, 19, 239, 73, IMAGE_SPEAKER_1, PALETTE_SPEAKER_1},
        {32, 19, 30, 19, 239, 73, IMAGE_SPEAKER_2, PALETTE_SPEAKER_2},
        {32, 19, 30, 19, 239, 73, IMAGE_SPEAKER_3, PALETTE_SPEAKER_3},
    };
    const AeroSpriteFrame frame = aero_open_sprite_list(rdram, ctx, holder);
    const uint8_t phase = GLOBAL_BU(SPEAKER_PHASE);
    if (phase < PERIOD) aero_store_sprite(rdram, frame.record, &k_frames[phase / FRAME_LENGTH]);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_draw_background_tile), frame.list.holder, frame.record, 0);
    AeroDisplayList list = aero_resume_list(rdram, frame.list);
    aero_gfx_pipe_sync(&list);
    if (GLOBAL_W(MUSIC_IDLE) == 0) {
        aero_next_phase(rdram, SPEAKER_PHASE, PERIOD);
    } else {
        GLOBAL_B(SPEAKER_PHASE) = 0;
    }
    aero_finish_list(ctx, list, frame.list);
}

void aero_draw_option_speaker(uint8_t* rdram, recomp_context* ctx) {
    draw_speaker(rdram, ctx, ctx->r4);
}

static void draw_song_cursor(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    const AeroListFrame list = aero_open_list(rdram, ctx, holder, 0);
    const AeroSprite sprite = {16, 7, 16, 7, MEM_H(SONG_CURSOR_X, SONG_CURSOR), MEM_H(SONG_CURSOR_Y, SONG_CURSOR),
                               IMAGE_SONG_CURSOR, PALETTE_SONG_CURSOR};
    aero_draw_sprite(rdram, ctx, AERO_ENTRY(aero_draw_blended_sprite), list.holder, &sprite);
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
    aero_draw_sprite(rdram, ctx, AERO_ENTRY(aero_draw_menu_sprite), holder, &sprite);
}

static void draw_song_label(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    static const AeroSprite k_remix_word = {48, 11, 48, 11, 48, 96, IMAGE_REMIX_WORD, PALETTE_REMIX_WORD};
    static const AeroSprite k_jingle_word = {48, 13, 48, 13, 48, 95, IMAGE_JINGLE_WORD, PALETTE_JINGLE_WORD};
    const AeroListFrame list = aero_open_list(rdram, ctx, holder, 0);
    const int32_t song = GLOBAL_H(MUSIC_INDEX);
    if (song >= SONG_FIRST_REMIX && song <= SONG_LAST_REMIX && song % 2 != 0) {
        aero_draw_sprite(rdram, ctx, AERO_ENTRY(aero_draw_menu_sprite), list.holder, &k_remix_word);
    } else if (song >= SONG_FIRST_JINGLE && song <= SONG_LAST) {
        aero_draw_sprite(rdram, ctx, AERO_ENTRY(aero_draw_menu_sprite), list.holder, &k_jingle_word);
    }
    draw_table_label(rdram, ctx, list.holder, ADD32(SONG_LABELS, GLOBAL_H(MUSIC_INDEX) * LABEL_SIZE), 96, 11);
    aero_close_list(rdram, ctx, list);
}

void aero_draw_song_label(uint8_t* rdram, recomp_context* ctx) {
    draw_song_label(rdram, ctx, ctx->r4);
}

static void draw_sound_label(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    const AeroListFrame list = aero_open_list(rdram, ctx, holder, 0);
    draw_table_label(rdram, ctx, list.holder, ADD32(SOUND_LABELS, GLOBAL_H(SOUND_INDEX) * LABEL_SIZE), 111, 16);
    aero_close_list(rdram, ctx, list);
}

void aero_draw_sound_label(uint8_t* rdram, recomp_context* ctx) {
    draw_sound_label(rdram, ctx, ctx->r4);
}

static void draw_volume_sliders(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    enum { WIDTH = 5, HEIGHT = 10, TOP = 132, SPACING = 12 };
    static const OptionTile k_knob = {PALETTE_SLIDER_KNOB, IMAGE_SLIDER_KNOB, HEIGHT, TEXTURE_CLAMPED};
    const AeroListFrame frame = aero_open_list(rdram, ctx, holder, 0);
    AeroDisplayList list = begin_palette_list(rdram, ctx, AERO_ENTRY(aero_begin_palette_tile), frame);
    load_option_tile(&list, &k_knob);
    for (int slider = 0; slider < SLIDER_COUNT; ++slider) {
        const int32_t left = ELEMENT_HU(VOLUME_SLIDERS, slider);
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
        {{PALETTE_OUTPUT_WAVE_LEFT, IMAGE_OUTPUT_WAVE_LEFT, HEIGHT, TEXTURE_CLAMPED}, {111, 223}},
        {{PALETTE_OUTPUT_WAVE_RIGHT, IMAGE_OUTPUT_WAVE_RIGHT, HEIGHT, TEXTURE_CLAMPED}, {148, 260}},
    };
    const AeroListFrame frame = aero_open_list(rdram, ctx, holder, 0);
    AeroDisplayList list = begin_palette_list(rdram, ctx, AERO_ENTRY(aero_begin_blended_palette_tile), frame);
    for (int i = 0; i < MENU_LENGTH(k_marks); ++i) {
        load_option_tile(&list, &k_marks[i].tile);
        const uint8_t output = MEM_BU(SOUND_OUTPUT_MODE, SOUND_SETTINGS);
        if (output > OUTPUT_MONO) continue;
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
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_fill_rect), holder, OPTIONS_SCREEN_SHADE_COLOR,
                   ADD32(ROW_RECTS, area * RECT_SIZE));
}

static void shade_other_rows(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    const AeroListFrame list = aero_open_list(rdram, ctx, holder, 0);
    if (GLOBAL_W(SELECTED_ROW) == ROW_EXIT) {
        for (int area = 0; area < ROW_AREAS; ++area) shade_row_area(rdram, ctx, list.holder, area);
    } else {
        for (int area = 0; area < ROW_EXIT; ++area) {
            if (GLOBAL_W(SELECTED_ROW) != area) shade_row_area(rdram, ctx, list.holder, area);
        }
        const int32_t row = GLOBAL_W(SELECTED_ROW);
        if (row != ROW_MUSIC_VOLUME && row != ROW_EFFECT_VOLUME) shade_row_area(rdram, ctx, list.holder, EXIT_AREA);
    }
    aero_close_list(rdram, ctx, list);
}

void aero_shade_other_options(uint8_t* rdram, recomp_context* ctx) {
    shade_other_rows(rdram, ctx, ctx->r4);
}

static void fade_options_in(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    GLOBAL_B(FADED_IN) = (int8_t)aero_menu_fade(rdram, ctx, FADE_SECONDS, 1);
    aero_fill_menu_screen(rdram, ctx, holder);
}

static void fade_options_out(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    if (GLOBAL_W(MUSIC_IDLE) == 0 && fade_preview_music(rdram, ctx, 0.1f) != 0) GLOBAL_W(MUSIC_IDLE) = 1;
    const int finished = aero_menu_fade(rdram, ctx, FADE_SECONDS, 0);
    GLOBAL_B(OPTIONS_SCREEN_SCREEN_ACTIVE) = (int8_t)finished;
    if (finished) {
        if (GLOBAL_W(SOUND_IDLE) == 0) {
            stop_preview_sound(rdram, ctx);
            GLOBAL_W(SOUND_IDLE) = 1;
        }
        GLOBAL_B(OPTIONS_SCREEN_SETUP_PENDING) = 1;
        GLOBAL_B(FADED_IN) = 0;
        GLOBAL_H(MUSIC_VOLUME_LEVEL) = MUSIC_FULL_VOLUME;
        aero_menu_call(rdram, ctx, AERO_ENTRY(aero_play_music_slot), MUSIC_MENU, 0, 0);
        GLOBAL_W(OPTIONS_PAGE) = PAGE_OPTIONS;
    }
    aero_fill_menu_screen(rdram, ctx, holder);
}

void aero_run_options_screen(uint8_t* rdram, recomp_context* ctx) {
    const gpr target = ctx->r4;
    if (GLOBAL_BU(OPTIONS_SCREEN_SETUP_PENDING) != 0) {
        aero_setup_options(rdram, ctx);
        GLOBAL_B(OPTIONS_SCREEN_SETUP_PENDING) = 0;
    }
    const AeroListFrame list = aero_open_list(rdram, ctx, target, 0);
    read_direction(rdram);
    if (GLOBAL_BU(OPTIONS_SCREEN_SCREEN_ACTIVE) != 0) {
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
    if (GLOBAL_BU(FADED_IN) == 0) fade_options_in(rdram, ctx, list.holder);
    if (GLOBAL_BU(OPTIONS_SCREEN_SCREEN_ACTIVE) == 0) fade_options_out(rdram, ctx, list.holder);
    aero_close_list(rdram, ctx, list);
}

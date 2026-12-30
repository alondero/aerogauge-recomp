#include "aero_championship_layout.h"
#include "aero_course_record_layout.h"
#include "aero_guest_math.h"
#include "aero_menu_sprite.h"
#include "aero_sequence_layout.h"

enum {
    BOOT_STEP_DONE = 0,
    BOOT_STEP_CONTROLLERS = 1,
    BOOT_STEP_PAK_WARNING = 2,
    BOOT_STEP_PAK_CHECK = 3,

    PAK_PAGE_CHECK = 0,
    PAK_PAGE_MESSAGE = 1,
    PAK_PAGE_MENU = 2,
    PAK_PAGE_LEAVING = 3,
    TITLE_PAK_STATUS_CODE = 3,
    PAK_READY = 0,
    PAK_PAGES_FULL = 0x15,
    PAK_NOTES_FULL = 0x1B,
    PAK_MENU_KIND = 9,
    PAK_WARNING_LAST_FRAME = 0x1F,
    PAK_MESSAGE_FRAMES = 60,
    PAK_LEAVE_FRAMES = 30,

    SOUND_CONTROLLER_FOUND = 0x24,
    SOUND_CONTROLLER_MISSING = 0x25,

    CAPTION_SAVE_FRAME = 0x53,
    CAPTION_X = 0xAC,
    CAPTION_Y = 0xC9,
    LOGO_MUSIC_FRAME = 0x2C,
    LOGO_SPRITE_SIZE = 0x18,

    TWO_PLAYERS = 2,

    ARROW_REST_FRAME = 5,
    ARROW_LEFT = 99,
    ARROW_UPPER_TOP = 181,
    ARROW_LOWER_TOP = 213,
    ARROW_WIDTH = 16,
    ARROW_HEIGHT = 8,

    CHEAT_HELD_Z = 0x2000,
    CHEAT_HELD_L = 0x20,
    CHEAT_HELD_R = 0x10,
    CHEAT_PRESSED_UP = 0x800,
    CHEAT_PRESSED_C_DOWN = 4,
};

static const int32_t k_idle_fade_frame = 200;
static const int32_t k_idle_leave_frame = 230;
static const int32_t k_mode_count = MENU_MODE_COUNT;

typedef struct { AeroRegional pixels, palette; } ArrowPicture;

static const ArrowPicture k_arrow_resting = {IMAGE_MENU_ARROW_DIM, PALETTE_MENU_ARROW_DIM};
static const ArrowPicture k_arrow_moving = {IMAGE_MENU_ARROW_LIT, PALETTE_MENU_ARROW_LIT};
static const ArrowPicture k_arrow_extended = {IMAGE_MENU_ARROW_BRIGHT, PALETTE_MENU_ARROW_BRIGHT};
static const ArrowPicture k_arrow_missing = {{0, 0}, {0, 0}};

static void set_prim_color(uint8_t* rdram, gpr holder, uint32_t color) {
    aero_guest_emit(rdram, holder, GFX_SET_PRIMITIVE_COLOR, color);
}

static int is_accept_pressed(uint8_t* rdram) {
    return (GLOBAL_HU(MENU_PRESSED) & (MENU_BUTTON_START | MENU_BUTTON_A | MENU_BUTTON_Z)) != 0;
}

static uint32_t count_players(uint8_t* rdram, recomp_context* ctx) {
    return (uint32_t)aero_menu_query(rdram, ctx, AERO_ENTRY(aero_present_players), ctx->r4, ctx->r5, ctx->r6);
}

static int find_controllers(uint8_t* rdram, recomp_context* ctx) {
    GLOBAL_B(BOOT_STEP) = BOOT_STEP_DONE;
    if (count_players(rdram, ctx) != 0) {
        GLOBAL_B(CAPTION_FRAME) = 1;
        aero_play_menu_sound(rdram, ctx, SOUND_CONTROLLER_FOUND);
        return 1;
    }
    GLOBAL_B(CONTROLLER_MISSING) = 1;
    aero_play_menu_sound(rdram, ctx, SOUND_CONTROLLER_MISSING);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_request_sequence_step), SEQUENCE_NO_CONTROLLER_DEMO, 0, 0);
    GLOBAL_W(SCENE_REQUESTED) = SCENE_SEQUENCE;
    return 0;
}

static void draw_pak_warning(uint8_t* rdram, recomp_context* ctx, gpr target) {
    enum { LEFT = 0x38, TOP = 0x64, LINE_HEIGHT = 0x20, LINE_SIZE = 12 };
    const AeroListFrame list = aero_open_list(rdram, ctx, target, 0);
    set_prim_color(rdram, list.holder, 0xFFFFFFFFu);
    for (int line = 0; line < 2; ++line) {
        MEM_W(STACK_ARGUMENT(4), ctx->r29) = 0;
        aero_guest_call(rdram, ctx, AERO_ENTRY_US(aero_draw_hud_sprite), list.holder, LEFT, TOP + line * LINE_HEIGHT,
                        ADD32(PAK_WARNING_LINES, line * LINE_SIZE));
    }
    const uint8_t frame = GLOBAL_BU(LOGO_FRAMES) + 1;
    GLOBAL_B(LOGO_FRAMES) = frame;
    if (frame >= PAK_WARNING_LAST_FRAME) {
        GLOBAL_B(BOOT_STEP) = BOOT_STEP_CONTROLLERS;
        GLOBAL_B(LOGO_FRAMES) = 0;
    }
    aero_close_list(rdram, ctx, list);
}

static void check_pak(uint8_t* rdram, recomp_context* ctx) {
    const int32_t status = (int32_t)aero_menu_query(rdram, ctx, AERO_ENTRY_US(aero_check_save_pak), 0, 0, 0);
    GLOBAL_W(TITLE_PAK_STATUS) = status;
    if (status == PAK_READY) GLOBAL_B(BOOT_STEP) = BOOT_STEP_PAK_WARNING;
    else if (status == PAK_PAGES_FULL || status == PAK_NOTES_FULL) GLOBAL_W(TITLE_PAK_PAGE) = PAK_PAGE_MESSAGE;
}

static int count_pak_frame(uint8_t* rdram, int32_t limit) {
    const int32_t frames = (int32_t)((uint32_t)GLOBAL_W(TITLE_PAK_FRAMES) + 1);
    GLOBAL_W(TITLE_PAK_FRAMES) = frames;
    if (frames < limit) return 0;
    GLOBAL_W(TITLE_PAK_FRAMES) = 0;
    return 1;
}

static void show_pak_message(uint8_t* rdram, recomp_context* ctx, gpr target) {
    const AeroListFrame list = aero_open_list(rdram, ctx, target, 0);
    set_prim_color(rdram, list.holder, 0xFFFFFFFFu);
    aero_menu_call(rdram, ctx, AERO_ENTRY_US(aero_draw_pak_error), list.holder,
                   MEM_BU(TITLE_PAK_STATUS_CODE, TITLE_PAK_STATUS), 0);
    aero_close_list(rdram, ctx, list);
    if (count_pak_frame(rdram, PAK_MESSAGE_FRAMES)) GLOBAL_W(TITLE_PAK_PAGE) = PAK_PAGE_MENU;
}

static void show_pak_menu(uint8_t* rdram, recomp_context* ctx, gpr target) {
    const AeroListFrame list = aero_open_list(rdram, ctx, target, 0);
    set_prim_color(rdram, list.holder, 0xFFFFFFFFu);
    aero_menu_call(rdram, ctx, AERO_ENTRY_US(aero_draw_pak_notice), list.holder, PAK_MENU_KIND, 0);
    aero_close_list(rdram, ctx, list);
    const uint32_t pressed = (uint32_t)aero_menu_query(rdram, ctx, AERO_ENTRY(aero_pad_pressed), 0, 0, 0);
    if ((pressed & MENU_BUTTON_A) != 0) {
        GLOBAL_W(SCENE_REQUESTED) = SCENE_PAK_MENU;
        GLOBAL_W(TITLE_PAK_PAGE) = PAK_PAGE_CHECK;
        aero_play_menu_sound(rdram, ctx, SOUND_ACCEPT);
    } else if ((pressed & MENU_BUTTON_B) != 0) {
        GLOBAL_W(TITLE_PAK_PAGE) = PAK_PAGE_LEAVING;
        aero_play_menu_sound(rdram, ctx, SOUND_CANCEL);
    }
}

static void run_pak_check(uint8_t* rdram, recomp_context* ctx, gpr target) {
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_load_scene_overlay), ctx->r4, ctx->r5, ctx->r6);
    switch (GLOBAL_W(TITLE_PAK_PAGE)) {
        case PAK_PAGE_MESSAGE:
            show_pak_message(rdram, ctx, target);
            break;
        case PAK_PAGE_MENU:
            show_pak_menu(rdram, ctx, target);
            break;
        case PAK_PAGE_LEAVING:
            if (!count_pak_frame(rdram, PAK_LEAVE_FRAMES)) break;
            GLOBAL_B(BOOT_STEP) = BOOT_STEP_PAK_WARNING;
            GLOBAL_W(TITLE_PAK_PAGE) = PAK_PAGE_CHECK;
            break;
        default:
            check_pak(rdram, ctx);
            break;
    }
}

static void setup_logo(uint8_t* rdram, recomp_context* ctx) {
    enum { MUSIC_VOICES = 4, MUSIC_VOICE_COUNT = 2 };
    static const AeroSprite k_first_logo[] = {
        {192, 80, 192, 20, 64, 80, IMAGE_ASCII_LOGO_USA, PALETTE_ASCII_LOGO_USA},
        {112, 33, 112, 33, 104, 103, IMAGE_ASCII_LOGO_JAPAN, PALETTE_ASCII_LOGO_JAPAN},
    };
    static const AeroSprite k_second_logo = {
        248, 72, 248, 8, 36, 82, IMAGE_LOCOMOTIVE_LOGO, PALETTE_LOCOMOTIVE_LOGO};
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    const int32_t logo = GLOBAL_W(LOGO_INDEX);
    if (logo == 0) aero_store_sprite(rdram, LOGO_SPRITES, &k_first_logo[aero_japan != 0]);
    else if (logo == 1) aero_store_sprite(rdram, ADD32(LOGO_SPRITES, LOGO_SPRITE_SIZE), &k_second_logo);
    aero_store_color(rdram, MENU_FADE_COLOR, 0x000000FFu);
    aero_store_rect(rdram, MENU_SCREEN_RECT, (AeroRect){0, 0, 319, 239});
    for (int voice = 0; voice < MUSIC_VOICE_COUNT; ++voice) {
        aero_guest_store_f32(rdram, EFFECT_SLOTS, (MUSIC_VOICES + voice) * VOICE_SIZE + VOICE_PITCH, 1.0f);
    }
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_reset_sequence), ctx->r4, ctx->r5, ctx->r6);
    ctx->r29 = caller_stack;
}

void aero_setup_boot_logo(uint8_t* rdram, recomp_context* ctx) {
    setup_logo(rdram, ctx);
}

static void draw_boot_caption(uint8_t* rdram, recomp_context* ctx, gpr target) {
    static const struct { uint8_t frame; AeroRegional text; } k_letters[] = {
        {9, TEXT_BOOT_LETTER_J},    {10, TEXT_BOOT_LETTER_E},
        {11, TEXT_BOOT_LETTER_T},   {0x29, TEXT_BOOT_LETTER_M},
        {0x2A, TEXT_BOOT_LETTER_O}, {0x2B, TEXT_BOOT_LETTER_R},
        {0x33, TEXT_BOOT_LETTER_N}, {0x34, TEXT_BOOT_LETTER_I},
        {0x35, TEXT_BOOT_LETTER_SECOND_N}, {0x36, TEXT_BOOT_LETTER_G},
    };
    const AeroListFrame list = aero_open_list(rdram, ctx, target, 0);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_text_color), 100, 255, 100, 255);
    ctx->f12.d = 1.0;
    ctx->f14.d = 1.0;
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_set_text_scale), ctx->r4, ctx->r5, ctx->r6);
    for (size_t i = 0; i < sizeof(k_letters) / sizeof(k_letters[0]); ++i) {
        if (GLOBAL_BU(CAPTION_FRAME) != k_letters[i].frame) continue;
        aero_menu_call(rdram, ctx, AERO_ENTRY(aero_set_text_position), CAPTION_X, CAPTION_Y, 0);
        aero_menu_call(rdram, ctx, AERO_ENTRY(aero_draw_text), list.holder, aero_regional(k_letters[i].text),
                       CAPTION_FONT);
    }
    aero_close_list(rdram, ctx, list);
}

void aero_draw_boot_caption(uint8_t* rdram, recomp_context* ctx) {
    draw_boot_caption(rdram, ctx, ctx->r4);
}

static int flash_logo(uint8_t* rdram, recomp_context* ctx, float fade_in, float hold, float fade_out) {
    aero_guest_store_f32(rdram, ctx->r29, STACK_ARGUMENT(4), 1.0f);
    aero_guest_store_f32(rdram, ctx->r29, STACK_ARGUMENT(5), 1.0f);
    return (int32_t)aero_guest_result(rdram, ctx, AERO_ENTRY(aero_flash_color), MENU_FADE_COLOR,
                                      aero_float_to_word(fade_in), aero_float_to_word(hold),
                                      aero_float_to_word(fade_out)) != 0;
}

static void begin_next_logo(uint8_t* rdram, int32_t logo) {
    GLOBAL_B(LOGO_SETUP_PENDING) = 1;
    GLOBAL_B(LOGO_FRAMES) = 0;
    GLOBAL_W(LOGO_INDEX) = logo;
}

static void leave_logos(uint8_t* rdram, recomp_context* ctx, int32_t sequence, int32_t scene) {
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_request_sequence_step), sequence, 0, 0);
    GLOBAL_W(SCENE_REQUESTED) = scene;
}

static void show_logo(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    const int32_t logo = GLOBAL_W(LOGO_INDEX);
    if (logo == 0) {
        aero_menu_call(rdram, ctx, AERO_ENTRY(aero_draw_menu_sprite), holder, LOGO_SPRITES, 0);
        if (flash_logo(rdram, ctx, 1.0f, 2.0f, 0.5f)) begin_next_logo(rdram, 1);
    } else if (logo == 1) {
        aero_menu_call(rdram, ctx, AERO_ENTRY(aero_draw_background), holder, ADD32(LOGO_SPRITES, LOGO_SPRITE_SIZE), 0);
        if (flash_logo(rdram, ctx, 0.5f, 2.0f, 1.0f)) {
            begin_next_logo(rdram, 0);
            leave_logos(rdram, ctx, SEQUENCE_INTRO_DEMO, SCENE_SEQUENCE);
        }
    } else {
        return;
    }
    aero_fill_menu_screen(rdram, ctx, holder);
}

static void skip_logos(uint8_t* rdram, recomp_context* ctx) {
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_stop_music_slot), 0, 0, 0);
    STORE_GLOBAL_F32(FLASH_CLOCK, 0.0f);
    begin_next_logo(rdram, 0);
    leave_logos(rdram, ctx, SEQUENCE_STOPPED, SCENE_TITLE);
}

static void start_logo_music(uint8_t* rdram, recomp_context* ctx) {
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_stop_music_slot), 0, 0, 0);
    const uint32_t index = (uint32_t)MEM_W(INTRO_DEMO_INDEX, ATTRACT_SEQUENCE);
    const gpr track = ELEMENT_ADDRESS_W(ADD32(ATTRACT_SEQUENCE, INTRO_DEMO_TRACKS), index);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_load_course_overlay), POINTEE_W(track), 0, 0);
    GLOBAL_H(MUSIC_VOLUME_LEVEL) = MUSIC_FULL_VOLUME;
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_play_music_slot), MUSIC_LOGOS, 0, 0);
}

static int run_boot_caption(uint8_t* rdram, recomp_context* ctx, AeroListFrame list) {
    const uint8_t frame = GLOBAL_BU(CAPTION_FRAME);
    if (frame == 0 || frame > CAPTION_SAVE_FRAME) return 0;
    if (frame == CAPTION_SAVE_FRAME) {
        GLOBAL_W(SCENE_REQUESTED) = SCENE_SAVE;
        GLOBAL_B(CAPTION_FRAME) = frame + 1;
        ctx->r29 = list.caller_stack;
        return 1;
    }
    draw_boot_caption(rdram, ctx, list.holder);
    aero_close_list(rdram, ctx, list);
    GLOBAL_B(CAPTION_FRAME) = GLOBAL_BU(CAPTION_FRAME) + 1;
    return 1;
}

static void run_logos(uint8_t* rdram, recomp_context* ctx, gpr target) {
    if (GLOBAL_BU(LOGO_SETUP_PENDING) != 0) {
        setup_logo(rdram, ctx);
        GLOBAL_B(LOGO_SETUP_PENDING) = 0;
        GLOBAL_B(LOGOS_SKIPPED) = 0;
    }
    const AeroListFrame list = aero_open_list(rdram, ctx, target, 0);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_read_menu_pads), ctx->r4, ctx->r5, ctx->r6);
    if (GLOBAL_BU(CONTROLLER_MISSING) == 0 && run_boot_caption(rdram, ctx, list)) return;
    if (is_accept_pressed(rdram)) GLOBAL_B(LOGOS_SKIPPED) = 1;
    if (GLOBAL_BU(LOGOS_SKIPPED) != 0) skip_logos(rdram, ctx);
    else show_logo(rdram, ctx, list.holder);
    GLOBAL_B(LOGO_FRAMES) = GLOBAL_BU(LOGO_FRAMES) + 1;
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_keep_menu_direction), ctx->r4, ctx->r5, ctx->r6);
    aero_close_list(rdram, ctx, list);
    if (GLOBAL_W(LOGO_INDEX) == 0 && GLOBAL_BU(LOGO_FRAMES) == LOGO_MUSIC_FRAME) start_logo_music(rdram, ctx);
}

void aero_run_boot_screens(uint8_t* rdram, recomp_context* ctx) {
    const gpr target = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    const uint8_t step = GLOBAL_BU(BOOT_STEP);
    if (step == BOOT_STEP_CONTROLLERS || (aero_japan && step != BOOT_STEP_DONE)) {
        if (find_controllers(rdram, ctx)) run_logos(rdram, ctx, target);
    } else if (!aero_japan && step == BOOT_STEP_PAK_WARNING) {
        draw_pak_warning(rdram, ctx, target);
    } else if (!aero_japan && step == BOOT_STEP_PAK_CHECK) {
        run_pak_check(rdram, ctx, target);
    } else {
        run_logos(rdram, ctx, target);
    }
    ctx->r29 = caller_stack;
}

static void select_idle_sequence(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_request_sequence_step), SEQUENCE_INTRO_DEMO, 0, 0);
    GLOBAL_W(SCENE_REQUESTED) = SCENE_BOOT;
    GLOBAL_B(TITLE_SEQUENCE_NEXT) = 1;
    ctx->r29 = caller_stack;
}

void aero_return_to_logos(uint8_t* rdram, recomp_context* ctx) {
    select_idle_sequence(rdram, ctx);
}

static void draw_menu_arrow(uint8_t* rdram, recomp_context* ctx, gpr target, const ArrowPicture* picture, int lower) {
    const AeroListFrame frame = aero_open_list(rdram, ctx, target, 0);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_begin_palette_tile), frame.holder, 0, 0);
    AeroDisplayList list = {rdram, POINTEE_W(frame.holder)};
    aero_gfx_palette(&list, (uint32_t)aero_regional(picture->palette));
    aero_gfx_texture(&list, &(AeroTexture){TEXTURE_PALETTE, 4, (uint32_t)aero_regional(picture->pixels),
                                           TEXTURE_CLAMPED, ARROW_WIDTH, 0, 0, ARROW_WIDTH - 1, ARROW_HEIGHT - 1});
    const int32_t top = lower ? ARROW_LOWER_TOP : ARROW_UPPER_TOP;
    aero_gfx_texture_rectangle(&list, ARROW_LEFT, top, ARROW_LEFT + ARROW_WIDTH, top + ARROW_HEIGHT,
                               lower ? (ARROW_HEIGHT - 1) * 32 : 0, lower ? 0x0400FC00u : STEP_ONE_TEXEL);
    aero_gfx_pipe_sync(&list);
    POINTEE_W(frame.holder) = (int32_t)list.cursor;
    aero_close_list(rdram, ctx, frame);
}

void aero_draw_resting_arrow(uint8_t* rdram, recomp_context* ctx) {
    draw_menu_arrow(rdram, ctx, ctx->r4, &k_arrow_resting, (uint8_t)ctx->r5 != 0);
}

static const ArrowPicture* arrow_picture(int32_t frame) {
    switch (frame) {
        case 0:
        case 3:
            return &k_arrow_moving;
        case 1:
        case 2:
            return &k_arrow_extended;
        case 4:
            return &k_arrow_resting;
        default:
            return &k_arrow_missing;
    }
}

static int32_t step_menu_arrow(uint8_t* rdram, recomp_context* ctx, gpr target, int lower) {
    const gpr counter = lower ? LOWER_ARROW_FRAME : UPPER_ARROW_FRAME;
    const int32_t direction = lower ? 1 : -1;
    draw_menu_arrow(rdram, ctx, target, arrow_picture(POINTEE_B(counter) * direction), lower);
    POINTEE_B(counter) = POINTEE_BU(counter) + direction;
    if (POINTEE_B(counter) * direction == ARROW_REST_FRAME) POINTEE_B(counter) = 0;
    return POINTEE_B(counter);
}

void aero_step_upper_arrow(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = (gpr)(int64_t)step_menu_arrow(rdram, ctx, ctx->r4, 0);
}

void aero_step_lower_arrow(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = (gpr)(int64_t)step_menu_arrow(rdram, ctx, ctx->r4, 1);
}

static void setup_title(uint8_t* rdram, recomp_context* ctx) {
    static const AeroSprite k_background = {
        320, 224, 64, 32, 0, 8, IMAGE_TITLE_BACKGROUND, PALETTE_TITLE_BACKGROUND};
    static const AeroSprite k_lower = {
        144, 29, 72, 29, 30, 190, IMAGE_MODE_SELECT_FRAME, PALETTE_MODE_SELECT_FRAME};
    static const AeroSprite k_copyright[] = {
        {208, 16, 208, 16, 56, 173, IMAGE_TITLE_COPYRIGHT_COVER_USA, PALETTE_TITLE_COPYRIGHT_COVER_USA},
        {144, 5, 144, 5, 72, 192, IMAGE_TITLE_COPYRIGHT_COVER_JAPAN, PALETTE_TITLE_COPYRIGHT_COVER_JAPAN},
    };
    enum { MUSIC_VOICE = 4 };
    const gpr setup = RACE_SETUP;
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    aero_store_sprite(rdram, TITLE_BACKGROUND, &k_background);
    aero_store_sprite(rdram, TITLE_LOWER_SPRITE, &k_lower);
    aero_store_sprite(rdram, TITLE_COPYRIGHT_SPRITE, &k_copyright[aero_japan != 0]);
    aero_store_color(rdram, MENU_FADE_COLOR, 0x000000FFu);
    aero_store_color(rdram, MENU_BLINK_COLOR, 0xFF000046u);
    aero_store_rect(rdram, MENU_SCREEN_RECT, (AeroRect){0, 0, 319, 239});
    aero_store_rect(rdram, MENU_BLINK_RECT, (AeroRect){70, 201, 163, 211});
    GLOBAL_H(MUSIC_VOLUME_LEVEL) = MUSIC_FULL_VOLUME;
    MEM_H(MUSIC_VOICE * VOICE_SIZE + VOICE_VOLUME, EFFECT_SLOTS) = MUSIC_FULL_VOLUME;
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_play_music_slot), MUSIC_LOGOS, 0, 0);
    MEM_B(SETUP_SECOND_CRAFT, setup) = CRAFT_INTERCEPTOR;
    MEM_B(SETUP_PAINT, setup) = 0;
    MEM_B(SETUP_SECOND_PAINT, setup) = 1;
    MEM_B(SETUP_COURSE, setup) = COURSE_CANYON_RUSH;
    MEM_B(SETUP_ENDLESS_LAPS, setup) = 0;
    MEM_B(SETUP_CRAFT, setup) = CRAFT_INTERCEPTOR;
    GLOBAL_B(FREE_LAPS_CHOSEN) = 0;
    ctx->r29 = caller_stack;
}

void aero_setup_title(uint8_t* rdram, recomp_context* ctx) {
    setup_title(rdram, ctx);
}

static void select_mode_picture(uint8_t* rdram) {
    static const struct { AeroRegional pixels, palette; } k_modes[MENU_MODE_COUNT] = {
        {IMAGE_MODE_GRAND_PRIX, PALETTE_MODE_GRAND_PRIX},
        {IMAGE_MODE_SINGLE_MATCH, PALETTE_MODE_SINGLE_MATCH},
        {IMAGE_MODE_TIME_ATTACK, PALETTE_MODE_TIME_ATTACK},
        {IMAGE_MODE_VERSUS, PALETTE_MODE_VERSUS},
        {IMAGE_MODE_OPTION, PALETTE_MODE_OPTION},
        {IMAGE_MODE_RECORD_VIEW, PALETTE_MODE_RECORD_VIEW},
    };
    const uint32_t mode = (uint32_t)GLOBAL_W(MENU_MODE);
    if (mode >= MENU_MODE_COUNT) return;
    aero_store_sprite(rdram, TITLE_MODE_SPRITE,
                      &(AeroSprite){112, 15, 112, 15, 54, 196, k_modes[mode].pixels, k_modes[mode].palette});
}

void aero_select_mode_picture(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    select_mode_picture(rdram);
}

static void check_unlock_buttons(uint8_t* rdram, recomp_context* ctx) {
    static const uint32_t k_held[] = {CHEAT_HELD_Z, CHEAT_HELD_L, CHEAT_HELD_R};
    static const uint32_t k_pressed[] = {CHEAT_PRESSED_UP, CHEAT_PRESSED_C_DOWN};
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    int complete = 1;
    for (int i = 0; complete && i < 3; ++i) {
        complete = (aero_menu_query(rdram, ctx, AERO_ENTRY(aero_pad_held), 1, 0, 0) & k_held[i]) != 0;
    }
    for (int i = 0; complete && i < 2; ++i) {
        complete = (aero_menu_query(rdram, ctx, AERO_ENTRY(aero_pad_pressed), 1, 0, 0) & k_pressed[i]) != 0;
    }
    if (complete) GLOBAL_B(MENU_UNLOCK_ALL) = 1;
    ctx->r29 = caller_stack;
}

void aero_check_unlock_buttons(uint8_t* rdram, recomp_context* ctx) {
    check_unlock_buttons(rdram, ctx);
}

static void move_mode_selection(uint8_t* rdram, recomp_context* ctx) {
    const int32_t direction = GLOBAL_B(MENU_DIRECTION);
    if (GLOBAL_BU(TITLE_ACTIVE) == 0 || GLOBAL_B(MENU_LAST_DIRECTION) == direction) return;
    if (direction != DIRECTION_UP && direction != DIRECTION_DOWN) return;
    const int32_t step = direction / 2;
    int32_t mode = (int8_t)(GLOBAL_B(SELECTED_MODE) + step);
    if (mode < 0) mode = k_mode_count - 1;
    else if (mode >= k_mode_count) mode = 0;
    GLOBAL_B(SELECTED_MODE) = (int8_t)mode;
    GLOBAL_W(MENU_MODE) = mode;
    GLOBAL_B(ARROW_MOTION) = (int8_t)step;
    POINTEE_B(step < 0 ? LOWER_ARROW_FRAME : UPPER_ARROW_FRAME) = 0;
    aero_play_menu_sound(rdram, ctx, SOUND_MOVE);
}

static void draw_mode_arrows(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    const int32_t motion = GLOBAL_B(ARROW_MOTION);
    if (motion > 0) {
        draw_menu_arrow(rdram, ctx, holder, &k_arrow_resting, 0);
        GLOBAL_B(ARROW_MOTION) = (int8_t)step_menu_arrow(rdram, ctx, holder, 1);
    } else if (motion < 0) {
        GLOBAL_B(ARROW_MOTION) = (int8_t)step_menu_arrow(rdram, ctx, holder, 0);
        draw_menu_arrow(rdram, ctx, holder, &k_arrow_resting, 1);
    } else {
        draw_menu_arrow(rdram, ctx, holder, &k_arrow_resting, 0);
        draw_menu_arrow(rdram, ctx, holder, &k_arrow_resting, 1);
    }
}

static int tint_selected_mode(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    if (aero_japan) return 1;
    const int available = GLOBAL_W(MENU_MODE) != MENU_MODE_VERSUS || count_players(rdram, ctx) == TWO_PLAYERS;
    set_prim_color(rdram, holder, available ? 0xFFFFFFFFu : 0x7F7F7FFFu);
    return available;
}

static void accept_selected_mode(uint8_t* rdram, recomp_context* ctx) {
    if (!is_accept_pressed(rdram)) return;
    if (GLOBAL_BU(TITLE_ACTIVE) != 0) aero_play_menu_sound(rdram, ctx, SOUND_ACCEPT);
    GLOBAL_B(TITLE_ACTIVE) = 0;
}

static void show_mode_menu(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_draw_menu_sprite), holder, TITLE_COPYRIGHT_SPRITE, 0);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_draw_menu_sprite), holder, TITLE_LOWER_SPRITE, 0);
    move_mode_selection(rdram, ctx);
    draw_mode_arrows(rdram, ctx, holder);
    select_mode_picture(rdram);
    if (aero_japan) {
        aero_menu_call(rdram, ctx, AERO_ENTRY(aero_draw_blended_sprite), holder, TITLE_MODE_SPRITE, 0);
        accept_selected_mode(rdram, ctx);
        return;
    }
    if (tint_selected_mode(rdram, ctx, holder)) accept_selected_mode(rdram, ctx);
    aero_menu_call(rdram, ctx, AERO_ENTRY_US(aero_draw_tinted_sprite), holder, TITLE_MODE_SPRITE, 0);
}

static void show_start_prompt(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_blink_rect), holder, MENU_BLINK_COLOR, MENU_BLINK_RECT);
    if (is_accept_pressed(rdram)) {
        if (GLOBAL_BU(TITLE_MENU_SHOWN) == 0) aero_play_menu_sound(rdram, ctx, SOUND_ACCEPT);
        GLOBAL_B(TITLE_MENU_SHOWN) = 1;
    }
    if (count_players(rdram, ctx) == TWO_PLAYERS && GLOBAL_BU(MENU_UNLOCK_ALL) == 0) check_unlock_buttons(rdram, ctx);
}

static void leave_idle_title(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    const int32_t frames = GLOBAL_W(TITLE_IDLE_FRAMES);
    if (frames < k_idle_fade_frame) return;
    if (frames < k_idle_leave_frame) {
        if (GLOBAL_BU(TITLE_MUSIC_FADED) == 0) {
            GLOBAL_B(TITLE_MUSIC_FADED) = (int8_t)aero_fade_music_out(rdram, ctx, 0.9f);
        }
    } else {
        GLOBAL_B(TITLE_SETUP_PENDING) = 1;
        if (GLOBAL_BU(TITLE_SEQUENCE_NEXT) != 0) {
            leave_logos(rdram, ctx, SEQUENCE_SHOWCASE, SCENE_SEQUENCE);
            GLOBAL_B(TITLE_SEQUENCE_NEXT) = 0;
        } else {
            select_idle_sequence(rdram, ctx);
        }
    }
    if (aero_menu_query(rdram, ctx, AERO_ENTRY(aero_fade_color), MENU_FADE_COLOR, SECONDS_ONE, 0) != 0) {
        GLOBAL_B(TITLE_MUSIC_FADED) = 0;
    }
    aero_fill_menu_screen(rdram, ctx, holder);
}

static void leave_for_main_menu(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    if (GLOBAL_BU(TITLE_MUSIC_FADED) == 0) {
        GLOBAL_B(TITLE_MUSIC_FADED) = (int8_t)aero_fade_music_out(rdram, ctx, 0.1f);
    }
    const int faded = aero_menu_fade(rdram, ctx, SECONDS_FIFTH, 0);
    GLOBAL_B(TITLE_ACTIVE) = (int8_t)faded;
    if (faded) {
        GLOBAL_B(TITLE_SETUP_PENDING) = 1;
        GLOBAL_B(TITLE_MUSIC_FADED) = 0;
        GLOBAL_B(TITLE_FADED_IN) = 0;
        GLOBAL_W(SCENE_REQUESTED) = SCENE_MAIN_MENU;
    }
    aero_fill_menu_screen(rdram, ctx, holder);
}

void aero_run_title_screen(uint8_t* rdram, recomp_context* ctx) {
    const gpr target = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    if (GLOBAL_BU(TITLE_SETUP_PENDING) != 0) {
        setup_title(rdram, ctx);
        GLOBAL_B(TITLE_SETUP_PENDING) = 0;
        GLOBAL_W(TITLE_IDLE_FRAMES) = 0;
    }
    const AeroListFrame list = aero_open_list(rdram, ctx, target, 0);
    if (GLOBAL_W(TITLE_IDLE_FRAMES) <= k_idle_fade_frame) {
        aero_menu_call(rdram, ctx, AERO_ENTRY(aero_read_menu_pads), ctx->r4, ctx->r5, ctx->r6);
    }
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_draw_background), list.holder, TITLE_BACKGROUND, 0);
    if (GLOBAL_BU(TITLE_MENU_SHOWN) != 0) show_mode_menu(rdram, ctx, list.holder);
    else show_start_prompt(rdram, ctx, list.holder);

    if (is_accept_pressed(rdram) || GLOBAL_B(MENU_DIRECTION) != 0) GLOBAL_W(TITLE_IDLE_FRAMES) = 0;
    leave_idle_title(rdram, ctx, list.holder);
    GLOBAL_W(TITLE_IDLE_FRAMES) = (int32_t)((uint32_t)GLOBAL_W(TITLE_IDLE_FRAMES) + 1);
    if (GLOBAL_BU(TITLE_FADED_IN) == 0) {
        GLOBAL_B(TITLE_FADED_IN) = (int8_t)aero_menu_fade(rdram, ctx, SECONDS_FIFTH, 1);
        aero_fill_menu_screen(rdram, ctx, list.holder);
    }
    if (GLOBAL_BU(TITLE_ACTIVE) == 0) leave_for_main_menu(rdram, ctx, list.holder);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_keep_menu_direction), ctx->r4, ctx->r5, ctx->r6);
    aero_close_list(rdram, ctx, list);
    ctx->r29 = caller_stack;
}

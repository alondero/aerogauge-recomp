#include "aero_guest_math.h"
#include "aero_menu_sprite.h"

#define USA_ONLY(address) ((gpr)(int32_t)(address))

#define PAK_WARNING_LINES        USA_ONLY(0x8008EA60u)
#define PAK_PAGE                 USA_ONLY(0x8008EA94u)
#define PAK_STATUS               USA_ONLY(0x8008EA98u)
#define PAK_FRAMES               USA_ONLY(0x8008EA9Cu)
#define DRAW_WARNING_LINE        0x80019D0Cu
#define CHECK_CONTROLLER_PAK     0x80026384u
#define DRAW_PAK_MENU            0x80055DE8u
#define DRAW_PAK_MESSAGE         0x800564B0u
#define DRAW_TINTED_SPRITE       0x800546A4u

#define LOGO_INDEX               AERO_GUEST(0x8008EA78u, 0x8008C9E0u)
#define BOOT_STEP                AERO_GUEST(0x8008EA7Cu, 0x8008C9E4u)
#define CONTROLLER_MISSING       AERO_GUEST(0x8008EA80u, 0x8008C9E8u)
#define CAPTION_FRAME            AERO_GUEST(0x8008EA84u, 0x8008C9ECu)
#define LOGO_SETUP_PENDING       AERO_GUEST(0x8008EA88u, 0x8008C9F0u)
#define LOGOS_SKIPPED            AERO_GUEST(0x8008EA8Cu, 0x8008C9F4u)
#define LOGO_FRAMES              AERO_GUEST(0x8008EA90u, 0x8008C9F8u)
#define TITLE_MENU_SHOWN         AERO_GUEST(0x8008EAA0u, 0x8008CA00u)
#define UPPER_ARROW_FRAME        AERO_GUEST(0x8008EAA4u, 0x8008CA04u)
#define LOWER_ARROW_FRAME        AERO_GUEST(0x8008EAA8u, 0x8008CA08u)
#define TITLE_IDLE_FRAMES        AERO_GUEST(0x8008EAACu, 0x8008CA0Cu)
#define TITLE_SEQUENCE_NEXT      AERO_GUEST(0x8008EAB0u, 0x8008CA10u)
#define TITLE_SETUP_PENDING      AERO_GUEST(0x8008EAB4u, 0x8008CA14u)
#define TITLE_FADED_IN           AERO_GUEST(0x8008EAB8u, 0x8008CA18u)
#define TITLE_ACTIVE             AERO_GUEST(0x8008EABCu, 0x8008CA1Cu)
#define TITLE_MUSIC_FADED        AERO_GUEST(0x8008EAC0u, 0x8008CA20u)
#define ARROW_MOTION             AERO_GUEST(0x8008EAC4u, 0x8008CA24u)
#define GAME_MODE                AERO_GUEST(0x8008F290u, 0x8008D1F0u)
#define FLASH_FRAME              AERO_GUEST(0x8008F298u, 0x8008D1F8u)
#define EXTRAS_UNLOCKED          AERO_GUEST(0x8008F29Cu, 0x8008D1FCu)
#define SCENE_REQUESTED          AERO_GUEST(0x8013FF84u, 0x8013D004u)
#define RACE_SETUP               AERO_GUEST(0x8013FF90u, 0x8013D010u)
#define LOGO_SPRITES             AERO_GUEST(0x8019E050u, 0x8019B050u)
#define SELECTED_MODE            AERO_GUEST(0x8019E080u, 0x8019B080u)
#define TITLE_BACKGROUND         AERO_GUEST(0x8019E088u, 0x8019B088u)
#define TITLE_LOWER_SPRITE       AERO_GUEST(0x8019E0A0u, 0x8019B0A0u)
#define TITLE_MODE_SPRITE        AERO_GUEST(0x8019E0B8u, 0x8019B0B8u)
#define TITLE_COPYRIGHT_SPRITE   AERO_GUEST(0x8019E0D0u, 0x8019B0D0u)
#define COURSE_PAGE              AERO_GUEST(0x8019E7E0u, 0x8019B7E0u)
#define MUSIC_BANK               AERO_GUEST(0x80082150u, 0x80081EC0u)
#define CAPTION_FONT             AERO_GUEST(0x8008BC38u, 0x8008B7D8u)

#define RESET_SEQUENCE           AERO_ADDR(0x8000CDB0u, 0x8000D4B8u)
#define LOAD_MUSIC_BANK          AERO_ADDR(0x80015E04u, 0x80016778u)
#define SET_TEXT_POSITION        AERO_ADDR(0x8001F6B4u, 0x8001FF64u)
#define SET_TEXT_SCALE           AERO_ADDR(0x8001F700u, 0x8001FFB0u)
#define SET_TEXT_COLOR           AERO_ADDR(0x8001F75Cu, 0x80020014u)
#define DRAW_TEXT                AERO_ADDR(0x8001F790u, 0x80020048u)
#define LOAD_SCENE_OVERLAY       AERO_ADDR(0x80015D70u, 0x800166E4u)
#define PRESENT_PLAYERS          AERO_ADDR(0x80009488u, 0x80009A0Cu)
#define PAD_HELD                 AERO_ADDR(0x80009438u, 0x800099B4u)
#define PAD_PRESSED              AERO_ADDR(0x80009460u, 0x800099E0u)

enum {
    BOOT_STEP_DONE = 0,
    BOOT_STEP_CONTROLLERS = 1,
    BOOT_STEP_PAK_WARNING = 2,
    BOOT_STEP_PAK_CHECK = 3,

    PAK_PAGE_CHECK = 0,
    PAK_PAGE_MESSAGE = 1,
    PAK_PAGE_MENU = 2,
    PAK_PAGE_LEAVING = 3,
    PAK_READY = 0,
    PAK_PAGES_FULL = 0x15,
    PAK_NOTES_FULL = 0x1B,
    PAK_MENU_KIND = 9,
    PAK_WARNING_LAST_FRAME = 0x1F,
    PAK_MESSAGE_FRAMES = 60,
    PAK_LEAVE_FRAMES = 30,

    SOUND_CANCEL = 0x26,
    SOUND_CONTROLLER_FOUND = 0x24,
    SOUND_CONTROLLER_MISSING = 0x25,

    SEQUENCE_LOGOS_SKIPPED = 0,
    SEQUENCE_LOGOS_WATCHED = 1,
    SEQUENCE_TITLE_IDLE = 2,
    SEQUENCE_CONTROLLER_MISSING = 3,

    CAPTION_SAVE_FRAME = 0x53,
    CAPTION_X = 0xAC,
    CAPTION_Y = 0xC9,
    LOGO_MUSIC_FRAME = 0x2C,
    LOGO_MUSIC_BANKS = 0x80082154,

    MODE_COUNT = 6,
    MODE_VERSUS = 3,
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

    SECONDS_FIFTH = 0x3E4CCCCD,
    SECONDS_ONE = 0x3F800000,
};

static const int32_t k_idle_fade_frame = 200;
static const int32_t k_idle_leave_frame = 230;
static const int32_t k_mode_count = MODE_COUNT;

typedef struct { AeroRegional pixels, palette; } ArrowPicture;

static const ArrowPicture k_arrow_resting = {{0x80385670u, 0x8037D920u}, {0x803856B8u, 0x8037D968u}};
static const ArrowPicture k_arrow_moving = {{0x803856D0u, 0x8037D980u}, {0x80385718u, 0x8037D9C8u}};
static const ArrowPicture k_arrow_extended = {{0x80385730u, 0x8037D9E0u}, {0x80385778u, 0x8037DA28u}};
static const ArrowPicture k_arrow_missing = {{0, 0}, {0, 0}};

static void set_prim_color(uint8_t* rdram, gpr holder, uint32_t color) {
    aero_guest_emit(rdram, holder, 0xFA000000u, color);
}

static int is_accept_pressed(uint8_t* rdram) {
    return (MEM_HU(0, MENU_PRESSED) & (MENU_BUTTON_START | MENU_BUTTON_A | MENU_BUTTON_Z)) != 0;
}

static uint32_t count_players(uint8_t* rdram, recomp_context* ctx) {
    return (uint32_t)aero_menu_query(rdram, ctx, PRESENT_PLAYERS, ctx->r4, ctx->r5, ctx->r6);
}

static int find_controllers(uint8_t* rdram, recomp_context* ctx) {
    MEM_B(0, BOOT_STEP) = BOOT_STEP_DONE;
    if (count_players(rdram, ctx) != 0) {
        MEM_B(0, CAPTION_FRAME) = 1;
        aero_play_menu_sound(rdram, ctx, SOUND_CONTROLLER_FOUND);
        return 1;
    }
    MEM_B(0, CONTROLLER_MISSING) = 1;
    aero_play_menu_sound(rdram, ctx, SOUND_CONTROLLER_MISSING);
    aero_menu_call(rdram, ctx, SELECT_SEQUENCE, SEQUENCE_CONTROLLER_MISSING, 0, 0);
    MEM_W(0, SCENE_REQUESTED) = SCENE_SEQUENCE;
    return 0;
}

static void draw_pak_warning(uint8_t* rdram, recomp_context* ctx, gpr target) {
    enum { LEFT = 0x38, TOP = 0x64, LINE_HEIGHT = 0x20, LINE_SIZE = 12 };
    const AeroListFrame list = aero_open_list(rdram, ctx, target, 0);
    set_prim_color(rdram, list.holder, 0xFFFFFFFFu);
    for (int line = 0; line < 2; ++line) {
        MEM_W(0x10, ctx->r29) = 0;
        aero_guest_call(rdram, ctx, DRAW_WARNING_LINE, list.holder, LEFT, TOP + line * LINE_HEIGHT,
                        ADD32(PAK_WARNING_LINES, line * LINE_SIZE));
    }
    const uint8_t frame = MEM_BU(0, LOGO_FRAMES) + 1;
    MEM_B(0, LOGO_FRAMES) = frame;
    if (frame >= PAK_WARNING_LAST_FRAME) {
        MEM_B(0, BOOT_STEP) = BOOT_STEP_CONTROLLERS;
        MEM_B(0, LOGO_FRAMES) = 0;
    }
    aero_close_list(rdram, ctx, list);
}

static void check_pak(uint8_t* rdram, recomp_context* ctx) {
    const int32_t status = (int32_t)aero_menu_query(rdram, ctx, CHECK_CONTROLLER_PAK, 0, 0, 0);
    MEM_W(0, PAK_STATUS) = status;
    if (status == PAK_READY) MEM_B(0, BOOT_STEP) = BOOT_STEP_PAK_WARNING;
    else if (status == PAK_PAGES_FULL || status == PAK_NOTES_FULL) MEM_W(0, PAK_PAGE) = PAK_PAGE_MESSAGE;
}

static int count_pak_frame(uint8_t* rdram, int32_t limit) {
    const int32_t frames = (int32_t)((uint32_t)MEM_W(0, PAK_FRAMES) + 1);
    MEM_W(0, PAK_FRAMES) = frames;
    if (frames < limit) return 0;
    MEM_W(0, PAK_FRAMES) = 0;
    return 1;
}

static void show_pak_message(uint8_t* rdram, recomp_context* ctx, gpr target) {
    const AeroListFrame list = aero_open_list(rdram, ctx, target, 0);
    set_prim_color(rdram, list.holder, 0xFFFFFFFFu);
    aero_menu_call(rdram, ctx, DRAW_PAK_MESSAGE, list.holder, MEM_BU(3, PAK_STATUS), 0);
    aero_close_list(rdram, ctx, list);
    if (count_pak_frame(rdram, PAK_MESSAGE_FRAMES)) MEM_W(0, PAK_PAGE) = PAK_PAGE_MENU;
}

static void show_pak_menu(uint8_t* rdram, recomp_context* ctx, gpr target) {
    const AeroListFrame list = aero_open_list(rdram, ctx, target, 0);
    set_prim_color(rdram, list.holder, 0xFFFFFFFFu);
    aero_menu_call(rdram, ctx, DRAW_PAK_MENU, list.holder, PAK_MENU_KIND, 0);
    aero_close_list(rdram, ctx, list);
    const uint32_t pressed = (uint32_t)aero_menu_query(rdram, ctx, PAD_PRESSED, 0, 0, 0);
    if ((pressed & MENU_BUTTON_A) != 0) {
        MEM_W(0, SCENE_REQUESTED) = SCENE_PAK_MENU;
        MEM_W(0, PAK_PAGE) = PAK_PAGE_CHECK;
        aero_play_menu_sound(rdram, ctx, SOUND_ACCEPT);
    } else if ((pressed & MENU_BUTTON_B) != 0) {
        MEM_W(0, PAK_PAGE) = PAK_PAGE_LEAVING;
        aero_play_menu_sound(rdram, ctx, SOUND_CANCEL);
    }
}

static void run_pak_check(uint8_t* rdram, recomp_context* ctx, gpr target) {
    aero_menu_call(rdram, ctx, LOAD_SCENE_OVERLAY, ctx->r4, ctx->r5, ctx->r6);
    switch (MEM_W(0, PAK_PAGE)) {
        case PAK_PAGE_MESSAGE:
            show_pak_message(rdram, ctx, target);
            break;
        case PAK_PAGE_MENU:
            show_pak_menu(rdram, ctx, target);
            break;
        case PAK_PAGE_LEAVING:
            if (!count_pak_frame(rdram, PAK_LEAVE_FRAMES)) break;
            MEM_B(0, BOOT_STEP) = BOOT_STEP_PAK_WARNING;
            MEM_W(0, PAK_PAGE) = PAK_PAGE_CHECK;
            break;
        default:
            check_pak(rdram, ctx);
            break;
    }
}

static void setup_logo(uint8_t* rdram, recomp_context* ctx) {
    enum { MUSIC_VOICES = 4, MUSIC_VOICE_COUNT = 2 };
    static const AeroSprite k_first_logo[] = {
        {192, 80, 192, 20, 64, 80, {0x0100A288u, 0}, {0x0100C090u, 0}},
        {112, 33, 112, 33, 104, 103, {0, 0x0100A288u}, {0, 0x0100A9C8u}},
    };
    static const AeroSprite k_second_logo = {
        248, 72, 248, 8, 36, 82, {0x0100C0B8u, 0x0100A9F0u}, {0x01010680u, 0x0100EFB8u}};
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    const int32_t logo = MEM_W(0, LOGO_INDEX);
    if (logo == 0) aero_store_sprite(rdram, LOGO_SPRITES, &k_first_logo[aero_japan != 0]);
    else if (logo == 1) aero_store_sprite(rdram, ADD32(LOGO_SPRITES, 0x18), &k_second_logo);
    aero_store_color(rdram, MENU_FADE_COLOR, 0x000000FFu);
    aero_store_rect(rdram, MENU_SCREEN_RECT, (AeroRect){0, 0, 319, 239});
    for (int voice = 0; voice < MUSIC_VOICE_COUNT; ++voice) {
        aero_guest_store_f32(rdram, SOUND_VOICES, (MUSIC_VOICES + voice) * VOICE_SIZE + VOICE_PITCH, 1.0f);
    }
    aero_menu_call(rdram, ctx, RESET_SEQUENCE, ctx->r4, ctx->r5, ctx->r6);
    ctx->r29 = caller_stack;
}

void aero_setup_boot_logo(uint8_t* rdram, recomp_context* ctx) {
    setup_logo(rdram, ctx);
}

static void draw_boot_caption(uint8_t* rdram, recomp_context* ctx, gpr target) {
    static const struct { uint8_t frame; AeroRegional text; } k_letters[] = {
        {9, {0x80097250u, 0x80094B30u}},    {10, {0x80097254u, 0x80094B34u}},
        {11, {0x80097258u, 0x80094B38u}},   {0x29, {0x8009725Cu, 0x80094B3Cu}},
        {0x2A, {0x80097264u, 0x80094B44u}}, {0x2B, {0x8009726Cu, 0x80094B4Cu}},
        {0x33, {0x80097274u, 0x80094B54u}}, {0x34, {0x8009727Cu, 0x80094B5Cu}},
        {0x35, {0x80097288u, 0x80094B68u}}, {0x36, {0x80097294u, 0x80094B74u}},
    };
    const AeroListFrame list = aero_open_list(rdram, ctx, target, 0);
    aero_guest_call(rdram, ctx, SET_TEXT_COLOR, 100, 255, 100, 255);
    ctx->f12.d = 1.0;
    ctx->f14.d = 1.0;
    aero_menu_call(rdram, ctx, SET_TEXT_SCALE, ctx->r4, ctx->r5, ctx->r6);
    for (size_t i = 0; i < sizeof(k_letters) / sizeof(k_letters[0]); ++i) {
        if (MEM_BU(0, CAPTION_FRAME) != k_letters[i].frame) continue;
        aero_menu_call(rdram, ctx, SET_TEXT_POSITION, CAPTION_X, CAPTION_Y, 0);
        aero_menu_call(rdram, ctx, DRAW_TEXT, list.holder, aero_regional(k_letters[i].text), CAPTION_FONT);
    }
    aero_close_list(rdram, ctx, list);
}

void aero_draw_boot_caption(uint8_t* rdram, recomp_context* ctx) {
    draw_boot_caption(rdram, ctx, ctx->r4);
}

static int flash_logo(uint8_t* rdram, recomp_context* ctx, float fade_in, float hold, float fade_out) {
    aero_guest_store_f32(rdram, ctx->r29, 0x10, 1.0f);
    aero_guest_store_f32(rdram, ctx->r29, 0x14, 1.0f);
    return (int32_t)aero_guest_result(rdram, ctx, FLASH_COLOR, MENU_FADE_COLOR, aero_float_to_word(fade_in),
                                      aero_float_to_word(hold), aero_float_to_word(fade_out)) != 0;
}

static void begin_next_logo(uint8_t* rdram, int32_t logo) {
    MEM_B(0, LOGO_SETUP_PENDING) = 1;
    MEM_B(0, LOGO_FRAMES) = 0;
    MEM_W(0, LOGO_INDEX) = logo;
}

static void leave_logos(uint8_t* rdram, recomp_context* ctx, int32_t sequence, int32_t scene) {
    aero_menu_call(rdram, ctx, SELECT_SEQUENCE, sequence, 0, 0);
    MEM_W(0, SCENE_REQUESTED) = scene;
}

static void show_logo(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    const int32_t logo = MEM_W(0, LOGO_INDEX);
    if (logo == 0) {
        aero_menu_call(rdram, ctx, DRAW_SPRITE, holder, LOGO_SPRITES, 0);
        if (flash_logo(rdram, ctx, 1.0f, 2.0f, 0.5f)) begin_next_logo(rdram, 1);
    } else if (logo == 1) {
        aero_menu_call(rdram, ctx, DRAW_BACKGROUND, holder, ADD32(LOGO_SPRITES, 0x18), 0);
        if (flash_logo(rdram, ctx, 0.5f, 2.0f, 1.0f)) {
            begin_next_logo(rdram, 0);
            leave_logos(rdram, ctx, SEQUENCE_LOGOS_WATCHED, SCENE_SEQUENCE);
        }
    } else {
        return;
    }
    aero_fill_menu_screen(rdram, ctx, holder);
}

static void skip_logos(uint8_t* rdram, recomp_context* ctx) {
    aero_menu_call(rdram, ctx, STOP_MUSIC, 0, 0, 0);
    aero_guest_store_f32(rdram, FLASH_FRAME, 0, 0.0f);
    begin_next_logo(rdram, 0);
    leave_logos(rdram, ctx, SEQUENCE_LOGOS_SKIPPED, SCENE_TITLE);
}

static void start_logo_music(uint8_t* rdram, recomp_context* ctx) {
    aero_menu_call(rdram, ctx, STOP_MUSIC, 0, 0, 0);
    const gpr bank = ADD32(MUSIC_BANK, 4 + (uint32_t)MEM_W(0, MUSIC_BANK) * 4);
    aero_menu_call(rdram, ctx, LOAD_MUSIC_BANK, MEM_W(0, bank), 0, 0);
    MEM_H(0, MUSIC_VOLUME_LEVEL) = MUSIC_FULL_VOLUME;
    aero_menu_call(rdram, ctx, START_MUSIC, MUSIC_LOGOS, 0, 0);
}

static int run_boot_caption(uint8_t* rdram, recomp_context* ctx, AeroListFrame list) {
    const uint8_t frame = MEM_BU(0, CAPTION_FRAME);
    if (frame == 0 || frame > CAPTION_SAVE_FRAME) return 0;
    if (frame == CAPTION_SAVE_FRAME) {
        MEM_W(0, SCENE_REQUESTED) = SCENE_SAVE;
        MEM_B(0, CAPTION_FRAME) = frame + 1;
        ctx->r29 = list.caller_stack;
        return 1;
    }
    draw_boot_caption(rdram, ctx, list.holder);
    aero_close_list(rdram, ctx, list);
    MEM_B(0, CAPTION_FRAME) = MEM_BU(0, CAPTION_FRAME) + 1;
    return 1;
}

static void run_logos(uint8_t* rdram, recomp_context* ctx, gpr target) {
    if (MEM_BU(0, LOGO_SETUP_PENDING) != 0) {
        setup_logo(rdram, ctx);
        MEM_B(0, LOGO_SETUP_PENDING) = 0;
        MEM_B(0, LOGOS_SKIPPED) = 0;
    }
    const AeroListFrame list = aero_open_list(rdram, ctx, target, 0);
    aero_menu_call(rdram, ctx, READ_MENU_PADS, ctx->r4, ctx->r5, ctx->r6);
    if (MEM_BU(0, CONTROLLER_MISSING) == 0 && run_boot_caption(rdram, ctx, list)) return;
    if (is_accept_pressed(rdram)) MEM_B(0, LOGOS_SKIPPED) = 1;
    if (MEM_BU(0, LOGOS_SKIPPED) != 0) skip_logos(rdram, ctx);
    else show_logo(rdram, ctx, list.holder);
    MEM_B(0, LOGO_FRAMES) = MEM_BU(0, LOGO_FRAMES) + 1;
    aero_menu_call(rdram, ctx, KEEP_MENU_DIRECTION, ctx->r4, ctx->r5, ctx->r6);
    aero_close_list(rdram, ctx, list);
    if (MEM_W(0, LOGO_INDEX) == 0 && MEM_BU(0, LOGO_FRAMES) == LOGO_MUSIC_FRAME) start_logo_music(rdram, ctx);
}

void aero_run_boot_screens(uint8_t* rdram, recomp_context* ctx) {
    const gpr target = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    const uint8_t step = MEM_BU(0, BOOT_STEP);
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
    aero_menu_call(rdram, ctx, SELECT_SEQUENCE, SEQUENCE_LOGOS_WATCHED, 0, 0);
    MEM_W(0, SCENE_REQUESTED) = 0;
    MEM_B(0, TITLE_SEQUENCE_NEXT) = 1;
    ctx->r29 = caller_stack;
}

void aero_return_to_logos(uint8_t* rdram, recomp_context* ctx) {
    select_idle_sequence(rdram, ctx);
}

static void draw_menu_arrow(uint8_t* rdram, recomp_context* ctx, gpr target, const ArrowPicture* picture, int lower) {
    const AeroListFrame frame = aero_open_list(rdram, ctx, target, 0);
    aero_menu_call(rdram, ctx, BEGIN_PALETTE_TILE, frame.holder, 0, 0);
    AeroDisplayList list = {rdram, MEM_W(0, frame.holder)};
    aero_gfx_palette(&list, (uint32_t)aero_regional(picture->palette));
    aero_gfx_texture(&list, &(AeroTexture){TEXTURE_PALETTE, 4, (uint32_t)aero_regional(picture->pixels),
                                           TEXTURE_CLAMPED, ARROW_WIDTH, 0, 0, ARROW_WIDTH - 1, ARROW_HEIGHT - 1});
    const int32_t top = lower ? ARROW_LOWER_TOP : ARROW_UPPER_TOP;
    aero_gfx_texture_rectangle(&list, ARROW_LEFT, top, ARROW_LEFT + ARROW_WIDTH, top + ARROW_HEIGHT,
                               lower ? (ARROW_HEIGHT - 1) * 32 : 0, lower ? 0x0400FC00u : 0x04000400u);
    aero_gfx_pipe_sync(&list);
    MEM_W(0, frame.holder) = (int32_t)list.cursor;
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
    draw_menu_arrow(rdram, ctx, target, arrow_picture(MEM_B(0, counter) * direction), lower);
    MEM_B(0, counter) = MEM_BU(0, counter) + direction;
    if (MEM_B(0, counter) * direction == ARROW_REST_FRAME) MEM_B(0, counter) = 0;
    return MEM_B(0, counter);
}

void aero_step_upper_arrow(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = (gpr)(int64_t)step_menu_arrow(rdram, ctx, ctx->r4, 0);
}

void aero_step_lower_arrow(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = (gpr)(int64_t)step_menu_arrow(rdram, ctx, ctx->r4, 1);
}

static void setup_title(uint8_t* rdram, recomp_context* ctx) {
    static const AeroSprite k_background = {
        320, 224, 64, 32, 0, 8, {0x80373408u, 0x8036B6B8u}, {0x80384C10u, 0x8037CEC0u}};
    static const AeroSprite k_lower = {
        144, 29, 72, 29, 30, 190, {0x80384E18u, 0x8037D0C8u}, {0x80385648u, 0x8037D8F8u}};
    static const AeroSprite k_copyright[] = {
        {208, 16, 208, 16, 56, 173, {0x80386C60u, 0}, {0x803872E8u, 0}},
        {144, 5, 144, 5, 72, 192, {0, 0x8037EF10u}, {0, 0x8037F080u}},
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
    MEM_H(0, MUSIC_VOLUME_LEVEL) = MUSIC_FULL_VOLUME;
    MEM_H(MUSIC_VOICE * VOICE_SIZE + VOICE_VOLUME, SOUND_VOICES) = MUSIC_FULL_VOLUME;
    aero_menu_call(rdram, ctx, START_MUSIC, MUSIC_LOGOS, 0, 0);
    MEM_B(6, setup) = 1;
    MEM_B(7, setup) = 0;
    MEM_B(8, setup) = 1;
    MEM_B(0xB, setup) = 0;
    MEM_B(0x18, setup) = 0;
    MEM_B(5, setup) = 1;
    MEM_B(0, COURSE_PAGE) = 0;
    ctx->r29 = caller_stack;
}

void aero_setup_title(uint8_t* rdram, recomp_context* ctx) {
    setup_title(rdram, ctx);
}

static void select_mode_picture(uint8_t* rdram) {
    static const struct { AeroRegional pixels, palette; } k_modes[MODE_COUNT] = {
        {{0x80385E80u, 0x8037E130u}, {0x803861D0u, 0x8037E480u}},
        {{0x80385B08u, 0x8037DDB8u}, {0x80385E58u, 0x8037E108u}},
        {{0x80385790u, 0x8037DA40u}, {0x80385AE0u, 0x8037DD90u}},
        {{0x803861F8u, 0x8037E4A8u}, {0x80386548u, 0x8037E7F8u}},
        {{0x80386570u, 0x8037E820u}, {0x803868C0u, 0x8037EB70u}},
        {{0x803868E8u, 0x8037EB98u}, {0x80386C38u, 0x8037EEE8u}},
    };
    const uint32_t mode = (uint32_t)MEM_W(0, GAME_MODE);
    if (mode >= MODE_COUNT) return;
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
        complete = (aero_menu_query(rdram, ctx, PAD_HELD, 1, 0, 0) & k_held[i]) != 0;
    }
    for (int i = 0; complete && i < 2; ++i) {
        complete = (aero_menu_query(rdram, ctx, PAD_PRESSED, 1, 0, 0) & k_pressed[i]) != 0;
    }
    if (complete) MEM_B(0, EXTRAS_UNLOCKED) = 1;
    ctx->r29 = caller_stack;
}

void aero_check_unlock_buttons(uint8_t* rdram, recomp_context* ctx) {
    check_unlock_buttons(rdram, ctx);
}

static void move_mode_selection(uint8_t* rdram, recomp_context* ctx) {
    const int32_t direction = MEM_B(0, MENU_DIRECTION);
    if (MEM_BU(0, TITLE_ACTIVE) == 0 || MEM_B(0, MENU_LAST_DIRECTION) == direction) return;
    if (direction != DIRECTION_UP && direction != DIRECTION_DOWN) return;
    const int32_t step = direction / 2;
    int32_t mode = (int8_t)(MEM_B(0, SELECTED_MODE) + step);
    if (mode < 0) mode = k_mode_count - 1;
    else if (mode >= k_mode_count) mode = 0;
    MEM_B(0, SELECTED_MODE) = (int8_t)mode;
    MEM_W(0, GAME_MODE) = mode;
    MEM_B(0, ARROW_MOTION) = (int8_t)step;
    MEM_B(0, step < 0 ? LOWER_ARROW_FRAME : UPPER_ARROW_FRAME) = 0;
    aero_play_menu_sound(rdram, ctx, SOUND_MOVE);
}

static void draw_mode_arrows(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    const int32_t motion = MEM_B(0, ARROW_MOTION);
    if (motion > 0) {
        draw_menu_arrow(rdram, ctx, holder, &k_arrow_resting, 0);
        MEM_B(0, ARROW_MOTION) = (int8_t)step_menu_arrow(rdram, ctx, holder, 1);
    } else if (motion < 0) {
        MEM_B(0, ARROW_MOTION) = (int8_t)step_menu_arrow(rdram, ctx, holder, 0);
        draw_menu_arrow(rdram, ctx, holder, &k_arrow_resting, 1);
    } else {
        draw_menu_arrow(rdram, ctx, holder, &k_arrow_resting, 0);
        draw_menu_arrow(rdram, ctx, holder, &k_arrow_resting, 1);
    }
}

static int tint_selected_mode(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    if (aero_japan) return 1;
    const int available = MEM_W(0, GAME_MODE) != MODE_VERSUS || count_players(rdram, ctx) == TWO_PLAYERS;
    set_prim_color(rdram, holder, available ? 0xFFFFFFFFu : 0x7F7F7FFFu);
    return available;
}

static void accept_selected_mode(uint8_t* rdram, recomp_context* ctx) {
    if (!is_accept_pressed(rdram)) return;
    if (MEM_BU(0, TITLE_ACTIVE) != 0) aero_play_menu_sound(rdram, ctx, SOUND_ACCEPT);
    MEM_B(0, TITLE_ACTIVE) = 0;
}

static void show_mode_menu(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    aero_menu_call(rdram, ctx, DRAW_SPRITE, holder, TITLE_COPYRIGHT_SPRITE, 0);
    aero_menu_call(rdram, ctx, DRAW_SPRITE, holder, TITLE_LOWER_SPRITE, 0);
    move_mode_selection(rdram, ctx);
    draw_mode_arrows(rdram, ctx, holder);
    select_mode_picture(rdram);
    if (aero_japan) {
        aero_menu_call(rdram, ctx, DRAW_BLENDED_SPRITE, holder, TITLE_MODE_SPRITE, 0);
        accept_selected_mode(rdram, ctx);
        return;
    }
    if (tint_selected_mode(rdram, ctx, holder)) accept_selected_mode(rdram, ctx);
    aero_menu_call(rdram, ctx, DRAW_TINTED_SPRITE, holder, TITLE_MODE_SPRITE, 0);
}

static void show_start_prompt(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    aero_menu_call(rdram, ctx, BLINK_RECT, holder, MENU_BLINK_COLOR, MENU_BLINK_RECT);
    if (is_accept_pressed(rdram)) {
        if (MEM_BU(0, TITLE_MENU_SHOWN) == 0) aero_play_menu_sound(rdram, ctx, SOUND_ACCEPT);
        MEM_B(0, TITLE_MENU_SHOWN) = 1;
    }
    if (count_players(rdram, ctx) == TWO_PLAYERS && MEM_BU(0, EXTRAS_UNLOCKED) == 0) check_unlock_buttons(rdram, ctx);
}

static void leave_idle_title(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    const int32_t frames = MEM_W(0, TITLE_IDLE_FRAMES);
    if (frames < k_idle_fade_frame) return;
    if (frames < k_idle_leave_frame) {
        if (MEM_BU(0, TITLE_MUSIC_FADED) == 0) {
            MEM_B(0, TITLE_MUSIC_FADED) = (int8_t)aero_fade_music_out(rdram, ctx, 0.9f);
        }
    } else {
        MEM_B(0, TITLE_SETUP_PENDING) = 1;
        if (MEM_BU(0, TITLE_SEQUENCE_NEXT) != 0) {
            leave_logos(rdram, ctx, SEQUENCE_TITLE_IDLE, SCENE_SEQUENCE);
            MEM_B(0, TITLE_SEQUENCE_NEXT) = 0;
        } else {
            select_idle_sequence(rdram, ctx);
        }
    }
    if (aero_menu_query(rdram, ctx, FADE_COLOR, MENU_FADE_COLOR, SECONDS_ONE, 0) != 0) {
        MEM_B(0, TITLE_MUSIC_FADED) = 0;
    }
    aero_fill_menu_screen(rdram, ctx, holder);
}

static void leave_for_main_menu(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    if (MEM_BU(0, TITLE_MUSIC_FADED) == 0) {
        MEM_B(0, TITLE_MUSIC_FADED) = (int8_t)aero_fade_music_out(rdram, ctx, 0.1f);
    }
    const int faded = aero_menu_fade(rdram, ctx, SECONDS_FIFTH, 0);
    MEM_B(0, TITLE_ACTIVE) = (int8_t)faded;
    if (faded) {
        MEM_B(0, TITLE_SETUP_PENDING) = 1;
        MEM_B(0, TITLE_MUSIC_FADED) = 0;
        MEM_B(0, TITLE_FADED_IN) = 0;
        MEM_W(0, SCENE_REQUESTED) = SCENE_MAIN_MENU;
    }
    aero_fill_menu_screen(rdram, ctx, holder);
}

void aero_run_title_screen(uint8_t* rdram, recomp_context* ctx) {
    const gpr target = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    if (MEM_BU(0, TITLE_SETUP_PENDING) != 0) {
        setup_title(rdram, ctx);
        MEM_B(0, TITLE_SETUP_PENDING) = 0;
        MEM_W(0, TITLE_IDLE_FRAMES) = 0;
    }
    const AeroListFrame list = aero_open_list(rdram, ctx, target, 0);
    if (MEM_W(0, TITLE_IDLE_FRAMES) <= k_idle_fade_frame) {
        aero_menu_call(rdram, ctx, READ_MENU_PADS, ctx->r4, ctx->r5, ctx->r6);
    }
    aero_menu_call(rdram, ctx, DRAW_BACKGROUND, list.holder, TITLE_BACKGROUND, 0);
    if (MEM_BU(0, TITLE_MENU_SHOWN) != 0) show_mode_menu(rdram, ctx, list.holder);
    else show_start_prompt(rdram, ctx, list.holder);

    if (is_accept_pressed(rdram) || MEM_B(0, MENU_DIRECTION) != 0) MEM_W(0, TITLE_IDLE_FRAMES) = 0;
    leave_idle_title(rdram, ctx, list.holder);
    MEM_W(0, TITLE_IDLE_FRAMES) = (int32_t)((uint32_t)MEM_W(0, TITLE_IDLE_FRAMES) + 1);
    if (MEM_BU(0, TITLE_FADED_IN) == 0) {
        MEM_B(0, TITLE_FADED_IN) = (int8_t)aero_menu_fade(rdram, ctx, SECONDS_FIFTH, 1);
        aero_fill_menu_screen(rdram, ctx, list.holder);
    }
    if (MEM_BU(0, TITLE_ACTIVE) == 0) leave_for_main_menu(rdram, ctx, list.holder);
    aero_menu_call(rdram, ctx, KEEP_MENU_DIRECTION, ctx->r4, ctx->r5, ctx->r6);
    aero_close_list(rdram, ctx, list);
    ctx->r29 = caller_stack;
}

#include "aero_craft_preview.h"
#include "aero_menu_carousel.h"

#define SCENE_REQUEST      AERO_GUEST(0x8013FF84u, 0x8013D004u)
#define CRAFTS_UNLOCKED    AERO_GUEST(0x8008EEA4u, 0x8008CE04u)
#define PROMPT_TICK        AERO_GUEST(0x8008EF4Cu, 0x8008CEACu)
#define CRAFT_ACCEPTED     AERO_GUEST(0x8019E6A8u, 0x8019B6A8u)
#define SCROLL_DIRECTION   AERO_GUEST(0x8019E6A9u, 0x8019B6A9u)

#define FADE_FINISHED      AERO_GUEST(0x8008EE9Cu, 0x8008CDFCu)
#define LAUNCH_FADING      AERO_GUEST(0x8008EF50u, 0x8008CEB0u)
#define LAUNCH_MUSIC_OFF   AERO_GUEST(0x8008EF54u, 0x8008CEB4u)
#define LAUNCH_STARTS      AERO_GUEST(0x8008EF58u, 0x8008CEB8u)
#define LAUNCH_STAGE       AERO_GUEST(0x8019E6ACu, 0x8019B6ACu)
#define LAUNCH_POSITIONS   AERO_GUEST(0x8019E6D8u, 0x8019B6D8u)
#define LAUNCH_ROTATIONS   AERO_GUEST(0x80097650u, 0x80094EC0u)
#define LAUNCH_VIEWPORT    AERO_GUEST(0x8008EE70u, 0x8008CDD0u)

#define COURSE_MUSIC       AERO_GUEST(0x80081F30u, 0x80081CC0u)
#define VERSUS_MUSIC       AERO_GUEST(0x80081F48u, 0x80081CD8u)
#define COURSE_RECORDS     AERO_GUEST(0x8008B318u, 0x8008AEC8u)

enum {
    CRAFT_COUNT = 10,
    COURSE_RECORD_SIZE = 0x14,

    LAUNCH_APPROACH = 0,
    LAUNCH_AWAY = 1,
    LAUNCH_CRAFTS = 2,
    VECTOR_Z = 8,
    SOUND_LAUNCH = 0x27,
};

void aero_draw_craft_select_title(uint8_t* rdram, recomp_context* ctx) {
    enum { WIDTH = 88, HEIGHT = 62, STRIP = 31, LEFT = 115, TOP = 51, SHOWN_WIDTH = 86 };
    const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, 0);
    aero_menu_call(rdram, ctx, BEGIN_INTENSITY_TILE, frame.holder, ctx->r5, ctx->r6);
    AeroDisplayList list = {rdram, MEM_W(0, frame.holder)};
    for (int t = 0; t < HEIGHT; t += STRIP) {
        aero_gfx_texture(&list, &(AeroTexture){TEXTURE_INTENSITY, 8, AERO_ADDR(0x803B73C8u, 0x803AF168u),
                                               TEXTURE_CLAMPED, WIDTH, 0, t, WIDTH - 1, t + STRIP - 1});
        aero_gfx_texture_rectangle(&list, LEFT, TOP + t, LEFT + SHOWN_WIDTH, TOP + t + STRIP, (uint32_t)t << 5,
                                   UNIT_TEXTURE_STEP);
    }
    aero_gfx_pipe_sync(&list);
    MEM_W(0, frame.holder) = (int32_t)list.cursor;
    aero_close_list(rdram, ctx, frame);
}

void aero_draw_craft_select_shade(uint8_t* rdram, recomp_context* ctx) {
    aero_draw_intensity_image(rdram, ctx, ctx->r4, (AeroRegional){0x803B8920u, 0x803B06C0u}, 96, 42, TEXTURE_CLAMPED,
                              (AeroRect){127, 129, 223, 171});
}

void aero_draw_craft_select_side(uint8_t* rdram, recomp_context* ctx) {
    enum { WIDTH = 64, HEIGHT = 116, STRIP = 32, LEFT = 9, TOP = 91, SHOWN_HEIGHT = 104 };
    const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, 0);
    aero_menu_call(rdram, ctx, BEGIN_INTENSITY_TILE, frame.holder, ctx->r5, ctx->r6);
    AeroDisplayList list = {rdram, MEM_W(0, frame.holder)};
    for (int s = 0; s < WIDTH; s += STRIP) {
        aero_gfx_texture(&list, &(AeroTexture){TEXTURE_INTENSITY, 8, AERO_ADDR(0x803B98E8u, 0x803B1688u),
                                               TEXTURE_CLAMPED, WIDTH, s, 0, s + STRIP - 1, HEIGHT - 1});
        aero_gfx_texture_rectangle(&list, LEFT + s, TOP, LEFT + s + STRIP, TOP + SHOWN_HEIGHT, (uint32_t)s << 21,
                                   UNIT_TEXTURE_STEP);
    }
    aero_gfx_pipe_sync(&list);
    MEM_W(0, frame.holder) = (int32_t)list.cursor;
    aero_close_list(rdram, ctx, frame);
}

void aero_draw_craft_select_prompt(uint8_t* rdram, recomp_context* ctx) {
    static const AeroSprite prompt = {80, 34, 80, 34, 129, 144, {0x80394518u, 0x8038C298u}, {0x80394A70u, 0x8038C7F0u}};
    static const AeroSprite caption = {112, 15, 105, 15, 129, 178, {0x80394A98u, 0x8038C818u},
                                       {0x80394DE8u, 0x8038CB68u}};
    if (aero_blink_shown(rdram, PROMPT_TICK)) {
        const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, 0);
        aero_draw_sprite(rdram, ctx, DRAW_SPRITE, frame.holder, &prompt);
        aero_draw_sprite(rdram, ctx, DRAW_TILE, frame.holder, &caption);
        aero_close_list(rdram, ctx, frame);
    }
    aero_advance_tick(rdram, PROMPT_TICK, BLINK_FRAMES);
}

void aero_cycle_craft_paint(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    const gpr setup = RACE_SETUP;
    if (MEM_BU(0, CRAFT_ACCEPTED) != 0 || (MEM_HU(0, MENU_PRESSED) & MENU_BUTTON_R) == 0) return;
    const int paint = MEM_B(SETUP_PAINT, setup);
    MEM_B(SETUP_PAINT, setup) = MEM_B(SETUP_CRAFT, setup) == 0 ? aero_next_paint(paint) : paint ^ 1;
}

void aero_cover_craft_select(uint8_t* rdram, recomp_context* ctx) {
    aero_cover_menu_frame(rdram, ctx, ctx->r4, (AeroRect){0, 58, 319, 182}, (AeroRect){0, 182, 240, 196});
}

void aero_step_craft(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x18 };
    const int direction = MEM_B(0, MENU_DIRECTION);
    if (MEM_B(0, MENU_LAST_DIRECTION) == direction || !aero_is_step(direction)) return;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    aero_step_selection(rdram, ADD32(RACE_SETUP, SETUP_CRAFT), CRAFTS_UNLOCKED, CRAFT_COUNT, direction);
    MEM_B(SETUP_PAINT, RACE_SETUP) = 0;
    aero_play_menu_sound(rdram, ctx, SOUND_MOVE);
    MEM_B(0, SCROLL_DIRECTION) = MEM_B(0, MENU_DIRECTION);
    ctx->r29 = caller_stack;
}

static void move_launched_craft(uint8_t* rdram) {
    const gpr position = LAUNCH_POSITIONS;
    float z = aero_guest_load_f32(rdram, position, VECTOR_Z);
    if (MEM_W(0, LAUNCH_STAGE) == LAUNCH_APPROACH) {
        if ((double)z < -0.5) {
            aero_guest_store_f32(rdram, position, VECTOR_Z, z + -z / 5.0f);
        } else {
            MEM_W(0, LAUNCH_STAGE) = LAUNCH_AWAY;
        }
    } else if (MEM_W(0, LAUNCH_STAGE) == LAUNCH_AWAY) {
        if ((double)z < 300.0) {
            z += 10.0f;
            aero_guest_store_f32(rdram, position, VECTOR_Z, z);
        }
        if ((double)z > 200.0) MEM_B(0, LAUNCH_FADING) = 1;
    }
}

static void draw_launched_crafts(uint8_t* rdram, recomp_context* ctx, const AeroPreviewPools* pools, gpr shadows) {
    const gpr setup = RACE_SETUP;
    const gpr positions = LAUNCH_POSITIONS;
    for (int i = 0; i < LAUNCH_CRAFTS; ++i) {
        aero_guest_store_vector(rdram, shadows, i * PREVIEW_VECTOR,
                                aero_guest_load_vector(rdram, positions, i * PREVIEW_VECTOR));
        aero_guest_store_f32(rdram, shadows, i * PREVIEW_VECTOR + 4,
                             aero_guest_load_f32(rdram, positions, i * PREVIEW_VECTOR + 4) - 10.0f);
    }
    for (int i = 0; i < LAUNCH_CRAFTS; ++i) {
        const gpr position = ADD32(positions, i * PREVIEW_VECTOR);
        const int32_t mode = MEM_W(0, MENU_MODE);
        const int has_ghost = mode == MODE_TRIAL && MEM_BU(SETUP_GHOST, setup) != 0;
        const int is_second = i != 0 && (mode == MODE_VERSUS || has_ghost);
        if (i != 0) {
            aero_guest_store_f32(rdram, position, VECTOR_Z,
                                 aero_guest_load_f32(rdram, positions, VECTOR_Z) * -1.0f);
        }
        const AeroPreviewCraft craft = {
            position, ADD32(LAUNCH_ROTATIONS, i * PREVIEW_VECTOR), ADD32(shadows, i * PREVIEW_VECTOR),
            MEM_B(is_second ? SETUP_CRAFT_2 : SETUP_CRAFT, setup),
            MEM_B(is_second ? SETUP_PAINT_2 : SETUP_PAINT, setup), is_second && has_ghost};
        aero_draw_preview_craft(rdram, ctx, pools, &craft);
    }
}

static void request_race(uint8_t* rdram) {
    const int course = MEM_B(SETUP_COURSE, RACE_SETUP);
    MEM_W(0, SCENE_REQUEST) = SCENE_RACE;
    MEM_B(0, LAUNCH_MUSIC_OFF) = 0;
    MEM_B(0, LAUNCH_FADING) = 0;
    MEM_B(0, LAUNCH_STARTS) = 1;
    MEM_W(0, FADE_FINISHED) = 1;
    MEM_W(0, MENU_PHASE) = PHASE_MODES;
    MEM_H(0, MUSIC_VOLUME_LEVEL) = 0;
    const gpr music = MEM_W(0, MENU_MODE) == MODE_VERSUS ? VERSUS_MUSIC : COURSE_MUSIC;
    MEM_W(course * COURSE_RECORD_SIZE, COURSE_RECORDS) = MEM_W(course * 4, music);
}

static void fade_into_race(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    if (MEM_BU(0, LAUNCH_MUSIC_OFF) == 0) {
        MEM_B(0, LAUNCH_MUSIC_OFF) = (int8_t)aero_fade_music_out(rdram, ctx, 0.4f);
    }
    const uint32_t finished = aero_fade_screen(rdram, ctx, 0.6f, 0);
    MEM_W(0, FADE_FINISHED) = (int32_t)finished;
    if (finished != 0) request_race(rdram);
    aero_fill_menu_screen(rdram, ctx, holder);
}

void aero_draw_craft_launch(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x180, SHADOWS = 0x98, NORMAL = 0xB0 };
    const AeroPreviewPools pools = aero_open_preview(rdram, ctx, FRAME);
    if (MEM_BU(0, LAUNCH_STARTS) != 0) {
        aero_play_menu_sound(rdram, ctx, SOUND_LAUNCH);
        MEM_B(0, LAUNCH_STARTS) = 0;
    }

    AeroDisplayList list = {rdram, MEM_W(0, pools.holders[0])};
    aero_gfx_pipe_sync(&list);
    aero_gfx(&list, 0xBA001402u, 0);
    aero_gfx(&list, 0xBA001301u, 0x00080000u);
    aero_gfx(&list, 0x03800010u, (uint32_t)LAUNCH_VIEWPORT);
    aero_gfx_full_scissor(&list);
    MEM_W(0, pools.holders[0]) = (int32_t)list.cursor;
    aero_load_preview_camera(rdram, ctx, &pools, ADD32(ctx->r29, NORMAL), 4.0f / 3.0f,
                             (AeroVector){45.0f, 30.0f, 45.0f}, (AeroVector){0.0f, -8.0f, 0.0f});

    move_launched_craft(rdram);
    draw_launched_crafts(rdram, ctx, &pools, ADD32(ctx->r29, SHADOWS));
    if (MEM_BU(0, LAUNCH_FADING) != 0) fade_into_race(rdram, ctx, pools.holders[0]);
    aero_close_preview(rdram, ctx, &pools);
}

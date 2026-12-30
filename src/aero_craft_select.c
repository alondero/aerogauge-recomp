#include "aero_craft_preview.h"
#include "aero_menu_carousel.h"

enum {
    LAUNCH_APPROACH = 0,
    LAUNCH_AWAY = 1,
    LAUNCH_CRAFTS = 2,
    SOUND_LAUNCH = 0x27,
};

void aero_draw_craft_panel_shade(uint8_t* rdram, recomp_context* ctx) {
    enum { WIDTH = 88, HEIGHT = 62, STRIP = 31, LEFT = 115, TOP = 51, SHOWN_WIDTH = 86 };
    const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, 0);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_begin_black_intensity_tile), frame.holder, ctx->r5, ctx->r6);
    AeroDisplayList list = {rdram, POINTEE_W(frame.holder)};
    for (int t = 0; t < HEIGHT; t += STRIP) {
        aero_gfx_texture(&list, &(AeroTexture){TEXTURE_INTENSITY, 8, AERO_ASSET_ADDRESS(IMAGE_STRIPED_SHADE),
                                               TEXTURE_CLAMPED, WIDTH, 0, t, WIDTH - 1, t + STRIP - 1});
        aero_gfx_texture_rectangle(&list, LEFT, TOP + t, LEFT + SHOWN_WIDTH, TOP + t + STRIP, TEXTURE_DOWN(t),
                                   ONE_TEXEL_STEP);
    }
    aero_gfx_pipe_sync(&list);
    POINTEE_W(frame.holder) = (int32_t)list.cursor;
    aero_close_list(rdram, ctx, frame);
}

void aero_draw_craft_select_shade(uint8_t* rdram, recomp_context* ctx) {
    aero_draw_intensity_image(rdram, ctx, ctx->r4, (AeroRegional)IMAGE_FADING_SHADE, 96, 42, TEXTURE_CLAMPED,
                              (AeroRect){127, 129, 223, 171});
}

void aero_draw_craft_ring_shade(uint8_t* rdram, recomp_context* ctx) {
    enum { WIDTH = 64, HEIGHT = 116, STRIP = 32, LEFT = 9, TOP = 91, SHOWN_HEIGHT = 104 };
    const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, 0);
    aero_menu_call(rdram, ctx, AERO_ENTRY(aero_begin_black_intensity_tile), frame.holder, ctx->r5, ctx->r6);
    AeroDisplayList list = {rdram, POINTEE_W(frame.holder)};
    for (int s = 0; s < WIDTH; s += STRIP) {
        aero_gfx_texture(&list, &(AeroTexture){TEXTURE_INTENSITY, 8, AERO_ASSET_ADDRESS(IMAGE_LEFT_EDGE_SHADE),
                                               TEXTURE_CLAMPED, WIDTH, s, 0, s + STRIP - 1, HEIGHT - 1});
        aero_gfx_texture_rectangle(&list, LEFT + s, TOP, LEFT + s + STRIP, TOP + SHOWN_HEIGHT, TEXTURE_ACROSS(s),
                                   ONE_TEXEL_STEP);
    }
    aero_gfx_pipe_sync(&list);
    POINTEE_W(frame.holder) = (int32_t)list.cursor;
    aero_close_list(rdram, ctx, frame);
}

void aero_draw_craft_select_prompt(uint8_t* rdram, recomp_context* ctx) {
    static const AeroSprite prompt = {80, 34, 80, 34, 129, 144, IMAGE_MACHINE_DECISION_PROMPT,
                                      PALETTE_MACHINE_DECISION_PROMPT};
    static const AeroSprite caption = {112, 15, 105, 15, 129, 178, IMAGE_MACHINE_DECISION_FOOT,
                                       PALETTE_MACHINE_DECISION_FOOT};
    if (aero_blink_shown(rdram, CRAFT_SELECT_PROMPT_TICK)) {
        const AeroListFrame frame = aero_open_list(rdram, ctx, ctx->r4, 0);
        aero_draw_sprite(rdram, ctx, AERO_ENTRY(aero_draw_menu_sprite), frame.holder, &prompt);
        aero_draw_sprite(rdram, ctx, AERO_ENTRY(aero_draw_palette_tile), frame.holder, &caption);
        aero_close_list(rdram, ctx, frame);
    }
    aero_advance_tick(rdram, CRAFT_SELECT_PROMPT_TICK, BLINK_FRAMES);
}

void aero_cycle_craft_paint(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    const gpr setup = RACE_SETUP;
    if (GLOBAL_BU(CRAFT_IS_CHOSEN) != 0 || (GLOBAL_HU(MENU_PRESSED) & MENU_BUTTON_R) == 0) return;
    const int paint = MEM_B(SETUP_PAINT, setup);
    MEM_B(SETUP_PAINT, setup) = MEM_B(SETUP_CRAFT, setup) == 0 ? aero_next_paint(paint) : paint ^ 1;
}

void aero_cover_craft_select(uint8_t* rdram, recomp_context* ctx) {
    aero_cover_menu_frame(rdram, ctx, ctx->r4, (AeroRect){0, 58, 319, 182}, (AeroRect){0, 182, 240, 196});
}

void aero_step_craft(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x18 };
    const int direction = GLOBAL_B(MENU_DIRECTION);
    if (GLOBAL_B(MENU_LAST_DIRECTION) == direction || !aero_is_step(direction)) return;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    aero_step_selection(rdram, ADD32(RACE_SETUP, SETUP_CRAFT), CRAFTS_AVAILABLE, CRAFT_COUNT, direction);
    MEM_B(SETUP_PAINT, RACE_SETUP) = 0;
    aero_play_menu_sound(rdram, ctx, SOUND_MOVE);
    GLOBAL_B(CRAFT_PAGE_SCROLL_DIRECTION) = GLOBAL_B(MENU_DIRECTION);
    ctx->r29 = caller_stack;
}

static void move_launched_craft(uint8_t* rdram) {
    const gpr position = LAUNCH_POSITIONS;
    float z = aero_guest_load_f32(rdram, position, VECTOR_Z);
    if (GLOBAL_W(LAUNCH_STAGE) == LAUNCH_APPROACH) {
        if ((double)z < -0.5) {
            aero_guest_store_f32(rdram, position, VECTOR_Z, z + -z / 5.0f);
        } else {
            GLOBAL_W(LAUNCH_STAGE) = LAUNCH_AWAY;
        }
    } else if (GLOBAL_W(LAUNCH_STAGE) == LAUNCH_AWAY) {
        if ((double)z < 300.0) {
            z += 10.0f;
            aero_guest_store_f32(rdram, position, VECTOR_Z, z);
        }
        if ((double)z > 200.0) GLOBAL_B(LAUNCH_FADING) = 1;
    }
}

static void draw_launched_crafts(uint8_t* rdram, recomp_context* ctx, const AeroPreviewPools* pools, gpr shadows) {
    const gpr setup = RACE_SETUP;
    const gpr positions = LAUNCH_POSITIONS;
    for (int i = 0; i < LAUNCH_CRAFTS; ++i) {
        aero_guest_store_vector(rdram, shadows, i * PREVIEW_VECTOR,
                                aero_guest_load_vector(rdram, positions, i * PREVIEW_VECTOR));
        aero_guest_store_f32(rdram, shadows, i * PREVIEW_VECTOR + VECTOR_Y,
                             aero_guest_load_f32(rdram, positions, i * PREVIEW_VECTOR + VECTOR_Y) - 10.0f);
    }
    for (int i = 0; i < LAUNCH_CRAFTS; ++i) {
        const gpr position = ADD32(positions, i * PREVIEW_VECTOR);
        const int32_t mode = GLOBAL_W(MENU_MODE);
        const int has_ghost = mode == MENU_MODE_TIME_ATTACK && MEM_BU(SETUP_GHOST_SOURCE, setup) != 0;
        const int is_second = i != 0 && (mode == MENU_MODE_VERSUS || has_ghost);
        if (i != 0) {
            aero_guest_store_f32(rdram, position, VECTOR_Z,
                                 aero_guest_load_f32(rdram, positions, VECTOR_Z) * -1.0f);
        }
        const AeroPreviewCraft craft = {
            position, ADD32(LAUNCH_ROTATIONS, i * PREVIEW_VECTOR), ADD32(shadows, i * PREVIEW_VECTOR),
            MEM_B(is_second ? SETUP_SECOND_CRAFT : SETUP_CRAFT, setup),
            MEM_B(is_second ? SETUP_SECOND_PAINT : SETUP_PAINT, setup), is_second && has_ghost};
        aero_draw_preview_craft(rdram, ctx, pools, &craft);
    }
}

static void request_race(uint8_t* rdram) {
    const int course = MEM_B(SETUP_COURSE, RACE_SETUP);
    GLOBAL_W(SCENE_REQUESTED) = SCENE_RACE;
    GLOBAL_B(LAUNCH_MUSIC_OFF) = 0;
    GLOBAL_B(LAUNCH_FADING) = 0;
    GLOBAL_B(LAUNCH_STARTS) = 1;
    GLOBAL_W(MENU_FADE_FINISHED) = 1;
    GLOBAL_W(MENU_PHASE) = MENU_PHASE_CRAFT;
    GLOBAL_H(MUSIC_VOLUME_LEVEL) = 0;
    const gpr zones = GLOBAL_W(MENU_MODE) == MENU_MODE_VERSUS ? VERSUS_COURSE_SOUND_ZONES : COURSE_SOUND_ZONES;
    MEM_W(course * COURSE_TABLE_SIZE, COURSE_RACE_ROW_SOUND_ZONES) = ELEMENT_W(zones, course);
}

static void fade_into_race(uint8_t* rdram, recomp_context* ctx, gpr holder) {
    if (GLOBAL_BU(LAUNCH_MUSIC_OFF) == 0) {
        GLOBAL_B(LAUNCH_MUSIC_OFF) = (int8_t)aero_fade_music_out(rdram, ctx, 0.4f);
    }
    const uint32_t finished = aero_fade_screen(rdram, ctx, 0.6f, 0);
    GLOBAL_W(MENU_FADE_FINISHED) = (int32_t)finished;
    if (finished != 0) request_race(rdram);
    aero_fill_menu_screen(rdram, ctx, holder);
}

void aero_draw_craft_launch(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x180, SHADOWS = 0x98, NORMAL = 0xB0 };
    const AeroPreviewPools pools = aero_open_preview(rdram, ctx, FRAME);
    if (GLOBAL_BU(LAUNCH_STARTS) != 0) {
        aero_play_menu_sound(rdram, ctx, SOUND_LAUNCH);
        GLOBAL_B(LAUNCH_STARTS) = 0;
    }

    AeroDisplayList list = {rdram, POINTEE_W(pools.holders[POOL_DISPLAY])};
    aero_gfx_pipe_sync(&list);
    aero_gfx(&list, GFX_SET_CYCLE_TYPE, CYCLE_TYPE_ONE);
    aero_gfx(&list, GFX_SET_TEXTURE_PERSPECTIVE, TEXTURE_PERSPECTIVE_ON);
    aero_gfx(&list, GFX_SET_VIEWPORT, (uint32_t)LAUNCH_VIEWPORT);
    aero_gfx_full_scissor(&list);
    POINTEE_W(pools.holders[POOL_DISPLAY]) = (int32_t)list.cursor;
    aero_load_preview_camera(rdram, ctx, &pools, ADD32(ctx->r29, NORMAL), 4.0f / 3.0f,
                             (AeroVector){45.0f, 30.0f, 45.0f}, (AeroVector){0.0f, -8.0f, 0.0f});

    move_launched_craft(rdram);
    draw_launched_crafts(rdram, ctx, &pools, ADD32(ctx->r29, SHADOWS));
    if (GLOBAL_BU(LAUNCH_FADING) != 0) fade_into_race(rdram, ctx, pools.holders[POOL_DISPLAY]);
    aero_close_preview(rdram, ctx, &pools);
}

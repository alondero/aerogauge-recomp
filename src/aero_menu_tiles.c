#include "aero_menu_tiles.h"

#define MENU_FRAMES_PER_SECOND 30.0f

#define RENDER_FILL_TRANSLUCENT 0x005041C8u
#define COMBINE_SINGLE_INPUT    0xFCFFFFFFu
#define TEXTURE_COLOR_ONLY      0xFFFCF87Cu
#define TEXTURE_COLOR_AND_ALPHA 0xFFFCF279u
#define TINT_WITH_TEXTURE_ALPHA 0xFFFDF2F9u

enum {
    ALPHA_OPAQUE = 0xFF,

    FLASH_HOLD_OPAQUE = 0,
    FLASH_LOWER,
    FLASH_HOLD_CLEAR,
    FLASH_RAISE,
    FLASH_REST_OPAQUE,
    FLASH_STAGES,

    BLINK_VISIBLE_FRAMES = 15,
    BLINK_LAST_FRAME = 30,

    FLASH_LOWER_SECONDS = STACK_ARGUMENT(4),
    FLASH_RAISE_SECONDS = STACK_ARGUMENT(5),
};

typedef struct { uint32_t render_mode, combine_first, combine_second; } AeroTileMode;
typedef struct { int32_t left, top, width, height; } AeroTileArea;

static const AeroTileMode k_palette_mode = {RENDER_SOLID, COMBINE_SINGLE_INPUT, TEXTURE_COLOR_ONLY};
static const AeroTileMode k_blended_palette_mode = {
    RENDER_BLENDED, COMBINE_SINGLE_INPUT, TEXTURE_COLOR_AND_ALPHA,
};
static const AeroTileMode k_tinted_palette_mode = {
    RENDER_BLENDED, COMBINE_TEXTURE_BY_PRIMITIVE_COLORS, COMBINE_TEXTURE_BY_PRIMITIVE_ALPHAS,
};
static const AeroTileMode k_solid_intensity_mode = {RENDER_SOLID, GFX_TINT_COLOR, GFX_USE_TINT_ALPHA};
static const AeroTileMode k_blended_intensity_mode = {RENDER_BLENDED, GFX_TINT_COLOR, GFX_KEEP_TEXTURE_ALPHA};
static const AeroTileMode k_black_intensity_mode = {
    RENDER_BLENDED, COMBINE_SINGLE_INPUT, TINT_WITH_TEXTURE_ALPHA,
};
static const AeroTileMode k_fill_mode = {RENDER_FILL_TRANSLUCENT, COMBINE_SINGLE_INPUT, COMBINE_PRIMITIVE_COLOR};

static int32_t fade_frame_count(float seconds) {
    return aero_float_to_integer(seconds * MENU_FRAMES_PER_SECOND);
}

static void change_alpha(uint8_t* rdram, gpr color, uint32_t amount) {
    MEM_B(MENU_COLOR_ALPHA, color) = (int8_t)(MEM_BU(MENU_COLOR_ALPHA, color) + amount);
}

static void start_fade(uint8_t* rdram, gpr color, float seconds, int fade_in) {
    const int32_t frames = fade_frame_count(seconds);
    STORE_POINTEE_F32(TILE_FADE_FRAMES, seconds * MENU_FRAMES_PER_SECOND);
    GLOBAL_W(FADE_LAST_FRAME) = frames;
    const int32_t step = frames != 0 ? ALPHA_OPAQUE / frames : ALPHA_OPAQUE;
    GLOBAL_W(TILE_FADE_STEP) = fade_in ? -step : step;
    MEM_B(MENU_COLOR_ALPHA, color) = (int8_t)(fade_in ? ALPHA_OPAQUE : 0);
}

void aero_fade_color(uint8_t* rdram, recomp_context* ctx) {
    const gpr color = ctx->r4;
    const int fade_in = (uint8_t)ctx->r6 != 0;
    const int32_t frame = GLOBAL_W(FADE_CLOCK);
    ctx->r2 = 0;
    if (frame == 0) {
        start_fade(rdram, color, aero_word_to_float(ctx->r5), fade_in);
    } else if (frame == GLOBAL_W(FADE_LAST_FRAME)) {
        MEM_B(MENU_COLOR_ALPHA, color) = (int8_t)(fade_in ? 0 : ALPHA_OPAQUE);
        GLOBAL_W(FADE_CLOCK) = 0;
        ctx->r2 = 1;
        return;
    } else {
        change_alpha(rdram, color, (uint32_t)GLOBAL_W(TILE_FADE_STEP));
    }
    GLOBAL_W(FADE_CLOCK) = (int32_t)((uint32_t)frame + 1);
}

static void start_flash(uint8_t* rdram, gpr color, const float seconds[FLASH_STAGES]) {
    float end = seconds[FLASH_HOLD_OPAQUE] * MENU_FRAMES_PER_SECOND;
    STORE_POINTEE_F32(FLASH_STAGE_ENDS, end);
    for (int stage = FLASH_LOWER; stage < FLASH_STAGES; ++stage) {
        end = seconds[stage] * MENU_FRAMES_PER_SECOND + end;
        STORE_ELEMENT_F32(FLASH_STAGE_ENDS, stage, end);
    }
    const int32_t alpha = MEM_BU(MENU_COLOR_ALPHA, color);
    GLOBAL_W(FLASH_LOWER_STEP) = seconds[FLASH_LOWER] == 0.0f ? alpha : alpha / fade_frame_count(seconds[FLASH_LOWER]);
    GLOBAL_W(FLASH_RAISE_STEP) = seconds[FLASH_RAISE] == 0.0f ? alpha : alpha / fade_frame_count(seconds[FLASH_RAISE]);
}

static int flash_stage(uint8_t* rdram, float frame) {
    for (int stage = FLASH_LOWER; stage < FLASH_STAGES; ++stage) {
        const float start = ELEMENT_F32(FLASH_STAGE_ENDS, stage - 1);
        const float end = ELEMENT_F32(FLASH_STAGE_ENDS, stage);
        if (start <= frame && frame < end) return stage;
    }
    return FLASH_HOLD_OPAQUE;
}

void aero_flash_color(uint8_t* rdram, recomp_context* ctx) {
    const gpr color = ctx->r4;
    const float frame = POINTEE_F32(FLASH_CLOCK);
    ctx->r2 = 0;
    if (frame == 0.0f) {
        const float seconds[FLASH_STAGES] = {
            [FLASH_HOLD_OPAQUE] = aero_word_to_float(ctx->r5),
            [FLASH_LOWER] = aero_guest_load_f32(rdram, ctx->r29, FLASH_LOWER_SECONDS),
            [FLASH_HOLD_CLEAR] = aero_word_to_float(ctx->r6),
            [FLASH_RAISE] = aero_guest_load_f32(rdram, ctx->r29, FLASH_RAISE_SECONDS),
            [FLASH_REST_OPAQUE] = aero_word_to_float(ctx->r7),
        };
        start_flash(rdram, color, seconds);
    } else {
        switch (flash_stage(rdram, frame)) {
        case FLASH_LOWER: change_alpha(rdram, color, -(uint32_t)GLOBAL_W(FLASH_LOWER_STEP)); break;
        case FLASH_HOLD_CLEAR: MEM_B(MENU_COLOR_ALPHA, color) = 0; break;
        case FLASH_RAISE: change_alpha(rdram, color, (uint32_t)GLOBAL_W(FLASH_RAISE_STEP)); break;
        case FLASH_REST_OPAQUE: MEM_B(MENU_COLOR_ALPHA, color) = (int8_t)ALPHA_OPAQUE; break;
        default:
            if (ELEMENT_F32(FLASH_STAGE_ENDS, FLASH_REST_OPAQUE) == frame) {
                STORE_POINTEE_F32(FLASH_CLOCK, 0.0f);
                ctx->r2 = 1;
                return;
            }
        }
    }
    STORE_POINTEE_F32(FLASH_CLOCK, POINTEE_F32(FLASH_CLOCK) + 1.0f);
}

void aero_raise_alpha(uint8_t* rdram, recomp_context* ctx) {
    const gpr color = ctx->r4;
    const float seconds = aero_word_to_float(ctx->r5);
    ctx->r2 = 0;
    if (GLOBAL_W(RAISE_ACTIVE) == 0) {
        GLOBAL_W(RAISE_STEP) = seconds == 0.0f ? MEM_BU(MENU_COLOR_ALPHA, color)
                                              : ALPHA_OPAQUE / fade_frame_count(seconds);
        GLOBAL_W(RAISE_ACTIVE) = 1;
        return;
    }
    const int32_t alpha = (int32_t)((uint32_t)MEM_BU(MENU_COLOR_ALPHA, color) + (uint32_t)GLOBAL_W(RAISE_STEP));
    if (alpha <= ALPHA_OPAQUE) {
        MEM_B(MENU_COLOR_ALPHA, color) = (int8_t)alpha;
        return;
    }
    MEM_B(MENU_COLOR_ALPHA, color) = (int8_t)ALPHA_OPAQUE;
    GLOBAL_W(RAISE_ACTIVE) = 0;
    ctx->r2 = 1;
}

static AeroDisplayList open_list(uint8_t* rdram, gpr holder) {
    return (AeroDisplayList){rdram, POINTEE_W(holder)};
}

static void close_list(uint8_t* rdram, gpr holder, AeroDisplayList list) {
    POINTEE_W(holder) = (int32_t)list.cursor;
}

static void set_tile_mode(AeroDisplayList* list, const AeroTileMode* mode) {
    aero_gfx_pipe_sync(list);
    aero_gfx(list, GFX_SET_CYCLE_TYPE, CYCLE_TYPE_ONE);
    aero_gfx(list, GFX_SET_RENDER_MODE, mode->render_mode);
    aero_gfx(list, mode->combine_first, mode->combine_second);
}

static void set_texture_options(AeroDisplayList* list) {
    aero_gfx(list, GFX_SET_TEXTURE_PERSPECTIVE, TEXTURE_PERSPECTIVE_OFF);
    aero_gfx(list, GFX_SET_TEXTURE_LOD, TEXTURE_LOD_OFF);
    aero_gfx(list, GFX_SET_TEXTURE_FILTER, TEXTURE_FILTER_BILINEAR);
    aero_gfx(list, GFX_SET_TEXTURE_CONVERSION, TEXTURE_CONVERSION_FILTER);
}

static void begin_palette_tile(AeroDisplayList* list, const AeroTileMode* mode) {
    set_tile_mode(list, mode);
    set_texture_options(list);
}

static void begin_intensity_tile(AeroDisplayList* list, const AeroTileMode* mode, uint32_t rgba) {
    set_tile_mode(list, mode);
    aero_gfx(list, GFX_SET_PRIMITIVE_COLOR, rgba);
    set_texture_options(list);
    aero_gfx(list, GFX_SET_TEXTURE_PALETTE_MODE, PALETTE_MODE_OFF);
}

void aero_begin_solid_intensity(AeroDisplayList* list, uint32_t rgba) {
    begin_intensity_tile(list, &k_solid_intensity_mode, rgba);
}

static void store_palette_tile_setup(uint8_t* rdram, recomp_context* ctx, const AeroTileMode* mode) {
    AeroDisplayList list = open_list(rdram, ctx->r4);
    begin_palette_tile(&list, mode);
    close_list(rdram, ctx->r4, list);
    ctx->r2 = list.cursor;
}

static void store_intensity_tile_setup(uint8_t* rdram, recomp_context* ctx, const AeroTileMode* mode, uint32_t rgba) {
    AeroDisplayList list = open_list(rdram, ctx->r4);
    begin_intensity_tile(&list, mode, rgba);
    close_list(rdram, ctx->r4, list);
    ctx->r2 = list.cursor;
}

void aero_begin_palette_tile(uint8_t* rdram, recomp_context* ctx) {
    store_palette_tile_setup(rdram, ctx, &k_palette_mode);
}

void aero_begin_blended_palette_tile(uint8_t* rdram, recomp_context* ctx) {
    store_palette_tile_setup(rdram, ctx, &k_blended_palette_mode);
}

void aero_begin_tinted_palette_tile(uint8_t* rdram, recomp_context* ctx) {
    store_palette_tile_setup(rdram, ctx, &k_tinted_palette_mode);
}

void aero_begin_solid_intensity_tile(uint8_t* rdram, recomp_context* ctx) {
    store_intensity_tile_setup(rdram, ctx, &k_solid_intensity_mode, aero_load_color(rdram, ctx->r5));
}

void aero_begin_blended_intensity_tile(uint8_t* rdram, recomp_context* ctx) {
    store_intensity_tile_setup(rdram, ctx, &k_blended_intensity_mode, aero_load_color(rdram, ctx->r5));
}

void aero_begin_black_intensity_tile(uint8_t* rdram, recomp_context* ctx) {
    store_intensity_tile_setup(rdram, ctx, &k_black_intensity_mode, ALPHA_OPAQUE);
}

static void load_palette(uint8_t* rdram, AeroDisplayList* list, gpr sprite, uint32_t colors) {
    aero_gfx_load_colors(list, (uint32_t)MEM_W(SPRITE_PALETTE, sprite), colors);
    aero_gfx(list, GFX_SET_TEXTURE_PALETTE_MODE, PALETTE_MODE_RGBA16);
}

static void draw_tile(uint8_t* rdram, AeroDisplayList* list, gpr sprite, AeroTextureFormat format, int bits,
                      AeroTileArea area) {
    const int32_t right = area.left + area.width;
    const int32_t bottom = area.top + area.height;
    const int32_t x = MEM_H(SPRITE_X, sprite);
    const int32_t y = MEM_H(SPRITE_Y, sprite);
    const AeroTexture texture = {format, bits, (uint32_t)MEM_W(SPRITE_PIXELS, sprite), TEXTURE_CLAMPED,
                                 MEM_HU(SPRITE_WIDTH, sprite), area.left, area.top, right - 1, bottom - 1};
    aero_gfx_texture(list, &texture);
    aero_gfx_texture_rectangle(list, x + area.left, y + area.top, x + right, y + bottom,
                               TEXTURE_ACROSS(area.left) | (TEXTURE_DOWN(area.top) & 0xFFFF), ONE_TEXEL_STEP);
}

static void draw_tiled_sprite(uint8_t* rdram, gpr holder, gpr sprite, const AeroTileMode* mode, int bits) {
    AeroDisplayList list = open_list(rdram, holder);
    begin_palette_tile(&list, mode);
    load_palette(rdram, &list, sprite, bits == 8 ? LARGE_PALETTE_COLORS : SMALL_PALETTE_COLORS);
    for (int32_t left = 0; left < MEM_HU(SPRITE_WIDTH, sprite); left += MEM_HU(SPRITE_TILE_WIDTH, sprite)) {
        for (int32_t top = 0; top < MEM_HU(SPRITE_HEIGHT, sprite); top += MEM_HU(SPRITE_TILE_HEIGHT, sprite)) {
            draw_tile(rdram, &list, sprite, TEXTURE_PALETTE, bits,
                      (AeroTileArea){left, top, MEM_HU(SPRITE_TILE_WIDTH, sprite),
                                     MEM_HU(SPRITE_TILE_HEIGHT, sprite)});
        }
    }
    aero_gfx_pipe_sync(&list);
    close_list(rdram, holder, list);
}

void aero_draw_background(uint8_t* rdram, recomp_context* ctx) {
    draw_tiled_sprite(rdram, ctx->r4, ctx->r5, &k_palette_mode, 8);
}

void aero_draw_blended_background(uint8_t* rdram, recomp_context* ctx) {
    draw_tiled_sprite(rdram, ctx->r4, ctx->r5, &k_blended_palette_mode, 8);
}

void aero_draw_menu_sprite(uint8_t* rdram, recomp_context* ctx) {
    draw_tiled_sprite(rdram, ctx->r4, ctx->r5, &k_palette_mode, 4);
}

void aero_draw_blended_sprite(uint8_t* rdram, recomp_context* ctx) {
    draw_tiled_sprite(rdram, ctx->r4, ctx->r5, &k_blended_palette_mode, 4);
}

void aero_draw_tinted_sprite(uint8_t* rdram, recomp_context* ctx) {
    draw_tiled_sprite(rdram, ctx->r4, ctx->r5, &k_tinted_palette_mode, 4);
}

static void draw_whole_tile(uint8_t* rdram, AeroDisplayList* list, gpr sprite, AeroTextureFormat format, int bits) {
    const int32_t left = MEM_H(SPRITE_X, sprite);
    const int32_t top = MEM_H(SPRITE_Y, sprite);
    const AeroTexture texture = {format, bits, (uint32_t)MEM_W(SPRITE_PIXELS, sprite), TEXTURE_CLAMPED,
                                 MEM_HU(SPRITE_WIDTH, sprite), 0, 0, MEM_HU(SPRITE_WIDTH, sprite) - 1,
                                 MEM_HU(SPRITE_HEIGHT, sprite) - 1};
    aero_gfx_texture(list, &texture);
    aero_gfx_texture_rectangle(list, left, top, left + MEM_HU(SPRITE_TILE_WIDTH, sprite),
                               top + MEM_HU(SPRITE_TILE_HEIGHT, sprite), 0, ONE_TEXEL_STEP);
    aero_gfx_pipe_sync(list);
}

static void draw_palette_tile(uint8_t* rdram, gpr holder, gpr sprite, const AeroTileMode* mode, int bits) {
    AeroDisplayList list = open_list(rdram, holder);
    begin_palette_tile(&list, mode);
    load_palette(rdram, &list, sprite, bits == 8 ? LARGE_PALETTE_COLORS : SMALL_PALETTE_COLORS);
    draw_whole_tile(rdram, &list, sprite, TEXTURE_PALETTE, bits);
    close_list(rdram, holder, list);
}

void aero_draw_background_tile(uint8_t* rdram, recomp_context* ctx) {
    draw_palette_tile(rdram, ctx->r4, ctx->r5, &k_palette_mode, 8);
}

void aero_draw_palette_tile(uint8_t* rdram, recomp_context* ctx) {
    draw_palette_tile(rdram, ctx->r4, ctx->r5, &k_palette_mode, 4);
}

void aero_draw_blended_tile(uint8_t* rdram, recomp_context* ctx) {
    draw_palette_tile(rdram, ctx->r4, ctx->r5, &k_blended_palette_mode, 4);
}

void aero_draw_intensity_alpha_tile(uint8_t* rdram, recomp_context* ctx) {
    const gpr holder = ctx->r4;
    AeroDisplayList list = open_list(rdram, holder);
    begin_intensity_tile(&list, &k_blended_intensity_mode, aero_load_color(rdram, ctx->r6));
    draw_whole_tile(rdram, &list, ctx->r5, TEXTURE_INTENSITY_ALPHA, 4);
    close_list(rdram, holder, list);
}

void aero_draw_intensity_tile(uint8_t* rdram, recomp_context* ctx) {
    const gpr holder = ctx->r4;
    AeroDisplayList list = open_list(rdram, holder);
    aero_begin_solid_intensity(&list, aero_load_color(rdram, ctx->r6));
    aero_gfx(&list, GFX_SET_TEXTURE_PALETTE_MODE, PALETTE_MODE_OFF);
    draw_whole_tile(rdram, &list, ctx->r5, TEXTURE_INTENSITY, 4);
    close_list(rdram, holder, list);
}

static uint32_t fill_corner(int32_t x, int32_t y) {
    return ((uint32_t)x & 0x3FF) << 14 | ((uint32_t)y & 0x3FF) << 2;
}

static void fill_rect(uint8_t* rdram, gpr holder, uint32_t rgba, gpr rect) {
    AeroDisplayList list = open_list(rdram, holder);
    set_tile_mode(&list, &k_fill_mode);
    aero_gfx_pipe_sync(&list);
    aero_gfx(&list, GFX_SET_PRIMITIVE_COLOR, rgba);
    aero_gfx(&list, GFX_FILL_RECTANGLE | fill_corner(MEM_H(RECT_RIGHT, rect), MEM_H(RECT_BOTTOM, rect)),
             fill_corner(MEM_H(RECT_LEFT, rect), MEM_H(RECT_TOP, rect)));
    aero_gfx_pipe_sync(&list);
    close_list(rdram, holder, list);
}

void aero_fill_rect(uint8_t* rdram, recomp_context* ctx) {
    fill_rect(rdram, ctx->r4, aero_load_color(rdram, ctx->r5), ctx->r6);
}

void aero_blink_rect(uint8_t* rdram, recomp_context* ctx) {
    int32_t frame = GLOBAL_W(BLINK_CLOCK);
    if (frame >= 0 && frame < BLINK_VISIBLE_FRAMES) {
        fill_rect(rdram, ctx->r4, aero_load_color(rdram, ctx->r5), ctx->r6);
        frame = GLOBAL_W(BLINK_CLOCK);
    } else if (frame == BLINK_LAST_FRAME) {
        frame = 0;
    }
    GLOBAL_W(BLINK_CLOCK) = (int32_t)((uint32_t)frame + 1);
}

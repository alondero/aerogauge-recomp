#ifndef AERO_MENU_PICTURE_H
#define AERO_MENU_PICTURE_H

#include "aero_menu_drawing.h"

#define FULL_SCISSOR_FIRST    (GFX_SET_SCISSOR | 0x000020u)
#define FULL_SCISSOR_SECOND   0x004FC39Cu
#define SCISSOR_CORNER(x, y)  ((uint32_t)(x) << 14 | (uint32_t)(y) << 2)

enum {
    BLINK_HALF = 15,
    BLINK_PERIOD = 30,

    SCENE_DISPLAY = 0,
    SCENE_MATRICES = 1,
    SCENE_LIGHTS = 2,
    SCENE_LISTS = 3,
};

typedef struct { gpr caller_stack, targets[SCENE_LISTS], holders[SCENE_LISTS]; } AeroSceneFrame;

typedef struct {
    AeroRegional viewport;
    uint32_t scissor_first, scissor_second;
    float aspect;
    AeroVector eye;
} AeroModelView;

typedef struct {
    int32_t craft, paint, flags, alpha;
    gpr position, rotation, shadow_position;
} AeroCraftModel;

void aero_begin_model_view(uint8_t* rdram, recomp_context* ctx, const AeroSceneFrame* frame,
                           const AeroModelView* view);
void aero_draw_craft_model(uint8_t* rdram, recomp_context* ctx, const AeroSceneFrame* frame,
                           const AeroCraftModel* model);

static inline void aero_draw_buffered_sprite(uint8_t* rdram, recomp_context* ctx, uint32_t draw, gpr holder,
                                             gpr buffer, const AeroSprite* sprite) {
    aero_store_sprite(rdram, buffer, sprite);
    aero_menu_call(rdram, ctx, draw, holder, buffer, ctx->r6);
}

static inline AeroSceneFrame aero_open_scene(uint8_t* rdram, recomp_context* ctx, int32_t size) {
    AeroSceneFrame frame = {.targets = {ctx->r4, ctx->r5, ctx->r6}};
    frame.caller_stack = aero_guest_enter(ctx, size);
    for (int i = 0; i < SCENE_LISTS; ++i) {
        frame.holders[i] = ADD32(frame.caller_stack, LIST_HOLDER - i * LIST_HOLDER_SIZE);
        POINTEE_W(frame.holders[i]) = POINTEE_W(frame.targets[i]);
    }
    return frame;
}

static inline void aero_close_scene(uint8_t* rdram, recomp_context* ctx, const AeroSceneFrame* frame) {
    for (int i = 0; i < SCENE_LISTS; ++i) POINTEE_W(frame->targets[i]) = POINTEE_W(frame->holders[i]);
    ctx->r29 = frame->caller_stack;
}

static inline void aero_draw_scene_part(uint8_t* rdram, recomp_context* ctx, recomp_func_t* part,
                                        const AeroSceneFrame* frame) {
    ctx->r4 = frame->holders[SCENE_DISPLAY];
    ctx->r5 = frame->holders[SCENE_MATRICES];
    ctx->r6 = frame->holders[SCENE_LIGHTS];
    part(rdram, ctx);
}

static inline void aero_gfx_load_palette(AeroDisplayList* list, AeroRegional palette) {
    aero_gfx_load_colors(list, (uint32_t)aero_regional(palette), SMALL_PALETTE_COLORS);
}

static inline void aero_gfx_enable_palette(AeroDisplayList* list) {
    aero_gfx(list, GFX_SET_TEXTURE_PALETTE_MODE, PALETTE_MODE_RGBA16);
}

static inline void aero_gfx_load_image(AeroDisplayList* list, const AeroPicture* image, uint32_t modes, AeroRect part) {
    const AeroTexture texture = {image->format, image->bits, (uint32_t)aero_regional(image->pixels), modes,
                                 image->width, part.left, part.top, part.right - 1, part.bottom - 1};
    aero_gfx_texture(list, &texture);
}

static inline void aero_gfx_draw_image_rows(AeroDisplayList* list, const AeroPicture* image, int rows, int left,
                                            int top, int right) {
    for (int row = 0; row < image->height; row += rows) {
        aero_gfx_load_image(list, image, TEXTURE_CLAMPED, (AeroRect){0, row, image->width, row + rows});
        aero_gfx_texture_rectangle(list, left, top + row, right, top + row + rows, TEXTURE_DOWN(row),
                                   ONE_TEXEL_STEP);
    }
}

static inline void aero_set_menu_text_color(uint8_t* rdram, recomp_context* ctx, uint32_t red, uint32_t green,
                                            uint32_t blue) {
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_text_color), red, green, blue, 0xFF);
}

static inline void aero_add_to_byte(uint8_t* rdram, gpr base, int32_t offset, int32_t change) {
    MEM_B(offset, base) = (int8_t)(MEM_BU(offset, base) + change);
}

static inline int aero_is_menu_accept(uint16_t pressed) {
    return (pressed & (MENU_BUTTON_A | MENU_BUTTON_Z)) != 0;
}

#endif

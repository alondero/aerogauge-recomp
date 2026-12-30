#ifndef AERO_CRAFT_PREVIEW_H
#define AERO_CRAFT_PREVIEW_H

#include "aero_guest_math.h"
#include "aero_menu_sprite.h"

enum {
    POOL_DISPLAY = 0,
    POOL_MATRICES = 1,
    POOL_LIGHTS = 2,
    PREVIEW_POOLS = 3,
    PREVIEW_VECTOR = 0x0C,
    MATRIX_BYTES = 0x40,
};

typedef struct {
    gpr caller_stack;
    gpr targets[PREVIEW_POOLS], holders[PREVIEW_POOLS];
} AeroPreviewPools;

typedef struct {
    gpr position, rotation, shadow;
    int craft, paint, is_ghost;
} AeroPreviewCraft;

static inline AeroPreviewPools aero_open_preview(uint8_t* rdram, recomp_context* ctx, int32_t frame) {
    AeroPreviewPools pools = {ctx->r29, {ctx->r4, ctx->r5, ctx->r6}, {0}};
    aero_guest_enter(ctx, frame);
    for (int i = 0; i < PREVIEW_POOLS; ++i) {
        pools.holders[i] = ADD32(pools.caller_stack, LIST_HOLDER - i * LIST_HOLDER_SIZE);
        POINTEE_W(pools.holders[i]) = POINTEE_W(pools.targets[i]);
    }
    return pools;
}

static inline void aero_close_preview(uint8_t* rdram, recomp_context* ctx, const AeroPreviewPools* pools) {
    for (int i = 0; i < PREVIEW_POOLS; ++i) POINTEE_W(pools->targets[i]) = POINTEE_W(pools->holders[i]);
    ctx->r29 = pools->caller_stack;
}

static inline void aero_load_preview_camera(uint8_t* rdram, recomp_context* ctx, const AeroPreviewPools* pools,
                                            gpr normal, float aspect, AeroVector eye, AeroVector target) {
    enum { FRAME = 0x60, PROJECTION = 0x20 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr projection = ADD32(ctx->r29, PROJECTION);
    const gpr matrices = pools->holders[POOL_MATRICES];
    aero_guest_store_f32(rdram, ctx->r29, PERSPECTIVE_NEAR, 5.0f);
    aero_guest_store_f32(rdram, ctx->r29, PERSPECTIVE_FAR, 500.0f);
    aero_guest_store_f32(rdram, ctx->r29, PERSPECTIVE_SCALE, 3.0f);
    aero_guest_call(rdram, ctx, AERO_ENTRY(guPerspectiveF), projection, normal, aero_float_to_word(55.0f),
                    aero_float_to_word(aspect));
    const AeroMatrix view = aero_look_at_matrix(eye, target, (AeroVector){0.0f, 1.0f, 0.0f});
    const AeroMatrix perspective = aero_guest_load_matrix(rdram, projection);
    const AeroMatrix combined = aero_multiply_matrix(&view, &perspective);
    aero_store_fixed_matrix(rdram, POINTEE_W(matrices), &combined);
    aero_guest_emit(rdram, pools->holders[POOL_DISPLAY], GFX_SET_PERSPECTIVE_SCALE, POINTEE_HU(normal));
    aero_guest_emit(rdram, pools->holders[POOL_DISPLAY], GFX_LOAD_PROJECTION_MATRIX, (uint32_t)POINTEE_W(matrices));
    POINTEE_W(matrices) = (int32_t)ADD32(POINTEE_W(matrices), MATRIX_BYTES);
    ctx->r29 = caller_stack;
}

static inline void aero_draw_preview_craft(uint8_t* rdram, recomp_context* ctx, const AeroPreviewPools* pools,
                                           const AeroPreviewCraft* craft) {
    enum { FRAME = 0x30, OPAQUE_CRAFT_ALPHA = 150, GHOST_ALPHA = 128 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    MEM_W(DRAW_MODEL_POSITION, ctx->r29) = (int32_t)craft->position;
    MEM_W(DRAW_MODEL_ROTATION, ctx->r29) = (int32_t)craft->rotation;
    MEM_W(DRAW_MODEL_SHADOW_POSITION, ctx->r29) = (int32_t)craft->shadow;
    MEM_W(DRAW_MODEL_FLAGS, ctx->r29) = craft->is_ghost ? DRAW_MODEL_FLAG_TRANSLUCENT : 0;
    MEM_W(DRAW_MODEL_HAS_SHADOW, ctx->r29) = !craft->is_ghost;
    MEM_W(DRAW_MODEL_PAINT, ctx->r29) = craft->paint;
    MEM_W(DRAW_MODEL_ALPHA, ctx->r29) = craft->is_ghost ? GHOST_ALPHA : OPAQUE_CRAFT_ALPHA;
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_draw_car_model), pools->holders[POOL_DISPLAY],
                    pools->holders[POOL_MATRICES], pools->holders[POOL_LIGHTS], craft->craft);
    ctx->r29 = caller_stack;
}

#endif

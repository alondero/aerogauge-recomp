#ifndef AERO_CRAFT_PREVIEW_H
#define AERO_CRAFT_PREVIEW_H

#include "aero_guest_math.h"
#include "aero_menu_sprite.h"

#define DRAW_CRAFT AERO_ADDR(0x80021B38u, 0x80022538u)

enum {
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
        pools.holders[i] = ADD32(pools.caller_stack, -4 - i * 4);
        MEM_W(0, pools.holders[i]) = MEM_W(0, pools.targets[i]);
    }
    return pools;
}

static inline void aero_close_preview(uint8_t* rdram, recomp_context* ctx, const AeroPreviewPools* pools) {
    for (int i = 0; i < PREVIEW_POOLS; ++i) MEM_W(0, pools->targets[i]) = MEM_W(0, pools->holders[i]);
    ctx->r29 = pools->caller_stack;
}

static inline void aero_load_preview_camera(uint8_t* rdram, recomp_context* ctx, const AeroPreviewPools* pools,
                                            gpr normal, float aspect, AeroVector eye, AeroVector target) {
    enum { FRAME = 0x60, PROJECTION = 0x20 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr projection = ADD32(ctx->r29, PROJECTION);
    const gpr matrices = pools->holders[1];
    aero_guest_store_f32(rdram, ctx->r29, 0x10, 5.0f);
    aero_guest_store_f32(rdram, ctx->r29, 0x14, 500.0f);
    aero_guest_store_f32(rdram, ctx->r29, 0x18, 3.0f);
    aero_guest_call(rdram, ctx, AERO_PERSPECTIVE_F, projection, normal, aero_float_to_word(55.0f),
                    aero_float_to_word(aspect));
    const AeroMatrix view = aero_look_at_matrix(eye, target, (AeroVector){0.0f, 1.0f, 0.0f});
    const AeroMatrix perspective = aero_guest_load_matrix(rdram, projection);
    const AeroMatrix combined = aero_multiply_matrix(&view, &perspective);
    aero_store_fixed_matrix(rdram, MEM_W(0, matrices), &combined);
    aero_guest_emit(rdram, pools->holders[0], 0xBC00000Eu, MEM_HU(0, normal));
    aero_guest_emit(rdram, pools->holders[0], 0x01030040u, (uint32_t)MEM_W(0, matrices));
    MEM_W(0, matrices) = (int32_t)ADD32(MEM_W(0, matrices), MATRIX_BYTES);
    ctx->r29 = caller_stack;
}

static inline void aero_draw_preview_craft(uint8_t* rdram, recomp_context* ctx, const AeroPreviewPools* pools,
                                           const AeroPreviewCraft* craft) {
    enum { FRAME = 0x30, OPAQUE_BRIGHTNESS = 150, GHOST_ALPHA = 128, GHOST_STYLE = 2 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    MEM_W(0x10, ctx->r29) = (int32_t)craft->position;
    MEM_W(0x14, ctx->r29) = (int32_t)craft->rotation;
    MEM_W(0x18, ctx->r29) = (int32_t)craft->shadow;
    MEM_W(0x1C, ctx->r29) = craft->is_ghost ? GHOST_STYLE : 0;
    MEM_W(0x20, ctx->r29) = !craft->is_ghost;
    MEM_W(0x24, ctx->r29) = craft->paint;
    MEM_W(0x28, ctx->r29) = craft->is_ghost ? GHOST_ALPHA : OPAQUE_BRIGHTNESS;
    aero_guest_call(rdram, ctx, DRAW_CRAFT, pools->holders[0], pools->holders[1], pools->holders[2], craft->craft);
    ctx->r29 = caller_stack;
}

#endif

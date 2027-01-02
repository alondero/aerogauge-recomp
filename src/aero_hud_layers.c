#include "aero_display_list.h"
#include "aero_guest_math.h"
#include "aero_port_seams.h"
#include "aero_scene_effects.h"

enum {
    HUD_FRAME_SIZE = 0x80,
    SCISSOR_TOP = 8,
    SCISSOR_BOTTOM = 232,
    CUTOUT_ALPHA = 254,
    COURSE_CAMERA = 0,
};

static void call_optional(uint8_t* rdram, recomp_context* ctx, int32_t callback, gpr owner) {
    if (callback != 0) {
        ctx->r4 = DISPLAY_LIST_HOLDER;
        ctx->r5 = owner;
        LOOKUP_FUNC(callback)(rdram, ctx);
    }
}

static void draw_scene_camera(uint8_t* rdram, recomp_context* ctx, gpr camera) {
    const gpr holder = DISPLAY_LIST_HOLDER;
    const int32_t before = MEM_W(SCENE_CAMERA_BEFORE_NODES, camera);
    if (before != 0) {
        ctx->r4 = holder;
        LOOKUP_FUNC(before)(rdram, ctx);
    }
    MEM_H(RENDER_MATERIAL, RENDER_STATE) = 0;
    ctx->r4 = 0;
    AERO_CALL(aero_select_material);

    aero_guest_emit(rdram, holder, GFX_SET_PERSPECTIVE_SCALE, MEM_HU(SCENE_CAMERA_PERSPECTIVE_NORMAL, camera));
    aero_guest_emit(rdram, holder, GFX_LOAD_PROJECTION_MATRIX, (uint32_t)MEM_W(SCENE_CAMERA_FIXED_MATRIX, camera));
    ctx->r4 = camera;
    AERO_CALL(aero_orient_billboards);

    aero_full_track_begin_view(rdram, camera);
    for (int32_t i = 0; i < SCENE_CAMERA_NODE_COUNT; ++i) {
        const gpr node = MEM_W(SCENE_CAMERA_NODES + i * WORD_SIZE, camera);
        if (node != 0) {
            ctx->r4 = node;
            AERO_CALL(aero_draw_node_tree);
        }
    }
    aero_full_track_begin_view(rdram, 0);
    call_optional(rdram, ctx, MEM_W(SCENE_CAMERA_AFTER_NODES, camera), camera);
}

static void draw_layer(uint8_t* rdram, recomp_context* ctx, gpr frame, int32_t index) {
    const gpr layer = ADD32(RENDER_STATE, RENDER_LAYERS + index * LAYER_SIZE);
    if ((MEM_BU(LAYER_FLAGS, layer) & LAYER_FLAG_ENABLED) == 0) return;

    const gpr viewport = ADD32(frame, FRAME_VIEWPORTS + index * VIEWPORT_SIZE);
    ctx->r4 = frame;
    ctx->r5 = index;
    AERO_CALL(aero_build_layer_viewport);
    aero_guest_emit(rdram, DISPLAY_LIST_HOLDER, GFX_SET_VIEWPORT, (uint32_t)viewport);
    ctx->r4 = layer;
    ctx->r5 = frame;
    AERO_CALL(aero_build_scene_viewport);

    for (int32_t i = 0; i < LAYER_CAMERA_COUNT; ++i) {
        const gpr camera = MEM_W(LAYER_CAMERAS + i * WORD_SIZE, layer);
        if (camera != 0) {
            draw_scene_camera(rdram, ctx, camera);
            if (i == COURSE_CAMERA) {
                aero_scene_overlays_finish_view(rdram, DISPLAY_LIST_HOLDER, camera, index);
                aero_scene_effects_finish_view(rdram, DISPLAY_LIST_HOLDER, index);
            }
        }
    }
    call_optional(rdram, ctx, MEM_W(LAYER_CALLBACK, layer), layer);
}

void aero_draw_hud_layers(uint8_t* rdram, recomp_context* ctx) {
    aero_ws_hud_scan_begin(rdram);

    const gpr frame = ctx->r4;
    const gpr holder = DISPLAY_LIST_HOLDER;
    const gpr state = RENDER_STATE;
    const gpr caller_stack = ctx->r29;
    ctx->r29 = ADD32(caller_stack, -HUD_FRAME_SIZE);

    ctx->r5 = holder;
    ctx->r6 = MEM_W(RENDER_BACKGROUND_COLOR, state);
    AERO_CALL(aero_clear_frame_buffers);
    ctx->r4 = frame;
    AERO_CALL(aero_prepare_render_frame);

    MEM_B(RENDER_COLOR + COLOR_RED, state) = 0;
    MEM_B(RENDER_COLOR + COLOR_GREEN, state) = 0;
    MEM_B(RENDER_COLOR + COLOR_BLUE, state) = 0;
    MEM_B(RENDER_COLOR + COLOR_ALPHA, state) = 0;
    MEM_B(RENDER_LIGHT, state) = -1;

    aero_guest_emit(rdram, holder, GFX_PIPE_SYNC, 0);
    aero_guest_emit(rdram, holder, GFX_SET_CYCLE_TYPE, CYCLE_TYPE_ONE);
    ctx->r4 = holder;
    ctx->r5 = 1;
    AERO_CALL(aero_emit_clip_ratio);
    aero_guest_emit(rdram, holder, GFX_SET_SCISSOR | aero_rectangle_corner(0, SCISSOR_TOP),
                    aero_rectangle_corner(320, SCISSOR_BOTTOM));
    aero_guest_emit(rdram, holder, GFX_SET_BLEND_COLOR, aero_rgba(255, 255, 255, CUTOUT_ALPHA));

    for (int32_t i = 0; i < LAYER_COUNT; ++i) {
        draw_layer(rdram, ctx, frame, i);
    }
    call_optional(rdram, ctx, MEM_W(RENDER_FINAL_CALLBACK, state), state);
    ctx->r29 = caller_stack;

    aero_ws_hud_frame_end(rdram);
}

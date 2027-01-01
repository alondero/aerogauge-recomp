#include "aero_display_list.h"
#include "aero_guest_math.h"
#include "aero_hud_telemetry.h"
#include "aero_port_seams.h"

static void emit(uint8_t* rdram, uint32_t w0, uint32_t w1) {
    aero_guest_emit(rdram, DISPLAY_LIST_HOLDER, w0, w1);
}

static gpr float_argument(float value) {
    int32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

static float load(uint8_t* rdram, gpr base, int32_t offset) {
    return aero_guest_load_f32(rdram, base, offset);
}

static int is_billboard(uint8_t* rdram, gpr node) {
    return (MEM_BU(NODE_BILLBOARD, node) & (BILLBOARD_FACING | BILLBOARD_UPRIGHT)) != 0;
}

void aero_colors_equal(uint8_t* rdram, recomp_context* ctx) {
    int equal = 1;
    for (int32_t i = 0; i < COLOR_SIZE && equal; ++i) {
        equal = MEM_BU(i, ctx->r4) == MEM_BU(i, ctx->r5);
    }
    ctx->r2 = equal;
}

void aero_emit_geometry_mode(uint8_t* rdram, recomp_context* ctx) {
    const uint32_t material = (uint16_t)ctx->r4;
    uint32_t mode = 0;
    if ((material & MATERIAL_DEPTH) != 0) mode |= GEOMETRY_DEPTH_TEST;
    if ((material & MATERIAL_FOG) != 0) mode |= GEOMETRY_FOG;
    switch (material & MATERIAL_CULLING) {
        case MATERIAL_CULL_BACK: mode |= GEOMETRY_CULL_BACK; break;
        case MATERIAL_CULL_FRONT: mode |= GEOMETRY_CULL_FRONT; break;
        case MATERIAL_CULL_BOTH: mode |= GEOMETRY_CULL_FRONT | GEOMETRY_CULL_BACK; break;
        default: break;
    }
    switch (material & MATERIAL_SHADING) {
        case MATERIAL_SHADE_FLAT: mode |= GEOMETRY_SHADE; break;
        case MATERIAL_LIT_FLAT: mode |= GEOMETRY_LIGHTING | GEOMETRY_SHADE; break;
        case MATERIAL_SHADE_SMOOTH: mode |= GEOMETRY_SMOOTH | GEOMETRY_SHADE; break;
        case MATERIAL_LIT_SMOOTH: mode |= GEOMETRY_LIGHTING | GEOMETRY_SMOOTH | GEOMETRY_SHADE; break;
        default: break;
    }
    emit(rdram, GFX_CLEAR_GEOMETRY_MODE, GEOMETRY_ALL_FLAGS);
    emit(rdram, GFX_SET_GEOMETRY_MODE, mode);
}

void aero_select_material(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME_SIZE = 0x18 };
    const gpr caller_stack = ctx->r29;
    const uint16_t material = (uint16_t)ctx->r4;
    ctx->r29 = ADD32(caller_stack, -FRAME_SIZE);
    emit(rdram, GFX_PIPE_SYNC, 0);
    emit(rdram, GFX_SET_TEXTURE_PERSPECTIVE, TEXTURE_PERSPECTIVE_ON);
    ctx->r4 = material;
    AERO_CALL(aero_emit_geometry_mode);
    ctx->r4 = material;
    AERO_CALL(aero_emit_material);
    ctx->r29 = caller_stack;
}

void aero_build_layer_viewport(uint8_t* rdram, recomp_context* ctx) {
    const int32_t index = (int32_t)ctx->r5;
    const gpr viewport = ADD32(ctx->r4, FRAME_VIEWPORTS + index * VIEWPORT_SIZE);
    const gpr layer = ADD32(RENDER_STATE, RENDER_LAYERS + index * LAYER_SIZE);
    for (int32_t axis = VIEWPORT_X; axis <= VIEWPORT_DEPTH; axis += HALF_SIZE) {
        MEM_H(VIEWPORT_SCALE + axis, viewport) = MEM_H(LAYER_VIEWPORT_SCALE + axis, layer);
        MEM_H(VIEWPORT_CENTER + axis, viewport) = MEM_H(LAYER_VIEWPORT_CENTER + axis, layer);
    }
    MEM_H(VIEWPORT_SCALE + VIEWPORT_PADDING, viewport) = 0;
    MEM_H(VIEWPORT_CENTER + VIEWPORT_PADDING, viewport) = 0;
}

void aero_orient_billboards(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME_SIZE = 0x38, FRAME_DIRECTION = 0x2C, PITCH_SCALE = 0, YAW_SCALE = 8 };
    const gpr caller_stack = ctx->r29;
    const gpr object = ctx->r4;
    ctx->r29 = ADD32(caller_stack, -FRAME_SIZE);
    const gpr direction = ADD32(ctx->r29, FRAME_DIRECTION);
    for (int32_t axis = VECTOR_X; axis < VECTOR_SIZE; axis += WORD_SIZE) {
        aero_guest_store_f32(rdram, direction, axis,
                             load(rdram, object, SCENE_CAMERA_EYE + axis) -
                             load(rdram, object, SCENE_CAMERA_TARGET + axis));
    }
    ctx->r4 = direction;
    AERO_CALL(aero_normalize_vector);

    const float height = -load(rdram, direction, VECTOR_Y);
    ctx->f12.fl = 1.0f - height * height;
    AERO_CALL(aero_sqrtf);
    ctx->f12.fl = -load(rdram, direction, VECTOR_Y) / ctx->f0.fl;
    AERO_CALL(aero_atanf);
    const float pitch = (float)((double)ctx->f0.fl *
                                aero_guest_load_f64(rdram, ANGLE_SCALES, PITCH_SCALE));
    ctx->f12.fl = load(rdram, direction, VECTOR_X);
    ctx->f14.fl = load(rdram, direction, VECTOR_Z);
    AERO_CALL(aero_atan2f);
    const float yaw = (float)((double)ctx->f0.fl *
                              aero_guest_load_f64(rdram, ANGLE_SCALES, YAW_SCALE));

    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_matrix_rotation_4), FACING_MATRIX,
                    float_argument(pitch), float_argument(yaw), 0);
    aero_guest_store_f32(rdram, ctx->r29, STACK_ARGUMENT(4), 0.0f);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_matrix_rotate), UPRIGHT_MATRIX,
                    float_argument(yaw), float_argument(0.0f), float_argument(1.0f));
    ctx->r29 = caller_stack;
}

static void build_light(uint8_t* rdram, recomp_context* ctx, int32_t index) {
    enum { FIRST_STACK_SETTING = LIGHT_COLOR, STACK_ARGUMENTS = 0x10 };
    static const uint8_t is_signed[LIGHT_SIZE] = {0, 0, 0, 0, 0, 0, 1, 1, 1, 0, 0, 0, 1, 1, 1};
    const gpr settings = ADD32(RENDER_STATE, RENDER_LIGHTS + index * LIGHT_SIZE);
    for (int32_t i = FIRST_STACK_SETTING; i < LIGHT_SIZE; ++i) {
        MEM_W(STACK_ARGUMENTS + (i - FIRST_STACK_SETTING) * WORD_SIZE, ctx->r29) =
            is_signed[i] ? MEM_B(i, settings) : MEM_BU(i, settings);
    }
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_directional_lights),
                    ADD32(MEM_W(RENDER_FRAME_RECORD, RENDER_STATE), FRAME_LIGHTS + index * BUILT_LIGHT_SIZE),
                    MEM_BU(LIGHT_AMBIENT + COLOR_RED, settings),
                    MEM_BU(LIGHT_AMBIENT + COLOR_GREEN, settings), MEM_BU(LIGHT_AMBIENT + COLOR_BLUE, settings));
}

void aero_prepare_render_frame(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME_SIZE = 0x58 };
    const gpr caller_stack = ctx->r29;
    const gpr state = RENDER_STATE;
    ctx->r29 = ADD32(caller_stack, -FRAME_SIZE);
    gpr object = MEM_W(RENDER_CAMERAS, state);
    MEM_W(RENDER_FRAME_RECORD, state) = (int32_t)ctx->r4;
    while (object != 0) {
        MEM_W(SCENE_CAMERA_FIXED_MATRIX, object) = GLOBAL_W(PROJECTION_CURSOR);
        GLOBAL_W(PROJECTION_CURSOR) = (int32_t)ADD32(GLOBAL_W(PROJECTION_CURSOR), MATRIX_SIZE);
        ctx->r4 = ADD32(object, SCENE_CAMERA_VIEW_PROJECTION);
        ctx->r5 = MEM_W(SCENE_CAMERA_FIXED_MATRIX, object);
        AERO_CALL(aero_matrix_to_fixed);
        object = MEM_W(SCENE_CAMERA_NEXT, object);
    }
    for (gpr root = MEM_W(RENDER_ROOTS, state); root != 0; root = MEM_W(NODE_NEXT_ROOT, root)) {
        ctx->r4 = IDENTITY_MATRIX;
        ctx->r5 = root;
        AERO_CALL(aero_build_node_matrices);
    }
    for (int32_t i = 0; i < LIGHT_COUNT; ++i) {
        build_light(rdram, ctx, i);
    }
    ctx->r29 = caller_stack;
}

static void build_node_matrix(uint8_t* rdram, recomp_context* ctx, gpr parent, gpr node, gpr world) {
    ctx->r4 = world;
    AERO_CALL(aero_matrix_identity);
    if ((MEM_HU(NODE_FLAGS, node) & NODE_FLAG_HAS_MATRIX) == 0) return;
    if (is_billboard(rdram, node)) {
        MEM_W(NODE_MATRIX_POINTER, node) = 0;
        ctx->r4 = parent;
        ctx->r5 = ADD32(node, NODE_MATRIX);
        AERO_CALL(aero_copy_matrix);
        return;
    }
    MEM_W(NODE_MATRIX_POINTER, node) = GLOBAL_W(MATRIX_CURSOR);
    GLOBAL_W(MATRIX_CURSOR) = (int32_t)ADD32(GLOBAL_W(MATRIX_CURSOR), MATRIX_SIZE);
    ctx->r4 = ADD32(node, NODE_MATRIX);
    ctx->r5 = parent;
    ctx->r6 = world;
    AERO_CALL(aero_matrix_concatenate);
    ctx->r4 = world;
    ctx->r5 = MEM_W(NODE_MATRIX_POINTER, node);
    AERO_CALL(aero_matrix_to_fixed);
}

void aero_build_node_matrices(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME_SIZE = 0xE8, FRAME_WORLD_MATRIX = 0xA8 };
    const gpr caller_stack = ctx->r29;
    const gpr parent = ctx->r4;
    const gpr node = ctx->r5;
    ctx->r29 = ADD32(caller_stack, -FRAME_SIZE);
    if ((MEM_HU(NODE_FLAGS, node) & NODE_FLAG_HIDDEN) == 0) {
        const gpr world = ADD32(ctx->r29, FRAME_WORLD_MATRIX);
        build_node_matrix(rdram, ctx, parent, node, world);
        const int32_t child = MEM_W(NODE_CHILD, node);
        if (child != 0) {
            ctx->r4 = world;
            ctx->r5 = child;
            AERO_CALL(aero_build_node_matrices);
        }
    }
    const int32_t next = MEM_W(NODE_NEXT, node);
    if (next != 0) {
        ctx->r4 = parent;
        ctx->r5 = next;
        AERO_CALL(aero_build_node_matrices);
    }
    ctx->r29 = caller_stack;
}

void aero_emit_billboard_matrix(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME_SIZE = 0xE8, FRAME_RESULT = 0x28, FRAME_SCALE = 0x68, FRAME_TRANSLATION = 0xA8 };
    const gpr caller_stack = ctx->r29;
    const gpr node = ctx->r4;
    ctx->r29 = ADD32(caller_stack, -FRAME_SIZE);
    const gpr result = ADD32(ctx->r29, FRAME_RESULT);
    const gpr scale = ADD32(ctx->r29, FRAME_SCALE);
    const gpr translation = ADD32(ctx->r29, FRAME_TRANSLATION);

    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_matrix_scale), scale,
                    MEM_W(NODE_SCALE + VECTOR_X, node), MEM_W(NODE_SCALE + VECTOR_Y, node),
                    MEM_W(NODE_SCALE + VECTOR_Z, node));
    const uint8_t billboard = MEM_BU(NODE_BILLBOARD, node);
    if (billboard == BILLBOARD_FACING || billboard == BILLBOARD_UPRIGHT) {
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_matrix_concatenate), scale,
                        billboard == BILLBOARD_FACING ? FACING_MATRIX : UPRIGHT_MATRIX, result, 0);
    }
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_matrix_translate), translation,
                    MEM_W(NODE_POSITION + VECTOR_X, node), MEM_W(NODE_POSITION + VECTOR_Y, node),
                    MEM_W(NODE_POSITION + VECTOR_Z, node));
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_matrix_multiply), result, translation, result, 0);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_matrix_multiply), result,
                    ADD32(node, NODE_MATRIX), result, 0);
    ctx->r4 = result;
    ctx->r5 = GLOBAL_W(MATRIX_CURSOR);
    AERO_CALL(aero_matrix_to_fixed);
    emit(rdram, GFX_LOAD_MATRIX, (uint32_t)GLOBAL_W(MATRIX_CURSOR));
    GLOBAL_W(MATRIX_CURSOR) = (int32_t)ADD32(GLOBAL_W(MATRIX_CURSOR), MATRIX_SIZE);
    ctx->r29 = caller_stack;
}

static void draw_node_color(uint8_t* rdram, recomp_context* ctx, gpr node) {
    ctx->r4 = ADD32(RENDER_STATE, RENDER_COLOR);
    ctx->r5 = ADD32(node, NODE_COLOR);
    AERO_CALL(aero_colors_equal);
    if (ctx->r2 != 0) return;
    emit(rdram, GFX_SET_ENVIRONMENT_COLOR, (uint32_t)MEM_W(NODE_COLOR, node));
    for (int32_t i = 0; i < COLOR_SIZE; ++i) {
        MEM_B(RENDER_COLOR + i, RENDER_STATE) = MEM_B(NODE_COLOR + i, node);
    }
}

static void draw_node_light(uint8_t* rdram, gpr node) {
    const int32_t light = MEM_B(NODE_LIGHT, node);
    if (light < 0 || light >= LIGHT_COUNT || MEM_B(RENDER_LIGHT, RENDER_STATE) == light) return;
    const uint32_t record = (uint32_t)GLOBAL_W(LIGHT_TABLE) + (uint32_t)light * BUILT_LIGHT_SIZE;
    MEM_B(RENDER_LIGHT, RENDER_STATE) = (int8_t)light;
    emit(rdram, GFX_SET_LIGHT_COUNT, TWO_DIRECTIONAL_LIGHTS);
    emit(rdram, GFX_SET_FIRST_LIGHT, record + BUILT_LIGHT_FIRST);
    emit(rdram, GFX_SET_SECOND_LIGHT, record + BUILT_LIGHT_SECOND);
    emit(rdram, GFX_SET_AMBIENT_LIGHT, record);
}

#define FOG_DIVISION AERO_BRANCH(0x244, 0x240)

static void draw_node_fog(uint8_t* rdram, gpr node) {
    enum { FOG_RANGE = 128000 };
    const int32_t index = MEM_B(NODE_FOG, node);
    if (index < 0) return;
    const gpr fog = ADD32(RENDER_STATE, RENDER_FOG + index * FOG_SIZE);
    const uint32_t near = (uint32_t)MEM_W(FOG_NEAR, fog);
    const uint32_t range = (uint32_t)MEM_W(FOG_FAR, fog) - near;
    if (range == 0) {
        do_break(AERO_ENTRY(aero_draw_node_tree) + FOG_DIVISION);
        return;
    }
    const uint32_t offset = ((0u - near) << 8) + FOG_RANGE;
    emit(rdram, GFX_SET_FOG_RANGE, ((offset / range) & 0xFFFF) | ((FOG_RANGE / range) << 16));
    emit(rdram, GFX_SET_FOG_COLOR, (uint32_t)MEM_W(FOG_COLOR, fog));
}

static void draw_node(uint8_t* rdram, recomp_context* ctx, gpr node) {
    if ((MEM_HU(NODE_FLAGS, node) & NODE_FLAG_DRAWN) != 0 &&
        MEM_HU(RENDER_MATERIAL, RENDER_STATE) != MEM_HU(NODE_MATERIAL, node)) {
        ctx->r4 = MEM_HU(NODE_MATERIAL, node);
        AERO_CALL(aero_select_material);
        MEM_H(RENDER_MATERIAL, RENDER_STATE) = MEM_H(NODE_MATERIAL, node);
    }
    if ((MEM_HU(NODE_FLAGS, node) & NODE_FLAG_CUSTOM_COLOR) != 0) {
        draw_node_color(rdram, ctx, node);
    }
    draw_node_light(rdram, node);
    draw_node_fog(rdram, node);
    if ((MEM_HU(NODE_FLAGS, node) & NODE_FLAG_TEXTURED) != 0) {
        ctx->r4 = node;
        AERO_CALL(aero_load_node_texture);
    }
    if (MEM_W(NODE_MATRIX_POINTER, node) != 0) {
        emit(rdram, GFX_LOAD_MATRIX, (uint32_t)MEM_W(NODE_MATRIX_POINTER, node));
    } else if (is_billboard(rdram, node)) {
        ctx->r4 = node;
        AERO_CALL(aero_emit_billboard_matrix);
    }
    for (int32_t i = 0; i < NODE_DISPLAY_LIST_COUNT; ++i) {
        const uint32_t display_list =
            aero_full_track_visible_list((uint32_t)MEM_W(NODE_DISPLAY_LISTS + i * WORD_SIZE, node));
        if (display_list != 0) {
            emit(rdram, GFX_CALL_LIST, display_list);
        }
    }
    const int32_t child = MEM_W(NODE_CHILD, node);
    if (child != 0) {
        ctx->r4 = child;
        AERO_CALL(aero_draw_node_tree);
    }
}

void aero_draw_node_tree(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME_SIZE = 0x40 };
    const gpr caller_stack = ctx->r29;
    gpr node = ctx->r4;
    ctx->r29 = ADD32(caller_stack, -FRAME_SIZE);
    do {
        if ((MEM_HU(NODE_FLAGS, node) & NODE_FLAG_HIDDEN) == 0 && !aero_full_track_hides(rdram, node)) {
            draw_node(rdram, ctx, node);
        }
        node = MEM_W(NODE_NEXT, node);
    } while (node != 0);
    ctx->r29 = caller_stack;
}

static void shade_screen(uint8_t* rdram, recomp_context* ctx, gpr cursor, int32_t alpha) {
    enum { BOTTOM = STACK_ARGUMENT(4), SOLID_COLOR = STACK_ARGUMENT(5), ALPHA = STACK_ARGUMENT(6), COLOR_BLACK = 0 };
    MEM_W(BOTTOM, ctx->r29) = 239;
    MEM_W(SOLID_COLOR, ctx->r29) = COLOR_BLACK;
    MEM_W(ALPHA, ctx->r29) = alpha;
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_draw_solid_rectangle), cursor, 0, 0, 319);
}

static int32_t fade_alpha(float value) {
    const int32_t alpha = (int32_t)value;
    return alpha < 0 ? 0xFF : alpha & 0xFF;
}

static void step_fade(uint8_t* rdram, gpr layer, int32_t offset) {
    const int32_t frames = MEM_B(offset, layer);
    if (frames > 0) {
        MEM_B(offset, layer) = (int8_t)(frames - 1);
    }
}

static void draw_demo_banner(uint8_t* rdram, recomp_context* ctx, gpr cursor) {
    enum { BLINK_FRAMES = 20, LEFT = 32, TOP = 32 };
    if ((uint32_t)MEM_W(RACE_CLOCK, RACE_STATE) % BLINK_FRAMES < BLINK_FRAMES / 2) return;
    const int pinned = aero_ws_pin_left_begin(rdram, cursor);
    ctx->r4 = LEFT;
    ctx->r5 = TOP;
    AERO_CALL(aero_set_text_position);
    if (!AERO_IS_JP) {
        aero_guest_call(rdram, ctx, AERO_ENTRY_US(aero_set_text_color), 0xFF, 0xFF, 0xFF, 0xFF);
    }
    ctx->r4 = cursor;
    ctx->r5 = REPLAY_TEXT;
    ctx->r6 = FONT_MESSAGE;
    AERO_CALL(aero_draw_text);
    aero_ws_pin_left_end(rdram, cursor, pinned);
}

void aero_draw_layer_overlays(uint8_t* rdram, recomp_context* ctx) {
    enum {
        FRAME_SIZE = 0x40, FRAME_CURSOR = 0x3C, PAUSE_ALPHA = 150,
        PAUSE_MENU_SINGLE = 4, PAUSE_MENU_PLAYER_1 = 1, PAUSE_MENU_PLAYER_2 = 8,
    };
    const gpr caller_stack = ctx->r29;
    const gpr holder = ctx->r4;
    const gpr layer = ctx->r5;
    ctx->r29 = ADD32(caller_stack, -FRAME_SIZE);
    const gpr cursor = ADD32(ctx->r29, FRAME_CURSOR);
    POINTEE_W(cursor) = POINTEE_W(holder);

    const int32_t index = ((int32_t)SUB32(layer, RENDER_STATE) - RENDER_LAYERS) / LAYER_SIZE;
    if (GLOBAL_W(SCENE_PHASE) == PHASE_PAUSED && index == GLOBAL_H(PAUSING_PLAYER)) {
        int32_t menu = PAUSE_MENU_SINGLE;
        if (MEM_B(SETUP_MODE, RACE_SETUP) == RACE_MODE_VERSUS) {
            menu = index == 0 ? PAUSE_MENU_PLAYER_1 : PAUSE_MENU_PLAYER_2;
        }
        aero_hud_withdraw();
        shade_screen(rdram, ctx, cursor, PAUSE_ALPHA);
        ctx->r4 = cursor;
        ctx->r5 = menu;
        AERO_CALL(aero_draw_pause_menu);
    } else if ((MEM_HU(RACE_FLAGS, RACE_STATE) & RACE_FLAG_DEMO) == 0) {
        ctx->r4 = cursor;
        AERO_CALL(aero_draw_race_hud);
    } else if (MEM_B(SETUP_MODE, RACE_SETUP) == RACE_MODE_REPLAY) {
        draw_demo_banner(rdram, ctx, cursor);
    }

    const int32_t fade_in = MEM_B(LAYER_FADE_IN, layer);
    if (fade_in >= 0) {
        shade_screen(rdram, ctx, cursor, fade_alpha((float)fade_in * 255.0f / 30.0f));
        step_fade(rdram, layer, LAYER_FADE_IN);
    }
    const int32_t fade_out = MEM_B(LAYER_FADE_OUT, layer);
    if (fade_out >= 0) {
        shade_screen(rdram, ctx, cursor, fade_alpha((1.0f - (float)fade_out / 30.0f) * 255.0f));
        step_fade(rdram, layer, LAYER_FADE_OUT);
    }
    POINTEE_W(holder) = POINTEE_W(cursor);
    ctx->r29 = caller_stack;
}

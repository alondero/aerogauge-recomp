#include "aero_display_list.h"
#include "aero_guest_math.h"
#include "aero_race_options.h"

enum {
    DEFAULT_VI_FEATURES = 90,
    BLACK_PIXEL_PAIR = 0x10001,

    VIEWPORT_DEPTH_RANGE = 0x1FF,

    FOG_DEFAULT_NEAR = 996,
    FOG_DEFAULT_FAR = 1000,

    LIGHT_COLOR_BYTES = 6,
    LIGHT_UPWARD = 0x7F,

    WIPE_FROM = 0x00,
    WIPE_TO = 0x08,
    WIPE_BORDER = 0x10,
    WIPE_COLOR = 0x11,
    WIPE_DURATION = 0x18,
    WIPE_ELAPSED = 0x1C,

    BACKDROP_TILE = 32,
    BACKDROP_TILE_WIDTH = 64,
    BACKDROP_LEFT = 0,
    BACKDROP_TOP = 8,
    BACKDROP_COLUMNS = 5,
    BACKDROP_ROWS = 7,
};

void aero_set_directional_lights(uint8_t* rdram, recomp_context* ctx) {
    enum {
        FIRST_LIGHT = STACK_ARGUMENT(4), LIGHT_ARGUMENTS_SIZE = STACK_ARGUMENT(6), DIRECTION = STACK_ARGUMENT(3),
    };
    const gpr lights = ctx->r4;
    const uint8_t ambient[] = {(uint8_t)ctx->r5, (uint8_t)ctx->r6, (uint8_t)ctx->r7};
    for (int copy = 0; copy < 2; ++copy) {
        for (int i = 0; i < 3; ++i) MEM_B(copy * BUILT_LIGHT_COPY + i, lights) = ambient[i];
        MEM_B(copy * BUILT_LIGHT_COPY + COLOR_ALPHA, lights) = 0;
    }
    for (int light = 0; light < 2; ++light) {
        const gpr out = ADD32(lights, BUILT_LIGHT_FIRST + light * DIRECTIONAL_LIGHT_SIZE);
        const gpr arguments = ADD32(ctx->r29, FIRST_LIGHT + light * LIGHT_ARGUMENTS_SIZE);
        for (int i = 0; i < 3; ++i) {
            const uint8_t color = MEM_BU(STACK_ARGUMENT_BYTE(i), arguments);
            MEM_B(i, out) = color;
            MEM_B(BUILT_LIGHT_COPY + i, out) = color;
            MEM_B(BUILT_LIGHT_DIRECTION + i, out) = MEM_BU(DIRECTION + STACK_ARGUMENT_BYTE(i), arguments);
        }
        MEM_B(COLOR_ALPHA, out) = 0;
        MEM_B(BUILT_LIGHT_COPY + COLOR_ALPHA, out) = 0;
        MEM_B(BUILT_LIGHT_DIRECTION + COLOR_ALPHA, out) = 0;
    }
}

static void set_fog(uint8_t* rdram, gpr scene, uint32_t index, uint32_t color, int32_t near, int32_t far) {
    const gpr fog = ADD32(scene, RENDER_FOG + index * FOG_SIZE);
    for (int i = 0; i < COLOR_SIZE; ++i) MEM_B(FOG_COLOR + i, fog) = (int8_t)(color >> (24 - i * 8));
    MEM_W(FOG_NEAR, fog) = near;
    MEM_W(FOG_FAR, fog) = far;
}

void aero_set_scene_fog(uint8_t* rdram, recomp_context* ctx) {
    const gpr colors = ctx->r29;
    const uint32_t color = aero_rgba(MEM_BU(STACK_ARGUMENT_BYTE(4), colors), MEM_BU(STACK_ARGUMENT_BYTE(5), colors),
                                     MEM_BU(STACK_ARGUMENT_BYTE(6), colors), MEM_BU(STACK_ARGUMENT_BYTE(7), colors));
    set_fog(rdram, ctx->r4, (uint32_t)ctx->r5 & 1, color, (int32_t)ctx->r6, (int32_t)ctx->r7);
}

void aero_init_scene(uint8_t* rdram, recomp_context* ctx) {
    const gpr scene = ctx->r4;
    MEM_H(RENDER_FIELD_00, scene) = 1;
    MEM_W(RENDER_FRAME_COUNT, scene) = 0;
    MEM_W(RENDER_VI_FEATURES, scene) = DEFAULT_VI_FEATURES;
    MEM_W(RENDER_BACKGROUND_COLOR, scene) = BLACK_PIXEL_PAIR;
    MEM_H(RENDER_MATERIAL, scene) = 0;
    for (int i = 0; i < COLOR_SIZE; ++i) MEM_B(RENDER_COLOR + i, scene) = 0;
    MEM_W(RENDER_CAMERAS, scene) = 0;
    MEM_W(RENDER_ROOTS, scene) = 0;
    MEM_B(RENDER_FADE_IN, scene) = -1;
    MEM_B(RENDER_FADE_OUT, scene) = -1;
    MEM_W(RENDER_FINAL_CALLBACK, scene) = 0;
    for (int i = 0; i < LAYER_COUNT; ++i) {
        const gpr layer = ADD32(scene, RENDER_LAYERS + i * LAYER_SIZE);
        MEM_B(LAYER_FLAGS, layer) = 0;
        MEM_W(LAYER_BACKGROUND_COLOR, layer) = BLACK_PIXEL_PAIR;
        for (int camera = 0; camera < LAYER_CAMERA_COUNT; ++camera) {
            MEM_W(LAYER_CAMERAS + camera * WORD_SIZE, layer) = 0;
        }
        MEM_B(LAYER_FADE_IN, layer) = -1;
        MEM_B(LAYER_FADE_OUT, layer) = -1;
        MEM_W(LAYER_CALLBACK, layer) = 0;
        for (int inset = 0; inset < INSET_COUNT; ++inset) MEM_H(LAYER_INSETS + inset * HALF_SIZE, layer) = 0;
    }
    for (int i = 0; i < FOG_COUNT; ++i) {
        set_fog(rdram, scene, (uint32_t)i, 0xFFFFFFFFu, FOG_DEFAULT_NEAR, FOG_DEFAULT_FAR);
    }
    for (int i = 0; i < LIGHT_COUNT; ++i) {
        const gpr light = ADD32(scene, RENDER_LIGHTS + i * LIGHT_SIZE);
        for (int byte = 0; byte < LIGHT_COLOR_BYTES; ++byte) MEM_B(byte, light) = -1;
        MEM_B(LIGHT_DIRECTION + LIGHT_X, light) = 0;
        MEM_B(LIGHT_DIRECTION + LIGHT_Y, light) = LIGHT_UPWARD;
        MEM_B(LIGHT_DIRECTION + LIGHT_Z, light) = 0;
    }
}

void aero_enable_layer(uint8_t* rdram, recomp_context* ctx) {
    enum { CENTER = LAYER_VIEWPORT_CENTER - LAYER_VIEWPORT_SCALE };
    const gpr layer = ADD32(ctx->r4, RENDER_LAYERS + (int32_t)ctx->r5 % LAYER_COUNT * LAYER_SIZE);
    const gpr viewport = ADD32(layer, LAYER_VIEWPORT_SCALE);
    MEM_B(LAYER_FLAGS, layer) = MEM_BU(LAYER_FLAGS, layer) | LAYER_FLAG_ENABLED;
    MEM_H(VIEWPORT_X, viewport) = (int16_t)ctx->r6;
    MEM_H(VIEWPORT_Y, viewport) = (int16_t)ctx->r7;
    MEM_H(VIEWPORT_DEPTH, viewport) = VIEWPORT_DEPTH_RANGE;
    MEM_H(CENTER + VIEWPORT_X, viewport) = MEM_H(STACK_ARGUMENT_HALF(4), ctx->r29);
    MEM_H(CENTER + VIEWPORT_Y, viewport) = MEM_H(STACK_ARGUMENT_HALF(5), ctx->r29);
    MEM_H(CENTER + VIEWPORT_DEPTH, viewport) = VIEWPORT_DEPTH_RANGE;
}

static void update_camera(uint8_t* rdram, recomp_context* ctx, gpr camera) {
    enum { FRAME = 0x40 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr projection = ADD32(camera, SCENE_CAMERA_PROJECTION);
    MEM_W(STACK_ARGUMENT(4), ctx->r29) = MEM_W(SCENE_CAMERA_NEAR, camera);
    MEM_W(STACK_ARGUMENT(5), ctx->r29) = MEM_W(SCENE_CAMERA_FAR, camera);
    MEM_W(STACK_ARGUMENT(6), ctx->r29) = MEM_W(SCENE_CAMERA_PERSPECTIVE_SCALE, camera);
    aero_guest_call(rdram, ctx, AERO_ENTRY(guPerspectiveF), projection, ADD32(camera, SCENE_CAMERA_PERSPECTIVE_NORMAL),
                    MEM_W(SCENE_CAMERA_FIELD_OF_VIEW, camera), MEM_W(SCENE_CAMERA_ASPECT, camera));
    aero_mirror_camera(rdram, camera, projection);
    const AeroMatrix view = aero_look_at_matrix(aero_guest_load_vector(rdram, camera, SCENE_CAMERA_EYE),
                                                aero_guest_load_vector(rdram, camera, SCENE_CAMERA_TARGET),
                                                aero_guest_load_vector(rdram, camera, SCENE_CAMERA_UP));
    aero_guest_store_matrix(rdram, ADD32(camera, SCENE_CAMERA_VIEW), &view);
    const AeroMatrix perspective = aero_guest_load_matrix(rdram, projection);
    const AeroMatrix combined = aero_multiply_matrix(&view, &perspective);
    aero_guest_store_matrix(rdram, ADD32(camera, SCENE_CAMERA_VIEW_PROJECTION), &combined);
    ctx->r29 = caller_stack;
}

void aero_update_camera_matrices(uint8_t* rdram, recomp_context* ctx) {
    update_camera(rdram, ctx, ctx->r4);
}

void aero_init_camera(uint8_t* rdram, recomp_context* ctx) {
    enum { DRAWING_POINTERS = 3 };
    const gpr camera = ctx->r4;
    MEM_W(SCENE_CAMERA_NAME, camera) = (int32_t)ctx->r5;
    aero_guest_store_f32(rdram, camera, SCENE_CAMERA_FIELD_OF_VIEW, 60.0f);
    aero_guest_store_f32(rdram, camera, SCENE_CAMERA_ASPECT, 4.0f / 3.0f);
    aero_guest_store_f32(rdram, camera, SCENE_CAMERA_NEAR, 5.0f);
    aero_guest_store_f32(rdram, camera, SCENE_CAMERA_FAR, 1500.0f);
    aero_guest_store_f32(rdram, camera, SCENE_CAMERA_PERSPECTIVE_SCALE, 1.0f);
    aero_guest_store_vector(rdram, camera, SCENE_CAMERA_EYE, (AeroVector){0.0f, 0.0f, 100.0f});
    aero_guest_store_vector(rdram, camera, SCENE_CAMERA_TARGET, (AeroVector){0.0f, 0.0f, 0.0f});
    aero_guest_store_vector(rdram, camera, SCENE_CAMERA_UP, (AeroVector){0.0f, 1.0f, 0.0f});
    update_camera(rdram, ctx, camera);
    for (int i = 0; i < DRAWING_POINTERS; ++i) MEM_W(SCENE_CAMERA_FIXED_MATRIX + i * WORD_SIZE, camera) = 0;
    MEM_W(SCENE_CAMERA_NEXT, camera) = 0;
    for (int i = 0; i < SCENE_CAMERA_NODE_COUNT; ++i) MEM_W(SCENE_CAMERA_NODES + i * WORD_SIZE, camera) = 0;
}

void aero_link_scene_object(uint8_t* rdram, recomp_context* ctx) {
    const gpr scene = ctx->r4;
    const gpr object = ctx->r5;
    const int32_t head = (int32_t)ctx->r6 == SCENE_LIST_CAMERAS ? RENDER_CAMERAS : RENDER_ROOTS;
    const int32_t next = (int32_t)ctx->r6 == SCENE_LIST_CAMERAS ? SCENE_CAMERA_NEXT : NODE_NEXT_ROOT;
    MEM_W(next, object) = MEM_W(head, scene);
    MEM_W(head, scene) = (int32_t)object;
}

void aero_unlink_scene_object(uint8_t* rdram, recomp_context* ctx) {
    const gpr scene = ctx->r4;
    const int32_t head = (int32_t)ctx->r6 == SCENE_LIST_CAMERAS ? RENDER_CAMERAS : RENDER_ROOTS;
    const int32_t next = (int32_t)ctx->r6 == SCENE_LIST_CAMERAS ? SCENE_CAMERA_NEXT : NODE_NEXT_ROOT;
    gpr previous = 0;
    for (gpr entry = MEM_W(head, scene); entry != 0; entry = MEM_W(next, entry)) {
        if (entry == ctx->r5) {
            if (previous != 0) MEM_W(next, previous) = MEM_W(next, entry);
            else MEM_W(head, scene) = MEM_W(next, entry);
        }
        previous = entry;
    }
}

static void update_node_matrix(uint8_t* rdram, gpr node, AeroRotationOrder order) {
    const AeroVector rotation = aero_guest_load_vector(rdram, node, NODE_ROTATION);
    const float scale[] = {aero_guest_load_f32(rdram, node, NODE_SCALE + VECTOR_X),
                           aero_guest_load_f32(rdram, node, NODE_SCALE + VECTOR_Y),
                           aero_guest_load_f32(rdram, node, NODE_SCALE + VECTOR_Z)};
    AeroMatrix matrix = aero_rotation_matrix(order, rotation.x, rotation.y, rotation.z);
    for (int row = 0; row < 3; ++row) {
        for (int column = 0; column < 3; ++column) matrix.m[row][column] *= scale[row];
    }
    const AeroVector position = aero_guest_load_vector(rdram, node, NODE_POSITION);
    matrix.m[3][0] = position.x;
    matrix.m[3][1] = position.y;
    matrix.m[3][2] = position.z;
    aero_guest_store_matrix(rdram, ADD32(node, NODE_MATRIX), &matrix);
}

void aero_update_node_matrix_2(uint8_t* rdram, recomp_context* ctx) {
    update_node_matrix(rdram, ctx->r4, AERO_ROTATE_2);
}
void aero_update_node_matrix_4(uint8_t* rdram, recomp_context* ctx) {
    update_node_matrix(rdram, ctx->r4, AERO_ROTATE_4);
}
void aero_update_node_matrix_5(uint8_t* rdram, recomp_context* ctx) {
    update_node_matrix(rdram, ctx->r4, AERO_ROTATE_5);
}

void aero_draw_solid_rectangle(uint8_t* rdram, recomp_context* ctx) {
    enum { SOLID_COLOR_SIZE = 3 };
    AeroDisplayList list = {rdram, POINTEE_W(ctx->r4)};
    const gpr color = ADD32(SOLID_COLORS, (uint32_t)MEM_W(STACK_ARGUMENT(5), ctx->r29) * SOLID_COLOR_SIZE);
    aero_gfx_pipe_sync(&list);
    aero_gfx(&list, GFX_SET_CYCLE_TYPE, CYCLE_TYPE_ONE);
    aero_gfx(&list, GFX_SET_RENDER_MODE, RENDER_CLOUD);
    aero_gfx(&list, GFX_SET_ALPHA_DITHER, ALPHA_DITHER_OFF);
    aero_gfx(&list, GFX_SET_COMBINE | COMBINE_WITHOUT_MULTIPLY, COMBINE_PRIMITIVE_COLOR);
    aero_gfx(&list, GFX_SET_PRIMITIVE_COLOR,
             aero_rgba(MEM_BU(COLOR_RED, color), MEM_BU(COLOR_GREEN, color), MEM_BU(COLOR_BLUE, color),
                       MEM_BU(STACK_ARGUMENT_BYTE(6), ctx->r29)));
    aero_gfx_texture_rectangle(&list, (int32_t)ctx->r5, (int32_t)ctx->r6, (int32_t)ctx->r7,
                               MEM_HU(STACK_ARGUMENT_HALF(4), ctx->r29), 0, STEP_ONE_TEXEL);
    aero_gfx_pipe_sync(&list);
    POINTEE_W(ctx->r4) = (int32_t)list.cursor;
}

void aero_draw_frame_wipe(uint8_t* rdram, recomp_context* ctx) {
    const gpr wipe = ctx->r5;
    const int32_t duration = MEM_W(WIPE_DURATION, wipe);
    const int32_t elapsed = MEM_W(WIPE_ELAPSED, wipe);
    if (elapsed == duration) {
        ctx->r2 = 1;
        return;
    }
    MEM_W(WIPE_ELAPSED, wipe) = (int32_t)((uint32_t)elapsed + 1);
    const float done = (float)(int32_t)((uint32_t)elapsed + 1) / (float)duration;
    const float left_over = (float)(1.0 - (double)done);
    uint16_t edges[4];
    for (int i = 0; i < 4; ++i) {
        edges[i] = (uint16_t)aero_float_to_u32((float)MEM_HU(WIPE_FROM + i * HALF_SIZE, wipe) * left_over +
                                               (float)MEM_HU(WIPE_TO + i * HALF_SIZE, wipe) * done);
    }
    const int32_t left = edges[0], top = edges[1], right = edges[2], bottom = edges[3];

    AeroDisplayList list = {rdram, POINTEE_W(ctx->r4)};
    aero_gfx_pipe_sync(&list);
    aero_gfx(&list, GFX_SET_CYCLE_TYPE, CYCLE_TYPE_ONE);
    aero_gfx(&list, GFX_SET_RENDER_MODE, RENDER_BLENDED_FIRST_CYCLE);
    aero_gfx(&list, GFX_SET_COMBINE | COMBINE_WITHOUT_MULTIPLY, COMBINE_PRIMITIVE_COLOR);
    aero_gfx(&list, GFX_SET_PRIMITIVE_COLOR,
             aero_rgba(MEM_BU(WIPE_COLOR + COLOR_RED, wipe), MEM_BU(WIPE_COLOR + COLOR_GREEN, wipe),
                       MEM_BU(WIPE_COLOR + COLOR_BLUE, wipe), MEM_BU(WIPE_COLOR + COLOR_ALPHA, wipe)));
    aero_gfx(&list, GFX_SET_ALPHA_DITHER, ALPHA_DITHER_OFF);
    aero_gfx_texture_rectangle(&list, left, top, right, top + MEM_BU(WIPE_BORDER, wipe), 0, STEP_ONE_TEXEL);
    aero_gfx_texture_rectangle(&list, left, bottom - MEM_BU(WIPE_BORDER, wipe), right, bottom, 0, STEP_ONE_TEXEL);
    aero_gfx_texture_rectangle(&list, left, top, left + MEM_BU(WIPE_BORDER, wipe), bottom, 0, STEP_ONE_TEXEL);
    aero_gfx_texture_rectangle(&list, right - MEM_BU(WIPE_BORDER, wipe), top, right, bottom, 0, STEP_ONE_TEXEL);
    aero_gfx_pipe_sync(&list);
    POINTEE_W(ctx->r4) = (int32_t)list.cursor;
    ctx->r2 = 0;
}

void aero_draw_backdrop(uint8_t* rdram, recomp_context* ctx) {
    enum { TILE_LINE = 0x2000, LOAD_TILE = 7 };
    AeroDisplayList list = {rdram, POINTEE_W(ctx->r4)};
    aero_gfx_pipe_sync(&list);
    aero_gfx(&list, GFX_SET_CYCLE_TYPE, CYCLE_TYPE_ONE);
    aero_gfx(&list, GFX_SET_TEXTURE_SCALE, TEXTURE_SCALE_ONE_SIXTEENTH);
    aero_gfx(&list, GFX_SET_TEXTURE_PALETTE_MODE, PALETTE_MODE_OFF);
    aero_gfx(&list, GFX_SET_TEXTURE_PERSPECTIVE, 0);
    aero_gfx(&list, GFX_SET_RENDER_MODE, RENDER_CLOUD);
    aero_gfx(&list, GFX_SET_COMBINE | COMBINE_WITHOUT_MULTIPLY, COMBINE_TEXTURE_COLOR);
    aero_gfx(&list, GFX_SET_PRIMITIVE_COLOR, WHITE_WITHOUT_ALPHA | ((uint32_t)ctx->r6 & 0xFF));
    for (int row = 0; row < BACKDROP_ROWS; ++row) {
        const int32_t top = BACKDROP_TOP + row * BACKDROP_TILE;
        const int32_t bottom = top + BACKDROP_TILE;
        for (int column = 0; column < BACKDROP_COLUMNS; ++column) {
            const int32_t left = BACKDROP_LEFT + column * BACKDROP_TILE_WIDTH;
            const int32_t right = left + BACKDROP_TILE_WIDTH;
            const uint32_t first = aero_rectangle_corner(left, top);
            const uint32_t last = aero_rectangle_corner(right - 1, bottom - 1);
            aero_gfx(&list, GFX_SET_TEXTURE_IMAGE | IMAGE_RGBA16 | IMAGE_WIDTH(320), (uint32_t)ctx->r5);
            aero_gfx(&list, GFX_SET_TILE | IMAGE_RGBA16 | TILE_LINE, TILE_INDEX(LOAD_TILE) | TEXTURE_CLAMP_BOTH);
            aero_gfx(&list, GFX_LOAD_SYNC, 0);
            aero_gfx(&list, GFX_LOAD_TILE | first, TILE_INDEX(LOAD_TILE) | last);
            aero_gfx_pipe_sync(&list);
            aero_gfx(&list, GFX_SET_TILE | IMAGE_RGBA16 | TILE_LINE, TEXTURE_CLAMP_BOTH);
            aero_gfx(&list, GFX_SET_TILE_SIZE | first, last);
            aero_gfx_texture_rectangle(&list, left, top, right, bottom,
                                       (uint32_t)left << 21 | ((uint32_t)top << 5 & 0xFFFF), STEP_ONE_TEXEL);
        }
    }
    POINTEE_W(ctx->r4) = (int32_t)list.cursor;
}

void aero_ignore_camera_argument(uint8_t* rdram, recomp_context* ctx) { (void)rdram; (void)ctx; }

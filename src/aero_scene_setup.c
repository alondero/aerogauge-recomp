#include "aero_display_list.h"
#include "aero_guest_math.h"

#define SOLID_COLORS       AERO_GUEST(0x80097110u, 0x800949F0u)

enum {
    SCENE_VISIBLE = 0x00,
    SCENE_TRANSITION = 0x04,
    SCENE_FIELD_08 = 0x08,
    SCENE_FIELD_0C = 0x0C,
    SCENE_MATERIAL = 0x10,
    SCENE_COLOR = 0x12,
    SCENE_LAYERS = 0x18,
    SCENE_FOG = 0xF8,
    SCENE_LIGHTS = 0x110,
    SCENE_CAMERAS = 0x23C,
    SCENE_ROOTS = 0x240,
    SCENE_FADES = 0x244,
    SCENE_FIELD_248 = 0x248,
    SCENE_FIELD_08_DEFAULT = 90,
    SCENE_WORD_DEFAULT = 0x10001,

    LAYER_COUNT = 4,
    LAYER_SIZE = 0x38,
    LAYER_ENABLED = 0x00,
    LAYER_FIELD_04 = 0x04,
    LAYER_VIEWPORT = 0x08,
    LAYER_OBJECTS = 0x20,
    LAYER_FADE_IN = 0x30,
    LAYER_FADE_OUT = 0x31,
    LAYER_FIELD_34 = 0x34,
    VIEWPORT_DEPTH = 0x1FF,

    FOG_COUNT = 2,
    FOG_SIZE = 12,
    FOG_NEAR = 4,
    FOG_FAR = 8,
    FOG_DEFAULT_NEAR = 996,
    FOG_DEFAULT_FAR = 1000,

    LIGHT_COUNT = 20,
    LIGHT_SIZE = 15,
    LIGHT_COLOR_BYTES = 6,
    LIGHT_DIRECTION_Y = 7,
    LIGHT_UPWARD = 0x7F,

    CAMERA_PARENT = 0x00,
    CAMERA_FIELD_OF_VIEW = 0x04,
    CAMERA_ASPECT = 0x08,
    CAMERA_NEAR = 0x0C,
    CAMERA_FAR = 0x10,
    CAMERA_PERSPECTIVE_SCALE = 0x14,
    CAMERA_EYE = 0x18,
    CAMERA_TARGET = 0x24,
    CAMERA_UP = 0x30,
    CAMERA_PERSPECTIVE_NORMAL = 0x3C,
    CAMERA_VIEW_PROJECTION = 0x40,
    CAMERA_PROJECTION = 0x80,
    CAMERA_VIEW = 0xC0,
    CAMERA_FIELD_100 = 0x100,
    CAMERA_LIST = 0x10C,
    CAMERA_LIST_LENGTH = 100,
    CAMERA_NEXT = 0x29C,

    NODE_POSITION = 0x38,
    NODE_ROTATION = 0x44,
    NODE_SCALE = 0x50,
    NODE_MATRIX = 0x5C,
    NODE_NEXT_ROOT = 0xA8,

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
    const gpr lights = ctx->r4;
    const uint8_t ambient[] = {(uint8_t)ctx->r5, (uint8_t)ctx->r6, (uint8_t)ctx->r7};
    for (int copy = 0; copy < 2; ++copy) {
        for (int i = 0; i < 3; ++i) MEM_B(copy * 4 + i, lights) = ambient[i];
        MEM_B(copy * 4 + 3, lights) = 0;
    }
    for (int light = 0; light < 2; ++light) {
        const gpr out = ADD32(lights, 8 + light * 0x10);
        const gpr arguments = ADD32(ctx->r29, 0x10 + light * 0x18);
        for (int i = 0; i < 3; ++i) {
            const uint8_t color = MEM_BU(i * 4 + 3, arguments);
            MEM_B(i, out) = color;
            MEM_B(i + 4, out) = color;
            MEM_B(i + 8, out) = MEM_BU(0xC + i * 4 + 3, arguments);
        }
        MEM_B(3, out) = 0;
        MEM_B(7, out) = 0;
        MEM_B(11, out) = 0;
    }
}

static void set_fog(uint8_t* rdram, gpr scene, uint32_t index, uint32_t color, int32_t near, int32_t far) {
    const gpr fog = ADD32(scene, SCENE_FOG + index * FOG_SIZE);
    for (int i = 0; i < 4; ++i) MEM_B(i, fog) = (int8_t)(color >> (24 - i * 8));
    MEM_W(FOG_NEAR, fog) = near;
    MEM_W(FOG_FAR, fog) = far;
}

void aero_set_scene_fog(uint8_t* rdram, recomp_context* ctx) {
    const gpr colors = ctx->r29;
    const uint32_t color = aero_rgba(MEM_BU(0x13, colors), MEM_BU(0x17, colors), MEM_BU(0x1B, colors),
                                     MEM_BU(0x1F, colors));
    set_fog(rdram, ctx->r4, (uint32_t)ctx->r5 & 1, color, (int32_t)ctx->r6, (int32_t)ctx->r7);
}

void aero_init_scene(uint8_t* rdram, recomp_context* ctx) {
    const gpr scene = ctx->r4;
    MEM_H(SCENE_VISIBLE, scene) = 1;
    MEM_W(SCENE_TRANSITION, scene) = 0;
    MEM_W(SCENE_FIELD_08, scene) = SCENE_FIELD_08_DEFAULT;
    MEM_W(SCENE_FIELD_0C, scene) = SCENE_WORD_DEFAULT;
    MEM_H(SCENE_MATERIAL, scene) = 0;
    for (int i = 0; i < 4; ++i) MEM_B(SCENE_COLOR + i, scene) = 0;
    MEM_W(SCENE_CAMERAS, scene) = 0;
    MEM_W(SCENE_ROOTS, scene) = 0;
    MEM_B(SCENE_FADES, scene) = -1;
    MEM_B(SCENE_FADES + 1, scene) = -1;
    MEM_W(SCENE_FIELD_248, scene) = 0;
    for (int i = 0; i < LAYER_COUNT; ++i) {
        const gpr layer = ADD32(scene, SCENE_LAYERS + i * LAYER_SIZE);
        MEM_B(LAYER_ENABLED, layer) = 0;
        MEM_W(LAYER_FIELD_04, layer) = SCENE_WORD_DEFAULT;
        for (int object = 0; object < 4; ++object) MEM_W(LAYER_OBJECTS + object * 4, layer) = 0;
        MEM_B(LAYER_FADE_IN, layer) = -1;
        MEM_B(LAYER_FADE_OUT, layer) = -1;
        MEM_W(LAYER_FIELD_34, layer) = 0;
        for (int half = 0; half < 4; ++half) MEM_H(0x18 + half * 2, layer) = 0;
    }
    for (int i = 0; i < FOG_COUNT; ++i) {
        set_fog(rdram, scene, (uint32_t)i, 0xFFFFFFFFu, FOG_DEFAULT_NEAR, FOG_DEFAULT_FAR);
    }
    for (int i = 0; i < LIGHT_COUNT; ++i) {
        const gpr light = ADD32(scene, SCENE_LIGHTS + i * LIGHT_SIZE);
        for (int byte = 0; byte < LIGHT_COLOR_BYTES; ++byte) MEM_B(byte, light) = -1;
        MEM_B(LIGHT_DIRECTION_Y - 1, light) = 0;
        MEM_B(LIGHT_DIRECTION_Y, light) = LIGHT_UPWARD;
        MEM_B(LIGHT_DIRECTION_Y + 1, light) = 0;
    }
}

void aero_enable_layer(uint8_t* rdram, recomp_context* ctx) {
    const gpr layer = ADD32(ctx->r4, SCENE_LAYERS + (int32_t)ctx->r5 % LAYER_COUNT * LAYER_SIZE);
    const gpr viewport = ADD32(layer, LAYER_VIEWPORT);
    MEM_B(LAYER_ENABLED, layer) = MEM_BU(LAYER_ENABLED, layer) | 1;
    MEM_H(0, viewport) = (int16_t)ctx->r6;
    MEM_H(2, viewport) = (int16_t)ctx->r7;
    MEM_H(4, viewport) = VIEWPORT_DEPTH;
    MEM_H(6, viewport) = MEM_H(0x12, ctx->r29);
    MEM_H(8, viewport) = MEM_H(0x16, ctx->r29);
    MEM_H(10, viewport) = VIEWPORT_DEPTH;
}

static void update_camera(uint8_t* rdram, recomp_context* ctx, gpr camera) {
    enum { FRAME = 0x40 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr projection = ADD32(camera, CAMERA_PROJECTION);
    MEM_W(0x10, ctx->r29) = MEM_W(CAMERA_NEAR, camera);
    MEM_W(0x14, ctx->r29) = MEM_W(CAMERA_FAR, camera);
    MEM_W(0x18, ctx->r29) = MEM_W(CAMERA_PERSPECTIVE_SCALE, camera);
    aero_guest_call(rdram, ctx, AERO_PERSPECTIVE_F, projection, ADD32(camera, CAMERA_PERSPECTIVE_NORMAL),
                    MEM_W(CAMERA_FIELD_OF_VIEW, camera), MEM_W(CAMERA_ASPECT, camera));
    const AeroMatrix view = aero_look_at_matrix(aero_guest_load_vector(rdram, camera, CAMERA_EYE),
                                                aero_guest_load_vector(rdram, camera, CAMERA_TARGET),
                                                aero_guest_load_vector(rdram, camera, CAMERA_UP));
    aero_guest_store_matrix(rdram, ADD32(camera, CAMERA_VIEW), &view);
    const AeroMatrix perspective = aero_guest_load_matrix(rdram, projection);
    const AeroMatrix combined = aero_multiply_matrix(&view, &perspective);
    aero_guest_store_matrix(rdram, ADD32(camera, CAMERA_VIEW_PROJECTION), &combined);
    ctx->r29 = caller_stack;
}

void aero_update_camera_matrices(uint8_t* rdram, recomp_context* ctx) {
    update_camera(rdram, ctx, ctx->r4);
}

void aero_init_camera(uint8_t* rdram, recomp_context* ctx) {
    const gpr camera = ctx->r4;
    MEM_W(CAMERA_PARENT, camera) = (int32_t)ctx->r5;
    aero_guest_store_f32(rdram, camera, CAMERA_FIELD_OF_VIEW, 60.0f);
    aero_guest_store_f32(rdram, camera, CAMERA_ASPECT, 4.0f / 3.0f);
    aero_guest_store_f32(rdram, camera, CAMERA_NEAR, 5.0f);
    aero_guest_store_f32(rdram, camera, CAMERA_FAR, 1500.0f);
    aero_guest_store_f32(rdram, camera, CAMERA_PERSPECTIVE_SCALE, 1.0f);
    aero_guest_store_vector(rdram, camera, CAMERA_EYE, (AeroVector){0.0f, 0.0f, 100.0f});
    aero_guest_store_vector(rdram, camera, CAMERA_TARGET, (AeroVector){0.0f, 0.0f, 0.0f});
    aero_guest_store_vector(rdram, camera, CAMERA_UP, (AeroVector){0.0f, 1.0f, 0.0f});
    update_camera(rdram, ctx, camera);
    for (int i = 0; i < 3; ++i) MEM_W(CAMERA_FIELD_100 + i * 4, camera) = 0;
    MEM_W(CAMERA_NEXT, camera) = 0;
    for (int i = 0; i < CAMERA_LIST_LENGTH; ++i) MEM_W(CAMERA_LIST + i * 4, camera) = 0;
}

void aero_link_scene_object(uint8_t* rdram, recomp_context* ctx) {
    const gpr scene = ctx->r4;
    const gpr object = ctx->r5;
    const int32_t head = (int32_t)ctx->r6 == 0 ? SCENE_CAMERAS : SCENE_ROOTS;
    const int32_t next = (int32_t)ctx->r6 == 0 ? CAMERA_NEXT : NODE_NEXT_ROOT;
    MEM_W(next, object) = MEM_W(head, scene);
    MEM_W(head, scene) = (int32_t)object;
}

void aero_unlink_scene_object(uint8_t* rdram, recomp_context* ctx) {
    const gpr scene = ctx->r4;
    const int32_t head = (int32_t)ctx->r6 == 0 ? SCENE_CAMERAS : SCENE_ROOTS;
    const int32_t next = (int32_t)ctx->r6 == 0 ? CAMERA_NEXT : NODE_NEXT_ROOT;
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
    const float scale[] = {aero_guest_load_f32(rdram, node, NODE_SCALE), aero_guest_load_f32(rdram, node, NODE_SCALE + 4),
                           aero_guest_load_f32(rdram, node, NODE_SCALE + 8)};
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

void aero_update_node_matrix_2(uint8_t* rdram, recomp_context* ctx) { update_node_matrix(rdram, ctx->r4, AERO_ROTATE_2); }
void aero_update_node_matrix_4(uint8_t* rdram, recomp_context* ctx) { update_node_matrix(rdram, ctx->r4, AERO_ROTATE_4); }
void aero_update_node_matrix_5(uint8_t* rdram, recomp_context* ctx) { update_node_matrix(rdram, ctx->r4, AERO_ROTATE_5); }

void aero_draw_solid_rectangle(uint8_t* rdram, recomp_context* ctx) {
    enum { UNIT_STEP = 0x04000400 };
    AeroDisplayList list = {rdram, MEM_W(0, ctx->r4)};
    const gpr color = ADD32(SOLID_COLORS, (uint32_t)MEM_W(0x14, ctx->r29) * 3);
    aero_gfx_pipe_sync(&list);
    aero_gfx(&list, 0xBA001402u, 0);
    aero_gfx(&list, 0xB900031Du, 0x00504340u);
    aero_gfx(&list, 0xBA000402u, 0x30);
    aero_gfx(&list, 0xFCFFFFFFu, 0xFFFDF6FBu);
    aero_gfx(&list, 0xFA000000u, aero_rgba(MEM_BU(0, color), MEM_BU(1, color), MEM_BU(2, color),
                                            MEM_BU(0x1B, ctx->r29)));
    aero_gfx_texture_rectangle(&list, (int32_t)ctx->r5, (int32_t)ctx->r6, (int32_t)ctx->r7,
                               MEM_HU(0x12, ctx->r29), 0, UNIT_STEP);
    aero_gfx_pipe_sync(&list);
    MEM_W(0, ctx->r4) = (int32_t)list.cursor;
}

void aero_draw_frame_wipe(uint8_t* rdram, recomp_context* ctx) {
    enum { UNIT_STEP = 0x04000400 };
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
        edges[i] = (uint16_t)aero_float_to_u32((float)MEM_HU(WIPE_FROM + i * 2, wipe) * left_over +
                                               (float)MEM_HU(WIPE_TO + i * 2, wipe) * done);
    }
    const int32_t left = edges[0], top = edges[1], right = edges[2], bottom = edges[3];

    AeroDisplayList list = {rdram, MEM_W(0, ctx->r4)};
    aero_gfx_pipe_sync(&list);
    aero_gfx(&list, 0xBA001402u, 0);
    aero_gfx(&list, 0xB900031Du, 0x00404240u);
    aero_gfx(&list, 0xFCFFFFFFu, 0xFFFDF6FBu);
    aero_gfx(&list, 0xFA000000u, aero_rgba(MEM_BU(WIPE_COLOR, wipe), MEM_BU(WIPE_COLOR + 1, wipe),
                                            MEM_BU(WIPE_COLOR + 2, wipe), MEM_BU(WIPE_COLOR + 3, wipe)));
    aero_gfx(&list, 0xBA000402u, 0x30);
    aero_gfx_texture_rectangle(&list, left, top, right, top + MEM_BU(WIPE_BORDER, wipe), 0, UNIT_STEP);
    aero_gfx_texture_rectangle(&list, left, bottom - MEM_BU(WIPE_BORDER, wipe), right, bottom, 0, UNIT_STEP);
    aero_gfx_texture_rectangle(&list, left, top, left + MEM_BU(WIPE_BORDER, wipe), bottom, 0, UNIT_STEP);
    aero_gfx_texture_rectangle(&list, right - MEM_BU(WIPE_BORDER, wipe), top, right, bottom, 0, UNIT_STEP);
    aero_gfx_pipe_sync(&list);
    MEM_W(0, ctx->r4) = (int32_t)list.cursor;
    ctx->r2 = 0;
}

void aero_draw_backdrop(uint8_t* rdram, recomp_context* ctx) {
    enum { UNIT_STEP = 0x04000400, TILE_LINE = 0x2000, LOAD_TILE = 7 };
    AeroDisplayList list = {rdram, MEM_W(0, ctx->r4)};
    aero_gfx_pipe_sync(&list);
    aero_gfx(&list, 0xBA001402u, 0);
    aero_gfx(&list, 0xBB000001u, 0x08000800u);
    aero_gfx(&list, 0xBA000E02u, 0);
    aero_gfx(&list, 0xBA001301u, 0);
    aero_gfx(&list, 0xB900031Du, 0x00504340u);
    aero_gfx(&list, 0xFCFFFFFFu, 0xFFFCF67Bu);
    aero_gfx(&list, 0xFA000000u, 0xFFFFFF00u | ((uint32_t)ctx->r6 & 0xFF));
    for (int row = 0; row < BACKDROP_ROWS; ++row) {
        const int32_t top = BACKDROP_TOP + row * BACKDROP_TILE;
        const int32_t bottom = top + BACKDROP_TILE;
        for (int column = 0; column < BACKDROP_COLUMNS; ++column) {
            const int32_t left = BACKDROP_LEFT + column * BACKDROP_TILE_WIDTH;
            const int32_t right = left + BACKDROP_TILE_WIDTH;
            const uint32_t first = aero_rectangle_corner(left, top);
            const uint32_t last = aero_rectangle_corner(right - 1, bottom - 1);
            aero_gfx(&list, 0xFD10013Fu, (uint32_t)ctx->r5);
            aero_gfx(&list, 0xF5100000u | TILE_LINE, LOAD_TILE << 24 | 0x00080200u);
            aero_gfx(&list, 0xE6000000u, 0);
            aero_gfx(&list, 0xF4000000u | first, LOAD_TILE << 24 | last);
            aero_gfx_pipe_sync(&list);
            aero_gfx(&list, 0xF5100000u | TILE_LINE, 0x00080200u);
            aero_gfx(&list, 0xF2000000u | first, last);
            aero_gfx_texture_rectangle(&list, left, top, right, bottom,
                                       (uint32_t)left << 21 | ((uint32_t)top << 5 & 0xFFFF), UNIT_STEP);
        }
    }
    MEM_W(0, ctx->r4) = (int32_t)list.cursor;
}

void aero_ignore_camera_argument(uint8_t* rdram, recomp_context* ctx) { (void)rdram; (void)ctx; }

#include "aero_guest.h"
#include "aero_port_seams.h"

#define DISPLAY_LIST_HOLDER AERO_GUEST(0x8016C508u, 0x80169508u)
#define LIGHT_TABLE         AERO_GUEST(0x8016C50Cu, 0x8016950Cu)
#define MATRIX_CURSOR       AERO_GUEST(0x8016C510u, 0x80169510u)
#define PROJECTION_CURSOR   AERO_GUEST(0x8016C514u, 0x80169514u)
#define HUD_STATE           AERO_GUEST(0x8019DDF0u, 0x8019ADF0u)
#define FACING_MATRIX       AERO_GUEST(0x8019DCF0u, 0x8019ACF0u)
#define UPRIGHT_MATRIX      AERO_GUEST(0x8019DD70u, 0x8019AD70u)
#define ROOT_MATRIX         AERO_GUEST(0x80097130u, 0x80094A10u)
#define ANGLE_SCALES        AERO_GUEST(0x800971E0u, 0x80094AC0u)
#define SCENE_PHASE         AERO_GUEST(0x8013FF88u, 0x8013D008u)
#define RACE_STATE          AERO_GUEST(0x8013FC88u, 0x8013CD08u)
#define RACE_SETUP          AERO_GUEST(0x8013FF90u, 0x8013D010u)
#define PAUSING_PLAYER      AERO_GUEST(0x8008B210u, 0x8008ADC0u)

enum {
    STATE_MATERIAL = 0x10,
    STATE_COLOR = 0x12,
    STATE_LIGHT = 0x16,
    STATE_LAYERS = 0x18,
    STATE_FOG = 0xF8,
    STATE_LIGHT_SETTINGS = 0x110,
    STATE_OBJECTS = 0x23C,
    STATE_ROOTS = 0x240,
    STATE_FRAME = 0x24C,
    LAYER_SIZE = 0x38,
    FOG_SIZE = 12,
    FOG_NEAR = 4,
    FOG_FAR = 8,

    NODE_FLAGS = 0x04,
    NODE_MATERIAL = 0x06,
    NODE_BILLBOARD = 0x08,
    NODE_FOG = 0x09,
    NODE_LIGHT = 0x0A,
    NODE_COLOR = 0x34,
    NODE_TRANSLATION = 0x38,
    NODE_SCALE = 0x50,
    NODE_MATRIX = 0x5C,
    NODE_MATRIX_POINTER = 0x9C,
    NODE_CHILD = 0xA0,
    NODE_NEXT = 0xA4,
    NODE_NEXT_ROOT = 0xA8,
    NODE_DISPLAY_LISTS = 0xAC,
    NODE_DISPLAY_LIST_COUNT = 3,

    NODE_DRAWN = 0x01,
    NODE_HAS_MATRIX = 0x02,
    NODE_CUSTOM_COLOR = 0x10,
    NODE_GENERATED_TEXTURE = 0x20,
    NODE_HIDDEN = 0x100,

    BILLBOARD_FACING = 1,
    BILLBOARD_UPRIGHT = 4,

    OBJECT_EYE = 0x18,
    OBJECT_TARGET = 0x24,
    OBJECT_MATRIX = 0x40,
    OBJECT_PROJECTION = 0x100,
    OBJECT_NEXT = 0x29C,

    LIGHT_COUNT = 20,
    LIGHT_SETTING_SIZE = 15,
    LIGHT_RECORD_SIZE = 0x28,
    FRAME_LIGHTS = 0x98,
    MATRIX_SIZE = 0x40,

    LAYER_VIEWPORT_SCALE = 0x08,
    LAYER_VIEWPORT_OFFSET = 0x0E,
    LAYER_FADE_IN = 0x30,
    LAYER_FADE_OUT = 0x31,
    FRAME_VIEWPORTS = 0x58,
    VIEWPORT_SIZE = 0x10,
};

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
    for (int32_t i = 0; i < 4 && equal; ++i) {
        equal = MEM_BU(i, ctx->r4) == MEM_BU(i, ctx->r5);
    }
    ctx->r2 = equal;
}

void aero_emit_geometry_mode(uint8_t* rdram, recomp_context* ctx) {
    enum {
        G_ZBUFFER = 0x1, G_SHADE = 0x4, G_SHADING_SMOOTH = 0x200, G_FOG = 0x10000,
        G_LIGHTING = 0x20000, G_CULL_FRONT = 0x1000, G_CULL_BACK = 0x2000,
    };
    const uint32_t material = (uint16_t)ctx->r4;
    uint32_t mode = 0;
    if ((material & 0x80) != 0) mode |= G_ZBUFFER;
    if ((material & 0x40) != 0) mode |= G_FOG;
    switch (material & 0x300) {
        case 0x000: mode |= G_CULL_BACK; break;
        case 0x200: mode |= G_CULL_FRONT; break;
        case 0x300: mode |= G_CULL_FRONT | G_CULL_BACK; break;
        default: break;
    }
    switch (material & 0x1C00) {
        case 0x0400: mode |= G_SHADE; break;
        case 0x0800: mode |= G_LIGHTING | G_SHADE; break;
        case 0x1400: mode |= G_SHADING_SMOOTH | G_SHADE; break;
        case 0x1800: mode |= G_LIGHTING | G_SHADING_SMOOTH | G_SHADE; break;
        default: break;
    }
    emit(rdram, 0xB6000000u, 0x001F3205u);
    emit(rdram, 0xB7000000u, mode);
}

void aero_select_material(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME_SIZE = 0x18 };
    const gpr caller_stack = ctx->r29;
    const uint16_t material = (uint16_t)ctx->r4;
    ctx->r29 = ADD32(caller_stack, -FRAME_SIZE);
    emit(rdram, 0xE7000000u, 0);
    emit(rdram, 0xBA001301u, 0x00080000u);
    ctx->r4 = material;
    AERO_CALL(0x800216E0u, 0x800220D8u);
    ctx->r4 = material;
    AERO_CALL(0x800217F4u, 0x800221ECu);
    ctx->r29 = caller_stack;
}

void aero_build_layer_viewport(uint8_t* rdram, recomp_context* ctx) {
    const int32_t index = (int32_t)ctx->r5;
    const gpr viewport = ADD32(ctx->r4, FRAME_VIEWPORTS + index * VIEWPORT_SIZE);
    const gpr layer = ADD32(HUD_STATE, STATE_LAYERS + index * LAYER_SIZE);
    for (int32_t axis = 0; axis < 6; axis += 2) {
        MEM_H(axis, viewport) = MEM_H(LAYER_VIEWPORT_SCALE + axis, layer);
        MEM_H(8 + axis, viewport) = MEM_H(LAYER_VIEWPORT_OFFSET + axis, layer);
    }
    MEM_H(6, viewport) = 0;
    MEM_H(14, viewport) = 0;
}

void aero_orient_billboards(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME_SIZE = 0x38, FRAME_DIRECTION = 0x2C, PITCH_SCALE = 0, YAW_SCALE = 8 };
    const gpr caller_stack = ctx->r29;
    const gpr object = ctx->r4;
    ctx->r29 = ADD32(caller_stack, -FRAME_SIZE);
    const gpr direction = ADD32(ctx->r29, FRAME_DIRECTION);
    for (int32_t axis = 0; axis < 12; axis += 4) {
        aero_guest_store_f32(rdram, direction, axis,
                             load(rdram, object, OBJECT_EYE + axis) -
                             load(rdram, object, OBJECT_TARGET + axis));
    }
    ctx->r4 = direction;
    AERO_CALL(0x80024240u, 0x80024DE0u);

    const float height = -load(rdram, direction, 4);
    ctx->f12.fl = 1.0f - height * height;
    AERO_CALL(0x8006ADF0u, 0x8006B880u);
    ctx->f12.fl = -load(rdram, direction, 4) / ctx->f0.fl;
    AERO_CALL(0x80023C90u, 0x80024800u);
    const float pitch = (float)((double)ctx->f0.fl *
                                aero_guest_load_f64(rdram, ANGLE_SCALES, PITCH_SCALE));
    ctx->f12.fl = load(rdram, direction, 0);
    ctx->f14.fl = load(rdram, direction, 8);
    AERO_CALL(0x80023E7Cu, 0x800249FCu);
    const float yaw = (float)((double)ctx->f0.fl *
                              aero_guest_load_f64(rdram, ANGLE_SCALES, YAW_SCALE));

    aero_guest_call(rdram, ctx, AERO_ADDR(0x80024E60u, 0x80025A70u), FACING_MATRIX,
                    float_argument(pitch), float_argument(yaw), 0);
    aero_guest_store_f32(rdram, ctx->r29, 0x10, 0.0f);
    aero_guest_call(rdram, ctx, AERO_ADDR(0x8006B7F0u, 0x8006C630u), UPRIGHT_MATRIX,
                    float_argument(yaw), float_argument(0.0f), float_argument(1.0f));
    ctx->r29 = caller_stack;
}

static void build_light(uint8_t* rdram, recomp_context* ctx, int32_t index) {
    enum { FIRST_STACK_SETTING = 3, STACK_ARGUMENTS = 0x10 };
    static const uint8_t is_signed[LIGHT_SETTING_SIZE] = {0, 0, 0, 0, 0, 0, 1, 1, 1, 0, 0, 0, 1, 1, 1};
    const gpr settings = ADD32(HUD_STATE, STATE_LIGHT_SETTINGS + index * LIGHT_SETTING_SIZE);
    for (int32_t i = FIRST_STACK_SETTING; i < LIGHT_SETTING_SIZE; ++i) {
        MEM_W(STACK_ARGUMENTS + (i - FIRST_STACK_SETTING) * 4, ctx->r29) =
            is_signed[i] ? MEM_B(i, settings) : MEM_BU(i, settings);
    }
    aero_guest_call(rdram, ctx, AERO_ADDR(0x80020190u, 0x80020AB0u),
                    ADD32(MEM_W(STATE_FRAME, HUD_STATE), FRAME_LIGHTS + index * LIGHT_RECORD_SIZE),
                    MEM_BU(0, settings), MEM_BU(1, settings), MEM_BU(2, settings));
}

void aero_prepare_render_frame(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME_SIZE = 0x58 };
    const gpr caller_stack = ctx->r29;
    const gpr state = HUD_STATE;
    ctx->r29 = ADD32(caller_stack, -FRAME_SIZE);
    gpr object = MEM_W(STATE_OBJECTS, state);
    MEM_W(STATE_FRAME, state) = (int32_t)ctx->r4;
    while (object != 0) {
        MEM_W(OBJECT_PROJECTION, object) = MEM_W(0, PROJECTION_CURSOR);
        MEM_W(0, PROJECTION_CURSOR) = (int32_t)ADD32(MEM_W(0, PROJECTION_CURSOR), MATRIX_SIZE);
        ctx->r4 = ADD32(object, OBJECT_MATRIX);
        ctx->r5 = MEM_W(OBJECT_PROJECTION, object);
        AERO_CALL(0x8006C230u, 0x8006CFF0u);
        object = MEM_W(OBJECT_NEXT, object);
    }
    for (gpr root = MEM_W(STATE_ROOTS, state); root != 0; root = MEM_W(NODE_NEXT_ROOT, root)) {
        ctx->r4 = ROOT_MATRIX;
        ctx->r5 = root;
        AERO_CALL(0x800226ACu, 0x800230F4u);
    }
    for (int32_t i = 0; i < LIGHT_COUNT; ++i) {
        build_light(rdram, ctx, i);
    }
    ctx->r29 = caller_stack;
}

static void build_node_matrix(uint8_t* rdram, recomp_context* ctx, gpr parent, gpr node, gpr world) {
    ctx->r4 = world;
    AERO_CALL(0x8006C330u, 0x8006D0F0u);
    if ((MEM_HU(NODE_FLAGS, node) & NODE_HAS_MATRIX) == 0) return;
    if (is_billboard(rdram, node)) {
        MEM_W(NODE_MATRIX_POINTER, node) = 0;
        ctx->r4 = parent;
        ctx->r5 = ADD32(node, NODE_MATRIX);
        AERO_CALL(0x800241F0u, 0x80024D90u);
        return;
    }
    MEM_W(NODE_MATRIX_POINTER, node) = MEM_W(0, MATRIX_CURSOR);
    MEM_W(0, MATRIX_CURSOR) = (int32_t)ADD32(MEM_W(0, MATRIX_CURSOR), MATRIX_SIZE);
    ctx->r4 = ADD32(node, NODE_MATRIX);
    ctx->r5 = parent;
    ctx->r6 = world;
    AERO_CALL(0x80024370u, 0x80024F00u);
    ctx->r4 = world;
    ctx->r5 = MEM_W(NODE_MATRIX_POINTER, node);
    AERO_CALL(0x8006C230u, 0x8006CFF0u);
}

void aero_build_node_matrices(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME_SIZE = 0xE8, FRAME_WORLD_MATRIX = 0xA8 };
    const gpr caller_stack = ctx->r29;
    const gpr parent = ctx->r4;
    const gpr node = ctx->r5;
    ctx->r29 = ADD32(caller_stack, -FRAME_SIZE);
    if ((MEM_HU(NODE_FLAGS, node) & NODE_HIDDEN) == 0) {
        const gpr world = ADD32(ctx->r29, FRAME_WORLD_MATRIX);
        build_node_matrix(rdram, ctx, parent, node, world);
        const int32_t child = MEM_W(NODE_CHILD, node);
        if (child != 0) {
            ctx->r4 = world;
            ctx->r5 = child;
            AERO_CALL(0x800226ACu, 0x800230F4u);
        }
    }
    const int32_t next = MEM_W(NODE_NEXT, node);
    if (next != 0) {
        ctx->r4 = parent;
        ctx->r5 = next;
        AERO_CALL(0x800226ACu, 0x800230F4u);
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

    aero_guest_call(rdram, ctx, AERO_ADDR(0x8006ABB0u, 0x8006B640u), scale,
                    MEM_W(NODE_SCALE, node), MEM_W(NODE_SCALE + 4, node), MEM_W(NODE_SCALE + 8, node));
    const uint8_t billboard = MEM_BU(NODE_BILLBOARD, node);
    if (billboard == BILLBOARD_FACING || billboard == BILLBOARD_UPRIGHT) {
        aero_guest_call(rdram, ctx, AERO_ADDR(0x80024370u, 0x80024F00u), scale,
                        billboard == BILLBOARD_FACING ? FACING_MATRIX : UPRIGHT_MATRIX, result, 0);
    }
    aero_guest_call(rdram, ctx, AERO_ADDR(0x8006B750u, 0x8006C590u), translation,
                    MEM_W(NODE_TRANSLATION, node), MEM_W(NODE_TRANSLATION + 4, node),
                    MEM_W(NODE_TRANSLATION + 8, node));
    aero_guest_call(rdram, ctx, AERO_ADDR(0x8006C0C0u, 0x8006CE80u), result, translation, result, 0);
    aero_guest_call(rdram, ctx, AERO_ADDR(0x8006C0C0u, 0x8006CE80u), result,
                    ADD32(node, NODE_MATRIX), result, 0);
    ctx->r4 = result;
    ctx->r5 = MEM_W(0, MATRIX_CURSOR);
    AERO_CALL(0x8006C230u, 0x8006CFF0u);
    emit(rdram, 0x01020040u, (uint32_t)MEM_W(0, MATRIX_CURSOR));
    MEM_W(0, MATRIX_CURSOR) = (int32_t)ADD32(MEM_W(0, MATRIX_CURSOR), MATRIX_SIZE);
    ctx->r29 = caller_stack;
}

static void draw_node_color(uint8_t* rdram, recomp_context* ctx, gpr node) {
    ctx->r4 = ADD32(HUD_STATE, STATE_COLOR);
    ctx->r5 = ADD32(node, NODE_COLOR);
    AERO_CALL(0x80020EA8u, 0x80021888u);
    if (ctx->r2 != 0) return;
    emit(rdram, 0xFB000000u, (uint32_t)MEM_W(NODE_COLOR, node));
    for (int32_t i = 0; i < 4; ++i) {
        MEM_B(STATE_COLOR + i, HUD_STATE) = MEM_B(NODE_COLOR + i, node);
    }
}

static void draw_node_light(uint8_t* rdram, gpr node) {
    const int32_t light = MEM_B(NODE_LIGHT, node);
    if (light < 0 || light >= LIGHT_COUNT || MEM_B(STATE_LIGHT, HUD_STATE) == light) return;
    const uint32_t record = (uint32_t)MEM_W(0, LIGHT_TABLE) + (uint32_t)light * LIGHT_RECORD_SIZE;
    MEM_B(STATE_LIGHT, HUD_STATE) = (int8_t)light;
    emit(rdram, 0xBC000002u, 0x80000060u);
    emit(rdram, 0x03860010u, record + 8);
    emit(rdram, 0x03880010u, record + 0x18);
    emit(rdram, 0x038A0010u, record);
}

static void draw_node_fog(uint8_t* rdram, gpr node) {
    enum { FOG_RANGE = 128000 };
    const int32_t index = MEM_B(NODE_FOG, node);
    if (index < 0) return;
    const gpr fog = ADD32(HUD_STATE, STATE_FOG + index * FOG_SIZE);
    const uint32_t near = (uint32_t)MEM_W(FOG_NEAR, fog);
    const uint32_t range = (uint32_t)MEM_W(FOG_FAR, fog) - near;
    if (range == 0) {
        do_break(AERO_ADDR(0x80022E74u, 0x80023940u));
        return;
    }
    const uint32_t offset = ((0u - near) << 8) + FOG_RANGE;
    emit(rdram, 0xBC000008u, ((offset / range) & 0xFFFF) | ((FOG_RANGE / range) << 16));
    emit(rdram, 0xF8000000u, (uint32_t)MEM_W(0, fog));
}

static void draw_node(uint8_t* rdram, recomp_context* ctx, gpr node) {
    if ((MEM_HU(NODE_FLAGS, node) & NODE_DRAWN) != 0 &&
        MEM_HU(STATE_MATERIAL, HUD_STATE) != MEM_HU(NODE_MATERIAL, node)) {
        ctx->r4 = MEM_HU(NODE_MATERIAL, node);
        AERO_CALL(0x80021674u, 0x80022064u);
        MEM_H(STATE_MATERIAL, HUD_STATE) = MEM_H(NODE_MATERIAL, node);
    }
    if ((MEM_HU(NODE_FLAGS, node) & NODE_CUSTOM_COLOR) != 0) {
        draw_node_color(rdram, ctx, node);
    }
    draw_node_light(rdram, node);
    draw_node_fog(rdram, node);
    if ((MEM_HU(NODE_FLAGS, node) & NODE_GENERATED_TEXTURE) != 0) {
        ctx->r4 = node;
        AERO_CALL(0x800230C8u, 0x80023BD8u);
    }
    if (MEM_W(NODE_MATRIX_POINTER, node) != 0) {
        emit(rdram, 0x01020040u, (uint32_t)MEM_W(NODE_MATRIX_POINTER, node));
    } else if (is_billboard(rdram, node)) {
        ctx->r4 = node;
        AERO_CALL(0x80022FD0u, 0x80023ADCu);
    }
    for (int32_t i = 0; i < NODE_DISPLAY_LIST_COUNT; ++i) {
        const int32_t display_list = MEM_W(NODE_DISPLAY_LISTS + i * 4, node);
        if (display_list != 0) {
            emit(rdram, 0x06000000u, (uint32_t)display_list);
        }
    }
    const int32_t child = MEM_W(NODE_CHILD, node);
    if (child != 0) {
        ctx->r4 = child;
        AERO_CALL(0x80022C30u, 0x80023700u);
    }
}

void aero_draw_node_tree(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME_SIZE = 0x40 };
    const gpr caller_stack = ctx->r29;
    gpr node = ctx->r4;
    ctx->r29 = ADD32(caller_stack, -FRAME_SIZE);
    do {
        if ((MEM_HU(NODE_FLAGS, node) & NODE_HIDDEN) == 0) {
            draw_node(rdram, ctx, node);
        }
        node = MEM_W(NODE_NEXT, node);
    } while (node != 0);
    ctx->r29 = caller_stack;
}

static void shade_screen(uint8_t* rdram, recomp_context* ctx, gpr cursor, int32_t alpha) {
    MEM_W(0x10, ctx->r29) = 239;
    MEM_W(0x14, ctx->r29) = 0;
    MEM_W(0x18, ctx->r29) = alpha;
    aero_guest_call(rdram, ctx, AERO_ADDR(0x80020EFCu, 0x800218E8u), cursor, 0, 0, 319);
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
    enum { BLINK_FRAMES = 20 };
    if ((uint32_t)MEM_W(0, RACE_STATE) % BLINK_FRAMES < BLINK_FRAMES / 2) return;
    const int pinned = aero_ws_pin_left_begin(rdram, cursor);
    ctx->r4 = 0x20;
    ctx->r5 = 0x20;
    AERO_CALL(0x8001F6B4u, 0x8001FF64u);
    if (!AERO_IS_JP) {
        aero_guest_call(rdram, ctx, 0x8001F75Cu, 0xFF, 0xFF, 0xFF, 0xFF);
    }
    ctx->r4 = cursor;
    ctx->r5 = AERO_GUEST(0x80096BA0u, 0x80094480u);
    ctx->r6 = AERO_GUEST(0x8008C31Cu, 0x8008BEBCu);
    AERO_CALL(0x8001F790u, 0x80020048u);
    aero_ws_pin_left_end(rdram, cursor, pinned);
}

void aero_draw_layer_overlays(uint8_t* rdram, recomp_context* ctx) {
    enum {
        FRAME_SIZE = 0x40, FRAME_CURSOR = 0x3C, PHASE_PAUSED = 4, PAUSE_ALPHA = 150,
        MODE_VERSUS = 5, MODE_DEMO = 6, RACE_FLAG_DEMO = 0x1000,
        PAUSE_MENU_SINGLE = 4, PAUSE_MENU_PLAYER_1 = 1, PAUSE_MENU_PLAYER_2 = 8,
    };
    const gpr caller_stack = ctx->r29;
    const gpr holder = ctx->r4;
    const gpr layer = ctx->r5;
    ctx->r29 = ADD32(caller_stack, -FRAME_SIZE);
    const gpr cursor = ADD32(ctx->r29, FRAME_CURSOR);
    MEM_W(0, cursor) = MEM_W(0, holder);

    const int32_t index = ((int32_t)SUB32(layer, HUD_STATE) - STATE_LAYERS) / LAYER_SIZE;
    if (MEM_W(0, SCENE_PHASE) == PHASE_PAUSED && index == MEM_H(0, PAUSING_PLAYER)) {
        int32_t menu = PAUSE_MENU_SINGLE;
        if (MEM_B(0, RACE_SETUP) == MODE_VERSUS) {
            menu = index == 0 ? PAUSE_MENU_PLAYER_1 : PAUSE_MENU_PLAYER_2;
        }
        shade_screen(rdram, ctx, cursor, PAUSE_ALPHA);
        ctx->r4 = cursor;
        ctx->r5 = menu;
        AERO_CALL(0x8001BE50u, 0x8001C5F0u);
    } else if ((MEM_HU(4, RACE_STATE) & RACE_FLAG_DEMO) == 0) {
        ctx->r4 = cursor;
        AERO_CALL(0x80019630u, 0x8001A0B0u);
    } else if (MEM_B(0, RACE_SETUP) == MODE_DEMO) {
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
    MEM_W(0, holder) = MEM_W(0, cursor);
    ctx->r29 = caller_stack;
}

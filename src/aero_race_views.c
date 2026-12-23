#include "aero_display_list.h"
#include "aero_race.h"

#define CAMERAS            AERO_GUEST(0x801504B0u, 0x8014D4D0u)
#define CAMERA_SCENERY     AERO_GUEST(0x801511E0u, 0x8014E200u)
#define VIEW_CHOICES       AERO_GUEST(0x8013F8A0u, 0x8013C920u)
#define FIRST_NODE_SLOTS   AERO_GUEST(0x8016C430u, 0x80169450u)
#define SECOND_NODE_SLOTS  AERO_GUEST(0x8016C450u, 0x80169470u)
#define COURSE_FOG         AERO_GUEST(0x8008B380u, 0x8008AF30u)
#define COURSE_LIGHTS      AERO_GUEST(0x8008B3C8u, 0x8008AF78u)
#define COURSE_FAR_PLANES  AERO_GUEST(0x8008B47Cu, 0x8008B02Cu)
#define COURSE_LIGHT_SLOTS AERO_GUEST(0x8008B494u, 0x8008B044u)

#define ENABLE_LAYER       AERO_ADDR(0x800205ACu, 0x80020EFCu)
#define SET_SCENE_FOG      AERO_ADDR(0x80020624u, 0x80020F78u)
#define ATTACH_CAMERA      AERO_ADDR(0x800062A0u, 0x80006580u)
#define INITIALIZE_CAMERA  AERO_ADDR(0x80006090u, 0x80006360u)
#define UPDATE_CAMERA      AERO_ADDR(0x80006188u, 0x80006458u)
#define PLACE_CHASE_CAMERA AERO_ADDR(0x80008CE4u, 0x80009230u)
#define CREATE_PANEL       AERO_ADDR(0x8001024Cu, 0x800107ACu)
#define UPDATE_PANEL       AERO_ADDR(0x80010548u, 0x80010AA4u)
#define UPDATE_CAR_NODES   AERO_ADDR(0x80013F40u, 0x80014790u)
#define DRAW_SPRITE        AERO_ADDR(0x80019D0Cu, 0x8001A750u)
#define DRAW_RACE_OVERLAY  AERO_ADDR(0x80018EA0u, 0x80019930u)
#define DRAW_PANEL_MARKERS AERO_ADDR(0x80018CF0u, 0x80019780u)
#define IGNORE_CAMERA      AERO_ADDR(0x80018E90u, 0x80019920u)

#define MOVE_OVERLAY_CAMERA AERO_ADDR(0x80007A90u, 0x80007F30u)
#define MOVE_WRECK_CAMERA   AERO_ADDR(0x80007AB0u, 0x80007F50u)
#define MOVE_CAMERA_DEFAULT AERO_ADDR(0x80007BB0u, 0x80008040u)
#define MOVE_CAMERA_MODE_3  AERO_ADDR(0x80007D08u, 0x8000819Cu)
#define MOVE_CAMERA_MODE_4  AERO_ADDR(0x80007FA0u, 0x8000843Cu)
#define MOVE_CAMERA_VIEW_0  AERO_ADDR(0x80008330u, 0x800087DCu)
#define MOVE_CAMERA_VIEW_1  AERO_ADDR(0x800084ACu, 0x8000896Cu)
#define MOVE_CAMERA_VIEW_2  AERO_ADDR(0x800085F0u, 0x80008AB4u)
#define FINISH_CAMERA_1     AERO_ADDR(0x8000CE40u, 0x8000D540u)
#define FINISH_CAMERA_2     AERO_ADDR(0x8000CFC4u, 0x8000D6C8u)
#define FINISH_CAMERA_3     AERO_ADDR(0x8000D148u, 0x8000D850u)
#define FINISH_CAMERA_4     AERO_ADDR(0x8000D188u, 0x8000D890u)

enum {
    MODE_COUNT = 12,
    VIEW_CHOICE_SIZE = 0x19C,
    VIEW_CHOICE = 0x170,
    VIEW_COUNT = 3,
    CONTROL_VIEW_BUTTON = 0x08,

    CAMERA_SIZE = 0x34C,
    CAMERA_MOVE = 0x00,
    CAMERA_CAR = 0x04,
    CAMERA_SCENERY_NODES = 0x08,
    CAMERA_LAYER = 0x10,
    CAMERA_FLAGS = 0x14,
    CAMERA_FLAG_CHANGED = 1,
    CAMERA_VIEW = 0xAC,
    CAMERA_FIELD_OF_VIEW = 0xB0,
    CAMERA_ASPECT = 0xB4,
    CAMERA_NEAR = 0xB8,
    CAMERA_FAR = 0xBC,
    CAMERA_FIELD_C0 = 0xC0,
    CAMERA_FIELD_C4 = 0xC4,
    CAMERA_FIELD_CC = 0xCC,
    CAMERA_FIELD_E0 = 0xE0,
    CAMERA_FIELD_E4 = 0xE4,
    CAMERA_DRAW = 0x1B0,
    CAMERA_FIELD_1B4 = 0x1B4,
    CAMERA_NODES = 0x1B8,

    SCENERY_SIZE = 0xD864,
    SCENERY_NODE_1 = 0x0C,
    SCENERY_NODE_2 = 0xC4,
    SCENERY_NODE_3 = 0x2BE4,
    SCENERY_NODE_4 = 0x5704,
    SCENERY_NODE_5 = 0x8224,
    SCENERY_NODE_6 = 0xAD44,

    CAR_FLAGS = 0x34,
    CAR_FLAG_WRECKED = 0x00020000,

    LAYER_INSETS = 0x18,
    LAYER_CAMERA = 0x20,
    LAYER_OVERLAY_CAMERA = 0x24,
    LAYER_CALLBACK = 0x34,

    HUD_LIGHTS = 0x110,
    LIGHT_COUNT = 3,
    LIGHT_SIZE = 15,
    COURSE_LIGHT_SIZE = 9,
    COURSE_LIGHTS_SIZE = LIGHT_COUNT * COURSE_LIGHT_SIZE,
    COURSE_FOG_SIZE = 12,

    PANEL_COLOR = 0x00,
    PANEL_MARKER = 0x24,
    PANEL_NODE = 0x44,
    MARKER_KIND = 0x00,
    MARKER_X = 0x02,
    MARKER_Y = 0x04,
    MARKER_SPRITE = 0x18,

    SCREEN_WIDTH = 640,
    SCREEN_HEIGHT = 480,
};

void aero_setup_course_lighting(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x30, ARG_COLOR = 0x10 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const int32_t track = MEM_B(SETUP_TRACK, RACE_SETUP);
    const gpr lights = ADD32(COURSE_LIGHTS, track * COURSE_LIGHTS_SIZE);
    const gpr fog = ADD32(COURSE_FOG, track * COURSE_FOG_SIZE);
    for (int32_t i = 0; i < LIGHT_COUNT; ++i) {
        const gpr light = ADD32(HUD_STATE, HUD_LIGHTS + (uint32_t)MEM_W(i * 4, COURSE_LIGHT_SLOTS) * LIGHT_SIZE);
        for (int32_t byte = 0; byte < LIGHT_SIZE; ++byte) {
            MEM_B(byte, light) = byte < COURSE_LIGHT_SIZE ? MEM_B(i * COURSE_LIGHT_SIZE + byte, lights) : 0;
        }
    }
    for (int32_t i = 0; i < 4; ++i) MEM_W(ARG_COLOR + i * 4, ctx->r29) = MEM_BU(i, fog);
    aero_guest_call(rdram, ctx, SET_SCENE_FOG, HUD_STATE, 0, MEM_W(4, fog), MEM_W(8, fog));
    ctx->r29 = caller_stack;
}

static void set_camera_move(uint8_t* rdram, gpr camera, uint32_t move) {
    MEM_W(CAMERA_MOVE, camera) = (int32_t)move;
    MEM_H(CAMERA_FLAGS, camera) = MEM_HU(CAMERA_FLAGS, camera) | CAMERA_FLAG_CHANGED;
}

static void cycle_camera_view(uint8_t* rdram, gpr camera, uint32_t pressed, gpr controls, gpr choice) {
    const int32_t phase = MEM_W(0, SCENE_PHASE);
    if (phase != PHASE_RACING && phase != PHASE_COUNTDOWN) return;
    if ((MEM_W(CAR_FLAGS, MEM_W(CAMERA_CAR, camera)) & CAR_FLAG_WRECKED) != 0) {
        if ((uint32_t)MEM_W(CAMERA_MOVE, camera) != MOVE_WRECK_CAMERA) {
            set_camera_move(rdram, camera, MOVE_WRECK_CAMERA);
        }
        return;
    }
    if ((pressed & MEM_HU(CONTROL_VIEW_BUTTON, controls)) == 0) return;
    MEM_B(VIEW_CHOICE, choice) = (int8_t)(MEM_B(VIEW_CHOICE, choice) - 1);
    if (MEM_B(VIEW_CHOICE, choice) < 0) MEM_B(VIEW_CHOICE, choice) = VIEW_COUNT - 1;
    switch (MEM_B(VIEW_CHOICE, choice)) {
        case 0: set_camera_move(rdram, camera, MOVE_CAMERA_VIEW_0); break;
        case 1: set_camera_move(rdram, camera, MOVE_CAMERA_VIEW_1); break;
        case 2: set_camera_move(rdram, camera, MOVE_CAMERA_VIEW_2); break;
        default: break;
    }
}

void aero_cycle_camera_view(uint8_t* rdram, recomp_context* ctx) {
    cycle_camera_view(rdram, ctx->r4, (uint16_t)ctx->r5, ctx->r6, ctx->r7);
}

static void store_float(uint8_t* rdram, gpr base, int32_t offset, float value) {
    aero_guest_store_f32(rdram, base, offset, value);
}

static void place_chase_camera(uint8_t* rdram, recomp_context* ctx, float first, float second) {
    const float third = 1.5f;
    const float fourth = 50.0f;
    int32_t third_word;
    int32_t fourth_word;
    memcpy(&third_word, &third, sizeof(third_word));
    memcpy(&fourth_word, &fourth, sizeof(fourth_word));
    ctx->f12.fl = first;
    ctx->f14.fl = second;
    aero_guest_call(rdram, ctx, PLACE_CHASE_CAMERA, 0, 0, third_word, fourth_word);
}

static void set_camera_lens(uint8_t* rdram, gpr camera, float aspect, float field_of_view) {
    store_float(rdram, camera, CAMERA_ASPECT, aspect);
    store_float(rdram, camera, CAMERA_FIELD_OF_VIEW, field_of_view);
}

static uint32_t starting_camera_move(int32_t mode) {
    if (mode == MODE_3) return MOVE_CAMERA_MODE_3;
    return mode == MODE_4 ? MOVE_CAMERA_MODE_4 : MOVE_CAMERA_DEFAULT;
}

static gpr layer_state(int32_t layer) {
    return ADD32(HUD_STATE, HUD_LAYERS + layer * HUD_LAYER_SIZE);
}

static void link_node(uint8_t* rdram, recomp_context* ctx, gpr node, int32_t list) {
    aero_guest_call(rdram, ctx, LINK_OBJECT, HUD_STATE, node, list, 0);
}

static void setup_course_camera(uint8_t* rdram, recomp_context* ctx, gpr camera, int32_t layer, int32_t index,
                                int32_t mode) {
    static const uint16_t nodes[] = {SCENERY_NODE_1, SCENERY_NODE_2, SCENERY_NODE_3,
                                     SCENERY_NODE_4, SCENERY_NODE_5, SCENERY_NODE_6};
    const float wide_aspect = 8.0f / 3.0f;
    const float split_field_of_view = AERO_IS_JP ? 50.0f : 59.0f;
    aero_guest_call(rdram, ctx, ATTACH_CAMERA, camera, ADD32(CAMERA_SCENERY, index / 2 * SCENERY_SIZE), 0, 0);
    set_camera_move(rdram, camera, starting_camera_move(mode));
    store_float(rdram, camera, CAMERA_NEAR, 3.0f);
    const int32_t track = MEM_B(SETUP_TRACK, RACE_SETUP);
    store_float(rdram, camera, CAMERA_FAR, aero_guest_load_f32(rdram, COURSE_FAR_PLANES, track * 4));
    store_float(rdram, camera, CAMERA_FIELD_C0, AERO_IS_JP ? 2.3f : 2.29f);
    MEM_W(CAMERA_CAR, camera) = (int32_t)aero_car(index == 0 ? 0 : 1);
    if (index != 0) {
        set_camera_lens(rdram, camera, wide_aspect, split_field_of_view);
    } else if (mode == MODE_VERSUS) {
        place_chase_camera(rdram, ctx, 1.1f, -6.7f);
        set_camera_lens(rdram, camera, wide_aspect, split_field_of_view);
    } else {
        place_chase_camera(rdram, ctx, 1.5f, -5.5f);
        set_camera_lens(rdram, camera, 4.0f / 3.0f, 80.0f);
    }
    MEM_W(CAMERA_FIELD_1B4, camera) = (int32_t)IGNORE_CAMERA;
    MEM_W(LAYER_CAMERA, layer_state(layer)) = (int32_t)ADD32(camera, CAMERA_VIEW);
    for (size_t i = 0; i < sizeof(nodes) / sizeof(nodes[0]); ++i) {
        link_node(rdram, ctx, ADD32(MEM_W(CAMERA_SCENERY_NODES, camera), nodes[i]), 1);
    }
}

static void setup_overlay_camera(uint8_t* rdram, recomp_context* ctx, gpr camera, int32_t layer, int32_t mode) {
    const int versus = mode == MODE_VERSUS;
    aero_guest_call(rdram, ctx, ATTACH_CAMERA, camera, 0, 0, 0);
    set_camera_move(rdram, camera, MOVE_OVERLAY_CAMERA);
    store_float(rdram, camera, CAMERA_NEAR, 1.0f);
    store_float(rdram, camera, CAMERA_FIELD_C0, 1.0f);
    for (int32_t offset = CAMERA_FIELD_C4; offset <= CAMERA_FIELD_E4; offset += 4) MEM_W(offset, camera) = 0;
    store_float(rdram, camera, CAMERA_FIELD_CC, versus ? 60.0f : 120.0f);
    store_float(rdram, camera, CAMERA_FIELD_E0, 1.0f);
    set_camera_lens(rdram, camera, versus ? 8.0f / 3.0f : 4.0f / 3.0f, 90.0f);
    store_float(rdram, camera, CAMERA_FAR, versus ? 120.0f : 240.0f);
    const int32_t race_mode = MEM_BU(SETUP_MODE, RACE_SETUP);
    if (race_mode <= MODE_VERSUS || race_mode == MODE_11) MEM_W(CAMERA_DRAW, camera) = (int32_t)DRAW_PANEL_MARKERS;
    MEM_W(LAYER_OVERLAY_CAMERA, layer_state(layer)) = (int32_t)ADD32(camera, CAMERA_VIEW);
}

static gpr create_camera(uint8_t* rdram, recomp_context* ctx, int32_t layer, int32_t index, int32_t mode) {
    enum { FRAME = 0x38 };
    const gpr camera = ADD32(CAMERAS, index * CAMERA_SIZE);
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    aero_guest_call(rdram, ctx, INITIALIZE_CAMERA, camera, 0, 0, 0);
    MEM_W(CAMERA_LAYER, camera) = layer;
    if (index == 0 || index == 2) setup_course_camera(rdram, ctx, camera, layer, index, mode);
    else if (index == 1 || index == 3) setup_overlay_camera(rdram, ctx, camera, layer, mode);
    link_node(rdram, ctx, ADD32(camera, CAMERA_VIEW), 0);
    ctx->r29 = caller_stack;
    return camera;
}

void aero_create_race_camera(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = create_camera(rdram, ctx, (int32_t)ctx->r4, (int32_t)ctx->r5, (int32_t)ctx->r6);
}

static void setup_layer(uint8_t* rdram, recomp_context* ctx, int32_t layer, int32_t height, int32_t bottom,
                        int16_t inset) {
    enum { ARG_X = 0x10, ARG_Y = 0x14, SIDE_INSET = 16 };
    const gpr insets = ADD32(layer_state(layer), LAYER_INSETS);
    MEM_W(ARG_X, ctx->r29) = SCREEN_WIDTH;
    MEM_W(ARG_Y, ctx->r29) = bottom;
    aero_guest_call(rdram, ctx, ENABLE_LAYER, HUD_STATE, layer, SCREEN_WIDTH, height);
    MEM_H(0, insets) = SIDE_INSET;
    MEM_H(2, insets) = inset;
    MEM_H(4, insets) = SIDE_INSET;
    MEM_H(6, insets) = inset;
}

static void set_layer_overlay(uint8_t* rdram, int32_t layer) {
    MEM_W(LAYER_CALLBACK, layer_state(layer)) = (int32_t)DRAW_RACE_OVERLAY;
}

static void create_layer_cameras(uint8_t* rdram, recomp_context* ctx, int32_t layer) {
    for (int32_t i = 0; i < 2; ++i) {
        const int32_t index = layer * 2 + i;
        MEM_W(index * 4, PLAYER_VIEWS) = (int32_t)create_camera(rdram, ctx, layer, index, aero_race_mode(rdram));
    }
}

static void setup_single_view(uint8_t* rdram, recomp_context* ctx, int overlay) {
    enum { OVERLAY_INSET = 8, LETTERBOX_INSET = 32 };
    setup_layer(rdram, ctx, 0, SCREEN_HEIGHT, SCREEN_HEIGHT, overlay ? OVERLAY_INSET : LETTERBOX_INSET);
    if (overlay) set_layer_overlay(rdram, 0);
    create_layer_cameras(rdram, ctx, 0);
    MEM_W(2 * 4, PLAYER_VIEWS) = 0;
    MEM_W(3 * 4, PLAYER_VIEWS) = 0;
}

static void setup_split_view(uint8_t* rdram, recomp_context* ctx) {
    enum { HEIGHT = 240, TOP_VIEW = 252, BOTTOM_VIEW = 704, INSET = 5 };
    for (int32_t layer = 0; layer < 2; ++layer) {
        setup_layer(rdram, ctx, layer, HEIGHT, layer == 0 ? TOP_VIEW : BOTTOM_VIEW, INSET);
        set_layer_overlay(rdram, layer);
        for (int32_t i = 0; i < 2; ++i) {
            const int32_t index = layer * 2 + i;
            MEM_W(index * 4, PLAYER_VIEWS) = (int32_t)create_camera(rdram, ctx, layer, index, MODE_VERSUS);
        }
    }
}

void aero_setup_race_views(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x30 };
    const int32_t mode = MEM_BU(SETUP_MODE, RACE_SETUP);
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    if (mode == MODE_VERSUS) setup_split_view(rdram, ctx);
    else if (mode < MODE_COUNT) setup_single_view(rdram, ctx, mode != MODE_DEMO_9 && mode != MODE_DEMO_10);
    ctx->r29 = caller_stack;
}

static int32_t car_node(int32_t usa_offset) {
    enum { JAPAN_NODE_SHIFT = 0x0C };
    return usa_offset - AERO_BRANCH(0, JAPAN_NODE_SHIFT);
}

static int32_t race_car_count(uint8_t* rdram) {
    return MEM_BU(RACE_CAR_COUNT, RACE_STATE);
}

void aero_list_race_nodes(uint8_t* rdram, recomp_context* ctx) {
    static const int16_t car_nodes[] = {0x8E8, 0xBC8, 0xD38, 0xF60, 0x1018, 0x1748};
    const gpr camera = ctx->r4;
    const gpr nodes = ADD32(camera, CAMERA_NODES);
    const gpr scenery = MEM_W(CAMERA_SCENERY_NODES, camera);
    int32_t count = 0;
    MEM_W(count++ * 4, nodes) = (int32_t)ADD32(scenery, SCENERY_NODE_1);
    MEM_W(count++ * 4, nodes) = (int32_t)ADD32(scenery, SCENERY_NODE_2);
    MEM_W(count++ * 4, nodes) = (int32_t)ADD32(scenery, SCENERY_NODE_4);
    for (int32_t i = 0; i < race_car_count(rdram); ++i) {
        MEM_W(count++ * 4, nodes) = (int32_t)ADD32(aero_car(i), car_node(0x830));
    }
    for (int32_t i = 0; i < race_car_count(rdram); ++i) {
        MEM_W(i * 4, FIRST_NODE_SLOTS) = count;
        MEM_W(count++ * 4, nodes) = (int32_t)ADD32(aero_car(i), car_node(0x498));
    }
    MEM_W(count++ * 4, nodes) = (int32_t)ADD32(MEM_W(CAMERA_SCENERY_NODES, camera), SCENERY_NODE_5);
    MEM_W(count++ * 4, nodes) = (int32_t)ADD32(MEM_W(CAMERA_SCENERY_NODES, camera), SCENERY_NODE_3);
    MEM_W(count++ * 4, nodes) = (int32_t)ADD32(MEM_W(CAMERA_SCENERY_NODES, camera), SCENERY_NODE_6);
    for (int32_t i = 0; i < race_car_count(rdram); ++i) {
        for (size_t node = 0; node < sizeof(car_nodes) / sizeof(car_nodes[0]); ++node) {
            MEM_W(count++ * 4, nodes) = (int32_t)ADD32(aero_car(i), car_node(car_nodes[node]));
        }
        if (!AERO_IS_JP) MEM_W(i * 4, SECOND_NODE_SLOTS) = count;
        MEM_W(count++ * 4, nodes) = (int32_t)ADD32(aero_car(i), car_node(0x1E78));
    }
}

void aero_list_panel_node(uint8_t* rdram, recomp_context* ctx) {
    if (aero_race_mode(rdram) == MODE_VERSUS) return;
    MEM_W(CAMERA_NODES, ctx->r4) = (int32_t)ADD32(ctx->r5, PANEL_NODE);
}

static void update_object(uint8_t* rdram, recomp_context* ctx, uint32_t function, gpr object) {
    ctx->r4 = object;
    LOOKUP_FUNC(function)(rdram, ctx);
}

static gpr player_view(uint8_t* rdram, int32_t index) {
    return MEM_W(index * 4, PLAYER_VIEWS);
}

static void cycle_player_view(uint8_t* rdram, recomp_context* ctx, int32_t player, uint32_t pressed) {
    ctx->r4 = player_view(rdram, player * 2);
    ctx->r5 = pressed;
    ctx->r6 = MEM_W(SETUP_CONTROLS + player * 4, RACE_SETUP);
    ctx->r7 = ADD32(VIEW_CHOICES, player * VIEW_CHOICE_SIZE);
    aero_cycle_camera_view(rdram, ctx);
}

static void update_player_cameras(uint8_t* rdram, recomp_context* ctx, int32_t player) {
    update_object(rdram, ctx, UPDATE_CAMERA, player_view(rdram, player * 2));
    update_object(rdram, ctx, UPDATE_CAMERA, player_view(rdram, player * 2 + 1));
}

void aero_update_race_cameras(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x18 };
    const uint16_t pressed[2] = {(uint16_t)ctx->r4, (uint16_t)ctx->r5};
    const int32_t mode = aero_race_mode(rdram);
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    if (mode < MODE_DEMO_7 || mode > MODE_DEMO_10) cycle_player_view(rdram, ctx, 0, pressed[0]);
    update_player_cameras(rdram, ctx, 0);
    if (aero_race_mode(rdram) == MODE_VERSUS) {
        cycle_player_view(rdram, ctx, 1, pressed[1]);
        update_player_cameras(rdram, ctx, 1);
    }
    ctx->r29 = caller_stack;
}

static void set_finish_camera(uint8_t* rdram, int32_t index, uint32_t move) {
    MEM_W(CAMERA_MOVE, player_view(rdram, index)) = (int32_t)move;
    const gpr camera = player_view(rdram, index);
    MEM_H(CAMERA_FLAGS, camera) = MEM_HU(CAMERA_FLAGS, camera) | CAMERA_FLAG_CHANGED;
}

static uint32_t first_view_move(uint8_t* rdram) {
    return (uint32_t)MEM_W(CAMERA_MOVE, player_view(rdram, 0));
}

void aero_start_finish_cameras(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    const int32_t mode = aero_race_mode(rdram);
    if (mode == MODE_VERSUS) {
        if (first_view_move(rdram) != FINISH_CAMERA_1) set_finish_camera(rdram, 0, FINISH_CAMERA_1);
        if (first_view_move(rdram) != FINISH_CAMERA_2) set_finish_camera(rdram, 2, FINISH_CAMERA_2);
        return;
    }
    const uint32_t move = mode == MODE_3 ? FINISH_CAMERA_3 : FINISH_CAMERA_4;
    if (first_view_move(rdram) != move) set_finish_camera(rdram, 0, move);
}

static gpr player_panel(uint8_t* rdram, int32_t player) {
    return MEM_W(player * 4, PLAYER_PANELS);
}

static void create_panel(uint8_t* rdram, recomp_context* ctx, int32_t player, int32_t layout) {
    MEM_W(player * 4, PLAYER_PANELS) = (int32_t)aero_guest_result(rdram, ctx, CREATE_PANEL, layout, 0, 0, 0);
}

void aero_create_player_panels(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x18, LAYOUT_SINGLE = 0, LAYOUT_TOP = 1, LAYOUT_BOTTOM = 2 };
    const int32_t mode = MEM_BU(SETUP_MODE, RACE_SETUP);
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    if (mode == MODE_VERSUS) {
        create_panel(rdram, ctx, 0, LAYOUT_TOP);
        create_panel(rdram, ctx, 1, LAYOUT_BOTTOM);
    } else if (mode < MODE_COUNT) {
        create_panel(rdram, ctx, 0, LAYOUT_SINGLE);
        MEM_W(4, PLAYER_PANELS) = 0;
        link_node(rdram, ctx, ADD32(player_panel(rdram, 0), PANEL_NODE), 1);
    }
    ctx->r29 = caller_stack;
}

void aero_update_player_panels(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x18 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    update_object(rdram, ctx, UPDATE_PANEL, player_panel(rdram, 0));
    if (aero_race_mode(rdram) == MODE_VERSUS) {
        update_object(rdram, ctx, UPDATE_PANEL, player_panel(rdram, 1));
    }
    ctx->r29 = caller_stack;
}

void aero_update_race_car_nodes(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x28 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    for (int32_t i = 0; i < race_car_count(rdram); ++i) {
        update_object(rdram, ctx, UPDATE_CAR_NODES, aero_car(i));
    }
    ctx->r29 = caller_stack;
}

static void draw_panel_marker(uint8_t* rdram, recomp_context* ctx, gpr holder, gpr marker, gpr panel) {
    enum {
        FRAME = 0x50,
        ARG_VARIANT = 0x10,
        Y_SLOT = 0x3C,
        X_SLOT = 0x3E,
        LIST_SLOT = 0x4C,
        KIND_PLAIN = 0,
        KIND_OFFSET = 1,
        OFFSET_X = 20,
        OFFSET_Y = 19,
    };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr stack = ctx->r29;
    const gpr list = ADD32(stack, LIST_SLOT);
    MEM_W(0, list) = MEM_W(0, holder);
    aero_guest_emit(rdram, list, 0xE7000000u, 0);
    const gpr color = MEM_W(0, list);
    MEM_W(0, list) = (int32_t)ADD32(color, 8);
    MEM_W(0, color) = (int32_t)0xFA000000u;
    MEM_W(4, color) = (int32_t)aero_rgba(MEM_BU(PANEL_COLOR, panel), MEM_BU(PANEL_COLOR + 1, panel),
                                       MEM_BU(PANEL_COLOR + 2, panel), MEM_BU(PANEL_COLOR + 3, panel));
    aero_guest_emit(rdram, list, 0xB900031Du, 0x00504240u);
    const int32_t kind = MEM_BU(MARKER_KIND, marker);
    if (kind == KIND_PLAIN || kind == KIND_OFFSET) {
        MEM_H(X_SLOT, stack) = (int16_t)(MEM_HU(MARKER_X, marker) + (kind == KIND_OFFSET ? OFFSET_X : 0));
        MEM_H(Y_SLOT, stack) = (int16_t)(MEM_HU(MARKER_Y, marker) + (kind == KIND_OFFSET ? OFFSET_Y : 0));
    }
    MEM_W(ARG_VARIANT, stack) = 0;
    aero_guest_call(rdram, ctx, DRAW_SPRITE, list, MEM_HU(X_SLOT, stack), MEM_HU(Y_SLOT, stack),
                    MEM_W(MARKER_SPRITE, marker));
    MEM_W(0, holder) = MEM_W(0, list);
    ctx->r29 = caller_stack;
}

void aero_draw_panel_marker(uint8_t* rdram, recomp_context* ctx) {
    draw_panel_marker(rdram, ctx, ctx->r4, ctx->r5, ctx->r6);
}

void aero_draw_panel_markers(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x20, LIST_SLOT = 0x1C };
    const gpr holder = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr list = ADD32(ctx->r29, LIST_SLOT);
    MEM_W(0, list) = MEM_W(0, holder);
    if ((MEM_HU(RACE_FLAGS, RACE_STATE) & RACE_FLAG_PAUSABLE) != 0) {
        const gpr first = player_panel(rdram, 0);
        draw_panel_marker(rdram, ctx, list, ADD32(first, PANEL_MARKER), first);
        if (aero_race_mode(rdram) == MODE_VERSUS) {
            const gpr second = player_panel(rdram, 1);
            draw_panel_marker(rdram, ctx, list, ADD32(second, PANEL_MARKER), second);
        }
    }
    MEM_W(0, holder) = MEM_W(0, list);
    ctx->r29 = caller_stack;
}

void aero_ignore_camera(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    (void)ctx;
}

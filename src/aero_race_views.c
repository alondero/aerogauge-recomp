#include "aero_atmosphere.h"
#include "aero_display_list.h"
#include "aero_guest_math.h"
#include "aero_hud_telemetry.h"
#include "aero_race.h"

enum {
    VIEW_COUNT = 3,
    VIEW_FROM_CAR = 0,
    VIEW_NEAR_CAR = 1,
    VIEW_FAR_FROM_CAR = 2,
    CAMERAS_PER_PLAYER = 2,
    CONTROL_VIEW_BUTTON = 0x08,

    COURSE_LIGHT_COUNT = 3,
    COURSE_LIGHT_SIZE = 9,
    COURSE_LIGHTS_SIZE = COURSE_LIGHT_COUNT * COURSE_LIGHT_SIZE,

    MARKER_KIND = HUD_SPEEDOMETER_STYLE - HUD_SPEEDOMETER,
    MARKER_X = HUD_SPEEDOMETER_X - HUD_SPEEDOMETER,
    MARKER_Y = HUD_SPEEDOMETER_Y - HUD_SPEEDOMETER,
    MARKER_SPRITE = HUD_SPEEDOMETER_PICTURE - HUD_SPEEDOMETER,

    SCREEN_WIDTH = 640,
    SCREEN_HEIGHT = 480,
};

void aero_setup_course_lighting(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x30, ARG_COLOR = 0x10 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const int32_t track = MEM_B(SETUP_COURSE, RACE_SETUP);
    const gpr lights = ADD32(COURSE_SCENERY_COURSE_LIGHTS, track * COURSE_LIGHTS_SIZE);
    const gpr fog = ADD32(COURSE_FOG, track * FOG_SIZE);
    for (int32_t i = 0; i < COURSE_LIGHT_COUNT; ++i) {
        const gpr light = ADD32(RENDER_STATE, RENDER_LIGHTS + (uint32_t)ELEMENT_W(COURSE_LIGHT_SLOTS, i) * LIGHT_SIZE);
        for (int32_t byte = 0; byte < LIGHT_SIZE; ++byte) {
            MEM_B(byte, light) = byte < COURSE_LIGHT_SIZE ? MEM_B(i * COURSE_LIGHT_SIZE + byte, lights) : 0;
        }
    }
    const AeroHaze haze = aero_haze_course_fog(rdram, fog);
    for (int32_t i = 0; i < COLOR_SIZE; ++i) MEM_W(ARG_COLOR + i * WORD_SIZE, ctx->r29) = haze.color[i];
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_scene_fog), RENDER_STATE, 0, haze.near, haze.far);
    ctx->r29 = caller_stack;
}

static void set_camera_move(uint8_t* rdram, gpr camera, uint32_t move) {
    MEM_W(RACE_CAMERA_HANDLER, camera) = (int32_t)move;
    MEM_H(RACE_CAMERA_FLAGS, camera) = MEM_HU(RACE_CAMERA_FLAGS, camera) | RACE_CAMERA_FLAG_RESTART;
}

static void cycle_camera_view(uint8_t* rdram, gpr camera, uint32_t pressed, gpr controls, gpr choice) {
    const int32_t phase = GLOBAL_W(SCENE_PHASE);
    if (phase != PHASE_RACING && phase != PHASE_COUNTDOWN) return;
    if ((MEM_W(CAR_FLAGS, MEM_W(RACE_CAMERA_CAR, camera)) & CAR_FLAG_WRECKED) != 0) {
        if ((uint32_t)MEM_W(RACE_CAMERA_HANDLER, camera) != AERO_ENTRY(aero_circle_car_camera)) {
            set_camera_move(rdram, camera, AERO_ENTRY(aero_circle_car_camera));
        }
        return;
    }
    if ((pressed & MEM_HU(CONTROL_VIEW_BUTTON, controls)) == 0) return;
    MEM_B(HUD_SELECTED_VIEW, choice) = (int8_t)(MEM_B(HUD_SELECTED_VIEW, choice) - 1);
    if (MEM_B(HUD_SELECTED_VIEW, choice) < 0) MEM_B(HUD_SELECTED_VIEW, choice) = VIEW_COUNT - 1;
    switch (MEM_B(HUD_SELECTED_VIEW, choice)) {
        case VIEW_FROM_CAR: set_camera_move(rdram, camera, AERO_ENTRY(aero_ride_car_camera)); break;
        case VIEW_NEAR_CAR: set_camera_move(rdram, camera, AERO_ENTRY(aero_follow_car_camera)); break;
        case VIEW_FAR_FROM_CAR: set_camera_move(rdram, camera, AERO_ENTRY(aero_follow_car_far_camera)); break;
        default: break;
    }
}

void aero_cycle_camera_view(uint8_t* rdram, recomp_context* ctx) {
    cycle_camera_view(rdram, ctx->r4, (uint16_t)ctx->r5, ctx->r6, ctx->r7);
}

static void store_float(uint8_t* rdram, gpr base, int32_t offset, float value) {
    aero_guest_store_f32(rdram, base, offset, value);
}

static void place_chase_camera(uint8_t* rdram, recomp_context* ctx, float height, float distance) {
    const float target_height = 1.5f;
    const float target_distance = 50.0f;
    int32_t height_word;
    int32_t distance_word;
    memcpy(&height_word, &target_height, sizeof(height_word));
    memcpy(&distance_word, &target_distance, sizeof(distance_word));
    ctx->f12.fl = height;
    ctx->f14.fl = distance;
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_set_follow_offsets), 0, 0, height_word, distance_word);
}

static void set_camera_lens(uint8_t* rdram, gpr camera, float aspect, float field_of_view) {
    store_float(rdram, camera, RACE_CAMERA_SCENE + SCENE_CAMERA_ASPECT, aspect);
    store_float(rdram, camera, RACE_CAMERA_SCENE + SCENE_CAMERA_FIELD_OF_VIEW, field_of_view);
}

static uint32_t starting_camera_move(int32_t mode) {
    if (mode == RACE_MODE_CHAMPIONSHIP) return AERO_ENTRY(aero_flyby_grid_camera);
    return mode == RACE_MODE_CHAMPIONSHIP_QUALIFYING ? AERO_ENTRY(aero_inspect_car_camera)
                                                     : AERO_ENTRY(aero_approach_grid_camera);
}

static gpr layer_state(int32_t layer) {
    return ADD32(RENDER_STATE, RENDER_LAYERS + layer * LAYER_SIZE);
}

static void link_node(uint8_t* rdram, recomp_context* ctx, gpr node, int32_t list) {
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_link_scene_object), RENDER_STATE, node, list, 0);
}

static void setup_course_camera(uint8_t* rdram, recomp_context* ctx, gpr camera, int32_t layer, int32_t index,
                                int32_t mode) {
    static const uint16_t nodes[] = {COURSE_VIEW_SKY, COURSE_VIEW_OPAQUE_SECTIONS, COURSE_VIEW_TRANSLUCENT_SECTIONS,
                                     COURSE_VIEW_OPAQUE_OBJECTS, COURSE_VIEW_DECAL_OBJECTS,
                                     COURSE_VIEW_TRANSLUCENT_OBJECTS};
    const float wide_aspect = 8.0f / 3.0f;
    const float split_field_of_view = AERO_IS_JP ? 50.0f : 59.0f;
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_attach_camera), camera,
                    ADD32(COURSE_VIEWS, index / CAMERAS_PER_PLAYER * COURSE_VIEW_SIZE),
                    0, 0);
    set_camera_move(rdram, camera, starting_camera_move(mode));
    store_float(rdram, camera, RACE_CAMERA_SCENE + SCENE_CAMERA_NEAR, 3.0f);
    const int32_t track = MEM_B(SETUP_COURSE, RACE_SETUP);
    store_float(rdram, camera, RACE_CAMERA_SCENE + SCENE_CAMERA_FAR, ELEMENT_F32(COURSE_FAR_PLANES, track));
    store_float(rdram, camera, RACE_CAMERA_SCENE + SCENE_CAMERA_PERSPECTIVE_SCALE, AERO_IS_JP ? 2.3f : 2.29f);
    MEM_W(RACE_CAMERA_CAR, camera) = (int32_t)aero_car(index == 0 ? 0 : 1);
    if (index != 0) {
        set_camera_lens(rdram, camera, wide_aspect, split_field_of_view);
    } else if (mode == RACE_MODE_VERSUS) {
        place_chase_camera(rdram, ctx, 1.1f, -6.7f);
        set_camera_lens(rdram, camera, wide_aspect, split_field_of_view);
    } else {
        place_chase_camera(rdram, ctx, 1.5f, -5.5f);
        set_camera_lens(rdram, camera, 4.0f / 3.0f, 80.0f);
    }
    MEM_W(RACE_CAMERA_SCENE + SCENE_CAMERA_AFTER_NODES, camera) = (int32_t)AERO_ENTRY(aero_ignore_camera);
    MEM_W(LAYER_CAMERAS, layer_state(layer)) = (int32_t)ADD32(camera, RACE_CAMERA_SCENE);
    for (size_t i = 0; i < sizeof(nodes) / sizeof(nodes[0]); ++i) {
        link_node(rdram, ctx, ADD32(MEM_W(RACE_CAMERA_COURSE_VIEW, camera), nodes[i]), SCENE_LIST_NODES);
    }
}

static void setup_overlay_camera(uint8_t* rdram, recomp_context* ctx, gpr camera, int32_t layer, int32_t mode) {
    const int versus = mode == RACE_MODE_VERSUS;
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_attach_camera), camera, 0, 0, 0);
    set_camera_move(rdram, camera, AERO_ENTRY(aero_update_race_camera_matrices));
    store_float(rdram, camera, RACE_CAMERA_SCENE + SCENE_CAMERA_NEAR, 1.0f);
    store_float(rdram, camera, RACE_CAMERA_SCENE + SCENE_CAMERA_PERSPECTIVE_SCALE, 1.0f);
    const int32_t last_field = RACE_CAMERA_SCENE + SCENE_CAMERA_UP + VECTOR_Z;
    for (int32_t field = RACE_CAMERA_SCENE + SCENE_CAMERA_EYE; field <= last_field; field += WORD_SIZE) {
        MEM_W(field, camera) = 0;
    }
    store_float(rdram, camera, RACE_CAMERA_SCENE + SCENE_CAMERA_EYE + VECTOR_Z, versus ? 60.0f : 120.0f);
    store_float(rdram, camera, RACE_CAMERA_SCENE + SCENE_CAMERA_UP + VECTOR_Y, 1.0f);
    set_camera_lens(rdram, camera, versus ? 8.0f / 3.0f : 4.0f / 3.0f, 90.0f);
    store_float(rdram, camera, RACE_CAMERA_SCENE + SCENE_CAMERA_FAR, versus ? 120.0f : 240.0f);
    const int32_t race_mode = MEM_BU(SETUP_MODE, RACE_SETUP);
    if (race_mode <= RACE_MODE_VERSUS || race_mode == RACE_MODE_COMPUTER_DEMO)
        MEM_W(RACE_CAMERA_SCENE + SCENE_CAMERA_BEFORE_NODES, camera) = (int32_t)AERO_ENTRY(aero_draw_panel_markers);
    MEM_W(LAYER_OVERLAY_CAMERA, layer_state(layer)) = (int32_t)ADD32(camera, RACE_CAMERA_SCENE);
}

static gpr create_camera(uint8_t* rdram, recomp_context* ctx, int32_t layer, int32_t index, int32_t mode) {
    enum { FRAME = 0x38 };
    const gpr camera = ADD32(CAMERAS, index * RACE_CAMERA_SIZE);
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_init_race_camera), camera, 0, 0, 0);
    MEM_W(RACE_CAMERA_LAYER, camera) = layer;
    if (index == 0 || index == 2) setup_course_camera(rdram, ctx, camera, layer, index, mode);
    else if (index == 1 || index == 3) setup_overlay_camera(rdram, ctx, camera, layer, mode);
    link_node(rdram, ctx, ADD32(camera, RACE_CAMERA_SCENE), SCENE_LIST_CAMERAS);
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
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_enable_layer), RENDER_STATE, layer, SCREEN_WIDTH, height);
    MEM_H(INSET_LEFT, insets) = SIDE_INSET;
    MEM_H(INSET_TOP, insets) = inset;
    MEM_H(INSET_RIGHT, insets) = SIDE_INSET;
    MEM_H(INSET_BOTTOM, insets) = inset;
}

static void set_layer_overlay(uint8_t* rdram, int32_t layer) {
    MEM_W(LAYER_CALLBACK, layer_state(layer)) = (int32_t)AERO_ENTRY(aero_draw_layer_overlays);
}

static void create_layer_cameras(uint8_t* rdram, recomp_context* ctx, int32_t layer) {
    for (int32_t i = 0; i < 2; ++i) {
        const int32_t index = layer * 2 + i;
        ELEMENT_W(PLAYER_VIEWS, index) = (int32_t)create_camera(rdram, ctx, layer, index, aero_race_mode(rdram));
    }
}

static void setup_single_view(uint8_t* rdram, recomp_context* ctx, int overlay) {
    enum { OVERLAY_INSET = 8, LETTERBOX_INSET = 32 };
    setup_layer(rdram, ctx, 0, SCREEN_HEIGHT, SCREEN_HEIGHT, overlay ? OVERLAY_INSET : LETTERBOX_INSET);
    if (overlay) set_layer_overlay(rdram, 0);
    create_layer_cameras(rdram, ctx, 0);
    ELEMENT_W(PLAYER_VIEWS, 2) = 0;
    ELEMENT_W(PLAYER_VIEWS, 3) = 0;
}

static void setup_split_view(uint8_t* rdram, recomp_context* ctx) {
    enum { HEIGHT = 240, TOP_VIEW = 252, BOTTOM_VIEW = 704, INSET = 5 };
    for (int32_t layer = 0; layer < 2; ++layer) {
        setup_layer(rdram, ctx, layer, HEIGHT, layer == 0 ? TOP_VIEW : BOTTOM_VIEW, INSET);
        set_layer_overlay(rdram, layer);
        for (int32_t i = 0; i < 2; ++i) {
            const int32_t index = layer * 2 + i;
            ELEMENT_W(PLAYER_VIEWS, index) = (int32_t)create_camera(rdram, ctx, layer, index, RACE_MODE_VERSUS);
        }
    }
}

void aero_setup_race_views(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x30 };
    const int32_t mode = MEM_BU(SETUP_MODE, RACE_SETUP);
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    if (mode == RACE_MODE_VERSUS) setup_split_view(rdram, ctx);
    else if (mode < RACE_MODE_COUNT) {
        setup_single_view(rdram, ctx, mode != RACE_MODE_NORMAL_ENDING && mode != RACE_MODE_PERFECT_ENDING);
    }
    ctx->r29 = caller_stack;
}

static int32_t car_node(int32_t usa_offset) {
    return CAR_AFTER_NORMALS(usa_offset);
}

static int32_t race_car_count(uint8_t* rdram) {
    return MEM_BU(RACE_CAR_COUNT, RACE_STATE);
}

void aero_list_race_nodes(uint8_t* rdram, recomp_context* ctx) {
    static const int16_t car_nodes[] = {CAR_USA_FLAMES,      CAR_USA_BOOST_FLAMES, CAR_USA_REPAIR_RINGS,
                                        CAR_USA_REPAIR_GLOW, CAR_USA_IMPACT_NODES, CAR_USA_SPRAY_NODES};
    const gpr camera = ctx->r4;
    const gpr nodes = ADD32(camera, RACE_CAMERA_SCENE + SCENE_CAMERA_NODES);
    const gpr scenery = MEM_W(RACE_CAMERA_COURSE_VIEW, camera);
    int32_t count = 0;
    ELEMENT_W(nodes, count++) = (int32_t)ADD32(scenery, COURSE_VIEW_SKY);
    ELEMENT_W(nodes, count++) = (int32_t)ADD32(scenery, COURSE_VIEW_OPAQUE_SECTIONS);
    ELEMENT_W(nodes, count++) = (int32_t)ADD32(scenery, COURSE_VIEW_OPAQUE_OBJECTS);
    for (int32_t i = 0; i < race_car_count(rdram); ++i) {
        ELEMENT_W(nodes, count++) = (int32_t)ADD32(aero_car(i), CAR_SHADOW);
    }
    for (int32_t i = 0; i < race_car_count(rdram); ++i) {
        ELEMENT_W(FIRST_NODE_SLOTS, i) = count;
        ELEMENT_W(nodes, count++) = (int32_t)ADD32(aero_car(i), CAR_NODES);
    }
    ELEMENT_W(nodes, count++) = (int32_t)ADD32(MEM_W(RACE_CAMERA_COURSE_VIEW, camera), COURSE_VIEW_DECAL_OBJECTS);
    ELEMENT_W(nodes, count++) =
        (int32_t)ADD32(MEM_W(RACE_CAMERA_COURSE_VIEW, camera), COURSE_VIEW_TRANSLUCENT_SECTIONS);
    ELEMENT_W(nodes, count++) = (int32_t)ADD32(MEM_W(RACE_CAMERA_COURSE_VIEW, camera), COURSE_VIEW_TRANSLUCENT_OBJECTS);
    for (int32_t i = 0; i < race_car_count(rdram); ++i) {
        for (size_t node = 0; node < sizeof(car_nodes) / sizeof(car_nodes[0]); ++node) {
            ELEMENT_W(nodes, count++) = (int32_t)ADD32(aero_car(i), car_node(car_nodes[node]));
        }
        if (!AERO_IS_JP) ELEMENT_W(SECOND_NODE_SLOTS, i) = count;
        ELEMENT_W(nodes, count++) = (int32_t)ADD32(aero_car(i), CAR_DAMAGE_NODES);
    }
}

void aero_list_panel_node(uint8_t* rdram, recomp_context* ctx) {
    if (aero_race_mode(rdram) == RACE_MODE_VERSUS) return;
    MEM_W(RACE_CAMERA_SCENE + SCENE_CAMERA_NODES, ctx->r4) = (int32_t)ADD32(ctx->r5, HUD_NEEDLE_NODE);
}

static void update_object(uint8_t* rdram, recomp_context* ctx, uint32_t function, gpr object) {
    ctx->r4 = object;
    LOOKUP_FUNC(function)(rdram, ctx);
}

static gpr player_view(uint8_t* rdram, int32_t index) {
    return ELEMENT_W(PLAYER_VIEWS, index);
}

static void cycle_player_view(uint8_t* rdram, recomp_context* ctx, int32_t player, uint32_t pressed) {
    ctx->r4 = player_view(rdram, player * 2);
    ctx->r5 = pressed;
    ctx->r6 = MEM_W(SETUP_CONTROLS + player * WORD_SIZE, RACE_SETUP);
    ctx->r7 = ADD32(PLAYER_HUDS, player * HUD_SIZE);
    aero_cycle_camera_view(rdram, ctx);
}

static void update_player_cameras(uint8_t* rdram, recomp_context* ctx, int32_t player) {
    update_object(rdram, ctx, AERO_ENTRY(aero_run_race_camera), player_view(rdram, player * 2));
    update_object(rdram, ctx, AERO_ENTRY(aero_run_race_camera), player_view(rdram, player * 2 + 1));
}

void aero_update_race_cameras(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x18 };
    const uint16_t pressed[2] = {(uint16_t)ctx->r4, (uint16_t)ctx->r5};
    const int32_t mode = aero_race_mode(rdram);
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    if (mode < RACE_MODE_ATTRACT_DEMO || mode > RACE_MODE_PERFECT_ENDING) cycle_player_view(rdram, ctx, 0, pressed[0]);
    update_player_cameras(rdram, ctx, 0);
    if (aero_race_mode(rdram) == RACE_MODE_VERSUS) {
        cycle_player_view(rdram, ctx, 1, pressed[1]);
        update_player_cameras(rdram, ctx, 1);
    }
    ctx->r29 = caller_stack;
}

static void set_finish_camera(uint8_t* rdram, int32_t index, uint32_t move) {
    MEM_W(RACE_CAMERA_HANDLER, player_view(rdram, index)) = (int32_t)move;
    const gpr camera = player_view(rdram, index);
    MEM_H(RACE_CAMERA_FLAGS, camera) = MEM_HU(RACE_CAMERA_FLAGS, camera) | RACE_CAMERA_FLAG_RESTART;
}

static uint32_t first_view_move(uint8_t* rdram) {
    return (uint32_t)MEM_W(RACE_CAMERA_HANDLER, player_view(rdram, 0));
}

void aero_start_finish_cameras(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    const int32_t mode = aero_race_mode(rdram);
    if (mode == RACE_MODE_VERSUS) {
        if (first_view_move(rdram) != AERO_ENTRY(aero_player1_finish_camera))
            set_finish_camera(rdram, 0, AERO_ENTRY(aero_player1_finish_camera));
        if (first_view_move(rdram) != AERO_ENTRY(aero_player2_finish_camera))
            set_finish_camera(rdram, 2, AERO_ENTRY(aero_player2_finish_camera));
        return;
    }
    const uint32_t move = mode == RACE_MODE_CHAMPIONSHIP ? AERO_ENTRY(aero_finish_camera)
                                                         : AERO_ENTRY(aero_orbiting_finish_camera);
    if (first_view_move(rdram) != move) set_finish_camera(rdram, 0, move);
}

static gpr player_panel(uint8_t* rdram, int32_t player) {
    return ELEMENT_W(PLAYER_PANELS, player);
}

static void create_panel(uint8_t* rdram, recomp_context* ctx, int32_t player, int32_t layout) {
    ELEMENT_W(PLAYER_PANELS, player) =
        (int32_t)aero_guest_result(rdram, ctx, AERO_ENTRY(aero_init_race_hud), layout, 0, 0, 0);
}

void aero_create_player_panels(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x18, LAYOUT_SINGLE = 0, LAYOUT_TOP = 1, LAYOUT_BOTTOM = 2 };
    const int32_t mode = MEM_BU(SETUP_MODE, RACE_SETUP);
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    if (mode == RACE_MODE_VERSUS) {
        create_panel(rdram, ctx, 0, LAYOUT_TOP);
        create_panel(rdram, ctx, 1, LAYOUT_BOTTOM);
    } else if (mode < RACE_MODE_COUNT) {
        create_panel(rdram, ctx, 0, LAYOUT_SINGLE);
        ELEMENT_W(PLAYER_PANELS, 1) = 0;
        link_node(rdram, ctx, ADD32(player_panel(rdram, 0), HUD_NEEDLE_NODE), SCENE_LIST_NODES);
    }
    ctx->r29 = caller_stack;
}

void aero_update_player_panels(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x18 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    update_object(rdram, ctx, AERO_ENTRY(aero_update_race_hud), player_panel(rdram, 0));
    if (aero_race_mode(rdram) == RACE_MODE_VERSUS) {
        update_object(rdram, ctx, AERO_ENTRY(aero_update_race_hud), player_panel(rdram, 1));
    }
    ctx->r29 = caller_stack;
}

void aero_update_race_car_nodes(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x28 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    for (int32_t i = 0; i < race_car_count(rdram); ++i) {
        update_object(rdram, ctx, AERO_ENTRY(aero_update_car_effects), aero_car(i));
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
    POINTEE_W(list) = POINTEE_W(holder);
    aero_guest_emit(rdram, list, GFX_PIPE_SYNC, 0);
    const gpr command = POINTEE_W(list);
    POINTEE_W(list) = (int32_t)ADD32(command, DISPLAY_COMMAND_SIZE);
    POINTEE_W(command) = (int32_t)GFX_SET_PRIMITIVE_COLOR;
    MEM_W(DISPLAY_COMMAND_ARGUMENT, command) = (int32_t)aero_rgba(
        MEM_BU(HUD_COLOR + COLOR_RED, panel), MEM_BU(HUD_COLOR + COLOR_GREEN, panel),
        MEM_BU(HUD_COLOR + COLOR_BLUE, panel), MEM_BU(HUD_COLOR + COLOR_ALPHA, panel));
    aero_guest_emit(rdram, list, GFX_SET_RENDER_MODE, RENDER_BLENDED);
    const int32_t kind = MEM_BU(MARKER_KIND, marker);
    if (kind == KIND_PLAIN || kind == KIND_OFFSET) {
        MEM_H(X_SLOT, stack) = (int16_t)(MEM_HU(MARKER_X, marker) + (kind == KIND_OFFSET ? OFFSET_X : 0));
        MEM_H(Y_SLOT, stack) = (int16_t)(MEM_HU(MARKER_Y, marker) + (kind == KIND_OFFSET ? OFFSET_Y : 0));
    }
    MEM_W(ARG_VARIANT, stack) = 0;
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_draw_hud_sprite), list, MEM_HU(X_SLOT, stack), MEM_HU(Y_SLOT, stack),
                    MEM_W(MARKER_SPRITE, marker));
    POINTEE_W(holder) = POINTEE_W(list);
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
    POINTEE_W(list) = POINTEE_W(holder);
    if (aero_hud_is_classic() && (MEM_HU(RACE_FLAGS, RACE_STATE) & RACE_FLAG_PAUSABLE) != 0) {
        const gpr first = player_panel(rdram, 0);
        draw_panel_marker(rdram, ctx, list, ADD32(first, HUD_SPEEDOMETER), first);
        if (aero_race_mode(rdram) == RACE_MODE_VERSUS) {
            const gpr second = player_panel(rdram, 1);
            draw_panel_marker(rdram, ctx, list, ADD32(second, HUD_SPEEDOMETER), second);
        }
    }
    POINTEE_W(holder) = POINTEE_W(list);
    ctx->r29 = caller_stack;
}

void aero_ignore_camera(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    (void)ctx;
}

#include "aero_guest_math.h"

#define COURSE_TRACK       AERO_GUEST(0x8013FF9Bu, 0x8013D01Bu)
#define RACE_STATE         AERO_GUEST(0x8013FC88u, 0x8013CD08u)
#define SCENE              AERO_GUEST(0x8019DDF0u, 0x8019ADF0u)
#define SKY_DISPLAY_LISTS  AERO_GUEST(0x80081F80u, 0x80081D10u)
#define COURSE_LIGHTS      AERO_GUEST(0x8008B3C8u, 0x8008AF78u)
#define LIGHT_INDICES      AERO_GUEST(0x8008B494u, 0x8008B044u)
#define IDENTITY_MATRIX    AERO_GUEST(0x80097130u, 0x80094A10u)

#define SKY_PARENT              AERO_GUEST(0x80095104u, 0x80092BE4u)
#define OPAQUE_SECTION_PARENT   AERO_GUEST(0x80095108u, 0x80092BE8u)
#define BLENDED_SECTION_PARENT  AERO_GUEST(0x80095110u, 0x80092BF0u)
#define OPAQUE_OBJECT_PARENT    AERO_GUEST(0x80095118u, 0x80092BF8u)
#define BLENDED_OBJECT_PARENT   AERO_GUEST(0x80095120u, 0x80092C00u)
#define DECAL_OBJECT_PARENT     AERO_GUEST(0x80095128u, 0x80092C08u)

#define INIT_NODE          AERO_ADDR(0x800204E0u, 0x80020E30u)
#define TABLE_COSINE       AERO_ADDR(0x8006AC50u, 0x8006B6E0u)
#define UPDATE_NODE_MATRIX AERO_ADDR(0x800207F4u, 0x80021180u)

enum {
    BIKINI_ISLAND = 1,

    CAMERA_VIEW = 0x08,
    CAMERA_INDEX = 0x10,
    CAMERA_EYE = 0x88,
    CAMERA_FAR = 0xBC,

    VIEW_WAYPOINT_INDEX = 0x04,
    VIEW_WAYPOINT = 0x08,
    VIEW_SKY = 0x0C,
    VIEW_OPAQUE_SECTIONS = 0xC4,
    VIEW_BLENDED_SECTIONS = 0x2BE4,
    VIEW_OPAQUE_OBJECTS = 0x5704,
    VIEW_BLENDED_OBJECTS = 0x8224,
    VIEW_DECAL_OBJECTS = 0xAD44,
    LIST_LENGTH = 60,

    NODE_SIZE = 0xB8,
    NODE_FLAGS = 0x04,
    NODE_MATERIAL = 0x06,
    NODE_FOG = 0x09,
    NODE_LIGHT = 0x0A,
    NODE_POSITION = 0x38,
    NODE_SCALE = 0x50,
    NODE_MATRIX = 0x5C,
    NODE_CHILD = 0xA0,
    NODE_DISPLAY_LIST = 0xAC,
    NODE_DRAWN = 0x001,
    NODE_HAS_MATRIX = 0x002,
    NODE_VISIBLE = 0x004,
    NODE_HIDDEN = 0x100,

    WAYPOINT_KIND = 0x00,
    WAYPOINT_FIRST_EXIT = 0x14,
    WAYPOINT_SECOND_EXIT = 0x24,
    WAYPOINT_FIRST_NEIGHBOR = 0x34,
    WAYPOINT_SECOND_NEIGHBOR = 0x36,
    WAYPOINT_FIRST_BRANCH_EXIT = 0x38,
    WAYPOINT_SECOND_BRANCH_EXIT = 0x48,
    WAYPOINT_BRANCH_NEIGHBOR = 0x88,

    SCENE_LAYER_COLORS = 0x1C,
    LAYER_SIZE = 0x38,
    SCENE_LIGHTS = 0x110,
    LIGHT_SIZE = 15,
    PRESET_SIZE = 27,
};

typedef struct { uint8_t red, green, blue; } LightColor;
typedef struct { int8_t x, y, z; } LightDirection;

typedef struct {
    LightColor ambient;
    LightColor first_color;
    LightDirection first_direction;
    LightColor second_color;
    LightDirection second_direction;
} SceneLight;

static gpr camera_view(uint8_t* rdram, gpr camera) {
    return MEM_W(CAMERA_VIEW, camera);
}

static void set_node_flags(uint8_t* rdram, gpr node, uint32_t flags) {
    MEM_H(NODE_FLAGS, node) = (int16_t)(MEM_HU(NODE_FLAGS, node) | flags);
}

static void init_node(uint8_t* rdram, recomp_context* ctx, gpr node, gpr parent) {
    aero_guest_call(rdram, ctx, INIT_NODE, node, parent, 0, 0);
}

void aero_init_course_sky(uint8_t* rdram, recomp_context* ctx) {
    const gpr node = ADD32(camera_view(rdram, ctx->r4), VIEW_SKY);
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    init_node(rdram, ctx, node, SKY_PARENT);
    MEM_H(NODE_MATERIAL, node) = 0;
    set_node_flags(rdram, node, NODE_DRAWN | NODE_HAS_MATRIX);
    const AeroMatrix identity = aero_guest_load_matrix(rdram, IDENTITY_MATRIX);
    aero_guest_store_matrix(rdram, ADD32(node, NODE_MATRIX), &identity);
    MEM_W(NODE_DISPLAY_LIST, node) = MEM_W(MEM_B(0, COURSE_TRACK) * 4, SKY_DISPLAY_LISTS);
    ctx->r29 = caller_stack;
}

typedef struct { int32_t nodes; gpr parent; } NodeList;

static void init_node_lists(uint8_t* rdram, recomp_context* ctx, gpr camera, const NodeList* lists, uint32_t count) {
    for (int32_t i = 0; i < LIST_LENGTH; ++i) {
        for (uint32_t list = 0; list < count; ++list) {
            const gpr first = ADD32(camera_view(rdram, camera), lists[list].nodes);
            init_node(rdram, ctx, ADD32(first, i * NODE_SIZE), lists[list].parent);
        }
    }
}

static gpr prepare_list_root(uint8_t* rdram, gpr camera, int32_t nodes) {
    const AeroMatrix half = aero_scale_matrix(0.5f, 0.5f, 0.5f);
    const gpr root = ADD32(camera_view(rdram, camera), nodes);
    set_node_flags(rdram, root, NODE_HAS_MATRIX);
    aero_guest_store_matrix(rdram, ADD32(root, NODE_MATRIX), &half);
    MEM_B(NODE_FOG, root) = 0;
    MEM_B(NODE_LIGHT, root) = 0;
    set_node_flags(rdram, root, NODE_VISIBLE);
    return root;
}

void aero_init_course_sections(uint8_t* rdram, recomp_context* ctx) {
    enum { LISTS = 2 };
    const gpr camera = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x80);
    const NodeList lists[LISTS] = {
        {VIEW_OPAQUE_SECTIONS, OPAQUE_SECTION_PARENT},
        {VIEW_BLENDED_SECTIONS, BLENDED_SECTION_PARENT},
    };
    init_node_lists(rdram, ctx, camera, lists, LISTS);
    for (uint32_t i = 0; i < LISTS; ++i) prepare_list_root(rdram, camera, lists[i].nodes);
    ctx->r29 = caller_stack;
}

void aero_init_course_objects(uint8_t* rdram, recomp_context* ctx) {
    enum { LISTS = 3 };
    const gpr camera = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x88);
    const NodeList lists[LISTS] = {
        {VIEW_OPAQUE_OBJECTS, OPAQUE_OBJECT_PARENT},
        {VIEW_BLENDED_OBJECTS, BLENDED_OBJECT_PARENT},
        {VIEW_DECAL_OBJECTS, DECAL_OBJECT_PARENT},
    };
    init_node_lists(rdram, ctx, camera, lists, LISTS);
    for (uint32_t i = 0; i < LISTS; ++i) {
        const gpr root = prepare_list_root(rdram, camera, lists[i].nodes);
        MEM_W(NODE_CHILD, root) = (int32_t)ADD32(root, NODE_SIZE);
    }
    ctx->r29 = caller_stack;
}

static int is_past_plane(uint8_t* rdram, gpr waypoint, int32_t plane, AeroVector point) {
    const AeroVector normal = aero_guest_load_vector(rdram, waypoint, plane);
    const float distance = normal.x * point.x + normal.y * point.y + normal.z * point.z +
                           aero_guest_load_f32(rdram, waypoint, plane + 12);
    return distance < 0.0f;
}

static int32_t next_waypoint_field(uint8_t* rdram, gpr waypoint, AeroVector eye) {
    if (is_past_plane(rdram, waypoint, WAYPOINT_FIRST_EXIT, eye)) return WAYPOINT_FIRST_NEIGHBOR;
    if (is_past_plane(rdram, waypoint, WAYPOINT_SECOND_EXIT, eye)) return WAYPOINT_SECOND_NEIGHBOR;
    int32_t branch;
    switch (MEM_BU(WAYPOINT_KIND, waypoint)) {
        case 2:
        case 3:
            branch = WAYPOINT_FIRST_BRANCH_EXIT;
            break;
        case 4:
        case 5:
            branch = WAYPOINT_SECOND_BRANCH_EXIT;
            break;
        default:
            return 0;
    }
    return is_past_plane(rdram, waypoint, branch, eye) ? WAYPOINT_BRANCH_NEIGHBOR : 0;
}

void aero_advance_camera_waypoint(uint8_t* rdram, recomp_context* ctx) {
    const gpr view = camera_view(rdram, ctx->r4);
    const gpr waypoint = MEM_W(VIEW_WAYPOINT, view);
    const int32_t field = next_waypoint_field(rdram, waypoint, aero_guest_load_vector(rdram, ctx->r4, CAMERA_EYE));
    if (field != 0) MEM_H(VIEW_WAYPOINT_INDEX, view) = MEM_H(field, waypoint);
    ctx->r2 = field != 0;
}

static int update_sky_visibility(uint8_t* rdram, gpr camera) {
    enum { FIRST_COVERED_WAYPOINT = 0x50, LAST_COVERED_WAYPOINT = 0x5C };
    enum { COVERED_COLOR = 0x0A150A15, OPEN_COLOR = 0x00010001 };
    const uint32_t waypoint = MEM_HU(VIEW_WAYPOINT_INDEX, camera_view(rdram, camera));
    if (MEM_B(0, COURSE_TRACK) != BIKINI_ISLAND) return 1;
    const int covered = waypoint >= FIRST_COVERED_WAYPOINT && waypoint <= LAST_COVERED_WAYPOINT;
    const gpr colors = ADD32(SCENE, MEM_W(CAMERA_INDEX, camera) * LAYER_SIZE);
    MEM_W(SCENE_LAYER_COLORS, colors) = covered ? COVERED_COLOR : OPEN_COLOR;
    return !covered;
}

void aero_update_sky_visibility(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = update_sky_visibility(rdram, ctx->r4);
}

static void follow_camera_with_sky(uint8_t* rdram, recomp_context* ctx, gpr camera) {
    const AeroVector eye = aero_guest_load_vector(rdram, camera, CAMERA_EYE);
    const float scale = (float)((double)aero_guest_load_f32(rdram, camera, CAMERA_FAR) * 0.007071067811865476);
    const AeroVector position = {
        (float)((double)eye.x * 5.0), (float)((double)eye.y * 5.0), (float)((double)eye.z * 5.0),
    };
    const gpr node = ADD32(camera_view(rdram, camera), VIEW_SKY);
    aero_guest_store_vector(rdram, node, NODE_SCALE, (AeroVector){scale, scale, scale});
    aero_guest_store_vector(rdram, node, NODE_POSITION, position);
    aero_guest_call(rdram, ctx, UPDATE_NODE_MATRIX, node, 0, 0, 0);
}

void aero_update_course_sky(uint8_t* rdram, recomp_context* ctx) {
    const gpr camera = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    if (update_sky_visibility(rdram, camera)) {
        follow_camera_with_sky(rdram, ctx, camera);
        const gpr node = ADD32(camera_view(rdram, camera), VIEW_SKY);
        MEM_H(NODE_FLAGS, node) = (int16_t)(MEM_HU(NODE_FLAGS, node) & ~(uint32_t)NODE_HIDDEN);
    } else {
        set_node_flags(rdram, ADD32(camera_view(rdram, camera), VIEW_SKY), NODE_HIDDEN);
    }
    ctx->r29 = caller_stack;
}

static float cycle_position(uint8_t* rdram, uint32_t period) {
    const uint32_t frame = (uint32_t)MEM_W(0, RACE_STATE) % period;
    return (float)((double)frame / (double)period);
}

static float swing_angle(uint8_t* rdram, recomp_context* ctx, uint32_t period, float low, float high) {
    const uint32_t angle = aero_float_to_u32(cycle_position(rdram, period) * 65535.0f) & 0xFFFF;
    const int32_t cosine = (int32_t)aero_guest_result(rdram, ctx, TABLE_COSINE, angle, 0, 0, 0);
    const double wave = (double)(float)cosine / 32767.0;
    const float blend = (float)((wave + 1.0) * 0.5);
    const float degrees = low * blend + high * (1.0f - blend);
    return (float)((double)degrees * 0.017453292519943295);
}

static LightDirection level_light(uint8_t* rdram, uint32_t period) {
    enum { LEVEL_LIGHT_HEIGHT = 0x3F };
    const float angle = (float)((double)cycle_position(rdram, period) * 6.283185307179586);
    return (LightDirection){
        (int8_t)(int32_t)((double)aero_sine(angle) * 109.985226181), LEVEL_LIGHT_HEIGHT,
        (int8_t)(int32_t)((double)aero_cosine(angle) * 109.985226181),
    };
}

static LightColor load_color(uint8_t* rdram, gpr source) {
    return (LightColor){MEM_BU(0, source), MEM_BU(1, source), MEM_BU(2, source)};
}

static SceneLight course_light(uint8_t* rdram) {
    const gpr preset = ADD32(COURSE_LIGHTS, MEM_B(0, COURSE_TRACK) * PRESET_SIZE);
    return (SceneLight){
        .ambient = load_color(rdram, preset),
        .first_color = load_color(rdram, ADD32(preset, 3)),
        .first_direction = {MEM_B(6, preset), MEM_B(7, preset), MEM_B(8, preset)},
    };
}

static SceneLight swinging_light(uint8_t* rdram, recomp_context* ctx) {
    const float climb = swing_angle(rdram, ctx, 80, 20.0f, 80.0f);
    const float height = 127.0f * aero_sine(climb);
    const double reach = 127.0f * aero_cosine(climb);
    const float turn = swing_angle(rdram, ctx, 60, 300.0f, 360.0f);
    return (SceneLight){
        .ambient = {150, 150, 150},
        .first_color = {50, 178, 255},
        .first_direction = {
            (int8_t)(int32_t)(reach * -0.5), (int8_t)(int32_t)height, (int8_t)(int32_t)(reach * 0.866025403),
        },
        .second_color = {13, 66, 84},
        .second_direction = {
            (int8_t)(int32_t)((double)aero_sine(turn) * 127.0), 0,
            (int8_t)(int32_t)((double)aero_cosine(turn) * 127.0),
        },
    };
}

static SceneLight circling_light(uint8_t* rdram) {
    return (SceneLight){
        .ambient = {100, 100, 100},
        .first_color = {50, 178, 255},
        .first_direction = level_light(rdram, 60),
        .second_color = {50, 178, 255},
        .second_direction = level_light(rdram, 80),
    };
}

static void store_light(uint8_t* rdram, uint32_t index, SceneLight light) {
    const gpr target = ADD32(SCENE, MEM_W(index * 4, LIGHT_INDICES) * LIGHT_SIZE + SCENE_LIGHTS);
    const uint8_t bytes[LIGHT_SIZE] = {
        light.ambient.red,         light.ambient.green,       light.ambient.blue,
        light.first_color.red,     light.first_color.green,   light.first_color.blue,
        (uint8_t)light.first_direction.x,  (uint8_t)light.first_direction.y,  (uint8_t)light.first_direction.z,
        light.second_color.red,    light.second_color.green,  light.second_color.blue,
        (uint8_t)light.second_direction.x, (uint8_t)light.second_direction.y, (uint8_t)light.second_direction.z,
    };
    for (int32_t i = 0; i < LIGHT_SIZE; ++i) MEM_B(i, target) = (int8_t)bytes[i];
}

void aero_animate_bikini_lights(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0xC8);
    store_light(rdram, 0, course_light(rdram));
    store_light(rdram, 1, swinging_light(rdram, ctx));
    store_light(rdram, 2, circling_light(rdram));
    ctx->r29 = caller_stack;
}

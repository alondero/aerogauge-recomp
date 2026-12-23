#include "aero_game_random.h"
#include "aero_guest_math.h"

#define PLAYER_HUDS     AERO_GUEST(0x8013F8A0u, 0x8013C920u)
#define SECOND_HUD      AERO_GUEST(0x8013FA3Cu, 0x8013CABCu)
#define RESULT_PANEL    AERO_GUEST(0x8013FBD8u, 0x8013CC58u)
#define MINIMAP         AERO_GUEST(0x8013FBE8u, 0x8013CC68u)
#define RACE_STATE      AERO_GUEST(0x8013FC88u, 0x8013CD08u)
#define COUNTDOWN       AERO_GUEST(0x8013FF38u, 0x8013CFB8u)
#define RACE_SETUP      AERO_GUEST(0x8013FF90u, 0x8013D010u)
#define CARS            AERO_GUEST(0x8013FFB0u, 0x8013D030u)
#define CRAFT_COLORS    AERO_GUEST(0x80082840u, 0x80082410u)
#define MINIMAP_ORIGINS AERO_GUEST(0x8008286Cu, 0x8008243Cu)
#define HUD_FRAMES      AERO_GUEST(0x800828B4u, 0x80082484u)
#define NEEDLE_POSITION AERO_GUEST(0x800828B8u, 0x80082488u)
#define NEEDLE_SCALE    AERO_GUEST(0x8013F880u, 0x8013C900u)
#define NEEDLE_ROTATION AERO_GUEST(0x8013F890u, 0x8013C910u)
#define HUD_PICTURES    AERO_GUEST(0x80082A20u, 0x800825F0u)
#define COURSE_MAPS     AERO_GUEST(0x80082C38u, 0x800827E4u)
#define MARKER_PICTURES AERO_GUEST(0x80082C98u, 0x80082844u)
#define IDENTITY_MATRIX AERO_GUEST(0x80097130u, 0x80094A10u)
#define NEEDLE_NAME     AERO_GUEST(0x80096290u, 0x80093B70u)
#define NEEDLE_LIST     AERO_GUEST(0x800995C0u, 0x80096E30u)

#define INIT_NODE         AERO_ADDR(0x800204E0u, 0x80020E30u)
#define APPROACH_IN_STEPS AERO_ADDR(0x800254F0u, 0x80026130u)

enum {
    CAR_STRIDE_USA = 0x20A0,
    CAR_STRIDE_JAPAN = 0x2094,

    HUD_COLOR = 0x00,
    HUD_SPEED = 0x04,
    HUD_SPEED_WIDTH = 0x10,
    HUD_SPEED_HEIGHT = 0x12,
    HUD_SPEED_TARGET = 0x14,
    HUD_SPEED_SHOWN = 0x16,
    HUD_SPEED_COLOR = 0x18,
    HUD_SPEED_GLOW = 0x19,
    HUD_SPEED_PICTURE = 0x1C,
    HUD_SPEED_DIGITS = 0x20,
    HUD_DIAL_STYLE = 0x24,
    HUD_DIAL = 0x26,
    HUD_NEEDLE_TARGET = 0x34,
    HUD_NEEDLE_SHOWN = 0x38,
    HUD_DIAL_PICTURE = 0x3C,
    HUD_NEEDLE_X = 0x40,
    HUD_NEEDLE_Y = 0x42,
    HUD_NEEDLE_NODE = 0x44,
    HUD_LIGHTS = 0xFC,
    HUD_LIGHTS_STAGE = 0x108,
    HUD_LIGHTS_PICTURE = 0x10C,
    HUD_SLIDER = 0x110,
    HUD_SLIDER_SIDE = 0x11C,
    HUD_SLIDER_ACTIVE = 0x11D,
    HUD_SLIDER_PICTURE = 0x120,
    HUD_POSITION = 0x124,
    HUD_POSITION_X2 = 0x130,
    HUD_POSITION_Y2 = 0x132,
    HUD_POSITION_PICTURE = 0x134,
    HUD_TIMES = 0x138,
    HUD_TIMES_PICTURES = 0x144,
    HUD_MAP = 0x164,
    HUD_FIELD_170 = 0x170,
    HUD_MAP_PICTURES = 0x174,
    HUD_GAUGE = 0x17C,
    HUD_GAUGE_PICTURES = 0x190,

    ANCHOR_SCREEN = 0x00,
    ANCHOR_BASE = 0x04,
    ANCHOR_OFFSET = 0x08,

    PICTURE_SIZE = 0x0C,

    NODE_FLAGS = 0x04,
    NODE_MATERIAL = 0x06,
    NODE_MATRIX = 0x5C,
    NODE_LIST = 0xAC,
    NODE_DRAWN = 0x0001,
    NODE_HAS_MATRIX = 0x0002,
    NEEDLE_MATERIAL = 0x10,

    RACE_FLAGS = 0x04,
    RACE_CAR_COUNT = 0x09,
    RACE_FLAG_PAUSABLE = 0x0002,
    RACE_FLAG_DEMO = 0x1000,

    SETUP_MODE = 0x00,
    SETUP_TRACK = 0x0B,
    SETUP_FIELD_18 = 0x18,
    MODE_VERSUS = 5,

    CAR_RANK = 0x08,
    CAR_CRAFT = 0x09,
    CAR_POSITION = 0x98,

    MINIMAP_PICTURE = 0x04,
    MINIMAP_MARKERS = 0x08,
    MARKER_SIZE = 0x0C,
    MARKER_COLOR = 0x04,
    MARKER_PICTURE = 0x08,
    LEADER_BLINK_COLOR = 10,
};

typedef enum {
    PICTURE_SPEED_WIDE = 0,
    PICTURE_SPEED_SPLIT = 1,
    PICTURE_SPEED_DIGITS = 2,
    PICTURE_DIAL_WIDE = 3,
    PICTURE_DIAL_SPLIT = 4,
    PICTURE_TIMES_EXTRA = 5,
    PICTURE_TIMES = 6,
    PICTURE_RESULT = 7,
    PICTURE_POSITION = 8,
    PICTURE_MAP = 9,
    PICTURE_MAP_FRAME = 10,
    PICTURE_GAUGE = 11,
    PICTURE_SLIDER = 16,
} HudPicture;

typedef struct {
    int16_t x, y;
} Point;

typedef enum { HUD_WIDE, HUD_SPLIT } HudStyle;

typedef struct {
    HudStyle style;
    Point speed, dial, needle, lights, slider, position, position_second, times, gauge;
    Point gauge_end;
} HudLayout;

static const HudLayout k_layouts[] = {
    {HUD_WIDE, {71, 207}, {247, 172}, {-160, 120}, {89, 103}, {160, 120}, {228, 31}, {116, 131}, {24, 16},
     {279, 106}, {-5, 51}},
    {HUD_SPLIT, {158, 98}, {230, 72}, {-160, 63}, {89, 48}, {160, 65}, {20, 16}, {116, 48}, {240, 16},
     {278, 48}, {-16, 27}},
    {HUD_SPLIT, {158, 210}, {230, 184}, {-160, 176}, {89, 160}, {160, 177}, {20, 190}, {116, 162}, {240, 128},
     {278, 160}, {-16, 27}},
};

static gpr car_at(uint32_t index) {
    return ADD32(CARS, index * AERO_BRANCH(CAR_STRIDE_USA, CAR_STRIDE_JAPAN));
}

static int32_t picture(HudPicture index) {
    return (int32_t)ADD32(HUD_PICTURES, index * PICTURE_SIZE);
}

static void set_point(uint8_t* rdram, gpr record, int32_t offset, Point point) {
    MEM_H(offset, record) = point.x;
    MEM_H(offset + 2, record) = point.y;
}

static Point offset_point(Point from, int32_t x, int32_t y) {
    return (Point){(int16_t)(from.x + x), (int16_t)(from.y + y)};
}

static void place_anchor(uint8_t* rdram, gpr anchor) {
    for (int axis = 0; axis < 4; axis += 2) {
        MEM_H(ANCHOR_SCREEN + axis, anchor) =
            (int16_t)(MEM_HU(ANCHOR_BASE + axis, anchor) + MEM_H(ANCHOR_OFFSET + axis, anchor));
    }
}

static void init_anchor(uint8_t* rdram, gpr hud, int32_t offset, Point base) {
    const gpr anchor = ADD32(hud, offset);
    set_point(rdram, anchor, ANCHOR_OFFSET, (Point){0, 0});
    set_point(rdram, anchor, ANCHOR_BASE, base);
    set_point(rdram, anchor, ANCHOR_SCREEN, base);
}

static void set_color(uint8_t* rdram, gpr color, uint32_t rgba) {
    for (int i = 0; i < 4; ++i) MEM_B(i, color) = (int8_t)(rgba >> (24 - i * 8));
}

static Point point_arguments(const recomp_context* ctx) {
    return (Point){(int16_t)ctx->r5, (int16_t)ctx->r6};
}

static void init_speed(uint8_t* rdram, gpr hud, Point base, int32_t style) {
    init_anchor(rdram, hud, HUD_SPEED, base);
    set_color(rdram, ADD32(hud, HUD_SPEED_COLOR), 0xF504047Fu);
    if (style == HUD_WIDE || style == HUD_SPLIT) {
        MEM_W(HUD_SPEED_PICTURE, hud) = picture(style == HUD_WIDE ? PICTURE_SPEED_WIDE : PICTURE_SPEED_SPLIT);
        MEM_H(HUD_SPEED_WIDTH, hud) = style == HUD_WIDE ? 46 : 10;
        MEM_H(HUD_SPEED_HEIGHT, hud) = 9;
    }
    MEM_W(HUD_SPEED_DIGITS, hud) = picture(PICTURE_SPEED_DIGITS);
    MEM_H(HUD_SPEED_TARGET, hud) = 0;
    MEM_H(HUD_SPEED_SHOWN, hud) = 0;
}

void aero_init_hud_speed(uint8_t* rdram, recomp_context* ctx) {
    init_speed(rdram, ctx->r4, point_arguments(ctx), (int32_t)ctx->r7);
}

static void init_needle_node(uint8_t* rdram, recomp_context* ctx, gpr node) {
    enum { FRAME = 0x18 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    aero_guest_call(rdram, ctx, INIT_NODE, node, NEEDLE_NAME, 0, 0);
    MEM_H(NODE_FLAGS, node) = MEM_HU(NODE_FLAGS, node) | NODE_DRAWN | NODE_HAS_MATRIX;
    MEM_H(NODE_MATERIAL, node) = NEEDLE_MATERIAL;
    const AeroMatrix identity = aero_guest_load_matrix(rdram, IDENTITY_MATRIX);
    aero_guest_store_matrix(rdram, ADD32(node, NODE_MATRIX), &identity);
    ctx->r29 = caller_stack;
}

void aero_init_hud_needle_node(uint8_t* rdram, recomp_context* ctx) {
    init_needle_node(rdram, ctx, ctx->r4);
}

static int32_t dial_picture(int32_t style) {
    if (style == HUD_WIDE) return picture(PICTURE_DIAL_WIDE);
    return style == HUD_SPLIT ? picture(PICTURE_DIAL_SPLIT) : 0;
}

static void init_dial(uint8_t* rdram, recomp_context* ctx, gpr hud, Point base, Point needle, int32_t style) {
    enum { FRAME = 0x20 };
    init_anchor(rdram, hud, HUD_DIAL, base);
    MEM_B(HUD_DIAL_STYLE, hud) = (int8_t)style;
    MEM_W(HUD_DIAL_PICTURE, hud) = dial_picture(style);
    aero_guest_store_f32(rdram, hud, HUD_NEEDLE_TARGET, 0.0f);
    aero_guest_store_f32(rdram, hud, HUD_NEEDLE_SHOWN, 0.0f);
    set_point(rdram, hud, HUD_NEEDLE_X, needle);
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    init_needle_node(rdram, ctx, ADD32(hud, HUD_NEEDLE_NODE));
    ctx->r29 = caller_stack;
}

void aero_init_hud_dial(uint8_t* rdram, recomp_context* ctx) {
    const Point needle = {(int16_t)ctx->r7, MEM_H(0x12, ctx->r29)};
    init_dial(rdram, ctx, ctx->r4, point_arguments(ctx), needle, MEM_W(0x14, ctx->r29));
}

static void init_lights(uint8_t* rdram, gpr hud, Point base) {
    init_anchor(rdram, hud, HUD_LIGHTS, base);
    MEM_B(HUD_LIGHTS_STAGE, hud) = 1;
    MEM_W(HUD_LIGHTS_PICTURE, hud) = 0;
}

void aero_init_hud_lights(uint8_t* rdram, recomp_context* ctx) {
    init_lights(rdram, ctx->r4, point_arguments(ctx));
}

static void init_slider(uint8_t* rdram, gpr hud, Point base) {
    init_anchor(rdram, hud, HUD_SLIDER, base);
    MEM_B(HUD_SLIDER_SIDE, hud) = 0;
    MEM_W(HUD_SLIDER_PICTURE, hud) = picture(PICTURE_SLIDER);
}

void aero_init_hud_slider(uint8_t* rdram, recomp_context* ctx) {
    init_slider(rdram, ctx->r4, point_arguments(ctx));
}

static int is_unranked_race(uint8_t* rdram) {
    const int32_t mode = MEM_B(SETUP_MODE, RACE_SETUP);
    return mode == MODE_VERSUS || (mode == 0 && MEM_BU(SETUP_FIELD_18, RACE_SETUP) == 1);
}

static void init_position(uint8_t* rdram, gpr hud, Point base, Point second) {
    init_anchor(rdram, hud, HUD_POSITION, base);
    set_point(rdram, hud, HUD_POSITION_X2, second);
    MEM_W(HUD_POSITION_PICTURE, hud) = is_unranked_race(rdram) ? 0 : picture(PICTURE_POSITION);
}

void aero_init_hud_position(uint8_t* rdram, recomp_context* ctx) {
    const Point second = {(int16_t)ctx->r7, MEM_H(0x12, ctx->r29)};
    init_position(rdram, ctx->r4, point_arguments(ctx), second);
}

static void init_times(uint8_t* rdram, gpr hud, Point base) {
    init_anchor(rdram, hud, HUD_TIMES, base);
    const int versus = MEM_B(SETUP_MODE, RACE_SETUP) == MODE_VERSUS;
    const int32_t pictures[] = {
        (int32_t)AERO_GUEST(0x8008C8C4u, 0x8008C464u), (int32_t)AERO_GUEST(0x8008C8CCu, 0x8008C46Cu),
        picture(PICTURE_TIMES), versus ? 0 : picture(PICTURE_TIMES_EXTRA),
    };
    for (int i = 0; i < 4; ++i) MEM_W(HUD_TIMES_PICTURES + i * 4, hud) = pictures[i];
}

void aero_init_hud_times(uint8_t* rdram, recomp_context* ctx) {
    init_times(rdram, ctx->r4, point_arguments(ctx));
}

static void init_map(uint8_t* rdram, gpr hud, Point base) {
    init_anchor(rdram, hud, HUD_MAP, base);
    MEM_W(HUD_MAP_PICTURES, hud) = picture(PICTURE_MAP_FRAME);
    MEM_W(HUD_MAP_PICTURES + 4, hud) = picture(PICTURE_MAP);
}

void aero_init_hud_map(uint8_t* rdram, recomp_context* ctx) {
    init_map(rdram, ctx->r4, point_arguments(ctx));
}

static void init_gauge(uint8_t* rdram, gpr hud, Point base, const Point parts[3]) {
    static const uint8_t part_slots[3] = {0x04, 0x0C, 0x08};
    const gpr gauge = ADD32(hud, HUD_GAUGE);
    set_point(rdram, gauge, 0, base);
    for (int i = 0; i < 3; ++i) {
        set_point(rdram, gauge, part_slots[i], offset_point(base, parts[i].x, parts[i].y));
        MEM_W(HUD_GAUGE_PICTURES + i * 4, hud) = picture(PICTURE_GAUGE + i);
    }
}

void aero_init_hud_gauge(uint8_t* rdram, recomp_context* ctx) {
    const gpr stack = ctx->r29;
    const Point parts[3] = {
        {(int16_t)ctx->r7, MEM_H(0x12, stack)},
        {MEM_H(0x16, stack), MEM_H(0x1A, stack)},
        {MEM_H(0x1E, stack), MEM_H(0x22, stack)},
    };
    init_gauge(rdram, ctx->r4, point_arguments(ctx), parts);
}

static void init_result_panel(uint8_t* rdram) {
    enum { PANEL_VERSUS = 0x00, PANEL_POINT = 0x02, PANEL_PICTURE = 0x08 };
    const int versus = MEM_B(SETUP_MODE, RACE_SETUP) == MODE_VERSUS;
    MEM_B(PANEL_VERSUS, RESULT_PANEL) = versus;
    set_point(rdram, RESULT_PANEL, PANEL_POINT, versus ? (Point){92, 113} : (Point){170, 16});
    MEM_W(PANEL_PICTURE, RESULT_PANEL) = is_unranked_race(rdram) ? 0 : picture(PICTURE_RESULT);
}

void aero_init_result_panel(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    init_result_panel(rdram);
}

void aero_init_race_hud(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x40, LAYOUTS = sizeof(k_layouts) / sizeof(k_layouts[0]) };
    const uint32_t kind = (uint32_t)ctx->r4;
    init_result_panel(rdram);
    if (kind >= LAYOUTS) return;
    const HudLayout* layout = &k_layouts[kind];
    const gpr hud = kind == 2 ? SECOND_HUD : PLAYER_HUDS;
    const Point gauge_parts[3] = {{0, 0}, {12, 4}, layout->gauge_end};
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    init_speed(rdram, hud, layout->speed, layout->style);
    init_dial(rdram, ctx, hud, layout->dial, layout->needle, layout->style);
    init_lights(rdram, hud, layout->lights);
    init_slider(rdram, hud, layout->slider);
    init_position(rdram, hud, layout->position, layout->position_second);
    init_times(rdram, hud, layout->times);
    MEM_B(HUD_FIELD_170, hud) = 1;
    if (kind == 0) init_map(rdram, hud, (Point){20, 194});
    init_gauge(rdram, hud, layout->gauge, gauge_parts);
    set_color(rdram, ADD32(hud, HUD_COLOR), 0x00868BFFu);
    ctx->r29 = caller_stack;
    ctx->r2 = hud;
}

static gpr marker_at(uint32_t slot) {
    return ADD32(MINIMAP, MINIMAP_MARKERS + slot * MARKER_SIZE);
}

static void color_marker(uint8_t* rdram, gpr color, int32_t craft) {
    const gpr source = ADD32(CRAFT_COLORS, (uint32_t)craft * 4);
    for (int i = 0; i < 4; ++i) MEM_B(i, color) = MEM_B(i, source);
}

void aero_color_minimap_marker(uint8_t* rdram, recomp_context* ctx) {
    color_marker(rdram, ctx->r4, (int32_t)ctx->r5);
}

static void place_marker(uint8_t* rdram, uint32_t slot, uint32_t car_index) {
    enum { CHINATOWN = 2, CHINATOWN_JAM = 4, CENTER_X = 40, CENTER_Y = 51 };
    const int32_t track = MEM_B(SETUP_TRACK, RACE_SETUP);
    const gpr origin = ADD32(MINIMAP_ORIGINS, track * 12);
    const gpr car = car_at(car_index);
    const float east = aero_guest_load_f32(rdram, car, CAR_POSITION) - aero_guest_load_f32(rdram, origin, 0);
    const float north = aero_guest_load_f32(rdram, car, CAR_POSITION + 8) - aero_guest_load_f32(rdram, origin, 8);
    const int turned = track == CHINATOWN || track == CHINATOWN_JAM;
    const float across = turned ? north : east;
    const float down = turned ? -east : north;
    const float x = (float)((double)across * 0.051) + (float)(MEM_HU(0, MINIMAP) + CENTER_X);
    const float y = (float)((double)down * 0.051) + (float)(MEM_HU(2, MINIMAP) + CENTER_Y);
    const gpr marker = marker_at(slot);
    MEM_H(0, marker) = (int16_t)aero_float_to_u32(x - 4.0f);
    MEM_H(2, marker) = (int16_t)aero_float_to_u32(y - 4.0f);
}

void aero_place_minimap_marker(uint8_t* rdram, recomp_context* ctx) {
    place_marker(rdram, (uint32_t)ctx->r4, (uint32_t)ctx->r5);
}

void aero_init_minimap(uint8_t* rdram, recomp_context* ctx) {
    enum { FIRST_PICTURE = 1 };
    (void)ctx;
    set_point(rdram, MINIMAP, 0, (Point){20, 70});
    MEM_W(MINIMAP_PICTURE, MINIMAP) =
        (int32_t)ADD32(COURSE_MAPS, MEM_B(SETUP_TRACK, RACE_SETUP) * PICTURE_SIZE);
    for (int32_t i = 0; i < MEM_BU(RACE_CAR_COUNT, RACE_STATE); ++i) {
        place_marker(rdram, i, i);
        color_marker(rdram, ADD32(marker_at(i), MARKER_COLOR), MEM_B(CAR_CRAFT, car_at(i)));
        MEM_W(MARKER_PICTURE, marker_at(i)) = (int32_t)ADD32(MARKER_PICTURES, FIRST_PICTURE * PICTURE_SIZE);
    }
}

static void update_minimap(uint8_t* rdram) {
    uint32_t slot = 0;
    for (int32_t i = 0; i < MEM_BU(RACE_CAR_COUNT, RACE_STATE); ++i) {
        const gpr car = car_at(i);
        int32_t craft = MEM_B(CAR_CRAFT, car);
        int plain = 0;
        if (i == 0) {
            if (MEM_W(0, RACE_STATE) & 1) craft = LEADER_BLINK_COLOR;
        } else {
            const int32_t rank = MEM_BU(CAR_RANK, car);
            const int32_t player_rank = MEM_BU(CAR_RANK, CARS);
            if (rank < player_rank) slot = rank;
            else if (rank > player_rank) slot = rank - 1;
            plain = rank != 1;
        }
        const gpr marker = marker_at(slot);
        MEM_W(MARKER_PICTURE, marker) = (int32_t)ADD32(MARKER_PICTURES, plain * PICTURE_SIZE);
        color_marker(rdram, ADD32(marker, MARKER_COLOR), craft);
        place_marker(rdram, slot, i);
    }
}

void aero_update_minimap(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    update_minimap(rdram);
}

static void update_needle(uint8_t* rdram, recomp_context* ctx, gpr hud) {
    enum { FRAME = 0x70, APPROACH_STEPS = 3 };
    const gpr node = ADD32(hud, HUD_NEEDLE_NODE);
    const int racing = (MEM_HU(RACE_FLAGS, RACE_STATE) & RACE_FLAG_PAUSABLE) != 0;
    MEM_W(NODE_LIST, node) = racing ? (int32_t)NEEDLE_LIST : 0;

    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    aero_guest_call(rdram, ctx, APPROACH_IN_STEPS, ADD32(hud, HUD_NEEDLE_SHOWN), MEM_W(HUD_NEEDLE_TARGET, hud),
                    APPROACH_STEPS, 0);
    ctx->r29 = caller_stack;

    const AeroVector position = {
        (float)(MEM_H(HUD_NEEDLE_X, hud) + MEM_HU(HUD_DIAL, hud) + 27),
        (float)(MEM_H(HUD_NEEDLE_Y, hud) - MEM_HU(HUD_DIAL + 2, hud) - 26), 0.0f,
    };
    const AeroVector scale = {1.0f, 1.0f, 1.0f};
    const float speed = aero_guest_load_f32(rdram, hud, HUD_NEEDLE_SHOWN);
    const AeroVector rotation = {0.0f, 0.0f, 37.0f - speed / 285.0f * 216.0f};
    aero_guest_store_vector(rdram, NEEDLE_POSITION, 0, position);
    aero_guest_store_vector(rdram, NEEDLE_SCALE, 0, scale);
    aero_guest_store_vector(rdram, NEEDLE_ROTATION, 0, rotation);
    const AeroMatrix matrix = aero_node_matrix(&position, &rotation, &scale, AERO_ROTATE_4);
    MEM_H(NODE_FLAGS, node) = MEM_HU(NODE_FLAGS, node) | NODE_HAS_MATRIX;
    aero_guest_store_matrix(rdram, ADD32(node, NODE_MATRIX), &matrix);
}

void aero_update_hud_needle(uint8_t* rdram, recomp_context* ctx) {
    update_needle(rdram, ctx, ctx->r4);
}

static void step_shown_speed(uint8_t* rdram, gpr hud) {
    const int32_t target = MEM_H(HUD_SPEED_TARGET, hud);
    const int32_t shown = MEM_H(HUD_SPEED_SHOWN, hud);
    const gpr offset = ADD32(hud, HUD_SPEED + ANCHOR_OFFSET);
    MEM_H(0, offset) = shown < target ? MEM_H(0, offset) ^ 2 : 0;
    MEM_H(2, offset) = 0;
    if (shown > target) MEM_H(HUD_SPEED_SHOWN, hud) = shown - 1;
    else if (shown < target) MEM_H(HUD_SPEED_SHOWN, hud) = shown + 1;
}

static float unsigned_to_float(uint32_t value) {
    const float converted = (float)(int32_t)value;
    return (int32_t)value < 0 ? converted + 4294967296.0f : converted;
}

static uint8_t speed_glow(uint8_t* rdram, gpr hud) {
    const float fraction = (float)((double)MEM_H(HUD_SPEED_SHOWN, hud) / 100.0);
    const float cycle = -45.0f * fraction + 60.0f;
    const uint32_t period = aero_float_to_u32(cycle);
    const uint32_t step = period != 0 ? (uint32_t)MEM_W(0, RACE_STATE) % period : 0;
    const float wave = aero_sine((float)((double)(unsigned_to_float(step) / cycle) * (2.0 * AERO_PI)));
    return (uint8_t)aero_float_to_u32(236.0f * (0.0f <= wave ? wave : -wave) + 4.0f);
}

static void update_speed(uint8_t* rdram, gpr hud) {
    step_shown_speed(rdram, hud);
    MEM_B(HUD_SPEED_GLOW, hud) = (int8_t)speed_glow(rdram, hud);
    place_anchor(rdram, ADD32(hud, HUD_SPEED));
}

void aero_update_hud_speed(uint8_t* rdram, recomp_context* ctx) {
    update_speed(rdram, ctx->r4);
}

static int32_t countdown_picture(int32_t seconds) {
    static const uint32_t pictures[][2] = {
        {0x80082B6Cu, 0x80082730u}, {0x80082B60u, 0x8008273Cu}, {0x80082B78u, 0x80082748u},
    };
    return seconds >= 1 && seconds <= 3 ? (int32_t)pictures[seconds - 1][aero_japan ? 1 : 0] : 0;
}

static void update_lights(uint8_t* rdram, gpr hud) {
    const gpr anchor = ADD32(hud, HUD_LIGHTS);
    const int32_t seconds = MEM_W(0, COUNTDOWN);
    MEM_W(HUD_LIGHTS_PICTURE, hud) = countdown_picture(seconds);
    if (seconds == 3) {
        MEM_H(ANCHOR_OFFSET + 2, anchor) = -8;
        MEM_B(HUD_LIGHTS_STAGE, hud) = (int8_t)(MEM_BU(HUD_LIGHTS_STAGE, hud) + 1);
    } else if (seconds != 1 && seconds != 2) {
        MEM_H(ANCHOR_OFFSET + 2, anchor) = 0;
        if (MEM_BU(HUD_LIGHTS_STAGE, hud) >= 2) MEM_B(HUD_LIGHTS_STAGE, hud) = 0;
    }
    place_anchor(rdram, anchor);
}

void aero_update_hud_lights(uint8_t* rdram, recomp_context* ctx) {
    update_lights(rdram, ctx->r4);
}

static void update_slider(uint8_t* rdram, gpr hud) {
    enum { SIDE_RIGHT = 1, SIDE_LEFT = 2, STEP = 16, TRAVEL = 64 };
    const gpr anchor = ADD32(hud, HUD_SLIDER);
    const int32_t side = MEM_BU(HUD_SLIDER_SIDE, hud);
    if (side == SIDE_RIGHT || side == SIDE_LEFT) {
        const int right = side == SIDE_RIGHT;
        const int16_t offset = (int16_t)(MEM_H(ANCHOR_OFFSET, anchor) + (right ? STEP : -STEP));
        MEM_H(ANCHOR_BASE, anchor) = right ? 192 : 96;
        MEM_H(ANCHOR_OFFSET, anchor) = (right ? offset > TRAVEL : offset < -TRAVEL) ? 0 : offset;
    } else if (MEM_BU(HUD_SLIDER_ACTIVE, hud) != 0) {
        MEM_H(ANCHOR_BASE, anchor) = 160;
        MEM_H(ANCHOR_OFFSET, anchor) = 0;
        MEM_B(HUD_SLIDER_ACTIVE, hud) = 0;
    }
    place_anchor(rdram, anchor);
}

void aero_update_hud_slider(uint8_t* rdram, recomp_context* ctx) {
    update_slider(rdram, ctx->r4);
}

static void flicker_color(uint8_t* rdram, gpr hud) {
    enum { FLICKER_SPEED = 50 };
    const int32_t chance = aero_game_random_next(rdram) >> 8;
    const int red = chance < MEM_H(HUD_SPEED_TARGET, hud) - FLICKER_SPEED;
    set_color(rdram, ADD32(hud, HUD_COLOR), red ? 0xFF0000FFu : 0x00868BFFu);
}

void aero_update_race_hud(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x20 };
    const gpr hud = ctx->r4;
    if (hud == 0 || (MEM_HU(RACE_FLAGS, RACE_STATE) & RACE_FLAG_DEMO) != 0) return;
    update_speed(rdram, hud);
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    update_needle(rdram, ctx, hud);
    ctx->r29 = caller_stack;
    if (MEM_BU(HUD_LIGHTS_STAGE, hud) != 0) update_lights(rdram, hud);
    if (MEM_BU(HUD_SLIDER_ACTIVE, hud) != 0) update_slider(rdram, hud);
    update_minimap(rdram);
    flicker_color(rdram, hud);
    MEM_W(0, HUD_FRAMES) = (int32_t)((uint32_t)MEM_W(0, HUD_FRAMES) + 1);
}

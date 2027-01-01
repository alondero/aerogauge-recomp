#include "aero_game_random.h"
#include "aero_guest_math.h"
#include "aero_hud_telemetry.h"
#include "aero_race.h"
#include "aero_race_options.h"

enum {
    HUD_PICTURE_SIZE = 0x0C,
    COORDINATE_SIZE = 2,
    POINT_SIZE = 4,

    NEEDLE_MATERIAL = 0x10,
    HUD_COLOR_NORMAL = 0x00868BFF,

    LEADER_BLINK_COLOR = 10,
};

#define HUD_COLOR_ALARM  0xFF0000FFu
#define DAMAGE_COLOR     0xF504047Fu

typedef enum {
    PICTURE_DAMAGE_WIDE = 0,
    PICTURE_DAMAGE_SPLIT = 1,
    PICTURE_DAMAGE_BAR = 2,
    PICTURE_DIAL_WIDE = 3,
    PICTURE_DIAL_SPLIT = 4,
    PICTURE_POSITION_LABEL = 5,
    PICTURE_RANK_SLASH = 6,
    PICTURE_TOTAL_TIME_LABEL = 7,
    PICTURE_LAP_TIME_LABEL = 8,
    PICTURE_VIEW_LABELS = 9,
    PICTURE_VIEW_BACKGROUND = 10,
    PICTURE_TEMPERATURE_FRAME = 11,
    PICTURE_TEMPERATURE_LABEL = 12,
    PICTURE_TEMPERATURE_BAR = 13,
    PICTURE_WRONG_WAY_ARROW = 16,
} HudPicture;

typedef struct {
    int16_t x, y;
} Point;

typedef enum { HUD_WIDE, HUD_SPLIT } HudStyle;

typedef struct {
    HudStyle style;
    Point damage, speedometer, needle, message, wrong_way, lap_times, lap_message, rank, temperature;
    Point temperature_label;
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
    return ADD32(CARS, index * CAR_STRIDE);
}

static int32_t picture(HudPicture index) {
    return (int32_t)ADD32(HUD_PICTURES, index * HUD_PICTURE_SIZE);
}

static void set_point(uint8_t* rdram, gpr record, int32_t offset, Point point) {
    MEM_H(offset, record) = point.x;
    MEM_H(offset + COORDINATE_SIZE, record) = point.y;
}

static Point offset_point(Point from, int32_t x, int32_t y) {
    return (Point){(int16_t)(from.x + x), (int16_t)(from.y + y)};
}

static void place_anchor(uint8_t* rdram, gpr anchor) {
    for (int axis = 0; axis < POINT_SIZE; axis += COORDINATE_SIZE) {
        MEM_H(HUD_ANCHOR_X + axis, anchor) =
            (int16_t)(MEM_HU(HUD_ANCHOR_BASE_X + axis, anchor) + MEM_H(HUD_ANCHOR_OFFSET_X + axis, anchor));
    }
}

static void init_anchor(uint8_t* rdram, gpr hud, int32_t offset, Point base) {
    const gpr anchor = ADD32(hud, offset);
    set_point(rdram, anchor, HUD_ANCHOR_OFFSET_X, (Point){0, 0});
    set_point(rdram, anchor, HUD_ANCHOR_BASE_X, base);
    set_point(rdram, anchor, HUD_ANCHOR_X, base);
}

static void set_color(uint8_t* rdram, gpr color, uint32_t rgba) {
    for (int i = 0; i < COLOR_SIZE; ++i) ELEMENT_B(color, i) = (int8_t)(rgba >> (24 - i * 8));
}

static Point point_arguments(const recomp_context* ctx) {
    return (Point){(int16_t)ctx->r5, (int16_t)ctx->r6};
}

static void init_damage(uint8_t* rdram, gpr hud, Point base, int32_t style) {
    init_anchor(rdram, hud, HUD_DAMAGE, base);
    set_color(rdram, ADD32(hud, HUD_DAMAGE_COLOR), DAMAGE_COLOR);
    if (style == HUD_WIDE || style == HUD_SPLIT) {
        MEM_W(HUD_DAMAGE_FRAME, hud) = picture(style == HUD_WIDE ? PICTURE_DAMAGE_WIDE : PICTURE_DAMAGE_SPLIT);
        MEM_H(HUD_DAMAGE_BAR_X, hud) = style == HUD_WIDE ? 46 : 10;
        MEM_H(HUD_DAMAGE_BAR_Y, hud) = 9;
    }
    MEM_W(HUD_DAMAGE_BAR, hud) = picture(PICTURE_DAMAGE_BAR);
    MEM_H(HUD_DAMAGE_PERCENT, hud) = 0;
    MEM_H(HUD_DAMAGE_SHOWN, hud) = 0;
}

void aero_init_hud_damage(uint8_t* rdram, recomp_context* ctx) {
    init_damage(rdram, ctx->r4, point_arguments(ctx), (int32_t)ctx->r7);
}

static void init_needle_node(uint8_t* rdram, recomp_context* ctx, gpr node) {
    enum { FRAME = 0x18 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_init_node), node, NEEDLE_NAME, 0, 0);
    MEM_H(NODE_FLAGS, node) = MEM_HU(NODE_FLAGS, node) | NODE_FLAG_DRAWN | NODE_FLAG_HAS_MATRIX;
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

static void init_speedometer(uint8_t* rdram, recomp_context* ctx, gpr hud, Point base, Point needle, int32_t style) {
    enum { FRAME = 0x20 };
    init_anchor(rdram, hud, HUD_SPEEDOMETER_X, base);
    MEM_B(HUD_SPEEDOMETER_STYLE, hud) = (int8_t)style;
    MEM_W(HUD_SPEEDOMETER_PICTURE, hud) = dial_picture(style);
    aero_guest_store_f32(rdram, hud, HUD_SPEED, 0.0f);
    aero_guest_store_f32(rdram, hud, HUD_SPEED_SHOWN, 0.0f);
    set_point(rdram, hud, HUD_NEEDLE_X, needle);
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    init_needle_node(rdram, ctx, ADD32(hud, HUD_NEEDLE_NODE));
    ctx->r29 = caller_stack;
}

void aero_init_hud_speedometer(uint8_t* rdram, recomp_context* ctx) {
    const Point needle = {(int16_t)ctx->r7, MEM_H(STACK_ARGUMENT_HALF(4), ctx->r29)};
    init_speedometer(rdram, ctx, ctx->r4, point_arguments(ctx), needle, MEM_W(STACK_ARGUMENT(5), ctx->r29));
}

static void init_message(uint8_t* rdram, gpr hud, Point base) {
    init_anchor(rdram, hud, HUD_MESSAGE, base);
    MEM_B(HUD_MESSAGE_STAGE, hud) = 1;
    MEM_W(HUD_MESSAGE_PICTURE, hud) = 0;
}

void aero_init_hud_start_message(uint8_t* rdram, recomp_context* ctx) {
    init_message(rdram, ctx->r4, point_arguments(ctx));
}

static void init_wrong_way(uint8_t* rdram, gpr hud, Point base) {
    init_anchor(rdram, hud, HUD_WRONG_WAY, base);
    MEM_B(HUD_WRONG_WAY_TURN, hud) = 0;
    MEM_W(HUD_WRONG_WAY_ARROW, hud) = picture(PICTURE_WRONG_WAY_ARROW);
}

void aero_init_hud_wrong_way(uint8_t* rdram, recomp_context* ctx) {
    init_wrong_way(rdram, ctx->r4, point_arguments(ctx));
}

static int is_unranked_race(uint8_t* rdram) {
    const int32_t mode = MEM_B(SETUP_MODE, RACE_SETUP);
    return mode == RACE_MODE_VERSUS || (mode == RACE_MODE_TIME_ATTACK && MEM_BU(SETUP_ENDLESS_LAPS, RACE_SETUP) == 1);
}

static void init_lap_times(uint8_t* rdram, gpr hud, Point base, Point second) {
    init_anchor(rdram, hud, HUD_LAP_TIMES, base);
    set_point(rdram, hud, HUD_LAP_MESSAGE_X, second);
    MEM_W(HUD_LAP_TIMES_LABEL, hud) = is_unranked_race(rdram) ? 0 : picture(PICTURE_LAP_TIME_LABEL);
}

void aero_init_hud_lap_times(uint8_t* rdram, recomp_context* ctx) {
    const Point second = {(int16_t)ctx->r7, MEM_H(STACK_ARGUMENT_HALF(4), ctx->r29)};
    init_lap_times(rdram, ctx->r4, point_arguments(ctx), second);
}

static void init_rank(uint8_t* rdram, gpr hud, Point base) {
    init_anchor(rdram, hud, HUD_RANK, base);
    const int versus = MEM_B(SETUP_MODE, RACE_SETUP) == RACE_MODE_VERSUS;
    const int32_t pictures[] = {
        (int32_t)FONT_RANK, (int32_t)FONT_CLOCK, picture(PICTURE_RANK_SLASH),
        versus ? 0 : picture(PICTURE_POSITION_LABEL),
    };
    for (int i = 0; i < 4; ++i) MEM_W(FIELD_ELEMENT_W(HUD_RANK_FONT, i), hud) = pictures[i];
}

void aero_init_hud_rank(uint8_t* rdram, recomp_context* ctx) {
    init_rank(rdram, ctx->r4, point_arguments(ctx));
}

static void init_view_selector(uint8_t* rdram, gpr hud, Point base) {
    init_anchor(rdram, hud, HUD_VIEW_SELECTOR, base);
    MEM_W(HUD_VIEW_BACKGROUND, hud) = picture(PICTURE_VIEW_BACKGROUND);
    MEM_W(HUD_VIEW_LABELS, hud) = picture(PICTURE_VIEW_LABELS);
}

void aero_init_hud_view_selector(uint8_t* rdram, recomp_context* ctx) {
    init_view_selector(rdram, ctx->r4, point_arguments(ctx));
}

static void init_temperature(uint8_t* rdram, gpr hud, Point base, const Point parts[3]) {
    static const uint8_t part_slots[3] = {
        HUD_TEMPERATURE_FRAME_X - HUD_TEMPERATURE,
        HUD_TEMPERATURE_BAR_X - HUD_TEMPERATURE,
        HUD_TEMPERATURE_LABEL_X - HUD_TEMPERATURE,
    };
    const gpr gauge = ADD32(hud, HUD_TEMPERATURE);
    set_point(rdram, gauge, HUD_ANCHOR_X, base);
    for (int i = 0; i < 3; ++i) {
        set_point(rdram, gauge, part_slots[i], offset_point(base, parts[i].x, parts[i].y));
        MEM_W(FIELD_ELEMENT_W(HUD_TEMPERATURE_FRAME, i), hud) = picture(PICTURE_TEMPERATURE_FRAME + i);
    }
}

void aero_init_hud_temperature(uint8_t* rdram, recomp_context* ctx) {
    const gpr stack = ctx->r29;
    const Point parts[3] = {
        {(int16_t)ctx->r7, MEM_H(STACK_ARGUMENT_HALF(4), stack)},
        {MEM_H(STACK_ARGUMENT_HALF(5), stack), MEM_H(STACK_ARGUMENT_HALF(6), stack)},
        {MEM_H(STACK_ARGUMENT_HALF(7), stack), MEM_H(STACK_ARGUMENT_HALF(8), stack)},
    };
    init_temperature(rdram, ctx->r4, point_arguments(ctx), parts);
}

static void init_race_clock(uint8_t* rdram) {
    const int versus = MEM_B(SETUP_MODE, RACE_SETUP) == RACE_MODE_VERSUS;
    MEM_B(CLOCK_SPLIT, CLOCK_PANEL) = versus;
    set_point(rdram, CLOCK_PANEL, CLOCK_X, versus ? (Point){92, 113} : (Point){170, 16});
    MEM_W(CLOCK_LABEL, CLOCK_PANEL) = is_unranked_race(rdram) ? 0 : picture(PICTURE_TOTAL_TIME_LABEL);
}

void aero_init_race_clock(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    init_race_clock(rdram);
}

void aero_init_race_hud(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x40, DEFAULT_VIEW = 1, LAYOUTS = sizeof(k_layouts) / sizeof(k_layouts[0]) };
    const uint32_t kind = (uint32_t)ctx->r4;
    init_race_clock(rdram);
    if (kind >= LAYOUTS) return;
    const HudLayout* layout = &k_layouts[kind];
    const gpr hud = kind == 2 ? SECOND_HUD : PLAYER_HUDS;
    const Point temperature_parts[3] = {{0, 0}, {12, 4}, layout->temperature_label};
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    init_damage(rdram, hud, layout->damage, layout->style);
    init_speedometer(rdram, ctx, hud, layout->speedometer, layout->needle, layout->style);
    init_message(rdram, hud, layout->message);
    init_wrong_way(rdram, hud, layout->wrong_way);
    init_lap_times(rdram, hud, layout->lap_times, layout->lap_message);
    init_rank(rdram, hud, layout->rank);
    MEM_B(HUD_SELECTED_VIEW, hud) = DEFAULT_VIEW;
    if (kind == 0) init_view_selector(rdram, hud, (Point){20, 194});
    init_temperature(rdram, hud, layout->temperature, temperature_parts);
    set_color(rdram, ADD32(hud, HUD_COLOR), HUD_COLOR_NORMAL);
    ctx->r29 = caller_stack;
    ctx->r2 = hud;
}

static gpr marker_at(uint32_t slot) {
    return ADD32(MINIMAP, MINIMAP_MARKERS + slot * MINIMAP_MARKER_SIZE);
}

static void color_marker(uint8_t* rdram, gpr color, int32_t craft) {
    const gpr source = ADD32(CRAFT_COLORS, (uint32_t)craft * COLOR_SIZE);
    for (int i = 0; i < COLOR_SIZE; ++i) ELEMENT_B(color, i) = ELEMENT_B(source, i);
}

void aero_color_minimap_marker(uint8_t* rdram, recomp_context* ctx) {
    color_marker(rdram, ctx->r4, (int32_t)ctx->r5);
}

static void place_marker(uint8_t* rdram, uint32_t slot, uint32_t car_index) {
    enum { CHINATOWN = 2, CHINATOWN_JAM = 4, CENTER_X = 40, CENTER_Y = 51 };
    const int32_t track = MEM_B(SETUP_COURSE, RACE_SETUP);
    const gpr origin = ADD32(MINIMAP_ORIGINS, track * VECTOR_SIZE);
    const gpr car = car_at(car_index);
    const float east = aero_guest_load_f32(rdram, car, CAR_POSITION) - aero_guest_load_f32(rdram, origin, VECTOR_X);
    const float north =
        aero_guest_load_f32(rdram, car, CAR_POSITION + VECTOR_Z) - aero_guest_load_f32(rdram, origin, VECTOR_Z);
    const int turned = track == CHINATOWN || track == CHINATOWN_JAM;
    const float across = turned ? north : east;
    const float down = turned ? -east : north;
    const float x = (float)((double)across * 0.051) + (float)(MEM_HU(MINIMAP_X, MINIMAP) + CENTER_X);
    const float y = (float)((double)down * 0.051) + (float)(MEM_HU(MINIMAP_Y, MINIMAP) + CENTER_Y);
    const gpr marker = marker_at(slot);
    const float shown_x = aero_mirror_active(rdram) ? 2.0f * (float)(MEM_HU(MINIMAP_X, MINIMAP) + CENTER_X) - x : x;
    MEM_H(MINIMAP_MARKER_X, marker) = (int16_t)aero_float_to_u32(shown_x - 4.0f);
    MEM_H(MINIMAP_MARKER_Y, marker) = (int16_t)aero_float_to_u32(y - 4.0f);
}

void aero_place_minimap_marker(uint8_t* rdram, recomp_context* ctx) {
    place_marker(rdram, (uint32_t)ctx->r4, (uint32_t)ctx->r5);
}

void aero_init_minimap(uint8_t* rdram, recomp_context* ctx) {
    enum { FIRST_PICTURE = 1 };
    (void)ctx;
    set_point(rdram, MINIMAP, MINIMAP_X, (Point){20, 70});
    MEM_W(MINIMAP_PICTURE, MINIMAP) =
        (int32_t)ADD32(COURSE_MAPS, MEM_B(SETUP_COURSE, RACE_SETUP) * HUD_PICTURE_SIZE);
    for (int32_t i = 0; i < MEM_BU(RACE_CAR_COUNT, RACE_STATE); ++i) {
        place_marker(rdram, i, i);
        color_marker(rdram, ADD32(marker_at(i), MINIMAP_MARKER_COLOR), MEM_B(CAR_CRAFT, car_at(i)));
        MEM_W(MINIMAP_MARKER_PICTURE, marker_at(i)) = (int32_t)ADD32(MARKER_PICTURES, FIRST_PICTURE * HUD_PICTURE_SIZE);
    }
}

static void update_minimap(uint8_t* rdram) {
    uint32_t slot = 0;
    for (int32_t i = 0; i < MEM_BU(RACE_CAR_COUNT, RACE_STATE); ++i) {
        const gpr car = car_at(i);
        int32_t craft = MEM_B(CAR_CRAFT, car);
        int plain = 0;
        if (i == 0) {
            if (MEM_W(RACE_CLOCK, RACE_STATE) & 1) craft = LEADER_BLINK_COLOR;
        } else {
            const int32_t rank = MEM_BU(CAR_RANK, car);
            const int32_t player_rank = MEM_BU(CAR_RANK, CARS);
            if (rank < player_rank) slot = rank;
            else if (rank > player_rank) slot = rank - 1;
            plain = rank != 1;
        }
        const gpr marker = marker_at(slot);
        MEM_W(MINIMAP_MARKER_PICTURE, marker) = (int32_t)ADD32(MARKER_PICTURES, plain * HUD_PICTURE_SIZE);
        color_marker(rdram, ADD32(marker, MINIMAP_MARKER_COLOR), craft);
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
    MEM_W(NODE_DISPLAY_LISTS, node) = racing && aero_hud_is_classic() ? (int32_t)NEEDLE_LIST : 0;

    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_approach_in_steps), ADD32(hud, HUD_SPEED_SHOWN),
                    MEM_W(HUD_SPEED, hud), APPROACH_STEPS, 0);
    ctx->r29 = caller_stack;

    const AeroVector position = {
        (float)(MEM_H(HUD_NEEDLE_X, hud) + MEM_HU(HUD_SPEEDOMETER_X, hud) + 27),
        (float)(MEM_H(HUD_NEEDLE_Y, hud) - MEM_HU(HUD_SPEEDOMETER_Y, hud) - 26), 0.0f,
    };
    const AeroVector scale = {1.0f, 1.0f, 1.0f};
    const float speed = aero_guest_load_f32(rdram, hud, HUD_SPEED_SHOWN);
    const AeroVector rotation = {0.0f, 0.0f, 37.0f - speed / 285.0f * 216.0f};
    aero_guest_store_vector(rdram, NEEDLE_POSITION, VECTOR_X, position);
    aero_guest_store_vector(rdram, NEEDLE_SCALE, VECTOR_X, scale);
    aero_guest_store_vector(rdram, NEEDLE_ROTATION, VECTOR_X, rotation);
    const AeroMatrix matrix = aero_node_matrix(&position, &rotation, &scale, AERO_ROTATE_4);
    MEM_H(NODE_FLAGS, node) = MEM_HU(NODE_FLAGS, node) | NODE_FLAG_HAS_MATRIX;
    aero_guest_store_matrix(rdram, ADD32(node, NODE_MATRIX), &matrix);
}

void aero_update_hud_needle(uint8_t* rdram, recomp_context* ctx) {
    update_needle(rdram, ctx, ctx->r4);
}

static void step_shown_damage(uint8_t* rdram, gpr hud) {
    enum { SHAKE = 2 };
    const int32_t target = MEM_H(HUD_DAMAGE_PERCENT, hud);
    const int32_t shown = MEM_H(HUD_DAMAGE_SHOWN, hud);
    const gpr offset = ADD32(hud, HUD_DAMAGE + HUD_ANCHOR_OFFSET_X);
    ELEMENT_H(offset, 0) = shown < target ? ELEMENT_H(offset, 0) ^ SHAKE : 0;
    ELEMENT_H(offset, 1) = 0;
    if (shown > target) MEM_H(HUD_DAMAGE_SHOWN, hud) = shown - 1;
    else if (shown < target) MEM_H(HUD_DAMAGE_SHOWN, hud) = shown + 1;
}

static float unsigned_to_float(uint32_t value) {
    const float converted = (float)(int32_t)value;
    return (int32_t)value < 0 ? converted + 4294967296.0f : converted;
}

static uint8_t damage_glow(uint8_t* rdram, gpr hud) {
    const float fraction = (float)((double)MEM_H(HUD_DAMAGE_SHOWN, hud) / 100.0);
    const float cycle = -45.0f * fraction + 60.0f;
    const uint32_t period = aero_float_to_u32(cycle);
    const uint32_t step = period != 0 ? (uint32_t)MEM_W(RACE_CLOCK, RACE_STATE) % period : 0;
    const float wave = aero_sine((float)((double)(unsigned_to_float(step) / cycle) * (2.0 * AERO_PI)));
    return (uint8_t)aero_float_to_u32(236.0f * (0.0f <= wave ? wave : -wave) + 4.0f);
}

static void update_damage(uint8_t* rdram, gpr hud) {
    step_shown_damage(rdram, hud);
    MEM_B(HUD_DAMAGE_COLOR + COLOR_GREEN, hud) = (int8_t)damage_glow(rdram, hud);
    place_anchor(rdram, ADD32(hud, HUD_DAMAGE));
}

void aero_update_hud_damage(uint8_t* rdram, recomp_context* ctx) {
    update_damage(rdram, ctx->r4);
}

static int32_t countdown_picture(int32_t step) {
    static const uint32_t pictures[][2] = {IMAGE_COUNTDOWN_READY, IMAGE_COUNTDOWN_SET, IMAGE_COUNTDOWN_GO};
    return step >= COUNTDOWN_READY && step <= COUNTDOWN_GO
               ? (int32_t)pictures[step - COUNTDOWN_READY][aero_japan ? 1 : 0]
               : 0;
}

static void update_message(uint8_t* rdram, gpr hud) {
    const gpr anchor = ADD32(hud, HUD_MESSAGE);
    const int32_t step = GLOBAL_W(RACE_COUNTDOWN_STEP);
    MEM_W(HUD_MESSAGE_PICTURE, hud) = countdown_picture(step);
    if (step == COUNTDOWN_GO) {
        MEM_H(HUD_ANCHOR_OFFSET_Y, anchor) = -8;
        MEM_B(HUD_MESSAGE_STAGE, hud) = (int8_t)(MEM_BU(HUD_MESSAGE_STAGE, hud) + 1);
    } else if (step != COUNTDOWN_READY && step != COUNTDOWN_SET) {
        MEM_H(HUD_ANCHOR_OFFSET_Y, anchor) = 0;
        if (MEM_BU(HUD_MESSAGE_STAGE, hud) >= 2) MEM_B(HUD_MESSAGE_STAGE, hud) = 0;
    }
    place_anchor(rdram, anchor);
}

void aero_update_hud_start_message(uint8_t* rdram, recomp_context* ctx) {
    update_message(rdram, ctx->r4);
}

static void update_wrong_way(uint8_t* rdram, gpr hud) {
    enum { STEP = 16, TRAVEL = 64, RIGHT_X = 192, LEFT_X = 96, CENTER_X = 160 };
    const gpr anchor = ADD32(hud, HUD_WRONG_WAY);
    const int32_t turn = MEM_BU(HUD_WRONG_WAY_TURN, hud);
    if (turn == WRONG_WAY_TURN_RIGHT || turn == WRONG_WAY_TURN_LEFT) {
        const int right = turn == WRONG_WAY_TURN_RIGHT;
        const int16_t offset = (int16_t)(MEM_H(HUD_ANCHOR_OFFSET_X, anchor) + (right ? STEP : -STEP));
        MEM_H(HUD_ANCHOR_BASE_X, anchor) = right ? RIGHT_X : LEFT_X;
        MEM_H(HUD_ANCHOR_OFFSET_X, anchor) = (right ? offset > TRAVEL : offset < -TRAVEL) ? 0 : offset;
    } else if (MEM_BU(HUD_WRONG_WAY_ACTIVE, hud) != 0) {
        MEM_H(HUD_ANCHOR_BASE_X, anchor) = CENTER_X;
        MEM_H(HUD_ANCHOR_OFFSET_X, anchor) = 0;
        MEM_B(HUD_WRONG_WAY_ACTIVE, hud) = 0;
    }
    place_anchor(rdram, anchor);
}

void aero_update_hud_wrong_way(uint8_t* rdram, recomp_context* ctx) {
    update_wrong_way(rdram, ctx->r4);
}

static void flicker_color(uint8_t* rdram, gpr hud) {
    enum { ALARM_DAMAGE = 50 };
    const int32_t chance = aero_game_random_next(rdram) >> 8;
    const int red = chance < MEM_H(HUD_DAMAGE_PERCENT, hud) - ALARM_DAMAGE;
    set_color(rdram, ADD32(hud, HUD_COLOR), red ? HUD_COLOR_ALARM : HUD_COLOR_NORMAL);
}

void aero_update_race_hud(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x20 };
    const gpr hud = ctx->r4;
    if (hud == 0 || (MEM_HU(RACE_FLAGS, RACE_STATE) & RACE_FLAG_DEMO) != 0) return;
    update_damage(rdram, hud);
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    update_needle(rdram, ctx, hud);
    ctx->r29 = caller_stack;
    if (MEM_BU(HUD_MESSAGE_STAGE, hud) != 0) update_message(rdram, hud);
    if (MEM_BU(HUD_WRONG_WAY_ACTIVE, hud) != 0) update_wrong_way(rdram, hud);
    update_minimap(rdram);
    flicker_color(rdram, hud);
    GLOBAL_W(HUD_FRAMES) = (int32_t)((uint32_t)GLOBAL_W(HUD_FRAMES) + 1);
}

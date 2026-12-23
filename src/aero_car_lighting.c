#include "aero_car_state.h"

#define COURSE_LIGHTS AERO_GUEST(0x8008FA30u, 0x8008D990u)
#define COURSE_LIGHT  AERO_GUEST(0x8019EE60u, 0x8019BE60u)

#define APPROACH_UNSIGNED_BYTE AERO_ADDR(0x800256C0u, 0x800262FCu)
#define APPROACH_SIGNED_BYTE   AERO_ADDR(0x80025778u, 0x800263B4u)
#define TABLE_COSINE           AERO_ADDR(0x8006AC50u, 0x8006B6E0u)

enum {
    LIGHT_AMBIENT = 0,
    LIGHT_COLOR = 3,
    LIGHT_DIRECTION = 6,
    LIGHT_SECOND_COLOR = 9,
    LIGHT_SECOND_DIRECTION = 12,
    COURSE_LIGHT_SIZE = 9,

    LIGHT_SPINS = 0x01,
    LIGHT_OVER_WATER = 0x10,

    SLOW_STEPS = 3,
    FAST_STEPS = 1,
};

typedef struct { uint16_t first, last; } SectionRange;
typedef struct { uint8_t red, green, blue; } LightColor;
typedef struct { int8_t x, y, z; } LightDirection;

#define RANGE_COUNT(ranges) (sizeof(ranges) / sizeof((ranges)[0]))

static const LightColor k_white = {255, 255, 255};

static int is_section_in(uint16_t section, const SectionRange* ranges, size_t count) {
    for (size_t i = 0; i < count; ++i) {
        if (ranges[i].first <= section && section <= ranges[i].last) return 1;
    }
    return 0;
}

static float height(uint8_t* rdram, gpr car) {
    return aero_guest_load_f32(rdram, car, CAR_POSITION + 4);
}

static void clear_light_flag(uint8_t* rdram, gpr car, uint8_t flag) {
    MEM_B(CAR_FLAGS_1, car) = (int8_t)(MEM_BU(CAR_FLAGS_1, car) & ~flag);
}

static void set_light_flag(uint8_t* rdram, gpr car, uint8_t flag) {
    MEM_B(CAR_FLAGS_1, car) = (int8_t)(MEM_BU(CAR_FLAGS_1, car) | flag);
}

static void put_over_water(uint8_t* rdram, gpr car, float surface) {
    set_light_flag(rdram, car, LIGHT_OVER_WATER);
    aero_guest_store_f32(rdram, car, CAR_WATER_HEIGHT, surface);
}

static void approach_color(uint8_t* rdram, recomp_context* ctx, gpr car, int32_t part, LightColor color) {
    const uint8_t channels[] = {color.red, color.green, color.blue};
    for (int32_t i = 0; i < 3; ++i) {
        aero_guest_call(rdram, ctx, APPROACH_UNSIGNED_BYTE, ADD32(car, CAR_LIGHTS + part + i), channels[i],
                        SLOW_STEPS, ctx->r7);
    }
}

static void approach_direction(uint8_t* rdram, recomp_context* ctx, gpr car, int32_t part, LightDirection direction,
                               int32_t steps) {
    const int8_t axes[] = {direction.x, direction.y, direction.z};
    for (int32_t i = 0; i < 3; ++i) {
        aero_guest_call(rdram, ctx, APPROACH_SIGNED_BYTE, ADD32(car, CAR_LIGHTS + part + i), (gpr)(int64_t)axes[i],
                        steps, ctx->r7);
    }
}

static void approach_course_direction(uint8_t* rdram, recomp_context* ctx, gpr car) {
    const gpr light = MEM_W(0, COURSE_LIGHT);
    const LightDirection direction = {MEM_B(LIGHT_DIRECTION, light), MEM_B(LIGHT_DIRECTION + 1, light),
                                      MEM_B(LIGHT_DIRECTION + 2, light)};
    approach_direction(rdram, ctx, car, LIGHT_DIRECTION, direction, SLOW_STEPS);
}

static LightColor course_light_color(uint8_t* rdram, int32_t part) {
    const gpr light = MEM_W(0, COURSE_LIGHT);
    return (LightColor){MEM_BU(part, light), MEM_BU(part + 1, light), MEM_BU(part + 2, light)};
}

static LightColor dim_color(LightColor color, float brightness) {
    return (LightColor){(uint8_t)aero_float_to_u32((float)color.red * brightness),
                        (uint8_t)aero_float_to_u32((float)color.green * brightness),
                        (uint8_t)aero_float_to_u32((float)color.blue * brightness)};
}

static float cycle_angle(uint8_t* rdram, uint32_t frames) {
    const uint32_t phase = (uint32_t)MEM_W(0, RACE_CLOCK_WORD) % frames;
    return (float)((double)phase * 360.0 / 60.0 * (AERO_PI / 180.0));
}

static void light_with_spin(uint8_t* rdram, recomp_context* ctx, gpr car, LightColor color) {
    enum { SPIN_FRAMES = 30 };
    const LightColor ambient = {50, 200, 50};
    set_light_flag(rdram, car, LIGHT_SPINS);
    const float angle = cycle_angle(rdram, SPIN_FRAMES);
    const LightDirection direction = {(int8_t)(int32_t)(aero_cosine(angle) * 127.0f),
                                      (int8_t)(int32_t)(aero_sine(angle) * 127.0f), 0};
    approach_color(rdram, ctx, car, LIGHT_AMBIENT, ambient);
    approach_color(rdram, ctx, car, LIGHT_COLOR, color);
    approach_direction(rdram, ctx, car, LIGHT_DIRECTION, direction, FAST_STEPS);
}

static void light_from_course(uint8_t* rdram, recomp_context* ctx, gpr car, float brightness) {
    approach_color(rdram, ctx, car, LIGHT_AMBIENT, dim_color(course_light_color(rdram, LIGHT_AMBIENT), brightness));
    approach_color(rdram, ctx, car, LIGHT_COLOR, dim_color(course_light_color(rdram, LIGHT_COLOR), brightness));
    approach_course_direction(rdram, ctx, car);
}

static uint8_t blend_channel(float near, float far, float distance) {
    return (uint8_t)aero_float_to_u32((1.0f - distance) * near + distance * far);
}

static void light_from_below(uint8_t* rdram, gpr car) {
    enum { PULSE_FRAMES = 60, FULL = 255, DOWNWARD = 127 };
    const float faded = 100.0f;
    const float pulse = aero_cosine(cycle_angle(rdram, PULSE_FRAMES)) * 90.0f + 110.0f;
    const uint8_t green = (uint8_t)aero_float_to_u32(pulse);
    float distance = (aero_guest_load_f32(rdram, car, CAR_GROUND_HEIGHT) - 2.0f) / 8.0f;
    if (distance < 0.0f) distance = 0.0f;
    if (1.0f < distance) distance = 1.0f;
    const uint8_t light[] = {blend_channel(255.0f, faded, distance),
                             blend_channel(green, faded, distance),
                             blend_channel(20.0f, faded, distance),
                             FULL, FULL, FULL, 0, DOWNWARD, 0};
    for (int32_t i = 0; i < COURSE_LIGHT_SIZE; ++i) MEM_B(CAR_LIGHTS + i, car) = (int8_t)light[i];
}

static void light_red(uint8_t* rdram, recomp_context* ctx, gpr car) {
    approach_color(rdram, ctx, car, LIGHT_AMBIENT, (LightColor){100, 25, 25});
    approach_color(rdram, ctx, car, LIGHT_COLOR, (LightColor){255, 127, 63});
    approach_course_direction(rdram, ctx, car);
}

static void light_yellow(uint8_t* rdram, recomp_context* ctx, gpr car) {
    approach_color(rdram, ctx, car, LIGHT_AMBIENT, course_light_color(rdram, LIGHT_AMBIENT));
    approach_color(rdram, ctx, car, LIGHT_COLOR, (LightColor){255, 255, 0});
    approach_course_direction(rdram, ctx, car);
}

static float swing_angle(uint8_t* rdram, recomp_context* ctx, uint32_t frames) {
    const float turn = (float)((double)(float)((uint32_t)MEM_W(0, RACE_CLOCK_WORD) % frames) / (double)frames);
    const uint16_t table_angle = (uint16_t)aero_float_to_u32(turn * 65535.0f);
    const gpr cosine = aero_guest_result(rdram, ctx, TABLE_COSINE, table_angle, ctx->r5, ctx->r6, ctx->r7);
    const float swing = (float)(((double)(float)(int32_t)cosine / 32767.0 + 1.0) * 0.5);
    const float degrees = 30.0f * swing + 150.0f * (1.0f - swing);
    return (float)((double)degrees * (AERO_PI / 180.0));
}

static LightDirection swing_direction(float angle, double x_reach, double z_reach) {
    const double cosine = (double)aero_cosine(angle);
    return (LightDirection){(int8_t)(int32_t)(cosine * x_reach), (int8_t)(int32_t)(aero_sine(angle) * 127.0f),
                            (int8_t)(int32_t)(cosine * z_reach)};
}

static void light_with_swinging_pair(uint8_t* rdram, recomp_context* ctx, gpr car) {
    enum { FIRST_FRAMES = 60, SECOND_FRAMES = 50 };
    const double short_reach = 63.5;
    const double long_reach = 109.982;
    const LightColor blue = {125, 178, 255};

    const float first = swing_angle(rdram, ctx, FIRST_FRAMES);
    approach_color(rdram, ctx, car, LIGHT_COLOR, blue);
    approach_direction(rdram, ctx, car, LIGHT_DIRECTION, swing_direction(first, -short_reach, long_reach),
                       FAST_STEPS);

    const float second = swing_angle(rdram, ctx, SECOND_FRAMES);
    approach_color(rdram, ctx, car, LIGHT_SECOND_COLOR, blue);
    approach_direction(rdram, ctx, car, LIGHT_SECOND_DIRECTION, swing_direction(second, long_reach, short_reach),
                       FAST_STEPS);
    approach_color(rdram, ctx, car, LIGHT_AMBIENT, (LightColor){100, 100, 100});
}

static int light_course_0_water(uint8_t* rdram, gpr car, uint16_t section) {
    static const struct { SectionRange sections; float below, surface; } k_pools[] = {
        {{0x3F, 0x46}, -25.0f, 1.55f},
        {{0x50, 0x59}, -4.0f, 1.5f},
    };
    for (size_t i = 0; i < RANGE_COUNT(k_pools); ++i) {
        if (!is_section_in(section, &k_pools[i].sections, 1)) continue;
        if (height(rdram, car) < k_pools[i].below) put_over_water(rdram, car, k_pools[i].surface);
        return 1;
    }
    return 0;
}

static int is_course_0_shaded(uint8_t* rdram, gpr car, uint16_t section) {
    enum { UNDERPASS = 0x74 };
    static const SectionRange k_shaded[] = {{0x0A, 0x0A}, {0x4A, 0x4D}};
    if (section == UNDERPASS) return (double)height(rdram, car) < 15.0;
    return is_section_in(section, k_shaded, RANGE_COUNT(k_shaded));
}

static void light_course_0(uint8_t* rdram, recomp_context* ctx, gpr car) {
    static const SectionRange k_spinning = {0x90, 0x96};
    static const SectionRange k_glowing = {0x6D, 0x71};
    const uint16_t section = MEM_HU(CAR_WAYPOINT_INDEX, car);
    clear_light_flag(rdram, car, LIGHT_OVER_WATER);
    if (is_section_in(section, &k_spinning, 1)) light_with_spin(rdram, ctx, car, k_white);
    else if (is_course_0_shaded(rdram, car, section)) light_from_course(rdram, ctx, car, 0.5f);
    else if (light_course_0_water(rdram, car, section)) return;
    else if (is_section_in(section, &k_glowing, 1)) light_from_below(rdram, car);
    else light_from_course(rdram, ctx, car, 1.0f);
}

static void light_course_1(uint8_t* rdram, recomp_context* ctx, gpr car) {
    static const SectionRange k_spinning = {0x89, 0x92};
    static const SectionRange k_swinging = {0x55, 0x5B};
    static const SectionRange k_water[] = {{0x00, 0x06}, {0x0C, 0x27}, {0x6B, 0x7F}, {0x93, 0x93}};
    const uint16_t section = MEM_HU(CAR_WAYPOINT_INDEX, car);
    clear_light_flag(rdram, car, LIGHT_OVER_WATER);
    if (is_section_in(section, &k_spinning, 1)) light_with_spin(rdram, ctx, car, k_white);
    else if (is_section_in(section, &k_swinging, 1)) light_with_swinging_pair(rdram, ctx, car);
    else light_from_course(rdram, ctx, car, 1.0f);

    if (!is_section_in(section, k_water, RANGE_COUNT(k_water))) return;
    const int is_low = (double)height(rdram, car) <= 4.1;
    const int is_level = 0.99 < (double)aero_guest_load_f32(rdram, car, CAR_SUPPORT_NORMAL_Y);
    if (is_low && is_level) put_over_water(rdram, car, -0.5f);
}

static void light_courses_2_and_4(uint8_t* rdram, recomp_context* ctx, gpr car) {
    static const SectionRange k_spinning = {0x104, 0x106};
    static const SectionRange k_red[] = {{0x5F, 0x70}, {0x97, 0x99}, {0xA1, 0xAA}, {0x102, 0x103}, {0x107, 0x108}};
    static const SectionRange k_yellow = {0x25, 0x27};
    const uint16_t section = MEM_HU(CAR_WAYPOINT_INDEX, car);
    if (is_section_in(section, &k_spinning, 1)) light_with_spin(rdram, ctx, car, (LightColor){255, 0, 0});
    else if (is_section_in(section, k_red, RANGE_COUNT(k_red))) light_red(rdram, ctx, car);
    else if (is_section_in(section, &k_yellow, 1)) light_yellow(rdram, ctx, car);
    else light_from_course(rdram, ctx, car, 1.0f);
}

static void light_course_3(uint8_t* rdram, recomp_context* ctx, gpr car) {
    static const SectionRange k_spinning[] = {{0x6F, 0x70}, {0xF8, 0xFC}};
    static const SectionRange k_shaded = {0xF3, 0xF4};
    const uint16_t section = MEM_HU(CAR_WAYPOINT_INDEX, car);
    if (is_section_in(section, k_spinning, RANGE_COUNT(k_spinning))) light_with_spin(rdram, ctx, car, k_white);
    else if (is_section_in(section, &k_shaded, 1)) light_from_course(rdram, ctx, car, 0.5f);
    else light_from_course(rdram, ctx, car, 1.0f);
}

typedef void LightFunction(uint8_t* rdram, recomp_context* ctx, gpr car);

static void run_lights(uint8_t* rdram, recomp_context* ctx, LightFunction* light) {
    enum { FRAME = 0x20 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    light(rdram, ctx, ctx->r4);
    ctx->r29 = caller_stack;
}

static void light_on_track(uint8_t* rdram, recomp_context* ctx, gpr car) {
    static LightFunction* const k_courses[] = {light_course_0, light_course_1, light_courses_2_and_4, light_course_3,
                                               light_courses_2_and_4};
    clear_light_flag(rdram, car, LIGHT_SPINS);
    const uint8_t track = MEM_BU(0, RACE_TRACK_BYTE);
    if (track < RANGE_COUNT(k_courses)) k_courses[track](rdram, ctx, car);
}

void aero_select_course_light(uint8_t* rdram, recomp_context* ctx) {
    MEM_W(0, COURSE_LIGHT) = (int32_t)ADD32(COURSE_LIGHTS, (uint32_t)ctx->r4 * COURSE_LIGHT_SIZE);
}

void aero_reset_car_lights(uint8_t* rdram, recomp_context* ctx) {
    enum { SECOND_LIGHT_SIZE = 6 };
    const gpr lights = ADD32(ctx->r4, CAR_LIGHTS);
    for (int32_t i = 0; i < COURSE_LIGHT_SIZE; ++i) MEM_B(i, lights) = MEM_B(i, MEM_W(0, COURSE_LIGHT));
    for (int32_t i = 0; i < SECOND_LIGHT_SIZE; ++i) MEM_B(LIGHT_SECOND_COLOR + i, lights) = 0;
}

void aero_light_car(uint8_t* rdram, recomp_context* ctx) {
    run_lights(rdram, ctx, light_on_track);
}

void aero_light_car_course_0(uint8_t* rdram, recomp_context* ctx) {
    run_lights(rdram, ctx, light_course_0);
}

void aero_light_car_course_1(uint8_t* rdram, recomp_context* ctx) {
    run_lights(rdram, ctx, light_course_1);
}

void aero_light_car_course_2(uint8_t* rdram, recomp_context* ctx) {
    run_lights(rdram, ctx, light_courses_2_and_4);
}

void aero_light_car_course_3(uint8_t* rdram, recomp_context* ctx) {
    run_lights(rdram, ctx, light_course_3);
}

void aero_light_car_course_4(uint8_t* rdram, recomp_context* ctx) {
    run_lights(rdram, ctx, light_courses_2_and_4);
}

void aero_light_car_with_spin(uint8_t* rdram, recomp_context* ctx) {
    const LightColor color = {(uint8_t)ctx->r5, (uint8_t)ctx->r6, (uint8_t)ctx->r7};
    light_with_spin(rdram, ctx, ctx->r4, color);
}

void aero_light_car_from_course(uint8_t* rdram, recomp_context* ctx) {
    light_from_course(rdram, ctx, ctx->r4, aero_word_to_float(ctx->r5));
}

void aero_light_car_from_below(uint8_t* rdram, recomp_context* ctx) {
    light_from_below(rdram, ctx->r4);
}

void aero_light_car_red(uint8_t* rdram, recomp_context* ctx) {
    run_lights(rdram, ctx, light_red);
}

void aero_light_car_yellow(uint8_t* rdram, recomp_context* ctx) {
    run_lights(rdram, ctx, light_yellow);
}

void aero_light_car_with_swinging_pair(uint8_t* rdram, recomp_context* ctx) {
    run_lights(rdram, ctx, light_with_swinging_pair);
}

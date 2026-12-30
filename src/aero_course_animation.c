#include "aero_guest_math.h"

#define RADIANS (AERO_PI / 180.0)

enum {
    SHADOW_ALPHA = 120,
    OPAQUE = 255,
};

typedef struct {
    uint8_t red, green, blue, alpha;
} Color;

typedef struct {
    uint8_t* rdram;
    gpr node;
    gpr object;
    gpr race;
    AeroVector position;
    AeroVector rotation;
} Animation;

static const Color k_shadow = {0, 0, 0, SHADOW_ALPHA};
static const Color k_white = {255, 255, 255, OPAQUE};

static Animation begin(uint8_t* rdram, recomp_context* ctx) {
    return (Animation){
        rdram, ctx->r4, ctx->r5, ctx->r6,
        aero_guest_load_vector(rdram, ctx->r5, OBJECT_ENTRY_POSITION),
        aero_guest_load_vector(rdram, ctx->r5, OBJECT_ENTRY_ROTATION),
    };
}

static int32_t frame(const Animation* animation) {
    uint8_t* rdram = animation->rdram;
    return MEM_W(RACE_CLOCK, animation->race);
}

static uint32_t phase(const Animation* animation, uint32_t period) {
    return (uint32_t)frame(animation) % period;
}

static int32_t parameter(const Animation* animation) {
    uint8_t* rdram = animation->rdram;
    return MEM_H(OBJECT_ENTRY_PARAMETER, animation->object);
}

static void set_flags(const Animation* animation, uint16_t flags) {
    uint8_t* rdram = animation->rdram;
    MEM_H(NODE_FLAGS, animation->node) = (int16_t)(MEM_HU(NODE_FLAGS, animation->node) | flags);
}

static void set_color(const Animation* animation, Color color) {
    uint8_t* rdram = animation->rdram;
    set_flags(animation, NODE_FLAG_CUSTOM_COLOR);
    MEM_B(NODE_COLOR + COLOR_RED, animation->node) = (int8_t)color.red;
    MEM_B(NODE_COLOR + COLOR_GREEN, animation->node) = (int8_t)color.green;
    MEM_B(NODE_COLOR + COLOR_BLUE, animation->node) = (int8_t)color.blue;
    MEM_B(NODE_COLOR + COLOR_ALPHA, animation->node) = (int8_t)color.alpha;
}

static void set_matrix(const Animation* animation, const AeroMatrix* matrix) {
    set_flags(animation, NODE_FLAG_HAS_MATRIX);
    aero_guest_store_matrix(animation->rdram, ADD32(animation->node, NODE_MATRIX), matrix);
}

static void pose(const Animation* animation) {
    const AeroMatrix matrix = aero_node_matrix(&animation->position, &animation->rotation, NULL, AERO_ROTATE_4);
    set_matrix(animation, &matrix);
}

static uint32_t triangle_wave(uint32_t value, uint32_t period) {
    const uint32_t step = value & (period - 1);
    return step < period / 2 ? step : period - 1 - step;
}

static uint8_t ramp(uint32_t step) {
    return step * 16 < 255 ? (uint8_t)(step * 16) : 255;
}

static float degrees_to_radians(double degrees) {
    return (float)(degrees * RADIANS);
}

static void pose_in_color(uint8_t* rdram, recomp_context* ctx, Color color) {
    const Animation animation = begin(rdram, ctx);
    pose(&animation);
    set_color(&animation, color);
}

void aero_pose_course_object(uint8_t* rdram, recomp_context* ctx) {
    const Animation animation = begin(rdram, ctx);
    pose(&animation);
}

void aero_unused_course_pose_1(uint8_t* rdram, recomp_context* ctx) { aero_pose_course_object(rdram, ctx); }
void aero_unused_course_pose_2(uint8_t* rdram, recomp_context* ctx) { aero_pose_course_object(rdram, ctx); }
void aero_unused_course_pose_3(uint8_t* rdram, recomp_context* ctx) { aero_pose_course_object(rdram, ctx); }
void aero_unused_course_pose_4(uint8_t* rdram, recomp_context* ctx) { aero_pose_course_object(rdram, ctx); }
void aero_unused_course_pose_5(uint8_t* rdram, recomp_context* ctx) { aero_pose_course_object(rdram, ctx); }
void aero_unused_course_pose_6(uint8_t* rdram, recomp_context* ctx) { aero_pose_course_object(rdram, ctx); }
void aero_unused_course_pose_7(uint8_t* rdram, recomp_context* ctx) { aero_pose_course_object(rdram, ctx); }
void aero_unused_course_pose_8(uint8_t* rdram, recomp_context* ctx) { aero_pose_course_object(rdram, ctx); }
void aero_unused_course_pose_9(uint8_t* rdram, recomp_context* ctx) { aero_pose_course_object(rdram, ctx); }
void aero_unused_course_pose_10(uint8_t* rdram, recomp_context* ctx) { aero_pose_course_object(rdram, ctx); }
void aero_unused_course_pose_11(uint8_t* rdram, recomp_context* ctx) { aero_pose_course_object(rdram, ctx); }
void aero_unused_course_pose_12(uint8_t* rdram, recomp_context* ctx) { aero_pose_course_object(rdram, ctx); }
void aero_unused_course_pose_13(uint8_t* rdram, recomp_context* ctx) { aero_pose_course_object(rdram, ctx); }
void aero_unused_course_pose_14(uint8_t* rdram, recomp_context* ctx) { aero_pose_course_object(rdram, ctx); }
void aero_unused_course_pose_15(uint8_t* rdram, recomp_context* ctx) { aero_pose_course_object(rdram, ctx); }

void aero_pose_course_shadow(uint8_t* rdram, recomp_context* ctx) { pose_in_color(rdram, ctx, k_shadow); }
void aero_pose_course_shadow_alternate(uint8_t* rdram, recomp_context* ctx) { pose_in_color(rdram, ctx, k_shadow); }

void aero_pose_course_glass(uint8_t* rdram, recomp_context* ctx) {
    pose_in_color(rdram, ctx, (Color){255, 255, 255, 180});
}

void aero_pose_course_parameter_color(uint8_t* rdram, recomp_context* ctx) {
    const Animation animation = begin(rdram, ctx);
    pose(&animation);
    set_flags(&animation, NODE_FLAG_CUSTOM_COLOR);
    for (int channel = 0; channel < COLOR_SIZE; ++channel) {
        MEM_B(NODE_COLOR + channel, animation.node) = MEM_B(parameter(&animation) * COLOR_SIZE + channel,
                                                            PARAMETER_COLORS);
    }
}

static void place_billboard(const Animation* animation, int8_t kind) {
    uint8_t* rdram = animation->rdram;
    MEM_B(NODE_BILLBOARD, animation->node) = kind;
    set_flags(animation, NODE_FLAG_HAS_MATRIX);
    aero_guest_store_vector(rdram, animation->node, NODE_POSITION, animation->position);
}

void aero_place_upright_billboard(uint8_t* rdram, recomp_context* ctx) {
    const Animation animation = begin(rdram, ctx);
    place_billboard(&animation, BILLBOARD_UPRIGHT);
}

void aero_place_facing_billboard(uint8_t* rdram, recomp_context* ctx) {
    const Animation animation = begin(rdram, ctx);
    place_billboard(&animation, BILLBOARD_FACING);
}

void aero_bob_upright_billboard(uint8_t* rdram, recomp_context* ctx) {
    Animation animation = begin(rdram, ctx);
    const float swing = aero_sine(degrees_to_radians(phase(&animation, 90) * 4));
    animation.position.y = animation.position.y + swing * 4.0f - 5.0f;
    place_billboard(&animation, BILLBOARD_UPRIGHT);
    set_color(&animation, k_white);
}

void aero_pulse_course_red(uint8_t* rdram, recomp_context* ctx) {
    const Animation animation = begin(rdram, ctx);
    pose(&animation);
    const uint8_t level = (uint8_t)(triangle_wave((uint32_t)frame(&animation), 128) * 4);
    set_color(&animation, (Color){255, level, level, OPAQUE});
}

void aero_pulse_course_blue(uint8_t* rdram, recomp_context* ctx) {
    const Animation animation = begin(rdram, ctx);
    const uint8_t level = (uint8_t)triangle_wave((uint32_t)frame(&animation), 32);
    const uint8_t gray = level * 4 + 64;
    pose(&animation);
    set_color(&animation, (Color){gray, gray, level * 8 + 128, OPAQUE});
}

void aero_pulse_course_pale(uint8_t* rdram, recomp_context* ctx) {
    const Animation animation = begin(rdram, ctx);
    const uint8_t level = (uint8_t)(triangle_wave((uint32_t)frame(&animation), 32) * 4);
    pose(&animation);
    set_color(&animation, (Color){level + 130, level + 165, level + 170, OPAQUE});
}

void aero_blink_course_object(uint8_t* rdram, recomp_context* ctx) {
    enum { CYCLE = 64, BLINK_FRAMES = 3, BLINKING_FRAMES = 39 };
    const Animation animation = begin(rdram, ctx);
    const uint32_t step = (uint32_t)(frame(&animation) + parameter(&animation) * 16) % CYCLE;
    const int dark = step < BLINKING_FRAMES && step / BLINK_FRAMES % 2 == 0;
    pose(&animation);
    set_color(&animation, dark ? (Color){0, 0, 0, OPAQUE} : k_white);
}

static Color light_sequence_color(uint32_t step) {
    const uint8_t rising = (uint8_t)(step * 32);
    const uint8_t falling = (uint8_t)~rising;
    switch (step / 8) {
        case 0: return (Color){rising, 0, 0, OPAQUE};
        case 1: return (Color){falling, rising, 0, OPAQUE};
        case 2: return (Color){0, falling, rising, OPAQUE};
        default: break;
    }
    const uint32_t last = step % 8;
    if (last < 4) return (Color){(uint8_t)(last * 64), (uint8_t)(last * 64), 255, OPAQUE};
    const uint8_t fading = (uint8_t)(448 - last * 64);
    return (Color){fading, fading, fading, OPAQUE};
}

void aero_cycle_course_lights(uint8_t* rdram, recomp_context* ctx) {
    enum { CYCLE = 32, FRAMES_PER_STEP = 4 };
    const Animation animation = begin(rdram, ctx);
    pose(&animation);
    const uint32_t step = (uint32_t)frame(&animation) / FRAMES_PER_STEP + (uint32_t)parameter(&animation);
    set_color(&animation, light_sequence_color(step % CYCLE));
}

void aero_fade_course_primaries(uint8_t* rdram, recomp_context* ctx) {
    enum { CYCLE = 101, STAGE_FRAMES = 17 };
    const Animation animation = begin(rdram, ctx);
    pose(&animation);
    const uint32_t step = phase(&animation, CYCLE);
    const uint32_t stage = step / STAGE_FRAMES;
    const uint8_t level = ramp(step % STAGE_FRAMES);
    uint8_t channels[3] = {0, 0, 0};
    channels[stage / 2] = stage % 2 == 0 ? level : 255 - level;
    set_color(&animation, (Color){channels[COLOR_RED], channels[COLOR_GREEN], channels[COLOR_BLUE],
                                  MEM_BU(NODE_COLOR + COLOR_ALPHA, animation.node)});
    MEM_B(NODE_COLOR + COLOR_ALPHA, animation.node) = (int8_t)parameter(&animation);
}

typedef struct {
    float x, z;
} Heading;

static Heading heading_left_27(void) { return (Heading){-1.0f, -aero_sine(0.471238911f)}; }
static Heading heading_side_5(void) { return (Heading){aero_sine(0.0872664601f), 1.0f}; }
static Heading heading_right_47(void) { return (Heading){1.0f, aero_sine(-0.820304751f)}; }

static void sweep(Animation* animation, Heading heading) {
    const float swing = aero_cosine(degrees_to_radians((int32_t)((uint32_t)frame(animation) * 4))) * 200.0f;
    animation->position.x += heading.x * swing;
    animation->position.z += heading.z * swing;
    pose(animation);
}

static uint8_t searchlight_alpha(const Animation* animation) {
    enum { CYCLE = 33, RISING_FRAMES = 17 };
    const uint32_t step = phase(animation, CYCLE);
    return step < RISING_FRAMES ? ramp(step) : 255 - ramp(step - RISING_FRAMES);
}

static void sweep_plain(uint8_t* rdram, recomp_context* ctx, Heading heading) {
    Animation animation = begin(rdram, ctx);
    sweep(&animation, heading);
}

static void sweep_flashing(uint8_t* rdram, recomp_context* ctx, Heading heading, Color color) {
    Animation animation = begin(rdram, ctx);
    sweep(&animation, heading);
    color.alpha = searchlight_alpha(&animation);
    set_color(&animation, color);
}

void aero_sweep_course_left(uint8_t* rdram, recomp_context* ctx) {
    sweep_plain(rdram, ctx, heading_left_27());
}

void aero_sweep_course_side(uint8_t* rdram, recomp_context* ctx) {
    sweep_plain(rdram, ctx, heading_side_5());
}

void aero_sweep_course_right(uint8_t* rdram, recomp_context* ctx) {
    sweep_plain(rdram, ctx, heading_right_47());
}

void aero_sweep_course_left_flashing(uint8_t* rdram, recomp_context* ctx) {
    sweep_flashing(rdram, ctx, heading_left_27(), (Color){255, 200, 200, 0});
}

void aero_sweep_course_side_flashing(uint8_t* rdram, recomp_context* ctx) {
    sweep_flashing(rdram, ctx, heading_side_5(), (Color){200, 255, 200, 0});
}

void aero_sweep_course_right_flashing(uint8_t* rdram, recomp_context* ctx) {
    sweep_flashing(rdram, ctx, heading_right_47(), (Color){255, 255, 200, 0});
}

static void slide_shadow(uint8_t* rdram, recomp_context* ctx, float direction, int32_t delay) {
    Animation animation = begin(rdram, ctx);
    const int32_t step = (int32_t)((uint32_t)frame(&animation) - (uint32_t)delay);
    const float turn = aero_cosine((float)((double)step * 0.06981317007977318));
    const float distance = (float)((double)(1.0f - turn) * -50.0) * direction;
    animation.position.x += distance;
    animation.position.z += distance;
    pose(&animation);
    set_color(&animation, k_shadow);
}

void aero_slide_shadow_out(uint8_t* rdram, recomp_context* ctx) { slide_shadow(rdram, ctx, 1.0f, 0); }
void aero_slide_shadow_out_40(uint8_t* rdram, recomp_context* ctx) { slide_shadow(rdram, ctx, 1.0f, 40); }
void aero_slide_shadow_out_80(uint8_t* rdram, recomp_context* ctx) { slide_shadow(rdram, ctx, 1.0f, 80); }
void aero_slide_shadow_out_120(uint8_t* rdram, recomp_context* ctx) { slide_shadow(rdram, ctx, 1.0f, 120); }
void aero_slide_shadow_back(uint8_t* rdram, recomp_context* ctx) { slide_shadow(rdram, ctx, -1.0f, 0); }
void aero_slide_shadow_back_40(uint8_t* rdram, recomp_context* ctx) { slide_shadow(rdram, ctx, -1.0f, 40); }
void aero_slide_shadow_back_80(uint8_t* rdram, recomp_context* ctx) { slide_shadow(rdram, ctx, -1.0f, 80); }
void aero_slide_shadow_back_120(uint8_t* rdram, recomp_context* ctx) { slide_shadow(rdram, ctx, -1.0f, 120); }

static float between_keyframes(float from, float to, float step) {
    return from + (float)((double)(to - from) * 0.0625) * step;
}

static AeroVector interpolate(uint8_t* rdram, gpr from, gpr to, int32_t offset, float step) {
    const AeroVector start = aero_guest_load_vector(rdram, from, offset);
    if (step == 0.0f) return start;
    const AeroVector end = aero_guest_load_vector(rdram, to, offset);
    return (AeroVector){between_keyframes(start.x, end.x, step), between_keyframes(start.y, end.y, step),
                        between_keyframes(start.z, end.z, step)};
}

void aero_fly_course_shadow(uint8_t* rdram, recomp_context* ctx) {
    enum { CYCLE = 128, KEYFRAME_INTERVAL = 16, KEYFRAME_SIZE = 24, KEYFRAME_POSITION = 0, KEYFRAME_ROTATION = 12 };
    const Animation animation = {.rdram = rdram, .node = ctx->r4, .race = ctx->r6};
    const AeroVector scale = {0.005f, 0.005f, 0.005f};
    const uint32_t step = phase(&animation, CYCLE);
    const gpr from = ADD32(SHADOW_KEYFRAMES, step / KEYFRAME_INTERVAL * KEYFRAME_SIZE);
    const gpr to = ADD32(from, KEYFRAME_SIZE);
    const float progress = (float)(step % KEYFRAME_INTERVAL);
    const AeroVector position = interpolate(rdram, from, to, KEYFRAME_POSITION, progress);
    const AeroVector rotation = interpolate(rdram, from, to, KEYFRAME_ROTATION, progress);
    aero_guest_store_vector(rdram, animation.node, NODE_SCALE, scale);
    const AeroMatrix matrix = aero_node_matrix(&position, &rotation, &scale, AERO_ROTATE_4);
    set_matrix(&animation, &matrix);
    set_color(&animation, k_shadow);
}

typedef struct {
    uint32_t image, palette;
    int32_t format;
    int16_t width, height;
    int16_t tile_width, tile_height;
    uint8_t alpha;
} ScrollingTexture;

static void scroll_texture(uint8_t* rdram, recomp_context* ctx, const ScrollingTexture* texture) {
    const Animation animation = begin(rdram, ctx);
    const gpr node = animation.node;
    const int32_t scroll = (int32_t)(phase(&animation, 128) / 2);
    pose(&animation);
    MEM_H(NODE_MATERIAL, node) = (int16_t)(MEM_HU(NODE_MATERIAL, node) | MATERIAL_TWO_CYCLES | MATERIAL_FOG);
    set_flags(&animation, NODE_FLAG_TEXTURED | NODE_FLAG_SECOND_TILE);
    MEM_W(NODE_IMAGE, node) = (int32_t)texture->image;
    MEM_W(NODE_IMAGE_FORMAT, node) = texture->format;
    MEM_H(NODE_IMAGE_WIDTH, node) = texture->width;
    MEM_H(NODE_IMAGE_HEIGHT, node) = texture->height;
    MEM_W(NODE_PALETTE, node) = (int32_t)texture->palette;
    MEM_W(NODE_PALETTE_MODE, node) = NODE_PALETTE_RGBA16;
    MEM_H(NODE_WRAP_S, node) = 0;
    MEM_H(NODE_LOAD_S, node) = 0;
    MEM_H(NODE_LOAD_T, node) = 0;
    MEM_H(NODE_TILE_S, node) = (int16_t)scroll;
    MEM_H(NODE_TILE_T, node) = 0;
    MEM_H(NODE_SECOND_TILE_S, node) = 0;
    MEM_H(NODE_SECOND_TILE_T, node) = (int16_t)((scroll + texture->tile_height / 2 - 1) % texture->tile_height);
    MEM_H(NODE_TILE_WIDTH, node) = texture->tile_width;
    MEM_H(NODE_TILE_HEIGHT, node) = texture->tile_height;
    set_color(&animation, (Color){255, 255, 255, texture->alpha});
}

void aero_scroll_course_water(uint8_t* rdram, recomp_context* ctx) {
    const ScrollingTexture texture = {(uint32_t)WATER_IMAGE, (uint32_t)WATER_PALETTE, IMAGE_FORMAT_CI4,
                                      64, 64, 64, 64, 136};
    scroll_texture(rdram, ctx, &texture);
}

void aero_scroll_course_lava(uint8_t* rdram, recomp_context* ctx) {
    const ScrollingTexture texture = {(uint32_t)LAVA_IMAGE, (uint32_t)LAVA_PALETTE, IMAGE_FORMAT_CI8, 32, 64, 64, 32,
                                      OPAQUE};
    scroll_texture(rdram, ctx, &texture);
}

static uint32_t leading_lap(uint8_t* rdram, gpr race) {
    const uint32_t first = MEM_BU(RACE_RACERS + RACER_LAP, race);
    const uint32_t second = MEM_BU(RACE_RACERS + RACER_LAP + RACER_SIZE, race);
    return first > second ? first : second;
}

void aero_leading_lap(uint8_t* rdram, recomp_context* ctx) {
    ctx->r2 = leading_lap(rdram, ctx->r4);
}

void aero_scroll_lap_board(uint8_t* rdram, recomp_context* ctx) {
    enum { LAP_WIDTH = 64, LAST_LAP_SCROLL = 128, BOARD_HEIGHT = 32 };
    const Animation animation = begin(rdram, ctx);
    const gpr node = animation.node;
    pose(&animation);
    set_color(&animation, k_shadow);
    const uint32_t scroll = leading_lap(rdram, animation.race) * LAP_WIDTH;
    set_flags(&animation, NODE_FLAG_TEXTURED);
    MEM_H(NODE_LOAD_S, node) = (int16_t)(scroll <= LAST_LAP_SCROLL ? scroll : LAST_LAP_SCROLL);
    MEM_H(NODE_LOAD_T, node) = 0;
    MEM_H(NODE_TILE_S, node) = (int16_t)phase(&animation, 64);
    MEM_H(NODE_TILE_T, node) = 0;
    MEM_H(NODE_TILE_WIDTH, node) = LAP_WIDTH;
    MEM_H(NODE_TILE_HEIGHT, node) = BOARD_HEIGHT;
}

void aero_rock_course_yaw(uint8_t* rdram, recomp_context* ctx) {
    Animation animation = begin(rdram, ctx);
    const float turn = aero_cosine((float)((double)(frame(&animation) % 1800) * 0.003490658503988659));
    animation.rotation.y += (float)((double)(1.0f - turn) * -360.0);
    pose(&animation);
}

static void rock_pitch(uint8_t* rdram, recomp_context* ctx, uint32_t delay) {
    Animation animation = begin(rdram, ctx);
    const int32_t step = (int32_t)((uint32_t)frame(&animation) - delay) % 120;
    const float turn = aero_cosine((float)((double)step * 0.05235987755982988));
    const float tilt = (float)((double)(1.0f - turn) * -8.0);
    animation.rotation.x = (float)((double)animation.rotation.x + ((double)tilt + 5.0));
    pose(&animation);
}

void aero_rock_course_pitch(uint8_t* rdram, recomp_context* ctx) { rock_pitch(rdram, ctx, 0); }
void aero_rock_course_pitch_opposite(uint8_t* rdram, recomp_context* ctx) { rock_pitch(rdram, ctx, 60); }

void aero_nod_course_object(uint8_t* rdram, recomp_context* ctx) {
    Animation animation = begin(rdram, ctx);
    animation.rotation.x = aero_cosine(degrees_to_radians(phase(&animation, 180) * 2)) * 10.0f;
    pose(&animation);
    set_color(&animation, k_white);
}

void aero_spin_course_object_by_parameter(uint8_t* rdram, recomp_context* ctx) {
    enum { DEFAULT_PERIOD = 360 };
    Animation animation = begin(rdram, ctx);
    const int32_t period = parameter(&animation) != 0 ? parameter(&animation) : DEFAULT_PERIOD;
    const int32_t step = (int32_t)phase(&animation, (uint32_t)(period < 0 ? -period : period));
    animation.rotation.y = (float)((double)((float)step / (float)period) * 360.0);
    pose(&animation);
    set_color(&animation, k_white);
}

void aero_spin_course_yaw(uint8_t* rdram, recomp_context* ctx) {
    Animation animation = begin(rdram, ctx);
    animation.rotation.y = (float)(359 - (int32_t)phase(&animation, 180) * 2);
    pose(&animation);
    set_color(&animation, k_white);
}

void aero_spin_course_pitch(uint8_t* rdram, recomp_context* ctx) {
    Animation animation = begin(rdram, ctx);
    animation.rotation.x = (float)phase(&animation, 360);
    pose(&animation);
    set_color(&animation, k_white);
}

void aero_spin_course_roll(uint8_t* rdram, recomp_context* ctx) {
    Animation animation = begin(rdram, ctx);
    animation.rotation.z = (float)((double)phase(&animation, 140) * 360.0 / 140.0);
    pose(&animation);
}

void aero_spin_swaying_course_object(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x60, ROTATION = 0x20, FULL_TURN = 65535 };
    const Animation animation = begin(rdram, ctx);
    const float angle = (float)((double)phase(&animation, 400) * 360.0 / 400.0);
    const float turn = (float)((double)phase(&animation, 300) / 300.0);
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const int32_t sway = (int16_t)aero_guest_result(rdram, ctx, AERO_ENTRY(aero_sins),
                                                    aero_float_to_u32((float)FULL_TURN * turn) & FULL_TURN, 0, 0, 0);
    const float offset = (float)((double)sway * 250.0 / 32767.0);
    const AeroMatrix translated = aero_translation_matrix(animation.position.x, animation.position.y,
                                                          animation.position.z + offset);
    const gpr rotation = ADD32(ctx->r29, ROTATION);
    aero_guest_store_f32(rdram, ctx->r29, STACK_ARGUMENT(4), 1.0f);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_matrix_rotate), rotation, aero_float_to_word(angle), 0, 0);
    const AeroMatrix rotated = aero_guest_load_matrix(rdram, rotation);
    ctx->r29 = caller_stack;
    const AeroMatrix matrix = aero_multiply_matrix(&rotated, &translated);
    set_matrix(&animation, &matrix);
}

static uint8_t sine_level(double degrees) {
    return (uint8_t)aero_float_to_u32(aero_sine(degrees_to_radians(degrees)) * 255.0f);
}

static void spin_with_light_stages(uint8_t* rdram, recomp_context* ctx, uint32_t stage_offset) {
    enum { CYCLE = 128, STAGE_FRAMES = 32 };
    const double degrees_per_step = 1.40625;
    Animation animation = begin(rdram, ctx);
    const int32_t step = (int32_t)phase(&animation, CYCLE);
    const uint8_t level = sine_level((double)(step / 4) * degrees_per_step * 8.0);
    if (stage_offset != 0) animation.rotation.y = (float)(359.0 - (double)(step % 64) * degrees_per_step * 4.0);
    else animation.rotation.y = (float)((double)step * degrees_per_step * 2.0);
    pose(&animation);
    switch (((uint32_t)step / STAGE_FRAMES + stage_offset) % 4) {
        case 0: set_color(&animation, (Color){level, 0, 0, OPAQUE}); break;
        case 1: set_color(&animation, (Color){0, level, 0, OPAQUE}); break;
        case 2: set_color(&animation, (Color){0, 0, level, OPAQUE}); break;
        default: set_color(&animation, (Color){level, level, level, OPAQUE}); break;
    }
}

void aero_spin_course_lights(uint8_t* rdram, recomp_context* ctx) { spin_with_light_stages(rdram, ctx, 0); }
void aero_spin_course_lights_reversed(uint8_t* rdram, recomp_context* ctx) { spin_with_light_stages(rdram, ctx, 1); }

void aero_spin_course_lights_by_mode(uint8_t* rdram, recomp_context* ctx) {
    spin_with_light_stages(rdram, ctx, (uint32_t)ctx->r7);
}

static void spin_with_tint(uint8_t* rdram, recomp_context* ctx, int reversed) {
    enum { CYCLE = 360, FLICKER_BITS = 0x5A };
    Animation animation = begin(rdram, ctx);
    const int32_t step = (int32_t)phase(&animation, CYCLE);
    const uint8_t level = sine_level((step & FLICKER_BITS) * 4);
    animation.rotation.y = (float)(reversed ? CYCLE - 1 - step : step);
    pose(&animation);
    set_color(&animation, reversed ? (Color){255, level, level, OPAQUE} : (Color){level, level, 255, OPAQUE});
}

void aero_spin_course_blue_tint(uint8_t* rdram, recomp_context* ctx) { spin_with_tint(rdram, ctx, 0); }
void aero_spin_course_red_tint(uint8_t* rdram, recomp_context* ctx) { spin_with_tint(rdram, ctx, 1); }

void aero_spin_course_tint_by_mode(uint8_t* rdram, recomp_context* ctx) {
    spin_with_tint(rdram, ctx, (int32_t)ctx->r7 != 0);
}

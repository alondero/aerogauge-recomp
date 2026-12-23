#include "aero_guest_math.h"

#define RACE_STATE            AERO_GUEST(0x8013FC88u, 0x8013CD08u)
#define RACE_SETTINGS         AERO_GUEST(0x8013FF90u, 0x8013D010u)
#define CAMERAS               AERO_GUEST(0x801504B0u, 0x8014D4D0u)
#define CAMERA_PARENTS        AERO_GUEST(0x80081F60u, 0x80081CF0u)
#define UPWARD_AXIS           AERO_GUEST(0x80095200u, 0x80092CE0u)
#define FOLLOW_EYE_FORWARD    AERO_GUEST(0x80081FA0u, 0x80081D30u)
#define FOLLOW_EYE_UP         AERO_GUEST(0x80081FA4u, 0x80081D34u)
#define FOLLOW_TARGET_FORWARD AERO_GUEST(0x80081FA8u, 0x80081D38u)
#define FOLLOW_TARGET_UP      AERO_GUEST(0x80081FACu, 0x80081D3Cu)
#define ORBIT_EYE             AERO_GUEST(0x80081FB0u, 0x80081D40u)
#define ORBIT_TARGET          AERO_GUEST(0x80081FBCu, 0x80081D4Cu)
#define FREE_CAMERA_READY     AERO_GUEST(0x80081FC8u, 0x80081D58u)
#define FLYBY_DEPTH           AERO_GUEST(0x8010CA40u, 0x80109B30u)
#define SWEEP_YAW             AERO_GUEST(0x8010CA4Cu, 0x80109B3Cu)
#define SWEEP_PITCH           AERO_GUEST(0x8010CA50u, 0x80109B40u)
#define FREE_CAMERA_POSITION  AERO_GUEST(0x8010CA58u, 0x80109B48u)

#define UPDATE_CAMERA_COURSE   AERO_ADDR(0x8000631Cu, 0x80006604u)
#define FOLLOW_CAR             AERO_ADDR(0x800084ACu, 0x8000896Cu)
#define AIM_SCENE_CAMERA       AERO_ADDR(0x8000908Cu, 0x80009604u)
#define PAD_STICK_X            AERO_ADDR(0x800093E8u, 0x8000995Cu)
#define PAD_STICK_Y            AERO_ADDR(0x80009410u, 0x80009988u)
#define PAD_HELD               AERO_ADDR(0x80009438u, 0x800099B4u)
#define INIT_CAMERA            AERO_ADDR(0x80020418u, 0x80020D68u)
#define UPDATE_CAMERA_MATRICES AERO_ADDR(0x80020748u, 0x800210C4u)
#define APPROACH_VECTOR        AERO_ADDR(0x800253C0u, 0x80026000u)
#define APPROACH_IN_STEPS      AERO_ADDR(0x800254F0u, 0x80026130u)

enum {
    CAMERA_HANDLER = 0x00,
    CAMERA_CAR = 0x04,
    CAMERA_VIEW = 0x08,
    CAMERA_FLAGS = 0x14,
    CAMERA_TARGET_OFFSET = 0x18,
    CAMERA_EYE_OFFSET = 0x24,
    CAMERA_LEAN = 0x30,
    CAMERA_ANCHOR = 0x34,
    CAMERA_TARGET_AXES = 0x40,
    CAMERA_EYE_AXES = 0x64,
    CAMERA_EYE = 0x88,
    CAMERA_TARGET = 0x94,
    CAMERA_UP = 0xA0,
    CAMERA_SCENE = 0xAC,
    CAMERA_LENS = 0xB0,
    CAMERA_RECORD_SIZE = 0x34C,
    CAMERA_RESTART = 1,
    LENS_PARAMETER_COUNT = 5,
    VECTOR_SIZE = 12,

    OFFSET_FORWARD = 0,
    OFFSET_UP = 4,
    OFFSET_SIDE = 8,
    OFFSET_PITCH = 0,
    OFFSET_YAW = 4,
    OFFSET_RADIUS = 8,
    ORBIT_YAW = 0,
    ORBIT_PITCH = 4,
    ORBIT_RADIUS = 8,

    CAR_BANK = 0x36,
    CAR_BOOST_TIMER = 0x55,
    CAR_POSITION = 0x98,
    CAR_FORWARD = 0x158,
    CAR_BODY_UP = 0x1B0,
    CAR_BODY_FORWARD = 0x1BC,
    CAR_UP = 0x1C8,
    CAR_LEAN = 0x1FC,

    STATE_FRAME = 0x00,
    STATE_PRESSED = 0x04,
    SETTING_CRAFT = 0x05,
    SETTING_TRACK = 0x0B,
    FIRST_LONG_CRAFT = 5,
    LAST_LONG_CRAFT = 7,

    DEBUG_PAD = 1,
    BUTTON_A = 0x8000,
    BUTTON_B = 0x4000,
    BUTTON_Z = 0x2000,
    BUTTON_UP = 0x0800,
    BUTTON_DOWN = 0x0400,
    BUTTON_LEFT = 0x0200,
    BUTTON_RIGHT = 0x0100,
    BUTTON_C_UP = 0x0008,
    BUTTON_C_DOWN = 0x0004,
};

static float radians(float degrees) {
    return (float)((double)degrees * 0.017453292519943295);
}

static gpr camera_car(uint8_t* rdram, gpr camera) {
    return MEM_W(CAMERA_CAR, camera);
}

static void copy_words(uint8_t* rdram, gpr to, gpr from) {
    for (int32_t i = 0; i < VECTOR_SIZE; i += 4) MEM_W(i, to) = MEM_W(i, from);
}

static void anchor_to_car(uint8_t* rdram, gpr camera) {
    copy_words(rdram, ADD32(camera, CAMERA_ANCHOR), ADD32(camera_car(rdram, camera), CAR_POSITION));
}

static void approach_value(uint8_t* rdram, recomp_context* ctx, gpr value, float target, int32_t steps) {
    aero_guest_call(rdram, ctx, APPROACH_IN_STEPS, value, aero_float_to_word(target), steps, ctx->r7);
}

static void approach_field(uint8_t* rdram, recomp_context* ctx, gpr camera, int32_t field, float target,
                           int32_t steps) {
    approach_value(rdram, ctx, ADD32(camera, field), target, steps);
}

static void approach_car_axis(uint8_t* rdram, recomp_context* ctx, gpr camera, int32_t field, int32_t axis,
                              int32_t steps) {
    const gpr source = ADD32(camera_car(rdram, camera), axis);
    aero_guest_call(rdram, ctx, APPROACH_VECTOR, ADD32(camera, field), source, steps, ctx->r7);
}

static void approach_upright(uint8_t* rdram, recomp_context* ctx, gpr camera, int32_t steps) {
    aero_guest_call(rdram, ctx, APPROACH_VECTOR, ADD32(camera, CAMERA_UP), UPWARD_AXIS, steps, ctx->r7);
}

static void stand_upright(uint8_t* rdram, gpr camera) {
    aero_guest_store_vector(rdram, camera, CAMERA_UP, (AeroVector){0.0f, 1.0f, 0.0f});
}

static void aim_camera(uint8_t* rdram, recomp_context* ctx, gpr camera) {
    aero_guest_call(rdram, ctx, AIM_SCENE_CAMERA, camera, 0, 0, ctx->r7);
}

static void finish_camera(uint8_t* rdram, recomp_context* ctx, gpr camera) {
    aim_camera(rdram, ctx, camera);
    aero_guest_call(rdram, ctx, UPDATE_CAMERA_COURSE, camera, 0, 0, ctx->r7);
}

static void start_following(uint8_t* rdram, gpr camera) {
    MEM_W(CAMERA_HANDLER, camera) = (int32_t)FOLLOW_CAR;
    MEM_H(CAMERA_FLAGS, camera) = (int16_t)(MEM_HU(CAMERA_FLAGS, camera) | CAMERA_RESTART);
}

static void reset_axes(uint8_t* rdram, gpr camera) {
    aero_guest_store_vector(rdram, camera, CAMERA_TARGET_AXES, (AeroVector){0.0f, 0.0f, 1.0f});
    aero_guest_store_vector(rdram, camera, CAMERA_TARGET_AXES + VECTOR_SIZE, (AeroVector){0.0f, 1.0f, 0.0f});
    aero_guest_store_vector(rdram, camera, CAMERA_EYE_AXES, (AeroVector){0.0f, 0.0f, 1.0f});
    aero_guest_store_vector(rdram, camera, CAMERA_EYE_AXES + VECTOR_SIZE, (AeroVector){0.0f, 1.0f, 0.0f});
    aero_guest_store_vector(rdram, camera, CAMERA_EYE, (AeroVector){0.0f, 0.0f, 100.0f});
    aero_guest_store_vector(rdram, camera, CAMERA_TARGET, (AeroVector){0.0f, 0.0f, 0.0f});
    stand_upright(rdram, camera);
}

void aero_init_race_camera(uint8_t* rdram, recomp_context* ctx) {
    const gpr camera = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    const int32_t index = (int32_t)SUB32(camera, CAMERAS) / CAMERA_RECORD_SIZE;
    MEM_W(CAMERA_HANDLER, camera) = 0;
    MEM_W(CAMERA_CAR, camera) = 0;
    MEM_W(CAMERA_VIEW, camera) = 0;
    aero_guest_store_f32(rdram, camera, CAMERA_TARGET_OFFSET + OFFSET_FORWARD, 9.5f);
    aero_guest_store_f32(rdram, camera, CAMERA_TARGET_OFFSET + OFFSET_UP, 0.0f);
    aero_guest_store_f32(rdram, camera, CAMERA_EYE_OFFSET + OFFSET_FORWARD, 5.5f);
    aero_guest_store_f32(rdram, camera, CAMERA_EYE_OFFSET + OFFSET_UP, 1.5f);
    aero_guest_store_f32(rdram, camera, CAMERA_LEAN, 1.0f);
    aero_guest_store_vector(rdram, camera, CAMERA_ANCHOR, (AeroVector){0.0f, 0.0f, 0.0f});
    reset_axes(rdram, camera);
    const gpr parent = MEM_W(index * 4, CAMERA_PARENTS);
    aero_guest_call(rdram, ctx, INIT_CAMERA, ADD32(camera, CAMERA_SCENE), parent, 0, ctx->r7);
    ctx->r29 = caller_stack;
}

void aero_run_race_camera(uint8_t* rdram, recomp_context* ctx) {
    const gpr camera = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    const uint32_t handler = (uint32_t)MEM_W(CAMERA_HANDLER, camera);
    if (handler != 0) {
        aero_guest_call(rdram, ctx, handler, camera, ctx->r5, ctx->r6, ctx->r7);
    } else {
        aim_camera(rdram, ctx, camera);
    }
    ctx->r29 = caller_stack;
}

void aero_set_camera_lens(uint8_t* rdram, recomp_context* ctx) {
    const uint32_t parameter = (uint32_t)ctx->r5;
    if (parameter < LENS_PARAMETER_COUNT) MEM_W(CAMERA_LENS + parameter * 4, ctx->r4) = (int32_t)ctx->r6;
}

void aero_reset_race_camera(uint8_t* rdram, recomp_context* ctx) {
    anchor_to_car(rdram, ctx->r4);
    reset_axes(rdram, ctx->r4);
}

void aero_hold_race_camera(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    aim_camera(rdram, ctx, ctx->r4);
    ctx->r29 = caller_stack;
}

void aero_update_race_camera_matrices(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    aero_guest_call(rdram, ctx, UPDATE_CAMERA_MATRICES, ADD32(ctx->r4, CAMERA_SCENE), 0, 0, ctx->r7);
    ctx->r29 = caller_stack;
}

static float dot_axes(uint8_t* rdram, gpr camera, int32_t axes, int32_t offsets, int32_t component) {
    float sum = aero_guest_load_f32(rdram, camera, CAMERA_ANCHOR + component);
    for (int32_t i = 0; i < 3; ++i) {
        sum += aero_guest_load_f32(rdram, camera, axes + i * VECTOR_SIZE + component) *
               aero_guest_load_f32(rdram, camera, offsets + i * 4);
    }
    return sum;
}

static void place_on_axes(uint8_t* rdram, gpr camera) {
    for (int32_t i = 0; i < VECTOR_SIZE; i += 4) {
        const float eye = dot_axes(rdram, camera, CAMERA_EYE_AXES, CAMERA_EYE_OFFSET, i);
        aero_guest_store_f32(rdram, camera, CAMERA_EYE + i, eye);
    }
    for (int32_t i = 0; i < VECTOR_SIZE; i += 4) {
        const float target = dot_axes(rdram, camera, CAMERA_TARGET_AXES, CAMERA_TARGET_OFFSET, i);
        aero_guest_store_f32(rdram, camera, CAMERA_TARGET + i, target);
    }
}

void aero_place_camera_on_axes(uint8_t* rdram, recomp_context* ctx) {
    place_on_axes(rdram, ctx->r4);
}

static AeroVector spherical_point(uint8_t* rdram, gpr camera, int32_t offsets) {
    const AeroVector anchor = aero_guest_load_vector(rdram, camera, CAMERA_ANCHOR);
    const float yaw = radians(aero_guest_load_f32(rdram, camera, offsets + OFFSET_YAW));
    const float pitch = radians(aero_guest_load_f32(rdram, camera, offsets + OFFSET_PITCH));
    const float radius = aero_guest_load_f32(rdram, camera, offsets + OFFSET_RADIUS);
    const float level = radius * aero_cosine(pitch);
    return (AeroVector){
        anchor.x + level * aero_sine(yaw), anchor.y + radius * aero_sine(pitch), anchor.z + level * aero_cosine(yaw),
    };
}

static void place_on_spheres(uint8_t* rdram, gpr camera) {
    aero_guest_store_vector(rdram, camera, CAMERA_EYE, spherical_point(rdram, camera, CAMERA_EYE_OFFSET));
    aero_guest_store_vector(rdram, camera, CAMERA_TARGET, spherical_point(rdram, camera, CAMERA_TARGET_OFFSET));
}

void aero_place_camera_on_spheres(uint8_t* rdram, recomp_context* ctx) {
    place_on_spheres(rdram, ctx->r4);
}

void aero_circle_car_camera(uint8_t* rdram, recomp_context* ctx) {
    const gpr camera = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    const uint32_t flags = MEM_HU(CAMERA_FLAGS, camera);
    anchor_to_car(rdram, camera);
    aero_guest_store_vector(rdram, camera, CAMERA_TARGET_OFFSET, (AeroVector){0.0f, 0.0f, 0.0f});
    aero_guest_store_f32(rdram, camera, CAMERA_EYE_OFFSET + OFFSET_RADIUS, 4.0f);
    aero_guest_store_f32(rdram, camera, CAMERA_EYE_OFFSET + OFFSET_PITCH, 25.0f);
    if ((flags & CAMERA_RESTART) != 0) {
        const AeroVector forward = aero_guest_load_vector(rdram, camera_car(rdram, camera), CAR_FORWARD);
        MEM_H(CAMERA_FLAGS, camera) = (int16_t)(flags & ~(uint32_t)CAMERA_RESTART);
        const double heading = aero_direction_angle(forward.x, forward.z);
        const float yaw = (float)(heading * 57.29577951308232) + 180.0f;
        aero_guest_store_f32(rdram, camera, CAMERA_EYE_OFFSET + OFFSET_YAW, yaw);
        if (!aero_japan) approach_upright(rdram, ctx, camera, 1);
    } else {
        const double yaw = aero_guest_load_f32(rdram, camera, CAMERA_EYE_OFFSET + OFFSET_YAW);
        aero_guest_store_f32(rdram, camera, CAMERA_EYE_OFFSET + OFFSET_YAW, (float)(yaw - 0.8));
    }
    place_on_spheres(rdram, camera);
    finish_camera(rdram, ctx, camera);
    ctx->r29 = caller_stack;
}

static void align_with_car(uint8_t* rdram, recomp_context* ctx, gpr camera) {
    approach_car_axis(rdram, ctx, camera, CAMERA_EYE_AXES, CAR_FORWARD, 1);
    approach_car_axis(rdram, ctx, camera, CAMERA_EYE_AXES + VECTOR_SIZE, CAR_UP, 1);
    approach_car_axis(rdram, ctx, camera, CAMERA_TARGET_AXES, CAR_FORWARD, 1);
    approach_car_axis(rdram, ctx, camera, CAMERA_TARGET_AXES + VECTOR_SIZE, CAR_UP, 1);
    approach_upright(rdram, ctx, camera, 1);
}

static void start_far_behind_car(uint8_t* rdram, recomp_context* ctx, gpr camera) {
    align_with_car(rdram, ctx, camera);
    const float lean = aero_guest_load_f32(rdram, camera_car(rdram, camera), CAR_LEAN);
    approach_field(rdram, ctx, camera, CAMERA_LEAN, lean, 1);
    aero_guest_store_f32(rdram, camera, CAMERA_EYE_OFFSET + OFFSET_UP, 31.5f);
    aero_guest_store_f32(rdram, camera, CAMERA_EYE_OFFSET + OFFSET_FORWARD, -205.5f);
    aero_guest_store_f32(rdram, camera, CAMERA_TARGET_OFFSET + OFFSET_UP, 1.5f);
    aero_guest_store_f32(rdram, camera, CAMERA_TARGET_OFFSET + OFFSET_FORWARD, 50.0f);
}

static void close_in_on_car(uint8_t* rdram, recomp_context* ctx, gpr camera) {
    approach_field(rdram, ctx, camera, CAMERA_EYE_OFFSET + OFFSET_UP, 1.5f, 15);
    approach_field(rdram, ctx, camera, CAMERA_EYE_OFFSET + OFFSET_FORWARD, -5.5f, 15);
}

void aero_approach_grid_camera(uint8_t* rdram, recomp_context* ctx) {
    enum { FOLLOW_FRAME = 110 };
    const gpr camera = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    const int32_t frame = MEM_W(STATE_FRAME, RACE_STATE);
    if (frame == 0) {
        start_far_behind_car(rdram, ctx, camera);
    } else if (frame < FOLLOW_FRAME) {
        close_in_on_car(rdram, ctx, camera);
    } else {
        start_following(rdram, camera);
    }
    anchor_to_car(rdram, camera);
    place_on_axes(rdram, camera);
    finish_camera(rdram, ctx, camera);
    ctx->r29 = caller_stack;
}

static void fly_past_grid(uint8_t* rdram, gpr camera) {
    enum { TRACK_WITH_HIGH_FLYBY = 1 };
    const int high = MEM_B(SETTING_TRACK, RACE_SETTINGS) == TRACK_WITH_HIGH_FLYBY;
    const float height = high ? 1.2f : 0.3f;
    const float depth = aero_guest_load_f32(rdram, FLYBY_DEPTH, 0);
    aero_guest_store_vector(rdram, camera, CAMERA_EYE, (AeroVector){-139.0f, height, depth});
    aero_guest_store_vector(rdram, camera, CAMERA_TARGET, (AeroVector){-139.0f, height, depth + 10.0f});
    stand_upright(rdram, camera);
    const float next = (float)((double)depth + 0.6);
    aero_guest_store_f32(rdram, FLYBY_DEPTH, 0, 700.0f <= next ? 700.0f : next);
}

void aero_flyby_grid_camera(uint8_t* rdram, recomp_context* ctx) {
    enum { FIRST_APPROACH_FRAME = 179, FOLLOW_FRAME = 280 };
    const gpr camera = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    const uint32_t frame = (uint32_t)MEM_W(STATE_FRAME, RACE_STATE);
    if (frame == 0) {
        aero_guest_store_f32(rdram, FLYBY_DEPTH, 0, 540.0f);
    } else if (frame >= FOLLOW_FRAME || (MEM_HU(STATE_PRESSED, RACE_STATE) & BUTTON_B) != 0) {
        start_following(rdram, camera);
    } else if (frame < FIRST_APPROACH_FRAME) {
        fly_past_grid(rdram, camera);
    } else {
        if (frame == FIRST_APPROACH_FRAME) {
            start_far_behind_car(rdram, ctx, camera);
        } else {
            close_in_on_car(rdram, ctx, camera);
        }
        anchor_to_car(rdram, camera);
        place_on_axes(rdram, camera);
    }
    finish_camera(rdram, ctx, camera);
    ctx->r29 = caller_stack;
}

static int is_long_craft(uint8_t* rdram) {
    const int32_t craft = MEM_B(SETTING_CRAFT, RACE_SETTINGS);
    return craft >= FIRST_LONG_CRAFT && craft <= LAST_LONG_CRAFT;
}

static void settle_behind_car(uint8_t* rdram, recomp_context* ctx, gpr camera) {
    start_following(rdram, camera);
    anchor_to_car(rdram, camera);
    align_with_car(rdram, ctx, camera);
    approach_field(rdram, ctx, camera, CAMERA_EYE_OFFSET + OFFSET_SIDE, 0.0f, 1);
    const float distance = is_long_craft(rdram) ? -4.688f : -3.488f;
    approach_field(rdram, ctx, camera, CAMERA_EYE_OFFSET + OFFSET_FORWARD, distance, 1);
    approach_field(rdram, ctx, camera, CAMERA_EYE_OFFSET + OFFSET_UP, 0.268f, 1);
    approach_field(rdram, ctx, camera, CAMERA_TARGET_OFFSET + OFFSET_FORWARD, 0.0f, 1);
    approach_field(rdram, ctx, camera, CAMERA_TARGET_OFFSET + OFFSET_UP, 0.0f, 1);
    place_on_axes(rdram, camera);
}

static void sweep_around_car(uint8_t* rdram, gpr camera, float pitch, float yaw) {
    aero_guest_store_vector(rdram, camera, CAMERA_EYE_OFFSET, (AeroVector){pitch, yaw, 3.5f});
    aero_guest_store_vector(rdram, camera, CAMERA_TARGET_OFFSET, (AeroVector){0.0f, 0.0f, 0.0f});
    stand_upright(rdram, camera);
    anchor_to_car(rdram, camera);
    if (is_long_craft(rdram)) {
        const double depth = aero_guest_load_f32(rdram, camera, CAMERA_ANCHOR + 8);
        aero_guest_store_f32(rdram, camera, CAMERA_ANCHOR + 8, (float)(depth + 0.6));
    }
    place_on_spheres(rdram, camera);
}

static void lower_value(uint8_t* rdram, gpr value, double step, float lowest) {
    const float next = (float)((double)aero_guest_load_f32(rdram, value, 0) - step);
    aero_guest_store_f32(rdram, value, 0, next <= lowest ? lowest : next);
}

void aero_inspect_car_camera(uint8_t* rdram, recomp_context* ctx) {
    enum { SWEEP_FRAME = 76, FOLLOW_FRAME = 151 };
    const gpr camera = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    const uint32_t frame = (uint32_t)MEM_W(STATE_FRAME, RACE_STATE);
    if (frame == 0) {
        aero_guest_store_f32(rdram, SWEEP_PITCH, 0, 50.0f);
        aero_guest_store_f32(rdram, SWEEP_YAW, 0, 0.0f);
    } else if (frame >= FOLLOW_FRAME || (MEM_HU(STATE_PRESSED, RACE_STATE) & BUTTON_B) != 0) {
        settle_behind_car(rdram, ctx, camera);
    } else {
        const float pitch = aero_guest_load_f32(rdram, SWEEP_PITCH, 0);
        float yaw = 90.0f;
        if (frame >= SWEEP_FRAME) {
            yaw += aero_guest_load_f32(rdram, SWEEP_YAW, 0);
            lower_value(rdram, SWEEP_YAW, 1.2, -90.0f);
        } else {
            lower_value(rdram, SWEEP_PITCH, 0.6, -5.0f);
        }
        sweep_around_car(rdram, camera, pitch, yaw);
    }
    finish_camera(rdram, ctx, camera);
    ctx->r29 = caller_stack;
}

static void lean_with_car(uint8_t* rdram, recomp_context* ctx, gpr camera) {
    approach_car_axis(rdram, ctx, camera, CAMERA_UP, CAR_BODY_UP, 5);
    const AeroVector up = aero_guest_load_vector(rdram, camera, CAMERA_UP);
    if (sqrtf(up.x * up.x + up.y * up.y + up.z * up.z) == 0.0f) {
        copy_words(rdram, ADD32(camera, CAMERA_UP), ADD32(camera_car(rdram, camera), CAR_BODY_UP));
    }
}

void aero_ride_car_camera(uint8_t* rdram, recomp_context* ctx) {
    const gpr camera = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x28);
    anchor_to_car(rdram, camera);
    approach_car_axis(rdram, ctx, camera, CAMERA_EYE_AXES, CAR_BODY_FORWARD, 1);
    approach_car_axis(rdram, ctx, camera, CAMERA_EYE_AXES + VECTOR_SIZE, CAR_BODY_UP, 1);
    approach_car_axis(rdram, ctx, camera, CAMERA_TARGET_AXES, CAR_BODY_FORWARD, 3);
    approach_car_axis(rdram, ctx, camera, CAMERA_TARGET_AXES + VECTOR_SIZE, CAR_BODY_UP, 1);
    lean_with_car(rdram, ctx, camera);
    approach_field(rdram, ctx, camera, CAMERA_EYE_OFFSET + OFFSET_FORWARD, 0.0f, 5);
    approach_field(rdram, ctx, camera, CAMERA_EYE_OFFSET + OFFSET_UP, 0.0f, 5);
    approach_field(rdram, ctx, camera, CAMERA_TARGET_OFFSET + OFFSET_FORWARD, 1.0f, 5);
    const float height = MEM_H(CAR_BANK, camera_car(rdram, camera)) < 0 ? 0.1f : -0.176f;
    approach_field(rdram, ctx, camera, CAMERA_TARGET_OFFSET + OFFSET_UP, height, 5);
    place_on_axes(rdram, camera);
    finish_camera(rdram, ctx, camera);
    ctx->r29 = caller_stack;
}

static void follow_car(uint8_t* rdram, recomp_context* ctx, gpr camera, double normal_scale, double boost_scale) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    anchor_to_car(rdram, camera);
    approach_car_axis(rdram, ctx, camera, CAMERA_EYE_AXES + VECTOR_SIZE, CAR_UP, 30);
    approach_car_axis(rdram, ctx, camera, CAMERA_EYE_AXES, CAR_FORWARD, 5);
    approach_car_axis(rdram, ctx, camera, CAMERA_TARGET_AXES + VECTOR_SIZE, CAR_UP, 30);
    approach_car_axis(rdram, ctx, camera, CAMERA_TARGET_AXES, CAR_FORWARD, 1);
    const float eye_up = aero_guest_load_f32(rdram, FOLLOW_EYE_UP, 0);
    approach_field(rdram, ctx, camera, CAMERA_EYE_OFFSET + OFFSET_UP, eye_up, 5);
    const int boosting = MEM_BU(CAR_BOOST_TIMER, camera_car(rdram, camera)) != 0;
    const double distance = aero_guest_load_f32(rdram, FOLLOW_EYE_FORWARD, 0);
    const float eye_forward = (float)(distance * (boosting ? boost_scale : normal_scale));
    approach_field(rdram, ctx, camera, CAMERA_EYE_OFFSET + OFFSET_FORWARD, eye_forward, 5);
    const float target_up = aero_guest_load_f32(rdram, FOLLOW_TARGET_UP, 0);
    approach_field(rdram, ctx, camera, CAMERA_TARGET_OFFSET + OFFSET_UP, target_up, 5);
    const float target_forward = aero_guest_load_f32(rdram, FOLLOW_TARGET_FORWARD, 0);
    approach_field(rdram, ctx, camera, CAMERA_TARGET_OFFSET + OFFSET_FORWARD, target_forward, 5);
    approach_upright(rdram, ctx, camera, 10);
    place_on_axes(rdram, camera);
    finish_camera(rdram, ctx, camera);
    ctx->r29 = caller_stack;
}

void aero_follow_car_camera(uint8_t* rdram, recomp_context* ctx) {
    follow_car(rdram, ctx, ctx->r4, 1.0, 1.5);
}

void aero_follow_car_far_camera(uint8_t* rdram, recomp_context* ctx) {
    follow_car(rdram, ctx, ctx->r4, 1.5, 2.25);
}

void aero_fixed_offset_camera(uint8_t* rdram, recomp_context* ctx) {
    const gpr camera = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    place_on_axes(rdram, camera);
    finish_camera(rdram, ctx, camera);
    ctx->r29 = caller_stack;
}

static uint32_t debug_buttons(uint8_t* rdram, recomp_context* ctx) {
    return (uint32_t)aero_guest_result(rdram, ctx, PAD_HELD, DEBUG_PAD, 0, 0, ctx->r7);
}

static double debug_stick(uint8_t* rdram, recomp_context* ctx, uint32_t axis) {
    const int32_t tilt = (int32_t)aero_guest_result(rdram, ctx, axis, DEBUG_PAD, 0, 0, ctx->r7);
    return (double)tilt / 20.0 * 0.017453292519943295;
}

static void scale_orbit(uint8_t* rdram, gpr orbit, double change) {
    const double radius = aero_guest_load_f32(rdram, orbit, ORBIT_RADIUS);
    aero_guest_store_f32(rdram, orbit, ORBIT_RADIUS, (float)(radius + change * radius));
}

static void steer_orbit(uint8_t* rdram, recomp_context* ctx, gpr orbit, uint32_t held) {
    if ((held & BUTTON_A) != 0) scale_orbit(rdram, orbit, 0.006);
    if ((held & BUTTON_B) != 0) scale_orbit(rdram, orbit, -0.006);
    const double turn = debug_stick(rdram, ctx, PAD_STICK_X);
    const double yaw = aero_guest_load_f32(rdram, orbit, ORBIT_YAW);
    aero_guest_store_f32(rdram, orbit, ORBIT_YAW, (float)(yaw - turn));
    const double climb = debug_stick(rdram, ctx, PAD_STICK_Y);
    const double pitch = aero_guest_load_f32(rdram, orbit, ORBIT_PITCH);
    aero_guest_store_f32(rdram, orbit, ORBIT_PITCH, (float)(pitch + climb));
}

static void place_on_orbit(uint8_t* rdram, gpr camera, int32_t point, gpr orbit) {
    const AeroVector anchor = aero_guest_load_vector(rdram, camera, CAMERA_ANCHOR);
    const float yaw = aero_guest_load_f32(rdram, orbit, ORBIT_YAW);
    const float pitch = aero_guest_load_f32(rdram, orbit, ORBIT_PITCH);
    const float radius = aero_guest_load_f32(rdram, orbit, ORBIT_RADIUS);
    const float level = radius * aero_cosine(pitch);
    const AeroVector position = {
        aero_sine(yaw) * level + anchor.x, aero_sine(pitch) * radius + anchor.y, anchor.z - aero_cosine(yaw) * level,
    };
    aero_guest_store_vector(rdram, camera, point, position);
}

void aero_debug_orbit_camera(uint8_t* rdram, recomp_context* ctx) {
    const gpr camera = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x28);
    const uint32_t held = debug_buttons(rdram, ctx);
    steer_orbit(rdram, ctx, (held & BUTTON_Z) != 0 ? ORBIT_TARGET : ORBIT_EYE, held);
    anchor_to_car(rdram, camera);
    stand_upright(rdram, camera);
    place_on_orbit(rdram, camera, CAMERA_EYE, ORBIT_EYE);
    place_on_orbit(rdram, camera, CAMERA_TARGET, ORBIT_TARGET);
    finish_camera(rdram, ctx, camera);
    ctx->r29 = caller_stack;
}

static void place_free_camera(uint8_t* rdram, gpr camera) {
    if (MEM_W(0, FREE_CAMERA_READY) != 0) return;
    AeroVector position = aero_guest_load_vector(rdram, camera_car(rdram, camera), CAR_POSITION);
    position.y += 5.0f;
    position.z += 5.0f;
    aero_guest_store_vector(rdram, FREE_CAMERA_POSITION, 0, position);
    MEM_W(0, FREE_CAMERA_READY) = 1;
}

static void move_free_camera(uint8_t* rdram, uint32_t held) {
    AeroVector position = aero_guest_load_vector(rdram, FREE_CAMERA_POSITION, 0);
    float step = 1.0f;
    if ((held & BUTTON_A) != 0) {
        step = 10.0f;
    } else if ((held & BUTTON_B) != 0) {
        step = 0.1f;
    }
    if ((held & BUTTON_LEFT) != 0) position.x -= step;
    if ((held & BUTTON_RIGHT) != 0) position.x += step;
    if ((held & BUTTON_UP) != 0) position.z -= step;
    if ((held & BUTTON_DOWN) != 0) position.z += step;
    if ((held & BUTTON_C_DOWN) != 0) position.y -= step;
    if ((held & BUTTON_C_UP) != 0) position.y += step;
    aero_guest_store_vector(rdram, FREE_CAMERA_POSITION, 0, position);
}

void aero_debug_free_camera(uint8_t* rdram, recomp_context* ctx) {
    const gpr camera = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    place_free_camera(rdram, camera);
    move_free_camera(rdram, debug_buttons(rdram, ctx));
    anchor_to_car(rdram, camera);
    copy_words(rdram, ADD32(camera, CAMERA_TARGET), ADD32(camera, CAMERA_ANCHOR));
    stand_upright(rdram, camera);
    copy_words(rdram, ADD32(camera, CAMERA_EYE), FREE_CAMERA_POSITION);
    finish_camera(rdram, ctx, camera);
    ctx->r29 = caller_stack;
}

void aero_set_follow_offsets(uint8_t* rdram, recomp_context* ctx) {
    aero_guest_store_f32(rdram, FOLLOW_EYE_UP, 0, ctx->f12.fl);
    aero_guest_store_f32(rdram, FOLLOW_EYE_FORWARD, 0, ctx->f14.fl);
    MEM_W(0, FOLLOW_TARGET_UP) = (int32_t)ctx->r6;
    MEM_W(0, FOLLOW_TARGET_FORWARD) = (int32_t)ctx->r7;
}

#include "aero_camera_effects.h"
#include "aero_car_state.h"

enum {
    LENS_PARAMETER_COUNT = 5,

    ORBIT_YAW = 0,
    ORBIT_PITCH = 4,
    ORBIT_RADIUS = 8,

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
    return MEM_W(RACE_CAMERA_CAR, camera);
}

static void copy_words(uint8_t* rdram, gpr to, gpr from) {
    for (int32_t i = 0; i < VECTOR_SIZE; i += WORD_SIZE) MEM_W(i, to) = MEM_W(i, from);
}

static void anchor_to_car(uint8_t* rdram, gpr camera) {
    copy_words(rdram, ADD32(camera, RACE_CAMERA_ANCHOR), ADD32(camera_car(rdram, camera), CAR_POSITION));
}

static void approach_value(uint8_t* rdram, recomp_context* ctx, gpr value, float target, int32_t steps) {
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_approach_in_steps), value, aero_float_to_word(target), steps, ctx->r7);
}

static void approach_field(uint8_t* rdram, recomp_context* ctx, gpr camera, int32_t field, float target,
                           int32_t steps) {
    approach_value(rdram, ctx, ADD32(camera, field), target, steps);
}

static void approach_car_axis(uint8_t* rdram, recomp_context* ctx, gpr camera, int32_t field, int32_t axis,
                              int32_t steps) {
    const gpr source = ADD32(camera_car(rdram, camera), axis);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_approach_vector_in_steps), ADD32(camera, field), source, steps,
                    ctx->r7);
}

static void approach_upright(uint8_t* rdram, recomp_context* ctx, gpr camera, int32_t steps) {
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_approach_vector_in_steps), ADD32(camera, RACE_CAMERA_UP),
                    UPWARD_AXIS, steps, ctx->r7);
}

static void stand_upright(uint8_t* rdram, gpr camera) {
    aero_guest_store_vector(rdram, camera, RACE_CAMERA_UP, (AeroVector){0.0f, 1.0f, 0.0f});
}

static void aim_camera(uint8_t* rdram, recomp_context* ctx, gpr camera) {
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_publish_view_camera), camera, 0, 0, ctx->r7);
}

static void finish_camera(uint8_t* rdram, recomp_context* ctx, gpr camera) {
    aim_camera(rdram, ctx, camera);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_update_camera_course), camera, 0, 0, ctx->r7);
}

static void finish_driving_camera(uint8_t* rdram, recomp_context* ctx, gpr camera) {
    const AeroRetailView retail = aero_camera_begin_view(rdram, camera);
    finish_camera(rdram, ctx, camera);
    aero_camera_end_view(rdram, camera, retail);
}

static void start_following(uint8_t* rdram, gpr camera) {
    MEM_W(RACE_CAMERA_HANDLER, camera) = (int32_t)AERO_ENTRY(aero_follow_car_camera);
    MEM_H(RACE_CAMERA_FLAGS, camera) = (int16_t)(MEM_HU(RACE_CAMERA_FLAGS, camera) | RACE_CAMERA_FLAG_RESTART);
}

static void reset_axes(uint8_t* rdram, gpr camera) {
    aero_guest_store_vector(rdram, camera, RACE_CAMERA_TARGET_AXES, (AeroVector){0.0f, 0.0f, 1.0f});
    aero_guest_store_vector(rdram, camera, RACE_CAMERA_TARGET_AXES + VECTOR_SIZE, (AeroVector){0.0f, 1.0f, 0.0f});
    aero_guest_store_vector(rdram, camera, RACE_CAMERA_EYE_AXES, (AeroVector){0.0f, 0.0f, 1.0f});
    aero_guest_store_vector(rdram, camera, RACE_CAMERA_EYE_AXES + VECTOR_SIZE, (AeroVector){0.0f, 1.0f, 0.0f});
    aero_guest_store_vector(rdram, camera, RACE_CAMERA_EYE, (AeroVector){0.0f, 0.0f, 100.0f});
    aero_guest_store_vector(rdram, camera, RACE_CAMERA_TARGET, (AeroVector){0.0f, 0.0f, 0.0f});
    stand_upright(rdram, camera);
}

void aero_init_race_camera(uint8_t* rdram, recomp_context* ctx) {
    const gpr camera = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    const int32_t index = (int32_t)SUB32(camera, CAMERAS) / RACE_CAMERA_SIZE;
    MEM_W(RACE_CAMERA_HANDLER, camera) = 0;
    MEM_W(RACE_CAMERA_CAR, camera) = 0;
    MEM_W(RACE_CAMERA_COURSE_VIEW, camera) = 0;
    aero_guest_store_f32(rdram, camera, RACE_CAMERA_TARGET_OFFSET + CAMERA_OFFSET_FORWARD, 9.5f);
    aero_guest_store_f32(rdram, camera, RACE_CAMERA_TARGET_OFFSET + CAMERA_OFFSET_UP, 0.0f);
    aero_guest_store_f32(rdram, camera, RACE_CAMERA_EYE_OFFSET + CAMERA_OFFSET_FORWARD, 5.5f);
    aero_guest_store_f32(rdram, camera, RACE_CAMERA_EYE_OFFSET + CAMERA_OFFSET_UP, 1.5f);
    aero_guest_store_f32(rdram, camera, RACE_CAMERA_CLEARANCE, 1.0f);
    aero_guest_store_vector(rdram, camera, RACE_CAMERA_ANCHOR, (AeroVector){0.0f, 0.0f, 0.0f});
    reset_axes(rdram, camera);
    const gpr name = ELEMENT_W(SCENE_CAMERA_NAMES, index);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_init_camera), ADD32(camera, RACE_CAMERA_SCENE), name, 0, ctx->r7);
    ctx->r29 = caller_stack;
}

void aero_run_race_camera(uint8_t* rdram, recomp_context* ctx) {
    const gpr camera = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x18);
    const uint32_t handler = (uint32_t)MEM_W(RACE_CAMERA_HANDLER, camera);
    if (handler != 0) {
        aero_guest_call(rdram, ctx, handler, camera, ctx->r5, ctx->r6, ctx->r7);
    } else {
        aim_camera(rdram, ctx, camera);
    }
    ctx->r29 = caller_stack;
}

void aero_set_camera_lens(uint8_t* rdram, recomp_context* ctx) {
    const uint32_t parameter = (uint32_t)ctx->r5;
    if (parameter < LENS_PARAMETER_COUNT) {
        MEM_W(RACE_CAMERA_SCENE + SCENE_CAMERA_FIELD_OF_VIEW + parameter * WORD_SIZE, ctx->r4) = (int32_t)ctx->r6;
    }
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
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_update_camera_matrices), ADD32(ctx->r4, RACE_CAMERA_SCENE), 0, 0,
                    ctx->r7);
    ctx->r29 = caller_stack;
}

static float dot_axes(uint8_t* rdram, gpr camera, int32_t axes, int32_t offsets, int32_t component) {
    float sum = aero_guest_load_f32(rdram, camera, RACE_CAMERA_ANCHOR + component);
    for (int32_t i = 0; i < 3; ++i) {
        sum += aero_guest_load_f32(rdram, camera, axes + i * VECTOR_SIZE + component) *
               aero_guest_load_f32(rdram, camera, offsets + i * WORD_SIZE);
    }
    return sum;
}

static void place_on_axes(uint8_t* rdram, gpr camera) {
    for (int32_t i = 0; i < VECTOR_SIZE; i += WORD_SIZE) {
        const float eye = dot_axes(rdram, camera, RACE_CAMERA_EYE_AXES, RACE_CAMERA_EYE_OFFSET, i);
        aero_guest_store_f32(rdram, camera, RACE_CAMERA_EYE + i, eye);
    }
    for (int32_t i = 0; i < VECTOR_SIZE; i += WORD_SIZE) {
        const float target = dot_axes(rdram, camera, RACE_CAMERA_TARGET_AXES, RACE_CAMERA_TARGET_OFFSET, i);
        aero_guest_store_f32(rdram, camera, RACE_CAMERA_TARGET + i, target);
    }
}

void aero_place_camera_on_axes(uint8_t* rdram, recomp_context* ctx) {
    place_on_axes(rdram, ctx->r4);
}

static AeroVector spherical_point(uint8_t* rdram, gpr camera, int32_t offsets) {
    const AeroVector anchor = aero_guest_load_vector(rdram, camera, RACE_CAMERA_ANCHOR);
    const float yaw = radians(aero_guest_load_f32(rdram, camera, offsets + CAMERA_OFFSET_YAW));
    const float pitch = radians(aero_guest_load_f32(rdram, camera, offsets + CAMERA_OFFSET_PITCH));
    const float radius = aero_guest_load_f32(rdram, camera, offsets + CAMERA_OFFSET_RADIUS);
    const float level = radius * aero_cosine(pitch);
    return (AeroVector){
        anchor.x + level * aero_sine(yaw), anchor.y + radius * aero_sine(pitch), anchor.z + level * aero_cosine(yaw),
    };
}

static void place_on_spheres(uint8_t* rdram, gpr camera) {
    aero_guest_store_vector(rdram, camera, RACE_CAMERA_EYE, spherical_point(rdram, camera, RACE_CAMERA_EYE_OFFSET));
    aero_guest_store_vector(rdram, camera, RACE_CAMERA_TARGET, spherical_point(rdram, camera,
                                                                               RACE_CAMERA_TARGET_OFFSET));
}

void aero_place_camera_on_spheres(uint8_t* rdram, recomp_context* ctx) {
    place_on_spheres(rdram, ctx->r4);
}

void aero_circle_car_camera(uint8_t* rdram, recomp_context* ctx) {
    const gpr camera = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    const uint32_t flags = MEM_HU(RACE_CAMERA_FLAGS, camera);
    anchor_to_car(rdram, camera);
    aero_guest_store_vector(rdram, camera, RACE_CAMERA_TARGET_OFFSET, (AeroVector){0.0f, 0.0f, 0.0f});
    aero_guest_store_f32(rdram, camera, RACE_CAMERA_EYE_OFFSET + CAMERA_OFFSET_RADIUS, 4.0f);
    aero_guest_store_f32(rdram, camera, RACE_CAMERA_EYE_OFFSET + CAMERA_OFFSET_PITCH, 25.0f);
    if ((flags & RACE_CAMERA_FLAG_RESTART) != 0) {
        const AeroVector forward = aero_guest_load_vector(rdram, camera_car(rdram, camera), CAR_FORWARD_AXIS);
        MEM_H(RACE_CAMERA_FLAGS, camera) = (int16_t)(flags & ~(uint32_t)RACE_CAMERA_FLAG_RESTART);
        const double heading = aero_direction_angle(forward.x, forward.z);
        const float yaw = (float)(heading * 57.29577951308232) + 180.0f;
        aero_guest_store_f32(rdram, camera, RACE_CAMERA_EYE_OFFSET + CAMERA_OFFSET_YAW, yaw);
        if (!aero_japan) approach_upright(rdram, ctx, camera, 1);
    } else {
        const double yaw = aero_guest_load_f32(rdram, camera, RACE_CAMERA_EYE_OFFSET + CAMERA_OFFSET_YAW);
        aero_guest_store_f32(rdram, camera, RACE_CAMERA_EYE_OFFSET + CAMERA_OFFSET_YAW, (float)(yaw - 0.8));
    }
    place_on_spheres(rdram, camera);
    finish_camera(rdram, ctx, camera);
    ctx->r29 = caller_stack;
}

static void align_with_car(uint8_t* rdram, recomp_context* ctx, gpr camera) {
    approach_car_axis(rdram, ctx, camera, RACE_CAMERA_EYE_AXES, CAR_FORWARD_AXIS, 1);
    approach_car_axis(rdram, ctx, camera, RACE_CAMERA_EYE_AXES + VECTOR_SIZE, CAR_SUPPORT_PLANE, 1);
    approach_car_axis(rdram, ctx, camera, RACE_CAMERA_TARGET_AXES, CAR_FORWARD_AXIS, 1);
    approach_car_axis(rdram, ctx, camera, RACE_CAMERA_TARGET_AXES + VECTOR_SIZE, CAR_SUPPORT_PLANE, 1);
    approach_upright(rdram, ctx, camera, 1);
}

static void start_far_behind_car(uint8_t* rdram, recomp_context* ctx, gpr camera) {
    align_with_car(rdram, ctx, camera);
    const float clearance = aero_guest_load_f32(rdram, camera_car(rdram, camera), CAR_CLEARANCE);
    approach_field(rdram, ctx, camera, RACE_CAMERA_CLEARANCE, clearance, 1);
    aero_guest_store_f32(rdram, camera, RACE_CAMERA_EYE_OFFSET + CAMERA_OFFSET_UP, 31.5f);
    aero_guest_store_f32(rdram, camera, RACE_CAMERA_EYE_OFFSET + CAMERA_OFFSET_FORWARD, -205.5f);
    aero_guest_store_f32(rdram, camera, RACE_CAMERA_TARGET_OFFSET + CAMERA_OFFSET_UP, 1.5f);
    aero_guest_store_f32(rdram, camera, RACE_CAMERA_TARGET_OFFSET + CAMERA_OFFSET_FORWARD, 50.0f);
}

static void close_in_on_car(uint8_t* rdram, recomp_context* ctx, gpr camera) {
    approach_field(rdram, ctx, camera, RACE_CAMERA_EYE_OFFSET + CAMERA_OFFSET_UP, 1.5f, 15);
    approach_field(rdram, ctx, camera, RACE_CAMERA_EYE_OFFSET + CAMERA_OFFSET_FORWARD, -5.5f, 15);
}

void aero_approach_grid_camera(uint8_t* rdram, recomp_context* ctx) {
    enum { FOLLOW_FRAME = 110 };
    const gpr camera = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    const int32_t frame = MEM_W(RACE_CLOCK, RACE_STATE);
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
    enum { COURSE_WITH_HIGH_FLYBY = 1 };
    const int high = MEM_B(SETUP_COURSE, RACE_SETUP) == COURSE_WITH_HIGH_FLYBY;
    const float height = high ? 1.2f : 0.3f;
    const float depth = GLOBAL_F32(FLYBY_DEPTH);
    aero_guest_store_vector(rdram, camera, RACE_CAMERA_EYE, (AeroVector){-139.0f, height, depth});
    aero_guest_store_vector(rdram, camera, RACE_CAMERA_TARGET, (AeroVector){-139.0f, height, depth + 10.0f});
    stand_upright(rdram, camera);
    const float next = (float)((double)depth + 0.6);
    STORE_GLOBAL_F32(FLYBY_DEPTH, 700.0f <= next ? 700.0f : next);
}

void aero_flyby_grid_camera(uint8_t* rdram, recomp_context* ctx) {
    enum { FIRST_APPROACH_FRAME = 179, FOLLOW_FRAME = 280 };
    const gpr camera = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    const uint32_t frame = (uint32_t)MEM_W(RACE_CLOCK, RACE_STATE);
    if (frame == 0) {
        STORE_GLOBAL_F32(FLYBY_DEPTH, 540.0f);
    } else if (frame >= FOLLOW_FRAME || (MEM_HU(RACE_FLAGS, RACE_STATE) & RACE_FLAG_SKIPPED) != 0) {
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
    const int32_t craft = MEM_B(SETUP_CRAFT, RACE_SETUP);
    return craft >= FIRST_LONG_CRAFT && craft <= LAST_LONG_CRAFT;
}

static void settle_behind_car(uint8_t* rdram, recomp_context* ctx, gpr camera) {
    start_following(rdram, camera);
    anchor_to_car(rdram, camera);
    align_with_car(rdram, ctx, camera);
    approach_field(rdram, ctx, camera, RACE_CAMERA_EYE_OFFSET + CAMERA_OFFSET_SIDE, 0.0f, 1);
    const float distance = is_long_craft(rdram) ? -4.688f : -3.488f;
    approach_field(rdram, ctx, camera, RACE_CAMERA_EYE_OFFSET + CAMERA_OFFSET_FORWARD, distance, 1);
    approach_field(rdram, ctx, camera, RACE_CAMERA_EYE_OFFSET + CAMERA_OFFSET_UP, 0.268f, 1);
    approach_field(rdram, ctx, camera, RACE_CAMERA_TARGET_OFFSET + CAMERA_OFFSET_FORWARD, 0.0f, 1);
    approach_field(rdram, ctx, camera, RACE_CAMERA_TARGET_OFFSET + CAMERA_OFFSET_UP, 0.0f, 1);
    place_on_axes(rdram, camera);
}

static void sweep_around_car(uint8_t* rdram, gpr camera, float pitch, float yaw) {
    aero_guest_store_vector(rdram, camera, RACE_CAMERA_EYE_OFFSET, (AeroVector){pitch, yaw, 3.5f});
    aero_guest_store_vector(rdram, camera, RACE_CAMERA_TARGET_OFFSET, (AeroVector){0.0f, 0.0f, 0.0f});
    stand_upright(rdram, camera);
    anchor_to_car(rdram, camera);
    if (is_long_craft(rdram)) {
        const double depth = aero_guest_load_f32(rdram, camera, RACE_CAMERA_ANCHOR + VECTOR_Z);
        aero_guest_store_f32(rdram, camera, RACE_CAMERA_ANCHOR + VECTOR_Z, (float)(depth + 0.6));
    }
    place_on_spheres(rdram, camera);
}

static void lower_value(uint8_t* rdram, gpr value, double step, float lowest) {
    const float next = (float)((double)POINTEE_F32(value) - step);
    STORE_POINTEE_F32(value, next <= lowest ? lowest : next);
}

void aero_inspect_car_camera(uint8_t* rdram, recomp_context* ctx) {
    enum { SWEEP_FRAME = 76, FOLLOW_FRAME = 151 };
    const gpr camera = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    const uint32_t frame = (uint32_t)MEM_W(RACE_CLOCK, RACE_STATE);
    if (frame == 0) {
        STORE_GLOBAL_F32(SWEEP_PITCH, 50.0f);
        STORE_GLOBAL_F32(SWEEP_YAW, 0.0f);
    } else if (frame >= FOLLOW_FRAME || (MEM_HU(RACE_FLAGS, RACE_STATE) & RACE_FLAG_SKIPPED) != 0) {
        settle_behind_car(rdram, ctx, camera);
    } else {
        const float pitch = GLOBAL_F32(SWEEP_PITCH);
        float yaw = 90.0f;
        if (frame >= SWEEP_FRAME) {
            yaw += GLOBAL_F32(SWEEP_YAW);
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
    approach_car_axis(rdram, ctx, camera, RACE_CAMERA_UP, CAR_BODY_UP_AXIS, 5);
    const AeroVector up = aero_guest_load_vector(rdram, camera, RACE_CAMERA_UP);
    if (sqrtf(up.x * up.x + up.y * up.y + up.z * up.z) == 0.0f) {
        copy_words(rdram, ADD32(camera, RACE_CAMERA_UP), ADD32(camera_car(rdram, camera), CAR_BODY_UP_AXIS));
    }
}

void aero_ride_car_camera(uint8_t* rdram, recomp_context* ctx) {
    const gpr camera = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x28);
    anchor_to_car(rdram, camera);
    approach_car_axis(rdram, ctx, camera, RACE_CAMERA_EYE_AXES, CAR_BODY_FORWARD_AXIS, 1);
    approach_car_axis(rdram, ctx, camera, RACE_CAMERA_EYE_AXES + VECTOR_SIZE, CAR_BODY_UP_AXIS, 1);
    approach_car_axis(rdram, ctx, camera, RACE_CAMERA_TARGET_AXES, CAR_BODY_FORWARD_AXIS, 3);
    approach_car_axis(rdram, ctx, camera, RACE_CAMERA_TARGET_AXES + VECTOR_SIZE, CAR_BODY_UP_AXIS, 1);
    lean_with_car(rdram, ctx, camera);
    approach_field(rdram, ctx, camera, RACE_CAMERA_EYE_OFFSET + CAMERA_OFFSET_FORWARD, 0.0f, 5);
    approach_field(rdram, ctx, camera, RACE_CAMERA_EYE_OFFSET + CAMERA_OFFSET_UP, 0.0f, 5);
    approach_field(rdram, ctx, camera, RACE_CAMERA_TARGET_OFFSET + CAMERA_OFFSET_FORWARD, 1.0f, 5);
    const float height = MEM_H(CAR_FLAGS_2, camera_car(rdram, camera)) < 0 ? 0.1f : -0.176f;
    approach_field(rdram, ctx, camera, RACE_CAMERA_TARGET_OFFSET + CAMERA_OFFSET_UP, height, 5);
    place_on_axes(rdram, camera);
    finish_driving_camera(rdram, ctx, camera);
    ctx->r29 = caller_stack;
}

static void follow_car(uint8_t* rdram, recomp_context* ctx, gpr camera, double normal_scale, double boost_scale) {
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    anchor_to_car(rdram, camera);
    approach_car_axis(rdram, ctx, camera, RACE_CAMERA_EYE_AXES + VECTOR_SIZE, CAR_SUPPORT_PLANE, 30);
    approach_car_axis(rdram, ctx, camera, RACE_CAMERA_EYE_AXES, CAR_FORWARD_AXIS, 5);
    approach_car_axis(rdram, ctx, camera, RACE_CAMERA_TARGET_AXES + VECTOR_SIZE, CAR_SUPPORT_PLANE, 30);
    approach_car_axis(rdram, ctx, camera, RACE_CAMERA_TARGET_AXES, CAR_FORWARD_AXIS, 1);
    const float eye_up = GLOBAL_F32(FOLLOW_EYE_UP) + aero_camera_chase_rise(rdram);
    approach_field(rdram, ctx, camera, RACE_CAMERA_EYE_OFFSET + CAMERA_OFFSET_UP, eye_up, 5);
    const int boosting = MEM_BU(CAR_BOOST_TIMER, camera_car(rdram, camera)) != 0;
    const double distance = GLOBAL_F32(FOLLOW_EYE_FORWARD) * aero_camera_chase_scale(rdram);
    const float eye_forward = (float)(distance * (boosting ? boost_scale : normal_scale));
    approach_field(rdram, ctx, camera, RACE_CAMERA_EYE_OFFSET + CAMERA_OFFSET_FORWARD, eye_forward, 5);
    const float target_up = GLOBAL_F32(FOLLOW_TARGET_UP);
    approach_field(rdram, ctx, camera, RACE_CAMERA_TARGET_OFFSET + CAMERA_OFFSET_UP, target_up, 5);
    const float target_forward = GLOBAL_F32(FOLLOW_TARGET_FORWARD);
    approach_field(rdram, ctx, camera, RACE_CAMERA_TARGET_OFFSET + CAMERA_OFFSET_FORWARD, target_forward, 5);
    approach_upright(rdram, ctx, camera, 10);
    place_on_axes(rdram, camera);
    finish_driving_camera(rdram, ctx, camera);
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
    return (uint32_t)aero_guest_result(rdram, ctx, AERO_ENTRY(aero_pad_held), DEBUG_PAD, 0, 0, ctx->r7);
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
    const double turn = debug_stick(rdram, ctx, AERO_ENTRY(aero_pad_stick_x));
    const double yaw = aero_guest_load_f32(rdram, orbit, ORBIT_YAW);
    aero_guest_store_f32(rdram, orbit, ORBIT_YAW, (float)(yaw - turn));
    const double climb = debug_stick(rdram, ctx, AERO_ENTRY(aero_pad_stick_y));
    const double pitch = aero_guest_load_f32(rdram, orbit, ORBIT_PITCH);
    aero_guest_store_f32(rdram, orbit, ORBIT_PITCH, (float)(pitch + climb));
}

static void place_on_orbit(uint8_t* rdram, gpr camera, int32_t point, gpr orbit) {
    const AeroVector anchor = aero_guest_load_vector(rdram, camera, RACE_CAMERA_ANCHOR);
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
    place_on_orbit(rdram, camera, RACE_CAMERA_EYE, ORBIT_EYE);
    place_on_orbit(rdram, camera, RACE_CAMERA_TARGET, ORBIT_TARGET);
    finish_camera(rdram, ctx, camera);
    ctx->r29 = caller_stack;
}

static void place_free_camera(uint8_t* rdram, gpr camera) {
    if (GLOBAL_W(FREE_CAMERA_READY) != 0) return;
    AeroVector position = aero_guest_load_vector(rdram, camera_car(rdram, camera), CAR_POSITION);
    position.y += 5.0f;
    position.z += 5.0f;
    aero_store_vector(rdram, FREE_CAMERA_POSITION, position);
    GLOBAL_W(FREE_CAMERA_READY) = 1;
}

static void move_free_camera(uint8_t* rdram, uint32_t held) {
    AeroVector position = aero_load_vector(rdram, FREE_CAMERA_POSITION);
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
    aero_store_vector(rdram, FREE_CAMERA_POSITION, position);
}

void aero_debug_free_camera(uint8_t* rdram, recomp_context* ctx) {
    const gpr camera = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, 0x20);
    place_free_camera(rdram, camera);
    move_free_camera(rdram, debug_buttons(rdram, ctx));
    anchor_to_car(rdram, camera);
    copy_words(rdram, ADD32(camera, RACE_CAMERA_TARGET), ADD32(camera, RACE_CAMERA_ANCHOR));
    stand_upright(rdram, camera);
    copy_words(rdram, ADD32(camera, RACE_CAMERA_EYE), FREE_CAMERA_POSITION);
    finish_camera(rdram, ctx, camera);
    ctx->r29 = caller_stack;
}

void aero_set_follow_offsets(uint8_t* rdram, recomp_context* ctx) {
    STORE_GLOBAL_F32(FOLLOW_EYE_UP, ctx->f12.fl);
    STORE_GLOBAL_F32(FOLLOW_EYE_FORWARD, ctx->f14.fl);
    GLOBAL_W(FOLLOW_TARGET_UP) = (int32_t)ctx->r6;
    GLOBAL_W(FOLLOW_TARGET_FORWARD) = (int32_t)ctx->r7;
}

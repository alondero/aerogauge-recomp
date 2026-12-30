#include "aero_car_state.h"

enum {
    CAMERA_FRAME = 0x20,

    ORBIT_SIZE = 0x08,
    ORBIT_YAW = 0x00,
    ORBIT_LIFT = 0x04,

    TRACK_COUNT = 6,
    TRACKSIDE_SPOTS = 3,
};

typedef enum { ORBIT_PLAYER_1, ORBIT_PLAYER_2, ORBIT_SINGLE } OrbitSlot;

typedef struct {
    int32_t waypoint_limit;
    AeroVector eye;
} TracksideSpot;

static void copy_words(uint8_t* rdram, gpr to, int32_t to_offset, gpr from, int32_t from_offset) {
    for (int32_t i = 0; i < VECTOR_SIZE; i += WORD_SIZE) MEM_W(to_offset + i, to) = MEM_W(from_offset + i, from);
}

static void look_at_car(uint8_t* rdram, gpr camera) {
    copy_words(rdram, camera, RACE_CAMERA_TARGET, camera, RACE_CAMERA_ANCHOR);
}

void aero_look_at_car(uint8_t* rdram, recomp_context* ctx) {
    look_at_car(rdram, ctx->r4);
}

static void publish_scaled(uint8_t* rdram, gpr camera, int32_t to, int32_t from) {
    for (int32_t i = 0; i < VECTOR_SIZE; i += WORD_SIZE) {
        aero_guest_store_f32(rdram, camera, to + i, (float)((double)aero_guest_load_f32(rdram, camera,
                                                                                        from + i) * 5.0));
    }
}

static void publish_camera(uint8_t* rdram, recomp_context* ctx, gpr camera) {
    publish_scaled(rdram, camera, RACE_CAMERA_SCENE + SCENE_CAMERA_EYE, RACE_CAMERA_EYE);
    publish_scaled(rdram, camera, RACE_CAMERA_SCENE + SCENE_CAMERA_TARGET, RACE_CAMERA_TARGET);
    copy_words(rdram, camera, RACE_CAMERA_SCENE + SCENE_CAMERA_UP, camera, RACE_CAMERA_UP);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_update_camera_matrices), ADD32(camera, RACE_CAMERA_SCENE), 0, 0,
                    ctx->r7);
}

void aero_publish_view_camera(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, CAMERA_FRAME);
    publish_camera(rdram, ctx, ctx->r4);
    ctx->r29 = caller_stack;
}

static void publish_view(uint8_t* rdram, recomp_context* ctx, gpr camera) {
    publish_camera(rdram, ctx, camera);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_update_camera_course), camera, 0, 0, ctx->r7);
}

static int take_restart(uint8_t* rdram, gpr camera) {
    if (MEM_HU(RACE_CAMERA_FLAGS, camera) == 0) return 0;
    MEM_H(RACE_CAMERA_FLAGS, camera) = 0;
    return 1;
}

static gpr orbit_state(uint8_t* rdram, gpr camera, OrbitSlot slot) {
    const gpr orbit = ADD32(ORBITS, slot * ORBIT_SIZE);
    if (take_restart(rdram, camera)) {
        aero_guest_store_f32(rdram, orbit, ORBIT_YAW, 0.0f);
        aero_guest_store_f32(rdram, orbit, ORBIT_LIFT, 0.0f);
    }
    return orbit;
}

static void follow_car(uint8_t* rdram, gpr camera) {
    copy_words(rdram, camera, RACE_CAMERA_ANCHOR, MEM_W(RACE_CAMERA_CAR, camera), CAR_POSITION);
}

static void orbit_car(uint8_t* rdram, recomp_context* ctx, gpr camera, gpr orbit) {
    const float yaw = aero_guest_load_f32(rdram, orbit, ORBIT_YAW);
    const float lift = aero_guest_load_f32(rdram, orbit, ORBIT_LIFT);
    aero_guest_store_f32(rdram, camera, RACE_CAMERA_EYE_OFFSET + CAMERA_OFFSET_YAW, yaw);
    aero_guest_store_f32(rdram, camera, RACE_CAMERA_EYE_OFFSET + CAMERA_OFFSET_PITCH, 50.0f - lift);
    aero_guest_store_f32(rdram, camera, RACE_CAMERA_EYE_OFFSET + CAMERA_OFFSET_RADIUS, 3.5f);
    aero_guest_store_vector(rdram, camera, RACE_CAMERA_TARGET_OFFSET, (AeroVector){0.0f, 0.0f, 0.0f});

    const float next_yaw = (float)((double)yaw - 2.0);
    const float next_lift = (float)((double)lift + 0.3);
    aero_guest_store_f32(rdram, orbit, ORBIT_YAW, next_yaw <= 0.0f ? 360.0f : next_yaw);
    aero_guest_store_f32(rdram, orbit, ORBIT_LIFT, next_lift <= 0.0f ? 0.0f : next_lift);

    aero_guest_store_vector(rdram, camera, RACE_CAMERA_UP, (AeroVector){0.0f, 1.0f, 0.0f});
    follow_car(rdram, camera);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_place_camera_on_spheres), camera, 0, 0, ctx->r7);
    publish_view(rdram, ctx, camera);
}

static void versus_finish_camera(uint8_t* rdram, recomp_context* ctx, int32_t player) {
    const gpr camera = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, CAMERA_FRAME);
    const gpr orbit = orbit_state(rdram, camera, player == 0 ? ORBIT_PLAYER_1 : ORBIT_PLAYER_2);
    if (MEM_BU(RACE_RACERS + RACER_RANK + player * RACER_SIZE, RACE_STATE) == 1) {
        orbit_car(rdram, ctx, camera, orbit);
    } else {
        follow_car(rdram, camera);
        look_at_car(rdram, camera);
        publish_view(rdram, ctx, camera);
    }
    ctx->r29 = caller_stack;
}

void aero_player1_finish_camera(uint8_t* rdram, recomp_context* ctx) { versus_finish_camera(rdram, ctx, 0); }
void aero_player2_finish_camera(uint8_t* rdram, recomp_context* ctx) { versus_finish_camera(rdram, ctx, 1); }

static void orbiting_finish_camera(uint8_t* rdram, recomp_context* ctx, gpr camera) {
    orbit_car(rdram, ctx, camera, orbit_state(rdram, camera, ORBIT_SINGLE));
}

void aero_orbiting_finish_camera(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, CAMERA_FRAME);
    orbiting_finish_camera(rdram, ctx, ctx->r4);
    ctx->r29 = caller_stack;
}

static const TracksideSpot k_trackside[TRACK_COUNT][TRACKSIDE_SPOTS] = {
    {{8, {-151.4f, 10.0f, 439.4f}}, {17, {-346.0f, 10.0f, 319.8f}}, {INT32_MAX, {-535.2f, 32.0f, 331.2f}}},
    {{7, {-152.5f, 11.28f, 445.3f}}, {11, {-301.5f, 0.88f, 331.3f}}, {INT32_MAX, {-363.166f, 7.72f, 206.48f}}},
    {{11, {-91.2f, 10.0f, 405.4f}}, {17, {30.8f, 20.0f, 302.0f}}, {INT32_MAX, {190.2f, 6.0f, 170.4f}}},
    {{5, {-137.4f, 16.0f, 437.6f}}, {7, {-135.0f, 18.0f, 231.8f}}, {INT32_MAX, {-77.0f, -12.0f, 104.8f}}},
    {{11, {-91.2f, 10.0f, 405.4f}}, {17, {30.8f, 20.0f, 302.0f}}, {INT32_MAX, {190.2f, 6.0f, 170.4f}}},
    {{5, {-144.4f, 16.0f, 399.8f}}, {106, {-40.4f, 20.0f, 272.6f}}, {INT32_MAX, {240.6f, 22.0f, 220.0f}}},
};

static void trackside_finish_camera(uint8_t* rdram, recomp_context* ctx, gpr camera) {
    if (take_restart(rdram, camera)) {
        aero_guest_store_f32(rdram, UNREAD_TRACKSIDE_ORBIT, ORBIT_YAW, 0.0f);
        aero_guest_store_f32(rdram, UNREAD_TRACKSIDE_ORBIT, ORBIT_LIFT, 0.0f);
        STORE_GLOBAL_F32(UNREAD_TRACKSIDE_VALUE, 5.0f);
    }
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_approach_vector_in_steps), ADD32(camera, RACE_CAMERA_UP), UPRIGHT, 1,
                    camera);
    copy_words(rdram, camera, RACE_CAMERA_TARGET, MEM_W(RACE_CAMERA_CAR, camera), CAR_POSITION);
    const int32_t track = MEM_B(SETUP_COURSE, RACE_SETUP);
    if (track >= 0 && track < TRACK_COUNT) {
        const TracksideSpot* spot = k_trackside[track];
        while (MEM_HU(CAR_WAYPOINT, CARS) >= spot->waypoint_limit) ++spot;
        aero_guest_store_vector(rdram, camera, RACE_CAMERA_EYE, spot->eye);
    }
    publish_view(rdram, ctx, camera);
}

void aero_trackside_finish_camera(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, CAMERA_FRAME);
    trackside_finish_camera(rdram, ctx, ctx->r4);
    ctx->r29 = caller_stack;
}

void aero_finish_camera(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, CAMERA_FRAME);
    if (MEM_BU(CAR_RANK, CARS) == 1) trackside_finish_camera(rdram, ctx, ctx->r4);
    else orbiting_finish_camera(rdram, ctx, ctx->r4);
    ctx->r29 = caller_stack;
}

void aero_ignore_finish_camera_argument(uint8_t* rdram, recomp_context* ctx) { (void)rdram; (void)ctx; }
void aero_finish_camera_hook(uint8_t* rdram, recomp_context* ctx) { (void)rdram; (void)ctx; }

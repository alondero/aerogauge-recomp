#include "aero_guest_math.h"

#define ORBITS          AERO_GUEST(0x8013F7C0u, 0x8013C8B0u)
#define TRACKSIDE_STATE AERO_GUEST(0x8013F7D8u, 0x8013C8C8u)
#define TRACKSIDE_SPEED AERO_GUEST(0x80082110u, 0x80081EA0u)
#define UPRIGHT         AERO_GUEST(0x80095400u, 0x80092EE0u)
#define RACE_STATE      AERO_GUEST(0x8013FC88u, 0x8013CD08u)
#define COURSE_TRACK    AERO_GUEST(0x8013FF9Bu, 0x8013D01Bu)
#define CARS            AERO_GUEST(0x8013FFB0u, 0x8013D030u)

#define PLACE_ORBITING_EYE      AERO_ADDR(0x80008ED0u, 0x80009424u)
#define UPDATE_CAMERA_MATRICES  AERO_ADDR(0x80020748u, 0x800210C4u)
#define UPDATE_CAMERA_COURSE    AERO_ADDR(0x8000631Cu, 0x80006604u)
#define APPROACH_VECTOR         AERO_ADDR(0x800253C0u, 0x80026000u)

enum {
    CAMERA_FRAME = 0x20,

    VIEW_CAR = 0x04,
    VIEW_RESTART = 0x14,
    VIEW_TARGET_ORBIT = 0x18,
    VIEW_EYE_LIFT = 0x24,
    VIEW_EYE_YAW = 0x28,
    VIEW_EYE_RADIUS = 0x2C,
    VIEW_CAR_POSITION = 0x34,
    VIEW_EYE = 0x88,
    VIEW_TARGET = 0x94,
    VIEW_UP = 0xA0,
    VIEW_CAMERA = 0xAC,
    VIEW_CAMERA_EYE = 0xC4,
    VIEW_CAMERA_TARGET = 0xD0,
    VIEW_CAMERA_UP = 0xDC,

    CAR_RANK = 0x08,
    CAR_WAYPOINT = 0x42,
    CAR_POSITION = 0x98,

    RACER_SIZE = 0x54,
    RACER_RANK = 0x58,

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
    for (int32_t i = 0; i < 12; i += 4) MEM_W(to_offset + i, to) = MEM_W(from_offset + i, from);
}

static void look_at_car(uint8_t* rdram, gpr view) {
    copy_words(rdram, view, VIEW_TARGET, view, VIEW_CAR_POSITION);
}

void aero_look_at_car(uint8_t* rdram, recomp_context* ctx) {
    look_at_car(rdram, ctx->r4);
}

static void publish_scaled(uint8_t* rdram, gpr view, int32_t to, int32_t from) {
    for (int32_t i = 0; i < 12; i += 4) {
        aero_guest_store_f32(rdram, view, to + i, (float)((double)aero_guest_load_f32(rdram, view, from + i) * 5.0));
    }
}

static void publish_camera(uint8_t* rdram, recomp_context* ctx, gpr view) {
    publish_scaled(rdram, view, VIEW_CAMERA_EYE, VIEW_EYE);
    publish_scaled(rdram, view, VIEW_CAMERA_TARGET, VIEW_TARGET);
    copy_words(rdram, view, VIEW_CAMERA_UP, view, VIEW_UP);
    aero_guest_call(rdram, ctx, UPDATE_CAMERA_MATRICES, ADD32(view, VIEW_CAMERA), 0, 0, ctx->r7);
}

void aero_publish_view_camera(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, CAMERA_FRAME);
    publish_camera(rdram, ctx, ctx->r4);
    ctx->r29 = caller_stack;
}

static void publish_view(uint8_t* rdram, recomp_context* ctx, gpr view) {
    publish_camera(rdram, ctx, view);
    aero_guest_call(rdram, ctx, UPDATE_CAMERA_COURSE, view, 0, 0, ctx->r7);
}

static int take_restart(uint8_t* rdram, gpr view) {
    if (MEM_HU(VIEW_RESTART, view) == 0) return 0;
    MEM_H(VIEW_RESTART, view) = 0;
    return 1;
}

static gpr orbit_state(uint8_t* rdram, gpr view, OrbitSlot slot) {
    const gpr orbit = ADD32(ORBITS, slot * ORBIT_SIZE);
    if (take_restart(rdram, view)) {
        aero_guest_store_f32(rdram, orbit, ORBIT_YAW, 0.0f);
        aero_guest_store_f32(rdram, orbit, ORBIT_LIFT, 0.0f);
    }
    return orbit;
}

static void follow_car(uint8_t* rdram, gpr view) {
    copy_words(rdram, view, VIEW_CAR_POSITION, MEM_W(VIEW_CAR, view), CAR_POSITION);
}

static void orbit_car(uint8_t* rdram, recomp_context* ctx, gpr view, gpr orbit) {
    const float yaw = aero_guest_load_f32(rdram, orbit, ORBIT_YAW);
    const float lift = aero_guest_load_f32(rdram, orbit, ORBIT_LIFT);
    aero_guest_store_f32(rdram, view, VIEW_EYE_YAW, yaw);
    aero_guest_store_f32(rdram, view, VIEW_EYE_LIFT, 50.0f - lift);
    aero_guest_store_f32(rdram, view, VIEW_EYE_RADIUS, 3.5f);
    aero_guest_store_vector(rdram, view, VIEW_TARGET_ORBIT, (AeroVector){0.0f, 0.0f, 0.0f});

    const float next_yaw = (float)((double)yaw - 2.0);
    const float next_lift = (float)((double)lift + 0.3);
    aero_guest_store_f32(rdram, orbit, ORBIT_YAW, next_yaw <= 0.0f ? 360.0f : next_yaw);
    aero_guest_store_f32(rdram, orbit, ORBIT_LIFT, next_lift <= 0.0f ? 0.0f : next_lift);

    aero_guest_store_vector(rdram, view, VIEW_UP, (AeroVector){0.0f, 1.0f, 0.0f});
    follow_car(rdram, view);
    aero_guest_call(rdram, ctx, PLACE_ORBITING_EYE, view, 0, 0, ctx->r7);
    publish_view(rdram, ctx, view);
}

static void versus_finish_camera(uint8_t* rdram, recomp_context* ctx, int32_t player) {
    const gpr view = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, CAMERA_FRAME);
    const gpr orbit = orbit_state(rdram, view, player == 0 ? ORBIT_PLAYER_1 : ORBIT_PLAYER_2);
    if (MEM_BU(RACER_RANK + player * RACER_SIZE, RACE_STATE) == 1) {
        orbit_car(rdram, ctx, view, orbit);
    } else {
        follow_car(rdram, view);
        look_at_car(rdram, view);
        publish_view(rdram, ctx, view);
    }
    ctx->r29 = caller_stack;
}

void aero_player1_finish_camera(uint8_t* rdram, recomp_context* ctx) { versus_finish_camera(rdram, ctx, 0); }
void aero_player2_finish_camera(uint8_t* rdram, recomp_context* ctx) { versus_finish_camera(rdram, ctx, 1); }

static void orbiting_finish_camera(uint8_t* rdram, recomp_context* ctx, gpr view) {
    orbit_car(rdram, ctx, view, orbit_state(rdram, view, ORBIT_SINGLE));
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

static void trackside_finish_camera(uint8_t* rdram, recomp_context* ctx, gpr view) {
    if (take_restart(rdram, view)) {
        aero_guest_store_f32(rdram, TRACKSIDE_STATE, 0, 0.0f);
        aero_guest_store_f32(rdram, TRACKSIDE_STATE, 4, 0.0f);
        aero_guest_store_f32(rdram, TRACKSIDE_SPEED, 0, 5.0f);
    }
    aero_guest_call(rdram, ctx, APPROACH_VECTOR, ADD32(view, VIEW_UP), UPRIGHT, 1, view);
    copy_words(rdram, view, VIEW_TARGET, MEM_W(VIEW_CAR, view), CAR_POSITION);
    const int32_t track = MEM_B(0, COURSE_TRACK);
    if (track >= 0 && track < TRACK_COUNT) {
        const TracksideSpot* spot = k_trackside[track];
        while (MEM_HU(CAR_WAYPOINT, CARS) >= spot->waypoint_limit) ++spot;
        aero_guest_store_vector(rdram, view, VIEW_EYE, spot->eye);
    }
    publish_view(rdram, ctx, view);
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

#include "aero_guest_math.h"

#define RACE_COUNTDOWN  AERO_GUEST(0x8013FF38u, 0x8013CFB8u)
#define RACE_TRACK      AERO_GUEST(0x8013FF9Bu, 0x8013D01Bu)
#define PLAYER_CAMERAS  AERO_GUEST(0x8013FC80u, 0x8013CD00u)
#define CARS            AERO_GUEST(0x8013FFB0u, 0x8013D030u)
#define CAR_STRIDE      AERO_BRANCH(0x20A0, 0x2094)
#define WAYPOINT_LINES  AERO_GUEST(0x8008B1C0u, 0x8008AD70u)
#define RACING_LINES    AERO_GUEST(0x8008B1D8u, 0x8008AD88u)
#define COURSE_STARTS   AERO_GUEST(0x8008FA08u, 0x8008D968u)
#define CAR_BODY_FLAGS    AERO_BRANCH(0x49C, 0x490)
#define CAR_BODY_MATERIAL AERO_BRANCH(0x49E, 0x492)
#define CAR_BODY_COLOR    AERO_BRANCH(0x4CC, 0x4C0)

enum {
    CAR_COUNT = 8,

    CAR_STATUS = 0x00,
    CAR_ZONE_FLAGS = 0x01,
    CAR_CONTROL_MODE = 0x02,
    CAR_SLOT_BYTE = 0x08,
    CAR_SETTINGS = 0x20,
    CAR_WAYPOINT = 0x42,
    CAR_LINE_TARGET = 0x4C,
    CAR_TIMER = 0x50,
    CAR_BOOST_TIMER = 0x55,
    CAR_ACCELERATING = 0x57,
    CAR_BRAKE_FRAMES = 0x58,
    CAR_DRIFT_FRAMES = 0x59,
    CAR_STEER = 0x5C,
    CAR_PITCH = 0x60,
    CAR_BOOST_RATE = 0x68,
    CAR_SPEED = 0x7C,
    CAR_POSITION = 0x98,
    CAR_VELOCITY = 0xA4,
    CAR_THRUST = 0xC8,
    CAR_FIELD_D0 = 0xD0,
    CAR_FIELD_D8 = 0xD8,
    CAR_TILT_DC = 0xDC,
    CAR_TILT_E0 = 0xE0,
    CAR_HEADING_ERROR = 0x1DC,
    CAR_LINE_OFFSET = 0x260,
    CAR_LINE_HEIGHT = 0x264,

    STATUS_RESPAWN = 0x80,
    ZONE_APPLIES_LINE = 0x40,

    CONTROL_COUNTDOWN = 0,
    CONTROL_RACE = 1,
    CONTROL_RESPAWN = 2,
    CONTROL_VANISH = 3,

    LINE_SIZE = 6,
    LINE_FLAGS = 0,
    LINE_OFFSET = 1,
    LINE_OFFSET_RANGE = 2,
    LINE_HEIGHT = 3,
    LINE_HEIGHT_RANGE = 4,
    LINE_VALUE = 5,

    LINE_SLOW = 0x01,
    LINE_BOOST = 0x02,
    LINE_TURN = 0x04,
    LINE_SCALE_STEER = 0x08,

    NODE_DRAWN = 0x01,
    NODE_CUSTOM_COLOR = 0x10,
};

typedef void DriveFunction(uint8_t* rdram, recomp_context* ctx, gpr car);

static float load(uint8_t* rdram, gpr base, int32_t offset) {
    return aero_guest_load_f32(rdram, base, offset);
}

static void store(uint8_t* rdram, gpr base, int32_t offset, float value) {
    aero_guest_store_f32(rdram, base, offset, value);
}

static float line_value(uint8_t* rdram, gpr line, int32_t field) {
    return (float)MEM_B(field, line);
}

static gpr racing_line(uint8_t* rdram, gpr car) {
    const int32_t track = MEM_B(0, RACE_TRACK) * 4;
    const uint32_t index = MEM_BU(MEM_HU(CAR_WAYPOINT, car), MEM_W(track, WAYPOINT_LINES));
    return ADD32(MEM_W(track, RACING_LINES), index * LINE_SIZE);
}

static float clamp(float value, float limit) {
    if (limit < value) return limit;
    return value < -limit ? -limit : value;
}

static float magnitude(float value) {
    return 0.0f <= value ? value : -value;
}

static float steer_to_line(float offset, float range, float heading_error, float speed) {
    const float full_turn = 30.0f;
    const float full_offset = 10.0f;
    const float full_steer = 20.0f;
    const float distance = magnitude(offset);
    float approach = 0.0f;
    if (0.0f < distance) {
        const float ratio = (full_offset < distance ? full_offset : distance) / full_offset;
        approach = ratio * ratio;
    }
    const float correction = (83.33333333333333 < (double)speed ? 30.0f : 45.0f) * approach;
    float turn = heading_error;
    if (range < offset) turn -= correction;
    else if (offset < -range) turn += correction;
    turn = clamp(turn, full_turn) / full_turn;
    return clamp(-(full_steer * (turn * magnitude(turn))), full_steer);
}

void aero_steer_to_line(uint8_t* rdram, recomp_context* ctx) {
    ctx->f0.fl = steer_to_line(aero_word_to_float(ctx->r5), aero_word_to_float(ctx->r6), aero_word_to_float(ctx->r7),
                               load(rdram, ctx->r29, 0x10));
}

static float correct_outside(float value, float center, float range, float minimum) {
    const float above = value - (center + range);
    if (0.0f < above) return minimum + above;
    const float below = value - (center - range);
    return below < 0.0f ? -(minimum - below) : 0.0f;
}

static void apply_line_flags(uint8_t* rdram, gpr car, gpr line) {
    enum { DEFAULT_BOOST_FRAMES = 10 };
    if ((MEM_BU(LINE_FLAGS, line) & LINE_SLOW) != 0) {
        store(rdram, car, CAR_FIELD_D0, 0.1f);
        store(rdram, car, CAR_BOOST_RATE, 0.0f);
    }
    if ((MEM_BU(LINE_FLAGS, line) & LINE_BOOST) != 0) {
        const int32_t frames = MEM_B(LINE_VALUE, line);
        MEM_B(CAR_BOOST_TIMER, car) = (int8_t)(frames > 0 ? frames : DEFAULT_BOOST_FRAMES);
    }
}

void aero_apply_racing_line_flags(uint8_t* rdram, recomp_context* ctx) {
    apply_line_flags(rdram, ctx->r4, ctx->r5);
}

static void apply_zone_line(uint8_t* rdram, gpr car, gpr line) {
    if ((MEM_BU(CAR_ZONE_FLAGS, car) & ZONE_APPLIES_LINE) != 0) apply_line_flags(rdram, car, line);
}

static float avoid_car_ahead(uint8_t* rdram, gpr car, float target) {
    const float clearance = 5.0f;
    for (int32_t i = 0; i < CAR_COUNT; ++i) {
        const gpr other = ADD32(CARS, i * CAR_STRIDE);
        if (MEM_HU(CAR_WAYPOINT, car) != MEM_HU(CAR_WAYPOINT, other)) continue;
        if (MEM_BU(CAR_SLOT_BYTE, other) - MEM_BU(CAR_SLOT_BYTE, car) != -1) continue;
        const int lower_offset = load(rdram, car, CAR_LINE_OFFSET) < load(rdram, other, CAR_LINE_OFFSET);
        return lower_offset ? target - clearance : target + clearance;
    }
    return target;
}

static void drive_racing_line(uint8_t* rdram, gpr car) {
    const gpr line = racing_line(rdram, car);
    MEM_B(CAR_ACCELERATING, car) = 1;
    MEM_B(CAR_BRAKE_FRAMES, car) = 0;
    store(rdram, car, CAR_BOOST_RATE, 0.0f);

    const float target = avoid_car_ahead(rdram, car, line_value(rdram, line, LINE_OFFSET));
    const float offset = load(rdram, car, CAR_LINE_OFFSET) - target;
    float heading_error = load(rdram, car, CAR_HEADING_ERROR);
    if ((MEM_BU(LINE_FLAGS, line) & LINE_TURN) != 0) heading_error += line_value(rdram, line, LINE_VALUE);
    float steer = steer_to_line(offset, line_value(rdram, line, LINE_OFFSET_RANGE), heading_error,
                                load(rdram, car, CAR_SPEED));
    if ((MEM_BU(LINE_FLAGS, line) & LINE_SCALE_STEER) != 0) {
        const float tenths = line_value(rdram, line, LINE_VALUE);
        steer = (float)((double)steer * (tenths == 0.0f ? 1.5 : (double)tenths / 10.0));
    }
    store(rdram, car, CAR_STEER, steer);
    store(rdram, car, CAR_LINE_TARGET, offset);
    store(rdram, car, CAR_PITCH,
          correct_outside(load(rdram, car, CAR_LINE_HEIGHT), line_value(rdram, line, LINE_HEIGHT),
                          line_value(rdram, line, LINE_HEIGHT_RANGE), 10.0f));
    apply_zone_line(rdram, car, line);
}

void aero_drive_racing_line(uint8_t* rdram, recomp_context* ctx) {
    drive_racing_line(rdram, ctx->r4);
}

static void drive_simple_line(uint8_t* rdram, gpr car) {
    const gpr line = racing_line(rdram, car);
    MEM_B(CAR_ACCELERATING, car) = 1;
    MEM_B(CAR_DRIFT_FRAMES, car) = 0;
    store(rdram, car, CAR_BOOST_RATE, 0.5f);
    store(rdram, car, CAR_STEER,
          correct_outside(load(rdram, car, CAR_LINE_OFFSET), line_value(rdram, line, LINE_OFFSET),
                          line_value(rdram, line, LINE_OFFSET_RANGE), 5.0f));
    store(rdram, car, CAR_PITCH,
          correct_outside(load(rdram, car, CAR_LINE_HEIGHT), line_value(rdram, line, LINE_HEIGHT),
                          line_value(rdram, line, LINE_HEIGHT_RANGE), 10.0f));
    apply_zone_line(rdram, car, line);
}

void aero_drive_simple_line(uint8_t* rdram, recomp_context* ctx) {
    drive_simple_line(rdram, ctx->r4);
}

static void wait_for_start(uint8_t* rdram, gpr car) {
    enum { FRAMES_PER_SLOT = 30, SLOTS_PER_STEP = 8 };
    const float launch_tilt = 1.3f;
    const float raised_tilt = 0.15f;
    const int32_t countdown = MEM_W(0, RACE_COUNTDOWN);
    if (countdown == 0) {
        MEM_W(CAR_TIMER, car) = 0;
        store(rdram, car, CAR_TILT_DC, 0.55f);
    } else if (countdown == 1) {
        if (load(rdram, car, CAR_TILT_DC) < launch_tilt) {
            const int32_t delay = MEM_BU(CAR_SLOT_BYTE, car) * FRAMES_PER_SLOT / SLOTS_PER_STEP;
            const int32_t timer = MEM_W(CAR_TIMER, car);
            if (timer == delay) {
                store(rdram, car, CAR_TILT_DC, launch_tilt);
                store(rdram, car, CAR_PITCH, -20.0f);
            }
            MEM_W(CAR_TIMER, car) = timer == delay ? 0 : (int32_t)((uint32_t)timer + 1);
        } else if (load(rdram, car, CAR_PITCH) != 0.0f) {
            store(rdram, car, CAR_PITCH, 0.0f);
        }
        store(rdram, car, CAR_TILT_E0, 0.6f);
    } else {
        store(rdram, car, CAR_TILT_E0, raised_tilt);
        MEM_B(CAR_DRIFT_FRAMES, car) = 0;
        store(rdram, car, CAR_PITCH, 0.0f);
        store(rdram, car, CAR_STEER, 0.0f);
    }
}

void aero_cpu_wait_for_start(uint8_t* rdram, recomp_context* ctx) {
    wait_for_start(rdram, ctx->r4);
}

static int take_respawn(uint8_t* rdram, gpr car) {
    const uint8_t status = MEM_BU(CAR_STATUS, car);
    if ((status & STATUS_RESPAWN) == 0) return 0;
    MEM_B(CAR_STATUS, car) = status & ~STATUS_RESPAWN;
    return 1;
}

static float settings_thrust(uint8_t* rdram, gpr car) {
    enum { SETTINGS_THRUST = 8 };
    return load(rdram, MEM_W(CAR_SETTINGS, car), SETTINGS_THRUST);
}

static void race_racing_line(uint8_t* rdram, recomp_context* ctx, gpr car) {
    (void)ctx;
    if (take_respawn(rdram, car)) store(rdram, car, CAR_THRUST, settings_thrust(rdram, car) * 5.0f);
    else drive_racing_line(rdram, car);
}

static void race_simple_line(uint8_t* rdram, recomp_context* ctx, gpr car) {
    (void)ctx;
    if (take_respawn(rdram, car)) store(rdram, car, CAR_THRUST, settings_thrust(rdram, car) * 5.0f);
    else drive_simple_line(rdram, car);
}

void aero_cpu_race_racing_line(uint8_t* rdram, recomp_context* ctx) { race_racing_line(rdram, ctx, ctx->r4); }
void aero_cpu_race_simple_line(uint8_t* rdram, recomp_context* ctx) { race_simple_line(rdram, ctx, ctx->r4); }

static void respawn_at_start(uint8_t* rdram, recomp_context* ctx, gpr car) {
    enum { FRAME = 0x28, START_POSITION = 0x0A };
    if (!take_respawn(rdram, car)) {
        drive_racing_line(rdram, car);
        return;
    }
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr start = MEM_W(MEM_B(0, RACE_TRACK) * 4, COURSE_STARTS);
    float position[3];
    for (int axis = 0; axis < 3; ++axis) {
        position[axis] = (float)((double)MEM_H(START_POSITION + axis * 2, start) * 0.1);
    }
    aero_guest_store_vector(rdram, car, CAR_POSITION, (AeroVector){position[0], position[1], position[2]});
    aero_guest_store_vector(rdram, car, CAR_VELOCITY, (AeroVector){0.0f, 0.0f, -125.0f});
    aero_guest_call(rdram, ctx, AERO_ADDR(0x80057F78u, 0x8005816Cu), car, 0, 0, 0);
    aero_guest_call(rdram, ctx, AERO_ADDR(0x80057FF8u, 0x800581ECu), car, 0, 0, 0);
    store(rdram, car, CAR_THRUST, settings_thrust(rdram, car));
    ctx->r29 = caller_stack;
}

void aero_cpu_respawn_at_start(uint8_t* rdram, recomp_context* ctx) {
    respawn_at_start(rdram, ctx, ctx->r4);
}

static void vanish(uint8_t* rdram, gpr car) {
    enum { MATERIAL = 0x1896 };
    MEM_H(CAR_BODY_FLAGS, car) = (int16_t)(MEM_HU(CAR_BODY_FLAGS, car) | NODE_CUSTOM_COLOR | NODE_DRAWN);
    MEM_H(CAR_BODY_MATERIAL, car) = MATERIAL;
    for (int i = 0; i < 4; ++i) MEM_B(CAR_BODY_COLOR + i, car) = i < 3 ? 0xFF : 0;
    MEM_B(CAR_ACCELERATING, car) = 0;
    MEM_B(CAR_BRAKE_FRAMES, car) = 0;
    store(rdram, car, CAR_THRUST, 0.0f);
    store(rdram, car, CAR_PITCH, 0.0f);
    store(rdram, car, CAR_STEER, 0.0f);
    store(rdram, car, CAR_FIELD_D0, 0.15625f);
    store(rdram, car, CAR_FIELD_D8, 0.15625f);
}

void aero_cpu_vanish(uint8_t* rdram, recomp_context* ctx) {
    vanish(rdram, ctx->r4);
}

static void control_cpu_car(uint8_t* rdram, recomp_context* ctx, gpr car, DriveFunction* race) {
    enum { FRAME = 0x18 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    switch (MEM_BU(CAR_CONTROL_MODE, car)) {
        case CONTROL_COUNTDOWN: wait_for_start(rdram, car); break;
        case CONTROL_RACE: race(rdram, ctx, car); break;
        case CONTROL_RESPAWN: respawn_at_start(rdram, ctx, car); break;
        case CONTROL_VANISH: vanish(rdram, car); break;
        default: break;
    }
    ctx->r29 = caller_stack;
}

void aero_control_simple_rival(uint8_t* rdram, recomp_context* ctx) {
    control_cpu_car(rdram, ctx, ctx->r4, race_simple_line);
}

void aero_control_rival(uint8_t* rdram, recomp_context* ctx) {
    control_cpu_car(rdram, ctx, ctx->r4, race_racing_line);
}

void aero_control_demo_car(uint8_t* rdram, recomp_context* ctx) {
    const gpr car = ctx->r4;
    control_cpu_car(rdram, ctx, car, race_racing_line);
    aero_guest_call(rdram, ctx, AERO_ADDR(0x80010628u, 0x80010B8Cu), MEM_W(0, PLAYER_CAMERAS), car, 0, 0);
}

#include "aero_car_layout.h"
#include "aero_guest_math.h"

enum {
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
    const int32_t course = MEM_B(SETUP_COURSE, RACE_SETUP);
    const uint32_t index = MEM_BU(MEM_HU(CAR_WAYPOINT, car), ELEMENT_W(WAYPOINT_LINES, course));
    return ADD32(ELEMENT_W(RACING_LINES, course), index * LINE_SIZE);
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
                               load(rdram, ctx->r29, STACK_ARGUMENT(4)));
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
        store(rdram, car, CAR_SIDE_DRAG, 0.1f);
        store(rdram, car, CAR_YAW_CORRECTION, 0.0f);
    }
    if ((MEM_BU(LINE_FLAGS, line) & LINE_BOOST) != 0) {
        const int32_t frames = MEM_B(LINE_VALUE, line);
        MEM_B(CAR_BOOST_TIMER, car) = (int8_t)(frames > 0 ? frames : DEFAULT_BOOST_FRAMES);
    }
}

void aero_apply_racing_line_flags(uint8_t* rdram, recomp_context* ctx) {
    apply_line_flags(rdram, ctx->r4, ctx->r5);
}

static void apply_new_line(uint8_t* rdram, gpr car, gpr line) {
    if ((MEM_BU(CAR_UPDATE_FLAGS, car) & CAR_UPDATE_NEW_WAYPOINT) != 0) apply_line_flags(rdram, car, line);
}

static float avoid_car_ahead(uint8_t* rdram, gpr car, float target) {
    const float clearance = 5.0f;
    for (int32_t i = 0; i < RACER_COUNT; ++i) {
        const gpr other = ADD32(CARS, i * CAR_STRIDE);
        if (MEM_HU(CAR_WAYPOINT, car) != MEM_HU(CAR_WAYPOINT, other)) continue;
        if (MEM_BU(CAR_RANK, other) - MEM_BU(CAR_RANK, car) != -1) continue;
        const int lower_offset = load(rdram, car, CAR_ROUTE_OFFSET) < load(rdram, other, CAR_ROUTE_OFFSET);
        return lower_offset ? target - clearance : target + clearance;
    }
    return target;
}

static void drive_racing_line(uint8_t* rdram, gpr car) {
    const gpr line = racing_line(rdram, car);
    MEM_B(CAR_ACCELERATING, car) = 1;
    MEM_B(CAR_BRAKE_FRAMES, car) = 0;
    store(rdram, car, CAR_YAW_CORRECTION, 0.0f);

    const float target = avoid_car_ahead(rdram, car, line_value(rdram, line, LINE_OFFSET));
    const float offset = load(rdram, car, CAR_ROUTE_OFFSET) - target;
    float heading_error = load(rdram, car, CAR_YAW_ANGLE);
    if ((MEM_BU(LINE_FLAGS, line) & LINE_TURN) != 0) heading_error += line_value(rdram, line, LINE_VALUE);
    float steer = steer_to_line(offset, line_value(rdram, line, LINE_OFFSET_RANGE), heading_error,
                                load(rdram, car, CAR_SPEED));
    if ((MEM_BU(LINE_FLAGS, line) & LINE_SCALE_STEER) != 0) {
        const float tenths = line_value(rdram, line, LINE_VALUE);
        steer = (float)((double)steer * (tenths == 0.0f ? 1.5 : (double)tenths / 10.0));
    }
    store(rdram, car, CAR_STEER, steer);
    store(rdram, car, CAR_LINE_ERROR, offset);
    store(rdram, car, CAR_PITCH,
          correct_outside(load(rdram, car, CAR_ROUTE_HEIGHT), line_value(rdram, line, LINE_HEIGHT),
                          line_value(rdram, line, LINE_HEIGHT_RANGE), 10.0f));
    apply_new_line(rdram, car, line);
}

void aero_drive_racing_line(uint8_t* rdram, recomp_context* ctx) {
    drive_racing_line(rdram, ctx->r4);
}

static void drive_simple_line(uint8_t* rdram, gpr car) {
    const gpr line = racing_line(rdram, car);
    MEM_B(CAR_ACCELERATING, car) = 1;
    MEM_B(CAR_DRIFT_FRAMES, car) = 0;
    store(rdram, car, CAR_YAW_CORRECTION, 0.5f);
    store(rdram, car, CAR_STEER,
          correct_outside(load(rdram, car, CAR_ROUTE_OFFSET), line_value(rdram, line, LINE_OFFSET),
                          line_value(rdram, line, LINE_OFFSET_RANGE), 5.0f));
    store(rdram, car, CAR_PITCH,
          correct_outside(load(rdram, car, CAR_ROUTE_HEIGHT), line_value(rdram, line, LINE_HEIGHT),
                          line_value(rdram, line, LINE_HEIGHT_RANGE), 10.0f));
    apply_new_line(rdram, car, line);
}

void aero_drive_simple_line(uint8_t* rdram, recomp_context* ctx) {
    drive_simple_line(rdram, ctx->r4);
}

static void wait_for_start(uint8_t* rdram, gpr car) {
    enum { FRAMES_PER_SLOT = 30, SLOTS_PER_STEP = 8 };
    const float lifted_height = 1.3f;
    const float running_damping = 0.15f;
    const int32_t step = GLOBAL_W(RACE_COUNTDOWN_STEP);
    if (step == COUNTDOWN_IDLE) {
        MEM_W(CAR_TIMER, car) = 0;
        store(rdram, car, CAR_HOVER_HEIGHT, 0.55f);
    } else if (step == COUNTDOWN_READY) {
        if (load(rdram, car, CAR_HOVER_HEIGHT) < lifted_height) {
            const int32_t delay = MEM_BU(CAR_RANK, car) * FRAMES_PER_SLOT / SLOTS_PER_STEP;
            const int32_t timer = MEM_W(CAR_TIMER, car);
            if (timer == delay) {
                store(rdram, car, CAR_HOVER_HEIGHT, lifted_height);
                store(rdram, car, CAR_PITCH, -20.0f);
            }
            MEM_W(CAR_TIMER, car) = timer == delay ? 0 : (int32_t)((uint32_t)timer + 1);
        } else if (load(rdram, car, CAR_PITCH) != 0.0f) {
            store(rdram, car, CAR_PITCH, 0.0f);
        }
        store(rdram, car, CAR_HOVER_DAMPING, 0.6f);
    } else {
        store(rdram, car, CAR_HOVER_DAMPING, running_damping);
        MEM_B(CAR_DRIFT_FRAMES, car) = 0;
        store(rdram, car, CAR_PITCH, 0.0f);
        store(rdram, car, CAR_STEER, 0.0f);
    }
}

void aero_cpu_wait_for_start(uint8_t* rdram, recomp_context* ctx) {
    wait_for_start(rdram, ctx->r4);
}

static int take_mode_start(uint8_t* rdram, gpr car) {
    const uint8_t status = MEM_BU(CAR_STATUS, car);
    if ((status & CAR_STATUS_MODE_STARTING) == 0) return 0;
    MEM_B(CAR_STATUS, car) = status & ~CAR_STATUS_MODE_STARTING;
    return 1;
}

static float settings_thrust(uint8_t* rdram, gpr car) {
    return load(rdram, MEM_W(CAR_SETTINGS, car), SETTINGS_THRUST);
}

static void race_racing_line(uint8_t* rdram, recomp_context* ctx, gpr car) {
    (void)ctx;
    if (take_mode_start(rdram, car)) store(rdram, car, CAR_THRUST, settings_thrust(rdram, car) * 5.0f);
    else drive_racing_line(rdram, car);
}

static void race_simple_line(uint8_t* rdram, recomp_context* ctx, gpr car) {
    (void)ctx;
    if (take_mode_start(rdram, car)) store(rdram, car, CAR_THRUST, settings_thrust(rdram, car) * 5.0f);
    else drive_simple_line(rdram, car);
}

void aero_cpu_race_racing_line(uint8_t* rdram, recomp_context* ctx) { race_racing_line(rdram, ctx, ctx->r4); }
void aero_cpu_race_simple_line(uint8_t* rdram, recomp_context* ctx) { race_simple_line(rdram, ctx, ctx->r4); }

static void drive_after_finish(uint8_t* rdram, recomp_context* ctx, gpr car) {
    enum { FRAME = 0x28 };
    if (!take_mode_start(rdram, car)) {
        drive_racing_line(rdram, car);
        return;
    }
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr start = ELEMENT_W(COURSE_ROUTES, MEM_B(SETUP_COURSE, RACE_SETUP));
    float position[3];
    for (int axis = 0; axis < 3; ++axis) {
        position[axis] = (float)((double)MEM_H(FIELD_ELEMENT_H(ROUTE_START_POSITION, axis), start) * 0.1);
    }
    aero_guest_store_vector(rdram, car, CAR_POSITION, (AeroVector){position[0], position[1], position[2]});
    aero_guest_store_vector(rdram, car, CAR_VELOCITY, (AeroVector){0.0f, 0.0f, -125.0f});
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_reset_car_orientation), car, 0, 0, 0);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_reset_car_state), car, 0, 0, 0);
    store(rdram, car, CAR_THRUST, settings_thrust(rdram, car));
    ctx->r29 = caller_stack;
}

void aero_cpu_control_finished(uint8_t* rdram, recomp_context* ctx) {
    drive_after_finish(rdram, ctx, ctx->r4);
}

static void stop_wrecked_car(uint8_t* rdram, gpr car) {
    enum { MATERIAL = 0x1896 };
    MEM_H(CAR_NODES + NODE_FLAGS, car) =
        (int16_t)(MEM_HU(CAR_NODES + NODE_FLAGS, car) | NODE_FLAG_CUSTOM_COLOR | NODE_FLAG_DRAWN);
    MEM_H(CAR_NODES + NODE_MATERIAL, car) = MATERIAL;
    for (int channel = COLOR_RED; channel < COLOR_SIZE; ++channel) {
        MEM_B(CAR_NODES + NODE_COLOR + channel, car) = channel < COLOR_ALPHA ? 0xFF : 0;
    }
    MEM_B(CAR_ACCELERATING, car) = 0;
    MEM_B(CAR_BRAKE_FRAMES, car) = 0;
    store(rdram, car, CAR_THRUST, 0.0f);
    store(rdram, car, CAR_PITCH, 0.0f);
    store(rdram, car, CAR_STEER, 0.0f);
    store(rdram, car, CAR_SIDE_DRAG, 0.15625f);
    store(rdram, car, CAR_FORWARD_DRAG, 0.15625f);
}

void aero_cpu_control_wrecked(uint8_t* rdram, recomp_context* ctx) {
    stop_wrecked_car(rdram, ctx->r4);
}

static void control_cpu_car(uint8_t* rdram, recomp_context* ctx, gpr car, DriveFunction* race) {
    enum { FRAME = 0x18 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    switch (MEM_BU(CAR_CONTROL_MODE, car)) {
        case CONTROL_MODE_COUNTDOWN: wait_for_start(rdram, car); break;
        case CONTROL_MODE_RACE: race(rdram, ctx, car); break;
        case CONTROL_MODE_FINISHED: drive_after_finish(rdram, ctx, car); break;
        case CONTROL_MODE_WRECKED: stop_wrecked_car(rdram, car); break;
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
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_publish_car_gauges), GLOBAL_W(PLAYER_PANELS), car, 0, 0);
}

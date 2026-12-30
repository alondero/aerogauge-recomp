#include "aero_car_state.h"
#include "aero_race_options.h"

enum {
    HOVER_PARKED_HEIGHT = 0x00,
    HOVER_LIFTED_HEIGHT = 0x04,
    HOVER_LIFTING_DAMPING = 0x08,
    HOVER_RUNNING_DAMPING = 0x0C,

    TUNING_ROUTE_SCALE = 0x00,
    TUNING_WRECKED_HEIGHT = 0x08,
    TUNING_WRECKED_DAMPING = 0x0C,

    CONFIG_KEEP_PITCH = 0x00,
    CONFIG_ACCELERATE = 0x02,
    CONFIG_BRAKE = 0x04,
    CONFIG_DRIFT = 0x06,
};

static uint8_t controls(uint8_t* rdram, gpr car) {
    return MEM_BU(CAR_CONTROLS, car);
}

static int32_t steering(uint8_t* rdram, gpr car) {
    return (int32_t)((MEM_HU(CAR_CONTROLS, car) >> CONTROLS_STEER_SHIFT) & CONTROLS_STICK_MASK) - CONTROLS_STICK_LIMIT;
}

static int32_t pitch(uint8_t* rdram, gpr car) {
    return (int32_t)(MEM_HU(CAR_CONTROLS, car) & CONTROLS_STICK_MASK) - CONTROLS_STICK_LIMIT;
}

static float load(uint8_t* rdram, gpr base, int32_t offset) {
    return aero_guest_load_f32(rdram, base, offset);
}

static void store(uint8_t* rdram, gpr base, int32_t offset, float value) {
    aero_guest_store_f32(rdram, base, offset, value);
}

static void step_stick(uint8_t* rdram, recomp_context* ctx) {
    const gpr output = ctx->r4;
    const int32_t input = (int32_t)ctx->r5;
    if (input == 0) {
        POINTEE_W(output) = 0;
        return;
    }
    int32_t target = (int32_t)((double)input / 2.5);
    if (target > CONTROLS_STICK_LIMIT) target = CONTROLS_STICK_LIMIT;
    if (target < -CONTROLS_STICK_LIMIT) target = -CONTROLS_STICK_LIMIT;

    const int32_t current = POINTEE_W(output);
    if ((int32_t)((uint32_t)current * (uint32_t)target) < 0) {
        POINTEE_W(output) = 0;
        return;
    }
    int32_t next;
    if (target > 0) {
        next = (int32_t)((double)current + 2.5);
        if (target < next) next = target;
    } else {
        next = (int32_t)((double)current - 2.5);
        if (next < target) next = target;
    }
    POINTEE_W(output) = next;
}

void aero_step_steering(uint8_t* rdram, recomp_context* ctx) {
    step_stick(rdram, ctx);
}

void aero_step_pitch(uint8_t* rdram, recomp_context* ctx) {
    step_stick(rdram, ctx);
}

static void map_button(uint8_t* rdram, gpr car, uint16_t buttons, uint16_t binding, uint8_t control) {
    const uint8_t current = MEM_BU(CAR_CONTROLS, car);
    MEM_B(CAR_CONTROLS, car) =
        (int8_t)((buttons & binding) != 0 ? current | control : current & ~control);
}

void aero_map_vehicle_controls(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME_SIZE = 0x30, FRAME_PITCH = 0x28, FRAME_STEERING = 0x2C, ARGUMENT_CONFIG = STACK_ARGUMENT(4) };
    enum { STEER_MASK = CONTROLS_STICK_MASK << CONTROLS_STEER_SHIFT };
    const gpr caller_stack = ctx->r29;
    const gpr car = ctx->r4;
    const uint16_t buttons = (uint16_t)ctx->r5;
    const int32_t stick_x = aero_mirror_steering(rdram, (int8_t)ctx->r6);
    int8_t stick_y = (int8_t)ctx->r7;
    const gpr config = MEM_W(ARGUMENT_CONFIG, caller_stack);
    const gpr frame = ADD32(caller_stack, -FRAME_SIZE);
    ctx->r29 = frame;

    map_button(rdram, car, buttons, MEM_HU(CONFIG_ACCELERATE, config), CONTROLS_ACCELERATE);
    map_button(rdram, car, buttons, MEM_HU(CONFIG_BRAKE, config), CONTROLS_BRAKE);
    map_button(rdram, car, buttons, MEM_HU(CONFIG_DRIFT, config), CONTROLS_DRIFT);

    MEM_W(FRAME_STEERING, frame) = steering(rdram, car);
    ctx->r4 = ADD32(frame, FRAME_STEERING);
    ctx->r5 = (gpr)(int64_t)stick_x;
    AERO_CALL(aero_step_steering);
    const uint32_t steer = (uint32_t)MEM_W(FRAME_STEERING, frame) + CONTROLS_STICK_LIMIT;
    MEM_H(CAR_CONTROLS, car) =
        (int16_t)(((steer << CONTROLS_STEER_SHIFT) & STEER_MASK) |
                  (MEM_HU(CAR_CONTROLS, car) & 0xFFFF & ~STEER_MASK));

    if (MEM_B(CONFIG_KEEP_PITCH, config) == 0) {
        stick_y = (int8_t)-stick_y;
    }
    MEM_W(FRAME_PITCH, frame) = pitch(rdram, car);
    ctx->r4 = ADD32(frame, FRAME_PITCH);
    ctx->r5 = (gpr)(int64_t)stick_y;
    AERO_CALL(aero_step_pitch);
    const uint32_t tilt = (uint32_t)MEM_W(FRAME_PITCH, frame) + CONTROLS_STICK_LIMIT;
    MEM_B(CAR_CONTROLS + CONTROLS_PITCH, car) =
        (int8_t)((tilt & CONTROLS_STICK_MASK) |
                 (MEM_BU(CAR_CONTROLS + CONTROLS_PITCH, car) & 0xFF & ~CONTROLS_STICK_MASK));
    ctx->r29 = caller_stack;
}

static void lift_before_start(uint8_t* rdram, gpr car) {
    enum { FRAMES_PER_SLOT = 30, SLOTS_PER_STEP = 8 };
    const float lifted = load(rdram, HOVER_TUNING, HOVER_LIFTED_HEIGHT);
    if (load(rdram, car, CAR_HOVER_HEIGHT) < lifted) {
        const int32_t slot = MEM_B(SETUP_MODE, RACE_SETUP) == RACE_MODE_TIME_ATTACK ? 1 : MEM_BU(CAR_RANK, car);
        const int32_t timer = MEM_W(CAR_TIMER, car);
        if (timer == slot * FRAMES_PER_SLOT / SLOTS_PER_STEP) {
            store(rdram, car, CAR_HOVER_HEIGHT, lifted);
            store(rdram, car, CAR_PITCH, -20.0f);
            MEM_W(CAR_TIMER, car) = 0;
        } else {
            MEM_W(CAR_TIMER, car) = (int32_t)((uint32_t)timer + 1);
        }
    } else if (load(rdram, car, CAR_PITCH) != 0.0f) {
        store(rdram, car, CAR_PITCH, 0.0f);
    }
    store(rdram, car, CAR_HOVER_DAMPING, load(rdram, HOVER_TUNING, HOVER_LIFTING_DAMPING));
}

static void rev_before_start(uint8_t* rdram, gpr car) {
    const float damping = load(rdram, HOVER_TUNING, HOVER_RUNNING_DAMPING);
    if (load(rdram, car, CAR_HOVER_DAMPING) != damping) {
        store(rdram, car, CAR_HOVER_DAMPING, damping);
    }
    float nose = 0.0f;
    if ((controls(rdram, car) & CONTROLS_BRAKE) != 0) {
        nose = load(rdram, car, CAR_PITCH) + 1.0f;
        if (nose > 20.0f) nose = 20.0f;
    } else if ((controls(rdram, car) & CONTROLS_ACCELERATE) != 0) {
        nose = load(rdram, car, CAR_PITCH) - 1.0f;
        if (nose < -20.0f) nose = -20.0f;
    }
    store(rdram, car, CAR_PITCH, nose);
    MEM_B(CAR_DRIFT_FRAMES, car) = 0;
}

void aero_control_countdown(uint8_t* rdram, recomp_context* ctx) {
    const gpr car = ctx->r4;
    switch (GLOBAL_W(RACE_COUNTDOWN_STEP)) {
        case COUNTDOWN_IDLE:
            MEM_W(CAR_TIMER, car) = 0;
            store(rdram, car, CAR_HOVER_HEIGHT, load(rdram, HOVER_TUNING, HOVER_PARKED_HEIGHT));
            break;
        case COUNTDOWN_READY:
            lift_before_start(rdram, car);
            break;
        default:
            rev_before_start(rdram, car);
            break;
    }
}

static void count_held_frames(uint8_t* rdram, gpr car, int held, int32_t offset, int32_t limit) {
    const int32_t frames = MEM_BU(offset, car);
    if (!held) {
        MEM_B(offset, car) = 0;
    } else if (frames < limit) {
        MEM_B(offset, car) = (int8_t)(frames + 1);
    }
}

void aero_control_race(uint8_t* rdram, recomp_context* ctx) {
    enum { MAX_BRAKE_FRAMES = 60, MAX_DRIFT_FRAMES = 10 };
    const gpr car = ctx->r4;
    const uint8_t held = controls(rdram, car);
    if ((MEM_BU(CAR_STATUS, car) & CAR_STATUS_MODE_STARTING) != 0) {
        store(rdram, car, CAR_PITCH, -20.0f);
        if (load(rdram, car, CAR_GROUND_HEIGHT) < 1.0f && (held & CONTROLS_ACCELERATE) != 0) {
            store(rdram, car, CAR_THRUST, load(rdram, MEM_W(CAR_SETTINGS, car), SETTINGS_THRUST) * 5.0f);
        }
        MEM_B(CAR_STATUS, car) = (int8_t)(MEM_BU(CAR_STATUS, car) & ~CAR_STATUS_MODE_STARTING);
        return;
    }
    MEM_B(CAR_ACCELERATING, car) = (held & CONTROLS_ACCELERATE) != 0;
    MEM_B(CAR_AIR_BRAKE, car) = (held & CONTROLS_AIR_BRAKE) != 0;
    count_held_frames(rdram, car, held & CONTROLS_BRAKE, CAR_BRAKE_FRAMES, MAX_BRAKE_FRAMES);
    count_held_frames(rdram, car, held & CONTROLS_DRIFT, CAR_DRIFT_FRAMES, MAX_DRIFT_FRAMES);
    store(rdram, car, CAR_STEER, (float)steering(rdram, car));
    store(rdram, car, CAR_PITCH, (float)pitch(rdram, car));
    store(rdram, car, CAR_YAW_CORRECTION, aero_is_car_in_tube(rdram, car) ? 0.25f : 0.0f);
}

void aero_control_finished(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME_SIZE = 0x28 };
    const gpr caller_stack = ctx->r29;
    const gpr car = ctx->r4;
    ctx->r29 = ADD32(caller_stack, -FRAME_SIZE);
    if ((MEM_BU(CAR_STATUS, car) & CAR_STATUS_MODE_STARTING) == 0) {
        AERO_CALL(aero_drive_racing_line);
        ctx->r29 = caller_stack;
        return;
    }
    MEM_B(CAR_STATUS, car) = (int8_t)(MEM_BU(CAR_STATUS, car) & ~CAR_STATUS_MODE_STARTING);
    const double scale = aero_guest_load_f64(rdram, RACE_TUNING, TUNING_ROUTE_SCALE);
    const gpr start = ELEMENT_W(COURSE_ROUTES, MEM_B(SETUP_COURSE, RACE_SETUP));
    for (int32_t axis = 0; axis < 3; ++axis) {
        const int32_t position = MEM_H(FIELD_ELEMENT_H(ROUTE_START_POSITION, axis), start);
        store(rdram, car, FIELD_ELEMENT_W(CAR_POSITION, axis), (float)((double)position * scale));
    }
    store(rdram, car, CAR_VELOCITY + VECTOR_X, 0.0f);
    store(rdram, car, CAR_VELOCITY + VECTOR_Y, 0.0f);
    store(rdram, car, CAR_VELOCITY + VECTOR_Z, -125.0f);
    AERO_CALL(aero_reset_car_orientation);
    ctx->r4 = car;
    AERO_CALL(aero_reset_car_state);
    store(rdram, car, CAR_THRUST, load(rdram, MEM_W(CAR_SETTINGS, car), SETTINGS_THRUST));
    ctx->r29 = caller_stack;
}

void aero_control_wrecked(uint8_t* rdram, recomp_context* ctx) {
    enum { SETTLE_FRAMES = 16 };
    const gpr car = ctx->r4;
    MEM_B(CAR_ACCELERATING, car) = 0;
    MEM_B(CAR_BRAKE_FRAMES, car) = 0;
    MEM_B(CAR_DRIFT_FRAMES, car) = 0;
    MEM_B(CAR_AIR_BRAKE, car) = 0;
    store(rdram, car, CAR_THRUST, 0.0f);
    store(rdram, car, CAR_PITCH, 0.0f);
    store(rdram, car, CAR_STEER, 0.0f);
    if (((uint32_t)MEM_W(CAR_FLAGS, car) & CAR_FLAG_GROUNDED) != 0) {
        MEM_W(CAR_TIMER, car) = (int32_t)((uint32_t)MEM_W(CAR_TIMER, car) + 1);
    }
    if (MEM_W(CAR_TIMER, car) >= SETTLE_FRAMES) {
        store(rdram, car, CAR_HOVER_HEIGHT, load(rdram, RACE_TUNING, TUNING_WRECKED_HEIGHT));
        store(rdram, car, CAR_HOVER_DAMPING, load(rdram, RACE_TUNING, TUNING_WRECKED_DAMPING));
    }
}

void aero_publish_car_gauges(uint8_t* rdram, recomp_context* ctx) {
    enum {
        TURN_SHIFT = 18,
        TURN_MASK = 3,
    };
    const gpr hud = ctx->r4;
    const gpr car = ctx->r5;
    MEM_H(HUD_DAMAGE_PERCENT, hud) = (int16_t)(int32_t)load(rdram, car, CAR_DAMAGE_PERCENT);
    const float heat = load(rdram, car, CAR_HEAT);
    store(rdram, hud, HUD_HEAT, heat > 100.0f ? 100.0f : heat);
    store(rdram, hud, HUD_SPEED, load(rdram, car, CAR_SPEED));
    const uint32_t turn = ((uint32_t)MEM_W(CAR_FLAGS, car) >> TURN_SHIFT) & TURN_MASK;
    MEM_B(HUD_WRONG_WAY_TURN, hud) = (int8_t)turn;
    if (turn != 0) {
        MEM_B(HUD_WRONG_WAY_ACTIVE, hud) = 1;
    }
}

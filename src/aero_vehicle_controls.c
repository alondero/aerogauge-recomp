#include "aero_guest.h"

#define RACE_COUNTDOWN AERO_GUEST(0x8013FF38u, 0x8013CFB8u)
#define RACE_SETUP     AERO_GUEST(0x8013FF90u, 0x8013D010u)
#define COURSE_STARTS  AERO_GUEST(0x8008FA08u, 0x8008D968u)
#define LAUNCH_IDLE    AERO_GUEST(0x80098630u, 0x80095EA0u)
#define RACE_TUNING    AERO_GUEST(0x80098640u, 0x80095EB0u)

enum {
    LAUNCH_READY = 0x04,
    LAUNCH_REVERSE = 0x08,
    LAUNCH_THROTTLE = 0x0C,

    TUNING_START_SCALE = 0x00,
    TUNING_IDLE_DC = 0x08,
    TUNING_IDLE_E0 = 0x0C,

    SETUP_TRACK = 0x0B,

    CONFIG_KEEP_PITCH = 0x00,
    CONFIG_ACCELERATE = 0x02,
    CONFIG_BRAKE = 0x04,
    CONFIG_DRIFT = 0x06,

    CAR_STATUS = 0x00,
    CAR_SLOT_BYTE = 0x08,
    CAR_SETTINGS = 0x20,
    CAR_DAMAGE_PERCENT = 0x2C,
    CAR_FLAGS = 0x34,
    CAR_BOOST_STATE = 0x36,
    CAR_CONTROLS = 0x40,
    CAR_PITCH_CONTROL = 0x41,
    CAR_TIMER = 0x50,
    CAR_ACCELERATING = 0x57,
    CAR_BRAKE_FRAMES = 0x58,
    CAR_DRIFT_FRAMES = 0x59,
    CAR_AIR_BRAKE = 0x5A,
    CAR_STEER = 0x5C,
    CAR_PITCH = 0x60,
    CAR_BOOST_RATE = 0x68,
    CAR_SPEED = 0x7C,
    CAR_POSITION = 0x98,
    CAR_VELOCITY = 0xA4,
    CAR_THRUST = 0xC8,
    CAR_TILT_DC = 0xDC,
    CAR_TILT_E0 = 0xE0,
    CAR_HEIGHT_RATIO = 0x228,
    CAR_HEAT = 0x22C,

    STATUS_RESPAWN = 0x80,

    CONTROL_ACCELERATE = 0x80,
    CONTROL_BRAKE = 0x40,
    CONTROL_DRIFT = 0x20,
    CONTROL_AIR_BRAKE = 0x10,

    STICK_LIMIT = 20,
};

static uint8_t controls(uint8_t* rdram, gpr car) {
    return MEM_BU(CAR_CONTROLS, car);
}

static int32_t steering(uint8_t* rdram, gpr car) {
    return (int32_t)((MEM_HU(CAR_CONTROLS, car) >> 6) & 0x3F) - STICK_LIMIT;
}

static int32_t pitch(uint8_t* rdram, gpr car) {
    return (int32_t)(MEM_HU(CAR_CONTROLS, car) & 0x3F) - STICK_LIMIT;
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
        MEM_W(0, output) = 0;
        return;
    }
    int32_t target = (int32_t)((double)input / 2.5);
    if (target > STICK_LIMIT) target = STICK_LIMIT;
    if (target < -STICK_LIMIT) target = -STICK_LIMIT;

    const int32_t current = MEM_W(0, output);
    if ((int32_t)((uint32_t)current * (uint32_t)target) < 0) {
        MEM_W(0, output) = 0;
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
    MEM_W(0, output) = next;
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
    enum { FRAME_SIZE = 0x30, FRAME_PITCH = 0x28, FRAME_STEERING = 0x2C, ARGUMENT_CONFIG = 0x10 };
    const gpr caller_stack = ctx->r29;
    const gpr car = ctx->r4;
    const uint16_t buttons = (uint16_t)ctx->r5;
    const int8_t stick_x = (int8_t)ctx->r6;
    int8_t stick_y = (int8_t)ctx->r7;
    const gpr config = MEM_W(ARGUMENT_CONFIG, caller_stack);
    const gpr frame = ADD32(caller_stack, -FRAME_SIZE);
    ctx->r29 = frame;

    map_button(rdram, car, buttons, MEM_HU(CONFIG_ACCELERATE, config), CONTROL_ACCELERATE);
    map_button(rdram, car, buttons, MEM_HU(CONFIG_BRAKE, config), CONTROL_BRAKE);
    map_button(rdram, car, buttons, MEM_HU(CONFIG_DRIFT, config), CONTROL_DRIFT);

    MEM_W(FRAME_STEERING, frame) = steering(rdram, car);
    ctx->r4 = ADD32(frame, FRAME_STEERING);
    ctx->r5 = (gpr)(int64_t)stick_x;
    AERO_CALL(0x8005CB50u, 0x8005D0E4u);
    const uint32_t steer = (uint32_t)MEM_W(FRAME_STEERING, frame) + STICK_LIMIT;
    MEM_H(CAR_CONTROLS, car) =
        (int16_t)(((steer << 6) & 0xFC0) | (MEM_HU(CAR_CONTROLS, car) & 0xF03F));

    if (MEM_B(CONFIG_KEEP_PITCH, config) == 0) {
        stick_y = (int8_t)-stick_y;
    }
    MEM_W(FRAME_PITCH, frame) = pitch(rdram, car);
    ctx->r4 = ADD32(frame, FRAME_PITCH);
    ctx->r5 = (gpr)(int64_t)stick_y;
    AERO_CALL(0x8005CC48u, 0x8005D228u);
    const uint32_t tilt = (uint32_t)MEM_W(FRAME_PITCH, frame) + STICK_LIMIT;
    MEM_B(CAR_PITCH_CONTROL, car) =
        (int8_t)((tilt & 0x3F) | (MEM_BU(CAR_PITCH_CONTROL, car) & 0xC0));
    ctx->r29 = caller_stack;
}

static void run_launch_tilt(uint8_t* rdram, gpr car) {
    const float ready = load(rdram, LAUNCH_IDLE, LAUNCH_READY);
    if (load(rdram, car, CAR_TILT_DC) < ready) {
        const int32_t slot = MEM_B(0, RACE_SETUP) == 0 ? 1 : MEM_BU(CAR_SLOT_BYTE, car);
        const int32_t timer = MEM_W(CAR_TIMER, car);
        if (timer == slot * 30 / 8) {
            store(rdram, car, CAR_TILT_DC, ready);
            store(rdram, car, CAR_PITCH, -20.0f);
            MEM_W(CAR_TIMER, car) = 0;
        } else {
            MEM_W(CAR_TIMER, car) = (int32_t)((uint32_t)timer + 1);
        }
    } else if (load(rdram, car, CAR_PITCH) != 0.0f) {
        store(rdram, car, CAR_PITCH, 0.0f);
    }
    store(rdram, car, CAR_TILT_E0, load(rdram, LAUNCH_IDLE, LAUNCH_REVERSE));
}

static void run_launch_throttle(uint8_t* rdram, gpr car) {
    const float throttle = load(rdram, LAUNCH_IDLE, LAUNCH_THROTTLE);
    if (load(rdram, car, CAR_TILT_E0) != throttle) {
        store(rdram, car, CAR_TILT_E0, throttle);
    }
    float value = 0.0f;
    if ((controls(rdram, car) & CONTROL_BRAKE) != 0) {
        value = load(rdram, car, CAR_PITCH) + 1.0f;
        if (value > 20.0f) value = 20.0f;
    } else if ((controls(rdram, car) & CONTROL_ACCELERATE) != 0) {
        value = load(rdram, car, CAR_PITCH) - 1.0f;
        if (value < -20.0f) value = -20.0f;
    }
    store(rdram, car, CAR_PITCH, value);
    MEM_B(CAR_DRIFT_FRAMES, car) = 0;
}

void aero_control_countdown(uint8_t* rdram, recomp_context* ctx) {
    const gpr car = ctx->r4;
    switch (MEM_W(0, RACE_COUNTDOWN)) {
        case 0:
            MEM_W(CAR_TIMER, car) = 0;
            store(rdram, car, CAR_TILT_DC, load(rdram, LAUNCH_IDLE, 0));
            break;
        case 1:
            run_launch_tilt(rdram, car);
            break;
        default:
            run_launch_throttle(rdram, car);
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
    const gpr car = ctx->r4;
    const uint8_t held = controls(rdram, car);
    if ((MEM_BU(CAR_STATUS, car) & STATUS_RESPAWN) != 0) {
        store(rdram, car, CAR_PITCH, -20.0f);
        if (load(rdram, car, CAR_HEIGHT_RATIO) < 1.0f && (held & CONTROL_ACCELERATE) != 0) {
            store(rdram, car, CAR_THRUST, load(rdram, MEM_W(CAR_SETTINGS, car), 8) * 5.0f);
        }
        MEM_B(CAR_STATUS, car) = (int8_t)(MEM_BU(CAR_STATUS, car) & ~STATUS_RESPAWN);
        return;
    }
    MEM_B(CAR_ACCELERATING, car) = (held & CONTROL_ACCELERATE) != 0;
    MEM_B(CAR_AIR_BRAKE, car) = (held & CONTROL_AIR_BRAKE) != 0;
    count_held_frames(rdram, car, held & CONTROL_BRAKE, CAR_BRAKE_FRAMES, 60);
    count_held_frames(rdram, car, held & CONTROL_DRIFT, CAR_DRIFT_FRAMES, 10);
    store(rdram, car, CAR_STEER, (float)steering(rdram, car));
    store(rdram, car, CAR_PITCH, (float)pitch(rdram, car));
    store(rdram, car, CAR_BOOST_RATE, MEM_H(CAR_BOOST_STATE, car) < 0 ? 0.25f : 0.0f);
}

void aero_control_respawn(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME_SIZE = 0x28, START_POSITION = 0x0A };
    const gpr caller_stack = ctx->r29;
    const gpr car = ctx->r4;
    ctx->r29 = ADD32(caller_stack, -FRAME_SIZE);
    if ((MEM_BU(CAR_STATUS, car) & STATUS_RESPAWN) == 0) {
        AERO_CALL(0x800152FCu, 0x80015C34u);
        ctx->r29 = caller_stack;
        return;
    }
    MEM_B(CAR_STATUS, car) = (int8_t)(MEM_BU(CAR_STATUS, car) & ~STATUS_RESPAWN);
    const double scale = aero_guest_load_f64(rdram, RACE_TUNING, TUNING_START_SCALE);
    const gpr start = MEM_W(MEM_B(SETUP_TRACK, RACE_SETUP) * 4, COURSE_STARTS);
    for (int32_t axis = 0; axis < 3; ++axis) {
        const int32_t position = MEM_H(START_POSITION + axis * 2, start);
        store(rdram, car, CAR_POSITION + axis * 4, (float)((double)position * scale));
    }
    store(rdram, car, CAR_VELOCITY, 0.0f);
    store(rdram, car, CAR_VELOCITY + 4, 0.0f);
    store(rdram, car, CAR_VELOCITY + 8, -125.0f);
    AERO_CALL(0x80057F78u, 0x8005816Cu);
    ctx->r4 = car;
    AERO_CALL(0x80057FF8u, 0x800581ECu);
    store(rdram, car, CAR_THRUST, load(rdram, MEM_W(CAR_SETTINGS, car), 8));
    ctx->r29 = caller_stack;
}

void aero_control_idle(uint8_t* rdram, recomp_context* ctx) {
    enum { IDLE_TILT_FRAMES = 16 };
    const gpr car = ctx->r4;
    MEM_B(CAR_ACCELERATING, car) = 0;
    MEM_B(CAR_BRAKE_FRAMES, car) = 0;
    MEM_B(CAR_DRIFT_FRAMES, car) = 0;
    MEM_B(CAR_AIR_BRAKE, car) = 0;
    store(rdram, car, CAR_THRUST, 0.0f);
    store(rdram, car, CAR_PITCH, 0.0f);
    store(rdram, car, CAR_STEER, 0.0f);
    if (MEM_W(CAR_FLAGS, car) < 0) {
        MEM_W(CAR_TIMER, car) = (int32_t)((uint32_t)MEM_W(CAR_TIMER, car) + 1);
    }
    if (MEM_W(CAR_TIMER, car) >= IDLE_TILT_FRAMES) {
        store(rdram, car, CAR_TILT_DC, load(rdram, RACE_TUNING, TUNING_IDLE_DC));
        store(rdram, car, CAR_TILT_E0, load(rdram, RACE_TUNING, TUNING_IDLE_E0));
    }
}

void aero_publish_car_gauges(uint8_t* rdram, recomp_context* ctx) {
    enum {
        VIEW_DAMAGE = 0x14,
        VIEW_SPEED = 0x34,
        VIEW_WARNING = 0x11C,
        VIEW_WARNING_SEEN = 0x11D,
        VIEW_HEAT = 0x18C,
    };
    const gpr view = ctx->r4;
    const gpr car = ctx->r5;
    MEM_H(VIEW_DAMAGE, view) = (int16_t)(int32_t)load(rdram, car, CAR_DAMAGE_PERCENT);
    const float heat = load(rdram, car, CAR_HEAT);
    store(rdram, view, VIEW_HEAT, heat > 100.0f ? 100.0f : heat);
    store(rdram, view, VIEW_SPEED, load(rdram, car, CAR_SPEED));
    const uint32_t warning = ((uint32_t)MEM_W(CAR_FLAGS, car) >> 18) & 3;
    MEM_B(VIEW_WARNING, view) = (int8_t)warning;
    if (warning != 0) {
        MEM_B(VIEW_WARNING_SEEN, view) = 1;
    }
}

#include "aero_car_state.h"
#include "aero_player.h"
#include "aero_port_seams.h"
#include "aero_race.h"

#define CAR_WEIGHT       34.323274999999995
#define QUARTER_TURN     1.5707963267948966
#define THRUST_RISE      0.044444446f
#define THRUST_RISE_AIR  0.06666666828095913
#define THRUST_FALL      0.17777778f
#define DRAG_RATE        0.2
#define DRIFT_SIDE_DRAG  0.0204f
#define TUBE_SIDE_DRAG   0.0408f

enum {
    WRECK_DRAG_STEPS = 30,
    BRAKE_RISE_FRAMES = 20,
    BRAKE_HOLD_FRAMES = 30,
};

typedef struct { AeroVector force, torque; } AeroMotion;

static uint32_t car_flags(uint8_t* rdram, gpr car) {
    return (uint32_t)MEM_W(CAR_FLAGS, car);
}

static int has_wall_contact(uint8_t* rdram, gpr car) {
    const uint32_t contact = car_flags(rdram, car) >> CAR_WALL_CONTACT_SHIFT & CAR_CONTACT_MASK;
    return contact != CONTACT_NONE && contact != CONTACT_UNDERSIDE;
}

static float car_setting(uint8_t* rdram, gpr car, int32_t setting) {
    return aero_guest_load_f32(rdram, MEM_W(CAR_SETTINGS, car), setting);
}

static void approach_wreck_drag(uint8_t* rdram, recomp_context* ctx, gpr car, int32_t drag) {
    aero_sim_approach(rdram, ctx, ADD32(car, drag), 0.2f, WRECK_DRAG_STEPS);
}

static float approach_side_drag(uint8_t* rdram, gpr car) {
    const int grounded = (car_flags(rdram, car) & CAR_FLAG_GROUNDED) != 0;
    const float target = (float)((double)car_setting(rdram, car, SETTINGS_SIDE_DRAG) * (grounded ? 1.2 : 1.0));
    const float drag = aero_car_f32(rdram, car, CAR_SIDE_DRAG);
    if (drag < target) {
        const float raised = (float)((double)drag + (double)drag * aero_sim_growth(DRAG_RATE));
        return target < raised ? target : raised;
    }
    if (!(target < drag)) return drag;
    const float lowered = (float)((double)drag + (double)drag * aero_sim_growth(-DRAG_RATE));
    return lowered < target ? target : lowered;
}

static void update_side_drag(uint8_t* rdram, recomp_context* ctx, gpr car) {
    float drag;
    if ((car_flags(rdram, car) & CAR_FLAG_WRECKED) != 0) {
        approach_wreck_drag(rdram, ctx, car, CAR_SIDE_DRAG);
        return;
    }
    if (MEM_BU(CAR_DRIFT_FRAMES, car) != 0 || has_wall_contact(rdram, car)) drag = DRIFT_SIDE_DRAG;
    else if (aero_is_car_in_tube(rdram, car)) drag = TUBE_SIDE_DRAG;
    else drag = approach_side_drag(rdram, car);
    aero_guest_store_f32(rdram, car, CAR_SIDE_DRAG, drag);
}

static float braking_drag(uint8_t* rdram, gpr car, int frames) {
    if (frames < BRAKE_RISE_FRAMES) {
        return (float)((double)car_setting(rdram, car, SETTINGS_FORWARD_DRAG) + (double)frames * 0.009375);
    }
    if (frames < BRAKE_HOLD_FRAMES) {
        return (float)((double)aero_car_f32(rdram, car, CAR_BRAKE_DRAG_LIMIT) +
                       (double)(frames - BRAKE_HOLD_FRAMES) * -0.009375);
    }
    return 0.10625f;
}

static float ease_brake(uint8_t* rdram, gpr car, float drag) {
    const float brake = aero_analog_pedals(aero_car_player(rdram, car)).brake;
    if (brake >= 1.0f) return drag;
    const float coasting = car_setting(rdram, car, SETTINGS_FORWARD_DRAG);
    return coasting + (drag - coasting) * brake;
}

static void update_forward_drag(uint8_t* rdram, recomp_context* ctx, gpr car) {
    if ((car_flags(rdram, car) & CAR_FLAG_WRECKED) != 0) {
        approach_wreck_drag(rdram, ctx, car, CAR_FORWARD_DRAG);
        return;
    }
    const uint8_t frames = MEM_BU(CAR_BRAKE_FRAMES, car);
    if (frames > 0 && 0.1 < (double)aero_car_f32(rdram, car, CAR_FORWARD_SPEED)) {
        aero_guest_store_f32(rdram, car, CAR_FORWARD_DRAG, ease_brake(rdram, car, braking_drag(rdram, car, frames)));
        MEM_B(CAR_BOOST_TIMER, car) = 0;
    } else {
        aero_guest_store_f32(rdram, car, CAR_FORWARD_DRAG, car_setting(rdram, car, SETTINGS_FORWARD_DRAG));
    }
}

void aero_update_car_drag(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x18 };
    const gpr car = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    update_side_drag(rdram, ctx, car);
    update_forward_drag(rdram, ctx, car);
    ctx->r29 = caller_stack;
}

static AeroVector add_scaled(AeroVector sum, AeroVector direction, float amount) {
    return (AeroVector){sum.x + direction.x * amount, sum.y + direction.y * amount, sum.z + direction.z * amount};
}

static void push(uint8_t* rdram, gpr car, AeroMotion* motion, int32_t direction, float amount) {
    motion->force = add_scaled(motion->force, aero_guest_load_vector(rdram, car, direction), amount);
}

static float weighted(float ratio) {
    return (float)((double)ratio * CAR_WEIGHT);
}

static AeroVector add_weighted(AeroVector sum, AeroVector direction, double weight) {
    return (AeroVector){(float)((double)sum.x + (double)direction.x * weight),
                        (float)((double)sum.y + (double)direction.y * weight),
                        (float)((double)sum.z + (double)direction.z * weight)};
}

static float rank_thrust_scale(uint8_t* rdram, gpr car) {
    const int32_t rank = MEM_BU(CAR_RANK, car);
    if (car == CARS || rank < MEM_BU(CAR_RANK, CARS)) return 1.0f;
    const float behind = (float)(rank - 1) / 8.0f;
    return (float)((double)behind * 0.9 + 0.98 * (double)(1.0f - behind));
}

static float thrust_scale(uint8_t* rdram, gpr car) {
    switch (MEM_BU(SETUP_MODE, RACE_SETUP)) {
    case RACE_MODE_SINGLE_RACE:
    case RACE_MODE_CHAMPIONSHIP:
    case RACE_MODE_ATTRACT_DEMO:
    case RACE_MODE_RECORDED_DEMO: return rank_thrust_scale(rdram, car);
    case RACE_MODE_VERSUS:
        return MEM_BU(SETUP_HANDICAP, RACE_SETUP) == 1 && MEM_BU(CAR_RANK, car) >= 2 ? 1.1f : 1.0f;
    default: return 1.0f;
    }
}

static int keeps_thrust_on_ground(uint8_t* rdram, gpr car) {
    if (aero_is_car_in_tube(rdram, car)) return 1;
    if ((car_flags(rdram, car) & CAR_FLAG_BANKED) == 0) return 0;
    const double up = aero_car_f32(rdram, car, CAR_SUPPORT_PLANE + VECTOR_Y);
    return (up < 0.782608156 && 0.74895572 < up) || (up < 0.948323655 && 0.930417568 < up);
}

static float target_thrust(uint8_t* rdram, gpr car) {
    float thrust = car_setting(rdram, car, SETTINGS_THRUST);
    if (MEM_BU(CAR_AIR_BRAKE, car) != 0) thrust = (float)((double)thrust * 1.5);
    if ((car_flags(rdram, car) & CAR_FLAG_GROUNDED) == 0) return thrust;
    return (float)((double)thrust * (keeps_thrust_on_ground(rdram, car) ? 1.5 : 0.75));
}

static void run_boost(uint8_t* rdram, gpr car, float thrust) {
    aero_guest_store_f32(rdram, car, CAR_THRUST, thrust);
    if (!aero_sim_is_last_step()) return;
    MEM_B(CAR_BOOST_TIMER, car) = MEM_BU(CAR_BOOST_TIMER, car) - 1;
    float heat = aero_car_f32(rdram, car, CAR_HEAT) + car_setting(rdram, car, SETTINGS_HEAT_RATE);
    if (80.0f < heat) {
        MEM_B(CAR_BOOST_TIMER, car) = 0;
        heat = 500.0f;
    }
    aero_guest_store_f32(rdram, car, CAR_HEAT, heat);
}

static void cool_down(uint8_t* rdram, gpr car) {
    if (!aero_sim_is_last_step()) return;
    const float heat = aero_car_f32(rdram, car, CAR_HEAT);
    if (!(0.0f < heat)) return;
    float cooling = car_setting(rdram, car, SETTINGS_HEAT_RATE) * car_setting(rdram, car, SETTINGS_COOLING);
    if ((car_flags(rdram, car) & CAR_FLAG_OVER_WATER) != 0) cooling = cooling * 4.0f;
    const float cooled = heat - cooling;
    aero_guest_store_f32(rdram, car, CAR_HEAT, cooled < 0.0f ? 0.0f : cooled);
}

static float approach_partial_thrust(uint8_t* rdram, gpr car, float target) {
    float thrust = aero_car_f32(rdram, car, CAR_THRUST);
    if (thrust <= target) {
        thrust += aero_sim_amount(THRUST_RISE);
        if (target < thrust) thrust = target;
    } else {
        thrust -= aero_sim_amount(THRUST_FALL);
        if (thrust < target) thrust = target;
    }
    aero_guest_store_f32(rdram, car, CAR_THRUST, thrust);
    return thrust;
}

static float approach_thrust(uint8_t* rdram, gpr car, float target) {
    float thrust = aero_car_f32(rdram, car, CAR_THRUST);
    if (MEM_BU(CAR_ACCELERATING, car) != 0 && thrust <= target) {
        thrust = MEM_BU(CAR_AIR_BRAKE, car) != 0
                     ? (float)((double)thrust + THRUST_RISE_AIR / (double)aero_sim_step.count)
                     : thrust + aero_sim_amount(THRUST_RISE);
        if (target < thrust) thrust = target;
    } else {
        thrust = thrust - aero_sim_amount(THRUST_FALL);
        if (thrust < 0.0f) thrust = 0.0f;
    }
    aero_guest_store_f32(rdram, car, CAR_THRUST, thrust);
    return thrust;
}

static float update_thrust(uint8_t* rdram, gpr car) {
    float target = target_thrust(rdram, car);
    if (MEM_BU(CAR_BOOST_TIMER, car) > 0) {
        target = (float)((double)target * 4.0);
        run_boost(rdram, car, target);
    } else {
        cool_down(rdram, car);
        const float throttle = aero_analog_pedals(aero_car_player(rdram, car)).throttle;
        if (throttle < 1.0f && MEM_BU(CAR_ACCELERATING, car) != 0) {
            return approach_partial_thrust(rdram, car, target * throttle);
        }
    }
    return approach_thrust(rdram, car, target);
}

static void add_thrust(uint8_t* rdram, gpr car, AeroMotion* motion) {
    const float scale = thrust_scale(rdram, car);
    const float thrust = update_thrust(rdram, car);
    const AeroVector forward = aero_guest_load_vector(rdram, car, CAR_FORWARD_AXIS);
    motion->force = add_weighted(motion->force, forward, (double)(thrust * scale) * CAR_WEIGHT);
    const int is_slow = (double)aero_car_f32(rdram, car, CAR_FORWARD_SPEED) <= 1.0;
    if (is_slow && MEM_BU(CAR_BRAKE_FRAMES, car) != 0) {
        motion->force = add_weighted(motion->force, forward, -CAR_WEIGHT * aero_analog_pedals(aero_car_player(rdram, car)).brake);
    }
}

static float lift_ratio(uint8_t* rdram, gpr car, float pitch) {
    const double lift = aero_car_f32(rdram, car, CAR_LIFT_DRAG);
    const double speed = aero_car_f32(rdram, car, CAR_FORWARD_SPEED);
    const uint32_t flags = car_flags(rdram, car);
    const int is_pitched = pitch < 0.0f || 0.0f < pitch;
    if ((flags & CAR_FLAG_AT_SPEED) == 0) return (float)(is_pitched ? lift + lift : lift);
    if ((flags & CAR_FLAG_GROUNDED) == 0) {
        return (float)(lift * (speed * (MEM_BU(CAR_DRIFT_FRAMES, car) != 0 ? 0.577350269 : 0.267949192)));
    }
    if (pitch < 0.0f) return (float)(lift * (speed * 0.363970234));
    return (float)(0.0f < pitch ? lift * 0.9 : lift);
}

static void add_pitch_lift(uint8_t* rdram, gpr car, AeroMotion* motion) {
    const float pitch = aero_car_f32(rdram, car, CAR_PITCH);
    const float input = (float)((double)-pitch / 20.0);
    push(rdram, car, motion, CAR_UP_AXIS, weighted(lift_ratio(rdram, car, pitch) * input));
}

static void add_hover(uint8_t* rdram, gpr car, AeroMotion* motion) {
    if ((car_flags(rdram, car) & CAR_FLAG_GROUNDED) == 0) return;
    float clearance = aero_car_f32(rdram, car, CAR_CLEARANCE);
    if (1.8 < (double)clearance) clearance = 1.8f;
    else if (clearance < 0.0f) clearance = 0.0f;
    const float support = (float)((1.8 - (double)clearance) * CAR_WEIGHT);
    const float lift = (float)((double)support / (1.8 - (double)aero_car_f32(rdram, car, CAR_HOVER_HEIGHT)));
    push(rdram, car, motion, CAR_SUPPORT_PLANE, lift);
    const float rise = aero_dot(aero_guest_load_vector(rdram, car, CAR_SUPPORT_PLANE),
                                aero_guest_load_vector(rdram, car, CAR_VELOCITY));
    push(rdram, car, motion, CAR_SUPPORT_PLANE, weighted(-rise * aero_car_f32(rdram, car, CAR_HOVER_DAMPING)));
}

static void add_righting_torque(uint8_t* rdram, gpr car, AeroMotion* motion) {
    const float strength = aero_is_car_in_tube(rdram, car) ? 200.0f : 100.0f;
    const float turn_rate = aero_car_f32(rdram, car, CAR_YAW_CORRECTION);
    AeroVector* torque = &motion->torque;
    torque->x = torque->x + aero_car_f32(rdram, car, CAR_PITCH_ANGLE) * strength;
    torque->z = torque->z + aero_car_f32(rdram, car, CAR_ROLL_ANGLE) * strength;
    if (turn_rate != 0.0f) torque->y = torque->y + aero_car_f32(rdram, car, CAR_YAW_ANGLE) * strength * turn_rate;
    *torque = add_scaled(*torque, aero_guest_load_vector(rdram, car, CAR_SPIN), -20.0f);
}

static void add_drag(uint8_t* rdram, gpr car, AeroMotion* motion) {
    const uint32_t flags = car_flags(rdram, car);
    const float speed = aero_car_f32(rdram, car, CAR_FORWARD_SPEED);
    const float side = weighted(-aero_car_f32(rdram, car, CAR_SIDE_DRAG) * aero_car_f32(rdram, car, CAR_SIDE_SPEED));
    float forward = weighted(-aero_car_f32(rdram, car, CAR_FORWARD_DRAG) * speed);
    if ((double)speed < 0.0) forward = (float)((double)forward * 8.91);
    push(rdram, car, motion, CAR_SIDE_AXIS, side);
    push(rdram, car, motion, CAR_FORWARD_AXIS, forward);
    if ((flags & CAR_FLAG_GROUNDED) != 0 || (flags & CAR_FLAG_AT_SPEED) == 0) return;
    const float rise = -aero_car_f32(rdram, car, CAR_LIFT_DRAG) * aero_car_f32(rdram, car, CAR_RISE_SPEED);
    push(rdram, car, motion, CAR_UP_AXIS, weighted(rise));
}

static float limit_magnitude(float value, float limit) {
    if (limit < value) return limit;
    return value < -limit ? -limit : value;
}

static float steer_strength(uint8_t* rdram, gpr car) {
    const float speed = aero_car_f32(rdram, car, CAR_FORWARD_SPEED);
    const float strength = speed < 8.0f ? (float)((double)(8.0f - speed) * 3.75 * 90.0 / 30.0)
                                        : (0.0f <= speed ? speed : -speed) * 90.0f / 30.0f;
    return limit_magnitude(strength, car_setting(rdram, car, SETTINGS_STEER_LIMIT));
}

static void add_steering_torque(uint8_t* rdram, gpr car, AeroMotion* motion) {
    const float steer = (float)((double)aero_car_f32(rdram, car, CAR_STEER) / 20.0);
    const uint8_t drift = MEM_BU(CAR_DRIFT_FRAMES, car);
    float torque = (float)((double)steer_strength(rdram, car) * ((double)steer * 20.0));
    if (drift != 0) {
        const float gain = car_setting(rdram, car, SETTINGS_DRIFT_STEER) * (float)drift;
        torque = (float)((double)torque * ((double)gain / 10.0));
    }
    motion->torque.y = motion->torque.y - torque;
}

static void add_cornering_force(uint8_t* rdram, gpr car, AeroMotion* motion) {
    float speed = (float)((double)aero_car_f32(rdram, car, CAR_FORWARD_SPEED) * 0.3333333333333333);
    if (10.0 < (double)speed) speed = 10.0f;
    const float steer = (float)((double)limit_magnitude(-aero_car_f32(rdram, car, CAR_STEER), 10.0f) / 10.0);
    push(rdram, car, motion, CAR_SIDE_AXIS, weighted(aero_car_f32(rdram, car, CAR_SIDE_DRAG) * speed * steer));
}

static void add_wall_push(uint8_t* rdram, gpr car, AeroMotion* motion) {
    if (!aero_sim_is_first_step()) return;
    const uint32_t flags = car_flags(rdram, car);
    if (has_wall_contact(rdram, car)) {
        const float strength = 1029.6982f;
        const int is_wrecked = (flags & CAR_FLAG_WRECKED) != 0;
        push(rdram, car, motion, CAR_WALL_NORMAL,
             aero_sim_impulse(is_wrecked ? (float)((double)strength * 3.0) : strength));
    } else if ((flags >> CAR_OTHER_CAR_CONTACT_SHIFT & CAR_CONTACT_MASK) != 0) {
        push(rdram, car, motion, CAR_OTHER_CAR_NORMAL, aero_sim_impulse(514.8491f));
    } else if ((flags & CAR_FLAG_AT_BOUNDARY) != 0) {
        push(rdram, car, motion, CAR_BOUNDARY_NORMAL, aero_sim_impulse(257.42456f));
    }
}

static double arcsine(float sine) {
    return aero_arctangent(sine / sqrtf(1.0f - sine * sine));
}

static float wall_turn(uint8_t* rdram, gpr car, AeroVector along) {
    const float facing = aero_dot(aero_guest_load_vector(rdram, car, CAR_FORWARD_AXIS), along);
    const float sideways = aero_dot(aero_guest_load_vector(rdram, car, CAR_SIDE_AXIS), along);
    if (0.5 < (double)facing) {
        const float angle = (float)(QUARTER_TURN - (QUARTER_TURN - arcsine(aero_clamp_unit(sideways))));
        return (float)((double)angle * 1.2732395447351628);
    }
    if ((double)facing < -0.5) {
        const float angle = (float)((QUARTER_TURN - arcsine(aero_clamp_unit(sideways))) - QUARTER_TURN);
        return (float)((double)angle * 1.2732395447351628);
    }
    return -aero_car_f32(rdram, car, CAR_STEER) / 20.0f;
}

static void add_wall_turn(uint8_t* rdram, gpr car, AeroMotion* motion) {
    if (!aero_sim_is_first_step()) return;
    if (!has_wall_contact(rdram, car) && (car_flags(rdram, car) & CAR_FLAG_AT_BOUNDARY) == 0) return;
    const AeroVector normal = aero_guest_load_vector(rdram, car, CAR_TRACK_NORMAL);
    const AeroVector up = aero_guest_load_vector(rdram, car, CAR_UP_AXIS);
    const double incline = aero_dot(normal, up);
    if (!(incline < 0.5 && -0.5 < incline)) return;
    AeroVector along = aero_cross(normal, up);
    const float length = sqrtf(aero_dot(along, along));
    if (length == 0.0f) return;
    along = (AeroVector){along.x / length, along.y / length, along.z / length};
    const float turn = aero_clamp_unit(wall_turn(rdram, car, along));
    motion->torque.y = motion->torque.y + aero_sim_impulse((float)((double)turn * 20.0 * 360.0));
}

void aero_apply_car_forces(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0xC8, TORQUE = 0xB0, FORCE = 0xBC };
    const gpr car = ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr force = ADD32(ctx->r29, FORCE);
    const gpr torque = ADD32(ctx->r29, TORQUE);
    const uint32_t flags = car_flags(rdram, car);
    AeroMotion motion = {{0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}};
    if ((flags & CAR_FLAG_GROUNDED) != 0 || (flags & CAR_FLAG_AT_SPEED) == 0) motion.force.y = (float)-CAR_WEIGHT;
    add_thrust(rdram, car, &motion);
    add_pitch_lift(rdram, car, &motion);
    add_hover(rdram, car, &motion);
    add_righting_torque(rdram, car, &motion);
    add_drag(rdram, car, &motion);
    add_steering_torque(rdram, car, &motion);
    add_cornering_force(rdram, car, &motion);
    add_wall_push(rdram, car, &motion);
    add_wall_turn(rdram, car, &motion);
    aero_store_vector(rdram, force, motion.force);
    aero_store_vector(rdram, torque, motion.torque);
    aero_car_call(rdram, ctx, AERO_ENTRY(aero_step_car_attitude), car);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_integrate_car_motion), car, force, torque, ctx->r7);
    ctx->r29 = caller_stack;
}

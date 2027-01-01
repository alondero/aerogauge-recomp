#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "aero_car_state.h"
#include "aero_port_seams.h"
#include "aero_race.h"

enum {
    RAM_BYTES = 0x800000,
    STACK = 0x3F0000,
    SETTINGS = 0x501000,
    WAYPOINTS = 0x510000,
    FORCE = 0x520000,
    TORQUE = 0x520010,
    PLANE = 0x520020,
    SPHERE = 0x520030,
    VELOCITY = 0x520040,

    UPDATE_CAR = 0x80058114,
    CONTROLS = 0x80500000,
    SUPPORT_PLANE = 0x80058CDC,
    COLLIDE = 0x8005EAF0,
    STAY_INSIDE = 0x8005FAE0,
    CAR_CONTACT = 0x80060790,
    ADVANCE = 0x8005A6FC,
    MEASURE_SPEED = 0x8005A878,
    PLACE_MODEL = 0x80059DB0,
    LIGHT_CAR = 0x8005D260,
};

static uint8_t memory[RAM_BYTES];
static uint8_t* const rdram = memory;
static recomp_context context;
static int steps_per_frame = 1, failures;
static unsigned updates, inputs, placements, lights, advances, haptic_ticks, damage_ticks, collisions;
static uint32_t wall_script, advance_script;
static float damage_taken;

recomp_func_t aero_update_car, aero_update_race_cars, aero_apply_car_forces, aero_update_car_drag,
    aero_integrate_car_motion, aero_step_car_attitude, aero_keep_above_plane, aero_approach_in_steps,
    aero_approach_by_ratio, aero_measure_car_speed;

int aero_sim_steps_per_frame(void) { return steps_per_frame; }
int aero_turbo_boost_start(uint8_t* ram, gpr car) { (void)ram; (void)car; return 0; }
void aero_haptics_race_tick(uint8_t* ram, gpr car) { (void)ram; (void)car; ++haptic_ticks; }
void aero_craft_light_published(uint8_t* ram, gpr car, gpr light) { (void)ram; (void)car; (void)light; }
float aero_cheat_damage(uint8_t* ram, gpr car, float collision) {
    (void)ram; (void)car;
    ++damage_ticks;
    damage_taken += collision;
    return collision;
}

static gpr at(uint32_t offset) { return (gpr)(int32_t)(0x80000000u + offset); }
static void put(gpr base, int32_t offset, float value) { aero_guest_store_f32(rdram, base, offset, value); }
static float get(gpr base, int32_t offset) { return aero_guest_load_f32(rdram, base, offset); }

static void expect(int condition, const char* what) {
    if (condition) return;
    fprintf(stderr, "FAIL at %d steps: %s\n", steps_per_frame, what);
    ++failures;
}

static void ignore(uint8_t* ram, recomp_context* ctx) { (void)ram; ctx->r2 = 0; }
static void normalize(uint8_t* ram, recomp_context* ctx) { (void)ram; (void)ctx; }
static void square_root(uint8_t* ram, recomp_context* ctx) { (void)ram; ctx->f0.fl = sqrtf(ctx->f12.fl); }
static void project(uint8_t* ram, recomp_context* ctx) { (void)ram; ctx->f0.fl = 1.0f; }
static void count_input(uint8_t* ram, recomp_context* ctx) { (void)ram; (void)ctx; ++inputs; }
static void count_placement(uint8_t* ram, recomp_context* ctx) { (void)ram; (void)ctx; ++placements; }
static void count_light(uint8_t* ram, recomp_context* ctx) { (void)ram; (void)ctx; ++lights; }
static void count_update(uint8_t* ram, recomp_context* ctx) {
    ++updates;
    aero_update_car(ram, ctx);
}
static void support(uint8_t* ram, recomp_context* ctx) { (void)ram; ctx->r2 = 1; }
static void slow_down(uint8_t* ram, recomp_context* ctx) { (void)ram; put(ctx->r4, CAR_SPEED, 10.0f); }
static void advance(uint8_t* ram, recomp_context* ctx) {
    (void)ram;
    ctx->r2 = advance_script >> (4 * advances++) & 0xF;
}
static void collide(uint8_t* ram, recomp_context* ctx) {
    (void)ram;
    const uint32_t level = wall_script >> (4 * collisions++) & 0xF;
    aero_guest_store_vector(rdram, ctx->r4, CAR_WALL_NORMAL, (AeroVector){level != 0 ? 1.0f : 0.0f, 0.0f, 0.0f});
    ctx->r2 = level;
}

recomp_func_t* get_function(int32_t address) {
    switch ((uint32_t)address) {
    case UPDATE_CAR: return count_update;
    case CONTROLS: return count_input;
    case SUPPORT_PLANE: return support;
    case COLLIDE: return collide;
    case ADVANCE: return advance;
    case MEASURE_SPEED: return slow_down;
    case PLACE_MODEL: return count_placement;
    case LIGHT_CAR: return count_light;
    case 0x80009620u: return project;
    case 0x8006ADF0u: return square_root;
    case 0x80025320u:
    case 0x80024240u: return normalize;
    case 0x800254F0u: return aero_approach_in_steps;
    case 0x80025578u: return aero_approach_by_ratio;
    case 0x8005C1A0u: return aero_integrate_car_motion;
    case 0x8005BDA0u: return aero_step_car_attitude;
    default: return ignore;
    }
}

static void call(recomp_func_t* function, gpr a0, gpr a1, gpr a2, gpr a3) {
    context.f_odd = &context.f0.u32h;
    context.r4 = a0;
    context.r5 = a1;
    context.r6 = a2;
    context.r7 = a3;
    context.r29 = at(STACK);
    function(rdram, &context);
}

static void reset(int steps) {
    memset(memory, 0, sizeof(memory));
    steps_per_frame = steps;
    updates = inputs = placements = lights = advances = haptic_ticks = damage_ticks = collisions = 0;
    wall_script = advance_script = 0;
    damage_taken = 0.0f;
    const gpr car = CARS;
    MEM_B(SETUP_MODE, RACE_SETUP) = RACE_MODE_SINGLE_RACE;
    MEM_B(RACE_CAR_COUNT, RACE_STATE) = 1;
    MEM_W(CAR_SETTINGS, car) = (int32_t)at(SETTINGS);
    MEM_W(CAR_WAYPOINTS, car) = (int32_t)at(WAYPOINTS);
    MEM_W(CAR_WAYPOINT_RECORD, car) = (int32_t)at(WAYPOINTS);
    MEM_W(CAR_INPUT_CALLBACK, car) = (int32_t)CONTROLS;
    put(at(SETTINGS), 0x00, 200.0f);
    put(at(SETTINGS), SETTINGS_FORWARD_DRAG, 0.02f);
    put(at(SETTINGS), SETTINGS_THRUST, 1.0f);
    put(at(SETTINGS), 0x0C, 100.0f);
    put(at(SETTINGS), SETTINGS_STEER_LIMIT, 40.0f);
    put(at(SETTINGS), SETTINGS_SIDE_DRAG, 0.1f);
    put(at(SETTINGS), SETTINGS_HEAT_RATE, 1.0f);
    put(at(SETTINGS), SETTINGS_COOLING, 0.5f);
    put(at(SETTINGS), 0x2C, 0.9f);
    put(car, CAR_SIDE_AXIS, 1.0f);
    put(car, CAR_UP_AXIS + 4, 1.0f);
    put(car, CAR_FORWARD_AXIS + 8, 1.0f);
    put(car, CAR_SIDE_DRAG, 0.05f);
}

static void drive_frame(void) {
    const gpr car = CARS;
    for (aero_sim_begin_frame(steps_per_frame);; aero_sim_next_step()) {
        call(aero_update_car_drag, car, 0, 0, 0);
        call(aero_apply_car_forces, car, 0, 0, 0);
        call(aero_measure_car_speed, car, 0, 0, 0);
        if (aero_sim_is_last_step()) break;
    }
    aero_sim_begin_frame(1);
}

typedef struct { float speed, side_drag, spin, lean, heat, pushed; int boost_frames; } Drive;

static Drive drive(int steps) {
    const gpr car = CARS;
    Drive result = {0};
    reset(steps);
    MEM_W(CAR_FLAGS, car) = (int32_t)CAR_FLAG_AT_SPEED;
    MEM_B(CAR_ACCELERATING, car) = 1;
    put(car, CAR_STEER, 2.0f);
    for (int frame = 0; frame < 90; ++frame) drive_frame();
    MEM_B(CAR_BOOST_TIMER, car) = 20;
    while (MEM_BU(CAR_BOOST_TIMER, car) != 0) {
        drive_frame();
        ++result.boost_frames;
    }
    result.heat = get(car, CAR_HEAT);
    result.speed = get(car, CAR_FORWARD_SPEED);
    result.side_drag = get(car, CAR_SIDE_DRAG);
    result.spin = get(car, CAR_SPIN + 4);
    result.lean = get(car, CAR_LEAN);

    reset(steps);
    MEM_W(CAR_FLAGS, car) = (int32_t)(CAR_FLAG_AT_SPEED | 1u << 26);
    put(car, CAR_WALL_NORMAL, 1.0f);
    drive_frame();
    result.pushed = get(car, CAR_VELOCITY);
    return result;
}

static int near(float value, float retail, float tolerance) {
    return fabsf(value - retail) <= tolerance * fabsf(retail);
}

static void check_driving(void) {
    const Drive retail = drive(1);
    expect(retail.speed > 20.0f && retail.boost_frames == 20 && retail.heat == 20.0f, "retail drive is meaningful");
    expect(retail.pushed > 20.0f && fabsf(retail.spin) > 1.0f, "retail contact and steering are meaningful");
    for (int steps = 2; steps <= 4; steps *= 2) {
        const Drive finer = drive(steps);
        expect(near(finer.speed, retail.speed, 0.03f), "speed after three seconds and a boost");
        expect(near(finer.side_drag, retail.side_drag, 0.001f), "side drag");
        expect(near(finer.spin, retail.spin, 0.03f), "turn rate");
        expect(near(finer.lean, retail.lean, 0.03f), "lean");
        expect(finer.boost_frames == retail.boost_frames && finer.heat == retail.heat, "boost length and heat");
        expect(near(finer.pushed, retail.pushed, 0.1f), "one wall push a frame");
    }
}

static void check_approaches(void) {
    for (int steps = 1; steps <= 4; steps *= 2) {
        reset(steps);
        const gpr value = at(FORCE);
        put(value, 0, 10.0f);
        for (aero_sim_begin_frame(steps);; aero_sim_next_step()) {
            aero_sim_approach(rdram, &context, value, 20.0f, 5);
            if (aero_sim_is_last_step()) break;
        }
        expect(near(get(value, 0), 12.0f, 1e-6f), "an approach covers the same share of a frame");
        expect(near((float)pow(1.0 + aero_sim_growth(-0.2), steps), 0.8f, 1e-6f), "growth compounds to a frame");
    }
    aero_sim_begin_frame(3);
    expect(aero_sim_step.count == 1, "an unsupported step count runs at the retail rate");
    aero_sim_begin_frame(1);
}

static void check_plane(void) {
    for (int steps = 1; steps <= 4; steps *= 2) {
        reset(steps);
        put(at(PLANE), 4, 1.0f);
        put(at(SPHERE), 4, 0.5f);
        put(at(SPHERE), PLANE_DISTANCE, 1.0f);
        aero_sim_begin_frame(steps);
        call(aero_keep_above_plane, at(PLANE), at(SPHERE), at(VELOCITY), 0);
        expect(context.r2 == 1 && near(get(at(VELOCITY), 4), 15.3f, 0.001f), "leaving a plane takes one frame");
        aero_sim_begin_frame(1);
    }
}

static void check_frames(void) {
    const gpr car = CARS;
    for (int steps = 1; steps <= 4; steps *= 2) {
        reset(steps);
        call(aero_update_race_cars, 0, 0, 0, 0);
        expect(updates == (unsigned)steps && placements == (unsigned)steps, "cars move on every step");
        expect(inputs == 1 && lights == 1 && haptic_ticks == 1 && damage_ticks == 1, "frame work runs once");
        expect(aero_sim_step.count == 1 && aero_sim_step.index == 0, "the retail step is restored");

        reset(steps);
        MEM_B(SETUP_MODE, RACE_SETUP) = RACE_MODE_TIME_ATTACK;
        call(aero_update_race_cars, 0, 0, 0, 0);
        expect(updates == 1, "time trials keep the retail rate");

        reset(steps);
        wall_script = 0x3;
        put(car, CAR_SPEED, 100.0f);
        put(car, CAR_FORWARD_AXIS + 8, 0.0f);
        call(aero_update_race_cars, 0, 0, 0, 0);
        expect(((uint32_t)MEM_W(CAR_FLAGS, car) >> 26 & 7) == 3, "a hit on the first step lasts the frame");
        expect(get(car, CAR_WALL_NORMAL) == 1.0f, "and keeps its normal");
        expect(get(car, CAR_IMPACT_SPEED) == 100.0f, "and its impact speed");
        expect(near(get(car, CAR_COLLISION_DAMAGE), damage_taken, 0.0f) && damage_taken > 0.0f, "and its damage");
        wall_script = 0;
        call(aero_update_race_cars, 0, 0, 0, 0);
        expect(((uint32_t)MEM_W(CAR_FLAGS, car) >> 26 & 7) == 0, "a contact ends with the next frame");

        reset(steps);
        advance_script = 0x1111;
        call(aero_update_race_cars, 0, 0, 0, 0);
        expect(advances == 1 && (MEM_BU(CAR_UPDATE_FLAGS, car) & CAR_UPDATE_NEW_WAYPOINT) != 0, "a car changes section once a frame");
    }
}

int main(void) {
    check_driving();
    check_approaches();
    check_plane();
    check_frames();
    if (failures == 0) puts("simulation rate tests passed");
    return failures != 0;
}

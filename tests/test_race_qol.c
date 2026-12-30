#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "aero_camera_effects.h"
#include "aero_car_state.h"
#include "aero_championship_layout.h"
#include "aero_course_record_layout.h"
#include "aero_menu_carousel.h"
#include "aero_race.h"
#include "aero_race_options.h"
#include "aero_settings.h"
#include "../src/aero_savestate.c"

enum { RAM_BYTES = 0x800000, STACK = 0x3F0000, NO_CRAFT = -1, LAP_MICROSECONDS = 60000000 };

static uint8_t memory[RAM_BYTES];
static uint8_t* const rdram = memory;
static recomp_context context;
static const char* scene;
static int failures;

recomp_func_t aero_setup_race_rules, aero_update_racer_lap, aero_update_camera_matrices, aero_map_vehicle_controls,
    aero_reset_championship, aero_clear_championship_rows, aero_step_steering, aero_step_pitch, aero_total_lap_times;


int aero_sim_steps_per_frame(void) { return 1; }

uint64_t osGetTime(void) { return 0; }

void ultramodern_relink_thread_contexts(uint8_t* ram) { (void)ram; }

static void expect(int condition, const char* what) {
    if (condition) return;
    fprintf(stderr, "FAIL (%s): %s\n", scene, what);
    ++failures;
}

static void ignore(uint8_t* ram, recomp_context* ctx) { (void)ram; (void)ctx; }

static void perspective(uint8_t* ram, recomp_context* ctx) {
    (void)ram;
    AeroMatrix matrix = {{{1.5f, 0, 0, 0}, {0, 2.0f, 0, 0}, {0, 0, -1.0f, -1.0f}, {0, 0, -2.0f, 0}}};
    aero_guest_store_matrix(rdram, ctx->r4, &matrix);
}

static void multiply_wide(uint8_t* ram, recomp_context* ctx) {
    (void)ram;
    const uint64_t left = (uint64_t)(uint32_t)ctx->r4 << 32 | (uint32_t)ctx->r5;
    const uint64_t product = left * ((uint64_t)(uint32_t)ctx->r6 << 32 | (uint32_t)ctx->r7);
    ctx->r2 = (int32_t)(product >> 32);
    ctx->r3 = (int32_t)product;
}

static void divide_wide(uint8_t* ram, recomp_context* ctx) {
    (void)ram;
    const uint64_t left = (uint64_t)(uint32_t)ctx->r4 << 32 | (uint32_t)ctx->r5;
    const uint64_t quotient = left / ((uint64_t)(uint32_t)ctx->r6 << 32 | (uint32_t)ctx->r7);
    ctx->r2 = (int32_t)(quotient >> 32);
    ctx->r3 = (int32_t)quotient;
}

recomp_func_t* get_function(int32_t address) {
    const uint32_t entry = (uint32_t)address;
    if (entry == AERO_ENTRY(guPerspectiveF)) return perspective;
    if (entry == AERO_ENTRY(aero_multiply_u64)) return multiply_wide;
    if (entry == AERO_ENTRY(aero_divide_u64)) return divide_wide;
    if (entry == AERO_ENTRY(aero_reset_championship)) return aero_reset_championship;
    if (entry == AERO_ENTRY(aero_clear_championship_rows)) return aero_clear_championship_rows;
    if (entry == AERO_ENTRY(aero_step_steering)) return aero_step_steering;
    if (entry == AERO_ENTRY(aero_step_pitch)) return aero_step_pitch;
    return ignore;
}

static void call(recomp_func_t* function, gpr a0, gpr a1, gpr a2, gpr a3) {
    context.f_odd = &context.f0.u32h;
    context.r4 = a0;
    context.r5 = a1;
    context.r6 = a2;
    context.r7 = a3;
    context.r29 = (gpr)(int32_t)(0x80000000u + STACK);
    function(rdram, &context);
}

static void set_option(const char* name, const char* value) {
#ifdef _WIN32
    _putenv_s(name, value);
#else
    setenv(name, value, 1);
#endif
    aero_settings_reload();
}

static void start(int32_t mode, int32_t course) {
    memset(memory, 0, sizeof(memory));
    static const int8_t laps[] = {3, 3, 3, 2, 2, 5};
    for (int i = 0; i < 6; ++i) MEM_B(i, COURSE_LAP_COUNTS) = laps[i];
    MEM_B(SETUP_MODE, RACE_SETUP) = (int8_t)mode;
    MEM_B(SETUP_COURSE, RACE_SETUP) = (int8_t)course;
    MEM_B(SETUP_CRAFT, RACE_SETUP) = 3;
    MEM_W(U64_LOW, COUNTER_CLOCK_RATE) = 46875000;
    GLOBAL_W(RANDOM_STATE) = 12345;
    GLOBAL_W(SCENE_CURRENT) = SCENE_RACE;
    GLOBAL_W(SCENE_REQUESTED) = SCENE_RACE;
}

static void check_grid(int32_t mode, int32_t position) {
    int seen[16] = {0}, player_rows = 0;
    for (int row = 0; row < RACER_COUNT; ++row) {
        const int32_t craft = POINTEE_B(ADD32(RIVAL_ROSTER, row));
        const int32_t order = POINTEE_B(ADD32(RACE_ORDER, row));
        if (craft == NO_CRAFT) {
            ++player_rows;
            expect(row == position - 1 && order == 3, "the player's row matches the start position");
            continue;
        }
        expect(craft > 0 && craft < 10 && craft != 3, "a rival never drives the player's craft");
        expect(order == craft, "the race order lists the rival on that row");
        if (craft > 0 && craft < 16) expect(seen[craft]++ == 0, "every rival drives a different craft");
    }
    expect(player_rows == 1, "the player has one place on the grid");
    call(aero_setup_race_rules, 0, 0, 0, 0);
    expect(MEM_B(RACE_CAR_COUNT, RACE_STATE) == RACER_COUNT, "the race starts with eight cars");
    expect(aero_race_mode(rdram) == mode, "the race itself starts, not qualifying");
}

static void test_skip_qualifying(void) {
    scene = "skip qualifying";
    set_option("AERO_SKIP_QUALIFYING", "off");
    start(RACE_MODE_SINGLE_QUALIFYING, 0);
    static uint8_t before[RAM_BYTES];
    memcpy(before, memory, sizeof(memory));
    expect(!aero_skip_qualifying(rdram, &context) && memcmp(before, memory, sizeof(memory)) == 0,
           "off leaves memory alone");

    set_option("AERO_SKIP_QUALIFYING", "midpack");
    for (int32_t mode = 0; mode < RACE_MODE_COUNT; ++mode) {
        if (mode == RACE_MODE_SINGLE_QUALIFYING || mode == RACE_MODE_CHAMPIONSHIP_QUALIFYING) continue;
        start(mode, 0);
        expect(!aero_skip_qualifying(rdram, &context) && aero_race_mode(rdram) == mode, "other modes are untouched");
    }
    start(RACE_MODE_SINGLE_QUALIFYING, 2);
    call(ignore, 0, 0, 0, 0);
    expect(aero_skip_qualifying(rdram, &context), "a single race skips qualifying");
    expect(MEM_B(SETUP_START_POSITION, RACE_SETUP) == 4, "mid pack starts fourth");
    check_grid(RACE_MODE_SINGLE_RACE, 4);

    set_option("AERO_SKIP_QUALIFYING", "pole");
    for (int32_t course = 0; course < 6; ++course) {
        start(RACE_MODE_CHAMPIONSHIP_QUALIFYING, course);
        expect(aero_skip_qualifying(rdram, &context), "a championship round skips qualifying");
        check_grid(RACE_MODE_CHAMPIONSHIP, 1);
        expect(MEM_BU(CRAFT_PRESENT, ADD32(CRAFT_POINTS, 3)) == 1, "the player takes part in the championship");
        if (course == 0) continue;
        MEM_B(SETUP_MODE, RACE_SETUP) = RACE_MODE_CHAMPIONSHIP_QUALIFYING;
        MEM_B(CRAFT_TOTAL, ADD32(CRAFT_POINTS, 3)) = 9;
        aero_skip_qualifying(rdram, &context);
        expect(MEM_BU(CRAFT_TOTAL, ADD32(CRAFT_POINTS, 3)) == 9, "later rounds keep championship points");
        check_grid(RACE_MODE_CHAMPIONSHIP, 1);
    }

    set_option("AERO_SKIP_QUALIFYING", "randomgrid");
    unsigned places = 0;
    for (int seed = 0; seed < 200; ++seed) {
        start(RACE_MODE_SINGLE_QUALIFYING, 0);
        GLOBAL_W(RANDOM_STATE) = (int32_t)((uint32_t)seed * 0x9E3779B1u);
        aero_skip_qualifying(rdram, &context);
        const int32_t position = MEM_B(SETUP_START_POSITION, RACE_SETUP);
        expect(position >= 1 && position <= RACER_COUNT, "a random start is on the grid");
        places |= 1u << position;
        check_grid(RACE_MODE_SINGLE_RACE, position);
    }
    expect(places == 0x1FE, "a random start can be any of the eight places");
    set_option("AERO_SKIP_QUALIFYING", "off");
}

static void drive_laps(int32_t laps, const uint32_t* times) {
    const gpr racer = aero_racer(0);
    const gpr car = CARS;
    MEM_W(CAR_WAYPOINTS, car) = (int32_t)0x80510000u;
    for (int32_t lap = 0; lap <= laps; ++lap) {
        MEM_B(RACE_LAST_WAYPOINT, RACE_STATE) = 9;
        MEM_B(RACER_WAYPOINT, racer) = 9;
        MEM_H(CAR_WAYPOINT, car) = 10;
        const uint64_t cycles = lap == 0 ? 0 : (uint64_t)times[lap - 1] * 3000 / 64;
        MEM_W(0, FRAME_CYCLES) = (int32_t)(cycles >> 32);
        MEM_W(U64_LOW, FRAME_CYCLES) = (int32_t)cycles;
        call(aero_update_racer_lap, car, racer, 0, 0);
        expect(MEM_BU(RACER_LAP, racer) == lap + 1, "crossing the line starts the next lap");
    }
}

static void test_custom_laps(void) {
    scene = "custom laps";
    static uint32_t times[20];
    uint32_t total = 0;
    for (int i = 0; i < 20; ++i) times[i] = LAP_MICROSECONDS + (uint32_t)i * 1000000u;
    times[2] = LAP_MICROSECONDS - 5000000;
    static const int counts[] = {1, 5, 6, 7, 20};
    for (int i = 0; i < 5; ++i) {
        const int count = counts[i];
        char text[8];
        snprintf(text, sizeof(text), "%d", count);
        set_option("AERO_CUSTOM_LAP_COUNT", text);
        start(RACE_MODE_SINGLE_RACE, 0);
        call(aero_setup_race_rules, 0, 0, 0, 0);
        expect(MEM_B(RACE_LAPS, RACE_STATE) == count, "the race uses the chosen lap count");
        expect((uint32_t)MEM_W(RACE_TIME_LIMIT, RACE_STATE) >= (uint32_t)count * LAP_MICROSECONDS - 100,
               "a long race is not cut short by the time limit");
        MEM_W(RACE_TIME_LIMIT, RACE_STATE) = -1;
        drive_laps(count, times);
        total = 0;
        for (int lap = 0; lap < count; ++lap) total += times[lap];
        const uint32_t recorded = (uint32_t)MEM_W(RACER_TOTAL_TIME, aero_racer(0));
        expect(recorded <= total && total - recorded < 20000, "every lap counts towards the race time");
        expect(MEM_BU(RACER_LAP, aero_racer(1)) == 0, "a long race never writes into the next racer");
        expect(aero_race_shown_lap(count, count + 1) <= AERO_LAPS_SHOWN + 1, "results never index past their tables");
        if (count > AERO_LAPS_KEPT + 3) {
            const uint32_t best = aero_race_best_dropped_lap();
            expect(best + 2000 >= times[2] && best <= times[2] + 2000, "a best lap that scrolled away is remembered");
        }
    }
    set_option("AERO_CUSTOM_LAP_COUNT", "5");
    static const int32_t untouched[] = {RACE_MODE_TIME_ATTACK, RACE_MODE_SINGLE_QUALIFYING, RACE_MODE_REPLAY,
                                        RACE_MODE_ATTRACT_DEMO};
    static const int8_t expected[] = {3, 2, 3, 5};
    for (int i = 0; i < 4; ++i) {
        start(untouched[i], 0);
        call(aero_setup_race_rules, 0, 0, 0, 0);
        expect(MEM_B(RACE_LAPS, RACE_STATE) == expected[i] && !aero_race_is_custom_length(),
               "time trial, qualifying and demos keep their laps");
    }
    set_option("AERO_CUSTOM_LAP_COUNT", "0");
    start(RACE_MODE_SINGLE_RACE, 5);
    call(aero_setup_race_rules, 0, 0, 0, 0);
    expect(MEM_B(RACE_LAPS, RACE_STATE) == 5 && MEM_W(RACE_TIME_LIMIT, RACE_STATE) == 179999999,
           "off keeps the course's laps and time limit");
}

static float horizontal_scale(gpr camera) {
    MEM_W(SCENE_CAMERA_FIELD_OF_VIEW, camera) = 0x42A00000;
    aero_guest_store_vector(rdram, camera, SCENE_CAMERA_TARGET, (AeroVector){0, 0, -10});
    aero_guest_store_vector(rdram, camera, SCENE_CAMERA_UP, (AeroVector){0, 1, 0});
    call(aero_update_camera_matrices, camera, 0, 0, 0);
    return aero_guest_load_f32(rdram, camera, SCENE_CAMERA_PROJECTION);
}

static int32_t steer(int32_t stick) {
    enum { CONFIG = 0x500000 };
    MEM_W(STACK_ARGUMENT(4), (gpr)(int32_t)(0x80000000u + STACK)) = (int32_t)(0x80000000u + CONFIG);
    for (int i = 0; i < 60; ++i) call(aero_map_vehicle_controls, CARS, 0, stick, 0);
    return (int32_t)(MEM_HU(CAR_CONTROLS, CARS) >> CONTROLS_STEER_SHIFT & CONTROLS_STICK_MASK) - CONTROLS_STICK_LIMIT;
}

static void truncate_state(const char* from, const char* to, long removed, uint32_t version) {
    FILE* source = fopen(from, "rb");
    FILE* target = fopen(to, "wb");
    static uint8_t bytes[RAM_BYTES + 256];
    const size_t size = fread(bytes, 1, sizeof(bytes), source);
    memcpy(bytes + offsetof(state_header_t, version), &version, sizeof(version));
    fwrite(bytes, 1, size - (size_t)removed, target);
    fclose(source);
    fclose(target);
}

static void test_saved_lap(void) {
    scene = "save state";
    static const char saved[] = "race_qol_test.astate", older[] = "race_qol_test_v2.astate";
    static uint32_t times[20];
    for (int i = 0; i < 20; ++i) times[i] = LAP_MICROSECONDS + (uint32_t)i * 1000000u;
    set_option("AERO_CUSTOM_LAP_COUNT", "20");
    start(RACE_MODE_SINGLE_RACE, 0);
    aero_race_begin_options(rdram);
    expect(aero_race_best_dropped_lap() == 0, "a new race starts without a dropped lap");
    call(aero_setup_race_rules, 0, 0, 0, 0);
    MEM_W(RACE_TIME_LIMIT, RACE_STATE) = -1;
    drive_laps(20, times);
    const uint32_t best = aero_race_best_dropped_lap();
    expect(best != 0, "a long race drops laps");
    do_save(rdram, saved);
    aero_race_begin_options(rdram);
    do_load(rdram, saved);
    expect(aero_race_best_dropped_lap() == best, "a save state brings back its own best dropped lap");

    truncate_state(saved, older, (long)sizeof(uint32_t), STATE_VERSION_WITHOUT_DROPPED_LAP);
    do_load(rdram, older);
    expect(aero_race_best_dropped_lap() == 0, "an older state never keeps a lap from another race");
    aero_race_restore_options(rdram, best);
    truncate_state(saved, older, 1, STATE_VERSION);
    MEM_B(RACE_LAPS, RACE_STATE) = 7;
    do_load(rdram, older);
    expect(MEM_B(RACE_LAPS, RACE_STATE) == 7 && aero_race_best_dropped_lap() == best,
           "a cut-off state changes nothing");
    remove(saved);
    remove(older);
    set_option("AERO_CUSTOM_LAP_COUNT", "0");
}

static void test_mirror(void) {
    scene = "mirror";
    const gpr race_camera = CAMERAS + RACE_CAMERA_SCENE;
    const gpr hud_camera = (gpr)(int32_t)0x80600000u;
    set_option("AERO_MIRROR_MODE", "0");
    start(RACE_MODE_SINGLE_RACE, 0);
    aero_mirror_begin_race(rdram);
    expect(horizontal_scale(race_camera) == 1.5f, "off keeps the view");
    const int32_t right = steer(80);
    expect(right > 0 && steer(-80) == -right, "off keeps steering");
    expect(aero_mirror_pan(rdram, 20) == 20, "off keeps sounds");

    set_option("AERO_MIRROR_MODE", "1");
    expect(horizontal_scale(race_camera) == 1.5f, "a change waits for the next race");
    aero_mirror_begin_race(rdram);
    expect(horizontal_scale(race_camera) == -1.5f, "the race view is flipped");
    expect(horizontal_scale(hud_camera) == 1.5f, "other cameras are not");
    expect(steer(80) == -right, "steering follows the flipped view");
    expect(aero_mirror_pan(rdram, 20) == 107 && aero_mirror_pan(rdram, 107) == 20, "sounds change sides");
    for (int32_t camera = 0; camera < 5; ++camera) {
        const gpr view = ADD32(CAMERAS, camera * RACE_CAMERA_SIZE + RACE_CAMERA_SCENE);
        const gpr projection = ADD32(view, SCENE_CAMERA_PROJECTION);
        STORE_POINTEE_F32(projection, 1.5f);
        aero_mirror_camera(rdram, view, projection);
        const int shows_course = camera == 0 || camera == 2;
        expect(POINTEE_F32(projection) == (shows_course ? -1.5f : 1.5f), "only course cameras flip, not the needle");
    }
    MEM_B(SETUP_MODE, RACE_SETUP) = RACE_MODE_VERSUS;
    expect(aero_mirror_pan(rdram, 20) == 20, "split-screen sounds stay with their player");
    GLOBAL_W(SCENE_CURRENT) = SCENE_RACE + 1;
    expect(horizontal_scale(race_camera) == 1.5f, "menus are not flipped");
    for (int32_t mode = 0; mode < RACE_MODE_COUNT; ++mode) {
        start(mode, 0);
        aero_mirror_begin_race(rdram);
        const int raced = mode > RACE_MODE_TIME_ATTACK && mode <= RACE_MODE_VERSUS;
        expect(aero_mirror_active(rdram) == raced, "time trials, replays and demos are never mirrored");
    }
    set_option("AERO_MIRROR_MODE", "0");
}

static void test_unlock(void) {
    scene = "unlock";
    const gpr record = (gpr)(int32_t)0x80610000u, shown = (gpr)(int32_t)0x80620000u;
    for (int all = 0; all < 2; ++all) {
        set_option("AERO_UNLOCK_ALL", all ? "1" : "0");
        start(RACE_MODE_SINGLE_RACE, 0);
        MEM_W(0, record) = 0x5A5A;
        aero_load_unlocked(rdram, record, 0, shown, 10);
        int open = 0;
        for (int i = 0; i < 10; ++i) open += MEM_BU(i, shown);
        expect(all ? open == 10 : open == 5, "the menu offers what the option says");
        expect(MEM_W(0, record) == 0x5A5A, "the save record is never written");
    }
    set_option("AERO_UNLOCK_ALL", "0");
}

static void test_freeze_and_restart(void) {
    scene = "freeze and restart";
    start(RACE_MODE_SINGLE_RACE, 0);
    GLOBAL_W(SCENE_PHASE) = GLOBAL_W(SCENE_TRANSITION) = PHASE_RACING;
    aero_race_set_menu_open(1);
    expect(!aero_race_update_freeze(rdram), "off keeps the race running");
    set_option("AERO_PAUSE_ON_MENU", "1");
    expect(aero_race_update_freeze(rdram) && aero_race_is_frozen(), "an open menu freezes the race");
    GLOBAL_W(SCENE_PHASE) = GLOBAL_W(SCENE_TRANSITION) = PHASE_PAUSED;
    expect(!aero_race_update_freeze(rdram), "the game's own pause menu still works");
    GLOBAL_W(SCENE_PHASE) = GLOBAL_W(SCENE_TRANSITION) = PHASE_RACING;
    aero_race_set_menu_open(0);
    expect(!aero_race_update_freeze(rdram) && !aero_race_is_frozen(), "closing the menu resumes");

    expect(!aero_race_takes_restart(rdram), "nothing restarts by itself");
    aero_race_request_restart();
    expect(aero_race_takes_restart(rdram) && !aero_race_takes_restart(rdram), "one request restarts once");
    MEM_B(SETUP_MODE, RACE_SETUP) = RACE_MODE_ATTRACT_DEMO;
    aero_race_request_restart();
    expect(!aero_race_takes_restart(rdram), "demos cannot be restarted");
    MEM_B(SETUP_MODE, RACE_SETUP) = RACE_MODE_SINGLE_RACE;
    expect(!aero_race_takes_restart(rdram), "a refused request is not kept for later");
    set_option("AERO_PAUSE_ON_MENU", "0");
}

static void test_look_behind(void) {
    scene = "look behind";
    start(RACE_MODE_SINGLE_RACE, 0);
    GLOBAL_W(SCENE_PHASE) = PHASE_RACING;
    const gpr camera = CAMERAS, car = CARS;
    MEM_W(RACE_CAMERA_CAR, camera) = (int32_t)car;
    aero_guest_store_vector(rdram, car, CAR_FORWARD_AXIS, (AeroVector){0, 0, 1});
    aero_guest_store_vector(rdram, car, CAR_SUPPORT_PLANE, (AeroVector){0, 1, 0});
    aero_guest_store_vector(rdram, car, CAR_BODY_UP_AXIS, (AeroVector){0, 1, 0});
    aero_guest_store_f32(rdram, camera, RACE_CAMERA_EYE_OFFSET + CAMERA_OFFSET_FORWARD, -8.0f);
    aero_guest_store_f32(rdram, camera, RACE_CAMERA_EYE_OFFSET + CAMERA_OFFSET_UP, 3.0f);
    aero_guest_store_f32(rdram, camera, RACE_CAMERA_TARGET_OFFSET + CAMERA_OFFSET_FORWARD, 20.0f);
    aero_guest_store_f32(rdram, camera, RACE_CAMERA_SCENE + SCENE_CAMERA_FIELD_OF_VIEW, 80.0f);
    const AeroVector eye = {0, 3, -8}, target = {0, 3, 20}, up = {0, 1, 0};
    for (int held = 1; held >= 0; --held) {
        aero_guest_store_vector(rdram, camera, RACE_CAMERA_EYE, eye);
        aero_guest_store_vector(rdram, camera, RACE_CAMERA_TARGET, target);
        aero_guest_store_vector(rdram, camera, RACE_CAMERA_UP, up);
        aero_camera_set_look_behind(0, held);
        const AeroRetailView retail = aero_camera_begin_view(rdram, camera);
        const AeroVector from = aero_guest_load_vector(rdram, camera, RACE_CAMERA_EYE);
        const AeroVector to = aero_guest_load_vector(rdram, camera, RACE_CAMERA_TARGET);
        const float x = to.x - from.x, y = to.y - from.y, z = to.z - from.z;
        const float facing = z / sqrtf(x * x + y * y + z * z);
        if (held) expect(facing < -0.99f, "holding the button looks straight back at once");
        else expect(facing > 0.99f && memcmp(&from, &eye, sizeof(eye)) == 0, "letting go restores the view at once");
        aero_camera_end_view(rdram, camera, retail);
        expect(aero_guest_load_f32(rdram, camera, RACE_CAMERA_SCENE + SCENE_CAMERA_FIELD_OF_VIEW) == 80.0f,
               "the game's own field of view is kept");
    }
    aero_camera_set_look_behind(0, 1);
    static const int32_t phases[] = {PHASE_COUNTDOWN, PHASE_PAUSED};
    for (int i = 0; i < 2; ++i) {
        GLOBAL_W(SCENE_PHASE) = phases[i];
        aero_guest_store_vector(rdram, camera, RACE_CAMERA_EYE, eye);
        aero_guest_store_vector(rdram, camera, RACE_CAMERA_TARGET, target);
        aero_camera_end_view(rdram, camera, aero_camera_begin_view(rdram, camera));
        expect(aero_guest_load_f32(rdram, camera, RACE_CAMERA_TARGET + VECTOR_Z) == target.z,
               "look behind only works while racing");
    }
    aero_camera_set_look_behind(0, 0);
}

int main(void) {
    test_skip_qualifying();
    test_custom_laps();
    test_saved_lap();
    test_mirror();
    test_unlock();
    test_freeze_and_restart();
    test_look_behind();
    return failures != 0;
}

#include "aero_guest_math.h"
#include "aero_port_seams.h"
#include "aero_race.h"
#include "aero_race_options.h"
#include "aero_sim_rate.h"

enum {
    GATE_SIZE = 4,
    GATE_WAYPOINT = 0,
    GATE_PLANE = 2,
    GATE_IS_NEXT_PLANE = 0,
    GATE_IS_PREVIOUS_PLANE = 1,

    USA_CYCLES_FACTOR = 64,
    USA_CYCLES_DIVISOR = 3000,

    MICROSECONDS_PER_SECOND = 1000000,
    TIME_LIMIT_MARGIN = 10 * MICROSECONDS_PER_SECOND,
    LAP_MESSAGE_FRAMES = 80,
    MAX_LAP = 0xFF,
};

static float load(uint8_t* rdram, gpr base, int32_t offset) {
    return aero_guest_load_f32(rdram, base, offset);
}

static uint64_t load_wide(uint8_t* rdram, gpr address) {
    return (uint64_t)(uint32_t)POINTEE_W(address) << 32 | (uint32_t)MEM_W(U64_LOW, address);
}

static void store_wide(uint8_t* rdram, gpr address, uint64_t value) {
    POINTEE_W(address) = (int32_t)(value >> 32);
    MEM_W(U64_LOW, address) = (int32_t)value;
}

static uint64_t call_wide(uint8_t* rdram, recomp_context* ctx, uint32_t function, uint64_t first, uint64_t second) {
    aero_guest_call(rdram, ctx, function, (int32_t)(first >> 32), (int32_t)first,
                    (int32_t)(second >> 32), (int32_t)second);
    return (uint64_t)(uint32_t)ctx->r2 << 32 | (uint32_t)ctx->r3;
}

static uint64_t cycles_to_microseconds(uint8_t* rdram, recomp_context* ctx, uint64_t cycles) {
    if (AERO_IS_JP) {
        const uint64_t scaled = call_wide(rdram, ctx, AERO_ENTRY(aero_multiply_u64), cycles, MICROSECONDS_PER_SECOND);
        return call_wide(rdram, ctx, AERO_ENTRY(aero_divide_u64), scaled, load_wide(rdram, COUNTER_CLOCK_RATE));
    }
    return call_wide(rdram, ctx, AERO_ENTRY(aero_divide_u64),
                     call_wide(rdram, ctx, AERO_ENTRY(aero_multiply_u64), cycles, USA_CYCLES_FACTOR),
                     USA_CYCLES_DIVISOR);
}

static uint64_t zero_cycles(uint8_t* rdram, recomp_context* ctx) {
    if (!AERO_IS_JP) return 0;
    const uint64_t scaled =
        call_wide(rdram, ctx, AERO_ENTRY(aero_multiply_u64), 0, load_wide(rdram, COUNTER_CLOCK_RATE));
    return call_wide(rdram, ctx, AERO_ENTRY(aero_divide_u64), scaled, MICROSECONDS_PER_SECOND);
}

void aero_measure_frame_time(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x20 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    aero_guest_call(rdram, ctx, AERO_ENTRY(osGetTime), 0, 0, 0, 0);
    const uint64_t now = (uint64_t)(uint32_t)ctx->r2 << 32 | (uint32_t)ctx->r3;
    const int starting = GLOBAL_W(SCENE_PHASE) == PHASE_SETUP;
    const uint64_t cycles = starting ? zero_cycles(rdram, ctx) : now - load_wide(rdram, TIME_ANCHOR);
    store_wide(rdram, FRAME_CYCLES, cycles);
    const uint64_t microseconds = cycles_to_microseconds(rdram, ctx, cycles);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_u64_to_double), (int32_t)(microseconds >> 32), (int32_t)microseconds, 0,
                    0);
    STORE_GLOBAL_F32(FRAME_SECONDS, (float)(ctx->f0.d / MICROSECONDS_PER_SECOND));
    store_wide(rdram, TIME_ANCHOR, now);
    ctx->r29 = caller_stack;
}

static float gate_plane_distance(uint8_t* rdram, gpr car, gpr waypoint, int32_t plane) {
    const gpr normal = ADD32(waypoint, plane);
    return load(rdram, normal, VECTOR_X) * load(rdram, car, CAR_POSITION + VECTOR_X) +
           load(rdram, normal, VECTOR_Y) * load(rdram, car, CAR_POSITION + VECTOR_Y) +
           load(rdram, normal, VECTOR_Z) * load(rdram, car, CAR_POSITION + VECTOR_Z) +
           load(rdram, normal, PLANE_DISTANCE);
}

void aero_distance_to_gate(uint8_t* rdram, recomp_context* ctx) {
    enum { UNSET_LOCAL = -4 };
    const gpr car = ctx->r4;
    const gpr gate = ADD32(GLOBAL_W(COURSE_GATES), (uint32_t)ctx->r5 * GATE_SIZE);
    const gpr waypoint = ADD32(MEM_W(CAR_WAYPOINTS, car), MEM_HU(GATE_WAYPOINT, gate) * WAYPOINT_SIZE);
    switch (MEM_BU(GATE_PLANE, gate)) {
        case GATE_IS_NEXT_PLANE: ctx->f0.fl = gate_plane_distance(rdram, car, waypoint, WAYPOINT_NEXT_PLANE); break;
        case GATE_IS_PREVIOUS_PLANE: ctx->f0.fl = gate_plane_distance(rdram, car, waypoint,
                                                                      WAYPOINT_PREVIOUS_PLANE); break;
        default: ctx->f0.fl = load(rdram, ctx->r29, UNSET_LOCAL); break;
    }
}

static void record_best_lap(uint8_t* rdram, uint32_t time) {
    const gpr best = ADD32(RACE_STATE, RACE_BEST_LAPS);
    if (time >= (uint32_t)ELEMENT_W(best, RACE_BEST_LAP_COUNT - 1)) return;
    ELEMENT_W(best, RACE_BEST_LAP_COUNT) = (int32_t)time;
    for (int32_t place = RACE_BEST_LAP_COUNT; place > 0; --place) {
        const int32_t faster = ELEMENT_W(best, place);
        const int32_t slower = ELEMENT_W(best, place - 1);
        if ((uint32_t)faster >= (uint32_t)slower) break;
        ELEMENT_W(best, place) = slower;
        ELEMENT_W(best, place - 1) = faster;
    }
}

void aero_record_best_lap(uint8_t* rdram, recomp_context* ctx) {
    record_best_lap(rdram, (uint32_t)ctx->r4);
}

static void mark_best_laps(uint8_t* rdram, gpr racer, int32_t laps) {
    MEM_B(RACER_BEST_LAPS, racer) = 0;
    for (int32_t lap = laps; lap > 0; --lap) {
        const uint32_t slowest_best = MEM_W(FIELD_ELEMENT_W(RACE_BEST_LAPS, RACE_BEST_LAP_COUNT - 1), RACE_STATE);
        const uint32_t time = MEM_W(FIELD_ELEMENT_W(RACER_LAP_TIMES, lap), racer);
        const uint32_t bit = 1u << (lap & 31);
        const uint32_t marks = MEM_BU(RACER_BEST_LAPS, racer);
        MEM_B(RACER_BEST_LAPS, racer) = (int8_t)(time <= slowest_best ? marks | bit : marks & ~bit);
    }
}

void aero_mark_best_laps(uint8_t* rdram, recomp_context* ctx) {
    mark_best_laps(rdram, ctx->r4, (int32_t)ctx->r5);
}

static void retire_car(uint8_t* rdram, gpr car) {
    MEM_B(CAR_CONTROL_MODE, car) = CONTROL_MODE_FINISHED;
    MEM_B(CAR_STATUS, car) = MEM_BU(CAR_STATUS, car) |
                             (CAR_STATUS_MODE_STARTING | CAR_STATUS_COMPUTER | CAR_STATUS_FINISHED);
    MEM_W(CAR_SETTINGS, car) = (int32_t)RIVAL_SETTINGS;
}

void aero_retire_finished_car(uint8_t* rdram, recomp_context* ctx) {
    retire_car(rdram, ctx->r4);
}

static int32_t car_index(gpr car) {
    return (int32_t)SUB32(car, CARS) / CAR_STRIDE;
}

static void start_final_lap_music(uint8_t* rdram, recomp_context* ctx, int32_t index) {
    enum { FRAME = 0x18 };
    const uint32_t flags = MEM_HU(RACE_FLAGS, RACE_STATE);
    const int32_t mode = aero_race_mode(rdram);
    if ((flags & RACE_FLAG_DEMO) != 0 && mode != RACE_MODE_REPLAY) return;
    if ((flags & RACE_FLAG_FINAL_MUSIC) != 0) return;
    if (index != 0 && !(index == 1 && mode == RACE_MODE_VERSUS)) return;

    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    aero_set_race_flags(rdram, RACE_FLAG_FINAL_MUSIC);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_stop_music_slot), 0, 0, 0, 0);
    const int32_t song = MEM_BU(MEM_B(SETUP_COURSE, RACE_SETUP), FINAL_LAP_SONGS);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_play_music_slot), song, 0, 0, 0);
    ctx->r29 = caller_stack;
}

void aero_start_final_lap_music(uint8_t* rdram, recomp_context* ctx) {
    start_final_lap_music(rdram, ctx, (int32_t)ctx->r4);
}

static uint32_t whole_milliseconds(uint32_t microseconds) {
    return microseconds / 1000 * 1000;
}

static void total_lap_times(uint8_t* rdram, gpr racer) {
    const int32_t laps = MEM_BU(RACER_LAP, racer);
    MEM_W(RACER_TOTAL_TIME, racer) = (int32_t)aero_race_dropped_time(rdram, racer, laps);
    for (int32_t lap = 1; lap <= aero_race_lap_slot(laps); ++lap) {
        const uint32_t time = whole_milliseconds(MEM_W(FIELD_ELEMENT_W(RACER_LAP_TIMES, lap), racer));
        MEM_W(RACER_TOTAL_TIME, racer) = (int32_t)((uint32_t)MEM_W(RACER_TOTAL_TIME, racer) + time);
    }
}

void aero_total_lap_times(uint8_t* rdram, recomp_context* ctx) {
    total_lap_times(rdram, ctx->r4);
}

static void finish_versus_player(uint8_t* rdram, gpr car, int32_t player) {
    const gpr race = RACE_STATE;
    retire_car(rdram, car);
    MEM_W(FIELD_ELEMENT_W(RACE_OUTCOMES, player), race) = OUTCOME_FINISHED;
    if (player == MEM_B(RACE_WINNER, race)) {
        MEM_W(RACE_TIME_LIMIT, race) = (int32_t)((uint32_t)MEM_W(RACE_ELAPSED, race) + TIME_LIMIT_MARGIN);
    }
}

static void finish_car(uint8_t* rdram, gpr car) {
    const int32_t index = car_index(car);
    if (aero_race_mode(rdram) == RACE_MODE_VERSUS) {
        if (index == 0 || index == 1) finish_versus_player(rdram, car, index);
    } else if (index == 0) {
        retire_car(rdram, car);
        MEM_W(RACE_OUTCOMES, RACE_STATE) = OUTCOME_FINISHED;
    } else if (index == 1 && aero_race_mode(rdram) == RACE_MODE_TIME_ATTACK &&
               MEM_BU(SETUP_GHOST_SOURCE, RACE_SETUP) != GHOST_SOURCE_NONE) {
        retire_car(rdram, car);
    }
}

void aero_finish_car(uint8_t* rdram, recomp_context* ctx) {
    finish_car(rdram, ctx->r4);
}

static int endless_laps(uint8_t* rdram) {
    return aero_race_mode(rdram) == RACE_MODE_TIME_ATTACK && MEM_BU(SETUP_ENDLESS_LAPS, RACE_SETUP) == 1;
}

static void add_distance(uint8_t* rdram, gpr car, gpr racer, int32_t offset) {
    aero_guest_store_f32(rdram, racer, offset, load(rdram, racer, offset) + load(rdram, car, CAR_SPEED) / 30.0f);
}

static void advance_lap_time(uint8_t* rdram, recomp_context* ctx, gpr car, gpr racer) {
    const int32_t started_lap = MEM_BU(RACER_LAP, racer);
    if ((uint32_t)MEM_B(RACE_LAPS, RACE_STATE) < (uint32_t)started_lap) return;
    const int32_t lap = started_lap == 0 ? 1 : aero_race_lap_slot(started_lap);
    const uint32_t elapsed = (uint32_t)cycles_to_microseconds(rdram, ctx, load_wide(rdram, FRAME_CYCLES));
    const uint32_t time = (uint32_t)MEM_W(FIELD_ELEMENT_W(RACER_LAP_TIMES, lap), racer) + elapsed;
    const uint32_t limit = MEM_W(RACE_TIME_LIMIT, RACE_STATE);
    MEM_W(FIELD_ELEMENT_W(RACER_LAP_TIMES, lap), racer) = (int32_t)(limit < time ? limit : time);
    add_distance(rdram, car, racer, FIELD_ELEMENT_W(RACER_LAP_DISTANCES, lap));
    add_distance(rdram, car, racer, RACER_TOTAL_DISTANCE);
}

static void complete_race_lap(uint8_t* rdram, recomp_context* ctx, gpr car, gpr racer) {
    const gpr race = RACE_STATE;
    const int32_t lap = MEM_BU(RACER_LAP, racer);
    aero_race_make_room_for_lap(rdram, racer, lap);
    if (lap >= 2) {
        const gpr times = ADD32(racer, RACER_LAP_TIMES);
        const int32_t slot = aero_race_lap_slot(lap);
        if (!AERO_IS_JP) {
            const uint32_t finished = ELEMENT_W(times, slot - 1);
            ELEMENT_W(times, slot) = (int32_t)((uint32_t)ELEMENT_W(times, slot) + finished % 1000);
        }
        if ((MEM_HU(RACE_FLAGS, race) & RACE_FLAG_TIMED) != 0 && car_index(car) == 0) {
            record_best_lap(rdram, ELEMENT_W(times, slot - 1));
            mark_best_laps(rdram, racer, slot - 1);
        }
    }
    const int32_t laps_past = lap - MEM_B(RACE_LAPS, race);
    if (laps_past == 0) {
        start_final_lap_music(rdram, ctx, car_index(car));
    } else if (laps_past == 1) {
        if (MEM_B(RACE_WINNER, race) == RACE_WINNER_NONE) MEM_B(RACE_WINNER, race) = (int8_t)car_index(car);
        total_lap_times(rdram, racer);
        finish_car(rdram, car);
    }
}

static int32_t rank_lap(uint8_t* rdram, gpr racer, int32_t lap) {
    const gpr times = ADD32(racer, RACER_LAP_TIMES);
    while (lap >= 2) {
        const int32_t time = ELEMENT_W(times, lap);
        const int32_t previous = ELEMENT_W(times, lap - 1);
        if ((uint32_t)time >= (uint32_t)previous) break;
        ELEMENT_W(times, lap - 1) = time;
        ELEMENT_W(times, lap) = previous;
        --lap;
    }
    return lap;
}

static void complete_endless_lap(uint8_t* rdram, gpr racer) {
    enum { KEPT_LAPS = 6 };
    const gpr race = RACE_STATE;
    int32_t completed = MEM_BU(RACER_LAP, racer) - 1;
    if (completed > KEPT_LAPS) completed = KEPT_LAPS;
    if (completed > 0) {
        const uint32_t time = whole_milliseconds(MEM_W(RACE_ELAPSED, race));
        MEM_W(RACER_LAP_TIMES, racer) = (int32_t)time;
        MEM_W(FIELD_ELEMENT_W(RACER_LAP_TIMES, completed), racer) = (int32_t)time;
        MEM_W(RACE_ELAPSED, race) = 0;
        record_best_lap(rdram, time);
    }
    MEM_B(RACER_RANKED_LAP, racer) = (int8_t)rank_lap(rdram, racer, completed);
    mark_best_laps(rdram, racer, completed);
}

static void cross_line(uint8_t* rdram, recomp_context* ctx, gpr car, gpr racer) {
    const int32_t laps_back = MEM_BU(RACER_LAPS_BACK, racer);
    if (laps_back > 0) {
        MEM_B(RACER_LAPS_BACK, racer) = (int8_t)(laps_back - 1);
        return;
    }
    MEM_B(RACER_MESSAGE_TIMER, racer) = LAP_MESSAGE_FRAMES;
    const int32_t lap = MEM_BU(RACER_LAP, racer);
    if (lap < MAX_LAP) MEM_B(RACER_LAP, racer) = (int8_t)(lap + 1);
    if (endless_laps(rdram)) complete_endless_lap(rdram, racer);
    else complete_race_lap(rdram, ctx, car, racer);
}

static void update_racer_lap(uint8_t* rdram, recomp_context* ctx, gpr car, gpr racer) {
    enum { FRAME = 0x38 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const int32_t message_timer = MEM_B(RACER_MESSAGE_TIMER, racer);
    if (message_timer > 0) MEM_B(RACER_MESSAGE_TIMER, racer) = (int8_t)(message_timer - 1);
    if (!endless_laps(rdram)) advance_lap_time(rdram, ctx, car, racer);

    const int32_t last = MEM_BU(RACE_LAST_WAYPOINT, RACE_STATE);
    const int32_t previous = MEM_BU(RACER_WAYPOINT, racer);
    const int32_t current = MEM_HU(CAR_WAYPOINT, car);
    if (previous == last && current == last + 1) {
        cross_line(rdram, ctx, car, racer);
    } else if (previous == last + 1 && current == last) {
        const int32_t laps_back = MEM_BU(RACER_LAPS_BACK, racer);
        if (laps_back < MAX_LAP) MEM_B(RACER_LAPS_BACK, racer) = (int8_t)(laps_back + 1);
    }
    MEM_B(RACER_WAYPOINT, racer) = (int8_t)MEM_HU(CAR_WAYPOINT, car);
    ctx->r29 = caller_stack;
}

void aero_update_racer_lap(uint8_t* rdram, recomp_context* ctx) {
    update_racer_lap(rdram, ctx, ctx->r4, ctx->r5);
}

static void set_outcome_if_none(uint8_t* rdram, int32_t player, int32_t outcome) {
    if (aero_race_outcome(rdram, player) == OUTCOME_NONE) {
        MEM_W(FIELD_ELEMENT_W(RACE_OUTCOMES, player), RACE_STATE) = outcome;
    }
}

static void check_time_limit(uint8_t* rdram) {
    const gpr race = RACE_STATE;
    const uint32_t limit = MEM_W(RACE_TIME_LIMIT, race);
    const uint32_t elapsed = MEM_W(RACE_ELAPSED, race);
    if (limit < elapsed) {
        MEM_W(RACE_ELAPSED, race) = (int32_t)limit;
        set_outcome_if_none(rdram, 0, OUTCOME_TIME_UP);
        if (aero_race_mode(rdram) == RACE_MODE_VERSUS) set_outcome_if_none(rdram, 1, OUTCOME_TIME_UP);
    } else if (limit - TIME_LIMIT_MARGIN < elapsed) {
        aero_set_race_flags(rdram, RACE_FLAG_TIME_WARNING);
    } else {
        aero_clear_race_flags(rdram, RACE_FLAG_TIME_WARNING);
    }
}

void aero_update_race_time(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x30 };
    const gpr race = RACE_STATE;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const uint32_t microseconds = (uint32_t)cycles_to_microseconds(rdram, ctx, load_wide(rdram, FRAME_CYCLES));
    MEM_W(RACE_ELAPSED, race) = (int32_t)((uint32_t)MEM_W(RACE_ELAPSED, race) + microseconds);
    check_time_limit(rdram);
    for (int32_t i = 0; i < MEM_BU(RACE_CAR_COUNT, race); ++i) {
        if (MEM_BU(CAR_CONTROL_MODE, aero_car(i)) == CONTROL_MODE_RACE) {
            update_racer_lap(rdram, ctx, aero_car(i), aero_racer(i));
        }
    }
    MEM_W(RENDER_FRAME_COUNT, RENDER_STATE) = (int32_t)((uint32_t)MEM_W(RENDER_FRAME_COUNT, RENDER_STATE) + 1);
    ctx->r29 = caller_stack;
}

static void set_player_warning(uint8_t* rdram, int32_t player, uint32_t car_flags) {
    const uint32_t flag = player == 0 ? RACE_FLAG_WRONG_WAY_1 : RACE_FLAG_WRONG_WAY_2;
    if ((car_flags & CAR_FLAG_WRONG_WAY) != 0) aero_set_race_flags(rdram, flag);
    else aero_clear_race_flags(rdram, flag);
}

static void update_wrecked_car(uint8_t* rdram, gpr car, int32_t index) {
    const gpr racer = aero_racer(index);
    const int versus = aero_race_mode(rdram) == RACE_MODE_VERSUS;
    const int player = index == 0 || (versus && index == 1);
    if (MEM_BU(CAR_CONTROL_MODE, car) != CONTROL_MODE_WRECKED) {
        MEM_B(CAR_CONTROL_MODE, car) = CONTROL_MODE_WRECKED;
        MEM_W(CAR_TIMER, car) = 0;
    }
    if (player) set_outcome_if_none(rdram, index, OUTCOME_WRECKED);
    const int32_t timer = MEM_HU(RACER_WRECK_TIMER, racer);
    if (timer < WRECK_FRAMES) {
        MEM_H(RACER_WRECK_TIMER, racer) = (int16_t)(timer + 1);
    } else if (timer == WRECK_FRAMES && versus && player) {
        const gpr layer = ADD32(RENDER_STATE, RENDER_LAYERS + index * LAYER_SIZE);
        if (MEM_B(LAYER_FADE_OUT, layer) < 0) MEM_B(LAYER_FADE_OUT, layer) = FADE_FRAMES;
    }
}

static int32_t car_steps_per_frame(uint8_t* rdram) {
    switch (aero_race_mode(rdram)) {
    case RACE_MODE_SINGLE_RACE:
    case RACE_MODE_SINGLE_QUALIFYING:
    case RACE_MODE_CHAMPIONSHIP:
    case RACE_MODE_CHAMPIONSHIP_QUALIFYING:
    case RACE_MODE_VERSUS: return aero_sim_steps_per_frame();
    default: return 1;
    }
}

static void update_car(uint8_t* rdram, recomp_context* ctx, gpr published_flags, int32_t index) {
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_update_car), published_flags, aero_car(index), 0, 0);
}

void aero_update_race_cars(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x60, CAR_FLAGS_SLOT = 0x54 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const gpr published_flags = ADD32(ctx->r29, CAR_FLAGS_SLOT);
    for (aero_sim_begin_frame(car_steps_per_frame(rdram)); !aero_sim_is_last_step(); aero_sim_next_step()) {
        for (int32_t i = 0; i < MEM_BU(RACE_CAR_COUNT, RACE_STATE); ++i) update_car(rdram, ctx, published_flags, i);
    }
    for (int32_t i = 0; i < MEM_BU(RACE_CAR_COUNT, RACE_STATE); ++i) {
        const gpr car = aero_car(i);
        update_car(rdram, ctx, published_flags, i);
        const uint32_t flags = POINTEE_W(published_flags);
        if (i == 0 || (i == 1 && aero_race_mode(rdram) == RACE_MODE_VERSUS)) set_player_warning(rdram, i, flags);
        if ((flags & CAR_FLAG_WRECKED) != 0) update_wrecked_car(rdram, car, i);
    }
    aero_sim_begin_frame(1);
    ctx->r29 = caller_stack;
}

#include "aero_guest_math.h"
#include "aero_port_seams.h"
#include "aero_race.h"
#include "aero_sim_rate.h"

#define GATE_TABLE       AERO_GUEST(0x8016C470u, 0x80169470u)
#define FRAME_CYCLES     AERO_GUEST(0x8016C4E0u, 0x801694E0u)
#define FRAME_SECONDS    AERO_GUEST(0x8016C4E8u, 0x801694E8u)
#define TIME_ANCHOR      AERO_GUEST(0x8016C4F0u, 0x801694F0u)
#define FINAL_LAP_SONGS  AERO_GUEST(0x8008B820u, 0x8008B3C0u)
#define CLOCK_RATE_JAPAN ((gpr)(int32_t)0x800915C0u)

#define MULTIPLY_WIDE AERO_ADDR(0x8006C6A8u, 0x8006D4E8u)
#define DIVIDE_WIDE   AERO_ADDR(0x8006C5A8u, 0x8006D3E8u)
#define WIDE_TO_F64   AERO_ADDR(0x8006CA34u, 0x8006DB14u)

enum {
    CAR_STATUS = 0x00,
    CAR_CONTROL_MODE = 0x02,
    CAR_SETTINGS = 0x20,
    CAR_WAYPOINT = 0x42,
    CAR_WAYPOINTS = 0x44,
    CAR_TIMER = 0x50,
    CAR_SPEED = 0x7C,
    CAR_POSITION = 0x98,

    CONTROL_RACE = 1,
    CONTROL_RESPAWN = 2,
    CONTROL_VANISH = 3,
    STATUS_FINISHED = 0x98,

    CAR_FLAG_WARNING = 0x000C0000,
    CAR_FLAG_WRECKED = 0x00020000,

    GATE_SIZE = 4,
    GATE_WAYPOINT = 0,
    GATE_PLANE = 2,
    WAYPOINT_SIZE = 0x8C,
    WAYPOINT_FIRST_PLANE = 0x14,
    WAYPOINT_SECOND_PLANE = 0x24,

    MICROSECONDS_PER_SECOND = 1000000,
    TIME_LIMIT_MARGIN = 10 * MICROSECONDS_PER_SECOND,
    LAP_MESSAGE_FRAMES = 80,
    MAX_LAP = 0xFF,
};

static float load(uint8_t* rdram, gpr base, int32_t offset) {
    return aero_guest_load_f32(rdram, base, offset);
}

static uint64_t load_wide(uint8_t* rdram, gpr address) {
    return (uint64_t)(uint32_t)MEM_W(0, address) << 32 | (uint32_t)MEM_W(4, address);
}

static void store_wide(uint8_t* rdram, gpr address, uint64_t value) {
    MEM_W(0, address) = (int32_t)(value >> 32);
    MEM_W(4, address) = (int32_t)value;
}

static uint64_t call_wide(uint8_t* rdram, recomp_context* ctx, uint32_t function, uint64_t first, uint64_t second) {
    aero_guest_call(rdram, ctx, function, (int32_t)(first >> 32), (int32_t)first,
                    (int32_t)(second >> 32), (int32_t)second);
    return (uint64_t)(uint32_t)ctx->r2 << 32 | (uint32_t)ctx->r3;
}

static uint64_t cycles_to_microseconds(uint8_t* rdram, recomp_context* ctx, uint64_t cycles) {
    if (AERO_IS_JP) {
        const uint64_t scaled = call_wide(rdram, ctx, MULTIPLY_WIDE, cycles, MICROSECONDS_PER_SECOND);
        return call_wide(rdram, ctx, DIVIDE_WIDE, scaled, load_wide(rdram, CLOCK_RATE_JAPAN));
    }
    return call_wide(rdram, ctx, DIVIDE_WIDE, call_wide(rdram, ctx, MULTIPLY_WIDE, cycles, 64), 3000);
}

static uint64_t zero_cycles(uint8_t* rdram, recomp_context* ctx) {
    if (!AERO_IS_JP) return 0;
    const uint64_t scaled = call_wide(rdram, ctx, MULTIPLY_WIDE, 0, load_wide(rdram, CLOCK_RATE_JAPAN));
    return call_wide(rdram, ctx, DIVIDE_WIDE, scaled, MICROSECONDS_PER_SECOND);
}

void aero_measure_frame_time(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x20 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    aero_guest_call(rdram, ctx, SDK_OS_GET_TIME, 0, 0, 0, 0);
    const uint64_t now = (uint64_t)(uint32_t)ctx->r2 << 32 | (uint32_t)ctx->r3;
    const int starting = MEM_W(0, SCENE_PHASE) == PHASE_SETUP;
    const uint64_t cycles = starting ? zero_cycles(rdram, ctx) : now - load_wide(rdram, TIME_ANCHOR);
    store_wide(rdram, FRAME_CYCLES, cycles);
    const uint64_t microseconds = cycles_to_microseconds(rdram, ctx, cycles);
    aero_guest_call(rdram, ctx, WIDE_TO_F64, (int32_t)(microseconds >> 32), (int32_t)microseconds, 0, 0);
    aero_guest_store_f32(rdram, FRAME_SECONDS, 0, (float)(ctx->f0.d / 1000000.0));
    store_wide(rdram, TIME_ANCHOR, now);
    ctx->r29 = caller_stack;
}

static float gate_plane_distance(uint8_t* rdram, gpr car, gpr waypoint, int32_t plane) {
    const gpr normal = ADD32(waypoint, plane);
    return load(rdram, normal, 0) * load(rdram, car, CAR_POSITION) +
           load(rdram, normal, 4) * load(rdram, car, CAR_POSITION + 4) +
           load(rdram, normal, 8) * load(rdram, car, CAR_POSITION + 8) + load(rdram, normal, 12);
}

void aero_distance_to_gate(uint8_t* rdram, recomp_context* ctx) {
    enum { UNSET_LOCAL = -4 };
    const gpr car = ctx->r4;
    const gpr gate = ADD32(MEM_W(0, GATE_TABLE), (uint32_t)ctx->r5 * GATE_SIZE);
    const gpr waypoint = ADD32(MEM_W(CAR_WAYPOINTS, car), MEM_HU(GATE_WAYPOINT, gate) * WAYPOINT_SIZE);
    switch (MEM_BU(GATE_PLANE, gate)) {
        case 0: ctx->f0.fl = gate_plane_distance(rdram, car, waypoint, WAYPOINT_FIRST_PLANE); break;
        case 1: ctx->f0.fl = gate_plane_distance(rdram, car, waypoint, WAYPOINT_SECOND_PLANE); break;
        default: ctx->f0.fl = load(rdram, ctx->r29, UNSET_LOCAL); break;
    }
}

static void record_best_lap(uint8_t* rdram, uint32_t time) {
    const gpr best = ADD32(RACE_STATE, RACE_BEST_LAPS);
    if (time >= (uint32_t)MEM_W((RACE_BEST_LAP_COUNT - 1) * 4, best)) return;
    MEM_W(RACE_BEST_LAP_COUNT * 4, best) = (int32_t)time;
    for (int32_t place = RACE_BEST_LAP_COUNT; place > 0; --place) {
        const int32_t faster = MEM_W(place * 4, best);
        const int32_t slower = MEM_W((place - 1) * 4, best);
        if ((uint32_t)faster >= (uint32_t)slower) break;
        MEM_W(place * 4, best) = slower;
        MEM_W((place - 1) * 4, best) = faster;
    }
}

void aero_record_best_lap(uint8_t* rdram, recomp_context* ctx) {
    record_best_lap(rdram, (uint32_t)ctx->r4);
}

static void mark_best_laps(uint8_t* rdram, gpr racer, int32_t laps) {
    MEM_B(RACER_BEST_LAPS, racer) = 0;
    for (int32_t lap = laps; lap > 0; --lap) {
        const uint32_t slowest_best = MEM_W(RACE_BEST_LAPS + (RACE_BEST_LAP_COUNT - 1) * 4, RACE_STATE);
        const uint32_t time = MEM_W(RACER_LAP_TIMES + lap * 4, racer);
        const uint32_t bit = 1u << (lap & 31);
        const uint32_t marks = MEM_BU(RACER_BEST_LAPS, racer);
        MEM_B(RACER_BEST_LAPS, racer) = (int8_t)(time <= slowest_best ? marks | bit : marks & ~bit);
    }
}

void aero_mark_best_laps(uint8_t* rdram, recomp_context* ctx) {
    mark_best_laps(rdram, ctx->r4, (int32_t)ctx->r5);
}

static void retire_car(uint8_t* rdram, gpr car) {
    MEM_B(CAR_CONTROL_MODE, car) = CONTROL_RESPAWN;
    MEM_B(CAR_STATUS, car) = MEM_BU(CAR_STATUS, car) | STATUS_FINISHED;
    MEM_W(CAR_SETTINGS, car) = (int32_t)AERO_ADDR(0x80096510u, 0x80093DF0u);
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
    if ((flags & RACE_FLAG_DEMO) != 0 && mode != MODE_REPLAY) return;
    if ((flags & RACE_FLAG_FINAL_MUSIC) != 0) return;
    if (index != 0 && !(index == 1 && mode == MODE_VERSUS)) return;

    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    aero_set_race_flags(rdram, RACE_FLAG_FINAL_MUSIC);
    aero_guest_call(rdram, ctx, AERO_ADDR(0x80000610u, 0x8000060Cu), 0, 0, 0, 0);
    const int32_t song = MEM_BU(MEM_B(SETUP_TRACK, RACE_SETUP), FINAL_LAP_SONGS);
    aero_guest_call(rdram, ctx, START_MUSIC, song, 0, 0, 0);
    ctx->r29 = caller_stack;
}

void aero_start_final_lap_music(uint8_t* rdram, recomp_context* ctx) {
    start_final_lap_music(rdram, ctx, (int32_t)ctx->r4);
}

static uint32_t whole_milliseconds(uint32_t microseconds) {
    return microseconds / 1000 * 1000;
}

static void total_lap_times(uint8_t* rdram, gpr racer) {
    MEM_W(RACER_TOTAL_TIME, racer) = 0;
    const int32_t laps = MEM_BU(RACER_LAP, racer);
    for (int32_t lap = 1; lap <= laps; ++lap) {
        const uint32_t time = whole_milliseconds(MEM_W(RACER_LAP_TIMES + lap * 4, racer));
        MEM_W(RACER_TOTAL_TIME, racer) = (int32_t)((uint32_t)MEM_W(RACER_TOTAL_TIME, racer) + time);
    }
}

void aero_total_lap_times(uint8_t* rdram, recomp_context* ctx) {
    total_lap_times(rdram, ctx->r4);
}

static void finish_versus_player(uint8_t* rdram, gpr car, int32_t player) {
    const gpr race = RACE_STATE;
    retire_car(rdram, car);
    MEM_W(RACE_OUTCOMES + player * 4, race) = OUTCOME_FINISHED;
    if (player == MEM_B(RACE_LEADER, race)) {
        MEM_W(RACE_TIME_LIMIT, race) = (int32_t)((uint32_t)MEM_W(RACE_ELAPSED, race) + TIME_LIMIT_MARGIN);
    }
}

static void finish_car(uint8_t* rdram, gpr car) {
    const int32_t index = car_index(car);
    if (aero_race_mode(rdram) == MODE_VERSUS) {
        if (index == 0 || index == 1) finish_versus_player(rdram, car, index);
    } else if (index == 0) {
        retire_car(rdram, car);
        MEM_W(RACE_OUTCOMES, RACE_STATE) = OUTCOME_FINISHED;
    } else if (index == 1 && aero_race_mode(rdram) == MODE_TIME_TRIAL && MEM_BU(SETUP_GHOST_MODE, RACE_SETUP) != 0) {
        retire_car(rdram, car);
    }
}

void aero_finish_car(uint8_t* rdram, recomp_context* ctx) {
    finish_car(rdram, ctx->r4);
}

static int endless_laps(uint8_t* rdram) {
    return aero_race_mode(rdram) == MODE_TIME_TRIAL && MEM_BU(SETUP_ENDLESS_LAPS, RACE_SETUP) == 1;
}

static void add_distance(uint8_t* rdram, gpr car, gpr racer, int32_t offset) {
    aero_guest_store_f32(rdram, racer, offset, load(rdram, racer, offset) + load(rdram, car, CAR_SPEED) / 30.0f);
}

static void advance_lap_time(uint8_t* rdram, recomp_context* ctx, gpr car, gpr racer) {
    const int32_t started_lap = MEM_BU(RACER_LAP, racer);
    if ((uint32_t)MEM_B(RACE_LAPS, RACE_STATE) < (uint32_t)started_lap) return;
    const int32_t lap = started_lap == 0 ? 1 : started_lap;
    const uint32_t elapsed = (uint32_t)cycles_to_microseconds(rdram, ctx, load_wide(rdram, FRAME_CYCLES));
    const uint32_t time = (uint32_t)MEM_W(RACER_LAP_TIMES + lap * 4, racer) + elapsed;
    const uint32_t limit = MEM_W(RACE_TIME_LIMIT, RACE_STATE);
    MEM_W(RACER_LAP_TIMES + lap * 4, racer) = (int32_t)(limit < time ? limit : time);
    add_distance(rdram, car, racer, RACER_LAP_DISTANCES + lap * 4);
    add_distance(rdram, car, racer, RACER_TOTAL_DISTANCE);
}

static void complete_race_lap(uint8_t* rdram, recomp_context* ctx, gpr car, gpr racer) {
    const gpr race = RACE_STATE;
    const int32_t lap = MEM_BU(RACER_LAP, racer);
    if (lap >= 2) {
        const gpr times = ADD32(racer, RACER_LAP_TIMES);
        if (!AERO_IS_JP) {
            const uint32_t finished = MEM_W((lap - 1) * 4, times);
            MEM_W(lap * 4, times) = (int32_t)((uint32_t)MEM_W(lap * 4, times) + finished % 1000);
        }
        if ((MEM_HU(RACE_FLAGS, race) & RACE_FLAG_TIMED) != 0 && car_index(car) == 0) {
            record_best_lap(rdram, MEM_W((lap - 1) * 4, times));
            mark_best_laps(rdram, racer, lap - 1);
        }
    }
    const int32_t laps_past = lap - MEM_B(RACE_LAPS, race);
    if (laps_past == 0) {
        start_final_lap_music(rdram, ctx, car_index(car));
    } else if (laps_past == 1) {
        if (MEM_B(RACE_LEADER, race) == -1) MEM_B(RACE_LEADER, race) = (int8_t)car_index(car);
        total_lap_times(rdram, racer);
        finish_car(rdram, car);
    }
}

static int32_t rank_lap(uint8_t* rdram, gpr racer, int32_t lap) {
    const gpr times = ADD32(racer, RACER_LAP_TIMES);
    while (lap >= 2) {
        const int32_t time = MEM_W(lap * 4, times);
        const int32_t previous = MEM_W((lap - 1) * 4, times);
        if ((uint32_t)time >= (uint32_t)previous) break;
        MEM_W((lap - 1) * 4, times) = time;
        MEM_W(lap * 4, times) = previous;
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
        MEM_W(RACER_LAP_TIMES + completed * 4, racer) = (int32_t)time;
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
        MEM_W(RACE_OUTCOMES + player * 4, RACE_STATE) = outcome;
    }
}

static void check_time_limit(uint8_t* rdram) {
    const gpr race = RACE_STATE;
    const uint32_t limit = MEM_W(RACE_TIME_LIMIT, race);
    const uint32_t elapsed = MEM_W(RACE_ELAPSED, race);
    if (limit < elapsed) {
        MEM_W(RACE_ELAPSED, race) = (int32_t)limit;
        set_outcome_if_none(rdram, 0, OUTCOME_TIME_UP);
        if (aero_race_mode(rdram) == MODE_VERSUS) set_outcome_if_none(rdram, 1, OUTCOME_TIME_UP);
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
        if (MEM_BU(CAR_CONTROL_MODE, aero_car(i)) == CONTROL_RACE) {
            update_racer_lap(rdram, ctx, aero_car(i), aero_racer(i));
        }
    }
    MEM_W(HUD_FRAME_COUNT, HUD_STATE) = (int32_t)((uint32_t)MEM_W(HUD_FRAME_COUNT, HUD_STATE) + 1);
    ctx->r29 = caller_stack;
}

static void set_player_warning(uint8_t* rdram, int32_t player, uint32_t car_flags) {
    const uint32_t flag = player == 0 ? RACE_FLAG_WARNING_1 : RACE_FLAG_WARNING_2;
    if ((car_flags & CAR_FLAG_WARNING) != 0) aero_set_race_flags(rdram, flag);
    else aero_clear_race_flags(rdram, flag);
}

static void update_wrecked_car(uint8_t* rdram, gpr car, int32_t index) {
    const gpr racer = aero_racer(index);
    const int versus = aero_race_mode(rdram) == MODE_VERSUS;
    const int player = index == 0 || (versus && index == 1);
    if (MEM_BU(CAR_CONTROL_MODE, car) != CONTROL_VANISH) {
        MEM_B(CAR_CONTROL_MODE, car) = CONTROL_VANISH;
        MEM_W(CAR_TIMER, car) = 0;
    }
    if (player) set_outcome_if_none(rdram, index, OUTCOME_WRECKED);
    const int32_t timer = MEM_HU(RACER_WRECK_TIMER, racer);
    if (timer < WRECK_FRAMES) {
        MEM_H(RACER_WRECK_TIMER, racer) = (int16_t)(timer + 1);
    } else if (timer == WRECK_FRAMES && versus && player) {
        const gpr layer = ADD32(HUD_STATE, HUD_LAYERS + index * HUD_LAYER_SIZE);
        if (MEM_B(LAYER_FADE_OUT, layer) < 0) MEM_B(LAYER_FADE_OUT, layer) = FADE_FRAMES;
    }
}

static int32_t car_steps_per_frame(uint8_t* rdram) {
    switch (aero_race_mode(rdram)) {
    case MODE_1:
    case MODE_2:
    case MODE_3:
    case MODE_4:
    case MODE_VERSUS: return aero_sim_steps_per_frame();
    default: return 1;
    }
}

static void update_car(uint8_t* rdram, recomp_context* ctx, gpr published_flags, int32_t index) {
    aero_guest_call(rdram, ctx, AERO_ADDR(0x80058114u, 0x80058308u), published_flags, aero_car(index), 0, 0);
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
        const uint32_t flags = MEM_W(0, published_flags);
        if (i == 0 || (i == 1 && aero_race_mode(rdram) == MODE_VERSUS)) set_player_warning(rdram, i, flags);
        if ((flags & CAR_FLAG_WRECKED) != 0) update_wrecked_car(rdram, car, i);
    }
    aero_sim_begin_frame(1);
    ctx->r29 = caller_stack;
}

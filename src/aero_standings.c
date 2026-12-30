#include "aero_car_layout.h"
#include "aero_guest.h"
#include "aero_port_seams.h"

enum {
    STANDINGS_FRAME_SIZE = 0x38,
    RANK_CHANGE_FRAMES = 30,
};

static int ranks_ahead(uint8_t* rdram, gpr entry, int32_t laps, int32_t gate, float distance) {
    const int32_t entry_laps = MEM_B(RACE_ORDER_LAPS, entry);
    if (entry_laps != laps) return entry_laps < laps;
    const int32_t entry_gate = MEM_BU(RACE_ORDER_GATE, entry);
    if (entry_gate != gate) return entry_gate < gate;
    return distance < aero_guest_load_f32(rdram, entry, RACE_ORDER_DISTANCE);
}

static void insert_standing(uint8_t* rdram, recomp_context* ctx, int32_t index) {
    const gpr car = ADD32(CARS, index * CAR_STRIDE);
    const gpr racer = ADD32(RACE_STATE, index * RACER_SIZE);
    const int32_t gate = MEM_BU(MEM_HU(CAR_WAYPOINT, car), GLOBAL_W(COURSE_GATE_ORDER));
    const int32_t laps = MEM_BU(RACE_RACERS + RACER_LAP, racer) - MEM_BU(RACE_RACERS + RACER_LAPS_BACK, racer);
    ctx->r4 = car;
    ctx->r5 = gate;
    AERO_CALL(aero_distance_to_gate);
    const float distance = ctx->f0.fl;

    gpr entry = ADD32(RACE_ORDER_TABLE, index * RACE_ORDER_SIZE);
    for (int32_t rank = index; rank > 0; --rank) {
        const gpr previous = ADD32(entry, -RACE_ORDER_SIZE);
        if (!ranks_ahead(rdram, previous, laps, gate, distance)) break;
        for (int32_t word = 0; word < RACE_ORDER_SIZE; word += 4) {
            MEM_W(word, entry) = MEM_W(word, previous);
        }
        entry = previous;
    }
    MEM_W(RACE_ORDER_CAR, entry) = (int32_t)car;
    MEM_B(RACE_ORDER_LAPS, entry) = (int8_t)laps;
    MEM_B(RACE_ORDER_GATE, entry) = (int8_t)gate;
    aero_guest_store_f32(rdram, entry, RACE_ORDER_DISTANCE, distance);
}

static void publish_rank_change(uint8_t* rdram, int32_t index) {
    const gpr car = ADD32(CARS, index * CAR_STRIDE);
    const gpr racer = ADD32(RACE_STATE, index * RACER_SIZE);
    const uint8_t previous = MEM_BU(RACE_RACERS + RACER_RANK, racer);
    const uint8_t rank = MEM_BU(CAR_RANK, car);
    MEM_B(RACE_RACERS + RACER_PREVIOUS_RANK, racer) = previous;
    MEM_B(RACE_RACERS + RACER_RANK, racer) = rank;

    int32_t change = MEM_B(RACE_RACERS + RACER_RANK_CHANGE, racer);
    if (rank != previous) {
        change = rank > previous ? RANK_CHANGE_FRAMES : -RANK_CHANGE_FRAMES;
    } else if (change > 0) {
        --change;
    } else if (change < 0) {
        ++change;
    }
    MEM_B(RACE_RACERS + RACER_RANK_CHANGE, racer) = (int8_t)change;
}

void aero_update_standings(uint8_t* rdram, recomp_context* ctx) {
    if (GLOBAL_W(COURSE_GATES) == 0 || GLOBAL_W(COURSE_GATE_ORDER) == 0) return;

    const gpr race = RACE_STATE;
    const gpr caller_stack = ctx->r29;
    ctx->r29 = ADD32(caller_stack, -STANDINGS_FRAME_SIZE);

    for (int32_t i = 0; i < MEM_BU(RACE_CAR_COUNT, race); ++i) {
        insert_standing(rdram, ctx, i);
    }
    aero_cheat_standings(rdram);
    for (int32_t i = 0; i < MEM_BU(RACE_CAR_COUNT, race); ++i) {
        MEM_B(CAR_RANK, MEM_W(i * RACE_ORDER_SIZE + RACE_ORDER_CAR, RACE_ORDER_TABLE)) = (int8_t)(i + 1);
    }
    for (int32_t i = 0; i < MEM_BU(RACE_CAR_COUNT, race); ++i) {
        publish_rank_change(rdram, i);
    }
    ctx->r29 = caller_stack;
}

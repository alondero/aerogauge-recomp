#include "aero_guest.h"
#include "aero_port_seams.h"

#define COURSE_GATES      AERO_GUEST(0x8016C470u, 0x80169470u)
#define COURSE_GATE_ORDER AERO_GUEST(0x8016C474u, 0x80169474u)
#define STANDINGS         AERO_GUEST(0x8016C478u, 0x80169478u)
#define RACE_STATE        AERO_GUEST(0x8013FC88u, 0x8013CD08u)
#define CARS              AERO_GUEST(0x8013FFB0u, 0x8013D030u)
#define CAR_STRIDE        AERO_BRANCH(0x20A0, 0x2094)

enum {
    STANDINGS_FRAME_SIZE = 0x38,
    STANDING_SIZE = 12,
    STANDING_LAPS = 4,
    STANDING_GATE = 5,
    STANDING_DISTANCE = 8,

    RACE_CAR_COUNT = 0x09,
    RACER_SIZE = 0x54,
    RACER_LAPS = 0x10,
    RACER_RANK = 0x58,
    RACER_PREVIOUS_RANK = 0x59,
    RACER_LAP_OFFSET = 0x5B,
    RACER_RANK_CHANGE = 0x60,
    RANK_CHANGE_FRAMES = 30,

    CAR_RANK = 0x08,
    CAR_WAYPOINT = 0x42,
};

static int ranks_ahead(uint8_t* rdram, gpr entry, int32_t laps, int32_t gate, float distance) {
    const int32_t entry_laps = MEM_B(STANDING_LAPS, entry);
    if (entry_laps != laps) return entry_laps < laps;
    const int32_t entry_gate = MEM_BU(STANDING_GATE, entry);
    if (entry_gate != gate) return entry_gate < gate;
    return distance < aero_guest_load_f32(rdram, entry, STANDING_DISTANCE);
}

static void insert_standing(uint8_t* rdram, recomp_context* ctx, int32_t index) {
    const gpr car = ADD32(CARS, index * CAR_STRIDE);
    const gpr racer = ADD32(RACE_STATE, index * RACER_SIZE);
    const int32_t gate = MEM_BU(MEM_HU(CAR_WAYPOINT, car), MEM_W(0, COURSE_GATE_ORDER));
    const int32_t laps = MEM_BU(RACER_LAPS, racer) - MEM_BU(RACER_LAP_OFFSET, racer);
    ctx->r4 = car;
    ctx->r5 = gate;
    AERO_CALL(0x8001D598u, 0x8001DDB0u);
    const float distance = ctx->f0.fl;

    gpr entry = ADD32(STANDINGS, index * STANDING_SIZE);
    for (int32_t rank = index; rank > 0; --rank) {
        const gpr previous = ADD32(entry, -STANDING_SIZE);
        if (!ranks_ahead(rdram, previous, laps, gate, distance)) break;
        for (int32_t word = 0; word < STANDING_SIZE; word += 4) {
            MEM_W(word, entry) = MEM_W(word, previous);
        }
        entry = previous;
    }
    MEM_W(0, entry) = (int32_t)car;
    MEM_B(STANDING_LAPS, entry) = (int8_t)laps;
    MEM_B(STANDING_GATE, entry) = (int8_t)gate;
    aero_guest_store_f32(rdram, entry, STANDING_DISTANCE, distance);
}

static void publish_rank_change(uint8_t* rdram, int32_t index) {
    const gpr car = ADD32(CARS, index * CAR_STRIDE);
    const gpr racer = ADD32(RACE_STATE, index * RACER_SIZE);
    const uint8_t previous = MEM_BU(RACER_RANK, racer);
    const uint8_t rank = MEM_BU(CAR_RANK, car);
    MEM_B(RACER_PREVIOUS_RANK, racer) = previous;
    MEM_B(RACER_RANK, racer) = rank;

    int32_t change = MEM_B(RACER_RANK_CHANGE, racer);
    if (rank != previous) {
        change = rank > previous ? RANK_CHANGE_FRAMES : -RANK_CHANGE_FRAMES;
    } else if (change > 0) {
        --change;
    } else if (change < 0) {
        ++change;
    }
    MEM_B(RACER_RANK_CHANGE, racer) = (int8_t)change;
}

void aero_update_standings(uint8_t* rdram, recomp_context* ctx) {
    if (MEM_W(0, COURSE_GATES) == 0 || MEM_W(0, COURSE_GATE_ORDER) == 0) return;

    const gpr race = RACE_STATE;
    const gpr caller_stack = ctx->r29;
    ctx->r29 = ADD32(caller_stack, -STANDINGS_FRAME_SIZE);

    for (int32_t i = 0; i < MEM_BU(RACE_CAR_COUNT, race); ++i) {
        insert_standing(rdram, ctx, i);
    }
    aero_cheat_standings(rdram);
    for (int32_t i = 0; i < MEM_BU(RACE_CAR_COUNT, race); ++i) {
        MEM_B(CAR_RANK, MEM_W(i * STANDING_SIZE, STANDINGS)) = (int8_t)(i + 1);
    }
    for (int32_t i = 0; i < MEM_BU(RACE_CAR_COUNT, race); ++i) {
        publish_rank_change(rdram, i);
    }
    ctx->r29 = caller_stack;
}

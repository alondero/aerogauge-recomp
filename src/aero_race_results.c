#include "aero_championship_layout.h"
#include "aero_race.h"
#include "aero_race_options.h"

enum {
    CHAMPIONSHIP_FIELD_DC = 0xDC,
    CHAMPIONSHIP_FIELD_DD = 0xDD,
    UNFINISHED_RANK = 8,

    GHOST_COURSE = 0x00,
    GHOST_CRAFT = 0x01,
    GHOST_PAINT = 0x02,
    GHOST_TIME = 0x04,
    GHOST_DIFFICULTY = 0x08,

    ENDLESS_RESULT_LAPS = 5,
    ENDLESS_LAST_LAP = 6,
};

static void copy_word(uint8_t* rdram, gpr to, int32_t to_offset, gpr from, int32_t from_offset) {
    MEM_W(to_offset, to) = MEM_W(from_offset, from);
}

void aero_clear_race_result(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    const gpr result = RACE_RESULT;
    MEM_B(RESULT_LAPS, result) = 0;
    MEM_B(RESULT_LAP, result) = 0;
    MEM_B(RESULT_RIVAL_LAP, result) = 0;
    MEM_B(RESULT_RANK, result) = 0;
    for (int32_t offset = RESULT_LAP_TIMES; offset <= RESULT_RIVAL_TOTAL_DISTANCE; offset += LAP_TIME_SIZE) {
        MEM_W(offset, result) = 0;
    }
}

void aero_clear_championship_rows(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    for (int32_t i = 0; i < ROW_COUNT; ++i) {
        const gpr row = ADD32(CHAMPIONSHIP_ROWS, i * ROW_SIZE);
        MEM_W(ROW_QUALIFYING_TIME, row) = 0;
        MEM_B(ROW_GRID_POSITION, row) = 0;
        MEM_W(ROW_TOTAL_TIME, row) = 0;
        MEM_B(ROW_RANK, row) = 0;
        for (int32_t lap = 0; lap < LAP_TIME_COUNT; ++lap) MEM_W(FIELD_ELEMENT_W(ROW_LAP_TIMES, lap), row) = 0;
    }
    MEM_B(CHAMPIONSHIP_FIELD_DC, CHAMPIONSHIP_ROWS) = 0;
    MEM_B(CHAMPIONSHIP_FIELD_DD, CHAMPIONSHIP_ROWS) = 0;
}

static void publish_ranked_rival(uint8_t* rdram, int32_t rank, int use_total_time) {
    const gpr result = RACE_RESULT;
    for (int32_t i = 1; i < RACER_COUNT; ++i) {
        const gpr racer = aero_racer(i);
        if (MEM_BU(RACER_RANK, racer) != rank) continue;
        MEM_B(RESULT_RIVAL_LAP, result) = aero_race_shown_lap(MEM_B(RACE_LAPS, RACE_STATE), MEM_BU(RACER_LAP, racer));
        for (int32_t lap = 0; lap < LAP_TIME_COUNT; ++lap) {
            copy_word(rdram, result, FIELD_ELEMENT_W(RESULT_RIVAL_LAP_TIMES, lap), racer,
                      FIELD_ELEMENT_W(RACER_LAP_TIMES, lap));
            copy_word(rdram, result, FIELD_ELEMENT_W(RESULT_RIVAL_LAP_DISTANCES, lap), racer,
                      FIELD_ELEMENT_W(RACER_LAP_DISTANCES, lap));
        }
        if (use_total_time) copy_word(rdram, result, RESULT_RIVAL_TOTAL_TIME, racer, RACER_TOTAL_TIME);
        else copy_word(rdram, result, RESULT_RIVAL_TOTAL_TIME, RACE_STATE, RACE_ELAPSED);
        copy_word(rdram, result, RESULT_RIVAL_TOTAL_DISTANCE, racer, RACER_TOTAL_DISTANCE);
        return;
    }
}

void aero_publish_ranked_rival(uint8_t* rdram, recomp_context* ctx) {
    publish_ranked_rival(rdram, (int32_t)ctx->r4, (int32_t)ctx->r5 != 0);
}

static void publish_versus_rival(uint8_t* rdram) {
    const gpr racer = aero_racer(1);
    const gpr result = RACE_RESULT;
    const int32_t laps = (uint8_t)aero_race_shown_lap(MEM_B(RACE_LAPS, RACE_STATE), MEM_BU(RACER_LAP, racer));
    MEM_B(RESULT_RIVAL_LAP, result) = (int8_t)laps;
    for (int32_t lap = 0; lap < LAP_TIME_COUNT; ++lap) {
        MEM_W(FIELD_ELEMENT_W(RESULT_RIVAL_LAP_TIMES, lap),
              result) = lap < laps ? MEM_W(FIELD_ELEMENT_W(RACER_LAP_TIMES, lap), racer) : 0;
    }
    copy_word(rdram, result, RESULT_RIVAL_TOTAL_TIME, racer, RACER_TOTAL_TIME);
}

static void publish_race_rival(uint8_t* rdram) {
    const int32_t rank = MEM_BU(RACER_RANK, aero_racer(0));
    const int finished = aero_race_outcome(rdram, 0) == OUTCOME_FINISHED;
    if (rank >= 2) publish_ranked_rival(rdram, 1, finished || MEM_B(RACE_WINNER, RACE_STATE) != RACE_WINNER_NONE);
    else if (rank == 1 && !finished) publish_ranked_rival(rdram, 2, 0);
}

static void publish_player_result(uint8_t* rdram) {
    const gpr racer = aero_racer(0);
    const gpr result = RACE_RESULT;
    for (int32_t lap = 0; lap < LAP_TIME_COUNT; ++lap) {
        const int reached = lap < MEM_BU(RESULT_LAP, result);
        MEM_W(FIELD_ELEMENT_W(RESULT_LAP_TIMES, lap), result) = reached ? MEM_W(FIELD_ELEMENT_W(RACER_LAP_TIMES, lap),
                                                                                racer) : 0;
        MEM_W(FIELD_ELEMENT_W(RESULT_LAP_DISTANCES, lap), result) = reached ? MEM_W(FIELD_ELEMENT_W(RACER_LAP_DISTANCES,
                                                                                                    lap), racer) : 0;
    }
    copy_word(rdram, result, RESULT_TOTAL_TIME, racer, RACER_TOTAL_TIME);
    copy_word(rdram, result, RESULT_TOTAL_DISTANCE, racer, RACER_TOTAL_DISTANCE);
}

static void publish_result_header(uint8_t* rdram) {
    const gpr racer = aero_racer(0);
    const gpr result = RACE_RESULT;
    const int32_t mode = aero_race_mode(rdram);
    const int32_t lap = MEM_BU(RACER_LAP, racer);
    if (mode == RACE_MODE_TIME_ATTACK && MEM_BU(SETUP_ENDLESS_LAPS, RACE_SETUP) == 1) {
        MEM_B(RESULT_LAPS, result) = ENDLESS_RESULT_LAPS;
        MEM_B(RESULT_LAP, result) = (int8_t)(lap > ENDLESS_LAST_LAP ? ENDLESS_LAST_LAP : lap);
    } else {
        const int32_t laps = MEM_B(RACE_LAPS, RACE_STATE);
        MEM_B(RESULT_LAPS, result) = (int8_t)aero_race_shown_laps(laps);
        MEM_B(RESULT_LAP, result) = aero_race_shown_lap(laps, lap);
    }
    const int ranked = mode != RACE_MODE_VERSUS || aero_race_outcome(rdram, 0) == OUTCOME_FINISHED ||
                       aero_race_outcome(rdram, 1) == OUTCOME_FINISHED;
    MEM_B(RESULT_RANK, result) = ranked ? MEM_B(RACER_RANK, racer) : 0;
}

static int keeps_saved_ghost(uint8_t* rdram) {
    const uint32_t saved_time = MEM_W(GHOST_TIME, GHOST_RECORD);
    if (saved_time == 0) return 0;
    if (MEM_B(SETUP_COURSE, RACE_SETUP) != MEM_BU(GHOST_COURSE, GHOST_RECORD)) return 0;
    if (MEM_B(SETUP_DIFFICULTY, RACE_SETUP) != MEM_B(GHOST_DIFFICULTY, GHOST_RECORD)) return 0;
    return (uint32_t)MEM_W(RESULT_TOTAL_TIME, RACE_RESULT) >= saved_time;
}

static void save_ghost(uint8_t* rdram) {
    const gpr setup = RACE_SETUP;
    const gpr ghost = GHOST_RECORD;
    GLOBAL_W(SAVED_GHOST_SLOT) = GLOBAL_W(RECORDED_GHOST);
    if (keeps_saved_ghost(rdram)) return;
    GLOBAL_W(RECORDED_GHOST) ^= 1;
    MEM_B(GHOST_DIFFICULTY, ghost) = MEM_B(SETUP_DIFFICULTY, setup);
    MEM_B(GHOST_COURSE, ghost) = MEM_B(SETUP_COURSE, setup);
    MEM_B(GHOST_CRAFT, ghost) = MEM_B(SETUP_CRAFT, setup);
    MEM_B(GHOST_PAINT, ghost) = MEM_B(SETUP_PAINT, setup);
    copy_word(rdram, ghost, GHOST_TIME, RACE_RESULT, RESULT_TOTAL_TIME);
}

static void save_race_row(uint8_t* rdram, gpr row) {
    const gpr result = RACE_RESULT;
    const int32_t reached = MEM_BU(RESULT_LAP, result);
    for (int32_t lap = 1; lap < reached; ++lap) {
        copy_word(rdram, row, FIELD_ELEMENT_W(ROW_LAP_TIMES, lap), result, FIELD_ELEMENT_W(RESULT_LAP_TIMES, lap));
    }
    if (MEM_BU(RESULT_LAPS, result) < reached) {
        MEM_B(ROW_RANK, row) = MEM_B(RESULT_RANK, result);
        copy_word(rdram, row, ROW_TOTAL_TIME, result, RESULT_TOTAL_TIME);
    } else {
        MEM_B(ROW_RANK, row) = UNFINISHED_RANK;
        MEM_W(ROW_TOTAL_TIME, row) = 0;
    }
}

static void save_qualifying_row(uint8_t* rdram, gpr row) {
    const int32_t reached = MEM_BU(RESULT_LAP, RACE_RESULT);
    const uint32_t first = MEM_W(FIELD_ELEMENT_W(RESULT_LAP_TIMES, 1), RACE_RESULT);
    const uint32_t second = MEM_W(FIELD_ELEMENT_W(RESULT_LAP_TIMES, 2), RACE_RESULT);
    if (reached < 2) MEM_W(ROW_QUALIFYING_TIME, row) = 0;
    else if (reached == 2) MEM_W(ROW_QUALIFYING_TIME, row) = (int32_t)first;
    else if (reached == 3) MEM_W(ROW_QUALIFYING_TIME, row) = (int32_t)(first < second ? first : second);
}

void aero_save_championship_row(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    const gpr row = ADD32(CHAMPIONSHIP_ROWS, MEM_B(SETUP_COURSE, RACE_SETUP) * ROW_SIZE);
    const int32_t mode = aero_race_mode(rdram);
    if (mode == RACE_MODE_CHAMPIONSHIP) save_race_row(rdram, row);
    else if (mode == RACE_MODE_CHAMPIONSHIP_QUALIFYING) save_qualifying_row(rdram, row);
}

void aero_publish_race_result(uint8_t* rdram, recomp_context* ctx) {
    const int32_t mode = aero_race_mode(rdram);
    publish_result_header(rdram);
    if (mode == RACE_MODE_VERSUS) publish_versus_rival(rdram);
    else if (mode == RACE_MODE_SINGLE_RACE || mode == RACE_MODE_CHAMPIONSHIP) publish_race_rival(rdram);
    publish_player_result(rdram);
    if (mode == RACE_MODE_TIME_ATTACK && aero_race_outcome(rdram, 0) == OUTCOME_FINISHED) save_ghost(rdram);
    aero_save_championship_row(rdram, ctx);
}

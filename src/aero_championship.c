#include "aero_results_screen.h"

#define RACERS             AERO_GUEST(0x8013FC88u, 0x8013CD08u)
#define TYPICAL_TIMES      AERO_GUEST(0x800973E0u, 0x80094C50u)
#define COURSE_LENGTHS     AERO_GUEST(0x80097428u, 0x80094C98u)
#define RIVAL_CANDIDATES   AERO_GUEST(0x8019E208u, 0x8019B208u)
#define PLAYER_ROW         AERO_GUEST(0x8019E20Fu, 0x8019B20Fu)

enum {
    NO_CRAFT = -1,
    FIRST_CLASS_CRAFT = 5,
    SECOND_CLASS_CRAFT = 4,
    RIVAL_COUNT = 7,
    TIMES_PER_GROUP = 24,
    TIME_BETWEEN_PLACES = 5000000,
    TIME_SPREAD = 1500,
    TIME_UNIT = 1000,
    RACER_SIZE = 0x54,
    RACER_POSITION = 0x58,
    CRAFT_PRESENT = 0x00,
    CRAFT_TOTAL = 0x0A,
    CRAFT_ROUND = 0x14,
    HIGHEST_POINTS_PLACE = 6,
    ALREADY_QUALIFIED = 8,
    OUT_OF_REACH = -1,
    LAST_ADVISED_COURSE = 2,
};

static int32_t setup_field(uint8_t* rdram, int32_t field) {
    return MEM_B(field, RACE_SETUP);
}

static int32_t grid_craft(uint8_t* rdram, int row) {
    return MEM_B(0, ADD32(STARTING_GRID, row));
}

static void set_race_order(uint8_t* rdram, int row, int32_t craft) {
    MEM_B(0, ADD32(RACE_ORDER, row)) = (int8_t)craft;
}

static void set_grid_craft(uint8_t* rdram, int row, int32_t craft) {
    MEM_B(0, ADD32(STARTING_GRID, row)) = (int8_t)craft;
}

static void set_order_time(uint8_t* rdram, int row, uint32_t time) {
    MEM_W(ORDER_TIMES, ADD32(RACE_ORDER, row * 4)) = (int32_t)time;
}

static int32_t next_random(uint8_t* rdram) {
    return (int32_t)aero_random(rdram);
}

static int is_craft_placed(uint8_t* rdram, int32_t craft, int rows) {
    for (int row = 0; row < rows; ++row) {
        if (grid_craft(rdram, row) == craft) return 1;
    }
    return 0;
}

static int32_t rivals_in_player_class(uint8_t* rdram) {
    const int32_t craft = setup_field(rdram, SETUP_CRAFT);
    return craft > 0 && craft < 6 ? SECOND_CLASS_CRAFT : FIRST_CLASS_CRAFT;
}

static void choose_random_rivals(uint8_t* rdram, int record_candidates) {
    int32_t class_rows = rivals_in_player_class(rdram);
    uint8_t candidates = 0;
    for (int row = 0; row < RACER_ROWS; ++row) {
        if (grid_craft(rdram, row) == NO_CRAFT) {
            if (row < class_rows) ++class_rows;
            continue;
        }
        int32_t craft;
        do {
            craft = row < class_rows ? next_random(rdram) % 5 + 1 : next_random(rdram) % 4 + 6;
        } while (craft == setup_field(rdram, SETUP_CRAFT) || is_craft_placed(rdram, craft, row));
        set_grid_craft(rdram, row, craft);
        set_race_order(rdram, row, craft);
        if (record_candidates) MEM_B(0, ADD32(RIVAL_CANDIDATES, candidates++)) = (int8_t)craft;
    }
}

static void sort_candidates(uint8_t* rdram) {
    for (int first = 0; first < RIVAL_COUNT - 1; ++first) {
        for (int second = first + 1; second < RIVAL_COUNT; ++second) {
            const uint8_t upper = MEM_BU(0, ADD32(RIVAL_CANDIDATES, first));
            const uint8_t lower = MEM_BU(0, ADD32(RIVAL_CANDIDATES, second));
            if (lower >= upper) continue;
            MEM_B(0, ADD32(RIVAL_CANDIDATES, first)) = (int8_t)lower;
            MEM_B(0, ADD32(RIVAL_CANDIDATES, second)) = (int8_t)upper;
        }
    }
}

static void shuffle_candidates(uint8_t* rdram) {
    const int32_t class_count = rivals_in_player_class(rdram);
    int32_t class_rows = class_count;
    for (int row = 0; row < RACER_ROWS; ++row) {
        if (grid_craft(rdram, row) == NO_CRAFT) {
            if (row < class_rows) ++class_rows;
            continue;
        }
        int32_t candidate;
        do {
            candidate = row < class_rows ? next_random(rdram) % class_count
                                         : next_random(rdram) % (RIVAL_COUNT - class_count) + class_count;
        } while (is_craft_placed(rdram, MEM_BU(0, ADD32(RIVAL_CANDIDATES, candidate)), row));
        const uint8_t craft = MEM_BU(0, ADD32(RIVAL_CANDIDATES, candidate));
        set_grid_craft(rdram, row, craft);
        set_race_order(rdram, row, craft);
    }
}

static void choose_rivals(uint8_t* rdram) {
    const int32_t mode = setup_field(rdram, SETUP_MODE);
    if (mode == RACE_MODE_SINGLE_START) {
        choose_random_rivals(rdram, 0);
    } else if (mode == RACE_MODE_CHAMPIONSHIP_START) {
        if (setup_field(rdram, SETUP_COURSE) == 0) {
            choose_random_rivals(rdram, 1);
            sort_candidates(rdram);
        } else {
            shuffle_candidates(rdram);
        }
    }
}

void aero_choose_rivals(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    choose_rivals(rdram);
}

static uint32_t player_qualifying_time(uint8_t* rdram, uint32_t unset) {
    const uint32_t first = (uint32_t)MEM_W(RESULT_LAP_TIMES + 4, RACE_RESULT);
    const uint32_t second = (uint32_t)MEM_W(RESULT_LAP_TIMES + 8, RACE_RESULT);
    const uint8_t current_lap = MEM_BU(RESULT_CURRENT_LAP, RACE_RESULT);
    if (current_lap < 2) return TIME_MISSING;
    if (current_lap == 2) return first;
    if (current_lap == 3) return second < first ? second : first;
    return unset;
}

static uint32_t rival_time(uint8_t* rdram, int32_t rivals) {
    const uint32_t delay = (uint32_t)(next_random(rdram) / (rivals + 2) % TIME_SPREAD * TIME_UNIT);
    if (rivals >= RIVAL_COUNT) return TIME_MISSING + delay;
    const int32_t typical = setup_field(rdram, SETUP_GROUP) * TIMES_PER_GROUP + setup_field(rdram, SETUP_COURSE) * 4;
    return delay + (uint32_t)MEM_W(0, ADD32(TYPICAL_TIMES, typical)) + (uint32_t)rivals * TIME_BETWEEN_PLACES;
}

static void order_qualifying(uint8_t* rdram, uint32_t unset) {
    const uint32_t player_time = player_qualifying_time(rdram, unset);
    int player_placed = 0;
    int32_t rivals = 0;
    for (int row = 0; row < RACER_ROWS; ++row, ++rivals) {
        const uint32_t time = rival_time(rdram, rivals);
        if (!player_placed && time >= player_time) {
            set_order_time(rdram, row, player_time);
            set_grid_craft(rdram, row, NO_CRAFT);
            MEM_B(SETUP_PLACE, RACE_SETUP) = (int8_t)(rivals + 1);
            set_race_order(rdram, row, setup_field(rdram, SETUP_CRAFT));
            MEM_B(0, PLAYER_ROW) = (int8_t)row;
            player_placed = 1;
            ++row;
        }
        if (row >= RACER_ROWS) break;
        set_order_time(rdram, row, time);
        set_grid_craft(rdram, row, 0);
    }
    choose_rivals(rdram);
}

static void order_finished_race(uint8_t* rdram) {
    const uint8_t place = MEM_BU(RESULT_PLACE, RACE_RESULT);
    int racer = 1;
    for (int row = 0; row < RACER_ROWS; ++row) {
        const int32_t craft = grid_craft(rdram, row);
        if (craft == NO_CRAFT) {
            set_race_order(rdram, (uint8_t)(place - 1), setup_field(rdram, SETUP_CRAFT));
        } else {
            const uint8_t position = MEM_BU(RACER_POSITION, ADD32(RACERS, racer++ * RACER_SIZE));
            set_race_order(rdram, (uint8_t)(position - 1), craft);
        }
    }
    MEM_B(SETUP_PLACE, RACE_SETUP) = (int8_t)place;
}

static void order_player_last(uint8_t* rdram) {
    uint8_t row = 0;
    for (int placed = 0; placed < RACER_ROWS;) {
        const int32_t craft = grid_craft(rdram, row++);
        if (craft != NO_CRAFT) set_race_order(rdram, placed++, craft);
    }
    MEM_B(SETUP_PLACE, RACE_SETUP) = RACER_ROWS;
    set_race_order(rdram, RACER_ROWS - 1, setup_field(rdram, SETUP_CRAFT));
}

void aero_order_race_results(uint8_t* rdram, recomp_context* ctx) {
    enum { UNSET_TIME = -0x0C };
    const uint32_t unset = (uint32_t)MEM_W(UNSET_TIME, ctx->r29);
    aero_random(rdram);
    switch (setup_field(rdram, SETUP_MODE)) {
        case RACE_MODE_SINGLE_START:
        case RACE_MODE_CHAMPIONSHIP_START:
            order_qualifying(rdram, unset);
            break;
        case RACE_MODE_SINGLE_RACE:
        case RACE_MODE_CHAMPIONSHIP:
            if (MEM_BU(RESULT_RACE_LAPS, RACE_RESULT) < MEM_BU(RESULT_CURRENT_LAP, RACE_RESULT)) {
                order_finished_race(rdram);
            } else {
                order_player_last(rdram);
            }
            break;
        default:
            break;
    }
}

static float unsigned_to_float(uint32_t value) {
    const float converted = (float)(int32_t)value;
    return (int32_t)value < 0 ? converted + 4294967296.0f : converted;
}

void aero_estimate_finish_time(uint8_t* rdram, recomp_context* ctx) {
    const float progress = aero_guest_load_f32(rdram, RACE_RESULT, RESULT_PROGRESS);
    const uint32_t length = (uint32_t)MEM_W(0, ADD32(COURSE_LENGTHS, setup_field(rdram, SETUP_COURSE) * 4));
    const uint32_t remaining = length - aero_float_to_u32(progress);
    const uint32_t elapsed = (uint32_t)MEM_W(RESULT_ELAPSED_TIME, RACE_RESULT);
    const uint32_t time_per_unit = aero_float_to_u32(unsigned_to_float(elapsed) / progress);
    ctx->r2 = (gpr)(int32_t)(remaining * time_per_unit + elapsed);
}

static uint8_t standing_value(uint8_t* rdram, int32_t field, int row) {
    return MEM_BU(field, ADD32(STANDINGS, row));
}

static void set_standing(uint8_t* rdram, int32_t field, int row, uint8_t value) {
    MEM_B(field, ADD32(STANDINGS, row)) = (int8_t)value;
}

static void swap_standing(uint8_t* rdram, int32_t field, int first, int second) {
    const uint8_t value = standing_value(rdram, field, first);
    set_standing(rdram, field, first, standing_value(rdram, field, second));
    set_standing(rdram, field, second, value);
}

static void collect_points(uint8_t* rdram, int with_craft) {
    int row = 0;
    for (int craft = 0; craft < CRAFT_COUNT; ++craft) {
        const gpr points = ADD32(CRAFT_POINTS, craft);
        if (MEM_BU(CRAFT_PRESENT, points) == 0) continue;
        if (with_craft) set_standing(rdram, STANDING_CRAFT, row, craft);
        const uint8_t total = MEM_BU(CRAFT_TOTAL, points);
        const uint8_t round = MEM_BU(CRAFT_ROUND, points);
        set_standing(rdram, STANDING_TOTAL, row, total);
        set_standing(rdram, STANDING_ROUND, row, round);
        ++row;
    }
}

static int is_ranked_below(uint8_t* rdram, int first, int second, int with_craft) {
    const uint8_t first_total = standing_value(rdram, STANDING_TOTAL, first);
    const uint8_t second_total = standing_value(rdram, STANDING_TOTAL, second);
    if (first_total != second_total) return first_total < second_total;
    return with_craft && standing_value(rdram, STANDING_ROUND, first) < standing_value(rdram, STANDING_ROUND, second);
}

static void sort_standings(uint8_t* rdram, int with_craft) {
    for (int first = 0; first < RACER_ROWS - 1; ++first) {
        for (int second = first + 1; second < RACER_ROWS; ++second) {
            if (!is_ranked_below(rdram, first, second, with_craft)) continue;
            swap_standing(rdram, STANDING_TOTAL, first, second);
            swap_standing(rdram, STANDING_ROUND, first, second);
            if (with_craft) swap_standing(rdram, STANDING_CRAFT, first, second);
        }
    }
}

static void start_standings(uint8_t* rdram) {
    for (int row = 0; row < RACER_ROWS; ++row) {
        const uint8_t craft = MEM_BU(0, ADD32(RACE_ORDER, row));
        const uint8_t points = MEM_BU(0, ADD32(PLACE_POINTS, row));
        set_standing(rdram, STANDING_CRAFT, row, craft);
        MEM_B(CRAFT_TOTAL, ADD32(CRAFT_POINTS, craft)) = (int8_t)points;
        MEM_B(CRAFT_ROUND, ADD32(CRAFT_POINTS, craft)) = (int8_t)points;
        MEM_B(0, ADD32(PREVIOUS_RANKS, row)) = row < RACER_ROWS - 1 ? row + 1 : row;
    }
    collect_points(rdram, 0);
    sort_standings(rdram, 0);
}

static void rank_by_points(uint8_t* rdram, gpr ranks, int first_rank) {
    int rank = first_rank;
    MEM_B(0, ranks) = (int8_t)rank;
    for (int row = 1; row < RACER_ROWS; ++row) {
        if (standing_value(rdram, STANDING_TOTAL, row) != standing_value(rdram, STANDING_TOTAL, row - 1)) {
            rank = row + first_rank;
        }
        MEM_B(0, ADD32(ranks, row)) = (int8_t)rank;
    }
}

static uint8_t rank_movement(uint8_t before, uint8_t after) {
    if (before == after) return MOVEMENT_LEVEL;
    return before < after ? MOVEMENT_DOWN : MOVEMENT_UP;
}

static void add_race_points(uint8_t* rdram, uint8_t* ranks_before) {
    uint8_t crafts_before[RACER_ROWS];
    for (int row = 0; row < RACER_ROWS; ++row) {
        const gpr craft = ADD32(CRAFT_POINTS, MEM_BU(0, ADD32(RACE_ORDER, row)));
        const uint8_t points = MEM_BU(0, ADD32(PLACE_POINTS, row));
        const uint8_t total = MEM_BU(CRAFT_TOTAL, craft) + points;
        if (!aero_japan) crafts_before[row] = standing_value(rdram, STANDING_CRAFT, row);
        MEM_B(CRAFT_TOTAL, craft) = (int8_t)total;
        if (aero_japan) crafts_before[row] = standing_value(rdram, STANDING_CRAFT, row);
        MEM_B(CRAFT_ROUND, craft) = (int8_t)points;
    }
    collect_points(rdram, 1);
    sort_standings(rdram, 1);
    for (int row = 0; row < RACER_ROWS; ++row) {
        const uint8_t craft = standing_value(rdram, STANDING_CRAFT, row);
        int before = 0;
        while (before < RACER_ROWS && crafts_before[before] != craft) ++before;
        if (before < RACER_ROWS) ranks_before[row] = MEM_BU(0, ADD32(PREVIOUS_RANKS, before));
    }
}

static void update_rank_movements(uint8_t* rdram, const uint8_t* ranks_before) {
    rank_by_points(rdram, PREVIOUS_RANKS, 1);
    for (int row = 0; row < RACER_ROWS; ++row) {
        const uint8_t rank = MEM_BU(0, ADD32(PREVIOUS_RANKS, row));
        set_standing(rdram, STANDING_MOVEMENT, row, rank_movement(ranks_before[row], rank));
    }
}

static int32_t place_needed_to_qualify(uint8_t* rdram, uint8_t total, uint8_t needed) {
    if (total >= needed) return ALREADY_QUALIFIED;
    const uint8_t missing = needed - total;
    for (int place = HIGHEST_POINTS_PLACE; place > 0; --place) {
        if (missing >= MEM_BU(0, ADD32(PLACE_POINTS, place - 1))) return place;
    }
    return OUT_OF_REACH;
}

static void advise_next_place(uint8_t* rdram, int32_t course) {
    for (int row = 0; row < RACER_ROWS; ++row) {
        if (!aero_is_player_craft(rdram, standing_value(rdram, STANDING_CRAFT, row))) continue;
        const uint8_t needed = MEM_BU(1, ADD32(COURSE_QUALIFY, course));
        MEM_B(SETUP_NEEDED_PLACE, RACE_SETUP) =
            (int8_t)place_needed_to_qualify(rdram, standing_value(rdram, STANDING_TOTAL, row), needed);
        return;
    }
}

static void count_player_win(uint8_t* rdram, int32_t counter) {
    if (setup_field(rdram, SETUP_PLACE) == 1) MEM_B(counter, STANDINGS) = MEM_BU(counter, STANDINGS) + 1;
}

void aero_score_championship(uint8_t* rdram, recomp_context* ctx) {
    enum { UNSET_RANKS = -0x0C };
    const int32_t mode = setup_field(rdram, SETUP_MODE);
    if (mode == RACE_MODE_CHAMPIONSHIP_START) count_player_win(rdram, STANDING_RACE_WINS);
    if (mode != RACE_MODE_CHAMPIONSHIP) return;
    const int32_t course = setup_field(rdram, SETUP_COURSE);
    if (course == 0) {
        start_standings(rdram);
    } else {
        uint8_t ranks_before[RACER_ROWS];
        for (int row = 0; row < RACER_ROWS; ++row) ranks_before[row] = MEM_BU(UNSET_RANKS + row, ctx->r29);
        add_race_points(rdram, ranks_before);
        update_rank_movements(rdram, ranks_before);
    }
    rank_by_points(rdram, ADD32(STANDINGS, STANDING_RANK), 0);
    count_player_win(rdram, STANDING_LEAD_COUNT);
    if (course >= 0 && course <= LAST_ADVISED_COURSE) advise_next_place(rdram, course);
}

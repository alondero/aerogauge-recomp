#include "aero_results_screen.h"
#include "aero_race_options.h"
#include "aero_settings.h"

enum {
    NO_CRAFT = -1,
    FIRST_ROUND = 0,
    NEXT_ROUND = 1,
    FIRST_LAP = 1,
    SECOND_LAP = 2,
    FIRST_CLASS_START = 1,
    FIRST_CLASS_COUNT = 5,
    SECOND_CLASS_START = 6,
    SECOND_CLASS_COUNT = 4,
    RIVAL_COUNT = 7,
    ROUNDS_PER_GROUP = 6,
    TIME_BETWEEN_PLACES = 5000000,
    TIME_SPREAD = 1500,
    TIME_UNIT = 1000,
    LAST_POINTS_PLACE = 6,
    ALREADY_QUALIFIED = 8,
    OUT_OF_REACH = -1,
    LAST_ADVISED_COURSE = 2,
    MIDDLE_START = 4,
    STIR_MASK = 0xFF,
};

static int32_t setup_field(uint8_t* rdram, int32_t field) {
    return MEM_B(field, RACE_SETUP);
}

static int32_t grid_craft(uint8_t* rdram, int row) {
    return POINTEE_B(ADD32(RIVAL_ROSTER, row));
}

static void set_race_order(uint8_t* rdram, int row, int32_t craft) {
    POINTEE_B(ADD32(RACE_ORDER, row)) = (int8_t)craft;
}

static void set_grid_craft(uint8_t* rdram, int row, int32_t craft) {
    POINTEE_B(ADD32(RIVAL_ROSTER, row)) = (int8_t)craft;
}

static void set_order_time(uint8_t* rdram, int row, uint32_t time) {
    MEM_W(ORDER_TIMES, ELEMENT_ADDRESS_W(RACE_ORDER, row)) = (int32_t)time;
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
    return craft >= FIRST_CLASS_START && craft < SECOND_CLASS_START ? SECOND_CLASS_COUNT : FIRST_CLASS_COUNT;
}

static void choose_random_rivals(uint8_t* rdram, int record_candidates) {
    int32_t class_rows = rivals_in_player_class(rdram);
    uint8_t candidates = 0;
    for (int row = 0; row < RACER_COUNT; ++row) {
        if (grid_craft(rdram, row) == NO_CRAFT) {
            if (row < class_rows) ++class_rows;
            continue;
        }
        int32_t craft;
        do {
            craft = row < class_rows ? next_random(rdram) % FIRST_CLASS_COUNT + FIRST_CLASS_START
                                     : next_random(rdram) % SECOND_CLASS_COUNT + SECOND_CLASS_START;
        } while (craft == setup_field(rdram, SETUP_CRAFT) || is_craft_placed(rdram, craft, row));
        set_grid_craft(rdram, row, craft);
        set_race_order(rdram, row, craft);
        if (record_candidates) POINTEE_B(ADD32(RIVAL_CANDIDATES, candidates++)) = (int8_t)craft;
    }
}

static void sort_candidates(uint8_t* rdram) {
    for (int first = 0; first < RIVAL_COUNT - 1; ++first) {
        for (int second = first + 1; second < RIVAL_COUNT; ++second) {
            const uint8_t upper = POINTEE_BU(ADD32(RIVAL_CANDIDATES, first));
            const uint8_t lower = POINTEE_BU(ADD32(RIVAL_CANDIDATES, second));
            if (lower >= upper) continue;
            POINTEE_B(ADD32(RIVAL_CANDIDATES, first)) = (int8_t)lower;
            POINTEE_B(ADD32(RIVAL_CANDIDATES, second)) = (int8_t)upper;
        }
    }
}

static void shuffle_candidates(uint8_t* rdram) {
    const int32_t class_count = rivals_in_player_class(rdram);
    int32_t class_rows = class_count;
    for (int row = 0; row < RACER_COUNT; ++row) {
        if (grid_craft(rdram, row) == NO_CRAFT) {
            if (row < class_rows) ++class_rows;
            continue;
        }
        int32_t candidate;
        do {
            candidate = row < class_rows ? next_random(rdram) % class_count
                                         : next_random(rdram) % (RIVAL_COUNT - class_count) + class_count;
        } while (is_craft_placed(rdram, POINTEE_BU(ADD32(RIVAL_CANDIDATES, candidate)), row));
        const uint8_t craft = POINTEE_BU(ADD32(RIVAL_CANDIDATES, candidate));
        set_grid_craft(rdram, row, craft);
        set_race_order(rdram, row, craft);
    }
}

static void choose_rivals(uint8_t* rdram) {
    const int32_t mode = setup_field(rdram, SETUP_MODE);
    if (mode == RACE_MODE_SINGLE_QUALIFYING) {
        choose_random_rivals(rdram, 0);
    } else if (mode == RACE_MODE_CHAMPIONSHIP_QUALIFYING) {
        if (setup_field(rdram, SETUP_COURSE) == FIRST_ROUND) {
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
    const uint32_t first = (uint32_t)MEM_W(RESULT_LAP_TIMES + FIRST_LAP * LAP_TIME_SIZE, RACE_RESULT);
    const uint32_t second = (uint32_t)MEM_W(RESULT_LAP_TIMES + SECOND_LAP * LAP_TIME_SIZE, RACE_RESULT);
    const uint8_t current_lap = MEM_BU(RESULT_LAP, RACE_RESULT);
    if (current_lap <= FIRST_LAP) return TIME_MISSING;
    if (current_lap == FIRST_LAP + 1) return first;
    if (current_lap == SECOND_LAP + 1) return second < first ? second : first;
    return unset;
}

static uint32_t rival_time(uint8_t* rdram, int32_t rivals) {
    const uint32_t delay = (uint32_t)(next_random(rdram) / (rivals + 2) % TIME_SPREAD * TIME_UNIT);
    if (rivals >= RIVAL_COUNT) return TIME_MISSING + delay;
    const int32_t typical =
        setup_field(rdram, SETUP_DIFFICULTY) * ROUNDS_PER_GROUP + setup_field(rdram, SETUP_COURSE);
    return delay + (uint32_t)POINTEE_W(ELEMENT_ADDRESS_W(TYPICAL_TIMES, typical)) +
           (uint32_t)rivals * TIME_BETWEEN_PLACES;
}

static void order_qualifying(uint8_t* rdram, uint32_t unset) {
    const uint32_t player_time = player_qualifying_time(rdram, unset);
    int player_placed = 0;
    int32_t rivals = 0;
    for (int row = 0; row < RACER_COUNT; ++row, ++rivals) {
        const uint32_t time = rival_time(rdram, rivals);
        if (!player_placed && time >= player_time) {
            set_order_time(rdram, row, player_time);
            set_grid_craft(rdram, row, NO_CRAFT);
            MEM_B(SETUP_START_POSITION, RACE_SETUP) = (int8_t)(rivals + 1);
            set_race_order(rdram, row, setup_field(rdram, SETUP_CRAFT));
            GLOBAL_B(PLAYER_ROW) = (int8_t)row;
            player_placed = 1;
            ++row;
        }
        if (row >= RACER_COUNT) break;
        set_order_time(rdram, row, time);
        set_grid_craft(rdram, row, 0);
    }
    choose_rivals(rdram);
}

static void draw_starting_grid(uint8_t* rdram, int32_t start_position) {
    const int player_row = start_position - 1;
    for (int row = 0; row < RACER_COUNT; ++row) set_grid_craft(rdram, row, row == player_row ? NO_CRAFT : 0);
    MEM_B(SETUP_START_POSITION, RACE_SETUP) = (int8_t)start_position;
    set_race_order(rdram, player_row, setup_field(rdram, SETUP_CRAFT));
    GLOBAL_B(PLAYER_ROW) = (int8_t)player_row;
    if (setup_field(rdram, SETUP_MODE) == RACE_MODE_CHAMPIONSHIP_QUALIFYING && GLOBAL_BU(RIVALS_CHOSEN) == 0) {
        choose_random_rivals(rdram, 1);
        sort_candidates(rdram);
    } else {
        choose_rivals(rdram);
    }
}

static void order_finished_race(uint8_t* rdram) {
    const uint8_t place = MEM_BU(RESULT_RANK, RACE_RESULT);
    int racer = 1;
    for (int row = 0; row < RACER_COUNT; ++row) {
        const int32_t craft = grid_craft(rdram, row);
        if (craft == NO_CRAFT) {
            set_race_order(rdram, (uint8_t)(place - 1), setup_field(rdram, SETUP_CRAFT));
        } else {
            const uint8_t position = MEM_BU(RACE_RACERS + RACER_RANK, ADD32(RACE_STATE, racer++ * RACER_SIZE));
            set_race_order(rdram, (uint8_t)(position - 1), craft);
        }
    }
    MEM_B(SETUP_START_POSITION, RACE_SETUP) = (int8_t)place;
}

static void order_player_last(uint8_t* rdram) {
    uint8_t row = 0;
    for (int placed = 0; placed < RACER_COUNT;) {
        const int32_t craft = grid_craft(rdram, row++);
        if (craft != NO_CRAFT) set_race_order(rdram, placed++, craft);
    }
    MEM_B(SETUP_START_POSITION, RACE_SETUP) = RACER_COUNT;
    set_race_order(rdram, RACER_COUNT - 1, setup_field(rdram, SETUP_CRAFT));
}

void aero_order_race_results(uint8_t* rdram, recomp_context* ctx) {
    enum { UNSET_TIME = -0x0C };
    const uint32_t unset = (uint32_t)MEM_W(UNSET_TIME, ctx->r29);
    aero_random(rdram);
    switch (setup_field(rdram, SETUP_MODE)) {
        case RACE_MODE_SINGLE_QUALIFYING:
        case RACE_MODE_CHAMPIONSHIP_QUALIFYING:
            order_qualifying(rdram, unset);
            break;
        case RACE_MODE_SINGLE_RACE:
        case RACE_MODE_CHAMPIONSHIP:
            if (MEM_BU(RESULT_LAPS, RACE_RESULT) < MEM_BU(RESULT_LAP, RACE_RESULT)) {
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
    const float progress = aero_guest_load_f32(rdram, RACE_RESULT, RESULT_RIVAL_TOTAL_DISTANCE);
    const uint32_t length = (uint32_t)POINTEE_W(ELEMENT_ADDRESS_W(COURSE_LENGTHS, setup_field(rdram, SETUP_COURSE)));
    const uint32_t race_length = aero_race_scale_to_length(rdram, length);
    const uint32_t remaining = race_length - aero_float_to_u32(progress);
    const uint32_t elapsed = (uint32_t)MEM_W(RESULT_RIVAL_TOTAL_TIME, RACE_RESULT);
    const uint32_t time_per_unit = aero_float_to_u32(unsigned_to_float(elapsed) / progress);
    ctx->r2 = (gpr)(int32_t)(remaining * time_per_unit + elapsed);
}

static uint8_t standing_value(uint8_t* rdram, int32_t field, int row) {
    return MEM_BU(field, ADD32(CHAMPIONSHIP_STANDINGS, row));
}

static void set_standing(uint8_t* rdram, int32_t field, int row, uint8_t value) {
    MEM_B(field, ADD32(CHAMPIONSHIP_STANDINGS, row)) = (int8_t)value;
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
    for (int first = 0; first < RACER_COUNT - 1; ++first) {
        for (int second = first + 1; second < RACER_COUNT; ++second) {
            if (!is_ranked_below(rdram, first, second, with_craft)) continue;
            swap_standing(rdram, STANDING_TOTAL, first, second);
            swap_standing(rdram, STANDING_ROUND, first, second);
            if (with_craft) swap_standing(rdram, STANDING_CRAFT, first, second);
        }
    }
}

static void start_standings(uint8_t* rdram) {
    for (int row = 0; row < RACER_COUNT; ++row) {
        const uint8_t craft = POINTEE_BU(ADD32(RACE_ORDER, row));
        const uint8_t points = POINTEE_BU(ADD32(PLACE_POINTS, row));
        set_standing(rdram, STANDING_CRAFT, row, craft);
        MEM_B(CRAFT_TOTAL, ADD32(CRAFT_POINTS, craft)) = (int8_t)points;
        MEM_B(CRAFT_ROUND, ADD32(CRAFT_POINTS, craft)) = (int8_t)points;
        POINTEE_B(ADD32(PREVIOUS_RANKS, row)) = row < RACER_COUNT - 1 ? row + 1 : row;
    }
    collect_points(rdram, 0);
    sort_standings(rdram, 0);
}

static void rank_by_points(uint8_t* rdram, gpr ranks, int first_rank) {
    int rank = first_rank;
    POINTEE_B(ranks) = (int8_t)rank;
    for (int row = 1; row < RACER_COUNT; ++row) {
        if (standing_value(rdram, STANDING_TOTAL, row) != standing_value(rdram, STANDING_TOTAL, row - 1)) {
            rank = row + first_rank;
        }
        POINTEE_B(ADD32(ranks, row)) = (int8_t)rank;
    }
}

static uint8_t rank_movement(uint8_t before, uint8_t after) {
    if (before == after) return MOVEMENT_LEVEL;
    return before < after ? MOVEMENT_DOWN : MOVEMENT_UP;
}

static void add_race_points(uint8_t* rdram, uint8_t* ranks_before) {
    uint8_t crafts_before[RACER_COUNT];
    for (int row = 0; row < RACER_COUNT; ++row) {
        const gpr craft = ADD32(CRAFT_POINTS, POINTEE_BU(ADD32(RACE_ORDER, row)));
        const uint8_t points = POINTEE_BU(ADD32(PLACE_POINTS, row));
        const uint8_t total = MEM_BU(CRAFT_TOTAL, craft) + points;
        if (!aero_japan) crafts_before[row] = standing_value(rdram, STANDING_CRAFT, row);
        MEM_B(CRAFT_TOTAL, craft) = (int8_t)total;
        if (aero_japan) crafts_before[row] = standing_value(rdram, STANDING_CRAFT, row);
        MEM_B(CRAFT_ROUND, craft) = (int8_t)points;
    }
    collect_points(rdram, 1);
    sort_standings(rdram, 1);
    for (int row = 0; row < RACER_COUNT; ++row) {
        const uint8_t craft = standing_value(rdram, STANDING_CRAFT, row);
        int before = 0;
        while (before < RACER_COUNT && crafts_before[before] != craft) ++before;
        if (before < RACER_COUNT) ranks_before[row] = POINTEE_BU(ADD32(PREVIOUS_RANKS, before));
    }
}

static void update_rank_movements(uint8_t* rdram, const uint8_t* ranks_before) {
    rank_by_points(rdram, PREVIOUS_RANKS, 1);
    for (int row = 0; row < RACER_COUNT; ++row) {
        const uint8_t rank = POINTEE_BU(ADD32(PREVIOUS_RANKS, row));
        set_standing(rdram, STANDING_MOVEMENT, row, rank_movement(ranks_before[row], rank));
    }
}

static int32_t place_needed_to_qualify(uint8_t* rdram, uint8_t total, uint8_t needed) {
    if (total >= needed) return ALREADY_QUALIFIED;
    const uint8_t missing = needed - total;
    for (int place = LAST_POINTS_PLACE; place > 0; --place) {
        if (missing >= POINTEE_BU(ELEMENT_ADDRESS_B(PLACE_POINTS, place - 1))) return place;
    }
    return OUT_OF_REACH;
}

static void advise_next_place(uint8_t* rdram, int32_t course) {
    for (int row = 0; row < RACER_COUNT; ++row) {
        if (!aero_is_player_craft(rdram, standing_value(rdram, STANDING_CRAFT, row))) continue;
        const uint8_t needed = MEM_BU(NEXT_ROUND, ADD32(COURSE_QUALIFY, course));
        MEM_B(SETUP_NEEDED_PLACE, RACE_SETUP) =
            (int8_t)place_needed_to_qualify(rdram, standing_value(rdram, STANDING_TOTAL, row), needed);
        return;
    }
}

static void count_player_first_place(uint8_t* rdram, int32_t counter) {
    if (setup_field(rdram, SETUP_START_POSITION) == 1)
        MEM_B(counter, CHAMPIONSHIP_STANDINGS) = MEM_BU(counter, CHAMPIONSHIP_STANDINGS) + 1;
}

void aero_score_championship(uint8_t* rdram, recomp_context* ctx) {
    enum { UNSET_RANKS = -0x0C };
    const int32_t mode = setup_field(rdram, SETUP_MODE);
    if (mode == RACE_MODE_CHAMPIONSHIP_QUALIFYING) count_player_first_place(rdram, STANDING_POLE_COUNT);
    if (mode != RACE_MODE_CHAMPIONSHIP) return;
    const int32_t course = setup_field(rdram, SETUP_COURSE);
    if (course == FIRST_ROUND) {
        start_standings(rdram);
    } else {
        uint8_t ranks_before[RACER_COUNT];
        for (int row = 0; row < RACER_COUNT; ++row) ranks_before[row] = MEM_BU(UNSET_RANKS + row, ctx->r29);
        add_race_points(rdram, ranks_before);
        update_rank_movements(rdram, ranks_before);
    }
    rank_by_points(rdram, ADD32(CHAMPIONSHIP_STANDINGS, STANDING_RANK), 0);
    count_player_first_place(rdram, STANDING_WIN_COUNT);
    if (course >= 0 && course <= LAST_ADVISED_COURSE) advise_next_place(rdram, course);
}

static int32_t skipped_start(uint8_t* rdram, int choice) {
    switch (choice) {
        case SKIP_QUALIFYING_POLE: return 1;
        case SKIP_QUALIFYING_MID_PACK: return MIDDLE_START;
        default: return (int32_t)(aero_random(rdram) % RACER_COUNT) + 1;
    }
}

int aero_skip_qualifying(uint8_t* rdram, recomp_context* ctx) {
    const int choice = aero_setting_int(AERO_SETTING_SKIP_QUALIFYING);
    const int32_t mode = setup_field(rdram, SETUP_MODE);
    const int championship = mode == RACE_MODE_CHAMPIONSHIP_QUALIFYING;
    if (choice == SKIP_QUALIFYING_OFF || (!championship && mode != RACE_MODE_SINGLE_QUALIFYING)) return 0;

    for (uint32_t i = aero_race_options_frames() & STIR_MASK; i > 0; --i) aero_random(rdram);
    draw_starting_grid(rdram, skipped_start(rdram, choice));
    if (championship && MEM_B(SETUP_COURSE, RACE_SETUP) == COURSE_CANYON_RUSH) {
        AERO_CALL(aero_clear_championship_rows);
    }
    if (championship && GLOBAL_BU(RIVALS_CHOSEN) == 0) {
        AERO_CALL(aero_reset_championship);
        GLOBAL_B(RIVALS_CHOSEN) = 1;
    }
    MEM_B(SETUP_MODE, RACE_SETUP) = championship ? RACE_MODE_CHAMPIONSHIP : RACE_MODE_SINGLE_RACE;
    return 1;
}

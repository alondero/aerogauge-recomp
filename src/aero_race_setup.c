#include "aero_championship_layout.h"
#include "aero_course_record_layout.h"
#include "aero_race.h"
#include "aero_race_options.h"

enum {
    GHOST_SIZE = 0x2DE0,
    GHOST_RECORD_CRAFT = 0x01,
    GHOST_RECORD_PAINT = 0x02,

    LAPS_BY_COURSE = 0,
    LAPS_UNLIMITED = -1,
    TIME_LIMIT = 179999999,

    COURSE_VERSUS_OBJECTS = 0x04,

    PLAYER_SETTINGS_PER_GROUP = 10,
    RIVAL_SETTINGS_PER_GROUP = 8,

    NO_CRAFT = -1,
};

typedef struct {
    int16_t flags;
    int8_t cars;
    int8_t laps;
    int16_t start_delay;
} ModeRules;

typedef struct {
    int32_t craft;
    int32_t grid;
    uint32_t driver;
    gpr settings;
    int32_t paint;
    int32_t computer;
} CarEntry;

static uint32_t ghost_buffer(int32_t slot) {
    return (uint32_t)GHOST_BUFFERS + (uint32_t)slot * GHOST_SIZE;
}

static void prepare_ghosts(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x18 };
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const int32_t slot = GLOBAL_W(RECORDED_GHOST);
    const int32_t mode = MEM_BU(SETUP_GHOST_SOURCE, RACE_SETUP);
    if (mode < GHOST_SOURCE_COUNT) {
        GLOBAL_W(RECORDING_GHOST) = (int32_t)ghost_buffer(slot);
        if (mode == GHOST_SOURCE_NONE) GLOBAL_W(PLAYBACK_GHOST) = 0;
        else if (mode == GHOST_SOURCE_SAVED) GLOBAL_W(PLAYBACK_GHOST) = (int32_t)ghost_buffer(slot == 0);
        else GLOBAL_W(PLAYBACK_GHOST) = (int32_t)LOADED_GHOST;
    }
    if (mode == GHOST_SOURCE_SAVED) {
        MEM_B(SETUP_SECOND_CRAFT, RACE_SETUP) = MEM_B(GHOST_RECORD_CRAFT, GHOST_RECORD);
        MEM_B(SETUP_SECOND_PAINT, RACE_SETUP) = MEM_B(GHOST_RECORD_PAINT, GHOST_RECORD);
    }
    const int32_t recording = GLOBAL_W(RECORDING_GHOST);
    if (recording != 0) aero_guest_call(rdram, ctx, AERO_ENTRY(aero_clear_memory), recording, GHOST_SIZE, 0, 0);
    ctx->r29 = caller_stack;
}

void aero_prepare_ghosts(uint8_t* rdram, recomp_context* ctx) {
    prepare_ghosts(rdram, ctx);
}

static void apply_mode_rules(uint8_t* rdram, recomp_context* ctx, int32_t mode, int32_t track) {
    static const ModeRules rules[RACE_MODE_COUNT] = {
        [RACE_MODE_TIME_ATTACK] = {(int16_t)RACE_FLAG_TIMED, 1, LAPS_BY_COURSE, 0},
        [RACE_MODE_SINGLE_RACE] = {(int16_t)RACE_FLAG_TIMED, 8, LAPS_BY_COURSE, 0},
        [RACE_MODE_SINGLE_QUALIFYING] = {(int16_t)RACE_FLAG_TIMED, 1, 2, 0},
        [RACE_MODE_CHAMPIONSHIP] = {(int16_t)RACE_FLAG_TIMED, 8, LAPS_BY_COURSE, 150},
        [RACE_MODE_CHAMPIONSHIP_QUALIFYING] = {(int16_t)RACE_FLAG_TIMED, 1, 2, 75},
        [RACE_MODE_VERSUS] = {0, 2, LAPS_BY_COURSE, 0},
        [RACE_MODE_REPLAY] = {RACE_FLAG_DEMO, 1, LAPS_BY_COURSE, 0},
        [RACE_MODE_ATTRACT_DEMO] = {RACE_FLAG_DEMO | RACE_FLAG_SILENT, 8, 5, 0},
        [RACE_MODE_RECORDED_DEMO] = {RACE_FLAG_DEMO | RACE_FLAG_SILENT, 1, 5, 0},
        [RACE_MODE_NORMAL_ENDING] = {RACE_FLAG_DEMO | RACE_FLAG_SILENT, 1, 5, 0},
        [RACE_MODE_PERFECT_ENDING] = {RACE_FLAG_DEMO | RACE_FLAG_SILENT, 1, 5, 0},
        [RACE_MODE_COMPUTER_DEMO] = {(int16_t)RACE_FLAG_TIMED, 1, 5, 0},
    };
    const gpr race = RACE_STATE;
    const ModeRules* rule = &rules[mode];
    int8_t cars = rule->cars;
    int8_t laps = rule->laps == LAPS_BY_COURSE ? MEM_B(track, COURSE_LAP_COUNTS) : rule->laps;
    if (mode == RACE_MODE_TIME_ATTACK) {
        prepare_ghosts(rdram, ctx);
        track = MEM_B(SETUP_COURSE, RACE_SETUP);
        if (MEM_BU(SETUP_GHOST_SOURCE, RACE_SETUP) != GHOST_SOURCE_NONE) cars = 2;
        if (MEM_BU(SETUP_ENDLESS_LAPS, RACE_SETUP) == 1) laps = LAPS_UNLIMITED;
    } else if (mode == RACE_MODE_REPLAY) {
        GLOBAL_W(RECORDING_GHOST) = 0;
        GLOBAL_W(PLAYBACK_GHOST) = (int32_t)ghost_buffer(GLOBAL_W(SAVED_GHOST_SLOT));
    }
    laps = aero_race_laps(mode, laps);
    aero_set_race_flags(rdram, (uint16_t)rule->flags);
    MEM_B(RACE_CAR_COUNT, race) = cars;
    MEM_B(RACE_LAPS, race) = laps;
    MEM_H(RACE_START_DELAY, race) = rule->start_delay;
    const int32_t objects = track * COURSE_ROW_SIZE + (mode == RACE_MODE_VERSUS ? COURSE_VERSUS_OBJECTS : 0);
    MEM_W(RACE_COURSE_OBJECTS, race) = MEM_W(objects, COURSE_ROW_OBJECTS);
}

static void clear_racer(uint8_t* rdram, gpr racer) {
    MEM_B(RACER_LAP, racer) = 0;
    MEM_B(RACER_BEST_LAPS, racer) = 0;
    MEM_W(RACER_TOTAL_TIME, racer) = 0;
    MEM_W(RACER_TOTAL_DISTANCE, racer) = 0;
    MEM_B(RACER_RANK, racer) = 0;
    MEM_B(RACER_LAPS_BACK, racer) = 0;
    MEM_B(RACER_WAYPOINT, racer) = 0;
    MEM_B(RACER_MESSAGE_TIMER, racer) = 0;
    MEM_H(RACER_WRECK_TIMER, racer) = 0;
    for (int32_t lap = 0; lap < LAP_TIME_COUNT; ++lap) {
        MEM_W(FIELD_ELEMENT_W(RACER_LAP_TIMES, lap), racer) = 0;
        MEM_W(FIELD_ELEMENT_W(RACER_LAP_DISTANCES, lap), racer) = 0;
    }
}

void aero_setup_race_rules(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x18 };
    const gpr race = RACE_STATE;
    const int32_t mode = MEM_BU(SETUP_MODE, RACE_SETUP);
    const int32_t track = MEM_B(SETUP_COURSE, RACE_SETUP);
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    MEM_W(RACE_CLOCK, race) = 0;
    MEM_H(RACE_FLAGS, race) = 0;
    MEM_B(RACE_WINNER, race) = RACE_WINNER_NONE;
    MEM_W(RACE_ELAPSED, race) = 0;
    MEM_B(RACE_LAST_WAYPOINT, race) = MEM_B(track, COURSE_LAST_WAYPOINTS);
    if (mode < RACE_MODE_COUNT) apply_mode_rules(rdram, ctx, mode, track);
    ctx->r29 = caller_stack;

    for (int32_t i = 0; i < RACER_COUNT; ++i) clear_racer(rdram, aero_racer(i));
    MEM_W(RACE_COUNTDOWN, race) = COUNTDOWN_IDLE;
    MEM_W(RACE_OUTCOMES, race) = OUTCOME_NONE;
    MEM_W(FIELD_ELEMENT_W(RACE_OUTCOMES, 1), race) = OUTCOME_NONE;
    MEM_W(RACE_TIME_LIMIT, race) = (int32_t)aero_race_time_limit(rdram, TIME_LIMIT);
    const int32_t loaded_track = MEM_B(SETUP_COURSE, RACE_SETUP);
    const gpr best_laps = ADD32(COURSE_RECORDS, loaded_track * COURSE_RECORD_SIZE);
    for (int32_t place = 0; place < RACE_BEST_LAP_COUNT; ++place) {
        MEM_W(FIELD_ELEMENT_W(RACE_BEST_LAPS, place), race) = ELEMENT_W(best_laps, place);
    }
    MEM_W(RACE_COURSE_ROW, race) = (int32_t)ADD32(COURSE_RACE_ROWS, loaded_track * COURSE_TABLE_SIZE);
}

void aero_select_gate_tables(uint8_t* rdram, recomp_context* ctx) {
    enum { GATE_TABLES = 2 };
    (void)ctx;
    static const uint32_t tables[COURSE_COUNT][GATE_TABLES] = {
        [COURSE_CANYON_RUSH] = {CANYON_RUSH_GATES, CANYON_RUSH_GATE_ORDER},
        [COURSE_BIKINI_ISLAND] = {BIKINI_ISLAND_GATES, BIKINI_ISLAND_GATE_ORDER},
        [COURSE_CHINATOWN] = {CHINATOWN_GATES, CHINATOWN_GATE_ORDER},
        [COURSE_NEO_ARENA] = {NEO_ARENA_GATES, NEO_ARENA_GATE_ORDER},
        [COURSE_CHINATOWN_JAM] = {CHINATOWN_JAM_GATES, CHINATOWN_JAM_GATE_ORDER},
        [COURSE_NEO_SPEED_WAY] = {NEO_SPEED_WAY_GATES, NEO_SPEED_WAY_GATE_ORDER},
    };
    const int32_t track = MEM_BU(SETUP_COURSE, RACE_SETUP);
    for (int32_t i = 0; i < GATE_TABLES; ++i) {
        ELEMENT_W(COURSE_GATES, i) = track < COURSE_COUNT ? (int32_t)tables[track][i] : 0;
    }
}

void aero_reset_championship_rounds(uint8_t* rdram, recomp_context* ctx) {
    enum { NOVICE_ROUNDS = 4, FULL_ROUNDS = 5 };
    (void)ctx;
    GLOBAL_W(CHAMPIONSHIP_LAST_ROUND) =
        MEM_B(SETUP_DIFFICULTY, RACE_SETUP) == DIFFICULTY_NOVICE ? NOVICE_ROUNDS : FULL_ROUNDS;
    GLOBAL_W(CHAMPIONSHIP_RESULTS_PAGE) = 0;
}

static void create_car(uint8_t* rdram, recomp_context* ctx, int32_t index, const CarEntry* entry) {
    enum { FRAME = 0x30, FIRST_LIGHT_SLOT = 3, NODE_COUNT = 9 };
    static const int16_t nodes[NODE_COUNT] = {
        CAR_USA_NODES,        CAR_USA_SHADOW,       CAR_USA_REPAIR_GLOW,
        CAR_USA_FLAMES,       CAR_USA_BOOST_FLAMES, CAR_USA_REPAIR_RINGS,
        CAR_USA_IMPACT_NODES, CAR_USA_SPRAY_NODES,  CAR_USA_DAMAGE_NODES,
    };
    const gpr car = aero_car(index);
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    MEM_W(STACK_ARGUMENT(4), ctx->r29) = entry->craft;
    MEM_W(STACK_ARGUMENT(5), ctx->r29) = entry->paint;
    MEM_W(STACK_ARGUMENT(6), ctx->r29) = index + FIRST_LIGHT_SLOT;
    MEM_W(STACK_ARGUMENT(7), ctx->r29) = ELEMENT_W(FIRST_NODE_SLOTS, index);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_initialize_car), car, (int32_t)entry->driver, entry->settings,
                    entry->grid);
    if (aero_race_mode(rdram) == RACE_MODE_TIME_ATTACK && index == 1) {
        MEM_B(CAR_STATUS, car) = MEM_BU(CAR_STATUS, car) | CAR_STATUS_GHOST;
    }
    const int32_t status = MEM_BU(CAR_STATUS, car) & ~CAR_STATUS_COMPUTER;
    MEM_B(CAR_STATUS, car) = (int8_t)(status | ((entry->computer & 1) != 0 ? CAR_STATUS_COMPUTER : 0));
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_initialize_car_nodes), car, 0, 0, 0);
    for (int32_t i = 0; i < NODE_COUNT; ++i) {
        const gpr node = ADD32(car, CAR_AFTER_NORMALS(nodes[i]));
        aero_guest_call(rdram, ctx, AERO_ENTRY(aero_link_scene_object), RENDER_STATE, node, 1, 0);
    }
    ctx->r29 = caller_stack;
}

void aero_create_race_car(uint8_t* rdram, recomp_context* ctx) {
    const CarEntry entry = {
        .craft = (int32_t)ctx->r5,
        .grid = (int32_t)ctx->r6,
        .driver = (uint32_t)ctx->r7,
        .settings = MEM_W(STACK_ARGUMENT(4), ctx->r29),
        .paint = MEM_W(STACK_ARGUMENT(5), ctx->r29),
        .computer = MEM_W(STACK_ARGUMENT(6), ctx->r29),
    };
    create_car(rdram, ctx, (int32_t)ctx->r4, &entry);
}

static gpr car_settings(uint8_t* rdram, gpr table, int32_t per_difficulty, int32_t index) {
    const int32_t difficulty = MEM_B(SETUP_DIFFICULTY, RACE_SETUP);
    return ADD32(table, (difficulty * per_difficulty + index) * SETTINGS_SIZE);
}

static void create_player(uint8_t* rdram, recomp_context* ctx, int32_t player, int32_t grid, uint32_t driver,
                          int32_t computer) {
    const int32_t craft = MEM_B(SETUP_CRAFT + player, RACE_SETUP);
    const CarEntry entry = {
        .craft = craft,
        .grid = grid,
        .driver = driver,
        .settings = car_settings(rdram, PLAYER_SETTINGS, PLAYER_SETTINGS_PER_GROUP, craft),
        .paint = MEM_B(SETUP_PAINT + player, RACE_SETUP),
        .computer = computer,
    };
    create_car(rdram, ctx, player, &entry);
}

static void create_computer_player(uint8_t* rdram, recomp_context* ctx, int32_t grid, uint32_t driver) {
    const CarEntry entry = {
        .craft = MEM_B(SETUP_CRAFT, RACE_SETUP),
        .grid = grid,
        .driver = driver,
        .settings = car_settings(rdram, RIVAL_SETTINGS, RIVAL_SETTINGS_PER_GROUP, 0),
        .paint = MEM_B(SETUP_PAINT, RACE_SETUP),
        .computer = 1,
    };
    create_car(rdram, ctx, 0, &entry);
}

static void create_rivals(uint8_t* rdram, recomp_context* ctx) {
    int32_t index = 1;
    for (int32_t grid = 1; grid <= RACER_COUNT; ++grid) {
        const int32_t craft = ELEMENT_B(RIVAL_ROSTER, grid - 1);
        if (craft == NO_CRAFT) continue;
        const CarEntry entry = {
            .craft = craft,
            .grid = grid,
            .driver = AERO_ENTRY(aero_control_rival),
            .settings = car_settings(rdram, RIVAL_SETTINGS, RIVAL_SETTINGS_PER_GROUP, index - 1),
            .computer = 1,
        };
        create_car(rdram, ctx, index, &entry);
        ++index;
    }
}

static void create_demo_field(uint8_t* rdram, recomp_context* ctx) {
    for (int32_t i = 0; i < RACER_COUNT; ++i) {
        const CarEntry entry = {
            .craft = i + 1,
            .grid = RACER_COUNT - i,
            .driver = AERO_ENTRY(aero_control_rival),
            .settings = ADD32(DEMO_SETTINGS, -i * SETTINGS_SIZE),
            .computer = 1,
        };
        create_car(rdram, ctx, i, &entry);
    }
}

void aero_create_race_cars(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x50 };
    const gpr setup = RACE_SETUP;
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    aero_guest_call(rdram, ctx, AERO_ENTRY(aero_select_course_light), MEM_B(SETUP_COURSE, setup), 0, 0, 0);
    switch (MEM_BU(SETUP_MODE, setup)) {
        case RACE_MODE_TIME_ATTACK:
            create_player(rdram, ctx, 0, 1, AERO_ENTRY(aero_player1_vehicle_input), 0);
            if (MEM_BU(SETUP_GHOST_SOURCE, setup) != GHOST_SOURCE_NONE)
                create_player(rdram, ctx, 1, 1, AERO_ENTRY(aero_play_back_controls), 0);
            break;
        case RACE_MODE_SINGLE_RACE:
        case RACE_MODE_CHAMPIONSHIP:
            create_player(rdram, ctx, 0, MEM_B(SETUP_START_POSITION, setup), AERO_ENTRY(aero_player1_vehicle_input), 0);
            create_rivals(rdram, ctx);
            break;
        case RACE_MODE_SINGLE_QUALIFYING:
        case RACE_MODE_CHAMPIONSHIP_QUALIFYING: create_player(rdram, ctx, 0, 1, AERO_ENTRY(aero_player1_vehicle_input),
                                                              0); break;
        case RACE_MODE_VERSUS:
            create_player(rdram, ctx, 0, 1, AERO_ENTRY(aero_player1_vehicle_input), 0);
            create_player(rdram, ctx, 1, 2, AERO_ENTRY(aero_player2_vehicle_input), 0);
            break;
        case RACE_MODE_REPLAY: create_player(rdram, ctx, 0, 1, AERO_ENTRY(aero_play_back_controls), 0); break;
        case RACE_MODE_ATTRACT_DEMO: create_demo_field(rdram, ctx); break;
        case RACE_MODE_RECORDED_DEMO: create_player(rdram, ctx, 0, RACER_COUNT, AERO_ENTRY(aero_play_back_controls),
                                                    1); break;
        case RACE_MODE_NORMAL_ENDING:
        case RACE_MODE_PERFECT_ENDING: create_computer_player(rdram, ctx, 1, AERO_ENTRY(aero_control_rival)); break;
        case RACE_MODE_COMPUTER_DEMO: create_computer_player(rdram, ctx, RACER_COUNT,
                                                             AERO_ENTRY(aero_control_demo_car)); break;
        default: break;
    }
    ctx->r29 = caller_stack;
}

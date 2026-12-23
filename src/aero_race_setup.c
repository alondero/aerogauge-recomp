#include "aero_race.h"

#define COURSE_LAP_COUNTS     AERO_GUEST(0x8008B46Cu, 0x8008B01Cu)
#define COURSE_LAST_WAYPOINTS AERO_GUEST(0x8008B474u, 0x8008B024u)
#define COURSE_OBJECTS        AERO_GUEST(0x8008B298u, 0x8008AE48u)
#define COURSE_ROWS           AERO_GUEST(0x8008B308u, 0x8008AEB8u)
#define COURSE_BEST_LAPS      AERO_GUEST(0x8008B4B0u, 0x8008B060u)
#define PLAYBACK_GHOST        AERO_GUEST(0x8008FA00u, 0x8008D960u)
#define RECORDING_GHOST       AERO_GUEST(0x8008FA04u, 0x8008D964u)
#define SAVED_GHOST_SLOT      AERO_GUEST(0x8008B4A4u, 0x8008B054u)
#define GHOST_RECORD          AERO_GUEST(0x8008ED2Cu, 0x8008CC8Cu)
#define GHOST_BUFFERS         AERO_GUEST(0x801AFE70u, 0x801ACE10u)
#define LOADED_GHOST          AERO_GUEST(0x801B5A30u, 0x801B29D0u)
#define GATE_TABLES           AERO_GUEST(0x8016C470u, 0x80169470u)
#define FIRST_NODE_SLOTS      AERO_GUEST(0x8016C430u, 0x80169450u)
#define COURSE_SONG           AERO_GUEST(0x8016C420u, 0x80169440u)
#define PLAYER_SETTINGS       AERO_GUEST(0x80097CF0u, 0x80095560u)
#define RIVAL_SETTINGS        AERO_GUEST(0x80096510u, 0x80093DF0u)
#define DEMO_SETTINGS         AERO_GUEST(0x80096660u, 0x80093F40u)
#define RIVAL_ROSTER          AERO_GUEST(0x8008B6F0u, 0x8008B2A0u)

#define CLEAR_BYTES          AERO_ADDR(0x8006C4A0u, 0x8006D260u)
#define LOAD_COURSE_ROUTE    AERO_ADDR(0x8005D1B0u, 0x8005D830u)
#define INITIALIZE_CAR       AERO_ADDR(0x80057B10u, 0x80057CE0u)
#define INITIALIZE_CAR_NODES AERO_ADDR(0x80057D94u, 0x80057F70u)

#define DRIVE_PLAYER_1  AERO_ADDR(0x8005C750u, 0x8005CCD0u)
#define DRIVE_PLAYER_2  AERO_ADDR(0x8005C878u, 0x8005CDF4u)
#define DRIVE_FROM_TAPE AERO_ADDR(0x8005C95Cu, 0x8005CED4u)
#define DRIVE_RIVAL     AERO_ADDR(0x800151E0u, 0x80015B20u)
#define DRIVE_DEMO_CAR  AERO_ADDR(0x80015260u, 0x80015BA0u)

enum {
    MODE_COUNT = 12,
    COURSE_COUNT = 6,

    GHOST_NONE = 0,
    GHOST_SAVED = 2,
    GHOST_MODE_COUNT = 5,
    GHOST_SIZE = 0x2DE0,
    GHOST_RECORD_CRAFT = 0x01,
    GHOST_RECORD_PAINT = 0x02,

    LAPS_BY_COURSE = 0,
    LAPS_UNLIMITED = -1,
    TIME_LIMIT = 179999999,

    COURSE_ROW_SIZE = 0x14,
    COURSE_VERSUS_OBJECTS = 0x04,
    COURSE_BEST_LAPS_SIZE = 0x60,

    SETTINGS_SIZE = 0x30,
    PLAYER_SETTINGS_PER_GROUP = 10,
    RIVAL_SETTINGS_PER_GROUP = 8,

    CAR_STATUS = 0x00,
    CAR_STATUS_COMPUTER = 0x10,
    CAR_STATUS_GHOST = 0x20,
    JAPAN_NODE_SHIFT = 0x0C,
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
    const int32_t slot = MEM_W(0, RECORDED_GHOST);
    const int32_t mode = MEM_BU(SETUP_GHOST_MODE, RACE_SETUP);
    if (mode < GHOST_MODE_COUNT) {
        MEM_W(0, RECORDING_GHOST) = (int32_t)ghost_buffer(slot);
        if (mode == GHOST_NONE) MEM_W(0, PLAYBACK_GHOST) = 0;
        else if (mode == GHOST_SAVED) MEM_W(0, PLAYBACK_GHOST) = (int32_t)ghost_buffer(slot == 0);
        else MEM_W(0, PLAYBACK_GHOST) = (int32_t)LOADED_GHOST;
    }
    if (mode == GHOST_SAVED) {
        MEM_B(SETUP_CRAFT + 1, RACE_SETUP) = MEM_B(GHOST_RECORD_CRAFT, GHOST_RECORD);
        MEM_B(SETUP_PAINT + 1, RACE_SETUP) = MEM_B(GHOST_RECORD_PAINT, GHOST_RECORD);
    }
    const int32_t recording = MEM_W(0, RECORDING_GHOST);
    if (recording != 0) aero_guest_call(rdram, ctx, CLEAR_BYTES, recording, GHOST_SIZE, 0, 0);
    ctx->r29 = caller_stack;
}

void aero_prepare_ghosts(uint8_t* rdram, recomp_context* ctx) {
    prepare_ghosts(rdram, ctx);
}

static void apply_mode_rules(uint8_t* rdram, recomp_context* ctx, int32_t mode, int32_t track) {
    static const ModeRules rules[MODE_COUNT] = {
        [MODE_TIME_TRIAL] = {(int16_t)RACE_FLAG_TIMED, 1, LAPS_BY_COURSE, 0},
        [MODE_1] = {(int16_t)RACE_FLAG_TIMED, 8, LAPS_BY_COURSE, 0},
        [MODE_2] = {(int16_t)RACE_FLAG_TIMED, 1, 2, 0},
        [MODE_3] = {(int16_t)RACE_FLAG_TIMED, 8, LAPS_BY_COURSE, 150},
        [MODE_4] = {(int16_t)RACE_FLAG_TIMED, 1, 2, 75},
        [MODE_VERSUS] = {0, 2, LAPS_BY_COURSE, 0},
        [MODE_REPLAY] = {RACE_FLAG_DEMO, 1, LAPS_BY_COURSE, 0},
        [MODE_DEMO_7] = {RACE_FLAG_DEMO | RACE_FLAG_QUIET_START, 8, 5, 0},
        [MODE_DEMO_8] = {RACE_FLAG_DEMO | RACE_FLAG_QUIET_START, 1, 5, 0},
        [MODE_DEMO_9] = {RACE_FLAG_DEMO | RACE_FLAG_QUIET_START, 1, 5, 0},
        [MODE_DEMO_10] = {RACE_FLAG_DEMO | RACE_FLAG_QUIET_START, 1, 5, 0},
        [MODE_11] = {(int16_t)RACE_FLAG_TIMED, 1, 5, 0},
    };
    const gpr race = RACE_STATE;
    const ModeRules* rule = &rules[mode];
    int8_t cars = rule->cars;
    int8_t laps = rule->laps == LAPS_BY_COURSE ? MEM_B(track, COURSE_LAP_COUNTS) : rule->laps;
    if (mode == MODE_TIME_TRIAL) {
        prepare_ghosts(rdram, ctx);
        track = MEM_B(SETUP_TRACK, RACE_SETUP);
        if (MEM_BU(SETUP_GHOST_MODE, RACE_SETUP) != GHOST_NONE) cars = 2;
        if (MEM_BU(SETUP_ENDLESS_LAPS, RACE_SETUP) == 1) laps = LAPS_UNLIMITED;
    } else if (mode == MODE_REPLAY) {
        MEM_W(0, RECORDING_GHOST) = 0;
        MEM_W(0, PLAYBACK_GHOST) = (int32_t)ghost_buffer(MEM_W(0, SAVED_GHOST_SLOT));
    }
    aero_set_race_flags(rdram, (uint16_t)rule->flags);
    MEM_B(RACE_CAR_COUNT, race) = cars;
    MEM_B(RACE_LAPS, race) = laps;
    MEM_H(RACE_START_DELAY, race) = rule->start_delay;
    const int32_t objects = track * COURSE_ROW_SIZE + (mode == MODE_VERSUS ? COURSE_VERSUS_OBJECTS : 0);
    MEM_W(RACE_COURSE_OBJECTS, race) = MEM_W(objects, COURSE_OBJECTS);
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
        MEM_W(RACER_LAP_TIMES + lap * 4, racer) = 0;
        MEM_W(RACER_LAP_DISTANCES + lap * 4, racer) = 0;
    }
}

void aero_setup_race_rules(uint8_t* rdram, recomp_context* ctx) {
    enum { FRAME = 0x18 };
    const gpr race = RACE_STATE;
    const int32_t mode = MEM_BU(SETUP_MODE, RACE_SETUP);
    const int32_t track = MEM_B(SETUP_TRACK, RACE_SETUP);
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    MEM_W(RACE_CLOCK, race) = 0;
    MEM_H(RACE_FLAGS, race) = 0;
    MEM_B(RACE_LEADER, race) = -1;
    MEM_W(RACE_ELAPSED, race) = 0;
    MEM_B(RACE_LAST_WAYPOINT, race) = MEM_B(track, COURSE_LAST_WAYPOINTS);
    if (mode < MODE_COUNT) apply_mode_rules(rdram, ctx, mode, track);
    ctx->r29 = caller_stack;

    for (int32_t i = 0; i < RACER_COUNT; ++i) clear_racer(rdram, aero_racer(i));
    MEM_W(RACE_COUNTDOWN, race) = 0;
    MEM_W(RACE_OUTCOMES, race) = OUTCOME_NONE;
    MEM_W(RACE_OUTCOMES + 4, race) = OUTCOME_NONE;
    MEM_W(RACE_TIME_LIMIT, race) = TIME_LIMIT;
    const int32_t loaded_track = MEM_B(SETUP_TRACK, RACE_SETUP);
    const gpr best_laps = ADD32(COURSE_BEST_LAPS, loaded_track * COURSE_BEST_LAPS_SIZE);
    for (int32_t place = 0; place < RACE_BEST_LAP_COUNT; ++place) {
        MEM_W(RACE_BEST_LAPS + place * 4, race) = MEM_W(place * 4, best_laps);
    }
    MEM_W(RACE_FIELD_2E0, race) = (int32_t)ADD32(COURSE_ROWS, loaded_track * COURSE_ROW_SIZE);
}

void aero_select_gate_tables(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    static const uint32_t tables[COURSE_COUNT][2] = {
        {0x80357284u, 0x803573C0u}, {0x8034EAF8u, 0x8034EC8Cu}, {0x8033F8A4u, 0x8033FA20u},
        {0x8035E6A4u, 0x8035E7F0u}, {0x8033FB2Cu, 0x8033FD10u}, {0x8035E88Cu, 0x8035E8CCu},
    };
    const int32_t track = MEM_BU(SETUP_TRACK, RACE_SETUP);
    for (int32_t i = 0; i < 2; ++i) {
        MEM_W(i * 4, GATE_TABLES) = track < COURSE_COUNT ? (int32_t)tables[track][i] : 0;
    }
}

void aero_select_course_song(uint8_t* rdram, recomp_context* ctx) {
    enum { SONG_GROUP_0 = 4, SONG_OTHER_GROUPS = 5 };
    (void)ctx;
    MEM_W(0, COURSE_SONG) = MEM_B(SETUP_COURSE_GROUP, RACE_SETUP) == 0 ? SONG_GROUP_0 : SONG_OTHER_GROUPS;
    MEM_W(4, COURSE_SONG) = 0;
}

static void create_car(uint8_t* rdram, recomp_context* ctx, int32_t index, const CarEntry* entry) {
    enum {
        FRAME = 0x30,
        ARG_CRAFT = 0x10,
        ARG_PAINT = 0x14,
        ARG_SECOND_SLOT = 0x18,
        ARG_FIRST_SLOT = 0x1C,
        SECOND_SLOT_BASE = 3,
        NODE_COUNT = 9,
    };
    static const int16_t nodes[NODE_COUNT] = {
        0x498, 0x830, 0xF60, 0x8E8, 0xBC8, 0xD38, 0x1018, 0x1748, 0x1E78,
    };
    const gpr car = aero_car(index);
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    MEM_W(ARG_CRAFT, ctx->r29) = entry->craft;
    MEM_W(ARG_PAINT, ctx->r29) = entry->paint;
    MEM_W(ARG_SECOND_SLOT, ctx->r29) = index + SECOND_SLOT_BASE;
    MEM_W(ARG_FIRST_SLOT, ctx->r29) = MEM_W(index * 4, FIRST_NODE_SLOTS);
    aero_guest_call(rdram, ctx, INITIALIZE_CAR, car, (int32_t)entry->driver, entry->settings, entry->grid);
    if (aero_race_mode(rdram) == MODE_TIME_TRIAL && index == 1) {
        MEM_B(CAR_STATUS, car) = MEM_BU(CAR_STATUS, car) | CAR_STATUS_GHOST;
    }
    const int32_t status = MEM_BU(CAR_STATUS, car) & ~CAR_STATUS_COMPUTER;
    MEM_B(CAR_STATUS, car) = (int8_t)(status | ((entry->computer & 1) != 0 ? CAR_STATUS_COMPUTER : 0));
    aero_guest_call(rdram, ctx, INITIALIZE_CAR_NODES, car, 0, 0, 0);
    for (int32_t i = 0; i < NODE_COUNT; ++i) {
        const gpr node = ADD32(car, nodes[i] - AERO_BRANCH(0, JAPAN_NODE_SHIFT));
        aero_guest_call(rdram, ctx, LINK_OBJECT, HUD_STATE, node, 1, 0);
    }
    ctx->r29 = caller_stack;
}

void aero_create_race_car(uint8_t* rdram, recomp_context* ctx) {
    enum { ARG_SETTINGS = 0x10, ARG_PAINT = 0x14, ARG_COMPUTER = 0x18 };
    const CarEntry entry = {
        .craft = (int32_t)ctx->r5,
        .grid = (int32_t)ctx->r6,
        .driver = (uint32_t)ctx->r7,
        .settings = MEM_W(ARG_SETTINGS, ctx->r29),
        .paint = MEM_W(ARG_PAINT, ctx->r29),
        .computer = MEM_W(ARG_COMPUTER, ctx->r29),
    };
    create_car(rdram, ctx, (int32_t)ctx->r4, &entry);
}

static gpr car_settings(uint8_t* rdram, gpr table, int32_t per_group, int32_t index) {
    const int32_t group = MEM_B(SETUP_COURSE_GROUP, RACE_SETUP);
    return ADD32(table, (group * per_group + index) * SETTINGS_SIZE);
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
        const int32_t craft = MEM_B(grid - 1, RIVAL_ROSTER);
        if (craft == -1) continue;
        const CarEntry entry = {
            .craft = craft,
            .grid = grid,
            .driver = DRIVE_RIVAL,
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
            .driver = DRIVE_RIVAL,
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
    aero_guest_call(rdram, ctx, LOAD_COURSE_ROUTE, MEM_B(SETUP_TRACK, setup), 0, 0, 0);
    switch (MEM_BU(SETUP_MODE, setup)) {
        case MODE_TIME_TRIAL:
            create_player(rdram, ctx, 0, 1, DRIVE_PLAYER_1, 0);
            if (MEM_BU(SETUP_GHOST_MODE, setup) != 0) create_player(rdram, ctx, 1, 1, DRIVE_FROM_TAPE, 0);
            break;
        case MODE_1:
        case MODE_3:
            create_player(rdram, ctx, 0, MEM_B(SETUP_START_POSITION, setup), DRIVE_PLAYER_1, 0);
            create_rivals(rdram, ctx);
            break;
        case MODE_2:
        case MODE_4: create_player(rdram, ctx, 0, 1, DRIVE_PLAYER_1, 0); break;
        case MODE_VERSUS:
            create_player(rdram, ctx, 0, 1, DRIVE_PLAYER_1, 0);
            create_player(rdram, ctx, 1, 2, DRIVE_PLAYER_2, 0);
            break;
        case MODE_REPLAY: create_player(rdram, ctx, 0, 1, DRIVE_FROM_TAPE, 0); break;
        case MODE_DEMO_7: create_demo_field(rdram, ctx); break;
        case MODE_DEMO_8: create_player(rdram, ctx, 0, RACER_COUNT, DRIVE_FROM_TAPE, 1); break;
        case MODE_DEMO_9:
        case MODE_DEMO_10: create_computer_player(rdram, ctx, 1, DRIVE_RIVAL); break;
        case MODE_11: create_computer_player(rdram, ctx, RACER_COUNT, DRIVE_DEMO_CAR); break;
        default: break;
    }
    ctx->r29 = caller_stack;
}

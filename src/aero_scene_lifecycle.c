#include "aero_championship_layout.h"
#include "aero_course_record_layout.h"
#include "aero_race.h"
#include "aero_race_options.h"

enum {
    LIFECYCLE_FRAME_SIZE = 0x18,

    COOLDOWN_FRAMES = 8,
    FINISH_WAIT_FRAMES = 200,
    EXIT_WAIT_FRAMES = 100,

    MUSIC_SLOT = 0,
    PLAYER_COUNT = 2,
    PLAYER_VIEWS_SIZE = 8,
    RACE_VIEW = 0,
    PANEL_VIEW = 4,
    RACE_RANDOM_SEED = 1,
    BACKGROUND_BLACK = 0x00010001,
};

static void remove_scheduler_client(uint8_t* rdram, recomp_context* ctx) {
    ctx->r4 = SCHEDULER;
    ctx->r5 = SCHEDULER_CLIENT;
    AERO_CALL(aero_remove_scheduler_client);
}

static void add_scheduler_client(uint8_t* rdram, recomp_context* ctx) {
    ctx->r4 = SCHEDULER;
    ctx->r5 = SCHEDULER_CLIENT;
    ctx->r6 = FRAME_QUEUE;
    AERO_CALL(aero_add_scheduler_client);
}

static void stop_frame_messages(uint8_t* rdram, recomp_context* ctx) {
    ctx->r4 = MUSIC_SLOT;
    AERO_CALL(aero_stop_music_slot);
    remove_scheduler_client(rdram, ctx);
    ctx->r4 = FRAME_QUEUE;
    AERO_CALL(aero_finish_render_frames);
}

void aero_reset_race_setup(uint8_t* rdram, recomp_context* ctx) {
    enum {
        DEFAULT_DEMO_SECONDS = 120,
        DEFAULT_COURSE = 3,
        DEFAULT_START_POSITION = 8,
        DEFAULT_CRAFT = 1,
    };
    (void)ctx;
    const gpr setup = RACE_SETUP;
    MEM_B(SETUP_MODE, setup) = RACE_MODE_TIME_ATTACK;
    MEM_H(SETUP_DEMO_SECONDS, setup) = DEFAULT_DEMO_SECONDS;
    MEM_B(SETUP_DIFFICULTY, setup) = 0;
    MEM_B(SETUP_CRAFT, setup) = DEFAULT_CRAFT;
    MEM_B(SETUP_SECOND_CRAFT, setup) = DEFAULT_CRAFT;
    MEM_B(SETUP_PAINT, setup) = 0;
    MEM_B(SETUP_SECOND_PAINT, setup) = 1;
    MEM_B(SETUP_START_POSITION, setup) = DEFAULT_START_POSITION;
    MEM_B(SETUP_FIELD_0A, setup) = 8;
    MEM_B(SETUP_COURSE, setup) = DEFAULT_COURSE;
    MEM_W(SETUP_CONTROLS, setup) = (int32_t)PLAYER_1_CONTROLS;
    MEM_W(SETUP_SECOND_CONTROLS, setup) = (int32_t)PLAYER_2_CONTROLS;
    MEM_B(SETUP_ENDLESS_LAPS, setup) = 0;
    MEM_B(SETUP_GHOST_SOURCE, setup) = GHOST_SOURCE_NONE;
    MEM_B(SETUP_HANDICAP, setup) = HANDICAP_ON;
}

void aero_reset_scene_state(uint8_t* rdram, recomp_context* ctx) {
    GLOBAL_W(SCENE_CURRENT) = SCENE_BOOT;
    GLOBAL_W(SCENE_REQUESTED) = SCENE_BOOT;
    aero_reset_race_setup(rdram, ctx);
    GLOBAL_W(SCENE_PHASE) = PHASE_EXIT;
    GLOBAL_W(SCENE_TRANSITION) = PHASE_SETUP;
    GLOBAL_W(RENDER_ENABLED) = 1;
}

void aero_load_course_overlay(uint8_t* rdram, recomp_context* ctx) {
    enum { ROM_RANGE_SIZE = 8 };
    const gpr course = ctx->r4;
    if (GLOBAL_W(SCENE_LAUNCHED) == 0 && GLOBAL_W(LOADED_COURSE) == (int32_t)course) {
        ctx->r2 = 0;
        return;
    }
    const gpr caller_stack = ctx->r29;
    ctx->r29 = ADD32(caller_stack, -LIFECYCLE_FRAME_SIZE);
    stop_frame_messages(rdram, ctx);
    ctx->r4 = OVERLAY;
    ctx->r5 = ADD32(COURSE_OVERLAYS, course * ROM_RANGE_SIZE);
    AERO_CALL(aero_read_cartridge_range);
    add_scheduler_client(rdram, ctx);
    GLOBAL_W(LOADED_COURSE) = (int32_t)course;
    GLOBAL_W(SCENE_LAUNCHED) = 0;
    ctx->r2 = 1;
    ctx->r29 = caller_stack;
}

void aero_load_scene_overlay(uint8_t* rdram, recomp_context* ctx) {
    if (GLOBAL_W(SCENE_LAUNCHED) != 0) {
        ctx->r2 = 0;
        return;
    }
    const gpr caller_stack = ctx->r29;
    ctx->r29 = ADD32(caller_stack, -LIFECYCLE_FRAME_SIZE);
    stop_frame_messages(rdram, ctx);
    ctx->r4 = OVERLAY;
    ctx->r5 = SCENE_ASSETS;
    AERO_CALL(aero_read_cartridge_range);
    add_scheduler_client(rdram, ctx);
    GLOBAL_W(SCENE_LAUNCHED) = 1;
    ctx->r2 = 1;
    ctx->r29 = caller_stack;
}

void aero_load_common_assets(uint8_t* rdram, recomp_context* ctx) {
    if (GLOBAL_W(ASSETS_LOADED) != 0) {
        ctx->r2 = 0;
        return;
    }
    const gpr caller_stack = ctx->r29;
    ctx->r29 = ADD32(caller_stack, -LIFECYCLE_FRAME_SIZE);
    stop_frame_messages(rdram, ctx);
    ctx->r4 = COMMON_ASSETS_ROM_START;
    ctx->r5 = COMMON_ASSETS;
    ctx->r6 = COMMON_ASSETS_ROM_END - COMMON_ASSETS_ROM_START;
    AERO_CALL(aero_read_cartridge);
    add_scheduler_client(rdram, ctx);
    GLOBAL_W(ASSETS_LOADED) = 1;
    ctx->r2 = 1;
    ctx->r29 = caller_stack;
}

void aero_split_race_time(uint8_t* rdram, recomp_context* ctx) {
    enum { MICROSECONDS_PER_MINUTE = 60000000, MICROSECONDS_PER_SECOND = 1000000 };
    enum { MICROSECONDS_PER_MILLISECOND = 1000 };
    uint32_t remaining = (uint32_t)ctx->r7;
    POINTEE_W(ctx->r4) = (int32_t)(remaining / MICROSECONDS_PER_MINUTE);
    remaining %= MICROSECONDS_PER_MINUTE;
    POINTEE_W(ctx->r5) = (int32_t)(remaining / MICROSECONDS_PER_SECOND);
    remaining %= MICROSECONDS_PER_SECOND;
    POINTEE_W(ctx->r6) = (int32_t)(remaining / MICROSECONDS_PER_MILLISECOND);
}

void aero_toggle_pause(uint8_t* rdram, recomp_context* ctx) {
    const int32_t phase = GLOBAL_W(SCENE_PHASE);
    GLOBAL_W(SCENE_TRANSITION) = GLOBAL_W(SAVED_PHASE);
    GLOBAL_W(SAVED_PHASE) = phase;
    ctx->r2 = phase;
}

static int pause_requested(uint8_t* rdram) {
    if ((GLOBAL_HU(PRESSED_BUTTONS) & BUTTON_START) != 0 &&
        MEM_W(RACE_OUTCOMES, RACE_STATE) == OUTCOME_NONE) return 1;
    return MEM_B(SETUP_MODE, RACE_SETUP) == RACE_MODE_VERSUS &&
           (ELEMENT_HU(PRESSED_BUTTONS, 1) & BUTTON_START) != 0 &&
           MEM_W(FIELD_ELEMENT_W(RACE_OUTCOMES, 1), RACE_STATE) == OUTCOME_NONE;
}

static void update_pause_request(uint8_t* rdram, recomp_context* ctx) {
    const int32_t cooldown = GLOBAL_W(PAUSE_COOLDOWN);
    if (cooldown > 0) {
        GLOBAL_W(PAUSE_COOLDOWN) = cooldown - 1;
    }
    if (!pause_requested(rdram) || GLOBAL_W(PAUSE_COOLDOWN) != 0) return;
    if (GLOBAL_W(SCENE_PHASE) != PHASE_RACING || GLOBAL_W(SCENE_TRANSITION) != PHASE_RACING) return;
    if (MEM_W(RACE_COUNTDOWN, RACE_STATE) != COUNTDOWN_IDLE) return;

    AERO_CALL(aero_toggle_pause);
    GLOBAL_W(PAUSE_COOLDOWN) = COOLDOWN_FRAMES;
    aero_clear_race_flags(rdram, RACE_FLAG_PAUSABLE);
    GLOBAL_H(PAUSING_PLAYER) = (GLOBAL_HU(PRESSED_BUTTONS) & BUTTON_START) == 0;
}

static void update_demo_interrupt(uint8_t* rdram) {
    const int32_t mode = MEM_B(SETUP_MODE, RACE_SETUP);
    if (mode >= RACE_MODE_REPLAY && mode <= RACE_MODE_RECORDED_DEMO &&
        (GLOBAL_HU(PRESSED_BUTTONS) & (BUTTON_START | BUTTON_A)) != 0) {
        MEM_H(SETUP_DEMO_SECONDS, RACE_SETUP) = 0;
    }
}

static void update_race_phase(uint8_t* rdram, recomp_context* ctx) {
    switch (GLOBAL_W(SCENE_PHASE)) {
        case PHASE_SETUP:
        case PHASE_COUNTDOWN:
        case PHASE_RACING:
        case PHASE_FINISHED:
        case PHASE_LEAVE:
            AERO_CALL(aero_update_race_cars);
            AERO_CALL(aero_update_player_panels);
            ctx->r4 = GLOBAL_HU(PRESSED_BUTTONS);
            ctx->r5 = ELEMENT_HU(PRESSED_BUTTONS, 1);
            AERO_CALL(aero_update_race_cameras);
            AERO_CALL(aero_update_race_car_nodes);
            AERO_CALL(aero_update_race_progress);
            break;
        case PHASE_PAUSED:
            ctx->r4 = GLOBAL_H(PAUSING_PLAYER);
            AERO_CALL(aero_update_pause_menu);
            break;
        case PHASE_EXIT:
            ctx->r4 = GLOBAL_HU(PRESSED_BUTTONS);
            AERO_CALL(aero_update_race_exit);
            break;
        default:
            break;
    }
}

void aero_run_race_scene(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = ctx->r29;
    ctx->r29 = ADD32(caller_stack, -LIFECYCLE_FRAME_SIZE);

    AERO_CALL(aero_measure_frame_time);
    for (int32_t player = 0; player < PLAYER_COUNT; ++player) {
        ctx->r4 = player;
        AERO_CALL(aero_pad_pressed);
        ELEMENT_H(PRESSED_BUTTONS, player) = (int16_t)ctx->r2;
    }

    if (aero_race_takes_restart(rdram)) {
        AERO_CALL(aero_stop_race_audio);
        GLOBAL_W(SCENE_TRANSITION) = PHASE_SETUP;
    }
    if (aero_race_update_freeze(rdram)) {
        AERO_CALL(aero_update_race_sounds);
        ctx->r29 = caller_stack;
        return;
    }
    if ((MEM_HU(RACE_FLAGS, RACE_STATE) & RACE_FLAG_DEMO) != 0) {
        update_demo_interrupt(rdram);
    } else {
        update_pause_request(rdram, ctx);
    }
    if (GLOBAL_W(SCENE_TRANSITION) != GLOBAL_W(SCENE_PHASE)) {
        AERO_CALL(aero_enter_race_phase);
    }
    if ((MEM_HU(RACE_FLAGS, RACE_STATE) & RACE_FLAG_SILENT) == 0) {
        AERO_CALL(aero_update_race_sounds);
    }
    update_race_phase(rdram, ctx);
    ctx->r29 = caller_stack;
}

static void enable_race_controls(uint8_t* rdram) {
    const int32_t count = MEM_BU(RACE_CAR_COUNT, RACE_STATE);
    for (int32_t i = 0; i < count; ++i) {
        const gpr car = aero_car(i);
        if (MEM_BU(CAR_CONTROL_MODE, car) == CONTROL_MODE_COUNTDOWN) {
            MEM_B(CAR_CONTROL_MODE, car) = CONTROL_MODE_RACE;
        }
    }
}

static void finish_race(uint8_t* rdram, recomp_context* ctx) {
    AERO_CALL(aero_start_finish_cameras);
    if (GLOBAL_W(FINISH_WAIT) == 0) {
        GLOBAL_W(FINISH_WAIT) = FINISH_WAIT_FRAMES;
        if (!AERO_IS_JP && MEM_B(SETUP_MODE, RACE_SETUP) == RACE_MODE_CHAMPIONSHIP) {
            LOOKUP_FUNC(AERO_ENTRY_US(aero_reset_final_position))(rdram, ctx);
        }
    }
    MEM_W(RACE_COUNTDOWN, RACE_STATE) = COUNTDOWN_IDLE;
    aero_clear_race_flags(rdram, RACE_FLAG_SKIPPED | RACE_FLAG_PAUSABLE);
}

void aero_enter_race_phase(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = ctx->r29;
    ctx->r29 = ADD32(caller_stack, -LIFECYCLE_FRAME_SIZE);

    const int32_t phase = GLOBAL_W(SCENE_TRANSITION);
    GLOBAL_W(SCENE_PHASE) = phase;
    switch (phase) {
        case PHASE_SETUP:
            AERO_CALL(aero_setup_race);
            AERO_CALL(aero_setup_race_audio);
            GLOBAL_W(SCENE_TRANSITION) = PHASE_COUNTDOWN;
            break;
        case PHASE_COUNTDOWN:
            AERO_CALL(aero_enter_countdown);
            break;
        case PHASE_RACING:
            enable_race_controls(rdram);
            break;
        case PHASE_PAUSED:
            if (MEM_B(SETUP_MODE, RACE_SETUP) != RACE_MODE_VERSUS) {
                MEM_W(HUD_NEEDLE_NODE + NODE_DISPLAY_LISTS, GLOBAL_W(PLAYER_PANELS)) = 0;
            }
            GLOBAL_H(PAUSE_CHOICE) = 0;
            break;
        case PHASE_FINISHED:
            finish_race(rdram, ctx);
            break;
        case PHASE_EXIT:
            AERO_CALL(aero_stop_race_audio);
            MEM_B(RENDER_FADE_OUT, RENDER_STATE) = FADE_FRAMES;
            GLOBAL_W(EXIT_COUNTER) = -EXIT_WAIT_FRAMES;
            break;
        case PHASE_LEAVE:
            if (MEM_H(SETUP_DEMO_SECONDS, RACE_SETUP) != 0) {
                MEM_B(RENDER_FADE_OUT, RENDER_STATE) = FADE_FRAMES;
            }
            break;
        default:
            break;
    }
    ctx->r29 = caller_stack;
}

static void setup_player_view(uint8_t* rdram, recomp_context* ctx, int32_t player) {
    ctx->r4 = MEM_W(player * PLAYER_VIEWS_SIZE + RACE_VIEW, PLAYER_VIEWS);
    AERO_CALL(aero_list_race_nodes);
    ctx->r4 = MEM_W(player * PLAYER_VIEWS_SIZE + PANEL_VIEW, PLAYER_VIEWS);
    ctx->r5 = ELEMENT_W(PLAYER_PANELS, player);
    AERO_CALL(aero_list_panel_node);
}

void aero_setup_race(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = ctx->r29;
    ctx->r29 = ADD32(caller_stack, -LIFECYCLE_FRAME_SIZE);

    aero_skip_qualifying(rdram, ctx);
    aero_race_begin_options(rdram);
    if (MEM_B(SETUP_MODE, RACE_SETUP) != RACE_MODE_REPLAY) {
        GLOBAL_W(SAVED_GHOST_SLOT) = -1;
    }
    AERO_CALL(aero_setup_race_rules);
    AERO_CALL(aero_clear_race_result);
    if (MEM_B(SETUP_MODE, RACE_SETUP) == RACE_MODE_CHAMPIONSHIP_QUALIFYING &&
        MEM_B(SETUP_COURSE, RACE_SETUP) == COURSE_CANYON_RUSH) {
        AERO_CALL(aero_clear_championship_rows);
    }
    GLOBAL_W(SAVED_PHASE) = PHASE_PAUSED;
    GLOBAL_W(PAUSE_COOLDOWN) = COOLDOWN_FRAMES;
    AERO_CALL(aero_select_gate_tables);
    ctx->r4 = MEM_B(SETUP_COURSE, RACE_SETUP);
    AERO_CALL(aero_load_course_overlay);

    remove_scheduler_client(rdram, ctx);
    ctx->r4 = MEM_W(COURSE_TABLE_TRIANGLES, GLOBAL_W(COURSE_TABLES));
    AERO_CALL(aero_build_surface_planes);
    ctx->r4 = RACE_RANDOM_SEED;
    AERO_CALL(aero_seed_game_random);
    ctx->r4 = RENDER_STATE;
    AERO_CALL(aero_init_scene);
    MEM_W(RENDER_FINAL_CALLBACK, RENDER_STATE) = (int32_t)AERO_ENTRY(aero_intro_draw_overlays);
    MEM_B(RENDER_FADE_IN, RENDER_STATE) = FADE_FRAMES;
    MEM_W(RENDER_BACKGROUND_COLOR, RENDER_STATE) = BACKGROUND_BLACK;
    ctx->r4 = RENDER_STATE;
    AERO_CALL(aero_setup_race_views);
    AERO_CALL(aero_create_player_panels);
    AERO_CALL(aero_setup_course_lighting);

    setup_player_view(rdram, ctx, 0);
    if (MEM_B(SETUP_MODE, RACE_SETUP) == RACE_MODE_VERSUS) {
        setup_player_view(rdram, ctx, 1);
    }
    AERO_CALL(aero_create_race_cars);
    AERO_CALL(aero_init_minimap);
    add_scheduler_client(rdram, ctx);

    if (MEM_B(SETUP_MODE, RACE_SETUP) == RACE_MODE_CHAMPIONSHIP) {
        MEM_B(MEM_B(SETUP_COURSE, RACE_SETUP) * ROW_SIZE, CHAMPIONSHIP_GRID_POSITIONS) =
            MEM_B(SETUP_START_POSITION, RACE_SETUP);
    }
    ctx->r29 = caller_stack;
}

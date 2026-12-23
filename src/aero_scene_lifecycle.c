#include "aero_guest.h"

#define SCENE_CURRENT     AERO_GUEST(0x8013FF80u, 0x8013D000u)
#define SCENE_REQUESTED   AERO_GUEST(0x8013FF84u, 0x8013D004u)
#define SCENE_PHASE       AERO_GUEST(0x8013FF88u, 0x8013D008u)
#define SCENE_TRANSITION  AERO_GUEST(0x8013FF8Cu, 0x8013D00Cu)
#define RACE_STATE        AERO_GUEST(0x8013FC88u, 0x8013CD08u)
#define RACE_SETUP        AERO_GUEST(0x8013FF90u, 0x8013D010u)
#define PRESSED_BUTTONS   AERO_GUEST(0x8013FF70u, 0x8013CFF0u)
#define PLAYER_CAMERAS    AERO_GUEST(0x8013FC80u, 0x8013CD00u)
#define PLAYER_VIEWS      AERO_GUEST(0x8013FC70u, 0x8013CCF0u)
#define COURSE_PATH       AERO_GUEST(0x8013FF68u, 0x8013CFE8u)
#define CARS              AERO_GUEST(0x8013FFB0u, 0x8013D030u)
#define HUD_STATE         AERO_GUEST(0x8019DDF0u, 0x8019ADF0u)

#define SCENE_LAUNCHED    AERO_GUEST(0x8008B1F0u, 0x8008ADA0u)
#define LOADED_COURSE     AERO_GUEST(0x8008B1F4u, 0x8008ADA4u)
#define ASSETS_LOADED     AERO_GUEST(0x8008B1F8u, 0x8008ADA8u)
#define SAVED_PHASE       AERO_GUEST(0x8008B200u, 0x8008ADB0u)
#define PAUSE_COOLDOWN    AERO_GUEST(0x8008B204u, 0x8008ADB4u)
#define EXIT_COUNTER      AERO_GUEST(0x8008B208u, 0x8008ADBCu)
#define FINISH_WAIT       AERO_GUEST(0x8008B20Cu, 0x8008ADB8u)
#define PAUSING_PLAYER    AERO_GUEST(0x8008B210u, 0x8008ADC0u)
#define COURSE_OVERLAYS   AERO_GUEST(0x8008B220u, 0x8008ADD0u)
#define SCENE_ASSETS      AERO_GUEST(0x8008B258u, 0x8008AE08u)
#define SETUP_WORD_B4A4   AERO_GUEST(0x8008B4A4u, 0x8008B054u)
#define HALF_16C2A8       AERO_GUEST(0x8016C2A8u, 0x801692C8u)
#define COURSE_RECORDS    AERO_GUEST(0x8016C33Cu, 0x8016935Cu)

#define RENDER_ENABLED    AERO_GUEST(0x8008B84Cu, 0x8008B3ECu)
#define PLAYER_1_CONTROLS AERO_GUEST(0x8008F620u, 0x8008D580u)
#define PLAYER_2_CONTROLS AERO_GUEST(0x8008F62Cu, 0x8008D58Cu)

#define SCHEDULER         AERO_GUEST(0x801A8868u, 0x801A5888u)
#define SCHEDULER_CLIENT  AERO_GUEST(0x801AAAF8u, 0x801A7B18u)
#define FRAME_QUEUE       AERO_GUEST(0x801A8750u, 0x801A5770u)

enum {
    LIFECYCLE_FRAME_SIZE = 0x18,

    MODE_TIME_TRIAL = 3,
    MODE_SINGLE_RACE = 4,
    MODE_VERSUS = 5,
    MODE_DEMO_FIRST = 6,
    MODE_DEMO_LAST = 8,

    PHASE_SETUP = 1,
    PHASE_COUNTDOWN = 2,
    PHASE_RACING = 3,
    PHASE_PAUSED = 4,
    PHASE_FINISHED = 5,
    PHASE_EXIT = 6,
    PHASE_LEAVE = 7,

    RACE_FLAGS = 0x04,
    RACE_CAR_COUNT = 0x09,
    RACE_COUNTDOWN = 0x2B0,
    RACE_OUTCOMES = 0x2B4,
    RACE_FLAG_PAUSABLE = 0x0002,
    RACE_FLAG_DEMO = 0x1000,
    RACE_FLAG_HALTED = 0x2000,
    RACE_FLAG_FINISH_MASK = 0x4002,

    SETUP_INTERRUPTED = 0x02,
    SETUP_CRAFT = 0x09,
    SETUP_TRACK = 0x0B,

    CAR_CONTROL_MODE = 0x02,
    CONTROL_COUNTDOWN = 0,
    CONTROL_RACE = 1,

    HUD_FILL_COLOR = 0x0C,
    HUD_FADE_IN = 0x244,
    HUD_FADE_OUT = 0x245,
    HUD_FINAL_CALLBACK = 0x248,
    FADE_FRAMES = 0x1E,

    BUTTON_START = 0x1000,
    BUTTON_START_OR_A = 0x9000,

    COOLDOWN_FRAMES = 8,
    FINISH_WAIT_FRAMES = 200,
    COURSE_RECORD_SIZE = 44,
};

static void remove_scheduler_client(uint8_t* rdram, recomp_context* ctx) {
    ctx->r4 = SCHEDULER;
    ctx->r5 = SCHEDULER_CLIENT;
    AERO_CALL(0x80064B8Cu, 0x800654F0u);
}

static void add_scheduler_client(uint8_t* rdram, recomp_context* ctx) {
    ctx->r4 = SCHEDULER;
    ctx->r5 = SCHEDULER_CLIENT;
    ctx->r6 = FRAME_QUEUE;
    AERO_CALL(0x80064B3Cu, 0x8006549Cu);
}

static void stop_frame_messages(uint8_t* rdram, recomp_context* ctx) {
    ctx->r4 = 0;
    AERO_CALL(0x80000610u, 0x8000060Cu);
    remove_scheduler_client(rdram, ctx);
    ctx->r4 = FRAME_QUEUE;
    AERO_CALL(0x8001E6FCu, 0x8001EF8Cu);
}

void aero_reset_race_setup(uint8_t* rdram, recomp_context* ctx) {
    enum {
        DEFAULT_FRAME_LIMIT = 0x78,
        DEFAULT_TRACK = 3,
        DEFAULT_START_POSITION = 8,
        SETUP_FIELD_04 = 0x04,
        SETUP_FIELD_05 = 0x05,
        SETUP_FIELD_06 = 0x06,
        SETUP_FIELD_07 = 0x07,
        SETUP_FIELD_08 = 0x08,
        SETUP_START_POSITION = 0x09,
        SETUP_FIELD_0A = 0x0A,
        SETUP_CONTROLS_1 = 0x10,
        SETUP_CONTROLS_2 = 0x14,
        SETUP_FIELD_18 = 0x18,
        SETUP_FIELD_19 = 0x19,
        SETUP_FIELD_1A = 0x1A,
    };
    (void)ctx;
    const gpr setup = RACE_SETUP;
    MEM_B(0, setup) = 0;
    MEM_H(SETUP_INTERRUPTED, setup) = DEFAULT_FRAME_LIMIT;
    MEM_B(SETUP_FIELD_04, setup) = 0;
    MEM_B(SETUP_FIELD_05, setup) = 1;
    MEM_B(SETUP_FIELD_06, setup) = 1;
    MEM_B(SETUP_FIELD_07, setup) = 0;
    MEM_B(SETUP_FIELD_08, setup) = 1;
    MEM_B(SETUP_START_POSITION, setup) = DEFAULT_START_POSITION;
    MEM_B(SETUP_FIELD_0A, setup) = 8;
    MEM_B(SETUP_TRACK, setup) = DEFAULT_TRACK;
    MEM_W(SETUP_CONTROLS_1, setup) = (int32_t)PLAYER_1_CONTROLS;
    MEM_W(SETUP_CONTROLS_2, setup) = (int32_t)PLAYER_2_CONTROLS;
    MEM_B(SETUP_FIELD_18, setup) = 0;
    MEM_B(SETUP_FIELD_19, setup) = 0;
    MEM_B(SETUP_FIELD_1A, setup) = 1;
}

void aero_reset_scene_state(uint8_t* rdram, recomp_context* ctx) {
    MEM_W(0, SCENE_CURRENT) = 0;
    MEM_W(0, SCENE_REQUESTED) = 0;
    aero_reset_race_setup(rdram, ctx);
    MEM_W(0, SCENE_PHASE) = PHASE_EXIT;
    MEM_W(0, SCENE_TRANSITION) = PHASE_SETUP;
    MEM_W(0, RENDER_ENABLED) = 1;
}

void aero_load_course_overlay(uint8_t* rdram, recomp_context* ctx) {
    enum { COURSE_OVERLAY_SIZE = 8 };
    const gpr course = ctx->r4;
    if (MEM_W(0, SCENE_LAUNCHED) == 0 && MEM_W(0, LOADED_COURSE) == (int32_t)course) {
        ctx->r2 = 0;
        return;
    }
    const gpr caller_stack = ctx->r29;
    ctx->r29 = ADD32(caller_stack, -LIFECYCLE_FRAME_SIZE);
    stop_frame_messages(rdram, ctx);
    ctx->r4 = (gpr)(int32_t)0x80330800u;
    ctx->r5 = ADD32(COURSE_OVERLAYS, course * COURSE_OVERLAY_SIZE);
    AERO_CALL(0x80065704u, 0x800661C4u);
    add_scheduler_client(rdram, ctx);
    MEM_W(0, LOADED_COURSE) = (int32_t)course;
    MEM_W(0, SCENE_LAUNCHED) = 0;
    ctx->r2 = 1;
    ctx->r29 = caller_stack;
}

void aero_load_scene_overlay(uint8_t* rdram, recomp_context* ctx) {
    if (MEM_W(0, SCENE_LAUNCHED) != 0) {
        ctx->r2 = 0;
        return;
    }
    const gpr caller_stack = ctx->r29;
    ctx->r29 = ADD32(caller_stack, -LIFECYCLE_FRAME_SIZE);
    stop_frame_messages(rdram, ctx);
    ctx->r4 = (gpr)(int32_t)0x80330800u;
    ctx->r5 = SCENE_ASSETS;
    AERO_CALL(0x80065704u, 0x800661C4u);
    add_scheduler_client(rdram, ctx);
    MEM_W(0, SCENE_LAUNCHED) = 1;
    ctx->r2 = 1;
    ctx->r29 = caller_stack;
}

void aero_load_common_assets(uint8_t* rdram, recomp_context* ctx) {
    if (MEM_W(0, ASSETS_LOADED) != 0) {
        ctx->r2 = 0;
        return;
    }
    const gpr caller_stack = ctx->r29;
    ctx->r29 = ADD32(caller_stack, -LIFECYCLE_FRAME_SIZE);
    stop_frame_messages(rdram, ctx);
    const int32_t rom_start = AERO_BRANCH(0x000C88D0, 0x000C59C0);
    const int32_t rom_end = AERO_BRANCH(0x00183B90, 0x0017F5C0);
    ctx->r4 = rom_start;
    ctx->r5 = (gpr)(int32_t)0x80270800u;
    ctx->r6 = rom_end - rom_start;
    AERO_CALL(0x80065690u, 0x80066150u);
    add_scheduler_client(rdram, ctx);
    MEM_W(0, ASSETS_LOADED) = 1;
    ctx->r2 = 1;
    ctx->r29 = caller_stack;
}

void aero_split_race_time(uint8_t* rdram, recomp_context* ctx) {
    enum { MICROSECONDS_PER_MINUTE = 60000000, MICROSECONDS_PER_SECOND = 1000000 };
    uint32_t remaining = (uint32_t)ctx->r7;
    MEM_W(0, ctx->r4) = (int32_t)(remaining / MICROSECONDS_PER_MINUTE);
    remaining %= MICROSECONDS_PER_MINUTE;
    MEM_W(0, ctx->r5) = (int32_t)(remaining / MICROSECONDS_PER_SECOND);
    remaining %= MICROSECONDS_PER_SECOND;
    MEM_W(0, ctx->r6) = (int32_t)(remaining / 1000);
}

void aero_toggle_pause(uint8_t* rdram, recomp_context* ctx) {
    const int32_t phase = MEM_W(0, SCENE_PHASE);
    MEM_W(0, SCENE_TRANSITION) = MEM_W(0, SAVED_PHASE);
    MEM_W(0, SAVED_PHASE) = phase;
    ctx->r2 = phase;
}

static int pause_requested(uint8_t* rdram) {
    if ((MEM_HU(0, PRESSED_BUTTONS) & BUTTON_START) != 0 &&
        MEM_W(RACE_OUTCOMES, RACE_STATE) == 0) return 1;
    return MEM_B(0, RACE_SETUP) == MODE_VERSUS &&
           (MEM_HU(2, PRESSED_BUTTONS) & BUTTON_START) != 0 &&
           MEM_W(RACE_OUTCOMES + 4, RACE_STATE) == 0;
}

static void update_pause_request(uint8_t* rdram, recomp_context* ctx) {
    const int32_t cooldown = MEM_W(0, PAUSE_COOLDOWN);
    if (cooldown > 0) {
        MEM_W(0, PAUSE_COOLDOWN) = cooldown - 1;
    }
    if (!pause_requested(rdram) || MEM_W(0, PAUSE_COOLDOWN) != 0) return;
    if (MEM_W(0, SCENE_PHASE) != PHASE_RACING || MEM_W(0, SCENE_TRANSITION) != PHASE_RACING) return;
    if (MEM_W(RACE_COUNTDOWN, RACE_STATE) != 0) return;

    AERO_CALL(0x80016B58u, 0x80017500u);
    MEM_W(0, PAUSE_COOLDOWN) = COOLDOWN_FRAMES;
    MEM_H(RACE_FLAGS, RACE_STATE) =
        (int16_t)(MEM_HU(RACE_FLAGS, RACE_STATE) & ~RACE_FLAG_PAUSABLE);
    MEM_H(0, PAUSING_PLAYER) = (MEM_HU(0, PRESSED_BUTTONS) & BUTTON_START) == 0;
}

static void update_demo_interrupt(uint8_t* rdram) {
    const int32_t mode = MEM_B(0, RACE_SETUP);
    if (mode >= MODE_DEMO_FIRST && mode <= MODE_DEMO_LAST &&
        (MEM_HU(0, PRESSED_BUTTONS) & BUTTON_START_OR_A) != 0) {
        MEM_H(SETUP_INTERRUPTED, RACE_SETUP) = 0;
    }
}

static void update_race_phase(uint8_t* rdram, recomp_context* ctx) {
    switch (MEM_W(0, SCENE_PHASE)) {
        case PHASE_SETUP:
        case PHASE_COUNTDOWN:
        case PHASE_RACING:
        case PHASE_FINISHED:
        case PHASE_LEAVE:
            AERO_CALL(0x8001D218u, 0x8001D9F8u);
            AERO_CALL(0x80018C40u, 0x800196C8u);
            ctx->r4 = MEM_HU(0, PRESSED_BUTTONS);
            ctx->r5 = MEM_HU(2, PRESSED_BUTTONS);
            AERO_CALL(0x80018968u, 0x800193A4u);
            AERO_CALL(0x80018C84u, 0x80019710u);
            AERO_CALL(0x80016464u, 0x80016DE8u);
            break;
        case PHASE_PAUSED:
            ctx->r4 = MEM_H(0, PAUSING_PLAYER);
            AERO_CALL(0x8001745Cu, 0x80017E30u);
            break;
        case PHASE_EXIT:
            ctx->r4 = MEM_HU(0, PRESSED_BUTTONS);
            AERO_CALL(0x800176B4u, 0x800180A0u);
            break;
        default:
            break;
    }
}

void aero_run_race_scene(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = ctx->r29;
    ctx->r29 = ADD32(caller_stack, -LIFECYCLE_FRAME_SIZE);

    AERO_CALL(0x8001D7F0u, 0x8001E02Cu);
    for (int32_t player = 0; player < 2; ++player) {
        ctx->r4 = player;
        AERO_CALL(0x80009460u, 0x800099E0u);
        MEM_H(player * 2, PRESSED_BUTTONS) = (int16_t)ctx->r2;
    }

    if ((MEM_HU(RACE_FLAGS, RACE_STATE) & RACE_FLAG_DEMO) != 0) {
        update_demo_interrupt(rdram);
    } else {
        update_pause_request(rdram, ctx);
    }
    if (MEM_W(0, SCENE_TRANSITION) != MEM_W(0, SCENE_PHASE)) {
        AERO_CALL(0x800162C0u, 0x80016C58u);
    }
    if ((MEM_HU(RACE_FLAGS, RACE_STATE) & RACE_FLAG_HALTED) == 0) {
        AERO_CALL(0x80002180u, 0x800022C0u);
    }
    update_race_phase(rdram, ctx);
    ctx->r29 = caller_stack;
}

static void enable_race_controls(uint8_t* rdram) {
    const int32_t stride = AERO_BRANCH(0x20A0, 0x2094);
    const int32_t count = MEM_BU(RACE_CAR_COUNT, RACE_STATE);
    for (int32_t i = 0; i < count; ++i) {
        const gpr car = ADD32(CARS, i * stride);
        if (MEM_BU(CAR_CONTROL_MODE, car) == CONTROL_COUNTDOWN) {
            MEM_B(CAR_CONTROL_MODE, car) = CONTROL_RACE;
        }
    }
}

static void finish_race(uint8_t* rdram, recomp_context* ctx) {
    AERO_CALL(0x80018A58u, 0x800194A8u);
    if (MEM_W(0, FINISH_WAIT) == 0) {
        MEM_W(0, FINISH_WAIT) = FINISH_WAIT_FRAMES;
        if (!AERO_IS_JP && MEM_B(0, RACE_SETUP) == MODE_TIME_TRIAL) {
            LOOKUP_FUNC(0x8001BAD4u)(rdram, ctx);
        }
    }
    MEM_W(RACE_COUNTDOWN, RACE_STATE) = 0;
    MEM_H(RACE_FLAGS, RACE_STATE) =
        (int16_t)(MEM_HU(RACE_FLAGS, RACE_STATE) & ~RACE_FLAG_FINISH_MASK);
}

void aero_enter_race_phase(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = ctx->r29;
    ctx->r29 = ADD32(caller_stack, -LIFECYCLE_FRAME_SIZE);

    const int32_t phase = MEM_W(0, SCENE_TRANSITION);
    MEM_W(0, SCENE_PHASE) = phase;
    switch (phase) {
        case PHASE_SETUP:
            AERO_CALL(0x80016B7Cu, 0x80017524u);
            AERO_CALL(0x8001E340u, 0x8001EBB4u);
            MEM_W(0, SCENE_TRANSITION) = PHASE_COUNTDOWN;
            break;
        case PHASE_COUNTDOWN:
            AERO_CALL(0x80017454u, 0x80017E28u);
            break;
        case PHASE_RACING:
            enable_race_controls(rdram);
            break;
        case PHASE_PAUSED:
            if (MEM_B(0, RACE_SETUP) != MODE_VERSUS) {
                MEM_W(0xF0, MEM_W(0, PLAYER_CAMERAS)) = 0;
            }
            MEM_H(0, HALF_16C2A8) = 0;
            break;
        case PHASE_FINISHED:
            finish_race(rdram, ctx);
            break;
        case PHASE_EXIT:
            AERO_CALL(0x8001E1C0u, 0x8001EA30u);
            MEM_B(HUD_FADE_OUT, HUD_STATE) = FADE_FRAMES;
            MEM_W(0, EXIT_COUNTER) = -100;
            break;
        case PHASE_LEAVE:
            if (MEM_H(SETUP_INTERRUPTED, RACE_SETUP) != 0) {
                MEM_B(HUD_FADE_OUT, HUD_STATE) = FADE_FRAMES;
            }
            break;
        default:
            break;
    }
    ctx->r29 = caller_stack;
}

static void setup_player_view(uint8_t* rdram, recomp_context* ctx, int32_t player) {
    ctx->r4 = MEM_W(player * 8, PLAYER_VIEWS);
    AERO_CALL(0x800187A8u, 0x80019214u);
    ctx->r4 = MEM_W(player * 8 + 4, PLAYER_VIEWS);
    ctx->r5 = MEM_W(player * 4, PLAYER_CAMERAS);
    AERO_CALL(0x80018944u, 0x80019384u);
}

void aero_setup_race(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = ctx->r29;
    ctx->r29 = ADD32(caller_stack, -LIFECYCLE_FRAME_SIZE);

    if (MEM_B(0, RACE_SETUP) != MODE_DEMO_FIRST) {
        MEM_W(0, SETUP_WORD_B4A4) = -1;
    }
    AERO_CALL(0x80016D44u, 0x80017708u);
    AERO_CALL(0x800177A0u, 0x80018194u);
    if (MEM_B(0, RACE_SETUP) == MODE_SINGLE_RACE && MEM_B(SETUP_TRACK, RACE_SETUP) == 0) {
        AERO_CALL(0x8001787Cu, 0x80018270u);
    }
    MEM_W(0, SAVED_PHASE) = PHASE_PAUSED;
    MEM_W(0, PAUSE_COOLDOWN) = COOLDOWN_FRAMES;
    AERO_CALL(0x8001CE30u, 0x8001D600u);
    ctx->r4 = MEM_B(SETUP_TRACK, RACE_SETUP);
    AERO_CALL(0x80015E04u, 0x80016778u);

    remove_scheduler_client(rdram, ctx);
    ctx->r4 = MEM_W(8, MEM_W(0, COURSE_PATH));
    AERO_CALL(0x8000991Cu, 0x80009EDCu);
    ctx->r4 = 1;
    AERO_CALL(0x8001145Cu, 0x800119F8u);
    ctx->r4 = HUD_STATE;
    AERO_CALL(0x80020260u, 0x80020BB0u);
    MEM_W(HUD_FINAL_CALLBACK, HUD_STATE) = (int32_t)AERO_ADDR(0x800191FCu, 0x80019C94u);
    MEM_B(HUD_FADE_IN, HUD_STATE) = FADE_FRAMES;
    MEM_W(HUD_FILL_COLOR, HUD_STATE) = 0x00010001;
    ctx->r4 = HUD_STATE;
    AERO_CALL(0x80018008u, 0x80018A50u);
    AERO_CALL(0x80018BA0u, 0x80019624u);
    AERO_CALL(0x80017EE0u, 0x80018910u);

    setup_player_view(rdram, ctx, 0);
    if (MEM_B(0, RACE_SETUP) == MODE_VERSUS) {
        setup_player_view(rdram, ctx, 1);
    }
    AERO_CALL(0x8001C910u, 0x8001D0D0u);
    AERO_CALL(0x80010160u, 0x800106C0u);
    add_scheduler_client(rdram, ctx);

    if (MEM_B(0, RACE_SETUP) == MODE_TIME_TRIAL) {
        MEM_B(MEM_B(SETUP_TRACK, RACE_SETUP) * COURSE_RECORD_SIZE, COURSE_RECORDS) =
            MEM_B(SETUP_CRAFT, RACE_SETUP);
    }
    ctx->r29 = caller_stack;
}

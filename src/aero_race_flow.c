#include "aero_race.h"

#define SAVED_PHASE         AERO_GUEST(0x8008B200u, 0x8008ADB0u)
#define PAUSE_COOLDOWN      AERO_GUEST(0x8008B204u, 0x8008ADB4u)
#define EXIT_COUNTER        AERO_GUEST(0x8008B208u, 0x8008ADBCu)
#define FINISH_WAIT         AERO_GUEST(0x8008B20Cu, 0x8008ADB8u)
#define WARNING_TIMER       AERO_GUEST(0x8008B830u, 0x8008B3D0u)
#define LEAVE_FADE_RATE     AERO_GUEST(0x80096A38u, 0x80094318u)
#define PAUSE_LAST_STEP     AERO_GUEST(0x8013FF74u, 0x8013CFF4u)
#define PAUSE_CHOICE        AERO_GUEST(0x8016C2A8u, 0x801692C8u)
#define MUSIC_VOLUME_OPTION AERO_GUEST(0x8019E4A2u, 0x8019B4A2u)
#define MUSIC_VOLUME        AERO_GUEST(0x80109BDCu, 0x80106CCCu)
#define ANNOUNCER_VOICE     AERO_GUEST(0x80109CC4u, 0x80106DB4u)

#define FADE_MUSIC    AERO_ADDR(0x800048B0u, 0x80004ACCu)
#define MUSIC_IS_IDLE AERO_ADDR(0x8000CE14u, 0x8000D51Cu)
#define PAD_PRESSED   AERO_ADDR(0x80009460u, 0x800099E0u)
#define PAD_STICK_Y   AERO_ADDR(0x80009410u, 0x80009988u)
#define STOP_MUSIC    AERO_ADDR(0x80000610u, 0x8000060Cu)
#define STOP_CHANNEL  AERO_ADDR(0x80001418u, 0x800014F8u)

enum {
    FRAME = 0x18,

    SCENE_2 = 2,
    SCENE_4 = 4,
    SCENE_AFTER_RACE = 6,
    SCENE_AFTER_REPLAY = 8,

    VOICE_VOLUME = 0x00,
    VOICE_PAN = 0x02,
    VOICE_PITCH = 0x08,
    FULL_VOLUME = 0x7FFF,
    WARNING_VOLUME = 0x3FFF,
    PAN_LEFT = 0x20,
    PAN_CENTER = 0x40,
    PAN_RIGHT = 0x60,

    SOUND_TIME_WARNING = 0x17,
    SOUND_CAR_WARNING = 0x20,
    SOUND_MENU_MOVE = 0x28,

    CHANNEL_COUNT = 7,
    MUSIC_FULL_VOLUME = 0x6E14,

    FRAMES_PER_SECOND = 30,
    COOLDOWN_FRAMES = 8,

    PAUSE_CONTINUE = 0,
    PAUSE_RESTART = 1,
    PAUSE_QUIT = 2,
    PAUSE_CHOICES = 3,
};

void aero_stop_race_audio(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    aero_guest_call(rdram, ctx, STOP_MUSIC, 0, 0, 0, 0);
    for (int32_t channel = 0; channel < CHANNEL_COUNT; ++channel) {
        aero_guest_call(rdram, ctx, STOP_CHANNEL, channel, 0, 0, 0);
    }
    ctx->r29 = caller_stack;
}

static void play_warning(uint8_t* rdram, recomp_context* ctx, int32_t sound, int16_t volume, int8_t pan) {
    MEM_H(VOICE_VOLUME, ANNOUNCER_VOICE) = volume;
    MEM_B(VOICE_PAN, ANNOUNCER_VOICE) = pan;
    aero_play_sound(rdram, ctx, sound);
}

static int8_t warning_pan(uint8_t* rdram, uint32_t warnings) {
    if (aero_race_mode(rdram) != MODE_VERSUS) return PAN_CENTER;
    if (warnings == RACE_FLAG_WARNING_1) return PAN_LEFT;
    return warnings == RACE_FLAG_WARNING_2 ? PAN_RIGHT : PAN_CENTER;
}

void aero_update_race_warnings(uint8_t* rdram, recomp_context* ctx) {
    enum { CAR_WARNING_FRAMES = 21 };
    const uint32_t flags = MEM_HU(RACE_FLAGS, RACE_STATE);
    const uint32_t warnings = flags & (RACE_FLAG_WARNING_1 | RACE_FLAG_WARNING_2);
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    if ((flags & RACE_FLAG_TIME_WARNING) != 0) {
        if (MEM_W(0, WARNING_TIMER) % FRAMES_PER_SECOND == 0) {
            aero_guest_store_f32(rdram, ANNOUNCER_VOICE, VOICE_PITCH, 1.0f);
            play_warning(rdram, ctx, SOUND_TIME_WARNING, FULL_VOLUME, PAN_CENTER);
        }
        MEM_W(0, WARNING_TIMER) = (int32_t)((uint32_t)MEM_W(0, WARNING_TIMER) + 1);
    } else {
        MEM_W(0, WARNING_TIMER) = 0;
        if (warnings != 0 && (uint32_t)MEM_W(RACE_CLOCK, RACE_STATE) % CAR_WARNING_FRAMES == 0) {
            play_warning(rdram, ctx, SOUND_CAR_WARNING, WARNING_VOLUME, warning_pan(rdram, warnings));
        }
    }
    ctx->r29 = caller_stack;
}

static void start_music(uint8_t* rdram, recomp_context* ctx, int32_t song) {
    MEM_H(0, MUSIC_VOLUME) = MUSIC_FULL_VOLUME;
    aero_guest_call(rdram, ctx, START_MUSIC, song, 0, 0, 0);
}

static void replace_music(uint8_t* rdram, recomp_context* ctx, int32_t song) {
    aero_stop_race_audio(rdram, ctx);
    start_music(rdram, ctx, song);
}

static void start_track_music(uint8_t* rdram, recomp_context* ctx) {
    enum { SONG_COUNT = 4 };
    static const uint8_t songs[SONG_COUNT] = {0x0E, 0x08, 0x0A, 0x04};
    if (aero_guest_result(rdram, ctx, MUSIC_IS_IDLE, 3, 0, 0, 0) == 0) return;
    const int32_t track = MEM_B(SETUP_TRACK, RACE_SETUP);
    if (track >= 0 && track < SONG_COUNT) start_music(rdram, ctx, songs[track]);
    else MEM_H(0, MUSIC_VOLUME) = MUSIC_FULL_VOLUME;
}

void aero_setup_race_audio(uint8_t* rdram, recomp_context* ctx) {
    enum { SONG_DEMO_9 = 1, SONG_DEMO_10 = 3 };
    const int32_t mode = MEM_BU(SETUP_MODE, RACE_SETUP);
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    if (mode <= MODE_REPLAY) aero_stop_race_audio(rdram, ctx);
    else if (mode == MODE_DEMO_7) start_track_music(rdram, ctx);
    else if (mode == MODE_DEMO_9) replace_music(rdram, ctx, SONG_DEMO_9);
    else if (mode == MODE_DEMO_10) replace_music(rdram, ctx, SONG_DEMO_10);
    ctx->r29 = caller_stack;
}

static void replace_music_in_frame(uint8_t* rdram, recomp_context* ctx, int32_t song) {
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    replace_music(rdram, ctx, song);
    ctx->r29 = caller_stack;
}

void aero_play_song_18(uint8_t* rdram, recomp_context* ctx) { replace_music_in_frame(rdram, ctx, 18); }
void aero_play_song_16(uint8_t* rdram, recomp_context* ctx) { replace_music_in_frame(rdram, ctx, 16); }

static void request_phase(uint8_t* rdram, recomp_context* ctx, int32_t phase) {
    aero_stop_race_audio(rdram, ctx);
    MEM_W(0, SCENE_TRANSITION) = phase;
}

static void leave_race(uint8_t* rdram, recomp_context* ctx, int32_t scene) {
    request_phase(rdram, ctx, PHASE_SETUP);
    MEM_W(0, SCENE_REQUESTED) = scene;
}

static void announce_step(uint8_t* rdram, recomp_context* ctx, int32_t step) {
    static const uint8_t usa_sounds[] = {0, 0x22, 0x21, 0x23};
    static const uint8_t japan_sounds[] = {0, 0x21, 0x22, 0x23};
    MEM_W(RACE_COUNTDOWN, RACE_STATE) = step;
    if ((MEM_HU(RACE_FLAGS, RACE_STATE) & RACE_FLAG_QUIET_START) != 0) return;
    MEM_H(VOICE_VOLUME, ANNOUNCER_VOICE) = FULL_VOLUME;
    aero_play_sound(rdram, ctx, AERO_IS_JP ? japan_sounds[step] : usa_sounds[step]);
}

static void skip_intro(uint8_t* rdram, int32_t delay) {
    enum { FIRST_SKIP_FRAME = 11 };
    const uint32_t clock = MEM_W(RACE_CLOCK, RACE_STATE);
    if ((MEM_HU(RACE_FLAGS, RACE_STATE) & RACE_FLAG_SKIPPED) != 0 || clock < FIRST_SKIP_FRAME) return;
    if ((MEM_HU(0, PRESSED_BUTTONS) & BUTTON_START) == 0 || clock >= (uint32_t)delay) return;
    MEM_W(RACE_CLOCK, RACE_STATE) = delay;
    aero_set_race_flags(rdram, RACE_FLAG_SKIPPED);
}

static int32_t update_countdown(uint8_t* rdram, recomp_context* ctx) {
    enum { READY_FRAME = 105, SET_FRAME = 150, GO_FRAME = 195 };
    const int32_t delay = MEM_H(RACE_START_DELAY, RACE_STATE);
    const int32_t elapsed = (int32_t)((uint32_t)MEM_W(RACE_CLOCK, RACE_STATE) - (uint32_t)delay);
    if (elapsed < READY_FRAME) {
        MEM_W(RACE_COUNTDOWN, RACE_STATE) = 0;
        skip_intro(rdram, delay);
    } else if (elapsed == READY_FRAME) {
        announce_step(rdram, ctx, 1);
    } else if (elapsed == SET_FRAME) {
        aero_set_race_flags(rdram, RACE_FLAG_PAUSABLE);
        announce_step(rdram, ctx, 2);
    } else if (elapsed == GO_FRAME) {
        announce_step(rdram, ctx, 3);
    }
    return elapsed >= GO_FRAME;
}

void aero_update_countdown(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const int32_t started = update_countdown(rdram, ctx);
    ctx->r29 = caller_stack;
    ctx->r2 = started;
}

void aero_enter_countdown(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    (void)ctx;
}

static int wreck_shown(uint8_t* rdram, int32_t player) {
    return MEM_HU(RACER_WRECK_TIMER, aero_racer(player)) == WRECK_FRAMES;
}

static void apply_versus_outcome(uint8_t* rdram, recomp_context* ctx) {
    const int32_t first = aero_race_outcome(rdram, 0);
    const int32_t second = aero_race_outcome(rdram, 1);
    if (first == OUTCOME_WRECKED && second == OUTCOME_WRECKED) {
        if (wreck_shown(rdram, 0) && wreck_shown(rdram, 1)) request_phase(rdram, ctx, PHASE_EXIT);
    } else if (first != OUTCOME_NONE && second != OUTCOME_NONE) {
        const int finished = first == OUTCOME_FINISHED || second == OUTCOME_FINISHED;
        request_phase(rdram, ctx, finished ? PHASE_FINISHED : PHASE_EXIT);
    }
}

void aero_apply_race_outcome(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const int32_t outcome = aero_race_outcome(rdram, 0);
    if (aero_race_mode(rdram) == MODE_VERSUS) apply_versus_outcome(rdram, ctx);
    else if (outcome == OUTCOME_FINISHED) request_phase(rdram, ctx, PHASE_FINISHED);
    else if (outcome != OUTCOME_NONE && (outcome != OUTCOME_WRECKED || wreck_shown(rdram, 0))) {
        request_phase(rdram, ctx, PHASE_EXIT);
    }
    ctx->r29 = caller_stack;
}

static int32_t fade_music(uint8_t* rdram, recomp_context* ctx, float rate, int32_t volume) {
    ctx->f12.fl = rate;
    return (int32_t)aero_guest_result(rdram, ctx, FADE_MUSIC, 0, 0, 0, volume);
}

static void leave_finished_race(uint8_t* rdram, recomp_context* ctx) {
    if (MEM_B(HUD_FADE_OUT, HUD_STATE) > 0) return;
    MEM_B(HUD_FADE_OUT, HUD_STATE) = 0;
    MEM_W(0, SCENE_TRANSITION) = PHASE_SETUP;
    if ((MEM_HU(RACE_FLAGS, RACE_STATE) & RACE_FLAG_DEMO) == 0) {
        MEM_W(0, SCENE_REQUESTED) = SCENE_AFTER_RACE;
    } else if (aero_race_mode(rdram) == MODE_REPLAY) {
        aero_stop_race_audio(rdram, ctx);
        MEM_W(0, SCENE_REQUESTED) = SCENE_AFTER_REPLAY;
    } else {
        MEM_W(0, SCENE_REQUESTED) = SCENE_2;
    }
    if (aero_race_mode(rdram) != MODE_REPLAY) aero_publish_race_result(rdram, ctx);
}

static int finish_skip_pressed(uint8_t* rdram) {
    if ((MEM_HU(RACE_FLAGS, RACE_STATE) & RACE_FLAG_SKIPPED) != 0) return 0;
    return (MEM_HU(0, PRESSED_BUTTONS) & BUTTON_START) != 0 ||
           ((MEM_HU(2, PRESSED_BUTTONS) & BUTTON_START) != 0 && aero_race_mode(rdram) == MODE_VERSUS);
}

static void update_finished_race(uint8_t* rdram, recomp_context* ctx) {
    const int32_t wait = MEM_W(0, FINISH_WAIT);
    if (wait == 0) {
        leave_finished_race(rdram, ctx);
        return;
    }
    int32_t remaining = (int32_t)((uint32_t)wait - 1);
    MEM_W(0, FINISH_WAIT) = remaining;
    if (remaining == FADE_FRAMES || (remaining > FADE_FRAMES && finish_skip_pressed(rdram))) {
        remaining = FADE_FRAMES;
        MEM_W(0, FINISH_WAIT) = remaining;
        MEM_B(HUD_FADE_OUT, HUD_STATE) = FADE_FRAMES;
    }
    if (remaining <= FADE_FRAMES) fade_music(rdram, ctx, 0.8f, MEM_HU(0, MUSIC_VOLUME_OPTION));
}

static void update_leaving_race(uint8_t* rdram, recomp_context* ctx) {
    int left;
    if (MEM_H(SETUP_FRAME_LIMIT, RACE_SETUP) != 0) {
        fade_music(rdram, ctx, aero_guest_load_f32(rdram, LEAVE_FADE_RATE, 0), MUSIC_FULL_VOLUME);
        left = MEM_B(HUD_FADE_OUT, HUD_STATE) <= 0;
    } else if (aero_race_mode(rdram) == MODE_DEMO_7 && aero_guest_result(rdram, ctx, MUSIC_IS_IDLE, 3, 0, 0, 0) != 0) {
        fade_music(rdram, ctx, 0.8f, MUSIC_FULL_VOLUME);
        left = MEM_B(HUD_FADE_OUT, HUD_STATE) <= 0;
    } else {
        left = fade_music(rdram, ctx, 0.1f, MUSIC_FULL_VOLUME) != 0;
    }
    if (left) leave_race(rdram, ctx, SCENE_2);
}

static void check_demo_limit(uint8_t* rdram, recomp_context* ctx) {
    if ((MEM_HU(RACE_FLAGS, RACE_STATE) & RACE_FLAG_DEMO) == 0) return;
    const uint32_t limit = (uint32_t)(MEM_H(SETUP_FRAME_LIMIT, RACE_SETUP) * FRAMES_PER_SECOND);
    if (limit >= (uint32_t)MEM_W(RACE_CLOCK, RACE_STATE)) return;
    if (aero_race_mode(rdram) == MODE_REPLAY) leave_race(rdram, ctx, SCENE_AFTER_REPLAY);
    else MEM_W(0, SCENE_TRANSITION) = PHASE_LEAVE;
}

static void update_racing(uint8_t* rdram, recomp_context* ctx) {
    enum { GO_MESSAGE_FRAMES = 205 };
    const int32_t go_message_end = MEM_H(RACE_START_DELAY, RACE_STATE) + GO_MESSAGE_FRAMES;
    if (MEM_W(RACE_COUNTDOWN, RACE_STATE) == 3 && MEM_W(RACE_CLOCK, RACE_STATE) == go_message_end) {
        MEM_W(RACE_COUNTDOWN, RACE_STATE) = 0;
    }
    aero_update_race_time(rdram, ctx);
    aero_update_race_warnings(rdram, ctx);
    aero_apply_race_outcome(rdram, ctx);
}

void aero_update_race_progress(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    check_demo_limit(rdram, ctx);
    switch (MEM_W(0, SCENE_PHASE)) {
        case PHASE_COUNTDOWN:
            if (update_countdown(rdram, ctx)) {
                MEM_W(0, SCENE_TRANSITION) = PHASE_RACING;
                MEM_W(0, SAVED_PHASE) = PHASE_PAUSED;
            }
            break;
        case PHASE_RACING: update_racing(rdram, ctx); break;
        case PHASE_FINISHED: update_finished_race(rdram, ctx); break;
        case PHASE_LEAVE: update_leaving_race(rdram, ctx); break;
        default: break;
    }
    MEM_W(RACE_CLOCK, RACE_STATE) = (int32_t)((uint32_t)MEM_W(RACE_CLOCK, RACE_STATE) + 1);
    const int32_t phase = MEM_W(0, SCENE_PHASE);
    if (phase == PHASE_RACING || phase == PHASE_COUNTDOWN) {
        AERO_CALL(0x8001CF48u, 0x8001D720u);
    }
    ctx->r29 = caller_stack;
}

static void resume_race(uint8_t* rdram, recomp_context* ctx) {
    if (MEM_W(0, PAUSE_COOLDOWN) != 0) return;
    AERO_CALL(0x80016B58u, 0x80017500u);
    MEM_W(0, PAUSE_COOLDOWN) = COOLDOWN_FRAMES;
    aero_set_race_flags(rdram, RACE_FLAG_PAUSABLE);
}

static void quit_race(uint8_t* rdram, recomp_context* ctx) {
    aero_stop_race_audio(rdram, ctx);
    const int32_t players = aero_race_mode(rdram) == MODE_VERSUS ? 2 : 1;
    for (int32_t player = 0; player < players; ++player) {
        if (aero_race_outcome(rdram, player) == OUTCOME_NONE) {
            MEM_W(RACE_OUTCOMES + player * 4, RACE_STATE) = OUTCOME_QUIT;
        }
    }
    aero_apply_race_outcome(rdram, ctx);
}

static void confirm_pause_choice(uint8_t* rdram, recomp_context* ctx) {
    switch (MEM_H(0, PAUSE_CHOICE)) {
        case PAUSE_CONTINUE: resume_race(rdram, ctx); break;
        case PAUSE_RESTART: request_phase(rdram, ctx, PHASE_SETUP); break;
        case PAUSE_QUIT: quit_race(rdram, ctx); break;
        default: break;
    }
}

static void move_pause_choice(uint8_t* rdram, recomp_context* ctx, int32_t step) {
    if (step != MEM_B(0, PAUSE_LAST_STEP)) {
        MEM_H(0, PAUSE_CHOICE) = (int16_t)(MEM_H(0, PAUSE_CHOICE) + step);
        if (step != 0) aero_play_sound(rdram, ctx, SOUND_MENU_MOVE);
        if (aero_race_mode(rdram) != MODE_TIME_TRIAL && MEM_H(0, PAUSE_CHOICE) == PAUSE_RESTART) {
            MEM_H(0, PAUSE_CHOICE) = (int16_t)(PAUSE_RESTART + step);
        }
        if (MEM_H(0, PAUSE_CHOICE) >= PAUSE_CHOICES) MEM_H(0, PAUSE_CHOICE) = PAUSE_CONTINUE;
        if (MEM_H(0, PAUSE_CHOICE) < 0) MEM_H(0, PAUSE_CHOICE) = PAUSE_QUIT;
    }
    MEM_B(0, PAUSE_LAST_STEP) = (int8_t)step;
}

void aero_update_pause_menu(uint8_t* rdram, recomp_context* ctx) {
    enum { STACK_SIZE = 0x28, STICK_THRESHOLD = 30 };
    const gpr player = (int16_t)ctx->r4;
    const gpr caller_stack = aero_guest_enter(ctx, STACK_SIZE);
    const uint16_t pressed = (uint16_t)aero_guest_result(rdram, ctx, PAD_PRESSED, player, 0, 0, 0);
    const int8_t stick = (int8_t)aero_guest_result(rdram, ctx, PAD_STICK_Y, player, 0, 0, 0);
    if ((pressed & BUTTON_START) != 0) resume_race(rdram, ctx);
    if (pressed == BUTTON_A) {
        confirm_pause_choice(rdram, ctx);
    } else {
        move_pause_choice(rdram, ctx, stick > STICK_THRESHOLD ? -1 : stick < -STICK_THRESHOLD);
    }
    ctx->r29 = caller_stack;
}

static int versus_abandoned(uint8_t* rdram) {
    const int32_t first = aero_race_outcome(rdram, 0);
    const int32_t second = aero_race_outcome(rdram, 1);
    return (first == OUTCOME_QUIT && (second == OUTCOME_QUIT || second == OUTCOME_WRECKED)) ||
           (first == OUTCOME_WRECKED && second == OUTCOME_QUIT);
}

void aero_update_race_exit(uint8_t* rdram, recomp_context* ctx) {
    const gpr caller_stack = aero_guest_enter(ctx, FRAME);
    const int32_t counter = MEM_W(0, EXIT_COUNTER);
    if (counter < 0) {
        MEM_W(0, EXIT_COUNTER) = counter + 1;
    } else {
        request_phase(rdram, ctx, PHASE_SETUP);
        const int abandoned = aero_race_mode(rdram) == MODE_VERSUS && versus_abandoned(rdram);
        MEM_W(0, SCENE_REQUESTED) = abandoned ? SCENE_4 : SCENE_AFTER_RACE;
        aero_publish_race_result(rdram, ctx);
    }
    if (MEM_B(HUD_FADE_OUT, HUD_STATE) < 0) MEM_B(HUD_FADE_OUT, HUD_STATE) = 0;
    ctx->r29 = caller_stack;
}
